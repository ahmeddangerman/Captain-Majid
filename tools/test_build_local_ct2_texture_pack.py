#!/usr/bin/env python3
"""Offline synthetic unit tests for tools/build_local_ct2_texture_pack.py (no ROM required)."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools import build_local_ct2_texture_pack as packer
from tools.export_resolve_lookdev_kit import SHEET_EXCLUDE_RECTS


CHROMA_BG = (68, 40, 188, 255)
KIT_PRIMARY = (100, 176, 255, 255)   # #64B0FF
KIT_SHADE = (21, 95, 217, 255)       # #155FD9
OUTLINE_BLACK = (0, 0, 0, 255)
SKIN = (254, 204, 197, 255)
WHITE = (255, 255, 255, 255)
TURF_LIGHT = (92, 228, 48, 255)
TURF_DARK = (56, 135, 0, 255)
CREDIT_NOISE = (255, 0, 255, 255)


def _write_synthetic_ines_rom(path: Path, *, num_chr_banks: int = 4) -> None:
    """Create a minimal valid iNES 1.0 ROM with deterministic non-zero CHR tiles."""
    header = bytearray(16)
    header[0:4] = b"NES\x1a"
    header[4] = 1  # 1 x 16 KiB PRG
    header[5] = num_chr_banks  # N x 8 KiB CHR
    prg = bytearray(16384)
    chr_data = bytearray(num_chr_banks * 8192)
    for bank in range(num_chr_banks):
        base = bank * 8192
        for tile_idx in range(32):
            off = base + tile_idx * 16
            for row in range(8):
                # Distinct 2-bpp pattern covering values 0, 1, 2, 3
                chr_data[off + row] = (0xAA ^ ((tile_idx + row + bank) & 0xFF))
                chr_data[off + 8 + row] = (0x55 ^ (((tile_idx * 3) + row) & 0xFF))
    path.write_bytes(bytes(header + prg + chr_data))


def _paint_rect(img: Image.Image, box: tuple[int, int, int, int], color: tuple[int, int, int, int]) -> None:
    x0, y0, x1, y1 = box
    patch = Image.new("RGBA", (max(1, x1 - x0), max(1, y1 - y0)), color)
    img.paste(patch, (x0, y0))


def _write_synthetic_ct2_sheets(sheets_dir: Path) -> None:
    """Create lightweight synthetic CT2-layout sprite sheets requiring zero external assets."""
    sheets_dir.mkdir(parents=True, exist_ok=True)

    # 1. Game Backgrounds.png (704x700)
    bg = Image.new("RGBA", (704, 700), CHROMA_BG)
    _paint_rect(bg, (208, 240, 224, 256), TURF_LIGHT)
    _paint_rect(bg, (216, 240, 224, 248), TURF_DARK)
    _paint_rect(bg, (64, 104, 112, 128), WHITE)
    _paint_rect(bg, (592, 376, 624, 408), WHITE)
    _paint_rect(bg, (8, 536, 24, 552), SKIN)
    _paint_rect(bg, (32, 536, 120, 600), (36, 24, 140, 255))
    _paint_rect(bg, (48, 240, 128, 264), (100, 176, 255, 255))
    _paint_rect(bg, (168, 536, 376, 584), (255, 255, 255, 255))
    _paint_rect(bg, (8, 344, 136, 456), (220, 220, 220, 255))
    _paint_rect(bg, (576, 344, 696, 512), (220, 220, 220, 255))
    _paint_rect(bg, (128, 536, 160, 672), (60, 60, 80, 255))
    bg.save(sheets_dir / "Game Backgrounds.png")

    # 2. Player Type 01.png (736x640) with kit key pixels + credit box exclusion marker
    player = Image.new("RGBA", (736, 640), CHROMA_BG)
    for box in (
        (16, 16, 44, 48),
        (56, 16, 84, 48),
        (96, 16, 124, 48),
        (136, 16, 164, 48),
        (16, 64, 48, 104),
        (8, 520, 68, 615),
        (529, 32, 630, 120),
        (440, 160, 512, 229),
    ):
        _paint_rect(player, box, OUTLINE_BLACK)
        inner = (box[0] + 2, box[1] + 2, box[2] - 2, box[3] - 2)
        _paint_rect(player, inner, KIT_PRIMARY)
        shade = (box[0] + 4, (box[1] + box[3]) // 2, box[2] - 4, box[3] - 3)
        _paint_rect(player, shade, KIT_SHADE)
    # Paint bright noise inside credit box to verify exclusion masking
    for ex_rect in SHEET_EXCLUDE_RECTS["player_type"]:
        _paint_rect(player, ex_rect, CREDIT_NOISE)
    player.save(sheets_dir / "Player Type 01.png")

    # 3. Goalkeepers.png (780x800)
    gk = Image.new("RGBA", (780, 800), CHROMA_BG)
    for box in packer.KEEPER_CROPS.values():
        _paint_rect(gk, box, OUTLINE_BLACK)
        _paint_rect(gk, (box[0] + 3, box[1] + 3, box[2] - 3, box[3] - 3), KIT_PRIMARY)
    gk.save(sheets_dir / "Goalkeepers.png")

    # 4. Ball.png (600x190)
    ball = Image.new("RGBA", (600, 190), CHROMA_BG)
    for box in packer.BALL_CROPS.values():
        _paint_rect(ball, box, OUTLINE_BLACK)
        _paint_rect(ball, (box[0] + 2, box[1] + 2, box[2] - 2, box[3] - 2), WHITE)
    ball.save(sheets_dir / "Ball.png")

    # 5. Special Moves.png (680x270)
    fx = Image.new("RGBA", (680, 270), CHROMA_BG)
    for box in packer.SPECIAL_FX_CROPS.values():
        _paint_rect(fx, box, WHITE)
        _paint_rect(fx, (box[0] + 4, box[1] + 4, box[2] - 4, box[3] - 4), KIT_PRIMARY)
    fx.save(sheets_dir / "Special Moves.png")

    # 6. Portraits.png (690x720)
    portraits = Image.new("RGBA", (690, 720), CHROMA_BG)
    for box in packer.PORTRAIT_CROPS.values():
        _paint_rect(portraits, box, OUTLINE_BLACK)
        _paint_rect(portraits, (box[0] + 4, box[1] + 4, box[2] - 4, box[3] - 4), SKIN)
    portraits.save(sheets_dir / "Portraits.png")


class TestBuildLocalCt2TexturePack(unittest.TestCase):
    def test_ensure_output_outside_repo_blocks_repo_and_primary_checkout(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake_repo = Path(tmp) / "repo"
            fake_repo.mkdir()
            with self.assertRaises(ValueError):
                packer.ensure_output_outside_repo(fake_repo / "out_inside", repo_root=fake_repo)
            with self.assertRaises(ValueError):
                packer.ensure_output_outside_repo(fake_repo, repo_root=fake_repo)
            with self.assertRaises(ValueError):
                packer.ensure_output_outside_repo(fake_repo / "sub" / ".." / "leak", repo_root=fake_repo)
            with self.assertRaises(ValueError):
                packer.ensure_output_outside_repo(Path(r"F:\Captain Tsubasa\local_ct2_texture_pack"), repo_root=fake_repo)

            safe_out = Path(tmp) / "external_pack"
            resolved = packer.ensure_output_outside_repo(safe_out, repo_root=fake_repo)
            self.assertEqual(resolved, safe_out.resolve())

    def test_chroma_key_and_exclude_preserves_outlines_and_masks_credit_boxes(self) -> None:
        img = Image.new("RGBA", (736, 640), CHROMA_BG)
        _paint_rect(img, (20, 20, 40, 40), OUTLINE_BLACK)
        _paint_rect(img, (24, 24, 36, 36), KIT_PRIMARY)
        ex_rect = SHEET_EXCLUDE_RECTS["player_type"][0]
        _paint_rect(img, ex_rect, CREDIT_NOISE)

        keyed = packer.chroma_key_and_exclude(img, SHEET_EXCLUDE_RECTS["player_type"])
        self.assertEqual(keyed.getpixel((0, 0))[3], 0)
        self.assertEqual(keyed.getpixel((21, 21)), OUTLINE_BLACK)
        self.assertEqual(keyed.getpixel((28, 28)), KIT_PRIMARY)
        self.assertEqual(keyed.getpixel((ex_rect[0] + 2, ex_rect[1] + 2))[3], 0)

        # Already alpha-keyed corner (0,0,0,0) must NOT strip black (0,0,0,255) outlines
        pre_alpha = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
        _paint_rect(pre_alpha, (8, 8, 24, 24), OUTLINE_BLACK)
        kept = packer.chroma_key_and_exclude(pre_alpha)
        self.assertEqual(kept.getpixel((0, 0))[3], 0)
        self.assertEqual(kept.getpixel((12, 12)), OUTLINE_BLACK)

    def test_ines_chr_decode_and_2c02_palette_rendering(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            rom_path = Path(tmp) / "synthetic_ct2.nes"
            _write_synthetic_ines_rom(rom_path, num_chr_banks=2)

            banks, meta = packer.parse_ines_chr_banks(rom_path)
            self.assertEqual(len(banks), 2)
            self.assertEqual(meta["chr_banks"], 2)
            self.assertEqual(meta["chr_size"], 16384)

            # Known single tile: plane0=0xFF, plane1=0x00 -> all 1s; plane0=0x00, plane1=0xFF -> all 2s
            tile = bytes([0xFF] * 4 + [0x00] * 4 + [0x00] * 4 + [0xFF] * 4)
            decoded = packer.decode_chr_tile_indices(tile)
            self.assertEqual(len(decoded), 64)
            self.assertEqual(decoded[0], 1)
            self.assertEqual(decoded[32], 2)

            subpal = (0x0F, 0x21, 0x11, 0x30)
            rendered = packer.render_chr_bank_rgba(banks[0], subpal, transparent_zero=True)
            self.assertEqual(rendered.size, (128, 256))
            self.assertEqual(rendered.mode, "RGBA")

    def test_build_and_validate_from_synthetic_sheets_only(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            sheets_dir = root / "synth_sheets"
            out_dir = root / "pack_sheets_only"
            _write_synthetic_ct2_sheets(sheets_dir)

            summary = packer.build_local_ct2_texture_pack(
                output_dir=out_dir,
                rom_path=None,
                sprites_dir=sheets_dir,
                resolve_kit_dir=None,
            )
            self.assertTrue(summary["ok"])
            self.assertEqual(summary["gameplay_scenes"], list(packer.GAMEPLAY_SCENES))

            manifest = json.loads((out_dir / "sprite_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["format_version"], 1)
            self.assertEqual(manifest["kit_keys"], packer.CT2_SHEET_KIT_KEYS)
            self.assertIn("pitch_tile_grass_light", manifest["sprites"])
            self.assertIn("player_run_0", manifest["sprites"])
            self.assertIn("keeper_dive", manifest["sprites"])
            self.assertIn("ball_spin_0", manifest["sprites"])
            self.assertIn("portrait_actor_10", manifest["sprites"])
            for scene in packer.GAMEPLAY_SCENES:
                self.assertIn(f"scene_{scene}_backdrop", manifest["sprites"])
                self.assertIn(f"scene_{scene}_anim", manifest["animations"])

            # Verify zero credit-box magenta pixels leaked into packed field atlas
            field_atlas = Image.open(out_dir / "sheets" / "field_sprites.png").convert("RGBA")
            raw_bytes = field_atlas.tobytes()
            noise_bytes = bytes(CREDIT_NOISE)
            self.assertFalse(any(raw_bytes[i : i + 4] == noise_bytes for i in range(0, len(raw_bytes), 4)))

            # Verify HD-2D Toybox slot overrides exist and fit <=256x256
            for fname in ("striker.png", "defender.png", "ball.png"):
                with Image.open(out_dir / fname) as im:
                    self.assertEqual(im.mode, "RGBA")
                    self.assertLessEqual(im.width, 256)
                    self.assertLessEqual(im.height, 256)
                    self.assertIsNotNone(im.getbbox())

    def test_build_and_validate_from_synthetic_rom_only_and_cli_validate(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rom_path = root / "synth.nes"
            out_dir = root / "pack_rom_only"
            _write_synthetic_ines_rom(rom_path, num_chr_banks=4)

            summary = packer.build_local_ct2_texture_pack(
                output_dir=out_dir,
                rom_path=rom_path,
                sprites_dir=None,
                resolve_kit_dir=None,
            )
            self.assertTrue(summary["ok"])
            self.assertGreaterEqual(summary["chr_metasprite_count"], 1)
            self.assertGreaterEqual(summary["character_count"], 1)

            rc = packer.main(["--output", str(out_dir), "--validate-only"])
            self.assertEqual(rc, 0)

            # Combined synthetic ROM + sheets
            sheets_dir = root / "synth_sheets"
            combined_out = root / "pack_combined"
            _write_synthetic_ct2_sheets(sheets_dir)
            combined = packer.build_local_ct2_texture_pack(
                output_dir=combined_out,
                rom_path=rom_path,
                sprites_dir=sheets_dir,
                resolve_kit_dir=None,
            )
            self.assertTrue(combined["ok"])
            self.assertGreater(combined["sprite_count"], 40)


if __name__ == "__main__":
    unittest.main(verbosity=2)
