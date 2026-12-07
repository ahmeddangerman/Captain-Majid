#!/usr/bin/env python3
"""Offline unit tests for tools/resolve_hd2d_look_bridge.py (no ROM / private data needed)."""

from __future__ import annotations

import contextlib
import io
import json
import math
from pathlib import Path
import re
import shutil
import tempfile
import unittest

from tools import resolve_hd2d_look_bridge as bridge
from tools.resolve_hd2d_look_bridge import (
    LookBundleError,
    OutputLocationError,
    ResolveImportError,
)

REPO_ROOT = bridge.REPO_ROOT
ENGINE_CPP = REPO_ROOT / "engine" / "src" / "presentation_ecs.cpp"
ENGINE_HPP = REPO_ROOT / "engine" / "include" / "captain" / "presentation_ecs.hpp"


def run_cli(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = bridge.main(argv)
    return code, out.getvalue(), err.getvalue()


def lookdev_roundtrip(lookdev):
    doc = json.loads(json.dumps(lookdev))
    cdl, hints, name = bridge.split_resolve_document(doc)
    return bridge.resolve_to_bundle(cdl, hints, name=name, strict=True)


class PresetTableTests(unittest.TestCase):
    def test_preset_names_and_camera_labels(self):
        self.assertEqual(list(bridge.LOOK_BUNDLE_PRESET_ORDER), [
            "classic_flat", "tsubasa_hd2d_noon", "tsubasa_hd2d_night_floodlight", "tsubasa_hd2d_rain_derby"])
        self.assertEqual(bridge.preset_bundle("classic_flat")["hd2d_camera_preset"], "classic_flat")
        # Bundle cameras deviate from their nominal camera presets, so the engine labels them custom.
        for name in bridge.LOOK_BUNDLE_PRESET_ORDER[1:]:
            self.assertEqual(bridge.preset_bundle(name)["hd2d_camera_preset"], "custom")

    def test_classic_flat_is_engine_identity(self):
        b = bridge.preset_bundle("classic_flat")
        self.assertEqual(b["hd2d_camera"], {
            "pitch_tilt_deg": 0.0, "fov_deg": 45.0, "camera_height": 180.0, "dof_focal_distance": 180.0,
            "dof_strength": 0.0, "horizon_fog_density": 0.0, "ground_shadow_strength": 0.0,
            "shadow_softness": 0.0, "ambient_contrast": 1.0})
        self.assertEqual(b["dof_bloom"], {"focal_y": 0.5, "focal_band": 1.0, "bloom_threshold": 0.78, "bloom_knee": 0.15})
        self.assertEqual(b["color_grade"]["contrast"], 1.0)
        self.assertEqual(b["sprite_rim"]["intensity"], 0.0)
        for section in bridge.SECTION_ORDER:
            self.assertFalse(bridge.is_section_active(section, b[section]), section)

    def test_noon_preset_exact_values(self):
        b = bridge.preset_bundle("tsubasa_hd2d_noon")
        self.assertEqual(b["hd2d_camera"]["dof_strength"], 0.58)
        self.assertEqual(b["hd2d_camera"]["ambient_contrast"], 1.12)
        self.assertEqual(b["sprite_rim"], {"intensity": 0.55, "thickness_px": 2.0, "r": 1.0, "g": 0.94,
                                           "b": 0.72, "angle_deg": 40.0})
        self.assertEqual(b["color_grade"], {"vignette_strength": 0.14, "shadow_tint_r": 0.92, "shadow_tint_g": 0.98,
                                            "shadow_tint_b": 1.0, "saturation": 1.14, "contrast": 1.08})
        self.assertEqual(b["atmosphere"]["sun_azimuth_deg"], 38.0)

    def test_infer_presets(self):
        for name in bridge.LOOK_BUNDLE_PRESET_ORDER:
            sections = bridge.look_bundle_preset_sections(name)
            self.assertEqual(bridge.infer_look_bundle_preset(sections), name)
        for name in bridge.CAMERA_PRESET_ORDER:
            self.assertEqual(bridge.infer_camera_preset(bridge.camera_preset_values(name)), name)
        cam = bridge.camera_preset_values("hd2d_diorama")
        cam["fov_deg"] = 41.0
        self.assertIsNone(bridge.infer_camera_preset(cam))

    def test_unknown_preset_names(self):
        with self.assertRaises(LookBundleError):
            bridge.preset_bundle("tsubasa_hd2d_sunset")
        with self.assertRaises(LookBundleError):
            bridge.camera_preset_values("hd2d_orbit")


@unittest.skipUnless(ENGINE_CPP.is_file() and ENGINE_HPP.is_file(), "engine sources not present")
class EngineSourceParityTests(unittest.TestCase):
    """Guard against drift between the Python mirror and the C++ preset/bounds tables."""

    @staticmethod
    def _floats(text):
        return tuple(float(m[:-1]) for m in re.findall(r"-?\d+(?:\.\d+)?f", text))

    def test_camera_presets_match_cpp(self):
        src = ENGINE_CPP.read_text(encoding="utf-8")
        found = dict(re.findall(
            r"case Hd2dCameraPresetId::(\w+):\s*return RenderPerspectiveCameraSpec\{([^}]*)\}", src))
        self.assertEqual(set(found), set(bridge.CAMERA_PRESETS))
        for name, body in found.items():
            expected = () if name == "classic_flat" else bridge.CAMERA_PRESETS[name]
            self.assertEqual(self._floats(body), expected, name)

    def test_look_bundle_presets_match_cpp(self):
        src = ENGINE_CPP.read_text(encoding="utf-8")
        start = src.index("Hd2dLookDevBundlePreset make_hd2d_look_bundle_preset(")
        body = src[start:src.index("bool infer_hd2d_look_bundle_preset(", start)]
        cases = dict(re.findall(r"case Hd2dLookBundlePresetId::(\w+):(.*?)return out;", body, re.S))
        self.assertEqual(set(cases), set(bridge.LOOK_BUNDLE_PRESETS))
        section_map = {"camera": "hd2d_camera", "sprite_rim": "sprite_rim", "dof_bloom": "dof_bloom",
                       "color_grade": "color_grade", "atmosphere": "atmosphere"}
        for name, case_body in cases.items():
            parsed = {section_map[k]: self._floats(v) for k, v in
                      re.findall(r"out\.(camera|sprite_rim|dof_bloom|color_grade|atmosphere)\s*=\s*\w+\{([^}]*)\}",
                                 case_body)}
            self.assertEqual(parsed, bridge.LOOK_BUNDLE_PRESETS[name], name)
            cam_preset = re.search(r"out\.camera_preset\s*=\s*Hd2dCameraPresetId::(\w+)", case_body).group(1)
            self.assertEqual(cam_preset, bridge.LOOK_BUNDLE_CAMERA_PRESET[name])

    def test_bounds_match_hpp(self):
        hpp = ENGINE_HPP.read_text(encoding="utf-8")
        consts = {k: float(v) for k, v in re.findall(r"constexpr float (k\w+) = (-?\d+(?:\.\d+)?)f;", hpp)}
        expected = {
            ("hd2d_camera", "pitch_tilt_deg"): ("kHd2dMinPitchTiltDeg", "kHd2dMaxPitchTiltDeg"),
            ("hd2d_camera", "fov_deg"): ("kHd2dMinFovDeg", "kHd2dMaxFovDeg"),
            ("hd2d_camera", "camera_height"): ("kHd2dMinCameraHeight", "kHd2dMaxCameraHeight"),
            ("hd2d_camera", "dof_focal_distance"): ("kHd2dMinDofFocalDistance", "kHd2dMaxDofFocalDistance"),
            ("hd2d_camera", "shadow_softness"): ("kHd2dMinShadowSoftness", "kHd2dMaxShadowSoftness"),
            ("hd2d_camera", "ambient_contrast"): ("kHd2dMinAmbientContrast", "kHd2dMaxAmbientContrast"),
            ("dof_bloom", "focal_y"): ("kHd2dMinFocalY", "kHd2dMaxFocalY"),
            ("dof_bloom", "focal_band"): ("kHd2dMinFocalBand", "kHd2dMaxFocalBand"),
            ("dof_bloom", "bloom_threshold"): ("kHd2dMinBloomThreshold", "kHd2dMaxBloomThreshold"),
            ("dof_bloom", "bloom_knee"): ("kHd2dMinBloomKnee", "kHd2dMaxBloomKnee"),
            ("color_grade", "vignette_strength"): ("kHd2dMinColorGradeVignette", "kHd2dMaxColorGradeVignette"),
            ("color_grade", "saturation"): ("kHd2dMinColorGradeSaturation", "kHd2dMaxColorGradeSaturation"),
            ("color_grade", "contrast"): ("kHd2dMinColorGradeContrast", "kHd2dMaxColorGradeContrast"),
            ("atmosphere", "sun_azimuth_deg"): ("kHd2dMinSunAzimuthDeg", "kHd2dMaxSunAzimuthDeg"),
            ("sprite_rim", "thickness_px"): ("kSpriteRimMinThicknessPx", "kSpriteRimMaxThicknessPx"),
        }
        for (section, field), (lo_name, hi_name) in expected.items():
            self.assertEqual(bridge._field_bounds(section, field), (consts[lo_name], consts[hi_name]), field)


class BundleValidationTests(unittest.TestCase):
    def assertBundleError(self, obj, message):
        with self.assertRaises(LookBundleError) as ctx:
            bridge.resolve_look_bundle(obj)
        self.assertEqual(str(ctx.exception), message)
        report = bridge.validate_look_bundle(obj)
        self.assertFalse(report["valid"])
        self.assertEqual(report["errors"], [message])

    def test_structural_errors(self):
        ctx = bridge.BUNDLE_CONTEXT
        self.assertBundleError({}, f"{ctx} must be a non-empty object")
        self.assertBundleError([], f"{ctx} must be a non-empty object")
        self.assertBundleError({"name": "x", "lut": "a.cube"}, f"Unknown field in {ctx}: lut")
        self.assertBundleError({"preset": 3}, f"{ctx}.preset must be a string")
        self.assertBundleError({"preset": "sunset"}, f"{ctx} unknown preset: sunset")
        self.assertBundleError({"hd2d_camera_preset": "orbit"}, f"{ctx} unknown hd2d_camera_preset: orbit")
        self.assertBundleError({"hd2d_camera_preset": 1}, f"{ctx}.hd2d_camera_preset must be a string")

    def test_name_rules(self):
        msg = f"{bridge.BUNDLE_CONTEXT}.name must be printable string (1..47 chars)"
        self.assertBundleError({"name": ""}, msg)
        self.assertBundleError({"name": "a" * 48}, msg)
        self.assertBundleError({"name": "bad\tname"}, msg)
        self.assertBundleError({"name": 5}, msg)
        # 24 Arabic letters = 48 UTF-8 bytes: the engine limit is bytes, not code points.
        self.assertBundleError({"name": "\u0645" * 24}, msg)
        self.assertTrue(bridge.validate_look_bundle({"name": "a" * 47})["valid"])
        self.assertTrue(bridge.validate_look_bundle({"name": "\u0645" * 23})["valid"])

    def test_morph_frames(self):
        ctx = bridge.BUNDLE_CONTEXT
        self.assertBundleError({"name": "x", "morph_frames": 301}, f"{ctx} morph_frames must be integer in 0..300")
        self.assertBundleError({"name": "x", "morph_frames": True}, f"{ctx} morph_frames must be integer in 0..300")
        self.assertBundleError({"name": "x", "morph_frames": 1.5}, f"{ctx} morph_frames must be integer in 0..300")
        self.assertBundleError({"name": "x", "hd2d_camera": {"fov_deg": 40, "morph_frames": 400}},
                               f"{ctx} hd2d_camera morph_frames out of range (0..300)")
        self.assertBundleError({"name": "x", "sprite_rim": {"intensity": 0.2, "morph_frames": -1}},
                               f"{ctx} sprite_rim.morph_frames must be integer in 0..300")
        self.assertBundleError({"name": "x", "morph_frames": 30, "hd2d_camera": {"fov_deg": 40, "morph_frames": 60}},
                               "boss_events.json conflicting morph_frames with hd2d_look_bundle")
        self.assertBundleError({"name": "x", "morph_frames": 30, "atmosphere": {"weather_sheen": 0.1, "morph_frames": 12}},
                               "boss_events.json conflicting morph_frames in hd2d_look_bundle.atmosphere")
        ok = bridge.resolve_look_bundle({"name": "x", "dof_bloom": {"focal_y": 0.4, "morph_frames": 45}})
        self.assertEqual(ok["morph_frames"], 45)
        self.assertEqual(bridge.canonical_bundle(ok)["morph_frames"], 45)

    def test_name_preset_conflicts(self):
        self.assertBundleError({"name": "tsubasa_hd2d_noon", "preset": "tsubasa_hd2d_rain_derby"},
                               "boss_events.json conflicting hd2d_look_bundle.name and hd2d_look_bundle.preset")
        self.assertBundleError({"name": "tsubasa_hd2d_noon", "preset": "hd2d_broadcast"},
                               "boss_events.json conflicting hd2d_look_bundle.name and camera preset")
        ok = bridge.resolve_look_bundle({"name": "my_derby", "preset": "tsubasa_hd2d_rain_derby"})
        self.assertEqual(ok["name"], "my_derby")
        self.assertEqual(ok["builtin_seed"], "tsubasa_hd2d_rain_derby")
        self.assertEqual(bridge.resolve_look_bundle({"preset": "hd2d_broadcast"})["name"], "hd2d_broadcast")

    def test_section_number_ranges_use_engine_messages(self):
        ctx = bridge.BUNDLE_CONTEXT
        cases = [
            ("hd2d_camera", "pitch_tilt_deg", 45.5), ("hd2d_camera", "fov_deg", 19.9),
            ("hd2d_camera", "ambient_contrast", 1.6), ("dof_bloom", "focal_y", 0.1),
            ("dof_bloom", "bloom_knee", 0.51), ("color_grade", "vignette_strength", 0.8),
            ("color_grade", "saturation", -0.1), ("atmosphere", "sun_azimuth_deg", 361),
            ("sprite_rim", "thickness_px", 0.4), ("sprite_rim", "r", "1"),
        ]
        for section, field, value in cases:
            with self.subTest(section=section, field=field):
                self.assertBundleError({"name": "x", section: {field: value}}, f"{ctx} invalid number for '{field}'")

    def test_section_shape_errors(self):
        ctx = bridge.BUNDLE_CONTEXT
        self.assertBundleError({"name": "x", "hd2d_camera": {}}, f"{ctx} hd2d_camera requires at least one camera field")
        self.assertBundleError({"name": "x", "hd2d_camera": {"morph_frames": 5}},
                               f"{ctx} hd2d_camera requires at least one camera field")
        self.assertBundleError({"name": "x", "hd2d_camera": []}, f"{ctx} hd2d_camera must be an object")
        self.assertBundleError({"name": "x", "hd2d_camera": {"zoom": 2}}, f"Unknown field in {ctx} hd2d_camera: zoom")
        self.assertBundleError({"name": "x", "hd2d_camera": {"preset": "orbit"}}, f"{ctx} unknown hd2d_camera preset: orbit")
        self.assertBundleError({"name": "x", "hd2d_camera": {"active": 1}}, f"{ctx} hd2d_camera active must be a boolean")
        self.assertBundleError({"name": "x", "sprite_rim": {}}, f"{ctx} sprite_rim requires at least one rim field")
        self.assertBundleError({"name": "x", "dof_bloom": {}}, f"{ctx} dof_bloom requires at least one dof_bloom field")
        self.assertBundleError({"name": "x", "color_grade": "warm"}, f"{ctx} color_grade must be an object")
        self.assertBundleError({"name": "x", "atmosphere": {"fog": 1}}, f"Unknown field in {ctx} atmosphere: fog")
        self.assertBundleError({"name": "x", "color_grade": {"shadow_tint_rgb": [1, 1]}},
                               f"{ctx} color_grade.shadow_tint_rgb must be a 3-number array")
        self.assertBundleError({"name": "x", "color_grade": {"shadow_tint_rgb": [1, 1, 2]}},
                               f"{ctx} color_grade.shadow_tint_rgb values must be in 0..1")
        self.assertBundleError({"name": "x", "color_grade": {"shadow_tint_rgb": [0.5, 1, 1], "shadow_tint_r": 0.9}},
                               f"{ctx} color_grade conflicting shadow_tint_rgb and scalar shadow_tint_*")
        self.assertBundleError({"name": "x", "ambient_rig": "moonlight"}, f"{ctx} invalid ambient_rig preset")
        self.assertBundleError({"name": "x", "env_lighting": 3}, f"{ctx}.env_lighting must be an object")

    def test_active_false_semantics(self):
        r = bridge.resolve_look_bundle({"preset": "hd2d_duel_closeup", "hd2d_camera": {"active": False}})
        cam = r["sections"]["hd2d_camera"]
        self.assertEqual(cam["pitch_tilt_deg"], 0.0)
        self.assertEqual(cam["ambient_contrast"], 1.0)
        self.assertEqual(cam["fov_deg"], 32.0)  # fov/height/focal distance are kept by the engine
        rim = bridge.resolve_look_bundle({"name": "x", "sprite_rim": {"active": False, "intensity": 0.9, "g": 0.5}})
        self.assertEqual(rim["sections"]["sprite_rim"]["intensity"], 0.0)
        self.assertEqual(rim["sections"]["sprite_rim"]["g"], 0.5)
        cg = bridge.resolve_look_bundle({"name": "x", "color_grade": {"active": False, "contrast": 1.4}})
        self.assertEqual(cg["sections"]["color_grade"]["contrast"], 1.0)

    def test_partial_section_resets_to_engine_defaults_with_warning(self):
        report = bridge.validate_look_bundle({"name": "tsubasa_hd2d_noon", "sprite_rim": {"intensity": 0.3}})
        self.assertTrue(report["valid"])
        self.assertEqual(report["bundle"]["sprite_rim"]["thickness_px"], 1.5)
        self.assertEqual(report["bundle"]["sprite_rim"]["angle_deg"], 45.0)
        self.assertTrue(any("resets unspecified field(s) thickness_px, g, angle_deg" in w for w in report["warnings"]))
        # Camera overrides merge onto the seeded preset camera instead.
        merged = bridge.validate_look_bundle({"name": "tsubasa_hd2d_noon", "hd2d_camera": {"fov_deg": 50}})
        self.assertEqual(merged["bundle"]["hd2d_camera"]["fov_deg"], 50.0)
        self.assertEqual(merged["bundle"]["hd2d_camera"]["dof_strength"], 0.58)

    def test_camera_preset_paths(self):
        r = bridge.resolve_look_bundle({"name": "x", "hd2d_camera_preset": "hd2d_broadcast"})
        self.assertEqual(r["camera_preset"], "hd2d_broadcast")
        self.assertEqual(r["sections"]["hd2d_camera"]["camera_height"], 260.0)
        r = bridge.resolve_look_bundle({"name": "x", "hd2d_camera": {"preset": "hd2d_night_rain", "fov_deg": 50}})
        self.assertEqual(r["camera_preset"], "custom")
        r = bridge.resolve_look_bundle({"name": "x", "hd2d_camera": {"pitch_tilt_deg": 10}})
        self.assertEqual(r["camera_preset"], "custom")

    def test_angle_wrap_and_canonical_idempotence(self):
        r = bridge.resolve_look_bundle({"name": "x", "sprite_rim": {"intensity": 0.4, "angle_deg": 360},
                                        "atmosphere": {"sun_azimuth_deg": 360}})
        self.assertEqual(r["sections"]["sprite_rim"]["angle_deg"], 0.0)
        self.assertEqual(r["sections"]["atmosphere"]["sun_azimuth_deg"], 0.0)
        canon = bridge.canonical_bundle(r)
        again = bridge.canonical_bundle(bridge.resolve_look_bundle(canon))
        self.assertEqual(canon, again)
        for name in bridge.LOOK_BUNDLE_PRESET_ORDER:
            b = bridge.preset_bundle(name)
            self.assertEqual(bridge.canonical_bundle(bridge.resolve_look_bundle(b)), b)

    def test_passthrough_and_wrappers(self):
        obj = {"hd2d_look_bundle": {"name": "x", "ambient_rig": "floodlight_night",
                                    "camera_track": {"beat": "kickoff_sweep"}}}
        report = bridge.validate_look_bundle(bridge.extract_bundle_object(obj))
        self.assertTrue(report["valid"])
        self.assertEqual(report["bundle"]["ambient_rig"], "floodlight_night")
        self.assertEqual(report["bundle"]["camera_track"], {"beat": "kickoff_sweep"})
        self.assertTrue(any("structural check only" in w for w in report["warnings"]))

    def test_strict_json(self):
        with self.assertRaises(ValueError):
            bridge.strict_json_loads('{"a": 1, "a": 2}')
        with self.assertRaises(ValueError):
            bridge.strict_json_loads('{"a": NaN}')
        with self.assertRaises(ValueError):
            bridge.strict_json_loads('{"a": 1e999}')


class ResolveConversionTests(unittest.TestCase):
    def test_lookdev_document_shape(self):
        doc = bridge.bundle_to_lookdev({"name": "tsubasa_hd2d_night_floodlight"})
        self.assertEqual(doc["schema"], bridge.LOOKDEV_SCHEMA)
        self.assertEqual(doc["timeline"], "CT2_Original_LookDev_1080p")
        self.assertEqual(doc["timeline_resolution"], [1920, 1080])
        self.assertEqual(doc["source_preset"], "tsubasa_hd2d_night_floodlight")
        self.assertEqual(doc["cdl"]["slope"], [1.18, 1.18, 1.18])
        self.assertEqual(doc["cdl"]["power"], [1.0, 1.0, 1.0])
        self.assertEqual(doc["cdl"]["saturation"], 1.18)
        # offset_r = 0.5*(1-1.18) - 0.1*(1-0.70) = -0.09 - 0.03
        self.assertAlmostEqual(doc["cdl"]["offset"][0], -0.12, places=6)
        self.assertEqual(doc["hints"]["vignette"], {"strength": 0.44})
        self.assertEqual(doc["hints"]["bloom"], {"threshold": 0.52, "knee": 0.34})
        json.dumps(doc)  # serialisable

    def test_roundtrip_all_presets_via_lookdev_and_xml(self):
        for name in bridge.LOOK_BUNDLE_PRESET_ORDER:
            with self.subTest(preset=name):
                original = bridge.preset_bundle(name)
                lookdev = bridge.bundle_to_lookdev(original)
                rt = lookdev_roundtrip(lookdev)
                self.assertEqual(rt["bundle"], original)
                self.assertEqual(rt["matches_preset"], name)
                self.assertEqual(rt["warnings"], [])
                for kind in ("cdl", "cc"):
                    xml = bridge.cdl_to_xml(lookdev["cdl"], kind=kind, description="t")
                    cdl = bridge.parse_cdl_xml(xml)
                    self.assertEqual(cdl["id"], name)
                    rt_xml = bridge.resolve_to_bundle(cdl, lookdev["hints"], strict=True)
                    self.assertEqual(rt_xml["bundle"], original)

    def test_roundtrip_custom_bundle_with_passthrough(self):
        custom = {"name": "derby_custom", "preset": "tsubasa_hd2d_rain_derby", "morph_frames": 90,
                  "color_grade": {"vignette_strength": 0.3, "shadow_tint_rgb": [0.5, 0.6, 0.7],
                                  "saturation": 0.75, "contrast": 1.3},
                  "ambient_rig": "overcast_fog"}
        canon = bridge.validate_look_bundle(custom)["bundle"]
        rt = lookdev_roundtrip(bridge.bundle_to_lookdev(custom))
        self.assertEqual(rt["bundle"], canon)
        self.assertIsNone(rt["matches_preset"])

    def test_neutral_cdl_is_classic_flat(self):
        r = bridge.resolve_to_bundle({"slope": [1, 1, 1], "offset": [0, 0, 0], "power": [1, 1, 1], "saturation": 1})
        self.assertEqual(r["matches_preset"], "classic_flat")
        self.assertEqual(r["bundle"]["name"], bridge.DEFAULT_IMPORT_NAME)
        self.assertEqual(r["bundle"]["color_grade"], bridge.preset_bundle("classic_flat")["color_grade"])

    def test_scalar_slope_broadcast_and_mapping(self):
        r = bridge.resolve_to_bundle({"id": "warm", "slope": 1.2, "offset": [-0.1, -0.11, -0.13], "saturation": 1.3})
        cg = r["bundle"]["color_grade"]
        self.assertEqual(cg["contrast"], 1.2)
        self.assertEqual(cg["shadow_tint_r"], 1.0)
        self.assertEqual(cg["shadow_tint_g"], 0.9)
        self.assertEqual(cg["shadow_tint_b"], 0.7)
        self.assertEqual(cg["saturation"], 1.3)
        self.assertEqual(r["bundle"]["name"], "warm")

    def test_out_of_range_errors_and_clamp(self):
        cdl = {"slope": [1.8, 1.8, 1.8], "offset": [-0.4, -0.4, -0.4], "saturation": 2.5}
        with self.assertRaises(ResolveImportError) as ctx:
            bridge.resolve_to_bundle(cdl)
        self.assertIn("color_grade.contrast (mean cdl.slope)=1.8 outside 0.5..1.5", str(ctx.exception))
        r = bridge.resolve_to_bundle(cdl, clamp=True)
        self.assertEqual(r["bundle"]["color_grade"]["contrast"], 1.5)
        self.assertEqual(r["bundle"]["color_grade"]["saturation"], 2.0)
        self.assertTrue(any("contrast" in a and "-> 1.5" in a for a in r["adjustments"]))
        self.assertTrue(any("saturation" in a and "-> 2.0" in a for a in r["adjustments"]))
        # Shadow lift (offset brighter than neutral) cannot be represented: tint would exceed 1.
        with self.assertRaises(ResolveImportError) as ctx:
            bridge.resolve_to_bundle({"slope": 1, "offset": [0.05, 0, 0]})
        self.assertIn("color_grade.shadow_tint_r (cdl.offset[0])=1.5 outside 0.0..1.0", str(ctx.exception))

    def test_cdl_value_validation(self):
        bad = [
            ({"slope": [1, 1]}, "cdl.slope must be 3 finite numbers"),
            ({"slope": [1, -0.1, 1]}, "cdl.slope values must be >= 0"),
            ({"power": [1, 0, 1]}, "cdl.power values must be > 0"),
            ({"offset": [0, float("nan"), 0]}, "cdl.offset must be 3 finite numbers"),
            ({"saturation": -1}, "cdl.saturation must be a finite number >= 0"),
            ({"saturation": True}, "cdl.saturation must be a finite number >= 0"),
            ({"slope": 1, "gamma": 2}, "Unknown field in cdl: gamma"),
        ]
        for cdl, message in bad:
            with self.subTest(cdl=cdl):
                with self.assertRaises(ResolveImportError) as ctx:
                    bridge.resolve_to_bundle(cdl)
                self.assertEqual(str(ctx.exception), message)

    def test_lossy_features_warn_or_refuse(self):
        cdl = {"slope": [1.1, 1.0, 0.9], "power": [1.2, 1.2, 1.2]}
        r = bridge.resolve_to_bundle(cdl)
        self.assertEqual(r["bundle"]["color_grade"]["contrast"], 1.0)
        self.assertTrue(any("per-channel cdl.slope" in w for w in r["warnings"]))
        self.assertTrue(any("cdl.power" in w for w in r["warnings"]))
        with self.assertRaises(ResolveImportError) as ctx:
            bridge.resolve_to_bundle(cdl, strict=True)
        self.assertTrue(str(ctx.exception).startswith("lossy conversion refused (--strict)"))

    def test_hints_mapping(self):
        hints = {
            "camera": {"preset": "hd2d_duel_closeup", "fov_deg": 36},
            "dof": {"strength": 0.4, "focal_y": 0.6},
            "bloom": {"threshold": 0.5},
            "vignette": 0.25,
            "atmosphere": {"weather_sheen": 0.9},
            "sprite_rim": {"intensity": 0.7},
            "morph_frames": 120,
        }
        r = bridge.resolve_to_bundle({"slope": 1}, hints, name="duel_rain")
        b = r["bundle"]
        self.assertEqual(b["hd2d_camera"]["pitch_tilt_deg"], 34.0)  # from camera preset
        self.assertEqual(b["hd2d_camera"]["fov_deg"], 36.0)
        self.assertEqual(b["hd2d_camera"]["dof_strength"], 0.4)  # dof hint not clobbered by camera preset
        self.assertEqual(b["hd2d_camera_preset"], "custom")
        self.assertEqual(b["dof_bloom"]["focal_y"], 0.6)
        self.assertEqual(b["dof_bloom"]["bloom_threshold"], 0.5)
        self.assertEqual(b["color_grade"]["vignette_strength"], 0.25)
        self.assertEqual(b["atmosphere"]["weather_sheen"], 0.9)
        self.assertEqual(b["sprite_rim"]["intensity"], 0.7)
        self.assertEqual(b["morph_frames"], 120)

    def test_hint_errors(self):
        with self.assertRaises(ResolveImportError) as ctx:
            bridge.resolve_to_bundle({"slope": 1}, {"dof": {"radius": 3}})
        self.assertEqual(str(ctx.exception), "Unknown field in hints.dof: radius")
        with self.assertRaises(ResolveImportError):
            bridge.resolve_to_bundle({"slope": 1}, {"lut": {}})
        with self.assertRaises(ResolveImportError) as ctx:
            bridge.resolve_to_bundle({"slope": 1}, {"camera": {"pitch_tilt_deg": 60}})
        self.assertIn("hints.camera.pitch_tilt_deg (hd2d_camera.pitch_tilt_deg)=60.0 outside 0.0..45.0",
                      str(ctx.exception))
        r = bridge.resolve_to_bundle({"slope": 1}, {"camera": {"pitch_tilt_deg": 60}}, clamp=True)
        self.assertEqual(r["bundle"]["hd2d_camera"]["pitch_tilt_deg"], 45.0)
        with self.assertRaises(ResolveImportError):
            bridge.resolve_to_bundle({"slope": 1}, {"camera": {"preset": "orbit"}})
        with self.assertRaises(ResolveImportError):
            bridge.resolve_to_bundle({"slope": 1}, {"bloom": {"knee": "soft"}})
        with self.assertRaises(LookBundleError):
            bridge.resolve_to_bundle({"slope": 1}, {"morph_frames": 999})
        with self.assertRaises(LookBundleError):
            bridge.resolve_to_bundle({"slope": 1}, name="x" * 60)

    def test_base_preset_seeding_and_builtin_name_warning(self):
        # Contrast about the 0.5 pivot needs offset = 0.5*(1-slope) to keep shadow tints neutral.
        r = bridge.resolve_to_bundle({"slope": 1.1, "offset": -0.05}, base_preset="tsubasa_hd2d_rain_derby",
                                     name="rain_v2")
        self.assertEqual(r["bundle"]["atmosphere"]["weather_sheen"], 0.82)
        self.assertEqual(r["bundle"]["color_grade"]["vignette_strength"], 0.38)
        self.assertEqual(r["bundle"]["color_grade"]["contrast"], 1.1)
        self.assertEqual(r["bundle"]["color_grade"]["shadow_tint_r"], 1.0)
        r = bridge.resolve_to_bundle({"slope": 1.1, "offset": -0.05}, base_preset="tsubasa_hd2d_noon",
                                     name="tsubasa_hd2d_noon")
        self.assertTrue(any("built-in preset name" in w for w in r["warnings"]))
        with self.assertRaises(ResolveImportError):
            bridge.resolve_to_bundle({"slope": 1}, base_preset="sunset")

    def test_pure_gain_is_not_representable_without_clamp(self):
        # Slope alone (gain) lifts shadows above the pivot model; the engine has no brightness lift.
        with self.assertRaises(ResolveImportError):
            bridge.resolve_to_bundle({"slope": 1.1})
        r = bridge.resolve_to_bundle({"slope": 1.1}, clamp=True)
        self.assertEqual(r["bundle"]["color_grade"]["shadow_tint_g"], 1.0)
        self.assertEqual(len(r["adjustments"]), 3)

    def test_split_resolve_document_variants(self):
        cdl, hints, name = bridge.split_resolve_document(
            {"slope": [1, 1, 1], "saturation": 1.1, "vignette": {"strength": 0.2}, "name": "plain"})
        self.assertEqual(cdl, {"slope": [1, 1, 1], "saturation": 1.1})
        self.assertEqual(hints, {"vignette": {"strength": 0.2}})
        self.assertEqual(name, "plain")
        with self.assertRaises(ResolveImportError):
            bridge.split_resolve_document({"slope": 1, "lut": "x"})
        with self.assertRaises(ResolveImportError):
            bridge.split_resolve_document({"schema": bridge.LOOKDEV_SCHEMA, "schema_version": 99})
        with self.assertRaises(ResolveImportError):
            bridge.split_resolve_document([1, 2])


class CdlXmlTests(unittest.TestCase):
    MULTI = """<?xml version="1.0" encoding="UTF-8"?>
<ColorCorrectionCollection xmlns="urn:ASC:CDL:v1.01">
  <ColorCorrection id="shot_a"><SOPNode><Slope>1 1 1</Slope><Offset>0 0 0</Offset><Power>1 1 1</Power></SOPNode>
    <SatNode><Saturation>1</Saturation></SatNode></ColorCorrection>
  <ColorCorrection id="shot_b"><SOPNode><Slope>1.2 1.2 1.2</Slope><Offset>-0.1 -0.1 -0.1</Offset>
    <Power>1 1 1</Power></SOPNode><SatNode><Saturation>0.8</Saturation></SatNode></ColorCorrection>
</ColorCorrectionCollection>"""

    def test_multi_entry_selection(self):
        self.assertEqual(bridge.parse_cdl_xml(self.MULTI)["id"], "shot_a")
        b = bridge.parse_cdl_xml(self.MULTI, cc_id="shot_b")
        self.assertEqual(b["slope"], [1.2, 1.2, 1.2])
        self.assertEqual(b["saturation"], 0.8)
        with self.assertRaises(ResolveImportError):
            bridge.parse_cdl_xml(self.MULTI, cc_id="shot_z")

    def test_defaults_and_errors(self):
        cc = bridge.parse_cdl_xml("<ColorCorrection><SatNode><Saturation>1.5</Saturation></SatNode></ColorCorrection>")
        self.assertEqual(cc["slope"], [1.0, 1.0, 1.0])
        self.assertEqual(cc["id"], bridge.DEFAULT_IMPORT_NAME)
        for bad in (
            "<ColorCorrection><SOPNode><Slope>1 1</Slope></SOPNode></ColorCorrection>",
            "<ColorCorrection><SOPNode><Slope>a b c</Slope></SOPNode></ColorCorrection>",
            "<ColorDecisionList/>",
            "<ColorCorrection>",
            '<!DOCTYPE x [<!ENTITY a "b">]><ColorCorrection/>',
        ):
            with self.subTest(xml=bad):
                with self.assertRaises(ResolveImportError):
                    bridge.parse_cdl_xml(bad)

    def test_xml_escapes_ids(self):
        xml = bridge.cdl_to_xml({"id": 'a<b>&"c', "slope": [1, 1, 1], "offset": [0, 0, 0],
                                 "power": [1, 1, 1], "saturation": 1})
        self.assertEqual(bridge.parse_cdl_xml(xml)["id"], 'a<b>&"c')
        with self.assertRaises(ValueError):
            bridge.cdl_to_xml({"slope": [1, 1, 1], "offset": [0, 0, 0], "power": [1, 1, 1], "saturation": 1},
                              kind="ccc")


class SafeOutputTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="ct2look-test-"))

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_refuses_repo_internal_paths(self):
        target = REPO_ROOT / "tools" / "should_not_exist.lookdev.json"
        with self.assertRaises(OutputLocationError):
            bridge.ensure_safe_output_path(target)
        with self.assertRaises(OutputLocationError):
            bridge.atomic_write_files({target: "{}"})
        self.assertFalse(target.exists())
        with self.assertRaises(OutputLocationError):
            bridge.ensure_safe_output_path(REPO_ROOT)

    def test_fake_repo_root_and_temp_exemption(self):
        fake_repo = self.tmp / "repo"
        fake_repo.mkdir()
        # Temp-dir destinations are allowed even when the "repo" itself lives under temp.
        self.assertTrue(bridge.ensure_safe_output_path(fake_repo / "x.json", repo_root=fake_repo))
        outside = self.tmp / "out" / "a.json"
        self.assertEqual(bridge.ensure_safe_output_path(outside, repo_root=REPO_ROOT), outside.resolve())

    def test_atomic_all_or_nothing_and_force(self):
        good = self.tmp / "out" / "a.json"
        bad = REPO_ROOT / "tools" / "zz_refused.json"
        with self.assertRaises(OutputLocationError):
            bridge.atomic_write_files({good: "a", bad: "b"})
        self.assertFalse(good.exists())
        self.assertFalse(bad.exists())
        written = bridge.atomic_write_files({good: "first"})
        self.assertEqual(written, [good.resolve()])
        with self.assertRaises(OutputLocationError):
            bridge.atomic_write_files({good: "second"})
        self.assertEqual(good.read_text(encoding="utf-8"), "first")
        bridge.atomic_write_files({good: "second"}, force=True)
        self.assertEqual(good.read_text(encoding="utf-8"), "second")
        self.assertEqual(sorted(p.name for p in good.parent.iterdir()), ["a.json"])  # no temp residue

    def test_safe_file_stem(self):
        self.assertEqual(bridge.safe_file_stem("night/../x"), "night_.._x")
        self.assertEqual(bridge.safe_file_stem("..."), "ct2_look")


class CliTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="ct2look-cli-"))

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_list_presets(self):
        code, out, _ = run_cli(["list-presets"])
        self.assertEqual(code, 0)
        data = json.loads(out)
        self.assertIn("tsubasa_hd2d_rain_derby", data["look_bundle_presets"])
        self.assertEqual(data["timeline"], "CT2_Original_LookDev_1080p")

    def test_validate_exit_codes(self):
        good = self.tmp / "boss_events.json"
        good.write_text(json.dumps({"schema_version": 1, "hd2d_look_bundle": {"preset": "tsubasa_hd2d_noon"}}),
                        encoding="utf-8")
        code, out, _ = run_cli(["validate", str(good)])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out)["matches_preset"], "tsubasa_hd2d_noon")
        bad = self.tmp / "bad.json"
        bad.write_text(json.dumps({"name": "x", "dof_bloom": {"focal_y": 0.9}}), encoding="utf-8")
        code, out, _ = run_cli(["validate", str(bad)])
        self.assertEqual(code, 1)
        self.assertEqual(json.loads(out)["errors"], [f"{bridge.BUNDLE_CONTEXT} invalid number for 'focal_y'"])
        dup = self.tmp / "dup.json"
        dup.write_text('{"name": "a", "name": "b"}', encoding="utf-8")
        self.assertEqual(run_cli(["validate", str(dup)])[0], 1)

    def test_to_resolve_stdout_and_files(self):
        code, out, _ = run_cli(["to-resolve", "--preset", "tsubasa_hd2d_noon"])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out)["source_preset"], "tsubasa_hd2d_noon")
        code, out, _ = run_cli(["to-resolve", "--preset", "classic_flat", "--formats", "cdl"])
        self.assertEqual(code, 0)
        self.assertIn("<ColorDecisionList", out)
        out_dir = self.tmp / "resolve"
        code, out, _ = run_cli(["to-resolve", "--preset", "tsubasa_hd2d_rain_derby", "--formats", "all",
                                "--output-dir", str(out_dir)])
        self.assertEqual(code, 0)
        names = sorted(p.name for p in out_dir.iterdir())
        self.assertEqual(names, sorted([
            "tsubasa_hd2d_rain_derby.lookdev.json", "tsubasa_hd2d_rain_derby.cdl",
            "tsubasa_hd2d_rain_derby.cc", "tsubasa_hd2d_rain_derby.hd2d_look_bundle.json"]))
        code, _, err = run_cli(["to-resolve", "--preset", "tsubasa_hd2d_rain_derby", "--output-dir", str(out_dir)])
        self.assertEqual(code, 2)
        self.assertIn("overwrite", err)
        self.assertEqual(run_cli(["to-resolve", "--preset", "nope"])[0], 1)

    def test_to_resolve_refuses_repo_dir(self):
        target = REPO_ROOT / "examples" / "zz_lookdev_refused"
        code, _, err = run_cli(["to-resolve", "--preset", "classic_flat", "--output-dir", str(target)])
        self.assertEqual(code, 2)
        self.assertIn("Refusing", err)
        self.assertFalse(target.exists())

    def test_from_resolve_cdl_with_hints_and_output(self):
        lookdev = bridge.bundle_to_lookdev({"name": "tsubasa_hd2d_night_floodlight"})
        cdl_path = self.tmp / "grade.cdl"
        cdl_path.write_text(bridge.cdl_to_xml(lookdev["cdl"]), encoding="utf-8")
        hints_path = self.tmp / "hints.json"
        hints_path.write_text(json.dumps(lookdev["hints"]), encoding="utf-8")
        code, out, _ = run_cli(["from-resolve", str(cdl_path), "--hints", str(hints_path), "--strict"])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out)["hd2d_look_bundle"], bridge.preset_bundle("tsubasa_hd2d_night_floodlight"))
        out_file = self.tmp / "bundle.json"
        code, _, _ = run_cli(["from-resolve", str(cdl_path), "--hints", str(hints_path), "--bare",
                              "--name", "flood_v2", "--output", str(out_file)])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out_file.read_text(encoding="utf-8"))["name"], "flood_v2")

    def test_from_resolve_errors(self):
        src = self.tmp / "hot.json"
        src.write_text(json.dumps({"slope": [2, 2, 2]}), encoding="utf-8")
        code, _, err = run_cli(["from-resolve", str(src)])
        self.assertEqual(code, 1)
        self.assertIn("outside 0.5..1.5", err)
        code, out, err = run_cli(["from-resolve", str(src), "--clamp"])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out)["hd2d_look_bundle"]["color_grade"]["contrast"], 1.5)
        self.assertIn("clamped", err)
        repo_target = REPO_ROOT / "tools" / "zz_from_resolve.json"
        code, _, _ = run_cli(["from-resolve", str(src), "--clamp", "--output", str(repo_target)])
        self.assertEqual(code, 2)
        self.assertFalse(repo_target.exists())

    def test_export_presets(self):
        out_dir = self.tmp / "presets"
        code, out, _ = run_cli(["export-presets", "--output-dir", str(out_dir)])
        self.assertEqual(code, 0)
        self.assertEqual(len(json.loads(out)["written"]), 8)
        for name in bridge.LOOK_BUNDLE_PRESET_ORDER:
            doc = json.loads((out_dir / f"{name}.lookdev.json").read_text(encoding="utf-8"))
            self.assertEqual(lookdev_roundtrip(doc)["bundle"], bridge.preset_bundle(name))
            cdl = bridge.parse_cdl_xml((out_dir / f"{name}.cdl").read_text(encoding="utf-8"))
            self.assertTrue(all(math.isfinite(v) for v in cdl["slope"] + cdl["offset"]))


if __name__ == "__main__":
    unittest.main()
