#!/usr/bin/env python3
"""Trace authentic keeper-coordinate writes in bounded original CPU routines."""
import argparse
import hashlib
import itertools
import json
from collections import Counter
from pathlib import Path

from py65.devices.mpu6502 import MPU

from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


RECORDS = (0x300, 0x384)
POSITIONS = {record + offset for record in RECORDS for offset in (5, 6, 7, 8)}
Y_HIGH = {record + 8 for record in RECORDS}
WATCH = POSITIONS | {0x441, 0x5FB, 0x5FC, 0x5FD, 0x5FE, 0x600,
                     0x601, 0x60B, 0x61E, 0x621, *range(0x634, 0x639)}


class Trace:
    def __init__(self, prg, raw):
        self.memory = ObservedCartridge(prg, raw, None, WATCH)
        self.memory.ram[:0x1A] = bytes(0x1A)
        for address, value in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
                               (5, 1), (6, 0x50), (7, 26), (8, 27),
                               (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27)):
            self.memory[address] = value
        self.memory[0x23] = self.memory[0x22] | 7
        self.memory.select = self.memory[0x23]
        self.cpu = MPU(memory=self.memory)

    def run(self, entry, exits, *, stack=0x50, inputs=(0, 0), duration=150000):
        m, cpu = self.memory, self.cpu
        m.instruction = None
        if 0x200 in exits:
            m[0x1FE:0x200] = [255, 1]
            stack = 0xFD
        m[0x1C], m[0x1E] = inputs
        cpu.pc, cpu.sp, cpu.p = entry, stack, cpu.UNUSED
        first_write = len(m.writes)
        frames = 0
        for steps in range(duration):
            if cpu.pc in exits:
                m.instruction = None
                return dict(entry=entry, exit=cpu.pc, instructions=steps, acknowledged_frames=frames,
                            writes=m.writes[first_write:])
            if cpu.pc < 0x8000:
                raise RuntimeError(f'Left PRG at ${cpu.pc:04X}, entry ${entry:04X}')
            if cpu.pc == 0xCAAE:
                m.instruction = None
                m[0x1B] |= 128
                m[0x515] = 0
                m[0x1C], m[0x1E] = inputs
                if m[0x498]:
                    m[0x498] -= 1
                frames += 1
            m.instruction = (m.bank_at(cpu.pc), cpu.pc)
            cpu.step()
        raise RuntimeError(f'Instruction bound at ${cpu.pc:04X}, entry ${entry:04X}')


def seed_positions(raw, home_y, away_y):
    raw = bytearray(raw)
    raw[0x305:0x309] = bytes((0x63, 4, 0x21, home_y))
    raw[0x389:0x38D] = bytes((0x91, 204, 0x38, away_y))
    return raw


def record_field(raw, side, owner, x, y, clock):
    raw[0x5FB], raw[0x441] = side, owner
    raw[0x635], raw[0x637], raw[0x5FE] = x, y, ((x - 48) // 8) * 12 + (y - 80) // 8
    raw[0x5F7:0x5FA] = clock.to_bytes(2, 'little') + b'\0'
    if owner not in (0, 11):
        record = 0x300 + 12 * owner
        raw[record + 6], raw[record + 8] = x, y


def saved_case(rows, category, trace, report, expected_writes, **metadata):
    actual = {w['address'] for w in report['writes']} & POSITIONS
    if expected_writes is None:
        if actual & Y_HIGH:
            raise AssertionError(f'{category} {metadata}: keeper Y high written {actual & Y_HIGH}')
    elif actual != expected_writes:
        raise AssertionError(f'{category} {metadata}: keeper positions written {actual}, expected {expected_writes}')
    record_bytes = [list(trace.memory.ram[record + 5:record + 9]) for record in RECORDS]
    rows.append(dict(category=category, records=record_bytes, **metadata, **report))


def trace_formation(prg, base, rows):
    for side, left, right in itertools.product((0, 11), range(4), range(4)):
        raw = seed_positions(base, 109, 151)
        raw[0x5FB], raw[0x2C], raw[0x2E] = side, left, right
        trace = Trace(prg, raw)
        reset = trace.run(0xCF4F, {0x200})
        saved_case(rows, 'reset', trace, reset, {0x307, 0x38B}, side=side, left=left, right=right)
        placement = trace.run(0xDC07, {0x200})
        saved_case(rows, 'formation', trace, placement, POSITIONS - {0x305, 0x389},
                   side=side, left=left, right=right)
    for side, keeper_y, clock in itertools.product((0, 11), (112, 140), (19, 113)):
        raw = seed_positions(base, keeper_y, 255 - keeper_y)
        record_field(raw, side, side, 52 if side == 0 else 204, 124, clock)
        trace = Trace(prg, raw)
        goal_kick = trace.run(0x9582, {0x958F}, inputs=(128, 128))
        saved_case(rows, 'goal_kick_formation', trace, goal_kick, set(), side=side, clock=clock)
        m = trace.memory
        record = RECORDS[side == 11]
        if (m[0x635], m[0x637]) != (m[record + 6], m[record + 8]):
            raise AssertionError('Original goal kick did not copy keeper position to the ball')


def trace_control(prg, base, rows):
    for side, player, (x, y), clock, keeper_y in itertools.product(
            (0, 11), (1, 7), ((90, 104), (135, 144)), (15, 133), (109, 149)):
        owner = side + player
        raw = seed_positions(base, keeper_y, 255 - keeper_y)
        record_field(raw, side, owner, x, y, clock)
        raw[0x600] = 0
        trace = Trace(prg, raw)
        setup = trace.run(0xE0DF, {0xE145})
        saved_case(rows, 'control_setup', trace, setup, set(), side=side, owner=owner, x=x, y=y, clock=clock)
        trace.memory[0x614] = 0
        poll = trace.run(0xE14A, {0xE145, 0xE19B, 0xE1E7, 0xE38A}, inputs=(8, 8))
        saved_case(rows, 'control_poll', trace, poll, set(), side=side, owner=owner, x=x, y=y, clock=clock)
        timer = trace.run(0xE1E7, {0xE407, 0xE2AB, 0xD214, 0xDA98})
        saved_case(rows, 'control_clock', trace, timer, None, side=side, owner=owner, x=x, y=y, clock=clock)
        if timer['exit'] != 0xE407:
            raise AssertionError('Expected ordinary control field round')
        trace.memory[0x14F], trace.memory[0x150] = 0xFC, 0xE1
        trace.memory[6] = 0x4E
        movement = trace.run(0xE407, {0xE145, 0xE38A, 0xE4BE, 0xE20C}, stack=0x4E)
        saved_case(rows, 'field_round', trace, movement, set(), side=side, owner=owner, x=x, y=y, clock=clock)


def trace_area(prg, base, rows):
    for player, (x, y), clock, keeper_y in itertools.product(
            (1, 7), ((54, 116), (67, 145), (180, 118), (195, 138)), (19, 113), (112, 140)):
        owner = 11 + player
        raw = seed_positions(base, keeper_y, 255 - keeper_y)
        record_field(raw, 11, owner, x, y, clock)
        for defender in range(1, 11):
            record = 0x300 + 12 * defender
            raw[record + 6], raw[record + 8], raw[record + 10] = (x, y, 0) if defender == 2 else (120, 100, 0)
        raw[0x44E], raw[0xE2], raw[0xE3], raw[0x30A] = 1, 20, 2, 0
        trace = Trace(prg, raw)
        area = trace.run(0x8B4A, {0x8B73})
        saved_case(rows, 'area_setup', trace, area, set(), owner=owner, x=x, y=y, clock=clock)
        m = trace.memory
        if m[0x621] == 1:
            selection = trace.run(0x848F, {0x200})
            saved_case(rows, 'area_keeper_selection', trace, selection, set(), owner=owner, x=x, y=y, clock=clock)
        menu = trace.run(0xD36E, {0xD3A6, 0x8B8F})
        saved_case(rows, 'area_menu', trace, menu, set(), owner=owner, x=x, y=y, clock=clock,
                   route=m[0x621], defenders=m[0x601:0x601 + m[0x600]])
        if menu['exit'] != 0xD3A6:
            raise AssertionError('Expected original area defense prompt')
        # D573 and D568 return to bank26's menu caller.
        m[0x151:0x155] = [0x67, 0xD5, 0x8E, 0x8B]
        poll = trace.run(0xD3AB, {0xD3A6, 0xD3D4, 0x8B8F}, inputs=(1, 1))
        saved_case(rows, 'area_poll', trace, poll, set(), owner=owner, x=x, y=y, clock=clock,
                   route=m[0x621], defender=m[0x601], action=m[0x60B])
        for action in ((3, 4) if m[0x601] == 0 else (3, 5, 6)):
            choice = Trace(prg, bytes(m.ram[:2048]))
            choice.memory[0x151:0x155] = [0x67, 0xD5, 0x8E, 0x8B]
            choice.memory[0x60B] = action
            confirmed = choice.run(0xD3AB, {0xD3D4}, inputs=(128, 128))
            saved_case(rows, 'area_confirm', choice, confirmed, set(), owner=owner, x=x, y=y, clock=clock,
                       route=m[0x621], defender=m[0x601], action=action)
            prepared = choice.run(0xD3D4, {0xD3A6, 0x8B8F}, inputs=(128, 128))
            saved_case(rows, 'area_prepare_choice', choice, prepared, set(), owner=owner, x=x, y=y, clock=clock,
                       route=m[0x621], defender=m[0x601], action=action)


def trace_keeper(prg, base, rows):
    for side, owner_offset, clock, keeper_y in itertools.product((0, 11), (3, 7), (19, 113), (112, 140)):
        owner = side + owner_offset
        raw = seed_positions(base, keeper_y, 255 - keeper_y)
        record_field(raw, side, owner, 52 if side else 204, 124, clock)
        raw[0x43B] = raw[0x43C] = raw[0x616] = 0
        raw[0x600] = 0
        base_record = RECORDS[side == 0]
        metadata = dict(side=side, owner=owner, clock=clock, home_y=keeper_y)
        trace = Trace(prg, raw)
        entry = trace.run(0xDD1C, {0x8509, 0x8900})
        saved_case(rows, 'shot_keeper_entry', trace, entry, set(), **metadata)
        prepared = bytes(trace.memory.ram[:2048])
        for action in (0, 1):
            state = bytearray(prepared)
            state[0x43D], state[0x43E], state[0xE2], state[0xE3] = action, 0, 9, 131
            trace = Trace(prg, state)
            compare = trace.run(0x852F, {0x8599})
            saved_case(rows, 'keeper_comparison', trace, compare, None, action=action, **metadata)
        for code, action, (first, second) in itertools.product((2, 3), (0, 1), ((9, 131), (179, 72))):
            state = bytearray(prepared)
            state[0x612], state[0x43D], state[0xE2], state[0xE3] = code, action, first, second
            trace = Trace(prg, state)
            start = 0x861C if code == 2 else 0x8646
            stop = 0x8640 if code == 2 else 0x86AE if action == 1 else 0x865B
            outcome = trace.run(start, {stop})
            writes = {base_record + 5}
            if (code == 2 or action == 1) and first < 64:
                writes |= {base_record + 6, base_record + 7}
            category = 'keeper_rebound' if code == 2 else 'keeper_punch' if action == 1 else 'keeper_catch'
            saved_case(rows, category, trace, outcome, writes, action=action, random=[first, second], **metadata)
            if category == 'keeper_catch':
                outlet = trace.run(0x865B, {0xDE38})
                saved_case(rows, 'catch_outlet_setup', trace, outlet, set(), random=[first, second], **metadata)
                m = trace.memory
                if (m[0x635], m[0x637]) != (m[base_record + 6], m[base_record + 8]):
                    raise AssertionError('Original keeper outlet did not read record +6/+8 into ball X/Y')


def trace_attacks(prg, shot, passes, rows):
    for owner, (x, y), clock, keeper_y in itertools.product(
            (13, 17), ((68, 104), (74, 109)), (19, 113), (112, 140)):
        raw = seed_positions(shot, keeper_y, 255 - keeper_y)
        record_field(raw, 11, owner, x, y, clock)
        trace = Trace(prg, raw)
        flight = trace.run(0x82A0, {0xDD1C}, inputs=(128, 128), duration=400000)
        saved_case(rows, 'area_shot_to_entry', trace, flight, None, owner=owner, x=x, y=y, clock=clock)
    for base, keeper_y, clock in itertools.product(passes, (112, 140), (19, 113)):
        raw = seed_positions(base, keeper_y, 255 - keeper_y)
        raw[0x5F7:0x5F9] = clock.to_bytes(2, 'little')
        trace = Trace(prg, raw)
        flight = trace.run(0x80ED, {0x8B4A, 0xE0DF}, inputs=(128, 128), duration=350000)
        saved_case(rows, 'home_pass_dispatch_flight', trace, flight, None, owner=raw[0x441],
                   x=raw[0x635], y=raw[0x637], clock=clock, final_owner=trace.memory[0x441])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'base', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--shot', required=True, type=Path, help='Original opposing area shot at bank26:$82A0')
    parser.add_argument('--pass-dispatch', required=True, action='append', type=Path,
                        help='Original home field pass at bank26:$80ED. Repeat for different players.')
    args = parser.parse_args()
    rom, base = args.rom.read_bytes(), args.base.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error('Expected the verified Japanese ROM')
    if len(base) != 2048 or base[0x22] & 64:
        parser.error('Expected compatible original internal RAM')
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[1]):
        parser.error('Original observations must stay outside the checkout')
    shot = args.shot.read_bytes()
    passes = [path.read_bytes() for path in args.pass_dispatch]
    if len(shot) != 2048 or shot[0x22] & 64 or (shot[0x5FB], shot[0x43B], shot[0x621]) != (11, 0, 1):
        parser.error('Expected an original opposing normal area-shot preparation')
    if any(len(raw) != 2048 or raw[0x22] & 64 or (raw[0x5FB], raw[0x43B]) != (0, 1) for raw in passes):
        parser.error('Expected original home ordinary pass dispatch captures')
    prg = rom[16:262160]
    rows = []
    trace_formation(prg, base, rows)
    trace_control(prg, base, rows)
    trace_area(prg, base, rows)
    trace_keeper(prg, base, rows)
    trace_attacks(prg, shot, passes, rows)
    counts = dict(sorted(Counter(row['category'] for row in rows).items()))
    sources = {str(path): hashlib.sha256(raw).hexdigest()
               for path, raw in zip([args.base, args.shot, *args.pass_dispatch], [base, shot, *passes])}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(dict(cases=len(rows), categories=counts, sources=sources, traces=rows), indent=2) + '\n',
                           encoding='utf-8')
    print(f'{len(rows)} original keeper position traces: {counts}')


if __name__ == '__main__':
    main()
