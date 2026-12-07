#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 49):
Contiguous area-shot pipeline (`--original` & `--runtime-original`),
keeper-area entry & route-1 home area-menu opening (`26:$8B4A->$8B73->30:$D5E5`),
and keeper-reentry / scored-restart runtime parity.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Contiguous clear-flight area-shot pipeline (`26:$8301->$83CE/$83D1->$83D4->
        $840B->$8410`, `30:$DCFD->$DD08`, `31:$E773->$E7B4/$E7CC/$E7CF`, `30:$DD1C`,
        `26:$8509/$8900->$8917/$852F->$8599` + `26:$85BF/$85DD` goal kickoff, catch
        outlet & punch rebound) across 60 chains vs `area-shot-pipeline-tests`
        (`--original` AND `--runtime-original`).
  [2/4] Defended & terminal block/deflection/race area-shot chains (`26:$8301->$8385->
        $8399->$83F5`, `26:$8BDF` vs `30:$C630->$D093->31:$E685->deflection->race->
        26:$8BE5->recovery/boundary restarts`) across 46 chains vs
        `area-shot-pipeline-tests` (`--original` AND `--runtime-original`).
  [3/4] Live `py65` Bank 26 `$8B4A->$8B73` keeper-area entry (incl. out-of-area
        geometry rejections) & `26:$8B73->30:$D5E5` route-1 home area-menu opening
        (stale-cell radius-10 rescan, RNG keeper insertion, stunned/penalized GK
        suppression, `side=11`/`route=2` rejections & `CMJSESSION`/`CMJMATCH`
        roundtrips) vs `classic-area-menu-session-tests --observations`.
  [4/4] 12 C++ area-shot pipeline, area-menu, keeper-reentry, keeper-event,
        keeper-position & scored-restart regression suites.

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
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 49
SUITE_NAME = "area_shot_pipeline_and_keeper_reentry"
FIELD_IDS = (*range(1, 11), *range(12, 22))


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


def _word(raw: Any, addr: int) -> int:
    return int(raw[addr]) | (int(raw[addr + 1]) << 8)


def _put_word(raw: bytearray, addr: int, val: int) -> None:
    raw[addr : addr + 2] = int(val).to_bytes(2, "little")


def _projected_pipeline(
    raw: Any,
    phase: int,
    *,
    projection_fn: Any,
    trajectory: bool = False,
    flight: bool = False,
    decision: bool = False,
    sequence: Optional[int] = None,
) -> List[int]:
    n = int(raw[0x600])
    staged = [n, *[int(raw[0x601 + i]) for i in range(n)], *([0] * (5 - n)),
              int(raw[0x62A]), int(raw[0x43C]), int(raw[0x44E]), int(raw[0x62C])]
    staged += [int(raw[0x62B]), int(raw[0x638]), int(raw[0x61A]), 0] if flight else [0] * 4
    if trajectory:
        no_vel = phase in (29, 32, 33, 34, 35, 36, 37, 94, 95)
        staged += [
            _word(raw, 0x634),
            _word(raw, 0x636),
            0 if no_vel else _word(raw, 0x639),
            0 if no_vel else _word(raw, 0x63B),
            int(raw[0x62C]),
            int(raw[0x61B]),
        ]
    else:
        staged += [0] * 6
    if decision:
        if phase == 55:
            staged += [int(raw[0x612]), 0, 0, 0]
        else:
            staged += [int(raw[0x612]), int(raw[0x43D]), int(raw[0x43E]), int(raw[0x445])]
    else:
        staged += [0] * 4
    staged += [int(raw[0x28]), int(raw[0x29]), int(raw[0x629])]
    data = bytearray(raw)
    if sequence is not None:
        data[0x612] = sequence
    return staged + projection_fn(data, phase, 4294967295)


def _run_pipeline_part(
    rom_path: pathlib.Path,
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    vel_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[Tuple[str, int], Tuple[str, int]]:
    """Trace all 106 contiguous area-shot pipeline chains in 6502 and verify
    both `--original` and `--runtime-original` modes of `area-shot-pipeline-tests`."""
    cpu_at = rom_deps["cpu_at"]
    until = rom_deps["until"]
    projection = rom_deps["projection"]
    fixture = rom_deps["fixture"]
    DEFLECTION = rom_deps["DEFLECTION"]
    RACE_WINNER = rom_deps["RACE_WINNER"]
    RACE_TIMEOUT = rom_deps["RACE_TIMEOUT"]
    OUTCOMES = rom_deps["OUTCOMES"]
    OUTLET = rom_deps["OUTLET"]
    RECOVERED = rom_deps["RECOVERED"]
    RESTARTS = rom_deps["RESTARTS"]
    observe = rom_deps["observe"]

    pipeline_exe = resolve_binary(build_dir, "area-shot-pipeline-tests")
    clearance = work / "clearance.cmjclearance"
    race = work / "race.cmjrace"
    run_checked([sys.executable, ROOT / "tools" / "export_capture_clearance.py", rom_path, clearance], cwd=ROOT)
    run_checked([sys.executable, ROOT / "tools" / "export_clearance_race.py", rom_path, race], cwd=ROOT)

    rng = random.Random(0x00583D1)
    commands: List[str] = []
    expected: List[List[int]] = []
    labels: List[Dict[str, Any]] = []
    coverage: Counter[str] = Counter()

    def add(
        case: int,
        mode: str,
        before: bytes,
        final: bytes,
        phase: int,
        *,
        ack: bool = False,
        choice: int = 0,
        trajectory: bool = False,
        flight: bool = False,
        decision: bool = False,
        sequence: Optional[int] = None,
        presentation: Optional[bytes] = None,
    ) -> None:
        src = presentation or final
        facing, motion = int(src[0x517]), int(src[0x532])
        commands.append(
            f"step {int(ack)} {facing} {motion} {choice} 3 {int(before[0x308])} {int(final[0x615])} {before.hex()}\n"
        )
        represented = bytearray(final)
        if decision and case < 60 and case % 11 == 0:
            represented[0x43D] = represented[0x43E] = represented[0x445] = 0
        expected.append(
            _projected_pipeline(
                represented,
                phase,
                projection_fn=projection,
                trajectory=trajectory,
                flight=flight,
                decision=decision,
                sequence=sequence,
            )
        )
        labels.append(
            {
                "case": case,
                "mode": mode,
                "phase": phase,
                "owner": int(before[0x441]),
                "defenders": int(before[0x600]),
            }
        )
        coverage[mode] += 1

    def snap(m: Any) -> bytes:
        return bytes(m.ram[:2048])

    # Part 1: 60 clear-flight area-shot chains
    for case in range(60):
        raw = fixture(base, case, rng)
        raw[0x5F9] = 0
        _put_word(raw, 0x5F7, 31 + case * 3)
        raw[0x28], raw[0x29], raw[0x629] = case % 4, (case // 4) % 4, 2
        raw[0x616] = 0
        raw[0x612] = 0
        raw[0x617] = 0
        raw[0x621] = 1
        raw[0x61B] = 0
        raw[0x30A] = 6 if case % 11 == 0 else 0
        for ident in range(1, 11):
            at = 0x300 + 12 * ident
            raw[at + 6], raw[at + 8], raw[at + 9], raw[at + 10] = 196, 164, 233, 0
        count = case % 5
        actions = [4 if raw[0x601 + i] == 0 else (5 if i % 2 else 6) for i in range(count)]
        raw[0x60B:0x60F] = bytes(actions + [255] * (4 - count))
        raw[0x442] = 0
        raw[0x43D] = 3
        raw[0xE2], raw[0xE3] = 64, 64
        _put_word(raw, 0x61C, (0, 1, 4, 8, 16, 32, 256, 65535)[case % 8])
        raw[0x300] = 1
        _put_word(raw, 0x301, 400)
        raw[0x307] = case % 32
        raw[0x308] = 107 + case % 33
        m, c = cpu_at(prg, raw, 0x8301 if count else 0x83D1)
        commands.append(f"start {81 if count else 88} {bytes(raw).hex()}\n")
        for _ in range(count):
            before = snap(m)
            until(m, c, {(26, 0x83CE), (26, 0x83D1)})
            phase = 88 if m[0x616] == count else 87
            add(case, "defender-skip", before, snap(m), phase)
            if phase == 87:
                until(m, c, {(26, 0x8301)})
        before = snap(m)
        until(m, c, {(26, 0x83D4)})
        add(case, "prefix-clock", before, snap(m), 90)
        before = snap(m)
        until(m, c, {(26, 0x840B)})
        add(case, "movement-xp", before, snap(m), 93)
        before = snap(m)
        until(m, c, {(26, 0x8410)})
        presented = snap(m)
        until(m, c, {(30, 0xDCFD)})
        add(case, "script8-clock", before, snap(m), 45, ack=True, presentation=presented)
        before = snap(m)
        until(m, c, {(30, 0xDD08)})
        add(case, "approach", before, snap(m), 46, flight=True)
        before = snap(m)
        stop = until(m, c, {(31, 0xE773), (31, 0xE7CF)})
        phase = 47 if stop[1] == 0xE773 else 50
        add(case, "flight-setup", before, snap(m), phase, trajectory=True, flight=True)
        for _ in range(64):
            if phase != 47:
                break
            before = snap(m)
            c.pc = 0xE778
            stop = until(m, c, {(31, 0xE7B4), (31, 0xE7CC)})
            phase = 48 if stop[1] == 0xE7B4 else 49
            add(case, "flight-cell", before, snap(m), phase, trajectory=True, flight=True)
            if phase == 48:
                before = snap(m)
                until(m, c, {(31, 0xE773)})
                add(case, "flight-callback", before, snap(m), 47, trajectory=True, flight=True)
                phase = 47
        else:
            raise RuntimeError("Flight bound exceeded")
        if m[0x600]:
            raise RuntimeError("Unexpected defended arrival in clear-flight chain")
        before = snap(m)
        until(m, c, {(30, 0xDD1C)})
        add(case, "keeper-arrival", before, snap(m), 52, trajectory=True, flight=True)
        before = snap(m)
        stop = until(m, c, {(26, 0x8509), (26, 0x8900)})
        phase = 53 if stop[1] == 0x8509 else 54
        add(case, "keeper-entry", before, snap(m), phase, trajectory=True, flight=True)
        sequence = int(m[0x612])
        choice = case % 2
        before = snap(m)
        if phase == 54:
            until(m, c, {(26, 0x8917)})
            phase = 55
            add(case, "stunned-comparison", before, snap(m), phase, trajectory=True, flight=True, decision=True, sequence=sequence)
        else:
            m[0x43D], m[0x43E], m[0x621] = choice, 0, 4
            c.pc = 0x852F
            until(m, c, {(26, 0x8599)})
            phase = 56
            add(case, "keeper-comparison", before, snap(m), phase, ack=True, choice=choice, trajectory=True, flight=True, decision=True, sequence=sequence)
        before = snap(m)
        c.pc = 0x891C if phase == 55 else 0x859E
        stop, _ = observe(m, c, OUTCOMES)
        phase = OUTCOMES[stop][0]
        final = snap(m)
        add(case, "outcome", before, final, phase, ack=True, trajectory=True, flight=(phase == 59), decision=(phase == 59), sequence=sequence)
        coverage[f"outcome-{phase}"] += 1
        before = final
        if phase == 59:
            presented = bytearray(before)
            presented[0x532] = 0
            presented[0x62D] = 0
            m, c = cpu_at(prg, presented, 0x85BF)
            observe(m, c, {(26, 0x85DD)})
            add(case, "goal-kickoff", before, snap(m), 60, ack=True, trajectory=True, sequence=sequence, presentation=bytes(presented))
        elif phase == 57:
            observe(m, c, {OUTLET})
            add(case, "catch-outlet", before, snap(m), 57, trajectory=True, sequence=sequence)
        else:
            stop = until(m, c, {RECOVERED, *RESTARTS}, limit=100000)
            add(case, "punch-rebound-recovery", before, snap(m), 6 if stop == RECOVERED else 5, trajectory=True, sequence=sequence)

    clear_count = len(expected)

    # Part 2: 46 defended block/deflection/race/boundary chains
    for case in range(60, 106):
        result = 2 if case < 80 or case >= 100 else 3
        raw = fixture(base, case, rng)
        count = 1 + case % 4
        for ident in range(1, 22):
            if ident != 11:
                raw[0x300 + 12 * ident + 10] = 0
        ids = [1 + case % 10] + [i for i in range(1, 11) if i != 1 + case % 10][: count - 1]
        raw[0x600] = raw[0x61E] = count
        raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
        raw[0x60B:0x60F] = bytes([3] + [5] * (count - 1) + [255] * (4 - count))
        raw[0x606:0x60B] = bytes(5)
        raw[0x616] = raw[0x612] = raw[0x617] = raw[0x5FF] = raw[0x61B] = 0
        raw[0x43C] = raw[0x44E] = 1
        raw[0x621] = 1
        raw[0x442] = 0
        raw[0x446] = 0
        raw[0xE2] = raw[0xE3] = 0
        raw[0x5F9] = 0
        _put_word(raw, 0x5F7, 30 + case)
        _put_word(raw, 0x61C, 2 if result == 2 else 0)
        off = 0x300 + 12 * ids[0]
        raw[off : off + 4] = bytes((4, 144, 1, 0))
        raw[0x28], raw[0x29], raw[0x629] = 0, 0, 2
        if case >= 100:
            raw[0x635], raw[0x637] = ((49, 100), (205, 100), (90, 81), (90, 175), (49, 81), (205, 175))[case - 100]
            raw[0x5FE] = (raw[0x635] - 48) // 8 * 12 + (raw[0x637] - 80) // 8
        m, c = cpu_at(prg, raw, 0x8301)
        commands.append(f"start 81 {bytes(raw).hex()}\n")
        before = snap(m)
        until(m, c, {(26, 0x8385)})
        if m[0x612] != result:
            raise RuntimeError(f"Case {case}: comparison {m[0x612]} != {result}")
        add(case, "field-comparison", before, snap(m), 82)
        before = snap(m)
        until(m, c, {(26, 0x8399)})
        add(case, "field-contact-clock", before, snap(m), 83)
        before = snap(m)
        until(m, c, {(26, 0x83F5)})
        add(case, "field-contact-presentation", before, snap(m), 86, ack=True)
        add(case, "field-terminal-entry", snap(m), snap(m), 89)
        before = snap(m)
        until(m, c, {(26, 0x8BDF)} if result == 2 else {(30, 0xC630)})
        add(case, f"terminal-result-{result}", before, snap(m), 94 if result == 2 else 29, trajectory=True)
        if result == 3:
            before = snap(m)
            until(m, c, {(30, 0xD093)})
            until(m, c, {(31, 0xE685)})
            until(m, c, {DEFLECTION})
            add(case, "deflection-setup", before, snap(m), 33, ack=True, trajectory=True)
            before = snap(m)
            site = until(m, c, {RACE_WINNER, RACE_TIMEOUT})
            add(case, "deflection-race", before, snap(m), 34 if site == RACE_WINNER else 35, trajectory=True)
            coverage["deflection-winner" if site == RACE_WINNER else "deflection-timeout"] += 1
            if site == RACE_WINNER:
                continue
            before = snap(m)
            until(m, c, {(26, 0x8BE5)})
            add(case, "deflection-timeout-ack", before, snap(m), 36, ack=True, trajectory=True)
        if case >= 100:
            m[0xE2], m[0xE3] = ((0, 129), (0, 1), (129, 0), (1, 0), (129, 129), (1, 1))[case - 100]
        before = snap(m)
        stop = until(m, c, {RECOVERED, *RESTARTS})
        add(
            case,
            "block-recovery" if result == 2 else "deflection-recovery",
            before,
            snap(m),
            (95 if result == 2 else 37) if stop == RECOVERED else 32,
            trajectory=True,
        )
        if stop in RESTARTS:
            coverage["terminal-boundary-" + str(RESTARTS[stop])] += 1

    defended_count = len(expected) - clear_count
    manifest = "".join(commands)
    for mode_flag in ("--original", "--runtime-original"):
        proc = run_checked(
            [pipeline_exe, pack_path, vel_path, clearance, race, mode_flag],
            cwd=ROOT,
            stdin_text=manifest,
            timeout=180,
        )
        actual = [list(map(int, line.split())) for line in proc.stdout.splitlines()]
        if len(actual) != len(expected):
            raise RuntimeError(f"area-shot-pipeline-tests {mode_flag} count {len(actual)} != {len(expected)}")
        for idx, (got, want) in enumerate(zip(actual, expected)):
            expected_row = list(want)
            if mode_flag == "--runtime-original" and labels[idx]["mode"] == "catch-outlet":
                # `match_runtime.cpp:6249` promotes keeper outlet handoff into
                # `FieldSessionPhase::keeper_outlet_pending` (592) when `special_moves` is loaded.
                expected_row[27] = 592
            if got != expected_row:
                diffs = [(col, g, w) for col, (g, w) in enumerate(zip(got, expected_row)) if g != w]
                raise RuntimeError(f"area-shot-pipeline-tests {mode_flag} mismatch at {labels[idx]}: {diffs[:12]}")

    s1 = (
        f"{clear_count * 2} clear-flight checkpoints across 60 chains (--original & --runtime-original; "
        f"goals={coverage['outcome-59']}, catches={coverage['outcome-57']}, punches={coverage['outcome-58']})"
    )
    s2 = (
        f"{defended_count * 2} defended block/deflection/race checkpoints across 46 chains "
        f"(--original & --runtime-original; race_win={coverage['deflection-winner']}, "
        f"race_timeout={coverage['deflection-timeout']})"
    )
    return (s1, clear_count * 2), (s2, defended_count * 2)


def _area_menu_projection(r: Any, counter: Optional[int] = None, strength: bool = False) -> List[int]:
    """252/253-column RAM projection matching `classic_area_menu_session_tests.cpp`."""
    v = [int(r[a]) for a in (0x5FB, 0x441, 0x635, 0x637, 0x5FE, 0x5FF, 0xE2, 0xE3, 0x600, 0x62A, 0x2C, 0x2D, 0x2E, 0x2F)]
    for ident in range(22):
        b = 0x300 + 12 * ident
        v += [int(r[b]), int(r[b + 3]), _word(r, b + 1)]
    for ident in FIELD_IDS:
        b = 0x300 + 12 * ident
        v += [_word(r, b + 5), _word(r, b + 7), int(r[b + 9]), int(r[b + 10])]
    for ident in (0, 11):
        b = 0x300 + 12 * ident
        v += [int(r[b + 5]), int(r[b + 6]), int(r[b + 7]), int(r[b + 10])]
    v += [_word(r, 0x5F7), int(r[0x5F9]), int(r[0x63E]), int(r[0x615]), int(r[0x62D]),
          int(r[0x449]), int(r[0x44A]), int(r[0x2A]), int(r[0x26])]
    v += [_word(r, 0x454 + 2 * i) for i in range(11)]
    v += [int(r[a]) for a in (0x442, 0x43C, 0x44C, 0x44E, 0x446, 0x62C, 0x614, 0x517, 0x5FD, 0x617)]
    v += [_word(r, 0x642), int(r[0x8E]), int(r[0x532]), int(r[0x613]), int(r[0x618]), int(r[0x44B])]
    v += [int(r[0x601 + i]) if i < int(r[0x600]) else 0 for i in range(5)]
    v += [int(r[a]) for a in (0x43B, 0x621, 0x61E, 0x61F, 0x628, 0x444, 0x443)]
    v += [_word(r, 0x61C), int(r[0x616]), int(r[0x612]), int(r[0x61B]), int(r[0x43D])]
    v += [_word(r, 0x634), _word(r, 0x636), _word(r, 0x639), _word(r, 0x63B), int(r[0x62C]), int(r[0x61B])]
    v += [int(r[0x28]), int(r[0x29]), int(r[0x629]), int(r[0x2B]), int(r[0x448]),
          int(r[0x622]), int(r[0x445]), int(r[0x43E]), _word(r, 0x43F)]
    if strength:
        v += [_word(r, 0x32)]
    v += [int(x) for x in r[0x601:0x606]] + [int(x) for x in r[0x606:0x60B]] + [int(x) for x in r[0x60B:0x610]]
    v += [int(r[0x61A]) if counter is None else int(counter)]
    return v


def verify_keeper_area_entry_and_home_menu_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 26:$8B4A->$8B73 keeper-area entry & 26:$8B73->30:$D5E5 route-1
    home area-menu opening vs `classic-area-menu-session-tests --observations`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    area_exe = resolve_binary(build_dir, "classic-area-menu-session-tests")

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
            break
        cpu.step()
    base = bytearray(mem.ram[:2048])

    rng = random.Random(0x49038B4A)
    entries: List[Tuple[int, str, bytes, Optional[bytes]]] = []
    # 3a) 24 keeper-area entry cases (both sides, inside vs outside goal area geometry, randomized defenders)
    entry_points = (
        (0, 196, 124, True),
        (0, 176, 96, True),
        (0, 176, 159, True),
        (0, 175, 124, False),
        (0, 196, 95, False),
        (0, 196, 160, False),
        (11, 60, 124, True),
        (11, 79, 124, True),
        (11, 80, 124, False),
        (11, 60, 95, False),
    )
    for eid in range(24):
        side, bx, by, valid_geom = entry_points[eid % len(entry_points)]
        raw = bytearray(base)
        raw[0x5FB] = side
        raw[0x441] = side + 1 + (eid % 10)
        raw[0x635], raw[0x637] = bx, by
        raw[0x5FE] = ((bx - 48) // 8) * 12 + (by - 80) // 8
        raw[0x621] = 1
        raw[0x61A] = 0
        raw[0x616] = 255
        raw[0x612] = 197
        raw[0x43D] = 8
        raw[0x62C] = 221
        raw[0xE2], raw[0xE3] = rng.randrange(256), rng.randrange(256)
        _put_word(raw, 0x5F7, 150)
        raw[0x63E] = 129
        for pid in range(22):
            b = 0x300 + 12 * pid
            raw[b + 10] = 0
            if pid not in (0, 11):
                if (side == 0 and pid >= 12 and (pid % 2 == 0)) or (side == 11 and pid <= 10 and (pid % 2 == 1)):
                    raw[b + 6], raw[b + 8] = bx, by
                else:
                    raw[b + 6], raw[b + 8] = 100, 100
        if valid_geom:
            m = ObservedCartridge(prg, bytes(raw), None, set())
            m.registers[6:8] = [26, 27]
            m[0x24], m[0x25], m[0x23] = 26, 27, 7
            m.select = 7
            c = MPU(memory=m)
            c.pc, c.sp, c.p = 0x8B4A, 0xFD, c.UNUSED
            for _ in range(5000):
                if m.bank_at(c.pc) == 26 and c.pc == 0x8B73:
                    break
                c.step()
            else:
                raise RuntimeError("26:$8B4A exceeded step limit")
            entries.append((eid, "prepared", bytes(raw), bytes(m.ram[:2048])))
        else:
            entries.append((eid, "rejected_geometry", bytes(raw), None))

    # 3b) 24 route-1 / unsupported-route area menu openings (26:$8B73 -> 30:$D5E5)
    openings: List[Tuple[int, str, bytes, Optional[bytes]]] = []
    for oid in range(24):
        side = 0 if oid < 20 else 11
        route = 2 if (oid >= 16 and oid < 20) else 1
        bx, by = (60, 124) if (side == 11 or route == 2) else ((196, 124), (176, 96), (188, 156))[oid % 3]
        raw = bytearray(base)
        raw[0x5FB] = side
        raw[0x441] = side + 1 + (oid % 10)
        raw[0x635], raw[0x637] = bx, by
        raw[0x5FE] = ((bx - 48) // 8) * 12 + (by - 80) // 8
        raw[0x621] = route
        raw[0x61A] = 255
        raw[0x616] = 255
        raw[0x612] = 197
        raw[0x43D] = 8
        raw[0x62C] = 221
        _put_word(raw, 0x5F7, 150)
        raw[0x63E] = 129
        # Test RNG keeper insertion threshold (<128 vs >=128), stun, and penalty
        raw[0xE2] = (0, 64, 127, 128, 255)[oid % 5]
        raw[0xE3] = rng.randrange(256)
        raw[0x300 + 12 * 11 + 10] = 3 if oid % 7 == 0 else 0
        raw[0x300 + 12 * 11 + 7] = 24 if oid % 6 == 0 else 0
        for pid in FIELD_IDS:
            b = 0x300 + 12 * pid
            raw[b + 10] = 0
            if side == 0 and pid >= 12 and pid < 12 + (oid % 6):
                raw[b + 6], raw[b + 8] = bx, by
            else:
                raw[b + 6], raw[b + 8] = 80, 84
        if side == 0 and route == 1:
            m = ObservedCartridge(prg, bytes(raw), None, set())
            m.ram[:0x1A] = bytes(0x1A)
            for a, v in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50), (7, 26), (8, 27),
                         (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27)):
                m[a] = v
            m[0x23] = m[0x22] | 7
            m.select = m[0x23]
            m.registers[6:8] = [26, 27]
            c = MPU(memory=m)
            c.pc, c.sp, c.p = 0x8B73, 0x50, c.UNUSED
            for _ in range(250000):
                if m.bank_at(c.pc) == 30 and c.pc == 0xD5E5:
                    break
                if c.pc == 0xCAAE:
                    m[0x1B] |= 128
                    m[0x515] = 0
                    m[0x1C] = m[0x1E] = 0
                    if m[0x498]:
                        m[0x498] -= 1
                c.step()
            else:
                raise RuntimeError(f"26:$8B73 -> 30:$D5E5 exceeded step limit on case {oid}")
            openings.append((oid, "opened", bytes(raw), bytes(m.ram[:2048])))
        else:
            openings.append((oid, "unsupported_route", bytes(raw), None))

    lines = ["CMJAREAMENUOBS1", f"ENTRIES {len(entries)}"]
    for eid, status, init_ram, out_ram in entries:
        exp_hex = out_ram.hex() if out_ram is not None else "-"
        lines.append(f"E {eid} 1 {init_ram.hex()} {exp_hex}")
    lines.append(f"OPENINGS {len(openings)}")
    for oid, status, init_ram, out_ram in openings:
        after_ram = out_ram if out_ram is not None else init_ram
        lines.append(
            f"O {oid} 1 {init_ram.hex()} {after_ram.hex()} {after_ram.hex()} 0 0 0 "
            f"{after_ram[0x517]} {after_ram[0x532]} {after_ram[0x469]}"
        )
    lines.append("END")

    proc = run_checked([area_exe, "--observations", pack_path], cwd=ROOT, stdin_text="\n".join(lines) + "\n", timeout=120)
    out_rows = [json.loads(ln) for ln in proc.stdout.splitlines()]
    header = out_rows[0]
    if header.get("contract") != "area-menu-observations-v1":
        raise RuntimeError(f"Unexpected area-menu contract: {header}")
    body = out_rows[1:]
    if len(body) != len(entries) + len(openings):
        raise RuntimeError(f"Area-menu observation row count {len(body)} != {len(entries) + len(openings)}")

    pos = 0
    entry_counts: Counter[str] = Counter()
    for eid, status, init_ram, out_ram in entries:
        row = body[pos]
        pos += 1
        if row["kind"] != "entry" or row["id"] != eid or row["status"] != status:
            raise RuntimeError(f"Entry header mismatch at {eid}: {row}")
        entry_counts[status] += 1
        expected_ram = out_ram if out_ram is not None else init_ram
        want = _area_menu_projection(expected_ram, strength=True)
        if row["values"] != want:
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(want, row["values"])) if a != b]
            raise RuntimeError(f"Area entry 6502 mismatch at {eid} ({status}): {diffs[:10]}")

    open_counts: Counter[str] = Counter()
    for oid, status, init_ram, out_ram in openings:
        row = body[pos]
        pos += 1
        if row["kind"] != "opening" or row["id"] != oid or row["status"] != status:
            raise RuntimeError(f"Opening header mismatch at {oid}: {row}")
        open_counts[status] += 1
        if out_ram is not None:
            want = _area_menu_projection(out_ram)
            if row["values"] != want:
                diffs = [(i, a, b) for i, (a, b) in enumerate(zip(want, row["values"])) if a != b]
                raise RuntimeError(f"Area opening 6502 mismatch at {oid}: {diffs[:10]}")

    total = len(entries) + len(openings)
    return (
        f"{total} area-entry/opening observations matched 26:$8B4A->$8B73->30:$D5E5 "
        f"(entry_prepared={entry_counts['prepared']}, entry_geom_reject={entry_counts['rejected_geometry']}, "
        f"opened={open_counts['opened']}, route_reject={open_counts['unsupported_route']})",
        total,
    )


def verify_area_and_keeper_reentry_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 12 C++ area-shot pipeline, keeper-reentry & scored-restart suites."""
    stems = (
        "area-shot-pipeline-tests",
        "classic-area-menu-session-tests",
        "classic-away-area-menu-session-tests",
        "classic-keeper-reentry-runtime-tests",
        "classic-keeper-event-recovery-tests",
        "classic-keeper-event-runtime-tests",
        "classic-keeper-event-tail-tests",
        "classic-keeper-position-runtime-tests",
        "classic-keeper-control-session-tests",
        "keeper-position-provenance-tests",
        "classic-scored-restart-runtime-tests",
        "classic-restart-area-handoff-tests",
    )
    for stem in stems:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(stems)}/{len(stems)} C++ area-shot, keeper-reentry & scored-restart suites PASS", len(stems)


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_arg: Optional[pathlib.Path] = None,
    pack_arg: Optional[pathlib.Path] = None,
    ram_arg: Optional[pathlib.Path] = None,
    vel_arg: Optional[pathlib.Path] = None,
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
        return skipped_report("SKIPPED: --offline requested; area-shot pipeline & keeper reentry 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    vel_path = (vel_arg or (resolved_analysis / "shot-velocity-20261111.cmjball")).resolve()
    ram_path = (ram_arg or (resolved_analysis / "equalizer5-pass-choice-entry-original.ram")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); area-shot pipeline parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "area-shot-pipeline-tests",
            "classic-area-menu-session-tests",
            "classic-away-area-menu-session-tests",
            "classic-keeper-reentry-runtime-tests",
            "classic-keeper-event-recovery-tests",
            "classic-keeper-event-runtime-tests",
            "classic-keeper-event-tail-tests",
            "classic-keeper-position-runtime-tests",
            "classic-keeper-control-session-tests",
            "keeper-position-provenance-tests",
            "classic-scored-restart-runtime-tests",
            "classic-restart-area-handoff-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    if not vel_path.is_file() or not ram_path.is_file():
        return skipped_report(
            f"SKIPPED: Private velocity/RAM seed not present ({vel_path} / {ram_path}); skipping cleanly."
        )

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_area_shot_continuation_original import fixture
    from check_area_shot_terminal_original import DEFLECTION, RACE_TIMEOUT, RACE_WINNER
    from check_keeper_outcome_session_original import OUTCOMES, OUTLET, RECOVERED, RESTARTS, observe
    from check_opponent_area_shot_session_original import cpu_at, projection, until
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    base = ram_path.read_bytes()
    if len(base) != 2048:
        raise RuntimeError("Expected 2048-byte internal RAM seed")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "cpu_at": cpu_at,
        "until": until,
        "projection": projection,
        "fixture": fixture,
        "DEFLECTION": DEFLECTION,
        "RACE_WINNER": RACE_WINNER,
        "RACE_TIMEOUT": RACE_TIMEOUT,
        "OUTCOMES": OUTCOMES,
        "OUTLET": OUTLET,
        "RECOVERED": RECOVERED,
        "RESTARTS": RESTARTS,
        "observe": observe,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite49_parity_") as tmp:
        work = pathlib.Path(tmp)
        (s1, n1), (s2, n2) = _run_pipeline_part(rom_path, prg, base, rom_deps, resolved_build, pack_path, vel_path, work)
        checks.append({"id": "area_shot_pipeline_clear_flight", "status": "pass", "summary": s1, "cases": n1})
        checks.append({"id": "area_shot_pipeline_defended_deflection_race", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_keeper_area_entry_and_home_menu_6502(prg, rom_deps, resolved_build, pack_path)
        checks.append({"id": "keeper_area_entry_and_home_menu_opening", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_area_and_keeper_reentry_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_area_shot_keeper_reentry_and_scored_restart", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 area-shot pipeline, keeper reentry & area-menu parity verified in {elapsed:.2f}s",
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--ram", type=pathlib.Path, default=None)
    parser.add_argument("--velocity", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON report.")
    args = parser.parse_args(argv)

    try:
        report = run_suite(
            build_dir=args.build_dir,
            analysis_dir=args.analysis_dir,
            rom_arg=args.rom,
            pack_arg=args.pack,
            ram_arg=args.ram,
            vel_arg=args.velocity,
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
                "[1/4] Verifying 6502 clear-flight area-shot pipeline (--original & --runtime-original)...",
                "[2/4] Verifying 6502 defended/deflection/race area-shot chains (--original & --runtime-original)...",
                "[3/4] Verifying 6502 keeper-area entry (26:$8B4A) & route-1 home menu opening (26:$8B73->30:$D5E5)...",
                "[4/4] Verifying 12 C++ area-shot, keeper-reentry & scored-restart regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
