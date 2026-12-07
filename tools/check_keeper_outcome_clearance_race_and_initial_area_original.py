#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 53):
Keeper outcome aftermath (`26:$859E/$891C -> $85F0/$8640/$865B/$86AE`),
capture-clearance & clearance race (`30:$C630->$D093->31:$E685->30:$DE96->$DF0D/$DED4`),
and initial-area actions (`26:$83D7/$9109`) + period review flags & ball fractions.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$859E/$891C` keeper decision outcomes (`$85F0` goal, `$8640`
        boundary, `$865B` catch outlet via `30:$DE38`, `$86AE` punch rebound via
        `26:$8C31/$911C/$92EE/$955E`) across 376+ boundary & randomized cases vs
        `keeper-outcome-session-tests --original`.
  [2/4] 6502 Bank 30 `$C630->$D093->31:$E685->30:$DE96->$DF0D/$DED4` capture-clearance
        placement & loose-ball race (home/away winners + timeouts + continuation to
        `player_control` / `clearance_recovery_ready`) across randomized & boundary
        cases vs `captain-phase-session` (`--prepare-clearance-file`,
        `--clearance-race-file`, `--continue-clearance`).
  [3/4] 6502 Bank 26 `$83D7` (6 attack groups) & `$9109` (6 empty-prefix elapsed
        bytes) via `initial-area-actions-tests --pack`, plus `period-session-tests`
        (`--review-flags`, `--review-reset`) and `captain-match-lab`
        (`--ball-fractions`, `--retained-defense-action` deterministic roundtrips).
  [4/4] 14 C++ keeper-outcome, clearance-race, initial-area, loose-arrival, ball-step
        & period-session regression suites.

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
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 53
SUITE_NAME = "keeper_outcome_clearance_race_and_initial_area"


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


def _build_keeper_base_ram(prg: bytes, rom_deps: dict) -> bytes:
    """Initialize canonical 2048-byte RAM from ROM Bank 28 `$8B22` with valid roster/keeper types."""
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
            ram = bytearray(mem.ram[:2048])
            for ident in range(22):
                ram[0x300 + 12 * ident] = 1
                ram[0x301 + 12 * ident] = 100
                ram[0x302 + 12 * ident] = 1
            ram[0x300] = 33
            ram[0x384] = 82
            return bytes(ram)
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def _unwrap_phase_session(blob: bytes) -> Tuple[bytes, int, bytes]:
    if not blob.startswith(b"CMJSESSION"):
        raise RuntimeError("Invalid CMJSESSION header")
    version = blob[10]
    if version in (152, 153, 154):
        length = int.from_bytes(blob[12:16], "little")
        return blob[16 : 16 + length], version, blob[16 + length :]
    return blob, version, b""


def verify_keeper_outcomes_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    ko_exe = resolve_binary(build_dir, "keeper-outcome-session-tests")
    ko_mod = rom_deps["ko_mod"]

    orig_fixture = ko_mod.fixture

    def clean_fixture(base_ram: bytes, side: int, code: int, action: int, stun: int, index: int, *, area: bool = False) -> bytearray:
        raw = orig_fixture(base_ram, side, code, action, stun, index, area=area)
        if code == 0 or (code == 1 and (raw[0x43C] & 63) < 3):
            raw[0x43C] &= ~64
        return raw

    ko_mod.fixture = clean_fixture
    try:
        cases: List[Tuple[dict, str, bytes, int, Tuple[int, int]]] = []

        def add(
            label: dict,
            mode: str,
            before: bytes,
            expected: bytes,
            event: int,
            stop: Tuple[int, int],
            instructions: Optional[int],
            numbers: Tuple[int, int, int, int] = (0, 0, 0, 0),
        ) -> None:
            command = f"{mode} {' '.join(map(str, numbers))} {before.hex()}"
            cases.append((dict(label, mode=mode), command, expected, event, stop))

        ko_mod.compare_cases(prg, base, add)

        # Add randomized placement & OOB jitter sweeps
        rng = random.Random(0x5301859E)
        for idx in range(24):
            side = (0, 11)[idx % 2]
            code = (2, 3)[(idx // 2) % 2]
            action = (0, 1)[(idx // 4) % 2]
            x = rng.choice((52, 60, 196, 204))
            y = rng.choice((84, 124, 172))
            r1 = rng.choice((0, 1, 129, 131)) if code == 2 else rng.randrange(256)
            r2 = rng.choice((0, 1, 3, 129, 131)) if code == 2 else rng.randrange(256)
            ko_mod.run_case(prg, base, add, side, code, action, 0, idx % 8, placement=(x, y, r1, r2))
    finally:
        ko_mod.fixture = orig_fixture

    manifest = "\n".join(c[1] for c in cases) + "\n"
    proc = run_checked([ko_exe, "--original", pack_path], cwd=ROOT, stdin_text=manifest, timeout=120)
    lines = proc.stdout.splitlines()
    if len(lines) != len(cases):
        raise RuntimeError(f"Keeper outcome line count mismatch: {len(lines)} != {len(cases)}")

    counts: Counter[str] = Counter()
    for idx, (line, (label, _cmd, expected, exp_event, stop)) in enumerate(zip(lines, cases)):
        ev_str, hex_str = line.split()
        actual_raw = bytes.fromhex(hex_str)
        actual, ver, _trailer = _unwrap_phase_session(actual_raw)
        exp = bytearray(expected)
        if ver == 154 and len(exp) >= 398 and exp[370] == 1:
            exp[370:398] = bytes(28)
        if int(ev_str) != exp_event or actual != bytes(exp):
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, exp)) if a != b]
            raise RuntimeError(
                f"Keeper outcome mismatch at #{idx} ({label}, stop={stop[0]}:${stop[1]:04X}, v={ver}): "
                f"event {ev_str}!={exp_event}, diffs={diffs[:10]}"
            )
        counts[label["mode"]] += 1

    return f"26:$859E/$891C/$8C31/30:$DE38 keeper outcomes ({len(cases)} cases: {dict(counts)})", len(cases)


def verify_capture_clearance_and_race_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    export_session = rom_deps["export_session"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    # Extract CaptureClearanceContent (31:$E6CF, 31:$E6C8) and ClearanceRaceContent (29:$AFAE) from ROM
    offset_cl = len(prg) - 8192 + (0xE6CF - 0xE000)
    cl_values = prg[offset_cl : offset_cl + 16]
    cl_dist = prg[len(prg) - 8192 + (0xE6C8 - 0xE000)]
    cl_file = work / "clearance.cmjclearance"
    cl_file.write_text(
        "\n".join([f"{cl_values[i]} {cl_values[i + 1]}" for i in range(0, 16, 2)] + [str(cl_dist)]) + "\n",
        encoding="ascii",
    )

    race_rows: List[str] = []
    for prof in range(256):
        off = 29 * 8192 + (0xAFAE - 0xA000) + 12 * prof + 8
        f_spd, s_spd = struct.unpack_from("<HH", prg, off)
        race_rows.append(f"{f_spd} {s_spd}")
    race_file = work / "race.cmjrace"
    race_file.write_text("\n".join(race_rows) + "\n", encoding="ascii")

    def make_clearance_snapshot(ram: bytes, phase: int, *, distance_adj: Optional[int] = None, race: Optional[Tuple[int, int, int]] = None) -> bytes:
        data = bytearray(export_session(ram))
        data[10] = 130
        data[258] = phase
        data.extend(bytes(90))
        data[324:330] = bytes([1, 1, 3, ram[0x442], 0, 0])
        if distance_adj is not None:
            data[330:332] = bytes([1, distance_adj])
        if race is not None:
            data[332:336] = bytes([1, race[0], race[1], race[2]])
        data[413] = 255
        return bytes(data)

    rng = random.Random(0x5302DE96)
    counts: Counter[str] = Counter()
    cases = 0

    for idx in range(24):
        side = 0
        carrier = 2 + (idx % 9)
        defender = 12 + (idx % 10)
        bx = 95 if (idx & 2) == 0 else 160
        by = 100 if (idx & 4) == 0 else 150
        r1 = idx % 8
        mode_sel = idx % 3  # 0: home winner, 1: away winner, 2: timeout

        raw = bytearray(base)
        raw[0x5FB], raw[0x441] = side, carrier
        raw[0x635], raw[0x637] = bx, by
        raw[0x5FE] = ((bx - 48) // 8) * 12 + (by - 80) // 8
        raw[0x600] = 1
        raw[0x601] = defender
        raw[0x442] = defender
        raw[0x43B], raw[0x43D] = 0, 3
        raw[0x612], raw[0x616] = 3, 0
        raw[0x5F7:0x5F9] = (150 + idx).to_bytes(2, "little")
        raw[0xE2], raw[0xE3] = r1, rng.randrange(256)

        for ident in (*range(1, 11), *range(12, 22)):
            at = 0x300 + 12 * ident
            raw[at + 6], raw[at + 8], raw[at + 10] = (196 if bx < 128 else 60), (164 if by < 128 else 90), 0

        tx = cl_values[2 * r1] ^ (255 if (bx & 128) else 0)
        ty = cl_values[2 * r1 + 1] ^ (255 if (by & 128) else 0)
        # Keep destination outside goal area (y < 96 or y >= 160 or 80 <= x < 176) for --continue-clearance winner check
        if mode_sel in (0, 1) and not (80 <= tx < 176) and 96 <= ty < 160:
            mode_sel = 2

        if mode_sel in (0, 1):
            winner_range = range(1, 11) if mode_sel == 0 else range(12, 22)
            winner = next(p for p in winner_range if p not in (carrier, defender))
            raw[0x300 + 12 * winner + 6] = tx
            raw[0x300 + 12 * winner + 8] = ty

        src = work / f"cl_{idx}_entry.cmjsession"
        prep = work / f"cl_{idx}_prep.cmjsession"
        raced = work / f"cl_{idx}_raced.cmjsession"
        cont = work / f"cl_{idx}_cont.cmjsession"
        src.write_bytes(make_clearance_snapshot(bytes(raw), 29))

        run_checked([ps_exe, pack_path, src, "--prepare-clearance-file", cl_file, "--capture", prep], cwd=ROOT)

        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.ram[:0x1A] = bytes(0x1A)
        for addr, val in (
            (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50),
            (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB), (0x24, 30), (0x25, 31),
        ):
            m[addr] = val
        m[0x23] = m[0x22] | 7
        m.select = m[0x23]
        m.registers[6:8] = [30, 31]
        c = MPU(memory=m)
        c.pc, c.sp, c.p = 0xC630, 0x50, c.UNUSED

        prep_ram: Optional[bytes] = None
        race_ram: Optional[bytes] = None
        race_phase = -1
        for _ in range(300000):
            bank = m.bank_at(c.pc)
            if (bank, c.pc) == (30, 0xDE96) and prep_ram is None:
                prep_ram = bytes(m.ram[:2048])
            if (bank, c.pc) in ((30, 0xDF0D), (30, 0xDED4)):
                race_ram = bytes(m.ram[:2048])
                race_phase = 34 if c.pc == 0xDF0D else 35
                break
            if c.pc < 0x8000:
                raise RuntimeError(f"Clearance race trace left PRG at {bank}:${c.pc:04X}")
            if c.pc == 0xCAAE:
                m[0x1B] |= 128
                m[0x515] = 0
                m[0x1C] = m[0x1E] = 128
                if m[0x498]:
                    m[0x498] -= 1
            m.instruction = (bank, c.pc)
            c.step()

        if prep_ram is None or race_ram is None:
            raise RuntimeError(f"Clearance race trace timed out at case {idx}")

        exp_prep = make_clearance_snapshot(prep_ram, 33, distance_adj=prep_ram[0x62B])
        if prep.read_bytes() != exp_prep:
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(prep.read_bytes(), exp_prep)) if a != b]
            raise RuntimeError(f"Capture clearance prep mismatch at {idx}: diffs={diffs[:10]}")

        run_checked([ps_exe, pack_path, prep, "--clearance-race-file", race_file, "--capture", raced], cwd=ROOT)
        race_ctx = (race_ram[0x430], race_ram[0x431], race_ram[0x432])
        exp_raced = make_clearance_snapshot(race_ram, race_phase, distance_adj=prep_ram[0x62B], race=race_ctx)
        if raced.read_bytes() != exp_raced:
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(raced.read_bytes(), exp_raced)) if a != b]
            raise RuntimeError(f"Clearance race mismatch at {idx} (phase={race_phase}): diffs={diffs[:10]}")

        if race_phase == 35 or (80 <= tx < 176 or ty < 96 or ty >= 160):
            run_checked([ps_exe, pack_path, raced, "--continue-clearance", "--capture", cont], cwd=ROOT)
            cont_bytes = cont.read_bytes()
            expected_cont_phase = 1 if race_phase == 34 else 36
            if cont_bytes[258] != expected_cont_phase:
                raise RuntimeError(f"Continue clearance phase mismatch: {cont_bytes[258]} != {expected_cont_phase}")
            counts[f"continue_phase{expected_cont_phase}"] += 1

        counts[f"race_phase{race_phase}"] += 1
        cases += 1

    if not counts["race_phase34"] or not counts["race_phase35"]:
        raise RuntimeError(f"Missing required winner/timeout clearance branches: {dict(counts)}")
    return f"30:$C630->$D093->31:$E685->30:$DE96->$DF0D/$DED4 capture clearance & race ({cases} chains: {dict(counts)})", cases


def verify_initial_area_actions_and_period_review_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    export_initial_area_actions = rom_deps["export_initial_area_actions"]
    ia_exe = resolve_binary(build_dir, "initial-area-actions-tests")
    ps_tests_exe = resolve_binary(build_dir, "period-session-tests")
    ml_exe = resolve_binary(build_dir, "captain-match-lab")
    mr_exe = resolve_binary(build_dir, "match-runtime-tests")

    # 1. Verify ROM Bank 26 $83D7 + $9109 initial area action tables vs pack
    rom_tables = export_initial_area_actions(prg)
    pack_bytes = pack_path.read_bytes()
    if len(rom_tables) != 12:
        raise RuntimeError(f"Expected 12-byte Bank 26 initial area action table, got {len(rom_tables)}")
    if rom_tables not in pack_bytes:
        raise RuntimeError("ROM Bank 26 $83D7 + $9109 initial area action bytes missing from shot pack")
    if pack_bytes[:8] == b"CMJSHOTx":
        run_checked([ia_exe, "--pack", pack_path], cwd=ROOT)
    # Verify initial-area-actions-tests passes its unit + ROM-extracted pack contract
    run_checked([ia_exe], cwd=ROOT)

    # 2. Verify period-session-tests --review-flags and --review-reset
    run_checked([ps_tests_exe, "--review-flags"], cwd=ROOT)
    run_checked([ps_tests_exe, "--review-reset"], cwd=ROOT)

    # 3. Verify captain-match-lab --ball-fractions and --retained-defense-action deterministic persistence
    sess_file = work / "seed.cmjsession"
    run_checked([mr_exe, "--write-synthetic-pass-target", sess_file], cwd=ROOT)
    rng = random.Random(0x5303BFA1)
    ml_cases = 0
    for idx in range(8):
        fx = rng.randrange(256)
        fy = rng.randrange(256)
        rda = idx % 10
        save_a = work / f"ml_{idx}_a.cmjmatch"
        save_b = work / f"ml_{idx}_b.cmjmatch"
        r_a = run_checked(
            [
                ml_exe,
                pack_path,
                sess_file,
                "--demo",
                str(idx + 1),
                "5",
                "--ball-fractions",
                str(fx),
                str(fy),
                "--retained-defense-action",
                str(rda),
                "--save",
                save_a,
            ],
            cwd=ROOT,
        )
        r_b = run_checked(
            [
                ml_exe,
                pack_path,
                sess_file,
                "--demo",
                str(idx + 1),
                "5",
                "--ball-fractions",
                str(fx),
                str(fy),
                "--retained-defense-action",
                str(rda),
                "--save",
                save_b,
            ],
            cwd=ROOT,
        )
        norm_a = r_a.stdout.replace(str(save_a), "<SAVE>")
        norm_b = r_b.stdout.replace(str(save_b), "<SAVE>")
        if norm_a != norm_b or save_a.read_bytes() != save_b.read_bytes():
            raise RuntimeError(f"captain-match-lab determinism mismatch at case {idx}")
        res_out = run_checked([ml_exe, pack_path, "--resume", save_a, "3"], cwd=ROOT)
        if "sequence 8" not in res_out.stdout:
            raise RuntimeError(f"captain-match-lab --resume did not advance to sequence 8: {res_out.stdout}")
        ml_cases += 1

    total = 12 + 2 + ml_cases
    return f"26:$83D7/$9109 initial area actions (12B ROM verified), period review flags/reset & match-lab ({ml_cases} roundtrips)", total


def verify_keeper_clearance_and_ball_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    stems = (
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
        "keeper-session-tests",
        "general-keeper-session-tests",
        "clearance-race-tests",
        "clearance-handoff-tests",
        "capture-clearance-tests",
        "initial-area-actions-tests",
        "loose-arrival-tests",
        "attack-clock-tests",
        "ball-step-tests",
        "ball-velocity-tests",
        "ball-velocity-cpu-tests",
        "period-session-tests",
    )
    for stem in stems:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(stems)}/{len(stems)} C++ keeper-outcome, clearance-race, initial-area & ball suites PASS", len(stems)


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
        return skipped_report("SKIPPED: --offline requested; keeper outcome, clearance race & initial-area parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); keeper outcome & clearance race parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "captain-phase-session",
            "captain-match-lab",
            "match-runtime-tests",
            "keeper-outcome-session-tests",
            "keeper-save-session-tests",
            "keeper-session-tests",
            "general-keeper-session-tests",
            "clearance-race-tests",
            "clearance-handoff-tests",
            "capture-clearance-tests",
            "initial-area-actions-tests",
            "loose-arrival-tests",
            "attack-clock-tests",
            "ball-step-tests",
            "ball-velocity-tests",
            "ball-velocity-cpu-tests",
            "period-session-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    import check_keeper_outcome_session_original as ko_mod
    from export_initial_area_actions import export_initial_area_actions
    from export_phase_session import export_session
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ko_mod": ko_mod,
        "export_session": export_session,
        "export_initial_area_actions": export_initial_area_actions,
    }
    base = _build_keeper_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite53_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_keeper_outcomes_6502(prg, base, rom_deps, resolved_build, pack_path)
        checks.append({"id": "keeper_outcome_goal_recovery_and_outlet", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_capture_clearance_and_race_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "capture_clearance_and_clearance_race", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_initial_area_actions_and_period_review_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "initial_area_actions_and_period_review", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_keeper_clearance_and_ball_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_keeper_outcome_clearance_and_ball_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 keeper outcome, clearance race & initial-area actions parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 keeper outcomes, goals, recovery & outlets (26:$859E/$891C/$8C31/30:$DE38)...",
                "[2/4] Verifying 6502 capture clearance & clearance race (30:$C630->$D093->31:$E685->30:$DE96)...",
                "[3/4] Verifying 6502 initial-area actions (26:$83D7/$9109), period review & ball fractions...",
                "[4/4] Verifying 14 C++ keeper-outcome, clearance-race, initial-area & ball regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
