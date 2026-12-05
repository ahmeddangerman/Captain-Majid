#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for Period, Halftime, Overtime, PK & 34-stage rules.

Compares compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU
execution and ROM Bank 0/26/28/30 checks:
  1. Full 34-stage ROM vs native matrix (`tools/check_all34_stages_original.py` ->
     `classic-all34-stages-tests`: 34 stages, 1088 GK AI, 340 outfield AI, 748 special-shot lists).
  2. Bank 0 `$8000` 6502 period/OT/PK/result dispatcher (4 periods x 34 stages x 3 score regimes)
     + Bank 30 `$D022` halftime/pre-ET stamina recovery (`observed-world-round-tests --period-stamina`,
     `classic-agy-mod-manifest-tests`) + Bank 26 `$95F5/$9611/$9623/$96CC/$965A/$96BA/$96A3`
     penalty shootout rules (`classic-penalty-order-tests`, `classic-penalty-round-tests`).
  3. 13-binary C++ Period, Halftime, Overtime, Penalty Shootout & Result test matrix in --build-dir.

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
from itertools import product
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Optional, Sequence

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

CXX_PERIOD_PK_SUITES = (
    "classic-period-owner-tests",
    "classic-period-runtime-tests",
    "period-session-tests",
    "classic-original-penalty-session-tests",
    "classic-penalty-launch-tests",
    "classic-penalty-order-tests",
    "classic-penalty-round-tests",
    "classic-penalty-session-tests",
    "original-penalty-runtime-tests",
    "original-penalty-session-io-tests",
    "classic-direct-keeper-result-tests",
    "classic-result-routes-tests",
    "classic-result-tests",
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


def verify_bank0_period_dispatcher(prg: bytes, deps: dict) -> str:
    """Execute 6502 Bank 0 $8000 dispatcher across 4 periods x 34 stages x 3 score regimes."""
    MPU = deps["MPU"]
    PeriodCartridge = deps["PeriodCartridge"]

    branch_counts = {
        "result_win": 0,
        "result_loss": 0,
        "result_draw_or_final": 0,
        "halftime_stamina_30_d022": 0,
        "next_period_kickoff": 0,
        "penalty_shootout_pk": 0,
    }
    scores = ((2, 1), (1, 2), (2, 2))
    cases = 0
    for variant, (period, stage, (home, away)) in enumerate(product(range(4), range(34), scores)):
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 0, 2
        raw[0x26], raw[0x27] = stage, period
        raw[0x28], raw[0x29] = home, away
        raw[0x2B] = stage + 3
        raw[0xE2] = (variant * 37) & 0xFF
        mem = PeriodCartridge(prg, bytes(raw), None, set())
        mem.select = 7
        mem.registers[6:8] = [0, 2]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8000, 0x50, cpu.UNUSED

        for _ in range(250):
            boundary = (mem.bank_at(cpu.pc), cpu.pc)
            if boundary == (0, 0x8206):
                assert home > away, f"Expected home win at 0:$8206 (got {home}:{away} period={period} stage={stage})"
                branch_counts["result_win"] += 1
                break
            if boundary == (0, 0x81E6):
                assert home < away or (home == away and period == 1 and stage == 22), (
                    f"Unexpected 0:$81E6 branch (got {home}:{away} period={period} stage={stage})"
                )
                branch_counts["result_loss"] += 1
                break
            if boundary == (0, 0x81D1):
                assert home == away and period == 3 and stage in (6, 7, 8, 9, 10, 22, 32), (
                    f"Unexpected 0:$81D1 draw branch (got {home}:{away} period={period} stage={stage})"
                )
                branch_counts["result_draw_or_final"] += 1
                break
            if boundary == (30, 0xD022):
                branch_counts["halftime_stamina_30_d022"] += 1
                break
            if boundary == (0, 0x8017):
                if mem[0x27] == 4:
                    branch_counts["penalty_shootout_pk"] += 1
                else:
                    branch_counts["next_period_kickoff"] += 1
                break
            cpu.step()
        else:
            raise RuntimeError(f"0:$8000 dispatcher exceeded step bound on period={period} stage={stage} score={home}:{away}")
        cases += 1

    assert cases == 408
    assert branch_counts["penalty_shootout_pk"] == 32, f"Expected 32 PK branches, got {branch_counts}"
    assert branch_counts["result_draw_or_final"] == 7, f"Expected 7 group/tie 0:$81D1 branches, got {branch_counts}"
    assert branch_counts["result_win"] == 68, f"Expected 68 win branches, got {branch_counts}"
    assert branch_counts["result_loss"] == 69, f"Expected 69 loss/stage-22-tie branches, got {branch_counts}"
    assert branch_counts["halftime_stamina_30_d022"] == 130, f"Expected 130 halftime stamina branches, got {branch_counts}"
    assert branch_counts["next_period_kickoff"] == 102, f"Expected 102 next-period branches, got {branch_counts}"
    return (
        f"{cases}/408 Bank 0 $8000 period/OT/PK/result branches verified "
        f"(win={branch_counts['result_win']}, loss={branch_counts['result_loss']}, "
        f"draw={branch_counts['result_draw_or_final']}, stamina={branch_counts['halftime_stamina_30_d022']}, "
        f"ot_kickoff={branch_counts['next_period_kickoff']}, pk={branch_counts['penalty_shootout_pk']})"
    )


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
            "period/PK/34-stage 6502 parity skipped cleanly on clean machine."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from check_halftime_and_penalty_original import verify_halftime_stamina, verify_penalty_rules
        from export_classic_progression import export_classic_progression
        from observe_classic_lifecycle_original import LifecycleMemory, LifecycleTrace, helper_memory, run_helper
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
        from trace_period_restart_original import PeriodCartridge
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "export_classic_progression": export_classic_progression,
        "LifecycleMemory": LifecycleMemory,
        "LifecycleTrace": LifecycleTrace,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
    }

    started = time.monotonic()
    print("[1/3] Verifying 34-stage ROM vs native matrix...")
    all34_exe = resolve_binary(build_dir, "classic-all34-stages-tests")
    all34_proc = run_checked(
        [
            sys.executable,
            ROOT / "tools" / "check_all34_stages_original.py",
            "--rom",
            rom_path,
            "--pack",
            pack_path,
            "--exe",
            all34_exe,
        ],
        cwd=ROOT,
        timeout=60,
    )
    print(f"  PASS: {all34_proc.stdout.strip().splitlines()[-1]}")

    print("[2/3] Verifying 6502 period dispatch (0:$8000), halftime stamina (30:$D022) & PK rules (26:$95F5..$96A3)...")
    dispatch_summary = verify_bank0_period_dispatcher(prg, deps)
    print(f"  PASS: {dispatch_summary}")

    analysis_dir = ROOT.parent / "Captain-Majid-analysis"
    analysis_dir.mkdir(parents=True, exist_ok=True)
    private_tmp = pathlib.Path(tempfile.mkdtemp(prefix="_tmp_qa_period_pk_", dir=str(analysis_dir)))
    try:
        stamina_summary = verify_halftime_stamina(prg, deps, build_dir, pack_path, private_tmp)
        print(f"  PASS: {stamina_summary}")
        pk_summary = verify_penalty_rules(prg, deps, build_dir, private_tmp)
        print(f"  PASS: {pk_summary}")
    finally:
        shutil.rmtree(private_tmp, ignore_errors=True)

    print(f"[3/3] Verifying {len(CXX_PERIOD_PK_SUITES)}-binary C++ Period, Halftime, OT, PK & Result matrix...")
    for stem in CXX_PERIOD_PK_SUITES:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=60)
    print(f"  PASS: {len(CXX_PERIOD_PK_SUITES)}/{len(CXX_PERIOD_PK_SUITES)} C++ Period/PK/Result suites PASS")

    elapsed = time.monotonic() - started
    print(
        f"PASS: 6502 period/halftime/PK, 34-stage matrix & {len(CXX_PERIOD_PK_SUITES)} C++ suites passed in {elapsed:.2f}s"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
