#!/usr/bin/env python3
"""Offline synthetic unit tests for tools/export_resolve_lookdev_kit.py."""

from __future__ import annotations

import json
from pathlib import Path
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from PIL import Image, ImageDraw

from tools.export_resolve_lookdev_kit import (
    DEFAULT_CHROMA_KEY,
    REPO_ROOT,
    chroma_key_to_alpha,
    ensure_output_outside_repo,
    export_resolve_lookdev_kit,
    extract_components,
    scale_nearest,
)


def _make_synthetic_sheet(path: Path) -> None:
    """Create a tiny synthetic sheet mimicking CT2 sheets (key bg + white label + sprite)."""
    im = Image.new("RGBA", (128, 96), (*DEFAULT_CHROMA_KEY, 255))
    draw = ImageDraw.Draw(im)
    # Pure white label text mock (should be filtered out)
    draw.rectangle((4, 4, 24, 12), fill=(255, 255, 255, 255))
    # Authentic multi-color sprite mock (black outline + peach face + blue jersey)
    draw.rectangle((16, 24, 36, 48), fill=(0, 0, 0, 255))
    draw.rectangle((18, 26, 34, 34), fill=(254, 204, 197, 255))
    draw.rectangle((18, 35, 34, 46), fill=(76, 157, 227, 255))
    im.save(path)


class ExportResolveLookDevKitTests(unittest.TestCase):
    def test_refuses_output_inside_repo(self) -> None:
        with self.assertRaises(ValueError):
            ensure_output_outside_repo(REPO_ROOT / "scratch_out", repo_root=REPO_ROOT)

    def test_chroma_key_and_white_label_filtering_and_nearest_scale(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            sheet_path = tmp_path / "Player Sprites - Player Type 01.png"
            _make_synthetic_sheet(sheet_path)

            with Image.open(sheet_path) as src:
                alpha_img, key = chroma_key_to_alpha(src)
            self.assertEqual(key, DEFAULT_CHROMA_KEY)
            self.assertEqual(alpha_img.getpixel((0, 0))[3], 0)
            self.assertEqual(alpha_img.getpixel((20, 28)), (254, 204, 197, 255))

            boxes = extract_components(alpha_img, min_size=5, drop_pure_white=True)
            self.assertEqual(len(boxes), 1)
            self.assertEqual(boxes[0], (16, 24, 37, 49))

            scaled = scale_nearest(alpha_img.crop(boxes[0]), 4)
            self.assertEqual(scaled.size, (21 * 4, 25 * 4))
            # Zero interpolated/blurred colors: only exact sprite colors present
            colors = {scaled.getpixel((x, y)) for y in range(scaled.height) for x in range(scaled.width)}
            self.assertEqual(
                colors,
                {(0, 0, 0, 255), (254, 204, 197, 255), (76, 157, 227, 255)},
            )

    def test_full_export_synthetic_outside_repo(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            sprites_dir = tmp_path / "sprites"
            sprites_dir.mkdir()
            # Generate minimal sheets matching HERO_PLATES keys
            for name in (
                "Miscellaneous - Game Backgrounds.png",
                "Player Sprites - Player Type 01.png",
                "Player Sprites - Goalkeepers.png",
                "Miscellaneous - Ball.png",
                "Miscellaneous - Special Moves.png",
                "Miscellaneous - Portraits.png",
            ):
                im = Image.new("RGBA", (704, 624), (*DEFAULT_CHROMA_KEY, 255))
                draw = ImageDraw.Draw(im)
                draw.rectangle((10, 36, 56, 110), fill=(0, 0, 0, 255))
                draw.rectangle((14, 40, 52, 106), fill=(100, 176, 255, 255))
                draw.rectangle((180, 240, 240, 300), fill=(0, 0, 0, 255))
                draw.rectangle((184, 244, 236, 296), fill=(100, 176, 255, 255))
                im.save(sprites_dir / name)

            fake_repo = tmp_path / "repo"
            fake_repo.mkdir()
            out_dir = tmp_path / "outside_lookdev"
            summary = export_resolve_lookdev_kit(
                sprites_dir=sprites_dir,
                output_dir=out_dir,
                rom_path=None,
                scales=(1, 4),
                plate_size=(1920, 1080),
                repo_root=fake_repo,
            )
            self.assertEqual(summary["alpha_sheets"], 6)
            self.assertGreaterEqual(summary["sliced_cutouts"], 6)
            self.assertGreater(len(summary["plates_1080p"]), 0)

            with Image.open(out_dir / "04_resolve_1080p_plates" / summary["plates_1080p"][0]) as sample_plate:
                self.assertEqual(sample_plate.size, (1920, 1080))
                self.assertEqual(sample_plate.mode, "RGBA")

            hd2d = json.loads((out_dir / "05_game_data_json" / "hd2d_camera_ranges.json").read_text(encoding="utf-8"))
            self.assertEqual(hd2d["hd2d_camera"]["pitch_tilt_deg"]["max"], 45.0)


if __name__ == "__main__":
    unittest.main()
