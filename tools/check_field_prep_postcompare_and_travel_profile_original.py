#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 44):
Field defender move preparation (`28:$8224`), post-comparison foul/tackle
interruption (`26:$8E33..$8E6D`, `26:$844B`), and profiled control travel
speed loader (`31:$E3CA..$E407`, `30:$CE08 -> 28:$8000`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 28 `$8224` field defender preparation across all 34 player
        types x 5 defense actions x 3 situations x boundary/high-bit levels &
        flags + 1,024 randomized cases vs `--field-defender-preparation-batch`.
  [2/4] 6502 Bank 26 `$8E33..$8E6D` post-comparison foul/interrupt across
        result 0..4, selected_count 0..5, keeper/field slots, action 0..6, exact
        penalty-box edges (`x=79/80/175/176`, `y=95/96/159/160`), and exact random
        thresholds (`15/16`, `63/64`) vs `defender-outcome-tests --postcompare`,
        plus `26:$844B` result-3 possession handoff vs `--defender-outcome-batch`.
  [3/4] 6502 Bank 31 `$E3CA..$E407` & `30:$CE08 -> 28:$8000` profiled control
        travel speed loader & 16-bit travel accumulator across outfield + keeper
        slots, named types, generic away `type=0`, alternate `flags=128` star
        overrides, held buttons, facing & wrap edges vs `control-travel-tests`
        (`--profile-batch`, `--speed-batch`, `--batch`).
  [4/4] 8 C++ field-prep, defender-outcome, inspection, affordability,
        interruption & control-travel regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import json
import os
import pathlib
import random
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 44
SUITE_NAME = "field_prep_postcompare_and_travel_profile"


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    candidates = [
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build",
    ]
    if os.name == "nt":
        candidates.append(pathlib.Path("F:/Captain Tsubasa/build/task013-msvc-final"))
    for cand in candidates:
        if cand.is_dir():
            return cand
    return candidates[0]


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
    timeout: int = 240,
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


def verify_field_defender_preparation_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify Bank 28 $8224 field defender preparation across all 34 types,
    5 actions, 3 situations, level boundaries & 1,024 randomized cases."""
    MPU = rom_deps["MPU"]
    vfdp = rom_deps["verify_field_defender_preparation"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    cpu = vfdp.cpu_for(prg)
    ram = cpu.memory
    selectors = ram[0x824C:0x825B]
    pointers = [vfdp.word(ram, 0x9554 + 2 * act) for act in range(5)] + [0x959E]
    moves = [ram[start:end] for start, end in zip(pointers, pointers[1:])]
    if any(len(data) % 4 for data in moves):
        raise RuntimeError("Bank 28 defense move table bounds misaligned")
    counts = [len(data) // 4 for data in moves]
    content: List[int] = list(selectors)
    for count, data in zip(counts, moves):
        content.extend((count, *data))
    content.extend(ram[0x9E4E:0x9F0E])

    profiles: Dict[int, List[int]] = {}
    for ptype in range(1, 35):
        prof = ram[0x95D6 + 4 * ptype]
        start = 0x9FCE + 24 * prof
        profiles[ptype] = list(ram[start:start + 24]) + [0] * 7

    options = [
        (act, sit, sub)
        for act in range(5)
        for sit in range(3)
        if selectors[3 * act + sit] != 255
        for sub in range(counts[act])
    ]
    field_ids = (*range(1, 11), *range(12, 22))
    cases: List[Tuple[int, int, int, int, int, int]] = []
    for ptype in (1, 10, 17, 20, 32, 33, 34):
        for level in (0, 63, 127, 128, 255):
            for act, sit, sub in options:
                for high_bits in (0, 0xC0):
                    cases.append((
                        field_ids[len(cases) % 20], ptype, level,
                        act, sit, sub | high_bits,
                    ))

    rng = random.Random(0x448224)
    for _ in range(1024):
        act, sit, sub = rng.choice(options)
        cases.append((
            rng.choice(field_ids),
            rng.randrange(1, 35),
            rng.randrange(256),
            act,
            sit,
            sub | rng.choice((0, 0x40, 0x80, 0xC0)),
        ))

    lines: List[str] = []
    expected: List[Tuple[int, ...]] = []
    for case in cases:
        _, ptype, level, act, sit, sub = case
        fields = [act, sit, sub, level, *profiles[ptype], *content]
        lines.append(" ".join(map(str, fields)) + "\n")
        expected.append(vfdp.original(cpu, case))

    p_prep = run_checked([proto_exe, "--field-defender-preparation-batch"], cwd=work, stdin_text="".join(lines))
    actual = [tuple(map(int, ln.split())) for ln in p_prep.stdout.splitlines() if ln.strip()]
    if actual != expected:
        for i, (w, g) in enumerate(zip(expected, actual)):
            if w != g:
                raise RuntimeError(f"field-defender-preparation[{i}] {cases[i]} mismatch: ROM={w} vs C++={g}")

    return f"28:$8224 field defender preparation ({len(cases)} boundary+random traces) == C++", len(cases)


def verify_postcompare_and_defender_outcome_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify Bank 26 $8E33..$8E6D post-comparison foul/interrupt &
    26:$844B result-3 possession handoff against defender-outcome-tests & prototype."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    vdo = rom_deps["verify_defender_outcome"]
    do_exe = resolve_binary(build_dir, "defender-outcome-tests")
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) 26:$8E33..$8E6D postcompare foul interrupt across exact box & RNG thresholds
    rng = random.Random(0x448E33)
    pc_cases: List[Tuple[int, int, int, int, int, int, int]] = []
    for res in (0, 1, 2):
        for cnt in (0, 1, 5):
            for def_id, act in ((0, 0), (0, 4), (11, 2), (11, 4), (12, 2), (12, 5), (12, 6)):
                for bx, by in ((79, 96), (80, 96), (79, 95), (175, 159), (176, 159), (128, 124)):
                    for r1 in (0, 15, 16, 63, 64, 255):
                        if res != 0 and r1 not in (15, 64):
                            continue
                        if cnt == 0 and r1 not in (15, 64):
                            continue
                        pc_cases.append((res, cnt, def_id, act, bx, by, r1))
    for _ in range(120):
        pc_cases.append((
            rng.choice((0, 0, 0, 1, 2, 3, 4)),
            rng.choice((0, 1, 2, 5)),
            rng.choice((0, 1, 10, 11, 12, 21)),
            rng.randrange(0, 7),
            rng.randrange(48, 208),
            rng.randrange(80, 176),
            rng.randrange(256),
        ))

    pc_in: List[str] = []
    pc_want: List[int] = []
    for res, cnt, def_id, act, bx, by, r1 in pc_cases:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x612], ram[0x600], ram[0x442], ram[0x43D] = res, cnt, def_id, act
        ram[0x635], ram[0x637], ram[0xE2] = bx, by, r1
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8E33, 0xFD, cpu.UNUSED
        for _ in range(512):
            if cpu.pc in (0x8E6A, 0x8E6D):
                break
            cpu.step()
        else:
            raise RuntimeError(f"26:$8E33 exceeded step bound at ${cpu.pc:04X}")
        pc_in.append(f"{res} {cnt} {def_id} {act} {bx} {by} {r1}\n")
        pc_want.append(int(mem[0x612]))

    p_pc = run_checked([do_exe, "--postcompare"], cwd=work, stdin_text="".join(pc_in))
    pc_got = [int(ln.strip()) for ln in p_pc.stdout.splitlines() if ln.strip()]
    if pc_got != pc_want:
        for i, (w, g) in enumerate(zip(pc_want, pc_got)):
            if w != g:
                raise RuntimeError(f"postcompare[{i}] {pc_cases[i]} mismatch: ROM={w} vs C++={g}")

    # 2b) 26:$844B result-3 possession handoff across randomized + boundary inputs
    do_cases = list(itertools.product((0, 11), (0, 7, 255), (0, 1, 10, 11, 12, 21, 255), (0, 1, 2, 3)))
    do_rows = [(3, side, owner, def_id, act) for side, owner, def_id, act in do_cases]
    do_want = [vdo.original(prg, *c) for c in do_cases]
    p_do = run_checked(
        [proto_exe, "--defender-outcome-batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in do_rows),
    )
    do_got = [tuple(map(int, ln.split())) for ln in p_do.stdout.splitlines() if ln.strip()]
    if do_got != do_want:
        for i, (w, g) in enumerate(zip(do_want, do_got)):
            if w != g:
                raise RuntimeError(f"defender-outcome[{i}] {do_cases[i]} mismatch: ROM={w} vs C++={g}")

    total = len(pc_want) + len(do_want)
    return (
        f"26:$8E33 postcompare ({len(pc_want)} box/RNG thresholds); "
        f"26:$844B defender-outcome ({len(do_want)}) == C++"
    ), total


def verify_profiled_control_travel_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify Bank 31 $E3CA..$E407 & 30:$CE08 -> 28:$8000 profiled control
    travel speed loader & 16-bit travel accumulator via control-travel-tests."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    ct_exe = resolve_binary(build_dir, "control-travel-tests")

    stats28 = ReferenceCartridge(prg)
    stats28.registers[6:8] = [28, 29]
    ptr0 = int(stats28[0xBAB2]) | (int(stats28[0xBAB3]) << 8)

    rng = random.Random(0x44E3CA)
    # 3a) `--profile-batch`: home keeper (0) + named field slots (type != 0), generic away outfield (type=0),
    # alternate overrides (flags=128, alt=35..117), home held==0 vs held!=0, facing & 16-bit wrap
    prof_cases: List[Tuple[int, int, int, int, int, int, int, int, int]] = [
        (0, 33, 0, 0, 10, 0, 1, 64, 100),
        (0, 33, 0, 0, 10, 0, 0, 64, 100),
        (12, 34, 0, 0, 10, 11, 0, 64, 65500),
        (19, 35, 128, 38, 20, 11, 0, 0, 500),
    ]
    for pid in (1, 9, 10, 12, 19, 21):
        side = 0 if pid < 11 else 11
        for ptype in (1, 10, 20, 32, 34):
            lvl = rng.choice((0, 30, 127))
            held = rng.choice((0, 1, 2, 4, 8, 15)) if side == 0 else rng.choice((0, 1))
            facing = rng.choice((0, 64, 128, 192))
            travel = rng.choice((0, 1, 32768, 65500, 65535))
            prof_cases.append((pid, ptype, 0, 0, lvl, side, held, facing, travel))
    # Generic away outfield players (type=0 -> team table pointer ptr0 in $38/$39)
    for pid in range(12, 22):
        for lvl in (0, 25, 127):
            prof_cases.append((pid, 0, 0, 0, lvl, 11, 0, 64 if (pid & 1) else 0, (pid * 911) & 65535))
    # Away alternate star overrides
    for alt in (35, 36, 45, 64, 82, 100, 117):
        prof_cases.append((19, 35, 128, alt, rng.randrange(128), 11, 0, rng.choice((0, 64)), rng.randrange(65536)))

    prof_want: List[Tuple[int, int]] = []
    for pid, ptype, lo, hi, lvl, side, held, facing, travel in prof_cases:
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 26, 27])
        raw[0x38], raw[0x39] = ptr0 & 255, ptr0 >> 8
        rec = 0x300 + 12 * pid
        raw[rec:rec + 4] = bytes([ptype, lo, hi, lvl])
        raw[0x441], raw[0x5FB], raw[0x1C], raw[0x517] = pid, side, held, facing
        raw[0x642], raw[0x643] = travel & 255, travel >> 8
        raw[0x1FE:0x200] = bytes([255, 1])
        mem = PeriodCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xE3CA, 0xFD, cpu.UNUSED
        loaded_spd = -1
        for _ in range(2000):
            if cpu.pc == 0x0200:
                break
            if cpu.pc == 0xE3DE:
                loaded_spd = int(mem[0x32]) | (int(mem[0x33]) << 8)
            cpu.step()
        else:
            raise RuntimeError(f"31:$E3CA exceeded bound at ${cpu.pc:04X}")
        prof_want.append((loaded_spd, int(mem[0x642]) | (int(mem[0x643]) << 8)))

    p_prof = run_checked(
        [ct_exe, "--profile-batch", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in prof_cases),
    )
    prof_got = [tuple(map(int, ln.split())) for ln in p_prof.stdout.splitlines() if ln.strip()]
    if prof_got != prof_want:
        for i, (w, g) in enumerate(zip(prof_want, prof_got)):
            if w != g:
                raise RuntimeError(f"profile-batch[{i}] {prof_cases[i]} mismatch: ROM={w} vs C++={g}")

    # 3b) `--speed-batch`: direct 28:$8000 (X=0x20) speed loader for keeper (0/11) & field slots (incl. type=0 & flags=128)
    spd_cases: List[Tuple[int, int, int, int, int, int]] = [
        (0, 33, 0, 0, 10, 0),
        (11, 38, 0, 0, 10, 11),
        (11, 35, 128, 38, 20, 11),
    ]
    for _ in range(120):
        pid = rng.choice((*range(1, 11), *range(12, 22)))
        side = rng.choice((0, 11))
        if pid >= 12 and rng.randrange(3) == 0:
            ptype, fl, alt = 0, 0, 0
        elif pid >= 12 and rng.randrange(2) == 0:
            ptype, fl, alt = 35, 128, rng.choice((35, 40, 55, 70, 90, 117))
        else:
            ptype, fl, alt = rng.randrange(1, 35), rng.choice((0, 128)), 0
        lvl = rng.randrange(256)
        spd_cases.append((pid, ptype, fl, alt, lvl, side))

    spd_want: List[int] = []
    for pid, ptype, fl, alt, lvl, side in spd_cases:
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 28, 29])
        raw[0x38], raw[0x39] = ptr0 & 255, ptr0 >> 8
        rec = 0x300 + 12 * pid
        raw[rec:rec + 4] = bytes([ptype, fl, alt, lvl])
        raw[0x5FB] = side
        raw[0x1FE:0x200] = bytes([255, 1])
        mem = PeriodCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p, cpu.a, cpu.x = 0x8000, 0xFD, cpu.UNUSED, pid, 0x20
        for _ in range(1000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError(f"28:$8000 speed loader exceeded bound at ${cpu.pc:04X}")
        spd_want.append(int(mem[0x32]) | (int(mem[0x33]) << 8))

    p_spd = run_checked(
        [ct_exe, "--speed-batch", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in spd_cases),
    )
    spd_got = [int(ln.strip()) for ln in p_spd.stdout.splitlines() if ln.strip()]
    if spd_got != spd_want:
        for i, (w, g) in enumerate(zip(spd_want, spd_got)):
            if w != g:
                raise RuntimeError(f"speed-batch[{i}] {spd_cases[i]} mismatch: ROM={w} vs C++={g}")

    # 3c) `--batch`: 31:$E3CA..$E3DE..RTS 16-bit travel arithmetic across randomized speeds/facings
    bat_cases = [
        (
            rng.randrange(65536),
            rng.choice((0, 1, 3, 4, 7, 880, 928, 1023, 32768, 65535)),
            rng.choice((0, 11)),
            rng.choice((0, 1, 2, 4, 8, 15, 16, 128, 255)),
            rng.choice((0, 1, 64, 192, 255)),
        )
        for _ in range(120)
    ]
    bat_want: List[int] = []
    mem_b = ReferenceCartridge(prg)
    cpu_b = MPU(memory=mem_b)
    for travel, speed, side, held, facing in bat_cases:
        mem_b[0x642], mem_b[0x643] = travel & 255, travel >> 8
        mem_b[0x32], mem_b[0x33] = speed & 255, speed >> 8
        mem_b[0x5FB], mem_b[0x1C], mem_b[0x517] = side, held, facing
        mem_b[0x1FE], mem_b[0x1FF] = 255, 1
        cpu_b.pc, cpu_b.sp, cpu_b.p = 0xE3CA, 0xFD, cpu_b.UNUSED
        for _ in range(80):
            if cpu_b.pc == 0x0200:
                break
            if cpu_b.pc == 0xE3D6:
                cpu_b.pc = 0xE3DE
            cpu_b.step()
        else:
            raise RuntimeError("31:$E3CA travel arithmetic exceeded bound")
        bat_want.append(int(mem_b[0x642]) | (int(mem_b[0x643]) << 8))

    p_bat = run_checked(
        [ct_exe, "--batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in bat_cases),
    )
    bat_got = [int(ln.strip()) for ln in p_bat.stdout.splitlines() if ln.strip()]
    if bat_got != bat_want:
        raise RuntimeError("control-travel --batch mismatch vs 6502")

    total = len(prof_want) + len(spd_want) + len(bat_want)
    return (
        f"31:$E3CA/$CE08/28:$8000 profile-batch ({len(prof_want)}); "
        f"speed-batch ({len(spd_want)}); travel-batch ({len(bat_want)}) == C++"
    ), total


def verify_field_prep_and_travel_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 8 compiled C++ field-prep, defender-outcome, inspection & travel suites."""
    suites = (
        "field-defender-preparation-tests",
        "defender-outcome-tests",
        "defensive-move-inspection-tests",
        "defense-affordability-tests",
        "field-interruption-tests",
        "control-travel-tests",
        "field-player-profile-tests",
        "field-comparison-content-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ field-prep, defender-outcome & control-travel suites PASS", len(suites)


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_arg: Optional[pathlib.Path] = None,
    pack_arg: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    def skipped_report(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "elapsed_sec": 0.0,
            "checks": [],
            "summary": reason,
        }

    if offline:
        return skipped_report("SKIPPED: --offline requested; field prep, postcompare & travel profile 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); field prep/travel profile parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "captain-prototype")
        resolve_binary(resolved_build, "defender-outcome-tests")
        resolve_binary(resolved_build, "control-travel-tests")
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge
    import verify_defender_outcome
    import verify_field_defender_preparation

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "verify_defender_outcome": verify_defender_outcome,
        "verify_field_defender_preparation": verify_field_defender_preparation,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_field_prep_travel_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_field_defender_preparation_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "field_defender_preparation", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_postcompare_and_defender_outcome_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "postcompare_and_defender_outcome", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_profiled_control_travel_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "profiled_control_travel", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_field_prep_and_travel_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_field_prep_travel_matrix", "status": "pass", "summary": s4, "cases": n4})

    elapsed = round(time.monotonic() - t0, 3)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "elapsed_sec": elapsed,
        "checks": checks,
        "summary": f"PASS: 6502 field prep, postcompare & profiled travel parity verified in {elapsed:.2f}s",
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON report.")
    args = parser.parse_args(argv)

    try:
        report = run_suite(
            build_dir=args.build_dir,
            analysis_dir=args.analysis_dir,
            rom_arg=args.rom,
            pack_arg=args.pack,
            offline=args.offline,
        )
    except Exception as exc:
        if args.json:
            err_report = {
                "schema": "captain.classic.parity_suite.v1",
                "suite": SUITE_NUMBER,
                "name": SUITE_NAME,
                "status": "fail",
                "ok": False,
                "skipped": False,
                "error": str(exc),
                "summary": f"FAIL: {exc}",
            }
            print(json.dumps(err_report, indent=2))
        else:
            print(f"FAIL: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        if report["skipped"]:
            print(report["summary"])
        else:
            labels = (
                "[1/4] Verifying 6502 Bank 28 $8224 field defender preparation...",
                "[2/4] Verifying 6502 Bank 26 $8E33 postcompare & $844B defender outcomes...",
                "[3/4] Verifying 6502 Bank 31 $E3CA & 28:$8000 profiled control travel...",
                "[4/4] Verifying 8 C++ field-prep, defender-outcome & control-travel suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
