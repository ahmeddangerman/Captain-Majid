import csv
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools import classic_creator_studio as studio
from tools import classic_mod_validator as validator

REPO = Path(__file__).resolve().parent.parent
KIT = REPO / "examples" / "classic_mod_kit"


class ClassicModKitTests(unittest.TestCase):
    def test_starter_kit_passes_safety_and_manifest_validation(self):
        manifest_path = KIT / "manifest.json"
        self.assertTrue(manifest_path.is_file())
        manifest = studio.ModManifest.from_json(manifest_path.read_bytes())
        data = manifest.to_dict()
        self.assertEqual(data["schema_version"], 1)
        self.assertEqual(data["license"], "MIT")
        scan_report = studio.scan_pack_tree(KIT)
        self.assertTrue(scan_report.passed, f"Safety violations: {scan_report.violations}")
        errors = []
        files = validator.walk_files(KIT, errors)
        for rel, path in sorted(files.items()):
            validator.audit_file(path, rel, errors)
        self.assertEqual(errors, [], f"Validator file audit errors: {errors}")

        pack_report = validator.validate_pack(KIT)
        self.assertTrue(pack_report["valid"], f"validate_pack errors: {pack_report['errors']}")
        self.assertEqual(pack_report["errors"], [])

        scripts_path = KIT / "scripts.json"
        self.assertTrue(scripts_path.is_file())
        diag = studio.validate_script_pack_json(scripts_path.read_bytes())
        self.assertTrue(diag["valid"], f"scripts.json diagnostics failed: {diag['errors']}")
        self.assertEqual(diag["enabled_count"], 3)
        self.assertEqual(diag["variable_count"], 8)
        self.assertNotEqual(diag["fingerprint"], 0)

    def test_import_starter_kit_roundtrip_and_self_audit(self):
        bundle = studio.import_classic_mod_bundle(KIT)
        project = bundle["project"]
        self.assertIsInstance(project, studio.StudioProject)
        self.assertEqual(project.manifest.to_dict()["pack_id"], "example.classic.starter-kit")
        self.assertEqual([s.to_dict()["id"] for s in project.scenes], ["starter_kickoff", "starter_halftime"])
        self.assertEqual(len(project.scenes[0].to_dict()["dialogue_cues"][0]["choices"]), 2)
        self.assertEqual(project.characters.to_dict()["characters"][0]["id"], 32)
        self.assertEqual(bundle["shader_preset"]["id"], "crt_scanlines")
        self.assertEqual(bundle["rules_config"]["preset"], "original")
        self.assertEqual(bundle["synth_audio_cues"], ("text_typewriter_blip", "referee_whistle_short"))
        self.assertIsNotNone(bundle["triggers_doc"])

        audit = studio.run_studio_self_audit(project)
        self.assertTrue(audit["ok"], audit["formatted_report"])
        self.assertTrue(audit["validator_ready"])

        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "reexported_kit"
            studio.export_classic_mod_pack(project, dest)
            for fname in (
                "manifest.json", "story_pack.json", "scripts.json", "shader_preset.json",
                "roster_override.json", "rules.json", "triggers.json",
                "audio_pack/audio_manifest.json",
            ):
                self.assertTrue((dest / fname).is_file(), f"Missing re-exported {fname}")
            report = validator.validate_pack(dest)
            self.assertTrue(report["valid"], report["errors"])

    def test_starter_kit_loads_in_classic_hosts_when_present(self):
        build_dir = REPO / "build" / "task013-msvc-final"
        analysis = REPO.parent / "Captain-Majid-analysis"
        pack = analysis / "field-ai-pipe-20261204.cmjpack"
        dist = analysis / "pass-distance-20261109.cmjpdist"
        vel = analysis / "shot-velocity-20261111.cmjball"
        win32 = build_dir / "captain-match-window.exe"
        sdl = build_dir / "captain-classic-sdl.exe"
        if not (pack.is_file() and dist.is_file() and vel.is_file() and win32.is_file() and sdl.is_file()):
            self.skipTest("Private runtime packs or built hosts not present")

        with tempfile.TemporaryDirectory() as tmp:
            win_bmp = Path(tmp) / "win32_kit.bmp"
            sdl_bmp = Path(tmp) / "sdl_kit.bmp"
            for cmd in (
                [
                    str(win32), str(pack), "--first-match",
                    "--distance", str(dist), "--velocity", str(vel),
                    "--language", "ar", "--mod-pack", str(KIT),
                    "--story-preview", "--no-audio", "--render-check", str(win_bmp),
                ],
                [
                    str(sdl), str(pack), "--first-match",
                    "--distance", str(dist), "--velocity", str(vel),
                    "--lang", "ar", "--mod-pack", str(KIT),
                    "--story-preview", "--no-audio", "--render-check", str(sdl_bmp),
                ],
            ):
                proc = subprocess.run(cmd, capture_output=True, text=True)
                self.assertEqual(proc.returncode, 0, f"Host failed: {proc.stderr or proc.stdout}")
            self.assertTrue(win_bmp.is_file() and win_bmp.stat().st_size > 10000)
            self.assertTrue(sdl_bmp.is_file() and sdl_bmp.stat().st_size > 10000)

    def test_arabic_dub_and_moves_review_csvs_present_utf8_bom_and_transliterated_defaults(self):
        dub_csv = KIT / "arabic_dub_template.csv"
        moves_csv = KIT / "arabic_moves_and_ui_review.csv"
        self.assertTrue(dub_csv.is_file())
        self.assertTrue(moves_csv.is_file())

        # Both review CSVs must start with UTF-8 BOM for Excel / Google Sheets compatibility.
        self.assertTrue(dub_csv.read_bytes().startswith(b"\xef\xbb\xbf"))
        self.assertTrue(moves_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

        with dub_csv.open("r", encoding="utf-8-sig", newline="") as f:
            dub_reader = csv.DictReader(f)
            self.assertEqual(
                dub_reader.fieldnames,
                ["type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes"],
            )
            dub_rows = list(dub_reader)

        self.assertEqual([int(r["type_id"]) for r in dub_rows], list(range(1, 64)))
        for row in dub_rows:
            self.assertTrue(row["english"].strip())
            self.assertTrue(row["japanese"].strip())
            self.assertTrue(row["current_arabic_default"].strip())
            self.assertIn("human_arabic_dub", row)
        by_id = {int(r["type_id"]): r for r in dub_rows}
        self.assertEqual(by_id[1]["current_arabic_default"], "تسوباسا أوزورا")
        self.assertEqual(by_id[32]["current_arabic_default"], "جون ميسوغي")

        imported = studio.import_name_bank_csv(dub_csv)
        self.assertEqual(len(imported), 63)
        validation = studio.validate_name_bank_entries(imported)
        self.assertTrue(validation["ok"])
        self.assertEqual(validation["errors"], 0)
        self.assertEqual(validation["warnings"], 0)

        # Synthetic blank fixture confirms empty human_arabic_dub falls back to Japanese-transliterated defaults.
        with tempfile.TemporaryDirectory() as tmp:
            blank_dub = Path(tmp) / "arabic_dub_template.csv"
            blank_rows = [dict(r, human_arabic_dub="") for r in dub_rows]
            studio.save_arabic_dub_template_csv(blank_rows, blank_dub, create_backup=False)
            blank_imported = {row["actor_id"]: row for row in studio.import_name_bank_csv(blank_dub)}
            self.assertEqual(len(blank_imported), 63)
            self.assertEqual(blank_imported[1]["ar"], "تسوباسا أوزورا")
            self.assertEqual(blank_imported[32]["ar"], "جون ميسوغي")

        with moves_csv.open("r", encoding="utf-8-sig", newline="") as f:
            moves_reader = csv.DictReader(f)
            self.assertEqual(
                moves_reader.fieldnames,
                ["id", "category", "english", "japanese", "current_arabic_draft", "human_approved_arabic_dub", "notes"],
            )
            moves_rows = list(moves_reader)

        self.assertGreaterEqual(len(moves_rows), 40)
        ids = {r["id"] for r in moves_rows}
        self.assertTrue({"move_drive_shot", "move_twin_shot", "move_tiger_shot", "move_sggk_catch", "tactics_title"}.issubset(ids))
        for row in moves_rows:
            self.assertTrue(row["id"].strip())
            self.assertTrue(row["category"].strip())
            self.assertTrue(row["english"].strip())
            self.assertTrue(row["japanese"].strip())
            self.assertTrue(row["current_arabic_draft"].strip())
            self.assertEqual(row["human_approved_arabic_dub"], "", f"human_approved_arabic_dub must remain empty for {row['id']}")

        pack_report = validator.validate_pack(KIT)
        self.assertTrue(pack_report["valid"], pack_report["errors"])
        self.assertEqual(pack_report["errors"], [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
