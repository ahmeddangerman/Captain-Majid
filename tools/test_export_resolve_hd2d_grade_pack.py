"""Tests for the batch DaVinci Resolve HD-2D grade pack exporter (stdlib only, offline)."""
from __future__ import annotations

import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from tools import export_resolve_hd2d_grade_pack as pack  # noqa: E402
from tools import resolve_hd2d_look_bridge as bridge  # noqa: E402

PRESETS = tuple(bridge.LOOK_BUNDLE_PRESET_ORDER)


def _run(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = pack.main(argv)
    return code, out.getvalue(), err.getvalue()


class GradePackTests(unittest.TestCase):
    def test_default_output_is_outside_the_repo(self):
        self.assertEqual(pack.DEFAULT_OUTPUT_DIR.name, "resolve_hd2d_grades")
        self.assertEqual(pack.DEFAULT_OUTPUT_DIR.parent.name, "Captain-Majid-analysis")
        self.assertFalse(pack._is_within(pack.DEFAULT_OUTPUT_DIR, REPO))

    def test_exports_cdl_cc_and_readme_for_every_named_preset(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "grades"
            result = pack.export_grade_pack(out)
            names = sorted(p.name for p in out.iterdir())
            expected = sorted([pack.README_NAME] + [f"{n}{s}" for n in PRESETS for s in (".cdl", ".cc")])
            self.assertEqual(names, expected)
            self.assertEqual(result["presets"], list(PRESETS))
            for name in PRESETS:
                cdl = bridge.parse_cdl_xml((out / f"{name}.cdl").read_text(encoding="utf-8"))
                cc = bridge.parse_cdl_xml((out / f"{name}.cc").read_text(encoding="utf-8"))
                self.assertEqual(cdl["id"], cc["id"])
                self.assertEqual(cdl["slope"], cc["slope"])
                self.assertEqual(cdl["offset"], cc["offset"])
                self.assertEqual(cdl["saturation"], cc["saturation"])
                self.assertIn("<ColorDecisionList", (out / f"{name}.cdl").read_text(encoding="utf-8"))
                self.assertIn("<ColorCorrection", (out / f"{name}.cc").read_text(encoding="utf-8"))
                self.assertNotIn("<ColorDecisionList", (out / f"{name}.cc").read_text(encoding="utf-8"))
            readme = (out / pack.README_NAME).read_text(encoding="utf-8")
            for name in PRESETS:
                self.assertIn(name, readme)
            self.assertIn("DaVinci Resolve", readme)

    def test_cdl_values_match_bridge_conversion(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "g"
            pack.export_grade_pack(out, presets=["tsubasa_hd2d_rain_derby"])
            parsed = bridge.parse_cdl_xml((out / "tsubasa_hd2d_rain_derby.cdl").read_text(encoding="utf-8"))
            expected = bridge.bundle_to_cdl(bridge.preset_bundle("tsubasa_hd2d_rain_derby"))
            self.assertEqual(parsed["slope"], expected["slope"])
            self.assertEqual(parsed["offset"], expected["offset"])
            self.assertAlmostEqual(parsed["saturation"], expected["saturation"], places=6)

    def test_verify_roundtrip_passes_for_all_presets(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = pack.export_grade_pack(Path(tmp) / "g", verify=True)
            self.assertEqual([r["preset"] for r in result["roundtrip"]], list(PRESETS))
            for row in result["roundtrip"]:
                self.assertLessEqual(row["max_error"], pack.ROUNDTRIP_TOLERANCE)

    def test_verify_roundtrip_detects_a_tampered_file_before_writing(self):
        files = pack.build_pack(["tsubasa_hd2d_noon"])
        files["tsubasa_hd2d_noon.cdl"] = files["tsubasa_hd2d_noon.cdl"].replace(
            "<Saturation>", "<Saturation>1", 1)  # e.g. 1.0xxxxx -> 11.0xxxxx (out of range / drift)
        with self.assertRaises(pack.GradePackError):
            pack.verify_roundtrip(["tsubasa_hd2d_noon"], files)

    def test_include_lookdev_adds_lookdev_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "g"
            pack.export_grade_pack(out, presets=["classic_flat"], include_lookdev=True)
            data = json.loads((out / "classic_flat.lookdev.json").read_text(encoding="utf-8"))
            self.assertEqual(data["schema"], bridge.LOOKDEV_SCHEMA)

    def test_refuses_output_inside_repo_and_writes_nothing(self):
        target = REPO / "tools" / "_never_written_grade_pack"
        with self.assertRaises(pack.GradePackError):
            pack.export_grade_pack(target)
        self.assertFalse(target.exists())
        code, _out, err = _run(["--output-dir", str(REPO / "_grades_in_repo")])
        self.assertEqual(code, 2)
        self.assertIn("Git repository", err)
        self.assertFalse((REPO / "_grades_in_repo").exists())

    def test_refuses_to_overwrite_without_force_and_is_atomic(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "g"
            pack.export_grade_pack(out)
            before = {p.name: p.read_bytes() for p in out.iterdir()}
            (out / "classic_flat.cdl").write_text("sentinel", encoding="utf-8")
            with self.assertRaises(pack.GradePackError):
                pack.export_grade_pack(out)
            self.assertEqual((out / "classic_flat.cdl").read_text(encoding="utf-8"), "sentinel")
            pack.export_grade_pack(out, force=True)
            self.assertEqual({p.name: p.read_bytes() for p in out.iterdir()}, before)

    def test_refuses_symlinked_output_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            real = root / "real"
            real.mkdir()
            link = root / "link"
            try:
                os.symlink(real, link, target_is_directory=True)
            except (OSError, NotImplementedError):
                self.skipTest("symlink creation not permitted")
            with self.assertRaises(pack.GradePackError):
                pack.export_grade_pack(link / "g")
            self.assertEqual(list(real.iterdir()), [])

    def test_refuses_output_path_that_is_a_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "afile"
            f.write_text("x", encoding="utf-8")
            with self.assertRaises(pack.GradePackError):
                pack.export_grade_pack(f)

    def test_unknown_preset_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(pack.GradePackError):
                pack.export_grade_pack(Path(tmp) / "g", presets=["nope"])
            self.assertFalse((Path(tmp) / "g").exists())

    def test_no_temp_files_or_private_extensions_left_behind(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "g"
            pack.export_grade_pack(out, include_lookdev=True)
            for p in out.iterdir():
                self.assertFalse(p.name.startswith(".ct2look-"), p.name)
                self.assertFalse(pack.validator.forbidden_extension(p.name), p.name)
                self.assertFalse(pack.validator.is_link(p), p.name)

    def test_cli_exports_verifies_and_reports_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "cli"
            code, stdout, err = _run(["--output-dir", str(out), "--verify-roundtrip", "--preset", "classic_flat",
                                      "--preset", "tsubasa_hd2d_noon"])
            self.assertEqual(code, 0, err)
            report = json.loads(stdout)
            self.assertEqual(report["presets"], ["classic_flat", "tsubasa_hd2d_noon"])
            self.assertEqual(len(report["roundtrip"]), 2)
            self.assertTrue((out / "classic_flat.cdl").is_file())
            self.assertFalse((out / "tsubasa_hd2d_rain_derby.cdl").exists())
            code2, _o, err2 = _run(["--output-dir", str(out), "--preset", "classic_flat"])
            self.assertEqual(code2, 2)
            self.assertIn("--force", err2)

    def test_pack_content_is_deterministic(self):
        self.assertEqual(pack.build_pack(PRESETS), pack.build_pack(PRESETS))


if __name__ == "__main__":
    unittest.main(verbosity=2)
