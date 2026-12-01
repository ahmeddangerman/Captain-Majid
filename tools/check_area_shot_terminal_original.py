#!/usr/bin/env python3
"""Compare normal opponent area-shot terminal handlers with the original CPU."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from check_opponent_area_shot_session_original import (
    captured_comparison, comparison_at, cpu_at, put_word, until, word,
)
from verify_action_strength import PAYLOAD_SHA256


DEFLECTION = (30, 0xDE96)
RACE_WINNER = (30, 0xDF0D)
RACE_TIMEOUT = (30, 0xDED4)
RECOVERY_POLL = (26, 0x8BEB)
RECOVERED = (26, 0x8C31)
RESTARTS = {(26, 0x911C): 0, (26, 0x92EE): 1, (26, 0x955E): 2}
FIELD_IDS = (*range(1, 11), *range(12, 22))


def cell(x, y):
    return (x - 48) // 8 * 12 + (y - 80) // 8 if 48 <= x < 208 and 80 <= y < 176 else 255


def projection(raw, phase, outcome=-1, music=False, script=0, race=None, distance=0):
    values = [phase, outcome, int(music), script, distance, *(race or (0, 0, 0))]
    values.extend(raw[a] for a in (0x5FB, 0x441, 0x635, 0x637, 0x5FE, 0x5FF, 0xE2, 0xE3,
                                    0x600, 0x62A, 0x634, 0x636, 0x61B, 0x2C, 0x2D, 0x2E, 0x2F))
    for ident in range(22):
        at = 0x300 + 12 * ident
        values.extend((raw[at], raw[at + 3], word(raw, at + 1)))
    for ident in FIELD_IDS:
        at = 0x300 + 12 * ident
        values.extend((word(raw, at + 5), word(raw, at + 7), raw[at + 9], raw[at + 10]))
    for ident in (0, 11):
        at = 0x300 + 12 * ident
        values.extend(raw[at + offset] for offset in (5, 6, 7, 10))
    values.extend((word(raw, 0x5F7), raw[0x5F9], raw[0x63E], raw[0x615], raw[0x62D],
                   raw[0x449], raw[0x44A], raw[0x2A], raw[0x26]))
    values.extend(word(raw, 0x454 + i * 2) for i in range(11))
    values.extend(raw[a] for a in (0x442, 0x43C, 0x44C, 0x44E, 0x446, 0x62C,
                                    0x614, 0x517, 0x5FD, 0x617, 0x8E, 0x532))
    values.append(word(raw, 0x642))
    values.extend(raw[a] for a in (0x613, 0x618, 0x44B, *range(0x601, 0x606),
                                    0x43B, 0x621, 0x61E, 0x61F, 0x628, 0x444, 0x443))
    values.extend((word(raw, 0x61C), raw[0x616], raw[0x612]))
    return values


def seed_contact(prg, base, number, result, ball, randomness, elapsed, race_target=None):
    defender = 1 + number % 10
    attacker = 12 + number // 2 % 10
    ids = [defender, 0, (defender % 10) + 1, ((defender + 1) % 10) + 1][:1 + number % 4]
    choices = [3, 4, 5, 6][:len(ids)]
    # A prior slot explicitly skipped by the original area loop is possible.
    cursor = number % len(ids)
    ids[0], ids[cursor] = ids[cursor], ids[0]
    choices[0], choices[cursor] = choices[cursor], choices[0]
    raw = bytearray(base)
    raw[0x600] = raw[0x61E] = len(ids)
    raw[0x601:0x606] = bytes(ids + [0] * (5 - len(ids)))
    raw[0x606:0x60B] = bytes(5)
    raw[0x60B:0x60F] = bytes(choices + [255] * (4 - len(choices)))
    raw[0x616] = cursor
    raw[0x617] = 128 if number % 3 else 0
    raw[0x441], raw[0x5FB], raw[0x43B], raw[0x621] = attacker, 11, 0, 1
    raw[0x43C], raw[0x44E], raw[0x446] = 1 + number % 2, 1 + number // 2 % 2, (0, 4, 5, 255)[number % 4]
    raw[0x44C] = 128 if attacker == 20 else 0
    raw[0x5FD] = 1 + number // 3 % 10
    raw[0x517] = 64 if number % 2 else 0
    raw[0x61B] = (number // 3) % 2
    raw[0x26], raw[0x2A] = (0, 9, 10, 15)[number % 4], 0
    raw[0xE2] = raw[0xE3] = 0
    raw[0x5F9] = 0
    raw[0x62A] = 0
    raw[0x5FF] = 0
    put_word(raw, 0x5F7, (2, 3, 20, 449)[number % 4])
    raw[0x635], raw[0x637] = ball
    raw[0x5FE] = cell(*ball)
    raw[0x634], raw[0x636] = (number * 19 + 2) % 256, (number * 57 + 1) % 256
    raw[0x300 + 12 * defender:0x304 + 12 * defender] = bytes((4, 144, 1, 0))
    raw[0x300 + 12 * attacker] = 4
    if number % 5 == 0:
        raw[0x454:0x46A] = bytes(255 for _ in range(22))
    if race_target:
        tx, ty = race_target
        for ident in FIELD_IDS:
            at = 0x300 + 12 * ident
            raw[at + 6], raw[at + 8] = 196 if tx < 128 else 60, 164 if ty < 128 else 90
            raw[at + 10] = 0
        if number % 3:
            # The original will pick a candidate already in the target cell.
            winner_range = range(1, 11) if number % 3 == 1 else range(12, 22)
            winner = next(ident for ident in winner_range if ident not in (defender, attacker))
            raw[0x306 + 12 * winner], raw[0x308 + 12 * winner] = tx, ty
    put_word(raw, 0x61C, 2 if result == 2 else 0)
    memory, cpu = cpu_at(prg, raw, 0x8301)
    until(memory, cpu, {(26, 0x8382)})
    score = cpu.a
    until(memory, cpu, {(26, 0x8385)})
    comparison = comparison_at(memory, score)
    if comparison[6] != result:
        raise RuntimeError(f"Case {number}: original produced result {comparison[6]}, expected {result}")
    until(memory, cpu, {(26, 0x83F5)})
    # Explicit controlled input at the post-contact boundary. The comparison
    # above used its own randomness. No live NMI or elapsed frame is inferred.
    memory[0xE2], memory[0xE3] = randomness
    memory[0x5FF] = elapsed
    return memory, cpu, captured_comparison(memory.ram[:2048], comparison), score


def observe(memory, cpu, result):
    rows, coverage = [], []
    facing = motion = 0
    wait_for = lambda targets: until(memory, cpu, targets)
    if result == 2:
        wait_for({(26, 0x8BDF)})
        rows.append(projection(memory, 94, 2))
        coverage.append("result2_dispatch")
    else:
        wait_for({(30, 0xC630)})
        rows.append(projection(memory, 29, 3))
        coverage.append("result3_dispatch")
        wait_for({(30, 0xD093)})
        wait_for({(31, 0xE685)})
        task = cpu.a
        wait_for({DEFLECTION})
        if memory[0x638] != memory[0x5FE]:
            raise RuntimeError("Deflection destination differs from the ball cell")
        distance = memory[0x62B]
        rows.append(projection(memory, 33, music=True, script=task, distance=distance))
        coverage.append("deflection")
        site = wait_for({RACE_WINNER, RACE_TIMEOUT})
        race = tuple(memory[a] for a in (0x430, 0x431, 0x432))
        if site == RACE_WINNER:
            script = memory[0x100 + cpu.sp + 1]
            rows.append(projection(memory, 34, music=memory[0x5FB] != 0, script=script, race=race, distance=distance))
            coverage.append("away_race_winner" if memory[0x5FB] == 11 else "home_race_winner")
            return rows, coverage, facing, motion
        rows.append(projection(memory, 35, script=cpu.a, race=race, distance=distance))
        # DED4's first instruction supplies the timeout script, so capture A at its call.
        wait_for({(30, 0xDED6)})
        rows[-1][3] = cpu.a
        coverage.append("race_timeout")
        wait_for({(26, 0x8BE5)})
        facing, motion = memory[0x517], memory[0x532]
        rows.append(projection(memory, 36, race=race, distance=distance))
        coverage.append("timeout_recovery_entry")
    initial_side = memory[0x5FB]
    site = wait_for({RECOVERY_POLL, *RESTARTS})
    if site in RESTARTS:
        rows.append(projection(memory, 32, RESTARTS[site]))
        coverage.append({0: "throw_in", 1: "corner", 2: "goal_kick"}[RESTARTS[site]])
    else:
        direct_capture = bool(cpu.p & cpu.CARRY)
        wait_for({RECOVERED})
        switched = memory[0x5FB] != initial_side
        rows.append(projection(memory, 95 if result == 2 else 37, 3 if direct_capture else -1, switched,
                               race=race if result == 3 else None, distance=distance if result == 3 else 0))
        coverage.append(("result2" if result == 2 else "result3") + "_recovered_owner")
        coverage.append("action5_capture" if direct_capture else "nearest_recovery")
    return rows, coverage, facing, motion


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("rom", "ram", "pack", "exe", "out"):
        parser.add_argument("--" + option, type=Path, required=True)
    args = parser.parse_args()
    tools = Path(__file__).resolve().parent
    private = (tools.parent.parent / "Captain-Majid-analysis").resolve()
    out = args.out.resolve()
    if out == private or not out.is_relative_to(private):
        parser.error("Comparison inputs and reports must stay in private Captain-Majid-analysis")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(base) != 2048:
        parser.error("Expected verified Japanese ROM and 2048-byte captured RAM")
    out.mkdir(parents=True, exist_ok=False)
    clearance = out / "clearance.cmjclearance"
    race = out / "race.cmjrace"
    subprocess.run([sys.executable, tools / "export_capture_clearance.py", args.rom, clearance], check=True)
    subprocess.run([sys.executable, tools / "export_clearance_race.py", args.rom, race], check=True)
    targets = [tuple(map(int, line.split())) for line in clearance.read_text().splitlines()[:-1]]
    prg = rom[16:262160]

    cases = []
    jitters = (0, 1, 2, 3, 128, 129, 130, 131)
    for index in range(64):
        x, y = ((120, 121), (51, 100), (202, 142), (120, 81), (120, 172), (198, 169), (61, 94), (150, 127))[index % 8]
        cases.append((2, (x, y), (jitters[index % 8], jitters[index // 8]), index % 3, None))
    # Explicitly target all three exterior routes and the end-line priority
    # when both axes cross, with field movement held at elapsed zero.
    for ball, random_pair in (((49, 100), (0, 129)), ((205, 100), (0, 1)), ((90, 81), (129, 0)),
                              ((90, 175), (1, 0)), ((49, 81), (129, 129)), ((205, 175), (1, 1))):
        cases.append((2, ball, random_pair, 0, None))
    for quadrant, ball in enumerate(((65, 102), (189, 102), (65, 153), (189, 153))):
        for index, (x, y) in enumerate(targets):
            target = (x ^ (255 if quadrant & 1 else 0), y ^ (255 if quadrant & 2 else 0))
            cases.append((3, ball, (index, (index * 31 + quadrant) % 256), 0, target))
    for number in range(16):
        cases.append((3, (56 + number * 9, 88 + number * 5), (number * 17, 255 - number), 1 + number % 3, None))

    inputs, expected, marks, coverage = [], [], [], Counter()
    for number, (result, ball, randomness, elapsed, target) in enumerate(cases):
        memory, cpu, source, score = seed_contact(prg, base, number, result, ball, randomness, elapsed, target)
        rows, labels, facing, motion = observe(memory, cpu, result)
        inputs.append(f"{score} {facing} {motion} {source.hex()}\n")
        expected.extend(rows)
        marks.extend({"case": number, "phase": row[0], "result": result, "ball": ball,
                      "randomness": randomness, "elapsed": elapsed} for row in rows)
        coverage.update(labels)
        coverage["special_owner_cleanup"] += result == 2 and bool(source[0x44C] & 128) and source[0x441] == 20
    (out / "inputs.tsv").write_text("".join(inputs))
    (out / "expected.json").write_text(json.dumps(expected))
    run = subprocess.run([args.exe.resolve(), args.pack.resolve(), clearance, race], input="".join(inputs),
                         capture_output=True, text=True, timeout=120)
    (out / "native.stdout").write_text(run.stdout)
    (out / "native.stderr").write_text(run.stderr)
    actual = [list(map(int, row.split())) for row in run.stdout.splitlines()]
    for index, (got, want) in enumerate(zip(actual, expected)):
        if got != want:
            differences = [(field, a, b) for field, (a, b) in enumerate(zip(got, want)) if a != b]
            raise RuntimeError(f"{marks[index]}: original differs (index, native, original): {differences[:24]}")
    if run.returncode or len(actual) != len(expected):
        raise RuntimeError(f"Native terminal driver emitted {len(actual)} of {len(expected)} rows: {run.stderr}")
    required = ("throw_in", "corner", "goal_kick", "result2_recovered_owner", "result3_recovered_owner",
                "race_timeout", "home_race_winner", "away_race_winner", "action5_capture", "special_owner_cleanup")
    if any(not coverage[name] for name in required):
        raise RuntimeError(f"Missing terminal branch coverage: {dict(coverage)}")
    (out / "verification.json").write_text(json.dumps({"cases": len(cases), "comparisons": len(expected),
        "coverage": coverage, "boundaries": marks,
        "scope": "Original 8301 comparison and contact clock through 83F5, then controlled elapsed/random inputs. "
                 "Contiguous original terminal movement, handler, contest, stationary recovery and restart routing. "
                 "Cooperative acknowledgements omit live timing, RNG, NMI, audio, rendering and restart scripts."}, indent=2))
    print(f"{len(expected)} original matches across {len(cases)} terminal cases: {dict(coverage)}")


if __name__ == "__main__":
    main()
