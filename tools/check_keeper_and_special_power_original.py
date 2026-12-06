#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for keeper catch/punch/stun,
keeper energy drain, direct-keeper post/crossbar routes, shot approach $062B/$05FE,
and Replay Theater recording suites.

Follows the standard gracefully-optional convention: exits 0 cleanly when private
../Captain-Majid-analysis ROM/packs or py65 or build binaries are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import subprocess
import sys
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "field-ai-pipe-20261204.cmjpack").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "field-ai-pipe-20261204.cmjpack").is_file():
            return win_default
    return sibling


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Missing binary in {build_dir}: {stem}{suffix}")


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    stdin_text: Optional[str] = None,
    timeout: int = 180,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        input=stdin_text,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def verify_direct_keeper_34stage_challenge(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Exercise ROM 26:$873A..$8771 direct-keeper challenge vs captain-prototype --direct-keeper
    across real 34-stage keeper skill bases, special-shot strengths, and elapsed/penalty states."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]

    shot_tests = resolve_binary(build_dir, "shot-tests")
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    offset = 47
    team_records: List[bytes] = []
    for _ in range(34):
        _stage = raw_catalog[offset]
        length = raw_catalog[offset + 1]
        team_records.append(raw_catalog[offset + 2 : offset + 2 + length])
        offset += 2 + length
    if len(team_records) != 34:
        raise RuntimeError(f"Expected 34 fixture team records, got {len(team_records)}")

    game = ReferenceCartridge(prg)
    pointer = game[0x8D9B] | (game[0x8D9C] << 8)
    thresholds = [game[0x87DD + i] for i in range(4)]

    # Base empty prepared action0 vs keeper action5/6 RAM template
    base_ram = bytearray(2048)
    base_ram[0x22], base_ram[0x23], base_ram[0x24], base_ram[0x25] = 0, 7, 26, 27
    base_ram[0x43B], base_ram[0x442], base_ram[0x5FB] = 0, 11, 0
    base_ram[0x600], base_ram[0x601] = 1, 11

    # Collect unique keeper base stats across all 34 stage team_records (generic & named keeper types)
    keeper_types = set()
    for rec in team_records:
        keeper_types.add(rec[2])
        for i in range(9, len(rec) - 1, 2):
            if rec[i] == 11:
                keeper_types.add(rec[i + 1])
    keeper_bases = sorted(
        {8 + ((int(ktype) * 3) & 0xFF) for ktype in keeper_types} | {0, 8, 32, 128, 255, 512}
    )
    shot_powers = (0, 24, 96, 180, 320, 640, 1024, 65535)
    random_pairs = ((0, 0), (137, 92), (181, 89), (255, 255))
    keeper_states = ((0, 0, 0), (10, 3, 4), (7, 1, 79), (255, 255, 255))

    cases: List[Tuple[int, int, int, int, int, int, int, int]] = []
    for stage_idx, kbase in enumerate(keeper_bases):
        pwr = shot_powers[stage_idx % len(shot_powers)]
        r1, r2 = random_pairs[stage_idx % len(random_pairs)]
        timer, elapsed, penalty = keeper_states[stage_idx % len(keeper_states)]
        for action in (5, 6):
            cases.append((action, kbase, pwr, r1, r2, timer, elapsed, penalty))
    for action, kbase, pwr, (r1, r2), (timer, elapsed, penalty) in itertools.product(
        (5, 6), (8, 96, 256), (120, 480, 1600), random_pairs[:2], keeper_states
    ):
        cases.append((action, kbase, pwr, r1, r2, timer, elapsed, penalty))

    expected: List[str] = []
    batch_lines: List[str] = []
    for action, kbase, pwr, r1, r2, timer, elapsed, penalty in cases:
        raw = bytearray(base_ram)
        raw[0x43D] = action
        raw[0x32:0x34] = kbase.to_bytes(2, "little")
        raw[0x61C:0x61E] = pwr.to_bytes(2, "little")
        raw[0xE2], raw[0xE3] = r1, r2
        raw[0x389], raw[0x62B], raw[0x38B] = timer, elapsed, penalty

        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem[0x24], mem[0x25] = 26, 27
        mem[0x23] = mem[0x22] | 7
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x873A, 0xFD, cpu.UNUSED
        ratio = score = None
        for _ in range(10_000):
            if mem.bank_at(cpu.pc) == 26:
                if cpu.pc == 0x8754:
                    ratio = cpu.a
                elif cpu.pc == 0x8762:
                    score = cpu.a
                elif cpu.pc == 0x8771:
                    if ratio is None or score is None:
                        raise RuntimeError("Missing 26:$8754/$8762 checkpoint")
                    adj = min(255, max(0, timer - elapsed) + penalty) // 4
                    expected.append(f"{mem[0x71]} {ratio} {adj} {score} {mem[0x612]}")
                    break
            if cpu.pc < 0x8000 or cpu.pc == 0xCAAE:
                raise RuntimeError(f"Unexpected 6502 stop at ${cpu.pc:04X} in 26:$873A")
            mem.instruction = (mem.bank_at(cpu.pc), cpu.pc)
            cpu.step()
        else:
            raise RuntimeError("26:$873A exceeded instruction bound")

        off = 2 * (action - 5)
        elig = 1 if (game[0x87D7 + action - 5] & 128) else 0
        batch_lines.append(
            " ".join(
                str(v)
                for v in (
                    kbase,
                    pwr,
                    r1,
                    r2,
                    game[pointer + off],
                    game[pointer + off + 1],
                    elig,
                    timer,
                    elapsed,
                    penalty,
                    *thresholds,
                )
            )
            + "\n"
        )

    proc = run_checked([shot_tests, "--direct-keeper"], cwd=ROOT, stdin_text="".join(batch_lines), timeout=60)
    actual = proc.stdout.splitlines()
    if len(actual) != len(expected):
        raise RuntimeError(f"Native --direct-keeper returned {len(actual)} lines, expected {len(expected)}")
    for idx, (want, got) in enumerate(zip(expected, actual)):
        if want != got:
            raise RuntimeError(f"--direct-keeper mismatch case {idx} {cases[idx]}: ROM={want!r} vs Native={got!r}")
    return f"26:$873A direct-keeper ({len(cases)} cases across 34 stage keeper bases & actions 5/6) PASS"


def verify_keeper_energy_and_special_costs(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Verify 26:$8FF3/$8FFB 6502 stamina drain & weakened flag across 34-stage keeper types
    and Bank 28 special/defense move costs 0..400 vs captain-prototype --energy-batch."""
    from verify_shot_state import cpu_for, run as run_shot_energy

    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    prototype = resolve_binary(build_dir, "captain-prototype")

    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    offset = 47
    keeper_types = {1, 32, 33, 64}
    for _ in range(34):
        length = raw_catalog[offset + 1]
        rec = raw_catalog[offset + 2 : offset + 2 + length]
        keeper_types.add(rec[2])
        for i in range(9, len(rec) - 1, 2):
            if rec[i] == 11:
                keeper_types.add(rec[i + 1])
        offset += 2 + length

    stamina_vals = (0, 1, 20, 80, 120, 200, 399, 400, 401, 700, 999)
    costs = (0, 10, 40, 80, 120, 180, 240, 300, 400)
    cases: List[Tuple[int, int, int, int, int, int, int, int]] = []
    for ktype in sorted(keeper_types):
        for stam in (0, 80, 250, 400):
            for cost in (0, 120, 400):
                cases.append((stam, cost, ktype, 0, 0, 131, 0, 0))
                cases.append((stam, cost, ktype, 11, 0, 2, 1, 1))
    for stam, cost, side, action in itertools.product(stamina_vals, costs, (0, 11), (0, 1)):
        cases.append((stam, cost, 33, side, action, 128 if cost else 0, 1 if cost >= 120 else 0, 0))

    cpu = cpu_for(prg)
    expected: List[str] = []
    batch_lines: List[str] = []
    for stam, cost, ptype, side, action, subtype, wrapper, carry in cases:
        cpu.memory[0x34:0x36] = [0, 3]
        cpu.memory[0x300:0x303] = [ptype, stam & 0xFF, stam >> 8]
        cpu.memory[0x43F:0x441] = [cost & 0xFF, cost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, action), (0x43C, subtype), (0x3A, 255)):
            cpu.memory[addr] = val
        run_shot_energy(cpu, 0x8FF3 if wrapper else 0x8FFB, carry=carry)
        rem = cpu.memory[0x301] | (cpu.memory[0x302] << 8)
        adj_cost = cpu.memory[0x43F] | (cpu.memory[0x440] << 8)
        weak = int(bool(cpu.memory[0x3A] & 128))
        out_carry = cpu.p & cpu.CARRY
        expected.append(f"{rem} {adj_cost} {weak} {out_carry}")
        batch_lines.append(f"{stam} {cost} {ptype} {side} {action} {subtype} {wrapper} {carry}\n")

    proc = run_checked([prototype, "--energy-batch"], cwd=ROOT, stdin_text="".join(batch_lines), timeout=30)
    actual = proc.stdout.splitlines()
    if len(actual) != len(expected):
        raise RuntimeError(f"--energy-batch returned {len(actual)} lines for {len(expected)} cases")
    for idx, (want, got) in enumerate(zip(expected, actual)):
        if want != got:
            raise RuntimeError(f"26:$8FF3/$8FFB mismatch case {idx} {cases[idx]}: ROM={want!r} vs Native={got!r}")
    return f"26:$8FF3/$8FFB 34-stage keeper & special-cost energy ({len(cases)} cases, {len(keeper_types)} types) PASS"


def verify_shot_approach_6502_grid(
    prg: bytes,
    pack_path: pathlib.Path,
    rom_deps: dict,
) -> str:
    """Exhaustive 6502 grid of ROM 30:DCFD -> 30:DD08 (shot distance $062B, destination $05FE/$0638,
    loose_ball carry, random_first shift) vs exact calculate_shot_approach contract & pack tables."""
    trace_approach = rom_deps["trace_approach"]
    pack_bytes = pack_path.read_bytes()

    # Check outer_distance (10 bytes) + inner_distance (54 bytes) from ROM 30 tables matched in pack
    # Confirm outer_distance (30:$DDCB, 14B) + inner_distance (30:$DDD9, 36B+1) in ROM and CMJSHOT pack
    b30 = prg[30 * 8192 : 31 * 8192]
    outer_distance = b30[0x1DCB : 0x1DCB + 14]
    inner_distance = b30[0x1DD9 : 0x1DD9 + 36]
    inner_next = b30[0x1DD9 + 36]
    if outer_distance not in pack_bytes or inner_distance not in pack_bytes:
        raise RuntimeError("ROM 30:$DDCB/$DDD9 shot approach tables missing from CMJSHOT pack")

    base_ram = bytearray(2048)
    base_ram[0x22], base_ram[0x23], base_ram[0x24], base_ram[0x25] = 0, 7, 26, 27
    base_ram[0x43B], base_ram[0x441], base_ram[0x442] = 0, 5, 11
    base_ram[0x616], base_ram[0x617], base_ram[0x612] = 0, 0, 0
    base_ram[0x600:0x606] = bytes(6)

    grid_cases = 0
    loose_hits = 0
    special_hits = 0
    for side in (0, 11):
        for x in range(48, 208, 8):
            for y in range(80, 176, 8):
                for subtype in (0, 1, 128):
                    r1 = 100 if (x + y) % 2 == 0 else 101
                    ram = bytearray(base_ram)
                    ram[0x5FB] = side
                    ram[0x635], ram[0x637] = x, y
                    init_cell = ((x - 48) >> 3) * 12 + ((y - 80) >> 3)
                    ram[0x5FE] = init_cell
                    ram[0xE2] = r1
                    ram[0x43C] = subtype
                    report, final = trace_approach(prg, bytes(ram))

                    # Exact C++ calculate_shot_approach replication against Bank 30 tables
                    ax = x if side == 0 else ((0 - x) & 0xFF)
                    coeff = 0
                    if ax < 160:
                        idx = ((ax - 48) & 0xFF) >> 3
                        coeff = outer_distance[idx]
                        ax = coeff
                    if coeff == 0:
                        col = ((ax - 160) & 0xFF) >> 3
                        ay = (y ^ 255) if (y & 128) else y
                        row = (((ay - 80) & 0xFF) & 56) * 3 // 4
                        idx = row + col
                        coeff = inner_distance[idx] if idx < 36 else inner_next
                    want_dist = (coeff * 9 + ((coeff >> 5) & 1)) & 0xFF

                    dir_x = x if side == 0 else (x ^ 255)
                    want_loose = (subtype == 0) and (dir_x < 128)
                    if report["loose_ball"] != want_loose:
                        raise RuntimeError(
                            f"30:DCFD loose_ball mismatch at side={side} x={x} y={y} sub={subtype}: got {report['loose_ball']}"
                        )
                    dest = report["destination"]
                    if want_loose:
                        target = (dir_x + 79) & 0xFF
                        if side != 0:
                            target ^= 255
                        want_cell = ((target - 48) >> 3) * 12 + 5
                        if dest != want_cell or final[0xE2] != r1:
                            raise RuntimeError(
                                f"30:DCFD loose dest/rng mismatch at side={side} x={x}: {dest} != {want_cell}"
                            )
                        loose_hits += 1
                    else:
                        want_cell = (233 if side == 0 else 5) + (r1 & 1)
                        if dest != want_cell or final[0xE2] != (r1 >> 1):
                            raise RuntimeError(
                                f"30:DCFD on-target dest/rng mismatch at side={side} x={x} sub={subtype}: {dest} != {want_cell}"
                            )
                        special_hits += 1

                    dist = report["distance"]
                    if dist != want_dist:
                        raise RuntimeError(
                            f"30:DCFD distance mismatch at side={side} x={x} y={y}: ROM={dist} vs want={want_dist} (coeff={coeff})"
                        )
                    if final[0x5FE] != init_cell or final[0x638] != dest or final[0x62B] != dist:
                        raise RuntimeError("30:DCFD final RAM $05FE/$0638/$062B disagreement")
                    grid_cases += 1

    # Confirm original pack contains CMJSHOT header and non-empty pack bytes
    if b"CMJSHOT" not in pack_bytes[:16]:
        raise RuntimeError(f"Expected CMJSHOT pack header in {pack_path}")

    return f"30:DCFD pitch grid ({grid_cases} cases: loose={loose_hits}, on_target={special_hits}, $062B/$05FE exact) PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    analysis = resolve_analysis_dir(ROOT)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=analysis / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese NES ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=analysis / "field-ai-pipe-20261204.cmjpack",
        help="Path to private CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()
    actual_analysis = rom_path.parent

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "keeper & special-power 6502 parity skipped cleanly."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 dependency ({exc}).")
        return 0

    from export_classic_fixture_catalog import export_classic_fixture_catalog
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_shot_approach import trace_approach

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]
    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "trace_approach": trace_approach,
    }

    started = time.monotonic()

    print("[1/3] Verifying 6502 keeper catch/punch/deflect, 34-stage direct-keeper challenge & energy drain...")
    p_shot_goal = run_checked(
        [
            sys.executable,
            ROOT / "tools" / "check_shot_and_goal_original.py",
            "--build-dir",
            build_dir,
            "--rom",
            rom_path,
            "--pack",
            pack_path,
        ],
        cwd=ROOT,
        timeout=300,
    )
    s_direct_34 = verify_direct_keeper_34stage_challenge(prg, rom_deps, build_dir)
    s_energy = verify_keeper_energy_and_special_costs(prg, rom_deps, build_dir)
    last_sg = p_shot_goal.stdout.strip().splitlines()[-1] if p_shot_goal.stdout.strip() else "OK"
    print(f"  PASS: {last_sg} | {s_direct_34} | {s_energy}")

    print("[2/3] Verifying 6502 direct-keeper stun ($05FE/$0625/7x5 callbacks) & 30:DCFD approach grid...")
    direct_msg = "packets not present"
    if (actual_analysis / "qa-task010-20261203-direct-result-ownership-memo-v178").is_dir():
        phase_exe = resolve_binary(build_dir, "captain-phase-session")
        dk_test_exe = resolve_binary(build_dir, "classic-direct-keeper-result-tests")
        p_dk = run_checked(
            [
                sys.executable,
                ROOT / "tools" / "check_direct_keeper_result_original.py",
                "--rom",
                rom_path,
                "--analysis-dir",
                actual_analysis,
                "--exe",
                phase_exe,
                "--pack",
                pack_path,
                "--test-exe",
                dk_test_exe,
            ],
            cwd=ROOT,
            timeout=180,
        )
        direct_msg = p_dk.stdout.strip().splitlines()[0]
    s_grid = verify_shot_approach_6502_grid(prg, pack_path, rom_deps)
    for stem in (
        "shot-tests",
        "shot-sequence-tests",
        "approach-session-tests",
        "keeper_state-tests",
        "keeper-outcome-session-tests",
        "classic-direct-keeper-session-tests",
        "classic-agy-logic-rules-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    print(f"  PASS: {direct_msg} | {s_grid} | 7 C++ shot/keeper/decay suites PASS")

    print("[3/3] Verifying Bitwise Replay Theater & recording save suites...")
    for stem in (
        "classic-recording-tests",
        "classic-agy-replay-theater-tests",
        "match-client-tests",
        "reference-save-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    print("  PASS: 4 C++ recording/replay/save suites PASS")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 keeper catch/punch/stun, direct-keeper, shot-approach & replay suites verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
