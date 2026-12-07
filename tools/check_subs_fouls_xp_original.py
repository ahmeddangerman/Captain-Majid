#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for substitutions/fatigue,
field fouls / PK / corner / throw-in takers, and Stage 1->34 XP & passwords.

Compares the compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis (or F:/Captain-Majid-analysis)
via py65 CPU execution:
  1. Substitutions, Fatigue/Guts & Affordability:
     - 6502 26:$8FF3/$8FFB action stamina drain & Misugi (0x20) 1.5x surcharge vs
       captain-prototype --energy-batch (9,728 cases)
     - 6502 26:$D76B defensive move affordability vs defense-affordability-tests (10,400 cases)
     - 6502 30:$D022 halftime & pre-ET recovery (64 cases / 704 player slots) +
       C++ classic-agy-tactics-tests (1A:9A5A bench substitution & swaps) & energy-tests
  2. Field Fouls, Penalty Shootouts & Boundary Taker/Candidate Parity:
     - 6502 26:$95F5/$9611/$9623/$96CC/$965A/$96BA/$96A3 penalty order & round rules
     - 6502 boundary throw-in / foul-plain / foul-regional / foul-wall / corner-home-pass
       CPU chains (2,032 checkpoints across 113 chains vs boundary-restart-original-driver)
     - C++ goal-foul-session-tests, foul-wall-session-tests & boundary-restart-session-tests
  3. Stage 1->34 Progression, XP/Level-Up & CMJPWD01 Passwords:
     - 6502 1:$BA90/$B032/$A012/$A015/$A018 XP tables, levels, awards & stage 6/12/16 remaps
     - 6502 1:$B045/$A402 CMJPWD01 codec (34/34 stages, 136 roundtrips) + Bank 28/30 specials

Skips cleanly with exit code 0 if private ROM/pack or py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import random
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Optional, Sequence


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


def verify_energy_guts_and_subs(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_halftime_stamina = rom_deps["verify_halftime_stamina"]

    proto_exe = resolve_binary(build_dir, "captain-prototype")
    afford_exe = resolve_binary(build_dir, "defense-affordability-tests")
    tactics_exe = resolve_binary(build_dir, "classic-agy-tactics-tests")
    energy_exe = resolve_binary(build_dir, "energy-tests")

    cpu = verify_shot_state.cpu_for(prg)
    verify_shot_state.verify_energy(cpu, proto_exe, random.Random(20261206))

    proc_aff = run_checked(
        [sys.executable, ROOT / "tools" / "check_defense_affordability_original.py", rom_path, "--binary", afford_exe],
        cwd=ROOT,
    )
    aff_line = proc_aff.stdout.strip().splitlines()[-1]

    ht_line = verify_halftime_stamina(prg, rom_deps, build_dir, pack_path, work)
    run_checked([tactics_exe], cwd=work)
    run_checked([energy_exe], cwd=work)

    return f"26:$8FF3/$8FFB (9728 cases); {aff_line}; {ht_line}; classic-agy-tactics + energy PASS"


def verify_fouls_pk_and_boundary_takers(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    analysis_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    verify_penalty_rules = rom_deps["verify_penalty_rules"]
    penalty_summary = verify_penalty_rules(prg, rom_deps, build_dir, work)

    goal_foul_exe = resolve_binary(build_dir, "goal-foul-session-tests")
    foul_wall_exe = resolve_binary(build_dir, "foul-wall-session-tests")
    boundary_exe = resolve_binary(build_dir, "boundary-restart-session-tests")
    for exe in (goal_foul_exe, foul_wall_exe, boundary_exe):
        run_checked([exe], cwd=work)

    vel_path = analysis_dir / "shot-velocity-20261111.cmjball"
    dist_path = analysis_dir / "pass-distance-20261109.cmjpdist"
    ram_orig = analysis_dir / "equalizer5-pass-choice-entry-original.ram"
    driver = resolve_binary(build_dir, "boundary-restart-original-driver")
    boundary_summary = "C++ foul/PK/restart suites PASS (optional boundary CPU RAM absent)"

    if vel_path.is_file() and dist_path.is_file() and ram_orig.is_file():
        tmp_parent = pathlib.Path(tempfile.mkdtemp(prefix="_tmp_vc2_sf_", dir=analysis_dir))
        try:
            out_dir = tmp_parent / "out"
            proc = run_checked(
                [
                    sys.executable,
                    ROOT / "tools" / "check_boundary_restart_original.py",
                    "--rom", rom_path,
                    "--ram", ram_orig,
                    "--pack", pack_path,
                    "--velocity", vel_path,
                    "--distance", dist_path,
                    "--exe", driver,
                    "--out", out_dir,
                    "--sections", "throw-area", "foul-plain", "foul-regional", "foul-wall", "corner-home-pass",
                ],
                cwd=ROOT,
                timeout=900,
            )
            boundary_summary = proc.stdout.strip().splitlines()[-1]
        finally:
            shutil.rmtree(tmp_parent, ignore_errors=True)

    return f"{penalty_summary} | {boundary_summary}"


def verify_xp_progression_and_passwords(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    verify_campaign_progression = rom_deps["verify_campaign_progression"]
    verify_special_moves = rom_deps["verify_special_moves"]
    verify_passwords_and_34stages = rom_deps["verify_passwords_and_34stages"]

    prog_summary = verify_campaign_progression(prg, rom_deps, build_dir, pack_path, work)
    spec_summary = verify_special_moves(prg, rom_deps, build_dir, pack_path, work)
    pwd_summary = verify_passwords_and_34stages(prg, rom_deps, build_dir, pack_path, work)
    return f"{prog_summary} | {spec_summary} | {pwd_summary}"


def main(argv: Optional[Sequence[str]] = None) -> int:
    analysis_dir = resolve_analysis_dir(ROOT)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=analysis_dir / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=analysis_dir / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()
    if rom_path.parent.name == "Captain-Majid-analysis" and not rom_path.parent.is_relative_to(ROOT.resolve()):
        analysis_dir = rom_path.parent

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "differential verification skipped cleanly."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_halftime_and_penalty_original as chp
        import check_passwords_and_specials_original as cps
        import verify_shot_state
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from export_classic_original_password import (
            export_classic_original_password,
            validate_classic_original_password_content,
        )
        from export_classic_progression import export_classic_progression
        from export_shot_content import read_special_move_content, word
        from observe_classic_lifecycle_original import LifecycleMemory, LifecycleTrace, helper_memory, run_helper
        from reference_cartridge import ReferenceCartridge
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "read_special_move_content": read_special_move_content,
        "word": word,
        "export_classic_progression": export_classic_progression,
        "export_classic_original_password": export_classic_original_password,
        "validate_classic_original_password_content": validate_classic_original_password_content,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "LifecycleMemory": LifecycleMemory,
        "LifecycleTrace": LifecycleTrace,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
        "verify_shot_state": verify_shot_state,
        "verify_halftime_stamina": chp.verify_halftime_stamina,
        "verify_penalty_rules": chp.verify_penalty_rules,
        "verify_campaign_progression": chp.verify_campaign_progression,
        "verify_special_moves": cps.verify_special_moves,
        "verify_passwords_and_34stages": cps.verify_passwords_and_34stages,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_subs_fouls_xp_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/3] Verifying 6502 stamina drain, Misugi surcharge, affordability & halftime/bench subs...")
        print(f"  PASS: {verify_energy_guts_and_subs(rom_path, prg, rom_deps, build_dir, pack_path, work)}")

        print("[2/3] Verifying 6502 PK rules & boundary foul/throw-in/corner CPU chains...")
        print(f"  PASS: {verify_fouls_pk_and_boundary_takers(rom_path, prg, rom_deps, build_dir, pack_path, analysis_dir, work)}")

        print("[3/3] Verifying 6502 34-stage XP/level-up parity, remaps, specials & CMJPWD01...")
        print(f"  PASS: {verify_xp_progression_and_passwords(prg, rom_deps, build_dir, pack_path, work)}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 subs/fatigue, fouls/PK/takers & 34-stage XP/passwords verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
