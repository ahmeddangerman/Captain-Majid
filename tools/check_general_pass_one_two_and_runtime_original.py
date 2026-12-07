#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 48):
General pass contact, recovery, one-two return, pass-flight accumulation,
free-pass race & strict `step_match` runtime (`general-pass-original-driver`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Contiguous defended general-pass contact/finish (`26:$8845->$886D->$8870`),
        blocked-pass recovery (`26:$8C31`), boundary recovery (`26:$911C/$92EE/$955E`),
        and unopposed pass reception (`30:$DE6C->$DE76->$DE79 -> 31:$E0DF`) vs
        `general-pass-original-driver` (`compare`/`finish`/`recover`/`receive` +
        strict `runtime-start`/`runtime-step` with `CMJSESSION`/`CMJMATCH` roundtrips).
  [2/4] Added-time (`30:$D214`) & terminal-clock (`30:$DA98`) pass interruption,
        `resume`, atomic `resume-reject`, and atomic `runtime-random-reject`
        (`UnsupportedCapability::random_state`) vs `general-pass-original-driver`.
  [3/4] Contiguous one-two partner return (`30:$DFEE -> 31:$E026`, 1,200 boundary +
        slot cases), flight defender accumulation (`26:$87E1`, 80 cases incl.
        duplicate prefix retention & side caps 5/4), and free-pass race
        (`30:$DE96->$DEB5->$DF0D/$DED4 -> 26:$8C31`, 120 races incl. >5 rounds &
        timeouts) vs `general-pass-original-driver`.
  [4/4] 8 C++ general-pass, field-pass, flight-contact & ball-history suites.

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


SUITE_NUMBER = 48
SUITE_NAME = "general_pass_one_two_and_runtime"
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


def _cell(x: int, y: int) -> int:
    return ((x - 48) // 8) * 12 + (y - 80) // 8 if 48 <= x < 208 and 80 <= y < 176 else 255


def _word(raw: Any, addr: int) -> int:
    return int(raw[addr]) | (int(raw[addr + 1]) << 8)


def _put_word(raw: bytearray, addr: int, val: int) -> None:
    raw[addr : addr + 2] = int(val).to_bytes(2, "little")


def _build_base_ram(prg: bytes, rom_deps: dict) -> bytes:
    """Initialize canonical 2048-byte RAM from ROM Bank 28 `$8B22`."""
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


def _projected(r: Any) -> List[int]:
    values = [int(r[a]) for a in (0x5FB, 0x441, 0x635, 0x637, 0x5FE, 0x5FF,
                                  0xE2, 0xE3, 0x600, 0x62A, 0x2C, 0x2D, 0x2E, 0x2F)]
    for ident in range(22):
        b = 0x300 + 12 * ident
        values += [int(r[b]), int(r[b + 3]), _word(r, b + 1)]
    for ident in FIELD_IDS:
        b = 0x300 + 12 * ident
        values += [_word(r, b + 5), _word(r, b + 7), int(r[b + 9]), int(r[b + 10])]
    for ident in (0, 11):
        b = 0x300 + 12 * ident
        values += [int(r[b + i]) for i in (5, 6, 7, 10)]
    values += [_word(r, 0x5F7), *[int(r[a]) for a in (0x5F9, 0x63E, 0x615, 0x62D, 0x449, 0x44A, 0x2A, 0x26)]]
    values += [_word(r, 0x454 + i * 2) for i in range(11)]
    values += [int(r[a]) for a in (0x442, 0x43C, 0x44C, 0x44E, 0x446, 0x62C,
                                   0x614, 0x517, 0x5FD, 0x617)]
    values += [_word(r, 0x642), int(r[0x8E]), int(r[0x532]), int(r[0x613]), int(r[0x618]), int(r[0x44B])]
    values += [int(r[0x601 + i]) if i < int(r[0x600]) else 0 for i in range(5)]
    values += [int(r[a]) for a in (0x43B, 0x621, 0x61E, 0x61F, 0x628, 0x444, 0x443)]
    values += [_word(r, 0x61C), int(r[0x616]), int(r[0x612]), int(r[0x61B]), int(r[0x43D])]
    values += [_word(r, 0x634), _word(r, 0x636), _word(r, 0x639), _word(r, 0x63B), int(r[0x62C]), int(r[0x61B])]
    return values


def _fixture(base: bytes, number: int, side: int, action: int) -> bytearray:
    r = bytearray(base)
    r[0x5FB], r[0x441], r[0x43B] = side, side + 1 + number % 10, action
    r[0x26], r[0x2A] = 14, number % 3
    r[0x600], r[0x616], r[0x612], r[0x61B] = 0, 0, 0, 1
    r[0x601:0x606] = bytes(5)
    r[0x61E] = r[0x61F] = r[0x628] = r[0x444] = r[0x443] = 0
    r[0x621] = 1
    r[0x43C] = r[0x44E] = 0
    r[0x446] = 1
    r[0x44C] = 0
    r[0x617] = r[0x532] = r[0x615] = r[0x62D] = r[0x63E] = 0
    r[0x5FD] = 1
    r[0x517] = 64 if number % 2 else 0
    r[0x635], r[0x637] = ((100, 108), (132, 140), (164, 116), (92, 156))[number % 4]
    r[0x5FE] = _cell(r[0x635], r[0x637])
    r[0x634], r[0x636] = number % 256, (number * 19 + 17) % 256
    _put_word(r, 0x639, 0)
    _put_word(r, 0x63B, 0)
    r[0x62C] = 1
    _put_word(r, 0x5F7, (33, 113, 180, 210)[number % 4])
    r[0x5F9] = 0
    r[0x5FF] = r[0x62A] = 0
    r[0x454:0x46A] = bytes(22)
    for ident in range(22):
        b = 0x300 + 12 * ident
        r[b], r[b + 3] = 1 + ident % 34, number % 8
        _put_word(r, b + 1, 400)
        if ident not in (0, 11):
            _put_word(r, b + 5, (100 + ident % 7 * 8) * 256 + 123)
            _put_word(r, b + 7, (100 + ident % 6 * 8) * 256 + 234)
            r[b + 9], r[b + 10] = _cell(r[b + 6], r[b + 8]), 0
    return r


def _run_driver_batch(
    driver_exe: pathlib.Path,
    pack_path: pathlib.Path,
    commands: List[str],
    expected: List[List[int]],
    labels: List[Dict[str, Any]],
    cwd: pathlib.Path,
) -> int:
    proc = run_checked([driver_exe, pack_path], cwd=cwd, stdin_text="".join(commands), timeout=180)
    actual = [list(map(int, row.split())) for row in proc.stdout.splitlines()]
    if len(actual) != len(expected):
        raise RuntimeError(f"general-pass-original-driver row count {len(actual)} != {len(expected)}")
    for idx, (wanted, got) in enumerate(zip(expected, actual)):
        if wanted != got:
            diffs = [(col, a, b) for col, (a, b) in enumerate(zip(wanted, got)) if a != b]
            raise RuntimeError(f"General-pass 6502 mismatch at {labels[idx]}: diffs={diffs[:8]}")
    return len(actual)


def verify_general_pass_contacts_and_receive_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 26:$8845 pass contact/finish/recovery, 26:$911C/$92EE/$955E boundary,
    and 30:$DE6C->31:$E0DF pass reception vs general-pass-original-driver."""
    cpu_at = rom_deps["cpu_at"]
    until = rom_deps["until"]
    driver_exe = resolve_binary(build_dir, "general-pass-original-driver")

    commands: List[str] = []
    expected: List[List[int]] = []
    labels: List[Dict[str, Any]] = []
    coverage: Counter[str] = Counter()

    def add(mode: str, number: int, wanted: List[int]) -> None:
        expected.append(wanted)
        labels.append({"mode": mode, "case": number})
        coverage[mode] += 1

    def emit_runtime_step(number: int, raw: Any, tick: int = 0, rv: Optional[Any] = None) -> None:
        first, second = rv if rv is not None else (int(raw[0xE2]), int(raw[0xE3]))
        commands.append(
            f"runtime-step {tick} {int(raw[0x517])} {int(raw[0x532])} {int(raw[0x469])} {first} {second}\n"
        )
        add("strict-runtime", number, _projected(raw))

    # 1a) 128 randomized/swept defended pass contact chains
    rng = random.Random(0x48018845)
    for number in range(128):
        side = 0 if number % 20 < 10 else 11
        action = 1 if number // 20 % 2 else 3
        r = _fixture(base, number, side, action)
        count = 1 + number % (5 if side == 0 else 4)
        ids = [(12 if side == 0 else 1) + (number + i) % 10 for i in range(count)]
        r[0x600], r[0x601:0x606], r[0x616] = count, bytes(ids + [0] * (5 - count)), 0
        _put_word(r, 0x61C, (0, 1, 4, 8, 16, 64, 255, 65535)[number % 8] if number < 96 else rng.randrange(65536))
        r[0xE2], r[0xE3] = (
            ((0, 0), (64, 64), (128, 255), (255, 0))[number % 4]
            if number < 96
            else (rng.randrange(256), rng.randrange(256))
        )
        r[0x5FC] = side + 1 + (number + 1) % 10
        r[0x62B] = 5
        r[0x151:0x153] = bytes((0x6B, 0xDE))
        m, cpu = cpu_at(prg, r, 0x8845)
        commands.append(f"start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n")
        for cursor in range(count):
            until(m, cpu, {(26, 0x886D)})
            prepared = bytes(m.ram[:2048])
            defender = m[0x442]
            until(m, cpu, {(26, 0x8870)})
            code, score = cpu.y, cpu.a
            commands.append(f"ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n")
            add(
                "compare",
                number,
                [
                    _word(prepared, 0x32), _word(prepared, 0x43F), prepared[0x445],
                    _word(m, 0x32), m[0x71], m[0x619], score, code, m[0x43E], int(bool(m[0x43E] & 128)),
                ],
            )
            coverage[f"result-{code}"] += 1
            if code >= 4:
                raise RuntimeError("Unexpected special restart comparison in normal-pass fixture")
            target = (
                (26, 0x888A)
                if code < 2 and cursor + 1 == count
                else (26, 0x8840)
                if code < 2
                else (26, 0x81ED)
                if code == 2
                else (26, 0x88E5)
            )
            until(m, cpu, {target})
            final = bytes(m.ram[:2048])
            commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n")
            route = 0 if code < 2 and cursor + 1 < count else 1 if code < 2 else 2 if code == 2 else 3
            add("finish", number, [0, route, *_projected(final)])
            if code == 2:
                until(m, cpu, {(26, 0x8C31)})
                final = bytes(m.ram[:2048])
                commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n")
                add("blocked-recovery", number, [-1, *_projected(final)])
            emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])
            if code >= 2:
                break
            if cursor + 1 < count:
                until(m, cpu, {(26, 0x8845)})
        else:
            if action == 1:
                until(m, cpu, {(30, 0xDE76)})
                emit_runtime_step(number, m.ram)
                until(m, cpu, {(30, 0xDE79)})
                final = bytes(m.ram[:2048])
                commands.append(f"receive {r[0x5FC]}\n")
                add("contiguous-receive", number, _projected(final))
                emit_runtime_step(number, final, tick=1)
                until(m, cpu, {(31, 0xE0DF)})
                emit_runtime_step(number, m.ram)

    # 1b) 128 unopposed reception chains
    for number in range(128):
        side = 0 if number % 20 < 10 else 11
        r = _fixture(base, number, side, 1 if number % 2 else 3)
        recipient = side + 1 + (number + 1) % 10
        r[0x5FC] = recipient
        m, cpu = cpu_at(prg, r, 0xDE6C)
        commands.append(f"start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n")
        until(m, cpu, {(30, 0xDE76)})
        emit_runtime_step(number, m.ram)
        until(m, cpu, {(30, 0xDE79)})
        commands.append(f"receive {recipient}\n")
        add("receive", number, _projected(m.ram))
        emit_runtime_step(number, m.ram, tick=1)
        until(m, cpu, {(31, 0xE0DF)})
        emit_runtime_step(number, m.ram)

    # 1c) 8 boundary recovery chains (26:$911C throw-in / 26:$92EE corner / 26:$955E goal-kick)
    for number in range(8):
        side = 0 if number < 4 else 11
        action = 1 if number % 2 else 3
        r = _fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5FC] = side + 1 + (number + 1) % 10
        r[0xE2], r[0xE3] = (128, 3) if number % 4 < 2 else (131, 0)
        x, y = (200, 124) if number % 4 < 2 else (108, 84)
        r[0x300 + 12 * defender], r[0x303 + 12 * defender] = 1, 15
        r[0x306 + 12 * defender], r[0x308 + 12 * defender] = x, y
        for ident in FIELD_IDS:
            if ident != defender:
                r[0x30A + 12 * ident] = 7
        r[0x307] = r[0x38B] = 9
        r[0x30A] = r[0x38E] = 7
        chosen_power = None
        for power in range(1, 1025):
            _put_word(r, 0x61C, power)
            trial, tcpu = cpu_at(prg, r, 0x8845)
            until(trial, tcpu, {(26, 0x8870)})
            if tcpu.y == 2 and trial[0x43E] == 0:
                chosen_power = power
                break
        if chosen_power is None:
            raise RuntimeError(f"Missing controlled result2 boundary case {number}")
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886D)})
        prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        commands.append(
            f"start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n"
            f"ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n"
        )
        add(
            "boundary-compare",
            number,
            [
                _word(prepared, 0x32), _word(prepared, 0x43F), prepared[0x445],
                _word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43E], 0,
            ],
        )
        until(m, cpu, {(26, 0x81ED)})
        final = bytes(m.ram[:2048])
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n")
        add("boundary-finish", number, [0, 2, *_projected(final)])
        stop = until(m, cpu, {(26, 0x911C), (26, 0x92EE), (26, 0x955E)})
        final = bytes(m.ram[:2048])
        route = {0x911C: 0, 0x92EE: 1, 0x955E: 2}[stop[1]]
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n")
        add("boundary-recovery", number, [route, *_projected(final)])
        emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])

    total = _run_driver_batch(driver_exe, pack_path, commands, expected, labels, ROOT)
    return (
        f"{total} pass-contact/receive/boundary checkpoints across 264 chains "
        f"(result0={coverage['result-0']}, result1={coverage['result-1']}, "
        f"result2={coverage['result-2']}, result3={coverage['result-3']}, "
        f"strict_runtime={coverage['strict-runtime']})",
        total,
    )


def verify_general_pass_clock_and_atomic_rejects_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify 30:$D214 added-time & 30:$DA98 terminal-clock interruption,
    resume, atomic resume-reject & runtime-random-reject vs general-pass-original-driver."""
    cpu_at = rom_deps["cpu_at"]
    until = rom_deps["until"]
    driver_exe = resolve_binary(build_dir, "general-pass-original-driver")

    commands: List[str] = []
    expected: List[List[int]] = []
    labels: List[Dict[str, Any]] = []
    coverage: Counter[str] = Counter()

    def add(mode: str, number: int, wanted: List[int]) -> None:
        expected.append(wanted)
        labels.append({"mode": mode, "case": number})
        coverage[mode] += 1

    def emit_runtime_step(number: int, raw: Any, rv: Optional[Any] = None) -> None:
        first, second = rv if rv is not None else (int(raw[0xE2]), int(raw[0xE3]))
        commands.append(
            f"runtime-step 0 {int(raw[0x517])} {int(raw[0x532])} {int(raw[0x469])} {first} {second}\n"
        )
        add("strict-runtime", number, _projected(raw))

    # 2a) 24 clock interruption chains
    for number in range(24):
        side = 0 if number // 12 == 0 else 11
        action = 1 if number // 6 % 2 == 0 else 3
        remaining, extra, first = (
            (0, 0, 0), (1, 0, 0), (1, 0, 128),
            (1, 5, 0), (1, 5, 128), (0, 5, 0),
        )[number % 6]
        r = _fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5FC] = side + 1 + (number + 1) % 10
        r[0x61C] = r[0x61D] = 255
        r[0xE2], r[0xE3] = first, 64
        _put_word(r, 0x5F7, remaining)
        r[0x5F9] = extra
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886D)})
        prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        if cpu.y != 0:
            raise RuntimeError("Clock matrix needs confirmed nonterminal result0")
        commands.append(f"start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\nruntime-random-reject\n")
        add("native-random-rejection", number, [1])
        commands.append(f"ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n")
        add(
            "clock-compare",
            number,
            [
                _word(prepared, 0x32), _word(prepared, 0x43F), prepared[0x445],
                _word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43E], int(bool(m[0x43E] & 128)),
            ],
        )
        boundary = until(m, cpu, {(26, 0x888A), (30, 0xD214), (30, 0xDA98)})
        continuation, route = (0, 1) if boundary == (26, 0x888A) else (1, 4) if boundary == (30, 0xD214) else (2, 5)
        final = bytes(m.ram[:2048])
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n")
        add("clock-finish", number, [continuation, route, *_projected(final)])
        emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])
        if boundary == (30, 0xD214):
            if cpu.a != 0x43:
                raise RuntimeError("Original added-time request was not display67")
            until(m, cpu, {(26, 0x888A)})
            final = bytes(m.ram[:2048])
            commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nresume\n")
            add("clock-resume", number, [0, 1, *_projected(final)])
            emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])
            commands.append("resume-reject\n")
            add("native-resume-rejection", number, [1])

    # 2b) 4 terminal added-time chains
    for number in range(4):
        side = 0 if number < 2 else 11
        action = 1 if number % 2 else 3
        r = _fixture(base, number, side, action)
        defender = (12 if side == 0 else 1) + number % 10
        r[0x600], r[0x601:0x606], r[0x616] = 1, bytes((defender, 0, 0, 0, 0)), 0
        r[0x5FC] = side + 1 + (number + 1) % 10
        r[0x300 + 12 * defender], r[0x303 + 12 * defender] = 1, 15
        r[0x306 + 12 * defender], r[0x308 + 12 * defender] = 108, 124
        r[0xE2], r[0xE3] = 128, 3
        _put_word(r, 0x5F7, 1)
        r[0x5F9] = 0
        for power in range(1, 1025):
            _put_word(r, 0x61C, power)
            trial, tcpu = cpu_at(prg, r, 0x8845)
            until(trial, tcpu, {(26, 0x8870)})
            if tcpu.y == 2 and trial[0x43E] == 0:
                break
        else:
            raise RuntimeError("Missing terminal added-time comparison")
        m, cpu = cpu_at(prg, r, 0x8845)
        until(m, cpu, {(26, 0x886D)})
        prepared = bytes(m.ram[:2048])
        until(m, cpu, {(26, 0x8870)})
        commands.append(
            f"start {bytes(r).hex()}\nruntime-start {bytes(r).hex()}\n"
            f"ack {prepared[0x517]} {prepared[0x532]} {prepared[0x469]}\ncompare {defender}\n"
        )
        add(
            "terminal-clock-compare",
            number,
            [
                _word(prepared, 0x32), _word(prepared, 0x43F), prepared[0x445],
                _word(m, 0x32), m[0x71], m[0x619], cpu.a, cpu.y, m[0x43E], 0,
            ],
        )
        until(m, cpu, {(30, 0xD214)})
        final = bytes(m.ram[:2048])
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nfinish\n")
        add("terminal-clock-finish", number, [1, 4, *_projected(final)])
        emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])
        commands.append("runtime-random-reject\n")
        add("native-random-rejection", number, [1])
        until(m, cpu, {(26, 0x81ED)})
        final = bytes(m.ram[:2048])
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nresume\n")
        add("terminal-clock-resume", number, [0, 2, *_projected(final)])
        until(m, cpu, {(26, 0x8C31)})
        final = bytes(m.ram[:2048])
        commands.append(f"ack {final[0x517]} {final[0x532]} {final[0x469]}\nrecover\n")
        add("terminal-clock-recovery", number, [-1, *_projected(final)])
        emit_runtime_step(number, final, rv=prepared[0xE2:0xE4])

    total = _run_driver_batch(driver_exe, pack_path, commands, expected, labels, ROOT)
    return (
        f"{total} added-time/terminal-clock/atomic-reject checkpoints across 28 chains "
        f"(resumes={coverage['clock-resume'] + coverage['terminal-clock-resume']}, "
        f"random_rejects={coverage['native-random-rejection']}, "
        f"resume_rejects={coverage['native-resume-rejection']})",
        total,
    )


def verify_one_two_accumulate_and_race_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 30:$DFEE->31:$E026 one-two return (1,200 cases), 26:$87E1 flight
    accumulation (80 cases), and 30:$DE96 free-pass race (120 races) vs driver."""
    cpu_at = rom_deps["cpu_at"]
    until = rom_deps["until"]
    driver_exe = resolve_binary(build_dir, "general-pass-original-driver")

    commands: List[str] = []
    expected: List[List[int]] = []
    labels: List[Dict[str, Any]] = []
    coverage: Counter[str] = Counter()

    def add(mode: str, number: int, wanted: List[int]) -> None:
        expected.append(wanted)
        labels.append({"mode": mode, "case": number})
        coverage[mode] += 1

    # 3a) 1,200 one-two return cases across 20 field slots x 10 X coords x 6 flags
    for number in range(1200):
        side = 0 if number // 600 == 0 else 11
        owner = side + 1 + number // 60 % 10
        partner = side + 1 + (owner - side) % 10
        x = (48, 49, 52, 53, 71, 72, 73, 184, 203, 207)[number // 6 % 10]
        flag = (0, 1, 3, 31, 32, 255)[number % 6]
        r = _fixture(base, number, side, 3)
        r[0x441] = owner
        r[0x5FC] = partner
        r[0x443] = flag
        b = 0x300 + 12 * owner
        r[b + 5 : b + 9] = bytes((123, x, 234, 127))
        m, cpu = cpu_at(prg, r, 0xDFEE)
        until(m, cpu, {(31, 0xE026)})
        commands.append(f"start {bytes(r).hex()}\none-two-return {partner}\n")
        add("one-two-return", number, [int(m[0x5FC]), int(m[0x638]), *_projected(m.ram)])

    # 3b) 80 flight defender accumulation callbacks (26:$87E1)
    for number in range(80):
        side = 0 if number < 40 else 11
        r = _fixture(base, number, side, 1 if number % 2 else 3)
        cap = 5 if side == 0 else 4
        prior = (0, cap - 1, cap, cap - 2)[number % 4]
        enemy = 12 if side == 0 else 1
        ids = [enemy + (6 + i) % 10 for i in range(prior)]
        if number % 8 == 3 and ids:
            ids[0] = enemy
        r[0x600], r[0x601:0x606] = prior, bytes(ids + [0] * (5 - prior))
        r[0x616], r[0x612] = 0, 255
        r[0x635], r[0x637], r[0x5FE], r[0x61A] = 132, 124, 125, 255
        r[0x634], r[0x636] = 17, 211
        _put_word(r, 0x639, 256)
        r[0xE2], r[0xE3] = ((1, 0), (0, 0), (0, 1), (255, 255))[number // 4 % 4]
        for ident in FIELD_IDS:
            b = 0x300 + 12 * ident
            r[b + 6], r[b + 8] = (132, 124) if enemy <= ident < enemy + 6 else (100, 100)
            r[b + 10] = int(number // 16 % 2 == 1 and ident % 2 == 0)
        m, cpu = cpu_at(prg, r, 0x87E1)
        cpu.sp = 0xFD
        m[0x1FE], m[0x1FF] = 255, 1
        for _ in range(20000):
            if cpu.pc == 0x200:
                break
            cpu.step()
        else:
            raise RuntimeError("Original flight defender callback exceeded instruction bound")
        if m[0x600] > cap:
            raise RuntimeError("Original accumulated prefix exceeded side capacity")
        prefix = list(m.ram[0x601 : 0x601 + m[0x600]])
        coverage["accumulation-dup-prefixes"] += int(len(prefix) != len(set(prefix)))
        commands.append(f"start {bytes(r).hex()}\naccumulate 137\n")
        add("accumulate", number, _projected(m.ram))

    # 3c) 120 free-pass races (30:$DE96 -> $DEB5 -> $DF0D/$DED4 -> 26:$8C31 -> 31:$E0DF)
    for number in range(120):
        side = 0 if number % 20 < 10 else 11
        r = _fixture(base, number, side, 1)
        distance = (0, 1, 5, 6, 32, 255)[number // 20 % 6]
        r[0x62B], r[0x43D] = distance, (0, 2, 6)[number % 3]
        r[0x5FC] = 255
        r[0x635], r[0x637], r[0x5FE] = 204, 172, 239
        for ident in FIELD_IDS:
            b = 0x300 + 12 * ident
            r[b + 6], r[b + 8], r[b + 10] = 52, 84, 0
        if number % 4 == 0:
            winner = (12 if side == 0 else 1) + (number + 3) % 10
            r[0x306 + 12 * winner], r[0x308 + 12 * winner] = 204, 172
        m, cpu = cpu_at(prg, r, 0xDE96)
        rounds = 0
        for _ in range(500000):
            bank = m.bank_at(cpu.pc)
            if bank == 30 and cpu.pc == 0xDEB5:
                rounds += 1
            if bank == 30 and cpu.pc in (0xDF0D, 0xDED4):
                break
            cpu.step()
        else:
            raise RuntimeError("Original free-pass race exceeded instruction bound")
        winner_id = int(m[0x441]) if cpu.pc == 0xDF0D else -1
        commands.append(f"start {bytes(r).hex()}\nrace {distance}\nruntime-start {bytes(r).hex()}\n")
        add("race", number, [rounds, int(m[0x430]), int(m[0x431]), int(m[0x432]), winner_id, *_projected(m.ram)])
        coverage["race-winner" if winner_id != -1 else "race-timeout"] += 1
        coverage["race-over-5-rounds"] += int(rounds > 5)
        if winner_id == -1:
            until(m, cpu, {(26, 0x8C31)})
            commands.append(
                f"runtime-step 0 {int(m[0x517])} {int(m[0x532])} {int(m[0x469])} {int(r[0xE2])} {int(r[0xE3])}\n"
            )
            add("strict-runtime", number, _projected(m.ram))
        else:
            commands.append(
                f"runtime-step 0 {int(m[0x517])} {int(m[0x532])} {int(m[0x469])} {int(r[0xE2])} {int(r[0xE3])}\n"
            )
            add("strict-runtime", number, _projected(m.ram))
        until(m, cpu, {(31, 0xE0DF)})
        commands.append(
            f"runtime-step 0 {int(m[0x517])} {int(m[0x532])} {int(m[0x469])} {int(m[0xE2])} {int(m[0xE3])}\n"
        )
        add("strict-runtime", number, _projected(m.ram))

    total = _run_driver_batch(driver_exe, pack_path, commands, expected, labels, ROOT)
    return (
        f"{total} one-two/accumulate/race checkpoints "
        f"(one_two={coverage['one-two-return']}, accumulate={coverage['accumulate']} "
        f"[dups={coverage['accumulation-dup-prefixes']}], "
        f"race_win={coverage['race-winner']}, race_timeout={coverage['race-timeout']}, "
        f"over5={coverage['race-over-5-rounds']})",
        total,
    )


def verify_general_pass_and_ball_history_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run the 8 compiled C++ general-pass, flight-contact & ball-history suites."""
    stems = (
        "general-pass-session-tests",
        "general-pass-phase-tests",
        "general-flight-contact-tests",
        "classic-field-pass-session-tests",
        "classic-ball-history-io-tests",
        "classic-ball-history-retirement-tests",
        "ball-flight-session-tests",
        "ball-recovery-tests",
    )
    for stem in stems:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(stems)}/{len(stems)} C++ general-pass & ball-history suites PASS", len(stems)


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
        return skipped_report("SKIPPED: --offline requested; general pass, one-two & runtime 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); general pass parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "general-pass-original-driver")
        for stem in (
            "general-pass-session-tests",
            "general-pass-phase-tests",
            "general-flight-contact-tests",
            "classic-field-pass-session-tests",
            "classic-ball-history-io-tests",
            "classic-ball-history-retirement-tests",
            "ball-flight-session-tests",
            "ball-recovery-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_opponent_area_shot_session_original import cpu_at, until
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "cpu_at": cpu_at,
        "until": until,
    }
    base = _build_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    s1, n1 = verify_general_pass_contacts_and_receive_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "general_pass_contacts_receive_and_boundary", "status": "pass", "summary": s1, "cases": n1})

    s2, n2 = verify_general_pass_clock_and_atomic_rejects_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "general_pass_clock_resume_and_atomic_rejects", "status": "pass", "summary": s2, "cases": n2})

    s3, n3 = verify_one_two_accumulate_and_race_6502(prg, base, rom_deps, resolved_build, pack_path)
    checks.append({"id": "one_two_return_flight_accumulate_and_race", "status": "pass", "summary": s3, "cases": n3})

    s4, n4 = verify_general_pass_and_ball_history_cpp_matrix(resolved_build)
    checks.append({"id": "cpp_general_pass_and_ball_history_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 general pass, one-two, race & strict runtime parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 general pass contact, recovery, boundary & reception (26:$8845/30:$DE6C)...",
                "[2/4] Verifying 6502 pass added-time/terminal clock, resume & atomic rejections (30:$D214/$DA98)...",
                "[3/4] Verifying 6502 one-two return (30:$DFEE), flight accumulation (26:$87E1) & race (30:$DE96)...",
                "[4/4] Verifying 8 C++ general-pass, field-pass & ball-history regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
