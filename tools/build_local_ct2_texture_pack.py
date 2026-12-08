#!/usr/bin/env python3
"""Build a local gameplay-accurate ClassicSpritePackManifest texture pack strictly outside Git.

Reads the user's local NES ROM (e.g. Japanese-base-md5-77012436.nes) and/or authentic
local Captain Tsubasa II sprite sheets (local Sprites/ or resolve_lookdev_kit/02_alpha_sheets/1x),
applies authentic 2C02 NES gameplay palettes and transparent alpha keying while enforcing
SHEET_EXCLUDE_RECTS credit-box exclusions, and emits a ClassicSpritePackManifest directory
usable identically by Vanilla Classic hosts (Win32/SDL2) AND the HD-2D Look-Dev Toybox.

Zero copyrighted ROM bytes or texture packs are ever committed inside the Git repository.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys
from typing import Any, Mapping, Sequence

from PIL import Image

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools.export_resolve_lookdev_kit import (  # noqa: E402
    DEFAULT_CHROMA_KEY,
    SHEET_EXCLUDE_RECTS,
    classify_sheet,
)
from tools.extract_chr import (  # noqa: E402
    CHR_UNIT,
    INES_HEADER_SIZE,
    PRG_UNIT,
    SHEET_COLUMNS,
    SHEET_ROWS,
    TILE_BYTES,
    TILES_PER_BANK,
    TRAINER_SIZE,
)

FORBIDDEN_PRIMARY_REPO_PATH = Path(r"F:\Captain Tsubasa")


def _default_analysis_dir() -> Path:
    primary = FORBIDDEN_PRIMARY_REPO_PATH.parent / "Captain-Majid-analysis"
    sibling = REPO_ROOT.parent / "Captain-Majid-analysis"
    for candidate in (primary, sibling):
        if (candidate / "Japanese-base-md5-77012436.nes").is_file() or (candidate / "resolve_lookdev_kit").is_dir():
            return candidate
    if primary.exists() or FORBIDDEN_PRIMARY_REPO_PATH.parent.exists():
        return primary
    return sibling


DEFAULT_ANALYSIS_DIR = _default_analysis_dir()
DEFAULT_ROM_PATH = DEFAULT_ANALYSIS_DIR / "Japanese-base-md5-77012436.nes"
DEFAULT_RESOLVE_KIT_DIR = DEFAULT_ANALYSIS_DIR / "resolve_lookdev_kit"
DEFAULT_SPRITES_DIR = (
    REPO_ROOT / "Sprites"
    if (REPO_ROOT / "Sprites").exists()
    else (FORBIDDEN_PRIMARY_REPO_PATH / "Sprites" if (FORBIDDEN_PRIMARY_REPO_PATH / "Sprites").exists() else REPO_ROOT / "Sprites")
)
DEFAULT_OUTPUT_DIR = DEFAULT_ANALYSIS_DIR / "local_ct2_texture_pack"

# Exact 64-entry 2C02 NES master palette matching nes_master_palette() in
# engine/src/classic_agy_sprite_pack.cpp (indices 0x00..0x3F).
NES_MASTER_PALETTE: tuple[tuple[int, int, int, int], ...] = (
    (0x54, 0x54, 0x54, 0xFF), (0x00, 0x1E, 0x74, 0xFF), (0x08, 0x10, 0x90, 0xFF), (0x30, 0x00, 0x88, 0xFF),
    (0x44, 0x00, 0x64, 0xFF), (0x5C, 0x00, 0x30, 0xFF), (0x54, 0x04, 0x00, 0xFF), (0x3C, 0x18, 0x00, 0xFF),
    (0x20, 0x2A, 0x00, 0xFF), (0x08, 0x3A, 0x00, 0xFF), (0x00, 0x40, 0x00, 0xFF), (0x00, 0x3C, 0x00, 0xFF),
    (0x00, 0x32, 0x3C, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF),
    (0x98, 0x96, 0x98, 0xFF), (0x08, 0x4C, 0xC4, 0xFF), (0x30, 0x32, 0xEC, 0xFF), (0x5C, 0x1E, 0xE4, 0xFF),
    (0x88, 0x14, 0xB0, 0xFF), (0xA0, 0x14, 0x64, 0xFF), (0x98, 0x22, 0x20, 0xFF), (0x78, 0x3C, 0x00, 0xFF),
    (0x54, 0x5A, 0x00, 0xFF), (0x28, 0x72, 0x00, 0xFF), (0x08, 0x7C, 0x00, 0xFF), (0x00, 0x76, 0x28, 0xFF),
    (0x00, 0x66, 0x78, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF),
    (0xEC, 0xEE, 0xEC, 0xFF), (0x4C, 0x9A, 0xEC, 0xFF), (0x78, 0x7C, 0xEC, 0xFF), (0xB0, 0x62, 0xEC, 0xFF),
    (0xE4, 0x54, 0xEC, 0xFF), (0xEC, 0x58, 0xB4, 0xFF), (0xEC, 0x6A, 0x64, 0xFF), (0xD4, 0x88, 0x20, 0xFF),
    (0xA0, 0xAA, 0x00, 0xFF), (0x74, 0xC4, 0x00, 0xFF), (0x4C, 0xD0, 0x20, 0xFF), (0x38, 0xCC, 0x6C, 0xFF),
    (0x38, 0xB4, 0xCC, 0xFF), (0x3C, 0x3C, 0x3C, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF),
    (0xEC, 0xEE, 0xEC, 0xFF), (0xA8, 0xCC, 0xEC, 0xFF), (0xBC, 0xBC, 0xEC, 0xFF), (0xD4, 0xB2, 0xEC, 0xFF),
    (0xEC, 0xAE, 0xEC, 0xFF), (0xEC, 0xAE, 0xD4, 0xFF), (0xEC, 0xB4, 0xB0, 0xFF), (0xE4, 0xC4, 0x90, 0xFF),
    (0xCC, 0xD2, 0x78, 0xFF), (0xB4, 0xDE, 0x78, 0xFF), (0xA8, 0xE2, 0x90, 0xFF), (0x98, 0xE2, 0xB4, 0xFF),
    (0xA0, 0xD6, 0xE4, 0xFF), (0xA0, 0xA2, 0xA0, 0xFF), (0x00, 0x00, 0x00, 0xFF), (0x00, 0x00, 0x00, 0xFF),
)

# Authentic CT2 4-color NES sub-palettes (index 0 is transparent for sprite/overlay banks).
NES_GAMEPLAY_PALETTES: dict[str, tuple[int, int, int, int]] = {
    "pitch_turf_light": (0x0F, 0x1A, 0x2A, 0x20),
    "pitch_turf_dark": (0x0F, 0x0A, 0x1A, 0x20),
    "stadium_crowd": (0x0F, 0x01, 0x11, 0x20),
    "stadium_sky": (0x0F, 0x11, 0x21, 0x30),
    "goal_net": (0x0F, 0x11, 0x2C, 0x20),
    "player_home": (0x0F, 0x21, 0x11, 0x36),
    "player_away": (0x0F, 0x16, 0x20, 0x36),
    "keeper_home": (0x0F, 0x27, 0x20, 0x36),
    "ball_fx": (0x0F, 0x20, 0x27, 0x16),
    "portrait_hud": (0x0F, 0x11, 0x20, 0x36),
}

# Mapping from the 16 CHR banks of CT2 to authentic gameplay palette roles & transparency.
CHR_BANK_PALETTE_ROLES: dict[int, tuple[str, bool]] = {
    0: ("portrait_hud", True),
    1: ("player_home", True),
    2: ("player_away", True),
    3: ("portrait_hud", True),
    4: ("player_home", True),
    5: ("player_away", True),
    6: ("keeper_home", True),
    7: ("pitch_turf_light", False),
    8: ("stadium_sky", False),
    9: ("stadium_crowd", False),
    10: ("goal_net", True),
    11: ("stadium_sky", False),
    12: ("ball_fx", True),
    13: ("portrait_hud", True),
    14: ("portrait_hud", True),
    15: ("portrait_hud", True),
}

# Authentic CT2 kit key colors present in the local CT2 player & keeper sprite sheets.
CT2_SHEET_KIT_KEYS: dict[str, str] = {
    "jersey_primary": "#64B0FF",
    "jersey_secondary": "#F5F7EB",
    "shorts": "#155FD9",
    "socks": "#E55955",
    "keeper_jersey": "#64B0FF",
    "keeper_accent": "#155FD9",
}

GAMEPLAY_SCENES: tuple[str, ...] = (
    "kickoff",
    "dribble",
    "duel_clash",
    "pass_flight",
    "special_shot",
    "keeper_save",
    "goal_celebration",
    "penalty_kick",
)

# Verified 1x crops from Game Backgrounds.png (strictly outside SHEET_EXCLUDE_RECTS).
BACKGROUND_CROPS: dict[str, tuple[int, int, int, int]] = {
    "backdrop_stadium_stands": (32, 536, 120, 600),
    "backdrop_stadium_tunnel": (128, 536, 160, 672),
    "backdrop_crowd_band": (8, 536, 24, 552),
    "backdrop_sky_clouds": (48, 240, 128, 264),
    "backdrop_sky_blur": (120, 104, 176, 136),
    "backdrop_diagonal_field": (184, 104, 256, 176),
    "backdrop_angled_field": (264, 104, 486, 144),
    "backdrop_corner_kick": (280, 240, 304, 296),
    "backdrop_goal_net_left": (8, 344, 136, 456),
    "backdrop_goal_net_right": (264, 344, 336, 456),
    "backdrop_goal_net_crossbar": (344, 344, 480, 368),
    "backdrop_goal_net_closeup": (576, 344, 696, 512),
    "backdrop_speedlines": (168, 536, 376, 584),
    "backdrop_surrounded_defenders": (384, 536, 640, 580),
    "backdrop_surrounded_goalie": (648, 536, 696, 568),
    "backdrop_cyclone_turf": (496, 104, 528, 136),
    "backdrop_ball_burst_turf": (208, 240, 272, 264),
}

# Verified 1x crops from Ball.png (strictly outside SHEET_EXCLUDE_RECTS).
BALL_CROPS: dict[str, tuple[int, int, int, int]] = {
    "ball_spin_0": (8, 24, 16, 32),
    "ball_spin_1": (24, 24, 32, 32),
    "ball_spin_2": (56, 24, 64, 32),
    "ball_spin_3": (88, 24, 96, 32),
    "ball_flight_0": (40, 96, 48, 104),
    "ball_flight_1": (105, 99, 118, 112),
    "ball_flight_2": (159, 102, 176, 119),
    "ball_flight_3": (221, 101, 243, 123),
    "ball_stretched_0": (298, 24, 320, 40),
    "ball_stretched_1": (368, 27, 400, 53),
    "ball_stretched_2": (413, 25, 450, 55),
    "ball_stretched_3": (466, 29, 509, 67),
    "ball_burst_0": (529, 29, 573, 63),
    "ball_burst_1": (466, 29, 509, 67),
    "ball_penalty": (306, 96, 336, 128),
    "ball_toybox": (280, 152, 304, 176),
}

# Verified 1x crops from Special Moves.png (strictly outside SHEET_EXCLUDE_RECTS).
SPECIAL_FX_CROPS: dict[str, tuple[int, int, int, int]] = {
    "special_fx_normal_kick": (8, 24, 120, 72),
    "special_fx_super_shot_0": (128, 24, 256, 72),
    "special_fx_super_shot_1": (264, 24, 392, 72),
    "special_fx_super_shot_2": (400, 24, 528, 72),
    "special_fx_super_shot_3": (536, 24, 664, 72),
    "special_fx_skylab_0": (8, 98, 40, 152),
    "special_fx_skylab_1": (48, 98, 116, 152),
    "special_fx_dive_0": (132, 98, 191, 151),
    "special_fx_dive_1": (204, 98, 299, 166),
    "special_fx_dive_2": (316, 107, 375, 159),
    "special_fx_dive_3": (388, 106, 447, 159),
    "special_fx_face_block": (456, 109, 512, 152),
    "special_fx_razor": (545, 107, 568, 152),
    "special_fx_triangle_jump_0": (600, 96, 663, 138),
    "special_fx_triangle_jump_1": (600, 140, 663, 163),
    "special_fx_sggk": (8, 192, 77, 240),
    "special_fx_rising_dragon": (91, 199, 112, 255),
    "special_fx_cyclone": (188, 197, 208, 216),
}

# Verified 1x crops from Default Player Type / Player Type 01..11.
PLAYER_POSE_CROPS: dict[str, tuple[int, int, int, int]] = {
    "run_0": (8, 156, 56, 232),
    "run_1": (64, 156, 113, 232),
    "run_2": (128, 156, 176, 232),
    "run_3": (186, 156, 237, 232),
    "dribble_0": (8, 36, 56, 112),
    "dribble_1": (80, 36, 135, 112),
    "dribble_2": (144, 36, 192, 112),
    "dribble_3": (210, 36, 263, 112),
    "pass_0": (272, 32, 301, 80),
    "pass_1": (312, 32, 341, 80),
    "shot_0": (249, 155, 306, 248),
    "shot_1": (529, 32, 630, 120),
    "tackle_0": (8, 520, 68, 615),
    "tackle_1": (80, 520, 140, 615),
    "tackle_2": (152, 520, 212, 615),
    "block_0": (76, 400, 136, 488),
    "block_1": (148, 400, 208, 488),
    "block_2": (220, 400, 280, 488),
    "intercept_0": (292, 400, 352, 488),
    "intercept_1": (364, 400, 424, 488),
    "intercept_2": (436, 400, 501, 488),
    "stunned_0": (296, 522, 360, 597),
    "stunned_1": (369, 528, 435, 576),
    "celebrate_0": (356, 180, 378, 224),
    "celebrate_1": (440, 160, 512, 229),
    "idle_0": (8, 284, 56, 360),
    "idle_1": (128, 284, 176, 360),
}

# Verified 1x crops from Goalkeepers.png (strictly outside SHEET_EXCLUDE_RECTS).
KEEPER_CROPS: dict[str, tuple[int, int, int, int]] = {
    "keeper_pk_idle": (681, 43, 702, 72),
    "keeper_pk_dive": (717, 44, 756, 70),
    "keeper_catch_0": (8, 40, 61, 103),
    "keeper_catch_1": (73, 40, 133, 104),
    "keeper_catch_2": (144, 40, 197, 110),
    "keeper_catch_3": (208, 40, 261, 104),
    "keeper_punch_0": (272, 40, 325, 103),
    "keeper_punch_1": (336, 40, 397, 109),
    "keeper_punch_2": (415, 40, 469, 109),
    "keeper_jump_low": (480, 40, 528, 103),
    "keeper_jump_high": (536, 43, 602, 108),
    "keeper_hurt": (618, 44, 670, 86),
    "keeper_wakabayashi_catch": (73, 264, 133, 328),
    "keeper_wakabayashi_dive": (717, 268, 756, 294),
    "keeper_alt_punch": (8, 704, 84, 780),
}

# Verified 1x crops from Portraits.png (strictly outside SHEET_EXCLUDE_RECTS).
PORTRAIT_CROPS: dict[str, tuple[int, int, int, int]] = {
    "tsubasa": (8, 224, 136, 272),
    "lennart": (144, 224, 224, 272),
    "meon": (256, 224, 336, 272),
    "carlos": (368, 224, 496, 272),
    "misaki": (504, 224, 632, 272),
    "nitta": (8, 296, 136, 344),
    "ishizaki": (280, 296, 408, 344),
    "morisaki": (424, 296, 504, 344),
    "jitou": (520, 296, 648, 344),
    "tachibana": (8, 368, 136, 416),
    "souda": (144, 368, 272, 416),
    "misugi": (280, 368, 408, 416),
    "matsuyama": (416, 368, 544, 416),
    "sawada": (552, 368, 680, 416),
    "hyuga": (8, 440, 136, 488),
    "victorino": (144, 440, 272, 488),
    "kaltz": (416, 440, 544, 488),
    "wakashimazu": (16, 512, 96, 560),
    "wakabayashi": (272, 512, 352, 560),
    "diaz": (456, 512, 552, 560),
    "pierre": (8, 584, 104, 632),
    "napoleon": (112, 584, 240, 632),
    "schneider": (248, 584, 344, 632),
    "pascal": (488, 584, 615, 632),
    "schester": (8, 656, 136, 704),
    "coimbra": (144, 656, 272, 704),
}

# Classic roster actor_id (0..21) -> (portrait_name, type_key, display_names).
ACTOR_PROFILES: tuple[tuple[int, str, str, dict[str, str]], ...] = (
    (0, "morisaki", "goalkeeper", {"en": "Morisaki", "ar": "رعد", "ja": "森崎"}),
    (1, "sawada", "players/type_03", {"en": "Sawada", "ar": "حسان", "ja": "沢田"}),
    (2, "souda", "players/type_06", {"en": "Souda", "ar": "عمر", "ja": "早田"}),
    (3, "jitou", "players/type_06", {"en": "Jitou", "ar": "عمار", "ja": "次藤"}),
    (4, "ishizaki", "players/type_08", {"en": "Ishizaki", "ar": "ياسين", "ja": "石崎"}),
    (5, "nitta", "players/type_04", {"en": "Nitta", "ar": "غسان", "ja": "新田"}),
    (6, "matsuyama", "players/type_03", {"en": "Matsuyama", "ar": "وليد", "ja": "松山"}),
    (7, "misugi", "players/type_03", {"en": "Misugi", "ar": "مازن", "ja": "三杉"}),
    (8, "misaki", "players/type_03", {"en": "Misaki", "ar": "تامر", "ja": "岬"}),
    (9, "hyuga", "players/type_02", {"en": "Hyuga", "ar": "بسام", "ja": "日向"}),
    (10, "tsubasa", "players/type_01", {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"}),
    (11, "wakashimazu", "goalkeeper", {"en": "Wakashimazu", "ar": "وليد فريد", "ja": "若島津"}),
    (12, "wakabayashi", "goalkeeper", {"en": "Wakabayashi", "ar": "وليد", "ja": "若林"}),
    (13, "kaltz", "players/type_06", {"en": "Kaltz", "ar": "كالتز", "ja": "カルツ"}),
    (14, "schester", "players/type_04", {"en": "Schester", "ar": "شستر", "ja": "シェスター"}),
    (15, "schneider", "players/type_01", {"en": "Schneider", "ar": "شنايدر", "ja": "シュナイダー"}),
    (16, "pierre", "players/type_05", {"en": "Pierre", "ar": "بيير", "ja": "ピエール"}),
    (17, "napoleon", "players/type_06", {"en": "Napoleon", "ar": "نابليون", "ja": "ナポレオン"}),
    (18, "diaz", "players/type_04", {"en": "Diaz", "ar": "دياز", "ja": "ディアス"}),
    (19, "pascal", "players/type_03", {"en": "Pascal", "ar": "باسكال", "ja": "パスカル"}),
    (20, "carlos", "players/type_11", {"en": "Carlos", "ar": "كارلوس", "ja": "カルロス"}),
    (21, "coimbra", "players/type_04", {"en": "Coimbra", "ar": "كويمبرا", "ja": "コインブラ"}),
)


def _has_symlink_component(path: Path) -> bool:
    raw = Path(os.path.abspath(path))
    for entry in reversed((raw, *raw.parents)):
        if os.path.lexists(entry):
            info = entry.lstat()
            if stat.S_ISLNK(info.st_mode) or bool(
                getattr(info, "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)
            ):
                return True
    return False


def _is_within_dir(child: Path, parent: Path) -> bool:
    try:
        child.relative_to(parent)
        return True
    except ValueError:
        pass
    if os.name == "nt":
        c_norm = os.path.normcase(str(child))
        p_norm = os.path.normcase(str(parent)).rstrip("\\/")
        return c_norm == p_norm or c_norm.startswith(p_norm + "\\")
    return False


def _discover_git_roots() -> list[Path]:
    roots: list[Path] = [REPO_ROOT.resolve(), FORBIDDEN_PRIMARY_REPO_PATH]
    for seed in (Path(__file__).resolve(), Path.cwd().resolve()):
        cur = seed
        while True:
            if (cur / ".git").exists():
                roots.append(cur.resolve())
            parent = cur.parent
            if parent == cur:
                break
            cur = parent
    return roots


def ensure_output_outside_repo(output_dir: Path, repo_root: Path = REPO_ROOT) -> Path:
    """Strictly refuse any output path inside F:\\Captain Tsubasa or any Git root."""
    if ".." in output_dir.parts:
        raise ValueError(f"Traversal '..' is not allowed in output path: {output_dir}")
    if _has_symlink_component(output_dir):
        raise ValueError(f"Symlink/reparse point is not allowed in output path: {output_dir}")
    out_resolved = output_dir.resolve()
    forbidden_roots = [repo_root.resolve(), *_discover_git_roots()]
    for root in forbidden_roots:
        if _is_within_dir(out_resolved, root):
            raise ValueError(
                f"Refusing to write local texture pack inside Git repository ({root}): {out_resolved}"
            )
    return out_resolved


def _rect_overlaps(a: tuple[int, int, int, int], b: tuple[int, int, int, int]) -> bool:
    return not (a[2] <= b[0] or a[0] >= b[2] or a[3] <= b[1] or a[1] >= b[3])


def _apply_exclude_rects(image: Image.Image, exclude_rects: Sequence[tuple[int, int, int, int]]) -> Image.Image:
    out = image.convert("RGBA").copy()
    if not exclude_rects:
        return out
    w, h = out.size
    pixels = out.load()
    for ex0, ey0, ex1, ey1 in exclude_rects:
        for y in range(max(0, ey0), min(h, ey1)):
            for x in range(max(0, ex0), min(w, ex1)):
                pixels[x, y] = (0, 0, 0, 0)
    return out


def chroma_key_and_exclude(
    image: Image.Image,
    exclude_rects: Sequence[tuple[int, int, int, int]] = (),
    key_rgb: tuple[int, int, int] | None = None,
) -> Image.Image:
    """Key solid background chroma to transparent RGBA=(0,0,0,0) and wipe credit boxes.

    Safe for both raw chroma-keyed sheets and already-alpha-keyed sheets (when pixel (0,0)
    already has alpha == 0, black outlines (0,0,0,255) are preserved).
    """
    rgba = image.convert("RGBA")
    w, h = rgba.size
    effective_key = key_rgb
    if effective_key is None and w > 0 and h > 0:
        px0 = rgba.getpixel((0, 0))
        if px0[3] > 0:
            effective_key = (int(px0[0]), int(px0[1]), int(px0[2]))
    if effective_key is None:
        effective_key = DEFAULT_CHROMA_KEY

    out = rgba.copy()
    pixels = out.load()
    kr, kg, kb = effective_key
    for y in range(h):
        for x in range(w):
            r, g, b, a = pixels[x, y]
            if a == 0 or (r == kr and g == kg and b == kb):
                pixels[x, y] = (0, 0, 0, 0)
    return _apply_exclude_rects(out, exclude_rects)


def _crop_clean(
    sheet: Image.Image,
    bbox: tuple[int, int, int, int],
    exclude_rects: Sequence[tuple[int, int, int, int]] = (),
) -> Image.Image:
    for ex in exclude_rects:
        if _rect_overlaps(bbox, ex):
            raise ValueError(f"Crop bbox {bbox} overlaps SHEET_EXCLUDE_RECTS entry {ex}")
    x0 = max(0, min(bbox[0], sheet.width - 1))
    y0 = max(0, min(bbox[1], sheet.height - 1))
    x1 = max(x0 + 1, min(bbox[2], sheet.width))
    y1 = max(y0 + 1, min(bbox[3], sheet.height))
    return sheet.crop((x0, y0, x1, y1))


def _fit_nearest(image: Image.Image, target_w: int, target_h: int) -> Image.Image:
    """Scale with nearest-neighbor preserving aspect ratio inside (target_w, target_h)."""
    src_w, src_h = image.size
    if src_w <= 0 or src_h <= 0:
        return Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    scale = min(target_w / src_w, target_h / src_h)
    new_w = max(1, int(round(src_w * scale)))
    new_h = max(1, int(round(src_h * scale)))
    resized = image.resize((new_w, new_h), Image.Resampling.NEAREST)
    canvas = Image.new("RGBA", (target_w, target_h), (0, 0, 0, 0))
    ox = (target_w - new_w) // 2
    oy = target_h - new_h
    canvas.paste(resized, (ox, oy))
    return canvas


def parse_ines_chr_banks(rom_path: Path) -> tuple[list[bytes], dict[str, Any]]:
    """Read an iNES ROM and return its 8KB CHR-ROM banks + metadata."""
    rom = rom_path.read_bytes()
    if len(rom) < INES_HEADER_SIZE or rom[:4] != b"NES\x1a":
        raise ValueError(f"{rom_path} is not a valid iNES ROM")
    trainer_size = TRAINER_SIZE if (rom[6] & 0x04) else 0
    prg_size = int(rom[4]) * PRG_UNIT
    chr_size = int(rom[5]) * CHR_UNIT
    chr_start = INES_HEADER_SIZE + trainer_size + prg_size
    chr_data = rom[chr_start : chr_start + chr_size]
    if len(chr_data) != chr_size or chr_size == 0:
        raise ValueError(f"{rom_path} has missing or truncated CHR-ROM")
    bank_count = chr_size // CHR_UNIT
    banks = [chr_data[i * CHR_UNIT : (i + 1) * CHR_UNIT] for i in range(bank_count)]
    metadata = {
        "source_name": rom_path.name,
        "source_sha256": hashlib.sha256(rom).hexdigest(),
        "prg_size": prg_size,
        "chr_size": chr_size,
        "chr_banks": bank_count,
    }
    return banks, metadata


def decode_chr_tile_indices(tile_bytes: bytes) -> list[int]:
    """Decode a 16-byte 2bpp planar NES tile into 64 2-bit palette indices (0..3)."""
    if len(tile_bytes) != TILE_BYTES:
        raise ValueError("NES CHR tile must be exactly 16 bytes")
    out: list[int] = []
    for row in range(8):
        lo = tile_bytes[row]
        hi = tile_bytes[row + 8]
        for bit in range(7, -1, -1):
            out.append((((hi >> bit) & 1) << 1) | ((lo >> bit) & 1))
    return out


def render_chr_bank_rgba(
    bank_bytes: bytes,
    subpalette: tuple[int, int, int, int],
    *,
    transparent_zero: bool = True,
) -> Image.Image:
    """Render an 8KB CHR bank (512 8x8 tiles -> 128x256) with an authentic 2C02 NES palette."""
    if len(bank_bytes) != CHR_UNIT:
        raise ValueError(f"CHR bank must be {CHR_UNIT} bytes")
    rgba_lut = [
        (0, 0, 0, 0) if (i == 0 and transparent_zero) else NES_MASTER_PALETTE[idx & 0x3F]
        for i, idx in enumerate(subpalette)
    ]
    sheet = Image.new("RGBA", (SHEET_COLUMNS * 8, SHEET_ROWS * 8), (0, 0, 0, 0))
    for tile_idx in range(TILES_PER_BANK):
        start = tile_idx * TILE_BYTES
        indices = decode_chr_tile_indices(bank_bytes[start : start + TILE_BYTES])
        tile_img = Image.new("RGBA", (8, 8))
        tile_img.putdata([rgba_lut[idx] for idx in indices])
        x = (tile_idx % SHEET_COLUMNS) * 8
        y = (tile_idx // SHEET_COLUMNS) * 8
        sheet.paste(tile_img, (x, y))
    return sheet


def _select_nonzero_chr_tiles(bank_bytes: bytes, limit: int = 16) -> list[int]:
    """Deterministically pick non-blank 8x8 tile indices from a CHR bank."""
    chosen: list[int] = []
    for tile_idx in range(TILES_PER_BANK):
        start = tile_idx * TILE_BYTES
        tile = bank_bytes[start : start + TILE_BYTES]
        if any(tile):
            chosen.append(tile_idx)
            if len(chosen) >= limit:
                break
    return chosen or [0]


def _compose_chr_patch(
    bank_bytes: bytes,
    tile_indices: Sequence[int],
    cols: int,
    rows: int,
    subpalette: tuple[int, int, int, int],
    *,
    transparent_zero: bool,
) -> Image.Image:
    """Compose a WxH RGBA patch (cols*8 x rows*8) from decoded ROM CHR tiles."""
    rgba_lut = [
        (0, 0, 0, 0) if (i == 0 and transparent_zero) else NES_MASTER_PALETTE[idx & 0x3F]
        for i, idx in enumerate(subpalette)
    ]
    canvas = Image.new("RGBA", (cols * 8, rows * 8), (0, 0, 0, 0))
    for i in range(cols * rows):
        t_idx = tile_indices[i % len(tile_indices)] % TILES_PER_BANK
        start = t_idx * TILE_BYTES
        indices = decode_chr_tile_indices(bank_bytes[start : start + TILE_BYTES])
        tile_img = Image.new("RGBA", (8, 8))
        tile_img.putdata([rgba_lut[idx] for idx in indices])
        canvas.paste(tile_img, ((i % cols) * 8, (i // cols) * 8))
    return canvas


def _discover_sheet_files(
    sprites_dir: Path | None,
    resolve_kit_dir: Path | None,
) -> dict[str, tuple[Image.Image, str]]:
    """Load available authentic CT2 sheets keyed by category ('backgrounds', 'ball', etc.)."""
    search_dirs: list[Path] = []
    if sprites_dir is not None and sprites_dir.is_dir():
        search_dirs.append(sprites_dir)
    if resolve_kit_dir is not None:
        alpha_1x = resolve_kit_dir / "02_alpha_sheets" / "1x"
        if alpha_1x.is_dir():
            search_dirs.append(alpha_1x)

    loaded: dict[str, tuple[Image.Image, str]] = {}
    for sdir in search_dirs:
        for path in sorted(sdir.glob("*.png")):
            cat, ex_key = classify_sheet(path.name)
            if cat in loaded or cat == "palettes":
                continue
            excludes = SHEET_EXCLUDE_RECTS.get(ex_key, ())
            with Image.open(path) as src:
                cleaned = chroma_key_and_exclude(src, excludes)
            loaded[cat] = (cleaned, ex_key)
    return loaded


def _make_pitch_tile_atlas(
    sheets: Mapping[str, tuple[Image.Image, str]],
    chr_banks: Sequence[bytes],
) -> tuple[Image.Image, dict[str, tuple[int, int, int, int]]]:
    """Create a 96x16 atlas containing 6 16x16 authentic pitch/stadium tiles."""
    tile_names = (
        "pitch_tile_grass_light",
        "pitch_tile_grass_dark",
        "pitch_tile_line",
        "pitch_tile_goal_net",
        "pitch_tile_goal_post",
        "pitch_tile_crowd",
    )
    atlas = Image.new("RGBA", (16 * len(tile_names), 16), (0, 0, 0, 0))
    rects: dict[str, tuple[int, int, int, int]] = {}

    bg_entry = sheets.get("backgrounds")
    if bg_entry is not None:
        bg_img, _ = bg_entry
        ex = SHEET_EXCLUDE_RECTS["game backgrounds"]

        # Light grass tile from Ball Burst turf (16x16)
        turf_light = _crop_clean(bg_img, (208, 240, 224, 256), ex)
        # Dark grass tile derived by blending/stepping authentic NES turf greens or Fields* strip
        turf_dark = turf_light.copy()
        td_px = turf_dark.load()
        for y in range(16):
            for x in range(16):
                r, g, b, a = td_px[x, y]
                if a > 0:
                    td_px[x, y] = (max(0, int(r * 0.78)), max(0, int(g * 0.80)), max(0, int(b * 0.78)), a)

        # Chalk line tile from Fields (Example)
        line_tile = _crop_clean(bg_img, (64, 104, 80, 120), ex)

        # Transparent-keyed goal net mesh tile from Goal Nets closeup
        net_raw = _crop_clean(bg_img, (592, 376, 608, 392), ex)
        net_tile = net_raw.copy()
        np_px = net_tile.load()
        for y in range(16):
            for x in range(16):
                r, g, b, a = np_px[x, y]
                if a == 0 or (r < 24 and g < 24 and b < 24):
                    np_px[x, y] = (0, 0, 0, 0)

        # Goal post tile from Goal Nets
        post_tile = _crop_clean(bg_img, (192, 344, 208, 360), ex)
        # Stadium crowd tile (exact 16x16 tile in Stadiums row)
        crowd_tile = _crop_clean(bg_img, (8, 536, 24, 552), ex)

        tiles = {
            "pitch_tile_grass_light": turf_light,
            "pitch_tile_grass_dark": turf_dark,
            "pitch_tile_line": line_tile,
            "pitch_tile_goal_net": net_tile,
            "pitch_tile_goal_post": post_tile,
            "pitch_tile_crowd": crowd_tile,
        }
    else:
        bank_bg = chr_banks[min(7, len(chr_banks) - 1)]
        bank_net = chr_banks[min(10, len(chr_banks) - 1)]
        bank_crowd = chr_banks[min(9, len(chr_banks) - 1)]
        bg_ids = _select_nonzero_chr_tiles(bank_bg, 24)
        net_ids = _select_nonzero_chr_tiles(bank_net, 16)
        crowd_ids = _select_nonzero_chr_tiles(bank_crowd, 16)
        tiles = {
            "pitch_tile_grass_light": _compose_chr_patch(
                bank_bg, bg_ids[0:4], 2, 2, NES_GAMEPLAY_PALETTES["pitch_turf_light"], transparent_zero=False
            ),
            "pitch_tile_grass_dark": _compose_chr_patch(
                bank_bg, bg_ids[0:4], 2, 2, NES_GAMEPLAY_PALETTES["pitch_turf_dark"], transparent_zero=False
            ),
            "pitch_tile_line": _compose_chr_patch(
                bank_bg, bg_ids[4:8], 2, 2, NES_GAMEPLAY_PALETTES["pitch_turf_light"], transparent_zero=False
            ),
            "pitch_tile_goal_net": _compose_chr_patch(
                bank_net, net_ids[0:4], 2, 2, NES_GAMEPLAY_PALETTES["goal_net"], transparent_zero=True
            ),
            "pitch_tile_goal_post": _compose_chr_patch(
                bank_net, net_ids[4:8], 2, 2, NES_GAMEPLAY_PALETTES["stadium_sky"], transparent_zero=False
            ),
            "pitch_tile_crowd": _compose_chr_patch(
                bank_crowd, crowd_ids[0:4], 2, 2, NES_GAMEPLAY_PALETTES["stadium_crowd"], transparent_zero=False
            ),
        }

    for idx, key in enumerate(tile_names):
        tile = tiles[key].resize((16, 16), Image.Resampling.NEAREST)
        x0 = idx * 16
        atlas.paste(tile, (x0, 0))
        rects[key] = (x0, 0, 16, 16)
    return atlas, rects


def _pack_sprites_into_atlas(
    items: Sequence[tuple[str, Image.Image]],
    padding: int = 2,
    max_row_width: int = 1024,
) -> tuple[Image.Image, dict[str, tuple[int, int, int, int]]]:
    """Deterministically pack variable-size RGBA sprites onto a single PNG atlas."""
    if not items:
        return Image.new("RGBA", (16, 16), (0, 0, 0, 0)), {}
    x = padding
    y = padding
    row_h = 0
    placements: list[tuple[str, Image.Image, int, int]] = []
    max_w = 0
    for key, img in items:
        w, h = img.size
        if x > padding and x + w + padding > max_row_width:
            x = padding
            y += row_h + padding
            row_h = 0
        placements.append((key, img, x, y))
        x += w + padding
        row_h = max(row_h, h)
        max_w = max(max_w, x)
    atlas_w = max(16, max_w)
    atlas_h = max(16, y + row_h + padding)
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (0, 0, 0, 0))
    rects: dict[str, tuple[int, int, int, int]] = {}
    for key, img, px, py in placements:
        atlas.paste(img, (px, py))
        rects[key] = (px, py, img.width, img.height)
    return atlas, rects


def _build_sprite_def(
    sheet_id: str,
    rect: tuple[int, int, int, int],
    *,
    anchor_x: int | None = None,
    anchor_y: int | None = None,
    palette_swap: bool = False,
) -> dict[str, Any]:
    x, y, w, h = rect
    return {
        "sheet": sheet_id,
        "x": int(x),
        "y": int(y),
        "w": int(w),
        "h": int(h),
        "anchor_x": int(0 if anchor_x is None else anchor_x),
        "anchor_y": int(0 if anchor_y is None else anchor_y),
        "flip_x": False,
        "flip_y": False,
        "palette_swap": bool(palette_swap),
    }


def _recolor_tint_away(img: Image.Image) -> Image.Image:
    """Create a distinct crimson rival variant of an authentic CT2 sprite for Toybox slot 1."""
    out = img.convert("RGBA").copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            if (r, g, b) == (100, 176, 255):
                px[x, y] = (224, 67, 62, a)
            elif (r, g, b) == (21, 95, 217):
                px[x, y] = (132, 24, 34, a)
    return out


def build_local_ct2_texture_pack(
    *,
    output_dir: Path,
    rom_path: Path | None = DEFAULT_ROM_PATH,
    sprites_dir: Path | None = DEFAULT_SPRITES_DIR,
    resolve_kit_dir: Path | None = DEFAULT_RESOLVE_KIT_DIR,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Generate and validate a complete ClassicSpritePackManifest directory outside Git."""
    out_dir = ensure_output_outside_repo(output_dir, repo_root=repo_root)

    chr_banks: list[bytes] = []
    rom_meta: dict[str, Any] | None = None
    if rom_path is not None and rom_path.is_file():
        chr_banks, rom_meta = parse_ines_chr_banks(rom_path)

    sheets = _discover_sheet_files(sprites_dir, resolve_kit_dir)
    if not sheets and not chr_banks:
        raise FileNotFoundError(
            "No local CT2 sprite sheets or NES ROM found; provide --rom and/or --sprites-dir / --resolve-kit-dir"
        )

    sheets_dir = out_dir / "sheets"
    sprites_out_dir = out_dir / "sprites"
    portraits_out_dir = sprites_out_dir / "portraits"
    actors_out_dir = sprites_out_dir / "actors"
    scenes_out_dir = sprites_out_dir / "scenes"
    for d in (out_dir, sheets_dir, sprites_out_dir, portraits_out_dir, actors_out_dir, scenes_out_dir):
        d.mkdir(parents=True, exist_ok=True)

    manifest_sheets: dict[str, dict[str, str]] = {}
    manifest_sprites: dict[str, dict[str, Any]] = {}
    manifest_animations: dict[str, dict[str, Any]] = {}
    manifest_chr_metasprites: dict[str, dict[str, Any]] = {}

    # 1. Optional ROM-decoded 2bpp CHR bank sheets with authentic NES gameplay palettes
    if chr_banks:
        for bank_idx, bank_bytes in enumerate(chr_banks):
            role, transp = CHR_BANK_PALETTE_ROLES.get(bank_idx, ("portrait_hud", True))
            pal = NES_GAMEPLAY_PALETTES[role]
            bank_img = render_chr_bank_rgba(bank_bytes, pal, transparent_zero=transp)
            rel_path = f"sheets/chr_bank_{bank_idx:02d}.png"
            bank_img.save(out_dir / rel_path)
            manifest_sheets[f"chr_bank_{bank_idx:02d}"] = {"image": rel_path, "format": "png"}

        # Register clean CHR OAM metasprite fallbacks referencing bank 0..15 tiles
        p_bank = chr_banks[min(1, len(chr_banks) - 1)]
        p_tiles = _select_nonzero_chr_tiles(p_bank, 16)
        for frame_i in range(4):
            t0 = p_tiles[(frame_i * 2) % len(p_tiles)]
            t1 = p_tiles[(frame_i * 2 + 1) % len(p_tiles)]
            manifest_chr_metasprites[f"chr_player_run_{frame_i}"] = {
                "width": 16,
                "height": 16,
                "anchor_x": 8,
                "anchor_y": 13,
                "slices": [
                    {"tile": t0, "dx": 0, "dy": 0, "palette": 0, "flip_x": False, "flip_y": False, "behind_bg": False, "tall_8x16": False},
                    {"tile": t1, "dx": 8, "dy": 0, "palette": 0, "flip_x": False, "flip_y": False, "behind_bg": False, "tall_8x16": False},
                ],
            }

    # 2. Pitch turf / lines / goal-net / crowd tiles (16x16)
    pitch_atlas, pitch_rects = _make_pitch_tile_atlas(sheets, chr_banks)
    pitch_atlas.save(sheets_dir / "pitch_tiles.png")
    manifest_sheets["pitch_tiles"] = {"image": "sheets/pitch_tiles.png", "format": "png"}
    for key, rect in pitch_rects.items():
        manifest_sprites[key] = _build_sprite_def("pitch_tiles", rect, anchor_x=0, anchor_y=0, palette_swap=False)

    # 3. Stadium / crowd / sky / net / field backdrops
    backdrop_items: list[tuple[str, Image.Image]] = []
    if "backgrounds" in sheets:
        bg_img, _ = sheets["backgrounds"]
        bg_ex = SHEET_EXCLUDE_RECTS["game backgrounds"]
        for key, bbox in BACKGROUND_CROPS.items():
            crop = _crop_clean(bg_img, bbox, bg_ex)
            backdrop_items.append((key, crop))
            crop.save(scenes_out_dir / f"{key}.png")
    else:
        bank_sky = chr_banks[min(8, len(chr_banks) - 1)]
        bank_crowd = chr_banks[min(9, len(chr_banks) - 1)]
        bank_net = chr_banks[min(10, len(chr_banks) - 1)]
        sky_tiles = _select_nonzero_chr_tiles(bank_sky, 32)
        crowd_tiles = _select_nonzero_chr_tiles(bank_crowd, 32)
        net_tiles = _select_nonzero_chr_tiles(bank_net, 32)
        for key in BACKGROUND_CROPS:
            if "sky" in key or "cloud" in key:
                crop = _compose_chr_patch(bank_sky, sky_tiles, 8, 4, NES_GAMEPLAY_PALETTES["stadium_sky"], transparent_zero=False)
            elif "net" in key:
                crop = _compose_chr_patch(bank_net, net_tiles, 8, 6, NES_GAMEPLAY_PALETTES["goal_net"], transparent_zero=False)
            elif "crowd" in key or "stadium" in key:
                crop = _compose_chr_patch(bank_crowd, crowd_tiles, 8, 6, NES_GAMEPLAY_PALETTES["stadium_crowd"], transparent_zero=False)
            else:
                crop = _compose_chr_patch(bank_sky, sky_tiles, 8, 4, NES_GAMEPLAY_PALETTES["pitch_turf_light"], transparent_zero=False)
            backdrop_items.append((key, crop))
            crop.save(scenes_out_dir / f"{key}.png")

    backdrop_atlas, backdrop_rects = _pack_sprites_into_atlas(backdrop_items)
    backdrop_atlas.save(sheets_dir / "backdrops.png")
    manifest_sheets["backdrops"] = {"image": "sheets/backdrops.png", "format": "png"}
    for key, rect in backdrop_rects.items():
        manifest_sprites[key] = _build_sprite_def("backdrops", rect, anchor_x=0, anchor_y=0, palette_swap=False)

    # Story & Classic host background aliases
    story_aliases = {
        "pitch_kickoff": "backdrop_diagonal_field",
        "locker_room": "backdrop_stadium_stands",
    }
    for alias_key, src_key in story_aliases.items():
        if src_key in backdrop_rects:
            manifest_sprites[alias_key] = _build_sprite_def("backdrops", backdrop_rects[src_key], anchor_x=0, anchor_y=0, palette_swap=False)

    # 4. Field-scale Vanilla Classic sprites (players, keepers, ball, action cards)
    field_items: list[tuple[str, Image.Image]] = []
    p_base_sheet = sheets.get("players/type_01") or sheets.get("players/default")
    gk_sheet = sheets.get("goalkeepers")
    ball_sheet = sheets.get("ball")
    fx_sheet = sheets.get("special_moves")

    def _get_player_pose(pose: str, target_w: int = 20, target_h: int = 28) -> Image.Image:
        if p_base_sheet is not None:
            src_img, _ = p_base_sheet
            crop = _crop_clean(src_img, PLAYER_POSE_CROPS[pose], SHEET_EXCLUDE_RECTS["player_type"])
            return _fit_nearest(crop, target_w, target_h)
        bank = chr_banks[min(1, len(chr_banks) - 1)]
        t_ids = _select_nonzero_chr_tiles(bank, 24)
        shift = (sum(ord(c) for c in pose) % max(1, len(t_ids) - 4))
        patch = _compose_chr_patch(bank, t_ids[shift : shift + 6], 2, 3, NES_GAMEPLAY_PALETTES["player_home"], transparent_zero=True)
        return _fit_nearest(patch, target_w, target_h)

    field_player_poses: dict[str, tuple[str, int, int, int, int]] = {
        "player_run_0": ("run_0", 20, 28, 10, 23),
        "player_run_1": ("run_1", 20, 28, 10, 23),
        "player_run_2": ("run_2", 20, 28, 10, 23),
        "player_run_3": ("run_3", 20, 28, 10, 23),
        "player_idle_0": ("idle_0", 20, 28, 10, 23),
        "player_idle_1": ("idle_1", 20, 28, 10, 23),
        "player_dribble_0": ("dribble_0", 20, 28, 10, 23),
        "player_dribble_1": ("dribble_1", 20, 28, 10, 23),
        "player_dribble_2": ("dribble_2", 20, 28, 10, 23),
        "player_dribble_3": ("dribble_3", 20, 28, 10, 23),
        "player_pass_0": ("pass_0", 20, 28, 10, 23),
        "player_pass_1": ("pass_1", 20, 28, 10, 23),
        "player_shot": ("shot_0", 24, 28, 12, 23),
        "player_shot_0": ("shot_0", 24, 28, 12, 23),
        "player_shot_1": ("shot_1", 24, 28, 12, 23),
        "player_tackle": ("tackle_0", 24, 28, 12, 23),
        "player_tackle_0": ("tackle_0", 24, 28, 12, 23),
        "player_tackle_1": ("tackle_1", 24, 28, 12, 23),
        "player_tackle_2": ("tackle_2", 24, 28, 12, 23),
        "player_block_0": ("block_0", 22, 28, 11, 23),
        "player_block_1": ("block_1", 22, 28, 11, 23),
        "player_block_2": ("block_2", 22, 28, 11, 23),
        "player_intercept_0": ("intercept_0", 22, 28, 11, 23),
        "player_intercept_1": ("intercept_1", 22, 28, 11, 23),
        "player_intercept_2": ("intercept_2", 22, 28, 11, 23),
        "player_stunned_0": ("stunned_0", 24, 24, 12, 20),
        "player_stunned_1": ("stunned_1", 24, 24, 12, 20),
        "player_celebrate_0": ("celebrate_0", 22, 28, 11, 23),
        "player_celebrate_1": ("celebrate_1", 22, 28, 11, 23),
    }

    anchors_field: dict[str, tuple[int, int, bool]] = {}
    for key, (pose, tw, th, ax, ay) in field_player_poses.items():
        field_items.append((key, _get_player_pose(pose, tw, th)))
        anchors_field[key] = (ax, ay, True)

    def _get_keeper_crop(crop_key: str, tw: int, th: int) -> Image.Image:
        if gk_sheet is not None:
            gk_img, _ = gk_sheet
            crop = _crop_clean(gk_img, KEEPER_CROPS[crop_key], SHEET_EXCLUDE_RECTS["goalkeepers"])
            return _fit_nearest(crop, tw, th)
        bank = chr_banks[min(6, len(chr_banks) - 1)]
        t_ids = _select_nonzero_chr_tiles(bank, 16)
        patch = _compose_chr_patch(bank, t_ids[:6], 2, 3, NES_GAMEPLAY_PALETTES["keeper_home"], transparent_zero=True)
        return _fit_nearest(patch, tw, th)

    keeper_field_specs: dict[str, tuple[str, int, int, int, int]] = {
        "keeper_idle": ("keeper_pk_idle", 20, 28, 10, 23),
        "keeper_idle_0": ("keeper_pk_idle", 20, 28, 10, 23),
        "keeper_idle_1": ("keeper_catch_0", 20, 28, 10, 23),
        "keeper_dive": ("keeper_pk_dive", 30, 22, 15, 15),
        "keeper_dive_0": ("keeper_pk_dive", 30, 22, 15, 15),
        "keeper_dive_1": ("keeper_wakabayashi_dive", 30, 22, 15, 15),
    }
    for key, (ck, tw, th, ax, ay) in keeper_field_specs.items():
        field_items.append((key, _get_keeper_crop(ck, tw, th)))
        anchors_field[key] = (ax, ay, True)

    def _get_ball_crop(crop_key: str, tw: int | None = None, th: int | None = None) -> Image.Image:
        if ball_sheet is not None:
            b_img, _ = ball_sheet
            crop = _crop_clean(b_img, BALL_CROPS[crop_key], SHEET_EXCLUDE_RECTS["ball"])
            return _fit_nearest(crop, tw, th) if (tw and th) else crop
        bank = chr_banks[min(12, len(chr_banks) - 1)]
        t_ids = _select_nonzero_chr_tiles(bank, 16)
        shift = sum(ord(c) for c in crop_key) % len(t_ids)
        patch = _compose_chr_patch(bank, [t_ids[shift]], 1, 1, NES_GAMEPLAY_PALETTES["ball_fx"], transparent_zero=True)
        return _fit_nearest(patch, tw, th) if (tw and th) else patch

    for bi in range(4):
        bkey = f"ball_spin_{bi}"
        bimg = _get_ball_crop(bkey, 10, 10)
        field_items.append((bkey, bimg))
        anchors_field[bkey] = (5, 5, False)

    # Action cards (24x24..32x24 authentic mini cards)
    action_card_sources: dict[str, Image.Image] = {
        "action_card_shot": _get_player_pose("shot_0", 28, 24),
        "action_card_shot_0": _get_player_pose("shot_0", 28, 24),
        "action_card_shot_1": _get_player_pose("shot_1", 28, 24),
        "action_card_pass": _get_player_pose("pass_0", 24, 24),
        "action_card_onetwo": _get_player_pose("pass_1", 24, 24),
        "action_card_tackle": _get_player_pose("tackle_0", 24, 24),
        "action_card_block": _get_player_pose("block_0", 24, 24),
        "action_card_intercept": _get_player_pose("intercept_0", 24, 24),
        "action_card_dribble": _get_player_pose("dribble_0", 24, 24),
        "action_card_catch": _get_keeper_crop("keeper_catch_1", 24, 24),
        "action_card_punch": _get_keeper_crop("keeper_punch_1", 24, 24),
    }
    for key, img in action_card_sources.items():
        field_items.append((key, img))
        anchors_field[key] = (0, 0, False)

    field_atlas, field_rects = _pack_sprites_into_atlas(field_items)
    field_atlas.save(sheets_dir / "field_sprites.png")
    manifest_sheets["field_sprites"] = {"image": "sheets/field_sprites.png", "format": "png"}
    for key, rect in field_rects.items():
        ax, ay, pswap = anchors_field[key]
        manifest_sprites[key] = _build_sprite_def("field_sprites", rect, anchor_x=ax, anchor_y=ay, palette_swap=pswap)

    # 5. Full-1x Special FX, Keeper Cutouts, Ball FX & 8 Gameplay Scene Assets
    fx_items: list[tuple[str, Image.Image]] = []
    fx_meta: dict[str, tuple[int, int, bool]] = {}

    if fx_sheet is not None:
        fx_img, _ = fx_sheet
        for key, bbox in SPECIAL_FX_CROPS.items():
            crop = _crop_clean(fx_img, bbox, SHEET_EXCLUDE_RECTS["special moves"])
            fx_items.append((key, crop))
            fx_meta[key] = (crop.width // 2, crop.height // 2, False)
    else:
        bank_fx = chr_banks[min(12, len(chr_banks) - 1)]
        fx_ids = _select_nonzero_chr_tiles(bank_fx, 32)
        for idx, key in enumerate(SPECIAL_FX_CROPS):
            crop = _compose_chr_patch(bank_fx, fx_ids[idx % len(fx_ids) :] + fx_ids, 4, 3, NES_GAMEPLAY_PALETTES["ball_fx"], transparent_zero=True)
            fx_items.append((key, crop))
            fx_meta[key] = (crop.width // 2, crop.height // 2, False)

    for key in ("ball_flight_0", "ball_flight_1", "ball_flight_2", "ball_flight_3",
                "ball_stretched_0", "ball_stretched_1", "ball_stretched_2", "ball_stretched_3",
                "ball_burst_0", "ball_burst_1", "ball_penalty"):
        bimg = _get_ball_crop(key)
        fx_items.append((key, bimg))
        fx_meta[key] = (bimg.width // 2, bimg.height // 2, False)

    for key in ("keeper_catch_0", "keeper_catch_1", "keeper_catch_2", "keeper_catch_3",
                "keeper_punch_0", "keeper_punch_1", "keeper_punch_2",
                "keeper_jump_low", "keeper_jump_high", "keeper_hurt"):
        kimg = (
            _crop_clean(gk_sheet[0], KEEPER_CROPS[key], SHEET_EXCLUDE_RECTS["goalkeepers"])
            if gk_sheet is not None
            else _get_keeper_crop(key, 48, 56)
        )
        fx_items.append((key, kimg))
        fx_meta[key] = (kimg.width // 2, (kimg.height * 5) // 6, True)

    # Full-1x hero player sprites for scenes
    for pose_key in ("dribble_0", "dribble_1", "shot_0", "shot_1", "tackle_0", "tackle_1", "celebrate_0", "celebrate_1"):
        full_img = (
            _crop_clean(p_base_sheet[0], PLAYER_POSE_CROPS[pose_key], SHEET_EXCLUDE_RECTS["player_type"])
            if p_base_sheet is not None
            else _get_player_pose(pose_key, 48, 72)
        )
        skey = f"hero_{pose_key}"
        fx_items.append((skey, full_img))
        fx_meta[skey] = (full_img.width // 2, (full_img.height * 5) // 6, True)

    fx_atlas, fx_rects = _pack_sprites_into_atlas(fx_items)
    fx_atlas.save(sheets_dir / "special_fx.png")
    manifest_sheets["special_fx"] = {"image": "sheets/special_fx.png", "format": "png"}
    for key, rect in fx_rects.items():
        ax, ay, pswap = fx_meta[key]
        manifest_sprites[key] = _build_sprite_def("special_fx", rect, anchor_x=ax, anchor_y=ay, palette_swap=pswap)

    # 6. Authentic Character Portraits (named + portrait_actor_0..21)
    portrait_items: list[tuple[str, Image.Image]] = []
    portrait_sheet = sheets.get("portraits")
    saved_portrait_paths: dict[str, str] = {}

    def _get_portrait_img(pname: str) -> Image.Image:
        if portrait_sheet is not None:
            p_img, _ = portrait_sheet
            return _crop_clean(p_img, PORTRAIT_CROPS[pname], SHEET_EXCLUDE_RECTS["portraits"])
        bank = chr_banks[min(13, len(chr_banks) - 1)]
        t_ids = _select_nonzero_chr_tiles(bank, 48)
        off = (sum(ord(c) for c in pname) * 3) % max(1, len(t_ids) - 12)
        return _compose_chr_patch(bank, t_ids[off : off + 16], 6, 4, NES_GAMEPLAY_PALETTES["portrait_hud"], transparent_zero=False)

    for pname in PORTRAIT_CROPS:
        pimg = _get_portrait_img(pname)
        rel_p = f"sprites/portraits/{pname}.png"
        pimg.save(out_dir / rel_p)
        saved_portrait_paths[pname] = rel_p
        portrait_items.append((f"portrait_{pname}", pimg))

    # Also register portrait_actor_<id> and alt frame for animation progression checks
    for actor_id, pname, _type_key, _names in ACTOR_PROFILES:
        pimg = _get_portrait_img(pname)
        key_primary = f"portrait_actor_{actor_id}"
        portrait_items.append((key_primary, pimg))
        # Subtle high-contrast flash/highlight frame for expression progression checks
        alt_name = "misaki" if pname == "tsubasa" else pname
        if alt_name != pname:
            alt_img = _get_portrait_img(alt_name)
        else:
            alt_img = pimg.copy()
            apx = alt_img.load()
            for x in range(min(4, alt_img.width)):
                apx[x, 0] = (250, 206, 95, 255)
        portrait_items.append((f"portrait_actor_{actor_id}_alt", alt_img))

    portrait_atlas, portrait_rects = _pack_sprites_into_atlas(portrait_items)
    portrait_atlas.save(sheets_dir / "portraits_atlas.png")
    manifest_sheets["portraits_atlas"] = {"image": "sheets/portraits_atlas.png", "format": "png"}
    for key, rect in portrait_rects.items():
        manifest_sprites[key] = _build_sprite_def("portraits_atlas", rect, anchor_x=0, anchor_y=0, palette_swap=False)

    # 7. Standard animation clips for Vanilla Classic & 8 gameplay scenes
    manifest_animations.update({
        "idle": {"frames": ["player_idle_0", "player_idle_1"], "frame_duration_ms": 160, "loop": True, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "run": {"frames": ["player_run_0", "player_run_1", "player_run_2", "player_run_3"], "frame_duration_ms": 80, "loop": True, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "dribble": {"frames": ["player_dribble_0", "player_dribble_1", "player_dribble_2", "player_dribble_3"], "frame_duration_ms": 80, "loop": True, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "pass": {"frames": ["player_pass_0", "player_pass_1"], "frame_duration_ms": 96, "loop": False, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "shoot": {"frames": ["player_shot_0", "player_shot_1"], "frame_duration_ms": 80, "loop": False, "ping_pong": False, "shadow_radius_x": 7, "shadow_radius_y": 2, "ground_offset_y": 0},
        "kick": {"frames": ["player_shot_0", "player_shot_1"], "frame_duration_ms": 80, "loop": False, "ping_pong": False, "shadow_radius_x": 7, "shadow_radius_y": 2, "ground_offset_y": 0},
        "tackle": {"frames": ["player_tackle_0", "player_tackle_1", "player_tackle_2"], "frame_duration_ms": 80, "loop": False, "ping_pong": False, "shadow_radius_x": 7, "shadow_radius_y": 2, "ground_offset_y": 0},
        "block": {"frames": ["player_block_0", "player_block_1", "player_block_2"], "frame_duration_ms": 80, "loop": False, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "intercept": {"frames": ["player_intercept_0", "player_intercept_1", "player_intercept_2"], "frame_duration_ms": 80, "loop": False, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "stunned": {"frames": ["player_stunned_0", "player_stunned_1"], "frame_duration_ms": 120, "loop": True, "ping_pong": True, "shadow_radius_x": 7, "shadow_radius_y": 2, "ground_offset_y": 0},
        "celebrate": {"frames": ["player_celebrate_0", "player_celebrate_1"], "frame_duration_ms": 110, "loop": True, "ping_pong": True, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": -2},
        "keeper_idle": {"frames": ["keeper_idle_0", "keeper_idle_1"], "frame_duration_ms": 160, "loop": True, "ping_pong": False, "shadow_radius_x": 6, "shadow_radius_y": 2, "ground_offset_y": 0},
        "keeper_dive": {"frames": ["keeper_dive_0", "keeper_dive_1"], "frame_duration_ms": 90, "loop": False, "ping_pong": False, "shadow_radius_x": 9, "shadow_radius_y": 3, "ground_offset_y": 0},
        "keeper_catch": {"frames": ["keeper_catch_0", "keeper_catch_1", "keeper_catch_2", "keeper_catch_3"], "frame_duration_ms": 80, "loop": False},
        "keeper_punch": {"frames": ["keeper_punch_0", "keeper_punch_1", "keeper_punch_2"], "frame_duration_ms": 80, "loop": False},
        "ball_spin": {"frames": ["ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3"], "frame_duration_ms": 64, "loop": True},
        "action_shot": {"frames": ["action_card_shot_0", "action_card_shot_1"], "frame_duration_ms": 64, "loop": True},
        "special_fx_super_shot": {"frames": ["special_fx_super_shot_0", "special_fx_super_shot_1", "special_fx_super_shot_2", "special_fx_super_shot_3"], "frame_duration_ms": 80, "loop": False},
        "special_fx_skylab": {"frames": ["special_fx_skylab_0", "special_fx_skylab_1"], "frame_duration_ms": 96, "loop": False},
        "special_fx_dive": {"frames": ["special_fx_dive_0", "special_fx_dive_1", "special_fx_dive_2", "special_fx_dive_3"], "frame_duration_ms": 80, "loop": False},
    })

    for actor_id, _pname, _tkey, _names in ACTOR_PROFILES:
        manifest_animations[f"portrait_actor_{actor_id}"] = {
            "frames": [f"portrait_actor_{actor_id}", f"portrait_actor_{actor_id}_alt"],
            "frame_duration_ms": 64,
            "loop": True,
        }
        manifest_animations[f"portrait_actor_{actor_id}_determined"] = {
            "frames": [f"portrait_actor_{actor_id}", f"portrait_actor_{actor_id}_alt"],
            "frame_duration_ms": 64,
            "loop": True,
        }

    # 8 Gameplay Scenes mapping: backdrop sprite + animated sprites across all 8 scenes
    scene_definitions: dict[str, dict[str, Any]] = {
        "kickoff": {
            "backdrop": "backdrop_stadium_stands",
            "secondary_backdrop": "backdrop_sky_clouds",
            "frames": ["player_idle_0", "player_idle_1"],
            "ball_frames": ["ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3"],
            "fx_frames": ["action_card_pass"],
        },
        "dribble": {
            "backdrop": "backdrop_speedlines",
            "secondary_backdrop": "backdrop_diagonal_field",
            "frames": ["hero_dribble_0", "hero_dribble_1"],
            "ball_frames": ["ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3"],
            "fx_frames": ["backdrop_sky_blur"],
        },
        "duel_clash": {
            "backdrop": "backdrop_surrounded_defenders",
            "secondary_backdrop": "backdrop_speedlines",
            "frames": ["hero_tackle_0", "hero_tackle_1"],
            "ball_frames": ["ball_spin_0", "ball_spin_1"],
            "fx_frames": ["special_fx_face_block", "special_fx_razor"],
        },
        "pass_flight": {
            "backdrop": "backdrop_corner_kick",
            "secondary_backdrop": "backdrop_sky_clouds",
            "frames": ["player_pass_0", "player_pass_1"],
            "ball_frames": ["ball_flight_0", "ball_flight_1", "ball_flight_2", "ball_flight_3"],
            "fx_frames": ["special_fx_triangle_jump_0", "special_fx_triangle_jump_1"],
        },
        "special_shot": {
            "backdrop": "backdrop_angled_field",
            "secondary_backdrop": "backdrop_ball_burst_turf",
            "frames": ["hero_shot_0", "hero_shot_1"],
            "ball_frames": ["ball_burst_0", "ball_burst_1"],
            "fx_frames": ["special_fx_super_shot_0", "special_fx_super_shot_1", "special_fx_super_shot_2", "special_fx_super_shot_3"],
        },
        "keeper_save": {
            "backdrop": "backdrop_goal_net_closeup",
            "secondary_backdrop": "backdrop_surrounded_goalie",
            "frames": ["keeper_catch_0", "keeper_catch_1", "keeper_catch_2", "keeper_catch_3"],
            "ball_frames": ["ball_stretched_0", "ball_stretched_1", "ball_stretched_2", "ball_stretched_3"],
            "fx_frames": ["special_fx_sggk", "keeper_punch_0", "keeper_punch_1"],
        },
        "goal_celebration": {
            "backdrop": "backdrop_goal_net_left",
            "secondary_backdrop": "backdrop_goal_net_crossbar",
            "frames": ["hero_celebrate_0", "hero_celebrate_1"],
            "ball_frames": ["ball_burst_0", "ball_spin_0"],
            "fx_frames": ["special_fx_rising_dragon", "special_fx_cyclone"],
        },
        "penalty_kick": {
            "backdrop": "backdrop_goal_net_right",
            "secondary_backdrop": "backdrop_stadium_stands",
            "frames": ["keeper_idle_0", "keeper_dive_0"],
            "ball_frames": ["ball_penalty"],
            "fx_frames": ["special_fx_normal_kick"],
        },
    }

    for sc_name, sc_def in scene_definitions.items():
        b_key = sc_def["backdrop"]
        if b_key in manifest_sprites:
            manifest_sprites[f"scene_{sc_name}_backdrop"] = dict(manifest_sprites[b_key])
        manifest_animations[f"scene_{sc_name}_anim"] = {
            "frames": list(sc_def["frames"]),
            "frame_duration_ms": 80,
            "loop": True,
        }

    # 8. Companion character_assets.json (per-archetype field clips & portraits)
    shared_clip_files: dict[str, list[str]] = {}
    for clip_key, pose_list in (
        ("idle", ("idle_0", "idle_1")),
        ("run", ("run_0", "run_1", "run_2", "run_3")),
        ("dribble", ("dribble_0", "dribble_1", "dribble_2", "dribble_3")),
        ("shoot", ("shot_0", "shot_1")),
        ("pass", ("pass_0", "pass_1")),
        ("tackle", ("tackle_0", "tackle_1", "tackle_2")),
        ("block", ("block_0", "block_1", "block_2")),
        ("intercept", ("intercept_0", "intercept_1", "intercept_2")),
        ("stunned", ("stunned_0", "stunned_1")),
        ("celebrate", ("celebrate_0", "celebrate_1")),
    ):
        paths: list[str] = []
        for idx, pk in enumerate(pose_list):
            rel = f"sprites/actors/default/{clip_key}_{idx}.png"
            target_path = out_dir / rel
            target_path.parent.mkdir(parents=True, exist_ok=True)
            _get_player_pose(pk, 20, 28).save(target_path)
            paths.append(rel)
        shared_clip_files[clip_key] = paths

    gk_clip_files: dict[str, list[str]] = {}
    for clip_key, crop_list in (
        ("idle", ("keeper_pk_idle", "keeper_catch_0")),
        ("run", ("keeper_pk_idle", "keeper_jump_low")),
        ("dribble", ("keeper_pk_idle", "keeper_catch_1")),
        ("shoot", ("keeper_punch_0", "keeper_punch_1")),
        ("pass", ("keeper_catch_0", "keeper_catch_2")),
        ("tackle", ("keeper_pk_dive", "keeper_wakabayashi_dive")),
        ("block", ("keeper_catch_1", "keeper_catch_2")),
        ("intercept", ("keeper_jump_high", "keeper_punch_2")),
        ("stunned", ("keeper_hurt", "keeper_hurt")),
        ("celebrate", ("keeper_catch_3", "keeper_jump_high")),
    ):
        paths = []
        for idx, ck in enumerate(crop_list):
            rel = f"sprites/actors/keeper/{clip_key}_{idx}.png"
            target_path = out_dir / rel
            target_path.parent.mkdir(parents=True, exist_ok=True)
            _get_keeper_crop(ck, 24, 28).save(target_path)
            paths.append(rel)
        gk_clip_files[clip_key] = paths

    type_clip_cache: dict[str, dict[str, list[str]]] = {}
    for t_key in ("players/type_01", "players/type_02", "players/type_03", "players/type_04",
                  "players/type_05", "players/type_06", "players/type_08", "players/type_11"):
        if t_key not in sheets:
            type_clip_cache[t_key] = shared_clip_files
            continue
        t_slug = t_key.replace("/", "_")
        t_img, _ = sheets[t_key]
        t_clips: dict[str, list[str]] = {}
        for clip_key, pose_list in (
            ("idle", ("idle_0", "idle_1")),
            ("run", ("run_0", "run_1", "run_2", "run_3")),
            ("dribble", ("dribble_0", "dribble_1", "dribble_2", "dribble_3")),
            ("shoot", ("shot_0", "shot_1")),
            ("pass", ("pass_0", "pass_1")),
            ("tackle", ("tackle_0", "tackle_1", "tackle_2")),
            ("block", ("block_0", "block_1", "block_2")),
            ("intercept", ("intercept_0", "intercept_1", "intercept_2")),
            ("stunned", ("stunned_0", "stunned_1")),
            ("celebrate", ("celebrate_0", "celebrate_1")),
        ):
            paths = []
            for idx, pk in enumerate(pose_list):
                rel = f"sprites/actors/{t_slug}/{clip_key}_{idx}.png"
                crop = _crop_clean(t_img, PLAYER_POSE_CROPS[pk], SHEET_EXCLUDE_RECTS["player_type"])
                target_path = out_dir / rel
                target_path.parent.mkdir(parents=True, exist_ok=True)
                _fit_nearest(crop, 20, 28).save(target_path)
                paths.append(rel)
            t_clips[clip_key] = paths
        type_clip_cache[t_key] = t_clips

    character_entries: list[dict[str, Any]] = []
    for actor_id, pname, type_key, names in ACTOR_PROFILES:
        clips_src = gk_clip_files if type_key == "goalkeeper" else type_clip_cache.get(type_key, shared_clip_files)
        portrait_rel = saved_portrait_paths[pname]
        character_entries.append({
            "id": actor_id,
            "names": names,
            "field_clips": {
                ck: {"frames": list(fpaths), "frame_ticks": 4 if ck in ("idle", "stunned") else 5, "loop": ck in ("idle", "run", "dribble", "stunned", "celebrate")}
                for ck, fpaths in clips_src.items()
            },
            "portraits": {
                expr: portrait_rel
                for expr in ("neutral", "determined", "shocked", "shouting", "smiling", "exhausted")
            },
        })

    character_assets_doc = {"version": 1, "characters": character_entries}

    # 9. HD-2D Toybox root overrides (<= 256x256 RGBA PNGs for scan_sprite_folder_overrides)
    toybox_striker = (
        _crop_clean(p_base_sheet[0], PLAYER_POSE_CROPS["dribble_0"], SHEET_EXCLUDE_RECTS["player_type"])
        if p_base_sheet is not None
        else _get_player_pose("dribble_0", 48, 76)
    )
    toybox_defender_src = (
        _crop_clean(p_base_sheet[0], PLAYER_POSE_CROPS["tackle_0"], SHEET_EXCLUDE_RECTS["player_type"])
        if p_base_sheet is not None
        else _get_player_pose("tackle_0", 48, 76)
    )
    toybox_defender = _recolor_tint_away(toybox_defender_src)
    toybox_ball = _get_ball_crop("ball_toybox")
    toybox_keeper = (
        _crop_clean(gk_sheet[0], KEEPER_CROPS["keeper_wakabayashi_catch"], SHEET_EXCLUDE_RECTS["goalkeepers"])
        if gk_sheet is not None
        else _get_keeper_crop("keeper_wakabayashi_catch", 48, 56)
    )

    toybox_striker.save(out_dir / "striker.png")
    toybox_defender.save(out_dir / "defender.png")
    toybox_ball.save(out_dir / "ball.png")
    toybox_keeper.save(out_dir / "keeper.png")

    # 10. Write sprite_pack.json, character_assets.json, and scenes_index.json
    sprite_pack_doc: dict[str, Any] = {
        "format_version": 1,
        "pack_name": "Local CT2 Authentic Texture Pack",
        "author": "Local User ROM + CT2 Sheets (Outside Git)",
        "tile_size": 16,
        "default_scale": 1,
        "kit_keys": CT2_SHEET_KIT_KEYS,
        "sheets": manifest_sheets,
        "sprites": manifest_sprites,
        "animations": manifest_animations,
    }
    if manifest_chr_metasprites:
        sprite_pack_doc["chr_metasprites"] = manifest_chr_metasprites

    (out_dir / "sprite_pack.json").write_text(
        json.dumps(sprite_pack_doc, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    (out_dir / "character_assets.json").write_text(
        json.dumps(character_assets_doc, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    scenes_index_doc = {
        "schema": "captain.local_ct2_texture_pack.scenes.v1",
        "rom_loaded": rom_meta is not None,
        "rom_metadata": rom_meta,
        "sheet_categories_loaded": sorted(sheets.keys()),
        "gameplay_scenes": scene_definitions,
        "toybox_overrides": {
            "slot_0_striker": "striker.png",
            "slot_1_defender": "defender.png",
            "slot_2_ball": "ball.png",
            "keeper_ref": "keeper.png",
        },
    }
    (out_dir / "scenes_index.json").write_text(
        json.dumps(scenes_index_doc, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )

    return validate_local_ct2_texture_pack(out_dir, repo_root=repo_root)


def validate_local_ct2_texture_pack(
    pack_dir: Path,
    *,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Validate an emitted ClassicSpritePackManifest directory offline."""
    resolved = ensure_output_outside_repo(pack_dir, repo_root=repo_root)
    manifest_path = resolved / "sprite_pack.json"
    char_path = resolved / "character_assets.json"
    scenes_path = resolved / "scenes_index.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing sprite_pack.json in {resolved}")
    if not char_path.is_file():
        raise FileNotFoundError(f"Missing character_assets.json in {resolved}")
    if not scenes_path.is_file():
        raise FileNotFoundError(f"Missing scenes_index.json in {resolved}")

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("format_version") != 1:
        raise ValueError(f"Invalid format_version: {manifest.get('format_version')!r}")

    # Validate sheets & dimensions
    sheet_sizes: dict[str, tuple[int, int]] = {}
    sheets = manifest.get("sheets", {})
    if not isinstance(sheets, dict) or not sheets:
        raise ValueError("Manifest 'sheets' must be a non-empty object")
    for sid, sdef in sheets.items():
        rel_img = sdef["image"] if isinstance(sdef, dict) else sdef
        img_path = resolved / rel_img
        if not img_path.is_file():
            raise FileNotFoundError(f"Missing sheet PNG for {sid}: {img_path}")
        with Image.open(img_path) as im:
            if im.width <= 0 or im.height <= 0:
                raise ValueError(f"Empty sheet image {sid}")
            sheet_sizes[sid] = im.size

    # Validate sprite bounds & required engine slot keys
    sprites = manifest.get("sprites", {})
    for skey, sdef in sprites.items():
        sid = sdef["sheet"]
        if sid not in sheet_sizes:
            raise ValueError(f"Sprite {skey} references unknown sheet {sid}")
        sw, sh = sheet_sizes[sid]
        x, y, w, h = int(sdef["x"]), int(sdef["y"]), int(sdef["w"]), int(sdef["h"])
        if x < 0 or y < 0 or w <= 0 or h <= 0 or x + w > sw or y + h > sh:
            raise ValueError(f"Sprite {skey} rect {(x, y, w, h)} out of bounds for sheet {sid} {(sw, sh)}")

    required_core_sprites = (
        "pitch_tile_grass_light",
        "pitch_tile_grass_dark",
        "pitch_tile_line",
        "pitch_tile_goal_net",
        "pitch_tile_goal_post",
        "pitch_tile_crowd",
        "player_run_0",
        "player_run_1",
        "player_run_2",
        "player_run_3",
        "player_shot",
        "player_tackle",
        "keeper_idle",
        "keeper_dive",
        "ball_spin_0",
        "ball_spin_1",
        "ball_spin_2",
        "ball_spin_3",
        "action_card_shot",
        "action_card_pass",
        "action_card_tackle",
        "portrait_actor_10",
    )
    for req in required_core_sprites:
        if req not in sprites:
            raise ValueError(f"Missing required Classic sprite slot: {req}")

    # Validate animations have 0 unresolved frames
    animations = manifest.get("animations", {})
    for cname, cdef in animations.items():
        frames = cdef.get("frames", [])
        if not frames:
            raise ValueError(f"Animation clip {cname} has empty frames")
        for fkey in frames:
            if fkey not in sprites:
                raise ValueError(f"Animation clip {cname} references missing sprite {fkey}")

    # Validate all 8 gameplay scenes
    for sc in GAMEPLAY_SCENES:
        if f"scene_{sc}_backdrop" not in sprites:
            raise ValueError(f"Missing backdrop for gameplay scene {sc}")
        if f"scene_{sc}_anim" not in animations:
            raise ValueError(f"Missing animation clip for gameplay scene {sc}")

    # Validate companion character_assets.json
    char_doc = json.loads(char_path.read_text(encoding="utf-8"))
    if char_doc.get("version") != 1 or not char_doc.get("characters"):
        raise ValueError("Invalid character_assets.json")
    for ch in char_doc["characters"]:
        for clip in ch.get("field_clips", {}).values():
            for frel in clip.get("frames", []):
                if not re.fullmatch(r"[A-Za-z0-9_./-]+", frel) or not (resolved / frel).is_file():
                    raise ValueError(f"Missing or unsafe character frame: {frel}")
        for prel in ch.get("portraits", {}).values():
            if not re.fullmatch(r"[A-Za-z0-9_./-]+", prel) or not (resolved / prel).is_file():
                raise ValueError(f"Missing or unsafe character portrait: {prel}")

    # Validate Toybox PNG overrides (<= 256x256 RGBA)
    for toy_name in ("striker.png", "defender.png", "ball.png"):
        tp = resolved / toy_name
        if not tp.is_file():
            raise FileNotFoundError(f"Missing HD-2D Toybox override {tp}")
        with Image.open(tp) as im:
            if not (0 < im.width <= 256 and 0 < im.height <= 256):
                raise ValueError(f"Toybox override {toy_name} exceeds 256x256: {im.size}")

    scenes_doc = json.loads(scenes_path.read_text(encoding="utf-8"))
    scene_map = scenes_doc.get("gameplay_scenes", {})
    for sc in GAMEPLAY_SCENES:
        if sc not in scene_map:
            raise ValueError(f"Missing scene entry in scenes_index.json: {sc}")

    chr_metasprites = manifest.get("chr_metasprites", {})
    return {
        "ok": True,
        "output": str(resolved),
        "sheet_count": len(sheets),
        "sprite_count": len(sprites),
        "animation_count": len(animations),
        "chr_metasprite_count": len(chr_metasprites),
        "character_count": len(char_doc["characters"]),
        "gameplay_scenes": list(GAMEPLAY_SCENES),
    }


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Build local ClassicSpritePackManifest + HD-2D Toybox texture pack strictly outside Git."
    )
    parser.add_argument("--rom", type=Path, default=DEFAULT_ROM_PATH, help="Local iNES ROM path outside Git.")
    parser.add_argument("--sprites-dir", type=Path, default=DEFAULT_SPRITES_DIR, help="Local CT2 Sprites folder.")
    parser.add_argument(
        "--resolve-kit-dir",
        type=Path,
        default=DEFAULT_RESOLVE_KIT_DIR,
        help="Optional local resolve_lookdev_kit directory outside Git.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=DEFAULT_OUTPUT_DIR,
        help="Output texture pack directory STRICTLY outside Git.",
    )
    parser.add_argument("--validate-only", action="store_true", help="Validate an existing output directory.")
    args = parser.parse_args(argv)

    try:
        if args.validate_only:
            summary = validate_local_ct2_texture_pack(args.output)
        else:
            summary = build_local_ct2_texture_pack(
                output_dir=args.output,
                rom_path=args.rom,
                sprites_dir=args.sprites_dir,
                resolve_kit_dir=args.resolve_kit_dir,
            )
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
