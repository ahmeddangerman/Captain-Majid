#!/usr/bin/env python3
"""Compare prepared normal opponent area-shot continuation with the original CPU.

Inputs are controlled private RAM observations. Presentation acknowledgement and
frozen frame inputs do not simulate the live scheduler, audio or RNG.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import random
import subprocess

from check_opponent_area_shot_session_original import cpu_at, projection, put_word, until, word
from verify_action_strength import PAYLOAD_SHA256


BANK_AREA = 26
BANK_DISPATCH = 30
BANK_FLIGHT = 31
ADDED_TIME = (BANK_DISPATCH, 0xD214)
PERIOD_END = (BANK_DISPATCH, 0xDA98)
APPROACH = (BANK_DISPATCH, 0xDCFD)
FLIGHT_SETUP = (BANK_DISPATCH, 0xDD08)
FLIGHT_FRAME = (BANK_FLIGHT, 0xE773)
FLIGHT_RETURN = (BANK_FLIGHT, 0xE7CF)
ARRIVAL = (BANK_FLIGHT, 0xE7CC)
CELL_CALLBACK = (BANK_FLIGHT, 0xE7B4)
KEEPER_ENTRY = (BANK_DISPATCH, 0xDD1C)
KEEPER_READY = (BANK_AREA, 0x8509)
KEEPER_STUNNED = (BANK_AREA, 0x8900)


def snapshot(memory):
    return bytes(memory.ram[:2048])


def state_projection(raw, phase):
    count = raw[0x600]
    if count > 4:
        raise RuntimeError("Unexpected defender count in original shot")
    active_ids = list(raw[0x601:0x601 + count]) + [0] * (5 - count)
    staged = [count, *active_ids, raw[0x62A], raw[0x43C], raw[0x44E], raw[0x62C]]
    staged.extend([raw[0x62B], raw[0x638], raw[0x61A], 0] if 46 <= phase <= 54 else [0] * 4)
    staged.extend([word(raw, 0x634), word(raw, 0x636), word(raw, 0x639), word(raw, 0x63B),
                   raw[0x62C], raw[0x61B]] if 47 <= phase <= 54 else [0] * 6)
    return staged + projection(raw, phase, -1)


def fixture(base, number, rng):
    raw = bytearray(base)
    x, y = ((52, 124), (53, 132), (55, 127), (60, 105), (76, 140), (68, 108),
            (78, 152), (49, 157))[number % 8]
    owner = 12 + number % 10
    count = number % 5
    defenders = rng.sample(range(1, 11), count)
    if count and number % 3 == 0:
        defenders[0] = 0
    actions = [4 if ident == 0 else (3, 5, 6)[(number + i) % 3] for i, ident in enumerate(defenders)]
    raw[0x5FB], raw[0x441], raw[0x43B], raw[0x43C] = 11, owner, 0, 1 + number % 2
    raw[0x635], raw[0x637] = x, y
    raw[0x5FE] = ((x - 48) // 8) * 12 + (y - 80) // 8
    raw[0x634], raw[0x636] = rng.randrange(256), rng.randrange(256)
    put_word(raw, 0x639, rng.randrange(65536))
    put_word(raw, 0x63B, rng.randrange(65536))
    raw[0x600] = raw[0x616] = raw[0x61E] = count
    raw[0x601:0x606] = bytes(defenders + [0] * (5 - count))
    raw[0x606:0x60B] = bytes(5)
    raw[0x60B:0x60F] = bytes(actions + [255] * (4 - count))
    raw[0x442] = defenders[-1] if count else 0
    raw[0x43D] = actions[-1] if count else number % 7
    raw[0x612] = (number // 2) % 2 if count else 0
    raw[0x617], raw[0x621] = 0, 1
    raw[0x5FD], raw[0x44E] = 1 + (number // 2) % 10, 1 + (number // 3) % 2
    raw[0x517], raw[0x532] = 64 if number % 2 else 0, number % 3 * 8
    raw[0xE2], raw[0xE3] = rng.randrange(256), rng.randrange(256)
    raw[0x30A] = (0, 0, 7, 255)[number % 4]
    put_word(raw, 0x5F7, (0, 1, 2, 3, 31, 121, 309, 449)[(number // 3) % 8])
    raw[0x5F9] = (0, 5, 100)[number % 3]
    raw[0x63E], raw[0x615], raw[0x62D], raw[0x5FF] = 0, 64, 1, 0
    put_word(raw, 0x61C, (0, 1, 8, 40, 255, 65535)[number % 6])
    for ident in range(1, 11):
        # The default numeric-flight samples give no field defender an opportunity.
        raw[0x300 + 12 * ident + 10] = 8
    return raw


def run_original(prg, base, add, coverage):
    rng = random.Random(0x83D1DD1C)
    for case in range(64):
        raw = fixture(base, case, rng)
        memory, cpu = cpu_at(prg, raw, 0x83D1)
        prefix_done = (BANK_AREA, 0x83D4)
        stop = until(memory, cpu, {prefix_done, ADDED_TIME, PERIOD_END})
        prefix_phase = {prefix_done: 90, ADDED_TIME: 91, PERIOD_END: 92}[stop]
        add(case, "prefix", 88, raw, prefix_phase, snapshot(memory))
        coverage[f"prefix-phase-{prefix_phase}"] += 1
        if stop != prefix_done:
            continue

        moved_input = snapshot(memory)
        until(memory, cpu, {(BANK_AREA, 0x840B)})
        moved = snapshot(memory)
        add(case, "movement-reward", 90, moved_input, 93, moved)
        until(memory, cpu, {(BANK_AREA, 0x8410)})
        presented = snapshot(memory)
        stop = until(memory, cpu, {APPROACH, ADDED_TIME, PERIOD_END})
        clock_phase = {APPROACH: 45, ADDED_TIME: 44, PERIOD_END: 4}[stop]
        add(case, "clock", 93, moved, clock_phase, snapshot(memory), presented)
        coverage[f"clock-phase-{clock_phase}"] += 1
        if stop == APPROACH:
            run_flight(prg, memory, cpu, case, add, coverage)

    # Original retains the prior defensive bytes when there is no selected prefix.
    # Field actions 0 through 2 take one clock unit on SEC 9095 at this boundary.
    for case, (remaining, extra, first) in enumerate(((0, 0, 0), (0, 1, 127),
                                                      (1, 5, 128), (1, 0, 255), (1, 0, 0)), 64):
        raw = fixture(base, 0, rng)
        raw[0x442], raw[0x43D], raw[0x43C] = 2, case % 3, 1 + case % 2
        put_word(raw, 0x5F7, remaining)
        raw[0x5F9], raw[0xE2] = extra, first
        memory, cpu = cpu_at(prg, raw, 0x8410)
        stop = until(memory, cpu, {APPROACH, ADDED_TIME, PERIOD_END})
        clock_phase = {APPROACH: 45, ADDED_TIME: 44, PERIOD_END: 4}[stop]
        result = snapshot(memory)
        add(case, "clock", 93, raw, clock_phase, result, raw)
        coverage[f"clock-phase-{clock_phase}"] += 1
        if stop == ADDED_TIME:
            until(memory, cpu, {APPROACH})
            add(case, "resume", 44, result, 45, snapshot(memory))


def run_flight(prg, memory, cpu, case, add, coverage):
    raw = snapshot(memory)
    until(memory, cpu, {FLIGHT_SETUP})
    if cpu.p & cpu.CARRY:
        raise RuntimeError("Original subtype 1/2 unexpectedly entered the wide branch")
    setup = snapshot(memory)
    add(case, "approach", 45, raw, 46, setup)
    coverage[f"approach-subtype-{setup[0x43C]}"] += 1
    if case % 7 == 6 and setup[0x5FE] != setup[0x638]:
        # Use a traced first crossing to set explicit positions for distinct home defenders.
        probe, probe_cpu = cpu_at(prg, setup, 0xDD08)
        until(probe, probe_cpu, {FLIGHT_FRAME})
        probe_cpu.pc = 0xE778
        if until(probe, probe_cpu, {CELL_CALLBACK, ARRIVAL}) == CELL_CALLBACK:
            for ident in (1, 4, 7):
                off = 0x300 + 12 * ident
                memory.ram[off + 6], memory.ram[off + 8], memory.ram[off + 10] = probe[0x635], probe[0x637], 0
            setup = snapshot(memory)
    stop = until(memory, cpu, {FLIGHT_FRAME, FLIGHT_RETURN})
    phase = 47 if stop == FLIGHT_FRAME else 50
    add(case, "flight", 46, setup, phase, snapshot(memory))
    coverage["same-cell" if phase == 50 else "moving-flight"] += 1
    for _ in range(64):
        if phase != 47:
            break
        before = snapshot(memory)
        cpu.pc = 0xE778  # Explicit frame acknowledgement with no host frame/RNG update.
        stop = until(memory, cpu, {CELL_CALLBACK, ARRIVAL})
        phase = 48 if stop == CELL_CALLBACK else 49
        crossed = snapshot(memory)
        add(case, "cell", 47, before, phase, crossed)
        if phase == 48:
            until(memory, cpu, {FLIGHT_FRAME})
            after = snapshot(memory)
            add(case, "callback", 48, crossed, 47, after)
            coverage["callback-selects-defender"] += after[0x600] > crossed[0x600]
            phase = 47
    else:
        raise RuntimeError("Original flight exceeded 64 cell boundaries")

    before = snapshot(memory)
    if before[0x600]:
        add(case, "guarded-arrival", phase, before, phase, before)
        return
    until(memory, cpu, {KEEPER_ENTRY})
    reached = snapshot(memory)
    add(case, "arrival", phase, before, 52, reached)
    stop = until(memory, cpu, {KEEPER_READY, KEEPER_STUNNED})
    phase = 53 if stop == KEEPER_READY else 54
    add(case, "keeper", 52, reached, phase, snapshot(memory))
    coverage[f"keeper-phase-{phase}"] += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "velocity", "exe", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    private_root = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
    if not args.out.resolve().is_relative_to(private_root.resolve()):
        parser.error("RAM outputs must stay in the private Captain-Majid-analysis directory")
    rom, raw = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(raw) != 2048:
        parser.error("Expected verified original ROM and private 2048-byte RAM")
    args.out.mkdir(parents=True, exist_ok=False)
    inputs, expected, cases = [], [], []
    coverage = Counter()

    def add(case, mode, before_phase, raw, after_phase, final, observed=None):
        facing, motion = (observed[0x517], observed[0x532]) if observed else (0, 0)
        inputs.append(f"{mode} {before_phase} {facing} {motion} {bytes(raw).hex()}\n")
        expected.append(state_projection(final, after_phase))
        cases.append({"case": case, "mode": mode, "phase": after_phase, "owner": raw[0x441],
                      "subtype": raw[0x43C], "defenders": raw[0x600], "cell": final[0x5FE]})
        coverage[mode] += 1

    run_original(rom[16:262160], raw, add, coverage)
    (args.out / "inputs.tsv").write_text("".join(inputs))
    (args.out / "expected.json").write_text(json.dumps(expected))
    native = subprocess.run([str(args.exe.resolve()), str(args.pack.resolve()), str(args.velocity.resolve())],
                            input="".join(inputs), text=True, capture_output=True, timeout=120)
    (args.out / "native.stdout").write_text(native.stdout)
    (args.out / "native.stderr").write_text(native.stderr)
    actual = [list(map(int, line.split())) for line in native.stdout.splitlines()]
    for index, (got, wanted) in enumerate(zip(actual, expected)):
        if got != wanted:
            differences = [(i, x, y) for i, (x, y) in enumerate(zip(got, wanted)) if x != y]
            failure = {"index": index, "case": cases[index], "differences": differences,
                       "actual_count": len(got), "expected_count": len(wanted)}
            (args.out / "failure.json").write_text(json.dumps(failure, indent=2))
            raise RuntimeError(f"Original comparison {index} differs: {failure}")
    if native.returncode or len(actual) != len(expected):
        next_case = cases[len(actual)] if len(actual) < len(cases) else None
        raise RuntimeError(f"Native process completed {len(actual)}/{len(expected)} rows: {next_case}: {native.stderr}")
    required = ("prefix-phase-90", "prefix-phase-91", "prefix-phase-92", "clock-phase-4", "clock-phase-44",
                "clock-phase-45", "resume", "approach-subtype-1", "approach-subtype-2", "same-cell", "moving-flight",
                "cell", "callback-selects-defender", "guarded-arrival", "keeper-phase-53", "keeper-phase-54")
    if any(not coverage[name] for name in required):
        raise RuntimeError(f"Missing comparison classes: {[name for name in required if not coverage[name]]}")
    guarded = coverage["guarded-arrival"]
    report = {
        "comparisons": len(actual) - guarded, "native_rejection_checks": guarded,
        "driver_rows": len(actual), "coverage": dict(coverage), "cases": cases,
        "scope": "Controlled original CPU with explicit script8 and frame acknowledgement. "
                 "Queued-defender arrivals exercise the native atomic rejection guard. "
                 "Keeper comparisons stop before presentation or stunned save decisions.",
    }
    (args.out / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(actual) - guarded} original area-shot continuation boundaries matched and "
          f"{guarded} native rejection checks passed. Coverage {dict(coverage)}")


if __name__ == "__main__":
    main()
