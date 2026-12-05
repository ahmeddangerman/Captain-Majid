"""Behavior tests; run with python -B -m unittest tools.test_classic_mod_validator."""

import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
SCRIPT = Path(__file__).with_name("classic_mod_validator.py")
TEXT = {"en": "Sample", "ar": "تجربة", "ja": "サンプル"}


def manifest():
    return {"pack_id": "sample-kit", "version": "1.0.0", "title": dict(TEXT),
            "description": dict(TEXT), "author": "Example", "license": "CC0-1.0",
            "target_engine_api": "1.0.0", "layers": {"rules": "rules.json"}}


class ValidatorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="classic-validator-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "pack"
        self.root.mkdir()
        self.data = manifest()
        self.write_manifest()
        (self.root / "rules.json").write_text('{"points": 5}\n', encoding="utf-8")

    def write_manifest(self):
        (self.root / "manifest.json").write_text(
            json.dumps(self.data, ensure_ascii=False), encoding="utf-8")

    def run_cli(self, *args, root=None):
        return subprocess.run([sys.executable, "-B", str(SCRIPT), str(root or self.root),
                               *map(str, args)], capture_output=True, text=True,
                              encoding="utf-8", timeout=20)

    def report(self, valid=True, *args, root=None):
        result = self.run_cli(*args, root=root)
        self.assertEqual(result.returncode, 0 if valid else 1, result.stderr + result.stdout)
        report = json.loads(result.stdout)
        self.assertIs(report["valid"], valid)
        self.assertEqual(report["errors"], sorted(report["errors"],
                         key=lambda e: (e["path"], e["code"], e["message"])))
        return report

    def rejected(self, code):
        report = self.report(False)
        self.assertIn(code, {e["code"] for e in report["errors"]}, report)
        return report

    def test_valid_pack_hashes_every_file_with_portable_sorted_paths(self):
        report = self.report()
        self.assertEqual([f["path"] for f in report["files"]], ["manifest.json", "rules.json"])
        for entry in report["files"]:
            contents = (self.root / entry["path"]).read_bytes()
            self.assertEqual(entry["size"], len(contents))
            self.assertEqual(entry["sha256"], hashlib.sha256(contents).hexdigest())
        sums = "".join(f'{f["sha256"]}  {f["path"]}\n' for f in report["files"])
        self.assertEqual(report["sha256"], hashlib.sha256(sums.encode("utf-8")).hexdigest())

    def test_report_is_byte_deterministic_across_locations_and_mtimes(self):
        import shutil
        other = self.root.parent / "second"
        shutil.copytree(self.root, other)
        os.utime(other / "rules.json", (12345, 12345))
        first = self.run_cli()
        second = self.run_cli(root=other)
        self.assertEqual(first.returncode, 0, first.stderr)
        self.assertEqual(first.stdout, second.stdout)

    def test_content_and_filename_changes_change_pack_hash(self):
        before = self.report()["sha256"]
        (self.root / "note.txt").write_text("hello", encoding="utf-8")
        after = self.report()["sha256"]
        self.assertNotEqual(before, after)
        (self.root / "note.txt").rename(self.root / "other.txt")
        self.assertNotEqual(after, self.report()["sha256"])

    def test_report_can_be_saved_outside_pack_without_changing_pack(self):
        target = self.root.parent / "reports" / "validation.json"
        before = self.run_cli().stdout
        result = self.run_cli("--report", target)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(target.read_text(encoding="utf-8"), result.stdout)
        self.assertEqual(before, result.stdout)

    def test_report_inside_pack_is_refused_without_mutation(self):
        result = self.run_cli("--report", self.root / "manifest.json")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertEqual(json.loads((self.root / "manifest.json").read_text(encoding="utf-8")), self.data)

    def test_invalid_pack_report_is_saved_too(self):
        (self.root / "hidden.NES").write_bytes(b"private")
        target = self.root.parent / "invalid.json"
        result = self.run_cli("--report", target)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(json.loads(target.read_text(encoding="utf-8"))["valid"], False)

    def test_missing_manifest_and_missing_root_are_reports(self):
        (self.root / "manifest.json").unlink()
        self.rejected("manifest_missing")
        report = self.report(False, root=self.root.parent / "absent")
        self.assertIn("root", {e["code"] for e in report["errors"]})

    def test_manifest_must_be_json_object_without_duplicate_keys_or_nonfinite_numbers(self):
        for content in ("[]", "{", '{"pack_id":"a","pack_id":"b"}', '{"points":NaN}', '{"points":1e999}'):
            with self.subTest(content=content):
                (self.root / "manifest.json").write_text(content, encoding="utf-8")
                self.rejected("manifest_json")

    def test_required_manifest_fields_and_types(self):
        original = copy.deepcopy(self.data)
        for key in original:
            with self.subTest(missing=key):
                self.data = copy.deepcopy(original)
                del self.data[key]
                self.write_manifest()
                self.rejected("manifest_schema")
        for key, value in (("pack_id", "../bad"), ("version", "v1"),
                           ("target_engine_api", "1.0"), ("author", 3),
                           ("license", ""), ("layers", [])):
            with self.subTest(key=key, value=value):
                self.data = copy.deepcopy(original)
                self.data[key] = value
                self.write_manifest()
                self.rejected("manifest_schema")

    def test_classic_and_rebirth_roster_manifest_profiles(self):
        for mode in ("classic_override", "rebirth_mod"):
            with self.subTest(mode=mode):
                self.data = {"schema_version": 1, "mod_id": "sample-roster", "version": "1.0.0",
                             "title": TEXT, "description": TEXT, "author": "Example",
                             "target_mode": mode, "players": [], "assets": {
                                 "scene_files": {"rules": "rules.json"}}}
                self.write_manifest()
                self.report()
        self.data["target_mode"] = "practice"
        self.write_manifest()
        self.rejected("manifest_schema")

    def test_ambiguous_or_unknown_manifest_profile_is_rejected(self):
        self.data["mod_id"] = "ambiguous"
        self.write_manifest()
        self.rejected("manifest_schema")
        self.data = {"name": TEXT}
        self.write_manifest()
        self.rejected("manifest_schema")

    def test_all_localized_bundles_require_nonempty_en_ar_ja_strings(self):
        original = copy.deepcopy(self.data)
        for field in ("title", "description"):
            for value in ({"en": "English"}, dict(TEXT, ar=""), dict(TEXT, ja=4), "plain"):
                with self.subTest(field=field, value=value):
                    self.data = copy.deepcopy(original)
                    self.data[field] = value
                    self.write_manifest()
                    self.rejected("trilingual")
        self.data = original
        self.write_manifest()
        (self.root / "rules.json").write_text('{"objective":{"en":"Five passes","ar":"خمس تمريرات"}}', encoding="utf-8")
        self.rejected("trilingual")

    def test_utf8_validation_in_text_and_json_escaped_surrogates(self):
        for filename, content in (("readme.txt", b"bad\xff"), ("scene.json", b'{"x":"\\ud800"}')):
            with self.subTest(filename=filename):
                file = self.root / filename
                file.write_bytes(content)
                self.rejected("utf8")
                file.unlink()

    def test_all_json_files_are_strictly_parsed(self):
        (self.root / "scene.json").write_text('{"x":1,"x":2}', encoding="utf-8")
        self.rejected("json")

    def test_original_binary_art_and_audio_are_accepted(self):
        for name, content in (("sprite.png", b"\x89PNG\r\n\x1a\n\xff"),
                              ("theme.wav", b"RIFF\xff\x00WAVE")):
            (self.root / name).write_bytes(content)
        self.report()

    def test_forbidden_extensions_are_case_insensitive_and_cover_undeclared_files(self):
        for ext in (".nes", ".fds", ".ips", ".bps", ".ups", ".cmjpack", ".cmjpdist",
                    ".cmjball", ".ram", ".sav", ".srm", ".state108", ".exe", ".dll",
                    ".so", ".dylib", ".zip", ".7z", ".bin"):
            with self.subTest(ext=ext):
                file = self.root / ("hidden" + ext.upper())
                file.write_bytes(b"opaque")
                self.rejected("forbidden_extension")
                file.unlink()

    def test_hidden_extension_only_and_suffix_chain_files_cannot_bypass_policy(self):
        for name in (".nes", ".cmjpack", "backup.nes.txt", ".ram", ".dll", ".state108"):
            with self.subTest(name=name):
                file = self.root / name
                file.write_text("opaque", encoding="utf-8")
                self.rejected("forbidden_extension")
                file.unlink()

    def test_nested_named_localization_fields_cannot_be_plain_strings(self):
        (self.root / "rules.json").write_text('{"players":[{"display_name":"English only"}]}', encoding="utf-8")
        self.rejected("trilingual")

    def test_disguised_rom_patch_executable_and_private_magic_are_rejected(self):
        for magic in (b"NES\x1a", b"PATCH", b"BPS1", b"UPS1", b"CMJPACK", b"CMJPDIST",
                      b"CMJBALL", b"MZ", b"\x7fELF", b"PK\x03\x04"):
            with self.subTest(magic=magic):
                (self.root / "image.png").write_bytes(magic + b"\x00" * 32)
                self.rejected("forbidden_content")

    def test_manifest_paths_cannot_traverse_or_use_nonportable_forms(self):
        for path in ("../outside.json", "/absolute", "C:/outside", "C:relative",
                     "\\\\server\\share", "rules/../rules.json", "./rules.json",
                     "rules\\scene.json", "rules//scene.json", "rules.json:stream",
                     "rules.json ", "CON.txt", "a\nfile", "a/../../file"):
            with self.subTest(path=path):
                self.data["layers"]["rules"] = path
                self.write_manifest()
                self.rejected("unsafe_path")

    def test_declared_assets_must_exist_and_layers_must_be_known(self):
        self.data["layers"]["rules"] = "absent.json"
        self.write_manifest()
        self.rejected("missing_asset")
        self.data["layers"] = {"unknown": "rules.json"}
        self.write_manifest()
        self.rejected("manifest_schema")

    def test_nested_path_fields_are_checked_and_localized_prose_is_not_a_path(self):
        (self.root / "rules.json").write_text('{"sprite_path":"../outside.png"}', encoding="utf-8")
        self.rejected("unsafe_path")
        (self.root / "rules.json").write_text('{"text":{"en":"Pass / shoot", "ar":"تمرير / تسديد", "ja":"パス / シュート"}}', encoding="utf-8")
        self.report()

    def test_credentials_and_private_directories_are_rejected_without_secret_echo(self):
        secret = "ghp_" + "A" * 36
        (self.root / "note.txt").write_text(secret, encoding="utf-8")
        report = self.rejected("credential")
        self.assertNotIn(secret, json.dumps(report))
        (self.root / "note.txt").unlink()
        (self.root / ".aws").mkdir()
        (self.root / ".aws" / "credentials").write_text("x", encoding="utf-8")
        self.rejected("private_path")

    def test_case_collisions_are_rejected_on_case_sensitive_filesystems(self):
        (self.root / "A.txt").write_text("upper", encoding="utf-8")
        (self.root / "a.txt").write_text("lower", encoding="utf-8")
        if len(list(self.root.glob("?.txt"))) == 2:
            self.rejected("path_collision")
        else:
            self.report()

    def test_directory_links_are_rejected_without_following_them(self):
        outside = self.root.parent / "outside"
        outside.mkdir()
        (outside / "rom.nes").write_bytes(b"do not follow")
        link = self.root / "linked"
        try:
            link.symlink_to(outside, target_is_directory=True)
        except OSError:
            if os.name != "nt":
                raise
            result = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                                     "New-Item -ItemType Junction -Path $env:TEST_LINK -Target $env:TEST_TARGET | Out-Null"],
                                    env=dict(os.environ, TEST_LINK=str(link), TEST_TARGET=str(outside)),
                                    capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stderr)
        report = self.rejected("link")
        self.assertNotIn("linked/rom.nes", [f["path"] for f in report["files"]])

    def test_pack_manifest_schema_version_and_optional_scripts_json(self):
        self.data["schema_version"] = 1
        self.write_manifest()
        valid_scripts = {
            "version": 1,
            "variables": [
                {"name": "banner_code", "type": "integer", "min": 0, "max": 999, "initial": 0, "writable": True},
                {"name": "match_period", "type": "integer", "min": 1, "max": 4, "initial": 1, "writable": False},
            ],
            "scripts": [
                {"id": "kickoff_msg", "hook": "on_kickoff", "enabled": True,
                 "source": "if (match_period == 1) { banner_code = 1; }"}
            ],
        }
        (self.root / "scripts.json").write_text(json.dumps(valid_scripts), encoding="utf-8")
        report = self.report()
        self.assertIn("scripts.json", [f["path"] for f in report["files"]])

        # Invalid schema_version in manifest.json is rejected.
        self.data["schema_version"] = 2
        self.write_manifest()
        self.rejected("manifest_schema")
        self.data["schema_version"] = 1
        self.write_manifest()

        # Invalid hook, read-only write, and syntax error in scripts.json are rejected.
        for bad_script in (
            dict(valid_scripts, version=2),
            dict(valid_scripts, scripts=[{"id": "bad_hook", "hook": "on_invalid", "enabled": True, "source": ";"}]),
            dict(valid_scripts, scripts=[{"id": "ro_write", "hook": "on_kickoff", "enabled": True, "source": "match_period = 2;"}]),
            dict(valid_scripts, scripts=[{"id": "syntax_err", "hook": "on_goal", "enabled": False, "source": "banner_code = ;"}]),
        ):
            with self.subTest(bad_script=bad_script):
                (self.root / "scripts.json").write_text(json.dumps(bad_script), encoding="utf-8")
                self.rejected("script_schema")

    def test_arabic_review_csv_validation_accepts_valid_bom_and_rejects_malformed(self):
        (self.root / "arabic_dub_template.csv").write_text(
            "\ufefftype_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
            "1,FW,Tsubasa Oozora,大空翼,تسوباسا أوزورا,,Transliterated default\n"
            "32,MF,Jun Misugi,三杉淳,جون ميسوغي,,Classic type 32\n",
            encoding="utf-8",
        )
        (self.root / "arabic_moves_and_ui_review.csv").write_text(
            "\ufeffid,category,english,japanese,current_arabic_draft,human_approved_arabic_dub,notes\n"
            "move_drive_shot,special_move,Drive Shot,ドライブシュート,التسديدة اللولبية,,Review\n",
            encoding="utf-8",
        )
        report = self.report()
        paths = {f["path"] for f in report["files"]}
        self.assertIn("arabic_dub_template.csv", paths)
        self.assertIn("arabic_moves_and_ui_review.csv", paths)

        # Missing required column fails csv_schema.
        (self.root / "arabic_dub_template.csv").write_text(
            "\ufefftype_id,english,japanese\n1,Tsubasa,大空翼\n", encoding="utf-8"
        )
        self.rejected("csv_schema")

        # Out-of-range type_id fails csv_schema.
        (self.root / "arabic_dub_template.csv").write_text(
            "\ufefftype_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
            "0,FW,Zero,ゼロ,صفر,,Invalid ID 0\n",
            encoding="utf-8",
        )
        self.rejected("csv_schema")

    def test_native_pe_nul_padded_password_literals_pass_while_real_secrets_fail(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("classic_mod_validator", SCRIPT)
        validator = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(validator)

        pe_path = self.root / "captain-classic-sdl.exe"
        pe_bytes = (
            b"MZ\x90\x00"
            + b"\x00" * 60
            + b"NES PASSWORD\x00\x00\x00Current Campaign Password:\x00\x00\x00\x00\x00\x00Supply CMJPWD01\x00"
        )
        pe_path.write_bytes(pe_bytes)
        errors = []
        entry, _ = validator.audit_file(pe_path, "captain-classic-sdl.exe", errors, native="windows")
        self.assertEqual(errors, [], f"False-positive credential match on PE NUL-padded strings: {errors}")
        self.assertIsNotNone(entry)

        # Real secrets (password=..., AWS key, or GitHub token) still fail with [credential].
        (self.root / "leak.txt").write_text("password=NotActuallyReal123\n", encoding="utf-8")
        self.rejected("credential")
        (self.root / "leak.txt").unlink()

        pe_secret = self.root / "leaked_token.exe"
        pe_secret.write_bytes(b"MZ\x90\x00\x00\x00ghp_" + b"B" * 36 + b"\x00")
        sec_errors = []
        validator.audit_file(pe_secret, "leaked_token.exe", sec_errors, native="windows")
        self.assertIn("credential", {e["code"] for e in sec_errors})


if __name__ == "__main__":
    unittest.main()
