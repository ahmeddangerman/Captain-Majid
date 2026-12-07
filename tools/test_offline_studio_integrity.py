#!/usr/bin/env python3
"""Offline Creator Studio, mod-kit roundtrip & Arabic dub readiness integrity verification."""

from __future__ import annotations

import argparse
import copy
import csv
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import wave
import zipfile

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


def _blank_temp_human_dubs(kit_dir: Path) -> tuple[Path, Path]:
    """Reset optional human dub columns in a temporary kit copy for deterministic baseline checks."""
    dub_csv = kit_dir / "arabic_dub_template.csv"
    if dub_csv.is_file():
        with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = list(csv.DictReader(fh))
        for row in dub_rows:
            row["human_arabic_dub"] = ""
        studio.save_arabic_dub_template_csv(dub_rows, dub_csv, create_backup=False)
    rev_csv = kit_dir / "arabic_moves_and_ui_review.csv"
    if rev_csv.is_file():
        rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
        for row in rev_rows:
            row["human_approved_arabic_dub"] = ""
        studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv, create_backup=False)
    return dub_csv, rev_csv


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

        with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = list(csv.DictReader(fh))
        self.assertEqual([int(r["type_id"]) for r in dub_rows], list(range(1, 64)))
        for row in dub_rows:
            self.assertTrue(row["english"].strip())
            self.assertTrue(row["japanese"].strip())
            self.assertTrue(row["current_arabic_default"].strip())
        by_id = {int(r["type_id"]): r for r in dub_rows}
        self.assertEqual(by_id[1]["current_arabic_default"], "تسوباسا أوزورا")
        self.assertEqual(by_id[32]["current_arabic_default"], "جون ميسوغي")

        readiness = studio.analyze_arabic_dub_readiness(repo_root=REPO_ROOT, require_files=True)
        self.assertTrue(readiness["ok"], readiness["formatted_report"])
        self.assertTrue(readiness["ready_for_export"])
        self.assertEqual(readiness["error_count"], 0)
        actors_approved = readiness["actors"]["approved_custom"]
        moves_approved = readiness["moves_and_ui"]["approved_custom"]
        self.assertEqual(readiness["actors"]["total"], 63)
        self.assertGreaterEqual(actors_approved, 0)
        self.assertLessEqual(actors_approved, 63)
        self.assertEqual(
            readiness["actors"],
            {"total": 63, "approved_custom": actors_approved, "japanese_default": 63 - actors_approved, "pending_review": 0},
        )
        self.assertEqual(readiness["moves_and_ui"]["total"], 60)
        self.assertGreaterEqual(moves_approved, 0)
        self.assertLessEqual(moves_approved, 60)
        self.assertEqual(
            readiness["moves_and_ui"],
            {"total": 60, "approved_custom": moves_approved, "japanese_default": 0, "pending_review": 60 - moves_approved},
        )
        self.assertEqual(
            readiness["totals"],
            {
                "total": 123,
                "approved_custom": actors_approved + moves_approved,
                "japanese_default": 63 - actors_approved,
                "pending_review": 60 - moves_approved,
            },
        )

        # Verify exact 0-custom baseline against an isolated synthetic blank CSV copy.
        with tempfile.TemporaryDirectory(prefix="captain_studio_blank_dub_") as tmp:
            blank_dir = Path(tmp) / "blank_kit"
            blank_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(dub_csv, blank_dir / dub_csv.name)
            shutil.copy2(review_csv, blank_dir / review_csv.name)
            blank_dub, blank_rev = _blank_temp_human_dubs(blank_dir)
            blank_readiness = studio.analyze_arabic_dub_readiness(
                dub_template_path=blank_dub,
                review_csv_path=blank_rev,
                require_files=True,
            )
            self.assertTrue(blank_readiness["ok"], blank_readiness["formatted_report"])
            self.assertEqual(
                blank_readiness["actors"],
                {"total": 63, "approved_custom": 0, "japanese_default": 63, "pending_review": 0},
            )
            self.assertEqual(
                blank_readiness["moves_and_ui"],
                {"total": 60, "approved_custom": 0, "japanese_default": 0, "pending_review": 60},
            )
            self.assertEqual(
                blank_readiness["totals"],
                {"total": 123, "approved_custom": 0, "japanese_default": 63, "pending_review": 60},
            )

    def test_headless_starter_kit_studio_roundtrip_and_dub_export(self) -> None:
        src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory(prefix="captain_studio_integrity_") as tmp:
            work = Path(tmp)
            kit_copy = work / "kit_copy"
            shutil.copytree(src_kit, kit_copy)
            _blank_temp_human_dubs(kit_copy)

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
            timeout=1800,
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
            timeout=1800,
        )
        self.assertEqual(
            proc.returncode,
            0,
            f"Offscreen PySide6 Studio suite failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
        )

    def test_template_gallery_rolling_backups_diff_and_shareable_export(self) -> None:
        self.assertGreaterEqual(len(studio.CLASSIC_MOD_TEMPLATE_PRESETS), 3)
        with tempfile.TemporaryDirectory(prefix="captain_b37_b39_integrity_") as tmp:
            work = Path(tmp)
            created_dirs: dict[str, Path] = {}
            for preset_id in studio.CLASSIC_MOD_TEMPLATE_PRESETS:
                with self.subTest(preset=preset_id):
                    dest = work / f"tpl_{preset_id}"
                    studio.create_mod_kit_from_template(preset_id, dest)
                    rep = validator.validate_pack(dest)
                    self.assertTrue(rep.get("valid"), f"Template {preset_id} failed validation: {rep}")
                    self.assertEqual(rep.get("errors"), [])
                    created_dirs[preset_id] = dest

            # Rolling .studio_backups/ & UTF-8-BOM restore on a template pack
            target_dir = created_dirs.get("classic_arabic_dub_kit", next(iter(created_dirs.values())))
            tpl_review = target_dir / "arabic_moves_and_ui_review.csv"
            orig_bytes = tpl_review.read_bytes()
            rows = studio.load_arabic_moves_and_ui_review_csv(tpl_review)
            rows[0]["human_approved_arabic_dub"] = "عبارة اختبارية أولى"
            studio.save_arabic_moves_and_ui_review_csv(rows, tpl_review)
            rows[0]["human_approved_arabic_dub"] = "عبارة اختبارية ثانية"
            studio.save_arabic_moves_and_ui_review_csv(rows, tpl_review)

            backups = studio.list_studio_backups(tpl_review)
            self.assertGreaterEqual(len(backups), 2)
            oldest_backup = backups[-1]["path"]
            studio.restore_studio_backup(tpl_review, oldest_backup)
            self.assertEqual(tpl_review.read_bytes(), orig_bytes)
            self.assertTrue(tpl_review.read_bytes().startswith(b"\xef\xbb\xbf"))
            self.assertTrue(validator.validate_pack(target_dir).get("valid"))

            # Baseline diff + folder/.zip shareable export excluding .studio_backups/
            src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
            mod_work = work / "mod_work"
            shutil.copytree(src_kit, mod_work)
            rev_csv = mod_work / "arabic_moves_and_ui_review.csv"
            dub_csv = mod_work / "arabic_dub_template.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            for r in rev_rows:
                if r["id"] == "move_drive_shot":
                    r["human_approved_arabic_dub"] = "التسديدة اللولبية المعتمدة"
                    break
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv)
            with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            studio.export_approved_arabic_dub_overrides(rev_rows, mod_work, dub_template_rows=dub_rows)

            self.assertTrue((mod_work / ".studio_backups").is_dir())
            diff = studio.summarize_mod_changes_vs_baseline(mod_work, src_kit)
            self.assertTrue(diff["has_changes"])
            self.assertGreaterEqual(len(diff["modified_files"]), 1)
            self.assertFalse(any(".studio_backups" in p for p in diff["added_files"] + diff["modified_files"]))

            share_folder = work / "share_folder"
            studio.export_shareable_mod_package(mod_work, share_folder, format="folder")
            self.assertTrue((share_folder / "SHA256SUMS.txt").is_file())
            self.assertFalse((share_folder / ".studio_backups").exists())
            folder_rep = validator.validate_pack(share_folder)
            self.assertTrue(folder_rep.get("valid"), f"Shareable folder invalid: {folder_rep}")
            self.assertEqual(folder_rep.get("errors"), [])

            share_zip = work / "share_mod.zip"
            studio.export_shareable_mod_package(mod_work, share_zip, format="zip")
            self.assertTrue(share_zip.is_file())
            with zipfile.ZipFile(share_zip, "r") as zf:
                names = set(zf.namelist())
                self.assertIn("manifest.json", names)
                self.assertIn("SHA256SUMS.txt", names)
                self.assertFalse(any(".studio_backups" in n for n in names))
                self.assertTrue(zf.read("arabic_dub_template.csv").startswith(b"\xef\xbb\xbf"))
                self.assertTrue(zf.read("arabic_moves_and_ui_review.csv").startswith(b"\xef\xbb\xbf"))

            # Block 41: safe shareable folder & .zip import + Zip-Slip + SHA256SUMS tamper rejection
            imported_from_folder = work / "imported_from_folder"
            rep_folder = studio.import_shareable_mod_package(share_folder, imported_from_folder)
            self.assertTrue(rep_folder["sha256_verified"])
            self.assertTrue(rep_folder["validator_report"]["valid"])
            self.assertTrue(rep_folder["readiness"]["ok"])

            imported_from_zip = work / "imported_from_zip"
            rep_zip = studio.import_shareable_mod_package(share_zip, imported_from_zip)
            self.assertTrue(rep_zip["sha256_verified"])
            self.assertTrue(rep_zip["validator_report"]["valid"])
            self.assertTrue(rep_zip["readiness"]["ok"])

            evil_zip = work / "zip_slip.zip"
            with zipfile.ZipFile(evil_zip, "w") as zf:
                zf.writestr("../escape.txt", "pwned")
            with self.assertRaises(studio.ValidationError):
                studio.import_shareable_mod_package(evil_zip, work / "evil_dest")
            self.assertFalse((work / "escape.txt").exists())
            self.assertFalse((work / "evil_dest").exists())

            tampered_folder = work / "tampered_folder"
            shutil.copytree(share_folder, tampered_folder)
            (tampered_folder / "README.md").write_text("# Tampered\n", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.import_shareable_mod_package(tampered_folder, work / "tampered_dest")
            self.assertFalse((work / "tampered_dest").exists())

    def test_block43_batch_sync_and_asset_health_checks(self) -> None:
        src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory(prefix="captain_b43_integrity_") as tmp:
            work = Path(tmp)
            mod_dir = work / "batch_sync_kit"
            shutil.copytree(src_kit, mod_dir)
            _blank_temp_human_dubs(mod_dir)

            rev_csv = mod_dir / "arabic_moves_and_ui_review.csv"
            dub_csv = mod_dir / "arabic_dub_template.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            for r in rev_rows:
                if r["id"] == "move_drive_shot":
                    r["human_approved_arabic_dub"] = "تسديدة القيادة المجمعة"
                    break
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv)

            with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            for d in dub_rows:
                if str(d.get("type_id", "")).strip() == "1":
                    d["human_arabic_dub"] = "الكابتن ماجد المجمع"
                    break
            with dub_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(dub_rows[0].keys()), lineterminator="\n")
                writer.writeheader()
                writer.writerows(dub_rows)

            preview_rep = studio.preview_and_apply_arabic_dub_batch_sync(mod_dir, apply=False)
            self.assertTrue(preview_rep["ok"])
            self.assertEqual(preview_rep["preview_count"], 2)
            self.assertIsNone(preview_rep["override_report"])

            apply_rep = studio.preview_and_apply_arabic_dub_batch_sync(mod_dir, apply=True, create_backup=True)
            self.assertTrue(apply_rep["ok"])
            self.assertEqual(apply_rep["preview_count"], 2)
            self.assertTrue(apply_rep["validator_report"]["valid"])
            self.assertGreaterEqual(apply_rep["override_report"]["story_applied"], 1)
            self.assertGreaterEqual(apply_rep["override_report"]["roster_applied"], 2)
            self.assertTrue((mod_dir / ".studio_backups").is_dir())
            self.assertTrue(validator.validate_pack(mod_dir).get("valid"))

            # Portrait / sprite asset health check: valid template vs corrupt PNG
            story_tpl = work / "story_tpl"
            studio.create_mod_kit_from_template("custom_cutscene_story_kit", story_tpl)
            proj = studio.StudioProject.from_json((story_tpl / "creator_project.json").read_bytes())
            healthy = studio.analyze_mod_asset_health(proj, story_tpl, pack_dir=story_tpl)
            self.assertTrue(healthy["ok"], healthy["summary"])
            self.assertEqual(healthy["error_count"], 0)
            self.assertGreater(healthy["checked_images"], 0)

            png_files = sorted((story_tpl / "assets" / "portraits").rglob("*.png"))
            self.assertTrue(png_files, "Expected portrait PNGs in custom_cutscene_story_kit/assets/portraits")
            png_files[0].write_bytes(b"NOT_A_VALID_PNG_HEADER")
            corrupt = studio.analyze_mod_asset_health(proj, story_tpl, pack_dir=story_tpl)
            self.assertFalse(corrupt["ok"])
            self.assertGreaterEqual(corrupt["error_count"], 1)
            self.assertTrue(any(f.get("code") == "ASSET_CORRUPT_PNG" for f in corrupt["findings"]))

    def test_block45_audio_pack_manager_and_validation(self) -> None:
        buf = io.BytesIO()
        with wave.open(buf, "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(22050)
            wf.writeframes(b"\x00\x10\x00\xf0" * 200)
        wav_bytes = buf.getvalue()

        meta = studio.inspect_wav_metadata(wav_bytes)
        self.assertTrue(meta["valid"])
        self.assertEqual(meta["comptype"], "NONE")
        self.assertEqual(meta["channels"], 1)
        self.assertEqual(meta["bits_per_sample"], 16)
        self.assertEqual(meta["sample_rate"], 22050)
        self.assertEqual(meta["frame_count"], 400)

        with self.assertRaises(studio.ValidationError):
            studio.inspect_wav_metadata(b"NOT_A_RIFF_WAVE_FILE")

        with tempfile.TemporaryDirectory(prefix="captain_b45_audio_") as tmp:
            work = Path(tmp)
            audio_dir = work / "audio_pack"
            res1 = studio.assign_audio_event_wav(
                audio_dir,
                "text_typewriter_blip",
                wav_bytes,
                target_rel_path="blip_custom.wav",
            )
            self.assertTrue(res1["ok"])
            self.assertTrue((audio_dir / "blip_custom.wav").is_file())

            res2 = studio.assign_audio_event_wav(
                audio_dir,
                "crowd_goal_cheer",
                wav_bytes,
                gain_db=-1.5,
            )
            self.assertTrue(res2["ok"])
            self.assertIsNotNone(res2["backup_path"])
            manifest_path = audio_dir / "audio_manifest.json"
            self.assertGreaterEqual(len(studio.list_studio_backups(manifest_path)), 1)

            save_res = studio.save_audio_manifest(audio_dir, res2["manifest"], create_backup=True)
            self.assertIsNotNone(save_res["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(manifest_path)), 2)

            val_ok = studio.validate_audio_pack_files(audio_dir)
            self.assertTrue(val_ok["valid"], f"Audio pack validation failed: {val_ok['errors']}")
            self.assertEqual(val_ok["track_count"], 2)

            # Reject path traversal and corrupt WAV payloads cleanly
            with self.assertRaises(studio.ValidationError):
                studio.assign_audio_event_wav(
                    audio_dir,
                    "referee_whistle_short",
                    wav_bytes,
                    target_rel_path="../escape.wav",
                )
            self.assertFalse((work / "escape.wav").exists())

            with self.assertRaises(studio.ValidationError):
                studio.assign_audio_event_wav(audio_dir, "referee_whistle_short", b"RIFFBADWAVDATA")

            # Corrupt WAV on disk must fail validate_audio_pack_files
            (audio_dir / "blip_custom.wav").write_bytes(b"CORRUPTED_BYTES")
            val_bad = studio.validate_audio_pack_files(audio_dir)
            self.assertFalse(val_bad["valid"])
            self.assertGreaterEqual(len(val_bad["errors"]), 1)

    def test_block47_story_branch_graph_analysis(self) -> None:
        starter_story = REPO_ROOT / "examples" / "classic_mod_kit" / "story_pack.json"
        healthy = studio.analyze_story_branch_graph(starter_story)
        self.assertTrue(healthy["ok"], healthy["summary"])
        self.assertEqual(healthy["errors"], 0)
        self.assertEqual(healthy["orphan_scenes"], [])
        self.assertEqual(healthy["broken_targets"], [])
        self.assertEqual(healthy["cycle_traps"], [])
        self.assertGreaterEqual(healthy["node_count"], 2)

        def _line(en_text: str, choices: list[dict] | None = None) -> dict:
            return {
                "speaker": {"en": "Hero", "ar": "البطل", "ja": "翼"},
                "body": {"en": en_text, "ar": "نص تجريبي", "ja": "テスト"},
                "choices": choices or [],
            }

        # Orphan scene detection (strict_orphans=True flags error; default flags warning)
        orphan_doc = {
            "entry_scene_id": "start",
            "scenes": [
                {"scene_id": "start", "lines": [_line("Start")]},
                {"scene_id": "orphan_node", "lines": [_line("Orphan")]},
            ],
        }
        orphan_rep = studio.analyze_story_branch_graph(orphan_doc, strict_orphans=True)
        self.assertFalse(orphan_rep["ok"])
        self.assertEqual(orphan_rep["orphan_scenes"], ["orphan_node"])
        self.assertIn("STORY_ORPHAN_SCENE", {f["code"] for f in orphan_rep["findings"]})

        # Broken branch target detection
        broken_doc = {
            "entry_scene_id": "start",
            "scenes": [
                {
                    "scene_id": "start",
                    "lines": [
                        _line(
                            "Choose",
                            [{"choice_id": "c1", "label": {"en": "Go", "ar": "انطلق", "ja": "進む"}, "next_scene_id": "missing_target"}],
                        )
                    ],
                }
            ],
        }
        broken_rep = studio.analyze_story_branch_graph(broken_doc)
        self.assertFalse(broken_rep["ok"])
        self.assertIn("STORY_BROKEN_TARGET", {f["code"] for f in broken_rep["findings"]})
        self.assertEqual(broken_rep["broken_targets"][0]["target_id"], "missing_target")

        # Infinite cycle-only trap detection
        cycle_doc = {
            "entry_scene_id": "loop_a",
            "scenes": [
                {
                    "scene_id": "loop_a",
                    "lines": [
                        _line(
                            "A",
                            [{"choice_id": "ab", "label": {"en": "To B", "ar": "إلى ب", "ja": "Bへ"}, "next_scene_id": "loop_b"}],
                        )
                    ],
                },
                {
                    "scene_id": "loop_b",
                    "lines": [
                        _line(
                            "B",
                            [{"choice_id": "ba", "label": {"en": "To A", "ar": "إلى أ", "ja": "Aへ"}, "next_scene_id": "loop_a"}],
                        )
                    ],
                },
            ],
        }
        cycle_rep = studio.analyze_story_branch_graph(cycle_doc)
        self.assertFalse(cycle_rep["ok"])
        self.assertEqual(cycle_rep["cycle_traps"], ["loop_a", "loop_b"])
        self.assertIn("STORY_CYCLE_TRAP", {f["code"] for f in cycle_rep["findings"]})

    def test_block49_formation_templates_swap_and_audit(self) -> None:
        self.assertGreaterEqual(len(studio.CLASSIC_FORMATION_TEMPLATES), 4)
        for fid, code, expected_fw in ((0, "4-4-2", 2), (1, "4-3-3", 3), (2, "3-5-2", 2), (3, "3-4-3", 3)):
            tmpl_by_code = studio.resolve_formation_template(code)
            tmpl_by_id = studio.resolve_formation_template(fid)
            self.assertEqual(tmpl_by_code["code"], code)
            self.assertEqual(tmpl_by_id["code"], code)
            self.assertEqual(len(tmpl_by_code["slots"]), 11)
            self.assertEqual(tmpl_by_code["slots"][0]["role"], "GK")
            self.assertEqual(sum(1 for s in tmpl_by_code["slots"] if s["role"] == "FW"), expected_fw)

        base_lineup = studio.default_team_lineup()
        swapped_starters = studio.swap_lineup_slots(base_lineup, 9, 10)
        self.assertEqual(swapped_starters["starting_actor_ids"][9], base_lineup["starting_actor_ids"][10])
        self.assertEqual(swapped_starters["starting_actor_ids"][10], base_lineup["starting_actor_ids"][9])
        self.assertEqual(len(set(swapped_starters["starting_actor_ids"])), 11)

        swapped_bench = studio.swap_lineup_slots(swapped_starters, "gk", "bench:0")
        self.assertEqual(swapped_bench["starting_actor_ids"][0], base_lineup["bench_actor_ids"][0])
        self.assertEqual(swapped_bench["bench_actor_ids"][0], base_lineup["starting_actor_ids"][0])

        with tempfile.TemporaryDirectory(prefix="captain_b49_formation_") as tmp:
            work = Path(tmp)
            pack_dir = work / "formation_kit"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)

            save_rep = studio.save_lineup_to_roster_override(pack_dir, swapped_bench)
            self.assertTrue(save_rep["ok"])
            self.assertIsNotNone(save_rep["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(pack_dir / "roster_override.json")), 1)
            val_rep = validator.validate_pack(pack_dir)
            self.assertTrue(val_rep["valid"], f"Validator failed after lineup save: {val_rep['errors']}")

            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            new_gk_id = swapped_bench["starting_actor_ids"][0]
            self.assertEqual(roster_doc["teams"][0]["starting_actor_ids"][0], new_gk_id)
            self.assertEqual(len(set(roster_doc["teams"][0]["starting_actor_ids"])), 11)
            players_by_id = {int(p["actor_id"]): p for p in roster_doc["players"]}
            self.assertTrue(players_by_id[new_gk_id]["player_type_flags"] & studio.CLASSIC_PLAYER_FLAG_GK)

            bundle = studio.import_classic_mod_bundle(pack_dir)
            project = bundle["project"]
            ok_audit = studio.run_studio_self_audit(project, pack_dir, team_lineup=swapped_bench)
            self.assertTrue(ok_audit["ok"], ok_audit["formatted_report"])

            dup_lineup = copy.deepcopy(swapped_bench)
            dup_lineup["starting_actor_ids"][1] = dup_lineup["starting_actor_ids"][0]
            dup_audit = studio.run_studio_self_audit(project, pack_dir, team_lineup=dup_lineup)
            self.assertFalse(dup_audit["ok"])
            self.assertIn("LINEUP_INVALID", {f["code"] for f in dup_audit["findings"]})

            bad_gk_lineup = copy.deepcopy(swapped_bench)
            bad_gk_lineup["starting_actor_ids"][0] = 0
            gk_audit = studio.run_studio_self_audit(project, pack_dir, team_lineup=bad_gk_lineup)
            self.assertFalse(gk_audit["ok"])
            self.assertIn("LINEUP_INVALID", {f["code"] for f in gk_audit["findings"]})

    def test_block51_trilingual_completeness_heatmap_and_gaps(self) -> None:
        src_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory(prefix="captain_b51_heatmap_") as tmp:
            work = Path(tmp)
            kit_copy = work / "heatmap_kit"
            shutil.copytree(src_kit, kit_copy)
            _blank_temp_human_dubs(kit_copy)

            base_rep = studio.analyze_trilingual_completeness(mod_dir=kit_copy)
            cats = {c["id"]: c for c in base_rep["categories"]}
            self.assertEqual(cats["story_scenes"]["percents"], {"en": 100.0, "ar": 100.0, "ja": 100.0})
            self.assertEqual(cats["triggers_events"]["percents"], {"en": 100.0, "ar": 100.0, "ja": 100.0})
            self.assertEqual(cats["moves_ui_csv"]["total"], 60)
            self.assertEqual(cats["moves_ui_csv"]["percents"], {"en": 100.0, "ar": 0.0, "ja": 100.0})
            self.assertEqual(cats["actor_dub_csv"]["total"], 63)
            self.assertEqual(cats["actor_dub_csv"]["percents"], {"en": 100.0, "ar": 0.0, "ja": 100.0})

            # Approve 1 move + 1 actor and introduce an explicit missing-Arabic story gap
            rev_csv = kit_copy / "arabic_moves_and_ui_review.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            rev_rows[0]["human_approved_arabic_dub"] = "التسديدة اللولبية"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv)

            dub_csv = kit_copy / "arabic_dub_template.csv"
            with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            dub_rows[0]["human_arabic_dub"] = "الكابتن ماجد"
            with dub_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(dub_rows[0].keys()), lineterminator="\n")
                writer.writeheader()
                writer.writerows(dub_rows)

            sp_path = kit_copy / "story_pack.json"
            sp_doc = json.loads(sp_path.read_text(encoding="utf-8"))
            sp_doc["scenes"][0]["lines"][0]["body"]["ar"] = ""
            sp_path.write_text(json.dumps(sp_doc, ensure_ascii=False, indent=2), encoding="utf-8")

            updated = studio.analyze_trilingual_completeness(mod_dir=kit_copy)
            ucats = {c["id"]: c for c in updated["categories"]}
            self.assertEqual(ucats["moves_ui_csv"]["counts"]["ar"], 1)
            self.assertEqual(ucats["moves_ui_csv"]["percents"]["ar"], round(100.0 * 1 / 60, 1))
            self.assertEqual(ucats["actor_dub_csv"]["counts"]["ar"], 1)
            self.assertEqual(ucats["actor_dub_csv"]["percents"]["ar"], round(100.0 * 1 / 63, 1))
            self.assertLess(ucats["story_scenes"]["percents"]["ar"], 100.0)

            tot = updated["totals"]
            for lang in ("en", "ar", "ja"):
                self.assertEqual(tot["percents"][lang], round(100.0 * tot["counts"][lang] / tot["total"], 1))

            scene_gaps = [
                g for g in updated["gaps"]
                if g["category_id"] == "story_scenes" and g["lang"] == "ar" and g["reason"] == "missing_text"
            ]
            self.assertTrue(scene_gaps, f"Expected missing_text scene gap in {updated['gaps']}")
            self.assertEqual(scene_gaps[0]["tab_target"], "Scene Builder")
            self.assertEqual(scene_gaps[0]["item_id"], sp_doc["scenes"][0]["scene_id"])

    def test_block53_move_balance_tuner_and_audit_report_export(self) -> None:
        spec = studio.CLASSIC_REVIEW_MOVE_SPECS["move_drive_shot"]
        healthy = studio.evaluate_special_move_balance(
            "drive_shot",
            int(spec["base_power"]),
            int(spec["stamina_cost"]),
        )
        self.assertTrue(healthy["within_classic_envelope"])
        self.assertEqual(healthy["warning_badge"], "BALANCED")
        self.assertEqual(healthy["warnings"], [])

        extreme = studio.evaluate_special_move_balance("drive_shot", 950, 10)
        self.assertFalse(extreme["within_classic_envelope"])
        self.assertEqual(extreme["warning_badge"], "OUTSIDE_CLASSIC_ENVELOPE")
        self.assertGreaterEqual(len(extreme["warnings"]), 1)

        with tempfile.TemporaryDirectory(prefix="captain_b53_balance_report_") as tmp:
            work = Path(tmp)
            kit_dir = work / "balance_kit"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)

            tuned_rep = studio.save_special_move_balance_to_roster_override(
                kit_dir,
                [
                    {
                        "key": "drive_shot",
                        "base_power": int(spec["base_power"]) + 10,
                        "stamina_cost": int(spec["stamina_cost"]),
                    }
                ],
                create_backup=True,
            )
            self.assertIsNotNone(tuned_rep["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(kit_dir / "roster_override.json")), 1)
            val_rep = validator.validate_pack(kit_dir)
            self.assertTrue(val_rep["valid"], f"Validator failed after move balance save: {val_rep['errors']}")

            md_bundle = studio.build_studio_audit_report_markdown(kit_dir)
            md = md_bundle["markdown"]
            self.assertTrue(md_bundle["sha256"])
            self.assertIn(md_bundle["sha256"], md)
            for heading in (
                "## 1. Mod Pack Validator",
                "## 2. Arabic Dub Readiness",
                "## 3. Trilingual Completeness Heatmap",
                "## 4. Mod Asset & Portrait Health",
                "## 5. Story Branch & Flowchart Graph",
            ):
                self.assertIn(heading, md)

            out_md = work / "AUDIT_REPORT.md"
            studio.export_studio_audit_report(kit_dir, out_md, create_backup=True)
            self.assertTrue(out_md.is_file())
            written = out_md.read_text(encoding="utf-8")
            self.assertIn(md_bundle["sha256"], written)
            self.assertIn("## 5. Story Branch & Flowchart Graph", written)

    def test_block55_preflight_checklist_and_starter_workspace_cloner(self) -> None:
        examples_manifest = REPO_ROOT / "examples" / "classic_mod_kit" / "manifest.json"
        examples_before = examples_manifest.read_bytes()

        with tempfile.TemporaryDirectory(prefix="captain_b55_preflight_") as tmp:
            work = Path(tmp)

            # 1. Clone preset workspace ("classic_arabic_dub_kit") with custom project name.
            dub_ws = work / "cloned_dub_ws"
            res_dub = studio.clone_starter_kit_workspace(
                dub_ws,
                project_name="My Arabic Dub 2026",
                preset_id="classic_arabic_dub_kit",
                repo_root=REPO_ROOT,
            )
            self.assertTrue(res_dub["ok"])
            self.assertEqual(res_dub["project_name"], "My Arabic Dub 2026")
            self.assertEqual(res_dub["pack_id"], "studio.workspace.my_arabic_dub_2026")
            self.assertTrue(res_dub["validator_report"]["valid"])
            self.assertTrue(Path(res_dub["dub_template_csv"]).is_file())
            self.assertTrue(Path(res_dub["review_csv"]).is_file())

            # 2. Clone examples/classic_mod_kit starter kit cleanly without mutating examples/.
            starter_ws = work / "cloned_starter_ws"
            res_starter = studio.clone_starter_kit_workspace(
                starter_ws,
                preset_id="classic_mod_kit",
                repo_root=REPO_ROOT,
            )
            self.assertTrue(res_starter["ok"])
            self.assertTrue(res_starter["validator_report"]["valid"])
            self.assertTrue((starter_ws / "manifest.json").is_file())
            self.assertTrue((starter_ws / "arabic_dub_template.csv").is_file())
            self.assertTrue((starter_ws / "arabic_moves_and_ui_review.csv").is_file())
            self.assertEqual(examples_manifest.read_bytes(), examples_before)

            # 3. Path safety & overwrite rejections on clone_starter_kit_workspace.
            with self.assertRaises(studio.ValidationError):
                studio.clone_starter_kit_workspace(dub_ws, repo_root=REPO_ROOT)
            with self.assertRaises(studio.ValidationError):
                studio.clone_starter_kit_workspace(work / "missing_parent" / "ws", repo_root=REPO_ROOT)
            with self.assertRaises(studio.ValidationError):
                studio.clone_starter_kit_workspace("   ", repo_root=REPO_ROOT)

            # 4. Evaluate 8-check preflight checklist on healthy cloned workspace.
            expected_ids = [
                "manifest_schema",
                "arabic_csv_integrity",
                "dub_readiness",
                "trilingual_completeness",
                "asset_health",
                "audio_pack",
                "lineup_gk",
                "story_graph",
            ]
            pf_clean = res_dub["preflight"]
            self.assertEqual([c["id"] for c in pf_clean["checks"]], expected_ids)
            self.assertEqual([c["index"] for c in pf_clean["checks"]], list(range(1, 9)))
            self.assertTrue(pf_clean["ok"])
            self.assertTrue(pf_clean["ready"])
            self.assertEqual(pf_clean["fail_count"], 0)
            self.assertIn(pf_clean["overall_status"], ("PASS", "WARN"))
            by_id = {c["id"]: c for c in pf_clean["checks"]}
            self.assertEqual(by_id["manifest_schema"]["status"], "PASS")
            self.assertEqual(by_id["arabic_csv_integrity"]["status"], "PASS")
            self.assertEqual(by_id["dub_readiness"]["status"], "WARN")
            self.assertEqual(by_id["audio_pack"]["status"], "PASS")
            self.assertEqual(by_id["lineup_gk"]["status"], "PASS")
            self.assertEqual(by_id["story_graph"]["status"], "PASS")

            # 5. Approve one actor dub row and supply a valid 11-player lineup -> dub_readiness leaves WARN if clean.
            dub_csv_path = dub_ws / "arabic_dub_template.csv"
            with dub_csv_path.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            dub_rows[0]["human_arabic_dub"] = "الكابتن ماجد"
            studio.save_arabic_dub_template_csv(dub_rows, dub_csv_path)
            valid_lineup = {
                "team_id": 1,
                "team_name": {"en": "Nankatsu", "ar": "المجد", "ja": "南葛"},
                "formation_id": 1,
                "ai_strategy_id": 0,
                "starting_actor_ids": list(range(1, 12)),
                "captain_actor_id": 10,
            }
            pf_approved = studio.evaluate_mod_preflight_checklist(
                res_dub["bundle"]["project"],
                mod_dir=dub_ws,
                asset_root=dub_ws,
                team_lineup=valid_lineup,
            )
            self.assertTrue(pf_approved["ok"], f"Expected preflight ok=True: {pf_approved['checks']}")
            self.assertEqual(pf_approved["fail_count"], 0)
            self.assertGreaterEqual(pf_approved["dub_readiness"]["totals"]["approved_custom"], 1)
            by_id_app = {c["id"]: c for c in pf_approved["checks"]}
            self.assertEqual(by_id_app["lineup_gk"]["status"], "PASS")
            self.assertIn(by_id_app["dub_readiness"]["status"], ("PASS", "WARN"))

            # 6. Deterministic FAIL states: duplicate GK/starter lineup.
            bad_lineup = copy.deepcopy(valid_lineup)
            bad_lineup["starting_actor_ids"] = [1, 1] + list(range(3, 12))
            pf_bad_lu = studio.evaluate_mod_preflight_checklist(
                res_dub["bundle"]["project"],
                mod_dir=dub_ws,
                asset_root=dub_ws,
                team_lineup=bad_lineup,
            )
            self.assertFalse(pf_bad_lu["ok"])
            self.assertFalse(pf_bad_lu["ready"])
            self.assertEqual(pf_bad_lu["overall_status"], "FAIL")
            self.assertGreaterEqual(pf_bad_lu["fail_count"], 1)
            self.assertEqual({c["id"]: c for c in pf_bad_lu["checks"]}["lineup_gk"]["status"], "FAIL")

            # 7. Deterministic FAIL states on copied isolated workspace: bad WAV, bad story link, bad CSV.
            broken_ws = work / "broken_ws"
            shutil.copytree(dub_ws, broken_ws)
            wav_buf = io.BytesIO()
            with wave.open(wav_buf, "wb") as wf:
                wf.setnchannels(1)
                wf.setsampwidth(2)
                wf.setframerate(22050)
                wf.writeframes(b"\x00\x00" * 64)
            audio_dir = broken_ws / "audio_pack"
            studio.assign_audio_event_wav(
                audio_dir,
                "referee_whistle_short",
                wav_buf.getvalue(),
                target_rel_path="sfx/broken.wav",
                create_backup=False,
            )
            (audio_dir / "sfx" / "broken.wav").write_bytes(b"NOT_A_VALID_WAV")

            story_file = broken_ws / "story_pack.json"
            if story_file.is_file():
                sdoc = json.loads(story_file.read_text(encoding="utf-8"))
                if sdoc.get("scenes"):
                    sdoc["scenes"][0].setdefault("lines", []).append({
                        "speaker": {"en": "Hero", "ar": "البطل", "ja": "翼"},
                        "body": {"en": "Broken link", "ar": "رابط مكسور", "ja": "テスト"},
                        "choices": [{
                            "choice_id": "bad_choice",
                            "label": {"en": "Break", "ar": "كسر", "ja": "進む"},
                            "next_scene_id": "nonexistent_scene_target",
                        }],
                    })
                story_file.write_text(json.dumps(sdoc, ensure_ascii=False, indent=2), encoding="utf-8")

            (broken_ws / "arabic_dub_template.csv").write_text("bad_col1,bad_col2\n1,2\n", encoding="utf-8")

            pf_broken = studio.evaluate_mod_preflight_checklist(mod_dir=broken_ws, asset_root=broken_ws)
            self.assertFalse(pf_broken["ok"])
            self.assertFalse(pf_broken["ready"])
            self.assertEqual(pf_broken["overall_status"], "FAIL")
            self.assertGreaterEqual(pf_broken["fail_count"], 3)
            broken_map = {c["id"]: c for c in pf_broken["checks"]}
            self.assertEqual(broken_map["arabic_csv_integrity"]["status"], "FAIL")
            self.assertEqual(broken_map["dub_readiness"]["status"], "FAIL")
            self.assertEqual(broken_map["audio_pack"]["status"], "FAIL")
            if story_file.is_file():
                self.assertEqual(broken_map["story_graph"]["status"], "FAIL")

    def test_block57_snapshot_diff_restore_and_live_preview_commands(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_b57_diff_restore_") as tmp:
            work = Path(tmp)
            ref_dir = work / "ref_mod"
            cur_dir = work / "cur_mod"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", ref_dir)
            shutil.copytree(ref_dir, cur_dir)

            # Mutate cur_dir: 1 modified JSON, 1 modified CSV, 1 added file, 1 removed file.
            manifest_path = cur_dir / "manifest.json"
            orig_manifest_bytes = manifest_path.read_bytes()
            mdoc = json.loads(manifest_path.read_text(encoding="utf-8"))
            mdoc["title"]["ar"] = "حزمة معدلة للاختبار"
            manifest_path.write_text(json.dumps(mdoc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

            rev_csv = cur_dir / "arabic_moves_and_ui_review.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            rev_rows[0]["human_approved_arabic_dub"] = "ضربة اختبارية"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv, create_backup=True)

            added_note = cur_dir / "notes_extra.txt"
            added_note.write_text("added for diff check\n", encoding="utf-8")

            removed_target = cur_dir / "roster_override.json"
            had_roster = removed_target.is_file()
            if had_roster:
                removed_target.unlink()

            diff_dir = studio.compare_mod_directories(cur_dir, ref_dir)
            self.assertTrue(diff_dir["ok"])
            self.assertEqual(diff_dir["mode"], "directory")
            self.assertTrue(diff_dir["has_changes"])
            self.assertIn("notes_extra.txt", diff_dir["added_files"])
            self.assertIn("manifest.json", diff_dir["modified_files"])
            self.assertIn("arabic_moves_and_ui_review.csv", diff_dir["modified_files"])
            self.assertGreaterEqual(len(diff_dir["unchanged_files"]), 1)
            self.assertEqual(diff_dir["key_diffs"]["manifest.json"]["kind"], "json")
            self.assertIn("title", diff_dir["key_diffs"]["manifest.json"]["changed_keys"])
            self.assertEqual(diff_dir["key_diffs"]["arabic_moves_and_ui_review.csv"]["kind"], "csv")
            self.assertIn(rev_rows[0]["id"], diff_dir["key_diffs"]["arabic_moves_and_ui_review.csv"]["changed_ids"])
            if had_roster:
                self.assertIn("roster_override.json", diff_dir["removed_files"])

            # Restore modified manifest.json from ref_dir and verify rolling safety backup + byte identity.
            restore_res = studio.restore_mod_file_from_snapshot(
                cur_dir,
                "manifest.json",
                ref_dir,
                backup_before_restore=True,
            )
            self.assertTrue(restore_res["ok"])
            self.assertEqual(restore_res["relative_path"], "manifest.json")
            self.assertIsNotNone(restore_res["safety_backup"])
            self.assertTrue(Path(restore_res["safety_backup"]).is_file())
            self.assertEqual(manifest_path.read_bytes(), orig_manifest_bytes)

            # Backup-snapshot diff mode works via `.studio_backups/`.
            diff_snap = studio.compare_mod_directories(cur_dir)
            self.assertTrue(diff_snap["ok"])
            self.assertEqual(diff_snap["mode"], "backup_snapshot")
            self.assertGreaterEqual(len(diff_snap["available_backups"]), 1)

            # Reject path traversal on restore_mod_file_from_snapshot.
            with self.assertRaises(studio.ValidationError):
                studio.restore_mod_file_from_snapshot(cur_dir, "../escape.json", ref_dir)
            with self.assertRaises(studio.ValidationError):
                studio.restore_mod_file_from_snapshot(cur_dir, "sub/../../escape.json", ref_dir)

            # Build Classic live preview commands across SDL2 (--lang) vs Win32 (--language) and EN/AR/JA.
            self.assertGreaterEqual(len(studio.CLASSIC_PREVIEW_SCENES), 8)
            for sc in studio.CLASSIC_PREVIEW_SCENES:
                sc_id = sc["id"]
                for lang in ("ar", "en", "ja"):
                    sdl_cmd = studio.build_classic_launch_command(
                        cur_dir,
                        repo_root=REPO_ROOT,
                        host="sdl",
                        language=lang,
                        preview_scene=sc_id,
                    )
                    win_cmd = studio.build_classic_launch_command(
                        cur_dir,
                        repo_root=REPO_ROOT,
                        host="win32",
                        language=lang,
                        preview_scene=sc_id,
                    )
                    self.assertEqual(sdl_cmd["preview_scene"], sc_id)
                    self.assertEqual(win_cmd["preview_scene"], sc_id)
                    self.assertIn("--lang", sdl_cmd["command"])
                    self.assertNotIn("--language", sdl_cmd["command"])
                    self.assertEqual(sdl_cmd["command"][sdl_cmd["command"].index("--lang") + 1], lang)
                    self.assertIn("--language", win_cmd["command"])
                    self.assertNotIn("--lang", win_cmd["command"])
                    self.assertEqual(win_cmd["command"][win_cmd["command"].index("--language") + 1], lang)
                    self.assertIn("--mod-pack", sdl_cmd["command"])
                    self.assertIn("--no-audio", sdl_cmd["command"])
                    self.assertIn("--no-audio", win_cmd["command"])
                    for flg in sdl_cmd["preview_flags"]:
                        self.assertIn(flg, sdl_cmd["command"])
                    for flg in win_cmd["preview_flags"]:
                        self.assertIn(flg, win_cmd["command"])

            with self.assertRaises(studio.ValidationError):
                studio.build_classic_launch_command(cur_dir, host="invalid_host", repo_root=REPO_ROOT)
            with self.assertRaises(studio.ValidationError):
                studio.build_classic_launch_command(cur_dir, preview_scene="nonexistent_scene", repo_root=REPO_ROOT)

    def test_block59_workspace_search_and_rules_inspector(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_b59_search_rules_") as tmp:
            kit_dir = Path(tmp) / "search_kit"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            bundle = studio.import_classic_mod_bundle(kit_dir)
            project = bundle["project"]

            # Search across EN, AR, JA, and numeric ID
            res_en = studio.search_mod_workspace_entries("Drive Shot", project, mod_dir=kit_dir)
            self.assertTrue(res_en["ok"])
            self.assertGreaterEqual(res_en["count"], 1)
            self.assertTrue(any("drive" in item["id"].lower() for item in res_en["results"]))

            res_ar = studio.search_mod_workspace_entries("تسوباسا", project, mod_dir=kit_dir)
            self.assertTrue(res_ar["ok"])
            self.assertGreaterEqual(res_ar["count"], 1)
            self.assertTrue(any(item["tab_target"] for item in res_ar["results"]))

            res_ja = studio.search_mod_workspace_entries("大空翼", project, mod_dir=kit_dir)
            self.assertTrue(res_ja["ok"])
            self.assertGreaterEqual(res_ja["count"], 1)

            res_num = studio.search_mod_workspace_entries("1", project, mod_dir=kit_dir)
            self.assertTrue(res_num["ok"])
            self.assertGreaterEqual(res_num["count"], 1)
            self.assertEqual(res_num["results"][0]["numeric_id"], 1)

            # Rules normalization: strict rejects out-of-range/negative, non-strict clamps safely
            bad_rules = {
                "preset": "custom",
                "halftime_recovery_percent": -25,
                "carrier_speed_scale_permille": 99999,
            }
            with self.assertRaises(studio.ValidationError):
                studio.normalize_and_clamp_rules_config(bad_rules, strict=True)

            clamped = studio.normalize_and_clamp_rules_config(bad_rules, strict=False)
            self.assertTrue(clamped["ok"])
            self.assertIn("halftime_recovery_percent", clamped["clamped_fields"])
            self.assertIn("carrier_speed_scale_permille", clamped["clamped_fields"])
            self.assertGreaterEqual(clamped["rules"]["halftime_recovery_percent"], 0)
            self.assertLessEqual(clamped["rules"]["carrier_speed_scale_permille"], 5000)

            insp_ok = studio.inspect_rules_and_campaign_presets(
                {"preset": "hard", "halftime_recovery_percent": 110, "carrier_speed_scale_permille": 1050},
                shader_preset="crt_scanlines",
                project=project,
            )
            self.assertTrue(insp_ok["ok"])
            self.assertTrue(insp_ok["valid"])
            self.assertEqual(insp_ok["shader_preset"]["id"], "crt_scanlines")
            self.assertEqual(insp_ok["rebirth_wrapper_preview"]["rules"]["preset"], "hard")

            insp_bad = studio.inspect_rules_and_campaign_presets(
                bad_rules,
                shader_preset="missing_shader_preset",
                project=project,
            )
            self.assertFalse(insp_bad["ok"])
            self.assertFalse(insp_bad["valid"])
            self.assertGreaterEqual(len(insp_bad["errors"]), 2)

    def test_block61_story_playtest_simulator_and_theme_scaling(self) -> None:
        # Stylesheet builder clamps font scale into 85..150% across dark & high_contrast
        qss_low = studio.build_studio_stylesheet("dark", 40)
        self.assertEqual(qss_low["font_scale_percent"], 85)
        self.assertTrue(qss_low["clamped"])
        self.assertIn("font-size:", qss_low["stylesheet"])

        qss_hi = studio.build_studio_stylesheet("high_contrast", 250)
        self.assertEqual(qss_hi["font_scale_percent"], 150)
        self.assertTrue(qss_hi["clamped"])
        self.assertEqual(qss_hi["theme_id"], "high_contrast")

        with self.assertRaises(studio.ValidationError):
            studio.build_studio_stylesheet("nonexistent_theme", 100)

        story_doc = {
            "entry_scene_id": "intro",
            "scenes": [
                {
                    "scene_id": "intro",
                    "trigger": {"hook": "kickoff_intro"},
                    "lines": [
                        {
                            "speaker": {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
                            "body": {"en": "Let's attack!", "ar": "لنهجم الآن!", "ja": "いくぞ！"},
                            "choices": [
                                {
                                    "choice_id": "pass_wing",
                                    "label": {"en": "Wing Pass", "ar": "تمريرة الجناح", "ja": "サイドパス"},
                                    "set_flag": "wing_route",
                                    "next_scene_id": "branch_ok",
                                },
                                {
                                    "choice_id": "broken_route",
                                    "label": {"en": "Broken", "ar": "مكسور", "ja": "壊れ"},
                                    "next_scene_id": "missing_target_scene",
                                },
                            ],
                        }
                    ],
                },
                {
                    "scene_id": "branch_ok",
                    "lines": [
                        {
                            "speaker": {"en": "Misaki", "ar": "ياسين", "ja": "岬"},
                            # Deliberately omit Arabic text to trigger missing-language diagnostic
                            "body": {"en": "Ready!", "ar": "", "ja": "準備OK！"},
                        }
                    ],
                },
            ],
        }

        sim = studio.StoryPlaytestSimulator(story_doc)
        view_ar = sim.current_view("ar")
        self.assertTrue(view_ar["rtl"])
        self.assertEqual(view_ar["scene_id"], "intro")
        self.assertEqual(view_ar["speaker"], "ماجد")
        self.assertTrue(view_ar["flags"].get("trigger:kickoff_intro"))

        view_en = sim.current_view("en")
        self.assertFalse(view_en["rtl"])
        self.assertEqual(view_en["speaker"], "Tsubasa")

        view_ja = sim.current_view("ja")
        self.assertEqual(view_ja["speaker"], "翼")

        # Choose valid branch -> sets flag & detects missing Arabic text in branch_ok
        next_view = sim.choose("pass_wing", language="ar")
        self.assertEqual(next_view["scene_id"], "branch_ok")
        self.assertTrue(next_view["flags"].get("wing_route"))
        self.assertIn("ar", next_view["missing_langs"])
        self.assertIn("[MISSING AR]", next_view["text"])

        # Scripted simulation hitting broken branch target
        broken_res = studio.simulate_story_progression(
            story_doc,
            actions=[{"choose": "broken_route"}],
            language="en",
        )
        self.assertTrue(broken_res["finished"])
        self.assertIn("missing_target_scene", broken_res["broken_targets_hit"])
        self.assertTrue(any("BROKEN_BRANCH_TARGET" in w for w in broken_res["warnings"]))

    def test_block63_team_kit_palette_and_asset_pack_inspector(self) -> None:
        import struct
        import zlib

        def _make_png(w: int, h: int, color_type: int = 6) -> bytes:
            bpp = 4 if color_type == 6 else 3
            raw_rows = b"".join(b"\x00" + (b"\x20" * (w * bpp)) for _ in range(h))

            def _chunk(tag: bytes, payload: bytes) -> bytes:
                return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

            ihdr = struct.pack(">IIBBBBB", w, h, 8, color_type, 0, 0, 0)
            return b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", zlib.compress(raw_rows)) + _chunk(b"IEND", b"")

        # 1. Contrast ratio bounds (black vs white == 21.0, identical == 1.0)
        self.assertEqual(
            studio.evaluate_kit_contrast_ratio({"r": 0, "g": 0, "b": 0}, {"r": 255, "g": 255, "b": 255}),
            21.0,
        )
        self.assertEqual(
            studio.evaluate_kit_contrast_ratio({"r": 30, "g": 90, "b": 200}, {"r": 30, "g": 90, "b": 200}),
            1.0,
        )

        # 2. Kit validation: preset passes cleanly; clashing colors emit readability/clash warnings
        kit_ok = studio.validate_team_kit_palette("nankatsu_blue")
        self.assertTrue(kit_ok["ok"])
        self.assertTrue(kit_ok["contrast_ok"])
        self.assertEqual(kit_ok["warnings"], [])

        kit_clash = studio.validate_team_kit_palette({
            "preset": "custom",
            "home_primary": "#1E3A8A",
            "home_trim": "#203D8E",
            "away_primary": "#223E92",
            "away_trim": "#FFFFFF",
            "gk_primary": "#213B8C",
            "gk_trim": "#FFFFFF",
            "emblem_accent": "#FFD166",
        })
        self.assertTrue(kit_clash["ok"])
        self.assertFalse(kit_clash["contrast_ok"])
        self.assertGreaterEqual(len(kit_clash["warnings"]), 3)

        # 3. Apply kit palette onto imported starter project -> export mod pack -> validate schema & roster_override.json
        with tempfile.TemporaryDirectory(prefix="captain_b63_kit_assets_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            out_pack = work / "exported_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            project = studio.import_classic_mod_bundle(kit_dir)["project"]

            custom_kit = {
                "preset": "custom",
                "home_primary": "#0F4C81",
                "home_trim": "#FFFFFF",
                "away_primary": "#B91C1C",
                "away_trim": "#FDE047",
                "gk_primary": "#15803D",
                "gk_trim": "#FFFFFF",
                "emblem_accent": "#F59E0B",
            }
            applied = studio.apply_team_kit_palette_to_project(project, custom_kit)
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["team_lineup"]["primary_rgb"], {"r": 15, "g": 76, "b": 129})
            self.assertEqual(applied["team_lineup"]["secondary_rgb"], {"r": 255, "g": 255, "b": 255})

            studio.export_classic_mod_pack(project, out_pack, kit_dir, team_lineup=applied["team_lineup"])
            val_rep = validator.validate_pack(out_pack)
            self.assertTrue(val_rep["valid"], f"Validator rejected kit-palette mod pack: {val_rep}")
            self.assertEqual(val_rep["errors"], [])

            roster_doc = json.loads((out_pack / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["teams"][0]["primary_rgb"], {"r": 15, "g": 76, "b": 129})
            self.assertEqual(roster_doc["teams"][0]["secondary_rgb"], {"r": 255, "g": 255, "b": 255})

            # 4. Sprite & portrait pack health inspector: tile alignment, opaque RGB, corrupt PNG, orphan PNG
            asset_root = work / "asset_pack_root"
            (asset_root / "portraits").mkdir(parents=True, exist_ok=True)
            (asset_root / "sprites").mkdir(parents=True, exist_ok=True)
            (asset_root / "portraits" / "ok_8x8.png").write_bytes(_make_png(8, 8, color_type=6))
            (asset_root / "sprites" / "unaligned_7x7.png").write_bytes(_make_png(7, 7, color_type=2))
            (asset_root / "sprites" / "corrupt.png").write_bytes(b"NOT_A_PNG_FILE")
            (asset_root / "portraits" / "orphan.png").write_bytes(_make_png(16, 16, color_type=6))

            chars_doc = project.characters.to_dict()
            chars_doc["characters"][0]["portraits"] = {"neutral": "portraits/ok_8x8.png"}
            chars_doc["characters"][0]["field_clips"] = {
                "run": {"frame_ticks": 6, "loop": True, "frames": ["sprites/unaligned_7x7.png", "sprites/corrupt.png"]}
            }
            project.characters = studio.CharacterCatalog.from_dict(chars_doc)

            pack_rep = studio.inspect_custom_sprite_portrait_pack(project, asset_root)
            self.assertFalse(pack_rep["ok"])
            self.assertGreaterEqual(pack_rep["error_count"], 1)
            self.assertGreaterEqual(pack_rep["warning_count"], 3)
            self.assertIn("portraits/orphan.png", pack_rep["orphan_files"])
            codes = {f["code"] for f in pack_rep["findings"]}
            self.assertIn("ASSET_CORRUPT_PNG", codes)
            self.assertIn("TILE_ALIGNMENT_WARN", codes)
            self.assertIn("OPAQUE_NO_ALPHA_WARN", codes)
            self.assertIn("ORPHAN_ASSET", codes)

    def test_block65_campaign_bracket_designer_and_export_profiles(self) -> None:
        # 1. Valid 5-stage default campaign bracket
        ok_rep = studio.validate_campaign_schedule_graph(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
        self.assertTrue(ok_rep["ok"])
        self.assertTrue(ok_rep["valid"])
        self.assertEqual(ok_rep["reachable_ids"], [0, 1, 2, 3, 4])
        self.assertEqual(ok_rep["unreachable_ids"], [])
        self.assertEqual(len(ok_rep["stage_overrides"]), 5)
        self.assertEqual(ok_rep["errors"], [])

        # 2. Reject DUPLICATE_STAGE_ID
        dup_stages = [
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0]),
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0], unlock_after_stage_id=None),
        ]
        dup_rep = studio.validate_campaign_schedule_graph(dup_stages)
        self.assertFalse(dup_rep["valid"])
        self.assertIn("DUPLICATE_STAGE_ID", {e["code"] for e in dup_rep["errors"]})

        # 3. Reject BROKEN_UNLOCK_TARGET
        broken_stages = [
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0]),
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[1], unlock_after_stage_id=31),
        ]
        broken_rep = studio.validate_campaign_schedule_graph(broken_stages)
        self.assertFalse(broken_rep["valid"])
        self.assertIn("BROKEN_UNLOCK_TARGET", {e["code"] for e in broken_rep["errors"]})
        self.assertIn(1, broken_rep["unreachable_ids"])

        # 4. Reject CYCLE_DETECTED
        cycle_stages = [
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0]),
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[1], unlock_after_stage_id=2),
            dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[2], unlock_after_stage_id=1),
        ]
        cycle_rep = studio.validate_campaign_schedule_graph(cycle_stages)
        self.assertFalse(cycle_rep["valid"])
        self.assertIn("CYCLE_DETECTED", {e["code"] for e in cycle_rep["errors"]})

        # 5. Export campaign_bracket inside mod pack -> story_pack.json + roster_override.json + validator PASS
        with tempfile.TemporaryDirectory(prefix="captain_b65_bracket_profiles_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            out_pack = work / "exported_bracket_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            project = studio.import_classic_mod_bundle(kit_dir)["project"]

            studio.export_classic_mod_pack(
                project,
                out_pack,
                kit_dir,
                stage_overrides=(),
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
            )
            val_rep = validator.validate_pack(out_pack)
            self.assertTrue(val_rep["valid"], f"Validator rejected campaign bracket pack: {val_rep}")
            self.assertEqual(val_rep["errors"], [])

            story_doc = json.loads((out_pack / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(len(story_doc.get("campaign_bracket", [])), 5)
            roster_doc = json.loads((out_pack / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(len(roster_doc.get("stage_overrides", [])), 5)

        # 6. Mod Export Profile Presets resolution
        self.assertEqual(
            set(studio.STUDIO_EXPORT_PROFILES.keys()),
            {"arabic_dub_review", "rebirth_full_pack", "balance_patch"},
        )
        dub_prof = studio.resolve_studio_export_profile("arabic_dub_review")
        self.assertFalse(dub_prof["include_lineup"])
        self.assertFalse(dub_prof["include_rules"])
        self.assertFalse(dub_prof["bundle_audio_cues"])
        self.assertIn("dub_readiness", dub_prof["priority_checks"])

        rebirth_prof = studio.resolve_studio_export_profile("rebirth_full_pack")
        self.assertTrue(rebirth_prof["include_lineup"])
        self.assertTrue(rebirth_prof["include_rules"])
        self.assertTrue(rebirth_prof["bundle_audio_cues"])
        self.assertEqual(rebirth_prof["shader_preset"], "crt_scanlines")
        self.assertTrue(rebirth_prof["include_campaign_bracket"])

        bal_prof = studio.resolve_studio_export_profile("balance_patch")
        self.assertTrue(bal_prof["include_lineup"])
        self.assertTrue(bal_prof["include_rules"])
        self.assertFalse(bal_prof["bundle_audio_cues"])
        self.assertTrue(bal_prof["include_campaign_bracket"])

        with self.assertRaises(studio.ValidationError):
            studio.resolve_studio_export_profile("unknown_profile_xyz")

    def test_block67_incremental_arabic_csv_merge_and_encoding_guard(self) -> None:
        # 1. Encoding & mojibake detection
        good_bytes = "\ufefftype_id,english\n1,Tsubasa\n".encode("utf-8")
        enc_good = studio.detect_csv_encoding_and_mojibake(good_bytes)
        self.assertTrue(enc_good["ok"])
        self.assertTrue(enc_good["has_bom"])

        moji_bytes = "\ufeffid,english,human_approved_arabic_dub\nmove_drive_shot,Drive Shot,ØªØ³Ø¯ÙŠØ¯Ø©\n".encode("utf-8")
        enc_moji = studio.detect_csv_encoding_and_mojibake(moji_bytes)
        self.assertFalse(enc_moji["ok"])
        self.assertGreaterEqual(len(enc_moji["mojibake_lines"]), 1)

        with self.assertRaises(studio.ValidationError):
            studio.detect_csv_encoding_and_mojibake(b"id,english\n1,\x00bad")
        with self.assertRaises(studio.ValidationError):
            studio.detect_csv_encoding_and_mojibake(b"\xff\xfe\xfd\x80bad")

        # 2. Incremental CSV merge preview, atomic rejection on BLANK_APPROVED_OVERRIDE, and backed-up apply
        with tempfile.TemporaryDirectory(prefix="captain_b67_csv_merge_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            base_csv = kit_dir / "arabic_moves_and_ui_review.csv"

            # Pre-approve row 0 so we can test preserve_existing_approved conflict handling
            base_rows = studio.load_arabic_moves_and_ui_review_csv(base_csv)
            base_rows[0]["human_approved_arabic_dub"] = "الضربة الموجودة"
            studio.save_arabic_moves_and_ui_review_csv(base_rows, base_csv, create_backup=False)
            base_before = base_csv.read_bytes()

            # Build external CSV with 1 conflict on row 0, 1 new valid change on row 1, plus 1 BLANK_APPROVED_OVERRIDE
            ext_bad_csv = work / "ext_blank_approved.csv"
            with ext_bad_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(
                    fh,
                    fieldnames=[*studio.ARABIC_MOVES_UI_REVIEW_COLUMNS, "status"],
                    lineterminator="\n",
                )
                writer.writeheader()
                r0 = dict(base_rows[0])
                r0["human_approved_arabic_dub"] = "ضربة متعارضة"
                r0["status"] = "approved"
                r1 = dict(base_rows[1])
                r1["human_approved_arabic_dub"] = ""
                r1["status"] = "approved"
                writer.writerows([r0, r1])

            prev_bad = studio.preview_and_merge_arabic_review_csv(base_csv, ext_bad_csv, apply=False)
            self.assertFalse(prev_bad["ok"])
            self.assertEqual(prev_bad["conflict_count"], 1)
            self.assertIn("BLANK_APPROVED_OVERRIDE", {e["code"] for e in prev_bad["blocking_errors"]})

            with self.assertRaises(studio.ValidationError):
                studio.preview_and_merge_arabic_review_csv(base_csv, ext_bad_csv, apply=True)
            # Atomic guard: failed apply leaves base_csv byte-for-byte unchanged
            self.assertEqual(base_csv.read_bytes(), base_before)

            # Valid external CSV (conflict on row 0 + new Arabic override on row 1)
            ext_ok_csv = work / "ext_valid.csv"
            with ext_ok_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(studio.ARABIC_MOVES_UI_REVIEW_COLUMNS), lineterminator="\n")
                writer.writeheader()
                r0_ok = dict(base_rows[0])
                r0_ok["human_approved_arabic_dub"] = "ضربة متعارضة"
                r1_ok = dict(base_rows[1])
                r1_ok["human_approved_arabic_dub"] = "التسديدة المزدوجة المعتمدة"
                writer.writerows([r0_ok, r1_ok])

            merged_rep = studio.preview_and_merge_arabic_review_csv(
                base_csv,
                ext_ok_csv,
                preserve_existing_approved=True,
                apply=True,
                backup_before_write=True,
            )
            self.assertTrue(merged_rep["ok"])
            self.assertTrue(merged_rep["applied"])
            self.assertEqual(merged_rep["changed_count"], 1)
            self.assertEqual(merged_rep["conflict_count"], 1)
            self.assertIsNotNone(merged_rep["backup_path"])
            self.assertTrue(Path(merged_rep["backup_path"]).is_file())
            self.assertEqual(Path(merged_rep["backup_path"]).read_bytes(), base_before)
            self.assertTrue(base_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

            after_rows = studio.load_arabic_moves_and_ui_review_csv(base_csv)
            self.assertEqual(after_rows[0]["human_approved_arabic_dub"], "الضربة الموجودة")
            self.assertEqual(after_rows[1]["human_approved_arabic_dub"], "التسديدة المزدوجة المعتمدة")

    def test_block69_recovery_diagnostics_quick_fix_and_host_smoke(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_b69_recovery_smoke_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)

            # Preserve human Arabic translation while injecting 3 recoverable workspace issues
            rev_csv = kit_dir / "arabic_moves_and_ui_review.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            human_ar = "تسديدة النمر المعتمد"
            rev_rows[0]["human_approved_arabic_dub"] = human_ar
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv, create_backup=False)
            raw_no_bom = rev_csv.read_bytes()[3:]  # strip UTF-8 BOM
            rev_csv.write_bytes(raw_no_bom)
            self.assertFalse(rev_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

            rules_path = kit_dir / "rules.json"
            rules_path.write_text(
                json.dumps({"preset": "custom", "halftime_recovery_percent": -50, "carrier_speed_scale_permille": 9999}),
                encoding="utf-8",
            )

            audio_manifest = kit_dir / "audio_pack" / "audio_manifest.json"
            audio_manifest.parent.mkdir(parents=True, exist_ok=True)
            audio_manifest.write_text(json.dumps({"track_overrides": {}}), encoding="utf-8")

            pre_audit = studio.audit_and_repair_mod_workspace(kit_dir, asset_root=kit_dir, apply_fixes=False)
            self.assertFalse(pre_audit["ok"])
            self.assertIn("RULES_BOUNDS_ERROR", {e["code"] for e in pre_audit["errors"]})
            fix_ids = {fx["fix_id"] for fx in pre_audit["available_fixes"]}
            self.assertTrue(
                {"rewrite_csv_utf8_bom", "normalize_rules_bounds", "repair_audio_manifest_defaults"} <= fix_ids,
                f"Missing expected quick-fix IDs: {fix_ids}",
            )

            repaired = studio.audit_and_repair_mod_workspace(kit_dir, asset_root=kit_dir, apply_fixes=True)
            self.assertTrue(repaired["ok"], f"Workspace still invalid after quick-fix: {repaired['errors']}")
            fix_res = repaired["fix_result"]
            self.assertIsNotNone(fix_res)
            self.assertEqual(fix_res["applied_count"], 3)
            self.assertEqual(len(fix_res["backups"]), 3)
            for bkp in fix_res["backups"]:
                self.assertTrue(Path(bkp).is_file())

            # Human Arabic dub was preserved verbatim and BOM + bounds + audio manifest repaired
            self.assertTrue(rev_csv.read_bytes().startswith(b"\xef\xbb\xbf"))
            repaired_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            self.assertEqual(repaired_rows[0]["human_approved_arabic_dub"], human_ar)

            fixed_rules = json.loads(rules_path.read_text(encoding="utf-8"))
            self.assertGreaterEqual(fixed_rules["halftime_recovery_percent"], 0)
            self.assertLessEqual(fixed_rules["carrier_speed_scale_permille"], 5000)

            fixed_audio = json.loads(audio_manifest.read_text(encoding="utf-8"))
            self.assertEqual(fixed_audio["format_version"], 1)
            self.assertTrue(fixed_audio["pack_name"])

            post_audit = studio.audit_and_repair_mod_workspace(kit_dir, asset_root=kit_dir, apply_fixes=False)
            self.assertTrue(post_audit["ok"])
            self.assertEqual(post_audit["errors"], [])
            self.assertEqual(post_audit["available_fixes"], [])

            # Headless host smoke dry-run across SDL2 and Win32
            for host_name, lang_flag in (("sdl", "--lang"), ("win32", "--language")):
                smoke_dry = studio.run_exported_mod_host_smoke(
                    kit_dir,
                    kit_dir,
                    host=host_name,
                    preview_scene="campaign_intro",
                    repo_root=REPO_ROOT,
                    dry_run=True,
                )
                self.assertTrue(smoke_dry["ok"])
                self.assertTrue(smoke_dry["skipped"])
                self.assertTrue(smoke_dry["validator_valid"])
                for lang in ("en", "ar", "ja"):
                    cmd = smoke_dry["commands"][lang]
                    self.assertIn("--no-audio", cmd)
                    self.assertIn("--render-check", cmd)
                    self.assertLess(cmd.index("--no-audio"), cmd.index("--render-check"))
                    self.assertIn(lang_flag, cmd)
                    self.assertEqual(cmd[cmd.index(lang_flag) + 1], lang)

            # Also execute live SDL2 EN/AR/JA smoke render when host + analysis packs exist locally
            sdl_dry = studio.run_exported_mod_host_smoke(
                kit_dir,
                kit_dir,
                host="sdl",
                preview_scene="campaign_intro",
                repo_root=REPO_ROOT,
                dry_run=True,
            )
            if "Dry-run host smoke" in (sdl_dry.get("skip_reason") or ""):
                live_res = studio.run_exported_mod_host_smoke(
                    kit_dir,
                    kit_dir,
                    host="sdl",
                    preview_scene="campaign_intro",
                    repo_root=REPO_ROOT,
                    dry_run=False,
                )
                self.assertTrue(live_res["ok"])
                self.assertFalse(live_res["skipped"])
                self.assertEqual(live_res["distinct_count"], 3)

    def test_block71_release_summary_and_arabic_rtl_fit(self) -> None:
        # 1. Verify preview_arabic_line_fit_diagnostics across actor, special_move, ui, dialogue budgets
        fit_actor = studio.preview_arabic_line_fit_diagnostics("كابتن ماجد", category="actor")
        self.assertEqual(fit_actor["budget_kind"], "actor")
        self.assertEqual(fit_actor["badge_label"], "FITS")
        self.assertEqual(fit_actor["rtl_alignment"], "right")

        # actor: rec=14, wrap_max=18 (MAX_CLASSIC_HUD_NAME_COLUMNS)
        tight_move = studio.preview_arabic_line_fit_diagnostics("تسديدة الصقر السريعة", category="special_move")
        self.assertEqual(tight_move["budget_kind"], "special_move")
        self.assertEqual(tight_move["badge_label"], "TIGHT")

        wrap_ui = studio.preview_arabic_line_fit_diagnostics(
            "إعدادات التشكيلة والخطط المتقدمة الطويلة جدا للشاشة",
            category="ui",
        )
        self.assertEqual(wrap_ui["budget_kind"], "ui")
        self.assertEqual(wrap_ui["badge_label"], "LIKELY_WRAP")

        wrap_dlg = studio.preview_arabic_line_fit_diagnostics(
            "السطر الأول\nالسطر الثاني\nالسطر الثالث\nالسطر الرابع",
            category="dialogue",
        )
        self.assertEqual(wrap_dlg["budget_kind"], "dialogue")
        self.assertEqual(wrap_dlg["badge_label"], "LIKELY_WRAP")

        batch_fit = studio.preview_arabic_line_fit_diagnostics(
            "",
            dub_template_rows=[
                {"type_id": "1", "current_arabic_default": "ماجد", "human_arabic_dub": "كابتن ماجد"},
                {"type_id": "2", "current_arabic_default": "ياسين", "human_arabic_dub": "اسم طويل جدا يتجاوز الحد المسموح به"},
            ],
            rows=[
                {"id": "move_drive_shot", "category": "special_move", "current_arabic_draft": "التسديدة اللولبية", "human_approved_arabic_dub": ""},
                {"id": "move_tiger_shot", "category": "special_move", "current_arabic_draft": "تسديدة النمر", "human_approved_arabic_dub": "تسديدة الصقر السريعة"},
            ],
        )
        self.assertEqual(batch_fit["checked_count"], 4)
        self.assertGreaterEqual(batch_fit["fits_count"], 2)
        self.assertGreaterEqual(batch_fit["tight_count"], 1)
        self.assertGreaterEqual(batch_fit["likely_wrap_count"], 1)
        self.assertIn("RTL Line-Fit", batch_fit["batch_summary"])

        # 2. Build custom mod workspace with kit palette, move/stat/rule deltas, campaign bracket & Arabic dub approvals
        with tempfile.TemporaryDirectory(prefix="captain_b71_release_summary_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            out_pack = work / "exported_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            project = studio.import_classic_mod_bundle(kit_dir)["project"]

            applied_kit = studio.apply_team_kit_palette_to_project(
                project,
                {
                    "preset": "custom",
                    "home_primary": "#0F4C81",
                    "home_trim": "#FFFFFF",
                    "away_primary": "#B91C1C",
                    "away_trim": "#FDE047",
                    "gk_primary": "#15803D",
                    "gk_trim": "#FFFFFF",
                    "emblem_accent": "#F59E0B",
                },
            )

            # Mutate actor #1 Arabic display name so project diff appears vs baseline
            chars_doc = project.characters.to_dict()
            chars_doc["characters"][0]["names"]["ar"] = "كابتن ماجد المميز"
            project.characters = studio.CharacterCatalog.from_dict(chars_doc)

            rev_csv = kit_dir / "arabic_moves_and_ui_review.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            rev_rows[0]["human_approved_arabic_dub"] = "التسديدة اللولبية الخارقة"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv, create_backup=False)

            dub_csv = kit_dir / "arabic_dub_template.csv"
            with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            dub_rows[0]["human_arabic_dub"] = "كابتن ماجد"
            studio.save_arabic_dub_template_csv(dub_rows, dub_csv, create_backup=False)

            rules_cfg = {"preset": "hard", "halftime_recovery_percent": 90, "carrier_speed_scale_permille": 1080}
            studio.export_classic_mod_pack(
                project,
                out_pack,
                kit_dir,
                team_lineup=applied_kit["team_lineup"],
                rules_config=rules_cfg,
                stage_overrides=(),
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
            )
            studio.save_special_move_balance_to_roster_override(
                out_pack,
                [{"key": "drive_shot", "base_power": 195, "stamina_cost": 185}],
                create_backup=False,
            )
            shutil.copy2(rev_csv, out_pack / "arabic_moves_and_ui_review.csv")
            shutil.copy2(dub_csv, out_pack / "arabic_dub_template.csv")

            rel_rep = studio.generate_mod_release_summary_markdown(
                out_pack,
                project=project,
                team_lineup=applied_kit["team_lineup"],
                rules_config=rules_cfg,
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                review_rows=rev_rows,
                dub_template_rows=dub_rows,
                write=True,
            )
            self.assertTrue(rel_rep["ok"])
            self.assertTrue(rel_rep["validator_valid"])
            self.assertTrue(rel_rep["validator_sha256"])
            self.assertGreaterEqual(rel_rep["arabic_audit"]["approved"], 2)
            self.assertGreater(rel_rep["arabic_audit"]["needs_human_review"], 0)
            self.assertGreaterEqual(len(rel_rep["campaign_stages"]), 5)

            summary_path = Path(rel_rep["output_path"])
            self.assertEqual(summary_path, out_pack / "MOD_RELEASE_SUMMARY.md")
            self.assertTrue(summary_path.is_file())
            md_text = summary_path.read_text(encoding="utf-8")
            self.assertIn("#0F4C81", md_text)
            self.assertIn("#FFFFFF", md_text)
            self.assertIn(rel_rep["validator_sha256"], md_text)
            self.assertIn("Campaign Bracket", md_text)

            # Writing MOD_RELEASE_SUMMARY.md inside out_pack preserves classic_mod_validator cleanliness
            val_after = validator.validate_pack(out_pack)
            self.assertTrue(val_after["valid"], f"Validator rejected mod pack with MOD_RELEASE_SUMMARY.md: {val_after}")
            self.assertEqual(val_after["errors"], [])

    def test_block73_exported_pack_reimport_and_batch_approve(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_b73_reimport_batch_") as tmp:
            work = Path(tmp)
            kit_dir = work / "kit_ws"
            out_pack = work / "exported_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", kit_dir)
            project = studio.import_classic_mod_bundle(kit_dir)["project"]

            applied_kit = studio.apply_team_kit_palette_to_project(
                project,
                {
                    "preset": "custom",
                    "home_primary": "#0F4C81",
                    "home_trim": "#FFFFFF",
                    "away_primary": "#B91C1C",
                    "away_trim": "#FDE047",
                    "gk_primary": "#15803D",
                    "gk_trim": "#FFFFFF",
                    "emblem_accent": "#F59E0B",
                },
            )
            rules_cfg = {"preset": "hard", "halftime_recovery_percent": 90, "carrier_speed_scale_permille": 1080}
            studio.export_classic_mod_pack(
                project,
                out_pack,
                kit_dir,
                team_lineup=applied_kit["team_lineup"],
                rules_config=rules_cfg,
                stage_overrides=(),
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                synth_audio_cues=("referee_whistle_short",),
            )
            shutil.copy2(kit_dir / "arabic_dub_template.csv", out_pack / "arabic_dub_template.csv")
            shutil.copy2(kit_dir / "arabic_moves_and_ui_review.csv", out_pack / "arabic_moves_and_ui_review.csv")
            pre_manifest = (out_pack / "manifest.json").read_bytes()

            loaded = studio.load_exported_mod_pack_into_project(out_pack)
            self.assertTrue(loaded["validator_report"]["valid"])
            self.assertTrue(loaded["validator_sha256"])
            self.assertEqual(loaded["kit_palette"]["hex"]["home_primary"], "#0F4C81")
            self.assertEqual(loaded["kit_palette"]["hex"]["home_trim"], "#FFFFFF")
            self.assertEqual(loaded["rules_config"]["preset"], "hard")
            self.assertEqual(len(loaded.get("campaign_bracket") or loaded.get("stage_overrides") or ()), 5)
            self.assertGreaterEqual(len(loaded["project"].scenes), 1)
            self.assertIn("referee_whistle_short", loaded.get("audio_routes") or {})
            self.assertTrue(Path(loaded["arabic_csv_refs"]["dub_template_csv"]).is_file())
            self.assertTrue(Path(loaded["arabic_csv_refs"]["review_csv"]).is_file())
            self.assertEqual((out_pack / "manifest.json").read_bytes(), pre_manifest)

            # Corrupt & path-traversal exported packs are rejected atomically without mutating state
            bad_pack = work / "bad_pack"
            shutil.copytree(out_pack, bad_pack)
            (bad_pack / "manifest.json").write_text("{corrupt", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.load_exported_mod_pack_into_project(bad_pack)

            trav_pack = work / "trav_pack"
            shutil.copytree(out_pack, trav_pack)
            tdoc = json.loads((trav_pack / "manifest.json").read_text(encoding="utf-8"))
            tdoc.setdefault("layers", {})["rules"] = "../escape.json"
            (trav_pack / "manifest.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.load_exported_mod_pack_into_project(trav_pack)

            # validate_and_batch_approve_arabic_rows: atomic rejection vs valid selective approval
            rev_rows = loaded["arabic_csv_refs"]["review_rows"]
            snapshot_rows = copy.deepcopy(rev_rows)
            with self.assertRaises(studio.ValidationError):
                studio.validate_and_batch_approve_arabic_rows(
                    rev_rows,
                    {"move_drive_shot": "التسديدة اللولبية", "move_twin_shot": "ASCII Only"},
                )
            with self.assertRaises(studio.ValidationError):
                studio.validate_and_batch_approve_arabic_rows(
                    rev_rows,
                    {"move_drive_shot": "ØªØ³Ø¯ÙŠØ¯Ø©"},
                )
            self.assertEqual(rev_rows, snapshot_rows)

            updated, batch_rep = studio.validate_and_batch_approve_arabic_rows(
                rev_rows,
                {"move_drive_shot": "التسديدة اللولبية المعتمدة", "move_twin_shot": ""},
                mark_verified_note=True,
            )
            self.assertTrue(batch_rep["ok"])
            self.assertEqual(batch_rep["newly_applied_ids"], ["move_drive_shot"])
            self.assertEqual(batch_rep["approved_count"], 1)
            self.assertEqual(batch_rep["preserved_empty_count"], len(rev_rows) - 1)
            self.assertEqual(updated[0]["human_approved_arabic_dub"], "التسديدة اللولبية المعتمدة")
            self.assertEqual(updated[1]["human_approved_arabic_dub"], "")

    def test_block75_balance_pacing_comparator_and_next_unapproved_arabic(self) -> None:
        # 1. Balanced config -> zero pacing alerts (non-blocking)
        bal_rep = studio.compute_mod_balance_delta_table(
            rules_config={"preset": "original"},
            special_moves=[{"key": "move_drive_shot", "base_power": 180, "stamina_cost": 200}],
        )
        self.assertTrue(bal_rep["ok"])
        self.assertTrue(bal_rep["non_blocking"])
        self.assertEqual(bal_rep["alert_count"], 0)
        self.assertEqual(bal_rep["alerts"], [])

        # 2. Extreme carrier speed (> 2000‰), speed gap (> 800‰), and low-guts special spam -> alerts emitted cleanly
        ext_rep = studio.compute_mod_balance_delta_table(
            rules_config={"preset": "custom", "carrier_speed_scale_permille": 2400, "defender_speed_scale_permille": 1000},
            special_moves=[{"key": "move_drive_shot", "base_power": 280, "stamina_cost": 100}],
        )
        self.assertTrue(ext_rep["ok"])
        self.assertTrue(ext_rep["non_blocking"])
        self.assertGreaterEqual(ext_rep["delta_count"], 2)
        self.assertGreaterEqual(ext_rep["alert_count"], 3)
        alert_ids = {a["id"] for a in ext_rep["alerts"]}
        self.assertIn("carrier_speed_scale_permille", alert_ids)
        self.assertIn("speed_gap", alert_ids)
        self.assertIn("move_101", alert_ids)

        # 3. next_unapproved_arabic_row advances across move/UI + actor rows without modifying CSV inputs
        rev_rows = [
            {
                "id": "move_drive_shot",
                "category": "special_move",
                "english": "Drive Shot",
                "japanese": "ドライブシュート",
                "current_arabic_draft": "التسديدة اللولبية",
                "human_approved_arabic_dub": "التسديدة اللولبية المعتمدة",
            },
            {
                "id": "move_twin_shot",
                "category": "special_move",
                "english": "Twin Shot",
                "japanese": "ツインシュート",
                "current_arabic_draft": "التسديدة المزدوجة",
                "human_approved_arabic_dub": "",
            },
        ]
        dub_rows = [
            {
                "type_id": "1",
                "english": "Tsubasa Oozora",
                "japanese": "大空翼",
                "current_arabic_default": "تسوباسا أوزورا",
                "human_arabic_dub": "كابتن ماجد",
            },
            {
                "type_id": "2",
                "english": "Taro Misaki",
                "japanese": "岬太郎",
                "current_arabic_default": "تارو ميساكي",
                "human_arabic_dub": "",
            },
        ]
        rev_snap = copy.deepcopy(rev_rows)
        dub_snap = copy.deepcopy(dub_rows)

        step1 = studio.next_unapproved_arabic_row(rev_rows, dub_template_rows=dub_rows)
        self.assertTrue(step1["found"])
        self.assertEqual(step1["remaining_count"], 2)
        self.assertEqual(step1["entry"]["id"], "move_twin_shot")
        self.assertEqual(step1["entry"]["line_fit"]["rtl_alignment"], "right")

        step2 = studio.next_unapproved_arabic_row(rev_rows, dub_template_rows=dub_rows, after_id="move_twin_shot")
        self.assertTrue(step2["found"])
        self.assertEqual(step2["entry"]["source"], "arabic_dub_template.csv")
        self.assertEqual(step2["entry"]["id"], "actor_2")
        self.assertEqual(step2["entry"]["line_fit"]["rtl_alignment"], "right")

        # Input lists remain untouched
        self.assertEqual(rev_rows, rev_snap)
        self.assertEqual(dub_rows, dub_snap)

        # When all entries are approved -> found=False
        rev_done = [dict(r, human_approved_arabic_dub="معتمد") for r in rev_rows]
        dub_done = [dict(r, human_arabic_dub="معتمد") for r in dub_rows]
        step_done = studio.next_unapproved_arabic_row(rev_done, dub_template_rows=dub_done)
        self.assertFalse(step_done["found"])
        self.assertEqual(step_done["remaining_count"], 0)
        self.assertIsNone(step_done["entry"])

    def test_block77_cross_layer_reference_validator_and_draft_snapshot(self) -> None:
        # 1. Clean baseline starter kit passes validate_mod_cross_references with 0 errors
        starter_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        clean_rep = studio.validate_mod_cross_references(starter_kit)
        self.assertTrue(clean_rep["ok"], clean_rep["formatted_report"])
        self.assertEqual(clean_rep["errors_count"], 0)

        # 2. Catch DANGLING_TRIGGER_SCENE, UNKNOWN_TRIGGER_AUDIO_CUE, UNKNOWN_STORY_AUDIO_CUE,
        #    INVALID_CHOICE_JUMP, and MISSING_SPECIAL_MOVE_REF with plain-English suggestions
        bad_rep = studio.validate_mod_cross_references(
            triggers_doc={
                "rules": [
                    {
                        "rule_id": "bad_rule",
                        "then": [
                            {"kind": "play_cutscene", "scene_id": "missing_scene_target"},
                            {"kind": "play_audio", "cue_id": "bogus_trigger_cue"},
                        ],
                    }
                ]
            },
            story_doc={
                "entry_scene_id": "start",
                "scenes": [
                    {
                        "scene_id": "start",
                        "default_bgm_cue": "bogus_story_bgm",
                        "lines": [
                            {
                                "speaker": {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
                                "body": {"en": "Go", "ar": "هيا", "ja": "行こう"},
                                "choices": [
                                    {
                                        "choice_id": "bad_jump",
                                        "label": {"en": "Jump", "ar": "قفز", "ja": "ジャンプ"},
                                        "next_scene_id": "nonexistent_choice_scene",
                                    }
                                ],
                            }
                        ],
                    }
                ],
            },
            roster_doc={
                "players": [
                    {"actor_id": 1, "special_move_id": 99999},
                ]
            },
        )
        self.assertFalse(bad_rep["ok"])
        codes = {f["code"] for f in bad_rep["findings"]}
        self.assertTrue(
            {
                "DANGLING_TRIGGER_SCENE",
                "UNKNOWN_TRIGGER_AUDIO_CUE",
                "UNKNOWN_STORY_AUDIO_CUE",
                "INVALID_CHOICE_JUMP",
                "MISSING_SPECIAL_MOVE_REF",
            }
            <= codes,
            f"Missing expected cross-reference codes: {codes}",
        )
        for finding in bad_rep["findings"]:
            self.assertTrue(finding.get("suggestion", "").strip(), f"Empty suggestion in {finding}")

        # 3. Opt-in draft snapshot save & restore inside an isolated temp directory (never examples/)
        with tempfile.TemporaryDirectory(prefix="captain_b77_draft_snap_") as tmp:
            ws = Path(tmp) / "draft_ws"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", ws)
            project = studio.import_classic_mod_bundle(ws)["project"]
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(ws / "arabic_moves_and_ui_review.csv")
            lineup = studio.default_team_lineup()

            # Missing snapshot fails cleanly
            with self.assertRaises(studio.ValidationError):
                studio.restore_studio_draft_snapshot(ws)

            save_rep = studio.save_studio_draft_snapshot(
                ws,
                project=project,
                team_lineup=lineup,
                rules_config={"preset": "hard", "halftime_recovery_percent": 90},
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                shader_preset="crt_scanlines",
                review_rows=rev_rows[:3],
                notes="QA opt-in draft check",
            )
            self.assertTrue(save_rep["ok"])
            snap_file = Path(save_rep["snapshot_path"])
            self.assertEqual(snap_file, ws / ".studio_backups" / "draft_session.json")
            self.assertTrue(snap_file.is_file())

            restored = studio.restore_studio_draft_snapshot(ws)
            self.assertTrue(restored["ok"])
            self.assertEqual(restored["project"].manifest.to_dict()["pack_id"], project.manifest.to_dict()["pack_id"])
            self.assertEqual(restored["rules_config"]["preset"], "hard")
            self.assertEqual(restored["shader_preset"], "crt_scanlines")
            self.assertEqual(len(restored["campaign_bracket"]), 5)
            self.assertEqual(len(restored["review_rows"]), 3)
            self.assertEqual(restored["notes"], "QA opt-in draft check")

            # Corrupt draft snapshot raises ValidationError cleanly
            snap_file.write_text("{corrupt_json", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.restore_studio_draft_snapshot(ws)

    def test_block79_stage_ai_tactics_and_dual_csv_summary(self) -> None:
        # 1. Valid Rival AI formation stances preserved cleanly under strict=True
        for stance in ("balanced", "pressing", "counter", "defensive", "all_out_attack"):
            res = studio.normalize_stage_ai_tactics_profile(
                {
                    "stage_id": 4,
                    "formation_stance": stance,
                    "pressure_intensity_pct": 165,
                    "keeper_aggression_bias": 25,
                    "signature_move_freq_pct": 140,
                },
                strict=True,
            )
            self.assertTrue(res["ok"])
            self.assertEqual(res["clamped_fields"], [])
            self.assertEqual(res["profile"]["formation_stance"], stance)
            self.assertEqual(res["profile"]["pressure_intensity_pct"], 165)

        # 2. strict=False clamps out-of-range inputs; strict=True rejects them
        bad_profile = {
            "stage_id": 99,
            "formation_stance": "unknown_stance",
            "pressure_intensity_pct": 999,
            "keeper_aggression_bias": -200,
            "signature_move_freq_pct": -10,
        }
        clamped = studio.normalize_stage_ai_tactics_profile(bad_profile, strict=False)
        self.assertTrue(clamped["ok"])
        self.assertEqual(clamped["profile"]["stage_id"], 33)
        self.assertEqual(clamped["profile"]["formation_stance"], "balanced")
        self.assertEqual(clamped["profile"]["pressure_intensity_pct"], 300)
        self.assertEqual(clamped["profile"]["keeper_aggression_bias"], -50)
        self.assertEqual(clamped["profile"]["signature_move_freq_pct"], 0)
        self.assertEqual(
            set(clamped["clamped_fields"]),
            {"stage_id", "formation_stance", "pressure_intensity_pct", "keeper_aggression_bias", "signature_move_freq_pct"},
        )

        with self.assertRaises(studio.ValidationError):
            studio.normalize_stage_ai_tactics_profile({"formation_stance": "unknown_stance"}, strict=True)
        with self.assertRaises(studio.ValidationError):
            studio.normalize_stage_ai_tactics_profile({"pressure_intensity_pct": 999}, strict=True)

        # 3. summarize_arabic_translation_bundle read-only aggregation on starter kit & temp reviewed kit
        starter_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        dub_before = (starter_kit / "arabic_dub_template.csv").read_bytes()
        rev_before = (starter_kit / "arabic_moves_and_ui_review.csv").read_bytes()

        base_sum = studio.summarize_arabic_translation_bundle(starter_kit)
        self.assertTrue(base_sum["ok"])
        self.assertEqual(base_sum["totals"]["total"], 123)
        self.assertGreaterEqual(base_sum["totals"]["reviewed"], 0)
        self.assertLessEqual(base_sum["totals"]["reviewed"], 123)
        self.assertEqual(
            base_sum["totals"]["reviewed"] + base_sum["totals"]["human_pending"],
            123,
        )
        self.assertEqual(
            [g["group"] for g in base_sum["groups"]],
            ["Actors", "Special Moves", "Menus", "HUD", "Cutscene & Campaign"],
        )
        # Read-only guarantee on starter CSVs
        self.assertEqual((starter_kit / "arabic_dub_template.csv").read_bytes(), dub_before)
        self.assertEqual((starter_kit / "arabic_moves_and_ui_review.csv").read_bytes(), rev_before)

        with tempfile.TemporaryDirectory(prefix="captain_b79_dual_csv_") as tmp:
            ws = Path(tmp) / "dual_csv_ws"
            shutil.copytree(starter_kit, ws)
            _blank_temp_human_dubs(ws)

            blank_sum = studio.summarize_arabic_translation_bundle(ws)
            self.assertEqual(blank_sum["totals"]["reviewed"], 0)
            self.assertEqual(blank_sum["totals"]["human_pending"], 123)

            with (ws / "arabic_dub_template.csv").open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = list(csv.DictReader(fh))
            dub_rows[0]["human_arabic_dub"] = "كابتن ماجد"
            studio.save_arabic_dub_template_csv(dub_rows, ws / "arabic_dub_template.csv", create_backup=False)

            rev_rows = studio.load_arabic_moves_and_ui_review_csv(ws / "arabic_moves_and_ui_review.csv")
            rev_rows[0]["human_approved_arabic_dub"] = "التسديدة اللولبية المعتمدة"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, ws / "arabic_moves_and_ui_review.csv", create_backup=False)

            ws_dub_bytes = (ws / "arabic_dub_template.csv").read_bytes()
            ws_rev_bytes = (ws / "arabic_moves_and_ui_review.csv").read_bytes()

            up_sum = studio.summarize_arabic_translation_bundle(ws)
            self.assertTrue(up_sum["ok"])
            self.assertEqual(up_sum["totals"]["total"], 123)
            self.assertEqual(up_sum["totals"]["reviewed"], 2)
            self.assertEqual(up_sum["totals"]["human_pending"], 121)
            by_grp = {g["group"]: g for g in up_sum["groups"]}
            self.assertEqual(by_grp["Actors"]["reviewed"], 1)
            self.assertEqual(by_grp["Special Moves"]["reviewed"], 1)
            self.assertEqual((ws / "arabic_dub_template.csv").read_bytes(), ws_dub_bytes)
            self.assertEqual((ws / "arabic_moves_and_ui_review.csv").read_bytes(), ws_rev_bytes)

    def test_block81_pre_export_readiness_and_cleanup_retry(self) -> None:
        import ast
        from unittest import mock

        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        before_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        report = studio.build_pre_export_readiness_report(kit_dir)
        self.assertTrue(report["ok"], report.get("formatted_report"))
        self.assertTrue(report["ready"], report.get("formatted_report"))
        self.assertIn(report["status"], ("ready", "warnings"))
        self.assertIsInstance(report["checks"], list)
        self.assertGreaterEqual(len(report["checks"]), 4)
        self.assertTrue(str(report.get("formatted_report", "")).strip())
        check_ids = {c["id"] for c in report["checks"]}
        self.assertTrue(
            {"cross_references", "balance_pacing", "arabic_dual_csv", "stage_ai_tactics"}.issubset(check_ids)
        )
        after_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        self.assertEqual(before_snapshot, after_snapshot, "build_pre_export_readiness_report mutated starter kit")

        with tempfile.TemporaryDirectory(prefix="captain_block81_qa_") as tmp:
            kit_copy = Path(tmp) / "kit_copy"
            shutil.copytree(kit_dir, kit_copy)
            broken_triggers = {
                "format_version": 1,
                "rules": [
                    {
                        "rule_id": "qa_broken_cross_ref",
                        "when": {"event": "kickoff"},
                        "then": [
                            {"kind": "play_cutscene", "scene_id": "qa_missing_scene"},
                            {"kind": "run_script", "script_id": "qa_missing_script"},
                            {"kind": "play_audio", "cue_id": "qa_missing_cue"},
                        ],
                    }
                ],
            }
            (kit_copy / "triggers.json").write_text(json.dumps(broken_triggers, indent=2), encoding="utf-8")

            blocked = studio.build_pre_export_readiness_report(kit_copy)
            self.assertFalse(blocked["ok"])
            self.assertFalse(blocked["ready"])
            self.assertEqual(blocked["status"], "blocked")
            self.assertGreaterEqual(blocked["cross_references"]["errors_count"], 3)
            self.assertTrue(
                any(c["id"] == "cross_references" and c["status"] == "error" for c in blocked["checks"])
            )
            self.assertTrue(any("[Cross-Ref]" in item for item in blocked["action_items"]))
            self.assertIn("BLOCKED", blocked["formatted_report"])

        def _verify_cleanup_with_class(playtest_cls: type) -> None:
            real_rmtree = shutil.rmtree
            with tempfile.TemporaryDirectory(prefix="captain_cleanup_retry_") as tmp:
                base = Path(tmp)
                pd_transient = playtest_cls(base)
                target_transient = Path(pd_transient.name)
                (target_transient / "last-playtest.cmjpractice").write_bytes(b"transient-lock")

                transient_calls = 0

                def flaky_rmtree(path, *args, **kwargs):
                    nonlocal transient_calls
                    transient_calls += 1
                    if transient_calls <= 2 and not kwargs.get("ignore_errors", False):
                        err = PermissionError(13, "The process cannot access the file because it is being used by another process")
                        err.winerror = 32
                        raise err
                    return real_rmtree(path, *args, **kwargs)

                with mock.patch("shutil.rmtree", side_effect=flaky_rmtree), mock.patch("time.sleep") as mock_sleep:
                    pd_transient.cleanup(max_attempts=5, retry_delay=0.001)
                self.assertEqual(transient_calls, 3)
                self.assertEqual(mock_sleep.call_count, 2)
                self.assertFalse(target_transient.exists())

                pd_locked = playtest_cls(base)
                locked_dir = Path(pd_locked.name)
                (locked_dir / "locked.cmjpractice").write_bytes(b"locked")

                locked_calls = 0

                def always_locked_rmtree(path, *args, **kwargs):
                    nonlocal locked_calls
                    locked_calls += 1
                    if kwargs.get("ignore_errors", False):
                        return None
                    err = PermissionError(13, "Sharing violation")
                    err.winerror = 32
                    raise err

                with mock.patch("shutil.rmtree", side_effect=always_locked_rmtree), mock.patch("time.sleep") as mock_sleep2:
                    pd_locked.cleanup(max_attempts=3, retry_delay=0.001)
                self.assertEqual(locked_calls, 4)  # 3 bounded attempts + 1 final ignore_errors fallback
                self.assertEqual(mock_sleep2.call_count, 2)
                real_rmtree(locked_dir, ignore_errors=True)

        try:
            from tools.rebirth_editor import PlaytestDirectory as DirectPlaytestDirectory  # type: ignore
        except ImportError:
            DirectPlaytestDirectory = None

        if DirectPlaytestDirectory is not None:
            _verify_cleanup_with_class(DirectPlaytestDirectory)
            return

        editor_py = _detect_editor_python()
        if editor_py is not None:
            script = """
import shutil, tempfile, unittest
from pathlib import Path
from unittest import mock
from tools.rebirth_editor import PlaytestDirectory

real_rmtree = shutil.rmtree
with tempfile.TemporaryDirectory(prefix="captain_cleanup_sub_") as tmp:
    base = Path(tmp)
    pd = PlaytestDirectory(base)
    target = Path(pd.name)
    (target / "last-playtest.cmjpractice").write_bytes(b"transient-lock")
    calls = 0
    def flaky_rmtree(path, *args, **kwargs):
        global calls
        calls += 1
        if calls <= 2 and not kwargs.get("ignore_errors", False):
            err = PermissionError(13, "Sharing violation")
            err.winerror = 32
            raise err
        return real_rmtree(path, *args, **kwargs)
    with mock.patch("shutil.rmtree", side_effect=flaky_rmtree), mock.patch("time.sleep") as slp:
        pd.cleanup(max_attempts=5, retry_delay=0.001)
    assert calls == 3, calls
    assert slp.call_count == 2, slp.call_count
    assert not target.exists()

    pd2 = PlaytestDirectory(base)
    target2 = Path(pd2.name)
    (target2 / "locked.cmjpractice").write_bytes(b"locked")
    calls2 = 0
    def locked_rmtree(path, *args, **kwargs):
        global calls2
        calls2 += 1
        if kwargs.get("ignore_errors", False):
            return None
        err = PermissionError(13, "Sharing violation")
        err.winerror = 32
        raise err
    with mock.patch("shutil.rmtree", side_effect=locked_rmtree), mock.patch("time.sleep") as slp2:
        pd2.cleanup(max_attempts=3, retry_delay=0.001)
    assert calls2 == 4, calls2
    assert slp2.call_count == 2, slp2.call_count
    real_rmtree(target2, ignore_errors=True)
"""
            env = dict(os.environ)
            env["QT_QPA_PLATFORM"] = "offscreen"
            existing_pp = env.get("PYTHONPATH", "")
            env["PYTHONPATH"] = os.pathsep.join([str(TOOLS_DIR), str(REPO_ROOT)] + ([existing_pp] if existing_pp else []))
            proc = subprocess.run(
                [str(editor_py), "-c", script],
                cwd=str(REPO_ROOT),
                env=env,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=60,
            )
            self.assertEqual(
                proc.returncode,
                0,
                f"PlaytestDirectory.cleanup check in rebirth-editor-python failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
            )
        else:
            src_path = REPO_ROOT / "tools" / "rebirth_editor.py"
            tree = ast.parse(src_path.read_text(encoding="utf-8"), filename=str(src_path))
            cls_node = next(
                (n for n in tree.body if isinstance(n, ast.ClassDef) and n.name == "PlaytestDirectory"),
                None,
            )
            self.assertIsNotNone(cls_node, "PlaytestDirectory class not found in tools/rebirth_editor.py")
            mod = ast.Module(body=[cls_node], type_ignores=[])
            ast.fix_missing_locations(mod)
            import stat as _stat
            import time as _time

            ns = {"os": os, "shutil": shutil, "stat": _stat, "tempfile": tempfile, "time": _time}
            exec(compile(mod, str(src_path), "exec"), ns)
            _verify_cleanup_with_class(ns["PlaytestDirectory"])

    def test_block83_story_dialogue_fit_and_mod_footprint(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        before_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }

        kit_fit = studio.preview_story_dialogue_fit(kit_dir / "story_pack.json")
        self.assertTrue(kit_fit["ok"])
        self.assertTrue(kit_fit["fits_cleanly"], kit_fit.get("summary"))
        self.assertEqual(kit_fit["overflow_lines"], [])
        self.assertEqual(kit_fit["long_choices"], [])

        clean_fit = studio.preview_story_dialogue_fit(
            speaker={"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
            text={
                "en": "Kickoff! Follow the wing pass.",
                "ar": "بداية المباراة! انطلق نحو الجناح.",
                "ja": "キックオフ！サイドへつなごう。",
            },
            choices=[
                {"choice_id": "pass", "label": {"en": "Pass Wing", "ar": "مرّر للجناح", "ja": "サイドパス"}},
                {"choice_id": "shoot", "label": {"en": "Drive Shot", "ar": "التسديدة اللولبية", "ja": "ドライブシュート"}},
            ],
        )
        self.assertTrue(clean_fit["ok"])
        self.assertTrue(clean_fit["fits_cleanly"], clean_fit.get("summary"))
        self.assertEqual(clean_fit["overflow_lines"], [])
        self.assertEqual(clean_fit["long_choices"], [])

        overflow_fit = studio.preview_story_dialogue_fit(
            speaker={"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
            text={
                "en": " ".join(["Unstoppable midfield charge straight toward the penalty box"] * 4),
                "ar": " ".join(["اندفاع هجومي طويل ومتواصل عبر وسط الملعب نحو منطقة الجزاء الآن"] * 4),
                "ja": "中盤を一気に駆け上がってゴール前まで力強くドリブル突破を仕掛け続けるのだ！" * 2,
            },
            choices=[
                {
                    "choice_id": "oversized",
                    "label": {
                        "en": "Execute an ultra long midfield counterattack decision",
                        "ar": "تنفيذ هجمة مرتدة طويلة جدا عبر منتصف الميدان",
                        "ja": "非常に長い中盤カウンター攻撃の選択肢",
                    },
                }
            ],
        )
        self.assertTrue(overflow_fit["ok"])
        self.assertFalse(overflow_fit["fits_cleanly"])
        overflow_langs = {item["lang"] for item in overflow_fit["overflow_lines"]}
        long_choice_langs = {item["lang"] for item in overflow_fit["long_choices"]}
        self.assertEqual(overflow_langs, {"en", "ar", "ja"})
        self.assertEqual(long_choice_langs, {"en", "ar", "ja"})
        self.assertTrue(any(item["lang"] == "ar" and item["rtl"] is True for item in overflow_fit["overflow_lines"]))
        self.assertTrue(bool(overflow_fit["recommended_split_hint"].strip()))

        footprint = studio.inspect_exported_mod_footprint(kit_dir)
        self.assertTrue(footprint["ok"], footprint.get("formatted_report"))
        self.assertTrue(footprint["valid"], footprint.get("formatted_report"))
        self.assertGreater(footprint["total_bytes"], 0)
        self.assertGreaterEqual(footprint["file_count"], 1)
        self.assertGreaterEqual(footprint["json_file_count"], 1)
        self.assertGreaterEqual(footprint["wav_file_count"], 1)
        self.assertEqual(footprint["error_count"], 0)
        self.assertEqual(footprint["invalid_wavs"], [])
        self.assertTrue(bool(str(footprint.get("formatted_report", "")).strip()))

        after_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        self.assertEqual(before_snapshot, after_snapshot, "Block 83 QA inspection mutated examples/classic_mod_kit")

        with tempfile.TemporaryDirectory(prefix="captain_block83_footprint_") as tmp:
            kit_copy = Path(tmp) / "kit_copy"
            shutil.copytree(kit_dir, kit_copy)
            audio_dir = kit_copy / "audio_pack"
            audio_dir.mkdir(parents=True, exist_ok=True)
            wav_path = audio_dir / "qa_kickoff.wav"
            with wave.open(str(wav_path), "wb") as wf:
                wf.setnchannels(1)
                wf.setsampwidth(2)
                wf.setframerate(22050)
                wf.writeframes(b"\x00\x00" * 256)
            (audio_dir / "audio_manifest.json").write_text(
                json.dumps(
                    {
                        "format_version": 1,
                        "pack_name": "QA Footprint Check",
                        "track_overrides": {"home_possession_bgm": {"path": "qa_kickoff.wav"}},
                    },
                    indent=2,
                ),
                encoding="utf-8",
            )
            wav_fp = studio.inspect_exported_mod_footprint(kit_copy)
            self.assertTrue(wav_fp["ok"], wav_fp.get("formatted_report"))
            self.assertGreaterEqual(wav_fp["wav_file_count"], 3)
            self.assertEqual(wav_fp["invalid_wavs"], [])

            (audio_dir / "qa_corrupt.wav").write_bytes(b"NOT_A_RIFF_WAV")
            bad_fp = studio.inspect_exported_mod_footprint(kit_copy)
            self.assertFalse(bad_fp["ok"])
            self.assertGreaterEqual(bad_fp["error_count"], 1)
            self.assertTrue(any("qa_corrupt.wav" in item["path"] for item in bad_fp["invalid_wavs"]))

    def test_block85_preset_delta_report_and_translator_bookmark(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        before_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }

        base_rules = dict(studio.CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS[0]["rules"])
        base_lineup = studio.default_team_lineup()
        clean_delta = studio.format_preset_delta_summary(
            rules_config=base_rules,
            team_lineup=base_lineup,
            stage_ai_profile={},
            stage_overrides=[],
        )
        self.assertTrue(clean_delta["ok"])
        self.assertFalse(clean_delta["has_deltas"])
        self.assertEqual(clean_delta["total_deltas"], 0)
        self.assertIn("0 differences", clean_delta["summary"])
        self.assertIn("Classic 1990", clean_delta["markdown"])
        self.assertIn("Classic 1990", clean_delta["text"])

        custom_rules = dict(base_rules)
        custom_rules["halftime_recovery_percent"] = 80
        custom_rules["carrier_speed_scale_permille"] = 1150
        custom_lineup = copy.deepcopy(base_lineup)
        custom_lineup["primary_rgb"] = {"r": 210, "g": 24, "b": 42}
        custom_ai = {"stage_id": 7, "formation_stance": "pressing", "pressure_intensity_pct": 125}
        custom_stages = [{"stage_id": 7, "enemy_scale_bps": 11500, "halftime_recovery_percent": 90}]

        md_delta = studio.format_preset_delta_summary(
            rules_config=custom_rules,
            team_lineup=custom_lineup,
            stage_ai_profile=custom_ai,
            stage_overrides=custom_stages,
            format="markdown",
        )
        self.assertTrue(md_delta["ok"])
        self.assertTrue(md_delta["has_deltas"])
        self.assertGreaterEqual(md_delta["total_deltas"], 5)
        self.assertGreaterEqual(len(md_delta["rules_deltas"]), 2)
        self.assertGreaterEqual(len(md_delta["ai_deltas"]), 2)
        self.assertGreaterEqual(len(md_delta["kit_deltas"]), 1)
        self.assertGreaterEqual(len(md_delta["stage_deltas"]), 2)
        self.assertIn("| Category | Setting | Classic 1990 Baseline | Active Preset |", md_delta["markdown"])
        self.assertEqual(md_delta["formatted_report"], md_delta["markdown"])

        txt_delta = studio.format_preset_delta_summary(
            rules_config=custom_rules,
            team_lineup=custom_lineup,
            stage_ai_profile=custom_ai,
            stage_overrides=custom_stages,
            format="text",
        )
        self.assertEqual(txt_delta["formatted_report"], txt_delta["text"])
        self.assertIn("[RULES]", txt_delta["text"])
        self.assertIn("[AI TACTICS]", txt_delta["text"])
        self.assertIn("[KIT / TEAM]", txt_delta["text"])
        self.assertIn("[CAMPAIGN STAGE]", txt_delta["text"])

        with tempfile.TemporaryDirectory(prefix="captain_block85_bookmark_") as tmp:
            ws = Path(tmp) / "ws"
            ws.mkdir()
            cursor = {
                "row_id": "move_drive_shot",
                "category": "Special Moves",
                "status_filter": "pending",
                "search_query": "Drive",
            }
            saved = studio.save_studio_draft_snapshot(
                ws,
                rules_config=custom_rules,
                team_lineup=custom_lineup,
                stage_overrides=custom_stages,
                arabic_review_cursor=cursor,
                notes="Wave BG QA bookmark test",
            )
            self.assertTrue(saved["ok"])
            snap_file = ws / studio.STUDIO_BACKUP_DIR_NAME / "draft_session.json"
            self.assertTrue(snap_file.is_file())
            self.assertEqual(saved["arabic_review_cursor"]["row_id"], "move_drive_shot")

            restored = studio.restore_studio_draft_snapshot(ws)
            self.assertTrue(restored["ok"])
            rcur = restored["arabic_review_cursor"]
            self.assertEqual(rcur["row_id"], "move_drive_shot")
            self.assertEqual(rcur["category"], "Special Moves")
            self.assertEqual(rcur["status_filter"], "pending")
            self.assertEqual(rcur["search_query"], "Drive")

        after_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        self.assertEqual(before_snapshot, after_snapshot, "Block 85 QA test mutated examples/classic_mod_kit")

    def test_block87_arabic_glossary_and_starter_cloner(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        before_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }

        clean = studio.audit_arabic_glossary_consistency(kit_dir)
        self.assertTrue(clean["ok"])
        self.assertEqual(clean["placeholder_count"], 0)
        self.assertEqual(clean["checked_actor_rows"], 63)
        self.assertEqual(clean["checked_review_rows"], 60)
        for finding in clean["findings"]:
            self.assertEqual(finding["severity"], "warning")
            self.assertNotEqual(finding["code"], "LEFTOVER_PLACEHOLDER")

        with tempfile.TemporaryDirectory(prefix="captain_b87_blank_glossary_") as blank_tmp:
            blank_kit = Path(blank_tmp) / "blank_kit"
            shutil.copytree(kit_dir, blank_kit)
            _blank_temp_human_dubs(blank_kit)
            blank_clean = studio.audit_arabic_glossary_consistency(blank_kit)
            self.assertTrue(blank_clean["ok"])
            self.assertEqual(blank_clean["warning_count"], 0, blank_clean.get("formatted_report"))
            self.assertEqual(blank_clean["inconsistent_term_count"], 0)

        dub_rows = [
            {"type_id": "1", "english": "Tsubasa", "japanese": "つばさ", "current_arabic_default": "ماجد", "human_arabic_dub": "ماجد"},
        ]
        rev_rows = [
            {
                "id": "move_drive_shot",
                "category": "Special Moves",
                "english": "Drive Shot",
                "japanese": "ドライブシュート",
                "current_arabic_draft": "تسديدة لولبية",
                "human_approved_arabic_dub": "TODO تسديدة لولبية",
            }
        ]
        bad_story = {
            "scenes": [
                {
                    "scene_id": "sc1",
                    "lines": [
                        {
                            "speaker": {"en": "Tsubasa", "ja": "つばさ", "ar": "تيسوباسا"},
                            "body": {"en": "Shoot!", "ja": "シュート！", "ar": "سدد الكرة"},
                        }
                    ],
                }
            ]
        }
        flagged = studio.audit_arabic_glossary_consistency(
            dub_template_rows=dub_rows,
            review_rows=rev_rows,
            story_pack=bad_story,
        )
        self.assertTrue(flagged["ok"])
        self.assertGreaterEqual(flagged["placeholder_count"], 1)
        self.assertGreaterEqual(flagged["inconsistent_term_count"], 1)
        codes = {f["code"] for f in flagged["findings"]}
        self.assertIn("LEFTOVER_PLACEHOLDER", codes)
        self.assertIn("STORY_SPEAKER_GLOSSARY_MISMATCH", codes)

        with tempfile.TemporaryDirectory(prefix="captain_block87_clone_") as tmp:
            dest = Path(tmp) / "qa_cloned_mod"
            cloned = studio.clone_starter_mod_template(
                kit_dir,
                dest,
                pack_id="qa.cloned.starter",
                name="QA Cloned Mod",
                author="QA Team",
                version="1.2.3",
                repo_root=REPO_ROOT,
            )
            self.assertTrue(cloned["ok"])
            self.assertEqual(cloned["pack_id"], "qa.cloned.starter")
            self.assertEqual(cloned["name"], "QA Cloned Mod")
            self.assertEqual(cloned["author"], "QA Team")
            self.assertEqual(cloned["version"], "1.2.3")
            self.assertTrue(cloned["validator_report"]["valid"])
            self.assertGreaterEqual(cloned["file_count"], 10)

        with self.assertRaises(studio.ValidationError):
            studio.clone_starter_mod_template(kit_dir, kit_dir / "forbidden_sub", repo_root=REPO_ROOT)

        after_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        self.assertEqual(before_snapshot, after_snapshot, "Block 87 QA test mutated examples/classic_mod_kit")

    def test_block89_export_audit_bundle_and_shortcut_guide(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory(prefix="captain_block89_audit_") as tmp:
            out1 = Path(tmp) / "out1"
            out2 = Path(tmp) / "out2"
            res1 = studio.build_export_audit_bundle(kit_dir, output_dir=out1, write=True)
            res2 = studio.build_export_audit_bundle(kit_dir, output_dir=out2, write=True)
            self.assertTrue(res1["ok"])
            self.assertTrue(res1["ready"])
            self.assertTrue(bool(res1["mod_sha256"]))
            self.assertEqual(res1["bundle"]["kind"], "captain_export_audit_bundle")
            self.assertTrue((out1 / "EXPORT_AUDIT_REPORT.json").is_file())
            self.assertTrue((out1 / "EXPORT_AUDIT_REPORT.md").is_file())
            self.assertEqual(
                (out1 / "EXPORT_AUDIT_REPORT.json").read_bytes(),
                (out2 / "EXPORT_AUDIT_REPORT.json").read_bytes(),
            )
            self.assertEqual(
                (out1 / "EXPORT_AUDIT_REPORT.md").read_bytes(),
                (out2 / "EXPORT_AUDIT_REPORT.md").read_bytes(),
            )

        with self.assertRaises(studio.ValidationError):
            studio.build_export_audit_bundle(kit_dir, output_dir=kit_dir, write=True)

        sc_studio = studio.studio_shortcut_reference_text("classic_creator_studio", format="markdown")
        self.assertTrue(sc_studio["ok"])
        self.assertGreaterEqual(sc_studio["count"], 5)
        self.assertIn("Ctrl+S", sc_studio["markdown"])
        sc_rebirth = studio.studio_shortcut_reference_text("rebirth_editor", format="text")
        self.assertTrue(sc_rebirth["ok"])
        self.assertEqual(sc_rebirth["formatted_text"], sc_rebirth["text"])
        self.assertIn("Rebirth Editor", sc_rebirth["text"])

    def test_block91_arabic_revert_and_audio_pcm_details(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        rev_rows = [
            {
                "id": "move_drive_shot",
                "current_arabic_draft": "درايف شوت",
                "human_approved_arabic_dub": "تسديدة معدلة",
                "notes": "draft note",
            },
            {
                "id": "move_tiger_shot",
                "current_arabic_draft": "تايغر شوت",
                "human_approved_arabic_dub": "تسديدة النمر",
                "notes": "keep me",
            },
        ]
        reverted = studio.reset_arabic_review_row_to_default(rev_rows, "move_drive_shot", clear_notes=True)
        self.assertTrue(reverted["ok"])
        self.assertTrue(reverted["found"])
        self.assertEqual(reverted["status"], "human_pending")
        self.assertEqual(reverted["previous_approved"], "تسديدة معدلة")
        self.assertEqual(reverted["preserved_default"], "درايف شوت")
        self.assertEqual(reverted["rows"][0]["human_approved_arabic_dub"], "")
        self.assertEqual(reverted["rows"][0]["notes"], "")
        self.assertEqual(reverted["rows"][1]["human_approved_arabic_dub"], "تسديدة النمر")

        dub_rows = [
            {"type_id": "1", "current_arabic_default": "كابتن ماجد", "human_arabic_dub": "ماجد كامل"}
        ]
        reverted_dub = studio.reset_arabic_review_row_to_default(dub_rows, "1")
        self.assertTrue(reverted_dub["found"])
        self.assertEqual(reverted_dub["preserved_default"], "كابتن ماجد")
        self.assertEqual(reverted_dub["rows"][0]["human_arabic_dub"], "")

        pcm = studio.summarize_audio_pack_details(kit_dir)
        self.assertTrue(pcm["ok"], pcm.get("formatted_report"))
        self.assertGreaterEqual(pcm["valid_wav_count"], 2)
        self.assertEqual(pcm["invalid_wav_count"], 0)
        self.assertGreater(pcm["total_wav_bytes"], 0)
        self.assertGreater(pcm["total_duration_ms"], 0.0)
        for slot in pcm["slots"]:
            self.assertIn(slot["channels"], (1, 2))
            self.assertGreater(slot["sample_rate"], 0)
            self.assertIn(slot["bits_per_sample"], (8, 16))

        bad_pcm = studio.summarize_audio_pack_details(
            audio_routes={"home_possession_bgm": {"mode": "wav", "wav_path": "bad.wav", "wav_bytes": b"BADWAV"}}
        )
        self.assertFalse(bad_pcm["ok"])
        self.assertGreaterEqual(bad_pcm["invalid_wav_count"], 1)

    def test_block93_backup_pruner_and_tier_filter(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        with self.assertRaises(studio.ValidationError):
            studio.prune_studio_backups(kit_dir, keep_count=2)

        with tempfile.TemporaryDirectory(prefix="captain_block93_prune_") as tmp:
            ws = Path(tmp) / "ws"
            ws.mkdir()
            target_json = ws / "rules.json"
            for idx in range(5):
                target_json.write_text('{"idx": ' + str(idx) + "}\n", encoding="utf-8")
                studio.backup_studio_file(target_json, max_backups=10)
            before_files = studio.list_studio_backups(target_json)
            self.assertEqual(len(before_files), 5)

            dry = studio.prune_studio_backups(target_json, keep_count=2, dry_run=True)
            self.assertTrue(dry["ok"])
            self.assertTrue(dry["dry_run"])
            self.assertEqual(dry["kept_count"], 2)
            self.assertEqual(dry["removed_count"], 3)
            self.assertGreater(dry["freed_bytes"], 0)
            self.assertEqual(len(studio.list_studio_backups(target_json)), 5)

            applied = studio.prune_studio_backups(target_json, keep_count=2, dry_run=False)
            self.assertTrue(applied["ok"])
            self.assertFalse(applied["dry_run"])
            self.assertEqual(applied["kept_count"], 2)
            self.assertEqual(applied["removed_count"], 3)
            self.assertGreater(applied["freed_bytes"], 0)
            remaining = studio.list_studio_backups(target_json)
            self.assertEqual(len(remaining), 2)
            self.assertEqual([r["filename"] for r in remaining], [r["filename"] for r in before_files[:2]])

        stages = [{"stage_id": s} for s in range(34)]
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "all")["matched_count"], 34)
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "rio_cup")["matched_count"], 6)
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "high_school")["matched_count"], 7)
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "nationals")["matched_count"], 6)
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "europe_tour")["matched_count"], 7)
        self.assertEqual(studio.filter_campaign_stages_by_tier(stages, "world_youth")["matched_count"], 8)

    def test_block95_portable_mod_zip_export_and_verify(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        before_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }

        with self.assertRaises(studio.ValidationError):
            studio.export_mod_pack_zip(kit_dir, kit_dir / "forbidden.zip")

        with tempfile.TemporaryDirectory(prefix="captain_block95_zip_") as tmp:
            root = Path(tmp)
            z1 = root / "starter_mod_1.zip"
            z2 = root / "starter_mod_2.zip"
            res1 = studio.export_mod_pack_zip(kit_dir, z1)
            res2 = studio.export_mod_pack_zip(kit_dir, z2)
            self.assertTrue(res1["ok"])
            self.assertTrue(z1.is_file())
            self.assertGreater(res1["entry_count"], 0)
            self.assertTrue(bool(res1["sha256"]))
            self.assertEqual(res1["sha256"], res2["sha256"])

            with zipfile.ZipFile(z1, "r") as zf:
                names = set(zf.namelist())
                self.assertIn("EXPORT_AUDIT_REPORT.json", names)
                self.assertIn("EXPORT_AUDIT_REPORT.md", names)
                self.assertIn("MOD_RELEASE_SUMMARY.md", names)
                self.assertIn("SHA256SUMS.txt", names)

            ver = studio.verify_mod_pack_zip(z1)
            self.assertTrue(ver["valid"], ver.get("formatted_report"))
            self.assertTrue(ver["ok"])
            self.assertEqual(ver["sha256"], res1["sha256"])
            self.assertEqual(ver["entry_count"], res1["entry_count"])
            self.assertTrue(ver["has_export_audit"])
            self.assertTrue(ver["has_release_summary"])
            self.assertGreater(ver["verified_sha256sums"], 0)

            # Tampered member digest vs SHA256SUMS.txt
            tampered_zip = root / "tampered.zip"
            with zipfile.ZipFile(z1, "r") as src_zf, zipfile.ZipFile(tampered_zip, "w") as dst_zf:
                for info in src_zf.infolist():
                    data = src_zf.read(info.filename)
                    if info.filename == "README.md":
                        data = data + b"\nTAMPERED\n"
                    dst_zf.writestr(info.filename, data)
            ver_tampered = studio.verify_mod_pack_zip(tampered_zip)
            self.assertFalse(ver_tampered["valid"])
            self.assertTrue(len(ver_tampered["errors"]) >= 1)

            # Zip-Slip path traversal
            slip_zip = root / "zip_slip.zip"
            with zipfile.ZipFile(z1, "r") as src_zf, zipfile.ZipFile(slip_zip, "w") as dst_zf:
                for info in src_zf.infolist():
                    dst_zf.writestr(info.filename, src_zf.read(info.filename))
                dst_zf.writestr("../evil.txt", b"escape")
            ver_slip = studio.verify_mod_pack_zip(slip_zip)
            self.assertFalse(ver_slip["valid"])
            self.assertTrue(len(ver_slip["errors"]) >= 1)

            # Forbidden .nes extension inside archive
            nes_zip = root / "forbidden_nes.zip"
            with zipfile.ZipFile(z1, "r") as src_zf, zipfile.ZipFile(nes_zip, "w") as dst_zf:
                for info in src_zf.infolist():
                    dst_zf.writestr(info.filename, src_zf.read(info.filename))
                dst_zf.writestr("payload.nes", b"NES\x1a")
            ver_nes = studio.verify_mod_pack_zip(nes_zip)
            self.assertFalse(ver_nes["valid"])
            self.assertTrue(len(ver_nes["errors"]) >= 1)

        after_snapshot = {
            p.relative_to(kit_dir).as_posix(): p.read_bytes()
            for p in sorted(kit_dir.rglob("*"))
            if p.is_file()
        }
        self.assertEqual(before_snapshot, after_snapshot, "Block 95 QA test mutated examples/classic_mod_kit")

    def test_sprint6_wave_b_gate29_tactics_formations_wires_and_skips_offline(self):
        import importlib.util
        import subprocess

        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            status, detail = vao.run_tactics_formations_differential_if_available(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            missing_rom = Path(tmp) / "missing_rom.nes"
            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / "check_tactics_and_formations_original.py"), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint7_wave_c_gates31_to_33_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            for runner_name, script_name in (
                ("run_stamina_fatigue_differential_if_available", "check_stamina_and_fatigue_original.py"),
                ("run_penalty_campaign_differential_if_available", "check_penalty_and_campaign_original.py"),
                ("run_special_combos_differential_if_available", "check_special_combos_original.py"),
            ):
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint7_wave_b_gate30_collisions_stuns_wires_and_skips_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            status, detail = vao.run_collisions_stuns_differential_if_available(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            missing_rom = Path(tmp) / "missing_rom.nes"
            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / "check_collisions_and_stuns_original.py"), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint7_wave_c_gates31_to_33_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            for runner_name, script_name in (
                ("run_stamina_fatigue_differential_if_available", "check_stamina_and_fatigue_original.py"),
                ("run_penalty_campaign_differential_if_available", "check_penalty_and_campaign_original.py"),
                ("run_special_combos_differential_if_available", "check_special_combos_original.py"),
            ):
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint7_wave_d_gates34_to_35_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            for runner_name, script_name in (
                ("run_movement_intercept_differential_if_available", "check_movement_and_intercept_original.py"),
                ("run_shot_duel_timings_differential_if_available", "check_shot_and_duel_timings_original.py"),
            ):
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint8_wave_a_gates36_to_37_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            for runner_name, script_name in (
                ("run_restarts_formations_differential_if_available", "check_restarts_and_formations_original.py"),
                ("run_cards_clock_conditions_differential_if_available", "check_cards_clock_and_conditions_original.py"),
            ):
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint8_wave_b_gates38_to_39_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            for runner_name, script_name in (
                ("run_keeper_clearance_flow_differential_if_available", "check_keeper_clearance_and_flow_original.py"),
                ("run_ai_strategy_half_end_differential_if_available", "check_ai_strategy_and_half_end_original.py"),
            ):
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint8_wave_c_gate40_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("40. Keeper Punch/Rebound & 34-Stage XP/Pwd 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_keeper_rebound_cross_stage_differential_if_available"
            script_name = "check_keeper_rebound_and_cross_stage_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint8_wave_d_gate41_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("41. Post-Match XP/Routes & Special Encounters 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_postmatch_special_encounters_differential_if_available"
            script_name = "check_postmatch_and_special_encounters_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint9_wave_a_gate42_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("42. Post/Crossbar, Boundary Edges & Shot-Chain 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_post_bar_boundary_edges_differential_if_available"
            script_name = "check_post_bar_and_boundary_edges_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint9_wave_b_gate43_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("43. Boundary Edges, Tactics/Subs & Sudden-Death PK 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_tactics_subs_condition_edges_differential_if_available"
            script_name = "check_tactics_subs_and_condition_edges_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint9_wave_c_gate44_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("44. Aerial Volleys, Keeper Charge & 34-Stage Pursuit 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_aerial_volleys_keeper_charge_differential_if_available"
            script_name = "check_aerial_volleys_and_keeper_charge_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint9_wave_d_gate45_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("45. Wall-Block, Added-Time & 34-Stage XP/Stats 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_wall_block_added_time_xp_differential_if_available"
            script_name = "check_wall_block_and_added_time_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint10_wave_a_gate46_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("46. Keeper Catch/Crit & Fatigue Decay 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_keeper_catch_crit_fatigue_decay_differential_if_available"
            script_name = "check_keeper_catch_crit_and_fatigue_decay_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint10_wave_b_gate47_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("47. Shot-Block Rebound, AI Counter & Outlet 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_shot_block_rebound_ai_counter_differential_if_available"
            script_name = "check_shot_block_rebound_and_ai_counter_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint10_wave_c_gate48_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("48. One-Two, Intercepts, HT Tactics & Special Duel 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_one_two_interceptions_halftime_flow_differential_if_available"
            script_name = "check_one_two_interceptions_and_halftime_flow_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint10_wave_d_gate49_wire_and_skip_offline(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("49. Campaign Password Edges & Late-Whistle 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_campaign_password_edges_late_whistle_differential_if_available"
            script_name = "check_campaign_password_edges_and_late_whistle_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

    def test_sprint11_wave_a_live_e2e_wire_and_audio_self_check_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        e2e_path = repo_root / "tools" / "test_supervisory_e2e_live.py"
        e2e_src = e2e_path.read_text(encoding="utf-8")
        for needle in (
            "sprint11_wave_a_verified",
            "audio_pack_self_check_parity",
            "--audio-pack-self-check",
            "sprite_rim_intensity",
        ):
            self.assertIn(needle, e2e_src)

        spec = importlib.util.spec_from_file_location("test_supervisory_e2e_live", e2e_path)
        e2e_mod = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(e2e_mod)
        sample_doc = {
            "total_cue_count": 26,
            "bgm_cue_count": 10,
            "sfx_cue_count": 16,
            "custom_wav_cue_count": 0,
            "synth_fallback_cue_count": 26,
            "unresolved_cue_count": 0,
            "sample_rate": 44100,
            "peak_pcm_abs": 32767,
            "peak_limit_valid": True,
            "deterministic_pcm_match": True,
            "pcm_digest": "1f88e69ca3d32a2e",
        }
        e2e_mod._validate_audio_pack_self_check_doc(sample_doc, "integrity_test")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_audio_pack_self_check_doc({**sample_doc, "total_cue_count": 12}, "integrity_bad_cnt")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_audio_pack_self_check_doc({**sample_doc, "peak_limit_valid": False}, "integrity_bad_peak")

    def test_sprint11_wave_b_gate50_and_mod_self_check_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec_vao = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec_vao)
        assert spec_vao.loader is not None
        spec_vao.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("50. CPU AI Movement, XP & Match Stats 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_cpu_ai_movement_match_stats_differential_if_available"
            script_name = "check_cpu_ai_movement_and_match_stats_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

        e2e_path = repo_root / "tools" / "test_supervisory_e2e_live.py"
        e2e_src = e2e_path.read_text(encoding="utf-8")
        for needle in (
            "sprint11_wave_b_verified",
            "mod_pack_self_check_parity",
            "--mod-pack-self-check",
            "look_bundle_changed",
            "look_bundle_name_changed",
        ):
            self.assertIn(needle, e2e_src)

        spec_e2e = importlib.util.spec_from_file_location("test_supervisory_e2e_live", e2e_path)
        e2e_mod = importlib.util.module_from_spec(spec_e2e)
        assert spec_e2e.loader is not None
        spec_e2e.loader.exec_module(e2e_mod)
        sample_mod_sc = {
            "all_checks_passed": True,
            "manifest": {
                "has_mod": True,
                "valid": True,
                "pack_id": "example.rebirth.showcase",
                "version": "1.0.0",
                "target_engine_api": "1.0.0",
                "has_scripts": True,
                "has_ruleset": True,
                "declared_layer_count": 7,
                "error": "",
            },
            "sprite_pack": {
                "frames_progressed": True,
                "bgra_rgba_roundtrip_exact": True,
                "frame_hashes_rgba": ["a05ea0fe7a048949", "91e3ad8aa897ec09"],
                "frame_hashes_bgra": ["1c48beac5d5fe06d", "b366bda1cc315fd"],
                "character_assets": {
                    "companion_profile_count": 0,
                    "actor_clip_count": 0,
                    "portrait_clip_count": 0,
                    "unresolved_character_asset_count": 0,
                    "loaded_sprite_count": 0,
                    "reload_fail_count": 0,
                },
            },
            "audio_pack": {
                "total_cue_count": 26,
                "bgm_cue_count": 10,
                "sfx_cue_count": 16,
                "custom_wav_cue_count": 0,
                "synth_fallback_cue_count": 26,
                "unresolved_cue_count": 0,
                "sample_rate": 44100,
                "peak_pcm_abs": 32767,
                "peak_limit_valid": True,
                "deterministic_pcm_match": True,
                "pcm_digest": "1f88e69ca3d32a2e",
            },
            "shader_presets": {
                "builtin_count": 4,
                "all_builtin_valid": True,
                "active_preset": "crisp_integer",
                "active_preset_known": True,
                "builtin_ids": ["crisp_integer", "soft_crt", "scanlines_light", "phosphor_warm"],
                "shader_inventory_digest": "0123456789abcdef",
            },
        }
        e2e_mod._validate_mod_pack_self_check_doc(sample_mod_sc, "integrity_test")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_mod_pack_self_check_doc({**sample_mod_sc, "all_checks_passed": False}, "bad_mod")

    def test_sprint11_wave_c_gate51_and_story_self_check_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec_vao = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec_vao)
        assert spec_vao.loader is not None
        spec_vao.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("51. Keeper Divergence & Combo Shots 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_keeper_divergence_combo_shots_differential_if_available"
            script_name = "check_keeper_divergence_and_combo_shots_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

        e2e_path = repo_root / "tools" / "test_supervisory_e2e_live.py"
        e2e_src = e2e_path.read_text(encoding="utf-8")
        for needle in (
            "sprint11_wave_c_verified",
            "story_self_check_parity",
            "--story-self-check",
            "dof_bloom_changed",
        ):
            self.assertIn(needle, e2e_src)

        spec_e2e = importlib.util.spec_from_file_location("test_supervisory_e2e_live", e2e_path)
        e2e_mod = importlib.util.module_from_spec(spec_e2e)
        assert spec_e2e.loader is not None
        spec_e2e.loader.exec_module(e2e_mod)
        sample_story = {
            "all_checks_passed": True,
            "script_valid": True,
            "script_id": "builtin.classic.34stage",
            "entry_scene_id": "stage01_pre",
            "stage_count": 34,
            "covered_stage_count": 34,
            "halftime_cutscene_stage_count": 34,
            "scene_count": 68,
            "total_line_count": 204,
            "choice_count": 34,
            "branch_target_count": 34,
            "canonical_expressions": ["determined", "focused", "confident", "shocked"],
            "invalid_expression_count": 0,
            "missing_en_count": 0,
            "missing_ar_count": 0,
            "missing_ja_count": 0,
            "story_digest": "0123456789abcdef",
        }
        e2e_mod._validate_story_self_check_doc(sample_story, "integrity_test")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_story_self_check_doc({**sample_story, "covered_stage_count": 33}, "bad_stages")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_story_self_check_doc({**sample_story, "invalid_expression_count": 1}, "bad_expr")

    def test_sprint11_wave_d_gate52_and_self_check_all_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec_vao = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec_vao)
        assert spec_vao.loader is not None
        spec_vao.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("52. Aerial Shots, Foul-Wall & Morale 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_aerial_wall_captain_morale_differential_if_available"
            script_name = "check_aerial_shots_wall_blocks_and_captain_morale_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

        e2e_path = repo_root / "tools" / "test_supervisory_e2e_live.py"
        e2e_src = e2e_path.read_text(encoding="utf-8")
        for needle in (
            "sprint11_wave_d_verified",
            "campaign_self_check_parity",
            "self_check_all_parity",
            "--campaign-self-check",
            "--self-check-all",
            "color_grade_changed",
            "atmosphere_changed",
        ):
            self.assertIn(needle, e2e_src)

        spec_e2e = importlib.util.spec_from_file_location("test_supervisory_e2e_live", e2e_path)
        e2e_mod = importlib.util.module_from_spec(spec_e2e)
        assert spec_e2e.loader is not None
        spec_e2e.loader.exec_module(e2e_mod)
        sample_camp = {
            "schema": "captain.classic.campaign_self_check.v1",
            "all_checks_passed": True,
            "stage_count": 34,
            "covered_stage_count": 34,
            "localized_en_count": 34,
            "localized_ar_count": 34,
            "localized_ja_count": 34,
            "campaign_digest": "0x262106d6ec1e8d34",
            "stages": [{"stage": i + 1} for i in range(34)],
        }
        e2e_mod._validate_campaign_self_check_doc(sample_camp, "integrity_test")
        with self.assertRaises(AssertionError):
            e2e_mod._validate_campaign_self_check_doc({**sample_camp, "localized_ar_count": 33}, "bad_camp")

    def test_sprint12_wave_a_gate53_and_look_bundle_presets_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec_vao = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec_vao)
        assert spec_vao.loader is not None
        spec_vao.loader.exec_module(vao)

        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("53. ET Recovery, 34-Stage Subs & Restart 6502", vao_src)

        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            missing_rom = Path(tmp) / "missing_rom.nes"
            runner_name = "run_extra_time_subs_fatigue_restart_clock_differential_if_available"
            script_name = "check_extra_time_substitution_fatigue_and_restart_clock_original.py"
            status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
            self.assertEqual(status, "SKIPPED")
            self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

            proc = subprocess.run(
                [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                cwd=repo_root,
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
            self.assertIn("SKIPPED:", proc.stdout)

        e2e_src = (repo_root / "tools" / "test_supervisory_e2e_live.py").read_text(encoding="utf-8")
        for needle in (
            "sprint12_wave_a_verified",
            "look_bundle_preset_original_lockout",
            "tsubasa_hd2d_noon",
            "tsubasa_hd2d_night_floodlight",
            "tsubasa_hd2d_rain_derby",
        ):
            self.assertIn(needle, e2e_src)

        studio_src = (repo_root / "tools" / "classic_creator_studio.py").read_text(encoding="utf-8")
        for needle in (
            "SUPERVISORY_HD2D_LOOK_BUNDLE_PRESETS",
            "SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS",
            "tsubasa_hd2d_noon",
            "tsubasa_hd2d_night_floodlight",
            "tsubasa_hd2d_rain_derby",
            "apply_hd2d_look_bundle",
        ):
            self.assertIn(needle, studio_src)

    def test_sprint19_camera_track_auto_trigger_and_gates54_56_contract(self):
        import importlib.util
        repo_root = Path(__file__).resolve().parent.parent
        vao_path = repo_root / "tools" / "verify_all_offline.py"
        spec_vao = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec_vao)
        assert spec_vao.loader is not None
        spec_vao.loader.exec_module(vao)

        self.assertIn("captain-online-relay.exe", vao.ALLOWED_STAGED_NATIVE)
        vao_src = vao_path.read_text(encoding="utf-8")
        self.assertIn("54. PK Shootout Order, Dive/Save & Sudden-Death 6502", vao_src)
        self.assertIn("55. Throw-In, Corner, Goal-Kick & Replay 6502", vao_src)
        self.assertIn("56. Specialist Content & Resolve Bridge", vao_src)
        self.assertIn("timeout=2400", vao_src)
        self.assertIn("timeout=960", vao_src)
        self.assertNotIn("fuzz_classic_human_play", vao_src)

        self.assertEqual(
            vao.SPECIALIST_OFFLINE_SUITE_SCRIPTS,
            (
                "audit_campaign_story_34_stages.py",
                "test_audit_campaign_story_34_stages.py",
                "test_classic_chiptune_sequencer.py",
                "test_classic_cinematic_choreography.py",
                "test_resolve_hd2d_look_bridge.py",
                "test_audit_mod_kit_readiness.py",
            ),
        )

        for runner_name, script_name in (
            ("run_pk_shootout_order_dive_sudden_death_differential_if_available", "check_pk_shootout_order_dive_and_sudden_death_original.py"),
            ("run_throwin_corner_goalkick_replay_parity_differential_if_available", "check_throwin_corner_goalkick_and_replay_parity_original.py"),
        ):
            with tempfile.TemporaryDirectory() as tmp:
                fake_repo = Path(tmp) / "repo"
                fake_repo.mkdir()
                fake_build = Path(tmp) / "build"
                fake_build.mkdir()
                missing_rom = Path(tmp) / "missing_rom.nes"
                status, detail = getattr(vao, runner_name)(fake_repo, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertTrue("SKIPPED" in detail or "Captain-Majid-analysis" in detail)

                proc = subprocess.run(
                    [sys.executable, str(repo_root / "tools" / script_name), "--rom", str(missing_rom)],
                    cwd=repo_root,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, msg=f"{script_name}: {proc.stdout}\n{proc.stderr}")
                self.assertIn("SKIPPED:", proc.stdout)

        studio_src = (repo_root / "tools" / "classic_creator_studio.py").read_text(encoding="utf-8")
        for needle in (
            "SUPERVISORY_HD2D_CAMERA_TRACK_BEATS",
            "SUPERVISORY_BOSS_AUTO_TRIGGER_EVENT_KINDS",
            "build_camera_track_beat_payload",
            "build_boss_auto_trigger_rule",
            "merge_boss_auto_trigger_rules",
            "summarize_camera_track_telemetry",
            "play_camera_track",
            "seek_camera_track",
            "stop_camera_track",
            "arm_boss_auto_trigger",
            "disarm_boss_auto_trigger",
        ):
            self.assertIn(needle, studio_src)

        self.assertEqual(
            studio.build_camera_track_beat_payload("kickoff_sweep", loop=False, seek_frame=12),
            {"beat": "kickoff_sweep", "loop": False, "seek_frame": 12},
        )
        rule = studio.build_boss_auto_trigger_rule("special_shot_launch", "shot_dramatic_push", blend_frames=15, priority=100)
        self.assertEqual(rule["id"], "studio_autocam_special_shot_launch")
        self.assertEqual(rule["camera_track_beat"], "shot_dramatic_push")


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
