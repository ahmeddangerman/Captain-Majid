#!/usr/bin/env python3
"""Unit tests for classic_chiptune_sequencer_tests CLI and export_chiptune_preview_wavs.py."""

from __future__ import annotations

import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import export_chiptune_preview_wavs as exporter  # noqa: E402


class ClassicChiptuneSequencerToolTests(unittest.TestCase):
    _build_tmp: tempfile.TemporaryDirectory[str] | None = None
    _binary: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls._build_tmp = tempfile.TemporaryDirectory(prefix="chiptune-unit-bin-")
        cls._binary = exporter.compile_sequencer_tests(Path(cls._build_tmp.name))

    @classmethod
    def tearDownClass(cls) -> None:
        if cls._build_tmp is not None:
            cls._build_tmp.cleanup()
            cls._build_tmp = None

    def test_default_cpp_unit_suite_passes_zero_alloc(self) -> None:
        proc = subprocess.run(
            [str(self._binary)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=60,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("PASS", proc.stdout)
        self.assertIn("allocs=0", proc.stdout)

    def test_export_manifest_json_valid_and_complete(self) -> None:
        proc = subprocess.run(
            [str(self._binary), "--export-manifest"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=30,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        manifest = json.loads(proc.stdout)
        self.assertEqual(manifest["schema_version"], 1)
        self.assertEqual(manifest["sample_rate"], 44100)
        self.assertEqual(manifest["theme_count"], 12)
        self.assertEqual(manifest["sfx_count"], 16)
        self.assertEqual([t["id"] for t in manifest["themes"]], list(exporter.EXPECTED_THEMES))
        self.assertEqual(len(manifest["sfx_cues"]), 16)
        self.assertEqual(len(manifest["stage_director_arcs"]), 4)

    def test_deterministic_wav_export_and_peak_bounds(self) -> None:
        with tempfile.TemporaryDirectory(prefix="chiptune-wav-a-") as dir_a, \
             tempfile.TemporaryDirectory(prefix="chiptune-wav-b-") as dir_b:
            report_a = exporter.export_and_audit(dir_a, binary_path=self._binary)
            report_b = exporter.export_and_audit(dir_b, binary_path=self._binary)

            self.assertEqual(report_a["status"], "PASS")
            self.assertEqual(report_a["exported_file_count"], 18)
            self.assertEqual(report_a["unique_digest_count"], 18)

            files_a = {f["filename"]: f for f in report_a["files"]}
            files_b = {f["filename"]: f for f in report_b["files"]}
            self.assertEqual(files_a.keys(), files_b.keys())

            for name, meta_a in files_a.items():
                self.assertEqual(meta_a["fnv1a_64"], files_b[name]["fnv1a_64"])
                self.assertLessEqual(meta_a["peak_abs"], 32767)
                self.assertGreaterEqual(meta_a["rms"], 0.03)
                bytes_a = (Path(dir_a) / name).read_bytes()
                bytes_b = (Path(dir_b) / name).read_bytes()
                self.assertEqual(bytes_a, bytes_b)

                # Verify no -32768 sample exists in raw PCM payload
                samples = struct.unpack("<" + "h" * ((len(bytes_a) - 44) // 2), bytes_a[44:])
                self.assertTrue(all(abs(s) <= 32767 for s in samples))

    def test_atomic_missing_and_invalid_dir_rejection(self) -> None:
        with tempfile.TemporaryDirectory(prefix="chiptune-neg-") as tmp_dir:
            tmp_path = Path(tmp_dir)
            missing_dir = tmp_path / "does_not_exist"
            proc_missing = subprocess.run(
                [str(self._binary), "--export-wav-dir", str(missing_dir)],
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=30,
            )
            self.assertNotEqual(proc_missing.returncode, 0)
            self.assertFalse(missing_dir.exists())

            regular_file = tmp_path / "not_a_dir.txt"
            regular_file.write_text("sentinel", encoding="utf-8")
            proc_file = subprocess.run(
                [str(self._binary), "--export-wav-dir", str(regular_file)],
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=30,
            )
            self.assertNotEqual(proc_file.returncode, 0)
            self.assertEqual(regular_file.read_text(encoding="utf-8"), "sentinel")

            proc_bad_flag = subprocess.run(
                [str(self._binary), "--unknown-flag"],
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=30,
            )
            self.assertNotEqual(proc_bad_flag.returncode, 0)

            # Exporter rejects empty path, file path, and any path inside Git checkout atomically
            with self.assertRaises(ValueError):
                exporter.validate_out_dir("")
            with self.assertRaises(ValueError):
                exporter.validate_out_dir(str(regular_file))
            repo_sub = exporter.REPO_ROOT / "tmp_forbidden_wav_out"
            with self.assertRaises(ValueError):
                exporter.validate_out_dir(str(repo_sub))
            self.assertFalse(repo_sub.exists())

    def test_exporter_cli_invocation_end_to_end(self) -> None:
        with tempfile.TemporaryDirectory(prefix="chiptune-cli-wav-") as out_dir:
            proc = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(TOOLS_DIR / "export_chiptune_preview_wavs.py"),
                    "--out-dir",
                    out_dir,
                    "--binary",
                    str(self._binary),
                ],
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=60,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            payload = json.loads(proc.stdout)
            self.assertEqual(payload["status"], "PASS")
            self.assertEqual(payload["exported_file_count"], 18)

            # Rejects repo-internal --out-dir via CLI too
            bad_proc = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(TOOLS_DIR / "export_chiptune_preview_wavs.py"),
                    "--out-dir",
                    str(exporter.REPO_ROOT / "forbidden_wavs"),
                    "--binary",
                    str(self._binary),
                ],
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=30,
            )
            self.assertNotEqual(bad_proc.returncode, 0)
            self.assertFalse((exporter.REPO_ROOT / "forbidden_wavs").exists())


if __name__ == "__main__":
    unittest.main()
