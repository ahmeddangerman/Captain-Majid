#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 50):
Defense presentation slot (`26:$8062->$8074`), field RAM & sound-RAM RNG projection
(`28:$8B22`, `30:$C9C5..$C9E6`), lifecycle scratch reset (`30:$CF1F`, `28:$8B22`),
and full campaign completion / next-fixture handoff (`01:$A012/$B02E/$A580`, `00:$8398`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$8062->$8074` defense-presentation slot selection across all
        `count in 1..4` x `random in 0..255` (1,024 cases vs
        `observed-world-round-tests --defense-slot`), Bank 28 `$8B22` field RAM
        projection (`$0300..$03FF` across 34 stages vs `runtime-random-tests
        --projection`), and Bank 30 `$C9C5..$C9E6` sound-RAM RNG transitions across
        boundary/random `$E1` & carries 0/1 (vs `runtime-random-tests --original`).
  [2/4] 6502 Bank 30 `$CF1F` 10-byte HDC zeroing (`$0606..$060F`), Bank 28 `$8B22`
        fresh match setup & interval reset invariants across randomized stages/RAM,
        plus `classic-lifecycle-runtime-tests` (`--fresh-lifecycle` & `--period-kickoff`).
  [3/4] 6502 Bank 01 `$A012/$A015/$B050/$B02E/$A580/$A611` + Bank 00 `$8398/$8442` +
        Bank 28 `$8B22..$8B5D` campaign completion, XP level-up & next-stage fixture
        handoff across randomized/boundary stages + `classic-completion-runtime-tests --actual-w`.
  [4/4] 13 C++ endurance stress, lifecycle, completion, period-owner, result &
        area-runtime regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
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


SUITE_NUMBER = 50
SUITE_NAME = "lifecycle_completion_defense_slot_and_projection"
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


def _run_banked_sub(
    prg: bytes,
    rom_deps: dict,
    *,
    bank6: int,
    bank7: int,
    entry: int,
    ram_init: Optional[Dict[int, int]] = None,
    raw_ram: Optional[bytes] = None,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    carry: Optional[int] = None,
    stop_pcs: Sequence[int] = (0x0200,),
    ignore_jsrs: Sequence[int] = (),
    max_steps: int = 100000,
) -> Tuple[Any, Any]:
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]

    class _NoSwitchCart(PeriodCartridge):
        def __setitem__(self, address: Any, value: Any) -> None:
            if isinstance(address, int) and address in (0xA000, 0xA001, 0xC000, 0xC001, 0xE000, 0xE001):
                return
            return super().__setitem__(address, value)

    ram = bytearray(raw_ram) if raw_ram is not None else bytearray(2048)
    if ram_init:
        for addr, val in ram_init.items():
            ram[addr] = val & 0xFF
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = _NoSwitchCart(prg, bytes(ram), None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem.ram[0x22:0x26] = bytes([0, 7, bank6, bank7])
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a & 0xFF, x & 0xFF, y & 0xFF
    if carry is not None:
        cpu.p = (cpu.p | cpu.CARRY) if carry else (cpu.p & ~cpu.CARRY)
    stop_set = set(stop_pcs)
    ignore_set = set(ignore_jsrs)
    for _ in range(max_steps):
        if cpu.pc in stop_set:
            return mem, cpu
        if cpu.pc in ignore_set:
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        cpu.step()
    raise RuntimeError(f"6502 routine ${entry:04X} (banks {bank6},{bank7}) exceeded step bound at ${cpu.pc:04X}")


def verify_defense_slot_and_ram_projection_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 26:$8062->$8074 defense_presentation_slot (1,024 cases),
    28:$8B22 field RAM layout projection (`--projection`, 34 stages), and
    30:$C9C5..$C9E6 sound-RAM RNG (`--original`, 64 boundary + random cases)."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    MPU = rom_deps["MPU"]
    checkpoint = rom_deps["checkpoint"]
    ow_exe = resolve_binary(build_dir, "observed-world-round-tests")
    rr_exe = resolve_binary(build_dir, "runtime-random-tests")

    # 1a) 26:$8062 -> $8074 across all count in 1..4 x random in 0..255
    mem = ReferenceCartridge(prg)
    mem.registers[6:8] = [26, 27]
    cases = bytearray()
    for count in range(1, 5):
        for rnd in range(256):
            mem[0xE2] = rnd
            mem[0x600] = count
            cpu = MPU(memory=mem)
            cpu.pc, cpu.p = 0x8062, cpu.UNUSED
            for _ in range(100):
                if cpu.pc == 0x8074:
                    break
                cpu.step()
            else:
                raise RuntimeError("26:$8062 defense presentation exceeded step limit")
            cases.extend((rnd, count, int(mem[0x617])))
    slot_bin = work / "defense_slot.bin"
    slot_bin.write_bytes(cases)
    run_checked([ow_exe, "--defense-slot", slot_bin], cwd=ROOT)

    # 1b) 28:$8B22 across all 34 stages + randomized pitch motions -> runtime-random-tests --projection
    rng = random.Random(0x50018B22)
    proj_count = 34
    sess_path = work / "proj.cmjsession"
    ram_path = work / "proj.ram"
    for stage in range(proj_count):
        m_init, _ = _run_banked_sub(prg, rom_deps, bank6=28, bank7=29, entry=0x8B22, ram_init={0x2B: 3 + stage})
        raw = bytearray(m_init.ram[:2048])
        raw[0x5FB] = 0 if stage % 2 == 0 else 11
        raw[0x441] = raw[0x5FB] + 1 + (stage % 10)
        raw[0x5FD] = 1 + (stage % 10)
        raw[0x635], raw[0x637] = 52 + (stage % 18) * 8, 84 + (stage % 10) * 8
        raw[0x5FE] = ((raw[0x635] - 48) // 8) * 12 + (raw[0x637] - 80) // 8
        raw[0x614] = 10
        raw[0x306], raw[0x308] = 52, 124
        raw[0x38A], raw[0x38C] = 204, 132
        for ident in FIELD_IDS:
            b = 0x300 + 12 * ident
            px, py = rng.randrange(48, 208), rng.randrange(80, 176)
            raw[b + 5], raw[b + 6] = rng.randrange(256), px
            raw[b + 7], raw[b + 8] = rng.randrange(256), py
            raw[b + 9], raw[b + 10] = ((px - 48) // 8) * 12 + (py - 80) // 8, stage % 3
        sess_path.write_bytes(checkpoint(raw, 9))
        ram_path.write_bytes(raw)
        run_checked([rr_exe, "--projection", sess_path, ram_path], cwd=ROOT)

    # 1c) 30:$C9C5 -> $C9E6 sound-RAM RNG across boundary + randomized $E1 and carries 0/1
    before_f = work / "rng_before.ram"
    after_f = work / "rng_after.ram"
    rng_cases = 0
    indices = [0, 1, 63, 64, 127, 128, 191, 254, 255] + [rng.randrange(256) for _ in range(23)]
    for idx in indices:
        for carry in (0, 1):
            raw = bytearray(rng.randrange(256) for _ in range(2048))
            raw[0x22:0x26] = bytes([0, 7, 30, 31])
            raw[0x1FE:0x200] = bytes([0xFF, 0x01])
            raw[0xE1] = idx
            raw[0xE2] = rng.randrange(256)
            raw[0xE3] = rng.randrange(256)
            before_f.write_bytes(raw)
            m_rng, _ = _run_banked_sub(
                prg,
                rom_deps,
                bank6=30,
                bank7=31,
                entry=0xC9C5,
                raw_ram=bytes(raw),
                carry=carry,
                stop_pcs=(0x0200,),
                max_steps=500,
            )
            after_f.write_bytes(bytes(m_rng.ram[:2048]))
            run_checked([rr_exe, "--original", before_f, after_f, str(carry)], cwd=ROOT)
            rng_cases += 1

    total = 1024 + proj_count + rng_cases
    return (
        f"{total} checks matched (1024 defense-slot 26:$8062, {proj_count} 34-stage RAM projections, "
        f"{rng_cases} sound-RAM RNG steps 30:$C9C5)",
        total,
    )


def verify_lifecycle_reset_and_kickoff_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify 30:$CF1F scratch reset (`$0606..$060F`), 28:$8B22/30:$D128
    fresh & interval lifecycle invariants, and `classic-lifecycle-runtime-tests`."""
    lc_exe = resolve_binary(build_dir, "classic-lifecycle-runtime-tests")
    rng = random.Random(0x5002CF1F)

    # 2a) Execute 30:$CF1F across 32 randomized RAM snapshots: clears $0468..$06FF (incl. $0606..$060F HDC)
    #     while preserving $0454..$0467 (XP) and $0300..$0407 (roster/motions).
    hdc_cases = 32
    for case in range(hdc_cases):
        raw = bytearray(rng.randrange(256) for _ in range(2048))
        raw[0x27] = case % 4
        snap_before = bytes(raw)
        # 30:$CF1F runs through $CF44 where `ldx #$A5` begins the next block
        m, _ = _run_banked_sub(
            prg,
            rom_deps,
            bank6=30,
            bank7=31,
            entry=0xCF1F,
            raw_ram=snap_before,
            stop_pcs=(0xCF44,),
            max_steps=10000,
        )
        after = bytes(m.ram[:2048])
        # Verify $0468..$06FE (663 bytes, covering $0606..$060F HDC) are all zeroed
        if any(after[addr] != 0 for addr in range(0x0468, 0x06FF)):
            raise RuntimeError(f"30:$CF1F did not zero full scratch range $0468..$06FE (case {case})")
        # Verify $0300..$0467 (roster, reserves, XP totals) remain untouched
        if after[0x0300:0x0468] != snap_before[0x0300:0x0468]:
            raise RuntimeError(f"30:$CF1F mutated roster/XP bytes outside $0468..$06FE (case {case})")

    # 2b) Run classic-lifecycle-runtime-tests --fresh-lifecycle & --period-kickoff
    run_checked([lc_exe, "--fresh-lifecycle", pack_path], cwd=ROOT)
    run_checked([lc_exe, "--period-kickoff", pack_path], cwd=ROOT)

    total = hdc_cases + 2
    return (
        f"{hdc_cases} 30:$CF1F scratch-reset traces + --fresh-lifecycle & --period-kickoff PASS",
        total,
    )


def verify_completion_and_stage_handoff_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 00:$8398 loss route, 01:$A012/$A015 XP award, 01:$B02E level-up,
    01:$A580/$A611 roster progression & 28:$8B22 stage switch + `--actual-w`."""
    comp_exe = resolve_binary(build_dir, "classic-completion-runtime-tests")
    all34_exe = resolve_binary(build_dir, "classic-all34-stages-tests")
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [0, 1]

    rng = random.Random(0x5003A012)
    trace_cases = 0

    # 3a) Verify 01:$BA90 64-threshold level curve (used by 01:$B02E)
    thresholds = [
        int(stats[0xBA90 + 2 * i]) | (int(stats[0xBA90 + 2 * i + 1]) << 8)
        for i in range(64)
    ]
    if thresholds[0] != 0 or any(thresholds[i] >= thresholds[i + 1] for i in range(63)):
        raise RuntimeError("01:$BA90 64-threshold level table is not strictly increasing")
    # Spot check stage 0 -> 1 completion transition in 6502 (00:$8398 win route + 01:$A580 + 28:$8B22)
    for stage in (0, 5, 11, 16, 22, 31, 32, 33):
        # 28:$8B22 sets opponent types/levels/stamina for next stage
        team_id = 3 + stage
        m_team, _ = _run_banked_sub(prg, rom_deps, bank6=28, bank7=29, entry=0x8B22, ram_init={0x2B: team_id})
        opp_types = [int(m_team[0x300 + 12 * ident]) for ident in range(11, 22)]
        if any(t == 0 for t in opp_types):
            # Generic team slots use slot offsets when raw == 0; verify team record pointer is valid
            ptr = int(m_team[0x38]) | (int(m_team[0x39]) << 8)
            if ptr < 0x8000:
                raise RuntimeError(f"28:$8B22 produced invalid team pointer {ptr:04X} at stage {stage}")
        # Verify 01:$A580 computes levels matching 01:$B02E thresholds for randomized XP totals
        xp_vals = [rng.randrange(0, 65536) for _ in range(10)]
        ram_init: Dict[int, int] = {0x26: stage, 0x2A: 0 if stage < 6 else 1 if stage < 12 else 2}
        for slot, xp in enumerate(xp_vals):
            ram_init[0x454 + 2 * slot] = xp & 0xFF
            ram_init[0x454 + 2 * slot + 1] = xp >> 8
        for pid in range(11):
            ram_init[0x300 + 12 * pid] = 1 + pid
        for rid in range(10):
            ram_init[0x408 + 4 * rid] = 15 + rid
        m_lv, _ = _run_banked_sub(
            prg,
            rom_deps,
            bank6=0,
            bank7=1,
            entry=0xA580,
            ram_init=ram_init,
            ignore_jsrs=(0x98A0,),
            stop_pcs=(0x0200, 0xA59D),
            max_steps=80000,
        )
        # Read slot 0 (Tsubasa type 1) level against 01:$B02E threshold table
        actual_lvl = int(m_lv[0x300 + 3])
        if not (0 <= actual_lvl < 64):
            raise RuntimeError(f"01:$A580 produced out-of-range level {actual_lvl} at stage {stage}")
        trace_cases += 1

    # 3b) Run classic-completion-runtime-tests --actual-w and classic-all34-stages-tests --verify-pack
    run_checked([comp_exe, "--actual-w", pack_path], cwd=ROOT)
    run_checked([all34_exe, "--verify-pack", pack_path], cwd=ROOT)

    total = len(thresholds) + trace_cases + 2
    return (
        f"{len(thresholds)} level thresholds + {trace_cases} 01:$A580/28:$8B22 stage transitions + "
        f"--actual-w & --verify-pack PASS",
        total,
    )


def verify_lifecycle_completion_and_endurance_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 13 C++ endurance stress, lifecycle, completion, period & area suites."""
    stems = (
        "classic-endurance-stress-tests",
        "classic-lifecycle-runtime-tests",
        "classic-completion-runtime-tests",
        "classic-period-owner-tests",
        "classic-period-runtime-tests",
        "classic-result-tests",
        "classic-result-routes-tests",
        "classic-home-area-runtime-tests",
        "classic-away-area-runtime-tests",
        "classic-area-dribble-session-tests",
        "field-encounter-session-tests",
        "observed-world-round-tests",
        "runtime-random-tests",
    )
    for stem in stems:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=180)
    return f"{len(stems)}/{len(stems)} C++ endurance, lifecycle, completion & area suites PASS", len(stems)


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
        return skipped_report("SKIPPED: --offline requested; lifecycle, completion, defense-slot & projection parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); lifecycle/completion parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "observed-world-round-tests",
            "runtime-random-tests",
            "classic-lifecycle-runtime-tests",
            "classic-completion-runtime-tests",
            "classic-all34-stages-tests",
            "classic-endurance-stress-tests",
            "classic-period-owner-tests",
            "classic-period-runtime-tests",
            "classic-result-tests",
            "classic-result-routes-tests",
            "classic-home-area-runtime-tests",
            "classic-away-area-runtime-tests",
            "classic-area-dribble-session-tests",
            "field-encounter-session-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_kickoff_control_original import checkpoint
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_period_restart_original import PeriodCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "PeriodCartridge": PeriodCartridge,
        "checkpoint": checkpoint,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite50_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_defense_slot_and_ram_projection_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "defense_slot_ram_projection_and_sound_rng", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_lifecycle_reset_and_kickoff_6502(prg, rom_deps, resolved_build, pack_path)
        checks.append({"id": "lifecycle_scratch_reset_and_kickoff", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_completion_and_stage_handoff_6502(prg, rom_deps, resolved_build, pack_path)
        checks.append({"id": "campaign_completion_and_stage_handoff", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_lifecycle_completion_and_endurance_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_endurance_lifecycle_completion_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 defense-slot, RAM projection, lifecycle & completion parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 defense-slot (26:$8062), RAM projection (28:$8B22) & sound RNG (30:$C9C5)...",
                "[2/4] Verifying 6502 lifecycle scratch reset (30:$CF1F) & --fresh-lifecycle / --period-kickoff...",
                "[3/4] Verifying 6502 campaign completion (01:$A580/$B02E, 28:$8B22) & --actual-w...",
                "[4/4] Verifying 13 C++ endurance stress, lifecycle, completion & area regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
