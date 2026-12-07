"""Zero-ROM tests: python tools/test_classic_creator_studio.py.

Only temporary, synthetic assets are used. Qt tests use the offscreen backend
when PySide6 is installed; every model/CLI test also runs without Qt.
"""
from __future__ import annotations

import copy
import csv
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

sys.dont_write_bytecode = True
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parent))
if importlib.util.find_spec("classic_creator_studio"):
    import classic_creator_studio as studio
else:
    studio = None


def text(en="Go!", ar="هيا يا ماجد!", ja="行こう！"):
    return {"en": en, "ar": ar, "ja": ja}


def layer_key(tick=0, **changes):
    result = dict(tick=tick, x=0, y=0, scale_bp=10000, opacity_bp=10000,
                  flip_x=False, flip_y=False, frame_index=0, easing="step")
    result.update(changes)
    return result


def camera_key(tick=0, **changes):
    result = dict(tick=tick, pan_x=0, pan_y=0, zoom_bp=10000,
                  shake_amplitude=0, flash_alpha=0, easing="step")
    result.update(changes)
    return result


def blank_temp_human_dubs(kit_dir: Path) -> tuple[Path, Path]:
    """Reset optional human dub columns in a temporary kit copy for deterministic baseline tests."""
    dub_csv = kit_dir / "arabic_dub_template.csv"
    if dub_csv.is_file():
        with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = [dict(r, human_arabic_dub="") for r in csv.DictReader(fh)]
        studio.save_arabic_dub_template_csv(dub_rows, dub_csv, create_backup=False)
    rev_csv = kit_dir / "arabic_moves_and_ui_review.csv"
    if rev_csv.is_file():
        rev_rows = [dict(r, human_approved_arabic_dub="") for r in studio.load_arabic_moves_and_ui_review_csv(rev_csv)]
        studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_csv, create_backup=False)
    return dub_csv, rev_csv


def scene_data():
    return {"format_version": 1, "id": "opening", "duration_ticks": 20, "fps": 60,
            "layers": [{"id": "hero", "kind": "character_sprite",
                        "asset_path": "assets/hero.png",
                        "keyframes": [layer_key(easing="linear"),
                                      layer_key(10, x=-9, y=20, frame_index=3, flip_x=True)]}],
            "camera_track": [camera_key(shake_amplitude=4, easing="linear"),
                             camera_key(10, pan_x=10, zoom_bp=20000, flash_alpha=5000,
                                        shake_amplitude=4)],
            "audio_cues": [{"id": "music", "tick": 0, "bgm_cue": "assets/theme.ogg", "sfx_cue": ""},
                           {"id": "hit", "tick": 5, "bgm_cue": "", "sfx_cue": "assets/hit.wav"}],
            "dialogue_cues": [{"id": "line1", "start_tick": 2, "end_tick": 8,
                               "speaker": text("Majid", "ماجد", "翼"), "text": text(),
                               "choices": [{"id": "again", "label": text(), "target_id": "start"}]}],
            "markers": [{"id": "start", "tick": 0}]}


def character_data(cid=256):
    return {"id": cid, "names": text("Majid", "ماجد", "翼"),
            "kit_palette": {"jersey": 0, "socks": 4294967295},
            "field_clips": {"run": {"frames": ["assets/hero.png", "assets/run.png"],
                                    "frame_ticks": 2, "loop": True}},
            "portraits": {"determined": "assets/hero.png"},
            "cinema_layers": {"face": "assets/hero.png"},
            "special_moves": {"7": {"visual": "assets/hero.png", "sfx": "assets/hit.wav"}}}


def variables():
    return [{"name": "stamina", "type": "integer", "min": 0, "max": 999,
             "initial": 100, "writable": True},
            {"name": "boost", "type": "basis_points", "min": 0, "max": 30000,
             "initial": 10000, "writable": True},
            {"name": "ready", "type": "boolean", "min": 0, "max": 1,
             "initial": 1, "writable": False}]


def script_data():
    return {"version": 1, "variables": variables(), "scripts": [
        {"id": "kickoff", "hook": "on_kickoff", "enabled": True,
         "source": "if (ready) { stamina = clamp(scale(stamina, 1.25), 0, 999); }"}]}


def make_project(with_assets=False):
    project = studio.StudioProject.new()
    if with_assets:
        project.scenes = [studio.SceneDocument.from_dict(scene_data())]
        project.characters = studio.CharacterCatalog.from_dict(
            {"version": 1, "characters": [character_data()]})
    project.scripts = studio.ScriptPack.from_dict(script_data())
    return project


def write_assets(root):
    # A synthetic one-pixel PNG also lets the real Qt decoder preview the fixture.
    def chunk(kind, payload):
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"\x00\x30\xc0\xa0\xff")) + chunk(b"IEND", b"")
    assets = {"hero.png": png, "run.png": png,
              "theme.ogg": b"OggSsynthetic music", "hit.wav": b"RIFFsyntheticWAVE"}
    (root / "assets").mkdir()
    for name, data in assets.items():
        (root / "assets" / name).write_bytes(data)


class AvailabilityTests(unittest.TestCase):
    def test_studio_module_is_created(self):
        self.assertIsNotNone(studio, "Create classic_creator_studio.py")


@unittest.skipIf(studio is None, "Studio module not created yet")
class SchemaTests(unittest.TestCase):
    def test_scene_round_trip_preserves_all_cpp_fields(self):
        document = studio.SceneDocument.from_json(json.dumps(scene_data(), ensure_ascii=False))
        self.assertEqual(document.to_dict(), scene_data())
        self.assertEqual(studio.SceneDocument.from_json(document.to_json()).to_dict(), scene_data())
        self.assertIn("هيا يا ماجد!", document.to_json())

    def test_character_round_trip_and_transparent_palette(self):
        data = {"version": 1, "characters": [character_data()]}
        catalog = studio.CharacterCatalog.from_dict(data)
        self.assertEqual(studio.CharacterCatalog.from_json(catalog.to_json()).to_dict(), data)
        self.assertEqual(catalog.to_dict()["characters"][0]["kit_palette"]["jersey"], 0)

    def test_optional_character_members_expand_to_cpp_defaults(self):
        catalog = studio.CharacterCatalog.from_json('{"version":1,"characters":[{"id":0}]}')
        self.assertEqual(catalog.to_dict(), {"version": 1, "characters": [
            {"id": 0, "names": {"en": "", "ar": "", "ja": ""}, "kit_palette": {},
             "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}}]})

    def test_script_round_trip_uses_min_max_and_sorted_collections(self):
        pack = studio.ScriptPack.from_dict(script_data())
        result = studio.ScriptPack.from_json(pack.to_json()).to_dict()
        self.assertEqual([v["name"] for v in result["variables"]], ["boost", "ready", "stamina"])
        self.assertEqual(next(v for v in result["variables"] if v["name"] == "stamina"), variables()[0])
        self.assertEqual(result["scripts"], script_data()["scripts"])

    def test_manifest_round_trip_exact_seven_layer_names(self):
        manifest = studio.ModManifest.new("test.pack")
        data = manifest.to_dict()
        data["layers"] = dict(zip(("rules", "roster", "events", "dialogue", "sprites", "audio", "shader"),
                                  ("rules.json", "roster.json", "events.json", "dialogue.json",
                                   "sprites.json", "audio.json", "shader.json")))
        result = studio.ModManifest.from_json(json.dumps(data)).to_dict()
        self.assertEqual(result, data)
        self.assertEqual(result["schema_version"], 1)
        self.assertEqual(result["version"], "1.0.0")

    def test_manifest_optional_description_and_partial_localization(self):
        data = studio.ModManifest.new().to_dict()
        del data["description"]
        data["title"] = {"ar": "حزمة ماجد"}
        result = studio.ModManifest.from_dict(data).to_dict()
        self.assertEqual(result["description"], {"en": "", "ar": "", "ja": ""})
        self.assertEqual(result["title"]["ar"], "حزمة ماجد")

    def test_schema_rejects_unknown_missing_and_duplicate_members(self):
        bad = scene_data()
        bad["duration"] = 20
        with self.assertRaises(studio.ValidationError):
            studio.SceneDocument.from_dict(bad)
        del bad["duration"]
        del bad["markers"]
        with self.assertRaises(studio.ValidationError):
            studio.SceneDocument.from_dict(bad)
        for payload in ('{"version":1,"version":1,"characters":[]}',
                        '{"version":1,"characters":[]} trailing'):
            with self.subTest(payload=payload), self.assertRaises(studio.ValidationError):
                studio.CharacterCatalog.from_json(payload)

    def test_integer_schema_rejects_float_exponent_boolean_and_nonfinite(self):
        for value in ("1.0", "1e0", "true", "NaN", "Infinity", "-Infinity"):
            with self.subTest(value=value), self.assertRaises(studio.ValidationError):
                studio.CharacterCatalog.from_json('{"version":' + value + ',"characters":[]}')

    def test_invalid_utf8_surrogates_and_controls_are_rejected(self):
        for value in (b'\xff', '{"version":1,"characters":[{"id":0,"names":{"ar":"\\ud800"}}]}'):
            with self.subTest(value=value), self.assertRaises(studio.ValidationError):
                studio.CharacterCatalog.from_json(value)
        data = scene_data()
        data["dialogue_cues"][0]["text"]["ar"] += "\x00"
        with self.assertRaises(studio.ValidationError):
            studio.SceneDocument.from_dict(data)

    def test_import_does_not_repair_keyframe_order_or_duplicate_ids(self):
        for mutation in ("reverse", "same_tick", "same_layer"):
            data = scene_data()
            if mutation == "reverse":
                data["layers"][0]["keyframes"].reverse()
            elif mutation == "same_tick":
                data["layers"][0]["keyframes"][1]["tick"] = 0
            else:
                data["layers"].append(copy.deepcopy(data["layers"][0]))
            with self.subTest(mutation=mutation), self.assertRaises(studio.ValidationError):
                studio.SceneDocument.from_dict(data)

    def test_scene_bounds_text_and_choice_targets(self):
        changes = [("duration_ticks", 0), ("duration_ticks", 1000000001), ("fps", 241)]
        for key, value in changes:
            data = scene_data()
            data[key] = value
            with self.subTest(key=key, value=value), self.assertRaises(studio.ValidationError):
                studio.SceneDocument.from_dict(data)
        for change in ("blank_ar", "bad_choice", "bad_scale", "negative_tick", "end_after_scene"):
            data = scene_data()
            if change == "blank_ar": data["dialogue_cues"][0]["text"]["ar"] = " \t"
            if change == "bad_choice": data["dialogue_cues"][0]["choices"][0]["target_id"] = "missing"
            if change == "bad_scale": data["layers"][0]["keyframes"][0]["scale_bp"] = 0
            if change == "negative_tick": data["camera_track"][0]["tick"] = -1
            if change == "end_after_scene": data["dialogue_cues"][0]["end_tick"] = 21
            with self.subTest(change=change), self.assertRaises(studio.ValidationError):
                studio.SceneDocument.from_dict(data)

    def test_character_ids_enums_clips_and_keys(self):
        for change in ("duplicate", "overflow", "action", "empty_frames", "ticks", "move_key", "palette"):
            data = {"version": 1, "characters": [character_data()]}
            profile = data["characters"][0]
            if change == "duplicate": data["characters"].append(copy.deepcopy(profile))
            if change == "overflow": profile["id"] = 4294967296
            if change == "action": profile["field_clips"]["fly"] = profile["field_clips"].pop("run")
            if change == "empty_frames": profile["field_clips"]["run"]["frames"] = []
            if change == "ticks": profile["field_clips"]["run"]["frame_ticks"] = 0
            if change == "move_key": profile["special_moves"]["007"] = {}
            if change == "palette": profile["kit_palette"]["bad key"] = 1
            with self.subTest(change=change), self.assertRaises(studio.ValidationError):
                studio.CharacterCatalog.from_dict(data)

    def test_versions_and_layer_paths_are_strict(self):
        for key, value in (("pack_id", "Bad ID"), ("version", "01.0.0"),
                           ("version", "4294967296.0.0"), ("target_engine_api", "1.0.1"),
                           ("target_engine_api", "2.0.0"), ("title", {"en": " "})):
            data = studio.ModManifest.new().to_dict()
            data[key] = value
            with self.subTest(key=key, value=value), self.assertRaises(studio.ValidationError):
                studio.ModManifest.from_dict(data)
        data = studio.ModManifest.new().to_dict()
        data["layers"] = {"scripts": "scripts.json"}
        with self.assertRaises(studio.ValidationError):
            studio.ModManifest.from_dict(data)

    def test_json_resource_limits_and_independent_snapshots(self):
        with self.assertRaises(studio.ValidationError):
            studio.strict_json_loads("[" * 40 + "0" + "]" * 40)
        with self.assertRaises(studio.ValidationError):
            studio.ScriptPack.from_json(" " * (1024 * 1024 + 1))
        document = studio.SceneDocument.from_dict(scene_data())
        result = document.to_dict()
        result["layers"].clear()
        self.assertEqual(len(document.to_dict()["layers"]), 1)


@unittest.skipIf(studio is None, "Studio module not created yet")
class ControllerTests(unittest.TestCase):
    def setUp(self):
        self.controller = studio.StudioController()

    def test_scene_crud_and_failed_edits_are_atomic(self):
        self.controller.add_scene(studio.SceneDocument.from_dict(scene_data()))
        changed = scene_data()
        changed["id"] = "renamed"
        self.controller.replace_scene("opening", studio.SceneDocument.from_dict(changed))
        before = self.controller.project.to_json()
        with self.assertRaises(studio.ValidationError):
            self.controller.add_scene(studio.SceneDocument.from_dict(changed))
        self.assertEqual(self.controller.project.to_json(), before)
        self.controller.delete_scene("renamed")
        self.assertEqual(self.controller.project.scenes, [])

    def test_track_keyframe_camera_dialogue_crud(self):
        self.controller.add_scene(studio.SceneDocument.new("scene", duration_ticks=30))
        self.controller.add_record("scene", "layers", {"id": "bg", "kind": "background",
            "asset_path": "assets/hero.png", "keyframes": []})
        self.controller.add_record("scene", "keyframes", layer_key(10), track_id="bg")
        self.controller.add_record("scene", "keyframes", layer_key(0), track_id="bg")
        self.controller.replace_record("scene", "keyframes", 10, layer_key(12, x=25), track_id="bg")
        self.controller.add_record("scene", "camera_track", camera_key(5, flash_alpha=1000))
        cue = scene_data()["dialogue_cues"][0]
        cue["choices"] = []
        self.controller.add_record("scene", "dialogue_cues", cue)
        data = self.controller.project.scenes[0].to_dict()
        self.assertEqual([key["tick"] for key in data["layers"][0]["keyframes"]], [0, 12])
        self.assertEqual(data["dialogue_cues"][0]["text"]["ar"], "هيا يا ماجد!")
        for collection, identity, track in (("keyframes", 12, "bg"), ("camera_track", 5, None),
                                            ("dialogue_cues", "line1", None), ("layers", "bg", None)):
            self.controller.delete_record("scene", collection, identity, track_id=track)
        self.assertEqual(self.controller.project.scenes[0].to_dict()["layers"], [])

    def test_missing_record_and_invalid_keyframe_leave_revision_unchanged(self):
        self.controller.add_scene(studio.SceneDocument.from_dict(scene_data()))
        before = self.controller.project.to_json()
        revision = self.controller.revision
        for action in (lambda: self.controller.delete_scene("missing"),
                       lambda: self.controller.add_record("opening", "camera_track", camera_key(20)),
                       lambda: self.controller.delete_record("opening", "markers", "start")):
            with self.assertRaises(studio.ValidationError):
                action()
            self.assertEqual(self.controller.project.to_json(), before)
            self.assertEqual(self.controller.revision, revision)

    def test_character_crud_does_not_overwrite_duplicate_ids(self):
        self.controller.add_character(character_data())
        with self.assertRaises(studio.ValidationError):
            self.controller.add_character(character_data())
        changed = character_data(0)
        changed["names"]["ar"] = "بسام"
        self.controller.replace_character(256, changed)
        self.assertEqual(self.controller.project.characters.to_dict()["characters"][0]["names"]["ar"], "بسام")
        self.controller.delete_character(0)
        self.assertEqual(self.controller.project.characters.to_dict()["characters"], [])

    def test_script_and_variable_crud_with_dependency_validation(self):
        self.controller.set_variables(variables())
        entry = script_data()["scripts"][0]
        self.controller.add_script(entry)
        changed = dict(entry, hook="on_goal", source="stamina = stamina + 1;")
        self.controller.replace_script("kickoff", changed)
        before = self.controller.project.to_json()
        with self.assertRaises(studio.ValidationError):
            self.controller.set_variables([])
        self.assertEqual(self.controller.project.to_json(), before)
        self.controller.delete_script("kickoff")
        self.controller.set_variables([])
        self.assertEqual(self.controller.project.scripts.to_dict()["variables"], [])

    def test_project_round_trip_file_save_and_load(self):
        project = make_project(True)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "project.json"
            studio.save_project(project, path)
            loaded = studio.load_project(path)
            self.assertEqual(loaded.to_dict(), project.to_dict())
            self.assertIn("هيا يا ماجد!", path.read_text(encoding="utf-8"))

    def test_project_asset_root_locator_round_trips_and_resolves_from_project_file(self):
        project = make_project()
        project.asset_root = "../artwork"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "projects").mkdir()
            path = root / "projects/project.json"
            studio.save_project(project, path)
            loaded = studio.load_project(path)
            self.assertEqual(loaded.asset_root, "../artwork")
            self.assertEqual(studio.resolve_project_asset_root(loaded, path), (root / "artwork").resolve())

    def test_snapshot_mutation_does_not_modify_controller(self):
        snapshot = self.controller.project
        snapshot.scenes.append(studio.SceneDocument.new("detached"))
        self.assertEqual(self.controller.project.scenes, [])


@unittest.skipIf(studio is None, "Studio module not created yet")
class PreviewTests(unittest.TestCase):
    def setUp(self):
        self.scene = studio.SceneDocument.from_dict(scene_data())

    def test_integer_interpolation_truncates_toward_zero_and_discrete_fields_step(self):
        result = studio.evaluate_scene(self.scene, 5)
        self.assertEqual(result["layers"][0]["value"]["x"], -4)
        self.assertEqual(result["layers"][0]["value"]["y"], 10)
        self.assertFalse(result["layers"][0]["value"]["flip_x"])
        self.assertEqual(result["layers"][0]["value"]["frame_index"], 0)
        self.assertEqual(result["camera"]["value"]["zoom_bp"], 15000)
        self.assertEqual(result["camera"]["value"]["flash_alpha"], 2500)
        self.assertEqual(result["camera"]["resolved_pan_x"], 5)
        self.assertEqual(result["camera"]["resolved_pan_y"], -4)

    def test_stateless_shake_pattern_and_half_open_dialogue(self):
        self.assertEqual([(studio.evaluate_scene(self.scene, t)["camera"]["shake_x"],
                           studio.evaluate_scene(self.scene, t)["camera"]["shake_y"]) for t in range(4)],
                         [(4, 0), (0, -4), (-4, 0), (0, 4)])
        self.assertEqual(len(studio.evaluate_scene(self.scene, 2)["dialogue"]), 1)
        self.assertEqual(studio.evaluate_scene(self.scene, 8)["dialogue"], [])
        cue = studio.evaluate_scene(self.scene, 5)["dialogue"][0]
        self.assertEqual(cue["cue"]["text"]["ar"], "هيا يا ماجد!")
        self.assertTrue(cue["ar_rtl"])

    def test_layers_hidden_before_first_key_and_hold_last(self):
        data = scene_data()
        data["layers"][0]["keyframes"].pop(0)
        scene = studio.SceneDocument.from_dict(data)
        self.assertFalse(studio.evaluate_scene(scene, 9)["layers"][0]["visible"])
        self.assertEqual(studio.evaluate_scene(scene, 19)["layers"][0]["value"]["x"], -9)

    def test_seek_is_silent_restores_bgm_and_rejects_invalid_tick_atomically(self):
        preview = studio.ScenePreviewController(self.scene)
        snapshot = preview.seek(5)
        self.assertEqual(snapshot["active_bgm"], "assets/theme.ogg")
        self.assertEqual(snapshot["audio_cues"], [])
        with self.assertRaises(studio.ValidationError):
            preview.seek(20)
        self.assertEqual(preview.tick, 5)
        self.assertEqual(preview.play()["audio_cues"][0]["id"], "hit")
        preview.pause()
        self.assertEqual(preview.play()["audio_cues"], [])
        preview.seek(19)
        preview.play()
        self.assertEqual(preview.advance()["tick"], 19)
        self.assertFalse(preview.playing)

    def test_arabic_locale_direction_without_text_reversal(self):
        for code in ("ar", "AR-sa", "ar_EG"):
            self.assertTrue(studio.is_rtl_language(code))
        for code in ("en", "ja", "arabic"):
            self.assertFalse(studio.is_rtl_language(code))


@unittest.skipIf(studio is None, "Studio module not created yet")
class ScriptTests(unittest.TestCase):
    def test_every_cpp_hook_is_accepted(self):
        for hook in ("on_kickoff", "on_stamina_tick", "on_shot_compare", "on_keeper_duel",
                     "on_special_check", "on_halftime", "on_goal", "on_custom_qol"):
            data = script_data()
            data["scripts"][0]["hook"] = hook
            with self.subTest(hook=hook):
                self.assertEqual(studio.ScriptPack.from_dict(data).to_dict()["scripts"][0]["hook"], hook)

    def test_typed_grammar_and_comments(self):
        valid = ["", "; {}", "/* مرحبا */ stamina = -5 + +6 * 2; // 日本語\n",
                 "if (ready && stamina < 100 || !ready) stamina = 5; else stamina = 6;",
                 "while (stamina > 0) { stamina = stamina - 1; }",
                 "boost = min(1.2500, max(500bp, boost));",
                 "boost = 2 * boost / 2; stamina = scale(stamina, boost);",
                 "boost = boost * 0.5; stamina = -9223372036854775808;"]
        for source in valid:
            with self.subTest(source=source):
                self.assertEqual(studio.validate_script(source, variables()), [])

    def test_invalid_syntax_types_and_readonly_assignments(self):
        invalid = ["stamina = 1", "unknown = 1;", "ready = true;", "if (1) stamina = 2;",
                   "stamina = 1.5;", "boost = 1;", "stamina = true + false;",
                   "stamina = clamp(1, 2, 3.0);", "boost = 1.23456;", "boost = 1.0bp;",
                   "stamina = 9223372036854775808;", "/* unclosed", "import os;",
                   "stamina = min(1);", "stamina = 1e3;", "boost = 1 / boost;"]
        for source in invalid:
            with self.subTest(source=source):
                self.assertTrue(studio.validate_script(source, variables()))

    def test_diagnostic_reports_utf8_byte_offset_and_line(self):
        source = "// ماجد\nstamina = ;"
        diagnostic = studio.validate_script(source, variables())[0]
        self.assertEqual(diagnostic.line, 2)
        self.assertEqual(diagnostic.offset, len(source[:source.index(";")].encode("utf-8")))
        self.assertIn("expression", diagnostic.message.lower())

    def test_disabled_bad_scripts_and_unknown_hooks_reject(self):
        for change in ("syntax", "hook", "duplicate", "variable"):
            data = script_data()
            data["scripts"][0]["enabled"] = False
            if change == "syntax": data["scripts"][0]["source"] = "stamina = ;"
            if change == "hook": data["scripts"][0]["hook"] = "on_win"
            if change == "duplicate": data["scripts"].append(copy.deepcopy(data["scripts"][0]))
            if change == "variable": data["variables"][0]["initial"] = 1000
            with self.subTest(change=change), self.assertRaises(studio.ValidationError):
                studio.ScriptPack.from_dict(data)

    def test_source_nesting_instruction_and_schema_limits(self):
        for source in (";" * 65537, "{" * 70 + "}" * 70, "stamina=1;" * 2100):
            with self.subTest(length=len(source)):
                self.assertTrue(studio.validate_script(source, variables()))
        data = script_data()
        data["variables"] = [dict(variables()[0], name="if")]
        with self.assertRaises(studio.ValidationError):
            studio.ScriptPack.from_dict(data)

    def test_short_circuit_instruction_limit_matches_native_compiler(self):
        schema = [{"name": "flag", "type": "boolean", "min": 0, "max": 1,
                   "initial": 0, "writable": True}]
        # Each statement emits six native instructions; halt adds one.
        self.assertEqual(studio.validate_script("flag = true && false;" * 682, schema), [])
        self.assertEqual(studio.validate_script("flag = true || false;" * 682, schema), [])
        self.assertTrue(studio.validate_script("flag = true && false;" * 683, schema))

    def test_native_literals_with_many_leading_zeros_remain_valid(self):
        schema = variables()
        self.assertEqual(studio.validate_script("stamina = " + "0" * 5000 + "1;", schema), [])
        self.assertEqual(studio.validate_script("boost = " + "0" * 5000 + "1.25;", schema), [])
        self.assertTrue(studio.validate_script("stamina = " + "9" * 5000 + ";", schema))

    def test_script_pack_diagnostics_and_fnv1a_fingerprint_parity(self):
        # Matches C++ classic_agy_script_vm_tests.cpp golden FNV-1a oracle.
        oracle = 14695981039346656037
        for byte in b'captain.agy.script-vm.v1\n{"version":1,"variables":[],"scripts":[]}':
            oracle = ((oracle ^ byte) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
        self.assertEqual(oracle, 5398008327094386704)
        self.assertEqual(studio.script_pack_fingerprint(studio.ScriptPack.new()), oracle)
        pack_with_loop = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": [{"name": "x", "type": "integer", "min": 0, "max": 100, "initial": 0, "writable": True}],
            "scripts": [
                {"id": "loop_rule", "hook": "on_halftime", "enabled": True, "source": "while (x < 5) { x = x + 1; }"},
                {"id": "disabled_rule", "hook": "on_goal", "enabled": False, "source": "x = 99;"},
            ],
        })
        diag = studio.validate_script_pack_diagnostics(pack_with_loop)
        self.assertTrue(diag["valid"])
        self.assertEqual(diag["enabled_count"], 1)
        self.assertEqual(diag["script_count"], 2)
        self.assertTrue(diag["warnings"])
        # Disabled scripts do not affect active fingerprint.
        pack_only_enabled = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": [{"name": "x", "type": "integer", "min": 0, "max": 100, "initial": 0, "writable": True}],
            "scripts": [{"id": "loop_rule", "hook": "on_halftime", "enabled": True, "source": "while (x < 5) { x = x + 1; }"}],
        })
        self.assertEqual(studio.script_pack_fingerprint(pack_with_loop),
                         studio.script_pack_fingerprint(pack_only_enabled))
        bad_diag = studio.validate_script_pack_json('{"version":1,"variables":[],"scripts":[{"id":"a","hook":"on_goal","enabled":true,"source":"x=1;"}]}')
        self.assertFalse(bad_diag["valid"])
        self.assertTrue(bad_diag["errors"])

    def test_simulate_script_hook_semantics_budget_and_original_lock(self):
        kit_scripts = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit" / "scripts.json"
        pack = studio.ScriptPack.from_json(kit_scripts.read_bytes())

        # Kickoff in Story triggers banner #1 cleanly.
        kick = studio.simulate_script_hook(pack, "on_kickoff", **{
            k: v for k, v in studio.sample_hook_scenario("kickoff").items() if k != "hook"
        }, language="ar")
        self.assertTrue(kick["ok"] and kick["executed"] and kick["banner_triggered"])
        self.assertEqual(kick["banner_code"], 1)
        self.assertIn("ركلة البداية", kick["banners"]["ar"])

        # Halftime trailing in Story gives +1000 bps and notification.
        ht_story = studio.simulate_script_hook(pack, "on_halftime", **{
            k: v for k, v in studio.sample_hook_scenario("halftime_trailing").items() if k != "hook"
        })
        self.assertTrue(ht_story["ok"] and ht_story["has_notification"])
        self.assertEqual(ht_story["halftime_recovery_bonus_bps"], 1000)

        # Halftime in Original locks gameplay modifiers to identity (0 / 10000).
        ht_orig = studio.simulate_script_hook(pack, "on_halftime", **{
            k: v for k, v in studio.sample_hook_scenario("halftime_original").items() if k != "hook"
        })
        self.assertTrue(ht_orig["ok"])
        self.assertEqual(ht_orig["halftime_recovery_bonus_bps"], 0)
        self.assertEqual(ht_orig["stamina_drain_scale_bps"], 10000)

        # Arithmetic truncation toward zero, scale, and atomic rollback on runaway/error.
        math_pack = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": [
                {"name": "x", "type": "integer", "min": -1000, "max": 1000, "initial": 10, "writable": True},
                {"name": "r", "type": "basis_points", "min": -20000, "max": 20000, "initial": 5000, "writable": True},
            ],
            "scripts": [
                {"id": "a_math", "hook": "on_goal", "enabled": True,
                 "source": "x = -7 / 3 + scale(-7, 5000bp); r = -1.2345 * 0.5000;"},
                {"id": "b_runaway", "hook": "on_stamina_tick", "enabled": True,
                 "source": "x = 99; while (true) { x = (x + 1) % 1000; }"},
                {"id": "c_divzero", "hook": "on_kickoff", "enabled": True,
                 "source": "x = 42; x = 1 / 0;"},
            ],
        })
        math_res = studio.simulate_script_hook(math_pack, "on_goal")
        self.assertTrue(math_res["ok"])
        self.assertEqual(math_res["registers"]["x"], -5)  # -2 + -3
        self.assertEqual(math_res["registers"]["r"], -6172)

        runaway = studio.simulate_script_hook(math_pack, "on_stamina_tick", budget=50000)
        self.assertFalse(runaway["ok"])
        self.assertEqual(runaway["error_code"], "budget_exceeded")
        self.assertEqual(runaway["effective_budget"], 10000)
        self.assertEqual(runaway["instructions_used"], 10000)
        self.assertEqual(runaway["registers"]["x"], 10)  # atomic rollback

        div0 = studio.simulate_script_hook(math_pack, "on_kickoff")
        self.assertFalse(div0["ok"])
        self.assertEqual(div0["error_code"], "division_by_zero")
        self.assertEqual(div0["registers"]["x"], 10)  # atomic rollback


@unittest.skipIf(studio is None, "Studio module not created yet")
class SafetyExportTests(unittest.TestCase):
    def test_portable_zero_rom_paths_reject_disguises_and_windows_aliases(self):
        bad_paths = ["../hero.png", "/hero.png", "C:/hero.png", "assets\\hero.png",
                     "assets//hero.png", "assets/./hero.png", "assets/%2e%2e/hero.png",
                     "assets/con.png", "assets/COM1.png", "assets/rom.NES.png", "assets/game.cmjpack",
                     "assets/rom.nes/hero.png", "assets/hero.png:stream", "assets/test.state108.png",
                     "assets/aux./hero.png", "assets/hero.png.", "assets/hero.png ",
                     "assets/dump.ram", "assets/patch.ips", "assets/tool.dll", "assets/pack.zip",
                     "assets/\x00hero.png"]
        for path in bad_paths:
            with self.subTest(path=path), self.assertRaises(studio.ValidationError):
                studio.validate_asset_path(path)
        self.assertIsNone(studio.validate_asset_path("assets/hero-01.PNG"))

    def test_character_and_scene_paths_reject_rom_references(self):
        data = scene_data()
        data["layers"][0]["asset_path"] = "assets/rom.nes.png"
        with self.assertRaises(studio.ValidationError):
            studio.SceneDocument.from_dict(data)
        profile = character_data()
        profile["portraits"]["neutral"] = "assets/private.cmjpack"
        with self.assertRaises(studio.ValidationError):
            studio.CharacterCatalog.from_dict({"version": 1, "characters": [profile]})

    def test_export_writes_cpp_documents_and_copies_only_referenced_assets(self):
        project = make_project(True)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            (source / "unrelated.txt").write_text("not exported", encoding="utf-8")
            destination = root / "kit"
            result = studio.export_kit(project, destination, source)
            self.assertEqual(result, destination)
            self.assertEqual(studio.ModManifest.from_json((destination / "mod_manifest.json").read_bytes()).to_dict(),
                             project.manifest.to_dict())
            self.assertEqual(studio.SceneDocument.from_json((destination / "scenes/0000.json").read_bytes()).to_dict(),
                             scene_data())
            self.assertEqual(studio.CharacterCatalog.from_json((destination / "characters.json").read_bytes()).to_dict(),
                             project.characters.to_dict())
            self.assertEqual(studio.ScriptPack.from_json((destination / "scripts.json").read_bytes()).to_dict(),
                             project.scripts.to_dict())
            self.assertEqual((destination / "assets/hero.png").read_bytes(), (source / "assets/hero.png").read_bytes())
            self.assertFalse((destination / "unrelated.txt").exists())
            self.assertTrue(studio.scan_pack_tree(destination).passed)
            self.assertEqual(studio.load_project(destination).to_dict(), project.to_dict())

    def test_renamed_rom_patch_executable_archive_signatures_are_rejected(self):
        for payload in (b"NES\x1a" + b"\0" * 20, b"FDS\x1a", b"PATCHpayload", b"BPS1data",
                        b"UPS1data", b"MZbinary", b"\x7fELFdata", b"PK\x03\x04zip"):
            with self.subTest(payload=payload), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                source = root / "source"
                source.mkdir()
                write_assets(source)
                (source / "assets/hero.png").write_bytes(payload)
                destination = root / "kit"
                with self.assertRaises(studio.ValidationError):
                    studio.export_kit(make_project(True), destination, source)
                self.assertFalse(destination.exists())

    def test_missing_files_collisions_and_existing_destination_are_atomic(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            destination = root / "kit"
            with self.assertRaises(studio.ValidationError):
                studio.export_kit(make_project(True), destination, root)
            self.assertFalse(destination.exists())
            destination.mkdir()
            sentinel = destination / "sentinel.txt"
            sentinel.write_text("keep", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.export_kit(make_project(), destination, root)
            self.assertEqual(sentinel.read_text(encoding="utf-8"), "keep")
            project = make_project()
            data = project.manifest.to_dict()
            data["layers"] = {"rules": "scripts.json"}
            project.manifest = studio.ModManifest.from_dict(data)
            (root / "scripts.json").write_text("{}", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.export_kit(project, root / "collision", root)
            self.assertFalse((root / "collision").exists())

    def test_declared_layer_files_are_included_and_checked(self):
        project = make_project()
        data = project.manifest.to_dict()
        data["layers"] = {"rules": "rules.json"}
        project.manifest = studio.ModManifest.from_dict(data)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "rules.json").write_text("{}", encoding="utf-8")
            studio.export_kit(project, root / "kit", root)
            self.assertEqual((root / "kit/rules.json").read_text(encoding="utf-8"), "{}")

    def test_export_rebases_authoring_asset_root_for_a_portable_kit(self):
        project = make_project(True)
        project.asset_root = "../private-authoring-location"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            studio.export_kit(project, root / "kit", root)
            exported = studio.load_project(root / "kit")
            self.assertEqual(exported.asset_root, ".")
            self.assertTrue(studio.validate_project_files(exported, root / "kit").passed)
            self.assertEqual(project.asset_root, "../private-authoring-location")

    def test_scanner_reports_unreferenced_private_payload(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "hidden.state108").write_bytes(b"private")
            (root / "image.png").write_bytes(b"NES\x1a" + bytes(16))
            report = studio.scan_pack_tree(root)
            self.assertFalse(report.passed)
            self.assertEqual({item.path for item in report.violations}, {"hidden.state108", "image.png"})

    def test_symlink_asset_escape_is_rejected_when_platform_permits_links(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            external = root / "outside"
            external.mkdir()
            write_assets(external)
            source = root / "source"
            source.mkdir()
            try:
                (source / "assets").symlink_to(external / "assets", target_is_directory=True)
            except OSError as error:
                self.skipTest(f"Platform does not allow symlink creation: {error}")
            with self.assertRaises(studio.ValidationError):
                studio.export_kit(make_project(True), root / "kit", source)

    def test_project_root_resolution_does_not_erase_a_symlink(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            actual = root / "actual"
            actual.mkdir()
            try:
                (root / "linked").symlink_to(actual, target_is_directory=True)
            except OSError as error:
                self.skipTest(f"Platform does not allow symlink creation: {error}")
            project = make_project()
            project.asset_root = "linked"
            with self.assertRaises(studio.ValidationError):
                studio.resolve_project_asset_root(project, root / "project.json")


@unittest.skipIf(studio is None, "Studio module not created yet")
class CLITests(unittest.TestCase):
    def run_cli(self, *arguments):
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONIOENCODING="utf-8")
        return subprocess.run([sys.executable, "-B", str(Path(studio.__file__)), *map(str, arguments)],
                              capture_output=True, text=True, encoding="utf-8", env=env, timeout=30)

    def test_cli_validate_and_export_without_qt_imports(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "project.json"
            studio.save_project(make_project(), path)
            checked = self.run_cli("--validate-project", path)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            self.assertTrue(json.loads(checked.stdout)["valid"])
            exported = self.run_cli("--export-kit", path, root / "kit")
            self.assertEqual(exported.returncode, 0, exported.stderr)
            self.assertTrue((root / "kit/mod_manifest.json").is_file())
            code = "import sys; import classic_creator_studio; assert 'PySide6' not in sys.modules"
            checked = subprocess.run([sys.executable, "-B", "-c", code], cwd=Path(studio.__file__).parent,
                                     capture_output=True, text=True, timeout=30)
            self.assertEqual(checked.returncode, 0, checked.stderr)

    def test_cli_rejects_invalid_project_and_missing_assets(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "project.json"
            path.write_text('{"studio_version":999}', encoding="utf-8")
            checked = self.run_cli("--validate-project", path)
            self.assertNotEqual(checked.returncode, 0)
            self.assertIn("error", checked.stderr.lower())
            studio.save_project(make_project(True), path)
            checked = self.run_cli("--validate-project", path)
            self.assertNotEqual(checked.returncode, 0)
            self.assertFalse((root / "kit").exists())

    def test_cli_resolves_saved_asset_root_locator(self):
        project = make_project(True)
        project.asset_root = "../artwork"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "artwork").mkdir()
            write_assets(root / "artwork")
            (root / "projects").mkdir()
            path = root / "projects/project.json"
            studio.save_project(project, path)
            result = self.run_cli("--validate-project", path)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)["assets_checked"], 4)

    def test_block19_audio_shader_export_choices_forwarding_and_rtl_lint(self):
        import classic_mod_validator as validator

        project = make_project(True)
        mdata = project.manifest.to_dict()
        mdata["description"] = {"en": "Block 19 pack", "ar": "حزمة تجريبية", "ja": "テストパック"}
        project.manifest = studio.ModManifest.from_dict(mdata)
        sd = project.scenes[0].to_dict()
        sd["markers"] = [{"id": "branch_a", "tick": 10}]
        sd["dialogue_cues"][0]["choices"] = [{
            "id": "choice_a",
            "label": {"en": "Pass", "ar": "تمرير", "ja": "パス"},
            "target_id": "branch_a",
        }]
        project.scenes = [studio.SceneDocument.from_dict(sd)]

        lint_ok = studio.lint_project_localization(project)
        self.assertTrue(lint_ok["ok"])
        self.assertEqual(lint_ok["diagnostics"], [])

        bad_project = copy.deepcopy(project)
        bad_sd = bad_project.scenes[0].to_dict()
        bad_sd["dialogue_cues"][0]["text"]["ar"] = "النتيجة 3-0 فقط"
        bad_project.scenes = [studio.SceneDocument.from_dict(bad_sd)]
        lint_warn = studio.lint_project_localization(bad_project)
        self.assertTrue(lint_warn["ok"])
        self.assertTrue(any(d["code"] == "BIDI_SCORE_UNSAFE" for d in lint_warn["diagnostics"]))

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            dest = root / "classic_mod_b19"
            studio.export_classic_mod_pack(
                project,
                dest,
                source,
                shader_preset="ntsc_warm",
                synth_audio_cues=("text_typewriter_blip", "referee_whistle_short", "title_theme"),
            )
            manifest = json.loads((dest / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["layers"]["shader"], "shader_preset.json")
            self.assertEqual(manifest["layers"]["audio"], "audio_pack/audio_manifest.json")
            shader_doc = json.loads((dest / "shader_preset.json").read_text(encoding="utf-8"))
            self.assertEqual(shader_doc["id"], "ntsc_warm")
            story_doc = json.loads((dest / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(story_doc["scenes"][0]["lines"][0]["choices"][0]["choice_id"], "choice_a")
            audio_manifest = json.loads((dest / "audio_pack" / "audio_manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(set(audio_manifest["track_overrides"]),
                             {"text_typewriter_blip", "referee_whistle_short", "title_theme"})
            for cue in audio_manifest["track_overrides"]:
                wav_file = dest / "audio_pack" / audio_manifest["track_overrides"][cue]["path"]
                self.assertTrue(wav_file.is_file() and wav_file.read_bytes().startswith(b"RIFF"))
            report = validator.validate_pack(dest)
            self.assertTrue(report["valid"], report["errors"])

            import classic_audio_previewer as audio
            loaded_audio = audio.load_audio_pack(dest / "audio_pack" / "audio_manifest.json")
            self.assertEqual(set(loaded_audio.overrides),
                             {"text_typewriter_blip", "referee_whistle_short", "title_theme"})
            for cue in loaded_audio.overrides:
                metrics = audio.analyze_audio(loaded_audio.overrides[cue].audio)
                self.assertEqual(metrics["clipped_samples"], 0)
                self.assertEqual(metrics["over_range_samples"], 0)

            # LRI/PDI protection clears BIDI_SCORE_UNSAFE warning cleanly.
            fixed_project = copy.deepcopy(bad_project)
            fixed_sd = fixed_project.scenes[0].to_dict()
            fixed_sd["dialogue_cues"][0]["text"]["ar"] = "النتيجة \u20663-0\u2069 فقط"
            fixed_project.scenes = [studio.SceneDocument.from_dict(fixed_sd)]
            self.assertEqual(studio.lint_project_localization(fixed_project)["diagnostics"], [])

    def test_block21_lineup_tactics_rules_export_and_inspector(self):
        project = make_project(True)
        mdata = project.manifest.to_dict()
        mdata["description"] = {"en": "Lineup test", "ar": "اختبار التشكيلة", "ja": "テスト"}
        project.manifest = studio.ModManifest.from_dict(mdata)

        lineup = studio.default_team_lineup()
        lineup["formation_id"] = 2
        lineup["ai_strategy_id"] = 3
        lineup["captain_actor_id"] = 10
        lineup["ace_actor_id"] = 9
        validated = studio.validate_team_lineup(lineup)
        self.assertEqual(len(validated["starting_actor_ids"]), 11)

        bad_dup = dict(lineup, starting_actor_ids=[1, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11])
        with self.assertRaises(studio.ValidationError):
            studio.validate_team_lineup(bad_dup)
        bad_overlap = dict(lineup, bench_actor_ids=[10, 12])
        with self.assertRaises(studio.ValidationError):
            studio.validate_team_lineup(bad_overlap)
        bad_captain = dict(lineup, captain_actor_id=99)
        with self.assertRaises(studio.ValidationError):
            studio.validate_team_lineup(bad_captain)
        with self.assertRaises(studio.ValidationError):
            studio.build_classic_rules_json({"preset": "story", "halftime_recovery_percent": 250})

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            dest = root / "lineup_mod"
            studio.export_classic_mod_pack(
                project,
                dest,
                source,
                team_lineup=lineup,
                rules_config={
                    "preset": "story",
                    "halftime_recovery_percent": 150,
                    "enable_extra_time": True,
                    "enable_penalty_shootout": True,
                },
            )
            manifest = json.loads((dest / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["layers"]["roster"], "roster_override.json")
            self.assertEqual(manifest["layers"]["rules"], "rules.json")
            roster = json.loads((dest / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster["teams"][0]["formation_id"], 2)
            self.assertEqual(roster["teams"][0]["ai_strategy_id"], 3)
            flags_by_id = {p["actor_id"]: p.get("player_type_flags", 0) for p in roster["players"]}
            self.assertTrue(flags_by_id[1] & studio.CLASSIC_PLAYER_FLAG_GK)
            self.assertTrue(flags_by_id[10] & studio.CLASSIC_PLAYER_FLAG_CAPTAIN)
            self.assertTrue(flags_by_id[9] & studio.CLASSIC_PLAYER_FLAG_ACE)
            rules_doc = json.loads((dest / "rules.json").read_text(encoding="utf-8"))
            self.assertEqual(rules_doc["preset"], "story")
            self.assertEqual(rules_doc["halftime_recovery_percent"], 150)

            inspect_ok = studio.inspect_classic_mod_pack(dest)
            self.assertTrue(inspect_ok["valid"], inspect_ok["formatted_report"])
            self.assertEqual(inspect_ok["errors"], [])

            (dest / "manifest.json").unlink()
            inspect_bad = studio.inspect_classic_mod_pack(dest)
            self.assertFalse(inspect_bad["valid"])
            self.assertTrue(any(e["code"] == "manifest_missing" for e in inspect_bad["errors"]))

    def test_block23_stage_overrides_triggers_and_self_audit(self):
        import classic_mod_validator as validator

        project = make_project(True)
        mdata = project.manifest.to_dict()
        mdata["description"] = {"en": "Campaign mod", "ar": "تعديل المسيرة", "ja": "キャンペーン"}
        project.manifest = studio.ModManifest.from_dict(mdata)
        project.scripts = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": list(studio.CLASSIC_HOST_SCRIPT_VARIABLES),
            "scripts": [{
                "id": "kickoff_guard",
                "hook": "on_kickoff",
                "enabled": True,
                "source": "if (difficulty_id != 0) { banner_code = 1; banner_triggered = true; }",
            }],
        })

        with self.assertRaises(studio.ValidationError):
            studio.validate_stage_override({"stage_id": 34})
        with self.assertRaises(studio.ValidationError):
            studio.validate_campaign_stage_overrides([{"stage_id": 2}, {"stage_id": 2}])

        stages = [
            {
                "stage_id": 0,
                "opponent_team_id": 3,
                "half_length_ticks": 180,
                "tie_policy": "extra_time_and_penalties",
                "bgm_track_id": "home_possession_bgm",
                "enemy_scale_bps": 12500,
                "halftime_recovery_percent": 125,
                "xp_multiplier_bps": 15000,
                "cutscene_id": "opening",
            },
            {
                "stage_id": 33,
                "opponent_team_id": 33,
                "half_length_ticks": 210,
                "tie_policy": "penalties_immediately",
                "enemy_scale_bps": 15000,
                "halftime_recovery_percent": 80,
                "xp_multiplier_bps": 20000,
                "cutscene_id": "",
            },
        ]

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            audit = studio.run_studio_self_audit(project, source, stage_overrides=stages)
            self.assertTrue(audit["ok"], audit["formatted_report"])
            self.assertTrue(audit["validator_ready"])
            self.assertEqual(len(audit["hook_matrix"]), 6)
            orig_halftime = next(
                r for r in audit["hook_matrix"] if r["hook"] == "on_halftime" and r["difficulty"] == "original"
            )
            hard_halftime = next(
                r for r in audit["hook_matrix"] if r["hook"] == "on_halftime" and r["difficulty"] == "hard"
            )
            self.assertEqual(orig_halftime["halftime_recovery_bonus_bps"], 0)
            self.assertEqual(hard_halftime["halftime_recovery_bonus_bps"], 2500)

            dest = root / "campaign_mod"
            studio.export_classic_mod_pack(project, dest, source, stage_overrides=stages)
            manifest = json.loads((dest / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["layers"]["roster"], "roster_override.json")
            self.assertEqual(manifest["layers"]["events"], "triggers.json")
            self.assertEqual(manifest["layers"]["rules"], "rules.json")
            roster = json.loads((dest / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual([s["stage_index"] for s in roster["stage_overrides"]], [0, 33])
            triggers = json.loads((dest / "triggers.json").read_text(encoding="utf-8"))
            self.assertEqual(triggers["rules"][0]["then"][0]["scene_id"], "opening")
            self.assertTrue(validator.validate_pack(dest)["valid"])

            # Bad Arabic bare score + unguarded/faulting script trigger findings with exact tab_hint.
            bad_proj = copy.deepcopy(project)
            bad_sd = bad_proj.scenes[0].to_dict()
            bad_sd["dialogue_cues"][0]["text"]["ar"] = "النتيجة 2-1"
            bad_proj.scenes = [studio.SceneDocument.from_dict(bad_sd)]
            bad_proj.scripts = studio.ScriptPack.from_dict({
                "version": 1,
                "variables": list(studio.CLASSIC_HOST_SCRIPT_VARIABLES),
                "scripts": [{
                    "id": "faulty",
                    "hook": "on_halftime",
                    "enabled": True,
                    "source": "halftime_recovery_bonus_bps = 500bp; banner_code = 1 / (home_score - home_score);",
                }],
            })
            bad_audit = studio.run_studio_self_audit(bad_proj, source)
            self.assertFalse(bad_audit["ok"])
            codes = {f["code"]: f["tab_hint"] for f in bad_audit["findings"]}
            self.assertEqual(codes.get("BIDI_SCORE_UNSAFE"), "Scene Builder")
            self.assertEqual(codes.get("ORIGINAL_DIFFICULTY_UNGUARDED"), "Script & Logic Editor")
            self.assertEqual(codes.get("SCRIPT_RUNTIME_FAULT"), "Script & Logic Editor")

    def test_block25_starter_templates_self_audit_and_import_roundtrip(self):
        import classic_mod_validator as validator

        with self.assertRaises(studio.ValidationError):
            studio.create_project_from_template("unknown_template")

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for tid in studio.STARTER_PROJECT_TEMPLATES:
                with self.subTest(template=tid):
                    project = studio.create_project_from_template(tid)
                    audit = studio.run_studio_self_audit(project, root)
                    self.assertTrue(audit["ok"], audit["formatted_report"])
                    self.assertEqual(audit["errors"], 0, audit["formatted_report"])
                    self.assertEqual(audit["warnings"], 0, audit["formatted_report"])
                    self.assertTrue(audit["validator_ready"])

                    dest = root / f"export_{tid}"
                    studio.export_classic_mod_pack(project, dest, root)
                    report = validator.validate_pack(dest)
                    self.assertTrue(report["valid"], report["errors"])

                    reimported = studio.import_classic_mod_bundle(dest)
                    self.assertEqual(
                        reimported["project"].manifest.to_dict()["pack_id"],
                        project.manifest.to_dict()["pack_id"],
                    )
                    self.assertIsNotNone(reimported["team_lineup"])
                    self.assertIsNotNone(reimported["rules_config"])
                    self.assertIsNotNone(reimported["stage_overrides"])
                    self.assertIsNotNone(reimported["shader_preset"])
                    self.assertIsNotNone(reimported["synth_audio_cues"])
                    self.assertTrue((dest / "triggers.json").is_file())

    def test_block27_name_bank_defaults_validation_and_rtl_advisories(self):
        defaults = studio.default_classic_dub_name_bank()
        self.assertGreaterEqual(len(defaults), 20)
        self.assertTrue(all(1 <= row["actor_id"] <= 63 for row in defaults))
        res_ok = studio.validate_name_bank_entries(defaults)
        self.assertTrue(res_ok["ok"], res_ok["diagnostics"])
        self.assertEqual(res_ok["errors"], 0)
        self.assertEqual(res_ok["warnings"], 0)

        # type_id alias 1..63 works cleanly; 0 and >255 are rejected.
        alias_res = studio.validate_name_bank_entries([
            {"type_id": 10, "en": "Makoto Soda", "ar": "حازم", "ja": "早田誠"},
        ])
        self.assertTrue(alias_res["ok"])
        self.assertEqual(alias_res["entries"][0]["actor_id"], 10)

        # Warnings for >16 display columns & missing Arabic letters; errors for bad ID / empty / U+FFFD / >64 chars.
        mixed = studio.validate_name_bank_entries([
            {"actor_id": 0, "en": "Zero", "ar": "صفر", "ja": "ゼロ"},
            {"type_id": 0, "en": "Zero", "ar": "صفر", "ja": "ゼロ"},
            {"actor_id": 256, "en": "High", "ar": "عالي", "ja": "高い"},
            {"actor_id": 1, "en": "Tsubasa Oozora Very Long HUD Name", "ar": "Tsubasa", "ja": "大空翼"},
            {"actor_id": 1, "en": "Duplicate", "ar": "مكرر", "ja": "重複"},
            {"actor_id": 2, "en": "", "ar": "ياسين\ufffd", "ja": "A" * 65},
        ])
        self.assertFalse(mixed["ok"])
        codes = {d["code"] for d in mixed["diagnostics"]}
        self.assertTrue({
            "invalid_actor_id",
            "duplicate_actor_id",
            "empty_name",
            "replacement_char",
            "name_too_long",
            "classic_hud_overflow",
            "arabic_script_missing",
        }.issubset(codes), codes)

    def test_block27_name_bank_csv_json_and_mod_pack_roundtrip(self):
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            project = make_project(True)
            m = project.manifest.to_dict()
            m["description"] = text("Arabic dub test", "اختبار الدبلجة العربية", "アラビア語ダブ")
            project.manifest = studio.ModManifest.from_dict(m)
            project.characters = studio.CharacterCatalog.from_dict(
                {"version": 1, "characters": [character_data(1)]}
            )
            entries = [
                {"actor_id": 1, "en": "Tsubasa Oozora", "ar": "ماجد كامل", "ja": "大空翼"},
                {"actor_id": 4, "en": "Kojiro Hyuga", "ar": "بسام", "ja": "日向小次郎"},
            ]
            updated = studio.apply_name_bank_to_project(project, entries)
            # Preserves existing character #1 palette & special_moves while updating Classic names.
            char1 = next(c for c in updated.characters.to_dict()["characters"] if c["id"] == 1)
            self.assertEqual(char1["names"]["ar"], "ماجد كامل")
            self.assertIn("assets/hero.png", char1["portraits"].values())

            csv_path = root / "dub_names.csv"
            csv_text = studio.export_name_bank_csv(updated, csv_path)
            self.assertIn("actor_id,en,ar,ja", csv_text)
            imported_csv = studio.import_name_bank_csv("\ufeff" + csv_path.read_text(encoding="utf-8"))
            self.assertEqual([r["actor_id"] for r in imported_csv], [1, 4])
            self.assertEqual(imported_csv[1]["ar"], "بسام")

            json_path = root / "dub_names.json"
            json_payload = studio.export_name_bank_json(updated, json_path)
            self.assertIn("players", json_payload)
            imported_json = studio.import_name_bank_json(json_path)
            self.assertEqual(imported_json[0]["ar"], "ماجد كامل")

            # Roundtrips cleanly through roster_override.json["players"] and passes C++ validator schema.
            dest = root / "dub_pack_export"
            studio.export_classic_mod_pack(updated, dest, source)
            roster = json.loads((dest / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual({p["actor_id"] for p in roster["players"]}, {1, 4})
            report = validator.validate_pack(dest)
            self.assertTrue(report["valid"], report["errors"])

            reimported = studio.import_classic_mod_bundle(dest)
            extracted = studio.extract_name_bank_from_project(reimported["project"])
            self.assertEqual([r["actor_id"] for r in extracted], [1, 4])
            self.assertEqual(extracted[0]["ar"], "ماجد كامل")
            self.assertEqual(extracted[1]["ar"], "بسام")

    def test_block27_diff_studio_project_vs_pack(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            baseline_bundle = studio.get_starter_template_bundle("arabic_story_episode")
            baseline_dir = root / "baseline_pack"
            studio.export_classic_mod_pack(
                baseline_bundle["project"],
                baseline_dir,
                root,
                shader_preset=baseline_bundle["shader_preset"],
                synth_audio_cues=baseline_bundle["synth_audio_cues"],
                team_lineup=baseline_bundle["team_lineup"],
                rules_config=baseline_bundle["rules_config"],
                stage_overrides=baseline_bundle["stage_overrides"],
            )

            # Re-imported bundle matches baseline folder cleanly with 0 diffs.
            reimported = studio.import_classic_mod_bundle(baseline_dir)
            no_diff = studio.diff_studio_project_vs_pack(reimported, baseline_dir)
            self.assertFalse(no_diff["has_changes"], no_diff["formatted_report"])
            self.assertEqual(no_diff["total_changes"], 0)

            # Edit manifest, actor dub name, scene, script, lineup, rules, stage, shader, audio.
            edited_proj = copy.deepcopy(reimported["project"])
            m = edited_proj.manifest.to_dict()
            m["title"]["en"] = "Edited Arabic Dub"
            edited_proj.manifest = studio.ModManifest.from_dict(m)

            edited_proj = studio.apply_name_bank_to_project(edited_proj, [
                {"actor_id": 1, "en": "Captain Tsubasa", "ar": "الكابتن ماجد", "ja": "大空翼"},
            ])
            s0 = edited_proj.scenes[0].to_dict()
            s0["dialogue_cues"][0]["text"]["en"] = "Kickoff changed!"
            edited_proj.scenes[0] = studio.SceneDocument.from_dict(s0)

            sc = edited_proj.scripts.to_dict()
            sc["scripts"][0]["source"] = "halftime_recovery_bonus_bps = 250bp;"
            edited_proj.scripts = studio.ScriptPack.from_dict(sc)

            edited_lineup = copy.deepcopy(reimported["team_lineup"])
            edited_lineup["formation_id"] = 2
            edited_rules = copy.deepcopy(reimported["rules_config"])
            edited_rules["halftime_recovery_percent"] = 150
            edited_stages = copy.deepcopy(reimported["stage_overrides"])
            edited_stages[0]["enemy_scale_bps"] = 13000

            diff_res = studio.diff_studio_project_vs_pack(
                {
                    "project": edited_proj,
                    "team_lineup": edited_lineup,
                    "rules_config": edited_rules,
                    "stage_overrides": edited_stages,
                    "shader_preset": "crt_aperture_grille",
                    "synth_audio_cues": ["text_typewriter_blip", "ball_kick_shot"],
                },
                baseline_dir,
            )
            self.assertTrue(diff_res["has_changes"])
            self.assertTrue(diff_res["sections"]["scripts"]["fingerprint_changed"])
            changed_cats = {e["category"] for e in diff_res["entries"]}
            for expected_cat in (
                "manifest", "characters", "name_overrides", "scenes", "scripts",
                "team_lineup", "rules_config", "stage_overrides", "shader_preset", "synth_audio_cues",
            ):
                self.assertIn(expected_cat, changed_cats, diff_res["formatted_report"])

    def test_block28_portrait_quantize_and_audio_cue_routing_roundtrip(self):
        import classic_mod_validator as validator
        import classic_scene_renderer as renderer
        import classic_asset_pack_builder as builder

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            # Create custom 64x64 portrait PNG + valid RIFF PCM16 WAV file.
            px = bytearray(64 * 64 * 4)
            for y in range(64):
                for x in range(64):
                    off = (y * 64 + x) * 4
                    px[off:off + 4] = b"\x00\x00\x00\x00" if (x < 8 and y < 8) else bytes((34, 108, 212, 255))
            raw_png_path = root / "drop_portrait.png"
            raw_png_path.write_bytes(renderer.ImageRGBA(64, 64, bytes(px)).to_png())

            wav_payload, _ = studio.synthesize_classic_cue_wav("ball_kick_shot", sample_rate=44100)
            custom_wav_path = source / "assets" / "custom_shot.wav"
            custom_wav_path.write_bytes(wav_payload)

            project = make_project(True)
            m = project.manifest.to_dict()
            m["description"] = text("Block 28 audio & sprite mod", "حزمة صور وصوت", "スプライト音声モッド")
            project.manifest = studio.ModManifest.from_dict(m)

            project, rel_portrait, png16 = studio.stage_quantized_portrait_on_project(
                project, 1, raw_png_path, expression="determined", target_size=16, palette="nankatsu_blue"
            )
            self.assertEqual(rel_portrait, "assets/portraits/actor_1_determined.png")
            self.assertEqual((builder.inspect_png(png16).width, builder.inspect_png(png16).height), (16, 16))

            routes = {
                "kickoff": {"mode": "synth", "preset": "pre_match_briefing"},
                "halftime": {"mode": "synth", "preset": "halftime_tactics_bgm"},
                "victory": {"mode": "synth", "preset": "victory_result_bgm"},
                "home_possession": {
                    "mode": "wav",
                    "wav_path": "assets/custom_shot.wav",
                    "gain_db": -1.5,
                    "loop_start_sample": 0,
                    "loop_end_sample": 1000,
                },
                "ball_kick_pass": {"mode": "synth", "preset": "ball_kick_pass"},
                "ball_kick_shot": {"mode": "wav", "wav_path": str(custom_wav_path)},
                "keeper_catch": {"mode": "synth", "preset": "keeper_catch"},
                "keeper_punch": {"mode": "synth", "preset": "keeper_punch"},
                "crowd_goal_cheer": {"mode": "synth", "preset": "crowd_goal_cheer"},
                "referee_whistle_short": {"mode": "synth", "preset": "referee_whistle_short"},
                "referee_whistle_long": {"mode": "synth", "preset": "referee_whistle_long"},
                "away_possession": {"mode": "builtin"},
            }
            dest = root / "block28_exported"
            studio.export_classic_mod_pack(project, dest, source, audio_routes=routes)
            self.assertTrue((dest / rel_portrait).is_file())
            self.assertTrue((dest / "audio_pack" / "pre_match_briefing.wav").is_file())
            self.assertTrue((dest / "audio_pack" / "home_possession_bgm.wav").is_file())
            self.assertTrue((dest / "audio_pack" / "ball_kick_shot.wav").is_file())
            self.assertFalse((dest / "audio_pack" / "away_possession_bgm.wav").exists())

            amanifest = json.loads((dest / "audio_pack" / "audio_manifest.json").read_text(encoding="utf-8"))
            self.assertIn("pre_match_briefing", amanifest["track_overrides"])
            self.assertEqual(amanifest["track_overrides"]["home_possession_bgm"]["gain_db"], -1.5)
            # C++ strict schema: only path/gain_db/loop_* keys allowed.
            for ov in amanifest["track_overrides"].values():
                self.assertTrue(set(ov).issubset({"path", "gain_db", "loop_start_sample", "loop_end_sample"}))

            report = validator.validate_pack(dest)
            self.assertTrue(report["valid"], report["errors"])

            # Fake disguised WAV rejected cleanly.
            bad_wav = root / "disguised.wav"
            bad_wav.write_bytes(b"PK\x03\x04not_a_wav")
            with self.assertRaises(studio.ValidationError):
                studio.export_classic_mod_pack(
                    project,
                    root / "bad_pack",
                    source,
                    audio_routes={"ball_kick_shot": {"mode": "wav", "wav_path": str(bad_wav)}},
                )

            reimported = studio.import_classic_mod_bundle(dest)
            self.assertIn(rel_portrait, getattr(reimported["project"], "_staged_assets", {}))
            self.assertIn("ball_kick_shot", reimported["audio_routes"])
            self.assertEqual(reimported["audio_routes"]["home_possession_bgm"]["gain_db"], -1.5)

            # Re-exporting the imported bundle to a new folder needs zero extra asset_root files!
            dest2 = root / "block28_reexported"
            studio.export_classic_mod_pack(reimported["project"], dest2, root)
            self.assertTrue((dest2 / rel_portrait).is_file())
            self.assertTrue((dest2 / "audio_pack" / "ball_kick_shot.wav").is_file())
            self.assertTrue(validator.validate_pack(dest2)["valid"])

    def test_block31_import_name_bank_review_csv_and_special_move_preview_scene(self):
        import classic_scene_renderer as renderer

        template_csv = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit" / "arabic_dub_template.csv"
        with template_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            raw_by_id = {int(r["type_id"]): r for r in csv.DictReader(fh)}
        self.assertEqual(raw_by_id[1]["current_arabic_default"], "تسوباسا أوزورا")
        self.assertEqual(raw_by_id[32]["current_arabic_default"], "جون ميسوغي")

        imported = studio.import_name_bank_csv(template_csv)
        self.assertEqual(len(imported), 63)
        by_id = {row["actor_id"]: row for row in imported}
        self.assertEqual(by_id[1]["ar"], raw_by_id[1]["human_arabic_dub"].strip() or "تسوباسا أوزورا")
        self.assertEqual(by_id[32]["ar"], raw_by_id[32]["human_arabic_dub"].strip() or "جون ميسوغي")

        # Isolated synthetic blank CSV confirms empty human_arabic_dub falls back to transliterated defaults.
        with tempfile.TemporaryDirectory() as tmp_dir:
            blank_csv = Path(tmp_dir) / "arabic_dub_template.csv"
            studio.save_arabic_dub_template_csv(
                [dict(row, human_arabic_dub="") for _, row in sorted(raw_by_id.items())],
                blank_csv,
                create_backup=False,
            )
            blank_by_id = {row["actor_id"]: row for row in studio.import_name_bank_csv(blank_csv)}
            self.assertEqual(blank_by_id[1]["ar"], "تسوباسا أوزورا")
            self.assertEqual(blank_by_id[32]["ar"], "جون ميسوغي")

        # Prefer human_arabic_dub when non-empty, fall back cleanly to current_arabic_default when empty.
        edited_csv = (
            "\ufefftype_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
            "1,FW,Tsubasa Oozora,大空翼,تسوباسا أوزورا,ماجد,Approved dub\n"
            "4,FW,Kojiro Hyuga,日向小次郎,كوجيرو هيوغا,,Keep transliterated default\n"
            "32,MF,Jun Misugi,三杉淳,جون ميسوغي,مازن,Approved dub\n"
        )
        merged = {row["actor_id"]: row for row in studio.import_name_bank_csv(edited_csv)}
        self.assertEqual(merged[1]["ar"], "ماجد")
        self.assertEqual(merged[4]["ar"], "كوجيرو هيوغا")
        self.assertEqual(merged[32]["ar"], "مازن")

        # Special-move cutscene preview scene swaps portraits & renders Arabic RTL + shader filter.
        doc = studio.build_special_move_preview_scene("drive_shot")
        doc_dict = doc.to_dict()
        cat = {
            "version": 1,
            "characters": [
                {
                    "id": 1,
                    "names": {"en": "Tsubasa Oozora", "ar": "تسوباسا أوزورا", "ja": "大空翼"},
                    "kit_palette": {"jersey": 0x1E6BD6FF, "trim": 0xFFFFFFFF},
                    "field_clips": {},
                    "portraits": {},
                    "cinema_layers": {},
                    "special_moves": {},
                }
            ],
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            p0 = renderer.resolve_scene_portrait_for_tick(doc_dict, cat, tick=0, asset_root=root, language="ar")
            p30 = renderer.resolve_scene_portrait_for_tick(doc_dict, cat, tick=30, asset_root=root, language="ar")
            self.assertIsNotNone(p0)
            self.assertIsNotNone(p30)
            self.assertEqual(p0["expression"], "determined")
            self.assertEqual(p30["expression"], "shouting")
            self.assertNotEqual(p0["png"], p30["png"])

            snap30 = studio.evaluate_scene(doc, 30)
            self.assertGreater(snap30["camera"]["value"]["flash_alpha"], 0)
            self.assertGreater(snap30["camera"]["value"]["shake_amplitude"], 0)
            self.assertIn("التسديدة اللولبية", snap30["dialogue"][0]["cue"]["text"]["ar"])

            png_crisp = renderer.render_scene_thumbnail_png(
                doc_dict, root, tick=30, language="ar", catalog=cat, shader_preset="crisp_pixel"
            )
            png_crt = renderer.render_scene_thumbnail_png(
                doc_dict, root, tick=30, language="ar", catalog=cat, shader_preset="crt_scanlines"
            )
            self.assertNotEqual(png_crisp, png_crt)


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class ArabicMovesReviewAndWizardTests(unittest.TestCase):
    def test_arabic_moves_review_csv_load_save_bom_and_empty_preservation(self):
        import csv
        import classic_mod_validator as validator

        src = studio.default_arabic_moves_review_csv_path()
        rows = studio.load_arabic_moves_and_ui_review_csv(src)
        self.assertGreaterEqual(len(rows), 60)
        self.assertTrue(all(r["human_approved_arabic_dub"] == "" for r in rows))

        # Edit a single approval + reviewer note while leaving all other rows empty.
        edited = copy.deepcopy(rows)
        for row in edited:
            if row["id"] == "move_drive_shot":
                row["human_approved_arabic_dub"] = "تسديدة المجد اللولبية"
                row["notes"] = "Approved dub wording"
                break

        with tempfile.TemporaryDirectory() as directory:
            out_csv = Path(directory) / "arabic_moves_and_ui_review.csv"
            studio.save_arabic_moves_and_ui_review_csv(edited, out_csv)
            raw_bytes = out_csv.read_bytes()
            self.assertTrue(raw_bytes.startswith(b"\xef\xbb\xbf"))
            reloaded = studio.load_arabic_moves_and_ui_review_csv(out_csv)
            self.assertEqual(len(reloaded), len(rows))
            by_id = {r["id"]: r for r in reloaded}
            self.assertEqual(by_id["move_drive_shot"]["human_approved_arabic_dub"], "تسديدة المجد اللولبية")
            self.assertEqual(by_id["move_drive_shot"]["notes"], "Approved dub wording")
            self.assertEqual(by_id["move_tiger_shot"]["human_approved_arabic_dub"], "")

            # Confirm saved CSV passes classic_mod_validator CSV check.
            parsed_reader = csv.DictReader(raw_bytes.decode("utf-8-sig").splitlines())
            self.assertEqual(list(parsed_reader.fieldnames or []), list(studio.ARABIC_MOVES_UI_REVIEW_COLUMNS))
            errors = []
            validator.check_review_csv(raw_bytes.decode("utf-8"), "arabic_moves_and_ui_review.csv", errors)
            self.assertEqual(errors, [])

    def test_export_approved_arabic_dub_overrides_updates_story_and_roster_only_for_nonempty(self):
        import classic_mod_validator as validator

        project = studio.StudioProject.new()
        manifest = project.manifest.to_dict()
        manifest["description"] = {"en": "Clean test", "ar": "اختبار نظيف", "ja": "クリーンテスト"}
        project.manifest = studio.ModManifest.from_dict(manifest)
        rows = studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            pack_empty = root / "pack_untouched"
            studio.export_classic_mod_pack(project, pack_empty, source)
            story_before = (pack_empty / "story_pack.json").read_text(encoding="utf-8")
            noop = studio.export_approved_arabic_dub_overrides(rows, pack_empty)
            self.assertEqual(noop["applied_count"], 0)
            self.assertEqual(noop["untouched_empty_rows"], len(rows))
            self.assertEqual((pack_empty / "story_pack.json").read_text(encoding="utf-8"), story_before)
            self.assertFalse((pack_empty / "roster_override.json").exists())

            # Now approve only 2 entries (`move_drive_shot` and `ui_game_title`), leaving the rest empty.
            for r in rows:
                if r["id"] == "move_drive_shot":
                    r["human_approved_arabic_dub"] = "التسديدة اللولبية المعتمدة"
                elif r["id"] == "ui_game_title":
                    r["human_approved_arabic_dub"] = "الكابتن ماجد — النسخة الكلاسيكية"

            pack_approved = root / "pack_approved"
            studio.export_classic_mod_pack(project, pack_approved, source)
            applied = studio.export_approved_arabic_dub_overrides(rows, pack_approved)
            self.assertEqual(applied["approved_review_rows"], 2)
            self.assertEqual(applied["untouched_empty_rows"], len(rows) - 2)
            self.assertEqual(applied["story_applied"], 2)
            self.assertEqual(applied["roster_applied"], 1)

            story_doc = json.loads((pack_approved / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(sorted(story_doc["approved_arabic_overrides"].keys()), ["move_drive_shot", "ui_game_title"])
            roster_doc = json.loads((pack_approved / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(len(roster_doc["special_moves"]), 1)
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "التسديدة اللولبية المعتمدة")

            report = validator.validate_pack(pack_approved)
            self.assertTrue(report["valid"], report["errors"])

    def test_run_classic_mod_wizard_happy_path_and_validation_blocking(self):
        bundle = studio.get_starter_template_bundle("arabic_story_episode")
        project = bundle["project"]
        rows = studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())
        rows[0]["human_approved_arabic_dub"] = "ضربة النصر اللولبية"

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            # 1. Validation failure (empty required description) blocks export & launch cleanly.
            bad_project = studio.StudioProject.from_dict(project.to_dict())
            bad_manifest = bad_project.manifest.to_dict()
            bad_manifest["description"]["en"] = ""
            bad_project.manifest = studio.ModManifest.from_dict(bad_manifest)
            blocked_dest = root / "should_not_exist"
            called = []
            blocked = studio.run_classic_mod_wizard(
                bad_project,
                blocked_dest,
                source,
                launch=True,
                runner=lambda cmd: called.append(cmd),
            )
            self.assertFalse(blocked["ok"])
            self.assertEqual(blocked["stage"], "validate")
            self.assertFalse(blocked_dest.exists())
            self.assertEqual(called, [])

            # 2. Valid project -> validates -> exports -> validates pack -> builds command & launches via mock runner.
            good_dest = root / "wizard_good_mod"
            preview_res = studio.run_classic_mod_wizard(
                project,
                good_dest,
                source,
                shader_preset="crt_scanlines",
                review_csv_rows=rows,
                host="sdl",
                language="ar",
                story_preview=True,
                launch=False,
            )
            self.assertTrue(preview_res["ok"], preview_res)
            self.assertEqual(preview_res["stage"], "ready")
            self.assertTrue(preview_res["validator_report"]["valid"])
            self.assertEqual(preview_res["override_report"]["approved_review_rows"], 1)
            cmd = preview_res["launch_info"]["command"]
            self.assertIn("--mod-pack", cmd)
            self.assertIn(str(good_dest), cmd)
            self.assertIn("--shader", cmd)
            self.assertIn("crt_scanlines", cmd)
            self.assertIn("--story-preview", cmd)

            # 3. Launch=True with a fresh folder invokes runner with exact CLI command.
            launched_dest = root / "wizard_launch_mod"
            launch_res = studio.run_classic_mod_wizard(
                project,
                launched_dest,
                source,
                host="win32",
                language="ar",
                launch=True,
                runner=lambda c: called.append(c),
            )
            self.assertTrue(launch_res["ok"], launch_res)
            self.assertTrue(launch_res["launched"])
            self.assertEqual(len(called), 1)
            self.assertIn("captain-match-window.exe", called[0][0])


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class Block35ReadinessAndRtlPreviewTests(unittest.TestCase):
    def test_arabic_dub_readiness_counts_and_japanese_default_non_blocking(self):
        report = studio.analyze_arabic_dub_readiness()
        self.assertTrue(report["ok"], report["formatted_report"])
        self.assertTrue(report["ready_for_export"])
        self.assertEqual(report["error_count"], 0)
        actors_approved = report["actors"]["approved_custom"]
        moves_approved = report["moves_and_ui"]["approved_custom"]
        self.assertEqual(report["actors"]["total"], 63)
        self.assertGreaterEqual(actors_approved, 0)
        self.assertLessEqual(actors_approved, 63)
        self.assertEqual(report["actors"]["japanese_default"], 63 - actors_approved)
        self.assertEqual(report["actors"]["pending_review"], 0)
        self.assertEqual(report["moves_and_ui"]["total"], 60)
        self.assertGreaterEqual(moves_approved, 0)
        self.assertLessEqual(moves_approved, 60)
        self.assertEqual(report["moves_and_ui"]["pending_review"], 60 - moves_approved)
        self.assertEqual(report["totals"]["approved_custom"], actors_approved + moves_approved)
        self.assertEqual(report["totals"]["japanese_default"], 63 - actors_approved)
        self.assertEqual(report["totals"]["pending_review"], 60 - moves_approved)
        self.assertEqual(report["totals"]["total"], 123)

        # Synthetic blank CSV fixture verifies exact 0-custom readiness counts.
        with tempfile.TemporaryDirectory() as tmp_dir:
            blank_dir = Path(tmp_dir) / "blank_kit"
            blank_dir.mkdir(parents=True, exist_ok=True)
            with studio.default_arabic_dub_template_csv_path().open("r", encoding="utf-8-sig", newline="") as fh:
                blank_dub_rows = [dict(r, human_arabic_dub="") for r in csv.DictReader(fh)]
            blank_rev_rows = [
                dict(r, human_approved_arabic_dub="")
                for r in studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())
            ]
            blank_dub = studio.save_arabic_dub_template_csv(blank_dub_rows, blank_dir / "arabic_dub_template.csv", create_backup=False)
            blank_rev = studio.save_arabic_moves_and_ui_review_csv(blank_rev_rows, blank_dir / "arabic_moves_and_ui_review.csv", create_backup=False)
            blank_report = studio.analyze_arabic_dub_readiness(
                dub_template_path=blank_dub,
                review_csv_path=blank_rev,
                require_files=True,
            )
            self.assertTrue(blank_report["ok"], blank_report["formatted_report"])
            self.assertEqual(blank_report["actors"]["japanese_default"], 63)
            self.assertEqual(blank_report["moves_and_ui"]["pending_review"], 60)
            self.assertEqual(blank_report["totals"]["approved_custom"], 0)

        # Customize 2 actor rows and 1 move row -> exact partition updates.
        review_rows = studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())
        review_rows[0]["human_approved_arabic_dub"] = "الضربة اللولبية"
        dub_rows = [
            {
                "type_id": str(i),
                "role_hint": "FW",
                "english": f"Player {i}",
                "japanese": f"選手{i}",
                "current_arabic_default": f"لاعب {i}",
                "human_arabic_dub": "ماجد المعتمد" if i == 1 else ("بسام المعتمد" if i == 4 else ""),
                "notes": "",
            }
            for i in range(1, 11)
        ]
        custom = studio.analyze_arabic_dub_readiness(dub_template_rows=dub_rows, review_rows=review_rows)
        self.assertTrue(custom["ok"], custom["formatted_report"])
        self.assertEqual(custom["totals"]["approved_custom"], 3)
        self.assertEqual(custom["totals"]["japanese_default"], 8)
        self.assertEqual(custom["totals"]["pending_review"], 59)

        # Japanese-default-only packs export cleanly through wizard without blocking.
        bundle = studio.get_starter_template_bundle("arabic_story_episode")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            out_dir = root / "jp_default_pack"
            res = studio.run_classic_mod_wizard(bundle["project"], out_dir, source, launch=False)
            self.assertTrue(res["ok"], res)
            self.assertTrue(res["readiness"]["ok"])
            self.assertEqual(res["readiness"]["totals"]["japanese_default"], report["actors"]["japanese_default"])

    def test_arabic_dub_readiness_flags_corruption_duplicates_and_empty_custom_names(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            bad_dub = root / "bad_dub.csv"
            # Missing UTF-8 BOM + duplicate type_id + non-Arabic override + duplicate actor override.
            bad_dub.write_text(
                "type_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
                "1,FW,Tsubasa,大空翼,تسوباسا,NotArabic,\n"
                "1,FW,Dup,重複,مكرر,ماجد,\n"
                "2,MF,Misaki,岬太郎,ميساكي,ماجد,\n",
                encoding="utf-8",
            )
            bad_review = root / "bad_review.csv"
            bad_review.write_bytes(
                "\ufeffid,category,english,japanese,current_arabic_draft,human_approved_arabic_dub,notes\n"
                "m1,special_move,Drive Shot,ドライブ,تسديدة,AsciiNotArabic,\n"
                "m1,special_move,Twin Shot,ツイン,مزدوجة,,\n".encode("utf-8")
            )
            res = studio.analyze_arabic_dub_readiness(
                dub_template_path=bad_dub,
                review_csv_path=bad_review,
                custom_name_bank=[{"actor_id": 1, "en": "Tsubasa", "ar": "", "ja": "翼"}],
            )
            self.assertFalse(res["ok"])
            self.assertGreaterEqual(res["error_count"], 5)
            codes = {d["code"] for d in res["diagnostics"]}
            self.assertIn("missing_utf8_bom", codes)
            self.assertIn("duplicate_id", codes)
            self.assertIn("malformed_arabic_override", codes)
            self.assertIn("duplicate_override_name", codes)

            # Wizard blocks export cleanly when supplied corrupted review CSVs.
            bundle = studio.get_starter_template_bundle("arabic_story_episode")
            source = root / "source"
            source.mkdir()
            write_assets(source)
            blocked_dir = root / "blocked_pack"
            wizard = studio.run_classic_mod_wizard(
                bundle["project"],
                blocked_dir,
                source,
                dub_template_path=bad_dub,
                review_csv_path=bad_review,
                launch=False,
            )
            self.assertFalse(wizard["ok"])
            self.assertEqual(wizard["stage"], "validate")
            self.assertFalse(blocked_dir.exists())

    def test_render_trilingual_scene_preview_ar_rtl_en_ja_distinctness_and_mirroring(self):
        import classic_scene_renderer as renderer

        doc = studio.build_special_move_preview_scene("drive_shot").to_dict()
        cat = {
            "version": 1,
            "characters": [
                {"id": 1, "names": {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"}, "kit_palette": {}, "portraits": {}, "field_clips": {}, "cinema_layers": {}, "special_moves": {}},
            ],
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            previews = renderer.render_trilingual_scene_preview(
                doc, root, tick=30, width=160, height=120, catalog=cat, allow_pillow=False
            )
            self.assertTrue(previews["ar"]["is_rtl"])
            self.assertFalse(previews["en"]["is_rtl"])
            self.assertFalse(previews["ja"]["is_rtl"])
            # Portrait rect mirrors to the right of dialogue rect in AR RTL vs left in EN/JA LTR.
            self.assertGreater(previews["ar"]["portrait_rect"][0], previews["ar"]["dialogue_rect"][0])
            self.assertLess(previews["en"]["portrait_rect"][0], previews["en"]["dialogue_rect"][0])
            self.assertLess(previews["ja"]["portrait_rect"][0], previews["ja"]["dialogue_rect"][0])
            # All 3 rendered frames are valid PNGs and pairwise byte-distinct.
            for lang in ("ar", "en", "ja"):
                self.assertTrue(previews[lang]["png"].startswith(b"\x89PNG\r\n\x1a\n"))
            self.assertNotEqual(previews["ar"]["png"], previews["en"]["png"])
            self.assertNotEqual(previews["en"]["png"], previews["ja"]["png"])
            self.assertNotEqual(previews["ar"]["png"], previews["ja"]["png"])


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class Block37TemplateGalleryAndBackupTests(unittest.TestCase):
    def test_rolling_backups_on_csv_and_override_saves_and_restore_preserves_utf8_bom(self):
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # 1. Rolling backups + UTF-8-BOM preservation on arabic_moves_and_ui_review.csv.
            rows_v1 = studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())
            rev_csv = root / "arabic_moves_and_ui_review.csv"
            studio.save_arabic_moves_and_ui_review_csv(rows_v1, rev_csv)
            self.assertEqual(studio.list_studio_backups(rev_csv), [])

            rows_v2 = copy.deepcopy(rows_v1)
            rows_v2[0]["human_approved_arabic_dub"] = "النسخة الثانية"
            studio.save_arabic_moves_and_ui_review_csv(rows_v2, rev_csv)
            rows_v3 = copy.deepcopy(rows_v1)
            rows_v3[0]["human_approved_arabic_dub"] = "النسخة الثالثة"
            studio.save_arabic_moves_and_ui_review_csv(rows_v3, rev_csv)

            backups = studio.list_studio_backups(rev_csv)
            self.assertEqual(len(backups), 2)
            # Restore oldest backup (v1 -> empty approval, UTF-8-BOM preserved).
            oldest = backups[-1]["path"]
            res = studio.restore_studio_backup(rev_csv, oldest)
            self.assertTrue(Path(res["safety_backup"]).is_file())
            self.assertTrue(rev_csv.read_bytes().startswith(b"\xef\xbb\xbf"))
            restored_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
            self.assertEqual(restored_rows[0]["human_approved_arabic_dub"], "")

            # 2. Rolling retention max_backups=2 trims older snapshots on arabic_dub_template.csv.
            dub_csv = root / "arabic_dub_template.csv"
            dub_rows = [
                {
                    "type_id": "1",
                    "role_hint": "FW",
                    "english": "Tsubasa Oozora",
                    "japanese": "大空翼",
                    "current_arabic_default": "تسوباسا أوزورا",
                    "human_arabic_dub": "",
                    "notes": "",
                }
            ]
            studio.save_arabic_dub_template_csv(dub_rows, dub_csv, create_backup=False)
            for tag in ("ماجد ١", "ماجد ٢", "ماجد ٣", "ماجد ٤"):
                studio.backup_studio_file(dub_csv, max_backups=2)
                dub_rows[0]["human_arabic_dub"] = tag
                studio.save_arabic_dub_template_csv(dub_rows, dub_csv, create_backup=False)
            self.assertEqual(len(studio.list_studio_backups(dub_csv)), 2)

            # 3. Override export creates backups of story_pack.json & roster_override.json and validator stays green.
            pack_dir = root / "pack_with_backups"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)
            rows_v2[0]["human_approved_arabic_dub"] = "التسديدة اللولبية المعدلة"
            studio.export_approved_arabic_dub_overrides(rows_v2, pack_dir)
            story_backups = studio.list_studio_backups(pack_dir / "story_pack.json")
            self.assertEqual(len(story_backups), 1)
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            # Restore story_pack.json cleanly from backup.
            studio.restore_studio_backup(pack_dir / "story_pack.json")
            restored_story = json.loads((pack_dir / "story_pack.json").read_text(encoding="utf-8"))
            self.assertNotIn("approved_arabic_overrides", restored_story)

    def test_create_mod_kit_from_template_all_three_presets_validate_and_load(self):
        import classic_mod_validator as validator

        self.assertEqual(
            set(studio.CLASSIC_MOD_TEMPLATE_PRESETS),
            {"classic_arabic_dub_kit", "custom_rival_campaign_kit", "custom_cutscene_story_kit"},
        )
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for preset_id in studio.CLASSIC_MOD_TEMPLATE_PRESETS:
                dest = root / preset_id
                created = studio.create_mod_kit_from_template(preset_id, dest)
                self.assertEqual(created["preset_id"], preset_id)
                self.assertTrue(Path(created["dest_dir"]).is_dir())
                self.assertTrue(Path(created["dub_template_csv"]).read_bytes().startswith(b"\xef\xbb\xbf"))
                self.assertTrue(Path(created["review_csv"]).read_bytes().startswith(b"\xef\xbb\xbf"))
                self.assertTrue(created["validator_report"]["valid"], created["validator_report"])
                self.assertTrue(validator.validate_pack(dest)["valid"])
                self.assertTrue(created["readiness"]["ok"])
                if preset_id == "custom_cutscene_story_kit":
                    scene_ids = {s.to_dict()["id"] for s in created["bundle"]["project"].scenes}
                    self.assertIn("special_move_drive_shot", scene_ids)


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class Block39DiffAndShareableExportTests(unittest.TestCase):
    def test_summarize_mod_changes_vs_baseline_files_stats_dubs_and_readiness(self):
        starter = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            mod_dir = root / "edited_mod"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", mod_dir)

            # Edit character stat in roster_override.json and add a backup + approved Arabic dubs.
            roster_path = mod_dir / "roster_override.json"
            roster_doc = json.loads(roster_path.read_text(encoding="utf-8"))
            roster_doc["players"].append({
                "actor_id": 32,
                "display_name": {"en": "Jun Misugi", "ar": "جون ميسوغي", "ja": "三杉淳"},
                "base_guts": 155,
            })
            roster_path.write_text(json.dumps(roster_doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

            dub_rows = [
                {
                    "type_id": "1",
                    "role_hint": "FW",
                    "english": "Tsubasa Oozora",
                    "japanese": "大空翼",
                    "current_arabic_default": "تسوباسا أوزورا",
                    "human_arabic_dub": "ماجد المعتمد",
                    "notes": "Approved",
                }
            ]
            studio.save_arabic_dub_template_csv(dub_rows, mod_dir / "arabic_dub_template.csv")
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(mod_dir / "arabic_moves_and_ui_review.csv")
            rev_rows[0]["human_approved_arabic_dub"] = "الضربة اللولبية المعتمدة"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, mod_dir / "arabic_moves_and_ui_review.csv")
            studio.export_approved_arabic_dub_overrides(rev_rows, mod_dir, dub_template_rows=dub_rows)

            summary = studio.summarize_mod_changes_vs_baseline(mod_dir, starter)
            self.assertTrue(summary["has_changes"])
            self.assertTrue(any(".studio_backups/" in p for p in summary["excluded_files"]))
            self.assertFalse(any(".studio_backups/" in p for p in summary["added_files"] + summary["modified_files"]))
            self.assertIn("roster_override.json", summary["modified_files"])
            self.assertIn("story_pack.json", summary["modified_files"])
            self.assertEqual(summary["newly_approved_actors"], {1: "ماجد المعتمد"})
            self.assertIn("move_drive_shot", summary["newly_approved_moves_and_ui"])
            self.assertEqual(summary["readiness"]["totals"]["approved_custom"], 2)
            actor32 = next(d for d in summary["stat_deltas"] if d["actor_id"] == 32)
            self.assertEqual(actor32["kind"], "modified")
            self.assertEqual(actor32["changes"]["base_guts"], {"baseline": 120, "current": 155})

    def test_export_shareable_mod_package_folder_and_zip_exclude_backups_and_validate(self):
        import zipfile
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            src_dir = root / "source_kit"
            studio.create_mod_kit_from_template("custom_cutscene_story_kit", src_dir)
            # Dirty the source kit with backups and temp junk.
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(src_dir / "arabic_moves_and_ui_review.csv")
            rev_rows[0]["human_approved_arabic_dub"] = "ضربة التصدير النظيف"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, src_dir / "arabic_moves_and_ui_review.csv")
            studio.export_approved_arabic_dub_overrides(rev_rows, src_dir)
            (src_dir / "scratch.tmp").write_text("junk", encoding="utf-8")
            self.assertTrue((src_dir / ".studio_backups").is_dir())

            # 1. Folder shareable export.
            folder_out = root / "clean_share_folder"
            folder_res = studio.export_shareable_mod_package(
                src_dir, folder_out, format="folder", readme_notes="Clean folder package"
            )
            self.assertEqual(folder_res["format"], "folder")
            self.assertTrue(folder_res["validator_report"]["valid"])
            self.assertTrue(validator.validate_pack(folder_out)["valid"])
            self.assertFalse((folder_out / ".studio_backups").exists())
            self.assertFalse((folder_out / "scratch.tmp").exists())
            self.assertTrue((folder_out / "README.md").is_file())
            self.assertTrue((folder_out / "SHA256SUMS.txt").is_file())
            self.assertTrue((folder_out / "arabic_moves_and_ui_review.csv").read_bytes().startswith(b"\xef\xbb\xbf"))
            sums_text = (folder_out / "SHA256SUMS.txt").read_text(encoding="utf-8")
            self.assertIn("manifest.json", sums_text)
            self.assertNotIn(".studio_backups", sums_text)

            # 2. Zip shareable export -> extract and validate.
            zip_out = root / "clean_share_pack.zip"
            zip_res = studio.export_shareable_mod_package(src_dir, zip_out, format="zip")
            self.assertEqual(zip_res["format"], "zip")
            self.assertTrue(zip_out.is_file())
            self.assertTrue(zip_res["validator_report"]["valid"])
            extract_dir = root / "extracted_zip"
            with zipfile.ZipFile(zip_out, "r") as zf:
                names = zf.namelist()
                self.assertFalse(any(".studio_backups" in n or "scratch.tmp" in n for n in names))
                self.assertIn("SHA256SUMS.txt", names)
                self.assertIn("README.md", names)
                zf.extractall(extract_dir)
            self.assertTrue(validator.validate_pack(extract_dir)["valid"])


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class Block41ShareableImportTests(unittest.TestCase):
    def test_import_shareable_mod_package_zip_and_folder_verifies_sha256_and_opens_bundle(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            src_dir = root / "source_kit"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", src_dir)
            blank_temp_human_dubs(src_dir)
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(src_dir / "arabic_moves_and_ui_review.csv")
            rev_rows[0]["human_approved_arabic_dub"] = "ضربة الاستيراد الآمن"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, src_dir / "arabic_moves_and_ui_review.csv")
            studio.export_approved_arabic_dub_overrides(rev_rows, src_dir)

            zip_pkg = root / "shareable.zip"
            studio.export_shareable_mod_package(src_dir, zip_pkg, format="zip")
            folder_pkg = root / "shareable_folder"
            studio.export_shareable_mod_package(src_dir, folder_pkg, format="folder")

            zip_dest = root / "imported_from_zip"
            zip_res = studio.import_shareable_mod_package(zip_pkg, zip_dest)
            self.assertTrue(zip_res["sha256_verified"])
            self.assertGreaterEqual(zip_res["verified_file_count"], 5)
            self.assertTrue(zip_res["validator_report"]["valid"])
            self.assertTrue(zip_res["readiness"]["ok"])
            self.assertEqual(zip_res["readiness"]["totals"]["approved_custom"], 1)

            folder_dest = root / "imported_from_folder"
            folder_res = studio.import_shareable_mod_package(folder_pkg, folder_dest)
            self.assertTrue(folder_res["sha256_verified"])
            self.assertTrue(folder_res["validator_report"]["valid"])
            self.assertEqual(folder_res["bundle"]["project"].manifest.to_dict()["pack_id"], "studio.template.arabic_dub")

    def test_import_shareable_mod_package_rejects_zip_slip_and_sha256_tamper(self):
        import zipfile

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # 1. Zip Slip relative traversal (`../../evil.txt`).
            slip_zip = root / "zip_slip.zip"
            with zipfile.ZipFile(slip_zip, "w") as zf:
                zf.writestr("../../evil.txt", "pwned")
            slip_dest = root / "slip_out"
            with self.assertRaises(studio.ValidationError):
                studio.import_shareable_mod_package(slip_zip, slip_dest)
            self.assertFalse(slip_dest.exists())
            self.assertFalse((root / "evil.txt").exists())

            # 2. Drive/absolute traversal inside zip (`C:/abs.txt`).
            abs_zip = root / "abs_slip.zip"
            with zipfile.ZipFile(abs_zip, "w") as zf:
                zf.writestr("C:/abs.txt", "pwned")
            abs_dest = root / "abs_out"
            with self.assertRaises(studio.ValidationError):
                studio.import_shareable_mod_package(abs_zip, abs_dest)
            self.assertFalse(abs_dest.exists())

            # 3. Tampered file fails SHA256SUMS.txt verification cleanly before creating destination.
            src_dir = root / "valid_src"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", src_dir)
            share_folder = root / "tampered_share"
            studio.export_shareable_mod_package(src_dir, share_folder, format="folder")
            (share_folder / "README.md").write_text("tampered content!", encoding="utf-8")
            tamper_dest = root / "tamper_out"
            with self.assertRaises(studio.ValidationError) as ctx:
                studio.import_shareable_mod_package(share_folder, tamper_dest)
            self.assertIn("SHA256SUMS.txt mismatch", str(ctx.exception))
            self.assertFalse(tamper_dest.exists())


@unittest.skipIf(studio is None, "classic_creator_studio failed to import")
class Block43BatchSyncAndAssetHealthTests(unittest.TestCase):
    def test_preview_and_apply_arabic_dub_batch_sync_creates_backups_and_preserves_defaults(self):
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "sync_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)

            # Customize 1 actor dub + 1 special move dub; leave all other rows empty.
            dub_rows = [
                {
                    "type_id": "1",
                    "role_hint": "FW",
                    "english": "Tsubasa Oozora",
                    "japanese": "大空翼",
                    "current_arabic_default": "تسوباسا أوزورا",
                    "human_arabic_dub": "الكابتن ماجد المعتمد",
                    "notes": "Batch sync actor",
                },
                {
                    "type_id": "4",
                    "role_hint": "FW",
                    "english": "Kojiro Hyuga",
                    "japanese": "日向小次郎",
                    "current_arabic_default": "كوجيرو هيوغا",
                    "human_arabic_dub": "",
                    "notes": "Keep default",
                },
            ]
            studio.save_arabic_dub_template_csv(dub_rows, pack_dir / "arabic_dub_template.csv")
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(pack_dir / "arabic_moves_and_ui_review.csv")
            rev_rows[0]["human_approved_arabic_dub"] = "ضربة المزامنة الموحدة"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, pack_dir / "arabic_moves_and_ui_review.csv")

            # 1. Dry-run preview does not write overrides or backups yet.
            story_before = (pack_dir / "story_pack.json").read_text(encoding="utf-8")
            preview = studio.preview_and_apply_arabic_dub_batch_sync(pack_dir, apply=False)
            self.assertTrue(preview["ok"], preview["formatted_report"])
            self.assertFalse(preview["applied"])
            self.assertEqual(preview["preview_count"], 2)
            self.assertEqual(len(preview["actor_overrides"]), 1)
            self.assertEqual(len(preview["move_and_ui_overrides"]), 1)
            self.assertEqual((pack_dir / "story_pack.json").read_text(encoding="utf-8"), story_before)
            self.assertEqual(studio.list_studio_backups(pack_dir / "story_pack.json"), [])

            # 2. Apply sync -> creates .studio_backups/, writes overrides cleanly, leaves empty actor 4 untouched.
            applied = studio.preview_and_apply_arabic_dub_batch_sync(pack_dir, apply=True)
            self.assertTrue(applied["ok"], applied["formatted_report"])
            self.assertTrue(applied["applied"])
            self.assertTrue(applied["validator_report"]["valid"])
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])
            self.assertGreaterEqual(len(studio.list_studio_backups(pack_dir / "story_pack.json")), 1)
            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            players_by_id = {int(p["actor_id"]): p for p in roster_doc["players"]}
            self.assertEqual(players_by_id[1]["display_name"]["ar"], "الكابتن ماجد المعتمد")
            self.assertNotIn(4, players_by_id)
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "ضربة المزامنة الموحدة")

    def test_block45_audio_pack_manifest_wav_assignment_validation_and_backup(self):
        import classic_mod_validator as validator

        starter_audio = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit" / "audio_pack"
        loaded_starter = studio.load_audio_manifest(starter_audio)
        self.assertEqual(loaded_starter["format_version"], 1)
        self.assertIn("text_typewriter_blip", loaded_starter["track_overrides"])
        self.assertIn("referee_whistle_short", loaded_starter["track_overrides"])
        starter_val = studio.validate_audio_pack_files(starter_audio.parent)
        self.assertTrue(starter_val["valid"], starter_val["errors"])
        self.assertEqual(starter_val["track_count"], 2)
        self.assertGreater(starter_val["tracks"]["text_typewriter_blip"]["duration_seconds"], 0.0)
        self.assertGreaterEqual(starter_val["tracks"]["text_typewriter_blip"]["sample_rate"], 8000)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "audio_mod_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)
            audio_dir = pack_dir / "audio_pack"

            blip_wav, _ = studio.synthesize_classic_cue_wav("text_typewriter_blip")
            whistle_wav, _ = studio.synthesize_classic_cue_wav("referee_whistle_short")
            src_blip = root / "custom_blip.wav"
            src_whistle = root / "custom_whistle.wav"
            src_blip.write_bytes(blip_wav)
            src_whistle.write_bytes(whistle_wav)

            fresh_audio_dir = root / "fresh_audio_pack"
            fresh_first = studio.assign_audio_event_wav(
                fresh_audio_dir,
                "text_typewriter_blip",
                src_blip,
                pack_name="Fresh Studio Audio",
            )
            self.assertTrue(fresh_first["ok"])
            self.assertIsNone(fresh_first["backup_path"])
            fresh_second = studio.assign_audio_event_wav(
                fresh_audio_dir,
                "referee_whistle_short",
                src_whistle,
            )
            self.assertTrue(fresh_second["ok"])
            self.assertIsNotNone(fresh_second["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(fresh_audio_dir / "audio_manifest.json")), 1)

            # Overwriting the starter template's existing audio_manifest.json also creates a backup
            first = studio.assign_audio_event_wav(
                pack_dir,
                "text_typewriter_blip",
                src_blip,
                pack_name="Studio Test Audio",
            )
            self.assertTrue(first["ok"])
            self.assertIsNotNone(first["backup_path"])
            self.assertTrue((audio_dir / "text_typewriter_blip.wav").is_file())

            # Second write adds another backup + nested sfx/whistle_hi.wav
            second = studio.assign_audio_event_wav(
                audio_dir,
                "referee_whistle_short",
                src_whistle,
                target_rel_path="sfx/whistle_hi.wav",
            )
            self.assertTrue(second["ok"])
            self.assertIsNotNone(second["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(audio_dir / "audio_manifest.json")), 2)
            self.assertTrue((audio_dir / "sfx" / "whistle_hi.wav").is_file())

            val_ok = studio.validate_audio_pack_files(audio_dir)
            self.assertTrue(val_ok["valid"], val_ok["errors"])
            self.assertEqual(val_ok["track_count"], 2)
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            # Corrupt / non-RIFF WAV rejection
            bad_wav = root / "corrupt.wav"
            bad_wav.write_bytes(b"NOT_RIFF_DATA" * 8)
            with self.assertRaises(studio.ValidationError):
                studio.inspect_wav_metadata(bad_wav)
            with self.assertRaises(studio.ValidationError):
                studio.assign_audio_event_wav(audio_dir, "ball_kick_shot", bad_wav)

            # Path traversal rejection in manifest
            with self.assertRaises(studio.ValidationError):
                studio.save_audio_manifest(
                    audio_dir,
                    {
                        "format_version": 1,
                        "pack_name": "Bad Traversal",
                        "track_overrides": {"text_typewriter_blip": {"path": "../escape.wav"}},
                    },
                )

            # Missing WAV referenced by on-disk manifest reports valid=False cleanly
            missing_dir = root / "missing_audio_pack"
            studio.save_audio_manifest(
                missing_dir,
                {
                    "format_version": 1,
                    "pack_name": "Missing WAV Test",
                    "track_overrides": {"text_typewriter_blip": {"path": "missing_blip.wav"}},
                },
            )
            val_missing = studio.validate_audio_pack_files(missing_dir)
            self.assertFalse(val_missing["valid"])
            self.assertEqual(len(val_missing["errors"]), 1)

            # 3. Corrupted CSV blocks sync cleanly before writing.
            (pack_dir / "arabic_moves_and_ui_review.csv").write_text("bad_col\n1\n", encoding="utf-8")
            blocked = studio.preview_and_apply_arabic_dub_batch_sync(pack_dir, apply=True)
            self.assertFalse(blocked["ok"])
            self.assertFalse(blocked["applied"])

    def test_analyze_mod_asset_health_catches_corrupt_png_and_invalid_sprite_json(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            (root / "assets" / "portraits").mkdir(parents=True, exist_ok=True)
            (root / "assets" / "scenes").mkdir(parents=True, exist_ok=True)

            # 1. Valid portrait PNG + valid sprite_pack.json pass cleanly.
            import classic_scene_renderer as renderer
            good_png = renderer.ImageRGBA(16, 16, bytes((10, 80, 180, 255)) * (16 * 16)).to_png()
            (root / "assets" / "portraits" / "hero.png").write_bytes(good_png)
            (root / "assets" / "portraits" / "sheet.png").write_bytes(good_png)
            (root / "sprite_pack.json").write_text(
                json.dumps({"format_version": 1, "sheets": [{"id": "main", "image": "assets/portraits/sheet.png"}]}),
                encoding="utf-8",
            )
            project = make_project(True)
            chars = project.characters.to_dict()
            chars["characters"][0]["portraits"]["neutral"] = "assets/portraits/hero.png"
            project.characters = studio.CharacterCatalog.from_dict(chars)
            manifest = project.manifest.to_dict()
            manifest["layers"]["sprites"] = "sprite_pack.json"
            project.manifest = studio.ModManifest.from_dict(manifest)

            healthy = studio.analyze_mod_asset_health(project, root)
            self.assertTrue(healthy["ok"], healthy)
            self.assertGreaterEqual(healthy["checked_images"], 2)
            self.assertEqual(healthy["checked_json"], 1)

            # 2. Corrupt PNG header in portrait triggers ASSET_CORRUPT_PNG in analyze_mod_asset_health & run_studio_self_audit.
            (root / "assets" / "portraits" / "hero.png").write_bytes(b"\x89PNG\r\n\x1a\nCORRUPT")
            corrupt = studio.analyze_mod_asset_health(project, root)
            self.assertFalse(corrupt["ok"])
            self.assertIn("ASSET_CORRUPT_PNG", {f["code"] for f in corrupt["findings"]})
            audit = studio.run_studio_self_audit(project, root)
            self.assertFalse(audit["ok"])
            self.assertIn("ASSET_CORRUPT_PNG", {f["code"] for f in audit["findings"]})

            # 3. Invalid sprite_pack.json triggers ASSET_SPRITE_JSON_INVALID.
            (root / "assets" / "portraits" / "hero.png").write_bytes(good_png)
            (root / "sprite_pack.json").write_text("{not valid json", encoding="utf-8")
            bad_json = studio.analyze_mod_asset_health(project, root)
            self.assertFalse(bad_json["ok"])
            self.assertIn("ASSET_SPRITE_JSON_INVALID", {f["code"] for f in bad_json["findings"]})

    def test_block47_story_branch_graph_analyzer_and_self_audit(self):
        starter_story = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit" / "story_pack.json"
        starter_rep = studio.analyze_story_branch_graph(starter_story)
        self.assertTrue(starter_rep["ok"], starter_rep["findings"])
        self.assertEqual(starter_rep["entry_scene_id"], "starter_kickoff")
        self.assertEqual(starter_rep["reachable_scenes"], ["starter_kickoff", "starter_halftime"])
        self.assertEqual(starter_rep["orphan_scenes"], [])
        self.assertEqual(starter_rep["broken_targets"], [])
        self.assertEqual(starter_rep["cycle_traps"], [])
        self.assertIn("starter_kickoff", starter_rep["ascii_flowchart"])

        # 1. Valid multi-choice branching + orphan warning
        orphan_doc = {
            "format_version": 1,
            "entry_scene_id": "intro",
            "scenes": [
                {
                    "scene_id": "intro",
                    "lines": [{
                        "speaker": text("Majid", "ماجد", "翼"),
                        "body": text("Choose route", "اختر المسار", "ルート選択"),
                        "choices": [
                            {"choice_id": "go_win", "label": text("Win", "فوز", "勝利"), "next_scene_id": "win_end"},
                            {"choice_id": "go_end", "label": text("End", "نهاية", "終了"), "next_scene_id": ""},
                        ],
                    }],
                },
                {
                    "scene_id": "win_end",
                    "lines": [{"speaker": text("Coach", "المدرب", "監督"), "body": text("Victory", "انتصار", "勝利")}],
                },
                {
                    "scene_id": "secret_orphan",
                    "lines": [{"speaker": text("Rival", "المنافس", "ライバル"), "body": text("Hidden", "مخفي", "隠し")}],
                },
            ],
        }
        orphan_rep = studio.analyze_story_branch_graph(orphan_doc)
        self.assertTrue(orphan_rep["ok"])
        self.assertEqual(orphan_rep["orphan_scenes"], ["secret_orphan"])
        self.assertIn("STORY_ORPHAN_SCENE", {f["code"] for f in orphan_rep["findings"]})
        self.assertFalse(studio.analyze_story_branch_graph(orphan_doc, strict_orphans=True)["ok"])

        # 2. Broken branch target + missing trilingual text
        broken_doc = {
            "entry_node_id": "root",
            "nodes": [
                {
                    "id": "root",
                    "prompt": {"en": "Kickoff", "ar": "", "ja": "キックオフ"},
                    "choices": [{"choice_id": "bad", "label": text("Bad", "خطأ", "エラー"), "next_node": "missing_node"}],
                }
            ],
        }
        broken_rep = studio.analyze_story_branch_graph(broken_doc)
        self.assertFalse(broken_rep["ok"])
        self.assertEqual(broken_rep["broken_targets"][0]["target_id"], "missing_node")
        codes = {f["code"] for f in broken_rep["findings"]}
        self.assertIn("STORY_BROKEN_TARGET", codes)
        self.assertIn("STORY_MISSING_TRILINGUAL_TEXT", codes)

        # 3. Infinite cycle-only trap (loop_a <-> loop_b with zero ending path)
        trap_doc = {
            "entry_scene_id": "loop_a",
            "scenes": [
                {
                    "scene_id": "loop_a",
                    "lines": [{
                        "speaker": text(), "body": text(),
                        "choices": [{"choice_id": "to_b", "label": text(), "next_scene_id": "loop_b"}],
                    }],
                },
                {
                    "scene_id": "loop_b",
                    "lines": [{
                        "speaker": text(), "body": text(),
                        "choices": [{"choice_id": "back_a", "label": text(), "next_scene_id": "loop_a"}],
                    }],
                },
            ],
        }
        trap_rep = studio.analyze_story_branch_graph(trap_doc)
        self.assertFalse(trap_rep["ok"])
        self.assertEqual(set(trap_rep["cycle_traps"]), {"loop_a", "loop_b"})
        self.assertIn("STORY_CYCLE_TRAP", {f["code"] for f in trap_rep["findings"]})

        # 4. Integrated cleanly into run_studio_self_audit (catches cycle traps & orphan scenes on StudioProject)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            loop_a = scene_data()
            loop_a["id"] = "loop_a"
            loop_a["markers"] = [{"id": "loop_b", "tick": 0}]
            loop_a["dialogue_cues"][0]["choices"] = [{"id": "to_b", "label": text(), "target_id": "loop_b"}]
            loop_b = scene_data()
            loop_b["id"] = "loop_b"
            loop_b["markers"] = [{"id": "loop_a", "tick": 0}]
            loop_b["dialogue_cues"][0]["choices"] = [{"id": "to_a", "label": text(), "target_id": "loop_a"}]
            orphan_s = scene_data()
            orphan_s["id"] = "orphan_s"
            orphan_s["dialogue_cues"][0]["choices"] = []
            project = make_project(True)
            project.scenes = [
                studio.SceneDocument.from_dict(loop_a),
                studio.SceneDocument.from_dict(loop_b),
                studio.SceneDocument.from_dict(orphan_s),
            ]
            audit = studio.run_studio_self_audit(project, root)
            self.assertFalse(audit["ok"])
            codes = {f["code"] for f in audit["findings"]}
            self.assertIn("STORY_CYCLE_TRAP", codes)
            self.assertIn("STORY_ORPHAN_SCENE", codes)

    def test_block49_formation_templates_swap_persistence_and_self_audit(self):
        import classic_mod_validator as validator

        for code, expected_fw in (("4-4-2", 2), ("4-3-3", 3), ("3-5-2", 2), ("3-4-3", 3)):
            tmpl = studio.resolve_formation_template(code)
            self.assertEqual(len(tmpl["slots"]), 11)
            self.assertEqual(tmpl["slots"][0]["role"], "GK")
            self.assertEqual(sum(1 for s in tmpl["slots"] if s["role"] == "FW"), expected_fw)

        lineup = studio.default_team_lineup()
        swapped_ss = studio.swap_lineup_slots(lineup, 9, 10)
        self.assertEqual(swapped_ss["starting_actor_ids"][9], 11)
        self.assertEqual(swapped_ss["starting_actor_ids"][10], 10)
        self.assertEqual(len(set(swapped_ss["starting_actor_ids"])), 11)

        swapped_gk = studio.swap_lineup_slots(swapped_ss, "gk", "bench:0")
        self.assertEqual(swapped_gk["starting_actor_ids"][0], 12)
        self.assertEqual(swapped_gk["bench_actor_ids"][0], 1)

        with self.assertRaises(studio.ValidationError):
            studio.swap_lineup_slots(lineup, 0, 99)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "formation_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)

            res1 = studio.save_lineup_to_roster_override(pack_dir, swapped_gk)
            self.assertTrue(res1["ok"])
            self.assertIsNotNone(res1["backup_path"])  # template already had roster_override.json
            self.assertGreaterEqual(len(studio.list_studio_backups(pack_dir / "roster_override.json")), 1)
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["teams"][0]["starting_actor_ids"][0], 12)
            players_by_id = {int(p["actor_id"]): p for p in roster_doc["players"]}
            self.assertTrue(players_by_id[12]["player_type_flags"] & studio.CLASSIC_PLAYER_FLAG_GK)

            # Self-audit passes valid swapped lineup, rejects duplicate/incomplete starters
            write_assets(root)
            project = make_project(True)
            mdata = project.manifest.to_dict()
            mdata["description"] = text("Formation mod test", "تعديل التشكيلة", "フォーメーションテスト")
            project.manifest = studio.ModManifest.from_dict(mdata)
            ok_audit = studio.run_studio_self_audit(project, root, team_lineup=swapped_gk)
            self.assertTrue(ok_audit["ok"], ok_audit["formatted_report"])

            bad_lineup = copy.deepcopy(swapped_gk)
            bad_lineup["starting_actor_ids"][1] = bad_lineup["starting_actor_ids"][0]
            bad_audit = studio.run_studio_self_audit(project, root, team_lineup=bad_lineup)
            self.assertFalse(bad_audit["ok"])
            self.assertIn("LINEUP_INVALID", {f["code"] for f in bad_audit["findings"]})

            # Self-audit also checks on-disk roster_override.json teams[] if present in asset_root
            bad_disk = copy.deepcopy(roster_doc)
            bad_disk["teams"][0]["starting_actor_ids"] = [1, 2, 3]
            (root / "roster_override.json").write_text(json.dumps(bad_disk), encoding="utf-8")
            disk_audit = studio.run_studio_self_audit(project, root)
            self.assertFalse(disk_audit["ok"])
            self.assertIn("LINEUP_INVALID", {f["code"] for f in disk_audit["findings"]})

    def test_block51_trilingual_completeness_analyzer_and_gaps(self):
        starter_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        starter_rep = studio.analyze_trilingual_completeness(mod_dir=starter_dir)
        by_id = {c["id"]: c for c in starter_rep["categories"]}
        self.assertEqual(set(by_id), {"story_scenes", "moves_ui_csv", "actor_dub_csv", "triggers_events"})
        self.assertEqual(by_id["story_scenes"]["percents"], {"en": 100.0, "ar": 100.0, "ja": 100.0})
        self.assertEqual(by_id["moves_ui_csv"]["percents"]["en"], 100.0)
        self.assertEqual(by_id["moves_ui_csv"]["percents"]["ja"], 100.0)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "heatmap_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)

            # Project with intentional EN/AR/JA gaps across Scene, Character, Manifest, and CSVs
            gap_scene = scene_data()
            gap_scene["id"] = "scene_gap"
            gap_scene["dialogue_cues"][0]["speaker"] = {"en": "Majid", "ar": "", "ja": "翼"}
            gap_char = character_data(256)
            gap_char["names"] = {"en": "Hero", "ar": "بطل", "ja": ""}
            project = make_project(True)
            project.scenes = [studio.SceneDocument.from_dict(gap_scene)]
            project.characters = studio.CharacterCatalog.from_dict({"version": 1, "characters": [gap_char]})
            mdata = project.manifest.to_dict()
            mdata["description"] = {"en": "Desc", "ar": "", "ja": "説明"}
            project.manifest = studio.ModManifest.from_dict(mdata)

            dub_rows = [
                {
                    "type_id": "1", "role_hint": "FW", "english": "Tsubasa Oozora", "japanese": "大空翼",
                    "current_arabic_default": "تسوباسا أوزورا", "human_arabic_dub": "ماجد", "notes": "",
                },
                {
                    "type_id": "4", "role_hint": "FW", "english": "Kojiro Hyuga", "japanese": "日向小次郎",
                    "current_arabic_default": "كوجيرو هيوغا", "human_arabic_dub": "", "notes": "",
                },
            ]
            rev_rows = [
                {
                    "id": "move_drive_shot", "category": "special_move",
                    "english": "Drive Shot", "japanese": "ドライブシュート",
                    "current_arabic_draft": "تسديدة القيادة", "human_approved_arabic_dub": "الضربة اللولبية", "notes": "",
                },
                {
                    "id": "move_tiger_shot", "category": "special_move",
                    "english": "Tiger Shot", "japanese": "タイガーショット",
                    "current_arabic_draft": "تسديدة النمر", "human_approved_arabic_dub": "", "notes": "",
                },
            ]
            bad_triggers = {
                "schema_version": 1,
                "rules": [{
                    "rule_id": "broken_trigger",
                    "when": {"kind": "match_event", "event": "kickoff"},
                    "then": [{"kind": "play_cutscene", "scene_id": "missing_cutscene"}],
                }],
            }

            report = studio.analyze_trilingual_completeness(
                project,
                mod_dir=pack_dir,
                dub_template_rows=dub_rows,
                review_rows=rev_rows,
                triggers_doc=bad_triggers,
            )
            cats = {c["id"]: c for c in report["categories"]}
            self.assertEqual(cats["moves_ui_csv"]["total"], 2)
            self.assertEqual(cats["moves_ui_csv"]["percents"], {"en": 100.0, "ar": 50.0, "ja": 100.0})
            self.assertEqual(cats["actor_dub_csv"]["counts"]["ar"], 2)  # 1 approved CSV + 1 char profile AR
            self.assertLess(cats["story_scenes"]["percents"]["ar"], 100.0)
            self.assertLess(cats["triggers_events"]["percents"]["ar"], 100.0)

            gap_keys = {(g["tab_target"], g["item_id"], g["lang"]) for g in report["gaps"]}
            self.assertIn(("Scene Builder", "scene_gap", "ar"), gap_keys)
            self.assertIn(("Character Asset Manager", "256", "ja"), gap_keys)
            self.assertIn(("Character Asset Manager", "4", "ar"), gap_keys)
            self.assertIn(("Arabic Dub Review", "move_tiger_shot", "ar"), gap_keys)
            self.assertIn(("Mod Pack Exporter", "manifest.description", "ar"), gap_keys)
            self.assertIn(("Team Lineup & Tactics", "broken_trigger", "ar"), gap_keys)

    def test_block53_special_move_balance_tuner_and_markdown_audit_report(self):
        import classic_mod_validator as validator

        balanced = studio.evaluate_special_move_balance("move_drive_shot", 190, 200)
        self.assertTrue(balanced["within_classic_envelope"])
        self.assertEqual(balanced["warning_badge"], "BALANCED")
        self.assertEqual(balanced["power_delta_pct"], 5.6)

        extreme = studio.evaluate_special_move_balance("move_drive_shot", 310, 80)
        self.assertFalse(extreme["within_classic_envelope"])
        self.assertEqual(extreme["warning_badge"], "OUTSIDE_CLASSIC_ENVELOPE")
        self.assertGreaterEqual(len(extreme["warnings"]), 2)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "balance_audit_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)

            saved = studio.save_special_move_balance_to_roster_override(
                pack_dir,
                [
                    {"key": "move_drive_shot", "base_power": 198, "stamina_cost": 210},
                    {"key": "move_tiger_shot", "base_power": 295, "stamina_cost": 120},
                ],
            )
            self.assertTrue(saved["ok"])
            self.assertIsNotNone(saved["backup_path"])
            self.assertEqual(saved["outside_envelope_count"], 1)
            self.assertGreaterEqual(len(studio.list_studio_backups(pack_dir / "roster_override.json")), 1)
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            moves_by_id = {int(m["move_id"]): m for m in roster_doc["special_moves"]}
            self.assertEqual(moves_by_id[101]["base_power"], 198)
            self.assertEqual(moves_by_id[104]["stamina_cost"], 120)

            out_md = root / "MOD_AUDIT_REPORT.md"
            rep1 = studio.export_studio_audit_report(pack_dir, out_md)
            self.assertTrue(rep1["ok"])
            self.assertTrue(rep1["overall_valid"])
            self.assertIsNone(rep1["backup_path"])
            md_text = out_md.read_text(encoding="utf-8")
            self.assertIn("# Classic Mod Audit Report", md_text)
            self.assertIn("## 1. Mod Pack Validator", md_text)
            self.assertIn("## 2. Arabic Dub Readiness", md_text)
            self.assertIn("## 3. Trilingual Completeness Heatmap", md_text)
            self.assertIn("## 4. Mod Asset & Portrait Health", md_text)
            self.assertIn("## 5. Story Branch & Flowchart Graph", md_text)
            self.assertIn(rep1["sha256"], md_text)

            rep2 = studio.export_studio_audit_report(pack_dir, out_md)
            self.assertIsNotNone(rep2["backup_path"])

    def test_block55_preflight_checklist_8_checks_and_starter_workspace_cloner(self):
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)

            # 1. Clone starter workspace (both preset & examples/classic_mod_kit) cleanly without touching repo examples
            ws1 = root / "ws_arabic_dub"
            cloned1 = studio.clone_starter_kit_workspace(ws1, project_name="Ramadan Cup Mod")
            self.assertTrue(cloned1["ok"])
            self.assertEqual(cloned1["pack_id"], "studio.workspace.ramadan_cup_mod")
            self.assertTrue(validator.validate_pack(ws1)["valid"])
            pre1 = cloned1["preflight"]
            self.assertEqual(len(pre1["checks"]), 8)
            self.assertTrue(pre1["ready"], pre1["checks"])
            self.assertEqual(pre1["fail_count"], 0)
            self.assertEqual(
                [c["id"] for c in pre1["checks"]],
                [
                    "manifest_schema",
                    "arabic_csv_integrity",
                    "dub_readiness",
                    "trilingual_completeness",
                    "asset_health",
                    "audio_pack",
                    "lineup_gk",
                    "story_graph",
                ],
            )

            ws2 = root / "ws_examples_clone"
            cloned2 = studio.clone_starter_kit_workspace(ws2, project_name="Starter Clone", preset_id="classic_mod_kit")
            self.assertTrue(cloned2["ok"])
            self.assertTrue(validator.validate_pack(ws2)["valid"])
            self.assertEqual(cloned2["preflight"]["fail_count"], 0)

            # 2. Clone custom_cutscene_story_kit (has PNG portraits + WAV audio) and inject corruptions -> preflight FAILs!
            ws3 = root / "ws_cutscene"
            studio.clone_starter_kit_workspace(ws3, project_name="Cutscene Mod", preset_id="custom_cutscene_story_kit")
            png_target = next((ws3 / "assets").rglob("*.png"))
            png_target.write_bytes(b"CORRUPT_PNG")
            wav_target = next((ws3 / "audio_pack").glob("*.wav"))
            wav_target.write_bytes(b"BAD_WAV")
            bad_lu = studio.default_team_lineup()
            bad_lu["starting_actor_ids"][1] = bad_lu["starting_actor_ids"][0]
            pre_fail = studio.evaluate_mod_preflight_checklist(mod_dir=ws3, team_lineup=bad_lu)
            self.assertFalse(pre_fail["ready"])
            self.assertEqual(pre_fail["overall_status"], "FAIL")
            statuses = {c["id"]: c["status"] for c in pre_fail["checks"]}
            self.assertEqual(statuses["asset_health"], "FAIL")
            self.assertEqual(statuses["audio_pack"], "FAIL")
            self.assertEqual(statuses["lineup_gk"], "FAIL")

    def test_block57_snapshot_diff_selective_restore_and_preview_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws_cur = root / "ws_cur"
            ws_ref = root / "ws_ref"
            studio.clone_starter_kit_workspace(ws_cur, project_name="Snapshot Mod", preset_id="classic_mod_kit")
            studio.clone_starter_kit_workspace(ws_ref, project_name="Snapshot Mod", preset_id="classic_mod_kit")

            # Mutate manifest.json, add extra_note.json, and compare against ws_ref
            manifest_path = ws_cur / "manifest.json"
            orig_manifest_bytes = manifest_path.read_bytes()
            studio.backup_studio_file(manifest_path)
            manifest_data = json.loads(manifest_path.read_text(encoding="utf-8"))
            manifest_data["author"] = "Edited Snapshot Author"
            manifest_path.write_text(json.dumps(manifest_data, indent=2) + "\n", encoding="utf-8")
            (ws_cur / "extra_note.json").write_text('{"note": "added"}\n', encoding="utf-8")

            diff_ref = studio.compare_mod_directories(ws_cur, ws_ref)
            self.assertTrue(diff_ref["ok"])
            self.assertEqual(diff_ref["mode"], "directory")
            self.assertTrue(diff_ref["has_changes"])
            self.assertIn("extra_note.json", diff_ref["added_files"])
            self.assertIn("manifest.json", diff_ref["modified_files"])
            self.assertEqual(diff_ref["key_diffs"]["manifest.json"]["kind"], "json")
            self.assertIn("author", diff_ref["key_diffs"]["manifest.json"]["changed_keys"])

            # Compare against rolling .studio_backups/ when reference_dir is omitted
            diff_bak = studio.compare_mod_directories(ws_cur)
            self.assertTrue(diff_bak["ok"])
            self.assertEqual(diff_bak["mode"], "backup_snapshot")
            self.assertIn("manifest.json", diff_bak["modified_files"])

            # Reject path traversal on restore
            with self.assertRaises(studio.ValidationError):
                studio.restore_mod_file_from_snapshot(ws_cur, "../escape.json", ws_ref)

            # Selective restore from .studio_backups/ creates a safety backup and restores exact bytes
            restored = studio.restore_mod_file_from_snapshot(ws_cur, "manifest.json")
            self.assertTrue(restored["ok"])
            self.assertIsNotNone(restored["safety_backup"])
            self.assertEqual(manifest_path.read_bytes(), orig_manifest_bytes)
            diff_after = studio.compare_mod_directories(ws_cur, ws_ref)
            self.assertNotIn("manifest.json", diff_after["modified_files"])
            self.assertIn("extra_note.json", diff_after["added_files"])

            # Classic live preview CLI flags across SDL (--lang) vs Win32 (--language) + fallback
            fake_repo = root / "fake_repo"
            fake_repo.mkdir()
            headless_fb = studio.launch_studio_classic_preview(
                ws_cur,
                host="sdl",
                language="ar",
                preview_scene="duel_clash",
                dry_run=False,
                repo_root=fake_repo,
            )
            self.assertTrue(headless_fb["ok"])
            self.assertTrue(headless_fb["fallback"])
            self.assertFalse(headless_fb["launched"])
            self.assertIn("--lang", headless_fb["command"])
            self.assertIn("ar", headless_fb["command"])
            self.assertIn("--preview-stats-compare", headless_fb["command"])

            build_dir = fake_repo / "build" / "task013-msvc-final"
            build_dir.mkdir(parents=True)
            (build_dir / "captain-classic-sdl.exe").write_bytes(b"MZ_FAKE_SDL")
            (build_dir / "captain-match-window.exe").write_bytes(b"MZ_FAKE_WIN32")
            roms_dir = fake_repo.parent / "Captain-Majid-analysis"
            roms_dir.mkdir(exist_ok=True)
            for req_name in (
                "field-ai-pipe-20261204.cmjpack",
                "pass-distance-20261109.cmjpdist",
                "shot-velocity-20261111.cmjball",
            ):
                (roms_dir / req_name).write_bytes(b"CMJ_STUB")

            seen_cmds = []
            sdl_res = studio.launch_studio_classic_preview(
                ws_cur,
                host="sdl",
                language="ar",
                preview_scene="campaign_intro",
                runner=lambda cmd: seen_cmds.append(list(cmd)),
                repo_root=fake_repo,
            )
            self.assertTrue(sdl_res["launched"])
            self.assertFalse(sdl_res["fallback"])
            self.assertIn("--lang", sdl_res["command"])
            self.assertIn("--story-preview", sdl_res["command"])

            win32_res = studio.launch_studio_classic_preview(
                ws_cur,
                host="win32",
                language="ja",
                preview_scene="xp_card",
                runner=lambda cmd: seen_cmds.append(list(cmd)),
                repo_root=fake_repo,
            )
            self.assertTrue(win32_res["launched"])
            self.assertIn("--language", win32_res["command"])
            self.assertIn("ja", win32_res["command"])
            self.assertTrue(
                "--preview-xp-card" in win32_res["command"]
                or "--preview-goal-flash" in win32_res["command"]
            )
            self.assertEqual(len(seen_cmds), 2)

    def test_block59_workspace_search_and_rules_preset_inspector(self):
        project = make_project(True)
        md = project.manifest.to_dict()
        md["description"] = {"en": "Rules test mod", "ar": "حزمة اختبار القواعد", "ja": "ルール確認モッド"}
        project.manifest = studio.ModManifest.from_dict(md)
        # Ensure character 10 and trilingual scene exist in project
        chars = project.characters.to_dict()["characters"]
        if not any(int(c["id"]) == 10 for c in chars):
            chars.append({
                "id": 10,
                "names": {"en": "Majid", "ar": "ماجد", "ja": "翼"},
                "kit_palette": {},
                "field_clips": {},
                "portraits": {},
                "cinema_layers": {},
                "special_moves": {},
            })
            project.characters = studio.CharacterCatalog.from_dict({"version": 1, "characters": chars})

        # Search across AR, EN, JA, numeric ID, and Audio cues
        res_ar = studio.search_mod_workspace_entries("ماجد", project)
        self.assertGreaterEqual(res_ar["count"], 1)
        self.assertTrue(any(r["category"] in ("player", "arabic_dub_csv") for r in res_ar["results"]))

        res_en = studio.search_mod_workspace_entries("Drive", project)
        self.assertTrue(any(r["category"] in ("special_move", "arabic_review_csv") for r in res_en["results"]))

        res_ja = studio.search_mod_workspace_entries("翼", project)
        self.assertTrue(any(r["category"] in ("player", "arabic_dub_csv") for r in res_ja["results"]))

        res_id = studio.search_mod_workspace_entries("10", project)
        self.assertEqual(res_id["results"][0]["numeric_id"], 10)

        res_audio = studio.search_mod_workspace_entries("whistle", project)
        self.assertTrue(any(r["category"] == "audio" and r["id"] == "referee_whistle_short" for r in res_audio["results"]))

        # Invalid/negative rules fail strict inspection and clamp cleanly when normalized
        bad_rules = {
            "preset": "custom",
            "halftime_recovery_percent": -25,
            "carrier_speed_scale_permille": 99999,
            "defender_speed_scale_permille": 10,
            "pass_speed_scale_permille": 1000,
        }
        insp_bad = studio.inspect_rules_and_campaign_presets(bad_rules, project=project)
        self.assertFalse(insp_bad["valid"])
        self.assertTrue(insp_bad["errors"])
        self.assertIn("halftime_recovery_percent", insp_bad["clamped_fields"])
        self.assertEqual(insp_bad["clamped_rules"]["halftime_recovery_percent"], 0)
        self.assertEqual(insp_bad["clamped_rules"]["carrier_speed_scale_permille"], 5000)
        self.assertEqual(insp_bad["clamped_rules"]["defender_speed_scale_permille"], 100)

        with self.assertRaises(studio.ValidationError):
            studio.normalize_and_clamp_rules_config(bad_rules, strict=True)

        # Clamped rules + stage override export into a validator-clean mod pack
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            out_dir = root / "rules_mod_pack"
            stage = studio.validate_stage_override({
                "stage_id": 0,
                "opponent_team_id": 2,
                "half_length_ticks": 180,
                "tie_policy": "extra_time_and_penalties",
                "enemy_scale_bps": 12000,
                "halftime_recovery_percent": 80,
                "xp_multiplier_bps": 13000,
            })
            insp_ok = studio.inspect_rules_and_campaign_presets(
                insp_bad["clamped_rules"],
                stage_overrides=[stage],
                shader_preset="crt_scanlines",
                project=project,
            )
            self.assertTrue(insp_ok["valid"])
            self.assertEqual(insp_ok["rebirth_wrapper_preview"]["stage_override_count"], 1)
            studio.export_classic_mod_pack(
                project,
                out_dir,
                root,
                shader_preset="crt_scanlines",
                rules_config=insp_ok["rules"],
                stage_overrides=[stage],
            )
            self.assertTrue(studio.inspect_classic_mod_pack(out_dir)["valid"])

    def test_block61_story_playtest_simulator_and_theme_helpers(self):
        story_doc = {
            "entry_scene_id": "intro",
            "scenes": [
                {
                    "scene_id": "intro",
                    "lines": [
                        {
                            "speaker": {"en": "Majid", "ar": "ماجد", "ja": "翼"},
                            "body": {"en": "Ready for kickoff?", "ar": "هل أنت جاهز للبداية؟", "ja": ""},
                            "choices": [
                                {
                                    "choice_id": "attack",
                                    "label": {"en": "Attack!", "ar": "هجوم!", "ja": "攻撃！"},
                                    "next_scene_id": "attack_scene",
                                    "set_flag": "tactic_aggressive",
                                },
                                {
                                    "choice_id": "broken_opt",
                                    "label": {"en": "Bad link", "ar": "رابط معطوب", "ja": "無効"},
                                    "next_scene_id": "missing_scene_99",
                                },
                            ],
                        }
                    ],
                },
                {
                    "scene_id": "attack_scene",
                    "lines": [
                        {
                            "speaker": {"en": "Coach", "ar": "المدرب", "ja": "監督"},
                            "body": {"en": "Push forward!", "ar": "تقدموا للأمام!", "ja": "前へ進め！"},
                            "choices": [],
                        }
                    ],
                },
            ],
        }
        triggers_doc = {
            "triggers": [{"id": "trg_attack_intro", "scene_id": "attack_scene", "hook": "on_kickoff"}]
        }

        res_ok = studio.simulate_story_progression(
            story_doc,
            triggers_source=triggers_doc,
            actions=[{"choose": "attack"}, "advance"],
            language="ar",
        )
        self.assertTrue(res_ok["ok"])
        self.assertEqual(res_ok["visited_scenes"], ["intro", "attack_scene"])
        self.assertTrue(res_ok["flags"]["tactic_aggressive"])
        self.assertTrue(res_ok["flags"]["trigger:trg_attack_intro"])
        self.assertTrue(res_ok["finished"])
        self.assertTrue(any("missing JA" in w for w in res_ok["warnings"]))

        res_broken = studio.simulate_story_progression(
            story_doc,
            actions=[{"choose": "broken_opt"}],
            language="en",
        )
        self.assertEqual(res_broken["broken_targets_hit"], ["missing_scene_99"])
        self.assertTrue(any("BROKEN_BRANCH_TARGET" in w for w in res_broken["warnings"]))
        self.assertFalse(res_broken["current_view"]["rtl"])

        # Live starter mod kit plays through cleanly
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        sim_kit = studio.StoryPlaytestSimulator(kit_dir)
        self.assertGreaterEqual(len(sim_kit.scene_order), 1)
        self.assertTrue(sim_kit.current_view("ar")["rtl"])

        # Theme & text-scale stylesheet clamping
        dark_spec = studio.build_studio_stylesheet("dark", 100)
        hc_spec = studio.build_studio_stylesheet("high_contrast", 250)
        lo_spec = studio.build_studio_stylesheet("dark", 40)
        self.assertEqual(dark_spec["theme_id"], "dark")
        self.assertEqual(hc_spec["font_scale_percent"], 150)
        self.assertTrue(hc_spec["clamped"])
        self.assertEqual(lo_spec["font_scale_percent"], 85)
        self.assertGreaterEqual(len(studio.CLASSIC_STUDIO_SHORTCUTS), 10)

    def test_block63_team_kit_palette_and_sprite_portrait_inspector(self):
        good_kit = studio.validate_team_kit_palette("nankatsu_blue")
        self.assertTrue(good_kit["ok"])
        self.assertTrue(good_kit["contrast_ok"])
        self.assertGreater(good_kit["contrasts"]["home_trim"], 4.0)

        low_contrast = studio.validate_team_kit_palette({
            "preset": "custom",
            "home_primary": "#222222",
            "home_trim": "#2A2A2A",
            "away_primary": "#232323",
            "away_trim": "#FFFFFF",
            "gk_primary": "#242424",
            "gk_trim": "#FFFFFF",
            "emblem_accent": "#FFD166",
        })
        self.assertFalse(low_contrast["contrast_ok"])
        self.assertGreaterEqual(len(low_contrast["warnings"]), 2)

        with self.assertRaises(studio.ValidationError):
            studio.validate_team_kit_palette({"home_primary": "#ZZZZZZ"})

        project = make_project(True)
        md = project.manifest.to_dict()
        md["description"] = {"en": "Kit test mod", "ar": "حزمة ألوان الطقم", "ja": "ユニフォームモッド"}
        project.manifest = studio.ModManifest.from_dict(md)
        applied = studio.apply_team_kit_palette_to_project(project, "toho_black")
        self.assertEqual(applied["team_lineup"]["primary_rgb"], {"r": 26, "g": 30, "b": 41})

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            out_dir = root / "kit_mod_pack"
            studio.export_classic_mod_pack(
                project,
                out_dir,
                root,
                team_lineup=applied["team_lineup"],
            )
            self.assertTrue(studio.inspect_classic_mod_pack(out_dir)["valid"])
            roster_doc = json.loads((out_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["teams"][0]["primary_rgb"], {"r": 26, "g": 30, "b": 41})

            # Sprite & Portrait Pack Inspector detects alignment, non-alpha RGB, orphan, and corrupt PNGs
            import struct as _st, zlib as _zl
            def _make_rgb_png(w: int, h: int) -> bytes:
                def _chunk(tag: bytes, payload: bytes) -> bytes:
                    return _st.pack(">I", len(payload)) + tag + payload + _st.pack(">I", _zl.crc32(tag + payload) & 0xFFFFFFFF)
                ihdr = _st.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
                raw_rows = b"".join(b"\x00" + (b"\x40\x80\xc0" * w) for _ in range(h))
                return b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", _zl.compress(raw_rows)) + _chunk(b"IEND", b"")

            (root / "assets").mkdir(exist_ok=True)
            unaligned = root / "assets" / "unaligned_opaque.png"
            unaligned.write_bytes(_make_rgb_png(13, 13))
            corrupt = root / "assets" / "corrupt.png"
            corrupt.write_bytes(b"NOT_A_PNG")
            insp = studio.inspect_custom_sprite_portrait_pack(project, root)
            codes = {f["code"] for f in insp["findings"]}
            self.assertIn("ORPHAN_ASSET", codes)
            self.assertIn("TILE_ALIGNMENT_WARN", codes)
            self.assertIn("OPAQUE_NO_ALPHA_WARN", codes)
            self.assertIn("ASSET_CORRUPT_PNG", codes)
            self.assertGreaterEqual(insp["error_count"], 1)

    def test_block65_campaign_bracket_graph_and_export_profiles(self):
        rep_ok = studio.validate_campaign_schedule_graph(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
        self.assertTrue(rep_ok["valid"])
        self.assertEqual(rep_ok["reachable_ids"], [0, 1, 2, 3, 4])
        self.assertEqual(len(rep_ok["stage_overrides"]), 5)

        # Cycle & unreachable rejection
        cyclic = [
            {"stage_id": 0, "opponent_team_id": 2, "rival_name": "A", "unlock_after_stage_id": None},
            {"stage_id": 1, "opponent_team_id": 5, "rival_name": "B", "unlock_after_stage_id": 2},
            {"stage_id": 2, "opponent_team_id": 8, "rival_name": "C", "unlock_after_stage_id": 1},
        ]
        rep_cyc = studio.validate_campaign_schedule_graph(cyclic)
        self.assertFalse(rep_cyc["valid"])
        cyc_codes = {e["code"] for e in rep_cyc["errors"]}
        self.assertIn("CYCLE_DETECTED", cyc_codes)
        self.assertIn("UNREACHABLE_STAGE", cyc_codes)

        # Broken prerequisite & duplicate rejection
        broken = [
            {"stage_id": 0, "opponent_team_id": 2, "rival_name": "A", "unlock_after_stage_id": None},
            {"stage_id": 0, "opponent_team_id": 3, "rival_name": "Dup", "unlock_after_stage_id": 9},
        ]
        rep_brk = studio.validate_campaign_schedule_graph(broken)
        self.assertFalse(rep_brk["valid"])
        brk_codes = {e["code"] for e in rep_brk["errors"]}
        self.assertIn("DUPLICATE_STAGE_ID", brk_codes)
        self.assertIn("BROKEN_UNLOCK_TARGET", brk_codes)

        # Export profiles
        prof_dub = studio.resolve_studio_export_profile("arabic_dub_review")
        prof_full = studio.resolve_studio_export_profile("rebirth_full_pack")
        prof_bal = studio.resolve_studio_export_profile("balance_patch")
        self.assertFalse(prof_dub["include_rules"])
        self.assertTrue(prof_full["bundle_audio_cues"])
        self.assertTrue(prof_bal["include_rules"])
        with self.assertRaises(studio.ValidationError):
            studio.resolve_studio_export_profile("unknown_profile")

        # Export pack with campaign_bracket validates cleanly
        project = make_project(True)
        md = project.manifest.to_dict()
        md["description"] = {"en": "Bracket test", "ar": "اختبار البطولة", "ja": "トーナメント確認"}
        project.manifest = studio.ModManifest.from_dict(md)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            out_dir = root / "bracket_pack"
            studio.export_classic_mod_pack(
                project,
                out_dir,
                root,
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
            )
            self.assertTrue(studio.inspect_classic_mod_pack(out_dir)["valid"])
            story_doc = json.loads((out_dir / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(len(story_doc["campaign_bracket"]), 5)

    def test_block67_incremental_arabic_csv_merge_and_encoding_guard(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # 1. Encoding & mojibake guard
            bad_bin = root / "bad_cp1256.csv"
            bad_bin.write_bytes(b"\xff\xfe\x80\x81")
            with self.assertRaises(studio.ValidationError):
                studio.detect_csv_encoding_and_mojibake(bad_bin)

            moji_csv = root / "mojibake.csv"
            moji_csv.write_bytes("id,english\n1,Ø§Ù„Ø¶Ø±Ø¨Ø©\n".encode("utf-8"))
            moji_rep = studio.detect_csv_encoding_and_mojibake(moji_csv)
            self.assertFalse(moji_rep["ok"])
            self.assertGreaterEqual(len(moji_rep["mojibake_lines"]), 1)

            # 2. Incremental merge on arabic_moves_and_ui_review.csv (preserve vs overwrite + backup)
            kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
            base_rev = root / "arabic_moves_and_ui_review.csv"
            orig_rows = studio.load_arabic_moves_and_ui_review_csv(kit_dir / "arabic_moves_and_ui_review.csv")
            orig_rows[0]["human_approved_arabic_dub"] = "الضربة المعتمدة"
            studio.save_arabic_moves_and_ui_review_csv(orig_rows, base_rev, create_backup=False)
            id0 = orig_rows[0]["id"]
            id1 = orig_rows[1]["id"]

            ext_rev = root / "external_moves.csv"
            ext_rows = [
                {**orig_rows[0], "human_approved_arabic_dub": "نسخة ثانية"},
                {**orig_rows[1], "human_approved_arabic_dub": "الضربة الثانية المعتمدة"},
            ]
            studio.save_arabic_moves_and_ui_review_csv(ext_rows, ext_rev, create_backup=False)

            prev = studio.preview_and_merge_arabic_review_csv(
                base_rev, ext_rev, preserve_existing_approved=True, apply=False
            )
            self.assertTrue(prev["ok"])
            self.assertEqual(prev["changed_count"], 1)
            self.assertEqual(prev["conflict_count"], 1)
            self.assertEqual(prev["conflicts"][0]["id"], id0)
            self.assertEqual(prev["changes"][0]["id"], id1)

            # Apply preserve mode -> creates .studio_backups/ & preserves id0 while applying id1
            applied_pres = studio.preview_and_merge_arabic_review_csv(
                base_rev, ext_rev, preserve_existing_approved=True, apply=True
            )
            self.assertTrue(applied_pres["applied"])
            self.assertIsNotNone(applied_pres["backup_path"])
            self.assertTrue(Path(applied_pres["backup_path"]).is_file())
            self.assertTrue(base_rev.read_bytes().startswith(b"\xef\xbb\xbf"))
            after_pres = {r["id"]: r for r in studio.load_arabic_moves_and_ui_review_csv(base_rev)}
            self.assertEqual(after_pres[id0]["human_approved_arabic_dub"], "الضربة المعتمدة")
            self.assertEqual(after_pres[id1]["human_approved_arabic_dub"], "الضربة الثانية المعتمدة")

            # Overwrite mode -> updates id0 as well
            applied_ow = studio.preview_and_merge_arabic_review_csv(
                base_rev, ext_rev, preserve_existing_approved=False, apply=True
            )
            self.assertEqual(applied_ow["changed_count"], 1)
            after_ow = {r["id"]: r for r in studio.load_arabic_moves_and_ui_review_csv(base_rev)}
            self.assertEqual(after_ow[id0]["human_approved_arabic_dub"], "نسخة ثانية")

            # 3. Blank override when status=approved + malformed headers block cleanly without modifying base
            before_bytes = base_rev.read_bytes()
            bad_status = root / "bad_status.csv"
            bad_status.write_bytes(
                (
                    "id,category,english,japanese,current_arabic_draft,human_approved_arabic_dub,notes,status\n"
                    f"{id0},shot,Drive,ドライブ,درايف,,missing,approved\n"
                ).encode("utf-8-sig")
            )
            blocked = studio.preview_and_merge_arabic_review_csv(base_rev, bad_status, apply=False)
            self.assertFalse(blocked["ok"])
            self.assertEqual(blocked["blocking_errors"][0]["code"], "BLANK_APPROVED_OVERRIDE")
            with self.assertRaises(studio.ValidationError):
                studio.preview_and_merge_arabic_review_csv(base_rev, bad_status, apply=True)
            self.assertEqual(base_rev.read_bytes(), before_bytes)

            # 4. Also supports arabic_dub_template.csv incremental merge
            base_dub = root / "arabic_dub_template.csv"
            with (kit_dir / "arabic_dub_template.csv").open("r", encoding="utf-8-sig", newline="") as fh:
                base_dub_rows = [dict(r, human_arabic_dub="") for r in csv.DictReader(fh)]
            studio.save_arabic_dub_template_csv(base_dub_rows, base_dub, create_backup=False)
            ext_dub = root / "ext_dub.csv"
            ext_dub.write_bytes(
                (
                    "type_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
                    "1,hero,Tsubasa,翼,تسوباسا,كابتن ماجد,approved hero\n"
                ).encode("utf-8-sig")
            )
            dub_merged = studio.preview_and_merge_arabic_review_csv(base_dub, ext_dub, apply=True)
            self.assertTrue(dub_merged["applied"])
            self.assertEqual(dub_merged["csv_kind"], "dub_template")
            self.assertEqual(dub_merged["changed_count"], 1)

    def test_block69_recovery_diagnostics_quick_fix_and_host_smoke(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "recovery_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Recovery Cup", preset_id="classic_mod_kit")

            # Preserve a human-authored Arabic entry while introducing BOM, rules bounds & audio manifest issues
            rev_path = ws / "arabic_moves_and_ui_review.csv"
            rows = studio.load_arabic_moves_and_ui_review_csv(rev_path)
            rows[0]["human_approved_arabic_dub"] = "ضربة محفوظة"
            studio.save_arabic_moves_and_ui_review_csv(rows, rev_path, create_backup=False)
            # Strip BOM cleanly without touching Arabic text
            no_bom_bytes = rev_path.read_bytes()[3:]
            rev_path.write_bytes(no_bom_bytes)

            (ws / "rules.json").write_text(
                json.dumps({"preset": "custom", "halftime_recovery_percent": -20, "carrier_speed_scale_permille": 9999}),
                encoding="utf-8",
            )
            audio_manifest = ws / "audio_pack" / "audio_manifest.json"
            audio_manifest.write_text(json.dumps({"format_version": 1}), encoding="utf-8")

            pre = studio.audit_and_repair_mod_workspace(ws, apply_fixes=False)
            self.assertFalse(pre["ok"])
            fix_ids = {f["fix_id"] for f in pre["available_fixes"]}
            self.assertEqual(
                fix_ids,
                {"rewrite_csv_utf8_bom", "normalize_rules_bounds", "repair_audio_manifest_defaults"},
            )

            repaired = studio.audit_and_repair_mod_workspace(ws, apply_fixes=True)
            self.assertTrue(repaired["ok"])
            self.assertIsNotNone(repaired["fix_result"])
            self.assertEqual(repaired["fix_result"]["applied_count"], 3)
            self.assertEqual(len(repaired["fix_result"]["backups"]), 3)
            self.assertTrue(rev_path.read_bytes().startswith(b"\xef\xbb\xbf"))
            reloaded_rows = studio.load_arabic_moves_and_ui_review_csv(rev_path)
            self.assertEqual(reloaded_rows[0]["human_approved_arabic_dub"], "ضربة محفوظة")
            fixed_rules = json.loads((ws / "rules.json").read_text(encoding="utf-8"))
            self.assertEqual(fixed_rules["halftime_recovery_percent"], 0)
            self.assertEqual(fixed_rules["carrier_speed_scale_permille"], 5000)

            # Host smoke verify: graceful skip on absent binaries + exact --no-audio --render-check order
            fake_repo = root / "fake_repo"
            fake_repo.mkdir()
            smoke_skip = studio.run_exported_mod_host_smoke(ws, repo_root=fake_repo)
            self.assertTrue(smoke_skip["ok"])
            self.assertTrue(smoke_skip["skipped"])
            self.assertTrue(smoke_skip["validator_valid"])
            en_cmd = smoke_skip["commands"]["en"]
            self.assertEqual(en_cmd[2:5], ["--first-match", "--no-audio", "--render-check"])

            # Fake runtime binaries + runner -> verifies 3-way distinct BMPs
            bdir = fake_repo / "build" / "task013-msvc-final"
            bdir.mkdir(parents=True)
            (bdir / "captain-match-window.exe").write_bytes(b"MZ_FAKE_WIN32")
            roms = fake_repo.parent / "Captain-Majid-analysis"
            roms.mkdir(exist_ok=True)
            for req in (
                "field-ai-pipe-20261204.cmjpack",
                "pass-distance-20261109.cmjpdist",
                "shot-velocity-20261111.cmjball",
            ):
                (roms / req).write_bytes(b"CMJ_STUB")

            def _fake_host_runner(cmd, out_bmp, lang):
                self.assertEqual(cmd[2:5], ["--first-match", "--no-audio", "--render-check"])
                out_bmp.write_bytes(b"BM" + (lang.encode("ascii") * 32))

            smoke_run = studio.run_exported_mod_host_smoke(
                ws, host="win32", repo_root=fake_repo, runner=_fake_host_runner
            )
            self.assertTrue(smoke_run["ok"])
            self.assertFalse(smoke_run["skipped"])
            self.assertEqual(smoke_run["distinct_count"], 3)

    def test_block71_release_summary_markdown_and_arabic_rtl_fit(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "release_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Release Cup", preset_id="classic_mod_kit")
            blank_temp_human_dubs(ws)

            # Edit team kit palette + campaign bracket + approved Arabic overrides
            bundle = studio.import_classic_mod_bundle(ws)
            proj = bundle["project"]
            kit_res = studio.apply_team_kit_palette_to_project(
                proj,
                {"home_primary": "#D2282D", "home_trim": "#F5F5FA"},
                team_lineup=bundle.get("team_lineup") or studio.default_team_lineup(),
            )
            roster_path = ws / "roster_override.json"
            rdoc = json.loads(roster_path.read_text(encoding="utf-8"))
            rdoc["teams"] = [kit_res["team_lineup"]]
            roster_path.write_text(json.dumps(rdoc, ensure_ascii=False, indent=2), encoding="utf-8")

            rev_path = ws / "arabic_moves_and_ui_review.csv"
            rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_path)
            rev_rows[0]["human_approved_arabic_dub"] = "الضربة اللولبية"
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_path, create_backup=False)

            dub_path = ws / "arabic_dub_template.csv"
            dub_text = dub_path.read_text(encoding="utf-8-sig")
            dub_lines = dub_text.splitlines()
            # Fill human_arabic_dub for the first data row cleanly
            first_fields = dub_lines[1].split(",")
            first_fields[5] = "ماجد"
            dub_lines[1] = ",".join(first_fields)
            dub_path.write_bytes(("\n".join(dub_lines) + "\n").encode("utf-8-sig"))

            out_dir = root / "release_out"
            expected_sha = studio.inspect_classic_mod_pack(ws)["sha256"]
            res = studio.generate_mod_release_summary_markdown(
                ws,
                team_lineup=kit_res["team_lineup"],
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                audio_routes={"goal_jingle": {"mode": "synth", "preset": "goal_jingle"}},
                output_dir=out_dir,
                write=True,
            )
            self.assertTrue(res["ok"])
            self.assertTrue(res["validator_valid"])
            self.assertEqual(res["validator_sha256"], expected_sha)
            self.assertEqual(res["arabic_audit"]["approved"], 2)
            self.assertGreater(res["arabic_audit"]["needs_human_review"], 10)
            out_md = Path(res["output_path"])
            self.assertTrue(out_md.is_file())
            self.assertEqual(out_md.name, "MOD_RELEASE_SUMMARY.md")
            # No hidden temp files inside output folder
            self.assertEqual([p.name for p in out_dir.iterdir()], ["MOD_RELEASE_SUMMARY.md"])
            md_text = out_md.read_text(encoding="utf-8")
            self.assertIn(expected_sha, md_text)
            self.assertIn("#D2282D", md_text)
            self.assertIn("needs_human_review", md_text)

            # Saving inside an exported pack folder must also keep classic_mod_validator 100% green
            inside_res = studio.generate_mod_release_summary_markdown(ws, output_dir=ws, write=True)
            self.assertTrue(Path(inside_res["output_path"]).is_file())
            post_val = studio.inspect_classic_mod_pack(ws)
            self.assertTrue(post_val["valid"])

            # Non-blocking Arabic RTL line-fit diagnostics
            fit_ok = studio.preview_arabic_line_fit_diagnostics("ماجد", category="actor")
            self.assertTrue(fit_ok["non_blocking"])
            self.assertEqual(fit_ok["status"], "ok")
            self.assertEqual(fit_ok["rtl_alignment"], "right")

            fit_tight = studio.preview_arabic_line_fit_diagnostics("التسديدة اللولبية القوية", category="special_move")
            self.assertEqual(fit_tight["status"], "tight")

            fit_wrap = studio.preview_arabic_line_fit_diagnostics(
                "ضربة النمر المزدوجة الخارقة في الشوط الثاني 99", category="special_move"
            )
            self.assertEqual(fit_wrap["status"], "likely_wrap")
            self.assertTrue(fit_wrap["has_mixed_ltr"])

            batch_fit = studio.preview_arabic_line_fit_diagnostics("", rows=rev_rows)
            self.assertEqual(batch_fit["checked_count"], len(rev_rows))

    def test_block73_safe_exported_mod_reimport_and_batch_approve(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            proj = make_project(True)
            manifest_dict = proj.manifest.to_dict()
            manifest_dict["description"] = {"en": "Roundtrip test mod", "ar": "تعديل اختبار", "ja": "テスト"}
            proj = studio.StudioProject(
                manifest=studio.ModManifest.from_dict(manifest_dict),
                scenes=proj.scenes,
                characters=proj.characters,
                scripts=proj.scripts,
                asset_root=proj.asset_root,
            )
            lineup = studio.default_team_lineup()
            kit_res = studio.apply_team_kit_palette_to_project(
                proj,
                {"home_primary": "#A51C30", "home_trim": "#FFFFFF"},
                team_lineup=lineup,
            )
            rules = studio.normalize_and_clamp_rules_config(
                {"preset": "hard", "halftime_recovery_percent": 65, "carrier_speed_scale_permille": 1250}
            )["rules"]
            stages = [studio.validate_stage_override({"stage_id": 0, "opponent_team_id": 4, "half_length_ticks": 210})]
            wav_bytes, _ = studio.synthesize_classic_cue_wav("keeper_catch", sample_rate=44100)
            routes = {"keeper_catch": {"mode": "wav", "wav_path": "audio_pack/keeper_catch.wav", "wav_bytes": wav_bytes}}
            exported = root / "roundtrip_exported"
            studio.export_classic_mod_pack(
                proj,
                exported,
                root,
                team_lineup=kit_res["team_lineup"],
                rules_config=rules,
                stage_overrides=stages,
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                audio_routes=routes,
            )

            reloaded = studio.load_exported_mod_pack_into_project(exported)
            self.assertEqual(reloaded["project"].manifest.to_dict()["pack_id"], proj.manifest.to_dict()["pack_id"])
            self.assertEqual(reloaded["team_lineup"]["primary_rgb"], {"r": 165, "g": 28, "b": 48})
            self.assertEqual(reloaded["rules_config"]["halftime_recovery_percent"], 65)
            self.assertEqual(len(reloaded["stage_overrides"]), 1)
            self.assertEqual(len(reloaded["campaign_bracket"]), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))
            self.assertIn("keeper_catch", reloaded["audio_routes"])
            self.assertTrue(reloaded["validator_report"]["valid"])

            # Traversal & corrupt pack rejection without mutating disk
            bad_trav = root / "bad_traversal"
            studio.clone_starter_kit_workspace(bad_trav, project_name="Bad Trav", preset_id="classic_mod_kit")
            manifest_path = bad_trav / "manifest.json"
            mdoc = json.loads(manifest_path.read_text(encoding="utf-8"))
            mdoc["layers"]["rules"] = "../secret.json"
            before_bytes = json.dumps(mdoc, ensure_ascii=False, indent=2).encode("utf-8")
            manifest_path.write_bytes(before_bytes)
            with self.assertRaises(studio.ValidationError):
                studio.load_exported_mod_pack_into_project(bad_trav)
            self.assertEqual(manifest_path.read_bytes(), before_bytes)

            # Atomic Arabic batch approve validation without filling empty rows
            sample_rows = [
                {"id": "m1", "category": "special_move", "english": "Drive Shot", "japanese": "ドライブ",
                 "current_arabic_draft": "التسديدة اللولبية", "human_approved_arabic_dub": "", "notes": ""},
                {"id": "m2", "category": "special_move", "english": "Tiger Shot", "japanese": "タイガー",
                 "current_arabic_draft": "تسديدة النمر", "human_approved_arabic_dub": "", "notes": ""},
            ]
            with self.assertRaises(studio.ValidationError):
                studio.validate_and_batch_approve_arabic_rows(sample_rows, {"m1": "Latin Only"})
            updated, rep = studio.validate_and_batch_approve_arabic_rows(sample_rows, {"m1": "الضربة اللولبية"})
            self.assertEqual(rep["approved_count"], 1)
            self.assertEqual(rep["preserved_empty_count"], 1)
            self.assertEqual(updated[0]["human_approved_arabic_dub"], "الضربة اللولبية")
            self.assertEqual(updated[1]["human_approved_arabic_dub"], "")

    def test_block75_balance_pacing_comparator_and_next_unapproved_arabic(self):
        rules = {
            "preset": "custom",
            "halftime_recovery_percent": 180,
            "carrier_speed_scale_permille": 2600,
            "defender_speed_scale_permille": 700,
            "pass_speed_scale_permille": 1000,
        }
        spam_move = {"move_id": 1, "category": "shot", "base_power": 95, "stamina_cost": 12}
        stages = [{"stage_id": 0, "opponent_team_id": 3, "enemy_scale_bps": 22000, "xp_multiplier_bps": 10000}]
        comp = studio.compute_mod_balance_delta_table(
            rules_config=rules,
            team_lineup=studio.default_team_lineup(),
            stage_overrides=stages,
            special_moves=[spam_move],
        )
        self.assertTrue(comp["ok"])
        self.assertTrue(comp["non_blocking"])
        self.assertGreaterEqual(comp["alert_count"], 4)
        joined_alerts = " | ".join(a["message"] for a in comp["alerts"])
        self.assertIn("2600‰", joined_alerts)
        self.assertIn("halftime", joined_alerts.lower())
        self.assertIn("enemy_scale_bps", joined_alerts)
        self.assertIn("Power/Guts ratio", joined_alerts)

        # Next unapproved guided cursor preserves empty defaults without inventing Arabic
        rows = [
            {"id": "move_1", "category": "special_move", "english": "Drive Shot", "japanese": "ドライブ",
             "current_arabic_draft": "التسديدة اللولبية", "human_approved_arabic_dub": "الضربة اللولبية", "notes": ""},
            {"id": "move_2", "category": "special_move", "english": "Tiger Shot", "japanese": "タイガー",
             "current_arabic_draft": "تسديدة النمر", "human_approved_arabic_dub": "", "notes": ""},
            {"id": "ui_1", "category": "ui", "english": "Clock", "japanese": "残り時間",
             "current_arabic_draft": "الوقت", "human_approved_arabic_dub": "", "notes": ""},
        ]
        n1 = studio.next_unapproved_arabic_row(rows)
        self.assertTrue(n1["found"])
        self.assertEqual(n1["remaining_count"], 2)
        self.assertEqual(n1["entry"]["id"], "move_2")
        n2 = studio.next_unapproved_arabic_row(rows, after_id="move_2")
        self.assertEqual(n2["entry"]["id"], "ui_1")
        all_done = studio.next_unapproved_arabic_row([{**r, "human_approved_arabic_dub": "معتمد"} for r in rows])
        self.assertFalse(all_done["found"])
        self.assertEqual(all_done["remaining_count"], 0)

    def test_block77_cross_layer_reference_validator_and_draft_snapshot(self):
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        clean_ref = studio.validate_mod_cross_references(kit_dir)
        self.assertTrue(clean_ref["ok"], clean_ref["formatted_report"])
        self.assertEqual(clean_ref["errors_count"], 0)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "xref_ws"
            studio.clone_starter_kit_workspace(ws, project_name="XRef Cup", preset_id="classic_mod_kit")

            # Introduce cross-layer dangling trigger, choice jump, audio cue, move & WAV errors
            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "bad_rule",
                "priority": 10,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "goal"},
                "then": [
                    {"kind": "play_cutscene", "scene_id": "nonexistent_scene"},
                    {"kind": "play_audio", "cue_id": "missing_sfx_cue"},
                ],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")

            sdoc = json.loads((ws / "story_pack.json").read_text(encoding="utf-8"))
            sdoc["scenes"][0]["default_bgm_cue"] = "ghost_bgm_cue"
            sdoc["scenes"][0]["lines"][0]["choices"][0]["next_scene_id"] = "broken_jump_scene"
            (ws / "story_pack.json").write_text(json.dumps(sdoc, ensure_ascii=False, indent=2), encoding="utf-8")

            rdoc = json.loads((ws / "roster_override.json").read_text(encoding="utf-8"))
            rdoc["players"][0]["special_move_id"] = "missing_ultra_shot"
            (ws / "roster_override.json").write_text(json.dumps(rdoc, ensure_ascii=False, indent=2), encoding="utf-8")

            adoc = json.loads((ws / "audio_pack" / "audio_manifest.json").read_text(encoding="utf-8"))
            adoc["track_overrides"]["goal_post_clang"] = {"path": "missing_clang.wav"}
            (ws / "audio_pack" / "audio_manifest.json").write_text(json.dumps(adoc, indent=2), encoding="utf-8")

            xref = studio.validate_mod_cross_references(ws)
            self.assertFalse(xref["ok"])
            codes = {f["code"] for f in xref["findings"]}
            for expected in (
                "DANGLING_TRIGGER_SCENE",
                "UNKNOWN_TRIGGER_AUDIO_CUE",
                "INVALID_CHOICE_JUMP",
                "UNKNOWN_STORY_AUDIO_CUE",
                "MISSING_SPECIAL_MOVE_REF",
                "MISSING_AUDIO_WAV_FILE",
            ):
                self.assertIn(expected, codes)
            self.assertTrue(all(f["suggestion"] for f in xref["findings"]))

            audit_res = studio.audit_and_repair_mod_workspace(ws, apply_fixes=False)
            self.assertFalse(audit_res["ok"])
            self.assertIn("cross_references", audit_res)

            # Opt-in draft session snapshot & restore inside temp dir
            draft_ws = root / "draft_ws"
            draft_ws.mkdir()
            proj = make_project(True)
            saved = studio.save_studio_draft_snapshot(
                draft_ws,
                project=proj,
                team_lineup=studio.default_team_lineup(),
                rules_config={"preset": "hard", "halftime_recovery_percent": 75},
                campaign_bracket=studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES,
                review_rows=[{"id": "move_tiger_shot", "human_approved_arabic_dub": "تسديدة النمر"}],
                notes="halfway translation",
            )
            self.assertTrue(saved["ok"])
            snap_file = draft_ws / ".studio_backups" / "draft_session.json"
            self.assertTrue(snap_file.is_file())

            restored = studio.restore_studio_draft_snapshot(draft_ws)
            self.assertTrue(restored["ok"])
            self.assertEqual(restored["rules_config"]["halftime_recovery_percent"], 75)
            self.assertEqual(len(restored["campaign_bracket"]), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))
            self.assertEqual(restored["review_rows"][0]["human_approved_arabic_dub"], "تسديدة النمر")
            self.assertEqual(restored["notes"], "halfway translation")

            # Corrupt snapshot fails cleanly
            snap_file.write_text("{corrupt", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.restore_studio_draft_snapshot(draft_ws)

    def test_block79_stage_ai_tactics_and_dual_csv_summary(self):
        clamped = studio.normalize_stage_ai_tactics_profile({
            "stage_id": 2,
            "formation_stance": "chaos",
            "pressure_intensity_pct": 450,
            "keeper_aggression_bias": -90,
            "signature_move_freq_pct": 999,
        }, strict=False)
        self.assertTrue(clamped["ok"])
        self.assertEqual(clamped["profile"], {
            "stage_id": 2,
            "formation_stance": "balanced",
            "pressure_intensity_pct": 300,
            "keeper_aggression_bias": -50,
            "signature_move_freq_pct": 300,
        })
        self.assertEqual(
            set(clamped["clamped_fields"]),
            {"formation_stance", "pressure_intensity_pct", "keeper_aggression_bias", "signature_move_freq_pct"},
        )
        with self.assertRaises(studio.ValidationError):
            studio.normalize_stage_ai_tactics_profile({"pressure_intensity_pct": 450}, strict=True)
        with self.assertRaises(studio.ValidationError):
            studio.normalize_stage_ai_tactics_profile({"formation_stance": "chaos"}, strict=True)

        # Valid AI profile embeds cleanly inside campaign_bracket & stays validator-green
        stages = [dict(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0])]
        stages[0]["ai_tactics_profile"] = {
            "formation_stance": "pressing",
            "pressure_intensity_pct": 180,
            "keeper_aggression_bias": 40,
            "signature_move_freq_pct": 220,
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            proj = make_project(True)
            mdict = proj.manifest.to_dict()
            mdict["description"] = {"en": "AI mod", "ar": "تعديل ذكاء", "ja": "AIモッド"}
            proj = studio.StudioProject(
                manifest=studio.ModManifest.from_dict(mdict),
                scenes=proj.scenes,
                characters=proj.characters,
                scripts=proj.scripts,
                asset_root=proj.asset_root,
            )
            out_pack = root / "ai_bracket_pack"
            studio.export_classic_mod_pack(proj, out_pack, root, campaign_bracket=stages)
            self.assertTrue(studio.inspect_classic_mod_pack(out_pack)["valid"])

        # Dual-CSV readiness summary aggregates Actors + Special Moves/Menus/HUD/Cutscene without altering CSVs
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        dual = studio.summarize_arabic_translation_bundle(kit_dir)
        self.assertTrue(dual["ok"])
        self.assertEqual(dual["totals"]["total"], 123)
        self.assertGreaterEqual(dual["totals"]["reviewed"], 0)
        self.assertLessEqual(dual["totals"]["reviewed"], 123)
        self.assertEqual(dual["totals"]["reviewed"] + dual["totals"]["human_pending"], 123)
        group_names = {g["group"] for g in dual["groups"]}
        self.assertEqual(group_names, {"Actors", "Special Moves", "Menus", "HUD", "Cutscene & Campaign"})

        with tempfile.TemporaryDirectory() as blank_tmp:
            blank_kit = Path(blank_tmp) / "blank_kit"
            shutil.copytree(kit_dir, blank_kit)
            blank_temp_human_dubs(blank_kit)
            dual_blank = studio.summarize_arabic_translation_bundle(blank_kit)
            self.assertEqual(dual_blank["totals"]["reviewed"], 0)
            self.assertEqual(dual_blank["totals"]["human_pending"], 123)

        rel = studio.generate_mod_release_summary_markdown(kit_dir, write=False)
        self.assertIn("Translation Category", rel["markdown"])
        self.assertEqual(rel["dual_csv_summary"]["totals"]["total"], 123)

    def test_block81_unified_pre_export_readiness_report(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "readiness_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Ready Cup", preset_id="classic_mod_kit")

            clean_review = [
                {
                    "id": "m1",
                    "category": "special_move",
                    "english": "Drive Shot",
                    "japanese": "ドライブ",
                    "current_arabic_draft": "ضربة لولبية",
                    "human_approved_arabic_dub": "ضربة لولبية",
                    "notes": "",
                }
            ]
            clean_dub = [
                {
                    "type_id": "1",
                    "role_hint": "captain",
                    "english": "Tsubasa",
                    "japanese": "大空翼",
                    "current_arabic_default": "ماجد",
                    "human_arabic_dub": "ماجد",
                    "notes": "",
                }
            ]
            stage_ai = [
                {
                    "stage_id": 0,
                    "opponent_team_id": 2,
                    "rival_name": {"en": "Shutetsu", "ar": "شوتيتسو", "ja": "修哲"},
                    "ai_tactics_profile": {
                        "formation_stance": "pressing",
                        "pressure_intensity_pct": 140,
                        "keeper_aggression_bias": 20,
                        "signature_move_freq_pct": 120,
                    },
                }
            ]
            ready_rep = studio.build_pre_export_readiness_report(
                ws,
                rules_config={"preset": "original"},
                team_lineup=studio.default_team_lineup(),
                campaign_bracket=stage_ai,
                review_rows=clean_review,
                dub_template_rows=clean_dub,
            )
            self.assertEqual(ready_rep["status"], "ready")
            self.assertTrue(ready_rep["ready"])
            self.assertEqual(len(ready_rep["checks"]), 5)

            # Extreme speed triggers non-blocking warnings
            warn_rep = studio.build_pre_export_readiness_report(
                ws,
                rules_config={"preset": "custom", "carrier_speed_scale_permille": 2500},
                team_lineup=studio.default_team_lineup(),
                campaign_bracket=stage_ai,
                review_rows=clean_review,
                dub_template_rows=clean_dub,
            )
            self.assertEqual(warn_rep["status"], "warnings")
            self.assertTrue(warn_rep["ready"])

            # Dangling trigger blocks pre-export readiness with plain-English action item
            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "broken_ready_rule",
                "priority": 1,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "goal"},
                "then": [{"kind": "play_cutscene", "scene_id": "missing_readiness_scene"}],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")
            blocked_rep = studio.build_pre_export_readiness_report(ws)
            self.assertEqual(blocked_rep["status"], "blocked")
            self.assertFalse(blocked_rep["ready"])
            self.assertTrue(any("missing_readiness_scene" in a for a in blocked_rep["action_items"]))

    def test_block83_story_dialogue_fit_and_mod_asset_footprint(self):
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        kit_fit = studio.preview_story_dialogue_fit(kit_dir / "story_pack.json")
        self.assertTrue(kit_fit["ok"])
        self.assertTrue(kit_fit["fits_cleanly"], kit_fit)
        self.assertGreaterEqual(kit_fit["checked_lines"], 2)

        long_fit = studio.preview_story_dialogue_fit(
            speaker={"ar": "كابتن ماجد بطل البطولة الذهبية الطويل", "en": "Super Long Captain Name", "ja": "長すぎるキャプテン翼の選手名"},
            text={
                "ar": "في هذه المباراة النهائية الحاسمة يجب أن نتعاون جميعا ونمرر الكرة بسرعة نحو الجناح الأيمن ثم نسدد الضربة اللولبية الخارقة نحو المرمى قبل صافرة الحكم الأخير",
                "en": "In this decisive championship final we must work together, pass swiftly down the right wing, weave past every defender, and launch a decisive Drive Shot before the referee blows the final whistle!",
                "ja": "この決勝戦では全員で協力して右サイドを素早く突破し、すべてのディフェンダーをかわしてから試合終了のホイッスルが鳴る前に必ずドライブシュートを決めなければならないのだ！",
            },
            choices=[
                {
                    "choice_id": "long_c",
                    "label": {
                        "ar": "انطلق بسرعة نحو المرمى وسدد الضربة اللولبية",
                        "en": "Sprint down the wing and fire Drive Shot now",
                        "ja": "サイドを突破してドライブシュートを撃つ",
                    },
                }
            ],
        )
        self.assertFalse(long_fit["fits_cleanly"])
        self.assertGreaterEqual(len(long_fit["overflow_lines"]), 3)
        self.assertGreaterEqual(len(long_fit["long_choices"]), 3)
        self.assertGreaterEqual(len(long_fit["speaker_warnings"]), 3)
        self.assertTrue(bool(long_fit["recommended_split_hint"]))

        # Read-only footprint check on clean examples/classic_mod_kit
        kit_fp = studio.inspect_exported_mod_footprint(kit_dir)
        self.assertTrue(kit_fp["ok"], kit_fp["formatted_report"])
        self.assertEqual(kit_fp["file_count"], 13)
        self.assertGreaterEqual(kit_fp["json_file_count"], 5)
        self.assertEqual(kit_fp["wav_file_count"], 2)
        self.assertEqual(kit_fp["error_count"], 0)

        # Corrupt WAV & invalid shader preset detection in isolated temp workspace
        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "bad_fp_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Footprint WS", preset_id="classic_mod_kit")
            (ws / "audio_pack" / "blip.wav").write_bytes(b"NOT_A_VALID_RIFF_WAVE")
            (ws / "shader_preset.json").write_text('{"id": "unknown_shader_xyz"}', encoding="utf-8")
            bad_fp = studio.inspect_exported_mod_footprint(ws)
            self.assertFalse(bad_fp["ok"])
            codes = {f["code"] for f in bad_fp["findings"]}
            self.assertIn("INVALID_AUDIO_WAV_HEADER", codes)
            self.assertIn("INVALID_SHADER_PRESET", codes)
            rep = studio.build_pre_export_readiness_report(ws)
            self.assertEqual(rep["status"], "blocked")

    def test_block85_preset_delta_summary_and_translator_cursor_bookmark(self):
        # 1. Exact Classic 1990 baseline produces zero deltas
        base_rules = dict(studio.CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS[0]["rules"])
        base_team = studio.default_team_lineup()
        base_delta = studio.format_preset_delta_summary(
            rules_config=base_rules,
            team_lineup=base_team,
            stage_ai_profile={"formation_stance": "balanced", "pressure_intensity_pct": 100},
        )
        self.assertTrue(base_delta["ok"])
        self.assertFalse(base_delta["has_deltas"])
        self.assertEqual(base_delta["total_deltas"], 0)
        self.assertIn("0 differences", base_delta["summary"])

        # 2. Modified rules, AI tactics, kit palette, audio cue, and campaign stage delta
        mod_rules = {
            **base_rules,
            "halftime_recovery_percent": 65,
            "enable_extra_time": False,
            "carrier_speed_scale_permille": 1150,
        }
        mod_team = copy.deepcopy(base_team)
        mod_team["primary_rgb"] = {"r": 180, "g": 20, "b": 40}
        mod_team["secondary_rgb"] = {"r": 250, "g": 245, "b": 220}
        mod_ai = {
            "stage_id": 4,
            "formation_stance": "pressing",
            "pressure_intensity_pct": 145,
            "keeper_aggression_bias": 25,
            "signature_move_freq_pct": 160,
        }
        mod_audio = {"kickoff_bgm": {"mode": "wav", "wav_path": "audio_pack/kickoff_custom.wav"}}
        mod_stages = [
            {
                "stage_id": 4,
                "enemy_scale_bps": 12500,
                "halftime_recovery_percent": 80,
                "xp_multiplier_bps": 13000,
            }
        ]
        rich_md = studio.format_preset_delta_summary(
            rules_config=mod_rules,
            team_lineup=mod_team,
            stage_ai_profile=mod_ai,
            audio_routes=mod_audio,
            stage_overrides=mod_stages,
            format="markdown",
        )
        self.assertTrue(rich_md["has_deltas"])
        self.assertGreaterEqual(len(rich_md["rules_deltas"]), 3)
        self.assertGreaterEqual(len(rich_md["ai_deltas"]), 4)
        self.assertGreaterEqual(len(rich_md["kit_deltas"]), 1)
        self.assertEqual(len(rich_md["audio_deltas"]), 1)
        self.assertGreaterEqual(len(rich_md["stage_deltas"]), 3)
        self.assertIn("| Category | Setting | Classic 1990 Baseline | Active Preset |", rich_md["markdown"])
        self.assertIn("#B41428 / #FAF5DC", rich_md["markdown"])
        self.assertIn("kickoff_bgm", rich_md["markdown"])

        rich_txt = studio.format_preset_delta_summary(
            rules_config=mod_rules,
            team_lineup=mod_team,
            stage_ai_profile=mod_ai,
            audio_routes=mod_audio,
            stage_overrides=mod_stages,
            format="text",
        )
        self.assertEqual(rich_txt["formatted_report"], rich_txt["text"])
        self.assertIn("[AI TACTICS]", rich_txt["text"])

        # Release summary embeds Classic vs Rebirth Preset Delta section
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        rel = studio.generate_mod_release_summary_markdown(
            kit_dir,
            rules_config=mod_rules,
            team_lineup=mod_team,
            stage_ai_profile=mod_ai,
            audio_routes=mod_audio,
            stage_overrides=mod_stages,
            write=False,
        )
        self.assertIsNotNone(rel["preset_delta"])
        self.assertIn("## 8. Classic 1990 vs Active Preset Delta", rel["markdown"])
        self.assertIn("#B41428 / #FAF5DC", rel["markdown"])

        # 3. Draft snapshot arabic_review_cursor round-trip + backward compatibility
        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "cursor_ws"
            ws.mkdir()
            snap_res = studio.save_studio_draft_snapshot(
                ws,
                arabic_review_cursor={
                    "row_id": "ui_match_kickoff",
                    "category": "ui",
                    "status_filter": "needs_translation",
                    "search_query": "kickoff",
                },
                notes="Translator mid-review bookmark",
            )
            self.assertTrue(snap_res["ok"])
            self.assertEqual(snap_res["arabic_review_cursor"]["row_id"], "ui_match_kickoff")
            restored = studio.restore_studio_draft_snapshot(ws)
            self.assertEqual(
                restored["arabic_review_cursor"],
                {
                    "row_id": "ui_match_kickoff",
                    "category": "ui",
                    "status_filter": "needs_translation",
                    "search_query": "kickoff",
                },
            )
            # Older snapshot without arabic_review_cursor remains cleanly restorable
            snap_path = ws / studio.STUDIO_BACKUP_DIR_NAME / "draft_session.json"
            legacy_doc = json.loads(snap_path.read_text(encoding="utf-8"))
            legacy_doc.pop("arabic_review_cursor", None)
            snap_path.write_text(json.dumps(legacy_doc, indent=2), encoding="utf-8")
            restored_legacy = studio.restore_studio_draft_snapshot(ws)
            self.assertIsNone(restored_legacy["arabic_review_cursor"])

    def test_block87_arabic_glossary_audit_and_starter_mod_cloner(self):
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        clean = studio.audit_arabic_glossary_consistency(kit_dir)
        self.assertTrue(clean["ok"])
        self.assertTrue(clean["non_blocking"])
        self.assertEqual(clean["placeholder_count"], 0)
        self.assertEqual(clean["checked_actor_rows"], 63)
        self.assertEqual(clean["checked_review_rows"], 60)
        self.assertGreaterEqual(clean["checked_story_lines"], 2)
        for finding in clean["findings"]:
            self.assertEqual(finding["severity"], "warning")
            self.assertNotEqual(finding["code"], "LEFTOVER_PLACEHOLDER")

        with tempfile.TemporaryDirectory() as blank_tmp:
            blank_kit = Path(blank_tmp) / "blank_kit"
            shutil.copytree(kit_dir, blank_kit)
            blank_temp_human_dubs(blank_kit)
            blank_clean = studio.audit_arabic_glossary_consistency(blank_kit)
            self.assertTrue(blank_clean["ok"])
            self.assertEqual(blank_clean["warning_count"], 0, blank_clean.get("formatted_report"))

        # Synthetic glossary conflicts + leftover placeholders across layers (non-blocking)
        dub_rows = [
            {
                "type_id": "1",
                "role_hint": "captain",
                "english": "Tsubasa Oozora",
                "japanese": "大空翼",
                "current_arabic_default": "تسوباسا أوزورا",
                "human_arabic_dub": "ماجد كامل",
                "notes": "",
            },
            {
                "type_id": "3",
                "role_hint": "midfielder",
                "english": "Jun Misugi",
                "japanese": "三杉淳",
                "current_arabic_default": "جون ميسوغي",
                "human_arabic_dub": "مازن",
                "notes": "",
            },
            {
                "type_id": "25",
                "role_hint": "rival",
                "english": "Jun Misugi",
                "japanese": "三杉淳",
                "current_arabic_default": "جون ميسوغي",
                "human_arabic_dub": "",
                "notes": "",
            },
        ]
        rev_rows = [
            {
                "id": "move_drive_shot",
                "category": "special_move",
                "english": "Drive Shot",
                "japanese": "ドライブシュート",
                "current_arabic_draft": "التسديدة اللولبية",
                "human_approved_arabic_dub": "الضربة اللولبية",
                "notes": "",
            },
            {
                "id": "ui_placeholder_row",
                "category": "ui",
                "english": "Formation",
                "japanese": "フォーメーション",
                "current_arabic_draft": "التشكيلة",
                "human_approved_arabic_dub": "TODO: مراجعة [DRAFT]",
                "notes": "",
            },
        ]
        story_doc = {
            "entry_scene_id": "s1",
            "scenes": [
                {
                    "scene_id": "s1",
                    "lines": [
                        {
                            "speaker": {"en": "Tsubasa Ozora", "ar": "تسوباسا أوزورا", "ja": "大空翼"},
                            "body": {"en": "Use Drive Shot right now!", "ar": "سدد تسديدة سريعة الآن!", "ja": "ドライブシュートだ！"},
                        }
                    ],
                }
            ],
        }
        diag = studio.audit_arabic_glossary_consistency(
            dub_template_rows=dub_rows,
            review_rows=rev_rows,
            story_pack=story_doc,
        )
        self.assertTrue(diag["ok"])
        codes = {f["code"] for f in diag["findings"]}
        self.assertIn("INCONSISTENT_ACTOR_DUB", codes)
        self.assertIn("STORY_SPEAKER_GLOSSARY_MISMATCH", codes)
        self.assertIn("STORY_TERM_GLOSSARY_MISMATCH", codes)
        self.assertIn("LEFTOVER_PLACEHOLDER", codes)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # Refuses cloning inside examples/
            with self.assertRaises(studio.ValidationError):
                studio.clone_starter_mod_template(
                    kit_dir,
                    kit_dir.parent / "forbidden_clone_target",
                )

            # Non-empty folder blocked without overwrite=True
            non_empty = root / "non_empty"
            non_empty.mkdir()
            (non_empty / "existing.txt").write_text("keep", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.clone_starter_mod_template(kit_dir, non_empty, overwrite=False)

            # Clean clone normalizes manifest.json and validates via classic_mod_validator
            cloned = root / "al_majid_mod"
            res = studio.clone_starter_mod_template(
                kit_dir,
                cloned,
                pack_id="community.almajid.cup",
                name="Al-Majid Cup Mod",
                author="Studio Tester",
                version="1.2.3",
            )
            self.assertTrue(res["ok"])
            self.assertTrue(res["validator_report"]["valid"])
            self.assertEqual(res["pack_id"], "community.almajid.cup")
            self.assertEqual(res["name"], "Al-Majid Cup Mod")
            self.assertEqual(res["author"], "Studio Tester")
            self.assertEqual(res["version"], "1.2.3")
            mjson = json.loads((cloned / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(mjson["pack_id"], "community.almajid.cup")
            self.assertEqual(mjson["author"], "Studio Tester")
            self.assertEqual(mjson["version"], "1.2.3")

            # Pre-export readiness stays non-blocking when glossary advisories exist
            readiness = studio.build_pre_export_readiness_report(
                cloned,
                dub_template_rows=dub_rows,
                review_rows=rev_rows,
            )
            self.assertTrue(readiness["ready"])
            self.assertEqual(len(readiness["checks"]), 5)
            self.assertGreater(readiness["arabic_glossary"]["warning_count"], 0)

    def test_block89_export_audit_bundle_and_shortcut_reference(self):
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        # 1. Read-only audit bundle on starter mod-kit (no disk writes)
        ro = studio.build_export_audit_bundle(kit_dir, write=False)
        self.assertTrue(ro["ok"])
        self.assertTrue(ro["ready"])
        self.assertIsNone(ro["json_path"])
        self.assertIsNone(ro["markdown_path"])
        self.assertTrue(len(ro["mod_sha256"]) == 64)
        self.assertEqual(ro["bundle"]["kind"], "captain_export_audit_bundle")
        self.assertIn("## 1. Pre-Export Readiness", ro["markdown"])
        self.assertIn("## 5. Classic 1990 vs Active Preset Delta", ro["markdown"])

        # Refuses writing audit files into examples/
        with self.assertRaises(studio.ValidationError):
            studio.build_export_audit_bundle(kit_dir, output_dir=kit_dir, write=True)

        # 2. Cloned workspace audit bundle export writes JSON + Markdown deterministically
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "audit_bundle_ws"
            out_dir = root / "audit_out"
            studio.clone_starter_mod_template(
                kit_dir,
                ws,
                pack_id="studio.audit.test",
                name="Audit Bundle Test",
                version="1.0.5",
            )
            exported = studio.build_export_audit_bundle(
                ws,
                rules_config={"preset": "custom", "halftime_recovery_percent": 75},
                output_dir=out_dir,
                write=True,
            )
            self.assertTrue(exported["ok"])
            self.assertTrue(exported["preset_delta"]["has_deltas"])
            json_file = Path(exported["json_path"])
            md_file = Path(exported["markdown_path"])
            self.assertTrue(json_file.is_file())
            self.assertTrue(md_file.is_file())
            self.assertEqual(json_file.name, "EXPORT_AUDIT_REPORT.json")
            self.assertEqual(md_file.name, "EXPORT_AUDIT_REPORT.md")
            parsed = json.loads(json_file.read_text(encoding="utf-8"))
            self.assertEqual(parsed["schema_version"], 1)
            self.assertEqual(parsed["pack_id"], "studio.audit.test")
            self.assertEqual(parsed["mod_sha256"], exported["mod_sha256"])
            self.assertIn("Halftime Stamina Recovery (%)", md_file.read_text(encoding="utf-8"))
            self.assertIn("halftime_recovery_percent", json_file.read_text(encoding="utf-8"))

        # 3. Accessible keyboard shortcut & Arabic translator reference text
        md_ref = studio.studio_shortcut_reference_text("classic_creator_studio", format="markdown")
        txt_ref = studio.studio_shortcut_reference_text("rebirth_editor", format="text")
        self.assertTrue(md_ref["ok"])
        self.assertGreaterEqual(md_ref["count"], 15)
        for token in ("Ctrl+S", "Ctrl+E", "Ctrl+F", "Tab", "Arabic Review", "Live Preview", "F1"):
            self.assertIn(token, md_ref["markdown"])
            self.assertIn(token, txt_ref["text"])
        self.assertIn("Rebirth Editor", txt_ref["text"])

    def test_block91_arabic_row_reset_and_audio_pack_pcm_details(self):
        # 1. Revert moves/UI row and actor dub row back to human_pending preserving Japanese defaults
        move_rows = [
            {
                "id": "move_drive_shot",
                "category": "special_move",
                "english": "Drive Shot",
                "japanese": "ドライブシュート",
                "current_arabic_draft": "التسديدة اللولبية",
                "human_approved_arabic_dub": "الضربة السريعة المخصصة",
                "notes": "reviewer note",
            }
        ]
        rev_res = studio.reset_arabic_review_row_to_default(move_rows, "move_drive_shot")
        self.assertTrue(rev_res["found"])
        self.assertEqual(rev_res["status"], "human_pending")
        self.assertEqual(rev_res["previous_approved"], "الضربة السريعة المخصصة")
        self.assertEqual(rev_res["preserved_default"], "التسديدة اللولبية")
        self.assertEqual(rev_res["rows"][0]["human_approved_arabic_dub"], "")
        self.assertEqual(rev_res["rows"][0]["current_arabic_draft"], "التسديدة اللولبية")
        self.assertEqual(rev_res["rows"][0]["notes"], "reviewer note")
        # Original caller list not mutated in place
        self.assertEqual(move_rows[0]["human_approved_arabic_dub"], "الضربة السريعة المخصصة")

        dub_rows = [
            {
                "type_id": "1",
                "role_hint": "captain",
                "english": "Tsubasa Oozora",
                "japanese": "大空翼",
                "current_arabic_default": "تسوباسا أوزورا",
                "human_arabic_dub": "ماجد كامل",
                "notes": "",
            }
        ]
        dub_res = studio.reset_arabic_review_row_to_default(dub_rows, "1", clear_notes=True)
        self.assertTrue(dub_res["found"])
        self.assertEqual(dub_res["rows"][0]["human_arabic_dub"], "")
        self.assertEqual(dub_res["rows"][0]["current_arabic_default"], "تسوباسا أوزورا")

        miss = studio.reset_arabic_review_row_to_default(move_rows, "missing_id")
        self.assertFalse(miss["found"])

        # 2. Audio Pack PCM metadata summary on starter mod-kit + corrupt WAV isolation
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        pcm = studio.summarize_audio_pack_details(kit_dir)
        self.assertTrue(pcm["ok"])
        self.assertEqual(pcm["valid_wav_count"], 2)
        self.assertEqual(pcm["invalid_wav_count"], 0)
        self.assertGreater(pcm["total_duration_ms"], 0.0)
        self.assertGreater(pcm["total_wav_bytes"], 0)
        for slot in pcm["slots"]:
            self.assertIn(slot["channels"], (1, 2))
            self.assertGreaterEqual(slot["sample_rate"], 8000)
            self.assertIn(slot["bits_per_sample"], (8, 16))
            self.assertGreater(slot["duration_ms"], 0.0)

        fp = studio.inspect_exported_mod_footprint(kit_dir)
        self.assertIsNotNone(fp["audio_details"])
        self.assertEqual(fp["audio_details"]["valid_wav_count"], 2)

        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "corrupt_pcm_ws"
            studio.clone_starter_mod_template(kit_dir, ws, pack_id="pcm.corrupt.test", name="PCM Test")
            (ws / "audio_pack" / "whistle.wav").write_bytes(b"BAD_WAV_DATA")
            bad_pcm = studio.summarize_audio_pack_details(ws)
            self.assertFalse(bad_pcm["ok"])
            self.assertEqual(bad_pcm["invalid_wav_count"], 1)

    def test_block93_backup_pruner_and_campaign_cup_tier_filter(self):
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        with self.assertRaises(studio.ValidationError):
            studio.prune_studio_backups(kit_dir, keep_count=2)

        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "backup_ws"
            ws.mkdir()
            target_json = ws / "story_pack.json"
            for i in range(5):
                target_json.write_text(json.dumps({"rev": i, "pad": "x" * 20}), encoding="utf-8")
                studio.backup_studio_file(target_json)

            with self.assertRaises(studio.ValidationError):
                studio.prune_studio_backups(ws, keep_count=0)

            listed = studio.list_studio_backups(ws)
            self.assertEqual(len(listed), 5)

            dry = studio.prune_studio_backups(ws, keep_count=2, dry_run=True)
            self.assertTrue(dry["ok"])
            self.assertEqual(dry["kept_count"], 2)
            self.assertEqual(dry["removed_count"], 3)
            self.assertGreater(dry["freed_bytes"], 0)
            self.assertEqual(len(studio.list_studio_backups(ws)), 5)

            applied = studio.prune_studio_backups(ws, keep_count=2, dry_run=False)
            self.assertEqual(applied["kept_count"], 2)
            self.assertEqual(applied["removed_count"], 3)
            self.assertGreater(applied["freed_bytes"], 0)
            self.assertEqual(len(studio.list_studio_backups(ws)), 2)

        # Campaign Cup-Tier filter across all 5 canonical tiers
        sample_stages = [
            {"stage_id": 0, "opponent_team_id": 2},
            {"stage_id": 6, "opponent_team_id": 8},
            {"stage_id": 13, "opponent_team_id": 15},
            {"stage_id": 19, "opponent_team_id": 22},
            {"stage_id": 26, "opponent_team_id": 31},
        ]
        all_res = studio.filter_campaign_stages_by_tier(sample_stages, "All")
        self.assertEqual(all_res["matched_count"], 5)
        for tier_name, expected_sid in (
            ("Rio Cup", 0),
            ("High School", 6),
            ("Nationals", 13),
            ("Europe Tour", 19),
            ("World Youth", 26),
        ):
            tres = studio.filter_campaign_stages_by_tier(sample_stages, tier_name)
            self.assertEqual(tres["matched_count"], 1)
            self.assertEqual(tres["stages"][0]["stage_id"], expected_sid)
        with self.assertRaises(studio.ValidationError):
            studio.filter_campaign_stages_by_tier(sample_stages, "unknown_cup")

    def test_block95_portable_mod_zip_export_and_verifier(self):
        import zipfile

        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        with self.assertRaises(studio.ValidationError):
            studio.export_mod_pack_zip(kit_dir, kit_dir.parent / "forbidden_pack.zip")

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "zip_ws"
            studio.clone_starter_mod_template(
                kit_dir, ws, pack_id="studio.zip.test", name="Portable Zip Test", version="1.1.0"
            )
            out_zip = root / "portable_mod.zip"
            exp = studio.export_mod_pack_zip(
                ws, out_zip, rules_config={"preset": "custom", "halftime_recovery_percent": 80}
            )
            self.assertTrue(exp["ok"])
            self.assertTrue(out_zip.is_file())
            self.assertEqual(len(exp["sha256"]), 64)
            self.assertGreaterEqual(exp["entry_count"], 12)

            ver = studio.verify_mod_pack_zip(out_zip)
            self.assertTrue(ver["valid"], ver["formatted_report"])
            self.assertTrue(ver["has_export_audit"])
            self.assertTrue(ver["has_release_summary"])
            self.assertGreaterEqual(ver["verified_sha256sums"], 12)
            self.assertEqual(ver["sha256"], exp["sha256"])
            self.assertIn("EXPORT_AUDIT_REPORT.json", ver["entries"])
            self.assertIn("MOD_RELEASE_SUMMARY.md", ver["entries"])

            # Forbidden ROM/patch extension in source workspace rejected cleanly
            bad_ws = root / "bad_rom_ws"
            studio.clone_starter_mod_template(kit_dir, bad_ws, pack_id="bad.rom.zip", name="Bad ROM")
            (bad_ws / "illegal.ips").write_bytes(b"PATCH\x00")
            with self.assertRaises(studio.ValidationError):
                studio.export_mod_pack_zip(bad_ws, root / "should_fail.zip")

            # Corrupt zip rejected cleanly by verifier without crashing
            corrupt_zip = root / "corrupt.zip"
            corrupt_zip.write_bytes(b"NOT_A_VALID_ZIP_FILE")
            ver_corrupt = studio.verify_mod_pack_zip(corrupt_zip)
            self.assertFalse(ver_corrupt["valid"])
            self.assertTrue(bool(ver_corrupt["errors"]))

            # Zip Slip traversal rejected cleanly
            slip_zip = root / "slip.zip"
            with zipfile.ZipFile(slip_zip, "w") as zf:
                zf.writestr("../escape.txt", b"oops")
            ver_slip = studio.verify_mod_pack_zip(slip_zip)
            self.assertFalse(ver_slip["valid"])
            self.assertTrue(any("traversal" in e.lower() or "zip slip" in e.lower() for e in ver_slip["errors"]))

            # Forbidden .nes entry inside archive rejected cleanly
            nes_zip = root / "nes.zip"
            with zipfile.ZipFile(nes_zip, "w") as zf:
                zf.writestr("dump.nes", b"NES\x1a")
            ver_nes = studio.verify_mod_pack_zip(nes_zip)
            self.assertFalse(ver_nes["valid"])
            self.assertTrue(any(".nes" in e.lower() for e in ver_nes["errors"]))


class _MockSupervisoryRpcServer:
    """Thread-safe newline-framed JSON-RPC 2.0 loopback mock matching SupervisoryBridge."""

    def __init__(
        self,
        *,
        original_rules_locked: bool = True,
        include_profiler: bool = False,
        include_hot_reload: bool | None = None,
        include_wave_d: bool | None = None,
        supports_reload_mod_pack: bool = True,
        supports_event_trace: bool | None = None,
        supports_sprint3_wave_b: bool | None = None,
        reload_response: dict | None = None,
        reload_lockout_when_locked: bool = True,
    ):
        import socket
        import threading
        self.original_rules_locked = original_rules_locked
        self.include_profiler = include_profiler
        self.include_hot_reload = include_profiler if include_hot_reload is None else bool(include_hot_reload)
        self.include_wave_d = include_profiler if include_wave_d is None else bool(include_wave_d)
        self.supports_reload_mod_pack = supports_reload_mod_pack
        self.supports_event_trace = self.include_wave_d if supports_event_trace is None else bool(supports_event_trace)
        self.supports_sprint3_wave_b = self.include_wave_d if supports_sprint3_wave_b is None else bool(supports_sprint3_wave_b)
        self.reload_response = reload_response
        self.reload_lockout_when_locked = reload_lockout_when_locked
        self.hot_reload_generation = 2
        self.hot_reload_rollbacks = 1
        self.hot_reload_last_error = ""
        self.custom_shader_active = False
        self.custom_shader_path = ""
        self.custom_shader_rollbacks = 0
        self.custom_shader_last_error = ""
        self.sim_events_total = 7
        self.camera_override_active = False
        self.camera_zoom = 1.0
        self.camera_pan_x = 0.0
        self.camera_pan_y = 0.0
        self.ecs_point_lights = [
            {"entity_id": 100001, "attached_player_id": 10, "x": 128.0, "y": 112.0, "intensity": 1.25, "radius": 96.0, "active": True},
        ]
        self.ecs_spot_lights = [
            {"entity_id": 50020, "attached_player_id": None, "x": 24.0, "y": 96.0, "intensity": 1.4, "range": 220.0, "active": True},
        ]
        self.ecs_boss_auras = [
            {"entity_id": 60001, "attached_player_id": 10, "x": 128.0, "y": 112.0, "intensity": 1.0, "actor_id": 10, "tier": 2, "active": True},
        ]
        self.ecs_particle_count = 18
        self.emitter_profiles = [
            {
                "id": "gold_spark_burst",
                "emit_rate": 0.0,
                "burst_count": 24,
                "speed_min": 32.0,
                "speed_max": 96.0,
                "gravity": 28.0,
                "lifetime_frames": 30,
                "size_px": 2.4,
                "additive": True,
            },
            {
                "id": "goal_fountain_gold",
                "emit_rate": 16.0,
                "burst_count": 18,
                "speed_min": 40.0,
                "speed_max": 110.0,
                "gravity": 34.0,
                "lifetime_frames": 36,
                "size_px": 2.8,
                "additive": True,
            },
        ]
        self.pitch_zones = [
            {
                "id": "penalty_box_surge",
                "min_x": 196,
                "max_x": 248,
                "min_y": 64,
                "max_y": 176,
                "require_possession": True,
                "cooldown_frames": 60,
                "archetype": "floodlight_surge",
                "emitter_id": "goal_fountain_gold",
                "enabled": True,
            },
        ]
        self.received_requests: list[dict] = []
        self.mod_shaders = [
            {"name": "night_stadium_bloom", "path": "shaders/night_stadium_bloom.glsl", "valid": True, "error": ""},
            {"name": "retro_scanlines_vignette", "path": "shaders/retro_scanlines_vignette.glsl", "valid": True, "error": ""},
            {"name": "stadium_golden_hour", "path": "shaders/stadium_golden_hour.glsl", "valid": True, "error": ""},
        ]
        self.peak_lights = 4
        self.peak_particles = 48
        self.peak_shockwaves = 2
        self.peak_auras = 1
        self.total_events_dispatched = 12
        self.profiler_reset_active = False
        self.dry_run_passed_count = 0
        self.dry_run_rejected_count = 0
        self.pool_eviction_count = 0
        self.scratch_high_water_pct = 12.5
        self.match_arena_peak_bytes = 262144
        self.hot_reload_poll_count = 5
        self.hot_reload_reload_count = 1
        self.stage_cache = {
            "populated_stage_count": 3,
            "cache_hits": 2,
            "cache_misses": 1,
            "stage_switches": 1,
            "has_active_stage": True,
            "active_stage_id": 1,
        }
        self.shader_tuning = {"bloom_boost": 0.0, "vignette_strength": 0.0, "grade_warmth": 0.0}
        self.shader_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
        self.hd2d_camera = {
            "active": False,
            "pitch_tilt_deg": 0.0,
            "fov_deg": 45.0,
            "camera_height": 180.0,
            "dof_focal_distance": 180.0,
            "dof_strength": 0.0,
            "horizon_fog_density": 0.0,
            "ground_shadow_strength": 0.0,
            "shadow_softness": 0.0,
            "ambient_contrast": 1.0,
        }
        self.sprite_rim = {
            "intensity": 0.0,
            "thickness_px": 1.5,
            "r": 1.0,
            "g": 0.92,
            "b": 0.72,
            "angle_deg": 45.0,
        }
        self.dof_bloom = {
            "focal_y": 0.50,
            "focal_band": 1.00,
            "bloom_threshold": 0.78,
            "bloom_knee": 0.15,
        }
        self.color_grade = {
            "vignette_strength": 0.00,
            "shadow_tint_r": 1.00,
            "shadow_tint_g": 1.00,
            "shadow_tint_b": 1.00,
            "saturation": 1.00,
            "contrast": 1.00,
        }
        self.atmosphere = {
            "sky_horizon_mix": 0.00,
            "sun_shaft_intensity": 0.00,
            "sun_azimuth_deg": 45.0,
            "weather_sheen": 0.00,
        }
        self.hd2d_camera_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
        self.look_bundle_name = ""
        self.camera_track = {
            "active": False,
            "beat": "none",
            "custom": False,
            "loop": False,
            "current_frame": 0,
            "total_frames": 0,
            "keyframe_count": 0,
            "keyframes": [],
            "triggered_by_boss": False,
            "triggered_rule_id": "",
            "priority": 0,
            "blend_frames_total": 0,
            "blend_frames_remaining": 0,
        }
        self.boss_rules: list[dict] = []
        self.camera_track_triggers = 0
        self.camera_track_priority_skips = 0
        self.last_camera_track_beat = "none"
        self.last_camera_track_rule_id = "none"
        self.last_camera_track_priority = 0
        self.last_camera_track_blend_frames = 0
        self.replay_fx_hd2d_kfs: list[dict] = []
        self.ambient_rig_transitions = 2
        self.shader_morph_triggers = 4
        self.hd2d_camera_triggers = 3
        self.ambient_rig_override: str | None = None
        self.active_weather = "clear"
        self.render_layers = {
            "lights": True,
            "particles": True,
            "shockwaves": True,
            "weather": True,
            "custom_shader": True,
        }
        self.frame_index = 10
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self._sock.bind(("127.0.0.1", 0))
        self._sock.listen(4)
        self._sock.settimeout(0.2)
        self.port = self._sock.getsockname()[1]
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._serve, daemon=True)
        self._thread.start()

    def _fx_scene_digest(self) -> str:
        if self.original_rules_locked:
            return "cbf29ce484222325"
        import hashlib
        material = json.dumps(
            {
                "weather": self.active_weather,
                "render_layers": self.render_layers,
                "custom_shader": self.custom_shader_path if self.custom_shader_active else "",
                "shader_tuning": self.shader_tuning,
                "spots": self.ecs_spot_lights,
                "cam": [self.camera_override_active, self.camera_zoom, self.camera_pan_x, self.camera_pan_y],
                "ambient_rig": self._current_ambient_rig()["id"],
                "hd2d": self.hd2d_camera,
                "sprite_rim": self.sprite_rim,
                "dof_bloom": self.dof_bloom,
                "color_grade": self.color_grade,
                "atmosphere": self.atmosphere,
                "hd2d_preset": self._current_hd2d_preset_label(),
                "camera_track": self.camera_track,
                "boss_rules": self.boss_rules,
            },
            sort_keys=True,
        )
        return hashlib.sha1(material.encode("utf-8")).hexdigest()[:16]

    @staticmethod
    def _infer_hd2d_preset_label(cam: dict) -> str:
        for pname, spec in studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS.items():
            if all(
                abs(float(cam.get(k, spec[k])) - float(spec[k])) <= 1e-3
                for k in (
                    "pitch_tilt_deg",
                    "fov_deg",
                    "camera_height",
                    "dof_focal_distance",
                    "dof_strength",
                    "horizon_fog_density",
                    "ground_shadow_strength",
                    "shadow_softness",
                    "ambient_contrast",
                )
            ):
                return pname
        return "custom"

    def _current_hd2d_preset_label(self) -> str:
        if self.original_rules_locked:
            return "classic_flat"
        return self._infer_hd2d_preset_label(self.hd2d_camera)

    def _current_hd2d_shadow_count(self) -> int:
        if self.original_rules_locked:
            return 0
        if float(self.hd2d_camera.get("ground_shadow_strength", 0.0) or 0.0) <= 0.0001:
            return 0
        return 23

    @staticmethod
    def _serialize_dof_bloom(db: dict | None) -> dict:
        src = db if isinstance(db, dict) else {}
        fy = float(src.get("focal_y", 0.50) if "focal_y" in src else 0.50)
        fb = float(src.get("focal_band", 1.00) if "focal_band" in src else 1.00)
        bt = float(src.get("bloom_threshold", 0.78) if "bloom_threshold" in src else 0.78)
        bk = float(src.get("bloom_knee", 0.15) if "bloom_knee" in src else 0.15)
        active = (
            abs(fy - 0.50) > 1e-4
            or abs(fb - 1.00) > 1e-4
            or abs(bt - 0.78) > 1e-4
            or abs(bk - 0.15) > 1e-4
        )
        return {
            "active": active,
            "focal_y": fy,
            "focal_band": fb,
            "bloom_threshold": bt,
            "bloom_knee": bk,
        }

    @staticmethod
    def _serialize_color_grade(cg: dict | None) -> dict:
        src = cg if isinstance(cg, dict) else {}
        vig = float(src.get("vignette_strength", 0.00) if "vignette_strength" in src else 0.00)
        tr = float(src.get("shadow_tint_r", 1.00) if "shadow_tint_r" in src else 1.00)
        tg = float(src.get("shadow_tint_g", 1.00) if "shadow_tint_g" in src else 1.00)
        tb = float(src.get("shadow_tint_b", 1.00) if "shadow_tint_b" in src else 1.00)
        sat = float(src.get("saturation", 1.00) if "saturation" in src else 1.00)
        con = float(src.get("contrast", 1.00) if "contrast" in src else 1.00)
        active = (
            abs(vig - 0.00) > 1e-4
            or abs(tr - 1.00) > 1e-4
            or abs(tg - 1.00) > 1e-4
            or abs(tb - 1.00) > 1e-4
            or abs(sat - 1.00) > 1e-4
            or abs(con - 1.00) > 1e-4
        )
        return {
            "active": active,
            "vignette_strength": vig,
            "shadow_tint_r": tr,
            "shadow_tint_g": tg,
            "shadow_tint_b": tb,
            "saturation": sat,
            "contrast": con,
        }

    @staticmethod
    def _serialize_atmosphere(at: dict | None) -> dict:
        src = at if isinstance(at, dict) else {}
        sky = float(src.get("sky_horizon_mix", 0.00) if "sky_horizon_mix" in src else 0.00)
        shf = float(src.get("sun_shaft_intensity", 0.00) if "sun_shaft_intensity" in src else 0.00)
        az = float(src.get("sun_azimuth_deg", 45.0) if "sun_azimuth_deg" in src else 45.0)
        shn = float(src.get("weather_sheen", 0.00) if "weather_sheen" in src else 0.00)
        active = (
            abs(sky - 0.00) > 1e-4
            or abs(shf - 0.00) > 1e-4
            or abs(az - 45.0) > 1e-2
            or abs(shn - 0.00) > 1e-4
        )
        return {
            "active": active,
            "sky_horizon_mix": sky,
            "sun_shaft_intensity": shf,
            "sun_azimuth_deg": az,
            "weather_sheen": shn,
        }

    def _snapshot(self) -> dict:
        snap = {
            "frame_index": self.frame_index,
            "fps": 60.10,
            "match_phase": "player_control",
            "match_phase_id": 1,
            "match_clock": 118,
            "home_goals": 2,
            "away_goals": 1,
            "original_rules_locked": self.original_rules_locked,
            "active_backend": "software_reference",
            "active_shader": "crt_scanlines",
            "arenas": {
                "frame_scratch": {
                    "capacity_bytes": 65536,
                    "used_bytes": 4096,
                    "peak_bytes": 8192,
                    "allocation_count": 3,
                    "peak_allocation_count": 5,
                    "reset_count": self.frame_index,
                    "failed_allocations": 0,
                },
                "match_persistent": {
                    "capacity_bytes": 1048576,
                    "used_bytes": 262144,
                    "peak_bytes": 262144,
                    "allocation_count": 34,
                    "peak_allocation_count": 34,
                    "reset_count": 0,
                    "failed_allocations": 0,
                },
                "cached_stage_slices": 34,
            },
            "ecs": {
                "transforms": 24,
                "point_lights": 2,
                "spot_lights": 4,
                "emitters": 1,
                "particles": 48,
                "boss_auras": 1,
                "shockwave_rings": 2,
            },
        }
        if self.include_profiler:
            base = 4200.0 + float((self.frame_index % 7) * 250)
            snap["profiler"] = {
                "sim_us": 950.0,
                "ecs_us": 620.0,
                "render_us": base - 1870.0,
                "audio_us": 300.0,
                "frame_total_us": base,
                "frame_history_us": [4100.0, 4450.0, 4700.0, base],
                "avg_frame_us": 4450.0,
                "p95_frame_us": base,
            }
            if self.include_wave_d:
                snap["profiler"]["p99_frame_us"] = 0 if self.profiler_reset_active else int(base + 320.0)
                snap["profiler"]["within_60hz_budget_pct"] = 100.0 if self.profiler_reset_active else 99.4
                snap["profiler"]["min_frame_us"] = 0 if self.profiler_reset_active else 4100
                snap["profiler"]["max_frame_us"] = 0 if self.profiler_reset_active else int(base + 350.0)
        if self.include_hot_reload:
            snap["hot_reload"] = {
                "attached": True,
                "pack_id": "example.rebirth.showcase",
                "generation": self.hot_reload_generation,
                "rollback_count": self.hot_reload_rollbacks,
                "last_error": self.hot_reload_last_error,
                **({
                    "dry_run_passed_count": self.dry_run_passed_count,
                    "dry_run_rejected_count": self.dry_run_rejected_count,
                    "poll_count": self.hot_reload_poll_count,
                    "reload_count": self.hot_reload_reload_count,
                } if self.include_wave_d else {}),
            }
        if self.include_wave_d:
            snap["arena_telemetry"] = {
                "scratch_peak_bytes": 0 if self.profiler_reset_active else 8192,
                "scratch_capacity_bytes": 65536,
                "scratch_high_water_pct": 0.0 if (self.original_rules_locked or self.profiler_reset_active) else float(self.scratch_high_water_pct),
                "match_arena_used_bytes": 262144,
                "match_arena_capacity_bytes": 1048576,
                "match_arena_peak_bytes": 0 if (self.original_rules_locked or self.profiler_reset_active) else int(self.match_arena_peak_bytes),
                "overflow_count": 0,
                "frame_budget_overrun_count": 0,
                "peak_lights": 0 if self.original_rules_locked else self.peak_lights,
                "peak_particles": 0 if self.original_rules_locked else self.peak_particles,
                "peak_shockwaves": 0 if self.original_rules_locked else self.peak_shockwaves,
                "peak_auras": 0 if self.original_rules_locked else self.peak_auras,
                "total_events_dispatched": 0 if self.original_rules_locked else self.total_events_dispatched,
                "pool_eviction_count": 0 if self.original_rules_locked else self.pool_eviction_count,
                "fx_scene_digest": self._fx_scene_digest(),
            }
            snap["custom_shader"] = {
                "active": self.custom_shader_active,
                "path": self.custom_shader_path,
                "rollback_count": self.custom_shader_rollbacks,
                "validation_ok": not bool(self.custom_shader_last_error),
                "last_error": self.custom_shader_last_error,
            }
            snap["recent_sim_events"] = {
                "total_emitted": self.sim_events_total,
                "last_step_sequence": self.frame_index,
                "last_step_count": 2,
                "counts_by_kind": {
                    "ball_kick": 4,
                    "special_shot_launch": 2,
                    "goal_scored": 1,
                    "keeper_save_or_deflect": 0,
                    "tackle_duel_impact": 0,
                    "halftime_or_fulltime_whistle": 0,
                    "pk_shot_launch": 0,
                },
                "recent": [
                    {"kind": "ball_kick", "team_side": "home", "actor_id": 10, "step_sequence": self.frame_index - 1},
                    {"kind": "special_shot_launch", "team_side": "home", "actor_id": 10, "step_sequence": self.frame_index},
                ],
            }
            snap["script_hooks"] = {
                "rules_loaded": 6,
                "triggers_fired": 3,
                "last_triggered_archetype": "overdrive_aura",
                "last_event_kind": "special_shot_launch",
                "last_triggered_pitch_zone": "penalty_box_surge",
            }
            snap["rule_diagnostics"] = {
                "rule_fire_count": 0 if self.original_rules_locked else 3,
                "total_rule_fires": 0 if self.original_rules_locked else 3,
                "suppressed_cooldown_count": 0 if self.original_rules_locked else 2,
                "priority_preempt_count": 0 if self.original_rules_locked else 1,
                "zone_filtered_skips": 0 if self.original_rules_locked else 1,
                "last_fired_rule_id": "none" if self.original_rules_locked else "late_clutch_overdrive",
                "last_fired_rule_priority": 0 if self.original_rules_locked else 500,
                "last_triggered_zone_priority": 0 if self.original_rules_locked else 250,
                "ambient_rig_transitions": 0 if self.original_rules_locked else self.ambient_rig_transitions,
                "shader_morph_triggers": 0 if self.original_rules_locked else self.shader_morph_triggers,
                "hd2d_camera_triggers": 0 if self.original_rules_locked else self.hd2d_camera_triggers,
                "camera_track_triggers": 0 if self.original_rules_locked else self.camera_track_triggers,
                "camera_track_priority_skips": 0 if self.original_rules_locked else self.camera_track_priority_skips,
                "last_camera_track_beat": "none" if self.original_rules_locked else self.last_camera_track_beat,
                "last_camera_track_rule_id": "none" if self.original_rules_locked else self.last_camera_track_rule_id,
                "last_camera_track_priority": 0 if self.original_rules_locked else self.last_camera_track_priority,
                "last_camera_track_blend_frames": 0 if self.original_rules_locked else self.last_camera_track_blend_frames,
            }
            snap["weather_blend_pct"] = 0.0 if self.original_rules_locked else 85.0
            snap["tension_scalar"] = 1.0 if self.original_rules_locked else 1.24
            snap["render_layers"] = (
                {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True}
                if self.original_rules_locked
                else dict(self.render_layers)
            )
            snap["stage_cache"] = dict(self.stage_cache)
            snap["shader_morph"] = (
                {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                if self.original_rules_locked
                else dict(self.shader_morph)
            )
            snap["ambient_rig"] = self._current_ambient_rig()
            snap["hd2d_camera"] = (
                {
                    "active": False,
                    "pitch_tilt_deg": 0.0,
                    "fov_deg": 45.0,
                    "camera_height": 180.0,
                    "dof_focal_distance": 180.0,
                    "dof_strength": 0.0,
                    "horizon_fog_density": 0.0,
                    "ground_shadow_strength": 0.0,
                    "shadow_softness": 0.0,
                    "ambient_contrast": 1.0,
                }
                if self.original_rules_locked
                else dict(self.hd2d_camera)
            )
            snap["hd2d_camera_preset"] = self._current_hd2d_preset_label()
            snap["hd2d_shadow_count"] = self._current_hd2d_shadow_count()
            snap["look_bundle_name"] = "classic_flat" if self.original_rules_locked else (self.look_bundle_name or self._current_hd2d_preset_label())
            snap["sprite_rim"] = (
                {"intensity": 0.0, "thickness_px": 1.5, "r": 1.0, "g": 0.92, "b": 0.72, "angle_deg": 45.0}
                if self.original_rules_locked
                else dict(self.sprite_rim)
            )
            snap["dof_bloom"] = self._serialize_dof_bloom(None if self.original_rules_locked else self.dof_bloom)
            snap["color_grade"] = self._serialize_color_grade(None if self.original_rules_locked else self.color_grade)
            snap["atmosphere"] = self._serialize_atmosphere(None if self.original_rules_locked else self.atmosphere)
            snap["hd2d_camera_morph"] = (
                {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                if self.original_rules_locked
                else dict(self.hd2d_camera_morph)
            )
            snap["camera_track"] = self._current_camera_track_payload()
        return snap

    def _current_camera_track_payload(self) -> dict:
        if self.original_rules_locked:
            return {
                "active": False,
                "beat": "none",
                "custom": False,
                "loop": False,
                "current_frame": 0,
                "total_frames": 0,
                "keyframe_count": 0,
                "keyframes": [],
                "triggered_by_boss": False,
                "triggered_rule_id": "",
                "priority": 0,
                "blend_frames_total": 0,
                "blend_frames_remaining": 0,
            }
        return copy.deepcopy(self.camera_track)

    def _current_ambient_rig(self) -> dict:
        if not self.original_rules_locked and self.ambient_rig_override:
            return self._ambient_rig_by_name(self.ambient_rig_override)
        return self._ambient_rig_for_weather("clear" if self.original_rules_locked else self.active_weather)

    @staticmethod
    def _ambient_rig_by_name(rig_id: str) -> dict:
        rid = str(rig_id or "daylight")
        if rid == "floodlight_night":
            return {
                "id": "floodlight_night",
                "floodlight_count": 4,
                "ambient_r": 0.48,
                "ambient_g": 0.54,
                "ambient_b": 0.76,
                "ambient_intensity": 0.72,
                "floodlight_scalar": 1.35,
                "desaturate": 0.04,
                "vignette_boost": 0.34,
            }
        if rid == "sunset_amber":
            return {
                "id": "sunset_amber",
                "floodlight_count": 2,
                "ambient_r": 1.18,
                "ambient_g": 0.78,
                "ambient_b": 0.56,
                "ambient_intensity": 0.86,
                "floodlight_scalar": 1.10,
                "desaturate": 0.05,
                "vignette_boost": 0.28,
            }
        if rid == "overcast_fog":
            return {
                "id": "overcast_fog",
                "floodlight_count": 0,
                "ambient_r": 0.78,
                "ambient_g": 0.84,
                "ambient_b": 0.88,
                "ambient_intensity": 0.75,
                "floodlight_scalar": 0.95,
                "desaturate": 0.22,
                "vignette_boost": 0.24,
            }
        return {
            "id": "daylight",
            "floodlight_count": 0,
            "ambient_r": 1.0,
            "ambient_g": 1.0,
            "ambient_b": 1.0,
            "ambient_intensity": 1.0,
            "floodlight_scalar": 0.85,
            "desaturate": 0.0,
            "vignette_boost": 0.0,
        }

    @classmethod
    def _ambient_rig_for_weather(cls, weather_kind: str) -> dict:
        w = str(weather_kind or "clear")
        if w in ("dusk_floodlights", "night_championship", "golden_overdrive"):
            return cls._ambient_rig_by_name("floodlight_night")
        if w == "dusk_sunset":
            return cls._ambient_rig_by_name("sunset_amber")
        if w in ("stadium_rain", "stadium_snow", "fog_derby"):
            return cls._ambient_rig_by_name("overcast_fog")
        return cls._ambient_rig_by_name("daylight")

    def _serve(self):
        import socket
        while not self._stop.is_set():
            try:
                conn, _ = self._sock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            with conn:
                conn.settimeout(0.2)
                buf = ""
                subscribed = False
                while not self._stop.is_set():
                    try:
                        chunk = conn.recv(4096)
                    except socket.timeout:
                        if subscribed:
                            self.frame_index += 1
                            note = {"jsonrpc": "2.0", "method": "telemetry.frame", "params": self._snapshot()}
                            try:
                                conn.sendall((json.dumps(note) + "\n").encode("utf-8"))
                            except OSError:
                                break
                        continue
                    except OSError:
                        break
                    if not chunk:
                        break
                    buf += chunk.decode("utf-8", errors="replace")
                    while "\n" in buf:
                        line, buf = buf.split("\n", 1)
                        line = line.strip()
                        if not line:
                            continue
                        req = json.loads(line)
                        self.received_requests.append(req)
                        rid = req.get("id")
                        method = req.get("method")
                        params = req.get("params") or {}
                        if method == "ping":
                            resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                "pong": True,
                                "protocol_version": 1,
                                "original_rules_locked": self.original_rules_locked,
                            }}
                        elif method == "get_telemetry":
                            resp = {"jsonrpc": "2.0", "id": rid, "result": self._snapshot()}
                        elif method == "get_event_trace":
                            if not self.supports_event_trace:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                since_seq = int(params.get("since_sequence", 0) or 0)
                                has_since = "since_sequence" in params and params["since_sequence"] is not None
                                all_events = [
                                    {
                                        "sequence": i + 1,
                                        "kind": "special_shot_launch" if (i % 3 == 0) else "ball_kick",
                                        "norm_x": 0.25 + 0.03 * i,
                                        "norm_y": 0.50,
                                        "intensity": 0.65 + 0.02 * i,
                                        "team_side": "home",
                                        "actor_id": 10,
                                    }
                                    for i in range(16)
                                ]
                                filtered = [
                                    ev for ev in all_events
                                    if (not has_since) or ev["sequence"] > since_seq
                                ]
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "since_sequence": since_seq,
                                    "total_emitted": len(all_events),
                                    "returned_count": len(filtered),
                                    "events": filtered,
                                    "script_hooks": {
                                        "rules_loaded": 6,
                                        "triggers_fired": 3,
                                        "last_triggered_archetype": "overdrive_aura",
                                        "last_event_kind": "special_shot_launch",
                                        "last_triggered_pitch_zone": "penalty_box_surge",
                                    },
                                    **({
                                        "rule_diagnostics": {
                                            "rule_fire_count": 0 if self.original_rules_locked else 3,
                                            "total_rule_fires": 0 if self.original_rules_locked else 3,
                                            "suppressed_cooldown_count": 0 if self.original_rules_locked else 2,
                                            "priority_preempt_count": 0 if self.original_rules_locked else 1,
                                            "zone_filtered_skips": 0 if self.original_rules_locked else 1,
                                            "last_fired_rule_id": "none" if self.original_rules_locked else "late_clutch_overdrive",
                                            "last_fired_rule_priority": 0 if self.original_rules_locked else 500,
                                            "last_triggered_zone_priority": 0 if self.original_rules_locked else 250,
                                            "ambient_rig_transitions": 0 if self.original_rules_locked else self.ambient_rig_transitions,
                                            "shader_morph_triggers": 0 if self.original_rules_locked else self.shader_morph_triggers,
                                            "hd2d_camera_triggers": 0 if self.original_rules_locked else self.hd2d_camera_triggers,
                                            "per_rule_fires": [0] * 6 if self.original_rules_locked else [1, 1, 0, 0, 0, 1],
                                        }
                                    } if self.include_wave_d else {}),
                                }}
                        elif method == "get_foundation_manifest":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "scratch_capacity_bytes": 65536,
                                    "match_arena_capacity_bytes": 1048576,
                                    "max_point_lights": 32,
                                    "max_spot_lights": 16,
                                    "max_particles": 1024,
                                    "max_boss_event_rules": 16,
                                    "max_lighting_keyframes": 8,
                                    "supported_weather": ["clear", "stadium_rain", "dusk_floodlights", "golden_overdrive", "stadium_snow", "dusk_sunset", "night_championship", "fog_derby"],
                                    **({
                                        "available_weather_presets": ["clear", "stadium_rain", "dusk_floodlights", "golden_overdrive", "stadium_snow", "dusk_sunset", "night_championship", "fog_derby"],
                                        "available_render_layer_presets": ["full", "lights_only", "clean_fx", "particles_only"],
                                        "replay_fx_capacity": 128,
                                        "rule_count": 8,
                                        "required_zone_rule_count": 1,
                                        "pool_caps": {
                                            "point_lights": 32,
                                            "spot_lights": 16,
                                            "particles": 1024,
                                            "shockwaves": 64,
                                            "auras": 32,
                                            "emitters": 16,
                                            "trigger_zones": 16,
                                            "boss_rules": 16,
                                        },
                                        "sandbox_shader_uniforms": ["u_time_sec", "u_ball_uv", "u_camera_shake", "u_boss_intensity"],
                                    } if self.include_wave_d else {}),
                                    "supported_archetypes": ["none", "overdrive_aura", "floodlight_surge", "keeper_iron_wall", "tactical_freeze", "halftime_hype", "comeback_spark"],
                                    "supported_shader_uniforms": ["u_time_sec", "u_ball_uv", "u_camera_shake", "u_boss_intensity"],
                                    "supported_event_kinds": ["ball_kick", "special_shot_launch", "goal_scored", "keeper_save_or_deflect", "tackle_duel_impact", "halftime_or_fulltime_whistle", "pk_shot_launch"],
                                }}
                        elif method == "get_ecs_entity_summary":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif isinstance(params, dict) and params:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                    "code": -32602,
                                    "message": "get_ecs_entity_summary does not accept parameters",
                                }}
                            else:
                                active_pl = 0 if self.original_rules_locked else len(self.ecs_point_lights)
                                active_sl = 0 if self.original_rules_locked else len(self.ecs_spot_lights)
                                pt_cnt = 0 if self.original_rules_locked else self.ecs_particle_count
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ecs_attached": True,
                                    "original_rules_locked": self.original_rules_locked,
                                    "light_slots": {
                                        "active_point_lights": active_pl,
                                        "max_point_lights": 16,
                                        "active_spot_lights": active_sl,
                                        "max_spot_lights": 8,
                                        "point_occupancy_pct": round(100.0 * active_pl / 16.0, 2),
                                        "spot_occupancy_pct": round(100.0 * active_sl / 8.0, 2),
                                        "point_slots": [] if self.original_rules_locked else [
                                            {"entity_id": pl["entity_id"], "attached_player_id": None, "intensity": pl.get("intensity", 1.0)}
                                            for pl in self.ecs_point_lights
                                        ],
                                        "spot_slots": [] if self.original_rules_locked else [
                                            {"entity_id": sl["entity_id"], "attached_player_id": None, "intensity": sl.get("intensity", 1.0)}
                                            for sl in self.ecs_spot_lights
                                        ],
                                    },
                                    "emitters": {
                                        "total_emitters": 0 if self.original_rules_locked else 2,
                                        "active_emitters": 0 if self.original_rules_locked else 2,
                                        "player_attached_count": 0 if self.original_rules_locked else 1,
                                        "unbound_count": 0 if self.original_rules_locked else 1,
                                        "attached_player_ids": [] if self.original_rules_locked else [10],
                                    },
                                    "occupancy_pct": {
                                        "particles": 0.0 if self.original_rules_locked else round(100.0 * pt_cnt / 1024.0, 2),
                                        "shockwaves": 0.0 if self.original_rules_locked else 1.56,
                                        "auras": 0.0 if self.original_rules_locked else round(100.0 * len(self.ecs_boss_auras) / 32.0, 2),
                                        "point_lights": round(100.0 * active_pl / 16.0, 2),
                                        "spot_lights": round(100.0 * active_sl / 8.0, 2),
                                    },
                                    "counts": {
                                        "transforms": 24,
                                        "particles": pt_cnt,
                                        "shockwaves": 0 if self.original_rules_locked else 1,
                                        "auras": 0 if self.original_rules_locked else len(self.ecs_boss_auras),
                                        "emitters": 0 if self.original_rules_locked else 2,
                                    },
                                    "render_layers": (
                                        {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True}
                                        if self.original_rules_locked
                                        else dict(self.render_layers)
                                    ),
                                    "fx_scene_digest": self._fx_scene_digest(),
                                    **({
                                        "custom_glsl_active": False if self.original_rules_locked else bool(self.custom_shader_active),
                                        "weather_preset_id": 0 if self.original_rules_locked else (
                                            ["clear", "stadium_rain", "dusk_floodlights", "golden_overdrive", "stadium_snow", "dusk_sunset", "night_championship", "fog_derby"].index(self.active_weather)
                                            if self.active_weather in ("clear", "stadium_rain", "dusk_floodlights", "golden_overdrive", "stadium_snow", "dusk_sunset", "night_championship", "fog_derby")
                                            else 0
                                        ),
                                        "camera_zoom": 1.0 if self.original_rules_locked else float(self.camera_zoom),
                                        "shader_uniforms": (
                                            {"bloom_boost": 0.0, "vignette_strength": 0.0, "grade_warmth": 0.0}
                                            if self.original_rules_locked
                                            else dict(self.shader_tuning)
                                        ),
                                        "shader_morph": (
                                            {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                            if self.original_rules_locked
                                            else dict(self.shader_morph)
                                        ),
                                        "ambient_rig": self._current_ambient_rig(),
                                        "hd2d_camera": (
                                            {
                                                "active": False,
                                                "pitch_tilt_deg": 0.0,
                                                "fov_deg": 45.0,
                                                "camera_height": 180.0,
                                                "dof_focal_distance": 180.0,
                                                "dof_strength": 0.0,
                                                "horizon_fog_density": 0.0,
                                                "ground_shadow_strength": 0.0,
                                                "shadow_softness": 0.0,
                                                "ambient_contrast": 1.0,
                                            }
                                            if self.original_rules_locked
                                            else dict(self.hd2d_camera)
                                        ),
                                        "hd2d_camera_preset": self._current_hd2d_preset_label(),
                                        "hd2d_shadow_count": self._current_hd2d_shadow_count(),
                                        "look_bundle_name": "classic_flat" if self.original_rules_locked else (self.look_bundle_name or self._current_hd2d_preset_label()),
                                        "sprite_rim": (
                                            {"intensity": 0.0, "thickness_px": 1.5, "r": 1.0, "g": 0.92, "b": 0.72, "angle_deg": 45.0}
                                            if self.original_rules_locked
                                            else dict(self.sprite_rim)
                                        ),
                                        "dof_bloom": self._serialize_dof_bloom(None if self.original_rules_locked else self.dof_bloom),
                                        "color_grade": self._serialize_color_grade(None if self.original_rules_locked else self.color_grade),
                                        "atmosphere": self._serialize_atmosphere(None if self.original_rules_locked else self.atmosphere),
                                        "hd2d_camera_morph": (
                                            {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                            if self.original_rules_locked
                                            else dict(self.hd2d_camera_morph)
                                        ),
                                        "camera_track": self._current_camera_track_payload(),
                                        "stage_cache": dict(self.stage_cache),
                                        "hot_reload": {
                                            "attached": True,
                                            "pack_id": "example.rebirth.showcase",
                                            "generation": self.hot_reload_generation,
                                            "rollback_count": self.hot_reload_rollbacks,
                                            "dry_run_passed_count": self.dry_run_passed_count,
                                            "dry_run_rejected_count": self.dry_run_rejected_count,
                                            "poll_count": self.hot_reload_poll_count,
                                            "reload_count": self.hot_reload_reload_count,
                                            "last_error": self.hot_reload_last_error,
                                        },
                                        "rule_diagnostics": {
                                            "rule_fire_count": 0 if self.original_rules_locked else 3,
                                            "total_rule_fires": 0 if self.original_rules_locked else 3,
                                            "suppressed_cooldown_count": 0 if self.original_rules_locked else 2,
                                            "priority_preempt_count": 0 if self.original_rules_locked else 1,
                                            "zone_filtered_skips": 0 if self.original_rules_locked else 1,
                                            "last_fired_rule_id": "none" if self.original_rules_locked else "late_clutch_overdrive",
                                            "last_fired_rule_priority": 0 if self.original_rules_locked else 500,
                                            "last_triggered_zone_priority": 0 if self.original_rules_locked else 250,
                                            "ambient_rig_transitions": 0 if self.original_rules_locked else self.ambient_rig_transitions,
                                            "shader_morph_triggers": 0 if self.original_rules_locked else self.shader_morph_triggers,
                                            "hd2d_camera_triggers": 0 if self.original_rules_locked else self.hd2d_camera_triggers,
                                            "camera_track_triggers": 0 if self.original_rules_locked else self.camera_track_triggers,
                                            "camera_track_priority_skips": 0 if self.original_rules_locked else self.camera_track_priority_skips,
                                            "last_camera_track_beat": "none" if self.original_rules_locked else self.last_camera_track_beat,
                                            "last_camera_track_rule_id": "none" if self.original_rules_locked else self.last_camera_track_rule_id,
                                            "last_camera_track_priority": 0 if self.original_rules_locked else self.last_camera_track_priority,
                                            "last_camera_track_blend_frames": 0 if self.original_rules_locked else self.last_camera_track_blend_frames,
                                        },
                                    } if self.include_wave_d else {}),
                                }}
                        elif method == "get_replay_fx_keyframes":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                since_seq = int(params.get("since_sequence", 0) or 0)
                                has_since = "since_sequence" in params and params["since_sequence"] is not None
                                all_kfs = [
                                    {
                                        "step_sequence": (i + 1) * 10,
                                        "period_progress_pct": 12.5 * (i + 1),
                                        "weather": "stadium_snow" if i >= 2 else "clear",
                                        "boss_archetype": "overdrive_aura" if (i % 2 == 0) else "none",
                                        "wind_x": 18.0 if i >= 2 else 0.0,
                                        "camera_trauma": 0.45 if (i % 2 == 0) else 0.0,
                                        "ball_x": 128.0 + 6.0 * i,
                                        "ball_y": 112.0,
                                        "custom_glsl_active": bool(i >= 1),
                                        "reasons": ["boss_moment"] if (i % 2 == 0) else ["weather_change"],
                                    }
                                    for i in range(4)
                                ] + [
                                    {**k, "step_sequence": k.get("sequence", 50)}
                                    for k in self.replay_fx_hd2d_kfs
                                ]
                                filtered_kfs = [
                                    kf for kf in all_kfs
                                    if (not has_since) or kf["step_sequence"] > since_seq
                                ]
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "since_sequence": since_seq,
                                    "total_recorded": len(all_kfs),
                                    "returned_count": len(filtered_kfs),
                                    "keyframes": filtered_kfs,
                                }}
                        elif method == "inspect_ecs_entities":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ecs_attached": True,
                                    "original_rules_locked": self.original_rules_locked,
                                    "point_lights": list(self.ecs_point_lights),
                                    "spot_lights": list(self.ecs_spot_lights),
                                    "boss_auras": list(self.ecs_boss_auras),
                                    "shockwave_count": 1,
                                    "particle_count": self.ecs_particle_count,
                                    "camera_override_active": self.camera_override_active,
                                    "camera_override": {
                                        "zoom": self.camera_zoom,
                                        "pan_x": self.camera_pan_x,
                                        "pan_y": self.camera_pan_y,
                                    },
                                }}
                        elif method == "get_active_shader_uniforms":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif self.original_rules_locked:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ecs_attached": True,
                                    "u_time_sec": round(self.frame_index / 60.0, 4),
                                    "u_ball_uv": [0.5, 0.5],
                                    "u_camera_shake": [0.0, 0.0],
                                    "u_boss_intensity": 0.0,
                                    "chromatic_pulse": 0.0,
                                    "contrast_boost": 0.0,
                                    "lighting_schedule_progress_pct": 0.0,
                                    "active_emitter_count": 0,
                                    **({"tension_scalar": 1.0, "u_bloom_boost": 0.0, "u_vignette_strength": 0.0, "u_grade_warmth": 0.0} if self.include_wave_d else {}),
                                }}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ecs_attached": True,
                                    "u_time_sec": round(self.frame_index / 60.0, 4),
                                    "u_ball_uv": [0.64, 0.42],
                                    "u_camera_shake": [1.5, -0.5],
                                    "u_boss_intensity": 0.85,
                                    "chromatic_pulse": 0.35,
                                    "contrast_boost": 0.18,
                                    "lighting_schedule_progress_pct": 52.0,
                                    "active_emitter_count": 2,
                                    **({
                                        "tension_scalar": 1.24,
                                        "u_bloom_boost": self.shader_tuning["bloom_boost"],
                                        "u_vignette_strength": self.shader_tuning["vignette_strength"],
                                        "u_grade_warmth": self.shader_tuning["grade_warmth"],
                                    } if self.include_wave_d else {}),
                                }}
                        elif method == "list_emitter_profiles":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ecs_attached": True,
                                    "count": len(self.emitter_profiles),
                                    "profiles": list(self.emitter_profiles),
                                }}
                        elif method == "list_pitch_zones":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "dispatcher_attached": True,
                                    "count": len(self.pitch_zones),
                                    "zones": list(self.pitch_zones),
                                }}
                        elif method == "export_fx_scene_json":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                cur_rig = self._current_ambient_rig()
                                cur_morph = (
                                    {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                    if self.original_rules_locked
                                    else dict(self.shader_morph)
                                )
                                cur_hd2d = (
                                    {
                                        "active": False,
                                        "pitch_tilt_deg": 0.0,
                                        "fov_deg": 45.0,
                                        "camera_height": 180.0,
                                        "dof_focal_distance": 180.0,
                                        "dof_strength": 0.0,
                                        "horizon_fog_density": 0.0,
                                        "ground_shadow_strength": 0.0,
                                    }
                                    if self.original_rules_locked
                                    else dict(self.hd2d_camera)
                                )
                                cur_hd2d_morph = (
                                    {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                    if self.original_rules_locked
                                    else dict(self.hd2d_camera_morph)
                                )
                                cur_hd2d_preset = self._current_hd2d_preset_label()
                                cur_rim = (
                                    {"intensity": 0.0, "thickness_px": 1.5, "r": 1.0, "g": 0.92, "b": 0.72, "angle_deg": 45.0}
                                    if self.original_rules_locked
                                    else dict(self.sprite_rim)
                                )
                                cur_db = self._serialize_dof_bloom(None if self.original_rules_locked else self.dof_bloom)
                                cur_cg = self._serialize_color_grade(None if self.original_rules_locked else self.color_grade)
                                cur_at = self._serialize_atmosphere(None if self.original_rules_locked else self.atmosphere)
                                cur_bundle_name = "classic_flat" if self.original_rules_locked else (self.look_bundle_name or cur_hd2d_preset)
                                cur_look_bundle = {
                                    "name": cur_bundle_name,
                                    "hd2d_camera_preset": cur_hd2d_preset,
                                    "hd2d_camera": cur_hd2d,
                                    "dof_bloom": cur_db,
                                    "color_grade": cur_cg,
                                    "atmosphere": cur_at,
                                    "sprite_rim": cur_rim,
                                    "env_lighting": {
                                        "ambient_rig": str(cur_rig.get("id") or "daylight"),
                                        "ambient_r": 1.0,
                                        "ambient_g": 1.0,
                                        "ambient_b": 1.0,
                                    },
                                }
                                cur_ct = self._current_camera_track_payload()
                                cur_rules = [] if self.original_rules_locked else copy.deepcopy(self.boss_rules)
                                payload = json.dumps({
                                    "schema_version": 1,
                                    "rules": cur_rules,
                                    "lighting_schedule": [],
                                    "particle_emitters": list(self.emitter_profiles),
                                    "pitch_zones": list(self.pitch_zones),
                                    "weather": {"kind": self.active_weather, "intensity": 0.0 if self.original_rules_locked or self.active_weather == "clear" else 0.85},
                                    "environment": {"ambient_r": 1.0, "ambient_g": 1.0, "ambient_b": 1.0, "ambient_intensity": 1.0},
                                    "shader_uniforms": dict(self.shader_tuning),
                                    "ambient_rig": cur_rig,
                                    "shader_morph": cur_morph,
                                    "hd2d_camera": cur_hd2d,
                                    "hd2d_camera_preset": cur_hd2d_preset,
                                    "hd2d_camera_morph": cur_hd2d_morph,
                                    "sprite_rim": cur_rim,
                                    "dof_bloom": cur_db,
                                    "color_grade": cur_cg,
                                    "atmosphere": cur_at,
                                    "camera_track": cur_ct,
                                    "hd2d_look_bundle": cur_look_bundle,
                                })
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "schema_version": 1,
                                    "dispatcher_attached": True,
                                    "ecs_attached": True,
                                    "ambient_rig": cur_rig,
                                    "shader_morph": cur_morph,
                                    "hd2d_camera": cur_hd2d,
                                    "hd2d_camera_preset": cur_hd2d_preset,
                                    "hd2d_camera_morph": cur_hd2d_morph,
                                    "sprite_rim": cur_rim,
                                    "dof_bloom": cur_db,
                                    "color_grade": cur_cg,
                                    "atmosphere": cur_at,
                                    "camera_track": cur_ct,
                                    "hd2d_look_bundle": cur_look_bundle,
                                    "json": payload,
                                }}
                        elif method in ("export_replay_fx_json", "export_replay_fx"):
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            else:
                                allowed_rfx_keys = {"since_sequence", "limit", "min_frame", "max_frame", "kind"}
                                bad_rfx_err = ""
                                if not isinstance(params, dict):
                                    bad_rfx_err = f"{method} params must be an object"
                                else:
                                    extra_keys = set(params.keys()) - allowed_rfx_keys
                                    if extra_keys:
                                        bad_rfx_err = f"Unknown {method} parameter(s): {sorted(extra_keys)}"
                                since_seq = None
                                limit_val = None
                                min_f = None
                                max_f = None
                                kind_val = None
                                if not bad_rfx_err and "since_sequence" in params and params["since_sequence"] is not None:
                                    sv = params["since_sequence"]
                                    if isinstance(sv, bool) or not isinstance(sv, int) or sv < 0:
                                        bad_rfx_err = "since_sequence must be a non-negative integer"
                                    else:
                                        since_seq = int(sv)
                                if not bad_rfx_err and "limit" in params and params["limit"] is not None:
                                    lv = params["limit"]
                                    if isinstance(lv, bool) or not isinstance(lv, int) or not (1 <= lv <= 128):
                                        bad_rfx_err = "limit must be an integer in 1..128"
                                    else:
                                        limit_val = int(lv)
                                if not bad_rfx_err and "min_frame" in params and params["min_frame"] is not None:
                                    mfv = params["min_frame"]
                                    if isinstance(mfv, bool) or not isinstance(mfv, int) or mfv < 0:
                                        bad_rfx_err = "min_frame must be an unsigned integer"
                                    else:
                                        min_f = int(mfv)
                                if not bad_rfx_err and "max_frame" in params and params["max_frame"] is not None:
                                    mxv = params["max_frame"]
                                    if isinstance(mxv, bool) or not isinstance(mxv, int) or mxv < 0:
                                        bad_rfx_err = "max_frame must be an unsigned integer"
                                    else:
                                        max_f = int(mxv)
                                if not bad_rfx_err and min_f is not None and max_f is not None and min_f > max_f:
                                    bad_rfx_err = "min_frame cannot exceed max_frame"
                                if not bad_rfx_err and "kind" in params and params["kind"] is not None:
                                    kv = params["kind"]
                                    if not isinstance(kv, str) or kv not in ("all", "weather_change", "boss_moment", "custom_glsl_reload", "hd2d_camera_change", "major_sim_event"):
                                        bad_rfx_err = f"Unsupported kind: {kv}"
                                    elif kv != "all":
                                        kind_val = kv
                                if bad_rfx_err:
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                        "code": -32602,
                                        "message": bad_rfx_err,
                                    }}
                                else:
                                    all_kfs = [
                                        {
                                            "sequence": (i + 1) * 10,
                                            "period_progress_pct": 12.5 * (i + 1),
                                            "weather": "stadium_snow" if i >= 2 else "clear",
                                            "boss_archetype": "overdrive_aura" if (i % 2 == 0) else "none",
                                            "wind_x": 18.0 if i >= 2 else 0.0,
                                            "camera_trauma": 0.45 if (i % 2 == 0) else 0.0,
                                            "ball_x": 128.0 + 6.0 * i,
                                            "ball_y": 112.0,
                                            "custom_glsl_active": bool(i >= 1),
                                            "reasons": ["boss_moment"] if (i % 2 == 0) else ["weather_change"],
                                        }
                                        for i in range(4)
                                    ] + list(self.replay_fx_hd2d_kfs)
                                    kfs = [
                                        kf for kf in all_kfs
                                        if (since_seq is None or kf["sequence"] > since_seq)
                                        and (min_f is None or kf["sequence"] >= min_f)
                                        and (max_f is None or kf["sequence"] <= max_f)
                                        and (kind_val is None or kind_val in kf["reasons"])
                                    ]
                                    if limit_val is not None:
                                        kfs = kfs[:limit_val]
                                    payload = json.dumps({
                                        "schema_version": 1,
                                        "keyframe_count": len(kfs),
                                        "keyframes": kfs,
                                    })
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                        "schema_version": 1,
                                        "recorder_attached": True,
                                        "keyframe_count": len(kfs),
                                        "total_buffered": len(all_kfs),
                                        "replay_fx_capacity": 128,
                                        "json": payload,
                                    }}
                        elif method == "list_mod_shaders":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif isinstance(params, dict) and params:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                    "code": -32602,
                                    "message": "list_mod_shaders does not accept parameters",
                                }}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "mod_pack_active": True,
                                    "shaders": list(self.mod_shaders),
                                }}
                        elif method == "import_fx_scene_json":
                            if not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                self.dry_run_rejected_count += 1
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "import_fx_scene_json dry_run must be a boolean"}}
                            elif self.original_rules_locked:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                    "code": -32001,
                                    "message": "Locked out in Classic Original gameplay rules mode",
                                }}
                            else:
                                raw = params.get("json")
                                is_dry_run = bool(params.get("dry_run", False))
                                invalid_reason = ""
                                doc = None
                                unknown_keys = set(params.keys()) - {"json", "dry_run"}
                                if unknown_keys or not isinstance(raw, str) or not (1 <= len(raw.encode("utf-8")) <= 65536):
                                    invalid_reason = "Expected params.json string (1..65536 bytes)"
                                else:
                                    try:
                                        doc = json.loads(raw)
                                    except Exception as exc:
                                        invalid_reason = f"Malformed JSON: {exc}"
                                if not invalid_reason and not isinstance(doc, dict):
                                    invalid_reason = "Expected JSON object"
                                if not invalid_reason and "schema_version" in doc and doc.get("schema_version") != 1:
                                    invalid_reason = "Unsupported schema_version"
                                if not invalid_reason:
                                    for list_key in ("rules", "lighting_schedule", "particle_emitters", "pitch_zones"):
                                        if list_key in doc and not isinstance(doc.get(list_key), list):
                                            invalid_reason = f"'{list_key}' must be an array"
                                            break
                                if not invalid_reason and isinstance(doc.get("rules"), list):
                                    if len(doc["rules"]) > studio.SUPERVISORY_BOSS_RULE_MAX_COUNT:
                                        invalid_reason = f"boss_events.json exceeds kMaxBossEventRules ({studio.SUPERVISORY_BOSS_RULE_MAX_COUNT}) limit"
                                    else:
                                        for r_entry in doc["rules"]:
                                            if not isinstance(r_entry, dict):
                                                invalid_reason = "boss_events.json rule entry must be an object"
                                                break
                                            ctb = r_entry.get("camera_track_beat")
                                            if ctb is not None and ctb not in studio.SUPERVISORY_HD2D_CAMERA_TRACK_BEATS:
                                                invalid_reason = "boss_events.json rule camera_track_beat invalid"
                                                break
                                            ctp = r_entry.get("camera_track_priority")
                                            if ctp is not None and (isinstance(ctp, bool) or not isinstance(ctp, int) or not (-1000 <= ctp <= 1000)):
                                                invalid_reason = "boss_events.json rule camera_track_priority must be integer in -1000..1000"
                                                break
                                            ctbl = r_entry.get("camera_track_blend_frames")
                                            if ctbl is not None and (isinstance(ctbl, bool) or not isinstance(ctbl, int) or not (0 <= ctbl <= 300)):
                                                invalid_reason = "boss_events.json rule camera_track_blend_frames must be integer in 0..300"
                                                break
                                imp_preset_hd = None
                                imp_bundle_spec = None
                                imp_bundle_name_override = None
                                if not invalid_reason and "hd2d_camera_preset" in doc and doc.get("hd2d_camera_preset") is not None:
                                    hp_imp = doc.get("hd2d_camera_preset")
                                    if not isinstance(hp_imp, str):
                                        invalid_reason = "boss_events.json hd2d_camera_preset must be a preset string"
                                    elif hp_imp != "custom" and hp_imp not in studio.SUPERVISORY_HD2D_CAMERA_PRESETS:
                                        invalid_reason = f"boss_events.json unknown hd2d_camera_preset: {hp_imp}"
                                    elif hp_imp in studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS:
                                        imp_preset_hd = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[hp_imp])
                                lb_doc = (
                                    doc.get("hd2d_look_bundle")
                                    if (not invalid_reason and isinstance(doc, dict) and isinstance(doc.get("hd2d_look_bundle"), dict))
                                    else None
                                )
                                if not invalid_reason and lb_doc is not None:
                                    lb_p = lb_doc.get("preset")
                                    lb_n = lb_doc.get("name")
                                    if lb_n is not None:
                                        if not isinstance(lb_n, str) or not lb_n or len(lb_n) >= 48:
                                            invalid_reason = "boss_events.json invalid hd2d_look_bundle.name"
                                        else:
                                            imp_bundle_name_override = lb_n
                                    if not invalid_reason and lb_p is not None:
                                        if not isinstance(lb_p, str):
                                            invalid_reason = "boss_events.json hd2d_look_bundle.preset must be a string"
                                        elif lb_p in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS:
                                            if isinstance(lb_n, str) and lb_n in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS and lb_n != lb_p:
                                                invalid_reason = "boss_events.json conflicting hd2d_look_bundle.name and hd2d_look_bundle.preset"
                                            else:
                                                imp_bundle_spec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[lb_p]
                                                imp_bundle_name_override = "" if lb_p == "classic_flat" else lb_p
                                        elif lb_p not in studio.SUPERVISORY_HD2D_CAMERA_PRESETS:
                                            invalid_reason = f"boss_events.json hd2d_look_bundle unknown preset: {lb_p}"
                                        else:
                                            imp_preset_hd = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[lb_p])
                                    if not invalid_reason and imp_bundle_spec is None and isinstance(lb_n, str) and lb_n in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS:
                                        imp_bundle_spec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[lb_n]
                                        imp_bundle_name_override = "" if lb_n == "classic_flat" else lb_n
                                if invalid_reason:
                                    if is_dry_run:
                                        self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": invalid_reason}}
                                elif is_dry_run:
                                    self.dry_run_passed_count += 1
                                    doc_zones = [dict(z) for z in (doc.get("pitch_zones") or []) if isinstance(z, dict)] if isinstance(doc.get("pitch_zones"), list) else self.pitch_zones
                                    doc_emitters = [dict(e) for e in (doc.get("particle_emitters") or []) if isinstance(e, dict)] if isinstance(doc.get("particle_emitters"), list) else self.emitter_profiles
                                    lights_cnt = len(self.ecs_point_lights) + len(self.ecs_spot_lights)
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                        "ok": True,
                                        "accepted": False,
                                        "dry_run": True,
                                        "rules_count": len(doc.get("rules") or []),
                                        "pitch_zones_count": len(doc_zones),
                                        "emitters_count": len(doc_emitters),
                                        "keyframes_count": len(doc.get("lighting_schedule") or []),
                                        "would_apply_lights": lights_cnt,
                                        "lights_count": lights_cnt,
                                        "shader_valid": True,
                                    }}
                                else:
                                    if isinstance(doc.get("rules"), list):
                                        self.boss_rules = [copy.deepcopy(r) for r in doc["rules"] if isinstance(r, dict)]
                                    if isinstance(doc.get("pitch_zones"), list):
                                        self.pitch_zones = [dict(z) for z in doc["pitch_zones"] if isinstance(z, dict)]
                                    if isinstance(doc.get("particle_emitters"), list):
                                        self.emitter_profiles = [dict(e) for e in doc["particle_emitters"] if isinstance(e, dict)]
                                    if isinstance(doc.get("hd2d_camera"), dict):
                                        next_imp_hd = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS["classic_flat"])
                                        for hk in ("pitch_tilt_deg", "fov_deg", "camera_height", "dof_focal_distance", "dof_strength", "horizon_fog_density", "ground_shadow_strength", "shadow_softness", "ambient_contrast"):
                                            if hk in doc["hd2d_camera"]:
                                                next_imp_hd[hk] = float(doc["hd2d_camera"][hk])
                                        next_imp_hd["active"] = any(
                                            next_imp_hd[k] > 0.0 for k in ("pitch_tilt_deg", "dof_strength", "horizon_fog_density", "ground_shadow_strength")
                                        )
                                        self.hd2d_camera = next_imp_hd
                                    elif imp_bundle_spec is not None:
                                        self.hd2d_camera = dict(imp_bundle_spec["hd2d_camera"])
                                    elif imp_preset_hd is not None:
                                        self.hd2d_camera = imp_preset_hd
                                    if isinstance(doc.get("sprite_rim"), dict):
                                        self.sprite_rim = {
                                            "intensity": float(doc["sprite_rim"].get("intensity", 0.0)),
                                            "thickness_px": float(doc["sprite_rim"].get("thickness_px", 1.5)),
                                            "r": float(doc["sprite_rim"].get("r", 1.0)),
                                            "g": float(doc["sprite_rim"].get("g", 0.92)),
                                            "b": float(doc["sprite_rim"].get("b", 0.72)),
                                            "angle_deg": float(doc["sprite_rim"].get("angle_deg", 45.0)),
                                        }
                                    elif imp_bundle_spec is not None:
                                        self.sprite_rim = dict(imp_bundle_spec["sprite_rim"])
                                    else:
                                        self.sprite_rim = {"intensity": 0.0, "thickness_px": 1.5, "r": 1.0, "g": 0.92, "b": 0.72, "angle_deg": 45.0}
                                    imp_db = doc.get("dof_bloom") if isinstance(doc.get("dof_bloom"), dict) else (
                                        (doc.get("hd2d_look_bundle") or {}).get("dof_bloom")
                                        if isinstance(doc.get("hd2d_look_bundle"), dict)
                                        and isinstance((doc.get("hd2d_look_bundle") or {}).get("dof_bloom"), dict)
                                        else None
                                    )
                                    if isinstance(imp_db, dict):
                                        self.dof_bloom = {
                                            "focal_y": float(imp_db.get("focal_y", 0.50)),
                                            "focal_band": float(imp_db.get("focal_band", 1.00)),
                                            "bloom_threshold": float(imp_db.get("bloom_threshold", 0.78)),
                                            "bloom_knee": float(imp_db.get("bloom_knee", 0.15)),
                                        }
                                    elif imp_bundle_spec is not None:
                                        self.dof_bloom = dict(imp_bundle_spec["dof_bloom"])
                                    else:
                                        self.dof_bloom = {"focal_y": 0.50, "focal_band": 1.00, "bloom_threshold": 0.78, "bloom_knee": 0.15}
                                    imp_cg = doc.get("color_grade") if isinstance(doc.get("color_grade"), dict) else (
                                        (doc.get("hd2d_look_bundle") or {}).get("color_grade")
                                        if isinstance(doc.get("hd2d_look_bundle"), dict)
                                        and isinstance((doc.get("hd2d_look_bundle") or {}).get("color_grade"), dict)
                                        else None
                                    )
                                    if isinstance(imp_cg, dict):
                                        self.color_grade = {
                                            "vignette_strength": float(imp_cg.get("vignette_strength", 0.00)),
                                            "shadow_tint_r": float(imp_cg.get("shadow_tint_r", 1.00)),
                                            "shadow_tint_g": float(imp_cg.get("shadow_tint_g", 1.00)),
                                            "shadow_tint_b": float(imp_cg.get("shadow_tint_b", 1.00)),
                                            "saturation": float(imp_cg.get("saturation", 1.00)),
                                            "contrast": float(imp_cg.get("contrast", 1.00)),
                                        }
                                    elif imp_bundle_spec is not None:
                                        self.color_grade = dict(imp_bundle_spec["color_grade"])
                                    else:
                                        self.color_grade = {"vignette_strength": 0.00, "shadow_tint_r": 1.00, "shadow_tint_g": 1.00, "shadow_tint_b": 1.00, "saturation": 1.00, "contrast": 1.00}
                                    imp_at = doc.get("atmosphere") if isinstance(doc.get("atmosphere"), dict) else (
                                        (doc.get("hd2d_look_bundle") or {}).get("atmosphere")
                                        if isinstance(doc.get("hd2d_look_bundle"), dict)
                                        and isinstance((doc.get("hd2d_look_bundle") or {}).get("atmosphere"), dict)
                                        else None
                                    )
                                    if isinstance(imp_at, dict):
                                        self.atmosphere = {
                                            "sky_horizon_mix": float(imp_at.get("sky_horizon_mix", 0.00)),
                                            "sun_shaft_intensity": float(imp_at.get("sun_shaft_intensity", 0.00)),
                                            "sun_azimuth_deg": float(imp_at.get("sun_azimuth_deg", 45.0)),
                                            "weather_sheen": float(imp_at.get("weather_sheen", 0.00)),
                                        }
                                    elif imp_bundle_spec is not None:
                                        self.atmosphere = dict(imp_bundle_spec["atmosphere"])
                                    else:
                                        self.atmosphere = {"sky_horizon_mix": 0.00, "sun_shaft_intensity": 0.00, "sun_azimuth_deg": 45.0, "weather_sheen": 0.00}
                                    if imp_bundle_name_override is not None:
                                        self.look_bundle_name = imp_bundle_name_override
                                    elif imp_preset_hd is not None:
                                        self.look_bundle_name = ""
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                        "accepted": True,
                                        "rules_count": len(doc.get("rules") or []),
                                        "pitch_zones_count": len(self.pitch_zones),
                                        "emitters_count": len(self.emitter_profiles),
                                        "keyframes_count": len(doc.get("lighting_schedule") or []),
                                    }}
                        elif method == "diff_fx_scene":
                            if not self.include_wave_d:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif not isinstance(params, dict) or (set(params.keys()) - {"scene_json", "json"}) or ("scene_json" in params and "json" in params):
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "Invalid diff_fx_scene parameters"}}
                            else:
                                import hashlib
                                raw_sc = params.get("scene_json", params.get("json"))
                                bad_sc = ""
                                doc_sc = None
                                if not isinstance(raw_sc, str) or not raw_sc.strip() or len(raw_sc.encode("utf-8")) > 65536:
                                    bad_sc = "diff_fx_scene requires non-empty scene_json <= 64 KiB"
                                else:
                                    try:
                                        doc_sc = json.loads(raw_sc)
                                    except Exception as exc:
                                        bad_sc = f"Malformed JSON: {exc}"
                                if not bad_sc and not isinstance(doc_sc, dict):
                                    bad_sc = "Expected JSON object"
                                if not bad_sc:
                                    cs_node = doc_sc.get("custom_shader") if isinstance(doc_sc.get("custom_shader"), dict) else {}
                                    src_txt = str(cs_node.get("source") or "")
                                    if src_txt and ("while" in src_txt or "#include" in src_txt):
                                        bad_sc = "Forbidden sandbox GLSL construct in scene custom_shader"
                                if bad_sc:
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": bad_sc}}
                                else:
                                    w_node = doc_sc.get("weather")
                                    if "weather" in doc_sc and not isinstance(w_node, dict):
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "boss_events.json weather must be an object"}}
                                    else:
                                        cand_weather = str((w_node or {}).get("kind") or "clear")
                                        cand_zones = [dict(z) for z in (doc_sc.get("pitch_zones") or []) if isinstance(z, dict)]
                                        cand_emitters = [dict(e) for e in (doc_sc.get("particle_emitters") or []) if isinstance(e, dict)]
                                        cand_rules = [dict(r) for r in (doc_sc.get("rules") or []) if isinstance(r, dict)]
                                        cand_rl = doc_sc.get("render_layers") if isinstance(doc_sc.get("render_layers"), dict) else self.render_layers
                                        cand_su_raw = doc_sc.get("shader_uniforms") if isinstance(doc_sc.get("shader_uniforms"), dict) else self.shader_tuning
                                        cand_su = {k: cand_su_raw[k] for k in ("bloom_boost", "vignette_strength", "grade_warmth") if k in cand_su_raw}
                                        if len(cand_su) < 3:
                                            cand_su = {**self.shader_tuning, **cand_su}
                                        live_w = "clear" if self.original_rules_locked else self.active_weather
                                        live_z = [] if self.original_rules_locked else self.pitch_zones
                                        live_e = [] if self.original_rules_locked else self.emitter_profiles
                                        live_rl = {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True} if self.original_rules_locked else self.render_layers
                                        live_su = {"bloom_boost": 0.0, "vignette_strength": 0.0, "grade_warmth": 0.0} if self.original_rules_locked else self.shader_tuning
                                        live_rig = self._current_ambient_rig()
                                        live_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0} if self.original_rules_locked else dict(self.shader_morph)
                                        cand_rig = live_rig
                                        rig_err = ""
                                        if "ambient_rig" in doc_sc and doc_sc["ambient_rig"] is not None:
                                            ar_v = doc_sc["ambient_rig"]
                                            if isinstance(ar_v, str):
                                                if ar_v not in studio.SUPERVISORY_AMBIENT_RIG_PRESETS:
                                                    rig_err = f"Unknown ambient_rig preset: {ar_v}"
                                                else:
                                                    cand_rig = self._ambient_rig_by_name(ar_v)
                                            elif isinstance(ar_v, dict):
                                                ar_id = str(ar_v.get("id") or "")
                                                if ar_id not in studio.SUPERVISORY_AMBIENT_RIG_PRESETS:
                                                    rig_err = f"Unknown ambient_rig id: {ar_id}"
                                                else:
                                                    cand_rig = self._ambient_rig_by_name(ar_id)
                                            else:
                                                rig_err = "ambient_rig must be string or object"
                                        elif w_node is not None and str((w_node or {}).get("kind") or "clear") != live_w:
                                            cand_rig = self._ambient_rig_for_weather(cand_weather)
                                        cand_morph = live_morph if ("shader_morph" not in doc_sc and "morph_frames" not in cand_su_raw) else {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                        if not rig_err and isinstance(doc_sc.get("shader_morph"), dict):
                                            sm_v = doc_sc["shader_morph"]
                                            rem_v = int(sm_v.get("remaining_frames", 0) or 0)
                                            tot_v = int(sm_v.get("total_frames", 0) or 0)
                                            if not (0 <= rem_v <= 300) or not (0 <= tot_v <= 300):
                                                rig_err = "shader_morph frames out of range 0..300"
                                            else:
                                                cand_morph = {
                                                    "active": bool(sm_v.get("active", False)),
                                                    "remaining_frames": rem_v,
                                                    "total_frames": tot_v,
                                                    "progress_pct": float(sm_v.get("progress_pct", 0.0) or 0.0),
                                                }
                                        elif not rig_err and "morph_frames" in cand_su_raw:
                                            mf_s = cand_su_raw["morph_frames"]
                                            if isinstance(mf_s, bool) or not isinstance(mf_s, int) or not (0 <= mf_s <= 300):
                                                rig_err = "shader_uniforms.morph_frames out of range 0..300"
                                            elif mf_s > 0:
                                                cand_morph = {
                                                    "active": True,
                                                    "remaining_frames": mf_s,
                                                    "total_frames": mf_s,
                                                    "progress_pct": 0.0,
                                                }
                                        live_hd2d = (
                                            {
                                                "active": False,
                                                "pitch_tilt_deg": 0.0,
                                                "fov_deg": 45.0,
                                                "camera_height": 180.0,
                                                "dof_focal_distance": 180.0,
                                                "dof_strength": 0.0,
                                                "horizon_fog_density": 0.0,
                                                "ground_shadow_strength": 0.0,
                                            }
                                            if self.original_rules_locked
                                            else dict(self.hd2d_camera)
                                        )
                                        live_hd2d_morph = (
                                            {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                            if self.original_rules_locked
                                            else dict(self.hd2d_camera_morph)
                                        )
                                        cand_hd2d = dict(live_hd2d)
                                        live_hd2d_preset = self._current_hd2d_preset_label()
                                        cand_hd2d_preset = live_hd2d_preset
                                        cand_hd2d_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                        diff_bundle_spec = None
                                        diff_bundle_name_cand = None
                                        lb_sc = doc_sc.get("hd2d_look_bundle") if isinstance(doc_sc.get("hd2d_look_bundle"), dict) else None
                                        if not rig_err and lb_sc is not None:
                                            lb_sp = lb_sc.get("preset")
                                            lb_sn = lb_sc.get("name")
                                            if isinstance(lb_sn, str) and lb_sn:
                                                diff_bundle_name_cand = lb_sn
                                            if lb_sp is not None:
                                                if not isinstance(lb_sp, str) or lb_sp not in studio.SUPERVISORY_HD2D_ALL_PRESETS:
                                                    rig_err = f"boss_events.json hd2d_look_bundle unknown preset: {lb_sp}"
                                                elif lb_sp in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS:
                                                    diff_bundle_spec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[lb_sp]
                                                    cand_hd2d = dict(diff_bundle_spec["hd2d_camera"])
                                                    cand_hd2d_preset = str(diff_bundle_spec["camera_preset"])
                                                    diff_bundle_name_cand = diff_bundle_name_cand or lb_sp
                                                else:
                                                    cand_hd2d_preset = lb_sp
                                                    cand_hd2d = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[lb_sp])
                                            elif isinstance(lb_sn, str) and lb_sn in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS:
                                                diff_bundle_spec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[lb_sn]
                                                cand_hd2d = dict(diff_bundle_spec["hd2d_camera"])
                                                cand_hd2d_preset = str(diff_bundle_spec["camera_preset"])
                                        if not rig_err and "hd2d_camera_preset" in doc_sc and doc_sc["hd2d_camera_preset"] is not None:
                                            hp_sc = doc_sc["hd2d_camera_preset"]
                                            if not isinstance(hp_sc, str):
                                                rig_err = "boss_events.json hd2d_camera_preset must be a preset string"
                                            elif hp_sc == "custom":
                                                cand_hd2d_preset = "custom"
                                            elif hp_sc not in studio.SUPERVISORY_HD2D_CAMERA_PRESETS:
                                                rig_err = f"boss_events.json unknown hd2d_camera_preset: {hp_sc}"
                                            else:
                                                cand_hd2d_preset = hp_sc
                                                cand_hd2d = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[hp_sc])
                                        if not rig_err and "hd2d_camera" in doc_sc and doc_sc["hd2d_camera"] is not None:
                                            hc_v = doc_sc["hd2d_camera"]
                                            hc_bounds = {
                                                "pitch_tilt_deg": (0.0, 45.0),
                                                "fov_deg": (20.0, 75.0),
                                                "camera_height": (60.0, 400.0),
                                                "dof_focal_distance": (50.0, 500.0),
                                                "dof_strength": (0.0, 1.0),
                                                "horizon_fog_density": (0.0, 1.0),
                                                "ground_shadow_strength": (0.0, 1.0),
                                                "shadow_softness": (0.0, 1.0),
                                                "ambient_contrast": (0.5, 1.5),
                                            }
                                            if not isinstance(hc_v, dict) or not hc_v:
                                                rig_err = "boss_events.json hd2d_camera must be a non-empty object"
                                            else:
                                                bad_hc = set(hc_v.keys()) - (set(hc_bounds.keys()) | {"active", "morph_frames"})
                                                if bad_hc:
                                                    rig_err = f"Unknown field in boss_events.json hd2d_camera: {sorted(bad_hc)[0]}"
                                                else:
                                                    cand_hd2d = {
                                                        "active": False,
                                                        "pitch_tilt_deg": 0.0,
                                                        "fov_deg": 45.0,
                                                        "camera_height": 180.0,
                                                        "dof_focal_distance": 180.0,
                                                        "dof_strength": 0.0,
                                                        "horizon_fog_density": 0.0,
                                                        "ground_shadow_strength": 0.0,
                                                        "shadow_softness": 0.0,
                                                        "ambient_contrast": 1.0,
                                                    }
                                                    for hk, (hlo, hhi) in hc_bounds.items():
                                                        if hk in hc_v:
                                                            hv = hc_v[hk]
                                                            if isinstance(hv, bool) or not isinstance(hv, (int, float)) or not (hlo <= float(hv) <= hhi):
                                                                rig_err = f"boss_events.json hd2d_camera {hk} out of range"
                                                                break
                                                            cand_hd2d[hk] = float(hv)
                                                    if not rig_err and "morph_frames" in hc_v:
                                                        hmf_s = hc_v["morph_frames"]
                                                        if isinstance(hmf_s, bool) or not isinstance(hmf_s, int) or not (0 <= hmf_s <= 300):
                                                            rig_err = "boss_events.json hd2d_camera morph_frames out of range 0..300"
                                                        elif hmf_s > 0:
                                                            cand_hd2d_morph = {
                                                                "active": True,
                                                                "remaining_frames": int(hmf_s),
                                                                "total_frames": int(hmf_s),
                                                                "progress_pct": 0.0,
                                                            }
                                                    cand_hd2d["active"] = (
                                                        cand_hd2d["pitch_tilt_deg"] > 0.0
                                                        or cand_hd2d["dof_strength"] > 0.0
                                                        or cand_hd2d["horizon_fog_density"] > 0.0
                                                        or cand_hd2d["ground_shadow_strength"] > 0.0
                                                    )
                                                    cand_hd2d_preset = self._infer_hd2d_preset_label(cand_hd2d)
                                        if not rig_err and "hd2d_camera_morph" in doc_sc and doc_sc["hd2d_camera_morph"] is not None:
                                            hm_v = doc_sc["hd2d_camera_morph"]
                                            if not isinstance(hm_v, dict):
                                                rig_err = "hd2d_camera_morph must be an object"
                                            else:
                                                rem_h = int(hm_v.get("remaining_frames", 0) or 0)
                                                tot_h = int(hm_v.get("total_frames", 0) or 0)
                                                if not (0 <= rem_h <= 300) or not (0 <= tot_h <= 300):
                                                    rig_err = "hd2d_camera_morph frames out of range 0..300"
                                                else:
                                                    cand_hd2d_morph = {
                                                        "active": bool(hm_v.get("active", False)),
                                                        "remaining_frames": rem_h,
                                                        "total_frames": tot_h,
                                                        "progress_pct": float(hm_v.get("progress_pct", 0.0) or 0.0),
                                                    }
                                        if rig_err:
                                            resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": rig_err}}
                                            conn.sendall((json.dumps(resp) + "\n").encode("utf-8"))
                                            continue
                                        live_d = self._fx_scene_digest()
                                        live_rim = {"intensity": 0.0, "thickness_px": 1.5, "r": 1.0, "g": 0.92, "b": 0.72, "angle_deg": 45.0} if self.original_rules_locked else dict(self.sprite_rim)
                                        cand_rim = dict(diff_bundle_spec["sprite_rim"]) if diff_bundle_spec is not None else dict(live_rim)
                                        if "sprite_rim" in doc_sc and isinstance(doc_sc["sprite_rim"], dict):
                                            sr_sc = doc_sc["sprite_rim"]
                                            cand_rim = {
                                                "intensity": float(sr_sc.get("intensity", 0.0)),
                                                "thickness_px": float(sr_sc.get("thickness_px", 1.5)),
                                                "r": float(sr_sc.get("r", 1.0)),
                                                "g": float(sr_sc.get("g", 0.92)),
                                                "b": float(sr_sc.get("b", 0.72)),
                                                "angle_deg": float(sr_sc.get("angle_deg", 45.0)),
                                            }
                                        live_db = self._serialize_dof_bloom(None if self.original_rules_locked else self.dof_bloom)
                                        cand_db = self._serialize_dof_bloom(diff_bundle_spec["dof_bloom"]) if diff_bundle_spec is not None else dict(live_db)
                                        db_src = doc_sc.get("dof_bloom") if isinstance(doc_sc.get("dof_bloom"), dict) else (
                                            (doc_sc.get("hd2d_look_bundle") or {}).get("dof_bloom")
                                            if isinstance(doc_sc.get("hd2d_look_bundle"), dict)
                                            and isinstance((doc_sc.get("hd2d_look_bundle") or {}).get("dof_bloom"), dict)
                                            else None
                                        )
                                        if isinstance(db_src, dict):
                                            cand_db = self._serialize_dof_bloom({
                                                "focal_y": float(db_src.get("focal_y", 0.50)),
                                                "focal_band": float(db_src.get("focal_band", 1.00)),
                                                "bloom_threshold": float(db_src.get("bloom_threshold", 0.78)),
                                                "bloom_knee": float(db_src.get("bloom_knee", 0.15)),
                                            })
                                        live_cg = self._serialize_color_grade(None if self.original_rules_locked else self.color_grade)
                                        cand_cg = self._serialize_color_grade(diff_bundle_spec["color_grade"]) if diff_bundle_spec is not None else dict(live_cg)
                                        cg_src = doc_sc.get("color_grade") if isinstance(doc_sc.get("color_grade"), dict) else (
                                            (doc_sc.get("hd2d_look_bundle") or {}).get("color_grade")
                                            if isinstance(doc_sc.get("hd2d_look_bundle"), dict)
                                            and isinstance((doc_sc.get("hd2d_look_bundle") or {}).get("color_grade"), dict)
                                            else None
                                        )
                                        if isinstance(cg_src, dict):
                                            cand_cg = self._serialize_color_grade(cg_src)
                                        live_at = self._serialize_atmosphere(None if self.original_rules_locked else self.atmosphere)
                                        cand_at = self._serialize_atmosphere(diff_bundle_spec["atmosphere"]) if diff_bundle_spec is not None else dict(live_at)
                                        at_src = doc_sc.get("atmosphere") if isinstance(doc_sc.get("atmosphere"), dict) else (
                                            (doc_sc.get("hd2d_look_bundle") or {}).get("atmosphere")
                                            if isinstance(doc_sc.get("hd2d_look_bundle"), dict)
                                            and isinstance((doc_sc.get("hd2d_look_bundle") or {}).get("atmosphere"), dict)
                                            else None
                                        )
                                        if isinstance(at_src, dict):
                                            cand_at = self._serialize_atmosphere(at_src)
                                        cand_mat = json.dumps({
                                            "weather": cand_weather,
                                            "render_layers": cand_rl,
                                            "custom_shader": self.custom_shader_path if (not self.original_rules_locked and self.custom_shader_active) else "",
                                            "shader_tuning": cand_su,
                                            "spots": [] if self.original_rules_locked else self.ecs_spot_lights,
                                            "cam": [False, 1.0, 0.0, 0.0] if self.original_rules_locked else [self.camera_override_active, self.camera_zoom, self.camera_pan_x, self.camera_pan_y],
                                            "ambient_rig": cand_rig["id"],
                                            "hd2d": cand_hd2d,
                                            "sprite_rim": cand_rim,
                                            "dof_bloom": cand_db,
                                            "color_grade": cand_cg,
                                            "atmosphere": cand_at,
                                            "hd2d_morph": cand_hd2d_morph,
                                            "zones": cand_zones,
                                            "rules": cand_rules,
                                        }, sort_keys=True)
                                        w_ch = cand_weather != live_w
                                        z_ch = cand_zones != live_z
                                        e_ch = cand_emitters != live_e
                                        r_ch = len(cand_rules) > 0
                                        rl_ch = cand_rl != live_rl
                                        su_ch = cand_su != live_su
                                        rig_ch = cand_rig["id"] != live_rig["id"]
                                        morph_ch = (
                                            bool(cand_morph["active"]) != bool(live_morph["active"])
                                            or int(cand_morph["remaining_frames"]) != int(live_morph["remaining_frames"])
                                            or int(cand_morph["total_frames"]) != int(live_morph["total_frames"])
                                        )
                                        hd2d_ch = (
                                            bool(cand_hd2d["active"]) != bool(live_hd2d["active"])
                                            or any(
                                                abs(float(cand_hd2d[k]) - float(live_hd2d[k])) > 1e-4
                                                for k in ("pitch_tilt_deg", "fov_deg", "camera_height", "dof_focal_distance", "dof_strength", "horizon_fog_density", "ground_shadow_strength")
                                            )
                                        )
                                        hd2d_preset_ch = (cand_hd2d_preset != live_hd2d_preset)
                                        hd2d_morph_ch = (
                                            bool(cand_hd2d_morph["active"]) != bool(live_hd2d_morph["active"])
                                            or int(cand_hd2d_morph["remaining_frames"]) != int(live_hd2d_morph["remaining_frames"])
                                            or int(cand_hd2d_morph["total_frames"]) != int(live_hd2d_morph["total_frames"])
                                        )
                                        sprite_rim_ch = any(
                                            abs(float(cand_rim[k]) - float(live_rim[k])) > 1e-4
                                            for k in ("intensity", "thickness_px", "r", "g", "b", "angle_deg")
                                        )
                                        dof_bloom_ch = any(
                                            abs(float(cand_db[k]) - float(live_db[k])) > 1e-4
                                            for k in ("focal_y", "focal_band", "bloom_threshold", "bloom_knee")
                                        )
                                        color_grade_ch = any(
                                            abs(float(cand_cg[k]) - float(live_cg[k])) > 1e-4
                                            for k in ("vignette_strength", "shadow_tint_r", "shadow_tint_g", "shadow_tint_b", "saturation", "contrast")
                                        )
                                        atmosphere_ch = any(
                                            abs(float(cand_at[k]) - float(live_at[k])) > 1e-2
                                            for k in ("sky_horizon_mix", "sun_shaft_intensity", "sun_azimuth_deg", "weather_sheen")
                                        )
                                        live_bundle_name = "classic_flat" if self.original_rules_locked else (self.look_bundle_name or live_hd2d_preset)
                                        cand_bundle_name = diff_bundle_name_cand if diff_bundle_name_cand is not None else live_bundle_name
                                        look_bundle_name_ch = (cand_bundle_name != live_bundle_name)
                                        look_bundle_ch = look_bundle_name_ch or hd2d_ch or hd2d_preset_ch or sprite_rim_ch or dof_bloom_ch or color_grade_ch or atmosphere_ch or rig_ch
                                        any_ch = w_ch or z_ch or e_ch or r_ch or rl_ch or su_ch or rig_ch or morph_ch or hd2d_ch or hd2d_preset_ch or hd2d_morph_ch or sprite_rim_ch or dof_bloom_ch or color_grade_ch or atmosphere_ch or look_bundle_ch
                                        cand_d = live_d if not any_ch else hashlib.sha1(cand_mat.encode("utf-8")).hexdigest()[:16]
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "schema_version": 1,
                                            "original_rules_locked": self.original_rules_locked,
                                            "digest_match": not any_ch,
                                            "live_digest": live_d,
                                            "candidate_digest": cand_d,
                                            "rules_changed": r_ch,
                                            "emitters_changed": e_ch,
                                            "zones_changed": z_ch,
                                            "weather_changed": w_ch,
                                            "shader_changed": bool(doc_sc.get("custom_shader")),
                                            "uniforms_changed": su_ch,
                                            "lights_changed": bool(doc_sc.get("lights")),
                                            "camera_changed": bool(doc_sc.get("camera_director")),
                                            "render_layers_changed": rl_ch,
                                            "lighting_schedule_changed": bool(doc_sc.get("lighting_schedule")),
                                            "environment_changed": False,
                                            "ambient_rig_changed": rig_ch,
                                            "shader_morph_changed": morph_ch,
                                            "hd2d_camera_changed": hd2d_ch,
                                            "hd2d_camera_preset_changed": hd2d_preset_ch,
                                            "hd2d_camera_morph_changed": hd2d_morph_ch,
                                            "sprite_rim_changed": sprite_rim_ch,
                                            "dof_bloom_changed": dof_bloom_ch,
                                            "color_grade_changed": color_grade_ch,
                                            "atmosphere_changed": atmosphere_ch,
                                            "look_bundle_changed": look_bundle_ch,
                                            "look_bundle_name_changed": look_bundle_name_ch,
                                        }}
                        elif method == "subscribe_telemetry":
                            subscribed = True
                            self.frame_index += 1
                            note = {"jsonrpc": "2.0", "method": "telemetry.frame", "params": self._snapshot()}
                            conn.sendall((json.dumps(note) + "\n").encode("utf-8"))
                            resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                "subscribed": True,
                                "interval_frames": int(params.get("interval_frames", 1)),
                            }}
                        elif method == "unsubscribe_telemetry":
                            subscribed = False
                            resp = {"jsonrpc": "2.0", "id": rid, "result": {"subscribed": False}}
                        elif method == "reload_mod_pack":
                            if not self.supports_reload_mod_pack:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                self.dry_run_rejected_count += 1
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "reload_mod_pack dry_run must be a boolean"}}
                            elif self.original_rules_locked and self.reload_lockout_when_locked:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                    "code": -32001,
                                    "message": "Locked out in Classic Original gameplay rules mode",
                                }}
                            elif bool(params.get("dry_run", False)):
                                self.dry_run_passed_count += 1
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "ok": True,
                                    "dry_run": True,
                                    "reloaded": False,
                                    "rolled_back": False,
                                    "error": "",
                                    "changed_files": ["manifest.json", "shader_preset.json"],
                                }}
                            elif self.reload_response is not None:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": dict(self.reload_response)}
                            else:
                                self.hot_reload_generation += 1
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                    "reloaded": True,
                                    "rolled_back": False,
                                    "error": "",
                                    "changed_files": ["manifest.json", "shader_preset.json"],
                                }}
                        elif method in (
                            "set_environment_lighting",
                            "spawn_point_light",
                            "clear_point_lights",
                            "spawn_spot_light",
                            "set_spot_light",
                            "clear_spot_lights",
                            "trigger_weather",
                            "set_weather",
                            "trigger_particle_burst",
                            "set_shader_preset",
                            "set_custom_shader",
                            "set_shader_uniforms",
                            "clear_custom_shader",
                            "trigger_boss_moment",
                            "set_camera_override",
                            "set_camera_director",
                            "set_hd2d_camera",
                            "clear_camera_override",
                            "reset_fx_scene",
                            "trigger_particle_emitter",
                            "trigger_emitter",
                            "set_pitch_zone",
                            "add_pitch_zone",
                            "clear_pitch_zones",
                            "set_render_layers",
                            "reset_profiler_metrics",
                        ):
                            if self.original_rules_locked:
                                if isinstance(params, dict) and "dry_run" in params:
                                    self.dry_run_rejected_count += 1
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                    "code": -32001,
                                    "message": "Locked out in Classic Original gameplay rules mode",
                                }}
                            elif method in ("set_camera_override", "set_camera_director", "clear_camera_override", "reset_fx_scene", "trigger_particle_emitter", "trigger_emitter", "set_pitch_zone", "add_pitch_zone", "clear_pitch_zones", "set_render_layers", "reset_profiler_metrics") and not self.supports_sprint3_wave_b:
                                resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                            elif method in ("set_pitch_zone", "add_pitch_zone"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    zid = str(params.get("id") or "")
                                    x0, x1 = int(params.get("min_x", -1)), int(params.get("max_x", -1))
                                    y0, y1 = int(params.get("min_y", -1)), int(params.get("max_y", -1))
                                    prio = params.get("priority", 0)
                                    bad_prio = isinstance(prio, bool) or not isinstance(prio, int) or not (-1000 <= prio <= 1000)
                                    has_top_hd2d_mf = "hd2d_morph_frames" in params and params.get("hd2d_morph_frames") is not None
                                    eff_hd2d_mf = 0
                                    bad_pz_hd2d_mf = False
                                    if has_top_hd2d_mf:
                                        hmv = params.get("hd2d_morph_frames")
                                        if isinstance(hmv, bool) or not isinstance(hmv, int) or not (0 <= hmv <= 300):
                                            bad_pz_hd2d_mf = True
                                        else:
                                            eff_hd2d_mf = int(hmv)
                                    pz_hd2d = params.get("hd2d_camera")
                                    pz_preset_top = params.get("hd2d_camera_preset")
                                    eff_pz_preset = None
                                    bad_pz_hd2d = False
                                    if "hd2d_camera_preset" in params and pz_preset_top is not None:
                                        if not isinstance(pz_preset_top, str) or pz_preset_top not in studio.SUPERVISORY_HD2D_CAMERA_PRESETS:
                                            bad_pz_hd2d = True
                                        else:
                                            eff_pz_preset = str(pz_preset_top)
                                    if "hd2d_camera" in params and pz_hd2d is not None:
                                        if not isinstance(pz_hd2d, dict) or not pz_hd2d:
                                            bad_pz_hd2d = True
                                        else:
                                            z_hd_bounds = {
                                                "pitch_tilt_deg": (0.0, 45.0),
                                                "fov_deg": (20.0, 75.0),
                                                "camera_height": (60.0, 400.0),
                                                "dof_focal_distance": (50.0, 500.0),
                                                "dof_strength": (0.0, 1.0),
                                                "horizon_fog_density": (0.0, 1.0),
                                                "ground_shadow_strength": (0.0, 1.0),
                                                "shadow_softness": (0.0, 1.0),
                                                "ambient_contrast": (0.5, 1.5),
                                            }
                                            if set(pz_hd2d.keys()) - (set(z_hd_bounds.keys()) | {"active", "morph_frames", "preset"}):
                                                bad_pz_hd2d = True
                                            else:
                                                if "preset" in pz_hd2d:
                                                    np = pz_hd2d["preset"]
                                                    if not isinstance(np, str) or np not in studio.SUPERVISORY_HD2D_CAMERA_PRESETS:
                                                        bad_pz_hd2d = True
                                                    elif eff_pz_preset is not None and eff_pz_preset != np:
                                                        bad_pz_hd2d = True
                                                    else:
                                                        eff_pz_preset = str(np)
                                                for hk, (hlo, hhi) in z_hd_bounds.items():
                                                    if hk in pz_hd2d:
                                                        hv = pz_hd2d[hk]
                                                        if isinstance(hv, bool) or not isinstance(hv, (int, float)) or not (hlo <= float(hv) <= hhi):
                                                            bad_pz_hd2d = True
                                                            break
                                                if not bad_pz_hd2d and "morph_frames" in pz_hd2d:
                                                    nhv = pz_hd2d["morph_frames"]
                                                    if isinstance(nhv, bool) or not isinstance(nhv, int) or not (0 <= nhv <= 300):
                                                        bad_pz_hd2d_mf = True
                                                    elif has_top_hd2d_mf and eff_hd2d_mf != int(nhv):
                                                        bad_pz_hd2d_mf = True
                                                    else:
                                                        eff_hd2d_mf = int(nhv)
                                    eff_pz_cam_obj = None
                                    if not bad_pz_hd2d and (eff_pz_preset is not None or isinstance(pz_hd2d, dict)):
                                        base_cam = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[eff_pz_preset]) if eff_pz_preset else {}
                                        if isinstance(pz_hd2d, dict):
                                            for hk, hv in pz_hd2d.items():
                                                if hk != "preset":
                                                    base_cam[hk] = hv
                                        eff_pz_cam_obj = base_cam
                                    eff_pz_rim = None
                                    bad_pz_rim = False
                                    pz_rim = params.get("sprite_rim")
                                    if "sprite_rim" in params and pz_rim is not None:
                                        rim_b_pz = {
                                            "intensity": (0.0, 1.0),
                                            "thickness_px": (0.5, 4.0),
                                            "r": (0.0, 1.0),
                                            "g": (0.0, 1.0),
                                            "b": (0.0, 1.0),
                                            "angle_deg": (0.0, 360.0),
                                        }
                                        if not isinstance(pz_rim, dict) or (set(pz_rim.keys()) - (set(rim_b_pz.keys()) | {"morph_frames"})):
                                            bad_pz_rim = True
                                        else:
                                            eff_pz_rim = {
                                                "intensity": 0.0,
                                                "thickness_px": 1.5,
                                                "r": 1.0,
                                                "g": 0.92,
                                                "b": 0.72,
                                                "angle_deg": 45.0,
                                            }
                                            for rk, (rlo, rhi) in rim_b_pz.items():
                                                if rk in pz_rim:
                                                    rv_z = pz_rim[rk]
                                                    if isinstance(rv_z, bool) or not isinstance(rv_z, (int, float)) or not (rlo <= float(rv_z) <= rhi):
                                                        bad_pz_rim = True
                                                        break
                                                    eff_pz_rim[rk] = float(rv_z)
                                            if not bad_pz_rim and "morph_frames" in pz_rim:
                                                rmf_z = pz_rim["morph_frames"]
                                                if isinstance(rmf_z, bool) or not isinstance(rmf_z, int) or not (0 <= rmf_z <= 300):
                                                    bad_pz_hd2d_mf = True
                                                elif (has_top_hd2d_mf or eff_hd2d_mf > 0) and eff_hd2d_mf != int(rmf_z):
                                                    bad_pz_hd2d_mf = True
                                                else:
                                                    eff_hd2d_mf = int(rmf_z)
                                    if not zid or not (0 <= x0 <= x1 <= 255 and 0 <= y0 <= y1 <= 255) or bad_prio or bad_pz_hd2d or bad_pz_hd2d_mf or bad_pz_rim:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "Invalid pitch zone parameters"}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        dr_pz = {"ok": True, "accepted": False, "dry_run": True, "id": zid, "priority": int(prio)}
                                        if eff_pz_preset is not None:
                                            dr_pz["hd2d_camera_preset"] = eff_pz_preset
                                        if eff_pz_rim is not None:
                                            dr_pz["sprite_rim"] = eff_pz_rim
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": dr_pz}
                                    else:
                                        entry = {
                                            "id": zid,
                                            "min_x": x0,
                                            "max_x": x1,
                                            "min_y": y0,
                                            "max_y": y1,
                                            "require_possession": bool(params.get("require_possession", True)),
                                            "cooldown_frames": int(params.get("cooldown_frames", 180)),
                                            "archetype": str(params.get("archetype") or "overdrive_aura"),
                                            "emitter_id": str(params.get("emitter_id") or ""),
                                            "priority": int(prio),
                                            "enabled": bool(params.get("enabled", True)),
                                            **({"hd2d_camera_preset": eff_pz_preset} if eff_pz_preset is not None else {}),
                                            **({"hd2d_camera": eff_pz_cam_obj} if isinstance(eff_pz_cam_obj, dict) else {}),
                                            **({"hd2d_morph_frames": eff_hd2d_mf} if eff_hd2d_mf > 0 else {}),
                                            **({"sprite_rim": eff_pz_rim} if isinstance(eff_pz_rim, dict) else {}),
                                        }
                                        self.pitch_zones = [z for z in self.pitch_zones if z["id"] != zid] + [entry]
                                        ok_pz = {"accepted": True, "id": zid, "priority": int(prio)}
                                        if eff_pz_preset is not None:
                                            ok_pz["hd2d_camera_preset"] = eff_pz_preset
                                        if eff_pz_rim is not None:
                                            ok_pz["sprite_rim"] = eff_pz_rim
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": ok_pz}
                            elif method == "clear_pitch_zones":
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "clear_pitch_zones dry_run must be a boolean"}}
                                elif set(params.keys()) - {"dry_run"}:
                                    if bool(params.get("dry_run", False)) or "dry_run" in params:
                                        self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "clear_pitch_zones accepts no extra parameters"}}
                                elif bool(params.get("dry_run", False)):
                                    self.dry_run_passed_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"ok": True, "accepted": False, "dry_run": True}}
                                else:
                                    self.pitch_zones = []
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "cleared": True}}
                            elif method in ("trigger_particle_emitter", "trigger_emitter"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    bounded_pitch = method == "trigger_emitter"
                                    min_c, max_c = (0.0, 255.0) if bounded_pitch else (-4096.0, 4096.0)
                                    eid = str(params.get("id") or params.get("emitter_id") or "")
                                    known = {str(pf["id"]) for pf in self.emitter_profiles}
                                    em_err = ""
                                    if not eid or eid not in known:
                                        em_err = f"Unknown emitter_id: {eid}"
                                    for ckey in ("x", "y"):
                                        if not em_err and ckey in params and params[ckey] is not None:
                                            cv = params[ckey]
                                            if isinstance(cv, bool) or not isinstance(cv, (int, float)) or not (min_c <= float(cv) <= max_c):
                                                em_err = f"{method} {ckey} out of range"
                                    eff_int = 1.0
                                    if not em_err and "intensity" in params and params["intensity"] is not None:
                                        iv = params["intensity"]
                                        if isinstance(iv, bool) or not isinstance(iv, (int, float)) or not (0.1 <= float(iv) <= 4.0):
                                            em_err = f"{method} intensity must be number in 0.1..4.0"
                                        else:
                                            eff_int = float(iv)
                                    if em_err:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": em_err}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "id": eid,
                                            "emitter_id": eid,
                                            "intensity": eff_int,
                                        }}
                                    else:
                                        burst = max(1, int(round(24 * eff_int)))
                                        self.ecs_particle_count += burst
                                        if self.ecs_particle_count > 96:
                                            self.pool_eviction_count += self.ecs_particle_count - 96
                                            self.ecs_particle_count = 96
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "id": eid,
                                            "emitter_id": eid,
                                            "intensity": eff_int,
                                        }}
                            elif method in ("spawn_spot_light", "set_spot_light"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    sl_x = params.get("x", 128.0)
                                    sl_y = params.get("y", 24.0)
                                    sl_int = params.get("intensity", 1.5)
                                    sl_rng = params.get("range", 240.0)
                                    bad_sl = (
                                        isinstance(sl_x, bool) or not isinstance(sl_x, (int, float)) or not (-4096.0 <= float(sl_x) <= 4096.0)
                                        or isinstance(sl_y, bool) or not isinstance(sl_y, (int, float)) or not (-4096.0 <= float(sl_y) <= 4096.0)
                                        or isinstance(sl_int, bool) or not isinstance(sl_int, (int, float)) or not (0.0 <= float(sl_int) <= 8.0)
                                        or isinstance(sl_rng, bool) or not isinstance(sl_rng, (int, float)) or not (1.0 <= float(sl_rng) <= 2048.0)
                                    )
                                    if bad_sl:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "Invalid SpotLight2D parameters"}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "entity_id": int(params.get("entity_id", 100000)),
                                            "x": float(sl_x),
                                            "y": float(sl_y),
                                            "intensity": float(sl_int),
                                        }}
                                    else:
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True}}
                            elif method in ("set_camera_override", "set_camera_director"):
                                import math
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    has_z = "zoom" in params
                                    has_cz = "camera_zoom" in params
                                    z_raw = params.get("camera_zoom" if has_cz else "zoom", 1.0)
                                    px_raw = params.get("pan_x", 0.0)
                                    py_raw = params.get("pan_y", 0.0)
                                    unknown_cam = set(params.keys()) - {"zoom", "camera_zoom", "pan_x", "pan_y", "dry_run"}
                                    cam_ok = (
                                        not unknown_cam
                                        and not (has_z and has_cz)
                                        and not any(isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(float(v)) for v in (z_raw, px_raw, py_raw))
                                        and 0.85 <= float(z_raw) <= 1.50
                                        and -64.0 <= float(px_raw) <= 64.0
                                        and -64.0 <= float(py_raw) <= 64.0
                                    )
                                    if not cam_ok:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"Invalid {method} parameters"}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "zoom": float(z_raw),
                                            "pan_x": float(px_raw),
                                            "pan_y": float(py_raw),
                                        }}
                                    else:
                                        self.camera_override_active = True
                                        self.camera_zoom = float(z_raw)
                                        self.camera_pan_x = float(px_raw)
                                        self.camera_pan_y = float(py_raw)
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "zoom": self.camera_zoom,
                                            "pan_x": self.camera_pan_x,
                                            "pan_y": self.camera_pan_y,
                                        }}
                            elif method == "set_hd2d_camera":
                                import math
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "set_hd2d_camera dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    hd_bounds = {
                                        "pitch_tilt_deg": (0.0, 45.0),
                                        "fov_deg": (20.0, 75.0),
                                        "camera_height": (60.0, 400.0),
                                        "dof_focal_distance": (50.0, 500.0),
                                        "dof_strength": (0.0, 1.0),
                                        "horizon_fog_density": (0.0, 1.0),
                                        "ground_shadow_strength": (0.0, 1.0),
                                        "shadow_softness": (0.0, 1.0),
                                        "ambient_contrast": (0.5, 1.5),
                                    }
                                    db_bounds = {
                                        "focal_y": (0.15, 0.85),
                                        "focal_band": (0.10, 1.00),
                                        "bloom_threshold": (0.35, 1.00),
                                        "bloom_knee": (0.00, 0.50),
                                    }
                                    cg_bounds = {
                                        "vignette_strength": (0.00, 0.75),
                                        "shadow_tint_r": (0.00, 1.00),
                                        "shadow_tint_g": (0.00, 1.00),
                                        "shadow_tint_b": (0.00, 1.00),
                                        "saturation": (0.00, 2.00),
                                        "contrast": (0.50, 1.50),
                                    }
                                    at_bounds = {
                                        "sky_horizon_mix": (0.00, 1.00),
                                        "sun_shaft_intensity": (0.00, 1.00),
                                        "sun_azimuth_deg": (0.00, 360.0),
                                        "weather_sheen": (0.00, 1.00),
                                    }
                                    unknown_hd = set(params.keys()) - (set(hd_bounds.keys()) | set(db_bounds.keys()) | set(cg_bounds.keys()) | set(at_bounds.keys()) | {"shadow_tint_rgb", "dry_run", "morph_frames", "preset", "sprite_rim", "dof_bloom", "color_grade", "atmosphere", "look_bundle_name", "camera_track", "camera_track_seek_frame"})
                                    provided_hd = [k for k in (set(hd_bounds.keys()) | set(db_bounds.keys()) | set(cg_bounds.keys()) | set(at_bounds.keys()) | {"shadow_tint_rgb", "preset", "sprite_rim", "dof_bloom", "color_grade", "atmosphere", "look_bundle_name", "camera_track", "camera_track_seek_frame"}) if k in params]
                                    hd_err = ""
                                    if unknown_hd:
                                        hd_err = f"Unknown set_hd2d_camera parameter: {sorted(unknown_hd)[0]}"
                                    elif not provided_hd:
                                        hd_err = "set_hd2d_camera requires preset, sprite_rim, dof_bloom, color_grade, atmosphere, look_bundle_name, camera_track, or camera parameter"
                                    has_bundle_name = False
                                    next_bundle_name = ""
                                    if not hd_err and "look_bundle_name" in params:
                                        bn = params["look_bundle_name"]
                                        if not isinstance(bn, str) or not bn or len(bn) >= 48 or any(ord(ch) < 0x20 or ord(ch) == 0x7F for ch in bn):
                                            hd_err = "Invalid set_hd2d_camera look_bundle_name (expected printable string 1..47 chars)"
                                        else:
                                            has_bundle_name = True
                                            next_bundle_name = bn
                                    has_hd_preset = False
                                    preset_str = "classic_flat"
                                    next_hd = dict(self.hd2d_camera)
                                    next_rim = dict(self.sprite_rim)
                                    next_db = dict(self.dof_bloom)
                                    next_cg = dict(self.color_grade)
                                    next_at = dict(self.atmosphere)
                                    bn_is_builtin = has_bundle_name and next_bundle_name in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS
                                    preset_is_bundle = False
                                    preset_is_cam = False
                                    req_preset_val = params.get("preset") if "preset" in params else None
                                    if not hd_err and "preset" in params:
                                        pv = params["preset"]
                                        if not isinstance(pv, str) or pv not in studio.SUPERVISORY_HD2D_ALL_PRESETS:
                                            hd_err = (
                                                "Unsupported set_hd2d_camera preset (expected classic_flat|hd2d_diorama|hd2d_broadcast|"
                                                "hd2d_duel_closeup|hd2d_night_rain|tsubasa_hd2d_noon|tsubasa_hd2d_night_floodlight|tsubasa_hd2d_rain_derby)"
                                            )
                                        else:
                                            preset_is_bundle = pv in studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS
                                            preset_is_cam = pv in studio.SUPERVISORY_HD2D_CAMERA_PRESETS
                                            if preset_is_bundle and not preset_is_cam:
                                                if has_bundle_name and next_bundle_name != pv:
                                                    hd_err = "Conflicting preset and look_bundle_name in set_hd2d_camera"
                                            elif preset_is_cam and not preset_is_bundle and bn_is_builtin:
                                                hd_err = "Conflicting camera preset and built-in look_bundle_name in set_hd2d_camera"
                                            elif preset_is_cam and preset_is_bundle and bn_is_builtin and next_bundle_name != pv:
                                                hd_err = "Conflicting preset and look_bundle_name in set_hd2d_camera"
                                            if not hd_err:
                                                has_hd_preset = True
                                                preset_str = pv
                                    activate_builtin = not hd_err and ((preset_is_bundle and not preset_is_cam) or bn_is_builtin)
                                    if activate_builtin:
                                        active_bname = preset_str if (preset_is_bundle and not preset_is_cam) else next_bundle_name
                                        bspec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[active_bname]
                                        next_hd = dict(bspec["hd2d_camera"])
                                        next_rim = dict(bspec["sprite_rim"])
                                        next_db = dict(bspec["dof_bloom"])
                                        next_cg = dict(bspec["color_grade"])
                                        next_at = dict(bspec["atmosphere"])
                                        has_hd_preset = True
                                        if not preset_str or preset_str == "classic_flat":
                                            preset_str = active_bname
                                        has_bundle_name = True
                                        next_bundle_name = "" if active_bname == "classic_flat" else active_bname
                                    elif has_hd_preset and preset_is_cam:
                                        next_hd = dict(studio.SUPERVISORY_HD2D_CAMERA_PRESET_SPECS[preset_str])
                                    if not hd_err:
                                        for k in hd_bounds:
                                            if k in params:
                                                v = params[k]
                                                lo, hi = hd_bounds[k]
                                                if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(float(v)) or not (lo <= float(v) <= hi):
                                                    hd_err = "Invalid set_hd2d_camera parameters"
                                                    break
                                                next_hd[k] = float(v)
                                    if not hd_err and "sprite_rim" in params:
                                        rv = params["sprite_rim"]
                                        rim_b = {
                                            "intensity": (0.0, 1.0),
                                            "thickness_px": (0.5, 4.0),
                                            "r": (0.0, 1.0),
                                            "g": (0.0, 1.0),
                                            "b": (0.0, 1.0),
                                            "angle_deg": (0.0, 360.0),
                                        }
                                        if not isinstance(rv, dict) or not rv:
                                            hd_err = "Invalid set_hd2d_camera sprite_rim (expected non-empty object)"
                                        elif set(rv.keys()) - set(rim_b.keys()):
                                            hd_err = f"Unknown sprite_rim parameter: {sorted(set(rv.keys()) - set(rim_b.keys()))[0]}"
                                        else:
                                            for rk, (rlo, rhi) in rim_b.items():
                                                if rk in rv:
                                                    val = rv[rk]
                                                    if isinstance(val, bool) or not isinstance(val, (int, float)) or not math.isfinite(float(val)) or not (rlo <= float(val) <= rhi):
                                                        hd_err = f"Invalid sprite_rim parameter {rk}"
                                                        break
                                                    next_rim[rk] = float(val)
                                    has_db_obj = "dof_bloom" in params
                                    has_db_flat = any(dk in params for dk in db_bounds)
                                    if not hd_err and has_db_obj:
                                        dv = params["dof_bloom"]
                                        if not isinstance(dv, dict) or not dv:
                                            hd_err = "Invalid set_hd2d_camera dof_bloom (expected non-empty object)"
                                        elif set(dv.keys()) - set(db_bounds.keys()):
                                            hd_err = f"Unknown dof_bloom parameter: {sorted(set(dv.keys()) - set(db_bounds.keys()))[0]}"
                                        else:
                                            for dk, (dlo, dhi) in db_bounds.items():
                                                if dk in dv:
                                                    dval = dv[dk]
                                                    if isinstance(dval, bool) or not isinstance(dval, (int, float)) or not math.isfinite(float(dval)) or not (dlo <= float(dval) <= dhi):
                                                        hd_err = f"Invalid dof_bloom parameter {dk}"
                                                        break
                                                    next_db[dk] = float(dval)
                                    if not hd_err and has_db_flat:
                                        flat_db = dict(next_db)
                                        for dk, (dlo, dhi) in db_bounds.items():
                                            if dk in params:
                                                dval = params[dk]
                                                if isinstance(dval, bool) or not isinstance(dval, (int, float)) or not math.isfinite(float(dval)) or not (dlo <= float(dval) <= dhi):
                                                    hd_err = f"Invalid set_hd2d_camera dof_bloom parameter {dk}"
                                                    break
                                                flat_db[dk] = float(dval)
                                        if not hd_err and has_db_obj and any(abs(next_db[dk] - flat_db[dk]) > 1e-4 for dk in db_bounds):
                                            hd_err = "Conflicting top-level and nested dof_bloom values in set_hd2d_camera"
                                        elif not hd_err:
                                            next_db = flat_db
                                    def _read_mock_cg(src_obj: dict, target_cg: dict, check_unknown: bool) -> str:
                                        if check_unknown and (set(src_obj.keys()) - (set(cg_bounds.keys()) | {"shadow_tint_rgb"})):
                                            bad = sorted(set(src_obj.keys()) - (set(cg_bounds.keys()) | {"shadow_tint_rgb"}))[0]
                                            return f"Unknown color_grade parameter: {bad}"
                                        for ck, (clo, chi) in cg_bounds.items():
                                            if ck in src_obj:
                                                cv = src_obj[ck]
                                                if isinstance(cv, bool) or not isinstance(cv, (int, float)) or not math.isfinite(float(cv)) or not (clo <= float(cv) <= chi):
                                                    return f"Invalid color_grade parameter {ck}"
                                                target_cg[ck] = float(cv)
                                        if "shadow_tint_rgb" in src_obj:
                                            rgb = src_obj["shadow_tint_rgb"]
                                            if not isinstance(rgb, list) or len(rgb) != 3:
                                                return "Invalid color_grade shadow_tint_rgb"
                                            rgb_f = []
                                            for el in rgb:
                                                if isinstance(el, bool) or not isinstance(el, (int, float)) or not math.isfinite(float(el)) or not (0.0 <= float(el) <= 1.0):
                                                    return "Invalid color_grade shadow_tint_rgb element"
                                                rgb_f.append(float(el))
                                            for idx, ck in enumerate(("shadow_tint_r", "shadow_tint_g", "shadow_tint_b")):
                                                if ck in src_obj and abs(target_cg[ck] - rgb_f[idx]) > 1e-3:
                                                    return "Conflicting shadow_tint_rgb and scalar shadow_tint_*"
                                                target_cg[ck] = rgb_f[idx]
                                        return ""
                                    has_cg_obj = "color_grade" in params
                                    has_cg_flat = any(ck in params for ck in (set(cg_bounds.keys()) | {"shadow_tint_rgb"}))
                                    if not hd_err and has_cg_obj:
                                        cv = params["color_grade"]
                                        if not isinstance(cv, dict) or not cv:
                                            hd_err = "Invalid set_hd2d_camera color_grade (expected non-empty object)"
                                        else:
                                            hd_err = _read_mock_cg(cv, next_cg, True)
                                    if not hd_err and has_cg_flat:
                                        flat_cg = dict(next_cg)
                                        hd_err = _read_mock_cg(params, flat_cg, False)
                                        if not hd_err and has_cg_obj and any(abs(next_cg[ck] - flat_cg[ck]) > 1e-4 for ck in cg_bounds):
                                            hd_err = "Conflicting top-level and nested color_grade values in set_hd2d_camera"
                                        elif not hd_err:
                                            next_cg = flat_cg
                                    def _read_mock_at(src_obj: dict, target_at: dict, check_unknown: bool) -> str:
                                        if check_unknown and (set(src_obj.keys()) - set(at_bounds.keys())):
                                            bad = sorted(set(src_obj.keys()) - set(at_bounds.keys()))[0]
                                            return f"Unknown atmosphere parameter: {bad}"
                                        for ak, (alo, ahi) in at_bounds.items():
                                            if ak in src_obj:
                                                av = src_obj[ak]
                                                if isinstance(av, bool) or not isinstance(av, (int, float)) or not math.isfinite(float(av)) or not (alo <= float(av) <= ahi):
                                                    return f"Invalid atmosphere parameter {ak}"
                                                target_at[ak] = float(av)
                                        return ""
                                    has_at_obj = "atmosphere" in params
                                    has_at_flat = any(ak in params for ak in at_bounds)
                                    if not hd_err and has_at_obj:
                                        av = params["atmosphere"]
                                        if not isinstance(av, dict) or not av:
                                            hd_err = "Invalid set_hd2d_camera atmosphere (expected non-empty object)"
                                        else:
                                            hd_err = _read_mock_at(av, next_at, True)
                                    if not hd_err and has_at_flat:
                                        flat_at = dict(next_at)
                                        hd_err = _read_mock_at(params, flat_at, False)
                                        if not hd_err and has_at_obj and any(abs(next_at[ak] - flat_at[ak]) > 1e-2 for ak in at_bounds):
                                            hd_err = "Conflicting top-level and nested atmosphere values in set_hd2d_camera"
                                        elif not hd_err:
                                            next_at = flat_at
                                    eff_hd2d_morph = 0
                                    if not hd_err and "morph_frames" in params:
                                        mf_hd = params["morph_frames"]
                                        if isinstance(mf_hd, bool) or not isinstance(mf_hd, int) or not (0 <= mf_hd <= 300):
                                            hd_err = "Invalid set_hd2d_camera morph_frames (expected integer in 0..300)"
                                        else:
                                            eff_hd2d_morph = int(mf_hd)
                                    next_ct = copy.deepcopy(self.camera_track)
                                    beat_total_frames = {
                                        "kickoff_sweep": 90,
                                        "shot_dramatic_push": 60,
                                        "goal_orbit_celebration": 120,
                                        "halftime_crane": 150,
                                    }
                                    has_ct_param = "camera_track" in params
                                    has_ct_seek_param = "camera_track_seek_frame" in params
                                    ct_has_seek = False
                                    ct_seek_frame = 0
                                    if not hd_err and has_ct_param:
                                        ct_val = params["camera_track"]
                                        if isinstance(ct_val, str):
                                            ct_val = {"beat": ct_val}
                                        if not isinstance(ct_val, dict) or not ct_val:
                                            hd_err = "set_hd2d_camera camera_track must be beat string or non-empty object"
                                        else:
                                            ct_beat = ct_val.get("beat", next_ct.get("beat", "none"))
                                            ct_loop = ct_val.get("loop", False)
                                            if not isinstance(ct_beat, str) or (ct_beat != "none" and ct_beat not in beat_total_frames):
                                                hd_err = f"set_hd2d_camera camera_track unknown beat: {ct_beat}"
                                            elif not isinstance(ct_loop, bool):
                                                hd_err = "set_hd2d_camera camera_track loop must be boolean"
                                            elif ct_beat == "none":
                                                sf_inner = ct_val.get("seek_frame", 0)
                                                if isinstance(sf_inner, bool) or not isinstance(sf_inner, int) or sf_inner != 0:
                                                    hd_err = "set_hd2d_camera camera_track beat 'none' cannot seek past frame 0"
                                                else:
                                                    next_ct = {
                                                        "active": False,
                                                        "beat": "none",
                                                        "custom": False,
                                                        "loop": False,
                                                        "current_frame": 0,
                                                        "total_frames": 0,
                                                        "keyframe_count": 0,
                                                        "keyframes": [],
                                                        "triggered_by_boss": False,
                                                        "triggered_rule_id": "",
                                                        "priority": 0,
                                                        "blend_frames_total": 0,
                                                        "blend_frames_remaining": 0,
                                                    }
                                            else:
                                                tot_f = beat_total_frames[ct_beat]
                                                next_ct = {
                                                    "active": True,
                                                    "beat": ct_beat,
                                                    "custom": False,
                                                    "loop": bool(ct_loop),
                                                    "current_frame": 0,
                                                    "total_frames": tot_f,
                                                    "keyframe_count": 3,
                                                    "keyframes": [],
                                                    "triggered_by_boss": False,
                                                    "triggered_rule_id": "",
                                                    "priority": 0,
                                                    "blend_frames_total": 0,
                                                    "blend_frames_remaining": 0,
                                                }
                                                if "seek_frame" in ct_val:
                                                    sf_inner = ct_val["seek_frame"]
                                                    if isinstance(sf_inner, bool) or not isinstance(sf_inner, int) or not (0 <= sf_inner <= 1800):
                                                        hd_err = "set_hd2d_camera camera_track seek_frame must be integer in 0..1800"
                                                    elif not next_ct["loop"] and sf_inner > tot_f:
                                                        hd_err = "set_hd2d_camera camera_track seek_frame exceeds track total_frames"
                                                    else:
                                                        ct_has_seek = True
                                                        ct_seek_frame = int(sf_inner)
                                    if not hd_err and has_ct_seek_param:
                                        sf_flat = params["camera_track_seek_frame"]
                                        if isinstance(sf_flat, bool) or not isinstance(sf_flat, int) or not (0 <= sf_flat <= 1800):
                                            hd_err = "Invalid set_hd2d_camera camera_track_seek_frame (expected integer in 0..1800)"
                                        elif ct_has_seek and ct_seek_frame != sf_flat:
                                            hd_err = "Conflicting camera_track.seek_frame and camera_track_seek_frame in set_hd2d_camera"
                                        elif int(next_ct.get("keyframe_count", 0) or 0) == 0:
                                            hd_err = "camera_track_seek_frame requires an active or provided camera_track"
                                        elif not next_ct.get("loop") and int(next_ct.get("total_frames", 0) or 0) > 0 and sf_flat > int(next_ct["total_frames"]):
                                            hd_err = "set_hd2d_camera camera_track_seek_frame exceeds track total_frames"
                                        else:
                                            ct_has_seek = True
                                            ct_seek_frame = int(sf_flat)
                                    if not hd_err and (has_ct_param or has_ct_seek_param) and int(next_ct.get("keyframe_count", 0) or 0) > 0:
                                        max_f = int(next_ct["total_frames"])
                                        sf = ct_seek_frame if ct_has_seek else 0
                                        nf = (sf % max_f) if (next_ct["loop"] and max_f > 0) else min(sf, max_f)
                                        next_ct["current_frame"] = nf
                                        next_ct["active"] = bool(next_ct["loop"] or sf < max_f)
                                    if hd_err:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": hd_err}}
                                    else:
                                        next_hd["active"] = (
                                            (float(next_hd["pitch_tilt_deg"]) > 0.0)
                                            or (float(next_hd["dof_strength"]) > 0.0)
                                            or (float(next_hd["horizon_fog_density"]) > 0.0)
                                            or (float(next_hd["ground_shadow_strength"]) > 0.0)
                                        )
                                        if is_dry_run:
                                            self.dry_run_passed_count += 1
                                            dr_res = {
                                                "ok": True,
                                                "accepted": False,
                                                "dry_run": True,
                                                "hd2d_camera": next_hd,
                                                "sprite_rim": next_rim,
                                                "dof_bloom": self._serialize_dof_bloom(next_db),
                                                "color_grade": self._serialize_color_grade(next_cg),
                                                "atmosphere": self._serialize_atmosphere(next_at),
                                                "camera_track": next_ct,
                                                "morph_frames": eff_hd2d_morph,
                                            }
                                            if has_hd_preset:
                                                dr_res["preset"] = preset_str
                                            if has_bundle_name:
                                                dr_res["look_bundle_name"] = next_bundle_name or "classic_flat"
                                            resp = {"jsonrpc": "2.0", "id": rid, "result": dr_res}
                                        else:
                                            self.sprite_rim = next_rim
                                            self.dof_bloom = next_db
                                            self.color_grade = next_cg
                                            self.atmosphere = next_at
                                            self.camera_track = next_ct
                                            if has_bundle_name:
                                                self.look_bundle_name = next_bundle_name
                                            elif has_hd_preset:
                                                self.look_bundle_name = ""
                                            if eff_hd2d_morph == 0:
                                                self.hd2d_camera = next_hd
                                                self.hd2d_camera_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                            else:
                                                self.hd2d_camera_morph = {
                                                    "active": True,
                                                    "remaining_frames": eff_hd2d_morph,
                                                    "total_frames": eff_hd2d_morph,
                                                    "progress_pct": 0.0,
                                                }
                                            ok_res = {
                                                "accepted": True,
                                                "hd2d_camera": next_hd,
                                                "sprite_rim": next_rim,
                                                "dof_bloom": self._serialize_dof_bloom(next_db),
                                                "color_grade": self._serialize_color_grade(next_cg),
                                                "atmosphere": self._serialize_atmosphere(next_at),
                                                "camera_track": next_ct,
                                                "morph_frames": eff_hd2d_morph,
                                            }
                                            if has_hd_preset:
                                                ok_res["preset"] = preset_str
                                            if has_bundle_name:
                                                ok_res["look_bundle_name"] = next_bundle_name or "classic_flat"
                                            self.replay_fx_hd2d_kfs.append({
                                                "sequence": 50 + len(self.replay_fx_hd2d_kfs) * 10,
                                                "period_progress_pct": 62.5,
                                                "weather": self.active_weather,
                                                "boss_archetype": "none",
                                                "wind_x": 0.0,
                                                "camera_trauma": 0.0,
                                                "ball_x": 128.0,
                                                "ball_y": 112.0,
                                                "custom_glsl_active": False,
                                                "hd2d_camera_preset": preset_str if has_hd_preset else self._infer_hd2d_preset_label(next_hd),
                                                "hd2d_pitch_tilt_deg": float(next_hd["pitch_tilt_deg"]),
                                                "hd2d_dof_strength": float(next_hd["dof_strength"]),
                                                "hd2d_ground_shadow_strength": float(next_hd["ground_shadow_strength"]),
                                                "hd2d_shadow_softness": float(next_hd["shadow_softness"]),
                                                "hd2d_ambient_contrast": float(next_hd["ambient_contrast"]),
                                                "sprite_rim_intensity": float(next_rim["intensity"]),
                                                "sprite_rim_thickness_px": float(next_rim["thickness_px"]),
                                                "sprite_rim_angle_deg": float(next_rim["angle_deg"]),
                                                "hd2d_focal_y": float(next_db["focal_y"]),
                                                "hd2d_focal_band": float(next_db["focal_band"]),
                                                "bloom_threshold": float(next_db["bloom_threshold"]),
                                                "bloom_knee": float(next_db["bloom_knee"]),
                                                "hd2d_vignette_strength": float(next_cg["vignette_strength"]),
                                                "hd2d_shadow_tint_r": float(next_cg["shadow_tint_r"]),
                                                "hd2d_shadow_tint_g": float(next_cg["shadow_tint_g"]),
                                                "hd2d_shadow_tint_b": float(next_cg["shadow_tint_b"]),
                                                "hd2d_color_saturation": float(next_cg["saturation"]),
                                                "hd2d_color_contrast": float(next_cg["contrast"]),
                                                "hd2d_sky_horizon_mix": float(next_at["sky_horizon_mix"]),
                                                "hd2d_sun_shaft_intensity": float(next_at["sun_shaft_intensity"]),
                                                "hd2d_sun_azimuth_deg": float(next_at["sun_azimuth_deg"]),
                                                "hd2d_weather_sheen": float(next_at["weather_sheen"]),
                                                "reasons": ["hd2d_camera_change"],
                                            })
                                            resp = {"jsonrpc": "2.0", "id": rid, "result": ok_res}
                            elif method in ("clear_camera_override", "clear_point_lights", "clear_spot_lights", "reset_fx_scene", "clear_custom_shader", "reset_profiler_metrics"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                elif set(params.keys()) - {"dry_run"}:
                                    if bool(params.get("dry_run", False)) or "dry_run" in params:
                                        self.dry_run_rejected_count += 1
                                    msg = f"{method} does not accept parameters" if method == "reset_profiler_metrics" else f"{method} accepts no extra parameters"
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": msg}}
                                elif bool(params.get("dry_run", False)):
                                    self.dry_run_passed_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"ok": True, "accepted": False, "dry_run": True}}
                                elif method == "clear_camera_override":
                                    self.camera_override_active = False
                                    self.camera_zoom = 1.0
                                    self.camera_pan_x = 0.0
                                    self.camera_pan_y = 0.0
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "cleared": True}}
                                elif method == "reset_fx_scene":
                                    self.camera_override_active = False
                                    self.camera_zoom = 1.0
                                    self.camera_pan_x = 0.0
                                    self.camera_pan_y = 0.0
                                    self.ecs_point_lights = []
                                    self.ecs_spot_lights = []
                                    self.ecs_boss_auras = []
                                    self.ecs_particle_count = 0
                                    self.custom_shader_active = False
                                    self.custom_shader_path = ""
                                    self.custom_shader_last_error = ""
                                    self.shader_tuning = {"bloom_boost": 0.0, "vignette_strength": 0.0, "grade_warmth": 0.0}
                                    self.shader_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                    self.hd2d_camera = {
                                        "active": False,
                                        "pitch_tilt_deg": 0.0,
                                        "fov_deg": 45.0,
                                        "camera_height": 180.0,
                                        "dof_focal_distance": 180.0,
                                        "dof_strength": 0.0,
                                        "horizon_fog_density": 0.0,
                                        "ground_shadow_strength": 0.0,
                                        "shadow_softness": 0.0,
                                        "ambient_contrast": 1.0,
                                    }
                                    self.sprite_rim = {
                                        "intensity": 0.0,
                                        "thickness_px": 1.5,
                                        "r": 1.0,
                                        "g": 0.92,
                                        "b": 0.72,
                                        "angle_deg": 45.0,
                                    }
                                    self.dof_bloom = {
                                        "focal_y": 0.50,
                                        "focal_band": 1.00,
                                        "bloom_threshold": 0.78,
                                        "bloom_knee": 0.15,
                                    }
                                    self.color_grade = {
                                        "vignette_strength": 0.00,
                                        "shadow_tint_r": 1.00,
                                        "shadow_tint_g": 1.00,
                                        "shadow_tint_b": 1.00,
                                        "saturation": 1.00,
                                        "contrast": 1.00,
                                    }
                                    self.atmosphere = {
                                        "sky_horizon_mix": 0.00,
                                        "sun_shaft_intensity": 0.00,
                                        "sun_azimuth_deg": 45.0,
                                        "weather_sheen": 0.00,
                                    }
                                    self.hd2d_camera_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                    self.look_bundle_name = ""
                                    self.camera_track = {
                                        "active": False,
                                        "beat": "none",
                                        "custom": False,
                                        "loop": False,
                                        "current_frame": 0,
                                        "total_frames": 0,
                                        "keyframe_count": 0,
                                        "keyframes": [],
                                        "triggered_by_boss": False,
                                        "triggered_rule_id": "",
                                        "priority": 0,
                                        "blend_frames_total": 0,
                                        "blend_frames_remaining": 0,
                                    }
                                    self.boss_rules = []
                                    self.ambient_rig_override = None
                                    self.active_weather = "clear"
                                    self.render_layers = {
                                        "lights": True,
                                        "particles": True,
                                        "shockwaves": True,
                                        "weather": True,
                                        "custom_shader": True,
                                    }
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "reset": True}}
                                elif method == "clear_custom_shader":
                                    self.custom_shader_active = False
                                    self.custom_shader_path = ""
                                    self.custom_shader_last_error = ""
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "cleared": True}}
                                elif method == "reset_profiler_metrics":
                                    self.peak_lights = 0
                                    self.peak_particles = 0
                                    self.peak_shockwaves = 0
                                    self.peak_auras = 0
                                    self.total_events_dispatched = 0
                                    self.pool_eviction_count = 0
                                    self.scratch_high_water_pct = 0.0
                                    self.match_arena_peak_bytes = 0
                                    self.profiler_reset_active = True
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "reset": True}}
                                elif method == "clear_point_lights":
                                    self.ecs_point_lights = []
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "cleared": True}}
                                else:
                                    self.ecs_spot_lights = []
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True, "cleared": True}}
                            elif method == "set_render_layers":
                                if not self.supports_sprint3_wave_b:
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                                elif "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "set_render_layers dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    allowed_keys = ("preset", "lights", "particles", "shockwaves", "weather", "custom_shader", "dry_run")
                                    non_dry_keys = [pk for pk in params if pk != "dry_run"]
                                    preset_masks = {
                                        "full": {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True},
                                        "lights_only": {"lights": True, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False},
                                        "clean_fx": {"lights": False, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False},
                                        "particles_only": {"lights": False, "particles": True, "shockwaves": False, "weather": False, "custom_shader": False},
                                    }
                                    if not isinstance(params, dict) or not non_dry_keys:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                            "code": -32602,
                                            "message": "set_render_layers requires preset or at least one layer boolean",
                                        }}
                                    else:
                                        bad_err = ""
                                        next_rl = dict(self.render_layers)
                                        for pk in params:
                                            if pk not in allowed_keys:
                                                bad_err = f"Unknown set_render_layers parameter: {pk}"
                                                break
                                        if not bad_err and "preset" in params:
                                            pv_preset = params["preset"]
                                            if not isinstance(pv_preset, str) or pv_preset not in preset_masks:
                                                bad_err = "Invalid set_render_layers preset (expected full, lights_only, clean_fx, particles_only)"
                                            else:
                                                next_rl = dict(preset_masks[pv_preset])
                                        if not bad_err:
                                            for pk, pv in params.items():
                                                if pk in ("preset", "dry_run"):
                                                    continue
                                                if not isinstance(pv, bool):
                                                    bad_err = f"set_render_layers {pk} must be a boolean"
                                                    break
                                                next_rl[pk] = pv
                                        if bad_err:
                                            if is_dry_run or "dry_run" in params:
                                                self.dry_run_rejected_count += 1
                                            resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": bad_err}}
                                        elif is_dry_run:
                                            self.dry_run_passed_count += 1
                                            resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                                "ok": True,
                                                "accepted": False,
                                                "dry_run": True,
                                                "render_layers": next_rl,
                                            }}
                                        else:
                                            self.render_layers = next_rl
                                            resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                                "accepted": True,
                                                "render_layers": dict(self.render_layers),
                                            }}
                            elif method == "set_custom_shader":
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "set_custom_shader dry_run must be a boolean"}}
                                elif "shader_name" in params:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    sname = str(params.get("shader_name") or "")
                                    stem = sname[:-5] if len(sname) > 5 and sname.endswith(".glsl") else sname
                                    bad_name = (not stem) or ("/" in sname) or ("\\" in sname) or (".." in sname)
                                    match = None if bad_name else next(
                                        (s for s in self.mod_shaders if s["name"] == stem and s.get("valid", True)),
                                        None,
                                    )
                                    if match is None:
                                        if is_dry_run:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {
                                            "code": -32602,
                                            "message": f"Invalid mod shader_name: {sname}",
                                        }}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "validation_ok": True,
                                            "shader_valid": True,
                                            "path": str(match["path"]),
                                        }}
                                    else:
                                        self.custom_shader_active = True
                                        self.custom_shader_path = str(match["path"])
                                        self.custom_shader_last_error = ""
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "validation_ok": True,
                                            "path": self.custom_shader_path,
                                        }}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    cpath = str(params.get("path") or "<inline>")
                                    if is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "validation_ok": True,
                                            "shader_valid": True,
                                            "path": cpath,
                                        }}
                                    else:
                                        self.custom_shader_active = True
                                        self.custom_shader_path = cpath
                                        self.custom_shader_last_error = ""
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "validation_ok": True,
                                            "path": cpath,
                                        }}
                            elif method == "set_shader_uniforms":
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "set_shader_uniforms dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    su_keys = {"bloom_boost", "vignette_strength", "grade_warmth"}
                                    unknown_su = set(params.keys()) - (su_keys | {"dry_run", "morph_frames"})
                                    provided_su = [k for k in su_keys if k in params]
                                    su_err = ""
                                    if unknown_su:
                                        su_err = f"Unknown set_shader_uniforms parameter(s): {sorted(unknown_su)}"
                                    elif not provided_su:
                                        su_err = "set_shader_uniforms requires at least one of bloom_boost, vignette_strength, grade_warmth"
                                    next_tuning = dict(self.shader_tuning)
                                    bounds = {"bloom_boost": (0.0, 2.0), "vignette_strength": (0.0, 1.0), "grade_warmth": (-1.0, 1.0)}
                                    if not su_err:
                                        for k in provided_su:
                                            v = params[k]
                                            lo, hi = bounds[k]
                                            if isinstance(v, bool) or not isinstance(v, (int, float)) or not (lo <= float(v) <= hi):
                                                su_err = f"Invalid {k} ({v})"
                                                break
                                            next_tuning[k] = float(v)
                                    eff_morph = 0
                                    if not su_err and "morph_frames" in params:
                                        mf_val = params["morph_frames"]
                                        if isinstance(mf_val, bool) or not isinstance(mf_val, int) or not (0 <= mf_val <= 300):
                                            su_err = "Invalid set_shader_uniforms morph_frames (expected integer in 0..300)"
                                        else:
                                            eff_morph = int(mf_val)
                                    if su_err:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": su_err}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            **next_tuning,
                                            "morph_frames": eff_morph,
                                        }}
                                    else:
                                        if eff_morph == 0:
                                            self.shader_tuning = next_tuning
                                            self.shader_morph = {"active": False, "remaining_frames": 0, "total_frames": 0, "progress_pct": 0.0}
                                        else:
                                            self.shader_morph = {
                                                "active": True,
                                                "remaining_frames": eff_morph,
                                                "total_frames": eff_morph,
                                                "progress_pct": 0.0,
                                            }
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            **next_tuning,
                                            "morph_frames": eff_morph,
                                        }}
                            elif method in ("trigger_weather", "set_weather"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    wkind = str(params.get("weather") or "")
                                    wint = params.get("intensity", 1.0)
                                    valid_w = (
                                        wkind in ("clear", "stadium_rain", "dusk_floodlights", "golden_overdrive", "stadium_snow", "dusk_sunset", "night_championship", "fog_derby")
                                        and not isinstance(wint, bool)
                                        and isinstance(wint, (int, float))
                                        and (0.0 <= float(wint) <= 1.0)
                                    )
                                    if not valid_w:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"Invalid weather params: {wkind}"}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "ok": True,
                                            "accepted": False,
                                            "dry_run": True,
                                            "weather": wkind,
                                            "intensity": float(wint),
                                        }}
                                    else:
                                        self.active_weather = wkind
                                        self.ambient_rig_override = None
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "weather": wkind,
                                        }}
                            elif method == "trigger_boss_moment":
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "trigger_boss_moment dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    arch = str(params.get("archetype") or "overdrive_aura")
                                    if arch not in studio.SUPERVISORY_BOSS_ARCHETYPE_BANNERS:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"Unsupported archetype: {arch}"}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {"ok": True, "accepted": False, "dry_run": True, "archetype": arch}}
                                    else:
                                        banner = studio.SUPERVISORY_BOSS_ARCHETYPE_BANNERS[arch]
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": {
                                            "accepted": True,
                                            "archetype": arch,
                                            "banner": {
                                                "en": banner["en"],
                                                "ar": banner["ar"],
                                                "ja": banner["ja"],
                                                "ar_is_rtl": banner["ar_is_rtl"],
                                            },
                                        }}
                            elif method == "set_environment_lighting":
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": "set_environment_lighting dry_run must be a boolean"}}
                                else:
                                    is_dry_run = bool(params.get("dry_run", False))
                                    allowed_env = {
                                        "dry_run", "ambient_rig", "morph_frames",
                                        "ambient_r", "ambient_g", "ambient_b", "ambient_intensity",
                                        "flash_alpha", "flash_r", "flash_g", "flash_b",
                                        "vignette_boost", "desaturate", "chromatic_pulse", "contrast_boost",
                                    }
                                    env_err = ""
                                    unknown_env = set(params.keys()) - allowed_env
                                    if unknown_env:
                                        env_err = f"Unknown set_environment_lighting parameter: {sorted(unknown_env)[0]}"
                                    has_rig = False
                                    rig_str = "daylight"
                                    if not env_err and "ambient_rig" in params:
                                        rv = params["ambient_rig"]
                                        if not isinstance(rv, str) or rv not in studio.SUPERVISORY_AMBIENT_RIG_PRESETS:
                                            env_err = "Invalid set_environment_lighting ambient_rig (expected daylight|floodlight_night|sunset_amber|overcast_fog)"
                                        else:
                                            has_rig = True
                                            rig_str = rv
                                    eff_morph = 0
                                    if not env_err and "morph_frames" in params:
                                        mv = params["morph_frames"]
                                        if isinstance(mv, bool) or not isinstance(mv, int) or not (0 <= mv <= 300):
                                            env_err = "Invalid set_environment_lighting morph_frames (expected integer in 0..300)"
                                        else:
                                            eff_morph = int(mv)
                                    if env_err:
                                        if is_dry_run or "dry_run" in params:
                                            self.dry_run_rejected_count += 1
                                        resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": env_err}}
                                    elif is_dry_run:
                                        self.dry_run_passed_count += 1
                                        out_dr = {"ok": True, "accepted": False, "dry_run": True, "morph_frames": eff_morph}
                                        if has_rig:
                                            out_dr["ambient_rig"] = rig_str
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": out_dr}
                                    else:
                                        if has_rig:
                                            self.ambient_rig_override = rig_str
                                        out_ok = {"accepted": True, "morph_frames": eff_morph}
                                        if has_rig:
                                            out_ok["ambient_rig"] = rig_str
                                        resp = {"jsonrpc": "2.0", "id": rid, "result": out_ok}
                            elif method in ("spawn_point_light", "trigger_particle_burst", "set_shader_preset"):
                                if "dry_run" in params and not isinstance(params.get("dry_run"), bool):
                                    self.dry_run_rejected_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32602, "message": f"{method} dry_run must be a boolean"}}
                                elif bool(params.get("dry_run", False)):
                                    self.dry_run_passed_count += 1
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"ok": True, "accepted": False, "dry_run": True}}
                                else:
                                    resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True}}
                            else:
                                resp = {"jsonrpc": "2.0", "id": rid, "result": {"accepted": True}}
                        else:
                            resp = {"jsonrpc": "2.0", "id": rid, "error": {"code": -32601, "message": "Method not found"}}
                        conn.sendall((json.dumps(resp) + "\n").encode("utf-8"))

    def close(self):
        self._stop.set()
        try:
            self._sock.close()
        except OSError:
            pass
        self._thread.join(timeout=2.0)


@unittest.skipIf(studio is None, "Studio module not created yet")
class LiveEngineSupervisorClientTests(unittest.TestCase):
    def test_loopback_host_validation_rejects_remote_hosts(self):
        client = studio.LiveEngineSupervisorClient()
        self.assertEqual(client.validate_loopback_host("127.0.0.1"), "127.0.0.1")
        self.assertEqual(client.validate_loopback_host("localhost"), "127.0.0.1")
        with self.assertRaises(studio.ValidationError):
            client.connect("192.168.1.10", 47820)
        with self.assertRaises(studio.ValidationError):
            client.connect("example.com", 47820)

    def test_jsonrpc_telemetry_lockout_and_live_mutations(self):
        srv = _MockSupervisoryRpcServer(original_rules_locked=True)
        client = studio.LiveEngineSupervisorClient()
        try:
            ping = client.connect("127.0.0.1", srv.port)
            self.assertTrue(ping["pong"])
            self.assertEqual(ping["protocol_version"], 1)
            self.assertTrue(ping["original_rules_locked"])

            snap = client.get_telemetry()
            self.assertEqual(snap["arenas"]["cached_stage_slices"], 34)
            self.assertEqual(snap["ecs"]["point_lights"], 2)

            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.set_environment_lighting(ambient_r=0.5)
            self.assertTrue(ctx.exception.is_original_locked_out)
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            self.assertTrue(client.set_environment_lighting(ambient_r=0.8, vignette_boost=0.3)["accepted"])
            self.assertTrue(client.spawn_point_light(entity_id=100001, x=64.0, y=80.0, radius=120.0)["accepted"])
            self.assertTrue(client.trigger_particle_burst(x=128.0, y=120.0, count=32)["accepted"])
            self.assertTrue(client.set_shader_preset("ntsc_warm", warmth=0.35)["accepted"])
            self.assertTrue(client.trigger_boss_moment("overdrive_aura")["accepted"])
            self.assertTrue(client.clear_point_lights()["accepted"])

            sub = client.subscribe_telemetry(interval_frames=2)
            self.assertTrue(sub["subscribed"])
            self.assertEqual(sub["interval_frames"], 2)
            # Subscribe emitted an interleaved telemetry.frame notification already buffered
            self.assertGreaterEqual(len(client.notifications), 1)
            client.poll_notifications()
            self.assertFalse(client.unsubscribe_telemetry()["subscribed"])
        finally:
            client.disconnect()
            srv.close()


    def test_supervisory_launch_command_builder_and_managed_process_teardown(self):
        port = studio.reserve_supervisory_loopback_port()
        self.assertGreaterEqual(port, 1)
        self.assertLessEqual(port, 65535)
        kit = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"

        sdl_cmd = studio.build_supervisory_launch_command(
            kit, port=port, host="sdl", renderer="gl", difficulty="story", language="ar"
        )
        self.assertIn("--supervisory-port", sdl_cmd["command"])
        self.assertIn(str(port), sdl_cmd["command"])
        self.assertIn("--renderer", sdl_cmd["command"])
        self.assertIn("gl", sdl_cmd["command"])
        self.assertIn("--difficulty", sdl_cmd["command"])
        self.assertIn("story", sdl_cmd["command"])
        self.assertIn("--lang", sdl_cmd["command"])

        win_cmd = studio.build_supervisory_launch_command(
            kit, port=port, host="win32", renderer="sw", difficulty="hard", language="en"
        )
        self.assertIn("--language", win_cmd["command"])
        self.assertIn("hard", win_cmd["command"])

        class _FakeProc:
            def __init__(self):
                self.returncode = None
                self.terminated = False
                self.killed = False
                self.waited = False

            def poll(self):
                return self.returncode

            def terminate(self):
                self.terminated = True
                self.returncode = 0

            def kill(self):
                self.killed = True
                self.returncode = -9

            def wait(self, timeout=None):
                self.waited = True
                return 0

        mgr = studio.ManagedSupervisoryEngineProcess()
        fake = mgr.start(sdl_cmd["command"], port=port, spawner=lambda _cmd, cwd=None: _FakeProc())
        self.assertTrue(mgr.is_running())
        mgr.stop()
        self.assertFalse(mgr.is_running())
        self.assertTrue(fake.terminated)
        self.assertTrue(fake.waited)
        self.assertFalse(fake.killed)

    def test_ring_buffer_handles_profiler_and_legacy_payloads(self):
        ring = studio.SupervisoryTelemetryRingBuffer(maxlen=16)
        # Legacy telemetry without `profiler` key
        legacy = {
            "frame_index": 1,
            "fps": 60.0,
            "arenas": {
                "frame_scratch": {"capacity_bytes": 65536, "used_bytes": 4096, "peak_bytes": 16384},
                "match_persistent": {"capacity_bytes": 1048576, "used_bytes": 262144, "peak_bytes": 262144},
            },
        }
        s1 = ring.push(legacy)
        self.assertFalse(s1["has_profiler"])
        self.assertEqual(s1["sample_count"], 1)
        self.assertAlmostEqual(s1["latest_fs_pct"], 25.0, places=3)
        self.assertAlmostEqual(s1["latest_mp_pct"], 25.0, places=3)

        # Wave-A telemetry with `profiler` history + breakdown
        for idx in range(2, 24):
            snap = {
                "frame_index": idx,
                "fps": 60.1,
                "arenas": legacy["arenas"],
                "profiler": {
                    "sim_us": 800.0,
                    "ecs_us": 500.0,
                    "render_us": 2100.0 + idx * 10.0,
                    "audio_us": 250.0,
                    "frame_total_us": 3650.0 + idx * 10.0,
                },
            }
            s2 = ring.push(snap)
        self.assertTrue(s2["has_profiler"])
        self.assertEqual(s2["sample_count"], 16)
        self.assertGreater(s2["p95_frame_us"], s2["avg_frame_us"])
        self.assertGreater(s2["latest_frame_total_us"], 3800.0)

        # Explicit frame_history_us array seeds bounded ring
        ring.clear()
        s3 = ring.push({
            "frame_index": 50,
            "arenas": legacy["arenas"],
            "profiler": {
                "sim_us": 700.0,
                "ecs_us": 400.0,
                "render_us": 1900.0,
                "audio_us": 200.0,
                "frame_total_us": 3200.0,
                "frame_history_us": [float(3000 + i * 25) for i in range(40)],
            },
        })
        self.assertTrue(s3["has_profiler"])
        self.assertEqual(s3["profiler_sample_count"], 16)

    def test_reload_mod_pack_client_rpc_and_lockout(self):
        srv = _MockSupervisoryRpcServer(original_rules_locked=True)
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.reload_mod_pack(Path("examples/classic_mod_kit"), force=True)
            self.assertTrue(ctx.exception.is_original_locked_out)
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            res = client.reload_mod_pack(Path("examples/classic_mod_kit"), force=False)
            self.assertTrue(res["reloaded"])
            self.assertFalse(res["rolled_back"])
            self.assertIn("manifest.json", res["changed_files"])
            reload_reqs = [r for r in srv.received_requests if r.get("method") == "reload_mod_pack"]
            self.assertEqual(len(reload_reqs), 2)
            self.assertTrue(reload_reqs[0]["params"]["force"])
            self.assertFalse(reload_reqs[1]["params"]["force"])
        finally:
            client.disconnect()
            srv.close()


    def test_wave_c_weather_and_spotlight_rpc_and_lockout(self):
        srv = _MockSupervisoryRpcServer(original_rules_locked=True)
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for fn in (
                lambda: client.trigger_weather("stadium_snow", intensity=0.9),
                lambda: client.spawn_spot_light(entity_id=100002, x=64.0, y=24.0, range=220.0),
                lambda: client.clear_spot_lights(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertTrue(ctx.exception.is_original_locked_out)
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            for wmode in ("stadium_snow", "dusk_sunset", "night_championship", "clear"):
                wres = client.trigger_weather(wmode, intensity=0.85 if wmode != "clear" else 0.0)
                self.assertTrue(wres["accepted"])
                self.assertEqual(wres["weather"], wmode)
            self.assertTrue(
                client.spawn_spot_light(
                    entity_id=100003,
                    x=192.0,
                    y=24.0,
                    direction_rad=1.9,
                    cone_half_angle_rad=0.4,
                    softness=0.35,
                    range=240.0,
                    intensity=1.6,
                )["accepted"]
            )
            self.assertTrue(client.clear_spot_lights()["accepted"])
        finally:
            client.disconnect()
            srv.close()


    def test_wave_d_custom_shader_rpc_and_lockout(self):
        srv = _MockSupervisoryRpcServer(original_rules_locked=True)
        client = studio.LiveEngineSupervisorClient()
        bloom = Path(__file__).resolve().parent.parent / "examples" / "rebirth_showcase_kit" / "shaders" / "night_stadium_bloom.glsl"
        try:
            client.connect("127.0.0.1", srv.port)
            for fn in (
                lambda: client.set_custom_shader(path=bloom),
                lambda: client.clear_custom_shader(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertTrue(ctx.exception.is_original_locked_out)
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            set_res = client.set_custom_shader(path=bloom)
            self.assertTrue(set_res["accepted"])
            self.assertTrue(set_res["validation_ok"])
            self.assertIn("night_stadium_bloom.glsl", set_res["path"])
            clr_res = client.clear_custom_shader()
            self.assertTrue(clr_res["accepted"])
            self.assertTrue(clr_res["cleared"])
        finally:
            client.disconnect()
            srv.close()


    def test_sprint3_wave_a_event_trace_rpc_and_fallback(self):
        # Legacy host (-32601) falls back cleanly to {}
        srv_legacy = _MockSupervisoryRpcServer(original_rules_locked=True, supports_event_trace=False)
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.get_event_trace(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        # Modern host returns full trace + since_sequence filtering even when Original locked
        srv = _MockSupervisoryRpcServer(original_rules_locked=True, include_wave_d=True, supports_event_trace=True)
        try:
            client.connect("127.0.0.1", srv.port)
            full_trace = client.get_event_trace()
            self.assertEqual(full_trace["returned_count"], 16)
            self.assertEqual(full_trace["total_emitted"], 16)
            self.assertEqual(full_trace["script_hooks"]["rules_loaded"], 6)

            filtered = client.get_event_trace(since_sequence=10)
            self.assertEqual(filtered["since_sequence"], 10)
            self.assertEqual(filtered["returned_count"], 6)
            self.assertEqual([e["sequence"] for e in filtered["events"]], [11, 12, 13, 14, 15, 16])
        finally:
            client.disconnect()
            srv.close()


    def test_sprint3_wave_b_camera_ecs_manifest_and_reset_rpc(self):
        # Legacy host (-32601) returns {} for read-only Wave B/C/D discovery RPCs
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.get_foundation_manifest(), {})
            self.assertEqual(client.get_replay_fx_keyframes(), {})
            self.assertEqual(client.inspect_ecs_entities(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        # Modern host: Original allows read-only manifest/keyframes/ECS inspect, locks mutations (-32001)
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            manifest = client.get_foundation_manifest()
            self.assertEqual(manifest["max_point_lights"], 32)
            self.assertEqual(manifest["max_lighting_keyframes"], 8)
            self.assertIn("u_time_sec", manifest["supported_shader_uniforms"])
            kfs = client.get_replay_fx_keyframes(since_sequence=20)
            self.assertEqual(kfs["returned_count"], 2)
            self.assertEqual([k["step_sequence"] for k in kfs["keyframes"]], [30, 40])
            ecs_orig = client.inspect_ecs_entities()
            self.assertEqual(len(ecs_orig["point_lights"]), 1)
            self.assertFalse(ecs_orig["camera_override_active"])

            for fn in (
                lambda: client.set_camera_override(zoom=1.25, pan_x=16.0, pan_y=-12.0),
                lambda: client.clear_camera_override(),
                lambda: client.reset_fx_scene(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertEqual(ctx.exception.code, -32001)

            # Rebirth unlocked -> camera director + ECS inspector + reset_fx_scene work end-to-end
            srv.original_rules_locked = False
            cam_res = client.set_camera_override(zoom=1.25, pan_x=16.0, pan_y=-12.0)
            self.assertTrue(cam_res["accepted"])
            self.assertAlmostEqual(cam_res["zoom"], 1.25, places=3)
            ecs_cam = client.inspect_ecs_entities()
            self.assertTrue(ecs_cam["camera_override_active"])
            self.assertAlmostEqual(ecs_cam["camera_override"]["pan_x"], 16.0, places=3)

            clr_res = client.clear_camera_override()
            self.assertTrue(clr_res["cleared"])
            self.assertFalse(client.inspect_ecs_entities()["camera_override_active"])

            rst_res = client.reset_fx_scene()
            self.assertTrue(rst_res["reset"])
            ecs_after = client.inspect_ecs_entities()
            self.assertEqual(len(ecs_after["point_lights"]), 0)
            self.assertEqual(len(ecs_after["spot_lights"]), 0)
            self.assertEqual(ecs_after["particle_count"], 0)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint3_wave_c_shader_uniforms_and_fallback(self):
        # Legacy host (-32601) returns {}
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.get_active_shader_uniforms(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        # Modern host: neutral zeroed uniforms in Original mode, live values in Rebirth mode
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            u_orig = client.get_active_shader_uniforms()
            self.assertEqual(u_orig["active_emitter_count"], 0)
            self.assertAlmostEqual(u_orig["chromatic_pulse"], 0.0, places=4)
            self.assertAlmostEqual(u_orig["u_boss_intensity"], 0.0, places=4)

            srv.original_rules_locked = False
            u_mod = client.get_active_shader_uniforms()
            self.assertEqual(u_mod["active_emitter_count"], 2)
            self.assertAlmostEqual(u_mod["u_ball_uv"][0], 0.64, places=2)
            self.assertAlmostEqual(u_mod["chromatic_pulse"], 0.35, places=2)
            self.assertAlmostEqual(u_mod["lighting_schedule_progress_pct"], 52.0, places=1)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint3_wave_d_emitter_profiles_and_trigger_rpc(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.list_emitter_profiles(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            profs = client.list_emitter_profiles()
            self.assertEqual(profs["count"], 2)
            ids = [pf["id"] for pf in profs["profiles"]]
            self.assertIn("gold_spark_burst", ids)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.trigger_particle_emitter("gold_spark_burst", x=128.0, y=120.0)
            self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            trig = client.trigger_particle_emitter("gold_spark_burst", x=128.0, y=120.0, attached_player_id=10)
            self.assertTrue(trig["accepted"])
            self.assertEqual(trig["emitter_id"], "gold_spark_burst")

            with self.assertRaises(studio.SupervisoryRpcError) as ctx2:
                client.trigger_particle_emitter("unknown_emitter_id")
            self.assertEqual(ctx2.exception.code, -32602)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint4_wave_a_pitch_zones_rpc_and_fallback(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.list_pitch_zones(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            zones_orig = client.list_pitch_zones()
            self.assertEqual(zones_orig["count"], 1)
            self.assertEqual(zones_orig["zones"][0]["id"], "penalty_box_surge")
            for fn in (
                lambda: client.set_pitch_zone("z_new", 96, 160, 72, 168),
                lambda: client.clear_pitch_zones(),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            set_res = client.set_pitch_zone(
                "center_zone",
                96,
                160,
                72,
                168,
                archetype="overdrive_aura",
                emitter_id="gold_spark_burst",
            )
            self.assertTrue(set_res["accepted"])
            self.assertEqual(set_res["id"], "center_zone")
            self.assertEqual(client.list_pitch_zones()["count"], 2)

            clr_res = client.clear_pitch_zones()
            self.assertTrue(clr_res["cleared"])
            self.assertEqual(client.list_pitch_zones()["count"], 0)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint4_wave_b_export_fx_scene_json_and_fallback(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.export_fx_scene_json(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            exp = client.export_fx_scene_json()
            self.assertEqual(exp["schema_version"], 1)
            parsed = json.loads(exp["json"])
            self.assertEqual(parsed["pitch_zones"][0]["id"], "penalty_box_surge")
            snap = client.get_telemetry()
            self.assertEqual(snap["weather_blend_pct"], 0.0)
            self.assertEqual(snap["script_hooks"]["last_triggered_pitch_zone"], "penalty_box_surge")
        finally:
            client.disconnect()
            srv.close()


    def test_sprint4_wave_c_verify_all_offline_wires_new_6502_gates(self):
        import importlib.util
        vao_path = Path(__file__).resolve().parent / "verify_all_offline.py"
        spec = importlib.util.spec_from_file_location("verify_all_offline", vao_path)
        vao = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(vao)
        with tempfile.TemporaryDirectory() as tmp:
            fake_root = Path(tmp) / "repo"
            fake_root.mkdir()
            fake_build = Path(tmp) / "build"
            fake_build.mkdir()
            for fn_name in (
                "run_aerial_cancellations_differential_if_available",
                "run_subs_fouls_xp_differential_if_available",
                "run_keeper_special_power_differential_if_available",
                "run_ai_and_outlet_differential_if_available",
                "run_tactics_formations_differential_if_available",
            ):
                status, detail = getattr(vao, fn_name)(fake_root, fake_build)
                self.assertEqual(status, "SKIPPED")
                self.assertIn("SKIPPED" if "SKIPPED" in detail else "Captain-Majid-analysis", detail)

    def test_sprint4_wave_d_import_fx_scene_json_lockout_and_atomicity(self):
        srv_locked = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_locked.port)
            snap_locked = client.get_telemetry()
            self.assertEqual(snap_locked["tension_scalar"], 1.0)
            self.assertIn("p99_frame_us", snap_locked["profiler"])
            self.assertAlmostEqual(float(snap_locked["profiler"]["within_60hz_budget_pct"]), 99.4, places=1)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.import_fx_scene_json('{"schema_version": 1, "pitch_zones": []}')
            self.assertTrue(ctx.exception.is_original_locked_out)
        finally:
            client.disconnect()
            srv_locked.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            snap = client.get_telemetry()
            self.assertAlmostEqual(float(snap["tension_scalar"]), 1.24, places=2)
            before_zones = client.list_pitch_zones()["zones"]
            with self.assertRaises(studio.SupervisoryRpcError) as ctx_bad:
                client.import_fx_scene_json("{not valid json")
            self.assertEqual(ctx_bad.exception.code, -32602)
            self.assertEqual(client.list_pitch_zones()["zones"], before_zones)

            exp = client.export_fx_scene_json()
            doc = json.loads(exp["json"])
            doc["pitch_zones"].append({
                "id": "wave_d_imported_zone",
                "min_x": 64,
                "max_x": 144,
                "min_y": 48,
                "max_y": 192,
                "require_possession": False,
                "cooldown_frames": 30,
                "archetype": "overdrive_aura",
                "emitter_id": "goal_fountain_gold",
                "enabled": True,
            })
            imp = client.import_fx_scene_json(json.dumps(doc))
            self.assertTrue(imp["accepted"])
            self.assertEqual(imp["pitch_zones_count"], 2)
            zids = [z["id"] for z in client.list_pitch_zones()["zones"]]
            self.assertIn("wave_d_imported_zone", zids)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint5_wave_b_set_render_layers_rpc_lockout_and_validation(self):
        srv_locked = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_locked.port)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                client.set_render_layers(lights=False)
            self.assertTrue(ctx.exception.is_original_locked_out)
        finally:
            client.disconnect()
            srv_locked.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            for bad_kwargs in (
                {},
                {"lights": "false"},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    client.set_render_layers(**bad_kwargs)
                self.assertEqual(bad_ctx.exception.code, -32602)

            res = client.set_render_layers(lights=False, custom_shader=False)
            self.assertTrue(res["accepted"])
            self.assertFalse(res["render_layers"]["lights"])
            self.assertFalse(res["render_layers"]["custom_shader"])
            self.assertTrue(res["render_layers"]["particles"])

            snap = client.get_telemetry()
            self.assertFalse(snap["render_layers"]["lights"])
            self.assertFalse(snap["render_layers"]["custom_shader"])
            self.assertTrue(snap["render_layers"]["weather"])

            client.reset_fx_scene()
            snap_after = client.get_telemetry()
            self.assertEqual(
                snap_after["render_layers"],
                {"lights": True, "particles": True, "shockwaves": True, "weather": True, "custom_shader": True},
            )
        finally:
            client.disconnect()
            srv.close()


    def test_sprint5_wave_c_export_replay_fx_json_and_render_layer_presets(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.export_replay_fx_json(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv_orig.port)
            exp = client.export_replay_fx_json()
            self.assertEqual(exp["schema_version"], 1)
            self.assertEqual(exp["keyframe_count"], 4)
            doc = json.loads(exp["json"])
            self.assertEqual(doc["keyframe_count"], 4)
            self.assertEqual(len(doc["keyframes"]), 4)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                client.set_render_layers(preset="lights_only")
            self.assertTrue(lock_ctx.exception.is_original_locked_out)
        finally:
            client.disconnect()
            srv_orig.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.set_render_layers(preset="invalid_layer_preset")
            self.assertEqual(bad_ctx.exception.code, -32602)

            p_lights = client.set_render_layers(preset="lights_only")["render_layers"]
            self.assertEqual(
                p_lights,
                {"lights": True, "particles": False, "shockwaves": False, "weather": False, "custom_shader": False},
            )
            p_clean_weather = client.set_render_layers(preset="clean_fx", weather=True)["render_layers"]
            self.assertEqual(
                p_clean_weather,
                {"lights": False, "particles": False, "shockwaves": False, "weather": True, "custom_shader": False},
            )
            p_particles = client.set_render_layers(preset="particles_only")["render_layers"]
            self.assertEqual(
                p_particles,
                {"lights": False, "particles": True, "shockwaves": False, "weather": False, "custom_shader": False},
            )
            p_full = client.set_render_layers(preset="full")["render_layers"]
            self.assertTrue(all(p_full.values()))
        finally:
            client.disconnect()
            srv.close()


    def test_sprint5_wave_d_list_mod_shaders_atomic_swap_and_reset_profiler(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.list_mod_shaders(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv_orig.port)
            ms_orig = client.list_mod_shaders()
            self.assertEqual(
                [s["name"] for s in ms_orig["shaders"]],
                ["night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"],
            )
            with self.assertRaises(studio.SupervisoryRpcError) as lock_rst:
                client.reset_profiler_metrics()
            self.assertTrue(lock_rst.exception.is_original_locked_out)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_sh:
                client.set_custom_shader(shader_name="retro_scanlines_vignette.glsl")
            self.assertTrue(lock_sh.exception.is_original_locked_out)
        finally:
            client.disconnect()
            srv_orig.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_wave_d=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            self.assertTrue(client.set_custom_shader(shader_name="night_stadium_bloom.glsl")["accepted"])
            with self.assertRaises(studio.SupervisoryRpcError) as bad_sh:
                client.set_custom_shader(shader_name="../outside.glsl")
            self.assertEqual(bad_sh.exception.code, -32602)
            self.assertEqual(client.get_telemetry()["custom_shader"]["path"], "shaders/night_stadium_bloom.glsl")

            sw = client.set_custom_shader(shader_name="retro_scanlines_vignette.glsl")
            self.assertTrue(sw["accepted"])
            self.assertEqual(client.get_telemetry()["custom_shader"]["path"], "shaders/retro_scanlines_vignette.glsl")
            sw_gold = client.set_custom_shader(shader_name="stadium_golden_hour.glsl")
            self.assertTrue(sw_gold["accepted"])
            self.assertEqual(client.get_telemetry()["custom_shader"]["path"], "shaders/stadium_golden_hour.glsl")

            rst = client.reset_profiler_metrics()
            self.assertTrue(rst["accepted"])
            snap = client.get_telemetry()
            self.assertEqual(snap["arena_telemetry"]["peak_lights"], 0)
            self.assertEqual(snap["arena_telemetry"]["peak_particles"], 0)
            self.assertEqual(snap["profiler"]["min_frame_us"], 0)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint6_wave_a_ecs_summary_digest_and_manifest_presets(self):
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_wave_d=False,
            supports_sprint3_wave_b=False,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_legacy.port)
            self.assertEqual(client.get_ecs_entity_summary(), {})
        finally:
            client.disconnect()
            srv_legacy.close()

        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv_orig.port)
            sum_orig = client.get_ecs_entity_summary()
            self.assertTrue(sum_orig["original_rules_locked"])
            self.assertEqual(sum_orig["fx_scene_digest"], "cbf29ce484222325")
            snap_orig = client.get_telemetry()
            self.assertEqual(snap_orig["arena_telemetry"]["fx_scene_digest"], sum_orig["fx_scene_digest"])
            trace_orig = client.get_event_trace()
            self.assertEqual(trace_orig["rule_diagnostics"]["total_rule_fires"], 0)
        finally:
            client.disconnect()
            srv_orig.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            manifest = client.get_foundation_manifest()
            self.assertEqual(len(manifest["available_weather_presets"]), 8)
            self.assertIn("fog_derby", manifest["available_weather_presets"])
            self.assertEqual(
                manifest["available_render_layer_presets"],
                ["full", "lights_only", "clean_fx", "particles_only"],
            )
            ecs_sum = client.get_ecs_entity_summary()
            digest0 = ecs_sum["fx_scene_digest"]
            self.assertEqual(client.get_telemetry()["arena_telemetry"]["fx_scene_digest"], digest0)

            client.set_render_layers(preset="lights_only")
            digest1 = client.get_ecs_entity_summary()["fx_scene_digest"]
            self.assertNotEqual(digest1, digest0)

            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                client.import_fx_scene_json("{broken")
            self.assertEqual(bad_ctx.exception.code, -32602)
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], digest1)

            client.reset_fx_scene()
            digest2 = client.get_ecs_entity_summary()["fx_scene_digest"]
            self.assertNotEqual(digest2, digest1)
            client.reset_fx_scene()
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], digest2)
            trace = client.get_event_trace()
            self.assertEqual(trace["rule_diagnostics"]["last_fired_rule_id"], "late_clutch_overdrive")
            self.assertGreater(trace["rule_diagnostics"]["total_rule_fires"], 0)
        finally:
            client.disconnect()
            srv.close()


    def test_sprint6_wave_c_dry_run_incremental_replay_fx_and_manifest_contract(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv_orig.port)
            rfx_orig = client.export_replay_fx_json(since_sequence=10, limit=2)
            self.assertEqual(rfx_orig["replay_fx_capacity"], 128)
            self.assertEqual(rfx_orig["total_buffered"], 4)
            self.assertEqual(rfx_orig["keyframe_count"], 2)
            doc_orig = json.loads(rfx_orig["json"])
            self.assertEqual([kf["sequence"] for kf in doc_orig["keyframes"]], [20, 30])
            with self.assertRaises(studio.SupervisoryRpcError) as lock_dr:
                client.import_fx_scene_json('{"schema_version": 1}', dry_run=True)
            self.assertTrue(lock_dr.exception.is_original_locked_out)
        finally:
            client.disconnect()
            srv_orig.close()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            client.connect("127.0.0.1", srv.port)
            mf = client.get_foundation_manifest()
            self.assertEqual(mf["replay_fx_capacity"], 128)
            self.assertEqual(mf["rule_count"], 8)
            self.assertEqual(mf["required_zone_rule_count"], 1)
            self.assertEqual(mf["pool_caps"]["particles"], 1024)
            self.assertIn("u_boss_intensity", mf["sandbox_shader_uniforms"])

            with self.assertRaises(studio.SupervisoryRpcError) as bad_rfx:
                client.export_replay_fx_json(limit=0)
            self.assertEqual(bad_rfx.exception.code, -32602)

            d0 = client.get_ecs_entity_summary()["fx_scene_digest"]
            before_zones = list(srv.pitch_zones)
            scene_doc = json.loads(client.export_fx_scene_json()["json"])
            scene_doc["pitch_zones"].append({
                "id": "dry_run_only_zone",
                "min_x": 16,
                "max_x": 64,
                "min_y": 32,
                "max_y": 96,
                "require_possession": False,
                "cooldown_frames": 20,
                "archetype": "overdrive_aura",
                "emitter_id": "gold_spark_burst",
                "enabled": True,
            })
            dr_ok = client.import_fx_scene_json(json.dumps(scene_doc), dry_run=True)
            self.assertTrue(dr_ok["ok"])
            self.assertFalse(dr_ok["accepted"])
            self.assertTrue(dr_ok["dry_run"])
            self.assertEqual(srv.pitch_zones, before_zones)
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)

            with self.assertRaises(studio.SupervisoryRpcError) as dr_bad:
                client.import_fx_scene_json("{malformed_dry_run", dry_run=True)
            self.assertEqual(dr_bad.exception.code, -32602)
            self.assertEqual(srv.pitch_zones, before_zones)
            self.assertEqual(client.get_ecs_entity_summary()["fx_scene_digest"], d0)

            shader_before = client.get_telemetry()["custom_shader"]
            sh_dr = client.set_custom_shader(shader_name="night_stadium_bloom.glsl", dry_run=True)
            self.assertTrue(sh_dr["dry_run"])
            self.assertFalse(sh_dr["accepted"])
            self.assertTrue(sh_dr["validation_ok"])
            self.assertEqual(client.get_telemetry()["custom_shader"]["active"], shader_before["active"])
            self.assertEqual(client.get_telemetry()["custom_shader"]["path"], shader_before["path"])

            gen_before = client.get_telemetry()["hot_reload"]["generation"]
            rl_dr = client.reload_mod_pack(Path("examples") / "rebirth_showcase_kit", dry_run=True)
            self.assertTrue(rl_dr["dry_run"])
            self.assertFalse(rl_dr["reloaded"])
            self.assertEqual(client.get_telemetry()["hot_reload"]["generation"], gen_before)
            hr_after = client.get_telemetry()["hot_reload"]
            self.assertGreaterEqual(hr_after["dry_run_passed_count"], 3)
            self.assertGreaterEqual(hr_after["dry_run_rejected_count"], 1)
        finally:
            client.disconnect()
            srv.close()



    def test_sprint19_camera_track_player_and_auto_trigger_rpc(self):
        # Pure offline builders + bounds validation
        self.assertEqual(
            studio.build_camera_track_beat_payload("kickoff_sweep", loop=True, seek_frame=24),
            {"beat": "kickoff_sweep", "loop": True, "seek_frame": 24},
        )
        self.assertEqual(studio.build_camera_track_beat_payload("none"), {"beat": "none"})
        with self.assertRaises(ValueError):
            studio.build_camera_track_beat_payload("unknown_beat")
        with self.assertRaises(ValueError):
            studio.build_camera_track_beat_payload("none", seek_frame=5)
        with self.assertRaises(ValueError):
            studio.build_camera_track_beat_payload("shot_dramatic_push", seek_frame=1801)

        rule = studio.build_boss_auto_trigger_rule(
            "goal_scored",
            "goal_orbit_celebration",
            blend_frames=24,
            loop=False,
            priority=250,
            cooldown_frames=120,
            once_per_half=True,
        )
        self.assertEqual(rule["id"], "studio_autocam_goal_scored")
        self.assertEqual(rule["camera_track_beat"], "goal_orbit_celebration")
        self.assertEqual(rule["camera_track_blend_frames"], 24)
        self.assertEqual(rule["camera_track_priority"], 250)
        self.assertEqual(rule["cooldown_frames"], 120)
        self.assertTrue(rule["once_per_half"])
        with self.assertRaises(ValueError):
            studio.build_boss_auto_trigger_rule("bad_event")
        with self.assertRaises(ValueError):
            studio.build_boss_auto_trigger_rule("goal_scored", priority=1001)
        with self.assertRaises(ValueError):
            studio.build_boss_auto_trigger_rule("goal_scored", blend_frames=301)

        mod_rule = {"id": "mod_pack_rule", "event_kind": "ball_kick", "archetype": "floodlight_surge"}
        merged = studio.merge_boss_auto_trigger_rules({"schema_version": 1, "rules": [mod_rule]}, [rule])
        self.assertEqual([r["id"] for r in merged["rules"]], ["mod_pack_rule", "studio_autocam_goal_scored"])
        rule_v2 = studio.build_boss_auto_trigger_rule("goal_scored", "shot_dramatic_push", priority=500)
        merged2 = studio.merge_boss_auto_trigger_rules(merged, [rule_v2])
        self.assertEqual([r["id"] for r in merged2["rules"]], ["mod_pack_rule", "studio_autocam_goal_scored"])
        self.assertEqual(merged2["rules"][1]["camera_track_priority"], 500)
        disarmed = studio.merge_boss_auto_trigger_rules(merged2, [], remove_event_kinds=["goal_scored"])
        self.assertEqual(disarmed["rules"], [mod_rule])
        full_scene = {"schema_version": 1, "rules": [{"id": f"r{i}", "event_kind": "ball_kick", "archetype": "overdrive_aura"} for i in range(16)]}
        with self.assertRaises(ValueError):
            studio.merge_boss_auto_trigger_rules(full_scene, [rule])

        line = studio.summarize_camera_track_telemetry(
            {
                "active": True,
                "beat": "goal_orbit_celebration",
                "loop": False,
                "current_frame": 30,
                "total_frames": 120,
                "keyframe_count": 3,
                "blend_frames_total": 20,
                "blend_frames_remaining": 10,
                "triggered_by_boss": True,
                "triggered_rule_id": "studio_autocam_goal_scored",
                "priority": 250,
            },
            {"camera_track_triggers": 2, "camera_track_priority_skips": 1, "last_camera_track_beat": "goal_orbit_celebration"},
        )
        self.assertIn("goal_orbit_celebration", line)
        self.assertIn("frame 30/120", line)
        self.assertIn("blend 10/20", line)
        self.assertIn("boss_rule=studio_autocam_goal_scored(p=250)", line)
        self.assertIn("auto_trig=2 skips=1", line)

        # Classic Original mode lockout (-32001) + Rebirth RPC lifecycle
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client = studio.LiveEngineSupervisorClient()
        try:
            client.connect("127.0.0.1", srv.port)
            for fn in (
                lambda: client.play_camera_track("kickoff_sweep"),
                lambda: client.seek_camera_track(10),
                lambda: client.stop_camera_track(),
                lambda: client.import_fx_scene_json(json.dumps(merged2)),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertEqual(ctx.exception.code, -32001)

            srv.original_rules_locked = False
            dr = client.play_camera_track("shot_dramatic_push", loop=True, seek_frame=15, dry_run=True)
            self.assertTrue(dr["dry_run"])
            self.assertFalse(dr["accepted"])
            self.assertEqual(dr["camera_track"]["beat"], "shot_dramatic_push")
            self.assertFalse(srv.camera_track["active"])

            play_res = client.play_camera_track("shot_dramatic_push", loop=True, seek_frame=15)
            self.assertTrue(play_res["accepted"])
            self.assertEqual(play_res["camera_track"]["current_frame"], 15)
            self.assertTrue(client.get_telemetry()["camera_track"]["active"])
            self.assertEqual(client.get_ecs_entity_summary()["camera_track"]["beat"], "shot_dramatic_push")

            seek_res = client.seek_camera_track(75)
            self.assertEqual(seek_res["camera_track"]["current_frame"], 15)  # 75 % 60 when looping

            with self.assertRaises(studio.SupervisoryRpcError) as bad_seek:
                client.play_camera_track("shot_dramatic_push", loop=False, seek_frame=61)
            self.assertEqual(bad_seek.exception.code, -32602)

            stop_res = client.stop_camera_track()
            self.assertTrue(stop_res["accepted"])
            self.assertFalse(stop_res["camera_track"]["active"])
            self.assertEqual(stop_res["camera_track"]["beat"], "none")
        finally:
            client.disconnect()
            srv.close()


@unittest.skipIf(studio is None, "Studio module not created yet")
class Wave1StudioToolingTests(unittest.TestCase):
    def test_chiptune_and_mod_audio_override_tester_12_themes(self):
        self.assertEqual(len(studio.CLASSIC_CHIPTUNE_PREVIEW_THEMES), 12)
        self.assertEqual(len(studio.CLASSIC_CHIPTUNE_PREVIEW_STINGERS), 6)
        repo_root = Path(__file__).resolve().parent.parent
        mod_kit = repo_root / "examples" / "classic_mod_kit"
        res = studio.test_chiptune_and_mod_audio_overrides(mod_kit, theme_id="world_youth_match")
        self.assertTrue(res["ok"], res["formatted_report"])
        self.assertEqual(res["theme_count"], 12)
        self.assertEqual(res["stinger_count"], 6)
        self.assertEqual(res["selected_theme"], "world_youth_match")
        self.assertIn("text_typewriter_blip", res["override_cues"])
        self.assertIn("referee_whistle_short", res["override_cues"])
        self.assertIn("title_theme", res["builtin_cues"])

        with tempfile.TemporaryDirectory() as tmp:
            scaff = studio.scaffold_zero_rom_mod_pack(
                Path(tmp) / "audio_scaff",
                pack_id="test.wave1.audio",
                profile="classic",
                include_starter_audio=True,
                verify=True,
            )
            res2 = studio.test_chiptune_and_mod_audio_overrides(
                scaff["output_dir"],
                audio_routes={"ball_kick_shot": {"mode": "synth", "preset": "ball_kick_shot"}},
                theme_id="penalty_shootout",
            )
            self.assertTrue(res2["ok"], res2["formatted_report"])
            self.assertIn("ball_kick_shot", res2["override_cues"])
            self.assertIn("referee_whistle_short", res2["override_cues"])

            # Corrupt WAV override must fail validation cleanly
            bad_dir = Path(tmp) / "bad_audio"
            bad_dir.mkdir()
            (bad_dir / "bad.wav").write_bytes(b"NOT_A_WAV")
            (bad_dir / "audio_manifest.json").write_text(
                json.dumps({"format_version": 1, "pack_name": "Bad", "track_overrides": {"menu_confirm": {"path": "bad.wav"}}}),
                encoding="utf-8",
            )
            bad_res = studio.test_chiptune_and_mod_audio_overrides(bad_dir)
            self.assertFalse(bad_res["ok"])
            self.assertGreater(len(bad_res["errors"]), 0)

    def test_export_chiptune_preview_wavs_rejects_repo_and_exports_18_wavs(self):
        repo_root = Path(__file__).resolve().parent.parent
        with self.assertRaises(studio.ValidationError):
            studio.export_chiptune_preview_wavs_to_dir(repo_root / "forbidden_chiptune_out", repo_root=repo_root)
        self.assertFalse((repo_root / "forbidden_chiptune_out").exists())

        with tempfile.TemporaryDirectory(prefix="studio-chiptune-wav-") as out_dir:
            res = studio.export_chiptune_preview_wavs_to_dir(out_dir, repo_root=repo_root)
            self.assertTrue(res["ok"])
            self.assertEqual(res["status"], "PASS")
            self.assertEqual(res["manifest_theme_count"], 12)
            self.assertEqual(res["exported_file_count"], 18)
            self.assertEqual(res["unique_digest_count"], 18)

    def test_scaffold_zero_rom_mod_pack_classic_and_rebirth(self):
        repo_root = Path(__file__).resolve().parent.parent
        with self.assertRaises(studio.ValidationError):
            studio.scaffold_zero_rom_mod_pack(repo_root / "tools" / "forbidden_mod")
        self.assertFalse((repo_root / "tools" / "forbidden_mod").exists())

        with tempfile.TemporaryDirectory() as tmp:
            classic_res = studio.scaffold_zero_rom_mod_pack(
                Path(tmp) / "classic_mod",
                pack_id="wave1.classic.mod",
                profile="classic",
                include_starter_audio=True,
                verify=True,
            )
            self.assertTrue(classic_res["ok"])
            self.assertTrue(classic_res["ready"])
            self.assertEqual(classic_res["profile"], "classic")

            rebirth_res = studio.scaffold_zero_rom_mod_pack(
                Path(tmp) / "rebirth_mod",
                pack_id="wave1.rebirth.mod",
                profile="rebirth",
                hd2d_preset="tsubasa_hd2d_night_floodlight",
                include_starter_audio=True,
                verify=True,
            )
            self.assertTrue(rebirth_res["ok"])
            self.assertTrue(rebirth_res["ready"])
            self.assertEqual(rebirth_res["hd2d_preset"], "tsubasa_hd2d_night_floodlight")
            self.assertTrue((Path(tmp) / "rebirth_mod" / "hd2d_look_bundle.json").is_file())
            self.assertTrue((Path(tmp) / "rebirth_mod" / "grade_template.cdl").is_file())

    def test_export_resolve_hd2d_grade_pack_outside_repo(self):
        repo_root = Path(__file__).resolve().parent.parent
        with self.assertRaises(studio.ValidationError):
            studio.export_resolve_hd2d_grade_pack_to_dir(repo_root / "forbidden_resolve_grades", repo_root=repo_root)
        self.assertFalse((repo_root / "forbidden_resolve_grades").exists())

        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "resolve_grades"
            res = studio.export_resolve_hd2d_grade_pack_to_dir(
                out_dir,
                include_lookdev=True,
                verify=True,
                repo_root=repo_root,
            )
            self.assertTrue(res["ok"])
            self.assertEqual(len(res["presets"]), 4)
            self.assertTrue((out_dir / "README_RESOLVE_IMPORT.txt").is_file())
            self.assertTrue((out_dir / "tsubasa_hd2d_night_floodlight.cdl").is_file())
            self.assertTrue((out_dir / "tsubasa_hd2d_night_floodlight.cc").is_file())
            self.assertTrue((out_dir / "tsubasa_hd2d_night_floodlight.lookdev.json").is_file())
            for row in res["roundtrip"]:
                self.assertLessEqual(row["max_error"], 1e-4)

    def test_validate_expansion_story_pack_valid_and_broken_cases(self):
        repo_root = Path(__file__).resolve().parent.parent
        for kit_name in ("classic_mod_kit", "rebirth_showcase_kit"):
            res = studio.validate_expansion_story_pack(repo_root / "examples" / kit_name)
            self.assertTrue(res["ok"], res["formatted_report"])
            self.assertGreaterEqual(res["scene_count"], 2)

        with tempfile.TemporaryDirectory() as tmp:
            asia_dir = Path(tmp) / "asia_cup_story"
            asia_dir.mkdir()
            valid_story = {
                "format_version": 1,
                "script_id": "asia_cup_expansion",
                "entry_scene_id": "qatar_opener",
                "scenes": [
                    {
                        "scene_id": "qatar_opener",
                        "default_bgm_cue": "world_youth_match",
                        "lines": [
                            {
                                "speaker": {"en": "Tsubasa", "ar": "تسوباسا", "ja": "翼"},
                                "body": {"en": "Asian Cup begins!", "ar": "تبدأ بطولة آسيا!", "ja": "アジア杯開幕！"},
                                "choices": [
                                    {"choice_id": "kickoff", "label": {"en": "Kickoff", "ar": "ضربة البداية", "ja": "キックオフ"},
                                     "next_scene_id": "final_whistle"}
                                ],
                            }
                        ],
                    },
                    {
                        "scene_id": "final_whistle",
                        "default_bgm_cue": "victory_fanfare",
                        "lines": [
                            {
                                "speaker": {"en": "Misaki", "ar": "ميساكي", "ja": "岬"},
                                "body": {"en": "Victory in Asia!", "ar": "انتصار في آسيا!", "ja": "アジア制覇！"},
                            }
                        ],
                    },
                ],
            }
            (asia_dir / "story_pack.json").write_text(json.dumps(valid_story, ensure_ascii=False, indent=2), encoding="utf-8")
            ok_res = studio.validate_expansion_story_pack(asia_dir)
            self.assertTrue(ok_res["ok"], ok_res["formatted_report"])
            self.assertEqual(ok_res["scene_count"], 2)

            bad_story = copy.deepcopy(valid_story)
            bad_story["scenes"][0]["default_bgm_cue"] = "unknown_cue_999"
            bad_story["scenes"][0]["lines"][0]["body"]["ar"] = "\u202eتبدأ بطولة آسيا!"
            bad_story["scenes"][0]["lines"][0]["choices"][0]["next_scene_id"] = "missing_scene"
            (asia_dir / "story_pack.json").write_text(json.dumps(bad_story, ensure_ascii=False, indent=2), encoding="utf-8")
            bad_res = studio.validate_expansion_story_pack(asia_dir)
            self.assertFalse(bad_res["ok"])
            codes = {f["code"] for f in bad_res["findings"]}
            self.assertIn("STORY_BROKEN_TARGET", codes)
            self.assertIn("STORY_UNKNOWN_AUDIO_CUE", codes)
            self.assertIn("STORY_AR_BIDI_OVERRIDE", codes)


QT_AVAILABLE = studio is not None and importlib.util.find_spec("PySide6") is not None


@unittest.skipUnless(QT_AVAILABLE, "PySide6 is optional and is not installed")
class QtSmokeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from PySide6.QtWidgets import QApplication
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        self.window = studio.create_window(studio.StudioController(make_project(True)))
        self.window.show()
        self.app.processEvents()

    def tearDown(self):
        # Discard remaining form drafts through the normal project replacement.
        self.window.replace_project(self.window.controller.project)
        self.window.saved_revision = self.window.controller.revision
        self.window.close()
        self.window.deleteLater()
        self.app.processEvents()

    def test_four_tabs_render_and_live_scrubber_preserves_rtl(self):
        from PySide6.QtCore import Qt
        self.assertEqual([self.window.tabs.tabText(i) for i in range(4)],
                         ["Scene Builder", "Character Asset Manager", "Script & Logic Editor", "Mod Pack Exporter"])
        self.window.scene_tab.scrubber.setValue(5)
        self.app.processEvents()
        self.assertEqual(self.window.scene_tab.preview.tick, 5)
        self.assertIn("هيا يا ماجد!", self.window.scene_tab.dialogue_labels["ar"].text())
        self.assertEqual(self.window.scene_tab.dialogue_labels["ar"].layoutDirection(), Qt.RightToLeft)
        self.assertGreater(self.window.grab().width(), 0)
        for index in range(4):
            self.window.tabs.setCurrentIndex(index)
            self.app.processEvents()
            self.assertGreater(self.window.tabs.currentWidget().width(), 0)

    def test_ui_loads_a_usable_font_on_the_offscreen_backend(self):
        from PySide6.QtGui import QFontMetrics
        self.assertTrue(QFontMetrics(self.app.font()).inFont("A"))

    def test_character_names_and_script_diagnostics_use_real_controller(self):
        tab = self.window.character_tab
        tab.name_fields["ar"].setText("بسام")
        tab.apply_names()
        self.assertEqual(self.window.controller.project.characters.to_dict()["characters"][0]["names"]["ar"], "بسام")
        scripts = self.window.script_tab
        scripts.source.setPlainText("stamina = ;")
        self.assertFalse(scripts.validate_source())
        self.assertIn("line", scripts.diagnostics.text().lower())
        scripts.source.setPlainText("stamina = stamina + 1;")
        self.assertTrue(scripts.validate_source())
        scripts.apply_script()
        self.assertEqual(self.window.controller.project.scripts.to_dict()["scripts"][0]["source"],
                         "stamina = stamina + 1;")

    def test_applying_another_tab_preserves_unapplied_script_draft(self):
        self.window.script_tab.source.setPlainText("stamina = stamina + 7;")
        self.window.character_tab.name_fields["ar"].setText("بسام")
        self.window.character_tab.apply_names()
        self.assertEqual(self.window.script_tab.source.toPlainText(), "stamina = stamina + 7;")
        self.window.script_tab.source.setPlainText(script_data()["scripts"][0]["source"])

    def test_refreshing_variables_preserves_source_draft(self):
        tab = self.window.script_tab
        tab.source.setPlainText("stamina = stamina + 7;")
        schema = variables() + [{"name": "bonus", "type": "integer", "min": 0, "max": 10,
                                 "initial": 0, "writable": True}]
        self.window.controller.set_variables(schema)
        tab.refresh()
        self.assertEqual(tab.source.toPlainText(), "stamina = stamina + 7;")
        tab.source.setPlainText(script_data()["scripts"][0]["source"])

    def test_save_commits_visible_form_edits_from_all_tabs(self):
        self.window.character_tab.name_fields["ar"].setText("بسام")
        self.window.script_tab.source.setPlainText("stamina = stamina + 7;")
        self.window.exporter_tab.fields["title_ar"].setText("حزمة جديدة")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "project.json"
            self.window.project_path = path
            self.assertTrue(self.window.save())
            saved = studio.load_project(path)
            self.assertEqual(saved.characters.to_dict()["characters"][0]["names"]["ar"], "بسام")
            self.assertEqual(saved.scripts.to_dict()["scripts"][0]["source"], "stamina = stamina + 7;")
            self.assertEqual(saved.manifest.to_dict()["title"]["ar"], "حزمة جديدة")

    def test_invalid_pending_edits_do_not_partly_apply_other_tabs(self):
        before = self.window.controller.project.to_json()
        self.window.character_tab.name_fields["ar"].setText("بسام")
        self.window.script_tab.source.setPlainText("stamina = ;")
        with self.assertRaises(studio.ValidationError):
            self.window.commit_pending_edits()
        self.assertEqual(self.window.controller.project.to_json(), before)
        self.window.character_tab.refresh()
        self.window.script_tab.source.setPlainText(script_data()["scripts"][0]["source"])

    def test_save_as_preserves_asset_root_after_reopening(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            assets = root / "artwork"
            assets.mkdir()
            write_assets(assets)
            projects = root / "projects"
            projects.mkdir()
            path = projects / "project.json"
            self.window.asset_root = assets
            self.window.exporter_tab.asset_root_field.setText(str(assets))
            self.window.project_path = path
            self.assertTrue(self.window.save())
            loaded = studio.load_project(path)
            self.window.replace_project(loaded, path)
            self.assertEqual(self.window.asset_root, assets.resolve())
            self.assertTrue(studio.validate_project_files(loaded, self.window.asset_root).passed)

    def test_save_includes_asset_root_typed_without_apply(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            artwork = root / "artwork"
            artwork.mkdir()
            write_assets(artwork)
            self.window.project_path = root / "project.json"
            self.window.exporter_tab.asset_root_field.setText(str(artwork))
            self.assertTrue(self.window.save())
            project = studio.load_project(self.window.project_path)
            self.assertEqual(studio.resolve_project_asset_root(project, self.window.project_path), artwork.resolve())

    def test_switching_scripts_and_characters_retains_drafts(self):
        self.window.controller.add_character(character_data(257))
        self.window.controller.add_script({"id": "other", "hook": "on_goal", "enabled": True, "source": ""})
        self.window.refresh()
        self.window.character_tab.name_fields["ar"].setText("بسام")
        self.window.character_tab.characters.setCurrentRow(1)
        self.window.character_tab.characters.setCurrentRow(0)
        self.assertEqual(self.window.character_tab.name_fields["ar"].text(), "بسام")
        self.window.script_tab.source.setPlainText("stamina = 8;")
        self.window.script_tab.entries.setCurrentRow(1)
        self.window.script_tab.entries.setCurrentRow(0)
        self.assertEqual(self.window.script_tab.source.toPlainText(), "stamina = 8;")
        self.assertTrue(self.window.has_pending_edits())

    def test_new_character_and_script_select_clean_forms_and_preserve_old_drafts(self):
        self.window.character_tab.name_fields["ar"].setText("بسام")
        self.window.script_tab.source.setPlainText("stamina = 8;")
        with patch("PySide6.QtWidgets.QInputDialog.getText", return_value=("257", True)):
            self.window.character_tab.new_profile()
        self.assertEqual(self.window.character_tab.id_field.text(), "257")
        self.assertEqual(self.window.character_tab.name_fields["ar"].text(), "")
        with patch("PySide6.QtWidgets.QInputDialog.getText", return_value=("second", True)):
            self.window.script_tab.new_script()
        self.assertEqual(self.window.script_tab.id_field.text(), "second")
        self.assertEqual(self.window.script_tab.source.toPlainText(), "")
        project = self.window.project_with_pending_edits()
        self.assertEqual(project.characters.to_dict()["characters"][0]["names"]["ar"], "بسام")
        self.assertEqual(project.scripts.to_dict()["scripts"][0]["source"], "stamina = 8;")

    def test_advanced_json_changes_replace_visible_fields_without_stale_drafts(self):
        def edit_character(title, data, commit):
            edited = copy.deepcopy(data)
            edited["names"]["en"] = "New name"
            commit(edited)
            self.window.character_tab.refresh()
        with patch.object(self.window.character_tab, "json_edit", side_effect=edit_character):
            self.window.character_tab.advanced()
        self.assertEqual(self.window.character_tab.name_fields["en"].text(), "New name")
        def edit_scripts(title, data, commit):
            edited = copy.deepcopy(data)
            edited["scripts"][0]["source"] = "if (true) ;"
            commit(edited)
            self.window.script_tab.refresh()
        with patch.object(self.window.script_tab, "json_edit", side_effect=edit_scripts):
            self.window.script_tab.advanced()
        self.assertEqual(self.window.script_tab.source.toPlainText(), "if (true) ;")
        self.assertEqual(self.window.project_with_pending_edits().scripts.to_dict()["scripts"][0]["source"], "if (true) ;")

    def test_export_rejects_empty_root_before_creating_destination(self):
        self.window.replace_project(studio.StudioProject.new())
        with tempfile.TemporaryDirectory() as directory:
            destination = Path(directory) / "kit"
            self.window.exporter_tab.output_field.setText(str(destination))
            self.window.exporter_tab.asset_root_field.clear()
            with patch("PySide6.QtWidgets.QMessageBox.warning", return_value=None):
                self.window.exporter_tab.export()
            self.assertFalse(destination.exists())

    def test_frame_index_changes_animated_image_preview(self):
        from PySide6.QtWidgets import QGraphicsPixmapItem
        # Two one-pixel GIF frames, red then green, encoded with clear/pixel/end LZW codes.
        header = b"GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\x00\x00\x00\xff\x00"
        frame = b"\x21\xf9\x04\x00\x01\x00\x00\x00\x2c\x00\x00\x00\x00\x01\x00\x01\x00\x00\x02\x02"
        gif = header + frame + b"\x44\x01\x00" + frame + b"\x4c\x01\x00\x3b"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "assets").mkdir()
            (root / "assets/animation.gif").write_bytes(gif)
            data = scene_data()
            data["layers"][0]["asset_path"] = "assets/animation.gif"
            data["layers"][0]["keyframes"] = [layer_key(), layer_key(1, frame_index=1)]
            data["camera_track"] = []
            self.window.controller.replace_scene("opening", studio.SceneDocument.from_dict(data))
            self.window.asset_root = root
            self.window.scene_tab.refresh()
            def color():
                item = next(i for i in self.window.scene_tab.canvas.scene().items() if isinstance(i, QGraphicsPixmapItem))
                return item.pixmap().toImage().pixelColor(0, 0).name()
            self.assertEqual(color(), "#ff0000")
            self.window.scene_tab.scrubber.setValue(1)
            self.assertEqual(color(), "#00ff00")

    def test_export_classic_mod_pack_builds_valid_manifest_and_story(self):
        project = make_project(True)
        cdata = character_data()
        cdata["id"] = 32
        project.characters = studio.CharacterCatalog.from_dict({"version": 1, "characters": [cdata]})
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            dest = root / "classic_mod"
            studio.export_classic_mod_pack(project, dest, source)
            manifest = json.loads((dest / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["layers"]["dialogue"], "story_pack.json")
            self.assertEqual(manifest["layers"]["roster"], "roster_override.json")
            story = json.loads((dest / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(story["entry_scene_id"], "opening")
            roster = json.loads((dest / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster["players"][0]["actor_id"], 32)
            self.assertTrue((dest / "scripts.json").is_file())
            exported_scripts = studio.ScriptPack.from_json((dest / "scripts.json").read_bytes()).to_dict()
            self.assertEqual(len(exported_scripts["scripts"]), 1)
            self.assertTrue(studio.scan_pack_tree(dest).passed)

            # Empty ScriptPack omits scripts.json cleanly.
            project_no_scripts = copy.deepcopy(project)
            project_no_scripts.scripts = studio.ScriptPack.new()
            dest_no_scripts = root / "classic_mod_no_scripts"
            studio.export_classic_mod_pack(project_no_scripts, dest_no_scripts, source)
            self.assertFalse((dest_no_scripts / "scripts.json").exists())

    def test_qt_character_palette_special_move_thumbnail_and_script_dry_run(self):
        window = self.window
        window.character_tab.apply_palette_preset()
        profile = window.character_tab.profile()
        self.assertIn("jersey", profile["kit_palette"])
        png_before = window.character_tab.render_current_thumbnail_bytes()
        self.assertTrue(png_before.startswith(b"\x89PNG"))
        self.assertIsNotNone(window.character_tab.thumbnail_label.pixmap())

        window.character_tab.palette_preset.setCurrentText("musashi_crimson")
        window.character_tab.apply_palette_preset()
        png_after = window.character_tab.render_current_thumbnail_bytes()
        self.assertNotEqual(png_before, png_after)

        def edit_move(_title, data, _specs, commit):
            edited = dict(data, move_id="250", visual="assets/hero.png", sfx="")
            commit(edited)

        with patch.object(window.character_tab, "form_edit", side_effect=edit_move):
            window.character_tab.add_special_move()
        self.assertIn("250", window.character_tab.profile()["special_moves"])

        window.script_tab.add_classic_registers()
        window.script_tab.hook.setCurrentText("on_halftime")
        window.script_tab.source.setPlainText("if (difficulty_id != 0) { halftime_recovery_bonus_bps = 1000bp; banner_code = 7; banner_triggered = true; }")
        window.script_tab.sim_preset.setCurrentText("halftime_trailing")
        window.script_tab.sim_difficulty.setCurrentText("story")
        sim = window.script_tab.dry_run_hook()
        self.assertTrue(sim["ok"] and sim["has_notification"])
        self.assertEqual(sim["halftime_recovery_bonus_bps"], 1000)
        self.assertIn("Banner:", window.script_tab.simulation_output.text())

    def test_qt_mod_exporter_shader_preview_audio_synth_and_rtl_lint(self):
        import classic_mod_validator as validator

        window = self.window
        window.tabs.setCurrentWidget(window.exporter_tab)
        window.exporter_tab.fields["description_en"].setPlainText("Starter pack")
        window.exporter_tab.fields["description_ar"].setPlainText("حزمة البداية")
        window.exporter_tab.fields["description_ja"].setPlainText("スターターパック")
        self.app.processEvents()

        window.exporter_tab.shader_preset_combo.setCurrentIndex(
            window.exporter_tab.shader_preset_combo.findData("crisp_pixel")
        )
        crisp_png = window.exporter_tab.render_shader_preview_bytes()
        window.exporter_tab.shader_preset_combo.setCurrentIndex(
            window.exporter_tab.shader_preset_combo.findData("ntsc_warm")
        )
        ntsc_png = window.exporter_tab.render_shader_preview_bytes()
        self.assertNotEqual(crisp_png, ntsc_png)
        self.assertIsNotNone(window.exporter_tab.shader_preview_label.pixmap())

        window.exporter_tab.preview_audio_cue()
        self.assertIn("AUDIO SYNTH", window.exporter_tab.report.toPlainText())

        window.exporter_tab.lint_localization()
        self.assertIn("PASS · Localization QA:", window.exporter_tab.report.toPlainText())

        window.exporter_tab.bundle_audio_cues.setChecked(True)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            dest = root / "qt_classic_mod"
            window.exporter_tab.asset_root_field.setText(str(source))
            window.exporter_tab.output_field.setText(str(dest))
            window.exporter_tab.export_classic_mod()
            self.assertTrue((dest / "shader_preset.json").is_file())
            self.assertTrue((dest / "audio_pack" / "audio_manifest.json").is_file())
            report = validator.validate_pack(dest)
            self.assertTrue(report["valid"], report["errors"])

            import classic_audio_previewer as audio
            loaded_audio = audio.load_audio_pack(dest / "audio_pack" / "audio_manifest.json")
            self.assertEqual(set(loaded_audio.overrides), set(studio.DEFAULT_BUNDLE_AUDIO_CUES))
            for cue in loaded_audio.overrides:
                metrics = audio.analyze_audio(loaded_audio.overrides[cue].audio)
                self.assertEqual(metrics["clipped_samples"], 0)
                self.assertEqual(metrics["over_range_samples"], 0)

    def test_qt_block21_scene_scrubber_lineup_tab_and_pack_inspector(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.tabs.tabText(4), "Team Lineup & Tactics")
        self.assertEqual(window.tabs.tabText(5), "Arabic Dub Review")
        self.assertEqual(window.tabs.tabText(6), "Audio Pack")

        window.tabs.setCurrentWidget(window.scene_tab)
        window.scene_tab.shader_preset_combo.setCurrentIndex(
            window.scene_tab.shader_preset_combo.findData("crisp_pixel")
        )
        window.scene_tab.tick_spinbox.setValue(10)
        self.app.processEvents()
        self.assertEqual(window.scene_tab.scrubber.value(), 10)
        png_crisp = window.scene_tab.render_scrubbed_frame_png(10)
        window.scene_tab.shader_preset_combo.setCurrentIndex(
            window.scene_tab.shader_preset_combo.findData("crt_scanlines")
        )
        png_crt = window.scene_tab.render_scrubbed_frame_png(10)
        self.assertNotEqual(png_crisp, png_crt)
        self.assertIsNotNone(window.scene_tab.rendered_preview_label.pixmap())

        window.tabs.setCurrentWidget(window.lineup_tab)
        window.lineup_tab.include_lineup.setChecked(True)
        window.lineup_tab.include_rules.setChecked(True)
        window.lineup_tab.formation_combo.setCurrentIndex(window.lineup_tab.formation_combo.findData(1))
        window.lineup_tab.tactic_combo.setCurrentIndex(window.lineup_tab.tactic_combo.findData(2))
        window.lineup_tab.rules_preset_combo.setCurrentIndex(window.lineup_tab.rules_preset_combo.findData("hard"))
        window.lineup_tab.halftime_recovery_spin.setValue(75)
        self.assertTrue(window.lineup_tab.validate_current())
        self.assertIn("PASS", window.lineup_tab.validation_status.text())

        window.tabs.setCurrentWidget(window.exporter_tab)
        window.exporter_tab.fields["description_en"].setPlainText("Lineup mod")
        window.exporter_tab.fields["description_ar"].setPlainText("تعديل التشكيلة")
        window.exporter_tab.fields["description_ja"].setPlainText("編成モッド")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            dest = root / "qt_lineup_mod"
            window.exporter_tab.asset_root_field.setText(str(source))
            window.exporter_tab.output_field.setText(str(dest))
            window.exporter_tab.export_classic_mod()
            self.assertTrue((dest / "roster_override.json").is_file())
            self.assertTrue((dest / "rules.json").is_file())

            res_ok = window.exporter_tab.inspect_exported_pack()
            self.assertTrue(res_ok["valid"], res_ok["formatted_report"])
            self.assertEqual(window.exporter_tab.pack_issues_tree.topLevelItem(0).text(0), "PASS")

            (dest / "rules.json").unlink()
            res_bad = window.exporter_tab.inspect_exported_pack(dest)
            self.assertFalse(res_bad["valid"])
            self.assertEqual(window.exporter_tab.pack_issues_tree.topLevelItem(0).text(0), "missing_asset")

    def test_qt_block23_stage_table_and_self_audit_tab_jump(self):
        window = self.window
        window.tabs.setCurrentWidget(window.lineup_tab)
        window.lineup_tab.stage_id_spin.setValue(33)
        window.lineup_tab.stage_opp_spin.setValue(33)
        window.lineup_tab.stage_enemy_scale_spin.setValue(14000)
        window.lineup_tab.stage_ht_recovery_spin.setValue(120)
        window.lineup_tab.stage_xp_mult_spin.setValue(20000)
        window.lineup_tab.stage_cutscene_edit.setText("opening")
        entry = window.lineup_tab.add_or_update_stage_override()
        self.assertIsNotNone(entry)
        self.assertEqual(window.lineup_tab.stage_table.topLevelItemCount(), 1)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            window.tabs.setCurrentWidget(window.exporter_tab)
            window.exporter_tab.asset_root_field.setText(str(source))
            window.exporter_tab.fields["description_en"].setPlainText("Stage mod")
            window.exporter_tab.fields["description_ar"].setPlainText("تعديل المراحل")
            window.exporter_tab.fields["description_ja"].setPlainText("ステージ")

            audit_ok = window.exporter_tab.run_self_audit()
            self.assertTrue(audit_ok["ok"], audit_ok["formatted_report"])
            self.assertIn("SELF-AUDIT PASS", window.exporter_tab.report.toPlainText())

            # Inject bare score warning and verify double-clicking finding jumps to Scene Builder tab.
            window.controller.replace_record(
                "opening",
                "dialogue_cues",
                "line1",
                {
                    **scene_data()["dialogue_cues"][0],
                    "text": {"en": "Score", "ar": "النتيجة 3-1", "ja": "スコア"},
                },
            )
            audit_warn = window.exporter_tab.run_self_audit()
            self.assertGreater(audit_warn["warnings"], 0)
            row = window.exporter_tab.pack_issues_tree.topLevelItem(0)
            window.exporter_tab._jump_to_finding_tab(row, 0)
            self.assertEqual(window.tabs.currentWidget(), window.scene_tab)

            dest = root / "qt_stage_mod"
            window.tabs.setCurrentWidget(window.exporter_tab)
            window.exporter_tab.output_field.setText(str(dest))
            window.exporter_tab.export_classic_mod()
            self.assertTrue((dest / "triggers.json").is_file())
            self.assertTrue((dest / "roster_override.json").is_file())

    def test_qt_block25_templates_and_import_classic_mod(self):
        window = self.window
        window.new_from_template("hardcore_tournament_rules")
        self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], "starter.hardcore.cup")
        self.assertTrue(window.lineup_tab.include_lineup.isChecked())
        self.assertTrue(window.lineup_tab.include_rules.isChecked())
        self.assertEqual(window.lineup_tab.stage_table.topLevelItemCount(), 1)
        self.assertEqual(window.exporter_tab.shader_preset_combo.currentData(), "crt_aperture_grille")
        self.assertTrue(window.exporter_tab.bundle_audio_cues.isChecked())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dest = root / "qt_hardcore_mod"
            window.exporter_tab.asset_root_field.setText(str(root))
            window.exporter_tab.output_field.setText(str(dest))
            window.exporter_tab.export_classic_mod()
            self.assertTrue((dest / "shader_preset.json").is_file())
            self.assertTrue((dest / "triggers.json").is_file())

            window.replace_project(studio.StudioProject.new())
            window.import_classic_mod(dest)
            self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], "starter.hardcore.cup")
            self.assertEqual(window.lineup_tab.stage_table.topLevelItemCount(), 1)
            self.assertEqual(window.exporter_tab.shader_preset_combo.currentData(), "crt_aperture_grille")
            self.assertTrue(window.exporter_tab.run_self_audit()["ok"])

    def test_qt_block27_name_bank_table_and_baseline_diff_tab_jump(self):
        from PySide6.QtCore import Qt

        window = self.window
        window.new_from_template("arabic_story_episode")
        self.assertIsNotNone(window.baseline_bundle)

        window.tabs.setCurrentWidget(window.character_tab)
        window.character_tab.load_classic_name_bank_defaults()
        table = window.character_tab.name_bank_table
        self.assertGreaterEqual(table.rowCount(), 20)
        self.assertEqual(window.character_tab.name_bank_rtl_preview.layoutDirection(), Qt.RightToLeft)

        # Edit actor 1 Arabic name in the visual table and verify live RTL preview + project apply.
        table.setCurrentCell(0, 2)
        table.item(0, 2).setText("ماجد البطل")
        self.assertIn("ماجد البطل", window.character_tab.name_bank_rtl_preview.text())

        with tempfile.TemporaryDirectory() as directory:
            csv_file = Path(directory) / "qt_name_bank.csv"
            window.character_tab.export_name_bank(csv_file)
            self.assertTrue(csv_file.is_file())
            window.character_tab.apply_name_bank()
            extracted = studio.extract_name_bank_from_project(window.controller.project)
            actor1 = next(row for row in extracted if row["actor_id"] == 1)
            self.assertEqual(actor1["ar"], "ماجد البطل")

        # Edit a script in ScriptEditorTab too, then compare against the captured baseline starter bundle.
        window.tabs.setCurrentWidget(window.script_tab)
        window.script_tab.source.setPlainText("halftime_recovery_bonus_bps = 350bp;")

        window.tabs.setCurrentWidget(window.exporter_tab)
        diff_res = window.exporter_tab.compare_vs_baseline()
        self.assertTrue(diff_res["has_changes"], diff_res["formatted_report"])
        self.assertGreater(window.exporter_tab.pack_issues_tree.topLevelItemCount(), 0)
        self.assertIn("Diff vs baseline:", window.exporter_tab.report.toPlainText())

        # Double-clicking a name_overrides or scripts diff row jumps to the owning tab.
        row = next(
            window.exporter_tab.pack_issues_tree.topLevelItem(i)
            for i in range(window.exporter_tab.pack_issues_tree.topLevelItemCount())
            if window.exporter_tab.pack_issues_tree.topLevelItem(i).data(0, Qt.UserRole) == "Script & Logic Editor"
        )
        window.exporter_tab._jump_to_finding_tab(row, 0)
        self.assertEqual(window.tabs.currentWidget(), window.script_tab)

    def test_qt_block28_portrait_quantizer_and_audio_cue_router(self):
        import classic_asset_pack_builder as builder
        import classic_mod_validator as validator
        import classic_scene_renderer as renderer

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)

            px = bytes((28, 102, 210, 255)) * (32 * 32)
            drop_png = root / "qt_drop.png"
            drop_png.write_bytes(renderer.ImageRGBA(32, 32, px).to_png())
            wav_payload, _ = studio.synthesize_classic_cue_wav("ball_kick_shot", sample_rate=44100)
            drop_wav = root / "qt_shot.wav"
            drop_wav.write_bytes(wav_payload)

            window = self.window
            window.tabs.setCurrentWidget(window.character_tab)
            rel_path = window.character_tab.import_and_quantize_portrait(drop_png, target_size=32)
            self.assertIsNotNone(rel_path)
            staged = getattr(window.controller.project, "_staged_assets", {})
            self.assertIn(rel_path, staged)
            self.assertEqual((builder.inspect_png(staged[rel_path]).width, builder.inspect_png(staged[rel_path]).height), (32, 32))
            self.assertFalse(window.character_tab.thumbnail_label.pixmap().isNull())

            window.tabs.setCurrentWidget(window.exporter_tab)
            window.exporter_tab.asset_root_field.setText(str(source))
            window.exporter_tab.fields["description_en"].setPlainText("Qt Block 28 mod")
            window.exporter_tab.fields["description_ar"].setPlainText("تعديل تجريبي")
            window.exporter_tab.fields["description_ja"].setPlainText("テストモッド")
            window.exporter_tab.set_audio_cue_route("kickoff", "synth", "pre_match_briefing")
            window.exporter_tab.audio_route_table.setCurrentCell(6, 0)  # ball_kick_shot row
            window.exporter_tab.assign_wav_to_selected_cue(drop_wav)

            audit = window.exporter_tab.run_self_audit()
            self.assertTrue(audit["ok"], audit["formatted_report"])

            dest = root / "qt_block28_mod"
            window.exporter_tab.output_field.setText(str(dest))
            window.exporter_tab.export_classic_mod()
            self.assertTrue((dest / rel_path).is_file())
            self.assertTrue((dest / "audio_pack" / "pre_match_briefing.wav").is_file())
            self.assertTrue((dest / "audio_pack" / "ball_kick_shot.wav").is_file())
            self.assertTrue(validator.validate_pack(dest)["valid"])

    def test_qt_block31_live_special_move_playback_previewer(self):
        from PySide6.QtCore import Qt

        window = self.window
        window.tabs.setCurrentWidget(window.scene_tab)
        window.scene_tab.preview_language.setCurrentIndex(window.scene_tab.preview_language.findData("ar"))
        window.scene_tab.shader_preset_combo.setCurrentIndex(
            window.scene_tab.shader_preset_combo.findData("crisp_pixel")
        )
        window.scene_tab.load_special_move_preview("drive_shot")

        self.assertEqual(window.scene_tab.scrubber.value(), 0)
        self.assertIn("determined", window.scene_tab.playback_portrait_info.text())
        self.assertFalse(window.scene_tab.playback_portrait_label.pixmap().isNull())
        self.assertEqual(window.scene_tab.rtl_live_banner.layoutDirection(), Qt.RightToLeft)
        self.assertIn("التسديدة اللولبية", window.scene_tab.rtl_live_banner.text())
        self.assertEqual(window.scene_tab.fx_indicator_label.text(), "FX: Steady")

        # Start playback and step through ticks 0..30..duration_ticks - 1.
        window.scene_tab.toggle_play()
        self.assertTrue(window.scene_tab.preview.playing)
        self.assertEqual(window.scene_tab.play_button.text(), "Pause")

        for _ in range(30):
            window.scene_tab.advance()
        self.assertEqual(window.scene_tab.scrubber.value(), 30)
        self.assertIn("shouting", window.scene_tab.playback_portrait_info.text())
        self.assertIn("FLASH", window.scene_tab.fx_indicator_label.text())
        self.assertIn("SHAKE", window.scene_tab.fx_indicator_label.text())
        self.assertIn("التسديدة اللولبية!!", window.scene_tab.rtl_live_banner.text())

        png_crisp = window.scene_tab.render_scrubbed_frame_png(30)
        window.scene_tab.shader_preset_combo.setCurrentIndex(
            window.scene_tab.shader_preset_combo.findData("crt_scanlines")
        )
        png_crt = window.scene_tab.render_scrubbed_frame_png(30)
        self.assertNotEqual(png_crisp, png_crt)
        self.assertFalse(window.scene_tab.rendered_preview_label.pixmap().isNull())

        # Advance to end of cutscene (tick 59) -> stops cleanly and resets button to Play.
        while window.scene_tab.preview.playing:
            window.scene_tab.advance()
        self.assertEqual(window.scene_tab.scrubber.value(), 59)
        self.assertEqual(window.scene_tab.play_button.text(), "Play")

    def test_qt_block33_arabic_dub_review_tab_filter_edit_save_and_override_export(self):
        from PySide6.QtCore import Qt

        window = self.window
        window.tabs.setCurrentWidget(window.arabic_review_tab)
        widget = window.arabic_review_tab.review_widget
        self.assertGreaterEqual(len(widget.rows()), 60)
        self.assertEqual(widget.rtl_preview_label.layoutDirection(), Qt.RightToLeft)

        # Filter by category (`special_move`), verify filtered IDs, edit one approval via the table.
        widget.set_category_filter("special_move")
        visible_ids = widget.visible_row_ids()
        self.assertIn("move_drive_shot", visible_ids)
        self.assertNotIn("tactics_title", visible_ids)

        row_idx = visible_ids.index("move_drive_shot")
        widget.table.setCurrentCell(row_idx, 5)
        widget.table.item(row_idx, 5).setText("الضربة اللولبية الخاصة")
        widget.table.item(row_idx, 6).setText("Reviewed in Qt tab")
        self.assertIn("الضربة اللولبية الخاصة", widget.rtl_preview_label.text())

        # Clear filter and verify both edited row and untouched empty rows remain intact.
        widget.set_category_filter("")
        self.assertEqual(len(widget.visible_row_ids()), len(widget.rows()))
        self.assertEqual(len(widget.approved_rows()), 1)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            saved_csv = root / "saved_review.csv"
            widget.save_csv(saved_csv)
            self.assertTrue(saved_csv.read_bytes().startswith(b"\xef\xbb\xbf"))
            reloaded = studio.load_arabic_moves_and_ui_review_csv(saved_csv)
            drive_row = next(r for r in reloaded if r["id"] == "move_drive_shot")
            self.assertEqual(drive_row["human_approved_arabic_dub"], "الضربة اللولبية الخاصة")
            self.assertEqual(drive_row["notes"], "Reviewed in Qt tab")

            source = root / "source"
            source.mkdir()
            write_assets(source)
            pack_dir = root / "exported_pack"
            studio.export_classic_mod_pack(window.controller.project, pack_dir, source)
            report = window.arabic_review_tab.export_approved_overrides(pack_dir)
            self.assertEqual(report["approved_review_rows"], 1)
            self.assertEqual(report["roster_applied"], 1)
            story_doc = json.loads((pack_dir / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(
                story_doc["approved_arabic_overrides"]["move_drive_shot"]["ar"],
                "الضربة اللولبية الخاصة",
            )

    def test_qt_block33_classic_mod_wizard_dialog_preview_and_validation_block(self):
        import classic_mod_validator as validator

        window = self.window
        bundle = studio.get_starter_template_bundle("arabic_story_episode")
        window.load_mod_bundle(bundle)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            window.exporter_tab.asset_root_field.setText(str(source))
            window.exporter_tab.fields["description_en"].setPlainText("Wizard Qt test mod")
            window.exporter_tab.fields["description_ar"].setPlainText("تعديل اختبار")
            window.exporter_tab.fields["description_ja"].setPlainText("ウィザードテスト")

            # Blocking check when pack_id is invalid -> never creates destination.
            window.exporter_tab.fields["pack_id"].setText("invalid pack id!")
            blocked_out = root / "blocked_wizard_out"
            blocked = window.open_classic_mod_wizard(output_dir=str(blocked_out), dry_run=True)
            self.assertFalse(blocked["ok"])
            self.assertEqual(blocked["stage"], "validate")
            self.assertFalse(blocked_out.exists())

            # Fix pack_id -> wizard validates, exports, validates exported pack, and generates command.
            window.exporter_tab.fields["pack_id"].setText("studio.wizard.test")
            window.arabic_review_tab.review_widget.set_row_approval("move_tiger_shot", "زئير النمر")
            good_out = root / "good_wizard_out"
            res = window.open_classic_mod_wizard(output_dir=str(good_out), dry_run=True)
            self.assertTrue(res["ok"], res)
            self.assertTrue(good_out.is_dir())
            self.assertTrue(validator.validate_pack(good_out)["valid"])
            self.assertIn("--mod-pack", res["launch_info"]["command"])
            self.assertIn(str(good_out), res["launch_info"]["command"])
            roster_doc = json.loads((good_out / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "زئير النمر")

    def test_qt_block35_readiness_cards_and_trilingual_rtl_ltr_scene_toggle(self):
        from PySide6.QtCore import Qt

        window = self.window
        baseline = studio.analyze_arabic_dub_readiness()
        window.tabs.setCurrentWidget(window.arabic_review_tab)
        widget = window.arabic_review_tab.review_widget
        self.assertIn(f"{baseline['totals']['japanese_default']} japanese_default", widget.readiness_summary_label.text())
        self.assertIn(f"{baseline['totals']['pending_review']} pending_review", widget.readiness_summary_label.text())
        self.assertIn("READY", widget.readiness_summary_label.text())

        widget.set_row_approval("move_drive_shot", "الضربة اللولبية الخاصة")
        self.assertIn(f"{baseline['totals']['approved_custom'] + 1} approved_custom", widget.readiness_summary_label.text())
        self.assertIn(f"{baseline['totals']['pending_review'] - 1} pending_review", widget.readiness_summary_label.text())
        self.assertIn("Arabic Dub Readiness", window.character_tab.dub_readiness_label.text())

        # Wizard dialog shows readiness card cleanly even before running export.
        qt_types = studio._qt_types()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            write_assets(source)
            bad_csv = root / "corrupt.csv"
            bad_csv.write_text("bad_header\n1\n", encoding="utf-8")
            dlg = qt_types["ClassicModWizardDialog"](
                project_provider=lambda: studio.get_starter_template_bundle("arabic_story_episode")["project"],
                asset_root_provider=lambda: source,
                extras_provider=lambda: {"review_csv_path": bad_csv},
                default_output=str(root / "w_out"),
                parent=window,
            )
            self.assertIn("BLOCKED", dlg.readiness_card_label.text())
            blocked = dlg.run_wizard(launch=False)
            self.assertFalse(blocked["ok"])
            self.assertFalse((root / "w_out").exists())

        # SceneBuilderTab AR (RTL) / EN (LTR) / JA (LTR) toggle mirrors layout + produces distinct frames.
        window.tabs.setCurrentWidget(window.scene_tab)
        window.scene_tab.load_special_move_preview("drive_shot")
        window.scene_tab.scrubber.setValue(30)
        rendered_by_lang = {}
        for code, expected_dir, expected_label in (
            ("ar", Qt.RightToLeft, "AR (RTL)"),
            ("en", Qt.LeftToRight, "EN (LTR)"),
            ("ja", Qt.LeftToRight, "JA (LTR)"),
        ):
            idx = window.scene_tab.preview_language.findData(code)
            self.assertEqual(window.scene_tab.preview_language.itemText(idx), expected_label)
            window.scene_tab.preview_language.setCurrentIndex(idx)
            self.app.processEvents()
            self.assertEqual(window.scene_tab.portrait_slot_container.layoutDirection(), expected_dir)
            self.assertEqual(window.scene_tab.rtl_live_banner.layoutDirection(), expected_dir)
            rendered_by_lang[code] = window.scene_tab.render_scrubbed_frame_png(30)
        self.assertNotEqual(rendered_by_lang["ar"], rendered_by_lang["en"])
        self.assertNotEqual(rendered_by_lang["en"], rendered_by_lang["ja"])
        self.assertNotEqual(rendered_by_lang["ar"], rendered_by_lang["ja"])

    def test_qt_block37_template_gallery_and_csv_backup_restore(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dest = root / "gallery_cutscene_kit"
            created = window.open_template_gallery(
                preset_id="custom_cutscene_story_kit",
                dest_dir=str(dest),
                dry_run=True,
            )
            self.assertEqual(created["preset_id"], "custom_cutscene_story_kit")
            self.assertTrue(dest.is_dir())
            scene_ids = [s.to_dict()["id"] for s in window.controller.project.scenes]
            self.assertIn("special_move_drive_shot", scene_ids)

            widget = window.arabic_review_tab.review_widget
            self.assertEqual(widget.csv_path, Path(created["review_csv"]))
            widget.set_row_approval("move_drive_shot", "الضربة المعدلة مؤقتا")
            widget.save_csv()
            backups = studio.list_studio_backups(widget.csv_path)
            self.assertGreaterEqual(len(backups), 1)

            res = widget.restore_backup(backups[0]["path"])
            self.assertIsNotNone(res)
            self.assertEqual(len(widget.approved_rows()), 0)
            self.assertTrue(Path(widget.csv_path).read_bytes().startswith(b"\xef\xbb\xbf"))

    def test_qt_block39_mod_diff_summary_and_shareable_package_export(self):
        import zipfile
        import classic_mod_validator as validator

        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dest = root / "qt_diff_kit"
            created = window.open_template_gallery(
                preset_id="classic_arabic_dub_kit",
                dest_dir=str(dest),
                dry_run=True,
            )
            widget = window.arabic_review_tab.review_widget
            widget.set_row_approval("move_drive_shot", "التسديدة اللولبية للمشاركة")
            widget.save_csv()
            window.arabic_review_tab.export_approved_overrides(dest)

            summary = window.open_mod_diff_summary(dest, dry_run=True)
            self.assertTrue(summary["has_changes"])
            self.assertIn("move_drive_shot", summary["newly_approved_moves_and_ui"])
            self.assertIn("Mod Diff vs classic_mod_kit", window.exporter_tab.report.toPlainText())

            zip_out = root / "qt_share.zip"
            zip_res = window.export_shareable_package(dest, zip_out, format="zip", dry_run=True)
            self.assertTrue(zip_res["validator_report"]["valid"])
            self.assertTrue(zip_out.is_file())
            with zipfile.ZipFile(zip_out, "r") as zf:
                self.assertFalse(any(".studio_backups" in n for n in zf.namelist()))
                self.assertIn("SHA256SUMS.txt", zf.namelist())

            folder_out = root / "qt_share_folder"
            folder_res = window.export_shareable_package(dest, folder_out, format="folder", dry_run=True)
            self.assertTrue(folder_res["validator_report"]["valid"])
            self.assertTrue(validator.validate_pack(folder_out)["valid"])

    def test_qt_block41_shareable_import_and_translator_status_filter_jump(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            src = root / "src_for_share"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", src)
            zip_pkg = root / "pkg_to_import.zip"
            studio.export_shareable_mod_package(src, zip_pkg, format="zip")

            imported_dest = root / "imported_workspace_pack"
            res = window.import_shareable_package(zip_pkg, imported_dest, dry_run=True)
            self.assertTrue(res["sha256_verified"])
            self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], "studio.template.arabic_dub")

            window.tabs.setCurrentWidget(window.arabic_review_tab)
            widget = window.arabic_review_tab.review_widget
            total = len(widget.rows())
            self.assertGreaterEqual(total, 60)
            self.assertIn(f"Remaining to review: {total} / {total}", widget.remaining_badge_label.text())

            # Approve first 2 rows (`move_drive_shot`, `move_twin_shot`) and verify counters & filters.
            widget.set_row_approval("move_drive_shot", "التسديدة اللولبية ١")
            widget.set_row_approval("move_twin_shot", "التسديدة المزدوجة ٢")
            self.assertIn(f"Remaining to review: {total - 2} / {total}", widget.remaining_badge_label.text())

            widget.set_status_filter("approved_custom")
            self.assertEqual(widget.visible_row_ids(), ["move_drive_shot", "move_twin_shot"])

            widget.set_status_filter("japanese_default")
            self.assertEqual(len(widget.visible_row_ids()), total - 2)

            widget.set_status_filter("needs_translation")
            self.assertEqual(len(widget.visible_row_ids()), total - 2)

            # Switch back to All, position on row 0 (`move_drive_shot`, approved), and jump to Next Untranslated!
            widget.set_status_filter("")
            widget.table.setCurrentCell(0, 5)
            jumped1 = widget.jump_to_next_untranslated()
            self.assertEqual(jumped1, "move_golden_combi")
            jumped2 = widget.jump_to_next_untranslated()
            self.assertEqual(jumped2, "move_tiger_shot")

    def test_qt_block43_arabic_dub_batch_sync_dialog_and_audit_asset_health(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "qt_batch_sync_kit"
            created = window.open_template_gallery(
                preset_id="classic_arabic_dub_kit",
                dest_dir=str(pack_dir),
                dry_run=True,
            )
            dub_rows = [
                {
                    "type_id": "1",
                    "role_hint": "FW",
                    "english": "Tsubasa Oozora",
                    "japanese": "大空翼",
                    "current_arabic_default": "تسوباسا أوزورا",
                    "human_arabic_dub": "ماجد المزامنة",
                    "notes": "Qt sync",
                }
            ]
            studio.save_arabic_dub_template_csv(dub_rows, created["dub_template_csv"])

            window.tabs.setCurrentWidget(window.arabic_review_tab)
            window.arabic_review_tab.review_widget.set_row_approval("move_drive_shot", "الضربة اللولبية المتزامنة")

            preview = window.open_arabic_dub_batch_sync(
                pack_dir, dub_template_path=created["dub_template_csv"], dry_run=True, apply=False
            )
            self.assertTrue(preview["ok"], preview["formatted_report"])
            self.assertFalse(preview["applied"])
            self.assertEqual(preview["preview_count"], 2)

            applied = window.open_arabic_dub_batch_sync(
                pack_dir, dub_template_path=created["dub_template_csv"], dry_run=True, apply=True
            )
            self.assertTrue(applied["ok"])
            self.assertTrue(applied["applied"])
            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["players"][0]["display_name"]["ar"], "ماجد المزامنة")
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "الضربة اللولبية المتزامنة")

    def test_qt_block45_audio_pack_tab_import_preview_export_and_mod_sync(self):
        import classic_mod_validator as validator

        window = self.window
        window.tabs.setCurrentWidget(window.audio_pack_tab)
        editor = window.audio_pack_tab.editor_widget
        self.assertEqual(editor.slots_table.rowCount(), len(studio.CLASSIC_AUDIO_PACK_SLOTS))

        # Non-blocking preview / inspect hook
        preview_info = editor.preview_selected_slot("text_typewriter_blip")
        self.assertEqual(preview_info["cue_id"], "text_typewriter_blip")
        self.assertGreater(preview_info["metadata"]["duration_seconds"], 0.0)
        self.assertIn("text_typewriter_blip", editor.preview_label.text())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            wav_payload, _ = studio.synthesize_classic_cue_wav("text_typewriter_blip")
            wav_src = root / "ui_blip.wav"
            wav_src.write_bytes(wav_payload)

            bad_src = root / "bad.wav"
            bad_src.write_bytes(b"INVALID_WAV")
            with self.assertRaises(studio.ValidationError):
                editor.import_wav_to_slot(bad_src, cue_id="text_typewriter_blip")

            imported = editor.import_wav_to_slot(wav_src, cue_id="text_typewriter_blip")
            self.assertIsNotNone(imported)
            self.assertEqual(imported["cue_id"], "text_typewriter_blip")
            self.assertEqual(imported["wav_path"], "text_typewriter_blip.wav")
            # Synced automatically to ModExporterTab audio routes!
            exporter_routes = window.exporter_tab.audio_routes_config()
            self.assertIsNotNone(exporter_routes)
            self.assertIn("text_typewriter_blip", exporter_routes)
            self.assertEqual(exporter_routes["text_typewriter_blip"]["mode"], "wav")
            self.assertIn("wav_bytes", exporter_routes["text_typewriter_blip"])

            # Export audio_pack/ twice -> validates cleanly + creates .studio_backups/ on overwrite
            out_audio = root / "exported_audio_pack"
            first_exp = editor.export_audio_pack(out_audio)
            self.assertTrue(first_exp["ok"])
            self.assertTrue(first_exp["validation"]["valid"])
            self.assertIsNone(first_exp["backup_path"])

            whistle_payload, _ = studio.synthesize_classic_cue_wav("referee_whistle_short")
            whistle_src = root / "whistle_in.wav"
            whistle_src.write_bytes(whistle_payload)
            editor.import_wav_to_slot(whistle_src, cue_id="referee_whistle_short")
            second_exp = editor.export_audio_pack(out_audio)
            self.assertTrue(second_exp["ok"])
            self.assertEqual(second_exp["track_count"], 2)
            self.assertIsNotNone(second_exp["backup_path"])
            self.assertGreaterEqual(len(studio.list_studio_backups(out_audio / "audio_manifest.json")), 1)

            # Full Mod Pack export picks up synced audio routes and passes classic_mod_validator!
            write_assets(root)
            for lang, desc in (("en", "Audio pack mod test"), ("ar", "اختبار حزمة الصوت"), ("ja", "音声パックテスト")):
                window.exporter_tab.fields[f"description_{lang}"].setPlainText(desc)
            mod_dest = root / "studio_mod_with_audio"
            window.exporter_tab.asset_root_field.setText(str(root))
            window.exporter_tab.output_field.setText(str(mod_dest))
            window.exporter_tab.export_classic_mod()
            self.assertEqual(window.exporter_tab.last_exported_pack, mod_dest)
            self.assertTrue((mod_dest / "audio_pack" / "audio_manifest.json").is_file())
            vrep = validator.validate_pack(mod_dest)
            self.assertTrue(vrep["valid"], vrep["errors"])
            reloaded = studio.load_audio_manifest(mod_dest / "audio_pack")
            self.assertIn("text_typewriter_blip", reloaded["track_overrides"])
            self.assertIn("referee_whistle_short", reloaded["track_overrides"])

    def test_qt_block47_story_flowchart_viewer_colors_and_click_to_jump(self):
        window = self.window
        intro = scene_data()
        intro["id"] = "scene_intro"
        intro["markers"] = [{"id": "start", "tick": 0}, {"id": "branch_win", "tick": 19}]
        intro["dialogue_cues"][0]["choices"] = [
            {"id": "to_win", "label": text("Win", "فوز", "勝利"), "target_id": "branch_win"},
        ]
        branch_win = scene_data()
        branch_win["id"] = "branch_win"
        branch_win["dialogue_cues"][0]["choices"] = []
        orphan = scene_data()
        orphan["id"] = "orphan_scene"
        orphan["dialogue_cues"][0]["choices"] = []

        project = make_project(True)
        project.scenes = [
            studio.SceneDocument.from_dict(intro),
            studio.SceneDocument.from_dict(branch_win),
            studio.SceneDocument.from_dict(orphan),
        ]
        window.replace_project(project)

        self.assertIn("orphan", window.scene_tab.story_graph_status_label.text().lower())
        dialog = window.open_story_flowchart(show=False)
        fw = dialog.flowchart_widget
        self.assertTrue(fw.analysis["ok"])
        self.assertEqual(fw.node_tree.topLevelItemCount(), 3)
        self.assertGreaterEqual(len(fw.graph_scene.items()), 6)
        self.assertEqual(fw._node_items["scene_intro"].text(1), "ENTRY")
        self.assertEqual(fw._node_items["branch_win"].text(1), "ENDING")
        self.assertEqual(fw._node_items["orphan_scene"].text(1), "ORPHAN")
        self.assertIn("orphan_scene", fw.ascii_preview.toPlainText())

        # Clicking / selecting a node switches tab back to Scene Builder and selects that scene!
        window.tabs.setCurrentWidget(window.exporter_tab)
        self.assertTrue(fw.select_node("branch_win"))
        self.assertEqual(window.tabs.currentWidget(), window.scene_tab)
        self.assertEqual(window.scene_tab.scenes.currentText(), "branch_win")

        # Loading a broken story_pack.json marks broken node crimson ("BROKEN")
        broken_pack = {
            "format_version": 1,
            "entry_scene_id": "broken_root",
            "scenes": [{
                "scene_id": "broken_root",
                "lines": [{
                    "speaker": text(), "body": text(),
                    "choices": [{"choice_id": "bad", "label": text(), "next_scene_id": "missing_target"}],
                }],
            }],
        }
        fw.load_source(broken_pack)
        self.assertFalse(fw.analysis["ok"])
        self.assertEqual(fw._node_items["broken_root"].text(1), "BROKEN")

    def test_qt_block49_formation_pitch_widget_rtl_flip_two_click_swap_and_sync(self):
        window = self.window
        window.tabs.setCurrentWidget(window.character_tab)
        dialog = window.character_tab.open_formation_editor(show=False)
        pw = dialog.pitch_widget
        pw.resize(680, 420)
        pw.pitch_canvas.resize(480, 300)
        self.app.processEvents()

        self.assertEqual(len(pw.pitch_canvas.slot_buttons), 11)
        self.assertGreater(pw.bench_list.count(), 0)

        # RTL Pitch Flip moves GK from left side (< FW) to right side (> FW)
        gk_ltr_x = pw.slot_center_x(0)
        fw_ltr_x = pw.slot_center_x(9)
        self.assertLess(gk_ltr_x, fw_ltr_x)
        pw.rtl_flip_check.setChecked(True)
        self.app.processEvents()
        self.assertGreater(pw.slot_center_x(0), pw.slot_center_x(9))

        # Switch to 4-3-3 and perform two-click starter<->starter swap via real QPushButton clicks
        pw.formation_combo.setCurrentIndex(pw.formation_combo.findData(1))
        pw.pitch_canvas.slot_buttons[9].click()
        pw.pitch_canvas.slot_buttons[10].click()
        self.assertEqual(pw.lineup["formation_id"], 1)
        self.assertEqual(pw.lineup["starting_actor_ids"][9], 11)
        self.assertEqual(pw.lineup["starting_actor_ids"][10], 10)

        # Swap GK slot 0 with Bench slot 0 -> auto-syncs into LineupTacticsTab!
        pw.click_slot("starter", 0)
        pw.click_slot("bench", 0)
        self.assertEqual(pw.lineup["starting_actor_ids"][0], 12)
        self.assertTrue(window.lineup_tab.include_lineup.isChecked())
        self.assertEqual(window.lineup_tab.starter_spins[0].value(), 12)
        self.assertEqual(window.lineup_tab.formation_combo.currentData(), 1)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "qt_formation_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)
            saved = pw.save_roster_override(pack_dir)
            self.assertTrue(saved["ok"])
            self.assertIsNotNone(saved["backup_path"])
            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["teams"][0]["starting_actor_ids"][0], 12)
            self.assertEqual(roster_doc["teams"][0]["formation_id"], 1)

    def test_qt_block51_trilingual_heatmap_widget_and_click_to_jump(self):
        window = self.window
        gap_scene = scene_data()
        gap_scene["id"] = "scene_gap"
        gap_scene["dialogue_cues"][0]["speaker"] = {"en": "Majid", "ar": "", "ja": "翼"}
        gap_char = character_data(256)
        gap_char["names"] = {"en": "Hero", "ar": "بطل", "ja": ""}
        project = make_project(True)
        project.scenes = [studio.SceneDocument.from_dict(gap_scene)]
        project.characters = studio.CharacterCatalog.from_dict({"version": 1, "characters": [gap_char]})
        window.replace_project(project)

        dlg = window.open_trilingual_heatmap(show=False)
        hw = dlg.heatmap_widget
        self.assertEqual(hw.heatmap_table.rowCount(), 4)
        self.assertIn("%", hw.heatmap_table.item(0, 3).text())
        self.assertGreater(hw.gaps_table.rowCount(), 2)

        # Jump to Scene Builder gap -> switches tab & selects scene_gap
        window.tabs.setCurrentWidget(window.exporter_tab)
        jumped_scene = hw.jump_to_item("scene_gap", "ar")
        self.assertIsNotNone(jumped_scene)
        self.assertEqual(window.tabs.currentWidget(), window.scene_tab)
        self.assertEqual(window.scene_tab.scenes.currentText(), "scene_gap")

        # Jump to Character gap -> switches tab & selects actor 256
        jumped_char = hw.jump_to_item("256", "ja")
        self.assertIsNotNone(jumped_char)
        self.assertEqual(window.tabs.currentWidget(), window.character_tab)
        self.assertEqual(window.character_tab.identity, 256)

        # Jump to Arabic Moves & UI Review CSV gap -> switches tab & selects row
        jumped_csv = hw.jump_to_item("move_tiger_shot", "ar")
        self.assertIsNotNone(jumped_csv)
        self.assertEqual(window.tabs.currentWidget(), window.arabic_review_tab)
        rev_widget = window.arabic_review_tab.review_widget
        curr_row = rev_widget.table.currentRow()
        self.assertGreaterEqual(curr_row, 0)
        self.assertEqual(rev_widget.table.item(curr_row, 0).text(), "move_tiger_shot")

    def test_qt_block53_move_balance_tuner_and_export_audit_report(self):
        import classic_mod_validator as validator

        window = self.window
        window.tabs.setCurrentWidget(window.character_tab)
        dlg = window.character_tab.open_move_balance_tuner(show=False)
        bw = dlg.balance_widget
        self.assertEqual(bw.table.rowCount(), len(studio.CLASSIC_REVIEW_MOVE_SPECS))

        warn_eval = bw.apply_selected_tuning(310, 80, move_key="move_drive_shot")
        self.assertFalse(warn_eval["within_classic_envelope"])
        self.assertIn("OUTSIDE CLASSIC ENVELOPE", bw.warning_badge_label.text())

        bw.reset_selected_to_baseline("move_drive_shot")
        self.assertIn("BALANCED", bw.warning_badge_label.text())
        ok_eval = bw.apply_selected_tuning(195, 210, move_key="move_drive_shot")
        self.assertTrue(ok_eval["within_classic_envelope"])

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_dir = root / "qt_balance_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)
            saved = bw.save_to_roster_override(pack_dir)
            self.assertTrue(saved["ok"])
            self.assertIsNotNone(saved["backup_path"])
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            # Export human-readable Markdown audit report from ModExporterTab
            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            out_md = root / "qt_audit_report.md"
            rep = window.exporter_tab.export_audit_report(pack_dir, out_md)
            self.assertIsNotNone(rep)
            self.assertTrue(rep["ok"])
            self.assertTrue(out_md.is_file())
            self.assertIn("AUDIT REPORT EXPORTED", window.exporter_tab.report.toPlainText())

    def test_qt_block55_preflight_dashboard_fix_jump_markdown_and_clone(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws_dir = root / "qt_starter_ws"
            cloned = window.clone_starter_workspace(ws_dir, project_name="Studio Workspace Cup", dry_run=True)
            self.assertTrue(cloned["ok"])
            self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], "studio.workspace.studio_workspace_cup")

            dlg = window.open_preflight_dashboard(ws_dir, show=False)
            pw = dlg.preflight_widget
            self.assertEqual(pw.checklist_table.rowCount(), 8)
            self.assertTrue(pw.analysis["ready"])

            # One-click Fix / Jump switches cleanly to the right Studio tabs!
            window.tabs.setCurrentWidget(window.exporter_tab)
            pw.fix_check("audio_pack")
            self.assertEqual(window.tabs.currentWidget(), window.audio_pack_tab)

            pw.fix_check("lineup_gk")
            self.assertEqual(window.tabs.currentWidget(), window.lineup_tab)

            pw.fix_check("story_graph")
            self.assertEqual(window.tabs.currentWidget(), window.scene_tab)

            out_md = root / "preflight_report.md"
            md_res = pw.export_preflight_markdown(out_md, mod_dir=ws_dir)
            self.assertIsNotNone(md_res)
            self.assertTrue(out_md.is_file())
            self.assertIn("# Classic Mod Audit Report", out_md.read_text(encoding="utf-8"))

    def test_qt_block57_snapshot_diff_dialog_and_live_preview_toolbar(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_a = root / "pack_a"
            pack_b = root / "pack_b"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_a)
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_b)

            manifest_a = pack_a / "manifest.json"
            orig_bytes = manifest_a.read_bytes()
            data_a = json.loads(manifest_a.read_text(encoding="utf-8"))
            data_a["author"] = "Modified Pack A Author"
            manifest_a.write_text(json.dumps(data_a, indent=2) + "\n", encoding="utf-8")

            dlg = window.open_snapshot_diff_restore(pack_a, pack_b, show=False)
            dw = dlg.diff_widget
            self.assertGreaterEqual(dw.diff_table.rowCount(), 1)
            self.assertIn("manifest.json", dw.analysis["modified_files"])

            res = dw.restore_selected_file("manifest.json")
            self.assertIsNotNone(res)
            self.assertTrue(res["ok"])
            self.assertEqual(manifest_a.read_bytes(), orig_bytes)
            self.assertNotIn("manifest.json", dw.analysis["modified_files"])

            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            sdl_dry = window.launch_live_preview(host="sdl", language="ar", preview_scene="duel_clash", dry_run=True)
            self.assertTrue(sdl_dry["ok"])
            self.assertIn("--lang", sdl_dry["command"])
            self.assertIn("ar", sdl_dry["command"])
            self.assertIn("--preview-stats-compare", sdl_dry["command"])

            win_dry = window.launch_live_preview(host="win32", language="en", preview_scene="set_piece", dry_run=True)
            self.assertTrue(win_dry["ok"])
            self.assertIn("--language", win_dry["command"])
            self.assertIn("en", win_dry["command"])
            self.assertIn("--preview-set-piece", win_dry["command"])

    def test_qt_block59_global_search_jump_and_rules_campaign_inspector(self):
        window = self.window
        # Search scenes & jump
        scenes = [s.to_dict() for s in window.controller.project.scenes]
        first_scene_id = scenes[0]["id"]
        dlg = window.open_workspace_search(first_scene_id, show=False)
        sw = dlg.search_widget
        self.assertGreaterEqual(sw.results_table.rowCount(), 1)
        scene_hit = next(r for r in sw.last_report["results"] if r["category"] == "scene")
        self.assertTrue(window.jump_to_search_result(scene_hit))
        self.assertEqual(window.tabs.currentWidget(), window.scene_tab)

        # Search Arabic review row & jump
        review_rows = window.arabic_review_tab.review_widget.rows()
        if review_rows:
            rid = review_rows[0]["id"]
            sw.run_search(rid)
            rev_hit = next(r for r in sw.last_report["results"] if r["category"] == "arabic_review_csv")
            self.assertTrue(window.jump_to_search_result(rev_hit))
            self.assertEqual(window.tabs.currentWidget(), window.arabic_review_tab)

        # Search audio cue & jump
        sw.run_search("whistle")
        audio_hit = next(r for r in sw.last_report["results"] if r["category"] == "audio")
        self.assertTrue(window.jump_to_search_result(audio_hit))
        self.assertEqual(window.tabs.currentWidget(), window.audio_pack_tab)

        # Rules & Campaign Preset Inspector clamps out-of-range inputs and applies cleanly
        idlg = window.open_rules_campaign_inspector(show=False)
        iw = idlg.inspector_widget
        iw.halftime_spin.setValue(-50)
        iw.carrier_speed_spin.setValue(9000)
        bad_report = iw.refresh_inspection()
        self.assertFalse(bad_report["valid"])

        applied = iw.apply_to_workspace()
        self.assertEqual(applied["rules_config"]["halftime_recovery_percent"], 0)
        self.assertEqual(applied["rules_config"]["carrier_speed_scale_permille"], 5000)
        self.assertTrue(window.lineup_tab.include_rules.isChecked())
        self.assertEqual(window.lineup_tab.build_rules_dict()["halftime_recovery_percent"], 0)
        self.assertEqual(window.lineup_tab.build_rules_dict()["carrier_speed_scale_permille"], 5000)

    def test_qt_block61_story_simulator_shortcuts_and_theme_switcher(self):
        from PySide6.QtCore import Qt
        window = self.window
        story_doc = {
            "entry_scene_id": "s1",
            "scenes": [
                {
                    "scene_id": "s1",
                    "lines": [
                        {
                            "speaker": {"en": "Majid", "ar": "ماجد", "ja": "翼"},
                            "body": {"en": "Pass left?", "ar": "نمرر يساراً؟", "ja": "左へ出す？"},
                            "choices": [
                                {
                                    "choice_id": "go_s2",
                                    "label": {"en": "Pass!", "ar": "مرر!", "ja": "パス！"},
                                    "next_scene_id": "s2",
                                    "set_flag": "passed_left",
                                }
                            ],
                        }
                    ],
                },
                {
                    "scene_id": "s2",
                    "lines": [
                        {
                            "speaker": {"en": "Yassin", "ar": "ياسين", "ja": "岬"},
                            "body": {"en": "Nice pass!", "ar": "تمريرة رائعة!", "ja": ""},
                            "choices": [],
                        }
                    ],
                },
            ],
        }
        sdlg = window.open_story_simulator(story_doc, start_scene_id="s1", language="ar", show=False)
        sw = sdlg.simulator_widget
        self.assertEqual(sw.dialogue_view.layoutDirection(), Qt.RightToLeft)
        view_s2 = sw.choose_branch("go_s2")
        self.assertEqual(view_s2["scene_id"], "s2")
        self.assertTrue(view_s2["flags"]["passed_left"])
        self.assertTrue(any("missing JA" in w for w in view_s2["warnings"]))

        # Switch language to EN -> LTR
        sw.lang_combo.setCurrentIndex(sw.lang_combo.findData("en"))
        self.assertEqual(sw.dialogue_view.layoutDirection(), Qt.LeftToRight)

        # Shortcuts dialog & theme / text-scale switcher
        hdlg = window.open_shortcuts_help(show=False)
        self.assertGreaterEqual(hdlg.shortcuts_table.rowCount(), 10)
        spec_hc = window.toggle_studio_theme()
        self.assertEqual(spec_hc["theme_id"], "high_contrast")
        spec_scale = window.set_ui_font_scale(130)
        self.assertEqual(spec_scale["font_scale_percent"], 130)
        window.set_studio_theme("dark")
        window.set_ui_font_scale(100)

    def test_qt_block63_team_kit_palette_customizer_and_asset_inspector(self):
        window = self.window
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            window.asset_root = root
            dlg = window.open_team_kit_palette_customizer(show=False)
            kw = dlg.kit_widget
            kw.load_preset_colors("shutetsu_red")
            res = kw.apply_kit()
            self.assertIsNotNone(res)
            self.assertTrue(window.lineup_tab.include_lineup.isChecked())
            self.assertEqual(window.lineup_tab.build_lineup_dict()["primary_rgb"], {"r": 193, "g": 18, "b": 31})
            asset_rep = kw.inspect_assets(window.controller.project, root)
            self.assertTrue(asset_rep["ok"])
            self.assertGreaterEqual(kw.asset_table.rowCount(), 0)

    def test_qt_block65_campaign_bracket_designer_and_export_profiles(self):
        window = self.window
        dlg = window.open_campaign_bracket_designer(show=False)
        bw = dlg.bracket_widget
        self.assertEqual(bw.stage_tree.topLevelItemCount(), 5)
        self.assertTrue(bw.last_validation["valid"])

        res = bw.apply_bracket()
        self.assertIsNotNone(res)
        self.assertEqual(len(window.exporter_tab.campaign_bracket_stages), 5)
        self.assertEqual(len(window.lineup_tab.stage_overrides() or []), 5)

        p_dub = window.apply_export_profile("arabic_dub_review")
        self.assertEqual(p_dub["id"], "arabic_dub_review")
        self.assertFalse(window.lineup_tab.include_rules.isChecked())
        self.assertFalse(window.exporter_tab.bundle_audio_cues.isChecked())

        p_full = window.apply_export_profile("rebirth_full_pack")
        self.assertEqual(p_full["id"], "rebirth_full_pack")
        self.assertTrue(window.lineup_tab.include_rules.isChecked())
        self.assertTrue(window.exporter_tab.bundle_audio_cues.isChecked())
        self.assertEqual(window.exporter_tab.shader_preset_combo.currentData(), "crt_scanlines")

    def test_qt_block67_arabic_csv_merge_wizard(self):
        window = self.window
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            base_rev = root / "arabic_moves_and_ui_review.csv"
            rows = studio.load_arabic_moves_and_ui_review_csv(kit_dir / "arabic_moves_and_ui_review.csv")
            studio.save_arabic_moves_and_ui_review_csv(rows, base_rev, create_backup=False)
            window.arabic_review_tab.review_widget.load_csv(base_rev)

            ext_rev = root / "external.csv"
            ext_rows = [{**rows[0], "human_approved_arabic_dub": "تصويبة السحاب المعتمدة"}]
            studio.save_arabic_moves_and_ui_review_csv(ext_rows, ext_rev, create_backup=False)

            dlg = window.open_arabic_csv_merge_wizard(base_rev, ext_rev, show=False)
            mw = dlg.merge_widget
            self.assertIsNotNone(mw.last_report)
            self.assertEqual(mw.last_report["changed_count"], 1)
            res = mw.apply_merge()
            self.assertTrue(res["applied"])
            self.assertIsNotNone(res["backup_path"])
            reloaded = window.arabic_review_tab.review_widget.rows()
            self.assertEqual(reloaded[0]["human_approved_arabic_dub"], "تصويبة السحاب المعتمدة")

    def test_qt_block69_recovery_audit_and_host_smoke_buttons(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            window.asset_root = root
            ws = root / "qt_recovery_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Qt Recovery Cup", preset_id="classic_mod_kit")
            rev_path = ws / "arabic_moves_and_ui_review.csv"
            rev_path.write_bytes(rev_path.read_bytes()[3:])

            audit_res = window.run_recovery_audit(ws, apply_fixes=True)
            self.assertTrue(audit_res["ok"])
            self.assertEqual(audit_res["fix_result"]["applied_count"], 1)
            self.assertTrue(rev_path.read_bytes().startswith(b"\xef\xbb\xbf"))

            for code, txt in (("en", "Smoke mod"), ("ar", "اختبار الدخان"), ("ja", "スモーク")):
                fld = window.exporter_tab.fields[f"description_{code}"]
                if hasattr(fld, "setPlainText"):
                    fld.setPlainText(txt)
                else:
                    fld.setText(txt)

            smoke_res = window.run_host_smoke_verify(dry_run=True)
            self.assertTrue(smoke_res["ok"])
            self.assertTrue(smoke_res["validator_valid"])
            self.assertEqual(smoke_res["commands"]["ar"][2:5], ["--first-match", "--no-audio", "--render-check"])

    def test_qt_block71_release_summary_and_rtl_fit_preview(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        rev_widget = window.arabic_review_tab.review_widget
        self.assertGreater(len(rev_widget.rows()), 0)
        rev_widget.table.setCurrentCell(0, 5)
        self.assertIn("[", rev_widget.rtl_fit_hint_label.text())
        self.assertIn("RTL Line-Fit", window.arabic_review_tab.rtl_fit_summary_label.text())

        # Overly long Arabic entry stays non-blocking and displays [LIKELY_WRAP]
        item = rev_widget.table.item(0, 5)
        item.setText("الضربة اللولبية المزدوجة الخارقة الطويلة جدا للمباراة النهائية")
        self.app.processEvents()
        self.assertIn("LIKELY_WRAP", rev_widget.rtl_fit_hint_label.text())

        # NameBank actor preview in CharacterManagerTab also shows fit metrics
        nb = window.character_tab.name_bank_widget
        nb.load_entries([{"actor_id": 1, "en": "Tsubasa", "ar": "ماجد", "ja": "大空翼"}])
        nb.select_actor_row(1)
        nb._update_rtl_preview(0)
        self.assertIn("FITS", nb.rtl_preview.text())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            window.asset_root = root
            ws = root / "qt_release_ws"
            out_dir = root / "qt_release_out"
            studio.clone_starter_kit_workspace(ws, project_name="Qt Release", preset_id="classic_mod_kit")
            rel = window.generate_mod_release_summary(ws, output_dir=out_dir, write=True)
            self.assertTrue(rel["ok"])
            self.assertTrue(rel["validator_valid"])
            self.assertTrue((out_dir / "MOD_RELEASE_SUMMARY.md").is_file())
            self.assertIn(rel["validator_sha256"], window.exporter_tab.report.toPlainText())

    def test_qt_block73_reimport_and_arabic_completion_meter_filter(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        rev_widget = window.arabic_review_tab.review_widget
        total_rows = len(rev_widget.rows())
        self.assertGreater(total_rows, 0)
        self.assertIn("Actors Reviewed:", rev_widget.completion_meter_label.text())
        self.assertIn("RTL Fit Warnings:", rev_widget.completion_meter_label.text())

        # Batch approve valid Arabic entry with undo-backed restoration + RTL wrap filter
        target_id = rev_widget.rows()[0]["id"]
        long_wrap_ar = "التسديدة اللولبية الخارقة المزدوجة في الوقت الإضافي الطويل جدا"
        res_batch = rev_widget.batch_approve_valid_rows({target_id: long_wrap_ar}, save_to_disk=False)
        self.assertTrue(res_batch["ok"])
        self.assertEqual(res_batch["approved_count"], 1)
        self.assertTrue(rev_widget.undo_batch_button.isEnabled())

        idx_wrap = rev_widget.status_filter.findData("rtl_likely_wrap")
        self.assertGreaterEqual(idx_wrap, 0)
        rev_widget.status_filter.setCurrentIndex(idx_wrap)
        self.assertIn(target_id, rev_widget.visible_row_ids())

        undone = rev_widget.undo_last_batch_approve(save_to_disk=False)
        self.assertTrue(undone["undone"])
        rev_widget.status_filter.setCurrentIndex(0)
        self.assertEqual(rev_widget.rows()[0]["human_approved_arabic_dub"], "")

        # Export -> reset -> re-import cleanly + invalid pack rejection preserves state
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            exported = root / "qt_block73_exported"
            window.exporter_tab.asset_root_field.setText(str(root))
            window.asset_root = root
            for code, txt in (("en", "Roundtrip mod"), ("ar", "اختبار إعادة التحميل"), ("ja", "ラウンドトリップ")):
                fld = window.exporter_tab.fields[f"description_{code}"]
                if hasattr(fld, "setPlainText"):
                    fld.setPlainText(txt)
                else:
                    fld.setText(txt)
            window.exporter_tab.output_field.setText(str(exported))
            window.exporter_tab.campaign_bracket_stages = list(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
            window.exporter_tab.export_classic_mod()

            window.replace_project(studio.StudioProject.new())
            window.exporter_tab.campaign_bracket_stages = []
            loaded = window.load_exported_mod_pack(exported)
            self.assertTrue(loaded["validator_report"]["valid"])
            self.assertEqual(len(window.exporter_tab.campaign_bracket_stages), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))
            saved_pid = window.controller.project.manifest.to_dict()["pack_id"]

            corrupt = root / "corrupt_pack"
            corrupt.mkdir()
            (corrupt / "manifest.json").write_text("{broken json", encoding="utf-8")
            with self.assertRaises(studio.ValidationError):
                studio.load_exported_mod_pack_into_project(corrupt)
            self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], saved_pid)

    def test_qt_block75_balance_comparator_and_guided_arabic_patch(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)

        dlg = window.open_rules_campaign_inspector(show=False)
        rw = dlg.inspector_widget
        rw.carrier_speed_spin.setValue(2500)
        rw.refresh_inspection()
        self.assertIsNotNone(rw.last_pacing_report)
        self.assertGreater(rw.last_pacing_report["alert_count"], 0)
        self.assertIn("pacing_comparator", rw.preview_text.toPlainText())
        rw.apply_to_workspace()

        pacing = window.compare_mod_balance_pacing()
        self.assertTrue(pacing["non_blocking"])
        self.assertGreater(pacing["alert_count"], 0)
        self.assertIn("Balance Pacing Comparator", window.exporter_tab.report.toPlainText())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_assets(root)
            window.exporter_tab.asset_root_field.setText(str(root))
            window.asset_root = root
            for code, txt in (("en", "Guided patch"), ("ar", "اختبار التوجيه"), ("ja", "パッチ")):
                fld = window.exporter_tab.fields[f"description_{code}"]
                if hasattr(fld, "setPlainText"):
                    fld.setPlainText(txt)
                else:
                    fld.setText(txt)

            rev_tab = window.arabic_review_tab
            first_id = rev_tab.review_widget.rows()[0]["id"]
            rev_tab.review_widget.set_row_approval(first_id, "الضربة اللولبية المعتمدة")
            out_dir = root / "guided_arabic_patch"
            guided = rev_tab.next_unapproved_and_export_patch(
                output_dir=out_dir, after_id=first_id, save_csv=False
            )
            self.assertTrue(guided["ok"])
            self.assertTrue(guided["next_unapproved"]["found"])
            self.assertNotEqual(guided["next_unapproved"]["entry"]["id"], first_id)
            self.assertIsNotNone(guided["export_report"])
            self.assertTrue(studio.inspect_classic_mod_pack(out_dir)["valid"])

    def test_qt_block77_cross_ref_check_and_draft_snapshot_roundtrip(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "qt_xref_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Qt XRef", preset_id="classic_mod_kit")
            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "bad_qt_rule",
                "priority": 5,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "kickoff"},
                "then": [{"kind": "play_cutscene", "scene_id": "missing_qt_scene"}],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")

            xref = window.run_cross_reference_check(ws)
            self.assertFalse(xref["ok"])
            self.assertIn("DANGLING_TRIGGER_SCENE", window.exporter_tab.report.toPlainText())

            # Opt-in draft snapshot save -> reset -> restore in CreatorStudioWindow
            draft_ws = root / "qt_draft_ws"
            draft_ws.mkdir()
            window.exporter_tab.fields["pack_id"].setText("draft.restore.pack")
            window.exporter_tab.campaign_bracket_stages = list(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
            first_id = window.arabic_review_tab.review_widget.rows()[0]["id"]
            window.arabic_review_tab.review_widget.set_row_approval(first_id, "مسودة محفوظة")
            saved = window.save_draft_snapshot(draft_ws, notes="qt wip")
            self.assertTrue(saved["ok"])

            window.replace_project(studio.StudioProject.new())
            window.exporter_tab.campaign_bracket_stages = []
            window.arabic_review_tab.review_widget.set_row_approval(first_id, "")
            restored = window.restore_draft_snapshot(draft_ws)
            self.assertTrue(restored["ok"])
            self.assertEqual(window.controller.project.manifest.to_dict()["pack_id"], "draft.restore.pack")
            self.assertEqual(len(window.exporter_tab.campaign_bracket_stages), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))
            self.assertEqual(window.arabic_review_tab.review_widget.rows()[0]["human_approved_arabic_dub"], "مسودة محفوظة")

    def test_qt_block79_stage_ai_profiles_and_dual_csv_summary(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)

        bdlg = window.open_campaign_bracket_designer(show=False)
        bw = bdlg.bracket_widget
        idx_press = bw.ai_stance_combo.findData("pressing")
        self.assertGreaterEqual(idx_press, 0)
        bw.ai_stance_combo.setCurrentIndex(idx_press)
        bw.ai_pressure_spin.setValue(220)
        bw.ai_gk_bias_spin.setValue(65)
        bw.ai_move_freq_spin.setValue(250)
        bw.add_or_update_stage()
        stages = bw.stages_list()
        self.assertEqual(stages[0]["ai_tactics_profile"]["formation_stance"], "pressing")
        self.assertEqual(stages[0]["ai_tactics_profile"]["pressure_intensity_pct"], 220)

        rdlg = window.open_rules_campaign_inspector(show=False)
        rw = rdlg.inspector_widget
        rw.stage_ai_pressure_spin.setValue(600)
        rw.clamp_inputs()
        self.assertEqual(rw.stage_ai_pressure_spin.value(), 300)
        self.assertIn("stage_ai_tactics_profile", rw.preview_text.toPlainText())

        rev_tab = window.arabic_review_tab
        self.assertIn("Dual-CSV Arabic Summary:", rev_tab.dual_csv_summary_label.text())
        self.assertIn("Actors:", rev_tab.dual_csv_summary_label.text())
        dual = rev_tab.dual_csv_summary()
        self.assertEqual(dual["totals"]["total"], 123)

    def test_qt_block81_pre_export_readiness_button(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.exporter_tab.pre_export_readiness_button.text(), "Pre-Export Readiness")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "qt_ready_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Qt Ready", preset_id="classic_mod_kit")
            ok_rep = window.run_pre_export_readiness(ws)
            self.assertTrue(ok_rep["ready"])
            self.assertIn("Pre-Export Readiness", window.exporter_tab.report.toPlainText())

            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "qt_broken_ready",
                "priority": 1,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "kickoff"},
                "then": [{"kind": "play_cutscene", "scene_id": "missing_qt_ready_scene"}],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")
            blk = window.run_pre_export_readiness(ws)
            self.assertEqual(blk["status"], "blocked")
            self.assertFalse(blk["ready"])

    def test_qt_block83_story_fit_simulator_and_footprint_button(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.exporter_tab.footprint_button.text(), "Asset Footprint")

        fit_scene = window.scene_tab.preview_dialogue_fit()
        self.assertTrue(fit_scene["ok"])
        self.assertIn("Story Line-Fit", window.scene_tab.story_fit_label.text())

        overflow_story = {
            "entry_scene_id": "s_fit",
            "scenes": [
                {
                    "scene_id": "s_fit",
                    "lines": [
                        {
                            "speaker": {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
                            "body": {
                                "en": "Word " * 35,
                                "ar": "كلمة " * 35,
                                "ja": "長文テスト文字列 " * 15,
                            },
                            "choices": [
                                {
                                    "choice_id": "c1",
                                    "label": {
                                        "en": "Very long English branching choice label",
                                        "ar": "خيار عربي طويل جدا يتجاوز حد الزر",
                                        "ja": "とても長い選択肢ボタンのテキスト",
                                    },
                                    "next_scene_id": "",
                                }
                            ],
                        }
                    ],
                }
            ],
        }
        sim_dlg = window.open_story_simulator(overflow_story, language="ar", show=False)
        sw = sim_dlg.simulator_widget
        sim_fit = sw.current_dialogue_fit_report()
        self.assertFalse(sim_fit["fits_cleanly"])
        self.assertGreaterEqual(len(sim_fit["overflow_lines"]), 1)
        self.assertGreaterEqual(len(sim_fit["long_choices"]), 1)
        self.assertIn("REVIEW", sw.dialogue_fit_label.text())

        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "qt_fp_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Qt Footprint", preset_id="classic_mod_kit")
            fp = window.inspect_mod_footprint(ws)
            self.assertTrue(fp["ok"])
            self.assertIn("Asset Footprint", window.exporter_tab.report.toPlainText())

    def test_qt_block85_preset_delta_and_bookmark_resume(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.exporter_tab.preset_delta_button.text(), "Classic vs Rebirth Delta")

        # Modify a rule + team color in LineupTab and inspect Preset Delta report
        lineup = window.lineup_tab.build_lineup_dict()
        lineup["primary_rgb"] = {"r": 170, "g": 24, "b": 42}
        rules = window.lineup_tab.rules_config() or dict(studio.CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS[0]["rules"])
        rules["halftime_recovery_percent"] = 70
        stage_st = {
            "stage_id": 2,
            "opponent_team_id": 2,
            "half_length_ticks": 1800,
            "tie_policy": "extra_time_and_penalties",
            "enemy_scale_bps": 11500,
            "halftime_recovery_percent": 90,
            "xp_multiplier_bps": 12000,
            "cutscene_id": "",
            "bgm_track_id": "",
        }
        window.lineup_tab.apply_extras(lineup, rules, [stage_st])

        delta_res = window.show_preset_delta_summary()
        self.assertTrue(delta_res["has_deltas"])
        report_txt = window.exporter_tab.report.toPlainText()
        self.assertIn("Classic 1990 vs Active Preset Delta Summary", report_txt)
        self.assertIn("#AA182A", report_txt)

        # Save draft snapshot with translator bookmark & filter state, then mutate and restore
        rw = window.arabic_review_tab.review_widget
        all_rows = rw.rows()
        self.assertGreater(len(all_rows), 5)
        target_row = all_rows[3]
        cidx = rw.category_filter.findData(target_row["category"])
        rw.category_filter.setCurrentIndex(max(0, cidx))
        self.assertTrue(rw.select_row(target_row["id"]))
        saved_bm = window.arabic_review_tab.current_bookmark()
        self.assertEqual(saved_bm["row_id"], target_row["id"])
        self.assertEqual(saved_bm["category"], target_row["category"])

        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "qt_bm_ws"
            ws.mkdir()
            snap = window.save_draft_snapshot(ws, notes="Qt Block 85 bookmark test")
            self.assertEqual(snap["arabic_review_cursor"]["row_id"], target_row["id"])

            # Mutate filter/selection away from bookmarked position
            rw.category_filter.setCurrentIndex(0)
            rw.select_row(all_rows[0]["id"])
            self.assertEqual(window.arabic_review_tab.current_bookmark()["row_id"], all_rows[0]["id"])

            restored = window.restore_draft_snapshot(ws)
            self.assertEqual(restored["arabic_review_cursor"]["row_id"], target_row["id"])
            resumed_bm = window.arabic_review_tab.current_bookmark()
            self.assertEqual(resumed_bm["row_id"], target_row["id"])
            self.assertEqual(resumed_bm["category"], target_row["category"])

            # Next Section button advances to another category cleanly
            sec_res = window.arabic_review_tab.jump_next_review_section()
            self.assertTrue(sec_res["ok"])
            self.assertTrue(bool(sec_res["selected_row_id"]))

    def test_qt_block87_glossary_check_and_starter_cloner(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.arabic_review_tab.glossary_check_button.text(), "Glossary Consistency")

        with tempfile.TemporaryDirectory() as directory:
            dest = Path(directory) / "qt_cloned_mod"
            cloned = window.new_mod_from_starter_kit(
                dest,
                pack_id="qt.starter.clone",
                name="Qt Starter Clone",
                author="Qt Tester",
                version="2.0.1",
            )
            self.assertTrue(cloned["ok"])
            self.assertEqual(cloned["pack_id"], "qt.starter.clone")
            self.assertEqual(window.exporter_tab.output_field.text(), str(dest))

            clean_gl = window.run_glossary_consistency_check(dest)
            self.assertTrue(clean_gl["ok"])
            self.assertEqual(clean_gl["placeholder_count"], 0)
            for finding in clean_gl["findings"]:
                self.assertEqual(finding["severity"], "warning")
                self.assertNotEqual(finding["code"], "LEFTOVER_PLACEHOLDER")

            blank_temp_human_dubs(dest)
            blank_gl = window.run_glossary_consistency_check(dest)
            self.assertTrue(blank_gl["ok"])
            self.assertEqual(blank_gl["warning_count"], 0)
            self.assertIn("CLEAN", window.arabic_review_tab.dual_csv_summary_label.text())

    def test_qt_block89_export_audit_bundle_and_help_shortcuts(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.help_menu.title(), "Help")
        self.assertEqual(window.help_shortcuts_action.text(), "Keyboard Shortcuts")
        self.assertEqual(window.exporter_tab.export_audit_bundle_button.text(), "Export Audit Bundle…")

        hdlg = window.open_shortcuts_help(show=False)
        self.assertGreaterEqual(hdlg.shortcut_reference["count"], 15)
        self.assertGreaterEqual(hdlg.shortcuts_table.rowCount(), 15)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "qt_audit_ws"
            out_dir = root / "qt_audit_out"
            studio.clone_starter_mod_template(
                Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit",
                ws,
                pack_id="qt.audit.bundle",
                name="Qt Audit Bundle",
            )
            res = window.export_audit_bundle(ws, output_dir=out_dir, write=True)
            self.assertTrue(res["ok"])
            self.assertTrue(Path(res["json_path"]).is_file())
            self.assertTrue(Path(res["markdown_path"]).is_file())
            self.assertIn("Export Verification Audit Report", window.exporter_tab.report.toPlainText())

    def test_qt_block91_revert_row_and_audio_pcm_card(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        rw = window.arabic_review_tab.review_widget
        self.assertEqual(rw.revert_row_button.text(), "Revert Row to Default")
        first_row = rw.rows()[0]
        orig_draft = first_row["current_arabic_draft"]
        self.assertTrue(rw.set_row_approval(first_row["id"], "تعديل تجريبي"))
        rev = window.arabic_review_tab.revert_selected_row_to_default(first_row["id"])
        self.assertTrue(rev["found"])
        self.assertEqual(rev["status"], "human_pending")
        self.assertEqual(rw.rows()[0]["human_approved_arabic_dub"], "")
        self.assertEqual(rw.rows()[0]["current_arabic_draft"], orig_draft)

        self.assertEqual(window.audio_pack_tab.editor_widget.audio_diagnostics_button.text(), "PCM Metadata Card")
        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        pcm = window.audio_pack_tab.refresh_audio_diagnostics_card(kit_dir)
        self.assertTrue(pcm["ok"])
        self.assertEqual(pcm["valid_wav_count"], 2)
        self.assertIn("Hz", window.audio_pack_tab.editor_widget.preview_label.text())
        self.assertIn("ms", window.audio_pack_tab.editor_widget.preview_label.text())

    def test_qt_block93_backup_pruner_and_campaign_cup_tier_filter(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        tiered_stages = [
            {**studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[0], "stage_id": 0, "unlock_after_stage_id": None},
            {**studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[1], "stage_id": 7, "unlock_after_stage_id": 0},
            {**studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES[2], "stage_id": 27, "unlock_after_stage_id": 7},
        ]
        dlg = window.open_campaign_bracket_designer(tiered_stages, show=False)
        bw = dlg.bracket_widget
        self.assertEqual(bw.stage_tree.topLevelItemCount(), 3)
        f_wy = bw.filter_by_tier("World Youth")
        self.assertEqual(f_wy["matched_count"], 1)
        self.assertEqual(bw.stage_tree.topLevelItemCount(), 1)
        bw.filter_by_tier("All")
        self.assertEqual(bw.stage_tree.topLevelItemCount(), 3)

        with tempfile.TemporaryDirectory() as directory:
            ws = Path(directory) / "qt_prune_ws"
            ws.mkdir()
            target = ws / "rules.json"
            for i in range(4):
                target.write_text(json.dumps({"rev": i}), encoding="utf-8")
                studio.backup_studio_file(target)
            res = window.manage_backups(ws, keep_count=2)
            self.assertTrue(res["ok"])
            self.assertEqual(res["kept_count"], 2)
            self.assertEqual(res["removed_count"], 2)
            self.assertIn("Backup Pruner", window.exporter_tab.report.toPlainText())

    def test_qt_block95_portable_mod_zip_export_and_verify(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertEqual(window.exporter_tab.export_zip_button.text(), "Export Mod .zip…")
        self.assertEqual(window.exporter_tab.verify_zip_button.text(), "Verify Mod .zip…")

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "qt_zip_ws"
            out_zip = root / "qt_portable.zip"
            studio.clone_starter_mod_template(
                Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit",
                ws,
                pack_id="qt.zip.bundle",
                name="Qt Zip Bundle",
            )
            exp = window.export_mod_zip(ws, out_zip)
            self.assertTrue(exp["ok"])
            self.assertTrue(out_zip.is_file())
            self.assertIn("SHA-256", window.exporter_tab.report.toPlainText())

            ver = window.verify_mod_zip(out_zip)
            self.assertTrue(ver["valid"])
            self.assertTrue(ver["has_export_audit"])
            self.assertIn("PASS", window.exporter_tab.report.toPlainText())

    def test_qt_wave2_live_engine_supervisor_dock_and_rpc(self):
        from PySide6.QtCore import Qt
        from PySide6.QtWidgets import QDockWidget
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        self.assertIsInstance(window.supervisor_dock, QDockWidget)
        self.assertEqual(window.dockWidgetArea(window.supervisor_dock), Qt.RightDockWidgetArea)
        self.assertEqual(window.supervisor_dock_action.text(), "Live Engine Supervisor")

        dock = window.open_live_supervisor(show=True)
        self.app.processEvents()
        self.assertTrue(dock.isVisible())

        srv = _MockSupervisoryRpcServer(original_rules_locked=True)
        sw = window.supervisor_widget
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            ping = sw.connect_client()
            self.assertIsNotNone(ping)
            self.assertTrue(sw.client.connected)
            self.assertFalse(sw.controls_group.isEnabled())
            self.assertIn("-32001", sw.lock_banner.text())
            self.assertIn("FrameScratch: used 4096/65536 B", sw.frame_scratch_label.text())
            self.assertIn("cached_stages 34", sw.persistent_label.text())
            self.assertIn("lights=2", sw.ecs_label.text())

            # Unlock Rebirth mode and refresh telemetry -> controls unlock and emit JSON-RPC commands
            srv.original_rules_locked = False
            snap = sw.refresh_telemetry()
            self.assertFalse(snap["original_rules_locked"])
            self.assertTrue(sw.controls_group.isEnabled())
            self.assertIn("unlocked", sw.lock_banner.text().lower())

            sw.ambient_r_spin.setValue(0.75)
            sw.vignette_boost_spin.setValue(0.40)
            self.assertTrue(sw.apply_lighting()["accepted"])
            self.assertTrue(sw.spawn_point_light()["accepted"])
            self.assertTrue(sw.trigger_particle_burst()["accepted"])
            sidx = sw.shader_preset_combo.findData("crt_scanlines")
            sw.shader_preset_combo.setCurrentIndex(max(0, sidx))
            self.assertTrue(sw.apply_shader_preset()["accepted"])
            self.assertTrue(sw.trigger_boss_moment()["accepted"])
            self.assertTrue(sw.clear_point_lights()["accepted"])

            sw.subscribe_check.setChecked(True)
            self.app.processEvents()
            sw.poll_notifications()
            sw.subscribe_check.setChecked(False)
            self.app.processEvents()

            methods = [r["method"] for r in srv.received_requests]
            for expected in (
                "ping",
                "get_telemetry",
                "set_environment_lighting",
                "spawn_point_light",
                "trigger_particle_burst",
                "set_shader_preset",
                "trigger_boss_moment",
                "clear_point_lights",
                "subscribe_telemetry",
                "unsubscribe_telemetry",
            ):
                self.assertIn(expected, methods)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_wave5_live_engine_launch_and_clean_teardown(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        kit = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"

        # 1. Dry-run launch command construction (Win32 + GL + story)
        dry = sw.launch_and_connect(
            host="win32",
            renderer="gl",
            difficulty="story",
            language="ar",
            mod_pack_dir=kit,
            dry_run=True,
        )
        self.assertTrue(dry["ok"])
        self.assertTrue(dry["dry_run"])
        self.assertIn("--supervisory-port", dry["command"])
        self.assertIn("--renderer", dry["command"])
        self.assertIn("gl", dry["command"])
        self.assertIn("--difficulty", dry["command"])
        self.assertIn("story", dry["command"])
        self.assertFalse(sw.stop_engine_button.isEnabled())

        # 2. Live spawner auto-connect + clean teardown on disconnect
        srv = _MockSupervisoryRpcServer(original_rules_locked=False)
        spawned_procs = []

        class _StubEngineProc:
            def __init__(self, cmd, cwd=None):
                self.cmd = list(cmd)
                self.cwd = cwd
                self.returncode = None
                self.terminated = False
                self.waited = False

            def poll(self):
                return self.returncode

            def terminate(self):
                self.terminated = True
                self.returncode = 0

            def kill(self):
                self.returncode = -9

            def wait(self, timeout=None):
                self.waited = True
                return 0

        def _spawn(cmd, cwd=None):
            p = _StubEngineProc(cmd, cwd=cwd)
            spawned_procs.append(p)
            return p

        try:
            res = sw.launch_and_connect(
                host="sdl",
                renderer="sw",
                difficulty="story",
                mod_pack_dir=kit,
                port=srv.port,
                spawner=_spawn,
                connect_timeout_s=2.0,
            )
            self.assertTrue(res["ok"], res)
            self.assertTrue(res["launched"])
            self.assertEqual(len(spawned_procs), 1)
            self.assertTrue(sw.client.connected)
            self.assertTrue(sw.managed_engine.is_running())
            self.assertTrue(sw.stop_engine_button.isEnabled())
            self.assertTrue(sw.controls_group.isEnabled())
            self.assertIn("unlocked", sw.lock_banner.text().lower())
            self.assertEqual(window.tabs.count(), 7)

            sw.disconnect_client()
            self.assertFalse(sw.client.connected)
            self.assertFalse(sw.managed_engine.is_running())
            self.assertFalse(sw.stop_engine_button.isEnabled())
            self.assertTrue(spawned_procs[0].terminated)
            self.assertTrue(spawned_procs[0].waited)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint2_supervisor_sparkline_preset_deck_and_hot_reload(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # 1. Sparkline gracefully renders legacy telemetry (missing `profiler`)
        srv_legacy = _MockSupervisoryRpcServer(original_rules_locked=True, include_profiler=False)
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.sparkline_widget.ring_buffer.has_profiler)
            self.assertIn("legacy telemetry", sw.profiler_label.text().lower())
            self.assertIn("-32001", sw.boss_banner_label.text())
            pm_legacy = sw.sparkline_widget.grab()
            self.assertFalse(pm_legacy.isNull())
            self.assertGreater(pm_legacy.width(), 0)

            # 2. Legacy host without reload_mod_pack (-32601) falls back to export+re-validate cleanly
            kit = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
            srv_legacy.supports_reload_mod_pack = False
            fb = sw.hot_reload_active_mod_pack(mod_pack_dir=kit)
            self.assertTrue(fb["ok"])
            self.assertEqual(fb["mode"], "fallback_export_revalidate")
            self.assertFalse(fb["rpc_supported"])
            self.assertIn("fallback", sw.hot_reload_status_label.text().lower())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # 3. Offline disconnected hot-reload also runs export+re-validate fallback cleanly
        offline_fb = sw.hot_reload_active_mod_pack()
        self.assertTrue(offline_fb["ok"])
        self.assertEqual(offline_fb["mode"], "fallback_export_revalidate")
        self.assertIn("fallback", sw.hot_reload_status_label.text().lower())

        # 4. Wave-A telemetry with `profiler` + 4 Boss-Moment & Weather Preset Deck buttons + hot-reload RPC
        srv_wave_a = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            supports_reload_mod_pack=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_wave_a.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.sparkline_widget.ring_buffer.has_profiler)
            self.assertGreaterEqual(sw.sparkline_widget.ring_buffer.summary()["profiler_sample_count"], 4)
            self.assertIn("p95", sw.profiler_label.text())
            pm_wave_a = sw.sparkline_widget.grab()
            self.assertFalse(pm_wave_a.isNull())
            self.assertGreater(pm_wave_a.width(), 0)

            # All 7 preset deck buttons exist and show exact trilingual EN / AR(RTL) / JA banner
            self.assertEqual(
                set(sw.boss_preset_buttons.keys()),
                set(studio.SUPERVISORY_BOSS_ARCHETYPES),
            )
            for arch, expected in studio.SUPERVISORY_BOSS_ARCHETYPE_BANNERS.items():
                btn = sw.boss_preset_buttons[arch]
                self.assertTrue(btn.isEnabled())
                btn.click()
                self.app.processEvents()
                txt = sw.boss_banner_label.text()
                self.assertIn(expected["en"], txt)
                self.assertIn(expected["ar"], txt)
                self.assertIn(expected["ja"], txt)

            # Live 1-click hot-reload RPC success
            kit = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
            hr_ok = sw.hot_reload_active_mod_pack(mod_pack_dir=kit)
            self.assertTrue(hr_ok["ok"])
            self.assertEqual(hr_ok["mode"], "rpc")
            self.assertTrue(hr_ok["rpc_supported"])
            self.assertIn("hot-reloaded", sw.hot_reload_status_label.text().lower())

            # Rollback status surfacing when validation/reload rolls back
            srv_wave_a.reload_response = {
                "reloaded": False,
                "rolled_back": True,
                "error": "invalid shader json",
                "changed_files": ["shader_preset.json"],
            }
            hr_rb = sw.hot_reload_active_mod_pack(mod_pack_dir=kit)
            self.assertFalse(hr_rb["ok"])
            self.assertEqual(hr_rb["mode"], "rpc")
            self.assertIn("rolled back", sw.hot_reload_status_label.text().lower())

            # -32001 Classic Original lockout handling when server locks mid-session
            srv_wave_a.reload_response = None
            srv_wave_a.original_rules_locked = True
            res_locked_boss = sw.trigger_boss_preset("stadium_rain")
            self.assertIsNone(res_locked_boss)
            self.assertIn("-32001", sw.boss_banner_label.text())
            self.assertIn("-32001", sw.lock_banner.text())
            self.assertFalse(sw.controls_group.isEnabled())

            hr_locked = sw.hot_reload_active_mod_pack(mod_pack_dir=kit)
            self.assertFalse(hr_locked["ok"])
            self.assertEqual(hr_locked["mode"], "locked_out")
            self.assertEqual(hr_locked["error_code"], -32001)
            self.assertIn("-32001", sw.hot_reload_status_label.text())

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_wave_a.close()

    def test_qt_sprint2_wave_c_weather_spotlight_and_hot_reload_status(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy payload without `hot_reload` falls back gracefully
        srv_legacy = _MockSupervisoryRpcServer(original_rules_locked=True, include_profiler=False, include_hot_reload=False)
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy telemetry", sw.hot_reload_telemetry_label.text().lower())
            self.assertIn("crt_scanlines", sw.hot_reload_telemetry_label.text())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Wave B/C telemetry with `hot_reload`, SpotLight2D, and 7 weather preset buttons
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("gen=2", sw.hot_reload_telemetry_label.text())
            self.assertIn("rollbacks=1", sw.hot_reload_telemetry_label.text())
            self.assertIn("spots=4", sw.ecs_label.text())
            self.assertIn("rings=2", sw.ecs_label.text())

            self.assertEqual(set(sw.weather_preset_buttons.keys()), set(studio.SUPERVISORY_WEATHER_MODES))
            for wmode in studio.SUPERVISORY_WEATHER_MODES:
                wbtn = sw.weather_preset_buttons[wmode]
                self.assertTrue(wbtn.isEnabled())
                wbtn.click()
                self.app.processEvents()
                self.assertIn(wmode, sw.boss_banner_label.text())

            sw.spot_preset_button.click()
            sw.clear_spot_lights_button.click()
            self.app.processEvents()

            # Streaming telemetry.frame updates hot_reload readout
            srv.hot_reload_generation = 5
            srv.hot_reload_rollbacks = 2
            srv.hot_reload_last_error = "glsl compile fallback"
            sw.subscribe_check.setChecked(True)
            self.app.processEvents()
            sw.poll_notifications()
            sw.subscribe_check.setChecked(False)
            self.app.processEvents()
            self.assertIn("gen=5", sw.hot_reload_telemetry_label.text())
            self.assertIn("rollbacks=2", sw.hot_reload_telemetry_label.text())
            self.assertIn("glsl compile fallback", sw.hot_reload_telemetry_label.text())

            # -32001 lockout on weather & spotlight methods
            srv.original_rules_locked = True
            self.assertIsNone(sw.trigger_weather_preset("stadium_snow"))
            self.assertIn("-32001", sw.boss_banner_label.text())
            self.assertIsNone(sw.spawn_spot_light_preset())
            self.assertIn("-32001", sw.status_label.text())

            methods = [r["method"] for r in srv.received_requests]
            self.assertIn("trigger_weather", methods)
            self.assertIn("spawn_spot_light", methods)
            self.assertIn("clear_spot_lights", methods)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint2_wave_d_arena_shader_and_sim_events(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy payload without Wave D fields renders graceful fallback
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy", sw.arena_budget_label.text().lower())
            self.assertIn("legacy", sw.custom_shader_label.text().lower())
            self.assertIn("legacy", sw.sim_events_label.text().lower())
            self.assertFalse(sw.load_night_bloom_button.isEnabled())
            self.assertFalse(sw.clear_custom_shader_button.isEnabled())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Wave D payload + Load Night Bloom GLSL / Clear Custom Shader + -32001 lockout
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("scratch_peak=8192/65536", sw.arena_budget_label.text())
            self.assertIn("overflows=0", sw.arena_budget_label.text())
            self.assertIn(">16.7ms=0", sw.arena_budget_label.text())
            self.assertIn("active=False", sw.custom_shader_label.text())
            self.assertIn("total=7", sw.sim_events_label.text())
            self.assertIn("latest=special_shot_launch", sw.sim_events_label.text())

            self.assertTrue(sw.load_night_bloom_button.isEnabled())
            sw.load_night_bloom_button.click()
            self.app.processEvents()
            self.assertIn("active=True", sw.custom_shader_label.text())
            self.assertIn("night_stadium_bloom.glsl", sw.custom_shader_label.text())

            sw.clear_custom_shader_button.click()
            self.app.processEvents()
            self.assertIn("active=False", sw.custom_shader_label.text())

            srv.original_rules_locked = True
            self.assertIsNone(sw.load_night_bloom_shader())
            self.assertIn("-32001", sw.status_label.text())
            self.assertFalse(sw.load_night_bloom_button.isEnabled())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint3_wave_a_script_hooks_and_event_timeline(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host fallback
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy", sw.script_hooks_label.text().lower())
            self.assertIn("legacy", sw.timeline_status_label.text().lower())
            self.assertEqual(sw.event_timeline_list.count(), 0)
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Modern host with 16 trace events -> capped at <= 12 rows + ScriptHooks summary
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("rules=6", sw.script_hooks_label.text())
            self.assertIn("fired=3", sw.script_hooks_label.text())
            self.assertIn("overdrive_aura", sw.script_hooks_label.text())
            self.assertLessEqual(sw.event_timeline_list.count(), 12)
            self.assertEqual(sw.event_timeline_list.count(), 12)
            self.assertIn("#16", sw.event_timeline_list.item(11).text())
            self.assertIn("special_shot_launch", sw.event_timeline_list.item(11).text())

            sw.refresh_timeline_button.click()
            self.app.processEvents()
            self.assertIn("total=16", sw.timeline_status_label.text())
            self.assertIn("shown=12", sw.timeline_status_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint3_wave_b_camera_director_ecs_inspector_and_reset(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy fallback shows graceful text without crashing
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy", sw.ecs_inspector_label.text().lower())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Modern host: Original keeps Inspector enabled while locking Camera Director & Reset FX Scene
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.refresh_ecs_button.isEnabled())
            self.assertFalse(sw.controls_group.isEnabled())
            self.assertIn("ECS: pl=1 sl=1 auras=1", sw.ecs_inspector_label.text())
            self.assertIn("kf=4", sw.ecs_inspector_label.text())
            self.assertIn("max_pl=32", sw.ecs_inspector_label.text())

            # Unlock Rebirth -> Camera Director slider/spin sync + Apply / Clear + Reset FX Scene
            srv.original_rules_locked = False
            sw.refresh_telemetry()
            self.app.processEvents()
            self.assertTrue(sw.controls_group.isEnabled())

            sw.camera_zoom_slider.setValue(125)
            self.assertAlmostEqual(sw.camera_zoom_spin.value(), 1.25, places=2)
            sw.camera_pan_x_spin.setValue(16.0)
            sw.camera_pan_y_spin.setValue(-12.0)
            sw.apply_camera_button.click()
            self.app.processEvents()
            self.assertIn("cam=1.25x(16,-12)", sw.ecs_inspector_label.text())

            sw.clear_camera_button.click()
            self.app.processEvents()
            self.assertIn("cam=off", sw.ecs_inspector_label.text())
            self.assertAlmostEqual(sw.camera_zoom_spin.value(), 1.00, places=2)

            sw.load_night_bloom_button.click()
            self.app.processEvents()
            self.assertIn("active=True", sw.custom_shader_label.text())

            sw.reset_fx_scene_button.click()
            self.app.processEvents()
            self.assertIn("active=False", sw.custom_shader_label.text())
            self.assertIn("ECS: pl=0 sl=0 auras=0 particles=0", sw.ecs_inspector_label.text())
            self.assertIn("Reset", sw.boss_banner_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint3_wave_c_shader_uniforms_and_emitters_monitor(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host fallback
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy", sw.shader_uniforms_label.text().lower())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Modern Rebirth host -> live shader uniforms & emitters monitor readout
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            txt = sw.shader_uniforms_label.text()
            self.assertIn("u_ball_uv=(0.64,0.42)", txt)
            self.assertIn("boss=0.85", txt)
            self.assertIn("chroma=0.35", txt)
            self.assertIn("contrast=0.18", txt)
            self.assertIn("day=52%", txt)
            self.assertIn("emitters=2", txt)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint3_wave_d_emitter_trigger_deck(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host -> emitter deck disabled cleanly
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.fire_emitter_button.isEnabled())
            self.assertFalse(sw.emitter_combo.isEnabled())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Original -> profiles populated read-only, trigger locked; Rebirth -> enabled & fires
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertEqual(sw.emitter_combo.count(), 2)
            self.assertEqual(sw.emitter_combo.itemData(0), "gold_spark_burst")
            self.assertFalse(sw.fire_emitter_button.isEnabled())

            srv.original_rules_locked = False
            sw.refresh_telemetry()
            self.app.processEvents()
            self.assertTrue(sw.emitter_combo.isEnabled())
            self.assertTrue(sw.fire_emitter_button.isEnabled())
            sw.emitter_combo.setCurrentIndex(1)
            sw.fire_emitter_button.click()
            self.app.processEvents()
            self.assertIn("goal_fountain_gold", sw.status_label.text())
            self.assertIn("particles=42", sw.ecs_inspector_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint4_wave_a_pitch_zones_authoring_and_lockout(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host fallback
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("legacy", sw.pitch_zones_label.text().lower())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Original -> readout populated while controls locked; Rebirth -> Add/Update & Clear work
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("penalty_box_surge(196..248,64..176)", sw.pitch_zones_label.text())
            self.assertFalse(sw.controls_group.isEnabled())

            srv.original_rules_locked = False
            sw.refresh_telemetry()
            self.app.processEvents()
            self.assertTrue(sw.controls_group.isEnabled())

            sw.zone_id_edit.setText("qa_midfield_zone")
            sw.zone_min_x_spin.setValue(80)
            sw.zone_max_x_spin.setValue(176)
            sw.zone_min_y_spin.setValue(60)
            sw.zone_max_y_spin.setValue(180)
            sw.apply_zone_button.click()
            self.app.processEvents()
            self.assertIn("count=2", sw.pitch_zones_label.text())
            self.assertIn("qa_midfield_zone(80..176,60..180)", sw.pitch_zones_label.text())

            sw.clear_zones_button.click()
            self.app.processEvents()
            self.assertIn("count=0", sw.pitch_zones_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint4_wave_b_export_fx_scene_to_path_and_telemetry_labels(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host fallback: export_fx_scene_to_path does not write empty/invalid file
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        with tempfile.TemporaryDirectory() as tmp:
            legacy_out = Path(tmp) / "legacy_should_not_exist.json"
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv_legacy.port)
                sw.connect_client()
                self.app.processEvents()
                self.assertIn("WeatherBlend=-", sw.script_hooks_label.text())
                self.assertIn("LastZone=-", sw.script_hooks_label.text())
                res_bad = sw.export_fx_scene_to_path(legacy_out)
                self.assertFalse(res_bad["ok"])
                self.assertFalse(legacy_out.exists())
            finally:
                sw.disconnect_client()
                srv_legacy.close()

            # Modern Rebirth host -> WeatherBlend + LastZone readout & real file export
            srv = _MockSupervisoryRpcServer(
                original_rules_locked=False,
                include_profiler=True,
                include_hot_reload=True,
                include_wave_d=True,
                supports_event_trace=True,
                supports_sprint3_wave_b=True,
            )
            modern_out = Path(tmp) / "exported_boss_events.json"
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv.port)
                sw.connect_client()
                self.app.processEvents()
                txt = sw.script_hooks_label.text()
                self.assertIn("WeatherBlend=85%", txt)
                self.assertIn("LastZone=penalty_box_surge", txt)
                self.assertTrue(sw.export_fx_scene_button.isEnabled())

                res_ok = sw.export_fx_scene_to_path(modern_out)
                self.assertTrue(res_ok["ok"])
                self.assertTrue(modern_out.is_file())
                exported_doc = json.loads(modern_out.read_text(encoding="utf-8"))
                self.assertEqual(exported_doc["schema_version"], 1)
                self.assertEqual(exported_doc["pitch_zones"][0]["id"], "penalty_box_surge")
                self.assertEqual(window.tabs.count(), 7)
            finally:
                sw.disconnect_client()
                srv.close()

    def test_qt_sprint4_wave_c_health_summary_and_showcase_validator(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Offline 1-click Validate Showcase Kit diagnostics
        sw.validate_showcase_button.click()
        self.app.processEvents()
        self.assertIn("VALID", sw.hot_reload_status_label.text())
        self.assertIn("rebirth_showcase_kit", sw.hot_reload_status_label.text())

        # Modern host -> Health & Memory Arena Summary populated
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            ht = sw.health_summary_label.text()
            self.assertIn("BudgetOK", ht)
            self.assertIn("Scratch 8192/65536 B", ht)
            self.assertIn("Persist 262144/1048576 B", ht)
            self.assertIn("Rollbacks=1", ht)
            self.assertIn("ReplayFX=4", ht)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint4_wave_d_import_fx_scene_p99_60hz_tension_readouts(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host -> graceful '-' fallbacks for P99, 60Hz, and Tension
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("P99=-", sw.health_summary_label.text())
            self.assertIn("60Hz=-", sw.health_summary_label.text())
            self.assertIn("Tension=-", sw.health_summary_label.text())
            self.assertIn("P99 - | 60Hz -", sw.profiler_label.text())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        with tempfile.TemporaryDirectory() as tmp:
            bad_json_path = Path(tmp) / "malformed_fx.json"
            bad_json_path.write_text("{broken json", encoding="utf-8")
            import_path = Path(tmp) / "imported_fx_scene.json"

            # Modern Original host -> Tension=1.00x, import_fx_scene_from_path locked out (-32001)
            srv_orig = _MockSupervisoryRpcServer(
                original_rules_locked=True,
                include_profiler=True,
                include_hot_reload=True,
                include_wave_d=True,
                supports_event_trace=True,
                supports_sprint3_wave_b=True,
            )
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv_orig.port)
                sw.connect_client()
                self.app.processEvents()
                self.assertIn("Tension=1.00x", sw.health_summary_label.text())
                self.assertIn("60Hz=99.4%", sw.health_summary_label.text())
                self.assertIn("P99=", sw.health_summary_label.text())
                self.assertFalse(sw.controls_group.isEnabled())
                import_path.write_text('{"schema_version": 1, "pitch_zones": []}', encoding="utf-8")
                locked_res = sw.import_fx_scene_from_path(import_path)
                self.assertFalse(locked_res["ok"])
                self.assertEqual(locked_res.get("code"), -32001)
            finally:
                sw.disconnect_client()
                srv_orig.close()

            # Modern Rebirth host -> P99/60Hz/Tension=1.24x + malformed atomic rejection + valid import round-trip
            srv = _MockSupervisoryRpcServer(
                original_rules_locked=False,
                include_profiler=True,
                include_hot_reload=True,
                include_wave_d=True,
                supports_event_trace=True,
                supports_sprint3_wave_b=True,
            )
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv.port)
                sw.connect_client()
                self.app.processEvents()
                self.assertTrue(sw.import_fx_scene_button.isEnabled())
                self.assertIn("Tension=1.24x", sw.health_summary_label.text())
                self.assertIn("60Hz=99.4%", sw.health_summary_label.text())
                self.assertIn("60Hz 99.4%", sw.profiler_label.text())

                bad_res = sw.import_fx_scene_from_path(bad_json_path)
                self.assertFalse(bad_res["ok"])
                self.assertEqual(bad_res.get("code"), -32602)
                self.assertIn("penalty_box_surge", sw.pitch_zones_label.text())

                exp_res = sw.export_fx_scene_to_path(import_path)
                self.assertTrue(exp_res["ok"])
                doc = json.loads(import_path.read_text(encoding="utf-8"))
                doc["pitch_zones"].append({
                    "id": "qt_imported_corner_zone",
                    "min_x": 16,
                    "max_x": 72,
                    "min_y": 24,
                    "max_y": 88,
                    "require_possession": False,
                    "cooldown_frames": 45,
                    "archetype": "floodlight_surge",
                    "emitter_id": "goal_fountain_gold",
                    "enabled": True,
                })
                import_path.write_text(json.dumps(doc), encoding="utf-8")
                imp_res = sw.import_fx_scene_from_path(import_path)
                self.assertTrue(imp_res["ok"])
                self.assertEqual(imp_res["pitch_zones_count"], 2)
                self.assertIn("qt_imported_corner_zone", sw.pitch_zones_label.text())
                self.assertEqual(window.tabs.count(), 7)
            finally:
                sw.disconnect_client()
                srv.close()

    def test_qt_sprint5_wave_a_showcase_launch_preset_and_original_mode(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # 1. Classic Original mode via UI selectors (showcase_preset_check unchecked)
        sw.showcase_preset_check.setChecked(False)
        sw.host_kind_combo.setCurrentIndex(sw.host_kind_combo.findData("win32"))
        sw.renderer_combo.setCurrentIndex(sw.renderer_combo.findData("sw"))
        sw.difficulty_combo.setCurrentIndex(sw.difficulty_combo.findData("original"))
        orig_dry = sw.launch_and_connect(dry_run=True)
        self.assertTrue(orig_dry["ok"])
        self.assertFalse(orig_dry["showcase_preset"])
        self.assertEqual(orig_dry["difficulty"], "original")
        self.assertIn("original", orig_dry["command"])
        self.assertIn("--supervisory-port", orig_dry["command"])

        # 2. Rebirth Showcase Preset (+ --renderer gl) via Showcase button helper
        sw.renderer_combo.setCurrentIndex(sw.renderer_combo.findData("gl"))
        sc_dry = sw.launch_showcase(host="sdl", dry_run=True)
        self.assertTrue(sc_dry["ok"])
        self.assertTrue(sc_dry["showcase_preset"])
        self.assertTrue(sw.showcase_preset_check.isChecked())
        self.assertEqual(sc_dry["difficulty"], "story")
        self.assertEqual(sc_dry["renderer"], "gl")
        self.assertTrue(sc_dry["mod_pack_dir"].endswith("rebirth_showcase_kit"))
        self.assertIn("gl", sc_dry["command"])
        self.assertIn("story", sc_dry["command"])

        # 3. Live stub-spawner Showcase launch + auto-connect + auto-attach telemetry refresh
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        spawned_cmds = []

        class _ShowcaseStubProc:
            def __init__(self, cmd, cwd=None):
                spawned_cmds.append(list(cmd))
                self.returncode = None

            def poll(self):
                return self.returncode

            def terminate(self):
                self.returncode = 0

            def kill(self):
                self.returncode = -9

            def wait(self, timeout=None):
                return 0

        try:
            res = sw.launch_showcase(
                host="win32",
                renderer="gl",
                port=srv.port,
                spawner=lambda cmd, cwd=None: _ShowcaseStubProc(cmd, cwd=cwd),
                connect_timeout_s=2.0,
            )
            self.assertTrue(res["ok"], res)
            self.assertTrue(res["launched"])
            self.assertTrue(res["showcase_preset"])
            self.assertEqual(len(spawned_cmds), 1)
            self.assertTrue(any("rebirth_showcase_kit" in part for part in spawned_cmds[0]))
            self.assertIn("--renderer", spawned_cmds[0])
            self.assertIn("gl", spawned_cmds[0])
            self.assertIn("--difficulty", spawned_cmds[0])
            self.assertIn("story", spawned_cmds[0])
            self.assertTrue(sw.client.connected)
            self.assertTrue(sw.controls_group.isEnabled())
            self.assertIn("rules=6", sw.script_hooks_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.showcase_preset_check.setChecked(False)
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint5_wave_b_render_layer_checkboxes_and_reset(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout -> controls_group disabled & set_render_layers (-32001) reverts checks
        srv_locked = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_locked.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.controls_group.isEnabled())
            for chk in sw.render_layer_checks.values():
                self.assertTrue(chk.isChecked())
                self.assertFalse(chk.isEnabled())
            self.assertIsNone(sw.apply_render_layers(lights=False))
            self.assertTrue(sw.layer_lights_check.isChecked())
        finally:
            sw.disconnect_client()
            srv_locked.close()

        # Rebirth unlocked -> toggling checkboxes drives set_render_layers RPC & reset_fx_scene restores all True
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.controls_group.isEnabled())
            for chk in sw.render_layer_checks.values():
                self.assertTrue(chk.isChecked())
                self.assertTrue(chk.isEnabled())

            sw.layer_lights_check.setChecked(False)
            sw.layer_custom_shader_check.setChecked(False)
            self.app.processEvents()
            self.assertFalse(srv.render_layers["lights"])
            self.assertFalse(srv.render_layers["custom_shader"])
            self.assertTrue(srv.render_layers["particles"])

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertTrue(all(srv.render_layers.values()))
            self.assertTrue(all(chk.isChecked() for chk in sw.render_layer_checks.values()))
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint5_wave_c_replay_fx_export_and_layer_preset_selector(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        with tempfile.TemporaryDirectory() as tmp:
            legacy_out = Path(tmp) / "legacy_replay_fx.json"
            srv_legacy = _MockSupervisoryRpcServer(
                original_rules_locked=True,
                include_profiler=False,
                include_hot_reload=False,
                include_wave_d=False,
                supports_event_trace=False,
                supports_sprint3_wave_b=False,
            )
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv_legacy.port)
                sw.connect_client()
                self.app.processEvents()
                res_bad = sw.export_replay_fx_to_path(legacy_out)
                self.assertFalse(res_bad["ok"])
                self.assertFalse(legacy_out.exists())
            finally:
                sw.disconnect_client()
                srv_legacy.close()

            modern_out = Path(tmp) / "replay_fx_timeline.json"
            srv = _MockSupervisoryRpcServer(
                original_rules_locked=False,
                include_profiler=True,
                include_hot_reload=True,
                include_wave_d=True,
                supports_event_trace=True,
                supports_sprint3_wave_b=True,
            )
            try:
                sw.host_edit.setText("127.0.0.1")
                sw.port_spin.setValue(srv.port)
                sw.connect_client()
                self.app.processEvents()
                self.assertTrue(sw.apply_layer_preset_button.isEnabled())
                self.assertTrue(sw.export_replay_fx_button.isEnabled())

                sw.render_layer_preset_combo.setCurrentIndex(sw.render_layer_preset_combo.findData("lights_only"))
                sw.apply_layer_preset_button.click()
                self.app.processEvents()
                self.assertTrue(sw.layer_lights_check.isChecked())
                self.assertFalse(sw.layer_particles_check.isChecked())
                self.assertFalse(sw.layer_custom_shader_check.isChecked())
                self.assertFalse(srv.render_layers["particles"])

                exp_res = sw.export_replay_fx_to_path(modern_out)
                self.assertTrue(exp_res["ok"])
                self.assertEqual(exp_res["keyframe_count"], 4)
                self.assertIn("keyframes=4", sw.status_label.text())
                doc = json.loads(modern_out.read_text(encoding="utf-8"))
                self.assertEqual(doc["schema_version"], 1)
                self.assertEqual(len(doc["keyframes"]), 4)

                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertEqual(sw.render_layer_preset_combo.currentData(), "full")
                self.assertTrue(all(chk.isChecked() for chk in sw.render_layer_checks.values()))
                self.assertEqual(window.tabs.count(), 7)
            finally:
                sw.disconnect_client()
                srv.close()

    def test_qt_sprint5_wave_d_mod_shader_catalog_reset_profiler_and_peaks(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host fallback -> min/max and Peaks '-' cleanly
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("Peaks(L/P/S/A)=-", sw.health_summary_label.text())
            self.assertIn("min - | max -", sw.profiler_label.text())
            self.assertFalse(sw.apply_mod_shader_button.isEnabled())
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Original mode lockout -> reset_profiler_metrics rejects (-32001) & controls remain disabled
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.controls_group.isEnabled())
            self.assertIsNone(sw.reset_profiler_metrics())
            self.assertIn("-32001", sw.status_label.text())
        finally:
            sw.disconnect_client()
            srv_orig.close()

        # Rebirth host -> Mod Shader Catalog combo populated, swap works, peaks/min/max shown, Reset Profiler clears
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.apply_mod_shader_button.isEnabled())
            self.assertTrue(sw.reset_profiler_button.isEnabled())
            self.assertEqual(
                [sw.mod_shader_combo.itemData(i) for i in range(sw.mod_shader_combo.count())],
                ["night_stadium_bloom", "retro_scanlines_vignette", "stadium_golden_hour"],
            )
            self.assertIn("Peaks(L/P/S/A)=4/48/2/1", sw.health_summary_label.text())
            self.assertIn("min 4100us | max ", sw.profiler_label.text())

            sw.mod_shader_combo.setCurrentIndex(sw.mod_shader_combo.findData("retro_scanlines_vignette"))
            sw.apply_mod_shader_button.click()
            self.app.processEvents()
            self.assertIn("retro_scanlines_vignette.glsl", sw.custom_shader_label.text())
            sw.mod_shader_combo.setCurrentIndex(sw.mod_shader_combo.findData("stadium_golden_hour"))
            sw.apply_mod_shader_button.click()
            self.app.processEvents()
            self.assertIn("stadium_golden_hour.glsl", sw.custom_shader_label.text())

            sw.reset_profiler_button.click()
            self.app.processEvents()
            self.assertIn("Peaks(L/P/S/A)=0/0/0/0", sw.health_summary_label.text())
            self.assertIn("min 0us | max 0us", sw.profiler_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint6_wave_a_ecs_summary_digest_tooltip_and_manifest_presets(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Legacy host -> '-' Digest & default preset lists preserved
        srv_legacy = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=False,
            include_hot_reload=False,
            include_wave_d=False,
            supports_event_trace=False,
            supports_sprint3_wave_b=False,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_legacy.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("Digest=-", sw.health_summary_label.text())
            self.assertEqual(sw.weather_preset_combo.count(), len(studio.SUPERVISORY_WEATHER_MODES))
            self.assertEqual(sw.render_layer_preset_combo.count(), 4)
        finally:
            sw.disconnect_client()
            srv_legacy.close()

        # Modern Rebirth host -> digest prefix + full tooltip + ECS summary occupancy/attachment + rule_diagnostics
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            full_digest = srv._fx_scene_digest()
            self.assertIn(f"Digest={full_digest[:8]}", sw.health_summary_label.text())
            self.assertIn(full_digest, sw.health_summary_label.toolTip())
            self.assertIn("Summary: att=1/2", sw.ecs_inspector_label.text())
            self.assertIn(f"digest={full_digest[:8]}", sw.ecs_inspector_label.text())
            self.assertIn("fires=3 zskips=1 last_rule=late_clutch_overdrive", sw.timeline_status_label.text())
            self.assertEqual(sw.weather_preset_combo.count(), 8)
            self.assertEqual(sw.render_layer_preset_combo.count(), 4)

            # Mutating layer preset updates digest cleanly
            sw.apply_render_layer_preset("lights_only")
            self.app.processEvents()
            mutated_digest = srv._fx_scene_digest()
            self.assertNotEqual(mutated_digest, full_digest)
            self.assertIn(f"Digest={mutated_digest[:8]}", sw.health_summary_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint6_wave_b_event_trace_rule_inspector_tooltip(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            sw.refresh_event_trace()
            self.app.processEvents()
            self.assertIn("top=[#0:1, #1:1, #5:1]", sw.timeline_status_label.text())
            self.assertIn("zone_filtered_skips=1", sw.timeline_status_label.toolTip())
            self.assertIn("last_fired_rule_id=late_clutch_overdrive", sw.script_hooks_label.toolTip())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.timeline_status_label.toolTip(), "")
            self.assertEqual(sw.script_hooks_label.toolTip(), "")
            srv.close()

    def test_qt_sprint6_wave_c_dry_run_button_badge_and_manifest_inspector(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            ecs_txt = sw.ecs_inspector_label.text()
            self.assertIn("replay_cap=128", ecs_txt)
            self.assertIn("active_rules=8", ecs_txt)
            self.assertIn("req_zone=1", ecs_txt)
            self.assertIn("sandbox_u=4", ecs_txt)
            self.assertIn("caps(pl:32/", ecs_txt)
            self.assertIn("sandbox_shader_uniforms:", sw.ecs_inspector_label.toolTip())
            self.assertIn("pool_caps:", sw.ecs_inspector_label.toolTip())

            digest_before = srv._fx_scene_digest()
            before_zones = list(srv.pitch_zones)

            # Clicking the new Validate FX Scene (Dry-Run) button validates without mutating live FX
            sw.dry_run_fx_scene_button.click()
            self.app.processEvents()
            self.assertIn("Dry-Run PASS", sw.dry_run_status_label.text())
            self.assertIn("no live state mutated", sw.dry_run_status_label.text())
            self.assertEqual(srv._fx_scene_digest(), digest_before)
            self.assertEqual(srv.pitch_zones, before_zones)

            # File-based dry-run via import_fx_scene_from_path(..., dry_run=True) & malformed reject
            with tempfile.TemporaryDirectory() as tmp:
                good_file = Path(tmp) / "valid_scene.json"
                bad_file = Path(tmp) / "broken_scene.json"
                good_file.write_text(
                    json.dumps({
                        "schema_version": 1,
                        "pitch_zones": [
                            {
                                "id": "temporary_preview_only",
                                "min_x": 32,
                                "max_x": 96,
                                "min_y": 32,
                                "max_y": 96,
                                "require_possession": False,
                                "cooldown_frames": 24,
                                "archetype": "overdrive_aura",
                                "emitter_id": "gold_spark_burst",
                                "enabled": True,
                            }
                        ],
                    }),
                    encoding="utf-8",
                )
                bad_file.write_text("{invalid_fx_json", encoding="utf-8")

                res_ok = sw.import_fx_scene_from_path(good_file, dry_run=True)
                self.assertTrue(res_ok["ok"])
                self.assertTrue(res_ok["dry_run"])
                self.assertEqual(srv.pitch_zones, before_zones)
                self.assertEqual(srv._fx_scene_digest(), digest_before)

                res_bad = sw.import_fx_scene_from_path(bad_file, dry_run=True)
                self.assertFalse(res_bad["ok"])
                self.assertEqual(res_bad["code"], -32602)
                self.assertIn("Dry-Run FAIL (-32602)", sw.dry_run_status_label.text())
                self.assertEqual(srv._fx_scene_digest(), digest_before)

            sw.refresh_telemetry()
            self.app.processEvents()
            self.assertIn("dry_run(pass=", sw.hot_reload_telemetry_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.dry_run_status_label.text(), "Dry-Run: -")
            srv.close()

    def test_qt_sprint6_wave_d_dry_run_shader_and_replay_fx_delta_pull(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original mode -> Dry-Run Shader locks (-32001), Pull Replay FX Delta stays allowed read-only
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            res_lock = sw.dry_run_selected_mod_shader("night_stadium_bloom.glsl")
            self.assertFalse(res_lock["ok"])
            self.assertEqual(res_lock["code"], -32001)
            self.assertIn("-32001", sw.dry_run_status_label.text())
            self.assertTrue(sw.pull_replay_fx_delta_button.isEnabled())
            orig_delta = sw.pull_replay_fx_delta(limit=2)
            self.assertTrue(orig_delta["ok"])
            self.assertEqual(orig_delta["added_count"], 2)
            self.assertEqual(orig_delta["last_sequence"], 20)
        finally:
            sw.disconnect_client()
            self.assertIsNone(sw._last_replay_fx_sequence)
            self.assertEqual(sw._replay_fx_delta_keyframes, [])
            srv_orig.close()

        # Modern Rebirth host -> Dry-Run Shader button + invalid reject counters + multi-batch Replay FX Delta pull
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(srv.custom_shader_active)

            # Click Dry-Run Shader button -> validates selected mod shader without activating it
            sw.dry_run_shader_button.click()
            self.app.processEvents()
            self.assertIn("Dry-Run Shader PASS", sw.dry_run_status_label.text())
            self.assertIn("no live shader mutated", sw.dry_run_status_label.text())
            self.assertFalse(srv.custom_shader_active)
            self.assertGreaterEqual(srv.dry_run_passed_count, 1)

            bad_sh = sw.dry_run_selected_mod_shader("../invalid_shader.glsl")
            self.assertFalse(bad_sh["ok"])
            self.assertEqual(bad_sh["code"], -32602)
            self.assertIn("Dry-Run Shader FAIL (-32602)", sw.dry_run_status_label.text())
            self.assertFalse(srv.custom_shader_active)
            self.assertGreaterEqual(srv.dry_run_rejected_count, 1)
            self.assertIn(f"pass={srv.dry_run_passed_count},reject={srv.dry_run_rejected_count}", sw.hot_reload_telemetry_label.text())

            # Incremental Pull Replay FX Delta batches: [10, 20] -> [30, 40] -> []
            d1 = sw.pull_replay_fx_delta(limit=2)
            self.assertTrue(d1["ok"])
            self.assertEqual([k["sequence"] for k in d1["keyframes"]], [10, 20])
            self.assertEqual(sw._last_replay_fx_sequence, 20)

            d2 = sw.pull_replay_fx_delta(limit=2)
            self.assertTrue(d2["ok"])
            self.assertEqual([k["sequence"] for k in d2["keyframes"]], [30, 40])
            self.assertEqual(d2["total_merged"], 4)
            self.assertEqual(sw._last_replay_fx_sequence, 40)

            d3 = sw.pull_replay_fx_delta(limit=64)
            self.assertTrue(d3["ok"])
            self.assertEqual(d3["added_count"], 0)
            self.assertEqual(d3["total_merged"], 4)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertIsNone(sw._last_replay_fx_sequence)
            self.assertEqual(sw._replay_fx_delta_keyframes, [])
            srv.close()

    def test_qt_sprint7_wave_a_emitter_overrides_and_universal_dry_run(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original mode lockout checks for universal dry_run & parameterized emitter controls
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client_orig = studio.LiveEngineSupervisorClient()
        try:
            client_orig.connect("127.0.0.1", srv_orig.port)
            for fn in (
                lambda: client_orig.set_spot_light(x=128.0, y=32.0, dry_run=True),
                lambda: client_orig.set_weather("stadium_rain", intensity=0.8, dry_run=True),
                lambda: client_orig.trigger_emitter("gold_spark_burst", x=100.0, y=100.0, intensity=1.5, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertTrue(lock_ctx.exception.is_original_locked_out)
        finally:
            client_orig.disconnect()
            srv_orig.close()

        # Modern Rebirth host -> enriched inspector + override spinboxes + universal dry_run parity
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            self.assertIn("glsl=0 wp=0 cz=1.00", sw.ecs_inspector_label.text())
            self.assertEqual(sw.emitter_x_spin.specialValueText(), "default")
            self.assertEqual(sw.emitter_y_spin.specialValueText(), "default")
            digest0 = srv._fx_scene_digest()
            pt0 = srv.ecs_particle_count
            weather0 = srv.active_weather

            # Toggle Dry-Run FX mode -> SpotLight2D, Weather, and Emitter validate without mutating live FX
            sw.dry_run_fx_toggle.setChecked(True)
            sw.emitter_combo.setCurrentIndex(1)
            sw.emitter_x_spin.setValue(180.0)
            sw.emitter_y_spin.setValue(96.0)
            sw.emitter_intensity_spin.setValue(2.0)

            r_sl = sw.spawn_spot_light_preset()
            self.assertTrue(r_sl and r_sl["dry_run"])
            self.assertIn("Dry-Run SpotLight2D PASS", sw.dry_run_status_label.text())

            r_w = sw.trigger_weather_preset("stadium_rain", intensity=0.75)
            self.assertTrue(r_w and r_w["dry_run"])
            self.assertEqual(srv.active_weather, weather0)

            r_em = sw.fire_selected_emitter()
            self.assertTrue(r_em and r_em["dry_run"])
            self.assertEqual(srv.ecs_particle_count, pt0)
            self.assertEqual(srv._fx_scene_digest(), digest0)
            self.assertGreaterEqual(srv.dry_run_passed_count, 3)

            # Live trigger_emitter with non-default overrides increments particles proportionally
            sw.dry_run_fx_toggle.setChecked(False)
            live_em = sw.fire_selected_emitter()
            self.assertTrue(live_em and live_em["accepted"])
            self.assertAlmostEqual(float(live_em["intensity"]), 2.0, places=2)
            self.assertEqual(srv.ecs_particle_count, pt0 + 48)
            em_reqs = [r for r in srv.received_requests if r.get("method") == "trigger_emitter" and not r.get("params", {}).get("dry_run")]
            self.assertEqual(em_reqs[-1]["params"]["x"], 180.0)
            self.assertEqual(em_reqs[-1]["params"]["y"], 96.0)
            self.assertEqual(em_reqs[-1]["params"]["intensity"], 2.0)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertFalse(sw.dry_run_fx_toggle.isChecked())
            self.assertEqual(sw.emitter_x_spin.value(), -1.0)
            srv.close()

    def test_qt_sprint7_wave_c_shader_uniform_tuning_and_replay_fx_filters(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on set_shader_uniforms & range/kind filter allowed read-only
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client_orig = studio.LiveEngineSupervisorClient()
        try:
            client_orig.connect("127.0.0.1", srv_orig.port)
            with self.assertRaises(studio.SupervisoryRpcError) as lock_su:
                client_orig.set_shader_uniforms(bloom_boost=0.8)
            self.assertTrue(lock_su.exception.is_original_locked_out)
            rfx_o = client_orig.export_replay_fx(min_frame=10, max_frame=30, kind="boss_moment")
            self.assertEqual([k["sequence"] for k in json.loads(rfx_o["json"])["keyframes"]], [10, 30])
        finally:
            client_orig.disconnect()
            srv_orig.close()

        # Modern Rebirth host -> uniform spinboxes, dry-run non-mutation, live tuning & replay filters
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            digest0 = srv._fx_scene_digest()
            sw.dry_run_fx_toggle.setChecked(True)
            sw.bloom_boost_spin.setValue(1.2)
            sw.vignette_strength_spin.setValue(0.45)
            sw.grade_warmth_spin.setValue(-0.3)
            dr_res = sw.apply_shader_uniforms()
            self.assertTrue(dr_res and dr_res["dry_run"])
            self.assertEqual(srv._fx_scene_digest(), digest0)
            self.assertIn("Dry-Run ShaderUniforms PASS", sw.dry_run_status_label.text())

            sw.dry_run_fx_toggle.setChecked(False)
            live_res = sw.apply_shader_uniforms()
            self.assertTrue(live_res and live_res["accepted"])
            self.assertNotEqual(srv._fx_scene_digest(), digest0)
            self.assertIn("tune(b=1.20,v=0.45,w=-0.30)", sw.shader_uniforms_label.text())

            with self.assertRaises(studio.SupervisoryRpcError) as bad_su:
                sw.client.set_shader_uniforms(bloom_boost=3.5)
            self.assertEqual(bad_su.exception.code, -32602)

            # Replay FX range & kind filtering inside widget + invalid min>max check
            sw.replay_min_frame_spin.setValue(10)
            sw.replay_max_frame_spin.setValue(35)
            sw.replay_kind_combo.setCurrentIndex(sw.replay_kind_combo.findData("boss_moment"))
            delta = sw.pull_replay_fx_delta(limit=64)
            self.assertTrue(delta["ok"])
            self.assertEqual([k["sequence"] for k in delta["keyframes"]], [10, 30])

            with self.assertRaises(studio.SupervisoryRpcError) as bad_rfx:
                sw.client.export_replay_fx(min_frame=50, max_frame=10)
            self.assertEqual(bad_rfx.exception.code, -32602)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.bloom_boost_spin.value(), 0.0)
            self.assertEqual(sw.replay_min_frame_spin.value(), -1)
            self.assertEqual(sw.replay_kind_combo.currentData(), "all")
            srv.close()

    def test_qt_sprint7_wave_d_pool_eviction_telemetry_and_camera_bounds(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original mode -> set_camera_director lockout & pool_eviction_count=0
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client_orig = studio.LiveEngineSupervisorClient()
        try:
            client_orig.connect("127.0.0.1", srv_orig.port)
            self.assertEqual(client_orig.get_telemetry()["arena_telemetry"]["pool_eviction_count"], 0)
            for fn in (
                lambda: client_orig.set_camera_director(camera_zoom=1.2, pan_x=8.0),
                lambda: client_orig.set_camera_director(camera_zoom=1.2, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    fn()
                self.assertTrue(lock_ctx.exception.is_original_locked_out)
        finally:
            client_orig.disconnect()
            srv_orig.close()

        # Modern Rebirth host -> evict= telemetry, reset_profiler clears evict, & camera bounds/dry_run
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            self.assertIn("evict=0", sw.arena_budget_label.text())
            sw.emitter_combo.setCurrentIndex(1)
            sw.emitter_intensity_spin.setValue(2.0)
            for _ in range(3):
                sw.fire_selected_emitter()
            sw.refresh_telemetry()
            self.app.processEvents()
            self.assertGreater(srv.pool_eviction_count, 0)
            self.assertIn(f"evict={srv.pool_eviction_count}", sw.arena_budget_label.text())

            sw.reset_profiler_button.click()
            self.app.processEvents()
            self.assertEqual(srv.pool_eviction_count, 0)
            self.assertIn("evict=0", sw.arena_budget_label.text())

            # Camera-Director dry_run & invalid zoom/pan rejections leave live camera untouched
            digest0 = srv._fx_scene_digest()
            sw.dry_run_fx_toggle.setChecked(True)
            sw.camera_zoom_spin.setValue(1.30)
            sw.camera_pan_x_spin.setValue(16.0)
            dr_cam = sw.apply_camera_override()
            self.assertTrue(dr_cam and dr_cam["dry_run"])
            self.assertEqual(srv._fx_scene_digest(), digest0)
            self.assertFalse(srv.camera_override_active)
            self.assertIn("Dry-Run CameraDirector PASS", sw.dry_run_status_label.text())

            for bad_fn in (
                lambda: sw.client.set_camera_director(camera_zoom=2.5, dry_run=True),
                lambda: sw.client.set_camera_director(camera_zoom=1.1, pan_x=128.0, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_cam:
                    bad_fn()
                self.assertEqual(bad_cam.exception.code, -32602)
            self.assertEqual(srv._fx_scene_digest(), digest0)

            sw.dry_run_fx_toggle.setChecked(False)
            live_cam = sw.client.set_camera_director(camera_zoom=1.30, pan_x=16.0, pan_y=-8.0)
            self.assertTrue(live_cam["accepted"])
            self.assertAlmostEqual(srv.camera_zoom, 1.30, places=2)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint8_wave_a_fog_derby_prioritized_zones_and_universal_dry_run(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        self.assertIn("fog_derby", sw.weather_preset_buttons)
        self.assertGreaterEqual(sw.weather_preset_combo.findData("fog_derby"), 0)

        # Classic Original lockout across prioritized add_pitch_zone & dry_run mutation RPCs
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        client_orig = studio.LiveEngineSupervisorClient()
        try:
            client_orig.connect("127.0.0.1", srv_orig.port)
            for fn in (
                lambda: client_orig.add_pitch_zone("prio_box", 40, 100, 60, 140, priority=500, dry_run=True),
                lambda: client_orig.set_render_layers(preset="clean_fx", dry_run=True),
                lambda: client_orig.reset_fx_scene(dry_run=True),
                lambda: client_orig.trigger_boss_moment("overdrive_aura", dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx:
                    fn()
                self.assertEqual(ctx.exception.code, -32001)
        finally:
            client_orig.disconnect()
            srv_orig.close()

        # Rebirth host -> fog_derby trigger, prioritized PitchZone UI, and universal dry_run parity
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            mf = sw.client.get_foundation_manifest()
            self.assertEqual(len(mf["available_weather_presets"]), 8)
            self.assertIn("fog_derby", mf["available_weather_presets"])

            digest0 = srv._fx_scene_digest()
            zones0 = list(srv.pitch_zones)
            sw.dry_run_fx_toggle.setChecked(True)
            sw.zone_id_edit.setText("midfield_fog")
            sw.zone_priority_spin.setValue(450)
            dr_pz = sw.apply_pitch_zone()
            self.assertTrue(dr_pz and dr_pz["dry_run"])
            dr_rl = sw.apply_render_layer_preset("clean_fx")
            self.assertTrue(dr_rl and dr_rl["dry_run"])
            dr_bm = sw.trigger_boss_preset("overdrive_aura")
            self.assertTrue(dr_bm and dr_bm["dry_run"])
            dr_fd = sw.trigger_weather_preset("fog_derby", intensity=0.8)
            self.assertTrue(dr_fd and dr_fd["dry_run"])
            dr_rst = sw.reset_fx_scene()
            self.assertTrue(dr_rst and dr_rst["dry_run"])
            self.assertEqual(srv.active_weather, "clear")
            self.assertEqual(srv.pitch_zones, zones0)
            self.assertEqual(srv._fx_scene_digest(), digest0)

            sw.dry_run_fx_toggle.setChecked(False)
            live_pz = sw.apply_pitch_zone()
            self.assertTrue(live_pz and live_pz["accepted"])
            self.assertEqual(live_pz["priority"], 450)
            self.assertIn("midfield_fog(", sw.pitch_zones_label.text())
            self.assertIn("prio=450", sw.pitch_zones_label.text())

            sw.weather_preset_buttons["fog_derby"].click()
            self.app.processEvents()
            self.assertEqual(srv.active_weather, "fog_derby")
            self.assertEqual(sw.client.get_ecs_entity_summary()["weather_preset_id"], 7)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.zone_priority_spin.value(), 0)
            srv.close()

    def test_qt_sprint8_wave_b_arena_highwater_rule_diagnostics_and_diff_fx_scene(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original mode: diff_fx_scene stays enabled read-only; telemetry rule_diagnostics zeroed
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.diff_fx_scene_button.isEnabled())
            self.assertIn("scratch_hw=0.0%", sw.arena_budget_label.text())
            self.assertIn("match_peak=0/", sw.arena_budget_label.text())
            self.assertIn("fires=0 | cool_skip=0 | preempt=0", sw.rule_diagnostics_label.text())

            d_orig = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "weather": {"kind": "fog_derby", "intensity": 0.85},
                "pitch_zones": [{"id": "z_orig", "min_x": 40, "max_x": 120, "min_y": 50, "max_y": 150, "archetype": "overdrive_aura"}],
            }))
            self.assertTrue(d_orig["ok"])
            self.assertTrue(d_orig["original_rules_locked"])
            self.assertFalse(d_orig["digest_match"])
            self.assertTrue(d_orig["weather_changed"])
            self.assertTrue(d_orig["zones_changed"])
            self.assertIn("DIFF", sw.diff_fx_scene_label.text())

            d_bad = sw.diff_fx_scene(json_text="{broken_json")
            self.assertFalse(d_bad["ok"])
            self.assertEqual(d_bad["code"], -32602)
            self.assertIn("-32602", sw.diff_fx_scene_label.text())
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.rule_diagnostics_label.text(), "RuleDiag: -")
            self.assertEqual(sw.diff_fx_scene_label.text(), "Diff FX: -")
            srv_orig.close()

        # Rebirth mode: arena high-water, rule_diagnostics counters, reset clearing, and MATCH vs DIFF
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("scratch_hw=12.5%", sw.arena_budget_label.text())
            self.assertIn("match_peak=262144/1048576 B", sw.arena_budget_label.text())
            self.assertIn("cool_skip=2", sw.rule_diagnostics_label.text())
            self.assertIn("preempt=1", sw.rule_diagnostics_label.text())
            self.assertIn("last_rule=late_clutch_overdrive(p=500)", sw.rule_diagnostics_label.text())
            self.assertIn("zone_p=250", sw.rule_diagnostics_label.text())

            # Diff live exported scene -> exact MATCH
            d_match = sw.diff_fx_scene()
            self.assertTrue(d_match["ok"])
            self.assertTrue(d_match["digest_match"])
            self.assertIn("MATCH [none]", sw.diff_fx_scene_label.text())

            # Diff candidate modifying weather -> DIFF without mutating srv.active_weather
            d_diff = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "lighting_schedule": [],
                "particle_emitters": srv.emitter_profiles,
                "pitch_zones": srv.pitch_zones,
                "weather": {"kind": "fog_derby", "intensity": 0.85},
            }))
            self.assertTrue(d_diff["ok"])
            self.assertFalse(d_diff["digest_match"])
            self.assertTrue(d_diff["weather_changed"])
            self.assertEqual(srv.active_weather, "clear")

            # Forbidden GLSL in diff_fx_scene -> atomic -32602 rejection
            d_glsl = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "custom_shader": {"active": True, "source": "#version 330 core\nvoid main(){while(true){}}"},
            }))
            self.assertFalse(d_glsl["ok"])
            self.assertEqual(d_glsl["code"], -32602)

            sw.reset_profiler_button.click()
            self.app.processEvents()
            self.assertIn("scratch_hw=0.0%", sw.arena_budget_label.text())
            self.assertIn("match_peak=0/1048576 B", sw.arena_budget_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint8_wave_c_stage_cache_hot_reload_morph_frames_and_ambient_rig_ui(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Original mode lockout on morph_frames + daylight neutral shader_morph/ambient_rig
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("polls=5", sw.hot_reload_telemetry_label.text())
            self.assertIn("reloads=1", sw.hot_reload_telemetry_label.text())
            self.assertIn("StageCache: populated=3 hits=2 misses=1 switches=1 active=1", sw.hot_reload_telemetry_label.text())
            self.assertIn("ShaderMorph: active=false rem=0/0 (0.0%)", sw.shader_morph_label.text())
            self.assertIn("AmbientRig: daylight (floodlights=0, intensity=1.00)", sw.shader_morph_label.text())
            with self.assertRaises(studio.SupervisoryRpcError) as ctx_orig:
                sw.client.set_shader_uniforms(bloom_boost=0.8, morph_frames=30)
            self.assertEqual(ctx_orig.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.morph_frames_spin.value(), 0)
            self.assertEqual(sw.shader_morph_label.text(), "ShaderMorph & AmbientRig: -")
            srv_orig.close()

        # Rebirth mode: stage_cache + hot_reload polls/reloads + morph_frames dry_run/validation/live + ambient_rig
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            self.app.processEvents()
            ecs_txt = sw.ecs_inspector_label.text()
            self.assertIn("StageCache: populated=3 hits=2 misses=1 switches=1 active=1", ecs_txt)
            self.assertIn("Morph: active=false", ecs_txt)
            self.assertIn("Rig: daylight", ecs_txt)

            # Invalid morph_frames -> -32602 without mutation
            for bad_mf in (-1, 301, True):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    sw.client.call(
                        "set_shader_uniforms",
                        {"bloom_boost": 0.9, "morph_frames": bad_mf, "dry_run": True},
                    )
                self.assertEqual(bad_ctx.exception.code, -32602)
            self.assertFalse(srv.shader_morph["active"])

            # Valid dry_run=True -> ok/dry_run=True without activating shader_morph
            sw.bloom_boost_spin.setValue(1.1)
            sw.morph_frames_spin.setValue(45)
            dr_res = sw.apply_shader_uniforms(dry_run=True)
            self.assertIsNotNone(dr_res)
            self.assertTrue(dr_res["dry_run"])
            self.assertEqual(dr_res["morph_frames"], 45)
            self.assertFalse(srv.shader_morph["active"])

            # Live morph_frames -> shader_morph active rem=45/45
            live_res = sw.apply_shader_uniforms()
            self.assertIsNotNone(live_res)
            self.assertTrue(live_res["accepted"])
            self.assertEqual(live_res["morph_frames"], 45)
            self.app.processEvents()
            self.assertIn("ShaderMorph: active=true rem=45/45 (0.0%)", sw.shader_morph_label.text())

            # Weather preset -> ambient_rig updates deterministically
            sw.trigger_weather_preset("dusk_floodlights")
            sw.refresh_scene_inspector()
            self.app.processEvents()
            self.assertIn("AmbientRig: floodlight_night (floodlights=4, intensity=0.72)", sw.shader_morph_label.text())
            self.assertIn("Rig: floodlight_night", sw.ecs_inspector_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint8_wave_d_ambient_rig_lighting_morph_and_diff_fx_scene(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on ambient_rig + morph_frames
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as ctx_o:
                sw.client.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30)
            self.assertEqual(ctx_o.exception.code, -32001)
            with self.assertRaises(studio.SupervisoryRpcError) as ctx_odr:
                sw.client.set_environment_lighting(ambient_rig="floodlight_night", morph_frames=30, dry_run=True)
            self.assertEqual(ctx_odr.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.ambient_rig_combo.currentData(), "")
            self.assertEqual(sw.diff_fx_scene_label.toolTip(), "")
            self.assertEqual(sw.export_fx_scene_button.toolTip(), "")
            srv_orig.close()

        # Rebirth mode: set_environment_lighting ambient_rig + morph_frames, export_fx_scene_json tooltip, diff_fx_scene flags
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            self.app.processEvents()
            self.assertIn("ambient_rig=", sw.export_fx_scene_button.toolTip())
            self.assertIn("shader_morph=", sw.export_fx_scene_button.toolTip())

            for bad_kwargs in (
                {"ambient_rig": "bad_rig"},
                {"ambient_rig": "sunset_amber", "morph_frames": 301},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    sw.client.set_environment_lighting(dry_run=True, **bad_kwargs)
                self.assertEqual(bad_ctx.exception.code, -32602)

            idx_sn = sw.ambient_rig_combo.findData("sunset_amber")
            self.assertGreaterEqual(idx_sn, 0)
            sw.ambient_rig_combo.setCurrentIndex(idx_sn)
            sw.morph_frames_spin.setValue(24)
            dr_env = sw.apply_lighting(dry_run=True)
            self.assertIsNotNone(dr_env)
            self.assertTrue(dr_env["dry_run"])
            self.assertEqual(dr_env["ambient_rig"], "sunset_amber")
            self.assertEqual(dr_env["morph_frames"], 24)
            self.assertIsNone(srv.ambient_rig_override)

            live_env = sw.apply_lighting()
            self.assertIsNotNone(live_env)
            self.assertTrue(live_env["accepted"])
            self.assertEqual(live_env["ambient_rig"], "sunset_amber")
            self.assertEqual(live_env["morph_frames"], 24)
            self.assertEqual(srv.ambient_rig_override, "sunset_amber")
            self.app.processEvents()
            self.assertIn("AmbientRig: sunset_amber", sw.shader_morph_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                out_json = Path(tmp) / "exported_scene.json"
                exp_info = sw.export_fx_scene_to_path(out_json)
                self.assertTrue(exp_info["ok"])
                self.assertEqual(exp_info["ambient_rig"]["id"], "sunset_amber")
                self.assertIn("sunset_amber", sw.export_fx_scene_button.toolTip())

                d_match = sw.diff_fx_scene(out_json)
                self.assertTrue(d_match["ok"])
                self.assertTrue(d_match["digest_match"])
                self.assertFalse(d_match["ambient_rig_changed"])
                self.assertFalse(d_match["shader_morph_changed"])

            cand_res = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "lighting_schedule": [],
                "particle_emitters": srv.emitter_profiles,
                "pitch_zones": srv.pitch_zones,
                "weather": {"kind": "clear", "intensity": 0.0},
                "ambient_rig": "floodlight_night",
                "shader_morph": {"active": True, "remaining_frames": 15, "total_frames": 30, "progress_pct": 50.0},
            }))
            self.assertTrue(cand_res["ok"])
            self.assertFalse(cand_res["digest_match"])
            self.assertTrue(cand_res["ambient_rig_changed"])
            self.assertTrue(cand_res["shader_morph_changed"])
            self.assertIn("ambient_rig_changed", sw.diff_fx_scene_label.text())
            self.assertIn("shader_morph_changed", sw.diff_fx_scene_label.text())
            self.assertIn("ambient_rig_changed=True", sw.diff_fx_scene_label.toolTip())
            self.assertIn("shader_morph_changed=True", sw.diff_fx_scene_label.toolTip())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint9_wave_a_hd2d_camera_and_rule_diag_rig_morph_ui(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on set_hd2d_camera + neutral hd2d_camera & zeroed RuleDiag counters
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("rig_trans=0", sw.rule_diagnostics_label.text())
            self.assertIn("morph_trig=0", sw.rule_diagnostics_label.text())
            self.assertIn("HD2D Camera: active=false", sw.hd2d_camera_label.text())
            for fn in (
                lambda: sw.client.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45),
                lambda: sw.client.set_hd2d_camera(pitch_tilt_deg=18.0, dof_strength=0.45, dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx_o:
                    fn()
                self.assertEqual(ctx_o.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.hd2d_camera_label.text(), "HD2D Camera: -")
            self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 0.0, places=2)
            srv_orig.close()

        # Rebirth mode: RuleDiag ambient_rig_transitions/shader_morph_triggers + set_hd2d_camera validation/dry_run/live/reset
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            self.app.processEvents()
            self.assertIn("rig_trans=2", sw.rule_diagnostics_label.text())
            self.assertIn("morph_trig=4", sw.rule_diagnostics_label.text())
            self.assertIn("HD2D: active=false", sw.ecs_inspector_label.text())

            for bad_payload in (
                {"dry_run": True},
                {"pitch_tilt_deg": 60.0, "dry_run": True},
                {"fov_deg": 10.0, "dry_run": True},
                {"dof_strength": 1.5, "dry_run": True},
                {"bogus": 1.0, "dry_run": True},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    sw.client.call("set_hd2d_camera", bad_payload)
                self.assertEqual(bad_ctx.exception.code, -32602)
            self.assertFalse(srv.hd2d_camera["active"])

            sw.hd2d_pitch_tilt_spin.setValue(18.0)
            sw.hd2d_fov_spin.setValue(36.0)
            sw.hd2d_height_spin.setValue(220.0)
            sw.hd2d_dof_dist_spin.setValue(200.0)
            sw.hd2d_dof_strength_spin.setValue(0.45)
            dr_hd = sw.apply_hd2d_camera(dry_run=True)
            self.assertIsNotNone(dr_hd)
            self.assertTrue(dr_hd["dry_run"])
            self.assertTrue(dr_hd["hd2d_camera"]["active"])
            self.assertFalse(srv.hd2d_camera["active"])

            live_hd = sw.apply_hd2d_camera()
            self.assertIsNotNone(live_hd)
            self.assertTrue(live_hd["accepted"])
            self.assertTrue(srv.hd2d_camera["active"])
            self.app.processEvents()
            self.assertIn("HD2D Camera: active=true | tilt=18.0deg | fov=36.0 | h=220 | dof_dist=200 | dof=0.45", sw.hd2d_camera_label.text())
            self.assertIn("HD2D: active=true tilt=18.0 dof=0.45", sw.ecs_inspector_label.text())

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertFalse(srv.hd2d_camera["active"])
            self.assertIn("HD2D Camera: active=false", sw.hd2d_camera_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint9_wave_b_hd2d_fog_shadow_diff_and_zone_overrides(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on fog/shadow HD2D & zone hd2d_camera + zeroed hd2d_trig
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("hd2d_trig=0", sw.rule_diagnostics_label.text())
            for fn in (
                lambda: sw.client.set_hd2d_camera(horizon_fog_density=0.35, ground_shadow_strength=0.40),
                lambda: sw.client.set_pitch_zone(
                    "z_orig_hd2d", 60, 120, 60, 140,
                    hd2d_camera={"pitch_tilt_deg": 15.0, "horizon_fog_density": 0.30},
                    dry_run=True,
                ),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx_o:
                    fn()
                self.assertEqual(ctx_o.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertAlmostEqual(sw.hd2d_horizon_fog_spin.value(), 0.0, places=2)
            self.assertAlmostEqual(sw.hd2d_ground_shadow_spin.value(), 0.0, places=2)
            self.assertFalse(sw.zone_attach_hd2d_check.isChecked())
            srv_orig.close()

        # Rebirth mode: fog/shadow spins, rule_diagnostics.hd2d_camera_triggers, diff_fx hd2d_camera_changed, and PitchTriggerZone hd2d_camera
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            self.app.processEvents()
            self.assertIn("hd2d_trig=3", sw.rule_diagnostics_label.text())

            for bad_payload in (
                {"horizon_fog_density": 1.25, "dry_run": True},
                {"ground_shadow_strength": -0.1, "dry_run": True},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    sw.client.call("set_hd2d_camera", bad_payload)
                self.assertEqual(bad_ctx.exception.code, -32602)

            sw.hd2d_pitch_tilt_spin.setValue(20.0)
            sw.hd2d_horizon_fog_spin.setValue(0.35)
            sw.hd2d_ground_shadow_spin.setValue(0.55)
            live_hd = sw.apply_hd2d_camera()
            self.assertIsNotNone(live_hd)
            self.assertTrue(live_hd["accepted"])
            self.app.processEvents()
            self.assertIn("fog=0.35 | shadow=0.55", sw.hd2d_camera_label.text())
            self.assertIn("fog=0.35 shadow=0.55", sw.ecs_inspector_label.text())

            # Attach HD-2D camera to PitchTriggerZone via zone_attach_hd2d_check
            sw.zone_id_edit.setText("penalty_hd2d_zone")
            sw.zone_attach_hd2d_check.setChecked(True)
            pz_res = sw.apply_pitch_zone()
            self.assertIsNotNone(pz_res)
            self.assertTrue(pz_res["accepted"])
            self.app.processEvents()
            self.assertIn("penalty_hd2d_zone(", sw.pitch_zones_label.text())
            self.assertIn(",hd2d)", sw.pitch_zones_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                exp_path = Path(tmp) / "hd2d_scene.json"
                exp_info = sw.export_fx_scene_to_path(exp_path)
                self.assertTrue(exp_info["ok"])
                self.assertEqual(exp_info["zone_hd2d_count"], 1)
                self.assertIn("hd2d_camera:", sw.export_fx_scene_button.toolTip())

                d_match = sw.diff_fx_scene(exp_path)
                self.assertTrue(d_match["ok"])
                self.assertTrue(d_match["digest_match"])
                self.assertFalse(d_match["hd2d_camera_changed"])

            cand_res = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "lighting_schedule": [],
                "particle_emitters": srv.emitter_profiles,
                "pitch_zones": srv.pitch_zones,
                "weather": {"kind": "clear", "intensity": 0.0},
                "hd2d_camera": {"pitch_tilt_deg": 28.0, "horizon_fog_density": 0.65, "ground_shadow_strength": 0.70},
            }))
            self.assertTrue(cand_res["ok"])
            self.assertFalse(cand_res["digest_match"])
            self.assertTrue(cand_res["hd2d_camera_changed"])
            self.assertIn("hd2d_camera_changed", sw.diff_fx_scene_label.text())
            self.assertIn("hd2d_camera_changed=True", sw.diff_fx_scene_label.toolTip())

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertAlmostEqual(sw.hd2d_horizon_fog_spin.value(), 0.0, places=2)
            self.assertAlmostEqual(sw.hd2d_ground_shadow_spin.value(), 0.0, places=2)
            self.assertFalse(sw.zone_attach_hd2d_check.isChecked())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint9_wave_c_hd2d_camera_morph_and_zone_morph_ui(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on set_hd2d_camera morph_frames & PitchTriggerZone hd2d_morph_frames
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertIn("morph=active:false 0/0 (0.0%)", sw.hd2d_camera_label.text())
            for fn in (
                lambda: sw.client.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=45),
                lambda: sw.client.set_hd2d_camera(pitch_tilt_deg=20.0, morph_frames=45, dry_run=True),
                lambda: sw.client.set_pitch_zone(
                    "z_orig_hmorph", 60, 120, 60, 140,
                    hd2d_camera={"pitch_tilt_deg": 20.0},
                    hd2d_morph_frames=30,
                    dry_run=True,
                ),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx_o:
                    fn()
                self.assertEqual(ctx_o.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.hd2d_morph_frames_spin.value(), 0)
            srv_orig.close()

        # Rebirth mode: hd2d_morph_frames_spin dry_run/live, PitchTriggerZone hd2d_morph_frames, export/diff hd2d_camera_morph_changed
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            self.app.processEvents()
            self.assertIn("HD2DMorph: active=false rem=0/0 (0.0%)", sw.ecs_inspector_label.text())

            for bad_fn in (
                lambda: sw.client.call("set_hd2d_camera", {"pitch_tilt_deg": 18.0, "morph_frames": -1, "dry_run": True}),
                lambda: sw.client.call("set_hd2d_camera", {"pitch_tilt_deg": 18.0, "morph_frames": 301, "dry_run": True}),
                lambda: sw.client.call("set_hd2d_camera", {"pitch_tilt_deg": 18.0, "morph_frames": True, "dry_run": True}),
                lambda: sw.client.set_pitch_zone(
                    "z_bad_hm", 40, 100, 50, 140,
                    hd2d_camera={"pitch_tilt_deg": 20.0},
                    hd2d_morph_frames=301,
                    dry_run=True,
                ),
                lambda: sw.client.set_pitch_zone(
                    "z_conflict_hm", 40, 100, 50, 140,
                    hd2d_camera={"pitch_tilt_deg": 20.0, "morph_frames": 20},
                    hd2d_morph_frames=10,
                    dry_run=True,
                ),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                    bad_fn()
                self.assertEqual(bad_ctx.exception.code, -32602)

            sw.hd2d_pitch_tilt_spin.setValue(22.0)
            sw.hd2d_horizon_fog_spin.setValue(0.40)
            sw.hd2d_ground_shadow_spin.setValue(0.60)
            sw.hd2d_morph_frames_spin.setValue(45)
            dr_hm = sw.apply_hd2d_camera(dry_run=True)
            self.assertIsNotNone(dr_hm)
            self.assertTrue(dr_hm["dry_run"])
            self.assertEqual(dr_hm["morph_frames"], 45)
            self.assertFalse(srv.hd2d_camera_morph["active"])

            live_hm = sw.apply_hd2d_camera()
            self.assertIsNotNone(live_hm)
            self.assertTrue(live_hm["accepted"])
            self.assertEqual(live_hm["morph_frames"], 45)
            self.assertTrue(srv.hd2d_camera_morph["active"])
            self.app.processEvents()
            self.assertIn("morph=active:true 45/45 (0.0%)", sw.hd2d_camera_label.text())
            self.assertIn("HD2DMorph: active=true rem=45/45 (0.0%)", sw.ecs_inspector_label.text())

            sw.zone_id_edit.setText("penalty_morph_zone")
            sw.zone_attach_hd2d_check.setChecked(True)
            sw.hd2d_morph_frames_spin.setValue(30)
            pz_m = sw.apply_pitch_zone()
            self.assertIsNotNone(pz_m)
            self.assertTrue(pz_m["accepted"])
            self.app.processEvents()
            self.assertIn("penalty_morph_zone(", sw.pitch_zones_label.text())
            self.assertIn(",hd2d(30f))", sw.pitch_zones_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                exp_path = Path(tmp) / "hd2d_morph_scene.json"
                exp_info = sw.export_fx_scene_to_path(exp_path)
                self.assertTrue(exp_info["ok"])
                self.assertTrue(exp_info["hd2d_camera_morph"]["active"])
                self.assertEqual(exp_info["zone_hd2d_morph_count"], 1)
                self.assertIn("hd2d_camera_morph:", sw.export_fx_scene_button.toolTip())

                d_match = sw.diff_fx_scene(exp_path)
                self.assertTrue(d_match["ok"])
                self.assertTrue(d_match["digest_match"])
                self.assertFalse(d_match["hd2d_camera_morph_changed"])

            cand_res = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "lighting_schedule": [],
                "particle_emitters": srv.emitter_profiles,
                "pitch_zones": srv.pitch_zones,
                "weather": {"kind": "clear", "intensity": 0.0},
                "hd2d_camera_morph": {"active": True, "remaining_frames": 15, "total_frames": 60, "progress_pct": 75.0},
            }))
            self.assertTrue(cand_res["ok"])
            self.assertFalse(cand_res["digest_match"])
            self.assertTrue(cand_res["hd2d_camera_morph_changed"])
            self.assertIn("hd2d_camera_morph_changed", sw.diff_fx_scene_label.text())
            self.assertIn("hd2d_camera_morph_changed=True", sw.diff_fx_scene_label.toolTip())

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertEqual(sw.hd2d_morph_frames_spin.value(), 0)
            self.assertFalse(srv.hd2d_camera_morph["active"])
            self.assertIn("morph=active:false 0/0 (0.0%)", sw.hd2d_camera_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv.close()

    def test_qt_sprint9_wave_d_hd2d_preset_persistence_and_trace_diag_ui(self):
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()

        # Classic Original lockout on set_hd2d_camera preset & classic_flat telemetry/trace parity
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            tr_o = sw.refresh_event_trace()
            self.app.processEvents()
            self.assertEqual(tr_o["rule_diagnostics"]["hd2d_camera_triggers"], 0)
            self.assertIn("preset=classic_flat", sw.hd2d_camera_label.text())
            self.assertIn("preset=classic_flat", sw.ecs_inspector_label.text())
            for fn in (
                lambda: sw.client.set_hd2d_camera(preset="hd2d_diorama"),
                lambda: sw.client.set_hd2d_camera(preset="hd2d_diorama", dry_run=True),
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as ctx_o:
                    fn()
                self.assertEqual(ctx_o.exception.code, -32001)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.hd2d_preset_combo.currentData(), "classic_flat")
            srv_orig.close()

        # Rebirth mode: hd2d_preset_combo, set_hd2d_camera preset+override, get_event_trace RuleDiag, export/import/diff preset
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            sw.refresh_scene_inspector(force_manifest=True)
            tr_r = sw.refresh_event_trace()
            self.app.processEvents()
            self.assertEqual(tr_r["rule_diagnostics"]["ambient_rig_transitions"], 2)
            self.assertEqual(tr_r["rule_diagnostics"]["shader_morph_triggers"], 4)
            self.assertEqual(tr_r["rule_diagnostics"]["hd2d_camera_triggers"], 3)
            self.assertIn("hd2d_trig=3", sw.rule_diagnostics_label.text())

            with self.assertRaises(studio.SupervisoryRpcError) as bad_p:
                sw.client.set_hd2d_camera(preset="unknown_preset", dry_run=True)
            self.assertEqual(bad_p.exception.code, -32602)

            idx_dio = sw.hd2d_preset_combo.findData("hd2d_diorama")
            self.assertGreaterEqual(idx_dio, 0)
            sw.hd2d_preset_combo.setCurrentIndex(idx_dio)
            self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 28.0, places=2)
            live_p = sw.apply_hd2d_camera()
            self.assertIsNotNone(live_p)
            self.assertTrue(live_p["accepted"])
            self.assertEqual(live_p.get("preset"), "hd2d_diorama")
            self.app.processEvents()
            self.assertIn("preset=hd2d_diorama", sw.hd2d_camera_label.text())
            self.assertIn("preset=hd2d_diorama", sw.ecs_inspector_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                exp_path = Path(tmp) / "hd2d_preset_scene.json"
                exp_info = sw.export_fx_scene_to_path(exp_path)
                self.assertTrue(exp_info["ok"])
                self.assertEqual(exp_info["hd2d_camera_preset"], "hd2d_diorama")
                self.assertIn("hd2d_camera_preset: hd2d_diorama", sw.export_fx_scene_button.toolTip())

                d_match = sw.diff_fx_scene(exp_path)
                self.assertTrue(d_match["ok"])
                self.assertTrue(d_match["digest_match"])
                self.assertFalse(d_match["hd2d_camera_preset_changed"])

                bad_imp = sw.diff_fx_scene(json_text='{"schema_version": 1, "rules": [], "hd2d_camera_preset": "bogus"}')
                self.assertFalse(bad_imp["ok"])
                self.assertEqual(bad_imp.get("code"), -32602)

            cand_res = sw.diff_fx_scene(json_text=json.dumps({
                "schema_version": 1,
                "rules": [],
                "lighting_schedule": [],
                "particle_emitters": srv.emitter_profiles,
                "pitch_zones": srv.pitch_zones,
                "weather": {"kind": "clear", "intensity": 0.0},
                "hd2d_camera_preset": "hd2d_night_rain",
            }))
            self.assertTrue(cand_res["ok"])
            self.assertFalse(cand_res["digest_match"])
            self.assertTrue(cand_res["hd2d_camera_preset_changed"])
            self.assertIn("hd2d_camera_preset_changed", sw.diff_fx_scene_label.text())
            self.assertIn("hd2d_camera_preset_changed=True", sw.diff_fx_scene_label.toolTip())

            # Import valid preset JSON directly and verify rollback on invalid preset import
            imp_bad = sw._run_import_fx_scene_payload(
                '{"schema_version": 1, "rules": [], "hd2d_camera_preset": "bogus_preset"}',
                source_name="bad_preset.json",
            )
            self.assertFalse(imp_bad["ok"])
            self.assertEqual(imp_bad.get("code"), -32602)
            self.assertAlmostEqual(srv.hd2d_camera["pitch_tilt_deg"], 28.0, places=2)

            imp_ok = sw._run_import_fx_scene_payload(
                '{"schema_version": 1, "rules": [], "hd2d_camera_preset": "hd2d_night_rain"}',
                source_name="night_rain_preset.json",
            )
            self.assertTrue(imp_ok["ok"])
            sw.refresh_scene_inspector()
            self.assertIn("preset=hd2d_night_rain", sw.hd2d_camera_label.text())

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertEqual(sw.hd2d_preset_combo.currentData(), "classic_flat")
            self.assertIn("preset=classic_flat", sw.hd2d_camera_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.hd2d_preset_combo.currentData(), "classic_flat")
            srv.close()

    def test_qt_sprint10_wave_a_shadow_count_zone_preset_and_replay_filter_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv_rebirth = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            # Original mode: hd2d_shadow_count is 0 and zone preset mutation is locked out (-32001)
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            sw.refresh_scene_inspector()
            self.app.processEvents()
            self.assertIn("Shadows=0", sw.hd2d_camera_label.text())
            self.assertIn("Shadows=0", sw.ecs_inspector_label.text())
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_pitch_zone("orig_zp", 40, 100, 50, 140, hd2d_camera_preset="hd2d_diorama")
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            # Rebirth mode: hd2d_shadow_count updates with ground shadow presets, zone_hd2d_preset_combo works,
            # and Replay FX filter accepts hd2d_camera_change
            sw.port_spin.setValue(srv_rebirth.port)
            sw.connect_client()
            sw.refresh_scene_inspector()
            self.app.processEvents()
            self.assertIn("Shadows=0", sw.hd2d_camera_label.text())

            diorama_idx = sw.hd2d_preset_combo.findData("hd2d_diorama")
            self.assertGreaterEqual(diorama_idx, 0)
            sw.hd2d_preset_combo.setCurrentIndex(diorama_idx)
            sw.apply_hd2d_camera(preset="hd2d_diorama", morph_frames=0)
            sw.refresh_telemetry()
            sw.refresh_scene_inspector()
            self.app.processEvents()
            self.assertIn("Shadows=23", sw.hd2d_camera_label.text())
            self.assertIn("Shadows=23", sw.ecs_inspector_label.text())
            self.assertIn("Shadows=23", sw.export_fx_scene_button.toolTip())

            # Conflicting zone preset vs nested preset rejected with -32602
            with self.assertRaises(studio.SupervisoryRpcError) as bad_zp:
                sw.client.set_pitch_zone(
                    "bad_conflict", 50, 110, 60, 150,
                    hd2d_camera={"preset": "hd2d_diorama"},
                    hd2d_camera_preset="hd2d_night_rain",
                )
            self.assertEqual(bad_zp.exception.code, -32602)

            # UI PitchTriggerZone with zone_hd2d_preset_combo + hd2d_morph_frames
            zp_idx = sw.zone_hd2d_preset_combo.findData("hd2d_night_rain")
            self.assertGreaterEqual(zp_idx, 0)
            sw.zone_id_edit.setText("night_box_zone")
            sw.zone_priority_spin.setValue(320)
            sw.zone_hd2d_preset_combo.setCurrentIndex(zp_idx)
            sw.hd2d_morph_frames_spin.setValue(24)
            pz_res = sw.apply_pitch_zone()
            self.assertIsNotNone(pz_res)
            self.assertEqual(pz_res.get("hd2d_camera_preset"), "hd2d_night_rain")
            self.assertIn("night_box_zone(", sw.pitch_zones_label.text())
            self.assertIn(",hd2d[hd2d_night_rain](24f)", sw.pitch_zones_label.text())
            zones_now = sw.client.list_pitch_zones()["zones"]
            self.assertEqual(zones_now[-1]["hd2d_camera_preset"], "hd2d_night_rain")

            # Replay FX kind filter includes hd2d_camera_change
            rk_idx = sw.replay_kind_combo.findData("hd2d_camera_change")
            self.assertGreaterEqual(rk_idx, 0)
            sw.replay_kind_combo.setCurrentIndex(rk_idx)
            delta = sw.pull_replay_fx_delta()
            self.assertTrue(delta["ok"])
            self.assertGreaterEqual(delta["added_count"], 1)
            self.assertGreaterEqual(delta["hd2d_camera_change_count"], 1)
            self.assertIn("hd2d_chg=", sw.status_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                rfx_path = Path(tmp) / "replay_hd2d.json"
                exp_rfx = sw.export_replay_fx_to_path(rfx_path)
                self.assertTrue(exp_rfx["ok"])
                self.assertGreaterEqual(exp_rfx["hd2d_camera_change_count"], 1)
                rfx_doc = json.loads(rfx_path.read_text(encoding="utf-8"))
                hd_kfs = [k for k in rfx_doc["keyframes"] if "hd2d_camera_change" in (k.get("reasons") or [])]
                self.assertGreaterEqual(len(hd_kfs), 1)
                self.assertEqual(hd_kfs[-1]["hd2d_camera_preset"], "hd2d_diorama")
                self.assertIn("hd2d_pitch_tilt_deg", hd_kfs[-1])
                self.assertIn("hd2d_dof_strength", hd_kfs[-1])
                self.assertIn("hd2d_ground_shadow_strength", hd_kfs[-1])

            sw.reset_fx_scene()
            self.app.processEvents()
            self.assertEqual(sw.zone_hd2d_preset_combo.currentData(), "")
            self.assertIn("Shadows=0", sw.hd2d_camera_label.text())
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.zone_hd2d_preset_combo.currentData(), "")
            srv_orig.close()
            srv_rebirth.close()

    def test_qt_sprint10_wave_b_replay_hd2d_inspector_and_look_json_roundtrip_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            # Verify Look Preset JSON helper buttons exist inside Camera box without adding tabs
            self.assertTrue(hasattr(sw, "copy_hd2d_look_button"))
            self.assertTrue(hasattr(sw, "save_hd2d_look_button"))
            self.assertTrue(hasattr(sw, "import_hd2d_look_button"))

            # Classic Original mode locks out import_hd2d_look_button and preserves telemetry untouched
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.import_hd2d_look_button.isEnabled())
            bad_lock = sw.import_hd2d_look_json(
                json.dumps({"schema_version": 1, "preset": "hd2d_diorama", "morph_frames": 18})
            )
            self.assertFalse(bad_lock["ok"])
            self.assertIn("-32001", sw.last_error_text)
            sw.disconnect_client()

            # Rebirth mode: configure custom Look + copy/save/import round-trip + Replay FX inspector details
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.import_hd2d_look_button.isEnabled())

            sw.hd2d_pitch_tilt_spin.setValue(24.5)
            sw.hd2d_fov_spin.setValue(33.5)
            sw.hd2d_height_spin.setValue(245.0)
            sw.hd2d_dof_dist_spin.setValue(215.0)
            sw.hd2d_dof_strength_spin.setValue(0.55)
            sw.hd2d_horizon_fog_spin.setValue(0.32)
            sw.hd2d_ground_shadow_spin.setValue(0.68)
            sw.hd2d_morph_frames_spin.setValue(24)
            copied_raw = sw.copy_hd2d_look_json()
            copied_doc = json.loads(copied_raw)
            self.assertEqual(copied_doc["schema_version"], 1)
            self.assertEqual(copied_doc["preset"], "custom")
            self.assertAlmostEqual(copied_doc["pitch_tilt_deg"], 24.5, places=2)
            self.assertEqual(copied_doc["morph_frames"], 24)
            self.assertIn("Copied HD-2D Look JSON", sw.status_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                look_path = Path(tmp) / "resolve_look.json"
                save_res = sw.save_hd2d_look_json_to_path(look_path)
                self.assertTrue(save_res["ok"])
                self.assertTrue(look_path.is_file())

                # Validation rejection must be strictly atomic (leave spinboxes/host untouched)
                bad_look_path = Path(tmp) / "bad_look.json"
                bad_look_path.write_text('{"schema_version": 1, "pitch_tilt_deg": 95.0}', encoding="utf-8")
                bad_imp = sw.import_hd2d_look_json(bad_look_path)
                self.assertFalse(bad_imp["ok"])
                self.assertEqual(bad_imp.get("code"), -32602)
                self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 24.5, places=2)
                self.assertEqual(srv.hd2d_camera["pitch_tilt_deg"], 0.0)

                # Reset UI spins, then import saved Look JSON with morph_frames=0 so immediate apply commits to host
                sw._set_hd2d_preset_combo("classic_flat", sync_spins=True)
                sw.hd2d_morph_frames_spin.setValue(0)
                saved_doc = json.loads(look_path.read_text(encoding="utf-8"))
                saved_doc["morph_frames"] = 0
                look_path.write_text(json.dumps(saved_doc, indent=2), encoding="utf-8")
                imp_res = sw.import_hd2d_look_json(look_path)
                self.assertTrue(imp_res["ok"])
                self.app.processEvents()
                self.assertAlmostEqual(srv.hd2d_camera["pitch_tilt_deg"], 24.5, places=2)
                self.assertAlmostEqual(srv.hd2d_camera["dof_strength"], 0.55, places=2)
                self.assertAlmostEqual(srv.hd2d_camera["horizon_fog_density"], 0.32, places=2)
                self.assertAlmostEqual(srv.hd2d_camera["ground_shadow_strength"], 0.68, places=2)
                self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 24.5, places=2)

                # Verify Replay FX Inspector label + tooltip + export_replay_fx_to_path expose Sprint 16C/16D HD-2D details
                sw.refresh_scene_inspector()
                self.app.processEvents()
                self.assertIn("hd2d_kf=", sw.ecs_inspector_label.text())
                self.assertIn("replay_hd2d=", sw.ecs_inspector_label.text())
                self.assertIn("replay_hd2d_changes:", sw.ecs_inspector_label.toolTip())
                self.assertIn("latest_replay_hd2d:", sw.ecs_inspector_label.toolTip())

                rfx_out = Path(tmp) / "replay_wave_b.json"
                exp_rfx = sw.export_replay_fx_to_path(rfx_out)
                self.assertTrue(exp_rfx["ok"])
                self.assertGreaterEqual(exp_rfx["hd2d_camera_change_count"], 1)
                self.assertEqual(exp_rfx.get("latest_hd2d_preset"), "custom")
                self.assertAlmostEqual(float(exp_rfx.get("latest_hd2d_pitch_tilt_deg", 0.0)), 24.5, places=2)
                self.assertAlmostEqual(float(exp_rfx.get("latest_hd2d_dof_strength", 0.0)), 0.55, places=2)
                self.assertIn("latest_preset=custom", sw.export_replay_fx_button.toolTip())

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_orig.close()
            srv.close()

    def test_qt_sprint10_wave_c_shadow_softness_and_ambient_contrast_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            self.assertAlmostEqual(sw.hd2d_shadow_softness_spin.value(), 0.0, places=2)
            self.assertAlmostEqual(sw.hd2d_ambient_contrast_spin.value(), 1.0, places=2)

            # Original lockout rejects shadow_softness / ambient_contrast cleanly (-32001)
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_hd2d_camera(shadow_softness=0.45, ambient_contrast=1.22, dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            # Rebirth mode: preset syncs shadow_softness/ambient_contrast, live apply + Look JSON round-trip
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            dio_idx = sw.hd2d_preset_combo.findData("hd2d_diorama")
            sw.hd2d_preset_combo.setCurrentIndex(dio_idx)
            self.app.processEvents()
            self.assertAlmostEqual(sw.hd2d_shadow_softness_spin.value(), 0.35, places=2)
            self.assertAlmostEqual(sw.hd2d_ambient_contrast_spin.value(), 1.08, places=2)

            sw.hd2d_shadow_softness_spin.setValue(0.45)
            sw.hd2d_ambient_contrast_spin.setValue(1.22)
            res = sw.apply_hd2d_camera(morph_frames=0)
            self.assertIsNotNone(res)
            self.assertAlmostEqual(srv.hd2d_camera["shadow_softness"], 0.45, places=2)
            self.assertAlmostEqual(srv.hd2d_camera["ambient_contrast"], 1.22, places=2)
            self.assertIn("soft=0.45 | contrast=1.22", sw.hd2d_camera_label.text())
            self.assertIn("soft=0.45 contrast=1.22", sw.ecs_inspector_label.text())

            look = sw.current_hd2d_look_payload()
            self.assertAlmostEqual(look["shadow_softness"], 0.45, places=2)
            self.assertAlmostEqual(look["ambient_contrast"], 1.22, places=2)

            # Out-of-range ambient_contrast rejected atomically
            bad_res = sw.import_hd2d_look_json('{"schema_version": 1, "ambient_contrast": 2.2}')
            self.assertFalse(bad_res["ok"])
            self.assertEqual(bad_res.get("code"), -32602)
            self.assertAlmostEqual(sw.hd2d_ambient_contrast_spin.value(), 1.22, places=2)
            self.assertAlmostEqual(srv.hd2d_camera["ambient_contrast"], 1.22, places=2)

            with tempfile.TemporaryDirectory() as tmp:
                lp = Path(tmp) / "look_17a.json"
                sw.save_hd2d_look_json_to_path(lp)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertAlmostEqual(sw.hd2d_shadow_softness_spin.value(), 0.0, places=2)
                self.assertAlmostEqual(sw.hd2d_ambient_contrast_spin.value(), 1.0, places=2)
                imp = sw.import_hd2d_look_json(lp)
                self.assertTrue(imp["ok"])
                self.assertAlmostEqual(srv.hd2d_camera["shadow_softness"], 0.45, places=2)
                self.assertAlmostEqual(srv.hd2d_camera["ambient_contrast"], 1.22, places=2)

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_orig.close()
            srv.close()

    def test_qt_sprint10_wave_d_sprite_rim_look_and_reset_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            self.assertAlmostEqual(sw.rim_intensity_spin.value(), 0.0, places=2)
            self.assertAlmostEqual(sw.rim_thickness_spin.value(), 1.5, places=2)
            self.assertAlmostEqual(sw.rim_angle_spin.value(), 45.0, places=1)

            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_hd2d_camera(
                    sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "r": 1.0, "g": 0.85, "b": 0.40, "angle_deg": 120.0},
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            sw.rim_intensity_spin.setValue(0.65)
            sw.rim_thickness_spin.setValue(2.5)
            sw.rim_angle_spin.setValue(120.0)
            sw.rim_r_spin.setValue(1.0)
            sw.rim_g_spin.setValue(0.85)
            sw.rim_b_spin.setValue(0.40)
            res = sw.apply_hd2d_camera(morph_frames=0)
            self.assertIsNotNone(res)
            self.assertAlmostEqual(srv.sprite_rim["intensity"], 0.65, places=2)
            self.assertAlmostEqual(srv.sprite_rim["thickness_px"], 2.5, places=2)
            self.assertAlmostEqual(srv.sprite_rim["angle_deg"], 120.0, places=1)
            self.assertIn("rim=0.65(px=2.5@120deg)", sw.hd2d_camera_label.text())
            self.assertIn("rim=0.65@120", sw.ecs_inspector_label.text())
            self.assertIn("sprite_rim:", sw.ecs_inspector_label.toolTip())

            look = sw.current_hd2d_look_payload()
            self.assertAlmostEqual(look["sprite_rim"]["intensity"], 0.65, places=2)
            self.assertAlmostEqual(look["sprite_rim"]["angle_deg"], 120.0, places=1)

            bad_rim = sw.import_hd2d_look_json('{"schema_version": 1, "sprite_rim": {"thickness_px": 9.0}}')
            self.assertFalse(bad_rim["ok"])
            self.assertEqual(bad_rim.get("code"), -32602)
            self.assertAlmostEqual(sw.rim_thickness_spin.value(), 2.5, places=2)
            self.assertAlmostEqual(srv.sprite_rim["thickness_px"], 2.5, places=2)

            with tempfile.TemporaryDirectory() as tmp:
                lp = Path(tmp) / "look_17b_rim.json"
                sw.save_hd2d_look_json_to_path(lp)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertAlmostEqual(sw.rim_intensity_spin.value(), 0.0, places=2)
                self.assertAlmostEqual(srv.sprite_rim["intensity"], 0.0, places=2)
                imp = sw.import_hd2d_look_json(lp)
                self.assertTrue(imp["ok"])
                self.assertAlmostEqual(srv.sprite_rim["intensity"], 0.65, places=2)
                self.assertAlmostEqual(srv.sprite_rim["thickness_px"], 2.5, places=2)
                self.assertAlmostEqual(srv.sprite_rim["angle_deg"], 120.0, places=1)

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertAlmostEqual(sw.rim_intensity_spin.value(), 0.0, places=2)
            srv_orig.close()
            srv.close()

    def test_qt_sprint11_wave_a_morph_rim_pitch_zone_and_replay_inspector_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_pitch_zone(
                    "orig_rim_z",
                    40,
                    100,
                    50,
                    140,
                    sprite_rim={"intensity": 0.65, "thickness_px": 2.5, "angle_deg": 120.0},
                    hd2d_morph_frames=24,
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            with self.assertRaises(studio.SupervisoryRpcError) as bad_ctx:
                sw.client.set_pitch_zone(
                    "bad_rim_conf",
                    40,
                    100,
                    50,
                    140,
                    sprite_rim={"intensity": 0.65, "morph_frames": 20},
                    hd2d_morph_frames=10,
                    dry_run=True,
                )
            self.assertEqual(bad_ctx.exception.code, -32602)

            sw.zone_id_edit.setText("wave_a_rim_zone")
            sw.zone_attach_hd2d_check.setChecked(True)
            sw.hd2d_shadow_softness_spin.setValue(0.45)
            sw.hd2d_ambient_contrast_spin.setValue(1.18)
            sw.rim_intensity_spin.setValue(0.75)
            sw.rim_thickness_spin.setValue(2.75)
            sw.rim_angle_spin.setValue(135.0)
            sw.hd2d_morph_frames_spin.setValue(24)

            pz_res = sw.apply_pitch_zone()
            self.assertIsNotNone(pz_res)
            self.assertTrue(pz_res.get("accepted"))
            self.assertIn("rim=0.75@135", sw.pitch_zones_label.text())
            self.assertIn("(24f)", sw.pitch_zones_label.text())

            cam_res = sw.apply_hd2d_camera()
            self.assertIsNotNone(cam_res)
            self.assertEqual(int(cam_res.get("morph_frames", 0)), 24)
            self.assertIn("morph=active:true 24/24", sw.hd2d_camera_label.text())

            delta = sw.pull_replay_fx_delta()
            self.assertTrue(delta["ok"])
            self.assertAlmostEqual(delta["latest_hd2d_shadow_softness"], 0.45, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_ambient_contrast"], 1.18, places=2)
            self.assertAlmostEqual(delta["latest_sprite_rim_intensity"], 0.75, places=2)
            self.assertAlmostEqual(delta["latest_sprite_rim_thickness_px"], 2.75, places=2)
            self.assertAlmostEqual(delta["latest_sprite_rim_angle_deg"], 135.0, places=1)
            self.assertIn("soft=0.45", sw.ecs_inspector_label.text())
            self.assertIn("con=1.18", sw.ecs_inspector_label.text())
            self.assertIn("rim=0.75/2.8px@135", sw.ecs_inspector_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                tp = Path(tmp)
                fx_exp = sw.export_fx_scene_to_path(tp / "fx_17c.json")
                self.assertTrue(fx_exp["ok"])
                self.assertGreaterEqual(fx_exp["zone_rim_count"], 1)
                self.assertGreaterEqual(fx_exp["zone_hd2d_morph_count"], 1)

                rfx_exp = sw.export_replay_fx_to_path(tp / "replay_17c.json")
                self.assertTrue(rfx_exp["ok"])
                self.assertAlmostEqual(rfx_exp["latest_hd2d_shadow_softness"], 0.45, places=2)
                self.assertAlmostEqual(rfx_exp["latest_hd2d_ambient_contrast"], 1.18, places=2)
                self.assertAlmostEqual(rfx_exp["latest_sprite_rim_intensity"], 0.75, places=2)
                self.assertAlmostEqual(rfx_exp["latest_sprite_rim_thickness_px"], 2.75, places=2)
                self.assertAlmostEqual(rfx_exp["latest_sprite_rim_angle_deg"], 135.0, places=1)

                look_p = tp / "look_17c_morph.json"
                sw.save_hd2d_look_json_to_path(look_p)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertEqual(sw.hd2d_morph_frames_spin.value(), 0)
                imp = sw.import_hd2d_look_json(look_p)
                self.assertTrue(imp["ok"])
                self.assertEqual(sw.hd2d_morph_frames_spin.value(), 24)
                self.assertAlmostEqual(sw.rim_intensity_spin.value(), 0.75, places=2)
                self.assertAlmostEqual(sw.hd2d_shadow_softness_spin.value(), 0.45, places=2)
                self.assertAlmostEqual(sw.hd2d_ambient_contrast_spin.value(), 1.18, places=2)

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_orig.close()
            srv.close()

    def test_qt_sprint11_wave_b_hd2d_look_bundle_roundtrip_and_diff_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_hd2d_camera(look_bundle_name="orig_bundle", dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            bad_bn = sw.import_hd2d_look_json('{"schema_version": 1, "preset": "hd2d_diorama", "look_bundle_name": ""}')
            self.assertFalse(bad_bn["ok"])
            self.assertEqual(bad_bn.get("code"), -32602)

            sw._set_hd2d_preset_combo("hd2d_diorama", sync_spins=True)
            sw.rim_intensity_spin.setValue(0.65)
            sw.hd2d_look_bundle_name_edit.setText("derby_night_look")
            dr_res = sw.apply_hd2d_camera(morph_frames=0, dry_run=True)
            self.assertIsNotNone(dr_res)
            self.assertTrue(dr_res.get("dry_run"))
            self.assertEqual(dr_res.get("look_bundle_name"), "derby_night_look")
            res = sw.apply_hd2d_camera(morph_frames=0)
            self.assertIsNotNone(res)
            self.assertTrue(res.get("accepted"))
            self.assertIn("bundle=derby_night_look", sw.hd2d_camera_label.text())
            self.assertIn("bundle=derby_night_look", sw.ecs_inspector_label.text())

            look_payload = sw.current_hd2d_look_payload()
            self.assertEqual(look_payload.get("look_bundle_name"), "derby_night_look")

            with tempfile.TemporaryDirectory() as tmp:
                tp = Path(tmp)
                fx_exp = sw.export_fx_scene_to_path(tp / "fx_17d.json")
                self.assertTrue(fx_exp["ok"])
                self.assertEqual(fx_exp.get("look_bundle_name"), "derby_night_look")
                self.assertEqual((fx_exp.get("hd2d_look_bundle") or {}).get("name"), "derby_night_look")

                cand = json.loads((tp / "fx_17d.json").read_text(encoding="utf-8"))
                cand.setdefault("hd2d_look_bundle", {})["name"] = "renamed_look_bundle"
                diff_res = sw.diff_fx_scene(json_text=json.dumps(cand))
                self.assertTrue(diff_res["ok"])
                self.assertTrue(diff_res["look_bundle_changed"])
                self.assertTrue(diff_res["look_bundle_name_changed"])
                self.assertIn("look_bundle_name_changed", sw.diff_fx_scene_label.text())

                look_p = tp / "look_17d_bundle.json"
                sw.save_hd2d_look_json_to_path(look_p)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "")
                imp = sw.import_hd2d_look_json(look_p)
                self.assertTrue(imp["ok"])
                self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "derby_night_look")
                self.assertIn("bundle=derby_night_look", sw.hd2d_camera_label.text())

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_orig.close()
            srv.close()

    def test_qt_sprint11_wave_c_dof_bloom_controls_replay_and_look_bundle_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_hd2d_camera(
                    dof_bloom={"focal_y": 0.24, "focal_band": 0.18, "bloom_threshold": 0.42, "bloom_knee": 0.36},
                    dry_run=True,
                )
            self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            # Atomic -32602 validation leaves spins & mock state untouched
            for bad_json in (
                '{"schema_version": 1, "dof_bloom": {"focal_y": 0.95}}',
                '{"schema_version": 1, "dof_bloom": {"focal_band": 0.05}}',
                '{"schema_version": 1, "dof_bloom": {"bloom_threshold": 0.20}}',
                '{"schema_version": 1, "dof_bloom": {"bloom_knee": 0.60}}',
                '{"schema_version": 1, "dof_bloom": {}}',
                '{"schema_version": 1, "dof_bloom": {"focal_y": 0.24}, "hd2d_look_bundle": {"dof_bloom": {"focal_y": 0.72}}}',
            ):
                bad_res = sw.import_hd2d_look_json(bad_json)
                self.assertFalse(bad_res["ok"])
                self.assertEqual(bad_res.get("code"), -32602)
            with self.assertRaises(studio.SupervisoryRpcError) as conf_ctx:
                sw.client.set_hd2d_camera(dof_bloom={"focal_y": 0.25}, focal_y=0.75, dry_run=True)
            self.assertEqual(conf_ctx.exception.code, -32602)
            self.assertAlmostEqual(sw.hd2d_focal_y_spin.value(), 0.50, places=2)
            self.assertAlmostEqual(srv.dof_bloom["focal_y"], 0.50, places=2)

            sw._set_hd2d_preset_combo("hd2d_diorama", sync_spins=True)
            sw.hd2d_focal_y_spin.setValue(0.24)
            sw.hd2d_focal_band_spin.setValue(0.18)
            sw.hd2d_bloom_threshold_spin.setValue(0.42)
            sw.hd2d_bloom_knee_spin.setValue(0.36)
            sw.hd2d_look_bundle_name_edit.setText("twilight_tilt_bloom")
            sw.hd2d_morph_frames_spin.setValue(24)

            dr_res = sw.apply_hd2d_camera(dry_run=True)
            self.assertIsNotNone(dr_res)
            self.assertTrue(dr_res.get("dry_run"))
            self.assertAlmostEqual((dr_res.get("dof_bloom") or {}).get("focal_y", -1.0), 0.24, places=2)
            self.assertAlmostEqual(srv.dof_bloom["focal_y"], 0.50, places=2)

            res = sw.apply_hd2d_camera(morph_frames=0)
            self.assertIsNotNone(res)
            self.assertTrue(res.get("accepted"))
            self.assertAlmostEqual(srv.dof_bloom["focal_y"], 0.24, places=2)
            self.assertAlmostEqual(srv.dof_bloom["focal_band"], 0.18, places=2)
            self.assertAlmostEqual(srv.dof_bloom["bloom_threshold"], 0.42, places=2)
            self.assertAlmostEqual(srv.dof_bloom["bloom_knee"], 0.36, places=2)
            self.assertIn("fy=0.24 band=0.18 thr=0.42 knee=0.36", sw.hd2d_camera_label.text())
            self.assertIn("dof_bloom:", sw.ecs_inspector_label.toolTip())

            delta = sw.pull_replay_fx_delta()
            self.assertTrue(delta["ok"])
            self.assertAlmostEqual(delta["latest_hd2d_focal_y"], 0.24, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_focal_band"], 0.18, places=2)
            self.assertAlmostEqual(delta["latest_bloom_threshold"], 0.42, places=2)
            self.assertAlmostEqual(delta["latest_bloom_knee"], 0.36, places=2)
            self.assertIn("fy=0.24,band=0.18,thr=0.42,knee=0.36", sw.ecs_inspector_label.text())

            with tempfile.TemporaryDirectory() as tmp:
                tp = Path(tmp)
                rfx_exp = sw.export_replay_fx_to_path(tp / "replay_18a.json")
                self.assertTrue(rfx_exp["ok"])
                self.assertAlmostEqual(rfx_exp["latest_hd2d_focal_y"], 0.24, places=2)
                self.assertAlmostEqual(rfx_exp["latest_bloom_knee"], 0.36, places=2)

                fx_exp = sw.export_fx_scene_to_path(tp / "fx_18a.json")
                self.assertTrue(fx_exp["ok"])
                self.assertAlmostEqual((fx_exp.get("dof_bloom") or {}).get("focal_y", -1.0), 0.24, places=2)
                self.assertAlmostEqual(((fx_exp.get("hd2d_look_bundle") or {}).get("dof_bloom") or {}).get("bloom_knee", -1.0), 0.36, places=2)

                cand = json.loads((tp / "fx_18a.json").read_text(encoding="utf-8"))
                cand.pop("dof_bloom", None)
                cand.setdefault("hd2d_look_bundle", {}).setdefault("dof_bloom", {})["focal_y"] = 0.75
                diff_res = sw.diff_fx_scene(json_text=json.dumps(cand))
                self.assertTrue(diff_res["ok"])
                self.assertTrue(diff_res["dof_bloom_changed"])
                self.assertTrue(diff_res["look_bundle_changed"])
                self.assertIn("dof_bloom_changed", sw.diff_fx_scene_label.text())

                look_p = tp / "look_18a_dof_bloom.json"
                sw.save_hd2d_look_json_to_path(look_p)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertAlmostEqual(sw.hd2d_focal_y_spin.value(), 0.50, places=2)
                self.assertAlmostEqual(sw.hd2d_focal_band_spin.value(), 1.00, places=2)
                self.assertAlmostEqual(sw.hd2d_bloom_threshold_spin.value(), 0.78, places=2)
                self.assertAlmostEqual(sw.hd2d_bloom_knee_spin.value(), 0.15, places=2)
                self.assertAlmostEqual(srv.dof_bloom["focal_y"], 0.50, places=2)

                imp = sw.import_hd2d_look_json(look_p)
                self.assertTrue(imp["ok"])
                self.assertAlmostEqual(sw.hd2d_focal_y_spin.value(), 0.24, places=2)
                self.assertAlmostEqual(sw.hd2d_focal_band_spin.value(), 0.18, places=2)
                self.assertAlmostEqual(sw.hd2d_bloom_threshold_spin.value(), 0.42, places=2)
                self.assertAlmostEqual(sw.hd2d_bloom_knee_spin.value(), 0.36, places=2)
                self.assertAlmostEqual(srv.dof_bloom["focal_y"], 0.24, places=2)

                # Also verify nested hd2d_look_bundle.dof_bloom import roundtrip
                sw.reset_fx_scene()
                self.app.processEvents()
                bundle_imp = sw.import_hd2d_look_json({
                    "schema_version": 1,
                    "hd2d_look_bundle": {
                        "name": "nested_bundle_18a",
                        "hd2d_camera_preset": "hd2d_night_rain",
                        "dof_bloom": {"focal_y": 0.30, "focal_band": 0.22, "bloom_threshold": 0.48, "bloom_knee": 0.28},
                    },
                })
                self.assertTrue(bundle_imp["ok"])
                self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "nested_bundle_18a")
                self.assertAlmostEqual(sw.hd2d_focal_y_spin.value(), 0.30, places=2)
                self.assertAlmostEqual(sw.hd2d_bloom_knee_spin.value(), 0.28, places=2)

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertAlmostEqual(sw.hd2d_focal_y_spin.value(), 0.50, places=2)
            srv_orig.close()
            srv.close()

    def test_qt_sprint11_wave_d_color_grade_atmosphere_and_look_bundle_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            for lock_kwargs in (
                {"color_grade": {"vignette_strength": 0.42, "shadow_tint_rgb": [0.75, 0.85, 1.0], "saturation": 1.35, "contrast": 1.18}},
                {"atmosphere": {"sky_horizon_mix": 0.62, "sun_shaft_intensity": 0.55, "sun_azimuth_deg": 135.0, "weather_sheen": 0.48}},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    sw.client.set_hd2d_camera(**lock_kwargs, dry_run=True)
                self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            for bad_json in (
                '{"schema_version": 1, "color_grade": {"vignette_strength": 0.90}}',
                '{"schema_version": 1, "color_grade": {"saturation": 2.50}}',
                '{"schema_version": 1, "color_grade": {"contrast": 0.30}}',
                '{"schema_version": 1, "color_grade": {"shadow_tint_rgb": [1.2, 0.5, 0.5]}}',
                '{"schema_version": 1, "color_grade": {"shadow_tint_rgb": [0.75, 0.85, 1.0], "shadow_tint_r": 0.25}}',
                '{"schema_version": 1, "color_grade": {}}',
                '{"schema_version": 1, "atmosphere": {"sky_horizon_mix": 1.20}}',
                '{"schema_version": 1, "atmosphere": {"sun_azimuth_deg": 400.0}}',
                '{"schema_version": 1, "atmosphere": {}}',
                '{"schema_version": 1, "color_grade": {"vignette_strength": 0.30}, "hd2d_look_bundle": {"color_grade": {"vignette_strength": 0.60}}}',
                '{"schema_version": 1, "atmosphere": {"weather_sheen": 0.20}, "hd2d_look_bundle": {"atmosphere": {"weather_sheen": 0.80}}}',
            ):
                bad_res = sw.import_hd2d_look_json(bad_json)
                self.assertFalse(bad_res["ok"])
                self.assertEqual(bad_res.get("code"), -32602)
            for conf_kwargs in (
                {"color_grade": {"vignette_strength": 0.30}, "vignette_strength": 0.60},
                {"atmosphere": {"sky_horizon_mix": 0.20}, "sky_horizon_mix": 0.70},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as conf_ctx:
                    sw.client.set_hd2d_camera(**conf_kwargs, dry_run=True)
                self.assertEqual(conf_ctx.exception.code, -32602)
            self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.00, places=2)
            self.assertAlmostEqual(sw.hd2d_atmos_sky_mix_spin.value(), 0.00, places=2)

            sw._set_hd2d_preset_combo("hd2d_diorama", sync_spins=True)
            sw.hd2d_cg_vignette_spin.setValue(0.42)
            sw.hd2d_cg_shadow_tint_r_spin.setValue(0.75)
            sw.hd2d_cg_shadow_tint_g_spin.setValue(0.85)
            sw.hd2d_cg_shadow_tint_b_spin.setValue(1.00)
            sw.hd2d_cg_saturation_spin.setValue(1.35)
            sw.hd2d_cg_contrast_spin.setValue(1.18)
            sw.hd2d_atmos_sky_mix_spin.setValue(0.62)
            sw.hd2d_atmos_sun_shaft_spin.setValue(0.55)
            sw.hd2d_atmos_sun_azimuth_spin.setValue(135.0)
            sw.hd2d_atmos_weather_sheen_spin.setValue(0.48)
            sw.hd2d_look_bundle_name_edit.setText("stadium_dusk_grade")
            sw.hd2d_morph_frames_spin.setValue(24)

            dr_res = sw.apply_hd2d_camera(dry_run=True)
            self.assertIsNotNone(dr_res)
            self.assertTrue(dr_res.get("dry_run"))
            self.assertAlmostEqual((dr_res.get("color_grade") or {}).get("vignette_strength", -1.0), 0.42, places=2)
            self.assertAlmostEqual((dr_res.get("atmosphere") or {}).get("sky_horizon_mix", -1.0), 0.62, places=2)
            self.assertAlmostEqual(srv.color_grade["vignette_strength"], 0.00, places=2)
            self.assertAlmostEqual(srv.atmosphere["sky_horizon_mix"], 0.00, places=2)

            res = sw.apply_hd2d_camera(morph_frames=0)
            self.assertIsNotNone(res)
            self.assertTrue(res.get("accepted"))
            self.assertAlmostEqual(srv.color_grade["vignette_strength"], 0.42, places=2)
            self.assertAlmostEqual(srv.color_grade["shadow_tint_r"], 0.75, places=2)
            self.assertAlmostEqual(srv.color_grade["saturation"], 1.35, places=2)
            self.assertAlmostEqual(srv.color_grade["contrast"], 1.18, places=2)
            self.assertAlmostEqual(srv.atmosphere["sky_horizon_mix"], 0.62, places=2)
            self.assertAlmostEqual(srv.atmosphere["sun_shaft_intensity"], 0.55, places=2)
            self.assertAlmostEqual(srv.atmosphere["sun_azimuth_deg"], 135.0, places=1)
            self.assertAlmostEqual(srv.atmosphere["weather_sheen"], 0.48, places=2)
            self.assertIn("vig=0.42 tint=(0.75,0.85,1.00) sat=1.35 ccon=1.18", sw.hd2d_camera_label.text())
            self.assertIn("sky=0.62 shaft=0.55 az=135 sheen=0.48", sw.hd2d_camera_label.text())
            self.assertIn("color_grade:", sw.ecs_inspector_label.toolTip())
            self.assertIn("atmosphere:", sw.ecs_inspector_label.toolTip())

            delta = sw.pull_replay_fx_delta()
            self.assertTrue(delta["ok"])
            self.assertAlmostEqual(delta["latest_hd2d_vignette_strength"], 0.42, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_shadow_tint_r"], 0.75, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_color_saturation"], 1.35, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_color_contrast"], 1.18, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_sky_horizon_mix"], 0.62, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_sun_shaft_intensity"], 0.55, places=2)
            self.assertAlmostEqual(delta["latest_hd2d_sun_azimuth_deg"], 135.0, places=1)
            self.assertAlmostEqual(delta["latest_hd2d_weather_sheen"], 0.48, places=2)

            with tempfile.TemporaryDirectory() as tmp:
                tp = Path(tmp)
                rfx_exp = sw.export_replay_fx_to_path(tp / "replay_18bc.json")
                self.assertTrue(rfx_exp["ok"])
                self.assertAlmostEqual(rfx_exp["latest_hd2d_vignette_strength"], 0.42, places=2)
                self.assertAlmostEqual(rfx_exp["latest_hd2d_sky_horizon_mix"], 0.62, places=2)

                fx_exp = sw.export_fx_scene_to_path(tp / "fx_18bc.json")
                self.assertTrue(fx_exp["ok"])
                self.assertAlmostEqual((fx_exp.get("color_grade") or {}).get("vignette_strength", -1.0), 0.42, places=2)
                self.assertAlmostEqual(((fx_exp.get("hd2d_look_bundle") or {}).get("atmosphere") or {}).get("weather_sheen", -1.0), 0.48, places=2)

                cand_cg = json.loads((tp / "fx_18bc.json").read_text(encoding="utf-8"))
                cand_cg.pop("color_grade", None)
                cand_cg.setdefault("hd2d_look_bundle", {}).setdefault("color_grade", {})["vignette_strength"] = 0.65
                diff_cg = sw.diff_fx_scene(json_text=json.dumps(cand_cg))
                self.assertTrue(diff_cg["ok"])
                self.assertTrue(diff_cg["color_grade_changed"])
                self.assertTrue(diff_cg["look_bundle_changed"])
                self.assertIn("color_grade_changed", sw.diff_fx_scene_label.text())

                cand_at = json.loads((tp / "fx_18bc.json").read_text(encoding="utf-8"))
                cand_at.pop("atmosphere", None)
                cand_at.setdefault("hd2d_look_bundle", {}).setdefault("atmosphere", {})["sky_horizon_mix"] = 0.90
                diff_at = sw.diff_fx_scene(json_text=json.dumps(cand_at))
                self.assertTrue(diff_at["ok"])
                self.assertTrue(diff_at["atmosphere_changed"])
                self.assertTrue(diff_at["look_bundle_changed"])
                self.assertIn("atmosphere_changed", sw.diff_fx_scene_label.text())

                look_p = tp / "look_18bc.json"
                sw.save_hd2d_look_json_to_path(look_p)
                sw.reset_fx_scene()
                self.app.processEvents()
                self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.00, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_saturation_spin.value(), 1.00, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sky_mix_spin.value(), 0.00, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sun_azimuth_spin.value(), 45.0, places=1)
                self.assertAlmostEqual(srv.color_grade["vignette_strength"], 0.00, places=2)
                self.assertAlmostEqual(srv.atmosphere["sky_horizon_mix"], 0.00, places=2)

                imp = sw.import_hd2d_look_json(look_p)
                self.assertTrue(imp["ok"])
                self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.42, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_shadow_tint_r_spin.value(), 0.75, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_saturation_spin.value(), 1.35, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_contrast_spin.value(), 1.18, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sky_mix_spin.value(), 0.62, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sun_shaft_spin.value(), 0.55, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sun_azimuth_spin.value(), 135.0, places=1)
                self.assertAlmostEqual(sw.hd2d_atmos_weather_sheen_spin.value(), 0.48, places=2)

                sw.reset_fx_scene()
                self.app.processEvents()
                bundle_imp = sw.import_hd2d_look_json({
                    "schema_version": 1,
                    "hd2d_look_bundle": {
                        "name": "nested_bundle_18bc",
                        "hd2d_camera_preset": "hd2d_night_rain",
                        "color_grade": {"vignette_strength": 0.35, "shadow_tint_rgb": [0.70, 0.80, 0.95], "saturation": 1.22, "contrast": 1.12},
                        "atmosphere": {"sky_horizon_mix": 0.44, "sun_shaft_intensity": 0.33, "sun_azimuth_deg": 210.0, "weather_sheen": 0.65},
                    },
                })
                self.assertTrue(bundle_imp["ok"])
                self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "nested_bundle_18bc")
                self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.35, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_shadow_tint_r_spin.value(), 0.70, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_sky_mix_spin.value(), 0.44, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_weather_sheen_spin.value(), 0.65, places=2)

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.00, places=2)
            self.assertAlmostEqual(sw.hd2d_atmos_sky_mix_spin.value(), 0.00, places=2)
            srv_orig.close()
            srv.close()

    def test_qt_sprint12_wave_a_look_bundle_presets_ui_and_roundtrip(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            self.assertEqual(
                [sw.hd2d_look_bundle_preset_combo.itemData(i) for i in range(sw.hd2d_look_bundle_preset_combo.count())],
                list(studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESETS),
            )
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            for lock_kwargs in (
                {"preset": "tsubasa_hd2d_noon"},
                {"look_bundle_name": "tsubasa_hd2d_night_floodlight"},
            ):
                with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                    sw.client.set_hd2d_camera(**lock_kwargs, dry_run=True)
                self.assertEqual(lock_ctx.exception.code, -32001)
            sw.disconnect_client()

            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()

            for bad_json in (
                '{"schema_version": 1, "preset": "tsubasa_hd2d_unknown"}',
                '{"schema_version": 1, "preset": "tsubasa_hd2d_noon", "look_bundle_name": "tsubasa_hd2d_rain_derby"}',
                '{"schema_version": 1, "preset": "hd2d_broadcast", "look_bundle_name": "tsubasa_hd2d_noon"}',
                '{"schema_version": 1, "hd2d_look_bundle": {"preset": "bad_bundle"}}',
            ):
                bad_res = sw.import_hd2d_look_json(bad_json)
                self.assertFalse(bad_res["ok"])
                self.assertEqual(bad_res.get("code"), -32602)

            idx_noon = sw.hd2d_look_bundle_preset_combo.findData("tsubasa_hd2d_noon")
            self.assertGreaterEqual(idx_noon, 0)
            sw.hd2d_look_bundle_preset_combo.setCurrentIndex(idx_noon)
            self.app.processEvents()
            dr = sw.apply_hd2d_look_bundle(dry_run=True)
            self.assertIsNotNone(dr)
            self.assertTrue(dr.get("dry_run"))
            self.assertEqual(dr.get("look_bundle_name"), "tsubasa_hd2d_noon")
            self.assertFalse(srv.hd2d_camera["active"])

            res_noon = sw.apply_hd2d_look_bundle()
            self.assertIsNotNone(res_noon)
            self.assertTrue(res_noon.get("accepted"))
            self.assertEqual(srv.look_bundle_name, "tsubasa_hd2d_noon")
            self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 28.0, places=1)
            self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.14, places=2)
            self.assertAlmostEqual(sw.hd2d_atmos_sun_shaft_spin.value(), 0.58, places=2)

            res_night = sw.apply_hd2d_look_bundle("tsubasa_hd2d_night_floodlight")
            self.assertIsNotNone(res_night)
            self.assertEqual(srv.look_bundle_name, "tsubasa_hd2d_night_floodlight")
            self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "tsubasa_hd2d_night_floodlight")
            self.assertAlmostEqual(sw.rim_intensity_spin.value(), 0.82, places=2)
            self.assertAlmostEqual(sw.hd2d_atmos_sun_azimuth_spin.value(), 132.0, places=1)

            with tempfile.TemporaryDirectory() as tmp:
                tp = Path(tmp)
                fx_night = sw.export_fx_scene_to_path(tp / "fx_night.json")
                self.assertTrue(fx_night["ok"])
                diff_rain = sw.diff_fx_scene(
                    json_text=json.dumps({
                        "schema_version": 1,
                        "rules": [],
                        "hd2d_look_bundle": {"preset": "tsubasa_hd2d_rain_derby"},
                    })
                )
                self.assertTrue(diff_rain["ok"])
                self.assertTrue(diff_rain["look_bundle_changed"])
                self.assertTrue(diff_rain["color_grade_changed"])
                self.assertTrue(diff_rain["atmosphere_changed"])

                look_p = tp / "look_night.json"
                saved = sw.save_hd2d_look_json_to_path(look_p)
                self.assertEqual(saved["look"]["preset"], "tsubasa_hd2d_night_floodlight")
                self.assertEqual(saved["look"].get("look_bundle_name"), "tsubasa_hd2d_night_floodlight")

                imp_rain = sw.import_hd2d_look_json({"schema_version": 1, "preset": "tsubasa_hd2d_rain_derby"})
                self.assertTrue(imp_rain["ok"])
                self.assertEqual(srv.look_bundle_name, "tsubasa_hd2d_rain_derby")
                self.assertAlmostEqual(sw.hd2d_atmos_weather_sheen_spin.value(), 0.82, places=2)
                self.assertAlmostEqual(sw.hd2d_cg_saturation_spin.value(), 0.88, places=2)

                res_flat = sw.apply_hd2d_look_bundle("classic_flat")
                self.assertIsNotNone(res_flat)
                self.assertFalse(srv.hd2d_camera["active"])
                self.assertEqual(srv.look_bundle_name, "")
                self.assertAlmostEqual(sw.hd2d_cg_vignette_spin.value(), 0.00, places=2)
                self.assertAlmostEqual(sw.hd2d_atmos_weather_sheen_spin.value(), 0.00, places=2)

                imp_night = sw.import_hd2d_look_json(look_p)
                self.assertTrue(imp_night["ok"])
                self.assertEqual(srv.look_bundle_name, "tsubasa_hd2d_night_floodlight")

            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.hd2d_look_bundle_preset_combo.currentData(), "classic_flat")
            srv_orig.close()
            srv.close()

    def test_qt_sprint19_camera_track_player_and_boss_auto_trigger_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv = _MockSupervisoryRpcServer(
            original_rules_locked=False,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        srv.boss_rules = [
            {
                "id": "mod_pack_keeper_rule",
                "event_kind": "special_shot_launch",
                "archetype": "keeper_iron_wall",
                "cooldown_frames": 60,
            }
        ]
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        window.open_live_supervisor(show=True)
        self.app.processEvents()
        try:
            self.assertEqual(
                [sw.camera_track_beat_combo.itemData(i) for i in range(sw.camera_track_beat_combo.count())],
                list(studio.SUPERVISORY_HD2D_CAMERA_TRACK_BEATS),
            )
            self.assertEqual(
                [sw.boss_auto_event_combo.itemData(i) for i in range(sw.boss_auto_event_combo.count())],
                list(studio.SUPERVISORY_BOSS_AUTO_TRIGGER_EVENT_KINDS),
            )

            # Classic Original locks out controls and enforces -32001
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.controls_group.isEnabled())
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ct:
                sw.client.play_camera_track("kickoff_sweep")
            self.assertEqual(lock_ct.exception.code, -32001)
            arm_locked = sw.arm_boss_auto_trigger("goal_scored", "goal_orbit_celebration")
            self.assertFalse(arm_locked["ok"])
            self.assertEqual(arm_locked.get("code"), -32001)
            sw.disconnect_client()

            # Rebirth unlocked: Camera Track Player controls
            sw.port_spin.setValue(srv.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertTrue(sw.controls_group.isEnabled())

            idx_push = sw.camera_track_beat_combo.findData("shot_dramatic_push")
            self.assertGreaterEqual(idx_push, 0)
            sw.camera_track_beat_combo.setCurrentIndex(idx_push)
            sw.camera_track_loop_check.setChecked(False)
            sw.camera_track_seek_spin.setValue(18)

            dr_track = sw.play_camera_track(dry_run=True)
            self.assertIsNotNone(dr_track)
            self.assertTrue(dr_track["dry_run"])
            self.assertFalse(srv.camera_track["active"])

            play_res = sw.play_camera_track()
            self.assertIsNotNone(play_res)
            self.assertTrue(play_res["accepted"])
            self.assertTrue(srv.camera_track["active"])
            self.assertEqual(srv.camera_track["beat"], "shot_dramatic_push")
            self.assertEqual(srv.camera_track["current_frame"], 18)
            self.assertIn("shot_dramatic_push", sw.camera_track_label.text())
            self.assertIn("frame 18/60", sw.camera_track_label.text())

            sw.camera_track_seek_spin.setValue(42)
            seek_res = sw.seek_camera_track()
            self.assertIsNotNone(seek_res)
            self.assertEqual(srv.camera_track["current_frame"], 42)
            self.assertIn("frame 42/60", sw.camera_track_label.text())

            stop_res = sw.stop_camera_track()
            self.assertIsNotNone(stop_res)
            self.assertFalse(srv.camera_track["active"])
            self.assertEqual(srv.camera_track["beat"], "none")

            # Boss Auto-Trigger controls preserve existing non-Studio rules
            idx_goal = sw.boss_auto_event_combo.findData("goal_scored")
            sw.boss_auto_event_combo.setCurrentIndex(idx_goal)
            self.app.processEvents()
            self.assertEqual(sw.boss_auto_beat_combo.currentData(), "goal_orbit_celebration")
            sw.boss_auto_priority_spin.setValue(300)
            sw.boss_auto_blend_spin.setValue(18)
            sw.boss_auto_loop_check.setChecked(True)

            dr_arm = sw.arm_boss_auto_trigger(dry_run=True)
            self.assertTrue(dr_arm["ok"])
            self.assertTrue(dr_arm["dry_run"])
            self.assertEqual(len(srv.boss_rules), 1)

            arm_res = sw.arm_boss_auto_trigger()
            self.assertTrue(arm_res["ok"])
            self.assertEqual(len(srv.boss_rules), 2)
            self.assertEqual(srv.boss_rules[0]["id"], "mod_pack_keeper_rule")
            self.assertEqual(srv.boss_rules[1]["id"], "studio_autocam_goal_scored")
            self.assertEqual(srv.boss_rules[1]["camera_track_priority"], 300)
            self.assertEqual(srv.boss_rules[1]["camera_track_blend_frames"], 18)
            self.assertTrue(srv.boss_rules[1]["camera_track_loop"])
            self.assertIn("goal_scored->goal_orbit_celebration", sw.boss_auto_trigger_label.text())

            arm_kick = sw.arm_boss_auto_trigger("ball_kick", "kickoff_sweep", priority=50, blend_frames=10)
            self.assertTrue(arm_kick["ok"])
            self.assertEqual(len(srv.boss_rules), 3)

            disarm_one = sw.disarm_boss_auto_trigger("goal_scored")
            self.assertTrue(disarm_one["ok"])
            self.assertEqual([r["id"] for r in srv.boss_rules], ["mod_pack_keeper_rule", "studio_autocam_ball_kick"])

            disarm_all = sw.disarm_boss_auto_trigger(all_events=True)
            self.assertTrue(disarm_all["ok"])
            self.assertEqual([r["id"] for r in srv.boss_rules], ["mod_pack_keeper_rule"])

            sw.reset_fx_scene()
            self.assertEqual(srv.boss_rules, [])
            self.assertEqual(sw.camera_track_seek_spin.value(), 0)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            self.assertEqual(sw.camera_track_beat_combo.currentData(), "kickoff_sweep")
            self.assertEqual(sw.camera_track_seek_spin.value(), 0)
            srv_orig.close()
            srv.close()

    def test_qt_wave1_chiptune_scaffolder_resolve_grade_pack_and_story_validator_ui(self):
        srv_orig = _MockSupervisoryRpcServer(
            original_rules_locked=True,
            include_profiler=True,
            include_hot_reload=True,
            include_wave_d=True,
            supports_event_trace=True,
            supports_sprint3_wave_b=True,
        )
        window = self.window
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        ap = window.audio_pack_tab.editor_widget
        exp = window.exporter_tab
        repo_root = Path(__file__).resolve().parent.parent
        try:
            # 12-theme chiptune selector + mod audio override tester
            self.assertEqual(ap.chiptune_theme_combo.count(), 12)
            audio_res = window.audio_pack_tab.run_mod_audio_override_test(
                repo_root / "examples" / "classic_mod_kit",
                theme_id="brazil_final_match",
            )
            self.assertTrue(audio_res["ok"])
            self.assertIn("brazil_final_match", ap.preview_label.text())

            with tempfile.TemporaryDirectory(prefix="qt-wave1-") as tmp:
                tp = Path(tmp)
                wav_out = tp / "chiptune_wavs"
                wav_res = window.export_chiptune_preview_wavs(wav_out)
                self.assertTrue(wav_res["ok"])
                self.assertEqual(wav_res["exported_file_count"], 18)

                # One-click zero-ROM mod pack scaffolder + Asian-Cup/Expansion story validator
                mod_out = tp / "wave1_asia_mod"
                scaff_res = exp.scaffold_zero_rom_mod_pack(
                    mod_out,
                    pack_id="qt.wave1.asia",
                    profile="rebirth",
                    hd2d_preset="tsubasa_hd2d_noon",
                    include_starter_audio=True,
                    load_into_studio=True,
                )
                self.assertTrue(scaff_res["ok"])
                self.assertTrue(scaff_res["ready"])
                self.assertEqual(exp.last_exported_pack, mod_out)

                story_res = exp.validate_expansion_story_pack(mod_out)
                self.assertTrue(story_res["ok"])
                self.assertIn("PASS", exp.report.toPlainText())

                # DaVinci Resolve HD-2D Grade Pack export button + outside-repo safety
                grades_out = tp / "resolve_grades"
                grade_res = sw.export_resolve_hd2d_grade_pack(grades_out, include_lookdev=True, verify=True)
                self.assertTrue(grade_res["ok"])
                self.assertTrue((grades_out / "tsubasa_hd2d_noon.cdl").is_file())
                bad_grade = sw.export_resolve_hd2d_grade_pack(repo_root / "tools" / "bad_grades")
                self.assertFalse(bad_grade["ok"])

            # Classic Original -32001 lockout strictly preserved
            sw.host_edit.setText("127.0.0.1")
            sw.port_spin.setValue(srv_orig.port)
            sw.connect_client()
            self.app.processEvents()
            self.assertFalse(sw.controls_group.isEnabled())
            with self.assertRaises(studio.SupervisoryRpcError) as lock_ctx:
                sw.client.set_hd2d_camera(preset="tsubasa_hd2d_noon", dry_run=True)
            self.assertEqual(lock_ctx.exception.code, -32001)
            self.assertEqual(window.tabs.count(), 7)
        finally:
            sw.disconnect_client()
            srv_orig.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
