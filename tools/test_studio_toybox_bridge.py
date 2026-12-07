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


if __name__ == "__main__":
    unittest.main(verbosity=2)
