#!/usr/bin/env python3
"""Offline contract and CLI tests for parity Suites 60, 61, and 62."""

from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

import check_area_pass_flight_and_blocked_recovery_original as s60  # noqa: E402
import check_area_action6_race_and_action4_continuation_original as s61  # noqa: E402
import check_staged_shot_defense_selected_recovery_and_field_story_original as s62  # noqa: E402


SUITES = (
    (60, "area_pass_flight_and_blocked_recovery", s60),
    (61, "area_action6_race_and_action4_continuation", s61),
    (62, "staged_shot_defense_selected_recovery_and_field_story", s62),
)


class ParitySuites60To62Tests(unittest.TestCase):
    def _assert_skipped_report(self, report: dict, num: int, name: str) -> None:
        self.assertEqual(report["schema"], "captain.classic.parity_suite.v1")
        self.assertEqual(report["suite"], num)
        self.assertEqual(report["name"], name)
        self.assertEqual(report["status"], "skipped")
        self.assertTrue(report["ok"])
        self.assertTrue(report["skipped"])
        self.assertTrue(report["reason"].startswith("SKIPPED:"))
        self.assertEqual(report["summary"], report["reason"])

    def test_offline_run_suite_and_cli_json(self) -> None:
        for num, name, mod in SUITES:
            with self.subTest(suite=num):
                report = mod.run_suite(offline=True)
                self._assert_skipped_report(report, num, name)

                script = ROOT / "tools" / f"check_{name}_original.py"
                proc = subprocess.run(
                    [sys.executable, str(script), "--offline", "--json"],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    check=True,
                )
                parsed = json.loads(proc.stdout)
                self._assert_skipped_report(parsed, num, name)

                plain = subprocess.run(
                    [sys.executable, str(script), "--offline"],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    check=True,
                )
                self.assertIn("SKIPPED:", plain.stdout)

    def test_missing_private_inputs_skip_cleanly(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_test_60_62_") as tmp:
            empty_dir = pathlib.Path(tmp) / "empty"
            empty_dir.mkdir()
            for num, name, mod in SUITES:
                with self.subTest(suite=num):
                    report = mod.run_suite(analysis_dir=empty_dir, build_dir=empty_dir)
                    self._assert_skipped_report(report, num, name)

    def test_cli_accepts_rom_pack_and_build_dir_contract(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_contract_60_62_") as tmp:
            t = pathlib.Path(tmp)
            fake_rom = t / "fake.nes"
            fake_pack = t / "fake.cmjpack"
            fake_build = t / "nobuild"
            fake_rom.write_bytes(b"NOT_A_ROM")
            fake_pack.write_bytes(b"NOT_A_PACK")
            fake_build.mkdir()

            for num, name, _mod in SUITES:
                with self.subTest(suite=num):
                    script = ROOT / "tools" / f"check_{name}_original.py"
                    proc = subprocess.run(
                        [
                            sys.executable,
                            str(script),
                            "--build-dir",
                            str(fake_build),
                            "--rom",
                            str(fake_rom),
                            "--pack",
                            str(fake_pack),
                            "--json",
                        ],
                        cwd=str(ROOT),
                        capture_output=True,
                        text=True,
                        check=True,
                    )
                    parsed = json.loads(proc.stdout)
                    self._assert_skipped_report(parsed, num, name)

    def test_help_succeeds(self) -> None:
        for num, name, _mod in SUITES:
            with self.subTest(suite=num):
                script = ROOT / "tools" / f"check_{name}_original.py"
                proc = subprocess.run(
                    [sys.executable, str(script), "--help"],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    check=True,
                )
                self.assertIn("--build-dir", proc.stdout)
                self.assertIn("--rom", proc.stdout)
                self.assertIn("--pack", proc.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
