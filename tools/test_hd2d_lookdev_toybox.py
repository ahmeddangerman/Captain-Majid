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


def _write_test_bmp(path: Path, width: int, height: int, pixel_fn, *, bpp: int = 24) -> None:
    """Write a 24-bit or 32-bit uncompressed BMP without Pillow."""
    bytes_per_px = bpp // 8
    row_stride = (width * bytes_per_px + 3) & ~3
    pixel_size = row_stride * height
    buf = bytearray(pixel_size)
    for y in range(height):
        row_off = y * row_stride
        for x in range(width):
            r, g, b = pixel_fn(x, y)
            off = row_off + x * bytes_per_px
            buf[off] = b
            buf[off + 1] = g
            buf[off + 2] = r
            if bpp == 32:
                buf[off + 3] = 255
    file_header = struct.pack("<2sIHHI", b"BM", 54 + pixel_size, 0, 0, 54)
    info_header = struct.pack("<IIIHHIIIIII", 40, width, height, 1, bpp, 0, pixel_size, 2835, 2835, 0, 0)
    path.write_bytes(file_header + info_header + bytes(buf))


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

    def test_compute_bmp_scope_metrics_pure_python_and_clipping(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_toybox_scopes_") as tmp:
            troot = Path(tmp)
            black_bmp = troot / "black.bmp"
            white_bmp = troot / "white.bmp"
            split_bmp = troot / "split32.bmp"

            _write_test_bmp(black_bmp, 16, 8, lambda _x, _y: (0, 0, 0), bpp=24)
            _write_test_bmp(white_bmp, 16, 8, lambda _x, _y: (255, 255, 255), bpp=32)
            _write_test_bmp(
                split_bmp,
                32,
                16,
                lambda x, _y: (240, 64, 32) if x < 16 else (32, 200, 120),
                bpp=32,
            )

            m_black = toybox.compute_bmp_scope_metrics(black_bmp, bins=64)
            self.assertEqual(m_black["pixel_count"], 128)
            self.assertEqual(m_black["r_hist"][0], 128)
            self.assertEqual(sum(m_black["luma_hist"]), 128)
            self.assertAlmostEqual(m_black["avg_luma"], 0.0, places=5)
            self.assertAlmostEqual(m_black["shadow_clip_pct"], 100.0, places=3)
            self.assertAlmostEqual(m_black["highlight_clip_pct"], 0.0, places=3)

            m_white = toybox.compute_bmp_scope_metrics(white_bmp, bins=64)
            self.assertEqual(m_white["r_hist"][-1], 128)
            self.assertAlmostEqual(m_white["avg_luma"], 1.0, places=5)
            self.assertAlmostEqual(m_white["shadow_clip_pct"], 0.0, places=3)
            self.assertAlmostEqual(m_white["highlight_clip_pct"], 100.0, places=3)

            m_split_1 = toybox.compute_bmp_scope_metrics(split_bmp, bins=32)
            m_split_2 = toybox.compute_bmp_scope_metrics(split_bmp, bins=32)
            self.assertEqual(m_split_1, m_split_2)
            self.assertEqual(len(m_split_1["r_hist"]), 32)
            self.assertEqual(sum(m_split_1["r_hist"]), 512)
            self.assertEqual(sum(m_split_1["g_hist"]), 512)
            self.assertEqual(sum(m_split_1["b_hist"]), 512)
            self.assertEqual(sum(sum(col) for col in m_split_1["luma_waveform"]), 512)
            self.assertAlmostEqual(m_split_1["shadow_clip_pct"], 0.0, places=3)
            self.assertAlmostEqual(m_split_1["highlight_clip_pct"], 0.0, places=3)

            bad_bmp = troot / "bad.bmp"
            bad_bmp.write_bytes(b"NOTABMP")
            with self.assertRaises(ValueError):
                toybox.compute_bmp_scope_metrics(bad_bmp)

    def test_asc_cdl_xml_roundtrip_and_xxe_rejection(self) -> None:
        for mood_name, starter in toybox.MOOD_STARTERS.items():
            look = toybox.make_default_look()
            look.update(starter)
            look["look_name"] = f"roundtrip_{mood_name}"
            cdl = toybox.look_to_asc_cdl(look)
            xml_text = toybox.format_asc_cdl_xml(cdl, description="Roundtrip test")
            parsed = toybox.import_asc_cdl_xml(xml_text)
            self.assertEqual(parsed["id"], look["look_name"])

            restored = toybox.apply_cdl_to_look(parsed, toybox.make_default_look())
            self.assertAlmostEqual(restored["contrast"], look["contrast"], places=3)
            self.assertAlmostEqual(restored["saturation"], look["saturation"], places=3)
            self.assertAlmostEqual(restored["warmth"], look["warmth"], places=3)
            self.assertAlmostEqual(restored["ambient_r"], look["ambient_r"], places=3)
            self.assertAlmostEqual(restored["ambient_g"], look["ambient_g"], places=3)
            self.assertAlmostEqual(restored["ambient_b"], look["ambient_b"], places=3)

        # Unnamespaced DaVinci CDL with non-unit Power
        custom_xml = """<?xml version="1.0" encoding="UTF-8"?>
        <ColorDecisionList>
            <ColorDecision>
                <ColorCorrection id="resolve_warm">
                    <SOPNode>
                        <Slope>1.15 1.00 0.90</Slope>
                        <Offset>0.02 0.00 -0.02</Offset>
                        <Power>0.98 1.00 1.05</Power>
                    </SOPNode>
                    <SatNode>
                        <Saturation>1.25</Saturation>
                    </SatNode>
                </ColorCorrection>
            </ColorDecision>
        </ColorDecisionList>
        """
        custom_cdl = toybox.import_asc_cdl_xml(custom_xml)
        custom_look = toybox.apply_cdl_to_look(custom_cdl, toybox.make_default_look())
        self.assertEqual(custom_look["look_name"], "resolve_warm")
        self.assertGreater(custom_look["warmth"], 0.1)
        self.assertAlmostEqual(custom_look["saturation"], 1.25, places=3)

        # XXE / DOCTYPE / ENTITY / malformed rejection
        xxe_xml = '<?xml version="1.0"?><!DOCTYPE foo [<!ENTITY xxe SYSTEM "file:///etc/passwd">]><ColorDecisionList/>'
        with self.assertRaisesRegex(ValueError, "DOCTYPE|ENTITY"):
            toybox.import_asc_cdl_xml(xxe_xml)
        for bad_xml in (
            "",
            "<NotCdl/>",
            "<ColorDecisionList><ColorCorrection id='x'/></ColorDecisionList>",
            "<ColorDecisionList><ColorCorrection id='x'><SOPNode><Slope>1 2</Slope></SOPNode></ColorCorrection></ColorDecisionList>",
            "<ColorDecisionList><ColorCorrection id='x'><SOPNode><Slope>-0.5 1 1</Slope></SOPNode></ColorCorrection></ColorDecisionList>",
            "<ColorDecisionList><ColorCorrection id='x'><SOPNode><Power>0 1 1</Power></SOPNode></ColorCorrection></ColorDecisionList>",
            "<ColorDecisionList><broken",
        ):
            with self.assertRaises(ValueError):
                toybox.import_asc_cdl_xml(bad_xml)

    def test_pyside6_phase06_scopes_cdl_gestures_and_snapshots(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import QEvent, QPoint, QPointF, Qt  # type: ignore[import-not-found]
            from PySide6.QtGui import QMouseEvent, QWheelEvent  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            win.refresh_preview()
            app.processEvents()

            # 1. Live Scopes panel & toggle
            self.assertTrue(win.scopes_chk.isChecked())
            self.assertIsNotNone(win.last_scope_metrics)
            self.assertEqual(len(win.last_scope_metrics["r_hist"]), 64)
            win.scopes_widget.repaint()
            win.scopes_chk.setChecked(False)
            self.assertFalse(win.scopes_widget.isVisible())
            win.scopes_chk.setChecked(True)
            self.assertTrue(win.scopes_widget.isVisible())

            # 2. Import .cdl XML button + roundtrip import into UI
            self.assertEqual(win.import_cdl_btn.text(), "Import .cdl XML...")
            sunset = toybox.make_default_look()
            sunset.update(toybox.MOOD_STARTERS["golden_sunset"])
            sunset["look_name"] = "ui_cdl_sunset"
            cdl_xml = toybox.format_asc_cdl_xml(toybox.look_to_asc_cdl(sunset))
            win.import_cdl_text(cdl_xml)
            self.assertAlmostEqual(win.look_a["warmth"], sunset["warmth"], places=3)
            self.assertAlmostEqual(win._spin_controls["warmth"].value(), sunset["warmth"], delta=0.01)

            # 3. Right-Drag & Alt+Left-Drag camera tilt/height + Mouse-Wheel DoF focal scrub
            tilt0 = float(win.look_a["tilt_deg"])
            height0 = float(win.look_a["camera_height"])
            r_press = QMouseEvent(
                QEvent.Type.MouseButtonPress,
                QPointF(200.0, 200.0),
                QPointF(200.0, 200.0),
                Qt.MouseButton.RightButton,
                Qt.MouseButton.RightButton,
                Qt.KeyboardModifier.NoModifier,
            )
            r_move = QMouseEvent(
                QEvent.Type.MouseMove,
                QPointF(220.0, 150.0),
                QPointF(220.0, 150.0),
                Qt.MouseButton.NoButton,
                Qt.MouseButton.RightButton,
                Qt.KeyboardModifier.NoModifier,
            )
            r_rel = QMouseEvent(
                QEvent.Type.MouseButtonRelease,
                QPointF(220.0, 150.0),
                QPointF(220.0, 150.0),
                Qt.MouseButton.RightButton,
                Qt.MouseButton.NoButton,
                Qt.KeyboardModifier.NoModifier,
            )
            win.preview_label.mousePressEvent(r_press)
            win.preview_label.mouseMoveEvent(r_move)
            win.preview_label.mouseReleaseEvent(r_rel)
            self.assertGreater(win.look_a["tilt_deg"], tilt0)
            self.assertGreater(win.look_a["camera_height"], height0)

            tilt1 = float(win.look_a["tilt_deg"])
            alt_press = QMouseEvent(
                QEvent.Type.MouseButtonPress,
                QPointF(200.0, 150.0),
                QPointF(200.0, 150.0),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.AltModifier,
            )
            alt_move = QMouseEvent(
                QEvent.Type.MouseMove,
                QPointF(200.0, 190.0),
                QPointF(200.0, 190.0),
                Qt.MouseButton.NoButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.AltModifier,
            )
            alt_rel = QMouseEvent(
                QEvent.Type.MouseButtonRelease,
                QPointF(200.0, 190.0),
                QPointF(200.0, 190.0),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.NoButton,
                Qt.KeyboardModifier.AltModifier,
            )
            win.preview_label.mousePressEvent(alt_press)
            win.preview_label.mouseMoveEvent(alt_move)
            win.preview_label.mouseReleaseEvent(alt_rel)
            self.assertLess(win.look_a["tilt_deg"], tilt1)

            focal0 = float(win.look_a["focal_distance"])
            wheel_ev = QWheelEvent(
                QPointF(200.0, 180.0),
                QPointF(200.0, 180.0),
                QPoint(0, 0),
                QPoint(0, 240),
                Qt.MouseButton.NoButton,
                Qt.KeyboardModifier.ControlModifier,
                Qt.ScrollPhase.NoScrollPhase,
                False,
            )
            win.preview_label.wheelEvent(wheel_ev)
            self.assertGreater(win.look_a["focal_distance"], focal0)
            self.assertAlmostEqual(
                win._spin_controls["focal_distance"].value(),
                win.look_a["focal_distance"],
                delta=0.01,
            )

            # Unfocused spinbox ignores wheel safely
            unfocused_wheel = QWheelEvent(
                QPointF(10.0, 10.0),
                QPointF(10.0, 10.0),
                QPoint(0, 0),
                QPoint(0, 120),
                Qt.MouseButton.NoButton,
                Qt.KeyboardModifier.NoModifier,
                Qt.ScrollPhase.NoScrollPhase,
                False,
            )
            win._spin_controls["contrast"].clearFocus()
            win._spin_controls["contrast"].wheelEvent(unfocused_wheel)
            self.assertFalse(unfocused_wheel.isAccepted())

            # 4. 4-Slot Look Snapshot Shelf (save + click thumbnail recall into Look A / Look B)
            win.apply_mood_starter("night_floodlight")
            win.snap_save_btns[0].click()
            self.assertIsNotNone(win.snapshots[0])
            self.assertFalse(win.snap_thumb_btns[0].icon().isNull())

            win.apply_mood_starter("rain_derby")
            win.snap_save_btns[1].click()
            self.assertIsNotNone(win.snapshots[1])

            win.apply_mood_starter("clear_day")
            win.snap_target_combo.setCurrentText("Look A")
            win.snap_thumb_btns[0].click()
            self.assertEqual(win.look_a["weather_mood"], "night_floodlight")

            win.snap_target_combo.setCurrentText("Look B")
            win.snap_thumb_btns[1].click()
            self.assertEqual(win.look_b["weather_mood"], "rain_derby")
        finally:
            win.close()
            app.processEvents()


if __name__ == "__main__":
    unittest.main(verbosity=2)
