#!/usr/bin/env python3
"""Unit tests for Classic choreography preview exporter & host bridge CLI."""

from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

from tools import export_choreography_preview as ecp


REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent


class ClassicCinematicChoreographyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls._bin_tmp = tempfile.TemporaryDirectory(prefix="captain_choreo_test_bin_")
        cls.exe_path = ecp.compile_host_bridge_binary(
            pathlib.Path(cls._bin_tmp.name), repo_root=REPO_ROOT
        )

    @classmethod
    def tearDownClass(cls) -> None:
        cls._bin_tmp.cleanup()

    def test_default_zero_arg_cpp_suite_passes_zero_alloc(self) -> None:
        proc = subprocess.run(
            [str(self.exe_path)],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("[PASS] classic_choreo_host_bridge_tests", proc.stdout)
        self.assertIn("allocs=0", proc.stdout)

    def test_export_manifest_covers_all_contracts(self) -> None:
        proc = subprocess.run(
            [str(self.exe_path), "--export-manifest"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        data = json.loads(proc.stdout)
        ecp.validate_manifest_dict(data)

    def test_export_choreography_preview_deterministic_and_valid(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_choreo_out_a_") as dir_a, \
             tempfile.TemporaryDirectory(prefix="captain_choreo_out_b_") as dir_b:
            _, summary_a = ecp.run_export_and_verify(
                dir_a, exe_path=self.exe_path, repo_root=REPO_ROOT
            )
            _, summary_b = ecp.run_export_and_verify(
                dir_b, exe_path=self.exe_path, repo_root=REPO_ROOT
            )
            self.assertEqual(summary_a["exported_count"], 22)
            self.assertEqual(summary_a["files"], summary_b["files"])

            for fname in summary_a["files"] + ["manifest.json"]:
                bytes_a = (pathlib.Path(dir_a) / fname).read_bytes()
                bytes_b = (pathlib.Path(dir_b) / fname).read_bytes()
                self.assertEqual(bytes_a, bytes_b, f"Non-deterministic JSON in {fname}")

            # Check specific net-ripple and post-clang curves exercised in exported timelines.
            blow_data = json.loads(
                (pathlib.Path(dir_a) / "keeper_blow_away_net.json").read_text(encoding="utf-8")
            )
            self.assertGreater(blow_data["max_net_ripple_norm"], 0.05)

            post_data = json.loads(
                (pathlib.Path(dir_a) / "keeper_post_ricochet.json").read_text(encoding="utf-8")
            )
            self.assertGreater(post_data["max_post_clang_disp"], 0.05)

    def test_rejects_repo_internal_and_invalid_out_dirs(self) -> None:
        for bad_dir in (".", "engine/tests/forbidden_export_dir"):
            proc = subprocess.run(
                [
                    sys.executable,
                    str(REPO_ROOT / "tools" / "export_choreography_preview.py"),
                    "--exe",
                    str(self.exe_path),
                    "--out-dir",
                    bad_dir,
                ],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("Refusing repo-internal", proc.stderr)
            self.assertFalse((REPO_ROOT / "engine" / "tests" / "forbidden_export_dir").exists())

        with tempfile.TemporaryDirectory(prefix="captain_choreo_file_dir_") as d:
            file_path = pathlib.Path(d) / "not_a_dir.txt"
            file_path.write_text("x", encoding="utf-8")
            with self.assertRaises(ValueError):
                ecp.validate_out_dir_outside_repo(str(file_path), repo_root=REPO_ROOT)

    def test_validator_rejects_corrupt_timeline(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_choreo_corrupt_") as tmp_dir:
            ecp.run_export_and_verify(
                tmp_dir, exe_path=self.exe_path, repo_root=REPO_ROOT
            )
            bad_file = pathlib.Path(tmp_dir) / "shot_tiger.json"
            payload = json.loads(bad_file.read_text(encoding="utf-8"))
            payload["seek_roundtrip_digest"] = "0000000000000000"
            bad_file.write_text(json.dumps(payload), encoding="utf-8")
            with self.assertRaises(ValueError):
                ecp.validate_exported_choreography_dir(pathlib.Path(tmp_dir))


if __name__ == "__main__":
    unittest.main()
