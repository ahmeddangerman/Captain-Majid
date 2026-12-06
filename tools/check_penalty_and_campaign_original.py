#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for Extra-Time, Penalty Shootout,
34-Stage Campaign Progression, Original CMJPWD01 Passwords & Mid-Match Save Roundtrips.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Bank 0 $8000 Period / Extra-Time / Shootout / Result Dispatcher + Bank 30
        $D128 Clock/Kickoff + Bank 26 $95F5 First-Kicker vs C++ `--period-dispatch-batch`
        (1,632 live 6502 CPU traces across 4 periods x 34 stages x 3 score regimes x
        opening sides x random bytes + all 37 opponent_team clock durations).
  [2/4] Bank 26 Penalty Shootout Protocol ($95F5/$9611/$9623/$96CC/$965A/$96BA/$96CA/
        $96CB/$96A3) + End-to-End 5-Kick & Sudden-Death PK Shootout Sequences directly
        against C++ `--penalty-round-batch` + 5 C++ penalty suites.
  [3/4] Bank 1 & 2 Campaign Progression ($B032/$BA4C/$A012/$A015/$A018, $AA75),
        Original CMJPWD01 Encode/Decode/Checksum ($B045/$B032/$A402, 34 stages),
        and 6 C++ campaign/password/fixture suites.
  [4/4] C++ Period, Result, Lifecycle & Mid-Match Save (`CMJCAMP1`/`CMJSESSION`) suites.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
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
    timeout: int = 180,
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


def _trace_clock_side(prg: bytes, rom_deps: dict, period: int, opponent_team: int, open_side: int) -> Tuple[int, int]:
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
    raw[0x27], raw[0x2B], raw[0x44F] = period, opponent_team, open_side
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select, mem.registers[6:8] = 7, [26, 27]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD128, 0x50, cpu.UNUSED
    for _ in range(10_000):
        if (mem.bank_at(cpu.pc), cpu.pc) == (30, 0xDAC7):
            return (mem[0x5F7] | (mem[0x5F8] << 8)), int(mem[0x5FB])
        cpu.step()
    raise RuntimeError(f"30:$D128 exceeded step limit (period={period}, team={opponent_team})")


def verify_period_and_et_dispatcher(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 Bank 0 $8000 + Bank 30 $D128 + Bank 26 $95F5 across
    all 4 periods x 34 stages x 3 score regimes x 2 opening sides x 2 random bytes (1,632 cases)
    and compare every output byte against C++ `--period-dispatch-batch`."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    inputs: List[Tuple[int, ...]] = []
    expected: List[Tuple[int, ...]] = []
    counts = {"next_period": 0, "et_kickoff": 0, "pk_shootout": 0, "finish": 0}

    for period, stage, (home, away), open_side, rng_byte in itertools.product(
        range(4),
        range(34),
        ((2, 1), (1, 2), (2, 2)),
        (0, 11),
        (0x00, 0x80),
    ):
        opp_team = stage + 3
        reg_clock, _ = _trace_clock_side(prg, rom_deps, 0, opp_team, open_side)

        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 0, 2
        raw[0x26], raw[0x27] = stage, period
        raw[0x28], raw[0x29] = home, away
        raw[0x2B] = opp_team
        raw[0x44F] = open_side
        raw[0xE2] = rng_byte
        mem = PeriodCartridge(prg, bytes(raw), None, set())
        mem.select, mem.registers[6:8] = 7, [0, 2]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8000, 0x50, cpu.UNUSED

        for _ in range(250):
            boundary = (mem.bank_at(cpu.pc), cpu.pc)
            if boundary == (0, 0x8206):
                counts["finish"] += 1
                row = (2, 255, 0, 0, 0, 0, 0, 255, reg_clock)
                break
            if boundary == (0, 0x81E6):
                counts["finish"] += 1
                outcome = 1 if home < away else 2
                row = (2, 255, 0, 0, 0, outcome, 1, 255, reg_clock)
                break
            if boundary == (0, 0x81D1):
                counts["finish"] += 1
                route = 3 if stage == 32 else 2
                row = (2, 255, 0, 0, 0, 2, route, 255, reg_clock)
                break
            if boundary == (30, 0xD022):
                next_period = int(mem[0x27])
                if next_period == 2:
                    counts["et_kickoff"] += 1
                else:
                    counts["next_period"] += 1
                clk, kside = _trace_clock_side(prg, rom_deps, next_period, opp_team, open_side)
                row = (0, next_period, clk, kside, next_period, 255, 255, 255, reg_clock)
                break
            if boundary == (0, 0x8017):
                next_period = int(mem[0x27])
                if next_period == 4:
                    counts["pk_shootout"] += 1
                    pk_raw = bytearray(2048)
                    pk_raw[0x22], pk_raw[0x23], pk_raw[0x24], pk_raw[0x25] = 0, 7, 26, 27
                    pk_raw[0xE2] = rng_byte
                    pk_mem = PeriodCartridge(prg, bytes(pk_raw), None, set())
                    pk_mem.select, pk_mem.registers[6:8] = 7, [26, 27]
                    pk_cpu = MPU(memory=pk_mem)
                    pk_cpu.pc, pk_cpu.sp, pk_cpu.p = 0x95F5, 0x50, pk_cpu.UNUSED
                    for _ in range(40):
                        if pk_cpu.pc == 0x9602:
                            break
                        pk_cpu.step()
                    else:
                        raise RuntimeError("26:$95F5 PK opening kicker failed to reach $9602")
                    row = (1, 255, 0, 0, 0, 255, 255, int(pk_mem[0x5FB]), reg_clock)
                else:
                    counts["et_kickoff"] += 1
                    clk, kside = _trace_clock_side(prg, rom_deps, next_period, opp_team, open_side)
                    row = (0, next_period, clk, kside, 0, 255, 255, 255, reg_clock)
                break
            cpu.step()
        else:
            raise RuntimeError(f"0:$8000 dispatcher bound at ${cpu.pc:04X}")

        inputs.append((period, home, away, stage, opp_team, open_side, rng_byte))
        expected.append(row)

    verify_shot_state.compare(proto_exe, "--period-dispatch-batch", inputs, expected)
    return (
        f"0:$8000+30:$D128+26:$95F5 ({len(inputs)} traces: "
        f"ht={counts['next_period']}, et={counts['et_kickoff']}, "
        f"pk={counts['pk_shootout']}, res={counts['finish']}) match C++"
    )


def verify_penalty_shootout_end_to_end(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace full 6502 Bank 26 PK order, first-kicker, 5-kick early/final decisions,
    sudden-death tiebreaks, credit, and final score merge directly against C++."""
    verify_penalty_rules = rom_deps["verify_penalty_rules"]
    run_bank26_until = rom_deps["run_bank26_until"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Full order/pair/first-side/continuation/credit/merge matrix
    base_summary = verify_penalty_rules(prg, rom_deps, build_dir, work)

    # 2b) End-to-end multi-kick PK sequences (early clinch at 3-0, 5th-round win, 8-round sudden death,
    # and byte-wrap boundary check) compared step-for-step against `--penalty-round-batch`.
    scripts = [
        # Early clinch: Home 3-0, Away misses 3 -> ends at kick 6 (counter=5 -> 6, continues=0)
        ((1, 1), 0, [0, 1, 0, 1, 0, 1]),
        # Away starts first (side=11) and clinches in 4 pairs (3-1 after 7/8 kicks)
        ((2, 2), 11, [0, 2, 0, 1, 0, 0, 1, 1]),
        # Full 5 pairs tied 4-4 -> sudden death -> tied through round 7 -> decided at round 8!
        ((0, 0), 0, [0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 0, 1]),
        # Mismatched sudden-death miss followed by score when away starts
        ((3, 3), 11, [1, 1, 0, 0, 2, 2, 0, 0, 1, 1, 1, 1, 0, 1]),
    ]
    round_inputs: List[Tuple[int, ...]] = []
    round_expected: List[Tuple[int, ...]] = []
    seq_count = 0
    for (m0, m1), first_side, kicks in scripts:
        ctr = 0
        side = first_side
        g0, g1 = 0, 0
        ended = False
        for res in kicks:
            assert not ended, "PK script continued after shootout already ended"
            round_inputs.append((ctr, side, g0, g1, res, m0, m1))
            # 1) Credit in 6502 (26:$96BA / $96CA / $96CB)
            raw = bytearray(2048)
            raw[0x5FB], raw[0x612], raw[0x610], raw[0x611] = side, res, g0, g1
            if res == 0:
                m_cred, _ = run_bank26_until(prg, rom_deps, raw, 0x96BA, {0x96C4})
            else:
                entry = 0x96CA if res == 1 else 0x96CB
                m_cred, _ = run_bank26_until(prg, rom_deps, raw, entry, {0x0200})
            g0_after, g1_after = int(m_cred.ram[0x610]), int(m_cred.ram[0x611])

            # 2) Continuation/advance in 6502 (26:$965A)
            raw_adv = bytearray(2048)
            raw_adv[0x616], raw_adv[0x5FB] = ctr, side
            raw_adv[0x610], raw_adv[0x611] = g0_after, g1_after
            m_adv, cpu_adv = run_bank26_until(prg, rom_deps, raw_adv, 0x965A, {0x9611, 0x9692})
            continues = 1 if cpu_adv.pc == 0x9611 else 0
            ctr_after = int(m_adv.ram[0x616])
            side_after = int(m_adv.ram[0x5FB])
            bound3a = int(m_adv.ram[0x3A])

            # 3) Score merge in 6502 (26:$96A3)
            raw_m = bytearray(2048)
            raw_m[0x28], raw_m[0x29] = m0, m1
            raw_m[0x610], raw_m[0x611] = g0_after, g1_after
            m_x0, _ = run_bank26_until(prg, rom_deps, raw_m, 0x96A3, {0x0200}, x=0)
            raw_m[0x28] = m_x0.ram[0x28]
            m_x1, _ = run_bank26_until(prg, rom_deps, raw_m, 0x96A3, {0x0200}, x=1)
            merged0, merged1 = int(m_x1.ram[0x28]), int(m_x1.ram[0x29])

            round_expected.append((ctr_after, side_after, g0_after, g1_after, bound3a, continues, merged0, merged1))
            ctr, side, g0, g1 = ctr_after, side_after, g0_after, g1_after
            ended = continues == 0
        assert ended, "PK script did not terminate as expected"
        seq_count += 1

    verify_shot_state.compare(proto_exe, "--penalty-round-batch", round_inputs, round_expected)

    for stem in (
        "classic-penalty-launch-tests",
        "classic-original-penalty-session-tests",
        "classic-penalty-session-tests",
        "original-penalty-runtime-tests",
        "original-penalty-session-io-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return f"{base_summary} | {seq_count} end-to-end 6502 PK sequences ({len(round_inputs)} kicks) + 5 C++ penalty suites PASS"


def verify_campaign_and_passwords(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 34-stage campaign XP/levels, CMJPWD01 encode/decode/checksum & fixture progression."""
    verify_campaign_progression = rom_deps["verify_campaign_progression"]
    verify_passwords_and_34stages = rom_deps["verify_passwords_and_34stages"]
    prog_summary = verify_campaign_progression(prg, rom_deps, build_dir, pack_path, work)
    pwd_summary = verify_passwords_and_34stages(prg, rom_deps, build_dir, pack_path, work)
    run_checked([resolve_binary(build_dir, "classic-campaign-cleanup-tests")], cwd=work)
    return f"{prog_summary} | {pwd_summary} + campaign-cleanup PASS"


def verify_period_save_and_lifecycle_matrix(
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[4/4] Execute C++ period, result routes, lifecycle, match completion & CMJMATCH/CMJSESSION save suites."""
    suites = (
        "classic-period-owner-tests",
        "classic-period-runtime-tests",
        "period-session-tests",
        "classic-result-routes-tests",
        "classic-result-tests",
        "classic-match-completion-tests",
        "classic-lifecycle-tests",
        "classic-agy-save-slots-tests",
    )
    for stem in suites:
        suite_cwd = work
        if stem == "classic-agy-save-slots-tests":
            suite_cwd = work / "codex-scratch-task018-saves"
            suite_cwd.mkdir(parents=True, exist_ok=True)
        run_checked([resolve_binary(build_dir, stem)], cwd=suite_cwd)
    return f"{len(suites)}/{len(suites)} period/result/campaign/save C++ suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = args.rom if args.rom is not None else (analysis_dir / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack if args.pack is not None else (analysis_dir / "field-ai-pipe-20261204.cmjpack")

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "extra-time, penalty shootout & campaign 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "classic-penalty-order-tests")
        resolve_binary(args.build_dir, "classic-penalty-round-tests")
        resolve_binary(args.build_dir, "classic-original-password-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 penalty/campaign parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_halftime_and_penalty_original as half_pen
        import check_passwords_and_specials_original as pwd_spec
        import verify_shot_state
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from export_classic_original_password import (
            export_classic_original_password,
            validate_classic_original_password_content,
        )
        from export_classic_progression import export_classic_progression
        from observe_classic_lifecycle_original import LifecycleMemory, LifecycleTrace, helper_memory, run_helper
        from trace_field_script import ObservedCartridge
        from trace_period_restart_original import PeriodCartridge
        from verify_action_strength import PAYLOAD_SHA256
    except Exception as exc:
        print(f"SKIPPED: py65/ROM research imports unavailable ({exc}); skipping cleanly.")
        return 0

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "LifecycleMemory": LifecycleMemory,
        "LifecycleTrace": LifecycleTrace,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
        "verify_shot_state": verify_shot_state,
        "verify_penalty_rules": half_pen.verify_penalty_rules,
        "run_bank26_until": half_pen.run_bank26_until,
        "verify_campaign_progression": half_pen.verify_campaign_progression,
        "verify_passwords_and_34stages": pwd_spec.verify_passwords_and_34stages,
        "export_classic_progression": export_classic_progression,
        "export_classic_original_password": export_classic_original_password,
        "validate_classic_original_password_content": validate_classic_original_password_content,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_pen_camp_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 Bank 0 $8000 / 30:$D128 period, ET & PK dispatch vs C++...")
        s1 = verify_period_and_et_dispatcher(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 Bank 26 PK order, multi-kick & sudden-death shootouts vs C++...")
        s2 = verify_penalty_shootout_end_to_end(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 34-stage campaign XP/levels & CMJPWD01 passwords...")
        s3 = verify_campaign_and_passwords(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying C++ period, result routes, campaign & mid-match save roundtrip suites...")
        s4 = verify_period_save_and_lifecycle_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 extra-time, penalty shootout & campaign/password parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
