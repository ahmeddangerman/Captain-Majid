#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 51):
Generic (`type=0`) field AI candidate & pass/fallback plan (`28:$875D/$87B0`, `28:$8BBE`),
generic route-1 goal-area candidate & pass/action4 plan (`26:$8298->$829D`, `28:$87B0`),
and generic field / goal-area pass-defense selection (`28:$863F->$8629`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 28 `$875D/$87B0` + `$8BBE` generic (`type=0`, `flags=0/128`,
        `alt=0/23/35`) field AI candidate & pass/shot/action2/fallback plan across
        boundary + randomized `(actor, x, y, first, second, teammate positions)` vs
        `ai-action-candidate-tests --generic-field-plan`.
  [2/4] 6502 Bank 26 `$8298->$829D` + Bank 28 `$87B0` generic route-1 goal-area AI
        candidate & pass/action4 plan across boundary + randomized `(actor, flags,
        alt, x, y, variant, first, second, teammate positions)` vs
        `ai-action-candidate-tests --generic-goal-area`.
  [3/4] 6502 Bank 28 `$863F->$8629` generic field pass-defense selection across
        boundary + randomized `(actor, flags, alt, x, y, random, variant, teammates)`
        vs `ai-action-candidate-tests --pass-defender-generic`, plus generic
        goal-area pass-defense selection (`$0621=2, $043B=1`) across all 256 random
        bytes x 5 observed generic defenders (`1,280` cases + out-of-scope atomic
        rejections) vs `ai-action-candidate-tests --area-pass-defender-generic`.
  [4/4] 9 C++ generic AI, pass-defense, affordability & pass-target regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
import os
import pathlib
import random
import subprocess
import sys
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 51
SUITE_NAME = "generic_ai_field_area_and_pass_defense"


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


def _build_base_ram(prg: bytes, rom_deps: dict) -> bytes:
    """Initialize canonical 2048-byte stage-3 generic RAM from ROM Bank 28 `$8B22`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [28, 29]
    mem[0x24], mem[0x25], mem[0x23] = 28, 29, 7
    mem.select = 7
    mem[0x2B] = 3
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x8B22, 0xFD, cpu.UNUSED
    for _ in range(10000):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048])
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def verify_generic_field_ai_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    original_candidate = rom_deps["original_candidate"]
    original_choice = rom_deps["original_choice"]
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")

    rng = random.Random(0x5101A1F1)
    samples: List[Tuple[int, ...]] = []
    wanted: List[str] = []
    counts: Counter[str] = Counter()

    # Deterministic boundary matrix across generic field actors 12..21
    grid_rows: List[Tuple[int, int, int, int, int, int, int, List[int]]] = []
    for actor in range(12, 22):
        for flags, alt in ((0, 0), (128, 35)):
            for x in (80, 112, 160, 200):
                for y in (84, 124, 172):
                    for first in range(8):
                        for second in (0, 127, 255):
                            for pattern in (0, 1):
                                positions: List[int] = []
                                for player in range(12, 22):
                                    px = 200 if pattern == 0 else 60 + 10 * (player - 12)
                                    py = 80 + 8 * (player - 12)
                                    positions.extend((px, py))
                                grid_rows.append((flags, alt, actor, x, y, first, second, positions))

    # Add randomized quadrant / flag / coordinate sweeps
    for _ in range(360):
        actor = rng.randrange(12, 22)
        flags, alt = rng.choice(((0, 0), (128, 35), (128, 48), (128, 70), (128, 117)))
        x = rng.choice((49, 64, 95, 112, 128, 159, 175, 192, 206))
        y = rng.choice((80, 96, 112, 124, 144, 159, 175))
        first = rng.randrange(256)
        second = rng.randrange(256)
        positions = []
        for _p in range(12, 22):
            positions.extend((rng.randrange(52, 204), rng.randrange(84, 172)))
        grid_rows.append((flags, alt, actor, x, y, first, second, positions))

    for flags, alt, actor, x, y, first, second, positions in grid_rows:
        raw = bytearray(base)
        raw[0x441], raw[0x5FB], raw[0x621], raw[0x44E] = actor, 11, 0, 0
        off = 0x300 + 12 * actor
        raw[off : off + 3] = bytes((0, flags, alt))
        raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = x, y, first, second
        raw[0x5FC] = raw[0x638] = 250
        for idx, player in enumerate(range(12, 22)):
            raw[0x306 + 12 * player] = positions[idx * 2]
            raw[0x308 + 12 * player] = positions[idx * 2 + 1]

        candidate = original_candidate(prg, raw)
        suffix = "unsupported"
        if candidate[2] == 2:
            final = original_choice(prg, raw)
            if final[0x43B] == 2 and final[0x43C] == 0 and final[0x5FC] == 250 and final[0x638] == 250:
                suffix = f"2 0 {final[0xE2]} -1 -1"
                counts["fallback"] += 1
            elif final[0x43B] == 1 and final[0x43C] == 0 and 12 <= final[0x5FC] <= 21 and final[0x638] < 240:
                suffix = f"1 0 {final[0xE2]} {final[0x5FC]} {final[0x638]}"
                counts["pass"] += 1
            else:
                counts["guarded_cand2"] += 1
        elif candidate[2] == 1:
            final = original_choice(prg, raw)
            if (final[0x43B], final[0x43C], final[0xE2]) != (0, 0, first):
                raise RuntimeError("Unexpected generic ordinary shot state from 28:$875D")
            suffix = f"0 0 {first} -1 -1"
            counts["shot"] += 1
        elif candidate[2] == 3:
            final = original_choice(prg, raw)
            if (final[0x43B], final[0x43C], final[0xE2]) != (2, 0, first):
                raise RuntimeError("Unexpected generic action2 state from 28:$875D")
            suffix = f"2 0 {first} -1 -1"
            counts["action2"] += 1
        else:
            counts["non_pass_cand"] += 1

        samples.append((flags, alt, actor, x, y, first, second, *positions))
        wanted.append(" ".join(map(str, candidate)) + " " + suffix)

    stdin_blob = "".join(" ".join(map(str, row)) + "\n" for row in samples)
    proc = run_checked([ai_exe, "--generic-field-plan", pack_path], cwd=ROOT, stdin_text=stdin_blob, timeout=120)
    actual = proc.stdout.splitlines()
    if len(actual) != len(wanted):
        raise RuntimeError(f"Generic field AI output count mismatch: {len(actual)} != {len(wanted)}")
    for row, exp, got in zip(samples, wanted, actual):
        if got != exp:
            raise RuntimeError(f"Generic field AI mismatch {row[:7]}: original={exp!r}, native={got!r}")
    for req in ("pass", "fallback", "shot", "action2"):
        if not counts[req]:
            raise RuntimeError(f"Missing required generic field AI branch: {req}")
    return f"28:$875D/$87B0 generic field AI ({len(samples)} cases: {dict(counts)})", len(samples)


def verify_generic_goal_area_ai_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    original_goal_area = rom_deps["original_goal_area"]
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")

    rng = random.Random(0x510260A1)
    samples: List[Tuple[int, ...]] = []
    wanted: List[str] = []
    counts: Counter[str] = Counter()

    cases: List[Tuple[int, int, int, int, int, int, int, int, List[int]]] = []
    for actor in range(12, 22):
        for flags, alt in ((0, 0), (128, 35)):
            for x, y in ((51, 124), (204, 131), (75, 100)):
                for first in range(8):
                    for second in (0, 127, 255):
                        for variant in (1, 2):
                            for pattern in (0, 1):
                                positions: List[int] = []
                                for player in range(12, 22):
                                    px = 80 if pattern == 0 else 60 + 10 * (player - 12)
                                    py = 80 + 8 * (player - 12)
                                    positions.extend((px, py))
                                cases.append((flags, alt, actor, x, y, first, second, variant, positions))

    for _ in range(360):
        actor = rng.randrange(12, 22)
        flags, alt = rng.choice(((0, 0), (128, 35), (128, 48), (128, 70), (128, 117)))
        x = rng.choice((49, 52, 60, 76, 79, 176, 196, 204))
        y = rng.choice((96, 108, 124, 132, 148, 159))
        first = rng.randrange(256)
        second = rng.randrange(256)
        variant = rng.choice((1, 2))
        positions = []
        for _p in range(12, 22):
            positions.extend((rng.randrange(52, 204), rng.randrange(84, 172)))
        cases.append((flags, alt, actor, x, y, first, second, variant, positions))

    for flags, alt, actor, x, y, first, second, variant, positions in cases:
        raw = bytearray(base)
        raw[0x441], raw[0x5FB], raw[0x621], raw[0x44E], raw[0x600] = actor, 11, 1, variant, 0
        off = 0x300 + 12 * actor
        raw[off : off + 3] = bytes((0, flags, alt))
        raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = x, y, first, second
        raw[0x5FC] = raw[0x638] = 250
        for idx, player in enumerate(range(12, 22)):
            raw[0x306 + 12 * player] = positions[idx * 2]
            raw[0x308 + 12 * player] = positions[idx * 2 + 1]

        candidate, after = original_goal_area(prg, raw)
        suffix = "unsupported"
        if after is not None:
            action, subtype = after[0x43B], after[0x43C]
            if action not in (1, 4) or subtype:
                raise RuntimeError(f"Unexpected generic goal-area candidate result: action={action}, subtype={subtype}")
            target = after[0x5FC] if action == 1 else -1
            cell = after[0x638] if action == 1 else -1
            suffix = f"{action} {subtype} {after[0xE2]} {target} {cell}"
            counts[f"action{action}"] += 1
        else:
            counts["guarded"] += 1

        samples.append((flags, alt, actor, x, y, first, second, variant, *positions))
        wanted.append(" ".join(map(str, candidate)) + " " + suffix)

    stdin_blob = "".join(" ".join(map(str, row)) + "\n" for row in samples)
    proc = run_checked([ai_exe, "--generic-goal-area", pack_path], cwd=ROOT, stdin_text=stdin_blob, timeout=120)
    actual = proc.stdout.splitlines()
    if len(actual) != len(wanted):
        raise RuntimeError(f"Generic goal-area AI output count mismatch: {len(actual)} != {len(wanted)}")
    for row, exp, got in zip(samples, wanted, actual):
        if got != exp:
            raise RuntimeError(f"Generic goal-area AI mismatch {row[:8]}: original={exp!r}, native={got!r}")
    if not counts["action1"] or not counts["action4"] or not counts["guarded"]:
        raise RuntimeError(f"Missing required generic goal-area branch coverage: {dict(counts)}")
    return f"26:$8298->$829D generic goal-area AI ({len(samples)} cases: {dict(counts)})", len(samples)


def _trace_generic_pass_defense_6502(prg: bytes, raw: bytearray, actor: int, *, goal_area: bool) -> Tuple[int, int]:
    MPU = _ROM_DEPS["MPU"]
    ObservedCartridge = _ROM_DEPS["ObservedCartridge"]
    memory = ObservedCartridge(prg, raw, None, set())
    memory.registers[6:8] = [28, 29]
    memory[0x24], memory[0x25] = 28, 29
    memory[0x23] = memory[0x22] | 7
    memory.select = memory[0x23]
    memory[0x1FE], memory[0x1FF] = 0x28, 0x86
    cpu = MPU(memory=memory)
    cpu.pc, cpu.sp, cpu.p, cpu.a = 0x863F, 0xFD, cpu.UNUSED, actor
    for _ in range(20000):
        if memory.bank_at(cpu.pc) == 28 and cpu.pc == 0x8629:
            return int(memory[0x43D]), int(memory[0x43E])
        if cpu.pc < 0x8000 or cpu.pc in (0xCAAE, 0xCB0F):
            raise RuntimeError(f"Unexpected boundary ${cpu.pc:04X}")
        memory.instruction = (memory.bank_at(cpu.pc), cpu.pc)
        cpu.step()
    raise RuntimeError("28:$863F generic pass defense exceeded instruction bound")


_ROM_DEPS: Dict[str, Any] = {}


def verify_generic_pass_defense_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    _ROM_DEPS.update(rom_deps)
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")

    rng = random.Random(0x5103D3F1)
    # Part A: Field generic pass defense (--pass-defender-generic)
    samples: List[Tuple[int, ...]] = []
    wanted: List[Tuple[int, int]] = []
    out_of_scope: Counter[str] = Counter()

    grid_cases: List[Tuple[int, int, int, int, int, int, int, List[int]]] = []
    base_teammates = [base[0x300 + 12 * i] for i in range(1, 11)]
    for actor in range(12, 22):
        for flags, alt in ((0, 0), (128, 23)):
            for x in (80, 108, 124, 159, 200):
                for y in (84, 108, 124, 172):
                    for rand_val in range(8):
                        for variant in (0, 1):
                            grid_cases.append((actor, flags, alt, x, y, rand_val, variant, base_teammates))

    for _ in range(320):
        actor = rng.randrange(12, 22)
        flags, alt = rng.choice(((0, 0), (128, 23), (128, 35)))
        x = rng.randrange(48, 208)
        y = rng.randrange(80, 176)
        rand_val = rng.randrange(256)
        variant = rng.choice((0, 1))
        teammates = [rng.choice((0, 1, 7, 23, 35)) for _ in range(10)]
        grid_cases.append((actor, flags, alt, x, y, rand_val, variant, teammates))

    for actor, flags, alt, x, y, rand_val, variant, teammates in grid_cases:
        raw = bytearray(base)
        off = 0x300 + 12 * actor
        raw[off + 1 : off + 3] = bytes((flags, alt))
        for idx, ttype in enumerate(teammates, start=1):
            raw[0x300 + 12 * idx] = ttype
        raw[0x635], raw[0x637], raw[0xE2], raw[0x621], raw[0x44E] = x, y, rand_val, 0, variant
        try:
            res = _trace_generic_pass_defense_6502(prg, raw, actor, goal_area=False)
        except RuntimeError as exc:
            if not str(exc).startswith("Unexpected boundary "):
                raise
            out_of_scope[str(exc)] += 1
            continue
        samples.append((actor, flags, alt, x, y, rand_val, variant, *teammates))
        wanted.append(res)

    proc = run_checked(
        [ai_exe, "--pass-defender-generic", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in samples),
        timeout=120,
    )
    lines = proc.stdout.splitlines()
    if len(lines) != len(wanted):
        raise RuntimeError(f"Generic pass-defense count mismatch: {len(lines)} != {len(wanted)}")
    counts: Counter[str] = Counter()
    for sample, exp, line in zip(samples, wanted, lines):
        if line == "unsupported":
            counts["field_guarded"] += 1
            continue
        if line not in ("0", "1", "2") or exp != (int(line), 0):
            raise RuntimeError(f"Generic field pass-defense mismatch {sample[:7]}: orig={exp}, native={line}")
        counts[f"field_action_{line}"] += 1
    for action_id in ("0", "1", "2"):
        if not counts[f"field_action_{action_id}"]:
            raise RuntimeError(f"Missing field pass-defense action {action_id}: {dict(counts)}")

    # Part B: Goal-area generic pass defense (--area-pass-defender-generic)
    area_samples: List[Tuple[int, int, int, int, int, int]] = []
    area_wanted: List[int] = []
    for ident, x, y in ((13, 76, 132), (14, 76, 132), (15, 76, 132), (18, 76, 132), (20, 77, 116)):
        for rand_val in range(256):
            raw = bytearray(base)
            raw[0x635], raw[0x637], raw[0xE2], raw[0x621], raw[0x44E], raw[0x43B] = x, y, rand_val, 2, 0, 1
            action, subtype = _trace_generic_pass_defense_6502(prg, raw, ident, goal_area=True)
            if subtype != 0 or action not in (2, 4):
                raise RuntimeError(f"Unexpected generic goal-area pass-defense outcome {(ident, x, y, rand_val)}: {(action, subtype)}")
            area_samples.append((ident, 0, 0, x, y, rand_val))
            area_wanted.append(action)

    # Plus out-of-scope atomic rejections
    reject_rows = [
        (13, 128, 0, 76, 132, 0),
        (13, 0, 35, 76, 132, 0),
        (12, 0, 0, 76, 132, 0),
        (20, 0, 0, 76, 132, 0),
        (13, 0, 0, 120, 124, 0),
    ]
    all_area = area_samples + reject_rows
    proc_area = run_checked(
        [ai_exe, "--area-pass-defender-generic", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in all_area),
        timeout=60,
    )
    area_lines = proc_area.stdout.splitlines()
    if len(area_lines) != len(all_area):
        raise RuntimeError("Generic area pass-defense output count mismatch")
    for row, exp_act, got_str in zip(area_samples, area_wanted, area_lines[: len(area_samples)]):
        if got_str != str(exp_act):
            raise RuntimeError(f"Generic area pass-defense mismatch {row}: orig={exp_act}, native={got_str}")
        counts[f"area_action_{got_str}"] += 1
    for row, got_str in zip(reject_rows, area_lines[len(area_samples) :]):
        if got_str != "unsupported":
            raise RuntimeError(f"Out-of-scope generic area pass-defense accepted {row}: {got_str}")
        counts["area_rejected"] += 1

    total = len(samples) + len(all_area)
    return f"28:$863F->$8629 generic field ({len(samples)}) + goal-area ({len(all_area)}) pass defense ({dict(counts)})", total


def verify_generic_ai_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    stems = (
        "ai-action-candidate-tests",
        "defender-selection-tests",
        "defensive-move-inspection-tests",
        "defense-affordability-tests",
        "pass-target-tests",
        "pass-distance-tests",
        "pass-distance-cpu-tests",
        "classic-field-pass-session-tests",
        "classic-home-pass-target-session-tests",
    )
    for stem in stems:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(stems)}/{len(stems)} C++ generic AI, pass-defense & pass-target suites PASS", len(stems)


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
        return skipped_report("SKIPPED: --offline requested; generic AI field/area/pass-defense parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); generic AI parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "ai-action-candidate-tests",
            "defender-selection-tests",
            "defensive-move-inspection-tests",
            "defense-affordability-tests",
            "pass-target-tests",
            "pass-distance-tests",
            "pass-distance-cpu-tests",
            "classic-field-pass-session-tests",
            "classic-home-pass-target-session-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_ai_field_candidate_original import original_candidate
    from check_ai_field_plan_original import original_choice
    from check_generic_goal_area_ai_original import original as original_goal_area
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "original_candidate": original_candidate,
        "original_choice": original_choice,
        "original_goal_area": original_goal_area,
    }
    base = _build_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    s1, n1 = verify_generic_field_ai_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "generic_field_ai_candidate_and_plan", "status": "pass", "summary": s1, "cases": n1})

    s2, n2 = verify_generic_goal_area_ai_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "generic_goal_area_ai_candidate_and_plan", "status": "pass", "summary": s2, "cases": n2})

    s3, n3 = verify_generic_pass_defense_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "generic_field_and_goal_area_pass_defense", "status": "pass", "summary": s3, "cases": n3})

    s4, n4 = verify_generic_ai_cpp_matrix(resolved_build)
    checks.append({"id": "cpp_generic_ai_and_pass_target_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 generic field AI, goal-area AI & pass-defense parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 generic field AI candidate & pass/fallback plan (28:$875D/$87B0/$8BBE)...",
                "[2/4] Verifying 6502 generic route-1 goal-area AI & pass/action4 plan (26:$8298->$829D)...",
                "[3/4] Verifying 6502 generic field & goal-area pass-defense selection (28:$863F->$8629)...",
                "[4/4] Verifying 9 C++ generic AI, pass-defense & pass-target regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
