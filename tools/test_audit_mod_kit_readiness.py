#!/usr/bin/env python3
"""Offline unit tests for tools/audit_mod_kit_readiness.py (synthetic packs + read-only example kits)."""

from __future__ import annotations

import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import tempfile
import unittest
import wave

from tools import audit_mod_kit_readiness as audit
from tools import resolve_hd2d_look_bridge as bridge

REPO_ROOT = audit.REPO_ROOT
EXAMPLE_KITS = (REPO_ROOT / "examples" / "classic_mod_kit", REPO_ROOT / "examples" / "rebirth_showcase_kit")

TRI_TITLE = {"en": "Test Kit", "ar": "\u062d\u0632\u0645\u0629 \u0627\u062e\u062a\u0628\u0627\u0631",
             "ja": "\u30c6\u30b9\u30c8\u30ad\u30c3\u30c8"}
TRI_DESC = {"en": "Synthetic pack", "ar": "\u062d\u0632\u0645\u0629 \u0645\u0635\u0637\u0646\u0639\u0629",
            "ja": "\u5408\u6210\u30d1\u30c3\u30af"}


def tri(en, ar="\u0646\u0635 \u0639\u0631\u0628\u064a", ja="\u65e5\u672c\u8a9e\u306e\u6587"):
    return {"en": en, "ar": ar, "ja": ja}


def snapshot(root: Path):
    out = {}
    for dirpath, _dirs, files in os.walk(root):
        for name in files:
            p = Path(dirpath) / name
            out[p.relative_to(root).as_posix()] = hashlib.sha256(p.read_bytes()).hexdigest()
    return out


def check_by_id(report, check_id):
    for chk in report["checks"]:
        if chk["id"] == check_id:
            return chk
    raise AssertionError(f"check {check_id} missing: {[c['id'] for c in report['checks']]}")


class SyntheticPack:
    """Builds a minimal valid pack_id-profile mod in a temp folder."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.layers = {"dialogue": "story_pack.json"}
        self.write_json("story_pack.json", {
            "format_version": 1,
            "script_id": "t",
            "entry_scene_id": "a",
            "scenes": [
                {"scene_id": "a", "lines": [{"speaker": tri("Tsubasa"), "body": tri("Kick off!"),
                                             "choices": [{"choice_id": "go", "label": tri("Go"),
                                                          "next_scene_id": "b"}]}]},
                {"scene_id": "b", "lines": [{"speaker": tri("Misaki"), "body": tri("Nice pass")}]},
            ],
        })
        self.write_manifest()

    def write_manifest(self, **extra) -> None:
        manifest = {"schema_version": 1, "pack_id": "test.synthetic", "version": "1.0.0", "title": TRI_TITLE,
                    "description": TRI_DESC, "author": "Tests", "license": "MIT", "target_engine_api": "1.0.0",
                    "layers": dict(self.layers)}
        manifest.update(extra)
        self.write_json("manifest.json", manifest)

    def write_json(self, rel: str, data) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
        return path

    def write_bytes(self, rel: str, data: bytes) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def write_wav(self, rel: str) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(path), "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(8000)
            wav.writeframes(struct.pack("<800h", *([0] * 800)))
        return path

    def add_layer(self, key: str, rel: str) -> None:
        self.layers[key] = rel
        self.write_manifest()


class BaseCase(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="ct2-readiness-"))
        self.pack = SyntheticPack(self.tmp / "pack")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def audit(self, gate=False):
        return audit.audit_mod_kit(self.pack.root, run_release_gate=gate)


class ExampleKitTests(unittest.TestCase):
    def test_example_kits_ready_and_untouched(self):
        for kit in EXAMPLE_KITS:
            with self.subTest(kit=kit.name):
                if not kit.is_dir():
                    self.skipTest(f"{kit} not present")
                before = snapshot(kit)
                report = audit.audit_mod_kit(kit)
                after = snapshot(kit)
                self.assertEqual(before, after, "audit must be read-only")
                failing = [c for c in report["checks"] if c["status"] == "fail"]
                self.assertTrue(report["ready"], json.dumps(failing, ensure_ascii=False, indent=1))
                self.assertEqual(check_by_id(report, "release_gate")["status"], "pass")
                self.assertGreater(check_by_id(report, "trilingual")["stats"]["trilingual_bundles"], 5)
                self.assertEqual(check_by_id(report, "story_pack")["status"], "pass")

    def test_classic_kit_audio_cues_checked(self):
        kit = EXAMPLE_KITS[0]
        if not kit.is_dir():
            self.skipTest("classic kit missing")
        chk = check_by_id(audit.audit_mod_kit(kit, run_release_gate=False), "audio_pack")
        self.assertEqual(chk["status"], "pass")
        self.assertEqual(chk["stats"]["cues"], 2)

    def test_cli_json_is_deterministic(self):
        kit = EXAMPLE_KITS[1]
        if not kit.is_dir():
            self.skipTest("rebirth kit missing")
        outputs = []
        for _ in range(2):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                code = audit.main(["--mod-dir", str(kit), "--json", "--skip-release-gate"])
            self.assertEqual(code, 0)
            outputs.append(buf.getvalue())
        self.assertEqual(outputs[0], outputs[1])
        data = json.loads(outputs[0])
        self.assertTrue(data["ready"])
        self.assertEqual(data["pack_id"], "example.rebirth.boss-showcase")


class LayoutAndGateTests(BaseCase):
    def test_minimal_pack_ready_with_release_gate(self):
        report = self.audit(gate=True)
        self.assertTrue(report["ready"], json.dumps(report, ensure_ascii=False, indent=1))
        self.assertEqual(check_by_id(report, "hd2d_look_bundle")["status"], "skip")
        self.assertEqual(check_by_id(report, "audio_pack")["status"], "skip")

    def test_missing_folder_and_manifest(self):
        report = audit.audit_mod_kit(self.tmp / "nope")
        self.assertFalse(report["ready"])
        self.assertEqual([c["id"] for c in report["checks"]], ["layout"])
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self.assertEqual(audit.main(["--mod-dir", str(self.tmp / "nope")]), 2)
        (self.pack.root / "manifest.json").unlink()
        report = self.audit()
        self.assertEqual(check_by_id(report, "layout")["status"], "fail")

    def test_release_gate_catches_private_files(self):
        self.pack.write_bytes("dump.nes", b"NES\x1a" + b"\x00" * 16)
        report = self.audit(gate=True)
        gate = check_by_id(report, "release_gate")
        self.assertEqual(gate["status"], "fail")
        self.assertTrue(any("forbidden" in m for m in gate["messages"]))
        self.assertFalse(report["ready"])

    def test_manifest_layer_missing_and_bad_json(self):
        self.pack.add_layer("rules", "rules.json")
        report = self.audit()
        self.assertEqual(check_by_id(report, "manifest_layers")["status"], "fail")
        self.pack.write_bytes("rules.json", b'{"a": 1, "a": 2}')
        report = self.audit()
        self.assertEqual(check_by_id(report, "json_parse")["status"], "fail")
        self.assertEqual(check_by_id(report, "manifest_layers")["status"], "fail")

    def test_unsafe_layer_path(self):
        self.pack.add_layer("rules", "../outside.json")
        chk = check_by_id(self.audit(), "manifest_layers")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("unsafe path" in m for m in chk["messages"]))


class TextTests(BaseCase):
    def test_missing_language_fails(self):
        self.pack.write_json("extra.json", {"move_name": {"en": "Drive Shot", "ja": "\u30c9\u30e9\u30a4\u30d6"}})
        chk = check_by_id(self.audit(), "trilingual")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("missing or non-string 'ar'" in m for m in chk["messages"]))

    def test_script_plausibility_warns(self):
        self.pack.write_json("extra.json", {"label": {"en": "Shoot", "ar": "Shoot", "ja": "Shoot"}})
        chk = check_by_id(self.audit(), "trilingual")
        self.assertEqual(chk["status"], "warn")
        self.assertTrue(any("[ar]" in m for m in chk["messages"]))
        self.assertTrue(any("[ja]" in m for m in chk["messages"]))

    def test_rtl_override_and_unbalanced_isolates_fail(self):
        self.pack.write_json("extra.json", {
            "a": tri("x", ar="\u202e\u0647\u062f\u0641"),
            "b": tri("y", ar="\u2067\u0647\u062f\u0641"),
        })
        chk = check_by_id(self.audit(), "arabic_rtl")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("RLO" in m for m in chk["messages"]))
        self.assertTrue(any("unbalanced bidi isolates" in m for m in chk["messages"]))

    def test_rtl_advisories(self):
        self.pack.write_json("extra.json", {
            "score": tri("2-1", ar="\u0627\u0644\u0646\u062a\u064a\u062c\u0629 2-1"),
            "isolated": tri("2-1", ar="\u0627\u0644\u0646\u062a\u064a\u062c\u0629 \u20662-1\u2069"),
            "shaped": tri("goal", ar="\ufee9\ufeaa\ufed1"),
            "padded": tri("pad", ar=" \u0647\u062f\u0641"),
        })
        chk = check_by_id(self.audit(), "arabic_rtl")
        self.assertEqual(chk["status"], "warn")
        joined = "\n".join(chk["messages"])
        self.assertIn("extra.json/score [ar]: bare score", joined)
        self.assertNotIn("extra.json/isolated [ar]: bare score", joined)
        self.assertIn("presentation-form", joined)
        self.assertIn("leading/trailing whitespace", joined)

    def test_csv_arabic_lines_are_scanned(self):
        self.pack.write_bytes("notes.csv", "id,ar\n1,\u202e\u0647\u062f\u0641\n".encode("utf-8"))
        chk = check_by_id(self.audit(), "arabic_rtl")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("notes.csv:2" in m for m in chk["messages"]))


class StoryTests(BaseCase):
    def _story(self, **changes):
        story = json.loads((self.pack.root / "story_pack.json").read_text(encoding="utf-8"))
        story.update(changes)
        return story

    def test_bad_entry_and_dangling_choice(self):
        story = self._story(entry_scene_id="zzz")
        story["scenes"][0]["lines"][0]["choices"][0]["next_scene_id"] = "missing"
        self.pack.write_json("story_pack.json", story)
        chk = check_by_id(self.audit(), "story_pack")
        self.assertEqual(chk["status"], "fail")
        joined = "\n".join(chk["messages"])
        self.assertIn("entry_scene_id 'zzz'", joined)
        self.assertIn("unknown scene 'missing'", joined)

    def test_unreachable_scene_warns_and_duplicates_fail(self):
        story = self._story()
        story["scenes"][0]["lines"][0]["choices"][0]["next_scene_id"] = ""
        self.pack.write_json("story_pack.json", story)
        chk = check_by_id(self.audit(), "story_pack")
        self.assertEqual(chk["status"], "warn")
        self.assertTrue(any("'b' is unreachable" in m for m in chk["messages"]))
        story["scenes"][1]["scene_id"] = "a"
        self.pack.write_json("story_pack.json", story)
        self.assertEqual(check_by_id(self.audit(), "story_pack")["status"], "fail")

    def test_missing_trilingual_line_fields(self):
        story = self._story()
        del story["scenes"][1]["lines"][0]["body"]
        self.pack.write_json("story_pack.json", story)
        chk = check_by_id(self.audit(), "story_pack")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("missing trilingual body" in m for m in chk["messages"]))


class AssetTests(BaseCase):
    def test_audio_pack_valid_and_broken(self):
        self.pack.write_wav("audio/whistle.wav")
        self.pack.write_json("audio/audio_manifest.json", {"format_version": 1, "track_overrides": {
            "referee_whistle_short": {"path": "whistle.wav"}}})
        self.pack.add_layer("audio", "audio/audio_manifest.json")
        chk = check_by_id(self.audit(), "audio_pack")
        self.assertEqual(chk["status"], "pass", chk)
        self.assertEqual(chk["stats"]["wav_total_seconds"], 0.1)
        self.pack.write_bytes("audio/fake.wav", b"NOTAWAVEFILE....")
        self.pack.write_json("audio/audio_manifest.json", {"format_version": 1, "track_overrides": {
            "a": {"path": "fake.wav"}, "b": {"path": "gone.wav"}, "c": {"path": "../escape.wav"}}})
        chk = check_by_id(self.audit(), "audio_pack")
        self.assertEqual(chk["status"], "fail")
        joined = "\n".join(chk["messages"])
        self.assertIn("signature", joined)
        self.assertIn("does not exist", joined)
        self.assertIn("unsafe", joined)

    def test_sprite_signatures(self):
        self.pack.write_bytes("sprites/ok.png", b"\x89PNG\r\n\x1a\n" + b"\x00" * 8)
        self.assertEqual(check_by_id(self.audit(), "sprite_pack")["status"], "pass")
        self.pack.write_bytes("sprites/bad.png", b"GIF89a" + b"\x00" * 8)
        self.pack.write_json("sprites/sprite_pack.json", {"sheets": {"hero": "missing.png"}})
        self.pack.add_layer("sprites", "sprites/sprite_pack.json")
        chk = check_by_id(self.audit(), "sprite_pack")
        self.assertEqual(chk["status"], "fail")
        joined = "\n".join(chk["messages"])
        self.assertIn("sprites/bad.png", joined)
        self.assertIn("missing.png", joined)

    def test_shader_references(self):
        self.pack.write_json("shader_preset.json", {"format_version": 1, "active_preset": "night", "presets": [
            {"id": "custom_external", "name": "night", "external_shader_path": "shaders/night.glsl"}]})
        self.pack.add_layer("shader", "shader_preset.json")
        self.assertEqual(check_by_id(self.audit(), "shader")["status"], "fail")
        self.pack.write_bytes("shaders/night.glsl", b"void main() {}\n")
        self.assertEqual(check_by_id(self.audit(), "shader")["status"], "warn")
        self.pack.write_bytes("shaders/night.glsl", b"#version 330 core\nvoid main() {}\n")
        self.assertEqual(check_by_id(self.audit(), "shader")["status"], "pass")
        self.pack.write_json("shader_preset.json", {"active_preset": "day", "presets": [{"name": "night"}]})
        self.assertEqual(check_by_id(self.audit(), "shader")["status"], "fail")


class LookBundleTests(BaseCase):
    def test_valid_and_invalid_boss_event_bundles(self):
        self.pack.write_json("boss_events.json", {"schema_version": 1,
                                                  "hd2d_look_bundle": {"preset": "tsubasa_hd2d_night_floodlight"}})
        chk = check_by_id(self.audit(), "hd2d_look_bundle")
        self.assertEqual(chk["status"], "pass")
        self.assertTrue(any("tsubasa_hd2d_night_floodlight" in m for m in chk["messages"]))
        self.pack.write_json("boss_events.json", {"schema_version": 1,
                                                  "hd2d_look_bundle": {"name": "x", "atmosphere": {"weather_sheen": 3}}})
        chk = check_by_id(self.audit(), "hd2d_look_bundle")
        self.assertEqual(chk["status"], "fail")
        self.assertIn(f"{bridge.BUNDLE_CONTEXT} invalid number for 'weather_sheen'", "\n".join(chk["messages"]))

    def test_partial_override_warning_and_bad_name(self):
        self.pack.write_json("boss_events.json", {"hd2d_look_bundle": {"name": "tsubasa_hd2d_noon",
                                                                       "color_grade": {"contrast": 1.2}}})
        self.assertEqual(check_by_id(self.audit(), "hd2d_look_bundle")["status"], "warn")
        self.pack.write_json("boss_events.json", {"look_bundle_name": "n" * 60})
        self.assertEqual(check_by_id(self.audit(), "hd2d_look_bundle")["status"], "fail")

    def test_lookdev_documents_are_converted(self):
        doc = bridge.bundle_to_lookdev({"name": "tsubasa_hd2d_rain_derby"})
        self.pack.write_json("looks/rain.lookdev.json", doc)
        chk = check_by_id(self.audit(), "hd2d_look_bundle")
        self.assertEqual(chk["status"], "pass", chk)
        doc["cdl"]["slope"] = [3, 3, 3]
        self.pack.write_json("looks/rain.lookdev.json", doc)
        chk = check_by_id(self.audit(), "hd2d_look_bundle")
        self.assertEqual(chk["status"], "fail")
        self.assertTrue(any("does not convert" in m for m in chk["messages"]))

    def test_audit_never_writes(self):
        self.pack.write_json("boss_events.json", {"hd2d_look_bundle": {"preset": "tsubasa_hd2d_noon"}})
        before = snapshot(self.pack.root)
        self.audit(gate=True)
        self.assertEqual(before, snapshot(self.pack.root))


class RenderTests(BaseCase):
    def test_text_render_and_exit_codes(self):
        report = self.audit()
        text = audit.render_text(report)
        self.assertIn("READY", text)
        self.pack.write_json("extra.json", {"title": {"en": "only english"}})
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = audit.main(["--mod-dir", str(self.pack.root), "--skip-release-gate"])
        self.assertEqual(code, 1)
        self.assertIn("NOT READY", buf.getvalue())


if __name__ == "__main__":
    unittest.main()
