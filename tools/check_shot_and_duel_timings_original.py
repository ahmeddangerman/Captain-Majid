#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for shot-sequence continuations,
contact-prelude elapsed clock & keeper recovery (`26:$9095`, `30:$D193/$D235`),
shot/keeper outcome handoffs (`26:$856B..$86AE`, `26:$844B`), direct-keeper 34-stage
reaction & approach grid (`26:$873A`, `30:$DCFD`).

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import random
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
    stdin_text: Optional[str] = None,
    timeout: int = 180,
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


def verify_contact_prelude_and_recovery_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 Bank 26 $9095 + Bank 30 $D193/$D235 contact-prelude elapsed
    clock & shared keeper stun/penalty recovery directly against `--contact-prelude-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref_mem = ObservedCartridge(prg, bytes(2048), None, set())
    ref_mem.registers[6:8] = [26, 27]
    field_elapsed = [ref_mem[0x90E6 + i] for i in range(14)]
    keeper_elapsed = [ref_mem[0x90F4 + i] for i in range(14)]
    defender_status = [ref_mem[0x9102 + i] for i in range(7)]
    empty_elapsed = [ref_mem[0x9109 + i] for i in range(6)]
    tbl_args = (*field_elapsed, *keeper_elapsed, *defender_status, *empty_elapsed)

    rng = random.Random(0x9095)
    cases: List[Tuple[int, ...]] = []
    # Targeted boundary sweep covering normal actions (0..6), overflow actions (7..9),
    # keeper defenders (0, 11), warning cue (<30), and stoppage time (remaining == 0 or -> 0).
    for did in (0, 11, 15):
        for def_act in (0, 1, 2, 5, 7, 8):
            for aff in (0, 1):
                if def_act >= 7 and not aff:
                    continue
                if def_act >= 7 and did in (0, 11) and aff and def_act > 7:
                    # Wait: keeper overflow reads defender_status[offset] cleanly up to act 9 (offset=5 < 7)
                    pass
                for rem, extra, flg, rfirst in (
                    (31, 0, 0, 0x80),
                    (30, 0, 0, 0x00),
                    (2, 0, 0x80, 0x80),
                    (0, 5, 0x80, 0x00),
                    (0, 1, 0x80, 0x80),
                ):
                    cases.append((
                        0, 7, did, def_act, aff, rem, extra, flg, 0x40, 1, rfirst,
                        0, 0,
                        3, 2, 50,
                        0, 1, 50,
                        0x80, 2, 0,
                    ))

    # Deterministic randomized sweep across all fields & keeper recovery edges
    for _ in range(160):
        side = rng.choice((0, 11))
        owner = rng.choice((0, 1, 7, 11, 14, 21))
        did = rng.choice((0, 1, 5, 11, 15, 20))
        if did == owner and owner not in (0, 11):
            did = 15 if owner < 11 else 5
        def_act = rng.randrange(10)
        aff = 1 if def_act >= 7 else rng.randrange(2)
        cases.append((
            side, owner, did, def_act, aff,
            rng.choice((0, 1, 2, 29, 30, 31, 180)),
            rng.choice((0, 1, 3, 12)),
            rng.choice((0, 0x80)),
            rng.choice((0, 0x40, 0xC0)),
            rng.choice((0, 1, 2)),
            rng.choice((0x00, 0x80)),
            rng.choice((0, 1, 5)),
            rng.choice((0, 2, 6)),
            rng.choice((0, 1, 2, 5)),
            rng.choice((0, 1, 2, 4)),
            rng.choice((0, 20, 50, 100)),
            rng.choice((0, 1, 2, 5)),
            rng.choice((0, 1, 2, 4)),
            rng.choice((0, 20, 50, 100)),
            rng.choice((0, 0x80)),
            rng.choice((0, 1, 2, 5)),
            rng.choice((0, 1, 3)),
        ))

    inputs: List[Tuple[int, ...]] = []
    expected: List[Tuple[int, ...]] = []
    for c in cases:
        (
            side, owner, did, def_act, aff, rem, extra, flg, sflg, bmode, rfirst,
            own_st, def_st, k0_st, k0_dur, k0_pen, k1_st, k1_dur, k1_pen,
            sh_flg, sh_tmr, elap_before,
        ) = c
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
        raw[0x5FB], raw[0x441], raw[0x442], raw[0x43D] = side, owner, did, def_act
        raw[0x5F7], raw[0x5F8], raw[0x5F9] = rem & 255, rem >> 8, extra
        raw[0x63E], raw[0x615], raw[0x62D] = flg, sflg, bmode
        raw[0xE2], raw[0x5FF] = rfirst, elap_before
        raw[0x449], raw[0x44A] = sh_flg, sh_tmr
        if owner not in (0, 11):
            raw[0x300 + 12 * owner + 10] = own_st
        if did not in (0, 11):
            raw[0x300 + 12 * did + 10] = def_st
        raw[0x30A], raw[0x306], raw[0x307] = k0_st, k0_dur, k0_pen
        raw[0x38E], raw[0x38A], raw[0x38B] = k1_st, k1_dur, k1_pen

        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x9095, 0xFD, cpu.UNUSED | (cpu.CARRY if aff else 0)
        mem[0x1FE], mem[0x1FF] = 255, 1

        for _ in range(1000):
            if cpu.pc in (0xD21F, 0xD234, 0xDA98, 0x0200):
                break
            if cpu.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
                cpu.pc = (cpu.stPopWord() + 1) & 65535
                continue
            cpu.step()
        else:
            raise RuntimeError(f"26:$9095 contact prelude exceeded step limit: ${cpu.pc:04X}")

        elap_step = (mem[0x5FF] - elap_before) & 0xFF
        out_own_st = mem[0x300 + 12 * owner + 10] if owner not in (0, 11) else 0
        out_def_st = mem[0x300 + 12 * did + 10] if did not in (0, 11) else 0
        out_rem = mem[0x5F7] | (mem[0x5F8] << 8)
        # Note on period_end ($DA98): $D220 branches to $DA98 before storing wrapped extra_time,
        # which matches contact_prelude.cpp leaving extra_time untouched on ClockContinuation::period_end!
        out_extra = mem[0x5F9]
        inputs.append((*c, *tbl_args))
        expected.append((
            elap_step, out_own_st, out_def_st,
            mem[0x30A], mem[0x306], mem[0x307],
            mem[0x38E], mem[0x38A], mem[0x38B],
            mem[0x449], mem[0x44A],
            out_rem, out_extra, mem[0x63E], mem[0x615], mem[0x62D], mem[0x5FF],
        ))

    verify_shot_state.compare(proto_exe, "--contact-prelude-batch", inputs, expected)
    return f"26:$9095+30:$D193/$D235 ({len(inputs)} contact prelude + recovery/clock traces) == C++"


def verify_outcomes_story_and_keeper_state_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[2/4] Trace 26:$856B story override, 26:$86C0 keeper timer/penalty, 26:$856B..$86AE
    shot/goal-foul outcomes, and 26:$844B defender result-3 handoffs directly vs C++."""
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    verify_defender_outcome = rom_deps["verify_defender_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Story override (26:$856B) & keeper timer/penalty (26:$86C0) & PRNG step (30:$C9C5)
    cpu_st = verify_shot_state.cpu_for(prg)
    rng_st = random.Random(0x53484F54)
    verify_shot_state.verify_story(cpu_st, proto_exe, rng_st)
    verify_shot_state.verify_keeper_state(cpu_st, proto_exe, rng_st)
    verify_shot_state.verify_random(cpu_st, proto_exe, rng_st)

    # 2b) Shot / goal / crossbar / rebound / punch / catch handoffs (26:$856B..$86AE)
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    rng = random.Random(0xC0A1)
    out_cases = []
    for code in range(4):
        for side in (0, 11):
            for subtype in (0, 2, 3, 131):
                for defense in (0, 1, 2):
                    for _ in range(3):
                        out_cases.append((
                            code, side, rng.choice((4, 5, 6)), rng.choice((0, 1, 3, 4)),
                            subtype, defense, rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256),
                            rng.randrange(22), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            *intervals,
                        ))
    out_expected = [verify_shot_outcome.original(prg, c) for c in out_cases]
    verify_shot_state.compare(proto_exe, "--outcome-batch", out_cases, out_expected)

    # 2c) Defender result-3 possession handoffs (26:$844B)
    def_cases = list(itertools.product((0, 11), (0, 7, 255), (0, 1, 10, 11, 12, 255), (0, 1, 2, 3)))
    def_inputs = [(3, side, owner, defender, action) for side, owner, defender, action in def_cases]
    def_expected = [verify_defender_outcome.original(prg, *case) for case in def_cases]
    verify_shot_state.compare(proto_exe, "--defender-outcome-batch", def_inputs, def_expected)

    return (
        f"26:$856B/$86C0 story+keeper_state; 26:$856B..$86AE outcome ({len(out_cases)} cases); "
        f"26:$844B defender_outcome ({len(def_cases)} cases) == C++"
    )


def verify_direct_keeper_and_approach_6502(
    prg: bytes,
    pack_path: pathlib.Path,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[3/4] Verify 26:$873A 34-stage direct-keeper challenge & 30:$DCFD shot-approach deceleration grid."""
    cksp = rom_deps["check_keeper_and_special_power_original"]
    s_dk = cksp.verify_direct_keeper_34stage_challenge(prg, rom_deps, build_dir)
    s_app = cksp.verify_shot_approach_6502_grid(prg, pack_path, rom_deps)
    return f"{s_dk} | {s_app}"


def verify_shot_duel_timings_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute C++ shot sequence, contact-prelude, clock & keeper reaction suites."""
    suites = (
        "contact-prelude-tests",
        "attack-clock-tests",
        "classic-agy-match-clock-view-tests",
        "keeper_state-tests",
        "keeper-session-tests",
        "keeper-save-session-tests",
        "keeper-outcome-session-tests",
        "classic-keeper-event-recovery-tests",
        "classic-keeper-event-runtime-tests",
        "classic-keeper-event-tail-tests",
        "classic-direct-keeper-content-tests",
        "classic-direct-keeper-outlet-tests",
        "classic-direct-keeper-result-tests",
        "classic-direct-keeper-runtime-tests",
        "classic-direct-keeper-session-tests",
        "shot-tests",
        "shot-sequence-tests",
        "complete-prepared-shot-tests",
        "prepared-field-shot-tests",
        "goal-foul-session-tests",
        "goal-session-tests",
        "foul-wall-session-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ shot/prelude/clock/keeper-reaction suites PASS"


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
            "shot sequence, contact-prelude & keeper reaction 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "contact-prelude-tests")
        resolve_binary(args.build_dir, "shot-sequence-tests")
        resolve_binary(args.build_dir, "keeper-outcome-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 shot/duel timings parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_keeper_and_special_power_original as cksp
        import verify_defender_outcome
        import verify_shot_outcome
        import verify_shot_state
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from reference_cartridge import ReferenceCartridge
        from trace_field_script import ObservedCartridge
        from trace_shot_approach import trace_approach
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
        "ReferenceCartridge": ReferenceCartridge,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "trace_approach": trace_approach,
        "check_keeper_and_special_power_original": cksp,
        "verify_shot_state": verify_shot_state,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_defender_outcome": verify_defender_outcome,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_shot_timings_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 contact-prelude elapsed clock & keeper recovery (26:$9095 + 30:$D193/$D235) vs C++...")
        s1 = verify_contact_prelude_and_recovery_6502(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 story override, keeper timer/penalty & shot/defender outcome handoffs vs C++...")
        s2 = verify_outcomes_story_and_keeper_state_6502(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 direct-keeper 34-stage challenges (26:$873A) & approach grid (30:$DCFD)...")
        s3 = verify_direct_keeper_and_approach_6502(prg, pack_path, rom_deps, args.build_dir)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 22 C++ shot sequence, contact-prelude, clock & keeper reaction suites...")
        s4 = verify_shot_duel_timings_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 shot sequences, contact-prelude timings & keeper reactions verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
