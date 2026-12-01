#!/usr/bin/env python3
"""Compare general opponent area-shot session stages with controlled ROM CPU runs.

Inputs and reports are private. This does not model live NMI/audio/RNG. Result
presentations use explicit cooperative acknowledgements. The area loop keeps
shot power on result1; the ordinary field result1 subtraction is a distinct path.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import random
import subprocess

from py65.devices.mpu6502 import MPU
from trace_field_script import ObservedCartridge
from verify_action_strength import PAYLOAD_SHA256
from check_area_prefix_clock_original import observe as observe_prefix


def word(r, a):
    return r[a] | (r[a + 1] << 8)


def put_word(r, a, value):
    r[a:a + 2] = value.to_bytes(2, "little")


def cpu_at(prg, raw, address):
    m = ObservedCartridge(prg, raw, None, set())
    m.ram[:0x1a] = bytes(0x1a)
    for a, v in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50),
                 (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xeb), (0x24, 26), (0x25, 27)):
        m[a] = v
    m[0x23] = m[0x22] | 7
    m.select = m[0x23]
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = address, 0x50, c.UNUSED
    return m, c


def until(m, c, targets, limit=300000):
    waits = 0
    for _ in range(limit):
        bank = m.bank_at(c.pc)
        if (bank, c.pc) in targets:
            return bank, c.pc
        if c.pc < 0x8000:
            raise RuntimeError(f"Original area shot left PRG at {c.pc:04x}")
        if c.pc == 0xcaae:
            m[0x1b] |= 128
            m[0x515] = 0
            m[0x1c] = m[0x1e] = 128
            if m[0x498]:
                m[0x498] -= 1
            waits += 1
            if waits > 1500:
                raise RuntimeError("Original area shot exceeded acknowledgement bound")
        c.step()
    raise RuntimeError("Original area shot exceeded instruction bound")


def projection(r, phase, route, comparison=None):
    values = [phase, route, r[0x612], r[0x616], r[0x442], r[0x444], word(r, 0x61c),
              r[0x449], r[0x44a], word(r, 0x5f7), r[0x5f9], r[0x63e], r[0x615], r[0x62d],
              r[0x5ff], r[0x517], r[0x532], r[0x617], r[0x5fb], r[0x441], r[0x635], r[0x637],
              r[0x5fe], r[0xe2], r[0xe3]]
    for ident in range(22):
        b = 0x300 + ident * 12
        values.extend((r[b], r[b + 3], word(r, b + 1)))
    for ident in range(1, 22):
        if ident != 11:
            b = 0x300 + ident * 12
            values.extend((word(r, b + 5), word(r, b + 7), r[b + 9], r[b + 10]))
    for ident in (0, 11):
        b = 0x300 + ident * 12
        values.extend((r[b + 5], r[b + 6], r[b + 7], r[b + 10]))
    values.extend(word(r, 0x454 + i * 2) for i in range(11))
    values.extend((r[0x446], r[0x621]))
    values.extend(comparison or [0] * 9)
    return values


def comparison_at(m, score):
    return [word(m, 0x32), word(m, 0x43f), m[0x445], m[0x71], m[0x619], score,
            m[0x612], m[0x43e], int(bool(m[0x3a] & 128))]


def captured_comparison(raw, comp):
    # Persist the earlier comparison across original scratch-register reuse.
    r = bytearray(raw)
    put_word(r, 0x32, comp[0]); put_word(r, 0x43f, comp[1])
    r[0x445], r[0x71], r[0x619], r[0x612], r[0x43e] = comp[2], comp[3], comp[4], comp[6], comp[7]
    r[0x3a] = (r[0x3a] & 127) | (128 if comp[8] else 0)
    return r


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "exe", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    private_root = (Path(__file__).resolve().parents[1].parent / "Captain-Majid-analysis").resolve()
    if not args.out.resolve().is_relative_to(private_root):
        parser.error("RAM comparison outputs must stay in the private Captain-Majid-analysis directory")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(base) != 2048:
        parser.error("Expected verified original ROM and private 2048-byte captured RAM")
    args.out.mkdir(parents=True, exist_ok=True)
    prg, rng = rom[16:262160], random.Random(0x23008306)
    entries = []
    for number in range(400):
        r = bytearray(base)
        count = 1 + number % 4
        ids = rng.sample(range(11), count)
        if number < 100:
            ids[0] = 1 + number % 10
            ids = [ids[0]] + [i for i in ids[1:] if i != ids[0]]
            while len(ids) < count:
                ids.append(next(i for i in range(11) if i not in ids))
        r[0x600] = count
        r[0x601:0x606] = bytes(ids + [0] * (5 - count))
        r[0x606:0x60b] = bytes(5)
        actions = [4 if i == 0 else (3 if number < 300 else rng.choice((3, 5, 6))) for i in ids]
        r[0x60b:0x610] = bytes(actions + [255] * (4 - count) + [0])
        cursor = number % count
        r[0x616], r[0x612], r[0x617] = cursor, 0 if not cursor else number % 2, (128 if number % 7 == 0 else 0)
        r[0x441], r[0x5fb], r[0x43b], r[0x621] = 12 + number % 10, 11, 0, 1
        r[0x446] = (0, 5, 128, 255)[number % 4]
        r[0x43c], r[0x44e], r[0x61e] = 1 + number % 2, 1 + (number // 2) % 2, count
        r[0x517], r[0x532], r[0x5fd], r[0x444] = 64 if number % 2 else 0, 16, 1, number % 8
        r[0x2a], r[0x26] = 0, number % 4
        r[0xe2], r[0xe3] = rng.randrange(256), rng.randrange(256)
        if number < 16:
            r[0xe2] = r[0xe3] = (0, 15, 16, 64)[number % 4]
        r[0x635], r[0x637] = ((53, 132), (78, 95), (176, 96), (200, 159), (255, 255))[number % 5]
        r[0x5fe] = ((r[0x635] - 48) // 8) * 12 + (r[0x637] - 80) // 8 if 48 <= r[0x635] < 208 and 80 <= r[0x637] < 176 else 255
        put_word(r, 0x61c, (0, 1, 2, 4, 8, 64, 255, 65535)[number % 8])
        put_word(r, 0x5f7, (0, 1, 3, 30, 449)[number % 5])
        r[0x5f9], r[0x63e], r[0x615], r[0x62d], r[0x5ff] = (0, 5, 100)[number % 3], 0, 64, 1, 0
        for ident in ids:
            if ident:
                b = 0x300 + ident * 12
                r[b], r[b + 3] = 1 + number % 34, number % 16
                put_word(r, b + 1, (0, 1, 8, 9, 79, 80, 81, 400, 65535)[number % 9])
        r[0x300 + 12 * r[0x441]] = (0, 1, 7, 21, 23, 32, 34)[number % 7]
        entries.append(r)

    # Guarantee all raw result classes instead of trusting random case coverage.
    pinned = []
    for power, first, second in ((16, 64, 64), (8, 64, 64), (4, 64, 64), (0, 64, 64), (8, 0, 0)):
        r = bytearray(entries[0]); r[0x600] = r[0x61e] = 1
        r[0x601:0x606] = bytes((1, 0, 0, 0, 0)); r[0x60b:0x610] = bytes((3, 255, 255, 255, 0))
        r[0x606:0x60b] = bytes(5); r[0x616] = r[0x612] = r[0x617] = 0
        r[0x30c:0x310] = bytes((4, 144, 1, 0)); r[0xe2], r[0xe3] = first, second
        r[0x43c] = r[0x44e] = 1; put_word(r, 0x61c, power); put_word(r, 0x5f7, 20)
        r[0x5f9], r[0x635], r[0x637] = 0, 53, 132
        r[0x5fe] = 6
        pinned.append(r)
    entries = pinned + entries

    inputs, expected, labels = [], [], []
    coverage = Counter()
    def add(mode, raw, final, phase, route=-1, comp=None, number=0):
        source = captured_comparison(raw, comp) if comp and mode in ("clock", "finish") else raw
        inputs.append(f"{mode} {comp[5] if comp else 0} {final[0x517] if mode == 'finish' else 0} {final[0x532] if mode == 'finish' else 0} {bytes(source).hex()}\n")
        expected.append(projection(final, phase, route, None if mode == "finish" and phase != 89 else comp))
        labels.append({"mode": mode, "case": number, "phase": phase, "result": final[0x612], "route": route})
        coverage[mode] += 1

    for number, raw in enumerate(entries):
        m, c = cpu_at(prg, raw, 0x8301)
        stop = until(m, c, {(26, 0x8382), (26, 0x83a2)})
        if stop[1] == 0x83a2:
            until(m, c, {(26, 0x83ce), (26, 0x83d1)})
            final = bytes(m.ram[:2048])
            add("step", raw, final, 88 if final[0x616] == final[0x600] else 87, number=number)
            coverage["skipped"] += 1
            continue
        score = c.a
        until(m, c, {(26, 0x8385)})
        compared = bytes(m.ram[:2048]); comp = comparison_at(m, score)
        add("step", raw, compared, 82, comp=comp, number=number)
        coverage[f"result{comp[6]}"] += 1
        coverage["weakened"] += comp[8]
        if number >= 160:
            continue
        boundary = until(m, c, {(26, 0x8399), (30, 0xd214), (30, 0xda98)})
        after_clock = bytes(m.ram[:2048]); phase = 83 if boundary[1] == 0x8399 else 84 if boundary[1] == 0xd214 else 85
        add("clock", compared, after_clock, phase, comp=comp, number=number)
        coverage[f"contact_phase{phase}"] += 1
        if phase != 83 or number >= 80:
            continue
        until(m, c, {(26, 0x83ce), (26, 0x83d1), (26, 0x83d4)})
        final = bytes(m.ram[:2048])
        result = comp[6]
        phase = 89 if result >= 2 else 88 if final[0x616] == final[0x600] else 87
        route = {2: 1, 3: 4, 4: 5}.get(result, -1)
        add("finish", after_clock, final, phase, route, comp, number)

    for number in range(90):
        raw = bytearray(entries[number])
        raw[0x616] = raw[0x600]; raw[0x612] = number % 2
        final, boundary = observe_prefix(prg, raw)
        add("prefix", raw, final, 90 + boundary, number=number)
        coverage[f"prefix_phase{90 + boundary}"] += 1
        raw[0x5ff] = 0
        m, c = cpu_at(prg, raw, 0x8408)
        until(m, c, {(26, 0x840b)})
        add("reward", raw, bytes(m.ram[:2048]), 93, number=number)

    (args.out / "inputs.tsv").write_text("".join(inputs))
    (args.out / "expected.json").write_text(json.dumps(expected))
    process = subprocess.run([str(args.exe.resolve()), "--opponent-area-shot-session", str(args.pack.resolve())],
                             input="".join(inputs), text=True, capture_output=True, timeout=120)
    (args.out / "native.stderr").write_text(process.stderr)
    (args.out / "native.stdout").write_text(process.stdout)
    if process.returncode:
        raise RuntimeError(f"Native stage failed after {len(process.stdout.splitlines())} outputs: {process.stderr}")
    actual = [list(map(int, row.split())) for row in process.stdout.splitlines()]
    if len(actual) != len(expected):
        raise RuntimeError(f"Native comparison count {len(actual)} differs from {len(expected)}")
    for index, (got, wanted) in enumerate(zip(actual, expected)):
        if got != wanted:
            differences = [(i, x, y) for i, (x, y) in enumerate(zip(got, wanted)) if x != y]
            (args.out / "failure.json").write_text(json.dumps({"index": index, "case": labels[index], "differences": differences, "actual_count": len(got), "expected_count": len(wanted)}, indent=2))
            raise RuntimeError(f"Original comparison {index} {labels[index]} differs: {differences[:16]}")
    if not all(coverage[f"result{i}"] for i in range(5)) or not coverage["skipped"] or not coverage["weakened"]:
        raise RuntimeError(f"Missing required contact coverage: {coverage}")
    report = {"comparisons": len(expected), "coverage": dict(coverage), "cases": labels,
              "scope": "Controlled original CPU, supplied frozen RNG, explicit cooperative presentation acknowledgement; terminal entries retained, no live scheduler or complete match.",
              "corrections": "Area postcompare is unconditional; area result1 preserves power/effect. Attacker XP is once after the prefix/movement. Field result1 subtraction/clamp is separate.",
              "unsupported": "Keeper actions other than4; field actions other than3/5/6; post-terminal ball flight/recovery/restart presentation."}
    (args.out / "verification.json").write_text(json.dumps(report, indent=2))
    print(f"{len(expected)} controlled original area-shot session boundaries matched; coverage {dict(coverage)}")


if __name__ == "__main__":
    main()
