#!/usr/bin/env python3
"""Compare original period dispatch, restart, and saved field state with C++.

Inputs are controlled mutations of a private Japanese CPU capture. The full
route acknowledges waits and interval menu input. It does not emulate NMI, PPU,
sound, hardware timing, or shootout kicks. All generated evidence stays private.
"""

import argparse
from collections import Counter
import hashlib
from itertools import product
import json
from pathlib import Path
import subprocess

from py65.devices.mpu6502 import MPU

from export_field_state import export_state
from export_phase_session import export_session
from trace_period_restart_original import PeriodCartridge
from verify_action_strength import PAYLOAD_SHA256


def word(raw, address):
    return raw[address] | raw[address + 1] << 8


def memory_at(prg, raw, bank_pair):
    memory = PeriodCartridge(prg, raw, None, set())
    memory[0x22], memory[0x23], memory[0x24], memory[0x25] = 0, 7, *bank_pair
    memory.select = 7
    memory.registers[6:8] = bank_pair
    return memory


def cpu_at(memory, pc):
    cpu = MPU(memory=memory)
    cpu.pc, cpu.sp, cpu.p = pc, 0x50, cpu.UNUSED
    return cpu


def branch_result(pc, raw):
    home, away = raw[0x28:0x2a]
    outcome = 0 if home > away else 1 if home < away else 2
    if pc == 0x8206:
        return 2, -1, 0, 0, 0, outcome, 0, -1
    if pc == 0x81e6:
        return 2, -1, 0, 0, 0, outcome, 1, -1
    if pc == 0x81d1:
        return 2, -1, 0, 0, 0, outcome, 3 if raw[0x26] == 33 else 2, -1
    raise ValueError(f'Unexpected original result branch ${pc:04x}')


def finish_result_addresses():
    return {(0, 0x8206), (0, 0x81e6), (0, 0x81d1)}


def trace_decision(prg, raw):
    # The scene launcher has already mapped bank 0 before this pure dispatcher.
    memory = memory_at(prg, raw, (0, 2))
    cpu = cpu_at(memory, 0x8000)
    for _ in range(200):
        boundary = (memory.bank_at(cpu.pc), cpu.pc)
        if boundary in finish_result_addresses():
            return branch_result(cpu.pc, memory.ram)
        if boundary == (30, 0xd022):
            return trace_numeric_kickoff(prg, raw, memory[0x27], memory[0x27])
        if boundary == (0, 0x8017):
            if memory[0x27] == 4:
                return 1, -1, 0, 0, 0, -1, -1, trace_penalty_first_side(prg, raw)
            return trace_numeric_kickoff(prg, raw, memory[0x27], 0)
        cpu.step()
    raise RuntimeError(f'Original dispatcher bound at ${cpu.pc:04x}')


def trace_numeric_kickoff(prg, raw, period, recovery):
    memory = memory_at(prg, raw, (26, 27))
    memory[0x27] = period
    cpu = cpu_at(memory, 0xd128)
    for _ in range(10_000):
        if (memory.bank_at(cpu.pc), cpu.pc) == (30, 0xdac7):
            return 0, period, word(memory.ram, 0x5f7), memory[0x5fb], recovery, -1, -1, -1
        cpu.step()
    raise RuntimeError(f'Original numeric restart bound at ${cpu.pc:04x}')


def trace_penalty_first_side(prg, raw):
    # Setup at $95E1 requires presentation. Trace the actual side decision
    # using the supplied random byte at the following $95F5 sample boundary.
    memory = memory_at(prg, raw, (26, 27))
    cpu = cpu_at(memory, 0x95f5)
    for _ in range(20):
        if cpu.pc == 0x9602:
            if memory[0x5fb] != memory[0x619]:
                raise RuntimeError('Original penalty shootout first-side writes differ')
            return memory[0x5fb]
        cpu.step()
    raise RuntimeError('Original penalty first-side bound')


def trace_period(prg, raw):
    memory = memory_at(prg, raw, (26, 27))
    memory.ram[:0x1a] = bytes(0x1a)
    for address, value in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
                           (5, 1), (6, 0x50), (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xeb)):
        memory[address] = value
    cpu = cpu_at(memory, 0xda98)
    points = {(30, 0xdaa0): 'display', (30, 0xc400): 'dispatch', (30, 0xd092): 'stamina',
              (30, 0xdaaa): 'restart', (30, 0xdae9): 'kickoff', (30, 0xdb1e): 'handoff',
              (26, 0x95f5): 'penalty_sample', (26, 0x9602): 'penalty_start'}
    states = {}
    waits = polls = 0
    for step in range(3_000_000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f'Original execution left PRG at ${cpu.pc:04x}')
        bank = memory.bank_at(cpu.pc)
        boundary = (bank, cpu.pc)
        if boundary in points:
            states.setdefault(points[boundary], bytes(memory.ram[:2048]))
        if boundary in finish_result_addresses():
            return branch_result(cpu.pc, memory.ram), states, waits, step, boundary
        if boundary == (26, 0x9602):
            return (1, -1, 0, 0, 0, -1, -1, memory[0x619]), states, waits, step, boundary
        if boundary == (30, 0xdb1e):
            kickoff = states['kickoff']
            recovered_period = kickoff[0x27] if 'stamina' in states else 0
            return (0, kickoff[0x27], word(kickoff, 0x5f7), kickoff[0x5fb], recovered_period,
                    -1, -1, -1), states, waits, step, boundary
        if cpu.pc == 0xcaae or boundary == (0, 0x9f04):
            memory[0x1b] |= 128
            memory[0x515] = 0
            memory[0x1c] = memory[0x1e] = 160
            if boundary == (0, 0x9f04):
                memory[0x4d] = memory[0x4e] = 0
                memory[0x628] = memory[0x629] = 0
            if memory[0x498]:
                memory[0x498] -= 1
            waits += 1
        if boundary == (0, 0x9bed) and memory[0x27] in (1, 2):
            polls += 1
            memory[0x1e] = 4 if polls % 2 else 128
        cpu.step()
    raise RuntimeError(f'Original full-route bound at bank {bank} ${cpu.pc:04x} after {waits} waits: {list(states)}')


def make_case(seed, period, stage, team, opening, score, variant):
    raw = bytearray(seed)
    raw[0x26:0x2a] = bytes((stage, period, *score))
    raw[0x2b], raw[0x44f], raw[0x5fb] = team, opening, (variant % 2) * 11
    raw[0x5f7:0x5fa] = bytes((0, 0, variant % 3))
    raw[0x5fe], raw[0x5ff], raw[0x600] = variant * 7 % 240, 3, 0
    raw[0x616], raw[0x61b], raw[0x62a] = 0, 0, 128 + variant % 4
    raw[0x441], raw[0x43b] = variant % 22, variant % 10
    raw[0x635], raw[0x637] = 52 + variant * 7 % 151, 84 + variant * 11 % 88
    raw[0x63e], raw[0x615], raw[0x62d] = 128, 64, 129
    raw[0x44b], raw[0x2f] = (128 if variant % 2 else 0), variant % 3
    raw[0xe2] = variant * 37 % 256
    # Both bytes at 0468/0469 are interval scratch, despite the engine's
    # legacy experience-slot alias. Vary the low byte so a partial reset fails.
    raw[0x468], raw[0x469] = 120, 1
    for player in range(22):
        record = 0x300 + 12 * player
        raw[record + 10] = (variant + player) % 7
        if player in (0, 11):
            raw[record + 7] = 17 + variant % 10
    if variant % 3 == 1:
        raw[0x300 + 12 * 3] = 32
    return raw


def projection(raw, *, include_area_result=False):
    session = export_session(raw, phase=4)
    result = session[11:258] + session[264:324] + bytes((raw[0x616], raw[0x61b]))
    return result + bytes((raw[0x612],)) if include_area_result else result


def write_values(path, rows):
    path.write_text(''.join(' '.join(str(value) for value in row) + '\n' for row in rows), encoding='ascii')


def check_projection(path, name, expected):
    (path / f'{name}.expected').write_bytes(expected)
    actual = (path / f'{name}.native').read_bytes()
    if actual != expected:
        differences = [(index, left, right) for index, (left, right) in enumerate(zip(actual, expected)) if left != right]
        raise RuntimeError(f'{path.name} {name}: native/original bytes differ {differences}; lengths {len(actual)}/{len(expected)}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'ram', 'pack', 'executable', 'output-dir'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    rom, seed = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error('Expected the approved Japanese ROM')
    if len(seed) != 2048:
        parser.error('Expected a 2048-byte original period-end RAM capture')
    out = args.output_dir.resolve()
    if out.is_relative_to(Path(__file__).resolve().parents[1]):
        parser.error('Original data and comparison outputs must stay outside the checkout')
    out.mkdir(parents=True, exist_ok=False)
    prg = rom[16:262160]
    scores = ((2, 1), (1, 2), (2, 2))
    rows, expected, traces = [], [], []
    for variant, (period, stage, score) in enumerate(product(range(4), range(34), scores)):
        name = f'branch-{variant:03}'
        team, opening = stage + 3, (variant % 2) * 11
        raw = make_case(seed, period, stage, team, opening, score, variant)
        result = trace_decision(prg, raw)
        rows.append((name, 0, period, stage, team, opening, *score, raw[0x629], raw[0x44b], raw[0xe2], -1))
        expected.append((name, *result))

    full_cases = [
        (0, 0, 3, 0, scores[0]), (0, 0, 3, 11, scores[1]), (0, 9, 12, 11, scores[2]),
        (0, 11, 14, 11, scores[0]), (0, 15, 18, 0, scores[2]), (0, 32, 35, 0, scores[1]),
        (1, 0, 3, 0, scores[0]), (1, 0, 3, 11, scores[1]), (1, 0, 3, 0, scores[2]),
        (1, 6, 9, 11, scores[2]), (1, 22, 25, 0, scores[2]), (1, 32, 35, 11, scores[2]),
        (2, 0, 3, 0, scores[0]), (2, 11, 14, 11, scores[1]), (2, 32, 35, 11, scores[2]),
        (3, 0, 3, 0, scores[0]), (3, 0, 3, 11, scores[1]), (3, 0, 3, 0, scores[2]),
        (3, 0, 3, 11, scores[2]), (3, 32, 35, 0, scores[2]),
    ]
    for variant, (period, stage, team, opening, score) in enumerate(full_cases):
        name = f'full-{variant:02}'
        raw = make_case(seed, period, stage, team, opening, score, variant)
        answer, states, waits, steps, boundary = trace_period(prg, raw)
        path = out / name
        path.mkdir()
        (path / 'input.cmjsession').write_bytes(export_session(raw, phase=4))
        for tag, checkpoint in states.items():
            (path / f'{tag}.bin').write_bytes(checkpoint)
        travel = word(states['kickoff'], 0x642) if 'kickoff' in states else -1
        penalty_random = states['penalty_sample'][0xe2] if 'penalty_sample' in states else -1
        rows.append((name, 1, period, stage, team, opening, *score, raw[0x629], raw[0x44b], penalty_random, travel))
        expected.append((name, *answer))
        traces.append((name, answer, states, waits, steps, boundary))

    write_values(out / 'cases.txt', rows)
    write_values(out / 'original.txt', expected)
    subprocess.run([str(args.executable.resolve()), '--original', str(args.pack.resolve()), str(out)], check=True, timeout=120)
    if (out / 'native.txt').read_text().splitlines() != (out / 'original.txt').read_text().splitlines():
        for actual, original in zip((out / 'native.txt').read_text().splitlines(), (out / 'original.txt').read_text().splitlines()):
            if actual != original:
                raise RuntimeError(f'Period decision mismatch: native {actual}, original {original}')
        raise RuntimeError('Period decision output count differs')

    counts = Counter(decisions=len(rows))
    for name, answer, states, _, _, _ in traces:
        path = out / name
        for checkpoint in ('display', 'dispatch'):
            check_projection(path, checkpoint, projection(states[checkpoint]))
            counts[checkpoint] += 1
        (decision,) = (path / 'decision.native').read_text().splitlines()
        if decision.split() != [str(value) for value in (name, *answer)]:
            raise RuntimeError(f'{name} session decision differs from original')
        counts['session_decision'] += 1
        if answer[0] == 0:
            original_stamina = states.get('stamina', states['restart'])
            stamina = bytes(original_stamina[0x301 + 12 * player + part] for player in range(11) for part in (0, 1))
            check_projection(path, 'stamina', stamina)
            check_projection(path, 'field', export_state(states['kickoff']))
            for checkpoint in ('restart', 'kickoff'):
                check_projection(path, checkpoint, projection(states[checkpoint], include_area_result=True))
            counts.update(('stamina', 'field', 'restart', 'kickoff'))

    report = dict(counts=counts, scope=__doc__, routes=[
        {'case': name, 'boundary': f'{bank}:${pc:04X}', 'host_waits': waits, 'instructions': steps}
        for name, _, _, waits, steps, (bank, pc) in traces])
    (out / 'verification.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f'{sum(counts.values())} original/native period comparisons match: {dict(counts)}')


if __name__ == '__main__':
    main()
