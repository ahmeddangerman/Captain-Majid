#!/usr/bin/env python3
"""Single-command Offline QA & Packaging Gate for Captain Majid Classic builds.

Runs (using pure Python stdlib orchestration):
  1. Multi-seed zero-ROM Classic simulation soak (tools/soak_classic_matches.py)
  2. Campaign/progression C++, CLI lab, & Creator Studio/packager soak (tools/test_classic_campaign_soak.py)
  3. Optional full CTest suite (ctest --test-dir <build_dir> --output-on-failure)
  4. Portable Windows release staging (tools/package_windows_release.py) in a temp dir:
     - Cleanliness audit (zero ROMs, dumps, private packs, or scratch artifacts)
     - Mod-kit validation (tools/classic_mod_validator.py on staged examples/classic_mod_kit)
     - Standalone headless smoke runs of staged captain-classic-sdl.exe and captain-match-window.exe
  5. Optional 34-stage 6502 ROM differential matrix (tools/check_all34_stages_original.py)
     when ../Captain-Majid-analysis and py65 are locally present (cleanly skipped otherwise).
  6. Optional Halftime/XP/Penalty 6502 parity (tools/check_halftime_and_penalty_original.py)
     when ../Captain-Majid-analysis and py65 are locally present (cleanly skipped otherwise).
  7. Specialist Offline Content & Resolve Bridge Suite (Gate 56):
     - tools/audit_campaign_story_34_stages.py
     - tools/test_audit_campaign_story_34_stages.py
     - tools/test_classic_chiptune_sequencer.py
     - tools/test_classic_cinematic_choreography.py
     - tools/test_resolve_hd2d_look_bridge.py
     - tools/test_audit_mod_kit_readiness.py
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence, Tuple


ALLOWED_STAGED_NATIVE = {
    "captain-match-window.exe",
    "captain-classic-sdl.exe",
    "captain-online-relay.exe",
    "captain-hd2d-toybox.exe",
    "SDL2.dll",
}
SPECIALIST_OFFLINE_SUITE_SCRIPTS = (
    "audit_campaign_story_34_stages.py",
    "test_audit_campaign_story_34_stages.py",
    "test_classic_chiptune_sequencer.py",
    "test_classic_cinematic_choreography.py",
    "test_resolve_hd2d_look_bridge.py",
    "test_audit_mod_kit_readiness.py",
)
FORBIDDEN_STAGED_EXTS = {
    ".nes",
    ".fds",
    ".unf",
    ".unif",
    ".rom",
    ".ips",
    ".bps",
    ".ups",
    ".xdelta",
    ".cmjpack",
    ".cmjpdist",
    ".cmjball",
    ".cmjsession",
    ".cmjmatch",
    ".cmjstate",
    ".ram",
    ".sav",
    ".srm",
    ".state",
    ".pdb",
    ".obj",
    ".o",
    ".a",
    ".lib",
    ".tmp",
    ".log",
}


def synthetic_pack() -> bytes:
    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b"".join(
        (
            b"CMJSHOT1",
            bytes(32),
            bytes(35),
            empty_vector,
            bytes(11),
            empty_vector,
            one_profile,
            bytes(31),
            one_profile,
            bytes(8),
            field_actions,
            field_actions,
            keeper_actions,
            bytes(10),
            one_profile,
            bytes(1),
            one_profile,
            bytes(2),
            bytes(4),
            bytes(2),
            bytes(4),
            bytes(8),
        )
    )


def verify_bmp(path: pathlib.Path) -> Tuple[int, int, int]:
    if not path.is_file():
        raise RuntimeError(f"Expected rendered BMP missing: {path}")
    data = path.read_bytes()
    if len(data) < 54 or not data.startswith(b"BM"):
        raise RuntimeError(f"Invalid BMP header in {path} (size={len(data)})")
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    if width <= 0 or height == 0 or bpp not in (24, 32) or len(data) <= 10_000:
        raise RuntimeError(f"Invalid BMP geometry/size in {path}: {width}x{height}@{bpp}bpp ({len(data)} bytes)")
    return width, abs(height), len(data)


def run_step(
    cmd: Sequence[object],
    *,
    cwd: pathlib.Path,
    env: Optional[Dict[str, str]] = None,
    timeout: int = 300,
) -> subprocess.CompletedProcess[str]:
    str_cmd = [str(c) for c in cmd]
    proc = subprocess.run(
        str_cmd,
        cwd=str(cwd),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        detail = (proc.stdout or "") + ("\n" + proc.stderr if proc.stderr else "")
        raise RuntimeError(f"Step failed (exit {proc.returncode}): {' '.join(str_cmd)}\n{detail.strip()}")
    return proc


def audit_staged_tree(staged_dir: pathlib.Path) -> int:
    count = 0
    for item in staged_dir.rglob("*"):
        if item.is_symlink():
            raise RuntimeError(f"Symlink disallowed in staged release: {item}")
        if not item.is_file():
            continue
        count += 1
        rel = item.relative_to(staged_dir).as_posix()
        suffixes = [s.lower() for s in item.suffixes]
        if any(s in FORBIDDEN_STAGED_EXTS or s.startswith(".cmj") for s in suffixes):
            raise RuntimeError(f"Forbidden ROM/pack/dump/scratch artifact in staged bundle: {rel}")
        if item.suffix.lower() in (".exe", ".dll") and rel not in ALLOWED_STAGED_NATIVE:
            raise RuntimeError(f"Unexpected native binary in staged bundle: {rel}")
        if "scratch" in rel.lower() or "captain-majid-analysis" in rel.lower():
            raise RuntimeError(f"Unexpected scratch/private path in staged bundle: {rel}")
    return count


def run_staged_package_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, List[str]]:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))

    with tempfile.TemporaryDirectory(prefix="captain_release_gate_") as tmp:
        tmp_dir = pathlib.Path(tmp)
        staged = tmp_dir / "portable"
        scratch = tmp_dir / "scratch"
        scratch.mkdir()

        pkg_proc = run_step(
            [
                sys.executable,
                "-m",
                "tools.package_windows_release",
                "--source-root",
                repo_root,
                "--build-dir",
                build_dir,
                "--output-dir",
                staged,
            ],
            cwd=repo_root,
            env=env_py,
            timeout=60,
        )
        file_count = audit_staged_tree(staged)

        # Validate staged examples/classic_mod_kit using tools/classic_mod_validator.py
        val_proc = subprocess.run(
            [sys.executable, str(repo_root / "tools" / "classic_mod_validator.py"), str(staged / "examples" / "classic_mod_kit")],
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )
        if val_proc.returncode != 0:
            raise RuntimeError(
                f"classic_mod_validator.py failed (exit {val_proc.returncode}) on staged examples/classic_mod_kit:\n"
                f"{val_proc.stdout.strip()}\n{val_proc.stderr.strip()}"
            )
        val_report = json.loads(val_proc.stdout)
        if not val_report.get("valid"):
            raise RuntimeError(f"classic_mod_validator.py reported valid=False: {val_report.get('errors')}")

        # Prepare synthetic zero-ROM pack + save in scratch (outside staged tree)
        pack = scratch / "smoke.cmjpack"
        pack.write_bytes(synthetic_pack())
        sess = scratch / "smoke.cmjsession"
        save = scratch / "smoke.cmjmatch"
        run_step(
            [build_dir / "match-runtime-tests.exe", "--write-synthetic-pass-target", sess],
            cwd=scratch,
            timeout=20,
        )
        run_step(
            [build_dir / "captain-match-lab.exe", pack, sess, "--demo", "3", "10", "--save", save],
            cwd=scratch,
            timeout=20,
        )

        # Smoke-run BOTH staged executables directly from the staged portable directory
        sdl_bmp = scratch / "staged_sdl.bmp"
        win_bmp = scratch / "staged_win32.bmp"
        sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
        run_step(
            [
                staged / "captain-classic-sdl.exe",
                pack,
                "--resume",
                save,
                "--mod-pack",
                "examples/classic_mod_kit",
                "--story-preview",
                "--lang",
                "ar",
                "--no-audio",
                "--render-check",
                sdl_bmp,
            ],
            cwd=staged,
            env=sdl_env,
            timeout=30,
        )
        sdl_w, sdl_h, sdl_bytes = verify_bmp(sdl_bmp)

        run_step(
            [
                staged / "captain-match-window.exe",
                pack,
                "--resume",
                save,
                "--mod-pack",
                "examples/classic_mod_kit",
                "--story-preview",
                "--language",
                "ar",
                "--no-audio",
                "--render-check",
                win_bmp,
            ],
            cwd=staged,
            timeout=30,
        )
        win_w, win_h, win_bytes = verify_bmp(win_bmp)

        smoke_lines = [
            f"  [stage] package_windows_release: {pkg_proc.stdout.strip()} (cleanliness audit: {file_count} files, 0 forbidden artifacts)",
            f"  [stage] classic_mod_validator (examples/classic_mod_kit): valid={val_report['valid']} files={len(val_report['files'])} sha256={val_report['sha256'][:16]}",
            f"  [stage] staged captain-classic-sdl.exe: EXIT=0, BMP {sdl_w}x{sdl_h} ({sdl_bytes} bytes)",
            f"  [stage] staged captain-match-window.exe: EXIT=0, BMP {win_w}x{win_h} ({win_bytes} bytes)",
        ]
        return f"{file_count} files, SDL {sdl_w}x{sdl_h} + Win32 {win_w}x{win_h} OK", smoke_lines


def run_all34_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    analysis_dir = repo_root.parent / "Captain-Majid-analysis"
    rom = analysis_dir / "Japanese-base-md5-77012436.nes"
    pack = analysis_dir / "field-ai-pipe-20261204.cmjpack"
    exe = build_dir / ("classic-all34-stages-tests.exe" if os.name == "nt" else "classic-all34-stages-tests")
    if not (analysis_dir.is_dir() and rom.is_file() and pack.is_file() and exe.is_file()):
        return "SKIPPED", "Private ../Captain-Majid-analysis ROM/pack or binary not present"

    # Check if py65 is importable in sys.executable
    py65_check = subprocess.run(
        [sys.executable, "-c", "import py65"],
        capture_output=True,
        text=True,
        timeout=10,
    )
    if py65_check.returncode != 0:
        return "SKIPPED", "py65 not installed in current Python environment"

    proc = run_step(
        [
            sys.executable,
            repo_root / "tools" / "check_all34_stages_original.py",
            "--rom",
            rom,
            "--pack",
            pack,
            "--exe",
            exe,
        ],
        cwd=repo_root,
        timeout=60,
    )
    summary = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    return "PASS", summary


def _run_optional_6502_script(
    repo_root: pathlib.Path,
    build_dir: pathlib.Path,
    script_name: str,
    timeout: int = 600,
) -> Tuple[str, str]:
    analysis_dir = repo_root.parent / "Captain-Majid-analysis"
    rom = analysis_dir / "Japanese-base-md5-77012436.nes"
    pack = analysis_dir / "field-ai-pipe-20261204.cmjpack"
    if not (analysis_dir.is_dir() and rom.is_file() and pack.is_file()):
        return "SKIPPED", "Private ../Captain-Majid-analysis ROM/pack not present"

    py65_check = subprocess.run(
        [sys.executable, "-c", "import py65"],
        capture_output=True,
        text=True,
        timeout=10,
    )
    if py65_check.returncode != 0:
        return "SKIPPED", "py65 not installed in current Python environment"

    proc = run_step(
        [
            sys.executable,
            repo_root / "tools" / script_name,
            "--build-dir",
            build_dir,
            "--rom",
            rom,
            "--pack",
            pack,
        ],
        cwd=repo_root,
        timeout=timeout,
    )
    summary = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    if summary.startswith("SKIPPED:"):
        return "SKIPPED", summary
    return "PASS", summary


def run_halftime_penalty_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_halftime_and_penalty_original.py")


def run_passwords_specials_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_passwords_and_specials_original.py")


def run_ball_physics_pass_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ball_physics_and_pass_original.py")


def run_duels_keeper_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_duels_and_keeper_original.py")


def run_shot_and_goal_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_shot_and_goal_original.py")


def _run_unittest_gate(
    repo_root: pathlib.Path,
    build_dir: pathlib.Path,
    script_name: str,
    *,
    timeout: int = 180,
    extra_args: Sequence[object] = (),
) -> str:
    proc = run_step(
        [
            sys.executable,
            repo_root / "tools" / script_name,
            "--build-dir",
            build_dir,
            *extra_args,
        ],
        cwd=repo_root,
        timeout=timeout,
    )
    combined_lines = [ln.strip() for ln in f"{proc.stdout}\n{proc.stderr}".splitlines() if ln.strip()]
    ran_line = next((ln for ln in reversed(combined_lines) if ln.startswith("Ran ")), "")
    status_line = next((ln for ln in reversed(combined_lines) if ln == "OK" or ln.startswith("OK ")), "OK")
    return f"{ran_line} ({status_line})" if ran_line else status_line


def run_boundary_corners_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_boundary_and_corners_original.py")


def run_aerial_cancellations_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_aerial_and_cancellations_original.py")


def run_subs_fouls_xp_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_subs_fouls_xp_original.py", timeout=960)


def run_keeper_special_power_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_and_special_power_original.py")


def run_ai_and_outlet_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ai_and_outlet_original.py")


def run_tactics_formations_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_tactics_and_formations_original.py")


def run_collisions_stuns_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_collisions_and_stuns_original.py")


def run_stamina_fatigue_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_stamina_and_fatigue_original.py")


def run_penalty_campaign_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_penalty_and_campaign_original.py")


def run_special_combos_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_special_combos_original.py")


def run_movement_intercept_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_movement_and_intercept_original.py")


def run_shot_duel_timings_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_shot_and_duel_timings_original.py")


def run_restarts_formations_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_restarts_and_formations_original.py")


def run_cards_clock_conditions_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_cards_clock_and_conditions_original.py")


def run_keeper_clearance_flow_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_clearance_and_flow_original.py")


def run_ai_strategy_half_end_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ai_strategy_and_half_end_original.py")


def run_keeper_rebound_cross_stage_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_rebound_and_cross_stage_original.py")


def run_postmatch_special_encounters_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_postmatch_and_special_encounters_original.py")


def run_post_bar_boundary_edges_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_post_bar_and_boundary_edges_original.py")


def run_tactics_subs_condition_edges_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_tactics_subs_and_condition_edges_original.py")


def run_aerial_volleys_keeper_charge_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_aerial_volleys_and_keeper_charge_original.py")


def run_wall_block_added_time_xp_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_wall_block_and_added_time_original.py")


def run_keeper_catch_crit_fatigue_decay_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_catch_crit_and_fatigue_decay_original.py")


def run_shot_block_rebound_ai_counter_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_shot_block_rebound_and_ai_counter_original.py")


def run_one_two_interceptions_halftime_flow_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_one_two_interceptions_and_halftime_flow_original.py")


def run_campaign_password_edges_late_whistle_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_campaign_password_edges_and_late_whistle_original.py")


def run_cpu_ai_movement_match_stats_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_cpu_ai_movement_and_match_stats_original.py")


def run_keeper_divergence_combo_shots_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_divergence_and_combo_shots_original.py")


def run_aerial_wall_captain_morale_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_aerial_shots_wall_blocks_and_captain_morale_original.py")


def run_extra_time_subs_fatigue_restart_clock_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_extra_time_substitution_fatigue_and_restart_clock_original.py")


def run_pk_shootout_order_dive_sudden_death_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_pk_shootout_order_dive_and_sudden_death_original.py")


def run_throwin_corner_goalkick_replay_parity_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_throwin_corner_goalkick_and_replay_parity_original.py")


def run_campaign_full_loop_parity_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_campaign_full_loop_parity_original.py")


def run_special_matchups_and_keeper_edges_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_special_matchups_and_keeper_edges_original.py")


def run_special_shot_chains_and_deflections_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_special_shot_chains_and_deflections_original.py")


def run_ai_defender_and_duel_branching_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ai_defender_and_duel_branching_original.py")


def run_late_campaign_boss_ai_and_subs_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_late_campaign_boss_ai_and_subs_original.py")


def run_password_roundtrip_and_roster_xp_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_password_roundtrip_and_roster_xp_original.py")


def run_replay_checkpoint_determinism_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_replay_checkpoint_determinism_original.py")


def run_et_pk_fatigue_and_overtime_clock_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_et_pk_fatigue_and_overtime_clock_original.py")


def run_set_piece_restarts_and_possession_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_set_piece_restarts_and_possession_original.py")


def run_special_combos_and_keeper_catch_punch_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_special_combos_and_keeper_catch_punch_original.py")


def run_campaign_fixture_roster_and_cleanup_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_campaign_fixture_roster_and_cleanup_original.py")


def run_original_pk_order_cursor_and_runtime_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_original_pk_order_cursor_and_runtime_original.py")


def run_field_prep_postcompare_and_travel_profile_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_field_prep_postcompare_and_travel_profile_original.py")


def run_classic_opening_cost_catalog_and_wait_rng_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_classic_opening_cost_catalog_and_wait_rng_original.py")


def run_direct_keeper_prep_shot_lab_and_reentry_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_direct_keeper_prep_shot_lab_and_reentry_original.py")


def run_field_encounter_driver_pass_defense_and_field_lab_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_field_encounter_driver_pass_defense_and_field_lab_original.py")


def run_general_pass_one_two_and_runtime_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_general_pass_one_two_and_runtime_original.py")


def run_area_shot_pipeline_and_keeper_reentry_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_shot_pipeline_and_keeper_reentry_original.py")


def run_lifecycle_completion_defense_slot_and_projection_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_lifecycle_completion_defense_slot_and_projection_original.py")


def run_generic_ai_field_area_and_pass_defense_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_generic_ai_field_area_and_pass_defense_original.py")


def run_area_defense_menu_special_and_dribble_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_defense_menu_special_and_dribble_original.py")


def run_keeper_outcome_clearance_race_and_initial_area_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_outcome_clearance_race_and_initial_area_original.py")


def run_kickoff_control_round_and_menu_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_kickoff_control_round_and_menu_original.py")


def run_area_defense_options_redraw_and_contact_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_defense_options_redraw_and_contact_original.py")


def run_scored_goal_keeper_saves_and_ball_flight_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_scored_goal_keeper_saves_and_ball_flight_original.py")


def run_area_ai_defender_sequence_and_dispatch_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_ai_defender_sequence_and_dispatch_original.py")


def run_ordinary_pass_cursor_target_and_field_handoff_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ordinary_pass_cursor_target_and_field_handoff_original.py")


def run_attack_clock_shot_approach_and_restart_options_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_attack_clock_shot_approach_and_restart_options_original.py")


def run_area_action4_keeper_result_and_restart_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_action4_keeper_result_and_restart_original.py")


def run_ordinary_return_shot_blocked_recovery_and_goal_area_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ordinary_return_shot_blocked_recovery_and_goal_area_original.py")


def run_ordinary_pass_flight_reception_and_keeper_event_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ordinary_pass_flight_reception_and_keeper_event_original.py")


def run_direct_keeper_result_and_area_prompt_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_direct_keeper_result_and_area_prompt_original.py")


def run_flight_cell_loose_recovery_and_prepared_keeper_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_flight_cell_loose_recovery_and_prepared_keeper_original.py")


def run_ordinary_free_pass_contest_rewarded_contact_and_world_round_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_ordinary_free_pass_contest_rewarded_contact_and_world_round_original.py")


def run_observed_nmi_clock_poll_world_and_pass_movement_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_observed_nmi_clock_poll_world_and_pass_movement_original.py")


def run_keeper_event_tail_recovery_and_control_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_keeper_event_tail_recovery_and_control_original.py")


def run_direct_keeper_menu_area_dribble_and_special_flight_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_direct_keeper_menu_area_dribble_and_special_flight_original.py")


def run_home_area_shot_prefix_clock_and_deflection_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_home_area_shot_prefix_clock_and_deflection_original.py")


def run_away_area_menu_home_keeper_control_and_ai_keeper_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_away_area_menu_home_keeper_control_and_ai_keeper_original.py")


def run_opponent_area_keeper_event_special_menu_and_shot_sequence_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_opponent_area_keeper_event_special_menu_and_shot_sequence_original.py")


def run_opponent_area_shot_prefix_clock_and_flight_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_opponent_area_shot_prefix_clock_and_flight_original.py")


def run_boundary_restart_session_and_flight_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_boundary_restart_session_and_flight_original.py")


def run_period_interval_reset_and_penalty_launch_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_period_interval_reset_and_penalty_launch_original.py")


def run_area_pass_flight_and_blocked_recovery_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_pass_flight_and_blocked_recovery_original.py")


def run_area_action6_race_and_action4_continuation_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_area_action6_race_and_action4_continuation_original.py")


def run_staged_shot_defense_selected_recovery_and_field_story_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_staged_shot_defense_selected_recovery_and_field_story_original.py")


def run_original_penalty_session_and_completion_runtime_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_original_penalty_session_and_completion_runtime_original.py")


def run_special_shot_story_and_ordinary_move_menu_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_special_shot_story_and_ordinary_move_menu_original.py")


def run_field_attack_choice_pass_flight_and_wait_scheduler_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_field_attack_choice_pass_flight_and_wait_scheduler_original.py")


def run_goal_foul_wall_and_scored_goal_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_goal_foul_wall_and_scored_goal_original.py")


def run_approach_keeper_save_and_prepared_field_shot_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_approach_keeper_save_and_prepared_field_shot_original.py")


def run_original_campaign_roster_and_fixture_progression_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_original_campaign_roster_and_fixture_progression_original.py")


def run_pc_foundation_gate(
    repo_root: pathlib.Path,
    build_dir: pathlib.Path,
    test_stem: str,
    host_flag: str,
) -> str:
    exe_name = f"{test_stem}.exe" if os.name == "nt" else test_stem
    test_exe = build_dir / exe_name
    if not test_exe.is_file():
        raise RuntimeError(f"Missing PC foundation test binary: {test_exe}")
    test_proc = run_step([str(test_exe)], cwd=repo_root, timeout=60)
    sdl_exe = build_dir / ("captain-classic-sdl.exe" if os.name == "nt" else "captain-classic-sdl")
    win_exe = build_dir / ("captain-match-window.exe" if os.name == "nt" else "captain-match-window")
    if not sdl_exe.is_file() or not win_exe.is_file():
        raise RuntimeError(f"Missing desktop host binaries in {build_dir}")
    sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    sdl_proc = run_step([str(sdl_exe), host_flag], cwd=repo_root, env=sdl_env, timeout=30)
    win_proc = run_step([str(win_exe), host_flag], cwd=repo_root, timeout=30)
    if sdl_proc.stdout != win_proc.stdout:
        raise RuntimeError(f"{host_flag} stdout mismatch between SDL2 and Win32")
    payload = json.loads(sdl_proc.stdout.strip() or "{}")
    if not payload.get("all_checks_passed"):
        raise RuntimeError(f"{host_flag} returned all_checks_passed=false: {payload}")
    first_line = test_proc.stdout.strip().splitlines()[-1] if test_proc.stdout.strip() else f"{exe_name} OK"
    return f"{first_line} | {host_flag} digest={payload.get('digest')}"


def run_hd2d_lookdev_toybox_gate(
    repo_root: pathlib.Path,
    build_dir: pathlib.Path,
    *,
    editor_python: pathlib.Path | None = None,
) -> str:
    lut_exe = build_dir / ("hd2d-cube-lut-tests.exe" if os.name == "nt" else "hd2d-cube-lut-tests")
    gl_exe = build_dir / ("hd2d-gl-postprocess-tests.exe" if os.name == "nt" else "hd2d-gl-postprocess-tests")
    toy_test_exe = build_dir / ("hd2d-toybox-session-tests.exe" if os.name == "nt" else "hd2d-toybox-session-tests")
    toy_cli_exe = build_dir / ("captain-hd2d-toybox.exe" if os.name == "nt" else "captain-hd2d-toybox")
    for req_exe in (lut_exe, gl_exe, toy_test_exe, toy_cli_exe):
        if not req_exe.is_file():
            raise RuntimeError(f"Missing HD-2D Toybox binary: {req_exe}")
    run_step([str(lut_exe)], cwd=repo_root, timeout=30)
    run_step([str(gl_exe)], cwd=repo_root, timeout=30)
    run_step([str(toy_test_exe)], cwd=repo_root, timeout=30)
    sc_proc = run_step([str(toy_cli_exe), "--self-check"], cwd=repo_root, timeout=30)
    sc_doc = json.loads(sc_proc.stdout.strip() or "{}")
    if not sc_doc.get("all_checks_passed"):
        raise RuntimeError(f"captain-hd2d-toybox --self-check failed: {sc_doc}")
    py_exe = _resolve_editor_python(repo_root, editor_python) or pathlib.Path(sys.executable)
    env_py = dict(os.environ)
    env_py["QT_QPA_PLATFORM"] = "offscreen"
    env_py["CAPTAIN_BUILD_DIR"] = str(build_dir)
    run_step([str(py_exe), repo_root / "tools" / "test_hd2d_lookdev_toybox.py"], cwd=repo_root, env=env_py, timeout=240)
    return f"lut+gl33+toybox C++ tests PASS | self-check digest={sc_doc.get('digest')}"


def run_pc_single_player_e2e_soak_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))
    proc = run_step(
        [sys.executable, repo_root / "tools" / "test_pc_single_player_e2e_soak.py", "--build-dir", build_dir],
        cwd=repo_root,
        env=env_py,
        timeout=180,
    )
    last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    return last


def run_pc_full_match_campaign_soak_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))
    proc = run_step(
        [sys.executable, repo_root / "tools" / "test_pc_full_match_campaign_soak.py", "--build-dir", build_dir],
        cwd=repo_root,
        env=env_py,
        timeout=240,
    )
    last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    return last


def run_pc_audio_chiptune_and_fx_soak_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))
    proc = run_step(
        [sys.executable, repo_root / "tools" / "test_pc_audio_chiptune_and_fx_soak.py", "--build-dir", build_dir],
        cwd=repo_root,
        env=env_py,
        timeout=180,
    )
    last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    return last


def run_vanilla_34_stage_campaign_e2e_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))
    proc = run_step(
        [sys.executable, repo_root / "tools" / "test_vanilla_34_stage_campaign_e2e.py", "--build-dir", build_dir],
        cwd=repo_root,
        env=env_py,
        timeout=300,
    )
    last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
    return last


def run_sp_wishlist_self_checks_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    proc = run_step(
        [
            sys.executable,
            repo_root / "tools" / "check_single_player_wishlist_self_checks.py",
            "--build-dir",
            build_dir,
            "--require-wishlist-binaries",
            "--require-asia-cup",
            "--require-live-hosts",
            "--json",
        ],
        cwd=repo_root,
        timeout=180,
    )
    raw = proc.stdout.strip() or "{}"
    payload = json.loads(raw)
    if not payload.get("ok"):
        raise RuntimeError(f"check_single_player_wishlist_self_checks failed: {payload}")
    return f"pass={payload.get('passed')} skip={payload.get('skipped')} fail={payload.get('failed')}"


def run_classic_online_e2e_gate(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    proc = run_step(
        [
            sys.executable,
            repo_root / "tools" / "check_classic_online_e2e.py",
            "--build-dir",
            build_dir,
            "--repo-root",
            repo_root,
            "--require-live-hosts",
            "--json",
        ],
        cwd=repo_root,
        timeout=180,
    )
    raw = proc.stdout.strip() or "{}"
    payload = json.loads(raw)
    if not payload.get("ok"):
        raise RuntimeError(f"check_classic_online_e2e failed: {payload}")
    checks = payload.get("checks", [])
    return f"host_cli={payload.get('host_cli')} checks={len(checks)}/{len(checks)}"


def run_specialist_content_resolve_suite(repo_root: pathlib.Path, build_dir: pathlib.Path) -> str:
    env_py = dict(os.environ)
    existing_pp = env_py.get("PYTHONPATH", "")
    env_py["PYTHONPATH"] = os.pathsep.join([str(repo_root)] + ([existing_pp] if existing_pp else []))
    story_exe = build_dir / (
        "classic-campaign-story-catalog-tests.exe" if os.name == "nt" else "classic-campaign-story-catalog-tests"
    )
    summaries: List[str] = []
    for script_name in SPECIALIST_OFFLINE_SUITE_SCRIPTS:
        cmd: List[object] = [sys.executable, repo_root / "tools" / script_name]
        if script_name == "audit_campaign_story_34_stages.py" and story_exe.is_file():
            cmd.extend(["--exe", story_exe])
        proc = run_step(cmd, cwd=repo_root, env=env_py, timeout=180)
        combined_lines = [ln.strip() for ln in f"{proc.stdout}\n{proc.stderr}".splitlines() if ln.strip()]
        ran_line = next((ln for ln in reversed(combined_lines) if ln.startswith("Ran ")), "")
        pass_line = next((ln for ln in reversed(combined_lines) if ln.startswith("PASS:")), "")
        summaries.append(ran_line or pass_line or "OK")
    return f"{len(SPECIALIST_OFFLINE_SUITE_SCRIPTS)}/{len(SPECIALIST_OFFLINE_SUITE_SCRIPTS)} specialist offline checks OK ({'; '.join(summaries)})"


def _resolve_editor_python(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> Optional[pathlib.Path]:
    if explicit is not None:
        resolved = explicit.resolve()
        if not resolved.is_file():
            raise FileNotFoundError(f"Specified --editor-python not found: {resolved}")
        return resolved
    roots: List[pathlib.Path] = [repo_root]
    if (repo_root / ".git").is_file():
        try:
            proc = subprocess.run(
                ["git", "rev-parse", "--git-common-dir"],
                cwd=str(repo_root),
                capture_output=True,
                text=True,
                timeout=10,
            )
            if proc.returncode == 0 and proc.stdout.strip():
                common_dir = pathlib.Path(proc.stdout.strip())
                if not common_dir.is_absolute():
                    common_dir = (repo_root / common_dir).resolve()
                else:
                    common_dir = common_dir.resolve()
                if common_dir.parent not in roots:
                    roots.append(common_dir.parent)
        except Exception:
            pass
    for root in roots:
        for rel in (
            pathlib.Path("build") / "rebirth-editor-python" / "Scripts" / "python.exe",
            pathlib.Path("build") / "rebirth-editor-python" / "bin" / "python",
        ):
            candidate = root / rel
            if candidate.is_file():
                return candidate.resolve()
    return None


def run_period_pk_differential_if_available(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Tuple[str, str]:
    return _run_optional_6502_script(repo_root, build_dir, "check_period_and_pk_original.py")


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    parser.add_argument(
        "--quick",
        action="store_true",
        help="Fast gate: skips CTest and the 95s PySide6/packaging unittest suite while running all fast C++, soak, CLI, and staging checks",
    )
    parser.add_argument(
        "--skip-ctest",
        action="store_true",
        help="Skip running ctest --test-dir <build-dir> --output-on-failure",
    )
    parser.add_argument(
        "--editor-python",
        type=pathlib.Path,
        default=None,
        help="Optional Python interpreter with PySide6 for Creator Studio tests (auto-detected if omitted)",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    if not build_dir.is_dir():
        print(f"FAIL: Build directory not found: {build_dir}", file=sys.stderr)
        return 2

    started = time.monotonic()
    summary_rows: List[Tuple[str, str, float, str]] = []
    overall_ok = True

    def record(name: str, fn) -> None:
        nonlocal overall_ok
        t0 = time.monotonic()
        try:
            detail = fn()
            summary_rows.append((name, "PASS", time.monotonic() - t0, detail))
        except Exception as exc:
            overall_ok = False
            summary_rows.append((name, "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
            print(f"ERROR in {name}: {exc}", file=sys.stderr)

    print(f"=== Offline QA & Packaging Gate (build={build_dir}, quick={args.quick}) ===")

    # 1. Multi-seed soak
    def gate_soak() -> str:
        proc = run_step(
            [sys.executable, repo_root / "tools" / "soak_classic_matches.py", "--build-dir", build_dir],
            cwd=repo_root,
            timeout=240,
        )
        last = proc.stdout.strip().splitlines()[-1]
        print(last)
        return last

    record("1. Multi-seed & Mod-Kit Soak", gate_soak)

    # 2. Campaign/progression/CLI/Studio soak
    def gate_campaign() -> str:
        cmd: List[object] = [
            sys.executable,
            repo_root / "tools" / "test_classic_campaign_soak.py",
            "--build-dir",
            build_dir,
        ]
        editor_py = _resolve_editor_python(repo_root, args.editor_python)
        if editor_py is not None:
            cmd.extend(["--editor-python", editor_py])
        if args.quick:
            cmd.append("--skip-editor-suite")
        gate_env = dict(os.environ)
        gate_env.setdefault("QT_QPA_PLATFORM", "offscreen")
        proc = run_step(cmd, cwd=repo_root, env=gate_env, timeout=540)
        last = proc.stdout.strip().splitlines()[-1]
        print(last)
        return last

    record("2. Campaign, CLI Labs & Studio Soak", gate_campaign)

    # 3. CTest full suite
    if args.quick or args.skip_ctest:
        reason = "Skipped (--quick)" if args.quick else "Skipped (--skip-ctest)"
        summary_rows.append(("3. CTest Suite", "SKIPPED", 0.0, reason))
    else:
        def find_ctest() -> Optional[str]:
            found = shutil.which("ctest")
            if found:
                return found
            if os.name == "nt":
                for candidate in (
                    r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe",
                    r"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe",
                    r"C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe",
                    r"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe",
                    r"C:\Program Files\CMake\bin\ctest.exe",
                ):
                    if pathlib.Path(candidate).is_file():
                        return candidate
            return None

        def gate_ctest() -> str:
            ctest_exe = find_ctest()
            if not ctest_exe:
                raise RuntimeError("ctest executable not found on PATH or standard VS2022/CMake paths")
            ctest_env = dict(os.environ)
            ctest_bin = str(pathlib.Path(ctest_exe).parent)
            if ctest_bin not in ctest_env.get("PATH", ""):
                ctest_env["PATH"] = f"{ctest_bin}{os.pathsep}{ctest_env.get('PATH', '')}"
            proc = run_step(
                [ctest_exe, "--test-dir", build_dir, "--output-on-failure"],
                cwd=repo_root,
                env=ctest_env,
                timeout=480,
            )
            lines = [ln.strip() for ln in proc.stdout.splitlines() if "tests passed" in ln]
            return lines[-1] if lines else "CTest passed"

        record("3. CTest Suite", gate_ctest)

    # 4. Temporary Windows portable release staging + standalone smoke run
    staged_logs: List[str] = []

    def gate_staging() -> str:
        detail, lines = run_staged_package_gate(repo_root, build_dir)
        staged_logs.extend(lines)
        for ln in lines:
            print(ln)
        return detail

    record("4. Portable Release Staging & Smoke", gate_staging)

    # 5. Optional 34-stage 6502 differential matrix
    t0 = time.monotonic()
    try:
        status, detail = run_all34_differential_if_available(repo_root, build_dir)
        summary_rows.append(("5. All-34-Stage 6502 Matrix", status, time.monotonic() - t0, detail))
        print(f"  [diff] All-34-stage 6502 matrix: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("5. All-34-Stage 6502 Matrix", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 5. All-34-Stage 6502 Matrix: {exc}", file=sys.stderr)

    # 6. Optional Halftime / XP / Penalty 6502 parity
    t0 = time.monotonic()
    try:
        status, detail = run_halftime_penalty_differential_if_available(repo_root, build_dir)
        summary_rows.append(("6. Halftime/XP/Penalty 6502 Parity", status, time.monotonic() - t0, detail))
        print(f"  [diff] Halftime/XP/Penalty 6502 parity: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("6. Halftime/XP/Penalty 6502 Parity", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 6. Halftime/XP/Penalty 6502 Parity: {exc}", file=sys.stderr)

    # 7. Creator Studio -> Validator -> Classic Engine E2E roundtrip
    def gate_creator_e2e() -> str:
        proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "test_creator_to_engine_roundtrip.py",
                "--build-dir",
                build_dir,
            ],
            cwd=repo_root,
            timeout=120,
        )
        last = proc.stdout.strip().splitlines()[-1]
        print(last)
        return last

    record("7. Creator Studio -> Engine E2E", gate_creator_e2e)

    # 8. Optional Passwords & Specials 6502 parity
    t0 = time.monotonic()
    try:
        status, detail = run_passwords_specials_differential_if_available(repo_root, build_dir)
        summary_rows.append(("8. Passwords/Specials 6502 Parity", status, time.monotonic() - t0, detail))
        print(f"  [diff] Passwords/Specials 6502 parity: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("8. Passwords/Specials 6502 Parity", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 8. Passwords/Specials 6502 Parity: {exc}", file=sys.stderr)

    # 9. Trilingual AR(RTL) / EN / JA, Glyph & Arabic Review CSV Audit
    def gate_trilingual_audit() -> str:
        proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "audit_trilingual_coverage.py",
                "--build-dir",
                build_dir,
            ],
            cwd=repo_root,
            timeout=120,
        )
        lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
        tuples_line = next((ln for ln in lines if ln.startswith("C++ trilingual tuples verified")), "")
        errors_line = next((ln for ln in lines if ln.startswith("Hard errors:")), "")
        advisories_line = next((ln for ln in lines if ln.startswith("Actionable UI / Glyph / RTL Advisories:")), "")
        result_line = lines[-1] if lines else "OK"

        csv_proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "test_arabic_review_csvs.py",
            ],
            cwd=repo_root,
            timeout=60,
        )
        csv_lines = [ln.strip() for ln in (csv_proc.stderr + "\n" + csv_proc.stdout).splitlines() if ln.strip()]
        csv_summary = next((ln for ln in reversed(csv_lines) if ln.startswith("OK") or ln.startswith("Ran ")), "CSV OK")
        summary = f"{result_line} ({tuples_line}; {errors_line}; {advisories_line}); CSVs: {csv_summary}".strip()
        print(f"  [i18n] {summary}")
        return summary

    record("9. Trilingual AR/EN/JA Audit", gate_trilingual_audit)

    # 10. Cross-Platform POSIX/Win32 Guard, Repo Hygiene & Build Sync Audit
    def gate_cross_platform() -> str:
        proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "audit_cross_platform_safety.py",
                "--repo-root",
                repo_root,
            ],
            cwd=repo_root,
            timeout=60,
        )
        last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
        print(f"  [hygiene] {last}")
        return last

    record("10. Cross-Platform & Hygiene", gate_cross_platform)

    # 11. Optional Ball Physics / Passes / Keeper Speed 6502 Parity
    t0 = time.monotonic()
    try:
        status, detail = run_ball_physics_pass_differential_if_available(repo_root, build_dir)
        summary_rows.append(("11. Ball/Pass/Keeper 6502 Physics", status, time.monotonic() - t0, detail))
        print(f"  [diff] Ball/Pass/Keeper 6502 physics: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("11. Ball/Pass/Keeper 6502 Physics", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 11. Ball/Pass/Keeper 6502 Physics: {exc}", file=sys.stderr)

    # 12. Optional Duels & Direct-Keeper 6502 Parity
    t0 = time.monotonic()
    try:
        status, detail = run_duels_keeper_differential_if_available(repo_root, build_dir)
        summary_rows.append(("12. Duels/Direct-Keeper 6502 Parity", status, time.monotonic() - t0, detail))
        print(f"  [diff] Duels & Direct-Keeper 6502 parity: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("12. Duels/Direct-Keeper 6502 Parity", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 12. Duels/Direct-Keeper 6502 Parity: {exc}", file=sys.stderr)

    # 13. Host Visual, Shader, Language, Difficulty & Mod Matrix
    def gate_host_matrix() -> str:
        proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "soak_host_frames_and_saves.py",
                "--build-dir",
                build_dir,
            ],
            cwd=repo_root,
            timeout=360,
        )
        last = proc.stdout.strip().splitlines()[-1] if proc.stdout.strip() else "OK"
        print(f"  [host] {last}")
        return last

    record("13. Host Shader/Lang/Mod Matrix", gate_host_matrix)

    # 14. Optional Shots & Goals 6502 Parity
    t0 = time.monotonic()
    try:
        status, detail = run_shot_and_goal_differential_if_available(repo_root, build_dir)
        summary_rows.append(("14. Shots & Goals 6502 Parity", status, time.monotonic() - t0, detail))
        print(f"  [diff] Shots & Goals 6502 parity: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("14. Shots & Goals 6502 Parity", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 14. Shots & Goals 6502 Parity: {exc}", file=sys.stderr)

    # 15. Optional Boundary Restarts & Corners 6502 Parity
    t0 = time.monotonic()
    try:
        status, detail = run_boundary_corners_differential_if_available(repo_root, build_dir)
        summary_rows.append(("15. Boundary Restarts & Corners 6502", status, time.monotonic() - t0, detail))
        print(f"  [diff] Boundary Restarts & Corners 6502: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("15. Boundary Restarts & Corners 6502", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 15. Boundary Restarts & Corners 6502: {exc}", file=sys.stderr)

    # 16. CLI & Packager Parity (SDL + Win32)
    def gate_cli_packager_parity() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_cli_and_packager_parity.py", timeout=180)
        print(f"  [cli] {detail}")
        return detail

    record("16. CLI & Packager Parity", gate_cli_packager_parity)

    # 17. Campaign Intro, Duel Preview & Save Soak
    def gate_campaign_duel_soak() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_campaign_and_duel_host_soak.py", timeout=360)
        print(f"  [campaign] {detail}")
        return detail

    record("17. Campaign & Duel Host Soak", gate_campaign_duel_soak)

    # 18. Shader & Replay Determinism Soak (SDL + Win32)
    def gate_shader_replay_soak() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_shader_and_replay_determinism_soak.py", timeout=240)
        print(f"  [determinism] {detail}")
        return detail

    record("18. Shader & Replay Determinism Soak", gate_shader_replay_soak)

    # 19. Optional Period / Halftime / PK & 34-Stage 6502 Parity
    t0 = time.monotonic()
    try:
        status, detail = run_period_pk_differential_if_available(repo_root, build_dir)
        summary_rows.append(("19. Period/Halftime/PK & 34-Stage 6502", status, time.monotonic() - t0, detail))
        print(f"  [diff] Period/Halftime/PK & 34-Stage 6502: {status} ({detail})")
    except Exception as exc:
        overall_ok = False
        summary_rows.append(("19. Period/Halftime/PK & 34-Stage 6502", "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
        print(f"ERROR in 19. Period/Halftime/PK & 34-Stage 6502: {exc}", file=sys.stderr)

    # 20. Approved Arabic Dub Override Host Roundtrip
    def gate_arabic_dub_override_roundtrip() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_arabic_dub_override_host_roundtrip.py", timeout=120)
        print(f"  [dub] {detail}")
        return detail

    record("20. Arabic Dub Override Host Roundtrip", gate_arabic_dub_override_roundtrip)

    # 21. Portable Windows Release E2E
    def gate_portable_release_e2e() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_portable_release_e2e.py", timeout=120)
        print(f"  [portable] {detail}")
        return detail

    record("21. Portable Release E2E", gate_portable_release_e2e)

    # 22. Studio & Dub Review Integrity
    def gate_studio_integrity() -> str:
        extra = ("--skip-qt",) if args.quick else ()
        detail = _run_unittest_gate(
            repo_root,
            build_dir,
            "test_offline_studio_integrity.py",
            timeout=2400,
            extra_args=extra,
        )
        print(f"  [studio] {detail}")
        return detail

    record("22. Studio & Dub Review Integrity", gate_studio_integrity)

    # 23. Starter Audio Pack & Repo Doc/Git Hygiene Integrity
    def gate_audio_docs_integrity() -> str:
        detail = _run_unittest_gate(repo_root, build_dir, "test_repo_docs_and_audio_integrity.py", timeout=120)
        print(f"  [audio/docs] {detail}")
        return detail

    record("23. Audio Pack & Doc Integrity", gate_audio_docs_integrity)

    # 24. Rebirth Showcase Kit & Supervisory JSON-RPC E2E
    def gate_rebirth_supervisory() -> str:
        showcase_dir = repo_root / "examples" / "rebirth_showcase_kit"
        val_proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "classic_mod_validator.py",
                showcase_dir,
            ],
            cwd=repo_root,
            timeout=30,
        )
        val_report = json.loads(val_proc.stdout)
        if not val_report.get("valid") or val_report.get("errors"):
            raise RuntimeError(f"examples/rebirth_showcase_kit invalid: {val_report}")

        run_step(
            [
                sys.executable,
                repo_root / "tools" / "test_supervisory_e2e_live.py",
                "--self-test",
            ],
            cwd=repo_root,
            timeout=30,
        )
        e2e_proc = run_step(
            [
                sys.executable,
                repo_root / "tools" / "test_supervisory_e2e_live.py",
                "--build-dir",
                build_dir,
            ],
            cwd=repo_root,
            timeout=90,
        )
        last = e2e_proc.stdout.strip().splitlines()[-1] if e2e_proc.stdout.strip() else "OK"
        summary = f"rebirth_showcase_kit=valid(sha256={val_report['sha256'][:12]}); {last}"
        print(f"  [supervisory] {summary}")
        return summary

    record("24. Rebirth Showcase & Supervisory E2E", gate_rebirth_supervisory)

    # 25-43. Optional 6502 Parity Suites
    for gate_title, gate_runner in (
        ("25. Aerial & Cancellations 6502 Parity", run_aerial_cancellations_differential_if_available),
        ("26. Subs/Fouls/XP 6502 Parity", run_subs_fouls_xp_differential_if_available),
        ("27. Keeper & Shot Power 6502 Parity", run_keeper_special_power_differential_if_available),
        ("28. AI Outfield & Keeper Outlet 6502", run_ai_and_outlet_differential_if_available),
        ("29. Tactics/Formations/CMJSLOTS 6502", run_tactics_formations_differential_if_available),
        ("30. Collisions/Stuns/Rebound 6502", run_collisions_stuns_differential_if_available),
        ("31. Stamina/Fatigue/Subs 6502", run_stamina_fatigue_differential_if_available),
        ("32. ET/PK/Campaign/Pwd 6502", run_penalty_campaign_differential_if_available),
        ("33. Combos/One-Two/Aerial 6502", run_special_combos_differential_if_available),
        ("34. Movement/Intercept/Keeper 6502", run_movement_intercept_differential_if_available),
        ("35. Shots/Prelude/Keeper Timings 6502", run_shot_duel_timings_differential_if_available),
        ("36. Kickoffs/Restarts/Formations 6502", run_restarts_formations_differential_if_available),
        ("37. Cards/Clock/Conditions 6502", run_cards_clock_conditions_differential_if_available),
        ("38. Keeper/Clearance/Flow 6502", run_keeper_clearance_flow_differential_if_available),
        ("39. AI Strategy & Half End 6502", run_ai_strategy_half_end_differential_if_available),
        ("40. Keeper Punch/Rebound & 34-Stage XP/Pwd 6502", run_keeper_rebound_cross_stage_differential_if_available),
        ("41. Post-Match XP/Routes & Special Encounters 6502", run_postmatch_special_encounters_differential_if_available),
        ("42. Post/Crossbar, Boundary Edges & Shot-Chain 6502", run_post_bar_boundary_edges_differential_if_available),
        ("43. Boundary Edges, Tactics/Subs & Sudden-Death PK 6502", run_tactics_subs_condition_edges_differential_if_available),
        ("44. Aerial Volleys, Keeper Charge & 34-Stage Pursuit 6502", run_aerial_volleys_keeper_charge_differential_if_available),
        ("45. Wall-Block, Added-Time & 34-Stage XP/Stats 6502", run_wall_block_added_time_xp_differential_if_available),
        ("46. Keeper Catch/Crit & Fatigue Decay 6502", run_keeper_catch_crit_fatigue_decay_differential_if_available),
        ("47. Shot-Block Rebound, AI Counter & Outlet 6502", run_shot_block_rebound_ai_counter_differential_if_available),
        ("48. One-Two, Intercepts, HT Tactics & Special Duel 6502", run_one_two_interceptions_halftime_flow_differential_if_available),
        ("49. Campaign Password Edges & Late-Whistle 6502", run_campaign_password_edges_late_whistle_differential_if_available),
        ("50. CPU AI Movement, XP & Match Stats 6502", run_cpu_ai_movement_match_stats_differential_if_available),
        ("51. Keeper Divergence & Combo Shots 6502", run_keeper_divergence_combo_shots_differential_if_available),
        ("52. Aerial Shots, Foul-Wall & Morale 6502", run_aerial_wall_captain_morale_differential_if_available),
        ("53. ET Recovery, 34-Stage Subs & Restart 6502", run_extra_time_subs_fatigue_restart_clock_differential_if_available),
        ("54. PK Shootout Order, Dive/Save & Sudden-Death 6502", run_pk_shootout_order_dive_sudden_death_differential_if_available),
        ("55. Throw-In, Corner, Goal-Kick & Replay 6502", run_throwin_corner_goalkick_replay_parity_differential_if_available),
        ("58. Campaign Full Loop 6502 Parity", run_campaign_full_loop_parity_differential_if_available),
        ("59. Special Matchups & Keeper Edges 6502 Parity", run_special_matchups_and_keeper_edges_differential_if_available),
        ("61. Special Shot Chains & Deflections 6502 Parity", run_special_shot_chains_and_deflections_differential_if_available),
        ("62. AI Defender & Duel Branching 6502 Parity", run_ai_defender_and_duel_branching_differential_if_available),
        ("63. Late Campaign Boss AI & Subs 6502 Parity", run_late_campaign_boss_ai_and_subs_differential_if_available),
        ("64. Password Roundtrip & Roster XP 6502 Parity", run_password_roundtrip_and_roster_xp_differential_if_available),
        ("65. Replay & Checkpoint Determinism 6502 Parity", run_replay_checkpoint_determinism_differential_if_available),
        ("69. ET/PK Fatigue & OT Clock 6502", run_et_pk_fatigue_and_overtime_clock_differential_if_available),
        ("70. Set-Piece Restarts & Fouls 6502", run_set_piece_restarts_and_possession_differential_if_available),
        ("71. Combos & Keeper Catch/Punch 6502", run_special_combos_and_keeper_catch_punch_differential_if_available),
        ("73. Campaign Fixture & Cleanup 6502", run_campaign_fixture_roster_and_cleanup_differential_if_available),
        ("74. PK Order Cursor & Shootout 6502", run_original_pk_order_cursor_and_runtime_differential_if_available),
        ("75. Field Prep, Postcompare & Travel 6502", run_field_prep_postcompare_and_travel_profile_differential_if_available),
        ("76. Opening Cost/Catalog & Wait RNG 6502", run_classic_opening_cost_catalog_and_wait_rng_differential_if_available),
        ("77. Direct Keeper Prep & Shot Lab 6502", run_direct_keeper_prep_shot_lab_and_reentry_differential_if_available),
        ("78. Encounter, Pass Defense & Field Lab 6502", run_field_encounter_driver_pass_defense_and_field_lab_differential_if_available),
        ("80. General Pass, One-Two & Runtime 6502", run_general_pass_one_two_and_runtime_differential_if_available),
        ("81. Area Shot Pipeline & Reentry 6502", run_area_shot_pipeline_and_keeper_reentry_differential_if_available),
        ("82. Lifecycle, Defense Slot & Proj 6502", run_lifecycle_completion_defense_slot_and_projection_differential_if_available),
        ("84. Generic AI & Pass Defense 6502", run_generic_ai_field_area_and_pass_defense_differential_if_available),
        ("85. Area Menu, Def Poll & Special 6502", run_area_defense_menu_special_and_dribble_differential_if_available),
        ("86. Keeper Outcome & Clearance Race 6502", run_keeper_outcome_clearance_race_and_initial_area_differential_if_available),
        ("88. Kickoff Control Round & Menu 6502", run_kickoff_control_round_and_menu_differential_if_available),
        ("89. Area Defense Options & Contact 6502", run_area_defense_options_redraw_and_contact_differential_if_available),
        ("90. Scored Goal Saves & Ball Flight 6502", run_scored_goal_keeper_saves_and_ball_flight_differential_if_available),
        ("91. Area AI Sequence & Dispatch 6502", run_area_ai_defender_sequence_and_dispatch_differential_if_available),
        ("92. Ordinary Pass Cursor & Handoff 6502", run_ordinary_pass_cursor_target_and_field_handoff_differential_if_available),
        ("93. Attack Clock, Approach & Restart 6502", run_attack_clock_shot_approach_and_restart_options_differential_if_available),
        ("94. Area Pass Flight & Blocked Rec 6502", run_area_pass_flight_and_blocked_recovery_differential_if_available),
        ("95. Area Action6 Race & Action4 6502", run_area_action6_race_and_action4_continuation_differential_if_available),
        ("96. Staged Shot Recovery & Story 6502", run_staged_shot_defense_selected_recovery_and_field_story_differential_if_available),
        ("97. Area Action4 Keeper & Restart 6502", run_area_action4_keeper_result_and_restart_differential_if_available),
        ("98. Ordinary Return Shot & Goal Area 6502", run_ordinary_return_shot_blocked_recovery_and_goal_area_differential_if_available),
        ("99. Ordinary Pass Flight & Keeper Ev 6502", run_ordinary_pass_flight_reception_and_keeper_event_differential_if_available),
        ("100. Direct Keeper Res & Area Prompt 6502", run_direct_keeper_result_and_area_prompt_differential_if_available),
        ("101. Flight Cell, Loose & Prep Keeper 6502", run_flight_cell_loose_recovery_and_prepared_keeper_differential_if_available),
        ("102. Free-Pass Contest & World Round 6502", run_ordinary_free_pass_contest_rewarded_contact_and_world_round_differential_if_available),
        ("103. Observed NMI Clock, Poll & World 6502", run_observed_nmi_clock_poll_world_and_pass_movement_differential_if_available),
        ("104. Keeper Event Tail & Control 6502", run_keeper_event_tail_recovery_and_control_differential_if_available),
        ("105. Direct Keeper Menu & Spec Flight 6502", run_direct_keeper_menu_area_dribble_and_special_flight_differential_if_available),
        ("106. Home Area Shot Prefix & Deflect 6502", run_home_area_shot_prefix_clock_and_deflection_differential_if_available),
        ("107. Away Area Menu & Home GK Ctrl 6502", run_away_area_menu_home_keeper_control_and_ai_keeper_differential_if_available),
        ("108. Opponent Keeper Ev & Spec Seq 6502", run_opponent_area_keeper_event_special_menu_and_shot_sequence_differential_if_available),
        ("109. Opponent Area Lifecycle & Flt 6502", run_opponent_area_shot_prefix_clock_and_flight_differential_if_available),
        ("110. Boundary Restart Session & Flt 6502", run_boundary_restart_session_and_flight_differential_if_available),
        ("111. Period Reset & PK Launch 6502", run_period_interval_reset_and_penalty_launch_differential_if_available),
        ("112. Original PK Session & Comp 6502", run_original_penalty_session_and_completion_runtime_differential_if_available),
        ("113. Story Shot & Special Flight 6502", run_special_shot_story_and_ordinary_move_menu_differential_if_available),
        ("114. Field AI, Pass & Wait Sched 6502", run_field_attack_choice_pass_flight_and_wait_scheduler_differential_if_available),
        ("115. Goal Foul, Wall & Scored Goal 6502", run_goal_foul_wall_and_scored_goal_differential_if_available),
        ("116. Approach, GK Save & Prep Shot 6502", run_approach_keeper_save_and_prepared_field_shot_differential_if_available),
        ("117. Campaign XP, Roster & Fixture 6502", run_original_campaign_roster_and_fixture_progression_differential_if_available),
    ):
        t0 = time.monotonic()
        try:
            status, detail = gate_runner(repo_root, build_dir)
            summary_rows.append((gate_title, status, time.monotonic() - t0, detail))
            print(f"  [diff] {gate_title}: {status} ({detail})")
        except Exception as exc:
            overall_ok = False
            summary_rows.append((gate_title, "FAIL", time.monotonic() - t0, str(exc).splitlines()[0]))
            print(f"ERROR in {gate_title}: {exc}", file=sys.stderr)

    # 56. Specialist Offline Content & Resolve Bridge Suite
    def gate_specialist_content_resolve() -> str:
        detail = run_specialist_content_resolve_suite(repo_root, build_dir)
        print(f"  [specialist] {detail}")
        return detail

    record("56. Specialist Content & Resolve Bridge", gate_specialist_content_resolve)

    # 57. Classic Online Relay & Dual-Host E2E
    def gate_classic_online_e2e() -> str:
        detail = run_classic_online_e2e_gate(repo_root, build_dir)
        print(f"  [online] {detail}")
        return detail

    record("57. Classic Online Relay & Dual-Host E2E", gate_classic_online_e2e)

    # 60. SP Wishlist, Weather & Asia Cup Self-Checks
    def gate_sp_wishlist_self_checks() -> str:
        detail = run_sp_wishlist_self_checks_gate(repo_root, build_dir)
        print(f"  [sp-wishlist] {detail}")
        return detail

    record("60. SP Wishlist, Weather & Asia Cup Self-Checks", gate_sp_wishlist_self_checks)

    # 66. PC First-Run Persistent Config & Zero-CLI Self-Check Parity
    record(
        "66. PC First-Run Config & Launcher",
        lambda: run_pc_foundation_gate(
            repo_root,
            build_dir,
            "classic-pc-first-run-config-tests",
            "--first-run-self-check",
        ),
    )

    # 67. Match SFX & Weather Ambience Audio Router
    record(
        "67. Match Audio & Ambience Director",
        lambda: run_pc_foundation_gate(
            repo_root,
            build_dir,
            "classic-match-audio-director-tests",
            "--audio-director-self-check",
        ),
    )

    # 68. Sprite-Sheet & Duel Cut-In Animation Timeline
    record(
        "68. Sprite & Cut-In Anim Timeline",
        lambda: run_pc_foundation_gate(
            repo_root,
            build_dir,
            "classic-sprite-animation-timeline-tests",
            "--anim-timeline-self-check",
        ),
    )

    # 72. Phase 0 HD-2D Look-Dev Toybox & DaVinci Resolve .cube LUT
    record(
        "72. HD-2D Look-Dev Toybox & .cube LUT",
        lambda: run_hd2d_lookdev_toybox_gate(
            repo_root,
            build_dir,
            editor_python=args.editor_python,
        ),
    )

    # 79. PC Single-Player Persistence, Trilingual & Original Determinism Soak
    record(
        "79. PC Single-Player E2E Soak",
        lambda: run_pc_single_player_e2e_soak_gate(repo_root, build_dir),
    )

    # 83. PC Full-Match, Period, Campaign Password & Multi-Period Replay Soak
    record(
        "83. PC Full-Match Campaign Soak",
        lambda: run_pc_full_match_campaign_soak_gate(repo_root, build_dir),
    )

    # 87. Dual-Host Audio, Chiptune, Weather Ambience & Showcase FX Soak
    record(
        "87. PC Audio, Chiptune & FX Soak",
        lambda: run_pc_audio_chiptune_and_fx_soak_gate(repo_root, build_dir),
    )

    # 118. Vanilla 34-Stage Campaign, Zero-ROM Config & CT2/Toybox 8-Scene E2E
    record(
        "118. Vanilla 34-Stage Campaign E2E",
        lambda: run_vanilla_34_stage_campaign_e2e_gate(repo_root, build_dir),
    )

    elapsed = time.monotonic() - started
    print("\n--- Offline QA Summary ---")
    print(f"{'Gate':<36} {'Status':<8} {'Time':>7}  Detail")
    print("-" * 100)
    for name, status, dt, detail in summary_rows:
        print(f"{name:<36} {status:<8} {dt:>6.2f}s  {detail}")
    print("-" * 100)
    print(f"Total elapsed: {elapsed:.2f}s | Overall: {'PASS' if overall_ok else 'FAIL'}")
    return 0 if overall_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
