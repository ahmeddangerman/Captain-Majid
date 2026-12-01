#!/usr/bin/env python3
"""Compare general opening fixtures and special-move rules with original CPU.

All input RAM is constructed, and all ROM-derived packs/reports stay outside
the checkout. Numeric initialization and $DAE9..$DAF5 execute original code;
opening displays, live scheduler/NMI/audio, and subsequent play are excluded.
"""
import argparse
from collections import Counter
import hashlib
from itertools import product
import json
from pathlib import Path
import subprocess

from py65.devices.mpu6502 import MPU
from trace_field_script import ObservedCartridge
from reference_identity import PAYLOAD_SHA256
from export_shot_content import export_data
from check_opponent_area_shot_session_original import word, put_word


def memory(prg, banks=(28, 29)):
    m = ObservedCartridge(prg, bytes(2048), None, set())
    m.registers[6:8] = banks
    m[0x24], m[0x25], m[0x23] = *banks, 7
    m.select = 7
    return m


def call(m, address, *, a=0, x=0, y=0, limit=30000):
    c = MPU(memory=m)
    m[0x1fe], m[0x1ff] = 255, 1
    c.pc, c.sp, c.p, c.a, c.x, c.y = address, 0xfd, c.UNUSED, a, x, y
    run_until(m, c, 0x200, limit)
    return c


def run_until(m, c, target, limit=30000):
    for count in range(limit):
        if c.pc == target:
            return count
        if c.pc < 0x8000:
            raise RuntimeError(f'Original CPU left PRG at ${c.pc:04x}')
        c.step()
    raise RuntimeError(f'Original CPU limit at bank{m.bank_at(c.pc)}:${c.pc:04x}')


def projection(r):
    result = [word(r, 0x5f7), r[0x5f9], r[0x63e], r[0x5fb], r[0x441],
              r[0x635], r[0x637], r[0x5fe], r[0x5ff], r[0x600], r[0x62a],
              r[0x28], r[0x29], r[0x629], r[0x2a], r[0x26], *r[0x2c:0x30]]
    for ident in range(22):
        base = 0x300 + ident * 12
        result.extend((r[base], r[base + 3], word(r, base + 1)))
    for ident in (*range(1, 11), *range(12, 22)):
        base = 0x300 + ident * 12
        result.extend((word(r, base + 5), word(r, base + 7), r[base + 9], r[base + 10]))
    for ident in (0, 11):
        base = 0x300 + ident * 12
        result.extend(r[base + offset] for offset in (5, 6, 7, 10, 8))
    return result


def opening(prg, campaign, stage, side, level):
    m = memory(prg)
    m[0x26], m[0x2a], m[0x2b] = stage, campaign, stage + 3
    m[0x2c], m[0x2d] = (stage + campaign) % 4, campaign
    for ident in range(22):
        base = 0x300 + ident * 12
        m[base] = (ident + stage + campaign) % 34 + 1 if ident < 11 else 0
        m[base + 3] = (level + ident * 3) % 128
    # Real team initialization selects the original team pointer, away stars
    # and shape. Home lineup/levels and campaign are explicitly supplied.
    call(m, 0x8b22)
    team_pointer = word(m.ram, 0x38)
    team = [m[team_pointer + i] for i in range(max(m[0x818e:0x8199]) + 1)]
    specs = [(m[0x300 + i * 12], m[0x303 + i * 12]) for i in range(22)]
    # $CE08 invokes the actual bank28 maximum-stamina loader and restores banks.
    for ident in range(22):
        call(m, 0xce08, a=ident, x=0)
        put_word(m.ram, 0x301 + ident * 12, word(m.ram, 0x32))
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0xd128, 0xfd, c.UNUSED
    run_until(m, c, 0xdaaa)
    # Opening side is an explicit fixture input. The original $DB4B naturally
    # forces team3 home; all other teams select from random bit7. Both supplied
    # sides are valid inputs to the same formation routine, including team3.
    m[0x5fb], m[0x441] = side, side
    m[0x469] = 1
    factory = projection(m.ram)
    c.pc, c.sp, c.p = 0xdae9, 0xfd, c.UNUSED
    run_until(m, c, 0xdaf5)
    placed = projection(m.ram)
    line = ['opening', campaign, stage, factory[0], side, *m[0x2c:0x30], len(team), *team]
    for spec in specs:
        line.extend(spec)
    return line, (factory, placed)


def cost_cases(prg):
    stats = memory(prg)
    # Actual attack/defense table records, plus flags that must not enter the
    # 10-bit cost. The CPU executes the original table-load instructions on
    # controlled RAM records so every high-byte flag pattern is exercised.
    records = set()
    for table in (0x9460, 0x9554):
        pointers = [word(stats, table + 2 * i) for i in range(6)]
        if table == 0x9554:
            pointers[-1] = 0x959e
        for start, end in zip(pointers, pointers[1:]):
            for address in range(start, end, 4):
                records.add((stats[address + 2], stats[address + 3]))
    records.update((lo, hi) for lo in (0, 1, 127, 128, 255) for hi in range(256))
    cpu_memory = memory(prg, (26, 27))
    rows, expected = [], []
    for low, high in sorted(records):
        # $81E8..$81F6 are the actual attack table cost loader, indexed through
        # a controlled RAM pointer; no replacement instructions are supplied.
        stats[0x32], stats[0x33] = 0, 5
        stats[0x502], stats[0x503] = low, high
        c = MPU(memory=stats)
        c.pc, c.y, c.p = 0x81e8, 1, c.UNUSED
        run_until(stats, c, 0x81f6)
        raw = word(stats, 0x43f)
        # Rotate contexts so table flags all execute and each exemption edge
        # is also covered by the explicit Cartesian group below.
        contexts = ((32, 0, 0, 2, 0), (32, 0, 0, 3, 0), (32, 11, 0, 3, 0), (31, 0, 0, 3, 0))
        for typ, side, action, subtype, defense in contexts:
            for stamina in (max(raw - 1, 0), raw, 32768):
                rows.append(['cost', low, high, typ, side, action, subtype, defense, stamina])
                expected.append(cost_result(cpu_memory, raw, typ, side, action, subtype, defense, stamina))
    for typ, side, action, subtype, defense in product((31, 32, 33), (0, 11), (0, 1, 2, 3), (0, 2, 3, 63, 64, 128, 192, 255), (0, 1)):
        for raw, stamina in ((0, 0), (1, 0), (81, 80), (81, 81), (1023, 1534), (1023, 32768)):
            rows.append(['cost', raw & 255, raw >> 8, typ, side, action, subtype, defense, stamina])
            expected.append(cost_result(cpu_memory, raw, typ, side, action, subtype, defense, stamina))
    return rows, expected


def cost_result(m, raw, typ, side, action, subtype, defense, stamina):
    m[0x34], m[0x35] = 0, 3
    m[0x300] = typ
    put_word(m.ram, 0x301, stamina)
    put_word(m.ram, 0x43f, raw)
    m[0x5fb], m[0x43b], m[0x43c] = side, action, subtype
    # For defense metadata the API explicitly disallows the attack-only
    # exemption. The actual energy primitive receives a non-shot context.
    if defense:
        m[0x43b] = 1
    call(m, 0x8ffb)
    effective = word(m.ram, 0x43f)
    # $D76B is the original raw-cost subtraction used by both chooser paths.
    put_word(m.ram, 0x301, stamina)
    put_word(m.ram, 0x43f, raw)
    c = call(m, 0xd76b)
    affordable = int(not bool(c.p & c.NEGATIVE) or (defense and subtype == 0))
    return [raw, effective, affordable]


def catalog_cases(prg):
    m = memory(prg)
    rows, expected = [], []
    # Exercise the original list parser $8C46..$8C7E on controlled option
    # records using the simple unconditional $8CC7 append path (subtypes3/5).
    # No unsupported teammate/story condition is inferred from these records.
    options = [(3, 0), (5, 1), (5, 2), (3, 2)]
    for typ, variant, action, stamina in product((1, 32), range(3), (0, 1, 3), (0, 79, 80, 300)):
        pointer = word(m, 0x9460 + action * 2)
        count = (word(m, 0x9460 + (action + 1) * 2) - pointer) // 4
        available_options = [(subtype, context) for subtype, context in options if subtype < count]
        # The original parser's context test is ==0/1/2, terminated by3.
        encoded = [subtype * 4 + context for subtype, context in available_options] + [3]
        m[0x500:0x500 + len(encoded)] = encoded
        m[0x48], m[0x49], m[0x430], m[0x46], m[0x44e] = 0, 5, 0, 0, variant
        call(m, 0x8c4a)
        selected = list(m.ram[0x431:0x431 + m[0x430]])
        rules = [(subtype, context + 1) for subtype, context in available_options]
        row = ['catalog', typ, action, variant, 0, stamina, len(rules), 3]
        for rule in rules:
            row.extend(rule)
        result = [len(selected) + 1]
        for subtype in [0, *selected]:
            offset = pointer + 4 * subtype
            raw = m[offset + 2] | (m[offset + 3] & 3) << 8
            em = memory(prg, (26, 27))
            _, effective, affordable = cost_result(em, raw, typ, 0, action, subtype, 0, stamina)
            # $D717 permits exhausted ordinary non-shot/non-action3 choices.
            if subtype == 0 and action not in (0, 3):
                affordable = 1
            result.extend((subtype, raw, effective, affordable))
        rows.append(row)
        expected.append(result)
    return rows, expected


def compare(executable, pack, rows, expected, label, out):
    payload = ''.join(' '.join(map(str, row)) + '\n' for row in rows)
    result = subprocess.run([str(executable.resolve()), str(pack.resolve())], input=payload,
                            text=True, capture_output=True, timeout=120, check=True)
    actual = [list(map(int, line.split())) for line in result.stdout.splitlines()]
    if len(actual) != len(expected):
        raise RuntimeError(f'{label}: output counts {len(actual)} != {len(expected)}')
    for i, (wanted, got) in enumerate(zip(expected, actual)):
        if wanted != got:
            (out / f'{label}-mismatch.json').write_text(json.dumps({'index': i, 'expected': wanted, 'actual': got}, indent=2))
            raise RuntimeError(f'{label} mismatch at row{i}: {[(n, a, b) for n, (a, b) in enumerate(zip(wanted, got)) if a != b][:20]}')
    print(f'{label}: {len(expected)} original CPU/native comparisons matched', flush=True)
    return len(expected)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ('rom', 'executable', 'output-dir'):
        p.add_argument('--' + arg, type=Path, required=True)
    a = p.parse_args()
    rom = a.rom.read_bytes()
    if len(rom) != 393232 or rom[:4] != b'NES\x1a' or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        p.error('Expected the approved Japanese ROM')
    out = a.output_dir.resolve()
    analysis_root = (Path(__file__).resolve().parents[1].parent / 'Captain-Majid-analysis').resolve()
    if out == analysis_root or not out.is_relative_to(analysis_root):
        p.error('ROM-derived output must be a new descendant of ../Captain-Majid-analysis')
    out.mkdir(parents=True, exist_ok=False)
    pack = out / 'opening-private.cmjpack'
    pack.write_bytes(export_data(rom, team_id=3, include_first_match=True))
    prg = rom[16:262160]
    rows, expected = [], []
    clocks = Counter()
    for campaign, stage, side, level in product(range(3), range(34), (0, 11), (0, 37, 127)):
        row, states = opening(prg, campaign, stage, side, level)
        rows.append(row)
        expected.extend(states)
        clocks[states[0][0]] += 1
    counts = {'opening_boundaries': compare(a.executable, pack, rows, expected, 'opening', out)}
    rows, expected = cost_cases(prg)
    counts['special_costs'] = compare(a.executable, pack, rows, expected, 'special-costs', out)
    rows, expected = catalog_cases(prg)
    counts['ball_contexts'] = compare(a.executable, pack, rows, expected, 'ball-contexts', out)
    report = {'counts': counts, 'opening_clocks': dict(clocks), 'scope': __doc__,
              'opening_fixtures': 3 * 34 * 2 * 3,
              'limits': 'Constructed lineups/levels and explicit opening side; team3 naturally forces home. '
                        'Controlled simple unconditional move catalogs, not complete conditional ROM catalogs. '
                        'No display, live NMI/audio, chooser presentation, or completed match.'}
    (out / 'verification.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(counts))


if __name__ == '__main__':
    main()
