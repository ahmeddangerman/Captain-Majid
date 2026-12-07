#!/usr/bin/env python3
"""Unit & offscreen Qt verification for the Creator Studio <-> HD-2D Look-Dev Toybox bridge."""

from __future__ import annotations

import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import hd2d_lookdev_toybox as toybox  # noqa: E402


def _write_minimal_cube(path: Path) -> Path:
    path.write_text(
        "\n".join(
            [
                'TITLE "Bridge Test LUT"',
                "LUT_3D_SIZE 2",
                "0.00 0.00 0.00",
                "1.00 0.00 0.00",
                "0.00 1.00 0.00",
                "1.00 1.00 0.00",
                "0.00 0.00 1.00",
                "1.00 0.00 1.00",
                "0.00 1.00 1.00",
                "1.00 1.00 1.00",
            ]
        )
        + "\n",
        encoding="utf-8",
    )
    return path


class StudioToyboxBridgePureTests(unittest.TestCase):
    def test_pure_python_studio_to_toybox_to_studio_roundtrip(self) -> None:
        expected_moods = {
            "classic_flat": "clear_day",
            "tsubasa_hd2d_noon": "clear_day",
            "tsubasa_hd2d_night_floodlight": "night_floodlight",
            "tsubasa_hd2d_rain_derby": "rain_derby",
        }
        for preset_name, exp_mood in expected_moods.items():
            spec = studio.SUPERVISORY_HD2D_LOOK_BUNDLE_PRESET_SPECS[preset_name]
            cam = spec["hd2d_camera"]
            studio_payload = {
                "schema_version": 1,
                "preset": preset_name,
                "pitch_tilt_deg": cam["pitch_tilt_deg"],
                "fov_deg": cam["fov_deg"],
                "camera_height": cam["camera_height"],
                "dof_focal_distance": cam["dof_focal_distance"],
                "dof_strength": cam["dof_strength"],
                "horizon_fog_density": cam["horizon_fog_density"],
                "ground_shadow_strength": cam["ground_shadow_strength"],
                "shadow_softness": cam["shadow_softness"],
                "ambient_contrast": cam["ambient_contrast"],
                "dof_bloom": dict(spec["dof_bloom"]),
                "color_grade": dict(spec["color_grade"]),
                "atmosphere": dict(spec["atmosphere"]),
                "sprite_rim": dict(spec["sprite_rim"]),
                "morph_frames": 0,
                **({"look_bundle_name": preset_name} if preset_name != "classic_flat" else {}),
            }

            with self.subTest(preset=preset_name):
                toy = toybox.studio_preset_to_toybox_look(studio_payload)
                self.assertEqual(toy["schema"], toybox.LOOK_SCHEMA)
                self.assertEqual(toy["weather_mood"], exp_mood)
                self.assertEqual(toy, studio.studio_preset_to_toybox_look(studio_payload))

                rt = toybox.toybox_look_to_studio_preset(toy)
                self.assertEqual(rt, studio.toybox_look_to_studio_preset(toy))
                self.assertEqual(rt["schema_version"], 1)
                self.assertAlmostEqual(rt["pitch_tilt_deg"], cam["pitch_tilt_deg"], places=3)
                self.assertAlmostEqual(rt["fov_deg"], cam["fov_deg"], places=3)
                self.assertAlmostEqual(rt["camera_height"], cam["camera_height"], places=1)
                self.assertAlmostEqual(rt["dof_focal_distance"], cam["dof_focal_distance"], places=1)
                self.assertAlmostEqual(rt["dof_strength"], cam["dof_strength"], places=3)
                self.assertAlmostEqual(rt["ground_shadow_strength"], cam["ground_shadow_strength"], places=3)
                self.assertAlmostEqual(rt["shadow_softness"], cam["shadow_softness"], places=3)
                self.assertAlmostEqual(rt["color_grade"]["contrast"], spec["color_grade"]["contrast"], places=3)
                self.assertAlmostEqual(rt["color_grade"]["saturation"], spec["color_grade"]["saturation"], places=3)
                self.assertAlmostEqual(rt["color_grade"]["shadow_tint_r"], spec["color_grade"]["shadow_tint_r"], places=3)
                self.assertAlmostEqual(rt["color_grade"]["shadow_tint_g"], spec["color_grade"]["shadow_tint_g"], places=3)
                self.assertAlmostEqual(rt["color_grade"]["shadow_tint_b"], spec["color_grade"]["shadow_tint_b"], places=3)
                self.assertAlmostEqual(rt["dof_bloom"]["bloom_threshold"], spec["dof_bloom"]["bloom_threshold"], places=3)
                self.assertAlmostEqual(rt["dof_bloom"]["bloom_knee"], spec["dof_bloom"]["bloom_knee"], places=3)
                self.assertAlmostEqual(rt["dof_bloom"]["focal_band"], spec["dof_bloom"]["focal_band"], places=3)
                self.assertAlmostEqual(rt["atmosphere"]["sun_shaft_intensity"], spec["atmosphere"]["sun_shaft_intensity"], places=3)
                self.assertAlmostEqual(rt["atmosphere"]["sun_azimuth_deg"], spec["atmosphere"]["sun_azimuth_deg"], places=2)
                self.assertAlmostEqual(rt["atmosphere"]["weather_sheen"], spec["atmosphere"]["weather_sheen"], places=3)
                self.assertAlmostEqual(rt["sprite_rim"]["intensity"], spec["sprite_rim"]["intensity"], places=3)

        custom_studio = {
            "schema_version": 1,
            "preset": "custom",
            "pitch_tilt_deg": 31.5,
            "fov_deg": 34.0,
            "camera_height": 245.0,
            "dof_focal_distance": 210.0,
            "dof_strength": 0.72,
            "horizon_fog_density": 0.44,
            "ground_shadow_strength": 0.64,
            "shadow_softness": 0.48,
            "ambient_contrast": 1.18,
            "dof_bloom": {"focal_y": 0.50, "focal_band": 0.38, "bloom_threshold": 0.61, "bloom_knee": 0.28},
            "color_grade": {
                "vignette_strength": 0.26,
                "shadow_tint_r": 0.82,
                "shadow_tint_g": 0.91,
                "shadow_tint_b": 1.00,
                "saturation": 1.32,
                "contrast": 1.18,
            },
            "atmosphere": {
                "sky_horizon_mix": 0.40,
                "sun_shaft_intensity": 0.74,
                "sun_azimuth_deg": 298.0,
                "weather_sheen": 0.65,
            },
            "sprite_rim": {"intensity": 0.62, "thickness_px": 2.0, "r": 0.9, "g": 0.95, "b": 1.0, "angle_deg": 298.0},
            "morph_frames": 0,
            "look_bundle_name": "custom_derby_grade",
        }
        toy_custom = toybox.studio_preset_to_toybox_look(custom_studio)
        self.assertEqual(toy_custom["weather_mood"], "rain_derby")
        self.assertAlmostEqual(toy_custom["sun_azimuth_deg"], -62.0, places=3)
        rt_custom = toybox.toybox_look_to_studio_preset(toy_custom)
        self.assertEqual(rt_custom["look_bundle_name"], "custom_derby_grade")
        self.assertAlmostEqual(rt_custom["pitch_tilt_deg"], 31.5, places=3)
        self.assertAlmostEqual(rt_custom["fov_deg"], 34.0, places=3)
        self.assertAlmostEqual(rt_custom["camera_height"], 245.0, places=1)
        self.assertAlmostEqual(rt_custom["dof_focal_distance"], 210.0, places=1)
        self.assertAlmostEqual(rt_custom["atmosphere"]["sun_azimuth_deg"], 298.0, places=2)
        self.assertAlmostEqual(rt_custom["color_grade"]["contrast"], 1.18, places=3)
        self.assertAlmostEqual(rt_custom["color_grade"]["saturation"], 1.32, places=3)

    def test_lut_validation_warmth_transfer_and_schema_guard(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_bridge_lut_") as tmp:
            troot = Path(tmp)
            cube_path = _write_minimal_cube(troot / "grade.cube")
            bad_ext = troot / "not_a_lut.txt"
            bad_ext.write_text("hello", encoding="utf-8")

            preset = {"preset": "tsubasa_hd2d_noon", "pitch_tilt_deg": 25.0}
            toy_ok = toybox.studio_preset_to_toybox_look(preset, lut_cube_path=str(cube_path))
            self.assertEqual(toy_ok["lut_cube_path"], str(cube_path))

            toy_missing = toybox.studio_preset_to_toybox_look(preset, lut_cube_path=str(troot / "missing.cube"))
            self.assertEqual(toy_missing["lut_cube_path"], "")

            toy_bad_ext = toybox.studio_preset_to_toybox_look(preset, lut_cube_path=str(bad_ext))
            self.assertEqual(toy_bad_ext["lut_cube_path"], "")

        warm_look = toybox.make_default_look()
        warm_look["warmth"] = 0.65
        studio_warm = toybox.toybox_look_to_studio_preset(warm_look)
        self.assertGreater(studio_warm["color_grade"]["shadow_tint_r"], studio_warm["color_grade"]["shadow_tint_b"])

        with self.assertRaisesRegex(ValueError, "schema"):
            toybox.toybox_look_to_studio_preset({"schema": "wrong.schema.v0"})

    def test_phase21_weather_scene_and_synth_lut_roundtrip_and_compat(self) -> None:
        from unittest import mock

        # 1. Full Phase 1.8-2.0 roundtrip across moods, showcase scenes, and synth LUT parameters
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            for scene in toybox.SHOWCASE_SCENES:
                for mood_in, mood_norm in (
                    ("clear_day", "clear_day"),
                    ("afternoon", "clear_day"),
                    ("sunset", "golden_sunset"),
                    ("night_floodlight", "night_floodlight"),
                    ("rain", "rain_derby"),
                    ("snow", "snow"),
                ):
                    studio_in = {
                        "schema_version": 1,
                        "preset": "custom",
                        "pitch_tilt_deg": 27.5,
                        "fov_deg": 37.0,
                        "camera_height": 230.0,
                        "dof_focal_distance": 195.0,
                        "dof_strength": 0.62,
                        "horizon_fog_density": 0.50,
                        "ground_shadow_strength": 0.65,
                        "shadow_softness": 0.52,
                        "ambient_contrast": 1.12,
                        "weather_mood": mood_in,
                        "showcase_scene": scene,
                        "synth_lut": {
                            "preset": "retro_crt_warm",
                            "size": 33,
                            "lift": [-0.025, 0.012, 0.031],
                            "gamma": [1.08, 1.01, 0.92],
                            "gain": [1.14, 1.00, 0.88],
                            "contrast": 1.16,
                            "saturation": 1.22,
                            "warmth": 0.34,
                            "rolloff": 0.58,
                        },
                        "morph_frames": 0,
                    }
                    with self.subTest(scene=scene, mood=mood_in):
                        toy = toybox.studio_preset_to_toybox_look(studio_in)
                        self.assertEqual(toy["weather_mood"], mood_norm)
                        self.assertEqual(toy["showcase_scene"], scene)
                        if mood_norm == "snow":
                            self.assertGreater(toy["snow_density"], 0.7)
                            self.assertEqual(toy["rain_density"], 0.0)
                        sl = toy["synth_lut"]
                        self.assertEqual(sl["preset"], "retro_crt_warm")
                        self.assertEqual(sl["size"], 33)
                        self.assertEqual(sl["lift"], [-0.025, 0.012, 0.031])
                        self.assertEqual(sl["gamma"], [1.08, 1.01, 0.92])
                        self.assertEqual(sl["gain"], [1.14, 1.0, 0.88])
                        self.assertAlmostEqual(sl["contrast"], 1.16, places=4)
                        self.assertAlmostEqual(sl["saturation"], 1.22, places=4)
                        self.assertAlmostEqual(sl["warmth"], 0.34, places=4)
                        self.assertAlmostEqual(sl["highlight_rolloff"], 0.58, places=4)

                        rt = toybox.toybox_look_to_studio_preset(toy)
                        self.assertEqual(rt["weather_mood"], mood_norm)
                        self.assertEqual(rt["showcase_scene"], scene)
                        for k in (
                            "preset",
                            "size",
                            "lift",
                            "gamma",
                            "gain",
                            "contrast",
                            "saturation",
                            "warmth",
                            "highlight_rolloff",
                        ):
                            self.assertEqual(rt["synth_lut"][k], sl[k])

        # 2. Backward compatibility: legacy Studio/Toybox payloads without Phase 1.8-2.0 keys get clean defaults
        legacy_studio = {"preset": "tsubasa_hd2d_noon", "pitch_tilt_deg": 28.0}
        toy_legacy = toybox.studio_preset_to_toybox_look(legacy_studio)
        self.assertEqual(toy_legacy["weather_mood"], "clear_day")
        self.assertEqual(toy_legacy["showcase_scene"], "dribble")
        self.assertEqual(toy_legacy["synth_lut"]["preset"], "classic_neutral")
        self.assertEqual(toy_legacy["synth_lut"]["size"], 17)

        legacy_toy = {
            "schema": toybox.LOOK_SCHEMA,
            "look_name": "legacy_v1",
            "tilt_deg": 22.0,
            "weather_mood": "sunset",
        }
        rt_legacy = toybox.toybox_look_to_studio_preset(legacy_toy)
        self.assertEqual(rt_legacy["weather_mood"], "golden_sunset")
        self.assertEqual(rt_legacy["showcase_scene"], "dribble")
        self.assertEqual(rt_legacy["synth_lut"]["preset"], "classic_neutral")
        self.assertEqual(rt_legacy["synth_lut"]["size"], 17)

        # 3. Flat synth_lut_preset / synth_lut_size + numeric clamping on Toybox->Studio
        flat_studio = {
            "preset": "custom",
            "pitch_tilt_deg": 24.0,
            "synth_lut_preset": "championship_night",
            "synth_lut_size": 33,
        }
        toy_flat = toybox.studio_preset_to_toybox_look(flat_studio)
        self.assertEqual(toy_flat["synth_lut"]["preset"], "championship_night")
        self.assertEqual(toy_flat["synth_lut"]["size"], 33)
        self.assertEqual(toy_flat["synth_lut"]["lift"], [-0.024, -0.004, 0.036])

        unclamped_toy = toybox.make_default_look()
        unclamped_toy["synth_lut"] = {
            "preset": "stadium_golden_hour",
            "size": 999,
            "lift": [-2.0, 0.0, 2.0],
            "gamma": [0.05, 1.0, 9.0],
            "gain": [0.0, 1.0, 5.0],
            "contrast": 9.0,
            "saturation": -3.0,
            "warmth": 4.0,
            "highlight_rolloff": 2.5,
        }
        clamped_rt = toybox.toybox_look_to_studio_preset(unclamped_toy)
        self.assertEqual(clamped_rt["synth_lut"]["size"], 65)
        self.assertEqual(clamped_rt["synth_lut"]["lift"], [-0.5, 0.0, 0.5])
        self.assertEqual(clamped_rt["synth_lut"]["gamma"], [0.25, 1.0, 3.0])
        self.assertEqual(clamped_rt["synth_lut"]["gain"], [0.25, 1.0, 2.5])
        self.assertAlmostEqual(clamped_rt["synth_lut"]["contrast"], 1.8, places=4)
        self.assertAlmostEqual(clamped_rt["synth_lut"]["saturation"], 0.0, places=4)
        self.assertAlmostEqual(clamped_rt["synth_lut"]["warmth"], 1.0, places=4)
        self.assertAlmostEqual(clamped_rt["synth_lut"]["highlight_rolloff"], 1.0, places=4)


class StudioToyboxBridgeQtTests(unittest.TestCase):
    def test_offscreen_qt_studio_seeding_and_toybox_import(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]

        app = QApplication.instance() or QApplication(sys.argv[:1])
        window = studio.create_window(studio.StudioController(studio.StudioProject.new()), REPO_ROOT)
        self.addCleanup(window.close)

        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget
        self.assertTrue(hasattr(sw, "open_hd2d_toybox_button"))
        self.assertTrue(hasattr(sw, "import_hd2d_toybox_button"))
        self.assertEqual(sw.open_hd2d_toybox_button.parent(), sw.import_hd2d_toybox_button.parent())

        # Seed Toybox Look Slot A from Studio's active Night Floodlight preset
        sw._set_hd2d_look_bundle_preset_combo("tsubasa_hd2d_night_floodlight", sync_spins=True)
        app.processEvents()

        toy_win = sw.open_hd2d_lookdev_toybox()
        try:
            self.assertEqual(toy_win.look_a["schema"], toybox.LOOK_SCHEMA)
            self.assertEqual(toy_win.look_a["weather_mood"], "night_floodlight")
            self.assertAlmostEqual(toy_win.look_a["tilt_deg"], 26.0, places=2)
            self.assertAlmostEqual(toy_win.look_a["aperture_blur"], 0.64, places=2)
            self.assertAlmostEqual(toy_win.look_a["shadow_opacity"], 0.68, places=2)
            self.assertAlmostEqual(toy_win.look_a["contrast"], 1.18, places=2)
            self.assertAlmostEqual(toy_win.look_a["saturation"], 1.18, places=2)
            self.assertEqual(toy_win.mood_combo.currentText(), "night_floodlight")
        finally:
            toy_win.close()

        # Import an external Toybox Look JSON saved outside Git onto Studio controls (offline)
        with tempfile.TemporaryDirectory(prefix="captain_bridge_qt_") as tmp:
            troot = Path(tmp)
            cube_path = _write_minimal_cube(troot / "golden_bridge.cube")
            sample_look = toybox.make_default_look()
            sample_look.update(toybox.MOOD_STARTERS["golden_sunset"])
            sample_look.update(
                {
                    "look_name": "golden_bridge_test",
                    "tilt_deg": 33.5,
                    "fov_deg": 35.0,
                    "camera_height": 1.75,
                    "focal_distance": 0.40,
                    "aperture_blur": 0.77,
                    "shadow_opacity": 0.81,
                    "shadow_softness": 0.55,
                    "contrast": 1.24,
                    "saturation": 1.35,
                    "warmth": 0.45,
                    "lut_cube_path": str(cube_path),
                }
            )
            ext_json = troot / "golden_bridge_look.json"
            saved_json = toybox.save_look_json_outside_repo(ext_json, sample_look, repo_root=REPO_ROOT)

            imp = sw.import_toybox_look_json(saved_json)
            self.assertTrue(imp["ok"], imp)
            self.assertTrue(imp["applied_offline"])
            self.assertEqual(imp["lut_cube_path"], str(cube_path))
            self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 33.5, places=2)
            self.assertAlmostEqual(sw.hd2d_fov_spin.value(), 35.0, places=2)
            self.assertAlmostEqual(sw.hd2d_dof_strength_spin.value(), 0.77, places=2)
            self.assertAlmostEqual(sw.hd2d_ground_shadow_spin.value(), 0.81, places=2)
            self.assertAlmostEqual(sw.hd2d_shadow_softness_spin.value(), 0.55, places=2)
            self.assertAlmostEqual(sw.hd2d_cg_contrast_spin.value(), 1.24, places=2)
            self.assertAlmostEqual(sw.hd2d_cg_saturation_spin.value(), 1.35, places=2)
            self.assertEqual(sw.hd2d_look_bundle_name_edit.text(), "golden_bridge_test")

            # Re-opening Toybox carries the imported Studio look + valid .cube LUT path into Slot A
            toy_win2 = sw.open_hd2d_lookdev_toybox()
            try:
                self.assertAlmostEqual(toy_win2.look_a["tilt_deg"], 33.5, places=2)
                self.assertEqual(toy_win2.look_a["lut_cube_path"], str(cube_path))
            finally:
                toy_win2.close()

            # Atomic error handling: invalid schema leaves Studio spinboxes untouched
            bad_json = troot / "bad_toybox.json"
            bad_json.write_text(json.dumps({"schema": "bad.schema.v0", "tilt_deg": 5.0}), encoding="utf-8")
            bad_res = sw.import_toybox_look_json(bad_json)
            self.assertFalse(bad_res["ok"])
            self.assertAlmostEqual(sw.hd2d_pitch_tilt_spin.value(), 33.5, places=2)

        self.assertEqual(window.tabs.count(), 7)

    def test_offscreen_qt_phase21_bidirectional_state_roundtrip_and_lockout(self) -> None:
        from unittest import mock

        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]

        app = QApplication.instance() or QApplication(sys.argv[:1])
        window = studio.create_window(studio.StudioController(studio.StudioProject.new()), REPO_ROOT)
        self.addCleanup(window.close)
        self.assertEqual(window.tabs.count(), 7)
        sw = window.supervisor_widget

        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            # 1. Set Phase 1.8-2.0 controls in Studio and verify payload + seeding into Toybox
            sw._set_hd2d_weather_mood_combo("snow")
            sw._set_hd2d_showcase_scene_combo("special_shot")
            sw._set_synth_lut_inputs(
                {
                    "preset": "retro_crt_warm",
                    "size": 33,
                    "lift": [-0.018, 0.005, 0.024],
                    "gamma": [1.10, 1.02, 0.90],
                    "gain": [1.16, 1.00, 0.85],
                    "contrast": 1.18,
                    "saturation": 1.25,
                    "warmth": 0.36,
                    "highlight_rolloff": 0.62,
                }
            )
            app.processEvents()

            payload = sw.current_hd2d_look_payload()
            self.assertEqual(payload["weather_mood"], "snow")
            self.assertEqual(payload["showcase_scene"], "special_shot")
            self.assertEqual(payload["synth_lut"]["preset"], "retro_crt_warm")
            self.assertEqual(payload["synth_lut"]["size"], 33)
            self.assertEqual(payload["synth_lut"]["lift"], [-0.018, 0.005, 0.024])
            self.assertAlmostEqual(payload["synth_lut"]["highlight_rolloff"], 0.62, places=3)

            toy_win = sw.open_hd2d_lookdev_toybox()
            try:
                self.assertEqual(toy_win.look_a["weather_mood"], "snow")
                self.assertEqual(toy_win.weather_tod_combo.currentText(), "snow")
                self.assertEqual(toy_win.showcase_scene, "special_shot")
                self.assertEqual(toy_win.scene_combo.currentText(), "special_shot")
                self.assertEqual(toy_win.lut_synth_params["preset"], "retro_crt_warm")
                self.assertEqual(toy_win.lut_synth_params["size"], 33)
                self.assertEqual(toy_win.lut_synth_preset_combo.currentData(), "retro_crt_warm")
                self.assertEqual(toy_win.lut_synth_size_combo.currentData(), 33)
                self.assertEqual(toy_win.lut_synth_sliders["highlight_rolloff"].value(), 62)

                # 2. Mutate Phase 1.8-2.0 state inside Toybox, save outside repo, and import back to Studio
                toy_win.set_showcase_scene("keeper_save")
                toy_win.apply_weather_mood("sunset", apply_lut=False)
                toy_win.apply_lut_synth_preset("championship_night")
                toy_win.lut_synth_size_combo.setCurrentIndex(1)  # 33x33x33
                toy_win.lut_synth_sliders["warmth"].setValue(-28)
                toy_win.lut_synth_sliders["highlight_rolloff"].setValue(74)
                app.processEvents()

                with tempfile.TemporaryDirectory(prefix="captain_bridge_p21_") as tmp:
                    out_json = Path(tmp) / "toybox_roundtrip_p21.json"
                    saved_json = toybox.save_look_json_outside_repo(out_json, toy_win.look_a, repo_root=REPO_ROOT)

                    imp = sw.import_toybox_look_json(saved_json)
                    self.assertTrue(imp["ok"], imp)
                    self.assertEqual(sw.hd2d_weather_mood_combo.currentData(), "golden_sunset")
                    self.assertEqual(sw.hd2d_showcase_scene_combo.currentData(), "keeper_save")
                    self.assertEqual(sw.hd2d_synth_lut_preset_combo.currentData(), "championship_night")
                    self.assertEqual(sw.hd2d_synth_lut_size_combo.currentData(), 33)
                    self.assertAlmostEqual(sw.hd2d_synth_warmth_spin.value(), -0.28, places=3)
                    self.assertAlmostEqual(sw.hd2d_synth_rolloff_spin.value(), 0.74, places=3)

                    rt_payload = sw.current_hd2d_look_payload()
                    self.assertEqual(rt_payload["weather_mood"], "golden_sunset")
                    self.assertEqual(rt_payload["showcase_scene"], "keeper_save")
                    self.assertEqual(rt_payload["synth_lut"]["preset"], "championship_night")
                    self.assertEqual(rt_payload["synth_lut"]["size"], 33)
                    self.assertAlmostEqual(rt_payload["synth_lut"]["warmth"], -0.28, places=3)
                    self.assertAlmostEqual(rt_payload["synth_lut"]["highlight_rolloff"], 0.74, places=3)

                    # 3. Atomic rejection on invalid showcase_scene leaves Studio controls intact
                    bad_scene_json = Path(tmp) / "bad_scene.json"
                    bad_scene_doc = dict(toy_win.look_a)
                    bad_scene_doc["showcase_scene"] = "nonexistent_scene"
                    bad_scene_json.write_text(json.dumps(bad_scene_doc), encoding="utf-8")
                    bad_res = sw.import_toybox_look_json(bad_scene_json)
                    self.assertFalse(bad_res["ok"])
                    self.assertEqual(sw.hd2d_showcase_scene_combo.currentData(), "keeper_save")
                    self.assertEqual(sw.hd2d_weather_mood_combo.currentData(), "golden_sunset")
            finally:
                toy_win.close()
                app.processEvents()

        # 3b. Strict validation accepts valid Phase 1.8-2.0 Studio Look JSON and rejects invalid bounds/enums
        rt_ok = toybox.toybox_look_to_studio_preset(toybox.make_default_look())
        validated_ok, err_ok = sw._validate_hd2d_look_payload(rt_ok)
        self.assertIsNotNone(validated_ok, err_ok)
        for bad_obj in (
            {"preset": "custom", "weather_mood": "monsoon_bad"},
            {"preset": "custom", "showcase_scene": "bad_scene"},
            {"preset": "custom", "synth_lut": {"preset": "unknown_synth"}},
            {"preset": "custom", "synth_lut": {"size": 128}},
            {"preset": "custom", "synth_lut": {"lift": [1.5, 0.0, 0.0]}},
            {"preset": "custom", "synth_lut": {"highlight_rolloff": 0.2, "rolloff": 0.8}},
        ):
            parsed_bad, err_bad = sw._validate_hd2d_look_payload(bad_obj)
            self.assertIsNone(parsed_bad, f"Expected rejection for {bad_obj}")
            self.assertTrue(bool(err_bad))

        # 4. Classic Original -32001 lockout disables new controls and blocks live RPC mutation atomically
        sw._sync_controls_lock_state(connected=True, locked=True)
        self.assertFalse(sw.controls_group.isEnabled())
        self.assertFalse(sw.hd2d_weather_mood_combo.isEnabled())
        self.assertFalse(sw.hd2d_showcase_scene_combo.isEnabled())
        self.assertFalse(sw.hd2d_synth_lut_preset_combo.isEnabled())
        self.assertFalse(sw.hd2d_synth_lut_size_combo.isEnabled())
        self.assertFalse(sw.hd2d_synth_lift_r_spin.isEnabled())
        self.assertFalse(sw.open_hd2d_toybox_button.isEnabled())
        self.assertFalse(sw.import_hd2d_toybox_button.isEnabled())
        self.assertIn("-32001", sw.lock_banner.text())

        with mock.patch.object(sw.client, "_connected", True, create=True), mock.patch.object(
            type(sw.client), "connected", new_callable=mock.PropertyMock, return_value=True
        ), mock.patch.object(
            sw.client,
            "set_hd2d_camera",
            side_effect=studio.SupervisoryRpcError(-32001, "Classic Original locked"),
        ):
            locked_look = toybox.make_default_look()
            locked_look["weather_mood"] = "rain_derby"
            locked_look["showcase_scene"] = "goal_celebration"
            locked_res = sw.import_toybox_look_json(locked_look)
            self.assertFalse(locked_res["ok"])
            self.assertEqual(sw.hd2d_weather_mood_combo.currentData(), "golden_sunset")
            self.assertEqual(sw.hd2d_showcase_scene_combo.currentData(), "keeper_save")

        sw._sync_controls_lock_state(connected=False, locked=True)
        self.assertEqual(window.tabs.count(), 7)


if __name__ == "__main__":
    unittest.main(verbosity=2)
