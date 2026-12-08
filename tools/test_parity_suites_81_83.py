#!/usr/bin/env python3
"""Offline CLI and module contract tests for Vanilla parity Suites 81-83."""
from __future__ import annotations

import importlib
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

TOOLS = pathlib.Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

SUITE_MODULES = {
    81: "check_goal_foul_wall_and_scored_goal_original",
    82: "check_approach_keeper_save_and_prepared_field_shot_original",
    83: "check_original_campaign_roster_and_fixture_progression_original",
}


class ParitySuites81To83ContractTest(unittest.TestCase):
    def test_module_metadata_is_distinct(self) -> None:
        seen_names = set()
        for num, mod_name in SUITE_MODULES.items():
            mod = importlib.import_module(mod_name)
            self.assertEqual(mod.SUITE_NUMBER, num)
            self.assertNotIn(mod.SUITE_NAME, seen_names)
            seen_names.add(mod.SUITE_NAME)
            self.assertTrue(mod.CPP_SUITES)

    def test_offline_run_suite_skips_cleanly(self) -> None:
        for num, mod_name in SUITE_MODULES.items():
            mod = importlib.import_module(mod_name)
            res = mod.run_suite(offline=True)
            self.assertEqual(res["schema"], "captain.classic.parity_suite.v1")
            self.assertEqual(res["suite"], num)
            self.assertEqual(res["status"], "skipped")
            self.assertTrue(res["skipped"])
            self.assertTrue(res["ok"])

    def test_cli_offline_and_missing_rom_skip_cleanly(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = pathlib.Path(tmp)
            missing_build = tmp_path / "missing-build"
            missing_rom = tmp_path / "missing.nes"
            missing_pack = tmp_path / "missing.cmjpack"
            for num, mod_name in SUITE_MODULES.items():
                script = TOOLS / f"{mod_name}.py"
                proc_off = subprocess.run(
                    [sys.executable, str(script), "--offline", "--json"],
                    check=True,
                    capture_output=True,
                    text=True,
                )
                payload_off = json.loads(proc_off.stdout)
                self.assertEqual(payload_off["suite"], num)
                self.assertEqual(payload_off["status"], "skipped")
                self.assertTrue(payload_off["skipped"])

                proc_missing = subprocess.run(
                    [
                        sys.executable,
                        str(script),
                        "--build-dir",
                        str(missing_build),
                        "--rom",
                        str(missing_rom),
                        "--pack",
                        str(missing_pack),
                        "--json",
                    ],
                    check=True,
                    capture_output=True,
                    text=True,
                )
                payload_missing = json.loads(proc_missing.stdout)
                self.assertEqual(payload_missing["suite"], num)
                self.assertEqual(payload_missing["status"], "skipped")
                self.assertTrue(payload_missing["skipped"])

    def test_cli_help_lists_expected_flags(self) -> None:
        for mod_name in SUITE_MODULES.values():
            script = TOOLS / f"{mod_name}.py"
            proc = subprocess.run(
                [sys.executable, str(script), "--help"],
                check=True,
                capture_output=True,
                text=True,
            )
            self.assertIn("--build-dir", proc.stdout)
            self.assertIn("--rom", proc.stdout)
            self.assertIn("--pack", proc.stdout)


if __name__ == "__main__":
    unittest.main()
