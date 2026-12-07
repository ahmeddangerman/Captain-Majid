#!/usr/bin/env python3
"""Offline CLI & JSON contract unit tests for Classic 6502 differential Suites 69-71."""
from __future__ import annotations

import importlib
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

SUITE_MODULES = (
    (69, "observed_nmi_clock_poll_world_and_pass_movement", "check_observed_nmi_clock_poll_world_and_pass_movement_original"),
    (70, "keeper_event_tail_recovery_and_control", "check_keeper_event_tail_recovery_and_control_original"),
    (71, "direct_keeper_menu_area_dribble_and_special_flight", "check_direct_keeper_menu_area_dribble_and_special_flight_original"),
)


class ParitySuites69To71ContractTest(unittest.TestCase):
    def test_module_metadata_and_distinct_suites(self) -> None:
        numbers = set()
        names = set()
        for expected_num, expected_name, mod_name in SUITE_MODULES:
            mod = importlib.import_module(mod_name)
            self.assertEqual(mod.SUITE_NUMBER, expected_num)
            self.assertEqual(mod.SUITE_NAME, expected_name)
            self.assertTrue(hasattr(mod, "run_suite"))
            self.assertTrue(hasattr(mod, "main"))
            numbers.add(mod.SUITE_NUMBER)
            names.add(mod.SUITE_NAME)
        self.assertEqual(numbers, {69, 70, 71})
        self.assertEqual(len(names), 3)

    def test_offline_mode_and_missing_private_inputs_skip_cleanly(self) -> None:
        with tempfile.TemporaryDirectory(prefix="cmj_test_69_71_") as tmp_dir:
            tmp = pathlib.Path(tmp_dir)
            empty_build = tmp / "no-build"
            empty_analysis = tmp / "no-analysis"
            fake_rom = tmp / "missing.nes"
            fake_pack = tmp / "missing.cmjpack"
            for expected_num, expected_name, mod_name in SUITE_MODULES:
                script = TOOLS_DIR / f"{mod_name}.py"
                self.assertTrue(script.is_file(), f"Missing {script}")

                # Direct Python API --offline
                mod = importlib.import_module(mod_name)
                rep = mod.run_suite(
                    build_dir=empty_build,
                    analysis_dir=empty_analysis,
                    rom_path=fake_rom,
                    pack_path=fake_pack,
                    offline=True,
                )
                self.assertEqual(rep["schema"], "captain.classic.parity_suite.v1")
                self.assertEqual(rep["suite"], expected_num)
                self.assertEqual(rep["name"], expected_name)
                self.assertEqual(rep["status"], "skipped")
                self.assertTrue(rep["ok"])
                self.assertTrue(rep["skipped"])
                self.assertIn("SKIPPED:", rep["summary"])

                # Subprocess CLI contract matching _run_optional_6502_script (--build-dir, --rom, --pack)
                proc = subprocess.run(
                    [
                        sys.executable,
                        str(script),
                        "--build-dir",
                        str(empty_build),
                        "--rom",
                        str(fake_rom),
                        "--pack",
                        str(fake_pack),
                        "--json",
                    ],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, f"{script.name} stderr:\n{proc.stderr}")
                payload = json.loads(proc.stdout)
                self.assertEqual(payload["schema"], "captain.classic.parity_suite.v1")
                self.assertEqual(payload["suite"], expected_num)
                self.assertEqual(payload["name"], expected_name)
                self.assertEqual(payload["status"], "skipped")
                self.assertTrue(payload["ok"])
                self.assertTrue(payload["skipped"])

                # Subprocess --offline --json contract
                proc_off = subprocess.run(
                    [sys.executable, str(script), "--offline", "--json"],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc_off.returncode, 0, f"{script.name} --offline stderr:\n{proc_off.stderr}")
                payload_off = json.loads(proc_off.stdout)
                self.assertEqual(payload_off["schema"], "captain.classic.parity_suite.v1")
                self.assertEqual(payload_off["suite"], expected_num)
                self.assertEqual(payload_off["status"], "skipped")
                self.assertTrue(payload_off["ok"])
                self.assertTrue(payload_off["skipped"])

    def test_cli_help_lists_expected_flags(self) -> None:
        for _, _, mod_name in SUITE_MODULES:
            script = TOOLS_DIR / f"{mod_name}.py"
            proc = subprocess.run(
                [sys.executable, str(script), "--help"],
                cwd=str(ROOT),
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0)
            for flag in ("--build-dir", "--analysis-dir", "--rom", "--pack", "--offline", "--json"):
                self.assertIn(flag, proc.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
