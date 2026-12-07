#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 45):
Classic match opening fixtures & kickoff placement (`28:$8B22`, `30:$CE08`,
`30:$D128->$DAAA`, `30:$DAE9..$DAF5`), special-move cost/flag/catalog parsing
(`28:$81E8..$81F6`, `26:$8FFB`, `30:$D76B`, `28:$8C4A`, `30:$D717`), and
observed wait-scheduler sound-RAM RNG provenance (`30:$C9C5..$C9E6`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 612 deterministic + 64 randomized opening fixtures (3 campaigns x 34 stages x
        2 kickoff sides x 3 level curves = 1,352 full state projections) comparing
        `28:$8B22`, `30:$CE08`, `30:$D128->$DAAA`, and `30:$DAE9..$DAF5` vs
        `classic-opening-original-driver` (`opening` mode + CMJSESSION roundtrip).
  [2/4] Special-move table cost extraction (`28:$81E8..$81F6`), Misugi `type=32`
        1.5x surcharge & exemptions (`26:$8FFB`), 16-bit affordability (`30:$D76B`),
        move-list parser (`28:$8C4A`), and exhausted ordinary exemption (`30:$D717`)
        vs `classic-opening-original-driver` (`cost` & `catalog` modes).
  [3/4] Cycle-exact Bank 30 `$C9C5..$C9E6` RNG update across boundary `$E1` wraps
        (`0/127/128/254/255`), incoming carries `0/1`, and multi-frame countdown
        queues (observed + provisional xorshift32) vs
        `classic-wait-scheduler-tests --original`.
  [4/4] 8 C++ opening, fixture, roster, special-move & wait/random suites.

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


SUITE_NUMBER = 45
SUITE_NAME = "classic_opening_cost_catalog_and_wait_rng"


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


def _word(mem: Any, addr: int) -> int:
    return int(mem[addr]) | (int(mem[addr + 1]) << 8)


def _put_word(buf: bytearray, addr: int, val: int) -> None:
    buf[addr] = val & 0xFF
    buf[addr + 1] = (val >> 8) & 0xFF


def _make_memory(prg: bytes, rom_deps: dict, banks: Tuple[int, int] = (28, 29)):
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [banks[0], banks[1]]
    mem[0x24], mem[0x25], mem[0x23] = banks[0], banks[1], 7
    mem.select = 7
    return mem


def _run_until(mem: Any, cpu: Any, target: int, limit: int = 30000) -> int:
    for count in range(limit):
        if cpu.pc == target:
            return count
        if cpu.pc < 0x8000:
            raise RuntimeError(f"Original CPU left PRG at ${cpu.pc:04x}")
        cpu.step()
    raise RuntimeError(f"Original CPU limit at bank {mem.bank_at(cpu.pc)}:${cpu.pc:04x}")


def _call(mem: Any, rom_deps: dict, address: int, *, a: int = 0, x: int = 0, y: int = 0, limit: int = 30000) -> Any:
    MPU = rom_deps["MPU"]
    cpu = MPU(memory=mem)
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu.pc, cpu.sp, cpu.p = address, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a & 0xFF, x & 0xFF, y & 0xFF
    _run_until(mem, cpu, 0x0200, limit)
    return cpu


def _opening_projection(r: Sequence[int]) -> List[int]:
    result = [
        _word(r, 0x5F7), r[0x5F9], r[0x63E], r[0x5FB], r[0x441],
        r[0x635], r[0x637], r[0x5FE], r[0x5FF], r[0x600], r[0x62A],
        r[0x28], r[0x29], r[0x629], r[0x2A], r[0x26], *r[0x2C:0x30],
    ]
    for ident in range(22):
        base = 0x300 + ident * 12
        result.extend((r[base], r[base + 3], _word(r, base + 1)))
    for ident in (*range(1, 11), *range(12, 22)):
        base = 0x300 + ident * 12
        result.extend((_word(r, base + 5), _word(r, base + 7), r[base + 9], r[base + 10]))
    for ident in (0, 11):
        base = 0x300 + ident * 12
        result.extend(r[base + offset] for offset in (5, 6, 7, 10, 8))
    return result


def _trace_opening_fixture(
    prg: bytes,
    rom_deps: dict,
    campaign: int,
    stage: int,
    side: int,
    home_shape: Tuple[int, int],
    home_lineup: Sequence[Tuple[int, int]],
) -> Tuple[List[int], Tuple[List[int], List[int]]]:
    MPU = rom_deps["MPU"]
    mem = _make_memory(prg, rom_deps, (28, 29))
    mem[0x26], mem[0x2A], mem[0x2B] = stage, campaign, stage + 3
    mem[0x2C], mem[0x2D] = home_shape[0], home_shape[1]
    for ident in range(22):
        base = 0x300 + ident * 12
        if ident < 11:
            mem[base] = home_lineup[ident][0]
            mem[base + 3] = home_lineup[ident][1]
        else:
            mem[base] = 0
            mem[base + 3] = (home_lineup[ident - 11][1] + ident) % 128
    _call(mem, rom_deps, 0x8B22)
    team_pointer = _word(mem.ram, 0x38)
    team_len = max(mem[0x818E:0x8199]) + 1
    team = [int(mem[team_pointer + i]) for i in range(team_len)]
    specs = [(int(mem[0x300 + i * 12]), int(mem[0x303 + i * 12])) for i in range(22)]
    for ident in range(22):
        _call(mem, rom_deps, 0xCE08, a=ident, x=0)
        _put_word(mem.ram, 0x301 + ident * 12, _word(mem.ram, 0x32))
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD128, 0xFD, cpu.UNUSED
    _run_until(mem, cpu, 0xDAAA)
    mem[0x5FB], mem[0x441] = side, side
    mem[0x469] = 1
    factory = _opening_projection(mem.ram)
    cpu.pc, cpu.sp, cpu.p = 0xDAE9, 0xFD, cpu.UNUSED
    _run_until(mem, cpu, 0xDAF5)
    placed = _opening_projection(mem.ram)
    row = ["opening", campaign, stage, factory[0], side, *mem[0x2C:0x30], len(team), *team]
    for typ, lvl in specs:
        row.extend((typ, lvl))
    return row, (factory, placed)


def verify_opening_fixtures_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 612 deterministic + 64 randomized opening fixtures & kickoff formations."""
    driver_exe = resolve_binary(build_dir, "classic-opening-original-driver")
    rows: List[List[Any]] = []
    expected: List[List[int]] = []

    for campaign, stage, side, level in itertools.product(range(3), range(34), (0, 11), (0, 37, 127)):
        home_shape = ((stage + campaign) % 4, campaign)
        home_lineup = [((ident + stage + campaign) % 34 + 1, (level + ident * 3) % 128) for ident in range(11)]
        row, (fac, plc) = _trace_opening_fixture(prg, rom_deps, campaign, stage, side, home_shape, home_lineup)
        rows.append(row)
        expected.extend((fac, plc))

    rng = random.Random(0x4501D128)
    for _ in range(64):
        campaign = rng.randrange(3)
        stage = rng.randrange(34)
        side = rng.choice((0, 11))
        home_shape = (rng.randrange(4), rng.randrange(3))
        home_lineup = [(rng.randrange(1, 35), rng.randrange(128)) for _ in range(11)]
        row, (fac, plc) = _trace_opening_fixture(prg, rom_deps, campaign, stage, side, home_shape, home_lineup)
        rows.append(row)
        expected.extend((fac, plc))

    payload = "".join(" ".join(str(x) for x in r) + "\n" for r in rows)
    proc = run_checked([driver_exe, pack_path], cwd=work, stdin_text=payload, timeout=180)
    actual = [list(map(int, ln.split())) for ln in proc.stdout.splitlines() if ln.strip()]
    if len(actual) != len(expected):
        raise RuntimeError(f"opening output count mismatch: {len(actual)} != {len(expected)}")
    for idx, (want, got) in enumerate(zip(expected, actual)):
        if want != got:
            diffs = [(n, a, b) for n, (a, b) in enumerate(zip(want, got)) if a != b][:10]
            raise RuntimeError(f"opening fixture mismatch at snapshot {idx}: {diffs}")
    return (
        f"28:$8B22/30:$CE08/30:$D128->$DAAA/30:$DAE9..$DAF5 ({len(rows)} fixtures, {len(expected)} projections) == C++",
        len(expected),
    )


def _cost_result_6502(mem: Any, rom_deps: dict, raw: int, typ: int, side: int, action: int, subtype: int, defense: int, stamina: int) -> List[int]:
    mem[0x34], mem[0x35] = 0, 3
    mem[0x300] = typ
    _put_word(mem.ram, 0x301, stamina)
    _put_word(mem.ram, 0x43F, raw)
    mem[0x5FB], mem[0x43B], mem[0x43C] = side, action, subtype
    if defense:
        mem[0x43B] = 1
    _call(mem, rom_deps, 0x8FFB)
    effective = _word(mem.ram, 0x43F)
    _put_word(mem.ram, 0x301, stamina)
    _put_word(mem.ram, 0x43F, raw)
    cpu = _call(mem, rom_deps, 0xD76B)
    affordable = int(not bool(cpu.p & cpu.NEGATIVE) or (defense and subtype == 0))
    return [raw, effective, affordable]


def verify_special_move_costs_and_catalog_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify 28:$81E8..$81F6 cost extraction, 26:$8FFB exemptions, 30:$D76B & 28:$8C4A catalog."""
    driver_exe = resolve_binary(build_dir, "classic-opening-original-driver")
    stats = _make_memory(prg, rom_deps, (28, 29))
    cpu_mem = _make_memory(prg, rom_deps, (26, 27))
    MPU = rom_deps["MPU"]

    records = set()
    for table in (0x9460, 0x9554):
        pointers = [_word(stats, table + 2 * i) for i in range(6)]
        if table == 0x9554:
            pointers[-1] = 0x959E
        for start, end in zip(pointers, pointers[1:]):
            for addr in range(start, end, 4):
                records.add((int(stats[addr + 2]), int(stats[addr + 3])))
    records.update((lo, hi) for lo in (0, 1, 127, 128, 255) for hi in range(256))

    cost_rows: List[List[Any]] = []
    cost_expected: List[List[int]] = []
    contexts = ((32, 0, 0, 2, 0), (32, 0, 0, 3, 0), (32, 11, 0, 3, 0), (31, 0, 0, 3, 0))
    for low, high in sorted(records):
        stats[0x32], stats[0x33] = 0, 5
        stats[0x502], stats[0x503] = low, high
        cpu = MPU(memory=stats)
        cpu.pc, cpu.y, cpu.p = 0x81E8, 1, cpu.UNUSED
        _run_until(stats, cpu, 0x81F6)
        raw = _word(stats, 0x43F)
        for typ, side, action, subtype, defense in contexts:
            for stamina in (max(raw - 1, 0), raw, 32768):
                cost_rows.append(["cost", low, high, typ, side, action, subtype, defense, stamina])
                cost_expected.append(_cost_result_6502(cpu_mem, rom_deps, raw, typ, side, action, subtype, defense, stamina))

    for typ, side, action, subtype, defense in itertools.product(
        (31, 32, 33), (0, 11), (0, 1, 2, 3), (0, 2, 3, 63, 64, 128, 192, 255), (0, 1)
    ):
        for raw, stamina in ((0, 0), (1, 0), (81, 80), (81, 81), (1023, 1534), (1023, 32768)):
            cost_rows.append(["cost", raw & 255, raw >> 8, typ, side, action, subtype, defense, stamina])
            cost_expected.append(_cost_result_6502(cpu_mem, rom_deps, raw, typ, side, action, subtype, defense, stamina))

    p_cost = run_checked(
        [driver_exe, pack_path],
        cwd=work,
        stdin_text="".join(" ".join(str(x) for x in r) + "\n" for r in cost_rows),
        timeout=180,
    )
    got_cost = [list(map(int, ln.split())) for ln in p_cost.stdout.splitlines() if ln.strip()]
    if got_cost != cost_expected:
        for idx, (w, g) in enumerate(zip(cost_expected, got_cost)):
            if w != g:
                raise RuntimeError(f"cost mismatch at row {idx} ({cost_rows[idx]}): want={w}, got={g}")
        raise RuntimeError(f"cost count mismatch: {len(got_cost)} != {len(cost_expected)}")

    # 28:$8C4A catalog list parser + 30:$D717 exhausted ordinary exemption
    cat_mem = _make_memory(prg, rom_deps, (28, 29))
    cat_rows: List[List[Any]] = []
    cat_expected: List[List[int]] = []
    options = [(3, 0), (5, 1), (5, 2), (3, 2)]
    for typ, variant, action, stamina in itertools.product((1, 32), range(3), (0, 1, 3), (0, 79, 80, 300)):
        pointer = _word(cat_mem, 0x9460 + action * 2)
        count = (_word(cat_mem, 0x9460 + (action + 1) * 2) - pointer) // 4
        avail = [(sub, ctx) for sub, ctx in options if sub < count]
        encoded = [sub * 4 + ctx for sub, ctx in avail] + [3]
        cat_mem[0x500 : 0x500 + len(encoded)] = encoded
        cat_mem[0x48], cat_mem[0x49], cat_mem[0x430], cat_mem[0x46], cat_mem[0x44E] = 0, 5, 0, 0, variant
        _call(cat_mem, rom_deps, 0x8C4A)
        selected = list(cat_mem.ram[0x431 : 0x431 + cat_mem[0x430]])
        rules = [(sub, ctx + 1) for sub, ctx in avail]
        row: List[Any] = ["catalog", typ, action, variant, 0, stamina, len(rules), 3]
        for sub, ctx_plus in rules:
            row.extend((sub, ctx_plus))
        res = [len(selected) + 1]
        for sub in [0, *selected]:
            off = pointer + 4 * sub
            raw = int(cat_mem[off + 2]) | ((int(cat_mem[off + 3]) & 3) << 8)
            _, eff, aff = _cost_result_6502(cpu_mem, rom_deps, raw, typ, 0, action, sub, 0, stamina)
            if sub == 0 and action not in (0, 3):
                aff = 1
            res.extend((sub, raw, eff, aff))
        cat_rows.append(row)
        cat_expected.append(res)

    p_cat = run_checked(
        [driver_exe, pack_path],
        cwd=work,
        stdin_text="".join(" ".join(str(x) for x in r) + "\n" for r in cat_rows),
        timeout=120,
    )
    got_cat = [list(map(int, ln.split())) for ln in p_cat.stdout.splitlines() if ln.strip()]
    if got_cat != cat_expected:
        for idx, (w, g) in enumerate(zip(cat_expected, got_cat)):
            if w != g:
                raise RuntimeError(f"catalog mismatch at row {idx} ({cat_rows[idx]}): want={w}, got={g}")
        raise RuntimeError(f"catalog count mismatch: {len(got_cat)} != {len(cat_expected)}")

    total = len(cost_rows) + len(cat_rows)
    return (
        f"28:$81E8/26:$8FFB/30:$D76B cost ({len(cost_rows)}); 28:$8C4A/30:$D717 catalog ({len(cat_rows)}) == C++",
        total,
    )


def verify_wait_scheduler_rng_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 30:$C9C5..$C9E6 cycle-exact sound-RAM RNG & wait countdowns vs --original."""
    wait_exe = resolve_binary(build_dir, "classic-wait-scheduler-tests")
    ObservedCartridge = rom_deps["ObservedCartridge"]
    MPU = rom_deps["MPU"]
    rng = random.Random(0xC9C5E1E2)

    lines: List[str] = []
    observed_steps = 0
    provisional_steps = 0

    boundary_specs = [
        (0, 0x00, 0x00, 1, 0),
        (127, 0x7F, 0x80, 3, 1),
        (128, 0x80, 0xFF, 4, 0),
        (254, 0xFF, 0x01, 5, 1),
        (255, 0x40, 0xC0, 4, 0),
    ]
    for idx in range(24):
        boundary_specs.append((rng.randrange(256), rng.randrange(256), rng.randrange(256), rng.randint(1, 10), rng.randrange(2)))

    for start_idx, r1, r2, length, start_carry in boundary_specs:
        ram = bytearray(2048)
        ram[0xE1], ram[0xE2], ram[0xE3] = start_idx, r1, r2
        for i in range(256):
            ram[0x300 + i] = rng.randrange(256)
            ram[0x700 + i] = rng.randrange(256)
        lines.append(f"observed {length}\n")
        for step in range(length):
            before = bytes(ram)
            mem = ObservedCartridge(prg, before, None, set())
            mem.registers[6:8] = [30, 31]
            mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
            cpu = MPU(memory=mem)
            cpu.pc, cpu.sp = 0xC9C5, 0xFD
            carry = (start_carry + step) & 1
            cpu.p = cpu.UNUSED | carry
            for _ in range(100):
                if cpu.pc == 0x0200:
                    break
                cpu.step()
            else:
                raise RuntimeError("30:$C9C5 exceeded instruction limit")
            after = bytes(mem.ram[:2048])
            lines.append(f"{carry} {before.hex()} {after.hex()}\n")
            ram = bytearray(after)
            observed_steps += 1

    # Also validate provisional xorshift32 wait countdown sequences
    for p_idx in range(12):
        seed = rng.randrange(1, 0xFFFFFFFF)
        length = 1 + (p_idx % 8)
        ram = bytearray(2048)
        ram[0xE1], ram[0xE2], ram[0xE3] = rng.randrange(256), seed & 0xFF, (seed >> 8) & 0xFF
        for i in range(256):
            ram[0x300 + i] = rng.randrange(256)
            ram[0x700 + i] = rng.randrange(256)
        lines.append(f"provisional {length} {seed} {bytes(ram).hex()}\n")
        provisional_steps += length

    input_path = work / "wait_original_rows.txt"
    input_path.write_text("".join(lines), encoding="utf-8")
    proc = run_checked([wait_exe, "--original", input_path], cwd=work, timeout=120)
    pass_lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip().startswith("PASS ")]
    expected_queues = len(boundary_specs) + 12
    if len(pass_lines) != expected_queues:
        raise RuntimeError(f"classic-wait-scheduler --original pass count mismatch: {len(pass_lines)} != {expected_queues}")

    total = observed_steps + provisional_steps
    return (
        f"30:$C9C5..$C9E6 observed ({observed_steps} frames / {len(boundary_specs)} queues) + provisional ({provisional_steps}) == C++",
        total,
    )


def verify_opening_cost_wait_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 8 compiled C++ opening, fixture, roster, special-move & wait/random suites."""
    suites = (
        "classic-wait-scheduler-tests",
        "classic-roster-setup-tests",
        "classic-special-moves-tests",
        "classic-fixture-content-tests",
        "classic-fixture-catalog-tests",
        "classic-fixture-roster-tests",
        "runtime-random-tests",
        "reference-random-cpu-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ opening, fixture, special-move & wait/random suites PASS", len(suites)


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
        return skipped_report("SKIPPED: --offline requested; classic opening, cost/catalog & wait RNG 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); classic opening/cost/wait RNG parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "classic-opening-original-driver")
        resolve_binary(resolved_build, "classic-wait-scheduler-tests")
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_opening_wait_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_opening_fixtures_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "opening_fixtures_and_formations", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_special_move_costs_and_catalog_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "special_move_costs_and_catalog", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_wait_scheduler_rng_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "wait_scheduler_rng_and_provenance", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_opening_cost_wait_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_opening_cost_wait_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 classic opening, cost/catalog & wait RNG parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 opening fixtures, stamina & kickoff formations (28:$8B22/30:$CE08/30:$DAE9)...",
                "[2/4] Verifying 6502 special-move costs, Misugi exemptions & catalog parser (28:$81E8/26:$8FFB/28:$8C4A)...",
                "[3/4] Verifying 6502 observed wait-scheduler RNG & provenance (30:$C9C5..$C9E6)...",
                "[4/4] Verifying 8 C++ opening, fixture, roster, special-move & wait/random suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
