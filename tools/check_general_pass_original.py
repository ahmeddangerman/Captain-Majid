#!/usr/bin/env python3
"""Controlled original pass/one-two CPU chains against retained native state.

All inputs/reports stay private. Frozen RNG and explicit cooperative script
acknowledgements are not NMI, sound, hardware timing or rendered presentation.
Each chain runs one original CPU; the native driver retains its state between
comparison, contact continuation and recovery/receipt operations.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess

from check_opponent_area_shot_session_original import cpu_at, until, word, put_word
from verify_action_strength import PAYLOAD_SHA256

FIELD_IDS = (*range(1, 11), *range(12, 22))


def require(value, message):
    if not value:
        raise ValueError(message)


def cell(x, y):
    return ((x - 48) // 8) * 12 + (y - 80) // 8 if 48 <= x < 208 and 80 <= y < 176 else 255


def projected(r):
    values = [r[a] for a in (0x5fb, 0x441, 0x635, 0x637, 0x5fe, 0x5ff,
                             0xe2, 0xe3, 0x600, 0x62a, 0x2c, 0x2d, 0x2e, 0x2f)]
    for ident in range(22):
        b = 0x300 + 12 * ident
        values += [r[b], r[b + 3], word(r, b + 1)]
    for ident in FIELD_IDS:
        b = 0x300 + 12 * ident
        values += [word(r, b + 5), word(r, b + 7), r[b + 9], r[b + 10]]
    for ident in (0, 11):
        b = 0x300 + 12 * ident
        values += [r[b + i] for i in (5, 6, 7, 10)]
    values += [word(r, 0x5f7), *[r[a] for a in (0x5f9, 0x63e, 0x615, 0x62d, 0x449, 0x44a, 0x2a, 0x26)]]
    values += [word(r, 0x454 + i * 2) for i in range(11)]
    values += [r[a] for a in (0x442, 0x43c, 0x44c, 0x44e, 0x446, 0x62c,
                              0x614, 0x517, 0x5fd, 0x617)]
    values += [word(r, 0x642), r[0x8e], r[0x532], r[0x613], r[0x618], r[0x44b]]
    # Selected IDs outside count are unrepresented stale original RAM.
    values += [r[0x601 + i] if i < r[0x600] else 0 for i in range(5)]
    values += [r[a] for a in (0x43b, 0x621, 0x61e, 0x61f, 0x628, 0x444, 0x443)]
    values += [word(r, 0x61c), r[0x616], r[0x612], r[0x61b], r[0x43d]]
    values += [word(r, 0x634), word(r, 0x636), word(r, 0x639), word(r, 0x63b), r[0x62c], r[0x61b]]
    return values


def fixture(base, number, side, action):
    r = bytearray(base)
    r[0x5fb], r[0x441], r[0x43b] = side, side + 1 + number % 10, action
    r[0x26], r[0x2a] = 14, number % 3
    r[0x600], r[0x616], r[0x612], r[0x61b] = 0, 0, 0, 1
    r[0x601:0x606] = bytes(5)
    r[0x61e] = r[0x61f] = r[0x628] = r[0x444] = r[0x443] = 0
    r[0x621] = 1; r[0x43c] = r[0x44e] = 0; r[0x446] = 1; r[0x44c] = 0
    r[0x617] = r[0x532] = r[0x615] = r[0x62d] = r[0x63e] = 0
    r[0x517] = 64 if number % 2 else 0
    r[0x635], r[0x637] = ((100, 108), (132, 140), (164, 116), (92, 156))[number % 4]
    r[0x5fe] = cell(r[0x635], r[0x637]); r[0x634], r[0x636] = number % 256, (number * 19 + 17) % 256
    put_word(r, 0x639, 0); put_word(r, 0x63b, 0); r[0x62c] = 1
    put_word(r, 0x5f7, (33, 113, 180, 210)[number % 4]); r[0x5f9] = 0
    r[0x5ff] = r[0x62a] = 0
    r[0x454:0x46a] = bytes(22)
    for ident in range(22):
        b = 0x300 + 12 * ident
        r[b], r[b + 3] = 1 + ident % 34, number % 8
        put_word(r, b + 1, 400)
        if ident not in (0, 11):
            put_word(r, b + 5, (100 + ident % 7 * 8) * 256 + 123)
            put_word(r, b + 7, (100 + ident % 6 * 8) * 256 + 234)
            r[b + 9], r[b + 10] = cell(r[b + 6], r[b + 8]), 0
    return r


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'ram', 'pack', 'exe', 'out'):
        parser.add_argument('--' + name, required=True, type=Path)
    sizes = {'contacts': 160, 'receive': 160, 'boundary': 8, 'clock': 24, 'clock-terminal': 4,
             'one-two': 1200, 'accumulate': 80, 'race': 120}
    parser.add_argument('--sections', nargs='+', choices=tuple(sizes), default=list(sizes),
                        help='Restrict a focused rerun; the default executes every section')
    args = parser.parse_args()
    require(len(set(args.sections)) == len(args.sections), 'Duplicate verification section')
    private = (Path(__file__).resolve().parents[2] / 'Captain-Majid-analysis').resolve()
    output = args.out.resolve()
    require(output != private and output.is_relative_to(private) and not output.exists(),
            'Choose a fresh output directory beneath private Captain-Majid-analysis')
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    require(len(rom) == 393232 and hashlib.sha256(rom[16:]).hexdigest() == PAYLOAD_SHA256 and len(base) == 2048,
            'Expected approved Japanese ROM and private 2048-byte RAM')
    require(not base[0x22] & 64, 'Captured PRG mode bit6 must be clear for this bounded original observer')
    output.mkdir(parents=True, exist_ok=False)
    prg = rom[16:262160]
    commands, expected, labels, coverage = [], [], [], Counter()

    def add(mode, number, wanted, duplicate=False):
        expected.append(wanted); labels.append(dict(mode=mode, case=number, duplicate_native_comparison=duplicate)); coverage[mode] += 1

    def runtime_step(number, raw, tick=0, duplicate=False, random_values=None):
        first, second = random_values if random_values is not None else (raw[0xe2], raw[0xe3])
        commands.append(f'runtime-step {tick} {raw[0x517]} {raw[0x532]} {raw[0x469]} {first} {second}\n')
        add('strict-runtime', number, projected(raw), duplicate)

    for number in range(sizes['contacts'] if 'contacts' in args.sections else 0):
        side = 0 if number % 20 < 10 else 11
        action = 1 if number // 20 % 2 else 3
        r = fixture(base, number, side, action)
        count = 1 + number % (5 if side == 0 else 4)
        ids = [(12 if side == 0 else 1) + (number + i) % 10 for i in range(count)]
        r[0x600], r[0x601:0x606], r[0x616] = count, bytes(ids + [0] * (5 - count)), 0
        put_word(r, 0x61c, (0, 1, 4, 8, 16, 64, 255, 65535)[number % 8])
        r[0xe2], r[0xe3] = ((0, 0), (64, 64), (128, 255), (255, 0))[number % 4]
        r[0x5fc] = side + 1 + (number + 1) % 10
        r[0x62b] = 5
        # An explicit constructed ordinary caller return preserves one CPU
        # stack across the completed loop and subsequent receiver handoff.
        r[0x151:0x153] = bytes((0x6b, 0xde))
        m, cpu = cpu_at(prg, r, 0x8845)
        commands.append(f'start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n')
        for cursor in range(count):
            until(m, cpu, {(26, 0x886d)})
            prepared = bytes(m.ram[:2048]); defender = m[0x442]
            until(m, cpu, {(26, 0x8870)})
            code, score = cpu.y, cpu.a
            commands.append(f'ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n')
            add('compare', number, [word(prepared, 0x32), word(prepared, 0x43f), prepared[0x445],
                                    word(m, 0x32), m[0x71], m[0x619], score, code, m[0x43e], int(bool(m[0x43e] & 128))])
            coverage[f'result-{code}'] += 1
            if code >= 4:
                raise RuntimeError('Unexpected special restart comparison in normal-pass fixture')
            # Keep the original CPU stack from8845 through variant restore and
            # result dispatcher. Stop before unrelated later control scripts.
            target = (26, 0x888a) if code < 2 and cursor + 1 == count else (26, 0x8840) if code < 2 else (26, 0x81ed) if code == 2 else (26, 0x88e5)
            until(m, cpu, {target})
            final = bytes(m.ram[:2048])
            commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n')
            route = 0 if code < 2 and cursor + 1 < count else 1 if code < 2 else 2 if code == 2 else 3
            add('finish', number, [0, route, *projected(final)])
            if code == 2:
                until(m, cpu, {(26, 0x8c31)})
                final = bytes(m.ram[:2048])
                commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n')
                add('blocked-recovery', number, [-1, *projected(final)])
            runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])
            if code >= 2:
                break
            if cursor + 1 < count:
                until(m, cpu, {(26, 0x8845)})
        else:
            if action == 1:
                until(m, cpu, {(30, 0xde76)})
                runtime_step(number, m.ram)
                until(m, cpu, {(30, 0xde79)})
                final = bytes(m.ram[:2048])
                commands.append(f'receive {r[0x5fc]}\n')
                add('contiguous-receive', number, projected(final))
                runtime_step(number, final, 1, duplicate=True)
                until(m, cpu, {(31, 0xe0df)})
                runtime_step(number, m.ram)

    for number in range(sizes['receive'] if 'receive' in args.sections else 0):
        side = 0 if number % 20 < 10 else 11
        r = fixture(base, number, side, 1 if number % 2 else 3)
        recipient = side + 1 + (number + 1) % 10
        r[0x5fc] = recipient
        m, cpu = cpu_at(prg, r, 0xde6c)
        commands.append(f'start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n')
        until(m, cpu, {(30, 0xde76)})
        runtime_step(number, m.ram)
        until(m, cpu, {(30, 0xde79)})
        commands.append(f'receive {recipient}\n')
        add('receive', number, projected(m.ram))
        runtime_step(number, m.ram, 1, duplicate=True)
        until(m, cpu, {(31, 0xe0df)})
        runtime_step(number, m.ram)

    for number in range(sizes['boundary'] if 'boundary' in args.sections else 0):
        side = 0 if number < 4 else 11
        action = 1 if number % 2 else 3
        r = fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5fc] = side + 1 + (number + 1) % 10
        r[0xe2], r[0xe3] = (128, 3) if number % 4 < 2 else (131, 0)
        x, y = (200, 124) if number % 4 < 2 else (108, 84)
        r[0x300 + 12 * defender], r[0x303 + 12 * defender] = 1, 15
        r[0x306 + 12 * defender], r[0x308 + 12 * defender] = x, y
        for ident in FIELD_IDS:
            if ident != defender:
                r[0x30a + 12 * ident] = 7
        r[0x307] = r[0x38b] = 9; r[0x30a] = r[0x38e] = 7
        chosen_power = None
        for power in range(1, 1025):
            put_word(r, 0x61c, power)
            trial, tcpu = cpu_at(prg, r, 0x8845)
            until(trial, tcpu, {(26, 0x8870)})
            if tcpu.y == 2 and trial[0x43e] == 0:
                chosen_power = power; break
        require(chosen_power is not None, f'Missing controlled result2 boundary case {number}')
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886d)}); prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        commands.append(f'start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n'
                        f'ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n')
        add('boundary-compare', number, [word(prepared, 0x32), word(prepared, 0x43f), prepared[0x445],
                                        word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43e], 0])
        until(m, cpu, {(26, 0x81ed)})
        final = bytes(m.ram[:2048])
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n')
        add('boundary-finish', number, [0, 2, *projected(final)])
        stop = until(m, cpu, {(26, 0x911c), (26, 0x92ee), (26, 0x955e)})
        final = bytes(m.ram[:2048]); route = {0x911c: 0, 0x92ee: 1, 0x955e: 2}[stop[1]]
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n')
        add('boundary-recovery', number, [route, *projected(final)])
        runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])

    for number in range(sizes['clock'] if 'clock' in args.sections else 0):
        side = 0 if number // 12 == 0 else 11
        action = 1 if number // 6 % 2 == 0 else 3
        remaining, extra, first = ((0, 0, 0), (1, 0, 0), (1, 0, 128),
                                   (1, 5, 0), (1, 5, 128), (0, 5, 0))[number % 6]
        r = fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5fc] = side + 1 + (number + 1) % 10
        r[0x61c] = r[0x61d] = 255; r[0xe2], r[0xe3] = first, 64
        put_word(r, 0x5f7, remaining); r[0x5f9] = extra
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886d)}); prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        require(cpu.y == 0, 'Clock matrix needs its confirmed nonterminal result0')
        commands.append(f'start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\nruntime-random-reject\n')
        add('native-random-rejection', number, [1], duplicate=True)
        commands.append(f'ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n')
        add('clock-compare', number, [word(prepared, 0x32), word(prepared, 0x43f), prepared[0x445],
                                    word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43e], int(bool(m[0x43e] & 128))])
        boundary = until(m, cpu, {(26, 0x888a), (30, 0xd214), (30, 0xda98)})
        continuation, route = (0, 1) if boundary == (26, 0x888a) else (1, 4) if boundary == (30, 0xd214) else (2, 5)
        final = bytes(m.ram[:2048])
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n')
        add('clock-finish', number, [continuation, route, *projected(final)])
        runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])
        if boundary == (30, 0xd214):
            require(cpu.a == 0x43, 'Original added-time request was not display67')
            until(m, cpu, {(26, 0x888a)})
            final = bytes(m.ram[:2048])
            commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nresume\n')
            add('clock-resume', number, [0, 1, *projected(final)])
            runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])
            commands.append('resume-reject\n')
            add('native-resume-rejection', number, [1], duplicate=True)

    for number in range(sizes['clock-terminal'] if 'clock-terminal' in args.sections else 0):
        side = 0 if number < 2 else 11; action = 1 if number % 2 else 3
        r = fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5fc] = side + 1 + (number + 1) % 10
        r[0x300 + 12 * defender], r[0x303 + 12 * defender] = 1, 15
        r[0x306 + 12 * defender], r[0x308 + 12 * defender] = 108, 124
        r[0xe2], r[0xe3] = 128, 3; put_word(r, 0x5f7, 1); r[0x5f9] = 0
        for power in range(1, 1025):
            put_word(r, 0x61c, power); trial, tcpu = cpu_at(prg, r, 0x8845)
            until(trial, tcpu, {(26, 0x8870)})
            if tcpu.y == 2 and trial[0x43e] == 0:
                break
        else:
            raise ValueError('Missing terminal added-time comparison')
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886d)}); prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        commands.append(f'start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n'
                        f'ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n')
        add('terminal-clock-compare', number, [word(prepared, 0x32), word(prepared, 0x43f), prepared[0x445],
                                              word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43e], 0])
        until(m, cpu, {(30, 0xd214)}); final = bytes(m.ram[:2048])
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n')
        add('terminal-clock-finish', number, [1, 4, *projected(final)])
        runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])
        commands.append('runtime-random-reject\n')
        add('native-random-rejection', number, [1], duplicate=True)
        until(m, cpu, {(26, 0x81ed)}); final = bytes(m.ram[:2048])
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nresume\n')
        add('terminal-clock-resume', number, [0, 2, *projected(final)])
        until(m, cpu, {(26, 0x8c31)}); final = bytes(m.ram[:2048])
        commands.append(f'ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n')
        add('terminal-clock-recovery', number, [-1, *projected(final)])
        runtime_step(number, final, duplicate=True, random_values=prepared[0xe2:0xe4])

    for number in range(sizes['one-two'] if 'one-two' in args.sections else 0):
        side = 0 if number // 600 == 0 else 11
        owner = side + 1 + number // 60 % 10
        partner = side + 1 + (owner - side) % 10
        x = (48, 49, 52, 53, 71, 72, 73, 184, 203, 207)[number // 6 % 10]
        flag = (0, 1, 3, 31, 32, 255)[number % 6]
        r = fixture(base, number, side, 3); r[0x441] = owner; r[0x5fc] = partner; r[0x443] = flag
        b = 0x300 + 12 * owner
        r[b + 5:b + 9] = bytes((123, x, 234, 127))
        m, cpu = cpu_at(prg, r, 0xdfee)
        until(m, cpu, {(31, 0xe026)})
        commands.append(f'start {bytes(r).hex()}\none-two-return {partner}\n')
        add('one-two-return', number, [m[0x5fc], m[0x638], *projected(m.ram)])

    for number in range(sizes['accumulate'] if 'accumulate' in args.sections else 0):
        side = 0 if number < 40 else 11
        r = fixture(base, number, side, 1 if number % 2 else 3)
        cap = 5 if side == 0 else 4
        prior = (0, cap - 1, cap, cap - 2)[number % 4]
        enemy = 12 if side == 0 else 1
        ids = [enemy + 6 + i for i in range(prior)]
        # Keep IDs within the ten-player roster, including deliberate duplicate
        # prefix/candidate entries: the original callback does not deduplicate.
        ids = [enemy + (i - enemy) % 10 for i in ids]
        if number % 8 == 3 and ids:
            ids[0] = enemy
        r[0x600], r[0x601:0x606] = prior, bytes(ids + [0] * (5 - prior))
        r[0x616], r[0x612] = 0, 255
        r[0x635], r[0x637], r[0x5fe], r[0x61a] = 132, 124, 125, 255
        r[0x634], r[0x636] = 17, 211
        put_word(r, 0x639, 256)
        r[0xe2], r[0xe3] = ((1, 0), (0, 0), (0, 1), (255, 255))[number // 4 % 4]
        for ident in FIELD_IDS:
            b = 0x300 + 12 * ident
            r[b + 6], r[b + 8] = (132, 124) if enemy <= ident < enemy + 6 else (100, 100)
            r[b + 10] = int(number // 16 % 2 == 1 and ident % 2 == 0)
        m, cpu = cpu_at(prg, r, 0x87e1)
        cpu.sp = 0xfd; m[0x1fe], m[0x1ff] = 255, 1
        for _ in range(20000):
            if cpu.pc == 0x200:
                break
            cpu.step()
        else:
            raise RuntimeError('Original flight defender callback exceeded instruction bound')
        require(m[0x600] <= cap, 'Original accumulated prefix exceeded side capacity')
        prefix = list(m.ram[0x601:0x601 + m[0x600]])
        coverage['accumulation-duplicate-prefixes'] += len(prefix) != len(set(prefix))
        commands.append(f'start {bytes(r).hex()}\naccumulate 137\n')
        add('accumulate', number, projected(m.ram))

    for number in range(sizes['race'] if 'race' in args.sections else 0):
        side = 0 if number % 20 < 10 else 11
        r = fixture(base, number, side, 1)
        distance = (0, 1, 5, 6, 32, 255)[number // 20 % 6]
        r[0x62b], r[0x43d] = distance, (0, 2, 6)[number % 3]
        r[0x5fc] = 255
        r[0x635], r[0x637], r[0x5fe] = 204, 172, 239
        for ident in FIELD_IDS:
            b = 0x300 + 12 * ident
            r[b + 6], r[b + 8], r[b + 10] = 52, 84, 0
        if number % 4 == 0:
            winner = (12 if side == 0 else 1) + (number + 3) % 10
            r[0x306 + 12 * winner], r[0x308 + 12 * winner] = 204, 172
        m, cpu = cpu_at(prg, r, 0xde96)
        rounds = 0
        for _ in range(500000):
            bank = m.bank_at(cpu.pc)
            if bank == 30 and cpu.pc == 0xdeb5:
                rounds += 1
            if bank == 30 and cpu.pc in (0xdf0d, 0xded4):
                break
            cpu.step()
        else:
            raise RuntimeError('Original free-pass race exceeded instruction bound')
        winner = m[0x441] if cpu.pc == 0xdf0d else -1
        commands.append(f'start {bytes(r).hex()}\nrace {distance}\nruntime-start {bytes(r).hex()}\n')
        add('race', number, [rounds, m[0x430], m[0x431], m[0x432], winner, *projected(m.ram)])
        coverage['race-winner' if winner != -1 else 'race-timeout'] += 1
        coverage['race-over-five-rounds'] += rounds > 5
        if winner == -1:
            until(m, cpu, {(26, 0x8c31)})
            runtime_step(number, m.ram, random_values=r[0xe2:0xe4])
        else:
            runtime_step(number, m.ram, duplicate=True, random_values=r[0xe2:0xe4])
        until(m, cpu, {(31, 0xe0df)})
        runtime_step(number, m.ram)
    (output / 'commands.txt').write_text(''.join(commands))
    (output / 'expected.json').write_text(json.dumps(dict(rows=expected, labels=labels, coverage=dict(coverage))))
    result = subprocess.run([str(args.exe.resolve()), str(args.pack.resolve())], input=''.join(commands),
                            capture_output=True, text=True, timeout=120)
    (output / 'native.log').write_text(result.stdout + result.stderr)
    require(result.returncode == 0, 'Native original pass driver failed: ' + result.stderr)
    actual = [list(map(int, row.split())) for row in result.stdout.splitlines()]
    require(len(actual) == len(expected), f'Native row count {len(actual)} != original checkpoints {len(expected)}')
    for index, (wanted, got) in enumerate(zip(expected, actual)):
        if wanted != got:
            differences = [(i, a, b) for i, (a, b) in enumerate(zip(wanted, got)) if a != b]
            mismatch = dict(checkpoint=index, label=labels[index], expected=wanted, actual=got, differences=differences)
            (output / 'mismatch.json').write_text(json.dumps(mismatch, indent=2))
            raise ValueError(f'Original mismatch at {labels[index]}, differing columns {differences[:8]}')
    atomic = coverage['native-random-rejection'] + coverage['native-resume-rejection']
    runtime_starts = sum(line.startswith('runtime-start ') for line in ''.join(commands).splitlines())
    report = dict(original_checkpoints=sum(not label['duplicate_native_comparison'] for label in labels),
                  native_rows=len(actual), native_comparisons=len(actual) - atomic,
                  pure_native_comparisons=len(actual) - coverage['strict-runtime'] - atomic,
                  strict_runtime_comparisons=coverage['strict-runtime'], coverage=dict(coverage),
                  native_atomic_rejections=atomic,
                  match_save_roundtrips=runtime_starts + coverage['strict-runtime'],
                  session_roundtrips=runtime_starts + coverage['strict-runtime'] + coverage['accumulate'] * 2,
                  native_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  content_pack_sha256=hashlib.sha256(args.pack.read_bytes()).hexdigest(),
                  ram_seed_sha256=hashlib.sha256(base).hexdigest(), rom_payload_sha256=PAYLOAD_SHA256,
                  scope=__doc__, sections=args.sections, chains=sum(sizes[s] for s in args.sections))
    (output / 'verification.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(report))


if __name__ == '__main__':
    main()
