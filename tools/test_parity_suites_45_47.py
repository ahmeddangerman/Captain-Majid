#!/usr/bin/env python3
"""Offline unit tests for 6502 parity Suites 45, 46, and 47.

Verifies `--offline` handling, absent private ROM/analysis/pack/build-dir
`SKIPPED:` exit-0 fallback, CLI argument parsing, and JSON/text report schemas.
"""

from __future__ import annotations

import contextlib
import importlib
import io
import json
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


SUITES = (
    (45, "classic_opening_cost_catalog_and_wait_rng", "tools.check_classic_opening_cost_catalog_and_wait_rng_original"),
    (46, "direct_keeper_prep_shot_lab_and_reentry", "tools.check_direct_keeper_prep_shot_lab_and_reentry_original"),
    (47, "field_encounter_driver_pass_defense_and_field_lab", "tools.check_field_encounter_driver_pass_defense_and_field_lab_original"),
)


def _assert_skipped_report(testcase: unittest.TestCase, data: dict, suite_num: int, suite_name: str) -> None:
    testcase.assertEqual(data.get("schema"), "captain.classic.parity_suite.v1")
    testcase.assertEqual(data.get("suite"), suite_num)
    testcase.assertEqual(data.get("name"), suite_name)
    testcase.assertEqual(data.get("status"), "skipped")
    testcase.assertIs(data.get("ok"), True)
    testcase.assertIs(data.get("skipped"), True)
    testcase.assertIsInstance(data.get("elapsed_sec"), (int, float))
    testcase.assertEqual(data.get("checks"), [])
    reason = data.get("reason", "")
    summary = data.get("summary", "")
    testcase.assertTrue(isinstance(reason, str) and reason.startswith("SKIPPED:"), reason)
    testcase.assertTrue(isinstance(summary, str) and summary.startswith("SKIPPED:"), summary)


class ParitySuites45To47OfflineTests(unittest.TestCase):
    def test_offline_flag_text_and_json_via_subprocess(self) -> None:
        for suite_num, suite_name, module_name in SUITES:
            mod = importlib.import_module(module_name)
            script = pathlib.Path(mod.__file__).resolve()
            with self.subTest(suite=suite_num, mode="text"):
                proc = subprocess.run(
                    [sys.executable, str(script), "--offline"],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, proc.stderr)
                lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
                self.assertEqual(len(lines), 1, proc.stdout)
                self.assertTrue(lines[0].startswith("SKIPPED:"), proc.stdout)

            with self.subTest(suite=suite_num, mode="json"):
                proc = subprocess.run(
                    [sys.executable, str(script), "--offline", "--json"],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, proc.stderr)
                data = json.loads(proc.stdout)
                _assert_skipped_report(self, data, suite_num, suite_name)

    def test_missing_analysis_dir_exits_zero_with_skipped(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            missing_analysis = pathlib.Path(tmp) / "no-such-analysis"
            empty_build = pathlib.Path(tmp) / "empty-build"
            empty_build.mkdir()
            for suite_num, suite_name, module_name in SUITES:
                mod = importlib.import_module(module_name)
                script = pathlib.Path(mod.__file__).resolve()
                with self.subTest(suite=suite_num, check="missing_analysis_text"):
                    proc = subprocess.run(
                        [
                            sys.executable,
                            str(script),
                            "--analysis-dir",
                            str(missing_analysis),
                            "--build-dir",
                            str(empty_build),
                        ],
                        cwd=str(REPO_ROOT),
                        capture_output=True,
                        text=True,
                        encoding="utf-8",
                        timeout=30,
                    )
                    self.assertEqual(proc.returncode, 0, proc.stderr)
                    self.assertTrue(proc.stdout.strip().startswith("SKIPPED:"), proc.stdout)

                with self.subTest(suite=suite_num, check="missing_analysis_json"):
                    proc = subprocess.run(
                        [
                            sys.executable,
                            str(script),
                            "--analysis-dir",
                            str(missing_analysis),
                            "--build-dir",
                            str(empty_build),
                            "--json",
                        ],
                        cwd=str(REPO_ROOT),
                        capture_output=True,
                        text=True,
                        encoding="utf-8",
                        timeout=30,
                    )
                    self.assertEqual(proc.returncode, 0, proc.stderr)
                    data = json.loads(proc.stdout)
                    _assert_skipped_report(self, data, suite_num, suite_name)

    def test_missing_rom_pack_or_build_binaries_skip_cleanly(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            fake_rom = root / "missing.nes"
            fake_pack = root / "missing.cmjpack"
            empty_build = root / "empty-build"
            empty_build.mkdir()

            present_rom = root / "present.nes"
            present_rom.write_bytes(b"NES\x1a" + b"\x00" * 16)
            present_pack = root / "present.cmjpack"
            present_pack.write_bytes(b"CMJP")

            for suite_num, suite_name, module_name in SUITES:
                mod = importlib.import_module(module_name)
                # Case 1: missing ROM
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    rc = mod.main([
                        "--rom", str(fake_rom),
                        "--pack", str(present_pack),
                        "--build-dir", str(empty_build),
                        "--json",
                    ])
                self.assertEqual(rc, 0)
                _assert_skipped_report(self, json.loads(out.getvalue()), suite_num, suite_name)

                # Case 2: ROM & pack present, build directory empty (no compiled CLIs)
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    rc = mod.main([
                        "--rom", str(present_rom),
                        "--pack", str(present_pack),
                        "--build-dir", str(empty_build),
                        "--json",
                    ])
                self.assertEqual(rc, 0)
                _assert_skipped_report(self, json.loads(out.getvalue()), suite_num, suite_name)

    def test_pass_and_fail_json_and_text_contract(self) -> None:
        for suite_num, suite_name, module_name in SUITES:
            mod = importlib.import_module(module_name)
            self.assertEqual(mod.SUITE_NUMBER, suite_num)
            self.assertEqual(mod.SUITE_NAME, suite_name)

            synthetic_pass = {
                "schema": "captain.classic.parity_suite.v1",
                "suite": suite_num,
                "name": suite_name,
                "status": "pass",
                "ok": True,
                "skipped": False,
                "elapsed_sec": 0.123,
                "checks": [
                    {"id": f"c{idx}", "status": "pass", "summary": f"mock check {idx}", "cases": idx * 10}
                    for idx in range(1, 5)
                ],
                "summary": f"PASS: synthetic suite {suite_num} verified in 0.12s",
            }

            with mock.patch.object(mod, "run_suite", return_value=synthetic_pass):
                out_json = io.StringIO()
                with contextlib.redirect_stdout(out_json):
                    rc = mod.main(["--json"])
                self.assertEqual(rc, 0)
                report = json.loads(out_json.getvalue())
                self.assertEqual(report["schema"], "captain.classic.parity_suite.v1")
                self.assertEqual(report["suite"], suite_num)
                self.assertEqual(report["name"], suite_name)
                self.assertEqual(report["status"], "pass")
                self.assertIs(report["ok"], True)
                self.assertIs(report["skipped"], False)
                self.assertEqual(len(report["checks"]), 4)
                for chk in report["checks"]:
                    self.assertEqual(chk["status"], "pass")
                    self.assertIsInstance(chk["cases"], int)
                    self.assertTrue(chk["summary"])
                self.assertTrue(report["summary"].startswith("PASS:"), report["summary"])

                out_text = io.StringIO()
                with contextlib.redirect_stdout(out_text):
                    rc_text = mod.main([])
                self.assertEqual(rc_text, 0)
                text_lines = out_text.getvalue().splitlines()
                self.assertTrue(any(ln.startswith("[1/4]") for ln in text_lines))
                self.assertTrue(any(ln.startswith("[4/4]") for ln in text_lines))
                self.assertTrue(text_lines[-1].startswith("PASS:"), text_lines)

            with mock.patch.object(mod, "run_suite", side_effect=RuntimeError("synthetic mismatch")):
                out_fail = io.StringIO()
                with contextlib.redirect_stdout(out_fail):
                    rc_fail = mod.main(["--json"])
                self.assertEqual(rc_fail, 1)
                fail_report = json.loads(out_fail.getvalue())
                self.assertEqual(fail_report["schema"], "captain.classic.parity_suite.v1")
                self.assertEqual(fail_report["suite"], suite_num)
                self.assertEqual(fail_report["status"], "fail")
                self.assertIs(fail_report["ok"], False)
                self.assertIs(fail_report["skipped"], False)
                self.assertIn("synthetic mismatch", fail_report["summary"])

                err_text = io.StringIO()
                with contextlib.redirect_stderr(err_text):
                    rc_fail_text = mod.main([])
                self.assertEqual(rc_fail_text, 1)
                self.assertIn("FAIL: synthetic mismatch", err_text.getvalue())


if __name__ == "__main__":
    unittest.main()
