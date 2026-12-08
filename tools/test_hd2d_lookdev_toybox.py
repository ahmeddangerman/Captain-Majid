#!/usr/bin/env python3
"""Unit & offscreen Qt/CLI integration tests for Phase 0 HD-2D Look-Dev Toybox."""

from __future__ import annotations

import json
import math
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest import mock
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

            frag_p = troot / "custom.frag"
            frag_p.write_text(toybox.format_starter_custom_frag_shader(), encoding="utf-8")
            sig4 = toybox.compute_hot_reload_signature(str(spr_dir), [str(lut_p)], [str(frag_p)])
            self.assertNotEqual(sig3, sig4)
            frag_p.write_text(
                toybox.format_starter_custom_frag_shader().replace("0.35", "0.55"),
                encoding="utf-8",
            )
            sig5 = toybox.compute_hot_reload_signature(str(spr_dir), [str(lut_p)], [str(frag_p)])
            self.assertNotEqual(sig4, sig5)

    def test_starter_frag_format_and_outside_git_guard(self) -> None:
        src = toybox.format_starter_custom_frag_shader()
        self.assertTrue(src.startswith("#version 330 core"))
        self.assertIn("FragColor", src)
        self.assertIn("void main()", src)
        self.assertNotIn("__", src)

        illegal_frag = REPO_ROOT / "build" / "illegal_inside_repo.frag"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.save_starter_frag_outside_repo(illegal_frag, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_frag_") as tmp:
            ext_frag = Path(tmp) / "shaders" / "starter.frag"
            saved = toybox.save_starter_frag_outside_repo(ext_frag, repo_root=REPO_ROOT)
            self.assertEqual(saved, Path(os.path.abspath(ext_frag)))
            self.assertEqual(saved.read_text(encoding="utf-8"), src)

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
            self.assertIn(grid_stats["active_backend"], ("gl33", "cpu"))

            # Backend selection parity: --backend cpu vs auto/gl33 & invalid backend error
            bmp_cpu = troot / "backend_cpu.bmp"
            bmp_auto = troot / "backend_auto.bmp"
            st_cpu = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="split_wipe",
                split_ratio=0.45,
                backend="cpu",
                lut_override=str(lut_p),
                width=192,
                height=108,
                out_bmp=bmp_cpu,
            )
            st_auto = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="split_wipe",
                split_ratio=0.45,
                backend="auto",
                lut_override=str(lut_p),
                width=192,
                height=108,
                out_bmp=bmp_auto,
            )
            self.assertEqual(st_cpu["requested_backend"], "cpu")
            self.assertEqual(st_cpu["active_backend"], "cpu")
            self.assertEqual(st_auto["requested_backend"], "auto")
            self.assertIn(st_auto["active_backend"], ("gl33", "cpu"))

            if st_auto["active_backend"] == "gl33":
                bmp_gl = troot / "backend_gl33.bmp"
                st_gl = toybox.render_toybox_bmp(
                    exe,
                    look_a,
                    look_b,
                    compare_mode="split_wipe",
                    split_ratio=0.45,
                    backend="gl33",
                    lut_override=str(lut_p),
                    width=192,
                    height=108,
                    out_bmp=bmp_gl,
                )
                self.assertEqual(st_gl["active_backend"], "gl33")
                w_c, h_c, bgr_c = toybox._read_bmp_top_down_bgr24(bmp_cpu)
                w_g, h_g, bgr_g = toybox._read_bmp_top_down_bgr24(bmp_gl)
                self.assertEqual((w_c, h_c), (w_g, h_g))
                worst_diff = max(abs(a - b) for a, b in zip(bgr_c, bgr_g))
                self.assertLessEqual(worst_diff, 3)

            bad_cli = subprocess.run(
                [str(exe), "--backend", "invalid_backend"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
            )
            self.assertNotEqual(bad_cli.returncode, 0)
            with self.assertRaises(ValueError):
                toybox.normalize_toybox_backend("vulkan")

            # Custom .frag CLI (--custom-glsl) valid + invalid atomic failure
            frag_p = troot / "cli_custom.frag"
            frag_p.write_text(
                "#version 330 core\n"
                "in vec2 vTexCoord;\n"
                "out vec4 FragColor;\n"
                "uniform sampler2D uSceneTex;\n"
                "void main() {\n"
                "    vec4 c = texture(uSceneTex, vTexCoord);\n"
                "    FragColor = vec4(1.0 - c.rgb, c.a);\n"
                "}\n",
                encoding="utf-8",
            )
            if st_auto["active_backend"] == "gl33":
                bmp_frag = troot / "cli_frag.bmp"
                st_frag = toybox.render_toybox_bmp(
                    exe,
                    look_a,
                    look_b,
                    compare_mode="slot_a",
                    backend="gl33",
                    custom_glsl_override=str(frag_p),
                    width=192,
                    height=108,
                    out_bmp=bmp_frag,
                )
                self.assertTrue(st_frag["ok"])
                self.assertTrue(st_frag["custom_shader_active"])
                self.assertNotEqual(st_frag["frame_hash"], st_auto["frame_hash"])

            bad_frag_p = troot / "bad_cli.frag"
            bad_frag_p.write_text("#version 330 core\nvoid main() { FragColor = broken_symbol; }\n", encoding="utf-8")
            bad_frag_cli = subprocess.run(
                [str(exe), "--custom-glsl", str(bad_frag_p)],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
            )
            self.assertNotEqual(bad_frag_cli.returncode, 0)
            self.assertTrue(bool((bad_frag_cli.stderr or "").strip()))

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

    def test_mood_contact_sheet_pure_python_and_outside_git_guard(self) -> None:
        look = toybox.make_default_look()
        look["look_name"] = "custom_cam"
        look["tilt_deg"] = 31.5
        look["fov_deg"] = 48.0
        look["focal_distance"] = 0.67
        look["shadows_enabled"] = False
        look["lut_intensity"] = 0.60

        illegal_bmp = REPO_ROOT / "build" / "illegal_sheet.bmp"
        illegal_png = REPO_ROOT / "build" / "illegal_sheet.png"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_mood_contact_sheet_outside_repo(illegal_bmp, look, repo_root=REPO_ROOT)
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_mood_contact_sheet_outside_repo(illegal_png, look, repo_root=REPO_ROOT)

        for mood in toybox.MOOD_CONTACT_SHEET_ORDER:
            variant = toybox.build_mood_variant_look(look, mood)
            self.assertEqual(variant["weather_mood"], mood)
            self.assertAlmostEqual(variant["tilt_deg"], 31.5, places=3)
            self.assertAlmostEqual(variant["fov_deg"], 48.0, places=3)
            self.assertAlmostEqual(variant["focal_distance"], 0.67, places=3)
            self.assertFalse(variant["shadows_enabled"])
            self.assertAlmostEqual(variant["lut_intensity"], 0.60, places=3)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_sheet_") as tmp:
            troot = Path(tmp)
            # Test both pure-Python fallback composition (toybox_exe=None) and native binary when available.
            for label, exe in [("fallback", None), ("active", toybox.find_toybox_binary())]:
                if label == "active" and exe is None:
                    continue
                sheet_bmp = troot / f"sheet_{label}.bmp"
                res = toybox.export_mood_contact_sheet_outside_repo(
                    sheet_bmp,
                    look,
                    toybox_exe=exe,
                    tile_width=240,
                    tile_height=135,
                    gap=6,
                    also_png=True,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(res["ok"])
                self.assertEqual(res["width"], 240 * 2 + 6 * 3)
                self.assertEqual(res["height"], 135 * 2 + 6 * 3)
                self.assertEqual(res["moods"], list(toybox.MOOD_CONTACT_SHEET_ORDER))
                self.assertTrue(sheet_bmp.is_file())
                self.assertEqual(sheet_bmp.read_bytes()[:2], b"BM")

                w, h, bgr = toybox._read_bmp_top_down_bgr24(sheet_bmp)
                self.assertEqual((w, h), (res["width"], res["height"]))

                # Verify all 4 quadrants have distinct pixel content.
                quad_samples: list[bytes] = []
                for idx in range(4):
                    col = idx % 2
                    row = idx // 2
                    qx = 6 + col * (240 + 6) + 120
                    qy = 6 + row * (135 + 6) + 90
                    off = (qy * w + qx) * 3
                    quad_samples.append(bytes(bgr[off : off + 30]))
                self.assertEqual(len(set(quad_samples)), 4, f"Expected 4 distinct mood quadrants ({label})")

                if res["png_path"] is not None:
                    png_p = Path(res["png_path"])
                    self.assertTrue(png_p.is_file())
                    self.assertEqual(png_p.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")

    def test_resolve_look_bundle_export_and_outside_git_guard(self) -> None:
        look = toybox.make_default_look()
        look.update(toybox.MOOD_STARTERS["night_floodlight"])
        look["look_name"] = "derby_night_bundle"
        look["tilt_deg"] = 27.5
        look["focal_distance"] = 0.61

        illegal_dir = REPO_ROOT / "build" / "illegal_resolve_bundle"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_resolve_look_bundle_outside_repo(illegal_dir, look, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_bundle_") as tmp:
            bundle_dir = Path(tmp) / "derby_night_resolve"
            res = toybox.export_resolve_look_bundle_outside_repo(
                bundle_dir,
                look,
                toybox_exe=toybox.find_toybox_binary(),
                still_width=1280,
                still_height=720,
                lut_size=5,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(res["ok"])
            files = res["files"]
            spec_p = Path(files["look_spec"])
            cube_p = Path(files["grade_cube"])
            cdl_p = Path(files["grade_cdl"])
            still_p = Path(files["toybox_still"])
            readme_p = Path(files["readme"])
            for p in (spec_p, cube_p, cdl_p, still_p, readme_p):
                self.assertTrue(p.is_file(), f"Missing Resolve bundle file: {p}")

            loaded_spec = toybox.load_look_json(spec_p)
            self.assertEqual(loaded_spec["look_name"], "derby_night_bundle")
            self.assertAlmostEqual(loaded_spec["tilt_deg"], 27.5, places=3)
            self.assertAlmostEqual(loaded_spec["focal_distance"], 0.61, places=3)

            cube_lines = cube_p.read_text(encoding="utf-8").splitlines()
            self.assertIn("LUT_3D_SIZE 5", cube_lines)
            self.assertEqual(len(cube_lines), 4 + 5 * 5 * 5)

            parsed_cdl = toybox.load_cdl_xml_file(cdl_p)
            roundtrip = toybox.apply_cdl_to_look(parsed_cdl, toybox.make_default_look())
            self.assertAlmostEqual(roundtrip["contrast"], look["contrast"], places=3)
            self.assertAlmostEqual(roundtrip["saturation"], look["saturation"], places=3)
            self.assertAlmostEqual(roundtrip["warmth"], look["warmth"], places=3)

            self.assertEqual(still_p.read_bytes()[:2], b"BM")
            still_metrics = toybox.compute_bmp_scope_metrics(still_p, bins=32)
            self.assertEqual((still_metrics["width"], still_metrics["height"]), (1280, 720))

            readme_txt = readme_p.read_text(encoding="utf-8")
            self.assertIn("toybox_still.bmp", readme_txt)
            self.assertIn("grade.cube", readme_txt)
            self.assertIn("grade.cdl", readme_txt)
            self.assertIn("Import .cdl XML...", readme_txt)

    def test_jsonrpc_loopback_roundtrip_and_errors(self) -> None:
        received_requests: list[dict] = []
        mode = {"kind": "ok"}

        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.bind(("127.0.0.1", 0))
        srv.listen(8)
        port = srv.getsockname()[1]
        stop_evt = threading.Event()

        def serve() -> None:
            srv.settimeout(0.1)
            while not stop_evt.is_set():
                try:
                    conn, _addr = srv.accept()
                except TimeoutError:
                    continue
                except OSError:
                    break
                with conn:
                    buf = bytearray()
                    while True:
                        chunk = conn.recv(4096)
                        if not chunk:
                            break
                        buf.extend(chunk)
                        if b"\n" in chunk:
                            break
                    if buf:
                        req_obj = json.loads(buf.decode("utf-8").strip())
                        received_requests.append(req_obj)
                    k = mode["kind"]
                    if k == "ok":
                        payload = json.dumps({"jsonrpc": "2.0", "id": 1, "result": {"accepted": True}}) + "\n"
                        mid = len(payload) // 2
                        conn.sendall(payload[:mid].encode("utf-8"))
                        conn.sendall(payload[mid:].encode("utf-8"))
                    elif k == "rpc_error":
                        payload = json.dumps(
                            {"jsonrpc": "2.0", "id": 1, "error": {"code": -32601, "message": "Method not found"}}
                        ) + "\n"
                        conn.sendall(payload.encode("utf-8"))
                    elif k == "empty":
                        pass
                    elif k == "malformed":
                        conn.sendall(b"{not-valid-json\n")

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        try:
            look = toybox.make_default_look()
            look.update(toybox.MOOD_STARTERS["golden_sunset"])
            look["look_name"] = "rpc_sunset_check"
            look["tilt_deg"] = 29.0
            look["fov_deg"] = 46.0
            look["camera_height"] = 1.65
            look["focal_distance"] = 0.58
            look["aperture_blur"] = 0.64
            look["far_falloff"] = 0.31
            look["bloom_threshold"] = 0.66
            look["bloom_intensity"] = 0.51
            look["shadow_opacity"] = 0.71
            look["shadow_softness"] = 0.49

            res_ok = toybox.push_look_to_live_host_rpc(look, port=port)
            self.assertTrue(res_ok["ok"], res_ok)
            self.assertEqual(res_ok["response"]["result"], {"accepted": True})
            self.assertEqual(len(received_requests), 1)
            req = received_requests[-1]
            self.assertEqual(req["jsonrpc"], "2.0")
            self.assertEqual(req["method"], "apply_hd2d_look_bundle")
            params = req["params"]
            self.assertEqual(params["name"], "rpc_sunset_check")

            cam = params["hd2d_camera"]
            self.assertAlmostEqual(cam["pitch_tilt_deg"], 29.0, places=4)
            self.assertAlmostEqual(cam["fov_deg"], 46.0, places=4)
            self.assertAlmostEqual(cam["camera_height"], 1.65, places=4)
            self.assertAlmostEqual(cam["dof_focal_distance"], 0.58, places=4)
            self.assertAlmostEqual(cam["dof_strength"], 0.64, places=4)
            self.assertAlmostEqual(cam["ground_shadow_opacity"], 0.71, places=4)
            self.assertAlmostEqual(cam["shadow_softness"], 0.49, places=4)
            self.assertAlmostEqual(cam["ambient_contrast"], look["contrast"], places=4)

            bloom = params["dof_bloom"]
            self.assertAlmostEqual(bloom["focal_y"], 0.58, places=4)
            self.assertAlmostEqual(bloom["focal_band"], 0.31, places=4)
            self.assertAlmostEqual(bloom["bloom_threshold"], 0.66, places=4)
            self.assertAlmostEqual(bloom["bloom_knee"], 0.51, places=4)

            cg = params["color_grade"]
            self.assertAlmostEqual(cg["contrast"], look["contrast"], places=4)
            self.assertAlmostEqual(cg["saturation"], look["saturation"], places=4)
            self.assertAlmostEqual(cg["vignette"], 0.18, places=4)
            self.assertAlmostEqual(cg["shadow_tint_r"], look["ambient_r"] * 0.12, places=4)
            self.assertAlmostEqual(cg["shadow_tint_g"], look["ambient_g"] * 0.12, places=4)
            self.assertAlmostEqual(cg["shadow_tint_b"], look["ambient_b"] * 0.14, places=4)

            # Disabled DoF / shadows zero out corresponding RPC strengths
            disabled_look = dict(look)
            disabled_look["dof_enabled"] = False
            disabled_look["shadows_enabled"] = False
            res_dis = toybox.push_look_to_live_host_rpc(disabled_look, port=port)
            self.assertTrue(res_dis["ok"])
            dis_cam = received_requests[-1]["params"]["hd2d_camera"]
            self.assertEqual(dis_cam["dof_strength"], 0.0)
            self.assertEqual(dis_cam["ground_shadow_opacity"], 0.0)

            mode["kind"] = "rpc_error"
            res_err = toybox.push_look_to_live_host_rpc(look, port=port)
            self.assertFalse(res_err["ok"])
            self.assertEqual(res_err["error"]["code"], -32601)

            mode["kind"] = "empty"
            res_empty = toybox.push_look_to_live_host_rpc(look, port=port)
            self.assertFalse(res_empty["ok"])

            mode["kind"] = "malformed"
            res_bad = toybox.push_look_to_live_host_rpc(look, port=port)
            self.assertFalse(res_bad["ok"])
        finally:
            stop_evt.set()
            srv.close()
            thread.join(timeout=2.0)

        # Unreachable port returns ok=False cleanly
        res_closed = toybox.push_look_to_live_host_rpc(toybox.make_default_look(), port=port)
        self.assertFalse(res_closed["ok"])

    def test_pyside6_phase07_contact_sheet_resolve_bundle_and_rpc_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            self.assertEqual(win.export_sheet_btn.text(), "Export 4-Mood Sheet...")
            self.assertEqual(win.export_resolve_bundle_btn.text(), "Export Resolve Bundle...")

            win.apply_mood_starter("golden_sunset")
            with tempfile.TemporaryDirectory(prefix="captain_toybox_ui_p07_") as tmp:
                troot = Path(tmp)
                sheet_res = win.export_mood_contact_sheet(
                    troot / "ui_sheet.bmp",
                    tile_width=200,
                    tile_height=112,
                    also_png=True,
                )
                self.assertTrue(sheet_res["ok"])
                self.assertTrue(Path(sheet_res["bmp_path"]).is_file())
                self.assertIsNotNone(sheet_res["png_path"])
                self.assertTrue(Path(sheet_res["png_path"]).is_file())
                self.assertIn("4-Mood Contact Sheet", win.status_label.text())

                bundle_res = win.export_resolve_bundle(
                    troot / "ui_resolve_bundle",
                    still_width=640,
                    still_height=360,
                    lut_size=5,
                )
                self.assertTrue(bundle_res["ok"])
                for fpath in bundle_res["files"].values():
                    self.assertTrue(Path(fpath).is_file())
                self.assertIn("Resolve Bundle", win.status_label.text())

            # Mock RPC UI feedback (error on closed ephemeral port, then ok on mock server)
            probe = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            probe.bind(("127.0.0.1", 0))
            closed_port = probe.getsockname()[1]
            probe.close()
            fail_res = win.push_to_live_host(port=closed_port)
            self.assertFalse(fail_res["ok"])
            self.assertIn("Live host not updated", win.status_label.text())

            srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            srv.bind(("127.0.0.1", 0))
            srv.listen(2)
            live_port = srv.getsockname()[1]

            def accept_one() -> None:
                with srv:
                    conn, _ = srv.accept()
                    with conn:
                        conn.recv(4096)
                        conn.sendall(b'{"jsonrpc":"2.0","id":1,"result":{"accepted":true}}\n')

            t = threading.Thread(target=accept_one, daemon=True)
            t.start()
            ok_res = win.push_to_live_host(port=live_port)
            t.join(timeout=2.0)
            self.assertTrue(ok_res["ok"])
            self.assertIn("Applied compatible Look fields", win.status_label.text())
        finally:
            win.close()
            app.processEvents()

    def test_toybox_sequence_export_deterministic_and_outside_git_guard(self) -> None:
        look = toybox.make_default_look()
        look.update(toybox.MOOD_STARTERS["night_floodlight"])
        look["look_name"] = "seq_night_check"

        illegal_dir = REPO_ROOT / "build" / "illegal_seq_dir"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_toybox_sequence_outside_repo(illegal_dir, look, frame_count=4, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_seq_") as tmp:
            troot = Path(tmp)
            # Verify frame_count clamps cleanly (0 -> 1, 999 -> 60 without rendering 999)
            clamped_min = toybox.export_toybox_sequence_outside_repo(
                troot / "clamp_min",
                look,
                toybox_exe=None,
                frame_count=0,
                width=160,
                height=90,
                repo_root=REPO_ROOT,
            )
            self.assertEqual(clamped_min["frame_count"], 1)
            self.assertTrue((troot / "clamp_min" / "seq_0001.bmp").is_file())

            exe = toybox.find_toybox_binary()
            seq_a = toybox.export_toybox_sequence_outside_repo(
                troot / "seq_a",
                look,
                toybox_exe=exe,
                frame_count=4,
                start_frame=10,
                width=240,
                height=135,
                fps=24.0,
                repo_root=REPO_ROOT,
            )
            seq_b = toybox.export_toybox_sequence_outside_repo(
                troot / "seq_b",
                look,
                toybox_exe=exe,
                frame_count=4,
                start_frame=10,
                width=240,
                height=135,
                fps=24.0,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(seq_a["ok"])
            self.assertEqual(seq_a["frame_count"], 4)
            manifest_p = Path(seq_a["manifest_path"])
            self.assertTrue(manifest_p.is_file())
            manifest = json.loads(manifest_p.read_text(encoding="utf-8"))
            self.assertEqual(manifest["schema"], toybox.SEQUENCE_MANIFEST_SCHEMA)
            self.assertEqual(manifest["sequence_pattern"], "seq_%04d.bmp")
            self.assertEqual(manifest["frame_count"], 4)
            self.assertEqual(manifest["start_frame_num"], 10)
            self.assertEqual(len(manifest["frames"]), 4)

            for idx in range(1, 5):
                fa = troot / "seq_a" / f"seq_{idx:04d}.bmp"
                fb = troot / "seq_b" / f"seq_{idx:04d}.bmp"
                self.assertTrue(fa.is_file())
                self.assertEqual(fa.read_bytes()[:2], b"BM")
                self.assertEqual(fa.read_bytes(), fb.read_bytes(), f"Non-deterministic sequence frame {idx}")

    def test_look_history_stack_undo_redo_dedup_and_cap(self) -> None:
        look_a0 = toybox.make_default_look()
        look_b0 = toybox.make_default_look()
        look_b0.update(toybox.MOOD_STARTERS["golden_sunset"])
        hist = toybox.LookHistoryStack(max_steps=32, initial_looks={"slot_a": look_a0, "slot_b": look_b0})

        self.assertFalse(hist.can_undo)
        self.assertFalse(hist.can_redo)
        # No-op duplicate push is ignored
        self.assertFalse(hist.push("slot_a", dict(look_a0)))
        self.assertEqual(hist.undo_count, 0)

        # Cross-slot edits
        look_a1 = dict(look_a0)
        look_a1["contrast"] = 1.35
        self.assertTrue(hist.push("slot_a", look_a1))
        self.assertFalse(hist.push("slot_a", dict(look_a1)))  # deduplicated

        look_b1 = dict(look_b0)
        look_b1["saturation"] = 0.65
        self.assertTrue(hist.push("slot_b", look_b1))

        look_a2 = dict(look_a1)
        look_a2["focal_distance"] = 0.80
        self.assertTrue(hist.push("slot_a", look_a2))
        self.assertEqual(hist.undo_count, 3)

        u1 = hist.undo()
        self.assertIsNotNone(u1)
        self.assertEqual(u1[0], "slot_a")
        self.assertAlmostEqual(u1[1]["focal_distance"], look_a0["focal_distance"], places=4)
        self.assertAlmostEqual(u1[1]["contrast"], 1.35, places=4)

        u2 = hist.undo()
        self.assertEqual(u2[0], "slot_b")
        self.assertAlmostEqual(u2[1]["saturation"], look_b0["saturation"], places=4)

        r1 = hist.redo()
        self.assertEqual(r1[0], "slot_b")
        self.assertAlmostEqual(r1[1]["saturation"], 0.65, places=4)

        # New edit after undo clears redo stack
        look_a3 = dict(look_a1)
        look_a3["warmth"] = -0.25
        self.assertTrue(hist.push("slot_a", look_a3))
        self.assertFalse(hist.can_redo)

        # Cap at 32 steps
        for step in range(40):
            edited = dict(look_a3)
            edited["tilt_deg"] = 10.0 + float(step) * 0.5
            self.assertTrue(hist.push("slot_a", edited))
        self.assertEqual(hist.undo_count, 32)

    def test_scan_external_look_library_filters_and_outside_git_guard(self) -> None:
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.scan_external_look_library(REPO_ROOT / "tools", repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_lib_") as tmp:
            troot = Path(tmp)
            self.assertEqual(toybox.scan_external_look_library(troot / "missing_dir", repo_root=REPO_ROOT), [])

            sub = troot / "resolve_pack"
            sub.mkdir()
            look = toybox.make_default_look()
            look.update(toybox.MOOD_STARTERS["rain_derby"])
            look["look_name"] = "rain_grade"
            toybox.save_look_json_outside_repo(troot / "rain_look.json", look, repo_root=REPO_ROOT)
            toybox.save_cube_lut_outside_repo(sub / "warm.cube", look, size=4, repo_root=REPO_ROOT)
            toybox.save_cdl_outside_repo(sub / "derby.cdl", look, repo_root=REPO_ROOT)
            # Non-Toybox JSON & non-grade files must be ignored cleanly.
            (troot / "sequence_manifest.json").write_text('{"schema": "other.v1"}\n', encoding="utf-8")
            (troot / "notes.txt").write_text("ignore me\n", encoding="utf-8")

            entries = toybox.scan_external_look_library(troot, repo_root=REPO_ROOT)
            self.assertEqual(len(entries), 3)
            kinds_by_rel = {e["rel_path"]: e["kind"] for e in entries}
            self.assertEqual(
                kinds_by_rel,
                {
                    "rain_look.json": "json",
                    "resolve_pack/derby.cdl": "cdl",
                    "resolve_pack/warm.cube": "cube",
                },
            )

    def test_pyside6_phase08_undo_library_shortcuts_and_sequence_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import Qt  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            self.assertEqual(win.export_sequence_btn.text(), "Export Sequence...")
            self.assertFalse(win.undo_btn.isEnabled())
            self.assertFalse(win.redo_btn.isEnabled())

            # 1. Undo / Redo via buttons & Ctrl+Z / Ctrl+Y shortcuts
            base_contrast = float(win.look_a["contrast"])
            win._spin_controls["contrast"].setValue(1.45)
            self.assertTrue(win.undo_btn.isEnabled())
            self.assertAlmostEqual(win.look_a["contrast"], 1.45, places=3)

            win.apply_mood_starter("night_floodlight")
            self.assertEqual(win.look_a["weather_mood"], "night_floodlight")

            QTest.keyClick(win, Qt.Key.Key_Z, Qt.KeyboardModifier.ControlModifier)
            app.processEvents()
            self.assertAlmostEqual(win.look_a["contrast"], 1.45, places=3)
            self.assertTrue(win.redo_btn.isEnabled())

            win.undo_btn.click()
            self.assertAlmostEqual(win.look_a["contrast"], base_contrast, places=3)

            QTest.keyClick(win, Qt.Key.Key_Y, Qt.KeyboardModifier.ControlModifier)
            app.processEvents()
            self.assertAlmostEqual(win.look_a["contrast"], 1.45, places=3)

            # 2. Keyboard shortcuts (1/2/3/4 View modes + Space Animate toggle)
            win.preview_label.setFocus()
            QTest.keyClick(win, Qt.Key.Key_1)
            self.assertEqual(win.compare_mode, "slot_a")
            QTest.keyClick(win, Qt.Key.Key_2)
            self.assertEqual(win.compare_mode, "slot_b")
            QTest.keyClick(win, Qt.Key.Key_3)
            self.assertEqual(win.compare_mode, "classic_original")
            QTest.keyClick(win, Qt.Key.Key_4)
            self.assertEqual(win.compare_mode, "split_wipe")

            self.assertFalse(win.play_anim_chk.isChecked())
            QTest.keyClick(win, Qt.Key.Key_Space)
            self.assertTrue(win.play_anim_chk.isChecked())
            QTest.keyClick(win, Qt.Key.Key_Space)
            self.assertFalse(win.play_anim_chk.isChecked())

            # Spinbox focus preserves digit entry instead of triggering view shortcut '1'
            win.set_compare_mode("split_wipe")
            tilt_spin = win._spin_controls["tilt_deg"]
            tilt_spin.setFocus()
            tilt_spin.selectAll()
            QTest.keyClick(tilt_spin.lineEdit(), Qt.Key.Key_1)
            app.processEvents()
            self.assertEqual(win.compare_mode, "split_wipe")
            win.preview_label.setFocus()

            # 3. External LUT / Preset Library Scanner in UI
            with tempfile.TemporaryDirectory(prefix="captain_toybox_ui_p08_") as tmp:
                troot = Path(tmp)
                lib_dir = troot / "library"
                lib_dir.mkdir()
                sunset = toybox.make_default_look()
                sunset.update(toybox.MOOD_STARTERS["golden_sunset"])
                sunset["look_name"] = "lib_sunset_preset"
                toybox.save_cube_lut_outside_repo(lib_dir / "a_grade.cube", sunset, size=4, repo_root=REPO_ROOT)
                toybox.save_cdl_outside_repo(lib_dir / "b_grade.cdl", sunset, repo_root=REPO_ROOT)
                toybox.save_look_json_outside_repo(lib_dir / "c_look.json", sunset, repo_root=REPO_ROOT)

                entries = win.set_external_library_folder(lib_dir)
                self.assertEqual(len(entries), 3)
                # Index 0 is placeholder, 1..3 are scanned entries
                self.assertEqual(win.library_combo.count(), 4)

                # Select .cube entry
                win.library_combo.setCurrentIndex(1)
                self.assertTrue(str(win.look_a.get("lut_cube_path", "")).endswith("a_grade.cube"))

                # Select .cdl entry
                win.library_combo.setCurrentIndex(2)
                self.assertAlmostEqual(win.look_a["warmth"], sunset["warmth"], places=3)

                # Add another .json and reload library
                night = toybox.make_default_look()
                night.update(toybox.MOOD_STARTERS["night_floodlight"])
                night["look_name"] = "lib_night_preset"
                toybox.save_look_json_outside_repo(lib_dir / "d_night.json", night, repo_root=REPO_ROOT)
                reloaded = win.reload_external_library()
                self.assertEqual(len(reloaded), 4)
                win.library_combo.setCurrentIndex(4)
                self.assertEqual(win.look_a["weather_mood"], "night_floodlight")

                # 4. DaVinci Resolve Image Sequence Export via UI method
                seq_dir = troot / "ui_seq"
                seq_res = win.export_sequence(seq_dir, frame_count=3, width=160, height=90)
                self.assertTrue(seq_res["ok"])
                self.assertEqual(seq_res["frame_count"], 3)
                self.assertTrue((seq_dir / "seq_0001.bmp").is_file())
                self.assertTrue((seq_dir / "seq_0003.bmp").is_file())
                self.assertTrue((seq_dir / "sequence_manifest.json").is_file())
                self.assertIn("Resolve sequence", win.status_label.text())

            # 5. Toolbar Backend selector & live active_backend status indicator
            combo_items = [win.backend_combo.itemText(i) for i in range(win.backend_combo.count())]
            self.assertEqual(combo_items, ["auto", "gpu gl33", "cpu"])
            st_cpu = win.set_backend_mode("cpu")
            self.assertTrue(st_cpu["ok"])
            self.assertEqual(win.active_backend, "cpu")
            self.assertIn("CPU Reference", win.backend_status_label.text())
            self.assertIn("CPU Reference", win.status_label.text())

            win.backend_combo.setCurrentText("auto")
            self.assertEqual(win.backend_mode, "auto")
            if win.active_backend == "gl33":
                self.assertEqual(win.backend_status_label.text(), "GPU: OpenGL 3.3")
                self.assertIn("GPU: OpenGL 3.3", win.status_label.text())
                win.backend_combo.setCurrentText("gpu gl33")
                self.assertEqual(win.backend_mode, "gl33")
                self.assertEqual(win.active_backend, "gl33")
                self.assertEqual(win.backend_status_label.text(), "GPU: OpenGL 3.3")
            else:
                self.assertIn("CPU Reference", win.backend_status_label.text())

            # 6. Phase 1.2 Custom GLSL .frag controls, export, atomic error & hot-reload
            self.assertEqual(win.load_frag_btn.text(), "Load Custom .frag...")
            self.assertEqual(win.clear_frag_btn.text(), "Clear .frag")
            self.assertEqual(win.export_starter_frag_btn.text(), "Export Starter .frag...")

            with tempfile.TemporaryDirectory(prefix="captain_toybox_ui_frag_") as ftmp:
                froot = Path(ftmp)
                exported_frag = win.export_starter_frag(froot / "starter_custom.frag")
                self.assertTrue(exported_frag.is_file())
                self.assertIn("Exported starter GLSL .frag", win.status_label.text())

                win.set_backend_mode("auto")
                win.set_compare_mode("slot_a")
                if win.active_backend == "gl33":
                    st_loaded = win.load_custom_frag(exported_frag)
                    self.assertTrue(st_loaded["ok"])
                    self.assertTrue(st_loaded.get("custom_shader_active"))
                    self.assertEqual(win.look_a["custom_glsl_path"], str(exported_frag))
                    self.assertIn("starter_custom.frag", win.custom_frag_label.text())

                    # Invalid .frag rolls back custom_glsl_path atomically in UI
                    bad_frag = froot / "broken.frag"
                    bad_frag.write_text("#version 330 core\nvoid main() { FragColor = invalid_var; }\n", encoding="utf-8")
                    st_bad = win.load_custom_frag(bad_frag)
                    self.assertFalse(st_bad["ok"])
                    self.assertEqual(win.look_a["custom_glsl_path"], str(exported_frag))

                    # Auto Hot-Reload detects external edit to active .frag
                    win.set_auto_hot_reload(True)
                    base_reloads = win.hot_reload_count
                    exported_frag.write_text(
                        toybox.format_starter_custom_frag_shader().replace("0.35", "0.60"),
                        encoding="utf-8",
                    )
                    self.assertTrue(win.poll_hot_reload())
                    self.assertEqual(win.hot_reload_count, base_reloads + 1)
                    win.set_auto_hot_reload(False)

                    win.clear_custom_frag()
                    self.assertEqual(win.look_a["custom_glsl_path"], "")
                    self.assertIn("Built-in HD-2D shader", win.custom_frag_label.text())
        finally:
            win.close()
            app.processEvents()

    def test_depth_map_mode_and_pick_focus_uv_cli_and_fallback(self) -> None:
        self.assertIn("depth_map", toybox.COMPARE_MODES)

        def_look = toybox.make_default_look()
        self.assertEqual(def_look["camera_view"], "ct2_eye_level")
        diorama_look = dict(def_look, camera_view="diorama_3d")
        d_sky = toybox.pick_focus_depth_at_uv(None, diorama_look, u=0.50, v=0.05)
        d_striker = toybox.pick_focus_depth_at_uv(None, diorama_look, u=0.46, v=0.59)
        d_defender = toybox.pick_focus_depth_at_uv(None, diorama_look, u=0.67, v=0.45)
        d_ball = toybox.pick_focus_depth_at_uv(None, diorama_look, u=0.56, v=0.67)
        self.assertTrue(d_sky["ok"] and d_sky["fallback"])
        self.assertGreaterEqual(d_sky["depth"], 0.90)
        self.assertAlmostEqual(d_striker["depth"], 0.49, places=2)
        self.assertAlmostEqual(d_defender["depth"], 0.62, places=2)
        self.assertAlmostEqual(d_ball["depth"], 0.48, places=2)

        low_tilt = dict(diorama_look, tilt_deg=4.0, camera_height=2.6)
        high_tilt = dict(diorama_look, tilt_deg=42.0, camera_height=0.65)
        d_low = toybox.pick_focus_depth_at_uv(None, low_tilt, u=0.50, v=0.32)["depth"]
        d_high = toybox.pick_focus_depth_at_uv(None, high_tilt, u=0.50, v=0.32)["depth"]
        self.assertLess(d_low, d_high)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_dof_fb_") as tmp:
            troot = Path(tmp)
            fb_depth_bmp = troot / "fb_depth.bmp"
            st_fb = toybox.render_toybox_bmp(
                None,
                diorama_look,
                diorama_look,
                compare_mode="depth_map",
                width=160,
                height=90,
                out_bmp=fb_depth_bmp,
            )
            self.assertTrue(st_fb["ok"])
            self.assertEqual(fb_depth_bmp.read_bytes()[:2], b"BM")

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        with tempfile.TemporaryDirectory(prefix="captain_toybox_dof_cli_") as tmp:
            troot = Path(tmp)
            bmp_slot_a = troot / "slot_a.bmp"
            bmp_depth = troot / "depth_map.bmp"
            st_a = toybox.render_toybox_bmp(
                exe,
                diorama_look,
                diorama_look,
                compare_mode="slot_a",
                width=240,
                height=135,
                out_bmp=bmp_slot_a,
            )
            st_dm = toybox.render_toybox_bmp(
                exe,
                diorama_look,
                diorama_look,
                compare_mode="depth_map",
                width=240,
                height=135,
                out_bmp=bmp_depth,
            )
            self.assertTrue(st_dm["ok"])
            self.assertNotEqual(st_dm["frame_hash"], st_a["frame_hash"])
            self.assertEqual(bmp_depth.read_bytes()[:2], b"BM")

            cli_striker = toybox.pick_focus_depth_at_uv(exe, diorama_look, u=0.46, v=0.59, width=240, height=135)
            cli_sky = toybox.pick_focus_depth_at_uv(exe, diorama_look, u=0.50, v=0.05, width=240, height=135)
            cli_near = toybox.pick_focus_depth_at_uv(exe, diorama_look, u=0.50, v=0.95, width=240, height=135)
            self.assertTrue(cli_striker["ok"])
            self.assertAlmostEqual(cli_striker["depth"], 0.49, delta=0.02)
            self.assertGreaterEqual(cli_sky["depth"], 0.90)
            self.assertLess(cli_near["depth"], 0.35)

            cli_low = toybox.pick_focus_depth_at_uv(exe, low_tilt, u=0.50, v=0.32, width=240, height=135)
            cli_high = toybox.pick_focus_depth_at_uv(exe, high_tilt, u=0.50, v=0.32, width=240, height=135)
            self.assertLess(cli_low["depth"], cli_high["depth"])

            bad_uv = subprocess.run(
                [str(exe), "--pick-focus-uv", "not_a_float", "0.5"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
            )
            self.assertNotEqual(bad_uv.returncode, 0)

    def test_pyside6_phase13_depth_map_and_focus_picker_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import QEvent, QPointF, Qt  # type: ignore[import-not-found]
            from PySide6.QtGui import QMouseEvent  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            combo_items = [win.compare_combo.itemText(i) for i in range(win.compare_combo.count())]
            self.assertEqual(combo_items, list(toybox.COMPARE_MODES))
            self.assertIn("depth_map", combo_items)

            # Shortcut '5' activates depth_map view cleanly
            win.preview_label.setFocus()
            QTest.keyClick(win, Qt.Key.Key_5)
            app.processEvents()
            self.assertEqual(win.compare_mode, "depth_map")
            self.assertEqual(win.compare_combo.currentText(), "depth_map")
            win.preview_label.repaint()

            # Shift+Left-Click on sky (far depth >= 0.90) snaps focal_distance with Undo/Redo
            base_focal = float(win.look_a["focal_distance"])
            rect = win.preview_label.image_rect()
            sky_x = rect.left() + rect.width() * 0.50
            sky_y = rect.top() + rect.height() * 0.05
            shift_click = QMouseEvent(
                QEvent.Type.MouseButtonPress,
                QPointF(sky_x, sky_y),
                QPointF(sky_x, sky_y),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.ShiftModifier,
            )
            win.preview_label.mousePressEvent(shift_click)
            app.processEvents()
            self.assertGreaterEqual(float(win.look_a["focal_distance"]), 0.88)
            self.assertAlmostEqual(
                win._spin_controls["focal_distance"].value(),
                float(win.look_a["focal_distance"]),
                delta=0.002,
            )
            self.assertIsNotNone(win.last_picked_uv)
            self.assertIn("depth", win.dof_inspector_label.text())

            # Toggleable "Pick Focus on Click" mode allows plain Left-Click focus snap onto striker (~0.49)
            self.assertEqual(win.pick_focus_chk.text(), "Pick Focus on Click")
            win.pick_focus_chk.setChecked(True)
            self.assertTrue(win.pick_focus_mode)
            striker_x = rect.left() + rect.width() * 0.46
            striker_y = rect.top() + rect.height() * 0.59
            plain_click = QMouseEvent(
                QEvent.Type.MouseButtonPress,
                QPointF(striker_x, striker_y),
                QPointF(striker_x, striker_y),
                Qt.MouseButton.LeftButton,
                Qt.MouseButton.LeftButton,
                Qt.KeyboardModifier.NoModifier,
            )
            win.preview_label.mousePressEvent(plain_click)
            app.processEvents()
            picked_striker_focal = float(win.look_a["focal_distance"])
            self.assertAlmostEqual(picked_striker_focal, 0.49, delta=0.03)

            # Undo restores sky focus; Redo restores striker focus
            win.undo_look()
            self.assertGreaterEqual(float(win.look_a["focal_distance"]), 0.88)
            win.redo_look()
            self.assertAlmostEqual(float(win.look_a["focal_distance"]), picked_striker_focal, places=4)
            win.undo_look()
            win.undo_look()
            self.assertAlmostEqual(float(win.look_a["focal_distance"]), base_focal, places=4)
        finally:
            win.close()
            app.processEvents()

    def test_phase14_export_resolutions_still_export_and_guards(self) -> None:
        self.assertEqual(
            list(toybox.EXPORT_RESOLUTIONS.keys()),
            ["640x360", "1280x720 (HD)", "1920x1080 (Full HD)"],
        )
        self.assertEqual(toybox.resolve_export_resolution("640x360"), (640, 360))
        self.assertEqual(toybox.resolve_export_resolution("1280x720 (HD)"), (1280, 720))
        self.assertEqual(toybox.resolve_export_resolution("1920x1080 (Full HD)"), (1920, 1080))
        self.assertEqual(toybox.resolve_export_resolution("1920x1080"), (1920, 1080))
        with self.assertRaises(ValueError):
            toybox.resolve_export_resolution("invalid_res")

        look = toybox.make_default_look()
        illegal_still = REPO_ROOT / "build" / "illegal_inside_repo_still.bmp"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_rendered_still_outside_repo(illegal_still, look, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_still_p14_") as tmp:
            troot = Path(tmp)
            with self.assertRaisesRegex(ValueError, "Unsupported still export format"):
                toybox.export_rendered_still_outside_repo(troot / "bad.jpg", look, repo_root=REPO_ROOT)

            # Simulate an environment with neither PySide6.QtGui nor Pillow:
            # BMP export MUST succeed with zero dependencies, while PNG must fail cleanly.
            with mock.patch.dict(
                sys.modules,
                {"PySide6.QtGui": None, "PIL": None, "PIL.Image": None},
            ):
                bmp_1080 = troot / "still_1080_nodeps.bmp"
                res_bmp = toybox.export_rendered_still_outside_repo(
                    bmp_1080,
                    look,
                    toybox_exe=None,
                    width=1920,
                    height=1080,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(res_bmp["ok"])
                self.assertEqual(res_bmp["format"], "bmp")
                self.assertEqual((res_bmp["width"], res_bmp["height"]), (1920, 1080))
                self.assertGreaterEqual(float(res_bmp["render_ms"]), 0.0)
                raw_bmp = bmp_1080.read_bytes()
                self.assertEqual(raw_bmp[:2], b"BM")
                bw, bh = struct.unpack("<ii", raw_bmp[18:26])
                self.assertEqual((bw, abs(bh)), (1920, 1080))

                png_blocked = troot / "still_no_encoder.png"
                with self.assertRaisesRegex(RuntimeError, "PySide6.QtGui.QImage"):
                    toybox.export_rendered_still_outside_repo(
                        png_blocked,
                        look,
                        toybox_exe=None,
                        width=1280,
                        height=720,
                        repo_root=REPO_ROOT,
                    )
                self.assertFalse(png_blocked.exists())

            # Active interpreter has either PySide6 (rebirth-editor-python) or Pillow (.venv):
            if toybox._has_png_encoder():
                png_720 = troot / "still_720.png"
                res_png = toybox.export_rendered_still_outside_repo(
                    png_720,
                    look,
                    toybox_exe=toybox.find_toybox_binary(),
                    width=1280,
                    height=720,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(res_png["ok"])
                self.assertEqual(res_png["format"], "png")
                self.assertEqual((res_png["width"], res_png["height"]), (1280, 720))
                raw_png = png_720.read_bytes()
                self.assertEqual(raw_png[:8], b"\x89PNG\r\n\x1a\n")
                pw, ph = struct.unpack(">II", raw_png[16:24])
                self.assertEqual((pw, ph), (1280, 720))

    def test_phase14_render_ms_and_benchmark_toybox_backends(self) -> None:
        look_a = toybox.make_default_look()
        look_b = toybox.make_default_look()
        look_b.update(toybox.MOOD_STARTERS["night_floodlight"])

        with tempfile.TemporaryDirectory(prefix="captain_toybox_ms_fb_") as tmp:
            fb_bmp = Path(tmp) / "fb.bmp"
            st_fb = toybox.render_toybox_bmp(
                None,
                look_a,
                look_b,
                width=320,
                height=180,
                out_bmp=fb_bmp,
            )
            self.assertTrue(st_fb["ok"])
            self.assertIn("render_ms", st_fb)
            self.assertIsInstance(st_fb["render_ms"], float)
            self.assertGreaterEqual(st_fb["render_ms"], 0.0)

        bench_fb = toybox.benchmark_toybox_backends(
            None,
            look_a,
            look_b,
            width=640,
            height=360,
            iterations=2,
        )
        self.assertTrue(bench_fb["ok"])
        self.assertTrue(bench_fb["cpu_available"])
        self.assertEqual(len(bench_fb["cpu_times_ms"]), 2)
        self.assertGreaterEqual(float(bench_fb["cpu_avg_ms"]), 0.0)
        self.assertFalse(bench_fb["gl33_available"])
        self.assertIsNone(bench_fb["gl33_avg_ms"])
        self.assertIsNone(bench_fb["speedup"])
        self.assertIn("CPU", bench_fb["summary"])

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        bench_native = toybox.benchmark_toybox_backends(
            exe,
            look_a,
            look_b,
            compare_mode="split_wipe",
            width=1280,
            height=720,
            iterations=2,
        )
        self.assertTrue(bench_native["ok"])
        self.assertTrue(bench_native["cpu_available"])
        self.assertTrue(bench_native["cpu_deterministic"])
        self.assertGreater(float(bench_native["cpu_avg_ms"]), 0.0)
        if bench_native["gl33_available"]:
            self.assertTrue(bench_native["gl33_deterministic"])
            self.assertGreater(float(bench_native["gl33_avg_ms"]), 0.0)
            self.assertGreater(float(bench_native["speedup"]), 0.0)
            self.assertIn("GL33", bench_native["summary"])
            self.assertIn("CPU", bench_native["summary"])

    def test_pyside6_phase14_export_resolution_still_and_bench_hud_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            res_items = [win.export_res_combo.itemText(i) for i in range(win.export_res_combo.count())]
            self.assertEqual(res_items, ["640x360", "1280x720 (HD)", "1920x1080 (Full HD)"])
            self.assertEqual(win.export_still_btn.text(), "Export Still (BMP/PNG)...")
            self.assertEqual(win.bench_backends_btn.text(), "Bench GL33 vs CPU")
            self.assertIn("ms", win.timing_label.text())
            self.assertIn("render_ms", win.last_render_stats)

            with tempfile.TemporaryDirectory(prefix="captain_toybox_ui_p14_") as tmp:
                troot = Path(tmp)

                # Select 1920x1080 (Full HD) and verify Still (PNG & BMP) + Resolve Bundle use it
                win.set_export_resolution("1920x1080 (Full HD)")
                self.assertEqual(win.selected_export_resolution(), (1920, 1080))

                still_png = troot / "hero_1080p.png"
                res_png = win.export_rendered_still(still_png)
                self.assertTrue(res_png["ok"])
                self.assertEqual((res_png["width"], res_png["height"]), (1920, 1080))
                raw_png = still_png.read_bytes()
                self.assertEqual(raw_png[:8], b"\x89PNG\r\n\x1a\n")
                self.assertEqual(struct.unpack(">II", raw_png[16:24]), (1920, 1080))

                still_bmp = troot / "hero_1080p.bmp"
                res_bmp = win.export_rendered_still(still_bmp)
                self.assertTrue(res_bmp["ok"])
                self.assertEqual((res_bmp["width"], res_bmp["height"]), (1920, 1080))
                raw_bmp = still_bmp.read_bytes()
                self.assertEqual(raw_bmp[:2], b"BM")
                bw, bh = struct.unpack("<ii", raw_bmp[18:26])
                self.assertEqual((bw, abs(bh)), (1920, 1080))

                bundle_res = win.export_resolve_bundle(troot / "resolve_1080p", lut_size=4)
                self.assertTrue(bundle_res["ok"])
                self.assertEqual((bundle_res["still_width"], bundle_res["still_height"]), (1920, 1080))
                bundle_still_raw = Path(bundle_res["files"]["toybox_still"]).read_bytes()
                bbw, bbh = struct.unpack("<ii", bundle_still_raw[18:26])
                self.assertEqual((bbw, abs(bbh)), (1920, 1080))

                # Select 1280x720 (HD) and verify Export Sequence uses it
                win.export_res_combo.setCurrentText("1280x720 (HD)")
                self.assertEqual(win.selected_export_resolution(), (1280, 720))
                seq_dir = troot / "seq_720p"
                seq_res = win.export_sequence(seq_dir, frame_count=2)
                self.assertTrue(seq_res["ok"])
                self.assertEqual((seq_res["width"], seq_res["height"]), (1280, 720))
                manifest = json.loads((seq_dir / "sequence_manifest.json").read_text(encoding="utf-8"))
                self.assertEqual((manifest["width"], manifest["height"]), (1280, 720))
                seq1_raw = (seq_dir / "seq_0001.bmp").read_bytes()
                sw, sh = struct.unpack("<ii", seq1_raw[18:26])
                self.assertEqual((sw, abs(sh)), (1280, 720))

            # Click "Bench GL33 vs CPU" button and verify timing_label & status_label readout
            win.bench_backends_btn.click()
            app.processEvents()
            self.assertIsNotNone(win.last_benchmark_result)
            self.assertEqual((win.last_benchmark_result["width"], win.last_benchmark_result["height"]), (1280, 720))
            self.assertIn("CPU", win.timing_label.text())
            self.assertIn("Bench:", win.status_label.text())
            if win.last_benchmark_result["gl33_available"]:
                self.assertIn("GL33", win.timing_label.text())
                self.assertIn("x)", win.timing_label.text())

            # Subsequent preview refresh preserves benchmark HUD alongside live frame render_ms
            st_ref = win.refresh_preview()
            self.assertTrue(st_ref["ok"])
            self.assertIn("Frame (", win.timing_label.text())
            self.assertIn("CPU", win.timing_label.text())
        finally:
            win.close()
            app.processEvents()

    def test_phase15_side_by_side_fallback_and_cli(self) -> None:
        self.assertIn("side_by_side", toybox.COMPARE_MODES)

        night_look = toybox.make_default_look()
        night_look.update(toybox.MOOD_STARTERS["night_floodlight"])

        with tempfile.TemporaryDirectory(prefix="captain_toybox_sbs_fb_") as tmp:
            troot = Path(tmp)
            fb_sbs = troot / "fb_sbs.bmp"
            st_fb = toybox.render_toybox_bmp(
                None,
                night_look,
                night_look,
                compare_mode="side_by_side",
                width=240,
                height=135,
                out_bmp=fb_sbs,
            )
            self.assertTrue(st_fb["ok"])
            w, h, bgr = toybox._read_bmp_top_down_bgr24(fb_sbs)
            self.assertEqual((w, h), (240, 135))
            # Top sky: left half is Classic bright blue (B > 200), right half reflects Look A grading
            left_sky_off = (6 * w + w // 4) * 3
            right_sky_off = (6 * w + (w * 3) // 4) * 3
            self.assertGreater(bgr[left_sky_off], 200)
            self.assertLess(bgr[right_sky_off], bgr[left_sky_off] - 40)
            self.assertNotEqual(
                tuple(bgr[left_sky_off : left_sky_off + 3]),
                tuple(bgr[right_sky_off : right_sky_off + 3]),
            )
            # Crisp 2px neutral divider at w//2 - 1 and w//2
            for dx in (w // 2 - 1, w // 2):
                div_off = ((h // 2) * w + dx) * 3
                self.assertEqual((bgr[div_off], bgr[div_off + 1], bgr[div_off + 2]), (238, 232, 228))

            # Fallback focus picker in side_by_side distinguishes Classic left vs HD-2D right
            d_left = toybox.pick_focus_depth_at_uv(None, night_look, u=0.25, v=0.05, compare_mode="side_by_side")
            d_right = toybox.pick_focus_depth_at_uv(None, night_look, u=0.75, v=0.05, compare_mode="side_by_side")
            self.assertTrue(d_left["ok"] and d_right["ok"])
            self.assertGreaterEqual(d_left["depth"], 0.90)
            self.assertGreaterEqual(d_right["depth"], 0.90)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        with tempfile.TemporaryDirectory(prefix="captain_toybox_sbs_cli_") as tmp:
            troot = Path(tmp)
            bmp_a = troot / "slot_a.bmp"
            bmp_split = troot / "split_wipe.bmp"
            bmp_sbs = troot / "side_by_side.bmp"
            bmp_sbs_alias = troot / "sbs_alias.bmp"

            st_a = toybox.render_toybox_bmp(
                exe, night_look, night_look, compare_mode="slot_a", width=240, height=135, out_bmp=bmp_a
            )
            st_split = toybox.render_toybox_bmp(
                exe, night_look, night_look, compare_mode="split_wipe", split_ratio=0.5, width=240, height=135, out_bmp=bmp_split
            )
            st_sbs = toybox.render_toybox_bmp(
                exe, night_look, night_look, compare_mode="side_by_side", width=240, height=135, out_bmp=bmp_sbs
            )
            st_alias = toybox.render_toybox_bmp(
                exe, night_look, night_look, compare_mode="sbs", width=240, height=135, out_bmp=bmp_sbs_alias
            )
            self.assertTrue(st_sbs["ok"] and st_alias["ok"])
            self.assertEqual(st_sbs["frame_hash"], st_alias["frame_hash"])
            self.assertNotEqual(st_sbs["frame_hash"], st_a["frame_hash"])
            self.assertNotEqual(st_sbs["frame_hash"], st_split["frame_hash"])

            # Still export in side_by_side mode works at 1280x720
            still_sbs = troot / "sbs_720p.bmp"
            st_still = toybox.export_rendered_still_outside_repo(
                still_sbs,
                night_look,
                toybox_exe=exe,
                compare_mode="side_by_side",
                width=1280,
                height=720,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(st_still["ok"])
            self.assertEqual(st_still["compare_mode"], "side_by_side")
            self.assertEqual(still_sbs.read_bytes()[:2], b"BM")

    def test_pyside6_phase15_side_by_side_view_and_shortcut_6_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import Qt  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            combo_items = [win.compare_combo.itemText(i) for i in range(win.compare_combo.count())]
            self.assertEqual(combo_items, list(toybox.COMPARE_MODES))
            self.assertIn("side_by_side", combo_items)
            self.assertIn("1-6: View", win.status_label.text())

            # Shortcut '6' activates side_by_side view cleanly
            win.preview_label.setFocus()
            QTest.keyClick(win, Qt.Key.Key_6)
            app.processEvents()
            self.assertEqual(win.compare_mode, "side_by_side")
            self.assertEqual(win.compare_combo.currentText(), "side_by_side")
            win.preview_label.repaint()

            # Spinbox focus preserves digit '6' instead of switching view mode
            win.set_compare_mode("slot_a")
            tilt_spin = win._spin_controls["tilt_deg"]
            tilt_spin.setFocus()
            tilt_spin.selectAll()
            QTest.keyClick(tilt_spin.lineEdit(), Qt.Key.Key_6)
            app.processEvents()
            self.assertEqual(win.compare_mode, "slot_a")

            # Selecting side_by_side via View combo box refreshes preview & scopes cleanly
            win.compare_combo.setCurrentText("side_by_side")
            app.processEvents()
            self.assertEqual(win.compare_mode, "side_by_side")
            self.assertTrue(win.last_render_stats.get("ok"))
            self.assertIsNotNone(win.last_scope_metrics)
        finally:
            win.close()
            app.processEvents()

    def test_phase16_procedural_cube_lut_synth_and_cli(self) -> None:
        self.assertEqual(
            tuple(toybox.LUT_SYNTH_PRESETS.keys()),
            (
                "classic_neutral",
                "stadium_golden_hour",
                "championship_night",
                "cool_drizzle",
                "retro_crt_warm",
            ),
        )
        # Verify classic_neutral synthesizes identity lattice in pure Python fallback.
        neutral_params = toybox.make_lut_synth_params("classic_neutral", size=17)
        neutral_txt = toybox.format_synth_cube_lut_text(neutral_params)
        neutral_lines = neutral_txt.splitlines()
        self.assertIn("LUT_3D_SIZE 17", neutral_lines)
        self.assertEqual(len(neutral_lines), 4 + 17 * 17 * 17)
        self.assertEqual(neutral_lines[4], "0.000000 0.000000 0.000000")
        self.assertEqual(neutral_lines[-1], "1.000000 1.000000 1.000000")

        # Outside-REPO_ROOT guard in pure-Python fallback.
        illegal_cube = REPO_ROOT / "build" / "illegal_phase16_synth.cube"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.synthesize_cube_lut_outside_repo(illegal_cube, neutral_params, toybox_exe=None, repo_root=REPO_ROOT)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p16_py_") as tmp:
            troot = Path(tmp)
            py_cube = troot / "golden_17_py.cube"
            golden_params = toybox.make_lut_synth_params(
                "stadium_golden_hour", size=17, lift=[-0.02, 0.0, 0.02], warmth=0.35
            )
            res_py = toybox.synthesize_cube_lut_outside_repo(
                py_cube, golden_params, toybox_exe=None, repo_root=REPO_ROOT
            )
            self.assertTrue(res_py["ok"])
            self.assertEqual(res_py["backend"], "python_fallback")
            self.assertTrue(py_cube.is_file())
            py_lines = py_cube.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(py_lines), 4 + 17 * 17 * 17)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        # Native CLI preset listing & rejection inside Git repo.
        presets_proc = subprocess.run(
            [str(exe), "--print-synth-presets"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        presets_doc = json.loads(presets_proc.stdout.strip())
        preset_names = [p["preset"] for p in presets_doc["presets"]]
        self.assertEqual(preset_names, list(toybox.LUT_SYNTH_PRESETS.keys()))

        bad_cli = subprocess.run(
            [
                str(exe),
                "--synth-lut-preset",
                "championship_night",
                "--export-cube",
                str(illegal_cube),
                "--repo-root",
                str(REPO_ROOT),
            ],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
        )
        self.assertNotEqual(bad_cli.returncode, 0)
        self.assertFalse(illegal_cube.exists())

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p16_cli_") as tmp:
            troot = Path(tmp)
            cpp_cube = troot / "golden_17_cpp.cube"
            res_cli = toybox.synthesize_cube_lut_outside_repo(
                cpp_cube, golden_params, toybox_exe=exe, repo_root=REPO_ROOT
            )
            self.assertTrue(res_cli["ok"])
            self.assertEqual(res_cli["backend"], "native_cli")
            self.assertEqual(res_cli["size"], 17)
            self.assertTrue(cpp_cube.is_file())

            # Verify Python vs C++ LUT synthesis numerical parity across sample rows.
            cpp_lines = cpp_cube.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(cpp_lines), 4 + 17 * 17 * 17)
            for row_idx in (4, 500, 2450, len(cpp_lines) - 1):
                c_rgb = [float(x) for x in cpp_lines[row_idx].split()]
                p_rgb = [float(x) for x in py_lines[row_idx].split()]
                for ch in range(3):
                    self.assertAlmostEqual(c_rgb[ch], p_rgb[ch], places=4)

            # Direct CLI render with synthesized 33^3 LUT in runtime slot.
            base_bmp = troot / "base.bmp"
            synth_bmp = troot / "synth_night_33.bmp"
            base_proc = subprocess.run(
                [str(exe), "--render-bmp", str(base_bmp), "--width", "192", "--height", "108"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
                check=True,
            )
            synth_proc = subprocess.run(
                [
                    str(exe),
                    "--synth-lut-preset",
                    "championship_night",
                    "--synth-lut-size",
                    "33",
                    "--synth-lut-apply",
                    "--render-bmp",
                    str(synth_bmp),
                    "--width",
                    "192",
                    "--height",
                    "108",
                ],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
                check=True,
            )
            base_doc = json.loads(base_proc.stdout.strip())
            synth_doc = json.loads(synth_proc.stdout.strip())
            self.assertTrue(synth_doc["ok"] and synth_doc["lut_applied"] and synth_doc["lut_synthesized"])
            self.assertEqual(synth_doc["lut_size"], 33)
            self.assertEqual(synth_doc["synth_preset"], "championship_night")
            self.assertNotEqual(base_doc["frame_hash"], synth_doc["frame_hash"])

    def test_pyside6_phase16_lut_synth_control_deck_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            presets = [
                win.lut_synth_preset_combo.itemText(i)
                for i in range(win.lut_synth_preset_combo.count())
            ]
            self.assertEqual(presets, list(toybox.LUT_SYNTH_PRESETS.keys()))
            self.assertEqual(win.lut_synth_size_combo.count(), 2)
            for slider_key in (
                "lift_r",
                "lift_g",
                "lift_b",
                "gamma_r",
                "gamma_g",
                "gamma_b",
                "gain_r",
                "gain_g",
                "gain_b",
                "contrast",
                "saturation",
                "warmth",
                "highlight_rolloff",
            ):
                self.assertIn(slider_key, win.lut_synth_sliders)

            self.assertEqual(win.apply_lut_synth_btn.text(), "Apply to Live Toybox")
            self.assertEqual(win.export_lut_synth_btn.text(), "Export .cube Outside Repo")

            # Select preset + switch to 33^3 + adjust slider + Apply to Live Toybox
            win.lut_synth_preset_combo.setCurrentText("retro_crt_warm")
            win.lut_synth_size_combo.setCurrentIndex(1)  # 33x33x33
            win.lut_synth_sliders["warmth"].setValue(42)
            app.processEvents()

            params_now = win.current_lut_synth_params()
            self.assertEqual(params_now["preset"], "retro_crt_warm")
            self.assertEqual(params_now["size"], 33)
            self.assertAlmostEqual(float(params_now["warmth"]), 0.42, places=2)

            apply_res = win.apply_synthesized_lut_to_live_toybox()
            app.processEvents()
            self.assertTrue(apply_res["ok"])
            self.assertTrue(Path(apply_res["cube_path"]).is_file())
            self.assertEqual(win._active_look()["lut_cube_path"], apply_res["cube_path"])
            if win.toybox_exe is not None:
                self.assertTrue(apply_res["stats"]["lut_applied"])
            self.assertIsNotNone(win.last_scope_metrics)

            # Reject export inside REPO_ROOT, allow export outside REPO_ROOT
            illegal_out = REPO_ROOT / "build" / "illegal_ui_synth.cube"
            with self.assertRaisesRegex(ValueError, "inside Git repo"):
                win.export_synthesized_cube_outside_repo(illegal_out)

            with tempfile.TemporaryDirectory(prefix="captain_toybox_p16_ui_") as tmp:
                ext_out = Path(tmp) / "retro_crt_33.cube"
                exp_res = win.export_synthesized_cube_outside_repo(ext_out)
                self.assertTrue(exp_res["ok"])
                self.assertTrue(ext_out.is_file())
                lines = ext_out.read_text(encoding="utf-8").splitlines()
                self.assertIn("LUT_3D_SIZE 33", lines)
                self.assertEqual(len(lines), 4 + 33 * 33 * 33)
        finally:
            win.close()
            app.processEvents()

    def test_phase17_showcase_scenes_fallback_no_pil_and_cli(self) -> None:
        self.assertEqual(
            toybox.SHOWCASE_SCENES,
            (
                "dribble",
                "duel_clash",
                "special_shot",
                "ball_flight",
                "keeper_save",
                "goal_celebration",
                "penalty_kick",
                "story_cutscene",
            ),
        )
        with self.assertRaises(ValueError):
            toybox.normalize_showcase_scene("unknown_scene")

        look_a = toybox.make_default_look()
        look_b = toybox.make_default_look()
        look_b.update(toybox.MOOD_STARTERS["night_floodlight"])

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p17_fb_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                fb_hashes: list[bytes] = []
                for sc in toybox.SHOWCASE_SCENES:
                    bmp_p = troot / f"fb_{sc}.bmp"
                    st = toybox.render_toybox_bmp(
                        None,
                        look_a,
                        look_b,
                        compare_mode="slot_a",
                        showcase_scene=sc,
                        width=240,
                        height=135,
                        out_bmp=bmp_p,
                    )
                    self.assertTrue(st["ok"])
                    self.assertEqual(st["showcase_scene"], sc)
                    fb_hashes.append(bmp_p.read_bytes())
                self.assertEqual(len(set(fb_hashes)), 8, "Fallback BMPs must differ across all 8 showcase scenes")

                diorama_a = dict(look_a, camera_view="diorama_3d")
                d_keeper = toybox.pick_focus_depth_at_uv(
                    None, diorama_a, u=0.68, v=0.44, showcase_scene="keeper_save"
                )
                d_shot = toybox.pick_focus_depth_at_uv(
                    None, diorama_a, u=0.66, v=0.46, showcase_scene="special_shot"
                )
                self.assertEqual(d_keeper["showcase_scene"], "keeper_save")
                self.assertAlmostEqual(float(d_keeper["depth"]), 0.54, delta=0.03)
                self.assertAlmostEqual(float(d_shot["depth"]), 0.40, delta=0.03)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        scenes_proc = subprocess.run(
            [str(exe), "--print-scenes"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        scenes_doc = json.loads(scenes_proc.stdout.strip())
        self.assertEqual(scenes_doc.get("schema"), "captain.hd2d.toybox_scenes.v1")
        self.assertEqual([s["scene"] for s in scenes_doc["scenes"]], list(toybox.SHOWCASE_SCENES))

        bad_scene_cli = subprocess.run(
            [str(exe), "--scene", "bad_scene"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
        )
        self.assertNotEqual(bad_scene_cli.returncode, 0)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p17_cli_") as tmp:
            troot = Path(tmp)
            for mode in ("slot_a", "side_by_side", "depth_map"):
                hashes: list[int] = []
                for sc in toybox.SHOWCASE_SCENES:
                    bmp_p = troot / f"{mode}_{sc}.bmp"
                    st = toybox.render_toybox_bmp(
                        exe,
                        look_a,
                        look_b,
                        compare_mode=mode,
                        showcase_scene=sc,
                        width=240,
                        height=135,
                        out_bmp=bmp_p,
                    )
                    self.assertTrue(st["ok"])
                    self.assertEqual(st["showcase_scene"], sc)
                    self.assertEqual(bmp_p.read_bytes()[:2], b"BM")
                    hashes.append(int(st["frame_hash"]))
                self.assertEqual(len(set(hashes)), 8, f"Expected 8 distinct scene hashes for {mode}: {hashes}")

            seq_dir = troot / "seq_shot"
            seq_res = toybox.export_toybox_sequence_outside_repo(
                seq_dir,
                look_a,
                look_b,
                toybox_exe=exe,
                showcase_scene="special_shot",
                frame_count=2,
                width=240,
                height=135,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(seq_res["ok"])
            self.assertEqual(seq_res["showcase_scene"], "special_shot")
            manifest = json.loads((seq_dir / "sequence_manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest.get("showcase_scene"), "special_shot")

    def test_pyside6_phase17_showcase_scenes_combo_and_hotkeys_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import Qt  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            win = toybox.launch_toybox_ui()
            try:
                combo_scenes = [win.scene_combo.itemText(i) for i in range(win.scene_combo.count())]
                self.assertEqual(combo_scenes, list(toybox.SHOWCASE_SCENES))
                self.assertIn("F1-F8: Scene", win.status_label.text())

                # Atomic rejection of invalid scene keeps current scene intact
                with self.assertRaises(ValueError):
                    win.set_showcase_scene("not_a_scene")
                self.assertEqual(win.showcase_scene, "dribble")

                # Switch via combo box
                win.scene_combo.setCurrentText("special_shot")
                app.processEvents()
                self.assertEqual(win.showcase_scene, "special_shot")
                self.assertTrue(win.last_render_stats.get("ok"))
                self.assertEqual(win.last_render_stats.get("showcase_scene"), "special_shot")

                # Quick hotkeys F1..F8 cycle all 8 showcase scenes cleanly
                win.preview_label.setFocus()
                hotkey_pairs = (
                    (Qt.Key.Key_F2, "duel_clash"),
                    (Qt.Key.Key_F3, "special_shot"),
                    (Qt.Key.Key_F4, "ball_flight"),
                    (Qt.Key.Key_F5, "keeper_save"),
                    (Qt.Key.Key_F6, "goal_celebration"),
                    (Qt.Key.Key_F7, "penalty_kick"),
                    (Qt.Key.Key_F8, "story_cutscene"),
                    (Qt.Key.Key_F1, "dribble"),
                )
                for qkey, expected_scene in hotkey_pairs:
                    QTest.keyClick(win, qkey)
                    app.processEvents()
                    self.assertEqual(win.showcase_scene, expected_scene)
                    self.assertEqual(win.scene_combo.currentText(), expected_scene)
                    self.assertEqual(win.last_render_stats.get("showcase_scene"), expected_scene)
                    self.assertIsNotNone(win.last_scope_metrics)
            finally:
                win.close()
                app.processEvents()

    def test_phase18_weather_tod_presets_look_pack_and_cli(self) -> None:
        self.assertEqual(
            toybox.WEATHER_TOD_PRESETS,
            ("afternoon", "sunset", "night", "rain", "snow"),
        )
        self.assertEqual(toybox.normalize_weather_mood("afternoon"), "clear_day")
        self.assertEqual(toybox.normalize_weather_mood("sunset"), "golden_sunset")
        self.assertEqual(toybox.normalize_weather_mood("night"), "night_floodlight")
        self.assertEqual(toybox.normalize_weather_mood("rain"), "rain_derby")
        self.assertEqual(toybox.normalize_weather_mood("snow"), "snow")
        self.assertEqual(toybox.weather_mood_to_tod("golden_sunset"), "sunset")
        with self.assertRaises(ValueError):
            toybox.normalize_weather_mood("monsoon_invalid")

        # Pure-Python fallback (PIL=None) renders 5 distinct Weather/ToD BMPs + safe Look Pack export/import.
        with tempfile.TemporaryDirectory(prefix="captain_toybox_p18_py_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                fb_bytes: list[bytes] = []
                for tod in toybox.WEATHER_TOD_PRESETS:
                    look = toybox.build_mood_variant_look(toybox.make_default_look(), tod)
                    bmp_p = troot / f"fb_{tod}.bmp"
                    st = toybox.render_toybox_bmp(
                        None, look, look, compare_mode="slot_a", width=192, height=108, out_bmp=bmp_p
                    )
                    self.assertTrue(st["ok"])
                    fb_bytes.append(bmp_p.read_bytes())
                self.assertEqual(len(set(fb_bytes)), 5, "Fallback BMPs must differ across all 5 Weather/ToD moods")

                illegal_pack = REPO_ROOT / "build" / "illegal_phase18_pack"
                snow_look = toybox.build_mood_variant_look(toybox.make_default_look(), "snow")
                with self.assertRaisesRegex(ValueError, "inside Git repo"):
                    toybox.export_look_pack_outside_repo(
                        illegal_pack, snow_look, toybox_exe=None, repo_root=REPO_ROOT
                    )
                self.assertFalse(illegal_pack.exists())

                py_pack_dir = troot / "snow_pack_py"
                exp_py = toybox.export_look_pack_outside_repo(
                    py_pack_dir, snow_look, toybox_exe=None, repo_root=REPO_ROOT
                )
                self.assertTrue(exp_py["ok"])
                self.assertEqual(exp_py["weather_tod"], "snow")
                self.assertTrue((py_pack_dir / "look_preset.json").is_file())
                self.assertTrue((py_pack_dir / "grade.cube").is_file())
                self.assertTrue((py_pack_dir / "grade.cdl").is_file())

                imp_py = toybox.import_look_pack(py_pack_dir, toybox_exe=None, repo_root=REPO_ROOT)
                self.assertTrue(imp_py["ok"])
                self.assertEqual(imp_py["weather_tod"], "snow")
                self.assertEqual(imp_py["look"]["weather_mood"], "snow")
                self.assertGreater(float(imp_py["look"]["snow_density"]), 0.7)

                # Malformed Look Packs rejected atomically.
                bad_trav = troot / "bad_trav_pack"
                bad_trav.mkdir()
                trav_json = json.loads((py_pack_dir / "look_preset.json").read_text(encoding="utf-8"))
                trav_json["lut_cube_path"] = "../outside.cube"
                (bad_trav / "look_preset.json").write_text(json.dumps(trav_json), encoding="utf-8")
                (bad_trav / "grade.cube").write_text((py_pack_dir / "grade.cube").read_text(encoding="utf-8"), encoding="utf-8")
                (bad_trav / "grade.cdl").write_text((py_pack_dir / "grade.cdl").read_text(encoding="utf-8"), encoding="utf-8")
                with self.assertRaises(ValueError):
                    toybox.import_look_pack(bad_trav, toybox_exe=None)

                bad_cdl_dir = troot / "bad_cdl_pack"
                bad_cdl_dir.mkdir()
                (bad_cdl_dir / "look_preset.json").write_text((py_pack_dir / "look_preset.json").read_text(encoding="utf-8"), encoding="utf-8")
                (bad_cdl_dir / "grade.cube").write_text((py_pack_dir / "grade.cube").read_text(encoding="utf-8"), encoding="utf-8")
                (bad_cdl_dir / "grade.cdl").write_text("<!DOCTYPE x><ColorDecisionList/>", encoding="utf-8")
                with self.assertRaises(ValueError):
                    toybox.import_look_pack(bad_cdl_dir, toybox_exe=None)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        moods_proc = subprocess.run(
            [str(exe), "--print-weather-moods"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        moods_doc = json.loads(moods_proc.stdout.strip())
        self.assertEqual(moods_doc.get("schema"), "captain.hd2d.toybox_weather_moods.v1")
        self.assertEqual([m["mood"] for m in moods_doc["moods"]], list(toybox.WEATHER_TOD_PRESETS))

        bad_mood_cli = subprocess.run(
            [str(exe), "--weather-mood", "bad_weather"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
        )
        self.assertNotEqual(bad_mood_cli.returncode, 0)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p18_cli_") as tmp:
            troot = Path(tmp)
            mood_hashes: list[int] = []
            for tod in toybox.WEATHER_TOD_PRESETS:
                bmp_p = troot / f"cli_{tod}.bmp"
                proc = subprocess.run(
                    [
                        str(exe),
                        "--weather-mood",
                        tod,
                        "--render-bmp",
                        str(bmp_p),
                        "--frame",
                        "14",
                        "--width",
                        "192",
                        "--height",
                        "108",
                    ],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=20,
                    check=True,
                )
                doc = json.loads(proc.stdout.strip().splitlines()[-1])
                self.assertTrue(doc["ok"] and doc["lut_applied"])
                self.assertEqual(doc["weather_tod"], tod)
                self.assertEqual(bmp_p.read_bytes()[:2], b"BM")
                mood_hashes.append(int(doc["frame_hash"]))
            self.assertEqual(len(set(mood_hashes)), 5, f"Expected 5 distinct weather mood hashes: {mood_hashes}")

            # Reject CLI export inside Git repo
            bad_exp_cli = subprocess.run(
                [
                    str(exe),
                    "--weather-mood",
                    "snow",
                    "--export-look-pack",
                    str(illegal_pack),
                    "--repo-root",
                    str(REPO_ROOT),
                ],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
            )
            self.assertNotEqual(bad_exp_cli.returncode, 0)
            self.assertFalse(illegal_pack.exists())

            # Export & import Look Pack via C++ CLI + Python wrapper
            cli_pack_dir = troot / "snow_pack_cli"
            snow_look = toybox.build_mood_variant_look(toybox.make_default_look(), "snow")
            exp_cli = toybox.export_look_pack_outside_repo(
                cli_pack_dir, snow_look, toybox_exe=exe, repo_root=REPO_ROOT
            )
            self.assertTrue(exp_cli["ok"])
            self.assertEqual(exp_cli["backend"], "native_cli")
            self.assertEqual(exp_cli["weather_tod"], "snow")
            self.assertTrue((cli_pack_dir / "look_preset.json").is_file())
            self.assertTrue((cli_pack_dir / "grade.cube").is_file())
            self.assertTrue((cli_pack_dir / "grade.cdl").is_file())

            imp_cli = toybox.import_look_pack(cli_pack_dir, toybox_exe=exe, repo_root=REPO_ROOT)
            self.assertTrue(imp_cli["ok"])
            self.assertEqual(imp_cli["weather_tod"], "snow")
            self.assertEqual(imp_cli["look"]["weather_mood"], "snow")

    def test_pyside6_phase18_weather_mood_selector_and_look_pack_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            win = toybox.launch_toybox_ui()
            try:
                tod_items = [win.weather_tod_combo.itemText(i) for i in range(win.weather_tod_combo.count())]
                self.assertEqual(tod_items, list(toybox.WEATHER_TOD_PRESETS))
                self.assertEqual(win.export_look_pack_btn.text(), "Export Look Pack Outside Repo")
                self.assertEqual(win.import_look_pack_btn.text(), "Import Look Pack")
                self.assertIn("horizon_haze", win._spin_controls)
                self.assertIn("snow_density", win._spin_controls)
                self.assertEqual(win.snow_btn.text(), "Snow Flakes")

                # Select snow mood via Weather/Time-of-Day combo
                win.weather_tod_combo.setCurrentText("snow")
                app.processEvents()
                self.assertEqual(win.look_a["weather_mood"], "snow")
                self.assertEqual(win.mood_combo.currentText(), "snow")
                self.assertGreater(float(win.look_a["snow_density"]), 0.7)
                self.assertGreater(float(win.look_a["horizon_haze"]), 0.5)
                self.assertTrue(win.last_render_stats.get("ok"))
                self.assertIsNotNone(win.last_scope_metrics)

                # Trigger snow burst button
                win.snow_btn.click()
                app.processEvents()
                if win.toybox_exe is not None:
                    self.assertGreater(int(win.last_render_stats.get("active_particles", 0)), 0)

                # Reject Look Pack export inside REPO_ROOT
                illegal_ui_pack = REPO_ROOT / "build" / "illegal_ui_look_pack"
                with self.assertRaisesRegex(ValueError, "inside Git repo"):
                    win.export_look_pack(illegal_ui_pack)
                self.assertFalse(illegal_ui_pack.exists())

                with tempfile.TemporaryDirectory(prefix="captain_toybox_p18_ui_") as tmp:
                    troot = Path(tmp)
                    pack_dir = troot / "ui_snow_pack"
                    exp_res = win.export_look_pack(pack_dir)
                    self.assertTrue(exp_res["ok"])
                    self.assertTrue((pack_dir / "look_preset.json").is_file())
                    self.assertTrue((pack_dir / "grade.cube").is_file())
                    self.assertTrue((pack_dir / "grade.cdl").is_file())

                    # Switch to sunset, then test atomic rollback on malformed pack import
                    win.weather_tod_combo.setCurrentText("sunset")
                    app.processEvents()
                    self.assertEqual(win.look_a["weather_mood"], "golden_sunset")
                    sunset_haze = win._spin_controls["horizon_haze"].value()

                    bad_pack = troot / "malformed_pack"
                    bad_pack.mkdir()
                    (bad_pack / "look_preset.json").write_text(
                        (pack_dir / "look_preset.json").read_text(encoding="utf-8"), encoding="utf-8"
                    )
                    (bad_pack / "grade.cube").write_text("LUT_3D_SIZE 4\n0 0 0\n", encoding="utf-8")
                    (bad_pack / "grade.cdl").write_text(
                        (pack_dir / "grade.cdl").read_text(encoding="utf-8"), encoding="utf-8"
                    )
                    with self.assertRaises(ValueError):
                        win.import_look_pack_dir(bad_pack)
                    self.assertEqual(win.look_a["weather_mood"], "golden_sunset")
                    self.assertEqual(win.weather_tod_combo.currentText(), "sunset")
                    self.assertAlmostEqual(win._spin_controls["horizon_haze"].value(), sunset_haze, places=3)

                    # Valid Look Pack import restores snow mood cleanly
                    imp_res = win.import_look_pack_dir(pack_dir)
                    app.processEvents()
                    self.assertTrue(imp_res["ok"])
                    self.assertEqual(win.look_a["weather_mood"], "snow")
                    self.assertEqual(win.weather_tod_combo.currentText(), "snow")
                    self.assertTrue(win.last_render_stats.get("ok"))
            finally:
                win.close()
                app.processEvents()

    def test_phase19_camera_sweep_smoothstep_and_mood_matrix_cli_and_fallback(self) -> None:
        self.assertAlmostEqual(toybox.smoothstep(-0.5), 0.0, places=6)
        self.assertAlmostEqual(toybox.smoothstep(0.0), 0.0, places=6)
        self.assertAlmostEqual(toybox.smoothstep(0.25), 0.15625, places=6)
        self.assertAlmostEqual(toybox.smoothstep(0.5), 0.5, places=6)
        self.assertAlmostEqual(toybox.smoothstep(1.0), 1.0, places=6)
        self.assertAlmostEqual(toybox.smoothstep(2.0), 1.0, places=6)

        kf_start = {
            "tilt_deg": 10.0,
            "fov_deg": 32.0,
            "camera_height": 0.90,
            "zoom": 0.85,
            "focal_distance": 0.30,
            "aperture_blur": 0.20,
            "bloom_intensity": 0.20,
        }
        kf_end = {
            "tilt_deg": 38.0,
            "fov_deg": 60.0,
            "camera_height": 1.90,
            "zoom": 1.35,
            "focal_distance": 0.78,
            "aperture_blur": 0.84,
            "bloom_intensity": 1.00,
        }
        kf_q = toybox.interpolate_camera_keyframe(kf_start, kf_end, 0.25)
        self.assertAlmostEqual(kf_q["tilt_deg"], 10.0 + 28.0 * 0.15625, places=3)
        self.assertAlmostEqual(kf_q["fov_deg"], 32.0 + 28.0 * 0.15625, places=3)
        self.assertAlmostEqual(kf_q["focal_distance"], 0.30 + 0.48 * 0.15625, places=3)
        self.assertAlmostEqual(kf_q["aperture_blur"], 0.20 + 0.64 * 0.15625, places=3)
        self.assertAlmostEqual(kf_q["bloom_intensity"], 0.20 + 0.80 * 0.15625, places=3)

        base_look = toybox.make_default_look()
        base_look.update(toybox.MOOD_STARTERS["golden_sunset"])

        illegal_sweep = REPO_ROOT / "build" / "illegal_phase19_sweep"
        illegal_matrix = REPO_ROOT / "build" / "illegal_phase19_matrix"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_camera_sweep_outside_repo(illegal_sweep, base_look, toybox_exe=None, repo_root=REPO_ROOT)
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_mood_matrix_outside_repo(illegal_matrix, base_look, toybox_exe=None, repo_root=REPO_ROOT)
        self.assertFalse(illegal_sweep.exists())
        self.assertFalse(illegal_matrix.exists())

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p19_fb_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                # Clamp check frame_count=0 -> 1
                sweep_min = toybox.export_camera_sweep_outside_repo(
                    troot / "fb_sweep_min",
                    base_look,
                    start_keyframe=kf_start,
                    end_keyframe=kf_end,
                    toybox_exe=None,
                    frame_count=0,
                    width=160,
                    height=90,
                    repo_root=REPO_ROOT,
                )
                self.assertEqual(sweep_min["frame_count"], 1)
                self.assertTrue((troot / "fb_sweep_min" / "sweep_0001.bmp").is_file())

                fb_sweep_dir = troot / "fb_sweep"
                fb_sweep = toybox.export_camera_sweep_outside_repo(
                    fb_sweep_dir,
                    base_look,
                    start_keyframe=kf_start,
                    end_keyframe=kf_end,
                    toybox_exe=None,
                    showcase_scene="special_shot",
                    frame_count=4,
                    width=192,
                    height=108,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(fb_sweep["ok"])
                self.assertEqual(fb_sweep["backend"], "python_fallback")
                self.assertEqual(fb_sweep["frame_count"], 4)
                manifest = json.loads((fb_sweep_dir / "camera_sweep.json").read_text(encoding="utf-8"))
                self.assertEqual(manifest["schema"], toybox.CAMERA_SWEEP_SCHEMA)
                self.assertEqual(manifest["interpolation"], "smoothstep")
                self.assertEqual(len(manifest["frames"]), 4)
                fb_frames = [
                    (fb_sweep_dir / f"sweep_{idx:04d}.bmp").read_bytes() for idx in range(1, 5)
                ]
                for fbytes in fb_frames:
                    self.assertEqual(fbytes[:2], b"BM")
                self.assertEqual(len(set(fb_frames)), 4, "Fallback sweep frames must differ across keyframes")

                fb_matrix_dir = troot / "fb_matrix"
                fb_matrix = toybox.export_mood_matrix_outside_repo(
                    fb_matrix_dir,
                    base_look,
                    toybox_exe=None,
                    showcase_scene="special_shot",
                    width=192,
                    height=108,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(fb_matrix["ok"])
                self.assertEqual(fb_matrix["mood_count"], 5)
                mtx_manifest = json.loads((fb_matrix_dir / "matrix_manifest.json").read_text(encoding="utf-8"))
                self.assertEqual(mtx_manifest["schema"], toybox.MOOD_MATRIX_SCHEMA)
                self.assertEqual(len(mtx_manifest["moods"]), 5)
                fb_mood_bytes = []
                for tod in toybox.WEATHER_TOD_PRESETS:
                    bmp_p = fb_matrix_dir / f"{tod}.bmp"
                    self.assertTrue(bmp_p.is_file())
                    self.assertTrue((fb_matrix_dir / tod / "look_preset.json").is_file())
                    self.assertTrue((fb_matrix_dir / tod / "grade.cube").is_file())
                    self.assertTrue((fb_matrix_dir / tod / "grade.cdl").is_file())
                    fb_mood_bytes.append(bmp_p.read_bytes())
                self.assertEqual(len(set(fb_mood_bytes)), 5)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        # Reject CLI sweep / mood matrix inside Git repo and out-of-range sweep-frames.
        for bad_args in (
            ["--export-camera-sweep", str(illegal_sweep), "--repo-root", str(REPO_ROOT)],
            ["--export-mood-matrix", str(illegal_matrix), "--repo-root", str(REPO_ROOT)],
            ["--sweep-frames", "0"],
            ["--sweep-frames", "61"],
        ):
            bad_proc = subprocess.run(
                [str(exe), *bad_args],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                timeout=20,
            )
            self.assertNotEqual(bad_proc.returncode, 0)
        self.assertFalse(illegal_sweep.exists())
        self.assertFalse(illegal_matrix.exists())

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p19_cli_") as tmp:
            troot = Path(tmp)
            cli_sweep_a = troot / "cli_sweep_a"
            cli_sweep_b = troot / "cli_sweep_b"
            res_a = toybox.export_camera_sweep_outside_repo(
                cli_sweep_a,
                base_look,
                start_keyframe=kf_start,
                end_keyframe=kf_end,
                toybox_exe=exe,
                showcase_scene="special_shot",
                frame_count=4,
                width=240,
                height=135,
                repo_root=REPO_ROOT,
            )
            res_b = toybox.export_camera_sweep_outside_repo(
                cli_sweep_b,
                base_look,
                start_keyframe=kf_start,
                end_keyframe=kf_end,
                toybox_exe=exe,
                showcase_scene="special_shot",
                frame_count=4,
                width=240,
                height=135,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(res_a["ok"] and res_a["backend"] == "native_cli")
            self.assertEqual(res_a["frame_count"], 4)
            self.assertEqual(res_a["showcase_scene"], "special_shot")
            hashes_a = [f["frame_hash"] for f in res_a["manifest"]["frames"]]
            self.assertEqual(len(set(hashes_a)), 4)
            for idx in range(1, 5):
                fa = cli_sweep_a / f"sweep_{idx:04d}.bmp"
                fb = cli_sweep_b / f"sweep_{idx:04d}.bmp"
                self.assertTrue(fa.is_file())
                self.assertEqual(fa.read_bytes(), fb.read_bytes(), f"Non-deterministic sweep frame {idx}")

            cli_matrix_dir = troot / "cli_matrix"
            mtx_res = toybox.export_mood_matrix_outside_repo(
                cli_matrix_dir,
                base_look,
                toybox_exe=exe,
                showcase_scene="keeper_save",
                frame_num=14,
                width=240,
                height=135,
                repo_root=REPO_ROOT,
            )
            self.assertTrue(mtx_res["ok"] and mtx_res["backend"] == "native_cli")
            self.assertEqual(mtx_res["mood_count"], 5)
            self.assertEqual(mtx_res["showcase_scene"], "keeper_save")
            mtx_hashes = [m["frame_hash"] for m in mtx_res["manifest"]["moods"]]
            self.assertEqual(len(set(mtx_hashes)), 5)
            for tod in toybox.WEATHER_TOD_PRESETS:
                self.assertTrue((cli_matrix_dir / f"{tod}.bmp").is_file())
                self.assertTrue((cli_matrix_dir / tod / "look_preset.json").is_file())
                self.assertTrue((cli_matrix_dir / tod / "grade.cube").is_file())
                self.assertTrue((cli_matrix_dir / tod / "grade.cdl").is_file())
            imp_snow = toybox.import_look_pack(cli_matrix_dir / "snow", toybox_exe=exe, repo_root=REPO_ROOT)
            self.assertTrue(imp_snow["ok"])
            self.assertEqual(imp_snow["weather_tod"], "snow")

    def test_pyside6_phase19_camera_sweep_and_mood_matrix_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            win = toybox.launch_toybox_ui()
            try:
                self.assertEqual(win.export_camera_sweep_btn.text(), "Camera Sweep Export")
                self.assertEqual(win.export_mood_matrix_btn.text(), "Export 5-Mood Matrix Outside Repo")
                self.assertEqual(win.sweep_frames_spin.minimum(), 1)
                self.assertEqual(win.sweep_frames_spin.maximum(), 60)

                win.set_showcase_scene("special_shot")
                win._spin_controls["tilt_deg"].setValue(20.0)
                win._spin_controls["fov_deg"].setValue(44.0)
                win._spin_controls["focal_distance"].setValue(0.45)
                win._spin_controls["aperture_blur"].setValue(0.50)
                win._spin_controls["bloom_intensity"].setValue(0.40)
                s_kf, e_kf = win.seed_camera_sweep_from_active_look()
                self.assertLess(s_kf["tilt_deg"], e_kf["tilt_deg"])
                self.assertLess(s_kf["fov_deg"], e_kf["fov_deg"])
                self.assertLess(s_kf["focal_distance"], e_kf["focal_distance"])

                with self.assertRaisesRegex(ValueError, "inside Git repo"):
                    win.export_camera_sweep(REPO_ROOT / "build" / "illegal_ui_sweep")
                with self.assertRaisesRegex(ValueError, "inside Git repo"):
                    win.export_mood_matrix(REPO_ROOT / "build" / "illegal_ui_matrix")

                with tempfile.TemporaryDirectory(prefix="captain_toybox_p19_ui_") as tmp:
                    troot = Path(tmp)
                    sweep_dir = troot / "ui_sweep"
                    sw_res = win.export_camera_sweep(sweep_dir, frame_count=3, width=240, height=135)
                    self.assertTrue(sw_res["ok"])
                    self.assertEqual(sw_res["frame_count"], 3)
                    self.assertTrue((sweep_dir / "camera_sweep.json").is_file())
                    for idx in range(1, 4):
                        self.assertTrue((sweep_dir / f"sweep_{idx:04d}.bmp").is_file())
                    self.assertIn("Camera Sweep", win.status_label.text())

                    matrix_dir = troot / "ui_matrix"
                    mx_res = win.export_mood_matrix(matrix_dir, width=240, height=135)
                    self.assertTrue(mx_res["ok"])
                    self.assertEqual(mx_res["mood_count"], 5)
                    self.assertTrue((matrix_dir / "matrix_manifest.json").is_file())
                    for tod in toybox.WEATHER_TOD_PRESETS:
                        self.assertTrue((matrix_dir / f"{tod}.bmp").is_file())
                        self.assertTrue((matrix_dir / tod / "look_preset.json").is_file())
                    self.assertIn("5-Mood Matrix", win.status_label.text())
            finally:
                win.close()
                app.processEvents()

    def test_phase20_resolve_reference_bundle_cli_and_fallback(self) -> None:
        look = toybox.make_default_look()
        look.update(toybox.MOOD_STARTERS["golden_sunset"])
        look["look_name"] = "phase20_sunset_ref"

        illegal_bundle = REPO_ROOT / "build" / "illegal_phase20_resolve_bundle"
        illegal_favs = REPO_ROOT / "build" / "illegal_phase20_favorites.json"
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.export_resolve_reference_bundle_outside_repo(
                illegal_bundle, look, toybox_exe=None, repo_root=REPO_ROOT
            )
        with self.assertRaisesRegex(ValueError, "inside Git repo"):
            toybox.save_favorites_outside_repo(
                illegal_favs, {"synth:retro_crt_warm"}, repo_root=REPO_ROOT
            )
        self.assertFalse(illegal_bundle.exists())
        self.assertFalse(illegal_favs.exists())

        # Pure-Python filter & favorites persistence outside Git (PIL=None).
        with tempfile.TemporaryDirectory(prefix="captain_toybox_p20_fb_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                fav_file = troot / "favorites.json"
                saved_fav = toybox.save_favorites_outside_repo(
                    fav_file,
                    [
                        toybox.preset_favorite_id("synth", "retro_crt_warm"),
                        toybox.preset_favorite_id("external", "sunset_pack.json"),
                    ],
                    repo_root=REPO_ROOT,
                )
                loaded_favs = set(toybox.load_favorites_outside_repo(saved_fav, repo_root=REPO_ROOT))
                self.assertEqual(loaded_favs, {"external:sunset_pack.json", "synth:retro_crt_warm"})

                self.assertEqual(
                    toybox.filter_synth_preset_names(
                        list(toybox.LUT_SYNTH_PRESETS.keys()),
                        search_text="crt",
                    ),
                    ["retro_crt_warm"],
                )
                self.assertEqual(
                    toybox.filter_synth_preset_names(
                        list(toybox.LUT_SYNTH_PRESETS.keys()),
                        favorites=loaded_favs,
                        favorites_only=True,
                    ),
                    ["retro_crt_warm"],
                )

                fb_bundle = troot / "fb_resolve_bundle"
                fb_res = toybox.export_resolve_reference_bundle_outside_repo(
                    fb_bundle,
                    look,
                    toybox_exe=None,
                    width=240,
                    height=135,
                    lut_size=5,
                    frame_num=4,
                    showcase_scene="special_shot",
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(fb_res["ok"])
                self.assertEqual(fb_res["backend"], "python_fallback")
                req_files = (
                    "classic_ref.bmp",
                    "hd2d_ref.bmp",
                    "depth_ref.bmp",
                    "look.cube",
                    "look.cdl",
                    "camera_sweep.json",
                    "resolve_import_guide.txt",
                    "resolve_bundle.json",
                )
                for fn in req_files:
                    self.assertTrue((fb_bundle / fn).is_file(), f"Missing {fn}")
                bmp_bytes = [(fb_bundle / b).read_bytes() for b in ("classic_ref.bmp", "hd2d_ref.bmp", "depth_ref.bmp")]
                for bdata in bmp_bytes:
                    self.assertEqual(bdata[:2], b"BM")
                self.assertEqual(len(set(bmp_bytes)), 3, "classic_ref, hd2d_ref, depth_ref must differ")
                manifest = json.loads((fb_bundle / "resolve_bundle.json").read_text(encoding="utf-8"))
                self.assertEqual(manifest["schema"], toybox.RESOLVE_BUNDLE_SCHEMA)
                sweep_doc = json.loads((fb_bundle / "camera_sweep.json").read_text(encoding="utf-8"))
                self.assertEqual(sweep_doc["schema"], toybox.CAMERA_SWEEP_SCHEMA)

        exe = toybox.find_toybox_binary()
        if exe is None:
            return

        sc_proc = subprocess.run(
            [str(exe), "--self-check"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        sc_doc = json.loads(sc_proc.stdout.strip().splitlines()[-1])
        self.assertTrue(sc_doc.get("all_checks_passed"), sc_doc)
        self.assertTrue(sc_doc.get("resolve_bundle_ok"), sc_doc)

        bad_proc = subprocess.run(
            [str(exe), "--export-resolve-bundle", str(illegal_bundle), "--repo-root", str(REPO_ROOT)],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
        )
        self.assertNotEqual(bad_proc.returncode, 0)
        self.assertFalse(illegal_bundle.exists())

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p20_cli_") as tmp:
            troot = Path(tmp)
            cli_dir = troot / "cli_resolve_bundle"
            cli_res = toybox.export_resolve_reference_bundle_outside_repo(
                cli_dir,
                look,
                toybox_exe=exe,
                width=240,
                height=135,
                frame_num=7,
                showcase_scene="special_shot",
                repo_root=REPO_ROOT,
            )
            self.assertTrue(cli_res["ok"])
            self.assertEqual(cli_res["backend"], "native_cli")
            self.assertEqual(len({
                cli_res["classic_frame_hash"],
                cli_res["hd2d_frame_hash"],
                cli_res["depth_frame_hash"],
            }), 3)
            for fn in (
                "classic_ref.bmp",
                "hd2d_ref.bmp",
                "depth_ref.bmp",
                "look.cube",
                "look.cdl",
                "camera_sweep.json",
                "resolve_import_guide.txt",
                "resolve_bundle.json",
            ):
                self.assertTrue((cli_dir / fn).is_file(), f"Missing native bundle file: {fn}")
            cdl_root = ET.fromstring((cli_dir / "look.cdl").read_text(encoding="utf-8"))
            self.assertIn("urn:ASC:CDL:v1.01", cdl_root.tag)
            cube_lines = (cli_dir / "look.cube").read_text(encoding="utf-8").splitlines()
            self.assertTrue(any(line.startswith("LUT_3D_SIZE ") for line in cube_lines))
            guide_txt = (cli_dir / "resolve_import_guide.txt").read_text(encoding="utf-8")
            self.assertIn("DaVinci Resolve", guide_txt)
            self.assertIn("classic_ref.bmp", guide_txt)

    def test_pyside6_phase20_resolve_bundle_search_and_favorites_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with tempfile.TemporaryDirectory(prefix="captain_toybox_p20_ui_") as tmp:
            troot = Path(tmp)
            lib_dir = troot / "ext_lib"
            lib_dir.mkdir()
            sunset = toybox.make_default_look()
            sunset.update(toybox.MOOD_STARTERS["golden_sunset"])
            sunset["look_name"] = "sunset_stadium"
            night = toybox.make_default_look()
            night.update(toybox.MOOD_STARTERS["night_floodlight"])
            night["look_name"] = "night_derby"
            toybox.save_look_json_outside_repo(lib_dir / "sunset_stadium.json", sunset, repo_root=REPO_ROOT)
            toybox.save_look_json_outside_repo(lib_dir / "night_derby.json", night, repo_root=REPO_ROOT)
            toybox.save_cube_lut_outside_repo(lib_dir / "warm_crt.cube", sunset, size=4, repo_root=REPO_ROOT)
            fav_file = troot / "ui_favorites.json"

            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                win = toybox.launch_toybox_ui(favorites_path=fav_file)
                try:
                    self.assertEqual(win.export_resolve_ref_bundle_btn.text(), "Export Resolve Bundle Outside Repo")
                    win.set_external_library_folder(lib_dir)
                    self.assertEqual(win.library_combo.count(), 4)

                    # Search filter narrows both external library & synth LUT presets
                    win.preset_search_edit.setText("night")
                    app.processEvents()
                    synth_filtered = [
                        win.lut_synth_preset_combo.itemData(i)
                        for i in range(win.lut_synth_preset_combo.count())
                    ]
                    self.assertEqual(synth_filtered, ["championship_night"])
                    self.assertEqual(win.library_combo.count(), 2)  # placeholder + night_derby.json

                    # Star championship_night and night_derby.json, then clear search and toggle ★ Favorites Only
                    win.toggle_favorite_current_synth_preset()
                    win.library_combo.setCurrentIndex(1)
                    win.toggle_favorite_current_library_entry()
                    win.preset_search_edit.clear()
                    win.favorites_only_btn.setChecked(True)
                    app.processEvents()
                    self.assertEqual(
                        [win.lut_synth_preset_combo.itemData(i) for i in range(win.lut_synth_preset_combo.count())],
                        ["championship_night"],
                    )
                    self.assertIn("★ championship_night", win.lut_synth_preset_combo.itemText(0))
                    self.assertEqual(win.library_combo.count(), 2)
                    self.assertTrue(fav_file.is_file())

                    # Reject Resolve Reference Bundle export inside REPO_ROOT
                    with self.assertRaisesRegex(ValueError, "inside Git repo"):
                        win.export_resolve_reference_bundle(REPO_ROOT / "build" / "illegal_p20_ui_bundle")

                    # Export Resolve Reference Bundle outside REPO_ROOT
                    out_bundle = troot / "ui_resolve_ref_bundle"
                    res = win.export_resolve_reference_bundle(out_bundle, width=240, height=135)
                    self.assertTrue(res["ok"])
                    for fn in (
                        "classic_ref.bmp",
                        "hd2d_ref.bmp",
                        "depth_ref.bmp",
                        "look.cube",
                        "look.cdl",
                        "camera_sweep.json",
                        "resolve_import_guide.txt",
                        "resolve_bundle.json",
                    ):
                        self.assertTrue((out_bundle / fn).is_file(), f"Missing UI bundle file: {fn}")
                    self.assertIn("Resolve Reference Bundle", win.status_label.text())
                finally:
                    win.close()
                    app.processEvents()

                # Reloading a fresh window with the same outside-Git favorites file restores ★ stars
                win2 = toybox.launch_toybox_ui(favorites_path=fav_file)
                try:
                    self.assertTrue(win2.is_synth_preset_favorite("championship_night"))
                finally:
                    win2.close()
                    app.processEvents()

    def test_zero_pil_sprite_decode_and_bmp_decoder_edge_cases(self) -> None:
        has_qimage = True
        try:
            from PySide6.QtGui import QImage  # type: ignore[import-not-found]  # noqa: F401
        except Exception:
            has_qimage = False

        with tempfile.TemporaryDirectory(prefix="captain_toybox_nopil_bmp_") as tmp:
            troot = Path(tmp)
            spr_dir = troot / "sprites"
            spr_dir.mkdir()
            _write_solid_rgba_png(spr_dir / "striker.png", 16, 20, (220, 40, 20, 255))
            _write_solid_rgba_png(spr_dir / "oversized.png", 257, 8, (10, 20, 30, 255))
            (spr_dir / "corrupt.png").write_bytes(b"NOT_A_PNG_FILE")

            scratch_qt = troot / "scratch_qt"
            scratch_qt.mkdir()
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                decoded = toybox.scan_sprite_folder_overrides(spr_dir, scratch_qt)
                if has_qimage:
                    self.assertEqual(len(decoded), 1)
                    self.assertEqual((decoded[0][0], decoded[0][1], decoded[0][2]), (0, 16, 20))
                    self.assertEqual(len(decoded[0][3].read_bytes()), 16 * 20 * 4)
                else:
                    self.assertEqual(decoded, [])

                # Odd width (5px -> 16-byte stride) 24bpp BMP & top-down 32bpp BI_BITFIELDS BMP
                odd_bmp = troot / "odd5.bmp"
                _write_test_bmp(odd_bmp, 5, 4, lambda x, y: (x * 40, y * 60, 128), bpp=24)
                w_odd, h_odd, bgr_odd = toybox._read_bmp_top_down_bgr24(odd_bmp)
                self.assertEqual((w_odd, h_odd), (5, 4))
                self.assertEqual(len(bgr_odd), 5 * 4 * 3)
                # Top row (y=0) in top-down buffer corresponds to bottom-up row y=0 -> (0, 0, 128) or top row (0, 180, 128)
                metrics_odd = toybox.compute_bmp_scope_metrics(odd_bmp, bins=2)
                self.assertEqual(metrics_odd["pixel_count"], 20)
                self.assertEqual(len(metrics_odd["luma_hist"]), 2)
                metrics_256 = toybox.compute_bmp_scope_metrics(odd_bmp, bins=256)
                self.assertEqual(sum(metrics_256["r_hist"]), 20)

                td_bmp = troot / "topdown_32.bmp"
                td_w, td_h = 4, 3
                td_stride = td_w * 4
                td_px = bytearray(td_stride * td_h)
                for y in range(td_h):
                    for x in range(td_w):
                        off = y * td_stride + x * 4
                        td_px[off : off + 4] = bytes((10 + y * 50, 20 + x * 40, 200, 255))
                td_fh = struct.pack("<2sIHHI", b"BM", 54 + len(td_px), 0, 0, 54)
                td_ih = struct.pack("<IiiHHIIIIII", 40, td_w, -td_h, 1, 32, 3, len(td_px), 2835, 2835, 0, 0)
                td_bmp.write_bytes(td_fh + td_ih + bytes(td_px))
                rw, rh, rbgr = toybox._read_bmp_top_down_bgr24(td_bmp)
                self.assertEqual((rw, rh), (4, 3))
                self.assertEqual(tuple(rbgr[:3]), (10, 20, 200))
                self.assertEqual(tuple(rbgr[(2 * 4 + 3) * 3 : (2 * 4 + 3) * 3 + 3]), (110, 140, 200))

                with self.assertRaises(ValueError):
                    toybox.compute_bmp_scope_metrics(odd_bmp, bins=1)
                with self.assertRaises(ValueError):
                    toybox.compute_bmp_scope_metrics(odd_bmp, bins=257)

                trunc_bmp = troot / "truncated.bmp"
                trunc_bmp.write_bytes(td_fh + td_ih + bytes(td_px[:10]))
                with self.assertRaisesRegex(ValueError, "Truncated BMP"):
                    toybox._read_bmp_top_down_bgr24(trunc_bmp)

                bpp8_bmp = troot / "bpp8.bmp"
                bpp8_fh = struct.pack("<2sIHHI", b"BM", 54 + 16, 0, 0, 54)
                bpp8_ih = struct.pack("<IIIHHIIIIII", 40, 4, 4, 1, 8, 0, 16, 2835, 2835, 0, 0)
                bpp8_bmp.write_bytes(bpp8_fh + bpp8_ih + b"\x00" * 16)
                with self.assertRaisesRegex(ValueError, "Unsupported BMP format"):
                    toybox._read_bmp_top_down_bgr24(bpp8_bmp)

            # With neither PIL nor PySide6.QtGui, sprite decode degrades gracefully without raising.
            scratch_none = troot / "scratch_none"
            scratch_none.mkdir()
            with mock.patch.dict(
                sys.modules,
                {"PySide6.QtGui": None, "PIL": None, "PIL.Image": None},
            ):
                self.assertEqual(toybox.scan_sprite_folder_overrides(spr_dir, scratch_none), [])

    def test_zero_pil_contact_sheet_qimage_png_and_no_deps_fallback(self) -> None:
        has_qimage = True
        try:
            from PySide6.QtGui import QImage  # type: ignore[import-not-found]  # noqa: F401
        except Exception:
            has_qimage = False

        look = toybox.make_default_look()
        with tempfile.TemporaryDirectory(prefix="captain_toybox_nopil_sheet_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                if has_qimage:
                    sheet_png = troot / "qimage_sheet.png"
                    res_qt = toybox.export_mood_contact_sheet_outside_repo(
                        sheet_png,
                        look,
                        toybox_exe=None,
                        tile_width=120,
                        tile_height=68,
                        gap=4,
                        also_png=True,
                        repo_root=REPO_ROOT,
                    )
                    self.assertTrue(res_qt["ok"])
                    self.assertTrue(sheet_png.is_file())
                    raw_png = sheet_png.read_bytes()
                    self.assertEqual(raw_png[:8], b"\x89PNG\r\n\x1a\n")
                    self.assertEqual(struct.unpack(">II", raw_png[16:24]), (res_qt["width"], res_qt["height"]))

            with mock.patch.dict(
                sys.modules,
                {"PySide6.QtGui": None, "PIL": None, "PIL.Image": None},
            ):
                self.assertFalse(toybox._has_png_encoder())
                sheet_bmp = troot / "nodeps_sheet.bmp"
                res_bmp = toybox.export_mood_contact_sheet_outside_repo(
                    sheet_bmp,
                    look,
                    toybox_exe=None,
                    tile_width=120,
                    tile_height=68,
                    gap=4,
                    also_png=True,
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(res_bmp["ok"])
                self.assertTrue(sheet_bmp.is_file())
                self.assertIsNone(res_bmp["png_path"])

                blocked_png = troot / "nodeps_sheet_blocked.png"
                with self.assertRaisesRegex(RuntimeError, "PySide6.QtGui.QImage"):
                    toybox.export_mood_contact_sheet_outside_repo(
                        blocked_png,
                        look,
                        toybox_exe=None,
                        tile_width=120,
                        tile_height=68,
                        gap=4,
                        also_png=True,
                        repo_root=REPO_ROOT,
                    )
                self.assertFalse(blocked_png.exists())

    def test_phase20_zero_pil_favorites_filter_and_resolve_bundle_edge_cases(self) -> None:
        with self.assertRaisesRegex(ValueError, "Unsupported favorite preset kind"):
            toybox.preset_favorite_id("mood", "golden_sunset")
        with self.assertRaisesRegex(ValueError, "cannot be empty"):
            toybox.preset_favorite_id("synth", "   ")

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p20_edge_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(
                sys.modules,
                {"PySide6.QtGui": None, "PIL": None, "PIL.Image": None},
            ):
                missing_fav = troot / "does_not_exist.json"
                self.assertEqual(toybox.load_favorites_outside_repo(missing_fav, repo_root=REPO_ROOT), [])

                with self.assertRaisesRegex(ValueError, "inside Git repo"):
                    toybox.load_favorites_outside_repo(REPO_ROOT / "build" / "illegal_fav.json", repo_root=REPO_ROOT)

                bad_schema = troot / "bad_schema_fav.json"
                bad_schema.write_text(json.dumps({"schema": "wrong.v1", "favorites": []}), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "schema"):
                    toybox.load_favorites_outside_repo(bad_schema, repo_root=REPO_ROOT)

                bad_list = troot / "bad_list_fav.json"
                bad_list.write_text(json.dumps({"schema": toybox.FAVORITES_SCHEMA, "favorites": "nope"}), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "favorites list"):
                    toybox.load_favorites_outside_repo(bad_list, repo_root=REPO_ROOT)

                dedup_fav = troot / "dedup_fav.json"
                toybox.save_favorites_outside_repo(
                    dedup_fav,
                    [" synth:retro_crt_warm ", "synth:retro_crt_warm", "", "external:b.cdl"],
                    repo_root=REPO_ROOT,
                )
                self.assertEqual(
                    toybox.load_favorites_outside_repo(dedup_fav, repo_root=REPO_ROOT),
                    ["external:b.cdl", "synth:retro_crt_warm"],
                )

                # Filter edge cases: case-insensitive query, kind matching, and empty favorites intersection
                sample_entries = [
                    {"kind": "cube", "name": "WarmGrade", "label": "[CUBE] grades/WarmGrade.cube", "rel_path": "grades/WarmGrade.cube"},
                    {"kind": "cdl", "name": "StadiumSunset", "label": "[CDL] resolve/StadiumSunset.cdl", "rel_path": "resolve/StadiumSunset.cdl"},
                    {"kind": "json", "name": "NightLook", "label": "[JSON] NightLook.json", "rel_path": "NightLook.json"},
                ]
                self.assertEqual(
                    [e["name"] for e in toybox.filter_external_preset_entries(sample_entries, search_text="CDL")],
                    ["StadiumSunset"],
                )
                self.assertEqual(
                    toybox.filter_external_preset_entries(sample_entries, favorites=set(), favorites_only=True),
                    [],
                )
                self.assertEqual(
                    [
                        e["name"]
                        for e in toybox.filter_external_preset_entries(
                            sample_entries,
                            search_text="stadium",
                            favorites={"external:resolve/StadiumSunset.cdl", "external:NightLook.json"},
                            favorites_only=True,
                        )
                    ],
                    ["StadiumSunset"],
                )
                self.assertEqual(
                    toybox.filter_synth_preset_names(
                        list(toybox.LUT_SYNTH_PRESETS.keys()),
                        search_text="GOLDEN",
                    ),
                    ["stadium_golden_hour"],
                )
                self.assertEqual(
                    toybox.filter_synth_preset_names(
                        list(toybox.LUT_SYNTH_PRESETS.keys()),
                        favorites={"synth:classic_neutral"},
                        favorites_only=True,
                    ),
                    ["classic_neutral"],
                )

                # Existing file target rejected cleanly by Resolve bundle, sweep, and mood matrix exporters
                existing_file = troot / "not_a_dir.txt"
                existing_file.write_text("occupied", encoding="utf-8")
                look = toybox.make_default_look()
                with self.assertRaisesRegex(ValueError, "existing file"):
                    toybox.export_resolve_reference_bundle_outside_repo(
                        existing_file, look, toybox_exe=None, repo_root=REPO_ROOT
                    )
                with self.assertRaisesRegex(ValueError, "existing file"):
                    toybox.export_camera_sweep_outside_repo(
                        existing_file, look, toybox_exe=None, repo_root=REPO_ROOT
                    )
                with self.assertRaisesRegex(ValueError, "existing file"):
                    toybox.export_mood_matrix_outside_repo(
                        existing_file, look, toybox_exe=None, repo_root=REPO_ROOT
                    )

                # Zero-PIL, zero-PySide6 fallback Resolve Reference Bundle writes all 8 files without .tmp leftovers
                nodeps_bundle = troot / "nodeps_resolve_bundle"
                res_nd = toybox.export_resolve_reference_bundle_outside_repo(
                    nodeps_bundle,
                    look,
                    toybox_exe=None,
                    width=160,
                    height=90,
                    lut_size=4,
                    showcase_scene="keeper_save",
                    repo_root=REPO_ROOT,
                )
                self.assertTrue(res_nd["ok"])
                self.assertEqual(res_nd["backend"], "python_fallback")
                self.assertEqual(len({res_nd["classic_frame_hash"], res_nd["hd2d_frame_hash"], res_nd["depth_frame_hash"]}), 3)
                self.assertEqual([p.name for p in nodeps_bundle.glob("*.tmp")], [])

    def test_pyside6_phase20_zero_pil_search_favorites_and_shortcut_edge_cases_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import Qt  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            with self.assertRaisesRegex(ValueError, "inside Git repo"):
                toybox.launch_toybox_ui(favorites_path=REPO_ROOT / "build" / "illegal_ui_favs.json")

            with tempfile.TemporaryDirectory(prefix="captain_toybox_p20_uiedge_") as tmp:
                troot = Path(tmp)
                lib_dir = troot / "ext_lib"
                lib_dir.mkdir()
                sunset = toybox.make_default_look()
                sunset.update(toybox.MOOD_STARTERS["golden_sunset"])
                sunset["look_name"] = "sunset_stadium"
                toybox.save_look_json_outside_repo(lib_dir / "sunset_stadium.json", sunset, repo_root=REPO_ROOT)
                fav_file = troot / "ui_edge_favorites.json"

                win = toybox.launch_toybox_ui(favorites_path=fav_file)
                try:
                    win.set_external_library_folder(lib_dir)

                    # Typing shortcut digits/space inside preset_search_edit preserves query and does not change view/anim
                    win.set_compare_mode("slot_a")
                    win.preset_search_edit.setFocus()
                    QTest.keyClick(win.preset_search_edit, Qt.Key.Key_1)
                    QTest.keyClick(win.preset_search_edit, Qt.Key.Key_6)
                    QTest.keyClick(win.preset_search_edit, Qt.Key.Key_Space)
                    app.processEvents()
                    self.assertEqual(win.preset_search_edit.text(), "16 ")
                    self.assertEqual(win.compare_mode, "slot_a")
                    self.assertFalse(win.play_anim_chk.isChecked())

                    # Empty search matches show safe placeholder items; library favorite toggle returns False cleanly
                    win.preset_search_edit.setText("zzzz_nonexistent_preset")
                    app.processEvents()
                    self.assertEqual(win.lut_synth_preset_combo.count(), 1)
                    self.assertIsNone(win.lut_synth_preset_combo.itemData(0))
                    self.assertIn("No matching", win.lut_synth_preset_combo.itemText(0))
                    self.assertEqual(win.library_combo.count(), 1)
                    self.assertIsNone(win.library_combo.itemData(0))
                    self.assertFalse(win.toggle_favorite_current_library_entry())
                    self.assertEqual(win.favorite_presets, set())

                    # Star then unstar synth preset & external entry updates ★ labels and persisted JSON cleanly
                    win.preset_search_edit.clear()
                    app.processEvents()
                    idx_night = win.lut_synth_preset_combo.findData("championship_night")
                    self.assertGreaterEqual(idx_night, 0)
                    win.lut_synth_preset_combo.setCurrentIndex(idx_night)
                    self.assertTrue(win.toggle_favorite_current_synth_preset())
                    self.assertTrue(win.is_synth_preset_favorite("championship_night"))
                    self.assertFalse(win.toggle_favorite_current_synth_preset())
                    self.assertFalse(win.is_synth_preset_favorite("championship_night"))
                    self.assertEqual(toybox.load_favorites_outside_repo(fav_file, repo_root=REPO_ROOT), [])
                finally:
                    win.close()
                    app.processEvents()

    def test_phase21_zero_pil_look_json_and_ui_state_roundtrip(self) -> None:
        has_qt = True
        try:
            os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            has_qt = False
            QApplication = None  # type: ignore[assignment]

        with tempfile.TemporaryDirectory(prefix="captain_toybox_p21_json_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                look = toybox.make_default_look()
                look["weather_mood"] = "snow"
                look["showcase_scene"] = "goal_celebration"
                look["synth_lut"] = toybox.make_lut_synth_params(
                    "stadium_golden_hour",
                    size=33,
                    lift=[-0.02, 0.01, 0.03],
                    gamma=[1.05, 1.0, 0.92],
                    gain=[1.12, 1.01, 0.86],
                    contrast=1.15,
                    saturation=1.18,
                    warmth=0.32,
                    highlight_rolloff=0.55,
                )
                saved = toybox.save_look_json_outside_repo(troot / "p21_look.json", look, repo_root=REPO_ROOT)
                loaded = toybox.load_look_json(saved)
                self.assertEqual(loaded["weather_mood"], "snow")
                self.assertEqual(loaded["showcase_scene"], "goal_celebration")
                self.assertEqual(loaded["synth_lut"]["preset"], "stadium_golden_hour")
                self.assertEqual(loaded["synth_lut"]["size"], 33)
                self.assertAlmostEqual(loaded["synth_lut"]["highlight_rolloff"], 0.55, places=4)

                if not has_qt or QApplication is None:
                    return
                app = QApplication.instance() or QApplication([])
                win = toybox.launch_toybox_ui(initial_look_a=loaded)
                try:
                    self.assertEqual(win.showcase_scene, "goal_celebration")
                    self.assertEqual(win.scene_combo.currentText(), "goal_celebration")
                    self.assertEqual(win.weather_tod_combo.currentText(), "snow")
                    self.assertEqual(win.lut_synth_params["preset"], "stadium_golden_hour")
                    self.assertEqual(win.lut_synth_params["size"], 33)
                    self.assertEqual(win.lut_synth_size_combo.currentData(), 33)
                    self.assertEqual(win.lut_synth_sliders["highlight_rolloff"].value(), 55)

                    # Snapshot isolation: deep-copied synth_lut is not mutated by subsequent slider edits
                    win.save_snapshot(0)
                    win.lut_synth_sliders["warmth"].setValue(-50)
                    app.processEvents()
                    self.assertAlmostEqual(win.snapshots[0]["look"]["synth_lut"]["warmth"], 0.32, places=3)
                    win.recall_snapshot(0, "slot_a")
                    self.assertAlmostEqual(win.lut_synth_params["warmth"], 0.32, places=3)
                finally:
                    win.close()
                    app.processEvents()

    def test_phase22_zero_pil_clipping_and_classic_vs_hd2d_delta_metrics(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_toybox_p22_metrics_") as tmp:
            troot = Path(tmp)
            with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
                # 1. Extended scope metrics preserve all prior keys & add crush/channel/range telemetry
                grad_bmp = troot / "grad.bmp"
                _write_test_bmp(
                    grad_bmp,
                    4,
                    2,
                    lambda x, _y: (0, 0, 0) if x == 0 else ((255, 255, 255) if x == 1 else (255, 10, 128)),
                    bpp=24,
                )
                sm = toybox.compute_bmp_scope_metrics(grad_bmp, bins=16)
                self.assertEqual(sm["pixel_count"], 8)
                self.assertAlmostEqual(sm["shadow_clip_pct"], 25.0, places=3)
                self.assertAlmostEqual(sm["shadow_crush_pct"], 25.0, places=3)
                self.assertAlmostEqual(sm["highlight_clip_pct"], 25.0, places=3)
                self.assertAlmostEqual(sm["channel_shadow_crush_pct"], 25.0, places=3)
                self.assertAlmostEqual(sm["channel_highlight_clip_pct"], 75.0, places=3)
                self.assertAlmostEqual(sm["min_luma"], 0.0, places=5)
                self.assertAlmostEqual(sm["max_luma"], 1.0, places=5)
                self.assertEqual(len(sm["mean_rgb"]), 3)

                # 2. Identical 24bpp (bottom-up) vs 32bpp (top-down) BMP bytes yield zero delta
                ref_24 = troot / "ref24.bmp"
                _write_test_bmp(ref_24, 4, 2, lambda x, y: (20 + x * 30, 40 + y * 50, 180), bpp=24)
                td_w, td_h = 4, 2
                td_px = bytearray(td_w * td_h * 4)
                for y in range(td_h):
                    src_y = td_h - 1 - y
                    for x in range(td_w):
                        off = (y * td_w + x) * 4
                        td_px[off : off + 4] = bytes((180, 40 + src_y * 50, 20 + x * 30, 255))
                td_32_bytes = (
                    struct.pack("<2sIHHI", b"BM", 54 + len(td_px), 0, 0, 54)
                    + struct.pack("<IiiHHIIIIII", 40, td_w, -td_h, 1, 32, 3, len(td_px), 2835, 2835, 0, 0)
                    + bytes(td_px)
                )
                zero_delta = toybox.compute_classic_vs_hd2d_delta_metrics(ref_24.read_bytes(), td_32_bytes)
                self.assertAlmostEqual(zero_delta["mean_luma_delta"], 0.0, places=6)
                self.assertAlmostEqual(zero_delta["rms_color_diff"], 0.0, places=6)
                self.assertEqual(zero_delta["max_channel_delta_u8"], 0)
                self.assertAlmostEqual(zero_delta["max_channel_delta"], 0.0, places=6)
                self.assertAlmostEqual(zero_delta["changed_pixel_pct"], 0.0, places=4)

                # 3. Known synthetic contrast/clipping pair verifies exact delta & clipping percentages
                classic_bmp = troot / "classic_uniform.bmp"
                hd2d_bmp = troot / "hd2d_split_clip.bmp"
                _write_test_bmp(classic_bmp, 4, 2, lambda _x, _y: (100, 100, 100), bpp=24)
                _write_test_bmp(hd2d_bmp, 4, 2, lambda x, _y: (255, 255, 255) if x < 2 else (0, 0, 0), bpp=24)
                syn_delta = toybox.compute_classic_vs_hd2d_delta_metrics(
                    classic_bmp.read_bytes(),
                    hd2d_bmp.read_bytes(),
                )
                self.assertAlmostEqual(syn_delta["highlight_clip_pct"], 50.0, places=3)
                self.assertAlmostEqual(syn_delta["shadow_crush_pct"], 50.0, places=3)
                self.assertAlmostEqual(syn_delta["classic_highlight_clip_pct"], 0.0, places=3)
                self.assertAlmostEqual(syn_delta["classic_shadow_crush_pct"], 0.0, places=3)
                self.assertEqual(syn_delta["max_channel_delta_u8"], 155)
                self.assertAlmostEqual(syn_delta["max_channel_delta"], 155.0 / 255.0, places=5)
                expected_rms_u8 = math.sqrt((155 * 155 + 100 * 100) / 2.0)
                self.assertAlmostEqual(syn_delta["rms_color_diff_u8"], expected_rms_u8, places=3)
                expected_mean_luma_delta = ((255.0 + 0.0) / 2.0 - 100.0) / 255.0
                self.assertAlmostEqual(syn_delta["mean_luma_delta"], expected_mean_luma_delta, places=5)

                # 4. Clipping overlay mask + telemetry summary formatting
                _w, _h, bgr_buf = toybox._read_bmp_top_down_bgr24(hd2d_bmp)
                overlaid, hi_n, sh_n = toybox.apply_clipping_overlay_bgr24(bgr_buf, 4, 2)
                self.assertEqual((hi_n, sh_n), (4, 4))
                self.assertEqual(tuple(overlaid[:3]), (48, 92, 255))
                self.assertEqual(tuple(overlaid[6:9]), (255, 210, 40))
                summary = toybox.format_scope_telemetry_summary(sm, syn_delta)
                self.assertIn("HiClip 25.00%", summary)
                self.assertIn("ShadCrush 25.00%", summary)
                self.assertIn("Classic->HD2D dLuma", summary)
                self.assertIn("MaxCh 155", summary)

                # 5. Dimension mismatch & invalid BMP bytes raise ValueError cleanly
                mismatch_bmp = troot / "mismatch.bmp"
                _write_test_bmp(mismatch_bmp, 2, 2, lambda _x, _y: (10, 20, 30), bpp=24)
                with self.assertRaisesRegex(ValueError, "dimensions must match"):
                    toybox.compute_classic_vs_hd2d_delta_metrics(classic_bmp.read_bytes(), mismatch_bmp.read_bytes())
                with self.assertRaises(ValueError):
                    toybox.compute_classic_vs_hd2d_delta_metrics(b"BAD", hd2d_bmp.read_bytes())

                # 6. Fallback Classic vs Sunset HD-2D render delta
                fb_classic = troot / "fb_classic.bmp"
                fb_hd2d = troot / "fb_hd2d.bmp"
                sunset = toybox.make_default_look()
                sunset.update(toybox.MOOD_STARTERS["golden_sunset"])
                toybox.render_toybox_bmp(
                    None,
                    sunset,
                    sunset,
                    compare_mode="classic_original",
                    showcase_scene="dribble",
                    width=160,
                    height=90,
                    out_bmp=fb_classic,
                )
                toybox.render_toybox_bmp(
                    None,
                    sunset,
                    sunset,
                    compare_mode="slot_a",
                    showcase_scene="dribble",
                    width=160,
                    height=90,
                    out_bmp=fb_hd2d,
                )
                fb_delta = toybox.compute_classic_vs_hd2d_delta_metrics(fb_classic.read_bytes(), fb_hd2d.read_bytes())
                self.assertGreater(fb_delta["rms_color_diff"], 0.0)
                self.assertGreater(fb_delta["max_channel_delta_u8"], 0)

    def test_pyside6_phase22_zero_pil_scopes_telemetry_and_clip_overlay_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            win = toybox.launch_toybox_ui()
            try:
                app.processEvents()
                self.assertIsNotNone(win.last_scope_metrics)
                self.assertIsNotNone(win.last_delta_metrics)
                self.assertIn("shadow_crush_pct", win.last_scope_metrics)
                self.assertIn("rms_color_diff", win.last_delta_metrics)
                self.assertIn("max_channel_delta_u8", win.last_delta_metrics)

                telemetry_initial = win.scopes_widget.telemetry_label.text()
                self.assertIn("HiClip", telemetry_initial)
                self.assertIn("ShadCrush", telemetry_initial)
                self.assertIn("Classic->HD2D", telemetry_initial)
                self.assertIn("RMS", telemetry_initial)
                self.assertIn("MaxCh", telemetry_initial)

                # Changing mood & contrast updates live Classic-vs-HD-2D telemetry
                win.apply_mood_starter("night_floodlight")
                win._spin_controls["contrast"].setValue(1.65)
                app.processEvents()
                telemetry_night = win.scopes_widget.telemetry_label.text()
                self.assertNotEqual(telemetry_night, telemetry_initial)
                self.assertGreater(win.last_delta_metrics["rms_color_diff"], 0.0)

                # Highlight/Shadow Clipping Overlay toggle renders cleanly without altering preview BMP metrics
                self.assertFalse(win.highlight_clip_overlay)
                win.clip_overlay_chk.setChecked(True)
                app.processEvents()
                self.assertTrue(win.highlight_clip_overlay)
                self.assertIsNotNone(win.preview_label.pixmap())
                self.assertFalse(win.preview_label.pixmap().isNull())
                win.scopes_widget.repaint()

                win.set_highlight_clip_overlay(False)
                app.processEvents()
                self.assertFalse(win.highlight_clip_overlay)

                # Hiding Scopes hides telemetry label alongside scope graphs; re-enabling restores both
                win.scopes_chk.setChecked(False)
                app.processEvents()
                self.assertFalse(win.scopes_widget.isVisible())
                win.scopes_chk.setChecked(True)
                app.processEvents()
                self.assertTrue(win.scopes_widget.isVisible())
                self.assertTrue(win.scopes_widget.telemetry_label.isVisible())
            finally:
                win.close()
                app.processEvents()

    def test_phase23_zero_pil_snapshot_pair_delta_and_shortcuts_guide_helpers(self) -> None:
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            guide_md = toybox.format_toybox_shortcuts_guide(format="markdown")
            self.assertTrue(guide_md["ok"])
            self.assertEqual(guide_md["count"], len(toybox.TOYBOX_SHORTCUTS))
            for token in ("1", "6", "F1 .. F8", "Ctrl+Z / Ctrl+Y", "[ / ]", "Ctrl+S", "Shift+Left-Click", "?"):
                self.assertIn(token, guide_md["markdown"])

            guide_txt = toybox.format_toybox_shortcuts_guide(format="text")
            self.assertIn("HD-2D Look-Dev Toybox", guide_txt["text"])
            with self.assertRaises(ValueError):
                toybox.format_toybox_shortcuts_guide(format="html")

            base_look = toybox.make_default_look()
            same_delta = toybox.compute_look_pair_delta_metrics(
                None,
                base_look,
                dict(base_look),
                showcase_scene="dribble",
                width=160,
                height=90,
                backend="cpu",
                ref_label="Snap 1",
                cmp_label="Snap 1",
            )
            self.assertTrue(same_delta["ok"])
            self.assertAlmostEqual(same_delta["rms_color_diff"], 0.0, places=6)
            self.assertAlmostEqual(same_delta["mean_luma_delta"], 0.0, places=6)
            self.assertEqual(same_delta["max_channel_delta_u8"], 0)
            self.assertAlmostEqual(same_delta["changed_pixel_pct"], 0.0, places=4)

            sunset_look = toybox.make_default_look()
            sunset_look.update(toybox.MOOD_STARTERS["golden_sunset"])
            sunset_look["contrast"] = 1.45
            pair_delta = toybox.compute_look_pair_delta_metrics(
                None,
                base_look,
                sunset_look,
                showcase_scene="duel_clash",
                width=160,
                height=90,
                backend="cpu",
                ref_label="Snap 1",
                cmp_label="Snap 2",
            )
            self.assertTrue(pair_delta["ok"])
            self.assertGreater(pair_delta["rms_color_diff"], 0.0)
            self.assertGreater(pair_delta["max_channel_delta_u8"], 0)
            self.assertGreater(pair_delta["changed_pixel_pct"], 0.0)
            summary = toybox.format_snapshot_delta_summary(pair_delta)
            self.assertIn("Snap 1 vs Snap 2", summary)
            self.assertIn("RMS ", summary)
            self.assertIn("dLuma ", summary)
            self.assertIn("Peak ", summary)
            self.assertIn("Changed ", summary)
            self.assertIn("Snap Delta: --", toybox.format_snapshot_delta_summary(None))

            with self.assertRaises(ValueError):
                toybox.compute_look_pair_delta_metrics(None, None, sunset_look)  # type: ignore[arg-type]

    def test_pyside6_phase23_zero_pil_snapshot_delta_and_shortcuts_dialog_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtCore import Qt  # type: ignore[import-not-found]
            from PySide6.QtTest import QTest  # type: ignore[import-not-found]
            from PySide6.QtWidgets import QApplication, QFileDialog  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        app = QApplication.instance() or QApplication([])
        with mock.patch.dict(sys.modules, {"PIL": None, "PIL.Image": None}):
            win = toybox.launch_toybox_ui()
            try:
                app.processEvents()

                # 1. Empty snapshot slot compare degrades cleanly
                self.assertIsNone(win.compare_snapshot_slots("snap:0", "current"))
                self.assertIn("empty", win.snap_delta_label.text().lower())

                # 2. Save Snap 1 (clear_day) & Snap 2 (night_floodlight + contrast), then compare A vs B
                win.apply_mood_starter("clear_day")
                win.save_snapshot(0)
                app.processEvents()
                self.assertIsNotNone(win.last_snapshot_delta_metrics)
                self.assertAlmostEqual(win.last_snapshot_delta_metrics["rms_color_diff"], 0.0, places=6)

                win.apply_mood_starter("night_floodlight")
                win._spin_controls["contrast"].setValue(1.55)
                win.save_snapshot(1)
                app.processEvents()

                # Live Snap 1 vs Current updated automatically on mood/contrast change
                self.assertIn("Snap 1 vs Current", win.snap_delta_label.text())
                self.assertGreater(win.last_snapshot_delta_metrics["rms_color_diff"], 0.0)

                # Compare Snap 1 vs Snap 2 via combo + Compare button
                win.snap_compare_a_combo.setCurrentIndex(win.snap_compare_a_combo.findData("snap:0"))
                win.snap_compare_b_combo.setCurrentIndex(win.snap_compare_b_combo.findData("snap:1"))
                win.snap_compare_btn.click()
                app.processEvents()
                snap_pair = win.last_snapshot_delta_metrics
                self.assertIsNotNone(snap_pair)
                self.assertEqual(snap_pair["ref_label"], "Snap 1")
                self.assertEqual(snap_pair["cmp_label"], "Snap 2")
                self.assertGreater(snap_pair["rms_color_diff"], 0.0)
                self.assertGreater(snap_pair["max_channel_delta_u8"], 0)
                self.assertGreater(snap_pair["changed_pixel_pct"], 0.0)
                self.assertIn("Snap 1 vs Snap 2", win.snap_delta_label.text())
                self.assertIn("RMS ", win.snap_delta_label.text())
                self.assertIn("dLuma ", win.snap_delta_label.text())
                self.assertIn("Peak ", win.snap_delta_label.text())
                self.assertIn("Changed ", win.snap_delta_label.text())
                self.assertEqual(win.scopes_widget._snapshot_delta_metrics, snap_pair)

                # Look A vs Look B works directly without requiring saved snapshots
                win.recall_snapshot(0, "slot_b")
                ab_delta = win.compare_snapshot_slots("slot_a", "slot_b")
                self.assertIsNotNone(ab_delta)
                self.assertEqual(ab_delta["ref_label"], "Look A")
                self.assertEqual(ab_delta["cmp_label"], "Look B")
                self.assertGreater(ab_delta["rms_color_diff"], 0.0)
                self.assertIn("Look A vs Look B", win.snap_delta_label.text())

                # 3. Shortcuts / Quick Guide modal dialog via '?' button, '?' hotkey (with/without Shift), and Esc close
                self.assertEqual(win.shortcuts_btn.text(), "?")
                win.shortcuts_btn.click()
                app.processEvents()
                dlg = win._shortcuts_dialog
                self.assertIsNotNone(dlg)
                self.assertTrue(dlg.isModal())
                self.assertTrue(dlg.isVisible())
                self.assertEqual(dlg.shortcuts_table.rowCount(), len(toybox.TOYBOX_SHORTCUTS))
                shortcuts_listed = [
                    dlg.shortcuts_table.item(r, 0).text() for r in range(dlg.shortcuts_table.rowCount())
                ]
                for expected_key in ("1", "6", "F1 .. F8", "Ctrl+Z / Ctrl+Y", "[ / ]", "Ctrl+S", "Shift+Left-Click", "?"):
                    self.assertIn(expected_key, shortcuts_listed)
                QTest.keyClick(dlg, Qt.Key.Key_Escape)
                app.processEvents()
                self.assertIsNone(win._shortcuts_dialog)

                win.preview_label.setFocus()
                QTest.keyClick(win, Qt.Key.Key_Question, Qt.KeyboardModifier.ShiftModifier)
                app.processEvents()
                self.assertIsNotNone(win._shortcuts_dialog)
                self.assertTrue(win._shortcuts_dialog.isVisible())
                win._shortcuts_dialog.close()
                app.processEvents()

                # 4. '[' / ']' frame stepping and Ctrl+S save shortcut
                win.preview_label.setFocus()
                f0 = win.frame_num
                QTest.keyClick(win, Qt.Key.Key_BracketRight)
                app.processEvents()
                self.assertEqual(win.frame_num, f0 + 1)
                QTest.keyClick(win, Qt.Key.Key_BracketLeft)
                app.processEvents()
                self.assertEqual(win.frame_num, f0)

                with tempfile.TemporaryDirectory(prefix="captain_toybox_p23_save_") as tmp:
                    out_json = Path(tmp) / "ctrl_s_look.json"
                    with mock.patch.object(QFileDialog, "getSaveFileName", return_value=(str(out_json), "JSON (*.json)")):
                        QTest.keyClick(win, Qt.Key.Key_S, Qt.KeyboardModifier.ControlModifier)
                        app.processEvents()
                    self.assertTrue(out_json.is_file())
                    loaded = toybox.load_look_json(out_json)
                    self.assertEqual(loaded["weather_mood"], "night_floodlight")

                # 5. Search box focus does NOT steal digits, '?', '[', ']', or Space
                win.set_compare_mode("slot_a")
                frame_before = win.frame_num
                win.preset_search_edit.clear()
                win.preset_search_edit.setFocus()
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_1)
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_6)
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_Question)
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_BracketLeft)
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_BracketRight)
                QTest.keyClick(win.preset_search_edit, Qt.Key.Key_Space)
                app.processEvents()
                self.assertEqual(win.preset_search_edit.text(), "16?[] ")
                self.assertEqual(win.compare_mode, "slot_a")
                self.assertEqual(win.frame_num, frame_before)
                self.assertFalse(win.play_anim_chk.isChecked())
                self.assertIsNone(win._shortcuts_dialog)
            finally:
                win.close()
                app.processEvents()

    def test_zero_pil_or_pillow_imports_in_toybox_modules(self) -> None:
        import ast

        for py_path in (
            Path(__file__).resolve().parent / "hd2d_lookdev_toybox.py",
            Path(__file__).resolve(),
        ):
            tree = ast.parse(py_path.read_text(encoding="utf-8"), filename=str(py_path))
            for node in ast.walk(tree):
                if isinstance(node, ast.Import):
                    for alias in node.names:
                        top = alias.name.split(".")[0].lower()
                        self.assertNotIn(top, ("pil", "pillow"), f"Forbidden Pillow import in {py_path}: {alias.name}")
                elif isinstance(node, ast.ImportFrom):
                    mod = (node.module or "").split(".")[0].lower()
                    self.assertNotIn(mod, ("pil", "pillow"), f"Forbidden Pillow import in {py_path}: {node.module}")

    def test_cli_stage_chr_rom_sprite_pack_and_live_snapshot_roundtrip(self) -> None:
        exe = toybox.find_toybox_binary()
        if exe is None:
            self.skipTest("captain-hd2d-toybox binary not compiled in active build directory")

        look_a = toybox.make_default_look()
        look_b = toybox.make_default_look()
        with tempfile.TemporaryDirectory(prefix="captain_toybox_stage_chr_") as tmp:
            troot = Path(tmp)
            nes_path = troot / "synthetic.nes"
            nes_bytes = bytearray(16 + 16384 + 8192)
            nes_bytes[0:4] = b"NES\x1a"
            nes_bytes[4] = 1
            nes_bytes[5] = 1
            for k in range(8192):
                nes_bytes[16 + 16384 + k] = (k * 17 + 3) & 0xFF
            nes_path.write_bytes(bytes(nes_bytes))

            snap_path = troot / "live_snap.json"
            snap_path.write_text(
                json.dumps(
                    {
                        "schema": "captain.hd2d.toybox_live_snapshot.v1",
                        "scene": "penalty_kick",
                        "stage": 12,
                        "frame_num": 19,
                        "camera": {"tilt_deg": 28.0, "fov_deg": 41.0, "zoom": 1.12, "focal_distance": 0.48},
                    }
                ),
                encoding="utf-8",
            )

            st_chr = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="slot_a",
                showcase_scene="dribble",
                stage=7,
                chr_rom=str(nes_path),
                width=240,
                height=135,
                out_bmp=troot / "chr_st7.bmp",
            )
            self.assertTrue(st_chr["ok"])
            self.assertEqual(st_chr["stage"], 7)
            self.assertGreaterEqual(int(st_chr["chr_tile_count"]), 512)

            st_snap = toybox.render_toybox_bmp(
                exe,
                look_a,
                look_b,
                compare_mode="slot_a",
                showcase_scene="penalty_kick",
                stage=12,
                live_scene_snapshot=str(snap_path),
                width=240,
                height=135,
                out_bmp=troot / "snap_st12.bmp",
            )
            self.assertTrue(st_snap["ok"])
            self.assertEqual(st_snap["stage"], 12)
            self.assertEqual(st_snap["showcase_scene"], "penalty_kick")
            self.assertTrue(st_snap["live_snapshot_active"])

            # Invalid stage bounds must raise ValueError cleanly before launching subprocess.
            with self.assertRaises(ValueError):
                toybox.render_toybox_bmp(exe, look_a, look_b, stage=99, out_bmp=troot / "bad.bmp")

            local_pack = REPO_ROOT.parent / "Captain-Majid-analysis" / "local_ct2_texture_pack" / "sprite_pack.json"
            if not local_pack.is_file():
                alt_pack = Path(r"F:\Captain-Majid-analysis\local_ct2_texture_pack\sprite_pack.json")
                if alt_pack.is_file():
                    local_pack = alt_pack
            if local_pack.is_file():
                st_pack = toybox.render_toybox_bmp(
                    exe,
                    look_a,
                    look_b,
                    compare_mode="slot_a",
                    showcase_scene="story_cutscene",
                    stage=15,
                    sprite_pack=str(local_pack),
                    width=320,
                    height=180,
                    out_bmp=troot / "pack_story.bmp",
                )
                self.assertTrue(st_pack["ok"])
                self.assertEqual(st_pack["stage"], 15)
                self.assertGreater(int(st_pack["pack_sprite_count"]), 50)

    def test_pyside6_live_capture_stage_kit_and_texture_ui(self) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            self.skipTest("PySide6 not installed in active interpreter")

        import socketserver
        import threading

        class _MockTelemetryHandler(socketserver.StreamRequestHandler):
            def handle(self) -> None:
                _ = self.rfile.readline()
                payload = {
                    "jsonrpc": "2.0",
                    "id": 1,
                    "result": {
                        "ok": True,
                        "match_phase": "shot_resolution",
                        "stage": 14,
                        "frame_index": 88,
                        "home_goals": 2,
                        "away_goals": 1,
                        "hd2d_camera": {"pitch_tilt_deg": 26.0, "fov_deg": 40.0, "zoom": 1.15},
                    },
                }
                self.wfile.write((json.dumps(payload) + "\n").encode("utf-8"))

        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            self.assertEqual(win.stage_spin.minimum(), 1)
            self.assertEqual(win.stage_spin.maximum(), 34)
            win.set_stage(7)
            app.processEvents()
            self.assertEqual(win.stage, 7)
            self.assertEqual(win.stage_spin.value(), 7)

            with socketserver.TCPServer(("127.0.0.1", 0), _MockTelemetryHandler) as srv:
                port = srv.server_address[1]
                thr = threading.Thread(target=srv.handle_request, daemon=True)
                thr.start()
                cap_res = win.capture_live_frame_from_game_or_recording(port=port)
                thr.join(timeout=2.0)
            self.assertTrue(cap_res.get("ok"))
            self.assertEqual(cap_res.get("source"), "live_rpc")
            self.assertEqual(win.showcase_scene, "special_shot")
            self.assertEqual(win.stage, 14)

            with tempfile.TemporaryDirectory(prefix="captain_toybox_live_cap_") as tmp:
                snap_json = Path(tmp) / "rec_frame.json"
                snap_json.write_text(
                    json.dumps(
                        {
                            "schema": "captain.hd2d.toybox_live_snapshot.v1",
                            "scene": "ball_flight",
                            "stage": 9,
                            "frame_num": 31,
                        }
                    ),
                    encoding="utf-8",
                )
                file_res = win.capture_live_frame_from_game_or_recording(snapshot_path=snap_json)
                self.assertTrue(file_res.get("ok"))
                self.assertEqual(file_res.get("source"), "snapshot_file")
                self.assertEqual(win.showcase_scene, "ball_flight")
                self.assertEqual(win.stage, 9)

            win.clear_live_scene_snapshot()
            self.assertEqual(win.live_snapshot_path, "")
        finally:
            win.close()
            app.processEvents()

    def test_ct2_eye_level_camera_view_default_cli_and_ui(self) -> None:
        self.assertEqual(toybox.CAMERA_VIEWS, ("ct2_eye_level", "diorama_3d"))
        self.assertEqual(toybox.normalize_camera_view("eye_level"), "ct2_eye_level")
        self.assertEqual(toybox.normalize_camera_view("diorama"), "diorama_3d")
        with self.assertRaises(ValueError):
            toybox.normalize_camera_view("overhead_invalid")

        def_look = toybox.make_default_look()
        self.assertEqual(def_look["camera_view"], "ct2_eye_level")
        diorama_look = dict(def_look, camera_view="diorama_3d")

        # Fallback depth samples match ct2_eye_level geometry (sky ~0.94, stands ~0.86, hero ~0.50).
        self.assertGreaterEqual(toybox.pick_focus_depth_at_uv(None, def_look, u=0.50, v=0.08)["depth"], 0.90)
        self.assertAlmostEqual(toybox.pick_focus_depth_at_uv(None, def_look, u=0.50, v=0.36)["depth"], 0.86, places=2)
        self.assertAlmostEqual(toybox.pick_focus_depth_at_uv(None, def_look, u=0.48, v=0.70)["depth"], 0.50, places=2)

        with tempfile.TemporaryDirectory(prefix="captain_toybox_eyecam_fb_") as tmp:
            troot = Path(tmp)
            fb_eye = troot / "eye.bmp"
            fb_dio = troot / "dio.bmp"
            toybox.render_toybox_bmp(None, def_look, def_look, compare_mode="slot_a", width=240, height=135, out_bmp=fb_eye)
            toybox.render_toybox_bmp(None, diorama_look, diorama_look, compare_mode="slot_a", width=240, height=135, out_bmp=fb_dio)
            self.assertNotEqual(fb_eye.read_bytes(), fb_dio.read_bytes())

        exe = toybox.find_toybox_binary()
        if exe is not None:
            with tempfile.TemporaryDirectory(prefix="captain_toybox_eyecam_cli_") as tmp:
                troot = Path(tmp)
                eye_bmp = troot / "cli_eye.bmp"
                dio_bmp = troot / "cli_dio.bmp"
                p_eye = subprocess.run(
                    [str(exe), "--backend", "cpu", "--camera-view", "ct2_eye_level", "--cutin-overlay", "--render-bmp", str(eye_bmp)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                    check=True,
                )
                p_dio = subprocess.run(
                    [str(exe), "--backend", "cpu", "--camera-view", "diorama_3d", "--render-bmp", str(dio_bmp)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=30,
                    check=True,
                )
                st_eye = json.loads(p_eye.stdout.strip().splitlines()[-1])
                st_dio = json.loads(p_dio.stdout.strip().splitlines()[-1])
                self.assertEqual(st_eye["camera_view"], "ct2_eye_level")
                self.assertEqual(st_dio["camera_view"], "diorama_3d")
                self.assertNotEqual(st_eye["frame_hash"], st_dio["frame_hash"])

                bad_cv = subprocess.run(
                    [str(exe), "--camera-view", "bad_view"],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    timeout=20,
                )
                self.assertNotEqual(bad_cv.returncode, 0)

        try:
            from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]
        except Exception:
            return
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        app = QApplication.instance() or QApplication([])
        win = toybox.launch_toybox_ui()
        try:
            self.assertEqual(win.camera_view_combo.currentText(), "ct2_eye_level")
            self.assertEqual(win.look_a["camera_view"], "ct2_eye_level")
            win.set_camera_view("diorama_3d")
            app.processEvents()
            self.assertEqual(win.camera_view_combo.currentText(), "diorama_3d")
            self.assertEqual(win.look_a["camera_view"], "diorama_3d")
            win.set_camera_view("ct2_eye_level")
            app.processEvents()
            self.assertEqual(win.camera_view_combo.currentText(), "ct2_eye_level")
        finally:
            win.close()
            app.processEvents()

    def test_persistent_stdio_server_parity_and_scopes(self) -> None:
        exe = toybox.find_toybox_binary()
        if exe is None:
            self.skipTest("captain-hd2d-toybox binary not compiled in active build directory")

        look_a = toybox.make_default_look()
        look_b = dict(toybox.make_default_look(), **toybox.MOOD_STARTERS["night_floodlight"])
        with tempfile.TemporaryDirectory(prefix="captain_toybox_worker_test_") as tmp:
            troot = Path(tmp)
            worker = toybox._ToyboxWorkerClient(exe, troot)
            try:
                pong = worker._request({"cmd": "ping"})
                self.assertTrue(pong.get("ok"))
                self.assertTrue(pong.get("pong"))

                out_bmp = troot / "frame1.bmp"
                st = worker.render(
                    look_a,
                    look_b,
                    compare_mode="split_wipe",
                    showcase_scene="dribble",
                    split_ratio=0.45,
                    frame_num=1,
                    width=320,
                    height=180,
                    backend="auto",
                    out_bmp=out_bmp,
                    include_scopes=True,
                    include_delta=True,
                )
                self.assertTrue(st.get("ok"))
                self.assertTrue(out_bmp.is_file())
                cpp_scopes = st.get("scope_metrics")
                cpp_delta = st.get("delta_metrics")
                self.assertIsInstance(cpp_scopes, dict)
                self.assertIsInstance(cpp_delta, dict)

                py_scopes = toybox.compute_bmp_scope_metrics(out_bmp.read_bytes(), bins=64)
                self.assertEqual(cpp_scopes["r_hist"], py_scopes["r_hist"])
                self.assertEqual(cpp_scopes["g_hist"], py_scopes["g_hist"])
                self.assertEqual(cpp_scopes["b_hist"], py_scopes["b_hist"])
                self.assertEqual(cpp_scopes["luma_hist"], py_scopes["luma_hist"])
                self.assertEqual(cpp_scopes["r_parade"], py_scopes["r_parade"])
                self.assertAlmostEqual(cpp_scopes["avg_luma"], py_scopes["avg_luma"], places=5)
                self.assertAlmostEqual(cpp_scopes["shadow_crush_pct"], py_scopes["shadow_crush_pct"], places=3)
                self.assertAlmostEqual(cpp_scopes["highlight_clip_pct"], py_scopes["highlight_clip_pct"], places=3)

                classic_bmp = troot / "classic_ref.bmp"
                hd2d_bmp = troot / "hd2d_ref.bmp"
                toybox.render_toybox_bmp(exe, look_a, look_b, compare_mode="classic_original", showcase_scene="dribble", frame_num=1, width=320, height=180, out_bmp=classic_bmp)
                toybox.render_toybox_bmp(exe, look_a, look_b, compare_mode="slot_a", showcase_scene="dribble", frame_num=1, width=320, height=180, out_bmp=hd2d_bmp)
                py_delta = toybox.compute_classic_vs_hd2d_delta_metrics(classic_bmp.read_bytes(), hd2d_bmp.read_bytes())
                self.assertAlmostEqual(cpp_delta["rms_color_diff"], py_delta["rms_color_diff"], places=4)
                self.assertAlmostEqual(cpp_delta["mean_luma_delta"], py_delta["mean_luma_delta"], places=4)
                self.assertEqual(cpp_delta["max_channel_delta_u8"], py_delta["max_channel_delta_u8"])

                uv_res = worker.pick_focus_uv(look_a, look_b, u=0.50, v=0.68, compare_mode="slot_a", showcase_scene="dribble", backend="cpu")
                self.assertTrue(uv_res.get("ok"))
                self.assertGreaterEqual(uv_res["depth"], 0.0)
                self.assertLessEqual(uv_res["depth"], 1.0)
            finally:
                worker.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
