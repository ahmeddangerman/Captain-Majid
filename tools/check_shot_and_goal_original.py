#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for shots, goals, and keeper saves.

Compares compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU
execution:
  1. 6502 shot power, skill index & contact strength parity (verify_action_strength.py
     + verify_shot_power_keeper.py -> captain-prototype --strength-batch,
     --skill-index-batch, --action-power-batch, --keeper-batch).
  2. 6502 energy, keeper story/state/random & goal/save outcome handoff parity
     (verify_shot_state.py + verify_shot_outcome.py -> captain-prototype --energy-batch,
     --keeper-story-batch, --keeper-state-batch, --random-step-batch, --outcome-batch).
  3. ROM Bank 26 keeper/goal table verification against CMJSHOT| pack + 6502
     scored-goal (26:$85AC..$85F0) and keeper-save (26:$861C/$8646) trajectory checks.
  4. Full 10-binary C++ shot, attack, keeper, and goal test suite matrix in --build-dir.

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or
py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


CXX_SHOT_GOAL_SUITES = (
    "prepared-field-shot-tests",
    "prepared-attack-tests",
    "prepared-keeper-tests",
    "complete-prepared-shot-tests",
    "staged-shot-tests",
    "session-shot-tests",
    "shot-sequence-tests",
    "goal-session-tests",
    "keeper-save-session-tests",
    "keeper-session-tests",
)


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
    timeout: int = 120,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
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


def verify_shot_power_and_keeper_batches(
    rom_path: pathlib.Path,
    build_dir: pathlib.Path,
) -> str:
    prototype = resolve_binary(build_dir, "captain-prototype")
    p1 = run_checked(
        [sys.executable, ROOT / "tools" / "verify_action_strength.py", rom_path, "--binary", prototype],
        cwd=ROOT,
        timeout=90,
    )
    p2 = run_checked(
        [sys.executable, ROOT / "tools" / "verify_shot_power_keeper.py", rom_path, "--binary", prototype],
        cwd=ROOT,
        timeout=120,
    )
    lines = [ln.strip() for ln in (p1.stdout + "\n" + p2.stdout).splitlines() if ln.strip()]
    return f"4 batch suites ({'; '.join(lines)})"


def verify_shot_state_and_outcome_batches(
    rom_path: pathlib.Path,
    build_dir: pathlib.Path,
) -> str:
    prototype = resolve_binary(build_dir, "captain-prototype")
    p3 = run_checked(
        [sys.executable, ROOT / "tools" / "verify_shot_state.py", rom_path, "--binary", prototype],
        cwd=ROOT,
        timeout=120,
    )
    p4 = run_checked(
        [sys.executable, ROOT / "tools" / "verify_shot_outcome.py", rom_path, "--binary", prototype],
        cwd=ROOT,
        timeout=90,
    )
    lines = [ln.strip() for ln in (p3.stdout + "\n" + p4.stdout).splitlines() if ln.strip()]
    return f"5 batch suites ({'; '.join(lines)})"


def verify_rom_goal_and_save_tables(
    prg: bytes,
    pack_path: pathlib.Path,
    rom_deps: dict,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    # Confirm Bank 26 keeper interval & comparison tables exist inside CMJSHOT| pack
    bank26_base = 26 * 8192
    intervals = prg[bank26_base + 0x6B1 : bank26_base + 0x6B9]
    thresholds = prg[bank26_base + 0x6B9 : bank26_base + 0x6BD]
    pack_bytes = pack_path.read_bytes()
    if intervals not in pack_bytes:
        raise RuntimeError("ROM 26:$86B1..$86B8 keeper interval table missing from CMJSHOT pack")
    if thresholds not in pack_bytes:
        raise RuntimeError("ROM 26:$86B9..$86BC keeper comparison thresholds missing from CMJSHOT pack")

    # Verify 6502 goal preparation (26:$85AC..$85F0): normal goal increment & 255->0 wrap
    goal_cases = 0
    for left_before, expected_left in ((0, 1), (4, 5), (255, 0)):
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
        raw[0x5FB], raw[0x43B], raw[0x441], raw[0x442] = 0, 0, 10, 11
        raw[0x612], raw[0x616], raw[0x43C], raw[0x43D], raw[0x43E], raw[0x445] = 0, 0, 0, 0, 0, 0
        raw[0x600], raw[0x601] = 1, 11
        raw[0x38E] = 0
        raw[0x28], raw[0x29], raw[0x629] = left_before, 2, 4
        raw[0x300 + 12 * 10] = 1
        raw[0x635], raw[0x637] = 204, 124
        raw[0x5FE] = raw[0x638] = 233
        raw[0x61A], raw[0x61B] = 255, 0
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem[0x24], mem[0x25] = 26, 27
        mem[0x23] = mem[0x22] | 7
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x85AC, 0xFD, cpu.UNUSED
        for _ in range(20_000):
            if cpu.pc == 0x85F0:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"26:$85AC goal handler left ROM PRG at ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$85AC goal handler exceeded instruction bound")
        if mem[0x28] != expected_left:
            raise RuntimeError(f"Goal score mismatch: {left_before} -> {mem[0x28]}, expected {expected_left}")
        goal_cases += 1

    # Verify 6502 keeper save handlers (26:$861C catch -> $8640; 26:$8646 punch -> $86AE; deflection -> $865B)
    save_cases = 0
    for code, action, stop_pc in ((2, 0, 0x8640), (3, 1, 0x86AE), (3, 0, 0x865B)):
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
        raw[0x5FB], raw[0x43B], raw[0x441], raw[0x442] = 0, 0, 10, 11
        raw[0x612], raw[0x616], raw[0x43D] = code, 0, action
        raw[0x600], raw[0x601] = 1, 11
        raw[0x384], raw[0x389], raw[0x38A], raw[0x38B] = 33, 7, 9, 79
        raw[0xE2], raw[0xE3] = 63, 255
        raw[0x635], raw[0x637] = 204, 124
        raw[0x5FE] = raw[0x638] = 233
        raw[0x61A], raw[0x61B] = 255, 0
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem[0x24], mem[0x25] = 26, 27
        mem[0x23] = mem[0x22] | 7
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc = 0x861C if code == 2 else 0x8646
        cpu.sp, cpu.p = 0xFD, cpu.UNUSED
        for _ in range(50_000):
            if cpu.pc == stop_pc:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Keeper save handler left ROM PRG at ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError(f"Keeper save handler ({code}/{action}) exceeded instruction bound")
        save_cases += 1

    return f"Bank26 tables + {goal_cases} goal (26:$85AC) & {save_cases} keeper-save (26:$861C/$8646) 6502 traces OK"


def verify_cpp_shot_goal_suites(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    for stem in CXX_SHOT_GOAL_SUITES:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=work, timeout=60)
    return f"{len(CXX_SHOT_GOAL_SUITES)}/{len(CXX_SHOT_GOAL_SUITES)} C++ shot/goal/keeper suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "shot/goal 6502 parity skipped cleanly on clean machine."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {"MPU": MPU, "ObservedCartridge": ObservedCartridge}

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_shot_goal_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 strength, skill index, action power & keeper batches...")
        s1 = verify_shot_power_and_keeper_batches(rom_path, build_dir)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 energy, keeper story/state/random & outcome handoff batches...")
        s2 = verify_shot_state_and_outcome_batches(rom_path, build_dir)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying Bank 26 shot/goal/save tables & 6502 goal/save handlers...")
        s3 = verify_rom_goal_and_save_tables(prg, pack_path, rom_deps)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 10-binary C++ shot, attack, keeper & goal suite matrix...")
        s4 = verify_cpp_shot_goal_suites(build_dir, work)
        print(f"  PASS: {s4}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 shot power, goal/keeper handoffs & 10 C++ suites passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
