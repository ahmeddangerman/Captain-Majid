#!/usr/bin/env python3
"""Unit & offscreen Qt/CLI integration tests for Phase 0 HD-2D Look-Dev Toybox."""

from __future__ import annotations

import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zlib

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import hd2d_lookdev_toybox as toybox  # noqa: E402


def _write_solid_rgba_png(path: Path, width: int, height: int, rgba: tuple[int, int, int, int]) -> None:
    """Write a minimal valid RGBA PNG without Pillow."""
    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    row = b"\x00" + bytes(rgba) * width
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(row * height, level=6)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b""))


class Hd2dLookDevToyboxTests(unittest.TestCase):
    def test_look_json_roundtrip_and_outside_git_guard(self) -> None:
        look = toybox.make_default_look()
        look.update(toybox.MOOD_STARTERS["night_floodlight"])
        look["lut_cube_path"] = "sunset.cube"

        inside_path = REPO_ROOT / "build" / "illegal_inside_repo_look.json"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.save_look_json_outside_repo(inside_path, look, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_out_") as tmp:
            ext_path = Path(tmp) / "sandbox" / "night_look.json"
            saved = toybox.save_look_json_outside_repo(ext_path, look, repo_root=REPO_ROOT)
            self.assertEqual(saved, Path(os.path.abspath(ext_path)))
            loaded = toybox.load_look_json(saved)
            self.assertEqual(loaded["schema"], toybox.LOOK_SCHEMA)
            self.assertEqual(loaded["weather_mood"], "night_floodlight")
            self.assertAlmostEqual(float(loaded["floodlight_intensity"]), 1.35, places=3)

    def test_asc_cdl_and_cube_export_outside_git_guard(self) -> None:
        look = toybox.make_default_look()
        look.update(toybox.MOOD_STARTERS["golden_sunset"])
        look["look_name"] = "sunset_cdl_test"

        illegal_cdl = REPO_ROOT / "build" / "illegal_inside_repo.cdl"
        illegal_cube = REPO_ROOT / "build" / "illegal_inside_repo.cube"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.save_cdl_outside_repo(illegal_cdl, look, repo_root=REPO_ROOT)
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.save_cube_lut_outside_repo(illegal_cube, look, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_cdl_") as tmp:
            troot = Path(tmp)
            cdl_path = troot / "resolve" / "sunset.cdl"
            cube_path = troot / "resolve" / "sunset.cube"
            saved_cdl = toybox.save_cdl_outside_repo(cdl_path, look, repo_root=REPO_ROOT)
            saved_cube = toybox.save_cube_lut_outside_repo(cube_path, look, size=5, repo_root=REPO_ROOT)

            root = ET.fromstring(saved_cdl.read_text(encoding="utf-8"))
            self.assertIn("urn:ASC:CDL:v1.01", root.tag)
            slope_el = root.find(".//{urn:ASC:CDL:v1.01}Slope")
            sat_el = root.find(".//{urn:ASC:CDL:v1.01}Saturation")
            self.assertIsNotNone(slope_el)
            self.assertIsNotNone(sat_el)
            self.assertEqual(len((slope_el.text or "").split()), 3)
            self.assertAlmostEqual(float(sat_el.text or "0"), 1.14, places=3)

            cube_lines = saved_cube.read_text(encoding="utf-8").splitlines()
            self.assertIn("LUT_3D_SIZE 5", cube_lines)
            self.assertEqual(len(cube_lines), 4 + 5 * 5 * 5)

    def test_hot_reload_signature_helper(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_toybox_sig_") as tmp:
            troot = Path(tmp)
            spr_dir = troot / "sprites"
            spr_dir.mkdir()
            png_p = spr_dir / "striker.png"
            _write_solid_rgba_png(png_p, 12, 16, (255, 0, 0, 255))
            lut_p = troot / "grade.cube"
            lut_p.write_text("TITLE \"A\"\nLUT_3D_SIZE 2\n", encoding="utf-8")

            sig1 = toybox.compute_hot_reload_signature(str(spr_dir), [str(lut_p)])
            _write_solid_rgba_png(png_p, 24, 32, (0, 255, 0, 255))
            sig2 = toybox.compute_hot_reload_signature(str(spr_dir), [str(lut_p)])
            self.assertNotEqual(sig1, sig2)

            lut_p.write_text("TITLE \"B\"\nLUT_3D_SIZE 2\n0 0 0\n", encoding="utf-8")
            sig3 = toybox.compute_hot_reload_signature(str(spr_dir), [str(lut_p)])
            self.assertNotEqual(sig2, sig3)

    def test_scan_sprite_folder_overrides_and_fallback_render(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_toybox_spr_") as tmp:
            troot = Path(tmp)
            spr_dir = troot / "sprites_2x"
            spr_dir.mkdir()
            _write_solid_rgba_png(spr_dir / "striker.png", 24, 32, (255, 64, 64, 255))
            _write_solid_rgba_png(spr_dir / "ball.png", 16, 16, (255, 255, 255, 255))

            scratch = troot / "scratch"
            scratch.mkdir()
            found = toybox.scan_sprite_folder_overrides(spr_dir, scratch)
            self.assertEqual(len(found), 2)
            self.assertEqual(found[0][0], 0)
            self.assertEqual((found[0][1], found[0][2]), (24, 32))
            self.assertTrue(found[0][3].is_file())

            out_bmp = troot / "fallback.bmp"
            stats = toybox.render_toybox_bmp(
                None,
                toybox.make_default_look(),
                toybox.make_default_look(),
                width=160,
                height=90,
                out_bmp=out_bmp,
            )
            self.assertTrue(stats["ok"])
            self.assertTrue(out_bmp.is_file())

    def test_native_toybox_binary_and_cube_lut_when_built(self) -> None:
        exe = toybox.find_toybox_binary()
        if exe is None:
            self.skipTest("captain-hd2d-toybox binary not compiled in active build directory")

        sc = subprocess.run(
            [str(exe), "--self-check"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        doc = json.loads(sc.stdout.strip())
        self.assertTrue(doc["all_checks_passed"], doc)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_native_") as tmp:
            troot = Path(tmp)
            lut_p = troot / "warm_test.cube"
            lut_p.write_text(
                "\n".join(
                    [
                        'TITLE "Warm Toybox Test"',
                        "LUT_3D_SIZE 2",
                        "0.05 0.00 0.00",
                        "1.00 0.00 0.00",
                        "0.05 1.00 0.00",
                        "1.00 1.00 0.00",
                        "0.05 0.00 0.90",
                        "1.00 0.00 0.90",
                        "0.05 1.00 0.90",
                        "1.00 1.00 0.90",
                    ]
                )
                + "\n",
                encoding="utf-8",
            )
            look_a = toybox.make_default_look()
            look_b = toybox.make_default_look()
            look_b.update(toybox.MOOD_STARTERS["rain_derby"])

            bmp_a = troot / "slot_a.bmp"
            bmp_split = troot / "split.bmp"
            st_a = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="slot_a",
                lut_override=str(lut_p),
                bursts=("dust", "spark"),
                frame_num=10,
                width=320,
                height=180,
                out_bmp=bmp_a,
            )
            st_split = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="split_wipe",
                split_ratio=0.5,
                frame_num=10,
                width=320,
                height=180,
                out_bmp=bmp_split,
            )
            self.assertTrue(st_a["ok"] and st_a["lut_applied"] and st_a["shadows_drawn"])
            self.assertGreater(st_a["active_particles"], 0)
            self.assertNotEqual(st_a["frame_hash"], st_split["frame_hash"])
            self.assertEqual(bmp_a.read_bytes()[:2], b"BM")
            self.assertEqual(bmp_split.read_bytes()[:2], b"BM")

            grid_proc = subprocess.run(
                [str(exe), "--pixel-grid", "--width", "240", "--height", "135"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
                check=True,
            )
            grid_stats = json.loads(grid_proc.stdout.strip())
            self.assertTrue(grid_stats["ok"])

    def test_pyside6_toybox_ui_when_installed(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import QEvent, QPointF, Qt  # type: ignore[import-not-found]
            from PySide6.QtGui import QMouseEvent  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            win.apply_mood_starter("golden_sunset")
            win.copy_a_to_b()
            win.trigger_burst("spark")
            stats = win.refresh_preview()
            self.assertTrue(stats["ok"])
            self.assertGreater(len(win._spin_controls), 10)

            # Zoom selector modes: 1x (640x360), 2x (1280x720), Fit
            win.set_zoom_mode("1x")
            self.assertEqual((win.preview_label.width(), win.preview_label.height()), (640, 360))
            win.set_zoom_mode("2x")
            self.assertEqual((win.preview_label.width(), win.preview_label.height()), (1280, 720))

            # Interactive mouse-drag Split-Wipe curtain + double-click reset
            win.compare_combo.setCurrentText("split_wipe")
            img_rect = win.preview_label.image_rect()
            drag_x = img_rect.left() + img_rect.width() * 0.25
            drag_y = img_rect.top() + img_rect.height() * 0.50
            press = QMouseEvent(
                QEvent.Type.MouseButtonPress,
                QPointF(drag_x, drag_y),
                QPointF(drag_x, drag_y),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.NoModifier,
            )
            move_x = img_rect.left() + img_rect.width() * 0.72
            move = QMouseEvent(
                QEvent.Type.MouseMove,
                QPointF(move_x, drag_y),
                QPointF(move_x, drag_y),
                Qt.MouseButton.NoButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.NoModifier,
            )
            rel = QMouseEvent(
                QEvent.Type.MouseButtonRelease,
                QPointF(move_x, drag_y),
                QPointF(move_x, drag_y),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.NoButton,
                Qt.KeyboardModifier.NoModifier,
            )
            win.preview_label.mousePressEvent(press)
            win.preview_label.mouseMoveEvent(move)
            win.preview_label.mouseReleaseEvent(rel)
            self.assertAlmostEqual(win.split_ratio, 0.72, delta=0.03)
            self.assertEqual(win.split_slider.value(), int(round(win.split_ratio * 100.0)))

            dbl = QMouseEvent(
                QEvent.Type.MouseButtonDblClick,
                QPointF(move_x, drag_y),
                QPointF(move_x, drag_y),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.NoModifier,
            )
            win.preview_label.mouseDoubleClickEvent(dbl)
            self.assertEqual(win.zoom_mode, "Fit")
            self.assertAlmostEqual(win.split_ratio, 0.50, delta=0.01)

            # Auto Hot-Reload watcher detects external PNG update safely
            with tempfile.TemporaryDirectory(prefix="captain_toybox_watch_") as tmp:
                spr_dir = Path(tmp) / "sprites"
                spr_dir.mkdir()
                png_p = spr_dir / "striker.png"
                _write_solid_rgba_png(png_p, 12, 16, (255, 40, 40, 255))
                win._active_look()["sprite_folder_override"] = str(spr_dir)
                win.set_auto_hot_reload(True)
                self.assertTrue(win.auto_reload_chk.isChecked())
                self.assertEqual(win.hot_reload_count, 0)
                _write_solid_rgba_png(png_p, 24, 32, (40, 255, 80, 255))
                self.assertTrue(win.poll_hot_reload())
                self.assertEqual(win.hot_reload_count, 1)
                win.set_auto_hot_reload(False)
        finally:
            win.close()
            app.processEvents()


if __name__ == "__main__":
    unittest.main(verbosity=2)
