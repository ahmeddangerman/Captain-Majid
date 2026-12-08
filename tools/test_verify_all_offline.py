#!/usr/bin/env python3
"""Unit and offline integration tests for tools/verify_all_offline.py (Gates 54-56 & staging)."""

from __future__ import annotations

import ast
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

TOOLS_DIR = pathlib.Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools import verify_all_offline as vao  # noqa: E402


class VerifyAllOfflineTests(unittest.TestCase):
    def test_allowed_staged_native_includes_online_relay_and_rejects_forbidden(self) -> None:
        self.assertIn("captain-online-relay.exe", vao.ALLOWED_STAGED_NATIVE)
        self.assertIn("captain-hd2d-toybox.exe", vao.ALLOWED_STAGED_NATIVE)
        self.assertIn("captain-classic-sdl.exe", vao.ALLOWED_STAGED_NATIVE)
        self.assertIn("captain-match-window.exe", vao.ALLOWED_STAGED_NATIVE)
        self.assertIn("SDL2.dll", vao.ALLOWED_STAGED_NATIVE)

        with tempfile.TemporaryDirectory(prefix="captain_vao_stage_") as tmp:
            staged = pathlib.Path(tmp) / "portable"
            staged.mkdir()
            for name in ("captain-classic-sdl.exe", "captain-match-window.exe", "captain-online-relay.exe", "captain-hd2d-toybox.exe", "SDL2.dll"):
                (staged / name).write_bytes(b"stub")
            (staged / "Play Classic SDL (Arabic).cmd").write_text("@echo off\r\n", encoding="ascii")
            self.assertEqual(vao.audit_staged_tree(staged), 6)

            rogue = staged / "unexpected_tool.exe"
            rogue.write_bytes(b"bad")
            with self.assertRaisesRegex(RuntimeError, "Unexpected native binary"):
                vao.audit_staged_tree(staged)
            rogue.unlink()

            rom = staged / "leaked.nes"
            rom.write_bytes(b"NES\x1a")
            with self.assertRaisesRegex(RuntimeError, "Forbidden ROM"):
                vao.audit_staged_tree(staged)

    def test_gate22_and_gate26_timeouts_and_boundaries_preserved(self) -> None:
        vao_path = TOOLS_DIR / "verify_all_offline.py"
        src = vao_path.read_text(encoding="utf-8")
        tree = ast.parse(src, filename=str(vao_path))

        self.assertNotIn("fuzz_classic_human_play", src)

        found_g26 = False
        found_g22 = False
        for node in ast.walk(tree):
            if isinstance(node, ast.FunctionDef) and node.name == "run_subs_fouls_xp_differential_if_available":
                for call in ast.walk(node):
                    if isinstance(call, ast.Call) and isinstance(call.func, ast.Name) and call.func.id == "_run_optional_6502_script":
                        for kw in call.keywords:
                            if kw.arg == "timeout" and isinstance(kw.value, ast.Constant) and kw.value.value == 960:
                                found_g26 = True
            elif isinstance(node, ast.FunctionDef) and node.name == "gate_studio_integrity":
                for call in ast.walk(node):
                    if isinstance(call, ast.Call) and isinstance(call.func, ast.Name) and call.func.id == "_run_unittest_gate":
                        for kw in call.keywords:
                            if kw.arg == "timeout" and isinstance(kw.value, ast.Constant) and kw.value.value == 2400:
                                found_g22 = True

        self.assertTrue(found_g26, "Gate 26 timeout=960 must be strictly preserved")
        self.assertTrue(found_g22, "Gate 22 timeout=2400 must be strictly preserved")

    def test_gates_54_and_55_wired_offline_skipped_safe_with_600s_timeout(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("54. PK Shootout Order, Dive/Save & Sudden-Death 6502", src)
        self.assertIn("55. Throw-In, Corner, Goal-Kick & Replay 6502", src)

        gates = (
            (
                vao.run_pk_shootout_order_dive_sudden_death_differential_if_available,
                "check_pk_shootout_order_dive_and_sudden_death_original.py",
            ),
            (
                vao.run_throwin_corner_goalkick_replay_parity_differential_if_available,
                "check_throwin_corner_goalkick_and_replay_parity_original.py",
            ),
        )
        for runner, script_name in gates:
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_diff_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                missing_rom = pathlib.Path(tmp) / "missing.nes"

                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

                proc = subprocess.run(
                    [sys.executable, str(TOOLS_DIR / script_name), "--rom", str(missing_rom)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

                analysis = pathlib.Path(tmp) / "Captain-Majid-analysis"
                analysis.mkdir(exist_ok=True)
                (analysis / "Japanese-base-md5-77012436.nes").write_bytes(b"rom")
                (analysis / "field-ai-pipe-20261204.cmjpack").write_bytes(b"pack")

                fake_ok = subprocess.CompletedProcess(
                    args=[],
                    returncode=0,
                    stdout="SKIPPED: Build directory not present.\n",
                    stderr="",
                )
                with (
                    mock.patch.object(
                        vao.subprocess,
                        "run",
                        return_value=subprocess.CompletedProcess(args=[], returncode=0, stdout="", stderr=""),
                    ),
                    mock.patch.object(vao, "run_step", return_value=fake_ok) as mocked_step,
                ):
                    s2, d2 = runner(fake_repo, fake_build)
                self.assertEqual(s2, "SKIPPED")
                self.assertTrue(d2.startswith("SKIPPED:"))
                self.assertEqual(mocked_step.call_args.kwargs.get("timeout"), 600)
                self.assertEqual(mocked_step.call_args.args[0][1], fake_repo / "tools" / script_name)

    def test_gate_56_specialist_suite_contract_and_pythonpath(self) -> None:
        expected_scripts = (
            "audit_campaign_story_34_stages.py",
            "test_audit_campaign_story_34_stages.py",
            "test_classic_chiptune_sequencer.py",
            "test_classic_cinematic_choreography.py",
            "test_resolve_hd2d_look_bridge.py",
            "test_audit_mod_kit_readiness.py",
        )
        self.assertEqual(vao.SPECIALIST_OFFLINE_SUITE_SCRIPTS, expected_scripts)
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("56. Specialist Content & Resolve Bridge", src)

        with tempfile.TemporaryDirectory(prefix="captain_vao_g56_") as tmp:
            fake_build = pathlib.Path(tmp) / "build"
            fake_build.mkdir()
            story_bin = fake_build / (
                "classic-campaign-story-catalog-tests.exe" if os.name == "nt" else "classic-campaign-story-catalog-tests"
            )
            story_bin.write_bytes(b"stub")

            seen_cmds: list[list[str]] = []
            seen_envs: list[dict[str, str]] = []

            def fake_run_step(cmd, *, cwd, env=None, timeout=300):
                seen_cmds.append([str(c) for c in cmd])
                seen_envs.append(dict(env or {}))
                return subprocess.CompletedProcess(
                    args=cmd,
                    returncode=0,
                    stdout="PASS: ok\n" if "audit_campaign_story_34_stages.py" in str(cmd[1]) else "",
                    stderr="Ran 5 tests in 0.1s\nOK\n",
                )

            with mock.patch.object(vao, "run_step", side_effect=fake_run_step):
                summary = vao.run_specialist_content_resolve_suite(REPO_ROOT, fake_build)

        self.assertIn("6/6 specialist offline checks OK", summary)
        self.assertEqual(len(seen_cmds), 6)
        self.assertIn("--exe", seen_cmds[0])
        self.assertEqual(seen_cmds[0][-1], str(story_bin))
        for script_name, cmd, env in zip(expected_scripts, seen_cmds, seen_envs):
            self.assertEqual(pathlib.Path(cmd[1]).name, script_name)
            self.assertIn(str(REPO_ROOT), env.get("PYTHONPATH", "").split(os.pathsep))

    def test_gate_56_specialist_suite_executes_cleanly_offline(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_vao_g56_live_") as tmp:
            fake_build = pathlib.Path(tmp) / "build"
            fake_build.mkdir()
            summary = vao.run_specialist_content_resolve_suite(REPO_ROOT, fake_build)
        self.assertIn("6/6 specialist offline checks OK", summary)
        self.assertIn("PASS: 34/34 stages", summary)

    def test_gates_57_58_59_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("57. Classic Online Relay & Dual-Host E2E", src)
        self.assertIn("58. Campaign Full Loop 6502 Parity", src)
        self.assertIn("59. Special Matchups & Keeper Edges 6502 Parity", src)
        for runner, script_name in (
            (vao.run_campaign_full_loop_parity_differential_if_available, "check_campaign_full_loop_parity_original.py"),
            (vao.run_special_matchups_and_keeper_edges_differential_if_available, "check_special_matchups_and_keeper_edges_original.py"),
        ):
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g58_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_60_to_65_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("60. SP Wishlist, Weather & Asia Cup Self-Checks", src)
        for gate_title, runner, script_name in (
            ("61. Special Shot Chains & Deflections 6502 Parity", vao.run_special_shot_chains_and_deflections_differential_if_available, "check_special_shot_chains_and_deflections_original.py"),
            ("62. AI Defender & Duel Branching 6502 Parity", vao.run_ai_defender_and_duel_branching_differential_if_available, "check_ai_defender_and_duel_branching_original.py"),
            ("63. Late Campaign Boss AI & Subs 6502 Parity", vao.run_late_campaign_boss_ai_and_subs_differential_if_available, "check_late_campaign_boss_ai_and_subs_original.py"),
            ("64. Password Roundtrip & Roster XP 6502 Parity", vao.run_password_roundtrip_and_roster_xp_differential_if_available, "check_password_roundtrip_and_roster_xp_original.py"),
            ("65. Replay & Checkpoint Determinism 6502 Parity", vao.run_replay_checkpoint_determinism_differential_if_available, "check_replay_checkpoint_determinism_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g61_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gate_60_parses_multiline_json_payload(self) -> None:
        multiline = (
            "{\n"
            '  "ok": true,\n'
            '  "passed": 5,\n'
            '  "skipped": 0,\n'
            '  "failed": 0\n'
            "}\n"
        )
        fake_proc = subprocess.CompletedProcess(args=[], returncode=0, stdout=multiline, stderr="")
        with mock.patch.object(vao, "run_step", return_value=fake_proc) as mocked_step:
            summary = vao.run_sp_wishlist_self_checks_gate(
                REPO_ROOT,
                REPO_ROOT / "build" / "task013-msvc-final",
            )
        self.assertEqual(summary, "pass=5 skip=0 fail=0")
        self.assertIn("--json", mocked_step.call_args.args[0])

    def test_gates_66_to_71_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title in (
            "66. PC First-Run Config & Launcher",
            "67. Match Audio & Ambience Director",
            "68. Sprite & Cut-In Anim Timeline",
        ):
            self.assertIn(gate_title, src)
        for gate_title, runner, script_name in (
            ("69. ET/PK Fatigue & OT Clock 6502", vao.run_et_pk_fatigue_and_overtime_clock_differential_if_available, "check_et_pk_fatigue_and_overtime_clock_original.py"),
            ("70. Set-Piece Restarts & Fouls 6502", vao.run_set_piece_restarts_and_possession_differential_if_available, "check_set_piece_restarts_and_possession_original.py"),
            ("71. Combos & Keeper Catch/Punch 6502", vao.run_special_combos_and_keeper_catch_punch_differential_if_available, "check_special_combos_and_keeper_catch_punch_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g69_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gate_72_toybox_wired(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("72. HD-2D Look-Dev Toybox & .cube LUT", src)
        self.assertTrue(hasattr(vao, "run_hd2d_lookdev_toybox_gate"))

    def test_gates_73_to_75_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("73. Campaign Fixture & Cleanup 6502", vao.run_campaign_fixture_roster_and_cleanup_differential_if_available, "check_campaign_fixture_roster_and_cleanup_original.py"),
            ("74. PK Order Cursor & Shootout 6502", vao.run_original_pk_order_cursor_and_runtime_differential_if_available, "check_original_pk_order_cursor_and_runtime_original.py"),
            ("75. Field Prep, Postcompare & Travel 6502", vao.run_field_prep_postcompare_and_travel_profile_differential_if_available, "check_field_prep_postcompare_and_travel_profile_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g73_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gate_79_pc_sp_e2e_soak_wired(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("79. PC Single-Player E2E Soak", src)
        self.assertTrue(hasattr(vao, "run_pc_single_player_e2e_soak_gate"))

    def test_gates_76_to_78_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("76. Opening Cost/Catalog & Wait RNG 6502", vao.run_classic_opening_cost_catalog_and_wait_rng_differential_if_available, "check_classic_opening_cost_catalog_and_wait_rng_original.py"),
            ("77. Direct Keeper Prep & Shot Lab 6502", vao.run_direct_keeper_prep_shot_lab_and_reentry_differential_if_available, "check_direct_keeper_prep_shot_lab_and_reentry_original.py"),
            ("78. Encounter, Pass Defense & Field Lab 6502", vao.run_field_encounter_driver_pass_defense_and_field_lab_differential_if_available, "check_field_encounter_driver_pass_defense_and_field_lab_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g76_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_80_to_82_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("80. General Pass, One-Two & Runtime 6502", vao.run_general_pass_one_two_and_runtime_differential_if_available, "check_general_pass_one_two_and_runtime_original.py"),
            ("81. Area Shot Pipeline & Reentry 6502", vao.run_area_shot_pipeline_and_keeper_reentry_differential_if_available, "check_area_shot_pipeline_and_keeper_reentry_original.py"),
            ("82. Lifecycle, Defense Slot & Proj 6502", vao.run_lifecycle_completion_defense_slot_and_projection_differential_if_available, "check_lifecycle_completion_defense_slot_and_projection_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g80_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gate_83_pc_full_match_soak_wired(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("83. PC Full-Match Campaign Soak", src)
        self.assertTrue(hasattr(vao, "run_pc_full_match_campaign_soak_gate"))

    def test_gates_84_to_87_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("87. PC Audio, Chiptune & FX Soak", src)
        self.assertTrue(hasattr(vao, "run_pc_audio_chiptune_and_fx_soak_gate"))
        for gate_title, runner, script_name in (
            ("84. Generic AI & Pass Defense 6502", vao.run_generic_ai_field_area_and_pass_defense_differential_if_available, "check_generic_ai_field_area_and_pass_defense_original.py"),
            ("85. Area Menu, Def Poll & Special 6502", vao.run_area_defense_menu_special_and_dribble_differential_if_available, "check_area_defense_menu_special_and_dribble_original.py"),
            ("86. Keeper Outcome & Clearance Race 6502", vao.run_keeper_outcome_clearance_race_and_initial_area_differential_if_available, "check_keeper_outcome_clearance_race_and_initial_area_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g84_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_88_to_90_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("88. Kickoff Control Round & Menu 6502", vao.run_kickoff_control_round_and_menu_differential_if_available, "check_kickoff_control_round_and_menu_original.py"),
            ("89. Area Defense Options & Contact 6502", vao.run_area_defense_options_redraw_and_contact_differential_if_available, "check_area_defense_options_redraw_and_contact_original.py"),
            ("90. Scored Goal Saves & Ball Flight 6502", vao.run_scored_goal_keeper_saves_and_ball_flight_differential_if_available, "check_scored_goal_keeper_saves_and_ball_flight_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g88_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_91_to_93_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("91. Area AI Sequence & Dispatch 6502", vao.run_area_ai_defender_sequence_and_dispatch_differential_if_available, "check_area_ai_defender_sequence_and_dispatch_original.py"),
            ("92. Ordinary Pass Cursor & Handoff 6502", vao.run_ordinary_pass_cursor_target_and_field_handoff_differential_if_available, "check_ordinary_pass_cursor_target_and_field_handoff_original.py"),
            ("93. Attack Clock, Approach & Restart 6502", vao.run_attack_clock_shot_approach_and_restart_options_differential_if_available, "check_attack_clock_shot_approach_and_restart_options_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g91_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_94_to_96_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("94. Area Pass Flight & Blocked Rec 6502", vao.run_area_pass_flight_and_blocked_recovery_differential_if_available, "check_area_pass_flight_and_blocked_recovery_original.py"),
            ("95. Area Action6 Race & Action4 6502", vao.run_area_action6_race_and_action4_continuation_differential_if_available, "check_area_action6_race_and_action4_continuation_original.py"),
            ("96. Staged Shot Recovery & Story 6502", vao.run_staged_shot_defense_selected_recovery_and_field_story_differential_if_available, "check_staged_shot_defense_selected_recovery_and_field_story_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g94_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_97_to_99_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("97. Area Action4 Keeper & Restart 6502", vao.run_area_action4_keeper_result_and_restart_differential_if_available, "check_area_action4_keeper_result_and_restart_original.py"),
            ("98. Ordinary Return Shot & Goal Area 6502", vao.run_ordinary_return_shot_blocked_recovery_and_goal_area_differential_if_available, "check_ordinary_return_shot_blocked_recovery_and_goal_area_original.py"),
            ("99. Ordinary Pass Flight & Keeper Ev 6502", vao.run_ordinary_pass_flight_reception_and_keeper_event_differential_if_available, "check_ordinary_pass_flight_reception_and_keeper_event_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g97_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_100_to_102_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("100. Direct Keeper Res & Area Prompt 6502", vao.run_direct_keeper_result_and_area_prompt_differential_if_available, "check_direct_keeper_result_and_area_prompt_original.py"),
            ("101. Flight Cell, Loose & Prep Keeper 6502", vao.run_flight_cell_loose_recovery_and_prepared_keeper_differential_if_available, "check_flight_cell_loose_recovery_and_prepared_keeper_original.py"),
            ("102. Free-Pass Contest & World Round 6502", vao.run_ordinary_free_pass_contest_rewarded_contact_and_world_round_differential_if_available, "check_ordinary_free_pass_contest_rewarded_contact_and_world_round_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g100_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_103_to_105_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("103. Observed NMI Clock, Poll & World 6502", vao.run_observed_nmi_clock_poll_world_and_pass_movement_differential_if_available, "check_observed_nmi_clock_poll_world_and_pass_movement_original.py"),
            ("104. Keeper Event Tail & Control 6502", vao.run_keeper_event_tail_recovery_and_control_differential_if_available, "check_keeper_event_tail_recovery_and_control_original.py"),
            ("105. Direct Keeper Menu & Spec Flight 6502", vao.run_direct_keeper_menu_area_dribble_and_special_flight_differential_if_available, "check_direct_keeper_menu_area_dribble_and_special_flight_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g103_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_106_to_108_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("106. Home Area Shot Prefix & Deflect 6502", vao.run_home_area_shot_prefix_clock_and_deflection_differential_if_available, "check_home_area_shot_prefix_clock_and_deflection_original.py"),
            ("107. Away Area Menu & Home GK Ctrl 6502", vao.run_away_area_menu_home_keeper_control_and_ai_keeper_differential_if_available, "check_away_area_menu_home_keeper_control_and_ai_keeper_original.py"),
            ("108. Opponent Keeper Ev & Spec Seq 6502", vao.run_opponent_area_keeper_event_special_menu_and_shot_sequence_differential_if_available, "check_opponent_area_keeper_event_special_menu_and_shot_sequence_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g106_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_109_to_111_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("109. Opponent Area Lifecycle & Flt 6502", vao.run_opponent_area_shot_prefix_clock_and_flight_differential_if_available, "check_opponent_area_shot_prefix_clock_and_flight_original.py"),
            ("110. Boundary Restart Session & Flt 6502", vao.run_boundary_restart_session_and_flight_differential_if_available, "check_boundary_restart_session_and_flight_original.py"),
            ("111. Period Reset & PK Launch 6502", vao.run_period_interval_reset_and_penalty_launch_differential_if_available, "check_period_interval_reset_and_penalty_launch_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g109_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_112_to_114_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("112. Original PK Session & Comp 6502", vao.run_original_penalty_session_and_completion_runtime_differential_if_available, "check_original_penalty_session_and_completion_runtime_original.py"),
            ("113. Story Shot & Special Flight 6502", vao.run_special_shot_story_and_ordinary_move_menu_differential_if_available, "check_special_shot_story_and_ordinary_move_menu_original.py"),
            ("114. Field AI, Pass & Wait Sched 6502", vao.run_field_attack_choice_pass_flight_and_wait_scheduler_differential_if_available, "check_field_attack_choice_pass_flight_and_wait_scheduler_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g112_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gates_115_to_117_wired_and_offline_skipped_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        for gate_title, runner, script_name in (
            ("115. Goal Foul, Wall & Scored Goal 6502", vao.run_goal_foul_wall_and_scored_goal_differential_if_available, "check_goal_foul_wall_and_scored_goal_original.py"),
            ("116. Approach, GK Save & Prep Shot 6502", vao.run_approach_keeper_save_and_prepared_field_shot_differential_if_available, "check_approach_keeper_save_and_prepared_field_shot_original.py"),
            ("117. Campaign XP, Roster & Fixture 6502", vao.run_original_campaign_roster_and_fixture_progression_differential_if_available, "check_original_campaign_roster_and_fixture_progression_original.py"),
        ):
            self.assertIn(gate_title, src)
            with self.subTest(script=script_name), tempfile.TemporaryDirectory(prefix="captain_vao_g115_") as tmp:
                fake_repo = pathlib.Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = pathlib.Path(tmp) / "build"
                fake_build.mkdir()
                status, detail = runner(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("Captain-Majid-analysis", detail)

    def test_gate_118_vanilla_34_stage_campaign_e2e_wired_and_offline_safe(self) -> None:
        src = (TOOLS_DIR / "verify_all_offline.py").read_text(encoding="utf-8")
        self.assertIn("118. Vanilla 34-Stage Campaign E2E", src)
        self.assertTrue(hasattr(vao, "run_vanilla_34_stage_campaign_e2e_gate"))

        with tempfile.TemporaryDirectory(prefix="captain_vao_g118_") as tmp:
            fake_build = pathlib.Path(tmp) / "build"
            fake_build.mkdir()
            fake_ok = subprocess.CompletedProcess(
                args=[],
                returncode=0,
                stdout="PASS: vanilla_34_stage_campaign_e2e (tests=4, stages=1..34, 8_scenes=OK, sw_original_parity=OK, toybox=OK)\n",
                stderr="Ran 4 tests in 1.0s\nOK\n",
            )
            with mock.patch.object(vao, "run_step", return_value=fake_ok) as mocked_step:
                summary = vao.run_vanilla_34_stage_campaign_e2e_gate(REPO_ROOT, fake_build)

        self.assertIn("PASS: vanilla_34_stage_campaign_e2e", summary)
        self.assertEqual(mocked_step.call_args.kwargs.get("timeout"), 300)
        self.assertEqual(mocked_step.call_args.args[0][1], REPO_ROOT / "tools" / "test_vanilla_34_stage_campaign_e2e.py")
        self.assertIn(str(fake_build), [str(x) for x in mocked_step.call_args.args[0]])
        self.assertIn(str(REPO_ROOT), mocked_step.call_args.kwargs["env"].get("PYTHONPATH", "").split(os.pathsep))

        proc_offline = subprocess.run(
            [sys.executable, str(TOOLS_DIR / "test_vanilla_34_stage_campaign_e2e.py"), "--offline"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )
        self.assertEqual(proc_offline.returncode, 0, msg=f"{proc_offline.stdout}\n{proc_offline.stderr}")
        self.assertIn("SKIPPED:", proc_offline.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
