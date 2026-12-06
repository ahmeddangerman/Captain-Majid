#!/usr/bin/env python3
"""Export raw NES CHR banks, alpha-keyed CT2 sprite cutouts, and 1080p DaVinci
Resolve Look-Dev plates strictly OUTSIDE the Git repository.

All visual assets come verbatim from local raw sources (iNES ROM + local CT2
sprite sheets). Zero AI-generated or synthetic mockup art is produced.
"""

from __future__ import annotations

import argparse
from collections import deque
import json
from pathlib import Path
import re
import sys
from typing import Iterable, Sequence

from PIL import Image

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools.extract_chr import CHR_UNIT, read_chr, render_bank  # noqa: E402

DEFAULT_CHROMA_KEY = (68, 40, 188)

# Known credit / explanatory text regions on the 18 CT2 sheets so sliced
# cutouts and 1080p Resolve plates contain 100% authentic Tecmo artwork only.
SHEET_EXCLUDE_RECTS: dict[str, tuple[tuple[int, int, int, int], ...]] = {
    "game backgrounds": (
        (0, 0, 704, 82),      # Top explanatory header note
        (418, 580, 704, 720),  # Morhamms357 credit text + mascot
        (165, 610, 418, 720),  # Bottom tile legend labels
    ),
    "ball": (
        (345, 112, 632, 240),  # Morhamms357 credit text + mascot
    ),
    "portraits": (
        (0, 0, 688, 142),      # Top explanatory note
        (274, 648, 688, 856),  # "Fun Fact" note + credit + mascot
        (0, 705, 688, 856),    # Bottom portrait notes
    ),
    "special moves": (
        (266, 166, 672, 296),  # Note + Morhamms357 credit + mascot
    ),
    "goalkeepers": (
        (135, 675, 848, 808),  # Notes + Morhamms357 credit + mascot
    ),
    "player color palettes": (
        (0, 0, 856, 310),      # Intro tutorial text
        (0, 1340, 856, 1568),  # Bottom palette legend + credit + mascot
    ),
    "player_type": (
        (435, 490, 728, 624),  # Morhamms357 credit text + mascot
        (645, 105, 728, 160),  # "*Slightly different than white flash" note
    ),
}

# Verified 1x crops from authentic Tecmo CT2 sheets for 1080p Resolve plates.
# Keys map directly to (sheet_match, crop_bbox, display_scale, placement_mode, name).
HERO_PLATES: tuple[dict[str, object], ...] = (
    # V1: Authentic CT2 backgrounds & pitch closeups (centered integer-scaled on 1920x1080)
    {
        "filename": "V1_bg_01_stadium_goal_net_1080p.png",
        "sheet_key": "game backgrounds",
        "bbox": (576, 344, 696, 512),
        "anchor": "center",
        "max_fraction": 0.90,
        "exclude_rects": (),
    },
    {
        "filename": "V1_bg_02_diagonal_field_1080p.png",
        "sheet_key": "game backgrounds",
        "bbox": (184, 104, 256, 176),
        "anchor": "center",
        "max_fraction": 0.85,
        "exclude_rects": (),
    },
    {
        "filename": "V1_bg_03_stadium_crowd_1080p.png",
        "sheet_key": "game backgrounds",
        "bbox": (32, 536, 120, 600),
        "anchor": "center",
        "max_fraction": 0.85,
        "exclude_rects": (),
    },
    {
        "filename": "V1_bg_04_action_speedlines_1080p.png",
        "sheet_key": "game backgrounds",
        "bbox": (168, 536, 376, 584),
        "anchor": "center",
        "max_fraction": 0.90,
        "exclude_rects": (),
    },
    {
        "filename": "V1_bg_05_surrounded_defenders_1080p.png",
        "sheet_key": "game backgrounds",
        "bbox": (384, 536, 640, 584),
        "anchor": "center",
        "max_fraction": 0.90,
        "exclude_rects": (),
    },
    # V2: Authentic CT2 player & goalkeeper action poses (transparent 1080p overlay)
    {
        "filename": "V2_player_type01_run_frame01_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (8, 34, 72, 114),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 120,
    },
    {
        "filename": "V2_player_type01_run_frame02_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (78, 34, 136, 114),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 120,
    },
    {
        "filename": "V2_player_type01_run_frame03_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (142, 34, 198, 114),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 120,
    },
    {
        "filename": "V2_player_type01_run_frame04_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (206, 34, 266, 114),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 120,
    },
    {
        "filename": "V2_player_type01_volley_shot_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (528, 32, 632, 120),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 110,
    },
    {
        "filename": "V2_player_type01_bicycle_kick_1080p.png",
        "sheet_key": "player type 01",
        "bbox": (440, 156, 514, 232),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 130,
    },
    {
        "filename": "V2_keeper_wakabayashi_catch_1080p.png",
        "sheet_key": "goalkeepers",
        "bbox": (72, 262, 134, 330),
        "anchor": "bottom_center",
        "scale": 6,
        "margin_bottom": 120,
    },
    # V3: Authentic CT2 ball & special-shot closeups
    {
        "filename": "V3_ball_penalty_1080p.png",
        "sheet_key": "ball",
        "bbox": (304, 94, 338, 130),
        "anchor": "bottom_right_ball",
        "scale": 6,
    },
    {
        "filename": "V3_ball_burst_1080p.png",
        "sheet_key": "ball",
        "bbox": (526, 26, 576, 66),
        "anchor": "bottom_right_ball",
        "scale": 6,
    },
    {
        "filename": "V3_special_super_shot_1080p.png",
        "sheet_key": "special moves",
        "bbox": (400, 24, 528, 72),
        "anchor": "center",
        "scale": 8,
    },
    # V4: Authentic CT2 player portraits (top-left cinema band, crisp integer scale)
    {
        "filename": "V4_portrait_tsubasa_1080p.png",
        "sheet_key": "portraits",
        "bbox": (8, 224, 136, 272),
        "anchor": "top_left_portrait",
        "scale": 5,
    },
    {
        "filename": "V4_portrait_misaki_1080p.png",
        "sheet_key": "portraits",
        "bbox": (504, 224, 632, 272),
        "anchor": "top_left_portrait",
        "scale": 5,
    },
    {
        "filename": "V4_portrait_hyuga_1080p.png",
        "sheet_key": "portraits",
        "bbox": (8, 440, 136, 488),
        "anchor": "top_left_portrait",
        "scale": 5,
    },
    {
        "filename": "V4_portrait_wakabayashi_1080p.png",
        "sheet_key": "portraits",
        "bbox": (272, 512, 352, 560),
        "anchor": "top_left_portrait",
        "scale": 5,
    },
)


def ensure_output_outside_repo(output_dir: Path, repo_root: Path = REPO_ROOT) -> Path:
    """Refuse to write extracted ROM/sprite assets inside the Git repository."""
    out_resolved = output_dir.resolve()
    repo_resolved = repo_root.resolve()
    if out_resolved == repo_resolved or out_resolved.is_relative_to(repo_resolved):
        raise ValueError(
            f"Refusing to write Resolve/ROM assets inside Git repository: {out_resolved}"
        )
    return out_resolved


def chroma_key_to_alpha(
    image: Image.Image,
    key_rgb: tuple[int, int, int] | None = None,
) -> tuple[Image.Image, tuple[int, int, int]]:
    """Replace solid background key color with transparent (0, 0, 0, 0)."""
    rgba = image.convert("RGBA")
    w, h = rgba.size
    if key_rgb is None and w > 0 and h > 0:
        px0 = rgba.getpixel((0, 0))
        key_rgb = (int(px0[0]), int(px0[1]), int(px0[2]))
    effective_key = key_rgb if key_rgb is not None else DEFAULT_CHROMA_KEY

    out = rgba.copy()
    pixels = out.load()
    kr, kg, kb = effective_key
    for y in range(h):
        for x in range(w):
            r, g, b, a = pixels[x, y]
            if a == 0 or (r == kr and g == kg and b == kb):
                pixels[x, y] = (0, 0, 0, 0)
    return out, effective_key


def classify_sheet(filename: str) -> tuple[str, str]:
    """Map a CT2 sprite sheet filename to (category_subdir, exclude_key)."""
    low = filename.lower()
    if "default player type" in low:
        return "players/default", "player_type"
    match = re.search(r"player type\s*(\d+)", low)
    if match:
        return f"players/type_{int(match.group(1)):02d}", "player_type"
    if "goalkeepers" in low:
        return "goalkeepers", "goalkeepers"
    if "portraits" in low:
        return "portraits", "portraits"
    if "special moves" in low:
        return "special_moves", "special moves"
    if "game backgrounds" in low:
        return "backgrounds", "game backgrounds"
    if "player color palettes" in low:
        return "palettes", "player color palettes"
    if "ball" in low:
        return "ball", "ball"
    stem = re.sub(r"[^a-z0-9]+", "_", Path(filename).stem.lower()).strip("_")
    return f"misc/{stem or 'sheet'}", ""


def extract_components(
    alpha_image: Image.Image,
    exclude_rects: Sequence[tuple[int, int, int, int]] = (),
    *,
    merge_radius: int = 2,
    min_size: int = 5,
    drop_pure_white: bool = True,
) -> list[tuple[int, int, int, int]]:
    """Extract non-white connected sprite bounding boxes cleanly."""
    rgba = alpha_image.convert("RGBA")
    w, h = rgba.size
    pixels = rgba.load()

    active = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if pixels[x, y][3] == 0:
                continue
            blocked = False
            for ex0, ey0, ex1, ey1 in exclude_rects:
                if ex0 <= x < ex1 and ey0 <= y < ey1:
                    blocked = True
                    break
            if not blocked:
                active[y][x] = True

    visited = [[False] * w for _ in range(h)]
    boxes: list[tuple[int, int, int, int]] = []
    for y0 in range(h):
        for x0 in range(w):
            if not active[y0][x0] or visited[y0][x0]:
                continue
            q: deque[tuple[int, int]] = deque([(x0, y0)])
            visited[y0][x0] = True
            min_x = max_x = x0
            min_y = max_y = y0
            colors: set[tuple[int, int, int]] = set()
            while q:
                x, y = q.popleft()
                r, g, b, _ = pixels[x, y]
                colors.add((r, g, b))
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_y:
                    min_y = y
                if y > max_y:
                    max_y = y
                for dy in range(-merge_radius, merge_radius + 1):
                    ny = y + dy
                    if 0 <= ny < h:
                        row_act = active[ny]
                        row_vis = visited[ny]
                        for dx in range(-merge_radius, merge_radius + 1):
                            nx = x + dx
                            if 0 <= nx < w and row_act[nx] and not row_vis[nx]:
                                row_vis[nx] = True
                                q.append((nx, ny))
            if drop_pure_white and colors == {(255, 255, 255)}:
                continue
            bw = max_x - min_x + 1
            bh = max_y - min_y + 1
            if bw >= min_size and bh >= min_size:
                boxes.append((min_x, min_y, max_x + 1, max_y + 1))

    # Row-band sort top-to-bottom, left-to-right for predictable numbering.
    boxes.sort(key=lambda b: (b[1] // 24, b[0], b[1]))
    return boxes


def scale_nearest(image: Image.Image, scale: int) -> Image.Image:
    if scale <= 1:
        return image.copy()
    return image.resize(
        (image.width * scale, image.height * scale),
        Image.Resampling.NEAREST,
    )


def place_cutout_on_plate(
    cutout: Image.Image,
    plate_size: tuple[int, int],
    *,
    anchor: str,
    scale: int | None = None,
    max_fraction: float = 0.88,
    margin_bottom: int = 120,
) -> Image.Image:
    """Place a transparent 1x cutout at integer nearest scale onto a 1080p canvas."""
    pw, ph = plate_size
    if scale is None:
        max_w = max(1, int(pw * max_fraction))
        max_h = max(1, int(ph * max_fraction))
        scale = max(1, min(max_w // max(1, cutout.width), max_h // max(1, cutout.height)))
    scaled = scale_nearest(cutout, scale)
    plate = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))

    if anchor == "center":
        dst_x = (pw - scaled.width) // 2
        dst_y = (ph - scaled.height) // 2
    elif anchor == "bottom_center":
        dst_x = (pw - scaled.width) // 2
        dst_y = ph - margin_bottom - scaled.height
    elif anchor == "bottom_right_ball":
        dst_x = (pw // 2) + 180
        dst_y = ph - 140 - scaled.height
    elif anchor == "top_left_portrait":
        dst_x = 96
        dst_y = 72
    else:
        dst_x = (pw - scaled.width) // 2
        dst_y = (ph - scaled.height) // 2

    plate.alpha_composite(scaled, dest=(max(0, dst_x), max(0, dst_y)))
    return plate


def export_game_data_json(out_dir: Path) -> list[Path]:
    """Write reference engine parameters so Resolve look tests map back to C++."""
    out_dir.mkdir(parents=True, exist_ok=True)
    written: list[Path] = []

    hd2d_ranges = {
        "schema_version": 1,
        "notes": "Exact OpenGL 3.3 Core RenderPerspectiveCameraSpec ranges in engine/include/captain/render_backend.hpp & presentation_ecs.hpp",
        "hd2d_camera": {
            "pitch_tilt_deg": {"min": 0.0, "max": 45.0, "identity": 0.0, "recommended_lookdev": [12.0, 22.0, 30.0]},
            "fov_deg": {"min": 20.0, "max": 75.0, "default": 45.0},
            "camera_height": {"min": 60.0, "max": 400.0, "default": 180.0},
            "dof_focal_distance": {"min": 50.0, "max": 500.0, "default": 180.0},
            "dof_strength": {"min": 0.0, "max": 1.0, "identity": 0.0, "recommended_lookdev": [0.25, 0.45, 0.65]},
            "horizon_fog_density": {"min": 0.0, "max": 1.0, "identity": 0.0},
            "ground_shadow_strength": {"min": 0.0, "max": 1.0, "identity": 0.0},
            "morph_frames": {"min": 0, "max": 300, "fps": 60},
        },
        "animation_slots": [
            "idle", "run", "dribble", "shoot", "pass",
            "tackle", "block", "intercept", "stunned", "celebrate",
        ],
        "portrait_expressions": [
            "neutral", "determined", "shocked", "shouting", "smiling", "exhausted",
        ],
    }
    p1 = out_dir / "hd2d_camera_ranges.json"
    p1.write_text(json.dumps(hd2d_ranges, indent=2) + "\n", encoding="utf-8")
    written.append(p1)

    kit_keys = {
        "schema_version": 1,
        "classic_kit_color_keys": {
            "jersey_primary": [0x4C, 0x9D, 0xE3, 0xFF],
            "jersey_secondary": [0xF5, 0xF7, 0xEB, 0xFF],
            "shorts": [0x1D, 0x45, 0x82, 0xFF],
            "socks": [0xE5, 0x59, 0x55, 0xFF],
            "keeper_jersey": [0xFA, 0xCE, 0x5F, 0xFF],
            "keeper_accent": [0x21, 0x65, 0x46, 0xFF],
        },
        "sprite_pack_schema_hint": {
            "target_engine_api": "1.0.0",
            "tool": "tools/classic_asset_pack_builder.py",
            "manifest_files": [
                "sprite_pack.json",
                "audio_pack.json",
                "character_assets.json",
                "mod_manifest.json",
                "SHA256SUMS",
            ],
        },
    }
    p2 = out_dir / "classic_kit_keys.json"
    p2.write_text(json.dumps(kit_keys, indent=2) + "\n", encoding="utf-8")
    written.append(p2)

    readme = (
        "Captain Tsubasa II (Vol. II) - DaVinci Resolve Look-Dev Kit\n"
        "===========================================================\n\n"
        "01_chr_raw_banks/       - Raw 8x8 tile banks extracted directly from the NES CHR-ROM.\n"
        "02_alpha_sheets/        - Original CT2 sprite sheets chroma-keyed to transparent PNGs (1x, 4x, 8x).\n"
        "03_sliced_cutouts/      - Individual authentic Tecmo sprites sorted by archetype/category.\n"
        "04_resolve_1080p_plates/- 1920x1080 transparent layered plates ready for Resolve tracks / Fusion 3D:\n"
        "                          V1 = Original backgrounds/stadium/net\n"
        "                          V2 = Original player/keeper frames\n"
        "                          V3 = Original ball & special shot close-ups\n"
        "                          V4 = Original character portraits\n"
        "05_game_data_json/      - Exact OpenGL 3.3 HD-2D camera/DoF/fog/shadow ranges so your Resolve\n"
        "                          experiments can be ported straight back into the C++ engine.\n"
    )
    p3 = out_dir / "README_RESOLVE_LOOKDEV.txt"
    p3.write_text(readme, encoding="utf-8")
    written.append(p3)
    return written


def export_resolve_lookdev_kit(
    *,
    sprites_dir: Path,
    output_dir: Path,
    rom_path: Path | None = None,
    scales: Sequence[int] = (1, 4, 8),
    plate_size: tuple[int, int] = (1920, 1080),
    repo_root: Path = REPO_ROOT,
) -> dict[str, object]:
    out = ensure_output_outside_repo(output_dir, repo_root=repo_root)
    if not sprites_dir.is_dir():
        raise FileNotFoundError(f"Sprites directory not found: {sprites_dir}")
    out.mkdir(parents=True, exist_ok=True)

    summary: dict[str, object] = {
        "output": str(out),
        "chr_banks": 0,
        "alpha_sheets": 0,
        "sliced_cutouts": 0,
        "plates_1080p": [],
        "game_data_files": [],
    }

    # 1. Raw NES CHR-ROM banks (when ROM path exists)
    chr_dir = out / "01_chr_raw_banks"
    if rom_path is not None and rom_path.is_file():
        chr_dir.mkdir(parents=True, exist_ok=True)
        chr_data, metadata = read_chr(rom_path)
        for bank_idx in range(int(metadata["chr_banks"])):
            start = bank_idx * CHR_UNIT
            img = render_bank(chr_data[start : start + CHR_UNIT], 4)
            img.save(chr_dir / f"chr-bank-{bank_idx:02d}.png")
        (chr_dir / "metadata.json").write_text(
            json.dumps(metadata, indent=2) + "\n", encoding="utf-8"
        )
        summary["chr_banks"] = int(metadata["chr_banks"])

    # 2. Alpha-keyed full sheets (1x, 4x, 8x) + 3. Sliced cutouts
    alpha_root = out / "02_alpha_sheets"
    slices_root = out / "03_sliced_cutouts"
    slices_root.mkdir(parents=True, exist_ok=True)

    sheet_images_alpha: dict[str, Image.Image] = {}
    slice_manifest: list[dict[str, object]] = []
    sheet_paths = sorted(sprites_dir.glob("*.png"))
    for sheet_path in sheet_paths:
        with Image.open(sheet_path) as src:
            alpha_img, key_rgb = chroma_key_to_alpha(src)
        sheet_images_alpha[sheet_path.name.lower()] = alpha_img

        for s in scales:
            s_dir = alpha_root / f"{s}x"
            s_dir.mkdir(parents=True, exist_ok=True)
            scale_nearest(alpha_img, s).save(s_dir / sheet_path.name)
        summary["alpha_sheets"] = int(summary["alpha_sheets"]) + 1

        category, exclude_key = classify_sheet(sheet_path.name)
        # Skip text-heavy palette reference card for connected slicing (it remains intact in 02_alpha_sheets)
        if category == "palettes":
            continue
        excludes = SHEET_EXCLUDE_RECTS.get(exclude_key, ())
        merge_r = 2
        min_sz = 5 if exclude_key == "ball" else 8
        boxes = extract_components(alpha_img, excludes, merge_radius=merge_r, min_size=min_sz)
        cat_1x = slices_root / category / "1x"
        cat_4x = slices_root / category / "4x"
        cat_1x.mkdir(parents=True, exist_ok=True)
        cat_4x.mkdir(parents=True, exist_ok=True)
        include_8x = category in {"ball", "portraits", "players/type_01"}
        cat_8x = slices_root / category / "8x"
        if include_8x:
            cat_8x.mkdir(parents=True, exist_ok=True)

        stem = category.replace("/", "_")
        for idx, box in enumerate(boxes):
            crop = alpha_img.crop(box)
            fname = f"{stem}_{idx:03d}.png"
            crop.save(cat_1x / fname)
            scale_nearest(crop, 4).save(cat_4x / fname)
            files = {
                "1x": f"{category}/1x/{fname}",
                "4x": f"{category}/4x/{fname}",
            }
            if include_8x:
                scale_nearest(crop, 8).save(cat_8x / fname)
                files["8x"] = f"{category}/8x/{fname}"
            slice_manifest.append(
                {
                    "sheet": sheet_path.name,
                    "category": category,
                    "index": idx,
                    "bbox_1x": list(box),
                    "width_1x": crop.width,
                    "height_1x": crop.height,
                    "key_rgb": list(key_rgb),
                    "files": files,
                }
            )

    (slices_root / "slices_manifest.json").write_text(
        json.dumps({"count": len(slice_manifest), "slices": slice_manifest}, indent=2) + "\n",
        encoding="utf-8",
    )
    summary["sliced_cutouts"] = len(slice_manifest)

    # 4. 1920x1080 layered Resolve plates (authentic originals only)
    plates_dir = out / "04_resolve_1080p_plates"
    plates_dir.mkdir(parents=True, exist_ok=True)
    plate_names: list[str] = []
    for spec in HERO_PLATES:
        key = str(spec["sheet_key"])
        matched_img = next(
            (img for name, img in sheet_images_alpha.items() if key in name),
            None,
        )
        if matched_img is None:
            continue
        x0, y0, x1, y1 = spec["bbox"]  # type: ignore[misc]
        x1 = min(x1, matched_img.width)
        y1 = min(y1, matched_img.height)
        if x1 <= x0 or y1 <= y0:
            continue
        cutout = matched_img.crop((x0, y0, x1, y1))
        plate = place_cutout_on_plate(
            cutout,
            plate_size,
            anchor=str(spec["anchor"]),
            scale=spec.get("scale"),  # type: ignore[arg-type]
            max_fraction=float(spec.get("max_fraction", 0.88)),
            margin_bottom=int(spec.get("margin_bottom", 120)),
        )
        out_name = str(spec["filename"])
        plate.save(plates_dir / out_name)
        plate_names.append(out_name)
    summary["plates_1080p"] = plate_names

    # 5. Structured engine game data JSON
    data_files = export_game_data_json(out / "05_game_data_json")
    summary["game_data_files"] = [str(p.name) for p in data_files]
    return summary


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Export authentic CT2 tiles, cutouts, and 1080p Resolve Look-Dev plates outside Git."
    )
    parser.add_argument(
        "--rom",
        type=Path,
        default=REPO_ROOT.parent / "Captain-Majid-analysis" / "Japanese-base-md5-77012436.nes",
        help="Optional local iNES ROM path outside Git.",
    )
    parser.add_argument(
        "--sprites-dir",
        type=Path,
        default=REPO_ROOT / "Sprites",
        help="Directory containing local CT2 sprite sheet PNGs.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        required=True,
        help="Destination directory STRICTLY outside the Git repository.",
    )
    parser.add_argument(
        "--scales",
        type=str,
        default="1,4,8",
        help="Comma-separated integer scales for full sheets (default: 1,4,8).",
    )
    parser.add_argument("--plate-width", type=int, default=1920)
    parser.add_argument("--plate-height", type=int, default=1080)
    args = parser.parse_args(argv)

    try:
        scales = tuple(int(s.strip()) for s in args.scales.split(",") if s.strip())
        if not scales or any(s < 1 for s in scales):
            raise ValueError("scales must be positive integers")
        summary = export_resolve_lookdev_kit(
            sprites_dir=args.sprites_dir,
            output_dir=args.output,
            rom_path=args.rom,
            scales=scales,
            plate_size=(args.plate_width, args.plate_height),
        )
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
