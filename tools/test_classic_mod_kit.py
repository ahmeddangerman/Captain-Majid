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


if __name__ == "__main__":
    unittest.main(verbosity=2)
