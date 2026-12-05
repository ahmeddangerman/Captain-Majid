#!/usr/bin/env python3
"""Offline Creator Studio, mod-kit roundtrip & Arabic dub readiness integrity verification."""

from __future__ import annotations

import argparse
import csv
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import classic_mod_validator as validator  # noqa: E402

SKIP_QT = False


def _detect_editor_python() -> Path | None:
    candidates = (
        REPO_ROOT / "build" / "rebirth-editor-python" / "Scripts" / "python.exe",
        REPO_ROOT / "build" / "rebirth-editor-python" / "bin" / "python",
    )
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


class OfflineStudioIntegrityTests(unittest.TestCase):
    def test_starter_kit_manifest_bom_csvs_and_readiness_baseline(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        manifest_path = kit_dir / "manifest.json"
        dub_csv = studio.default_arabic_dub_template_csv_path(REPO_ROOT)
        review_csv = studio.default_arabic_moves_review_csv_path(REPO_ROOT)

        self.assertTrue(manifest_path.is_file())
        self.assertTrue(dub_csv.is_file())
        self.assertTrue(review_csv.is_file())

        manifest = studio.ModManifest.from_json(manifest_path.read_bytes())
        self.assertEqual(manifest.to_dict()["pack_id"], "example.classic.starter-kit")
        report = validator.validate_pack(kit_dir)
        self.assertTrue(report.get("valid"), f"Starter kit invalid: {report}")
        self.assertEqual(report.get("errors"), [])

        self.assertTrue(dub_csv.read_bytes().startswith(b"\xef\xbb\xbf"), "arabic_dub_template.csv missing UTF-8 BOM")
        self.assertTrue(
            review_csv.read_bytes().startswith(b"\xef\xbb\xbf"),
            "arabic_moves_and_ui_review.csv missing UTF-8 BOM",
        )

        readiness = studio.analyze_arabic_dub_readiness(repo_root=REPO_ROOT, require_files=True)
        self.assertTrue(readiness["ok"], readiness["formatted_report"])
        self.assertTrue(readiness["ready_for_export"])
        self.assertEqual(readiness["error_count"], 0)
        self.assertEqual(
            readiness["actors"],
            {"total": 63, "approved_custom": 0, "japanese_default": 63, "pending_review": 0},
        )
        self.assertEqual(
            readiness["moves_and_ui"],
            {"total": 60, "approved_custom": 0, "japanese_default": 0, "pending_review": 60},
        )
        self.assertEqual(
            readiness["totals"],
            {"total": 123, "approved_custom": 0, "japanese_default": 63, "pending_review": 60},
        )

    def test_headless_starter_kit_studio_roundtrip_and_dub_export(self) -> None:
        src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory(prefix="captain_studio_integrity_") as tmp:
            work = Path(tmp)
            kit_copy = work / "kit_copy"
            shutil.copytree(src_kit, kit_copy)

            bundle = studio.import_classic_mod_bundle(kit_copy)
            project = bundle["project"]
            audit = studio.run_studio_self_audit(project)
            self.assertTrue(audit["ok"], audit["formatted_report"])
            self.assertTrue(audit["validator_ready"])

            exported = work / "exported_pack"
            studio.export_classic_mod_pack(project, exported)
            val1 = validator.validate_pack(exported)
            self.assertTrue(val1.get("valid"), f"Exported pack invalid: {val1}")

            review_csv = kit_copy / "arabic_moves_and_ui_review.csv"
            dub_csv = kit_copy / "arabic_dub_template.csv"
            review_rows = studio.load_arabic_moves_and_ui_review_csv(review_csv)
            with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))

            for r in review_rows:
                if r["id"] == "move_drive_shot":
                    r["human_approved_arabic_dub"] = "التسديدة اللولبية المعتمدة"
                    break
            for d in dub_rows:
                if str(d.get("type_id", "")).strip() == "1":
                    d["human_arabic_dub"] = "الكابتن ماجد"
                    break

            studio.save_arabic_moves_and_ui_review_csv(review_rows, review_csv)
            with dub_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(dub_rows[0].keys()), lineterminator="\n")
                writer.writeheader()
                writer.writerows(dub_rows)

            updated_readiness = studio.analyze_arabic_dub_readiness(
                dub_template_path=dub_csv,
                review_csv_path=review_csv,
                require_files=True,
            )
            self.assertTrue(updated_readiness["ok"], updated_readiness["formatted_report"])
            self.assertEqual(updated_readiness["totals"]["approved_custom"], 2)
            self.assertEqual(updated_readiness["totals"]["japanese_default"], 62)
            self.assertEqual(updated_readiness["totals"]["pending_review"], 59)

            exp_report = studio.export_approved_arabic_dub_overrides(
                review_rows,
                exported,
                dub_template_rows=dub_rows,
            )
            self.assertEqual(exp_report["story_applied"], 1)
            self.assertEqual(exp_report["roster_applied"], 2)
            self.assertEqual(exp_report["applied_count"], 3)
            val2 = validator.validate_pack(exported)
            self.assertTrue(val2.get("valid"), f"Post-override exported pack invalid: {val2}")
            self.assertEqual(val2.get("errors"), [])

    def test_studio_and_csv_unit_suites_in_current_python(self) -> None:
        env = dict(os.environ)
        existing_pp = env.get("PYTHONPATH", "")
        env["PYTHONPATH"] = os.pathsep.join([str(REPO_ROOT), str(TOOLS_DIR)] + ([existing_pp] if existing_pp else []))
        cmd = [
            sys.executable,
            "-m",
            "unittest",
            "tools.test_arabic_review_csvs",
            "tools.test_classic_mod_kit",
            "tools.test_classic_mod_validator",
            "tools.test_classic_creator_studio",
            "tools.test_classic_scene_renderer",
        ]
        proc = subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=180,
        )
        self.assertEqual(
            proc.returncode,
            0,
            f"Studio unittest suite failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
        )

    def test_optional_offscreen_pyside6_studio_suite(self) -> None:
        if SKIP_QT:
            self.skipTest("Skipped offscreen PySide6 suite (--skip-qt)")
        editor_py = _detect_editor_python()
        if editor_py is None:
            self.skipTest("Optional build/rebirth-editor-python environment not present")

        env = dict(os.environ)
        env["QT_QPA_PLATFORM"] = "offscreen"
        existing_pp = env.get("PYTHONPATH", "")
        env["PYTHONPATH"] = os.pathsep.join([str(TOOLS_DIR), str(REPO_ROOT)] + ([existing_pp] if existing_pp else []))
        cmd = [
            str(editor_py),
            "-m",
            "unittest",
            "tools.test_classic_creator_studio",
            "tools.test_rebirth_editor",
        ]
        proc = subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=180,
        )
        self.assertEqual(
            proc.returncode,
            0,
            f"Offscreen PySide6 Studio suite failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
        )


def main(argv: list[str] | None = None) -> int:
    global SKIP_QT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=None,
        help="Optional build directory (accepted for verify_all_offline gate parity)",
    )
    parser.add_argument(
        "--skip-qt",
        action="store_true",
        help="Skip optional offscreen PySide6 Qt tests even if build/rebirth-editor-python exists",
    )
    args, remaining = parser.parse_known_args(argv)
    SKIP_QT = args.skip_qt
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(OfflineStudioIntegrityTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
