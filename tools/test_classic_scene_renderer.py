"""Standalone renderer regression suite. Run: python tools/test_classic_scene_renderer.py

Fixtures and exports live exclusively in the OS temporary directory. Disable
bytecode before importing the sibling module, so the shared checkout receives no
test artifacts. CLI regressions also run with -B -S (no site/Pillow dependency).
"""

from __future__ import annotations

import sys
sys.dont_write_bytecode = True

import copy
from dataclasses import asdict, replace
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest import mock
import zlib

import classic_scene_renderer as renderer


def key(tick=0, **changes):
    return dict(renderer.LAYER_DEFAULT, tick=tick, **changes)


def camera(tick=0, **changes):
    return dict(renderer.CAMERA_DEFAULT, tick=tick, **changes)


def text(value="GO!"):
    return {"en": value, "ar": "هيا 12", "ja": "ゴール"}


def layer(identifier="sprite", path="assets/sprite.png", keys=None, kind="character_sprite"):
    return dict(id=identifier, kind=kind, asset_path=path,
                keyframes=[key(x=10, y=20)] if keys is None else keys)


def dialogue(identifier="line", start=0, end=4):
    return dict(id=identifier, start_tick=start, end_tick=end,
                speaker={"en": "", "ar": "", "ja": ""}, text=text(), choices=[])


def scene(*, layers=None, cameras=None, dialogues=None, duration=8):
    return dict(format_version=1, id="preview", duration_ticks=duration, fps=60,
                layers=layers or [], camera_track=cameras or [], audio_cues=[],
                dialogue_cues=dialogues or [], markers=[])


def catalog(**changes):
    profile = dict(id=7, names=text("HERO"), kit_palette={"jersey": 0xFF0000FF},
                   field_clips={"run": dict(frames=["assets/red.png", "assets/green.png"], frame_ticks=2, loop=True)},
                   portraits={"neutral": "assets/blue.png"}, cinema_layers={"face": "assets/green.png"}, special_moves={})
    profile.update(changes)
    return dict(version=1, characters=[profile])


def chunk(kind, payload):
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)


def fixture_png(width, height, raw, *, color=6, depth=8, palette=None, transparency=None, interlace=0):
    """Independent fixture encoder: compressed scanlines, unlike production's stored blocks."""
    result = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, depth, color, 0, 0, interlace))
    if palette is not None:
        result += chunk(b"PLTE", palette)
    if transparency is not None:
        result += chunk(b"tRNS", transparency)
    return result + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


def rgba_png(width, height, pixels):
    stride = width * 4
    return fixture_png(width, height, b"".join(b"\0" + pixels[y * stride:(y + 1) * stride] for y in range(height)))


RED = (255, 0, 0, 255)
GREEN = (0, 255, 0, 255)
BLUE = (0, 0, 255, 255)
WHITE = (255, 255, 255, 255)
BACKGROUND = (8, 12, 20, 255)


class SchemaTests(unittest.TestCase):
    def assert_bad(self, document):
        with self.assertRaises(renderer.ValidationError):
            renderer.parse_scene_document_json(json.dumps(document))

    def test_native_scene_json_and_logical_unicode(self):
        document = scene(layers=[layer()], cameras=[camera()], dialogues=[dialogue()])
        for ascii_only in (True, False):
            raw = json.dumps(document, ensure_ascii=ascii_only).encode("utf-8")
            self.assertEqual(renderer.parse_scene_document_json(raw), document)
        self.assertEqual(document["dialogue_cues"][0]["text"]["ar"], "هيا 12")

    def test_all_scene_fields_mandatory_and_unknown_rejected(self):
        document = scene()
        for name in document:
            with self.subTest(missing=name):
                altered = copy.deepcopy(document)
                del altered[name]
                self.assert_bad(altered)
        document["extra"] = 1
        self.assert_bad(document)

    def test_nested_fields_mandatory(self):
        document = scene(layers=[layer()], cameras=[camera()], dialogues=[dialogue()])
        locations = [("layers", 0), ("camera_track", 0), ("dialogue_cues", 0)]
        for collection, index in locations:
            for name in document[collection][index]:
                with self.subTest(collection=collection, missing=name):
                    altered = copy.deepcopy(document)
                    del altered[collection][index][name]
                    self.assert_bad(altered)
        for name in document["layers"][0]["keyframes"][0]:
            with self.subTest(keyframe_missing=name):
                altered = copy.deepcopy(document)
                del altered["layers"][0]["keyframes"][0][name]
                self.assert_bad(altered)
        for location in (document["layers"][0], document["layers"][0]["keyframes"][0],
                         document["camera_track"][0], document["dialogue_cues"][0]["text"]):
            location["unknown"] = 0
            self.assert_bad(document)
            del location["unknown"]

    def test_duplicate_json_fields_numbers_and_trailing_input(self):
        raw = json.dumps(scene())
        invalid = [raw.replace('"fps": 60', '"fps": 60, "fps": 60'), raw + "{}",
                   raw.replace('"fps": 60', '"fps": 6e1'), raw.replace('"fps": 60', '"fps": 60.0'),
                   raw.replace('"fps": 60', '"fps": NaN'), raw.replace('"fps": 60', '"fps": Infinity'),
                   '{"outer":{"x":1,"x":2}}', b"\xff", '{"id":"\\ud800"}', ""]
        for value in invalid:
            with self.subTest(raw=str(value)[:60]), self.assertRaises(renderer.ValidationError):
                renderer.parse_scene_document_json(value)

    def test_json_resource_limits(self):
        for raw in ("[" * 33 + "0" + "]" * 33, " " * (renderer.MAX_JSON_BYTES + 1),
                    "[" + ",".join("0" for _ in range(200000)) + "]"):
            with self.assertRaises(renderer.ValidationError):
                renderer.parse_scene_document_json(raw)

    def test_extremely_long_integer_is_a_validation_error(self):
        raw = json.dumps(scene()).replace('"fps": 60', '"fps": ' + "9" * 5000)
        with self.assertRaises(renderer.ValidationError):
            renderer.parse_scene_document_json(raw)

    def test_scene_numeric_and_type_bounds(self):
        for field, values in {"format_version": [0, 2, True], "duration_ticks": [0, -1, 1000000001, True],
                              "fps": [0, 241, "60", 60.0, False], "layers": [None, {}]}.items():
            for value in values:
                with self.subTest(field=field, value=value):
                    document = scene()
                    document[field] = value
                    self.assert_bad(document)

    def test_keyframe_bounds_types_and_monotonic_order(self):
        values = {"x": [-1000001, 1000001, True], "y": [-1000001], "scale_bp": [0, 100001],
                  "opacity_bp": [-1, 10001], "frame_index": [-1, 1000001], "tick": [-1, 8],
                  "flip_x": [0, "false"], "flip_y": [1], "easing": ["smooth", [], None]}
        for field, bad_values in values.items():
            for value in bad_values:
                with self.subTest(field=field, value=value):
                    document = scene(layers=[layer()])
                    document["layers"][0]["keyframes"][0][field] = value
                    self.assert_bad(document)
        for keys in ([key(2), key(2)], [key(3), key(2)]):
            self.assert_bad(scene(layers=[layer(keys=keys)]))

    def test_camera_bounds(self):
        for field, value in (("pan_x", -1000001), ("pan_y", 1000001), ("zoom_bp", 0),
                             ("shake_amplitude", -1), ("shake_amplitude", 100001),
                             ("flash_alpha", 10001), ("tick", 8), ("easing", "ease")):
            with self.subTest(field=field):
                document = scene(cameras=[camera()])
                document["camera_track"][0][field] = value
                self.assert_bad(document)

    def test_ids_kinds_records_and_asset_paths(self):
        for identifier in ("", "a b", "a\nb", "x" * 129):
            self.assert_bad(scene(layers=[layer(identifier=identifier)]))
        self.assert_bad(scene(layers=[layer(), layer()]))
        for kind in ("unknown", [], None):
            self.assert_bad(scene(layers=[layer(kind=kind)]))
        for path in ("../red.png", "C:/red.png", "assets/../red.png", "assets//red.png", "assets/.hidden.png",
                     "assets/CON.png", "assets/lpt1.png", "assets/evil.nes.png", "assets/x.exe/y.png",
                     "assets/red.png/", "assets/red.PNG.", "assets/red%20.png", "assets\\red.png", "assets/red.txt"):
            with self.subTest(path=path):
                self.assert_bad(scene(layers=[layer(path=path)]))
        self.assert_bad(scene(layers=[layer(identifier=f"x{i}", keys=[]) for i in range(10001)]))

    def test_dialogue_validation_overlaps_choices_and_markers(self):
        document = scene(dialogues=[dialogue("first", 1, 4), dialogue("second", 1, 6)])
        document["markers"] = [dict(id="again", tick=0)]
        document["dialogue_cues"][0]["choices"] = [dict(id="yes", label=text(), target_id="again")]
        renderer.validate_scene_document(document)
        for path, value in (("end_tick", 1), ("end_tick", 9), ("start_tick", -1)):
            altered = copy.deepcopy(document)
            altered["dialogue_cues"][0][path] = value
            self.assert_bad(altered)
        for language in ("en", "ar", "ja"):
            altered = copy.deepcopy(document)
            altered["dialogue_cues"][0]["text"][language] = " \t\n"
            self.assert_bad(altered)
        altered = copy.deepcopy(document)
        altered["dialogue_cues"][0]["choices"][0]["target_id"] = "missing"
        self.assert_bad(altered)
        altered = copy.deepcopy(document)
        altered["markers"] *= 2
        self.assert_bad(altered)
        altered = copy.deepcopy(document)
        altered["dialogue_cues"][0]["text"]["en"] = "x" * 65537
        self.assert_bad(altered)

    def test_audio_validation_including_unrendered_fields(self):
        document = scene()
        document["audio_cues"] = [dict(id="a", tick=2, bgm_cue="assets/music.ogg", sfx_cue="")]
        renderer.validate_scene_document(document)
        for field, value in (("tick", -1), ("tick", 8), ("bgm_cue", ""), ("sfx_cue", "assets/a.nes")):
            altered = copy.deepcopy(document)
            altered["audio_cues"][0][field] = value
            self.assert_bad(altered)
        document["audio_cues"].append(dict(id="b", tick=1, bgm_cue="assets/music.wav", sfx_cue=""))
        self.assert_bad(document)

    def test_native_catalog_optional_fields_and_uint32(self):
        value = {"version": 1, "characters": [{"id": 0}, {"id": 0xFFFFFFFF}]}
        self.assertEqual(renderer.parse_character_asset_catalog_json(json.dumps(value)), value)
        value = catalog(special_moves={"4294967295": {"visual": "assets/blue.png"}})
        self.assertEqual(renderer.parse_character_asset_catalog_json(json.dumps(value)), value)

    def test_malformed_catalog(self):
        invalid = [{"version": True, "characters": []}, {"version": 2, "characters": []},
                   {"version": 1, "characters": [{"id": 7}, {"id": 7}]}, catalog(id=-1),
                   catalog(id=True), catalog(names={"xx": "x"}), catalog(names={"ar": "\x00"}),
                   catalog(kit_palette={"jersey": -1}), catalog(kit_palette={"bad key": 0}),
                   catalog(field_clips={"fly": {"frames": [], "frame_ticks": 1, "loop": True}}),
                   catalog(field_clips={"run": {"frames": [], "frame_ticks": 1, "loop": True}}),
                   catalog(field_clips={"run": {"frames": ["assets/red.png"], "frame_ticks": 0, "loop": True}}),
                   catalog(field_clips={"run": {"frames": ["../red.png"], "frame_ticks": 1, "loop": True}}),
                   catalog(portraits={"angry": "assets/red.png"}),
                   catalog(cinema_layers={"face": "assets/x.rom.png"}),
                   catalog(special_moves={"01": {}}), catalog(special_moves={"1": {"visual": ""}})]
        for value in invalid:
            with self.subTest(value=value), self.assertRaises(renderer.ValidationError):
                renderer.parse_character_asset_catalog_json(json.dumps(value))

    def test_animation_sampling_dwell_loop_hold_and_uint64(self):
        clip = catalog()["characters"][0]["field_clips"]["run"]
        expected = ["assets/red.png", "assets/red.png", "assets/green.png", "assets/green.png", "assets/red.png"]
        self.assertEqual([renderer.evaluate_character_animation_clip(clip, t)["frame"] for t in range(5)], expected)
        clip["loop"] = False
        self.assertFalse(renderer.evaluate_character_animation_clip(clip, 3)["finished"])
        self.assertTrue(renderer.evaluate_character_animation_clip(clip, 4)["finished"])
        self.assertEqual(renderer.evaluate_character_animation_clip(clip, 0xFFFFFFFFFFFFFFFF)["frame_index"], 1)
        with self.assertRaises(renderer.ValidationError):
            renderer.evaluate_character_animation_clip(clip, -1)


class EvaluationTests(unittest.TestCase):
    def test_linear_interpolation_truncates_toward_zero(self):
        document = scene(layers=[layer(keys=[key(0, x=10, y=-10, easing="linear"),
                                                   key(3, x=0, y=0, scale_bp=20000, opacity_bp=0)])])
        result = renderer.evaluate_scene_at_tick(document, 1)["layers"][0]["value"]
        self.assertEqual((result["x"], result["y"], result["scale_bp"], result["opacity_bp"]), (7, -7, 13333, 6667))
        result = renderer.evaluate_scene_at_tick(document, 3)["layers"][0]
        self.assertFalse(result["visible"])
        self.assertEqual(result["value"]["x"], 0)

    def test_discrete_fields_step_and_last_key_holds(self):
        document = scene(layers=[layer(keys=[key(0, easing="linear"),
                                                   key(3, flip_x=True, flip_y=True, frame_index=2, x=17)])])
        before = renderer.evaluate_scene_at_tick(document, 2)["layers"][0]["value"]
        self.assertEqual((before["flip_x"], before["flip_y"], before["frame_index"]), (False, False, 0))
        after = renderer.evaluate_scene_at_tick(document, 7)["layers"][0]["value"]
        self.assertEqual((after["flip_x"], after["flip_y"], after["frame_index"], after["x"]), (True, True, 2, 17))
        self.assertEqual(after["tick"], 7)

    def test_step_easing_hidden_tracks_and_default_camera(self):
        document = scene(layers=[layer(keys=[key(2, x=12), key(4, x=90)]), layer("empty", keys=[])],
                         cameras=[camera(3, pan_x=8)])
        first = renderer.evaluate_scene_at_tick(document, 1)
        self.assertFalse(any(value["visible"] for value in first["layers"]))
        self.assertEqual(first["camera"]["resolved_pan_x"], 0)
        self.assertEqual(first["camera"]["value"]["zoom_bp"], 10000)
        self.assertEqual(renderer.evaluate_scene_at_tick(document, 3)["layers"][0]["value"]["x"], 12)

    def test_camera_interpolation_and_absolute_shake(self):
        document = scene(cameras=[camera(0, pan_x=10, pan_y=-10, zoom_bp=10000,
                                         shake_amplitude=3, flash_alpha=0, easing="linear"),
                                  camera(3, pan_x=0, pan_y=0, zoom_bp=20000, shake_amplitude=6, flash_alpha=10000)])
        result = renderer.evaluate_scene_at_tick(document, 1)["camera"]
        self.assertEqual(result["value"]["pan_x"], 7)
        self.assertEqual(result["value"]["pan_y"], -7)
        self.assertEqual(result["value"]["zoom_bp"], 13333)
        self.assertEqual(result["value"]["flash_alpha"], 3333)
        self.assertEqual((result["shake_x"], result["shake_y"], result["resolved_pan_x"], result["resolved_pan_y"]), (0, -4, 7, -11))
        document = scene(cameras=[camera(2, shake_amplitude=5)])
        self.assertEqual([(renderer.evaluate_scene_at_tick(document, t)["camera"]["shake_x"],
                           renderer.evaluate_scene_at_tick(document, t)["camera"]["shake_y"]) for t in (2, 3, 4, 5)],
                         [(-5, 0), (0, 5), (5, 0), (0, -5)])

    def test_audio_ties_events_and_bgm_hold(self):
        document = scene()
        document["audio_cues"] = [dict(id="a", tick=1, bgm_cue="assets/a.ogg", sfx_cue=""),
                                  dict(id="b", tick=1, bgm_cue="assets/b.ogg", sfx_cue="assets/hit.wav")]
        self.assertEqual(renderer.evaluate_scene_at_tick(document, 0)["active_bgm"], "")
        at = renderer.evaluate_scene_at_tick(document, 1)
        self.assertEqual(at["active_bgm"], "assets/b.ogg")
        self.assertEqual([cue["id"] for cue in at["audio_cues"]], ["a", "b"])
        later = renderer.evaluate_scene_at_tick(document, 7)
        self.assertEqual(later["active_bgm"], "assets/b.ogg")
        self.assertEqual(later["audio_cues"], [])

    def test_half_open_overlapping_dialogue(self):
        document = scene(dialogues=[dialogue("a", 1, 4), dialogue("b", 3, 5)])
        expected = {0: [], 1: ["a"], 3: ["a", "b"], 4: ["b"], 5: []}
        for tick, identifiers in expected.items():
            self.assertEqual([cue["id"] for cue in renderer.evaluate_scene_at_tick(document, tick)["dialogue"]], identifiers)

    def test_large_ticks_use_exact_integer_arithmetic(self):
        document = scene(duration=1000000000, layers=[layer(keys=[key(0, x=-1000000, easing="linear"), key(999999999, x=1000000)])])
        value = renderer.evaluate_scene_at_tick(document, 500000000)["layers"][0]["value"]["x"]
        self.assertEqual(value, -1000000 + (2000000 * 500000000) // 999999999)

    def test_invalid_ticks_and_owned_snapshots(self):
        document = scene(layers=[layer()], dialogues=[dialogue()])
        before = copy.deepcopy(document)
        for tick in (-1, 8, True, 1.0, "1"):
            with self.assertRaises(renderer.ValidationError):
                renderer.evaluate_scene_at_tick(document, tick)
        result = renderer.evaluate_scene_at_tick(document, 0)
        result["dialogue"][0]["text"]["ar"] = "changed"
        result["layers"][0]["value"]["x"] = 999
        self.assertEqual(document, before)


class LayoutTests(unittest.TestCase):
    def test_native_exact_framed_geometry(self):
        config = renderer.WidescreenLayoutConfig(mode="Widescreen16x9ExpandedPitch")
        layout = renderer.compute_widescreen_layout(640, 360, config)
        self.assertEqual(layout.content, renderer.Rect(0, 0, 640, 360))
        self.assertEqual(layout.cinema.viewport, renderer.Rect(80, 0, 480, 360))
        self.assertEqual(layout.cinema.side_art_left, renderer.Rect(0, 0, 80, 360))
        self.assertEqual(layout.cinema.side_art_right, renderer.Rect(560, 0, 80, 360))
        self.assertEqual(layout.cinema.safe_title, renderer.Rect(128, 36, 384, 288))
        self.assertEqual(layout.cinema.portrait, renderer.Rect(128, 244, 92, 80))
        self.assertEqual(layout.cinema.dialogue, renderer.Rect(223, 244, 289, 80))

    def test_classic_letterbox_and_panoramic_framing(self):
        classic = renderer.compute_widescreen_layout(641, 361)
        self.assertEqual(classic.content, renderer.Rect(80, 0, 480, 360))
        self.assertEqual(classic.cinema.side_art_left, renderer.Rect())
        wide = renderer.compute_widescreen_layout(640, 360, renderer.WidescreenLayoutConfig(
            mode="Widescreen16x9ExpandedPitch", cinema_mode="Panoramic16x9SafeZone"))
        self.assertEqual(wide.cinema.viewport, renderer.Rect(0, 0, 640, 360))
        self.assertEqual(wide.cinema.side_art_right, renderer.Rect())

    def test_rtl_ui_reflection_about_content_without_moving_viewport(self):
        for mode in ("Classic4x3", "Widescreen16x9ExpandedPitch", "Widescreen16x9SideHud"):
            config = renderer.WidescreenLayoutConfig(mode=mode)
            ltr = renderer.compute_widescreen_layout(641, 361, config)
            rtl = renderer.compute_widescreen_layout(641, 361, config, True)
            self.assertEqual(rtl.cinema.viewport, ltr.cinema.viewport)
            self.assertEqual(rtl.cinema.safe_title, ltr.cinema.safe_title)
            for name in ("dialogue", "portrait"):
                self.assertEqual(getattr(rtl.cinema, name), getattr(ltr.cinema, name).mirror(ltr.content))
            self.assertLess(ltr.cinema.portrait.x, ltr.cinema.dialogue.x)
            self.assertLess(rtl.cinema.dialogue.x, rtl.cinema.portrait.x)

    def test_native_config_roundtrip_and_rejections(self):
        config = renderer.WidescreenLayoutConfig()
        self.assertEqual(renderer.parse_widescreen_layout_config_json(json.dumps(asdict(config))), config)
        for name in asdict(config):
            bad = asdict(config)
            del bad[name]
            with self.subTest(missing=name), self.assertRaises(renderer.ValidationError):
                renderer.parse_widescreen_layout_config_json(json.dumps(bad))
        invalid = [replace(config, mode="16:9"), replace(config, cinema_mode="unknown"),
                   replace(config, safe_action_permille=120, safe_title_permille=100),
                   replace(config, margin_permille=81), replace(config, gap_permille=-1),
                   replace(config, dialogue_permille=True), replace(config, portrait_permille=401),
                   replace(config, format_version=2)]
        for value in invalid:
            with self.assertRaises(renderer.ValidationError):
                renderer.validate_widescreen_layout_config(value)

    def test_small_or_invalid_window_rejected(self):
        for w, h in ((0, 100), (100, -1), (32769, 100), (15, 12), (True, 100)):
            with self.assertRaises(renderer.ValidationError):
                renderer.compute_widescreen_layout(w, h)
        with self.assertRaises(renderer.ValidationError):
            renderer.compute_widescreen_layout(63, 36, renderer.WidescreenLayoutConfig(mode="Widescreen16x9SideHud"))

    def test_empty_invalid_config_is_not_a_silent_default(self):
        with self.assertRaises(renderer.ValidationError):
            renderer.compute_widescreen_layout(320, 240, {})


class PNGTests(unittest.TestCase):
    def test_canonical_png_raw_scanlines_roundtrip_and_determinism(self):
        pixels = bytes(RED + GREEN + BLUE + WHITE)
        image = renderer.ImageRGBA(2, 2, pixels)
        encoded = image.to_png()
        self.assertEqual(encoded, image.to_png())
        self.assertEqual(renderer.decode_png(encoded), image)
        offset, idat, kinds = 8, bytearray(), []
        while offset < len(encoded):
            size = struct.unpack_from(">I", encoded, offset)[0]
            kind = encoded[offset + 4:offset + 8]
            kinds.append(kind)
            if kind == b"IDAT":
                idat.extend(encoded[offset + 8:offset + 8 + size])
            offset += size + 12
        self.assertEqual(kinds, [b"IHDR", b"IDAT", b"IEND"])
        self.assertEqual(zlib.decompress(idat), b"\0" + pixels[:8] + b"\0" + pixels[8:])

    def test_encoder_multiple_deflate_blocks(self):
        image = renderer.ImageRGBA(200, 100, bytes(RED) * 20000)
        encoded = image.to_png()
        self.assertEqual(renderer.decode_png(encoded), image)
        self.assertEqual(encoded, renderer.encode_png(image))

    def test_all_five_png_filters(self):
        rows = [bytes((20 + i * 13 + y * 7) % 256 for i in range(12)) for y in range(5)]
        raw = bytearray()
        previous = bytes(12)
        for method, row in enumerate(rows):
            filtered = bytearray()
            for index, value in enumerate(row):
                left = row[index - 4] if index >= 4 else 0
                up = previous[index]
                corner = previous[index - 4] if index >= 4 else 0
                prediction = left + up - corner
                paeth = min((left, up, corner), key=lambda candidate: abs(prediction - candidate))
                predictor = (0, left, up, (left + up) // 2, paeth)[method]
                filtered.append((value - predictor) % 256)
            raw.extend(bytes([method]) + filtered)
            previous = row
        decoded = renderer.decode_png(fixture_png(3, 5, raw))
        self.assertEqual(decoded.pixels, b"".join(rows))

    def test_palette_and_subbyte_grayscale(self):
        data = fixture_png(2, 1, b"\0\x40", color=3, depth=1,
                           palette=bytes((255, 0, 0, 0, 255, 0)), transparency=b"\xff\x40")
        self.assertEqual(renderer.decode_png(data).pixels, bytes(RED + (0, 255, 0, 64)))
        for depth, sample in ((1, 0b01000000), (2, 0b00110000), (4, 0x0F)):
            data = fixture_png(2, 1, bytes((0, sample)), color=0, depth=depth)
            self.assertEqual(renderer.decode_png(data).pixels, bytes((0, 0, 0, 255, 255, 255, 255, 255)))

    def test_rgb_grayscale_alpha_16bit_and_transparency(self):
        cases = [
            (fixture_png(1, 1, b"\0\x80", color=0), (128, 128, 128, 255)),
            (fixture_png(1, 1, b"\0\x80\x40", color=4), (128, 128, 128, 64)),
            (fixture_png(1, 1, b"\0\xff\0\0", color=2), RED),
            (fixture_png(1, 1, b"\0\xff\xff", color=0, depth=16), WHITE),
            (fixture_png(1, 1, b"\0\xff\xff\0\0\0\0", color=2, depth=16), RED),
            (fixture_png(1, 1, b"\0\x80", color=0, transparency=b"\0\x80"), (128, 128, 128, 0)),
            (fixture_png(1, 1, b"\0\xff\0\0", color=2, transparency=b"\0\xff\0\0\0\0"), (255, 0, 0, 0)),
        ]
        for data, expected in cases:
            with self.subTest(expected=expected):
                self.assertEqual(renderer.decode_png(data).pixel(0, 0), expected)

    def test_corrupt_and_hostile_png_rejected(self):
        valid = rgba_png(1, 1, bytes(RED))
        corrupt = bytearray(valid)
        corrupt[-1] ^= 1
        oversized = renderer.PNG_SIGNATURE + chunk(b"IHDR", struct.pack(">IIBBBBB", 32768, 32768, 8, 6, 0, 0, 0))
        invalid = [b"", bytes(corrupt), valid[:-1], valid + b"junk", oversized,
                   fixture_png(1, 1, b"\x05" + bytes(RED)), fixture_png(1, 1, b"\0" + bytes(RED) * 100),
                   fixture_png(1, 1, b"\0", color=3), fixture_png(1, 1, b"\0\xff", color=3, palette=b"\xff\0\0"),
                   fixture_png(1, 1, b"\0" + bytes(RED), transparency=b"\0")]
        for data in invalid:
            with self.subTest(size=len(data)), self.assertRaises(renderer.ValidationError):
                renderer.decode_png(data)

    def test_png_chunk_order_and_grayscale_palette_rejected(self):
        header = chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 3, 0, 0, 0))
        invalid = renderer.PNG_SIGNATURE + header + chunk(b"tRNS", b"\xff") + chunk(b"PLTE", b"\xff\0\0")
        invalid += chunk(b"IDAT", zlib.compress(b"\0\0")) + chunk(b"IEND", b"")
        for data in (invalid, fixture_png(1, 1, b"\0\0", color=0, palette=b"\xff\0\0")):
            with self.assertRaises(renderer.ValidationError):
                renderer.decode_png(data)

    def test_png_reader_and_writer_never_import_pillow(self):
        original = __import__
        def import_guard(name, *args, **kwargs):
            if name == "PIL" or name.startswith("PIL."):
                raise AssertionError("Pillow imported in PNG-only path")
            return original(name, *args, **kwargs)
        with mock.patch("builtins.__import__", side_effect=import_guard):
            image = renderer._decode_image(rgba_png(1, 1, bytes(RED)), True)
            self.assertEqual(renderer.decode_png(image.to_png()).pixel(0, 0), RED)

    def test_explicit_pure_python_rejects_other_formats_and_interlace(self):
        for data in (b"GIF89a", fixture_png(1, 1, b"\0" + bytes(RED), interlace=1)):
            with self.assertRaises(renderer.ValidationError):
                renderer._decode_image(data, False)


class AssetTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="classic-scene-test-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        (self.root / "assets").mkdir()
        for name, color in (("red", RED), ("green", GREEN), ("blue", BLUE), ("white", WHITE)):
            self.write_asset(name, 2, 2, bytes(color) * 4)
        self.write_asset("sprite", 2, 2, bytes(RED + GREEN + BLUE + WHITE))

    def write_asset(self, name, width, height, pixels):
        path = self.root / "assets" / (name + ".png")
        path.write_bytes(rgba_png(width, height, pixels))
        return path

    def make_renderer(self, document=None, **kwargs):
        return renderer.SceneRenderer(document or scene(layers=[layer()]), width=kwargs.pop("width", 320),
                                      height=kwargs.pop("height", 240), asset_root=self.root,
                                      allow_pillow=kwargs.pop("allow_pillow", False), **kwargs)


class RenderingTests(AssetTests):
    def test_exact_world_position_and_pixels(self):
        frame = self.make_renderer().render_frame(0)
        for x, y, expected in ((10, 20, RED), (11, 20, GREEN), (10, 21, BLUE), (11, 21, WHITE), (9, 20, BACKGROUND)):
            self.assertEqual(frame.pixel(x, y), expected)

    def test_scale_nearest_neighbor_and_flip(self):
        document = scene(layers=[layer(keys=[key(x=10, y=20, scale_bp=20000, flip_x=True, flip_y=True)])])
        frame = self.make_renderer(document).render_frame(0)
        self.assertEqual(frame.pixel(10, 20), WHITE)
        self.assertEqual(frame.pixel(11, 21), WHITE)
        self.assertEqual(frame.pixel(13, 20), BLUE)
        self.assertEqual(frame.pixel(10, 23), GREEN)
        self.assertEqual(frame.pixel(13, 23), RED)

    def test_painter_order_opacity_and_transparency(self):
        self.write_asset("alpha", 1, 1, bytes((0, 255, 0, 128)))
        document = scene(layers=[layer("base", "assets/red.png"), layer("top", "assets/alpha.png")])
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(10, 20), (127, 128, 0, 255))
        document["layers"][1] = layer("top", "assets/green.png", [key(x=10, y=20, opacity_bp=5000)])
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(10, 20), (127, 128, 0, 255))
        document["layers"].reverse()
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(10, 20), RED)
        self.write_asset("transparent", 2, 2, bytes((20, 90, 120, 0)) * 4)
        document["layers"].append(layer("invisible", "assets/transparent.png"))
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(10, 20), RED)

    def test_hidden_layers_need_no_assets(self):
        document = scene(layers=[layer(path="assets/missing.png", keys=[key(3)]),
                                 layer("zero", "assets/missing.png", [key(opacity_bp=0)])])
        engine = self.make_renderer(document)
        self.assertEqual(engine.render_frame(0).pixel(0, 0), BACKGROUND)
        with self.assertRaises(renderer.ValidationError):
            engine.render_frame(3)

    def test_camera_pan_zoom_and_negative_coordinates(self):
        document = scene(layers=[layer(keys=[key(x=160, y=120)])], cameras=[camera(pan_x=5, pan_y=3)])
        frame = self.make_renderer(document).render_frame(0)
        self.assertEqual(frame.pixel(155, 117), RED)
        document["camera_track"] = [camera(zoom_bp=20000)]
        frame = self.make_renderer(document).render_frame(0)
        self.assertEqual(frame.pixel(160, 120), RED)
        self.assertEqual(frame.pixel(163, 123), WHITE)
        document = scene(layers=[layer(keys=[key(x=-1, y=-1)])])
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(0, 0), WHITE)

    def test_keyframe_motion_visible_in_pixels(self):
        document = scene(layers=[layer(keys=[key(0, x=10, y=20, easing="linear"), key(4, x=18, y=24)])])
        frame = self.make_renderer(document).render_frame(2)
        self.assertEqual(frame.pixel(14, 22), RED)
        self.assertEqual(frame.pixel(10, 20), BACKGROUND)

    def test_camera_shake_pixels_all_four_phases_and_random_access(self):
        document = scene(layers=[layer(keys=[key(x=100, y=100)])], cameras=[camera(shake_amplitude=2)])
        engine = self.make_renderer(document)
        expected = {0: (98, 100), 1: (100, 102), 2: (102, 100), 3: (100, 98)}
        for tick in (3, 0, 2, 1, 0):
            self.assertEqual(engine.render_frame(tick).pixel(*expected[tick]), RED)
        self.assertEqual(engine.evaluate(0)["camera"]["value"]["pan_x"], 0)

    def test_flash_pixels_screen_space_ui_and_viewport_clipping(self):
        document = scene(cameras=[camera(flash_alpha=5000)])
        frame = self.make_renderer(document).render_frame(0)
        self.assertEqual(frame.pixel(0, 0), (132, 134, 138, 255))
        config = renderer.WidescreenLayoutConfig(mode="Widescreen16x9ExpandedPitch")
        document = scene(cameras=[camera(flash_alpha=10000)], dialogues=[dialogue()])
        engine = self.make_renderer(document, layout_config=config, width=640, height=360)
        frame = engine.render_frame(0)
        self.assertEqual(frame.pixel(100, 10), WHITE)
        self.assertEqual(frame.pixel(0, 10), (18, 22, 36, 255))
        box = engine.layout.cinema.dialogue
        self.assertEqual(frame.pixel(box.x, box.y), (218, 226, 242, 255))

    def test_wide_exposes_horizontal_scenery_without_stretching(self):
        document = scene(layers=[layer("edge", "assets/red.png", [key(x=-30, y=80)]),
                                 layer("center", "assets/green.png", [key(x=160, y=120)])])
        classic = self.make_renderer(document, width=640, height=360)
        wide = self.make_renderer(document, width=640, height=360, layout_config=renderer.WidescreenLayoutConfig(
            mode="Widescreen16x9ExpandedPitch", cinema_mode="Panoramic16x9SafeZone"))
        cf, wf = classic.render_frame(0), wide.render_frame(0)
        self.assertEqual(cf.pixel(35, 120), (0, 0, 0, 255))
        self.assertEqual(wf.pixel(35, 120), RED)
        for image in (cf, wf):
            self.assertEqual(image.pixel(320, 180), GREEN)
            self.assertEqual(image.pixel(322, 182), GREEN)
            self.assertEqual(image.pixel(323, 180), BACKGROUND)

    def test_rtl_dialogue_box_placement_and_world_not_mirrored(self):
        document = scene(layers=[layer()], dialogues=[dialogue()])
        ltr = self.make_renderer(document)
        rtl = self.make_renderer(document, is_rtl=True, language="ar")
        lf, rf = ltr.render_frame(0), rtl.render_frame(0)
        self.assertEqual(lf.pixel(10, 20), RED)
        self.assertEqual(rf.pixel(10, 20), RED)
        box = rtl.layout.cinema.dialogue
        self.assertEqual(rf.pixel(box.x, box.y), (218, 226, 242, 255))
        self.assertNotEqual(lf.pixel(box.x, box.y), rf.pixel(box.x, box.y))
        self.assertEqual(rtl.evaluate(0)["dialogue"][0]["text"]["ar"], "هيا 12")
        visual = "".join(renderer._visual_clusters("هيا 12 ABC", True))
        self.assertIn("12", visual)
        self.assertIn("ABC", visual)

    def test_dialogue_does_not_shake_and_half_open_end(self):
        document = scene(cameras=[camera(shake_amplitude=4)], dialogues=[dialogue()])
        engine = self.make_renderer(document)
        rect = engine.layout.cinema.dialogue
        first, second = engine.render_frame(0), engine.render_frame(1)
        for y in range(rect.y, rect.bottom):
            a = (y * first.width + rect.x) * 4
            b = a + rect.width * 4
            self.assertEqual(first.pixels[a:b], second.pixels[a:b])
        self.assertEqual(engine.render_frame(4).pixel(rect.x, rect.y), BACKGROUND)

    def test_all_layer_kinds_render_in_document_order(self):
        document = scene(layers=[layer(str(i), "assets/red.png", kind=kind) for i, kind in enumerate(sorted(renderer.KINDS))])
        document["layers"][-1]["asset_path"] = "assets/blue.png"
        self.assertEqual(self.make_renderer(document).render_frame(0).pixel(10, 20), BLUE)

    def test_deterministic_bytes_across_order_instances_and_input_mutation(self):
        document = scene(layers=[layer()], cameras=[camera(shake_amplitude=2)], dialogues=[dialogue()])
        before = copy.deepcopy(document)
        engine = self.make_renderer(document)
        expected = engine.render_png(1)
        for tick in (6, 0, 7, 3, 1):
            engine.render_png(tick)
        self.assertEqual(engine.render_png(1), expected)
        self.assertEqual(self.make_renderer(before).render_png(1), expected)
        self.assertEqual(hashlib.sha256(engine.render_png(1)).digest(), hashlib.sha256(expected).digest())
        document["layers"][0]["keyframes"][0]["x"] = 100
        self.assertEqual(engine.render_png(1), expected)
        snapshot = engine.evaluate(1)
        snapshot["dialogue"][0]["text"]["en"] = "changed"
        self.assertEqual(engine.render_png(1), expected)

    def test_contact_sheet_exact_cells_padding_labels_and_determinism(self):
        document = scene(layers=[layer(keys=[key(x=10, y=20), key(1, x=20, y=20)])])
        engine = self.make_renderer(document)
        sheet = engine.render_contact_sheet([0, 1], columns=2, padding=1, labels=False)
        self.assertEqual((sheet.width, sheet.height), (643, 242))
        self.assertEqual(sheet.pixel(11, 21), RED)
        self.assertEqual(sheet.pixel(342, 21), RED)
        self.assertEqual(sheet.pixel(0, 0), (24, 28, 36, 255))
        self.assertEqual(sheet.to_png(), engine.render_contact_sheet([0, 1], columns=2, padding=1, labels=False).to_png())
        labeled = engine.render_contact_sheet([0, 1, 2], columns=2, padding=1)
        self.assertEqual((labeled.width, labeled.height), (643, 503))
        self.assertNotEqual(labeled.pixel(1, 242), (24, 28, 36, 255))

    def test_missing_assets_require_explicit_deterministic_placeholders(self):
        document = scene(layers=[layer(path="assets/missing.png")])
        with self.assertRaises(renderer.ValidationError):
            self.make_renderer(document).render_png(0)
        a = self.make_renderer(document, placeholders=True).render_png(0)
        b = self.make_renderer(document, placeholders=True).render_png(0)
        self.assertEqual(a, b)

    def test_asset_root_containment_even_for_cache_hits(self):
        engine = self.make_renderer()
        engine.render_frame(0)
        with mock.patch.object(Path, "resolve", return_value=self.root.parent / "escaped.png"):
            with self.assertRaisesRegex(renderer.ValidationError, "escapes root"):
                engine.render_frame(0)

    def test_asset_cache_budget_rejects_before_export(self):
        document = scene(layers=[layer("one", "assets/red.png"), layer("two", "assets/green.png")])
        output = self.root / "no-cache-export"
        with mock.patch.object(renderer, "MAX_CACHED_PIXELS", 7):
            with self.assertRaisesRegex(renderer.ValidationError, "cache exceeds"):
                self.make_renderer(document).export_frames(output, 0, 1)
        self.assertFalse(output.exists())

    def test_visual_catalog_audio_path_rejected_even_with_placeholders(self):
        document = scene(layers=[layer("character:7:cinema:face")])
        value = catalog(cinema_layers={"face": "assets/audio.ogg"})
        with self.assertRaisesRegex(renderer.ValidationError, "not an image"):
            self.make_renderer(document, catalog=value, placeholders=True).render_frame(0)

    def test_render_and_sheet_resource_and_option_rejections(self):
        for options in (dict(width=32768, height=32768), dict(language="xx"), dict(is_rtl=1),
                        dict(frame_size=(0, 2)), dict(font_path="missing.ttf"), dict(sprite_sheets=[])):
            with self.subTest(options=options), self.assertRaises(renderer.ValidationError):
                self.make_renderer(**options)
        engine = self.make_renderer()
        for ticks, options in (([], {}), ([8], {}), ([0], {"columns": 0}), ([0], {"padding": -1}),
                               ([0], {"labels": 1}), (range(8), {"padding": 1024, "columns": 1})):
            with self.subTest(ticks=str(ticks), options=options), self.assertRaises(renderer.ValidationError):
                engine.render_contact_sheet(ticks, **options)


class CatalogRenderingTests(AssetTests):
    def test_catalog_clip_binding_dwell_loop_and_nonloop_hold(self):
        document = scene(layers=[layer("character:7:field:run", keys=[key(1, x=10, y=20)])])
        engine = self.make_renderer(document, catalog=catalog())
        self.assertEqual([engine.render_frame(t).pixel(10, 20) for t in range(1, 7)], [RED, RED, GREEN, GREEN, RED, RED])
        value = catalog()
        value["characters"][0]["field_clips"]["run"]["loop"] = False
        engine = self.make_renderer(document, catalog=value)
        self.assertEqual(engine.render_frame(7).pixel(10, 20), GREEN)

    def test_catalog_portrait_neutral_and_cinema_layer_overrides(self):
        for identifier, expected in (("character:7:portrait:shouting", BLUE), ("character:7:cinema:face", GREEN)):
            with self.subTest(identifier=identifier):
                document = scene(layers=[layer(identifier)])
                self.assertEqual(self.make_renderer(document, catalog=catalog()).render_frame(0).pixel(10, 20), expected)
        value = catalog(portraits={"shouting": "assets/red.png", "neutral": "assets/blue.png"})
        document = scene(layers=[layer("character:7:portrait:shouting")])
        self.assertEqual(self.make_renderer(document, catalog=value).render_frame(0).pixel(10, 20), RED)

    def test_missing_profile_or_slot_inherits_authored_asset(self):
        for identifier in ("character:8:field:run", "character:7:field:idle", "character:7:cinema:absent"):
            document = scene(layers=[layer(identifier, "assets/green.png")])
            self.assertEqual(self.make_renderer(document, catalog=catalog()).render_frame(0).pixel(10, 20), GREEN)

    def test_catalog_is_owned_and_order_independent(self):
        document = scene(layers=[layer("character:7:field:run")])
        value = catalog()
        value["characters"].append({"id": 8})
        engine = self.make_renderer(document, catalog=value)
        expected = engine.render_png(2)
        value["characters"].reverse()
        self.assertEqual(self.make_renderer(document, catalog=value).render_png(2), expected)
        value["characters"][1]["field_clips"]["run"]["frames"][1] = "assets/blue.png"
        self.assertEqual(engine.render_png(2), expected)

    def test_sprite_sheet_row_major_frames_flip_and_bounds(self):
        document = scene(layers=[layer(keys=[key(x=10, y=20, frame_index=2)])])
        engine = self.make_renderer(document, frame_size=(1, 1))
        self.assertEqual(engine.render_frame(0).pixel(10, 20), BLUE)
        document["layers"][0]["keyframes"][0]["frame_index"] = 1
        self.assertEqual(self.make_renderer(document, sprite_sheets={"assets/sprite.png": (1, 1)}).render_frame(0).pixel(10, 20), GREEN)
        for frame_index, size in ((1, None), (4, (1, 1)), (0, (3, 1))):
            document["layers"][0]["keyframes"][0]["frame_index"] = frame_index
            with self.assertRaises(renderer.ValidationError):
                self.make_renderer(document, frame_size=size).render_frame(0)


class ExportAndCLITests(AssetTests):
    def test_export_half_open_range_names_bytes_and_sheet(self):
        engine = self.make_renderer()
        output, sheet = self.root / "frames", self.root / "contact.png"
        paths = engine.export_frames(output, 1, 7, 2, contact_sheet=sheet, columns=2, padding=1, labels=False)
        self.assertEqual([p.name for p in paths], ["frame_0000000001.png", "frame_0000000003.png", "frame_0000000005.png"])
        for path, tick in zip(paths, (1, 3, 5)):
            self.assertEqual(path.read_bytes(), engine.render_png(tick))
        self.assertEqual(sheet.read_bytes(), engine.render_contact_sheet([1, 3, 5], columns=2, padding=1, labels=False).to_png())
        before = [p.read_bytes() for p in paths]
        engine.export_frames(output, 1, 7, 2)
        self.assertEqual(before, [p.read_bytes() for p in paths])
        self.assertFalse(list(output.glob(".scene-*.tmp")))

    def test_export_preflights_later_invalid_frames_before_writing(self):
        document = scene(layers=[layer(keys=[key(), key(3, frame_index=99)])])
        engine = self.make_renderer(document, frame_size=(1, 1))
        output = self.root / "must-not-exist"
        with self.assertRaises(renderer.ValidationError):
            engine.export_frames(output, 0, 4)
        self.assertFalse(output.exists())

    def test_export_refuses_to_overwrite_an_input_asset(self):
        path = self.root / "assets" / "frame_0000000000.png"
        original = rgba_png(1, 1, bytes(RED))
        path.write_bytes(original)
        engine = self.make_renderer(scene(layers=[layer(path="assets/frame_0000000000.png")]))
        with self.assertRaises(renderer.ValidationError):
            engine.export_frames(path.parent, 0, 1)
        self.assertEqual(path.read_bytes(), original)

    def test_atomic_write_failure_preserves_destination_and_removes_temporary(self):
        path = self.root / "existing.png"
        path.write_bytes(b"preserved")
        with mock.patch.object(renderer.os, "replace", side_effect=OSError("simulated failure")):
            with self.assertRaises(OSError):
                renderer._atomic_write(path, b"replacement")
        self.assertEqual(path.read_bytes(), b"preserved")
        self.assertFalse(list(self.root.glob(".scene-*.tmp")))

    def test_invalid_ranges_and_output_collision(self):
        engine = self.make_renderer()
        for start, end, step in ((-1, 3, 1), (0, 9, 1), (3, 3, 1), (0, 3, 0), (0, 3, -1), (True, 4, 1)):
            with self.assertRaises(renderer.ValidationError):
                engine.ticks(start, end, step)
        huge = self.make_renderer(scene(duration=1000000000))
        with self.assertRaises(renderer.ValidationError):
            huge.ticks()
        output = self.root / "frames"
        with self.assertRaises(renderer.ValidationError):
            engine.export_frames(output, 0, 1, contact_sheet=output / "frame_0000000000.png")
        self.assertFalse(output.exists())

    def cli(self, *arguments, seed="1"):
        environment = dict(os.environ, PYTHONHASHSEED=seed, PYTHONDONTWRITEBYTECODE="1")
        return subprocess.run([sys.executable, "-B", "-S", str(Path(renderer.__file__).resolve()), *map(str, arguments)],
                              cwd=self.root, env=environment, capture_output=True, timeout=30)

    def write_scene(self, document=None):
        path = self.root / "scene with spaces.json"
        path.write_text(json.dumps(document or scene(layers=[layer()])), encoding="utf-8")
        return path

    def test_cli_byte_identical_across_processes_hash_seeds_and_no_site_packages(self):
        source = self.write_scene(scene(layers=[layer()], cameras=[camera(shake_amplitude=1)], dialogues=[dialogue()]))
        for run, seed in (("one", "1"), ("two", "999")):
            result = self.cli(source, "--output-dir", self.root / run, "--contact-sheet", self.root / (run + ".png"),
                              "--start", 0, "--end", 4, "--step", 2, "--size", "160x120", "--pure-python", seed=seed)
            self.assertEqual(result.returncode, 0, result.stderr.decode("utf-8", "replace"))
            self.assertIn(b"Rendered 2 tick(s)", result.stdout)
        files = sorted((self.root / "one").iterdir())
        self.assertEqual(len(files), 2)
        for path in files:
            self.assertEqual(path.read_bytes(), (self.root / "two" / path.name).read_bytes())
        self.assertEqual((self.root / "one.png").read_bytes(), (self.root / "two.png").read_bytes())

    def test_cli_native_catalog_layout_rtl_and_sheet_only(self):
        source = self.write_scene(scene(layers=[layer("character:7:field:run")], dialogues=[dialogue()]))
        catalog_path, layout_path = self.root / "catalog.json", self.root / "layout.json"
        catalog_path.write_text(json.dumps(catalog()), encoding="utf-8")
        layout_path.write_text(json.dumps(asdict(renderer.WidescreenLayoutConfig(mode="Widescreen16x9SideHud"))), encoding="utf-8")
        result = self.cli(source, "--catalog", catalog_path, "--layout", layout_path, "--framing", "panoramic",
                          "--direction", "rtl", "--language", "ar", "--contact-sheet", self.root / "sheet.png",
                          "--sheet-only", "--start", 1, "--end", 4, "--step", 2, "--size", "160x90", "--no-labels")
        self.assertEqual(result.returncode, 0, result.stderr.decode("utf-8", "replace"))
        image = renderer.decode_png((self.root / "sheet.png").read_bytes())
        self.assertEqual((image.width, image.height), (332, 98))
        self.assertFalse(list(self.root.glob("frame_*.png")))

    def test_cli_malformed_input_or_options_reject_without_exports(self):
        source = self.write_scene()
        output = self.root / "no-output"
        for extra in (("--end", "99"), ("--step", "0"), ("--size", "0x120"), ("--columns", "0", "--contact-sheet", self.root / "bad.png")):
            result = self.cli(source, "--output-dir", output, *extra)
            self.assertEqual(result.returncode, 2)
            self.assertFalse(output.exists())
        source.write_text('{"format_version":1,"format_version":1}', encoding="utf-8")
        result = self.cli(source, "--output-dir", output)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"duplicate JSON field", result.stderr)
        self.assertFalse(output.exists())

    def test_cli_sheet_cannot_overwrite_scene_json(self):
        source = self.write_scene()
        original = source.read_bytes()
        result = self.cli(source, "--sheet-only", "--contact-sheet", source, "--end", 1)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b"overwrite an input", result.stderr)
        self.assertEqual(source.read_bytes(), original)

    def test_cli_help(self):
        result = self.cli("--help")
        self.assertEqual(result.returncode, 0)
        self.assertIn(b"--contact-sheet", result.stdout)


class OptionalPillowTests(AssetTests):
    def test_optional_bmp_reader_or_clear_missing_dependency(self):
        # An independent 1x1, 24-bit BMP, with BGR red and four-byte row alignment.
        data = (b"BM" + struct.pack("<IHHI", 58, 0, 0, 54)
                + struct.pack("<IiiHHIIiiII", 40, 1, 1, 1, 24, 0, 4, 0, 0, 0, 0)
                + b"\0\0\xff\0")
        try:
            from PIL import Image
        except ImportError:
            with self.assertRaisesRegex(renderer.ValidationError, "Pillow unavailable"):
                renderer._decode_image(data, True)
        else:
            self.assertIsNotNone(Image)
            self.assertEqual(renderer._decode_image(data, True).pixel(0, 0), RED)
        with self.assertRaises(renderer.ValidationError):
            renderer._decode_image(data, False)

    def test_optional_font_rendering_and_arabic_raqm_requirement(self):
        document = scene(dialogues=[dialogue()])
        try:
            from PIL import ImageFont, features
        except ImportError:
            with self.assertRaisesRegex(renderer.ValidationError, "Pillow font"):
                self.make_renderer(document, allow_pillow=True, font_path="missing.ttf")
            return
        paths = (Path("C:/Windows/Fonts/arial.ttf"), Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"))
        font = next((path for path in paths if path.is_file()), None)
        if font is None:
            # There is deliberately no host-font discovery dependency.
            with self.assertRaises(renderer.ValidationError):
                self.make_renderer(document, allow_pillow=True, font_path="missing.ttf")
            return
        engine = self.make_renderer(document, allow_pillow=True, font_path=font)
        self.assertEqual(engine.render_png(0), engine.render_png(0))
        self.assertNotEqual(engine.render_png(0), self.make_renderer(document).render_png(0))
        with mock.patch.object(features, "check_feature", return_value=False):
            with self.assertRaisesRegex(renderer.ValidationError, "requires Pillow with RAQM"):
                self.make_renderer(document, allow_pillow=True, font_path=font, language="ar")
        if features.check_feature("raqm"):
            arabic = self.make_renderer(document, allow_pillow=True, font_path=font, language="ar", is_rtl=True)
            self.assertEqual(arabic.render_png(0), arabic.render_png(0))

    def test_corrupt_png_never_falls_back_to_permissive_pillow(self):
        data = bytearray(rgba_png(1, 1, bytes(RED)))
        data[-1] ^= 1
        try:
            from PIL import Image
        except ImportError:
            with self.assertRaisesRegex(renderer.ValidationError, "CRC"):
                renderer._decode_image(bytes(data), True)
        else:
            with mock.patch.object(Image, "open", side_effect=AssertionError("unexpected Pillow fallback")):
                with self.assertRaisesRegex(renderer.ValidationError, "CRC"):
                    renderer._decode_image(bytes(data), True)

    def test_character_portrait_thumbnail_palette_swap_and_scene_thumbnail(self):
        base_profile = {
            "id": 32,
            "names": {"en": "Misugi", "ar": "مازن", "ja": "三杉"},
            "kit_palette": {"jersey": 0x1E6BD6FF, "trim": 0xFFFFFFFF},
            "portraits": {},
        }
        png_neutral = renderer.render_character_thumbnail_png(base_profile, expression="neutral", size=64, allow_pillow=False)
        png_neutral_2 = renderer.render_character_thumbnail_png(base_profile, expression="neutral", size=64, allow_pillow=False)
        self.assertEqual(png_neutral, png_neutral_2)
        decoded = renderer.decode_png(png_neutral)
        self.assertEqual((decoded.width, decoded.height), (64, 64))

        png_shouting = renderer.render_character_thumbnail_png(base_profile, expression="shouting", size=64, allow_pillow=False)
        self.assertNotEqual(png_neutral, png_shouting)

        crimson_profile = dict(base_profile, kit_palette={"jersey": 0x9E2A2BFF, "trim": 0xFFF3B0FF})
        png_crimson = renderer.render_character_thumbnail_png(crimson_profile, expression="neutral", size=64, allow_pillow=False)
        self.assertNotEqual(png_neutral, png_crimson)

        swapped = renderer.apply_palette_swap(decoded, {"jersey": 0x1E6BD6FF}, {"jersey": 0x2D6A4FFF})
        self.assertNotEqual(swapped.pixels, decoded.pixels)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "assets").mkdir()
            (root / "assets/sprite.png").write_bytes(rgba_png(2, 2, bytes(RED * 4)))
            file_profile = dict(base_profile, portraits={"neutral": "assets/sprite.png"})
            from_file = renderer.render_character_thumbnail_png(
                file_profile, root, expression="neutral", size=48,
                palette_override={"jersey": 0x1E6BD6FF}, allow_pillow=False,
            )
            self.assertEqual(renderer.decode_png(from_file).width, 48)
            scene_png = renderer.render_scene_thumbnail_png(
                scene(layers=[layer()], dialogues=[dialogue()]), root, tick=0, width=160, height=120, language="ar"
            )
            scene_img = renderer.decode_png(scene_png)
            self.assertEqual((scene_img.width, scene_img.height), (160, 120))

    def test_shader_presets_preview_filter_and_thumbnail_integration(self):
        base = renderer.ImageRGBA(6, 4, bytes([128, 128, 128, 255] * 24))
        crisp = renderer.apply_shader_preview_rgba(base, "crisp_pixel")
        self.assertEqual(crisp.pixels, base.pixels)

        crt = renderer.apply_shader_preview_rgba(base, "crt_scanlines")
        self.assertNotEqual(crt.pixels, base.pixels)
        # Odd scanline rows (y=1) must be dimmer than even rows (y=0).
        self.assertLess(crt.pixel(0, 1)[0], crt.pixel(0, 0)[0])

        ntsc = renderer.apply_shader_preview_rgba(base, "ntsc_warm")
        self.assertGreater(ntsc.pixel(0, 0)[0], ntsc.pixel(0, 0)[2])

        lcd = renderer.apply_shader_preview_rgba(base, "lcd_handheld")
        self.assertGreater(lcd.pixel(0, 0)[1], lcd.pixel(0, 0)[0])

        with self.assertRaises(renderer.ValidationError):
            renderer.normalize_shader_preset("unknown_shader")

        profile = {"id": 1, "names": {"en": "Tsubasa"}, "kit_palette": {}, "portraits": {}}
        png_crisp = renderer.render_character_thumbnail_png(
            profile, expression="neutral", size=32, allow_pillow=False, shader_preset="crisp_pixel"
        )
        png_ntsc = renderer.render_character_thumbnail_png(
            profile, expression="neutral", size=32, allow_pillow=False, shader_preset="ntsc_warm"
        )
        self.assertNotEqual(png_crisp, png_ntsc)

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "assets").mkdir()
            (root / "assets/red.png").write_bytes(rgba_png(2, 2, bytes(RED * 4)))
            scene_crisp = renderer.render_scene_thumbnail_png(
                scene(layers=[layer()], dialogues=[dialogue()]), root, width=64, height=48, shader_preset="crisp_pixel"
            )
            scene_crt = renderer.render_scene_thumbnail_png(
                scene(layers=[layer()], dialogues=[dialogue()]), root, width=64, height=48, shader_preset="crt_aperture_grille"
            )
            self.assertNotEqual(scene_crisp, scene_crt)

    def test_scene_thumbnail_scrubber_ticks_and_shader_presets_deterministic(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "assets").mkdir()
            (root / "assets/red.png").write_bytes(rgba_png(8, 8, bytes(RED * 64)))
            doc = scene(
                duration=20,
                layers=[layer(keys=[key(0, x=0, y=20, easing="linear"), key(10, x=80, y=20, easing="linear")])],
                dialogues=[dialogue(start=0, end=20)],
            )
            frame0 = renderer.render_scene_thumbnail_png(doc, root, tick=0, width=160, height=120, shader_preset="crisp_pixel")
            frame10 = renderer.render_scene_thumbnail_png(doc, root, tick=10, width=160, height=120, shader_preset="crisp_pixel")
            self.assertNotEqual(frame0, frame10)
            frame10_crt = renderer.render_scene_thumbnail_png(
                doc, root, tick=10, width=160, height=120, shader_preset="crt_aperture_grille"
            )
            self.assertNotEqual(frame10, frame10_crt)
            self.assertEqual(
                frame10_crt,
                renderer.render_scene_thumbnail_png(
                    doc, root, tick=10, width=160, height=120, shader_preset="crt_aperture_grille"
                ),
            )

    def test_quantize_rgba_image_and_staged_portrait_thumbnail(self):
        # 8x8 image -> 4x4 quantized to exact 2-color custom palette + transparent pixel.
        pixels = bytearray(8 * 8 * 4)
        for y in range(8):
            for x in range(8):
                off = (y * 8 + x) * 4
                if x < 2 and y < 2:
                    pixels[off:off + 4] = b"\x00\x00\x00\x00"
                elif x < 4:
                    pixels[off:off + 4] = bytes((240, 20, 10, 255))
                else:
                    pixels[off:off + 4] = bytes((10, 20, 240, 255))
        img = renderer.ImageRGBA(8, 8, bytes(pixels))
        qimg, pal = renderer.quantize_rgba_image(img, palette=[0xFF0000FF, 0x0000FFFF], target_size=4)
        self.assertEqual((qimg.width, qimg.height), (4, 4))
        self.assertEqual(pal, [0xFF0000FF, 0x0000FFFF])
        self.assertEqual(qimg.pixel(0, 0), (0, 0, 0, 0))
        self.assertEqual(qimg.pixel(1, 0), (255, 0, 0, 255))
        self.assertEqual(qimg.pixel(3, 3), (0, 0, 255, 255))

        staged_png = qimg.to_png()
        profile = {"id": 1, "names": {"en": "Tsubasa"}, "kit_palette": {}, "portraits": {"neutral": "assets/portraits/hero.png"}}
        thumb_staged = renderer.render_character_thumbnail_png(
            profile, None, expression="neutral", size=32, staged_assets={"assets/portraits/hero.png": staged_png}
        )
        thumb_default = renderer.render_character_thumbnail_png(profile, None, expression="neutral", size=32)
        self.assertNotEqual(thumb_staged, thumb_default)


if __name__ == "__main__":
    suite = unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__])
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    if result.wasSuccessful():
        print(f"100% PASS ({result.testsRun} tests)")
    raise SystemExit(0 if result.wasSuccessful() else 1)
