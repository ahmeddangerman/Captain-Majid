#!/usr/bin/env python3
"""Phase 0 HD-2D Look-Dev Toybox ("The Toybox" — Director's Control Deck).

Strictly additive look-development playground driving ``captain-hd2d-toybox``:
  - Camera tilt, FOV, height, zoom
  - True depth-based optical DoF (focal distance, aperture blur, near/far falloff)
  - Grounded directional shadows (azimuth, elevation, softness, opacity)
  - Weather lighting mood (clear_day, golden_sunset, night_floodlight, rain_derby)
  - DaVinci Resolve 3D .cube LUT loader + blend intensity
  - Sprite tier switching (1x / 2x / Hybrid) + external PNG folder hot-reload
  - Reactive particles (turf dust, kick sparks, rain) + Cut-in overlay toggle
  - Instant Look A / Look B / Classic Original / Split Wipe reveal
  - External JSON Look presets saved strictly outside the Git repository
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
from typing import Any, Callable, Sequence

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_mod_validator as validator  # noqa: E402

LOOK_SCHEMA = "captain.hd2d.toybox_look.v1"
DEFAULT_SANDBOX_PACK_DIR = REPO_ROOT.parent / "Captain-Majid-analysis" / "hd2d_sandbox_packs"

MOOD_STARTERS: dict[str, dict[str, Any]] = {
    "clear_day": {
        "look_name": "mood_clear_day",
        "weather_mood": "clear_day",
        "sun_azimuth_deg": 38.0,
        "sun_elevation_deg": 48.0,
        "shadow_softness": 0.35,
        "shadow_opacity": 0.56,
        "floodlight_intensity": 0.25,
        "rim_light_strength": 0.38,
        "ambient_r": 0.98,
        "ambient_g": 1.00,
        "ambient_b": 1.02,
        "bloom_threshold": 0.72,
        "bloom_intensity": 0.30,
        "contrast": 1.05,
        "saturation": 1.08,
        "warmth": 0.03,
        "rain_density": 0.0,
    },
    "golden_sunset": {
        "look_name": "mood_golden_sunset",
        "weather_mood": "golden_sunset",
        "sun_azimuth_deg": -62.0,
        "sun_elevation_deg": 22.0,
        "shadow_softness": 0.52,
        "shadow_opacity": 0.68,
        "floodlight_intensity": 0.55,
        "rim_light_strength": 0.88,
        "ambient_r": 1.08,
        "ambient_g": 0.88,
        "ambient_b": 0.72,
        "bloom_threshold": 0.68,
        "bloom_intensity": 0.54,
        "contrast": 1.08,
        "saturation": 1.14,
        "warmth": 0.34,
        "rain_density": 0.0,
    },
    "night_floodlight": {
        "look_name": "mood_night_floodlight",
        "weather_mood": "night_floodlight",
        "sun_azimuth_deg": 0.0,
        "sun_elevation_deg": 62.0,
        "shadow_softness": 0.45,
        "shadow_opacity": 0.72,
        "floodlight_intensity": 1.35,
        "rim_light_strength": 1.05,
        "ambient_r": 0.62,
        "ambient_g": 0.74,
        "ambient_b": 0.96,
        "bloom_threshold": 0.62,
        "bloom_intensity": 0.76,
        "contrast": 1.14,
        "saturation": 1.04,
        "warmth": -0.18,
        "rain_density": 0.0,
    },
    "rain_derby": {
        "look_name": "mood_rain_derby",
        "weather_mood": "rain_derby",
        "sun_azimuth_deg": 20.0,
        "sun_elevation_deg": 50.0,
        "shadow_softness": 0.70,
        "shadow_opacity": 0.44,
        "floodlight_intensity": 1.10,
        "rim_light_strength": 0.80,
        "ambient_r": 0.64,
        "ambient_g": 0.76,
        "ambient_b": 0.88,
        "bloom_threshold": 0.64,
        "bloom_intensity": 0.62,
        "contrast": 1.10,
        "saturation": 0.90,
        "warmth": -0.12,
        "rain_density": 0.78,
    },
}


def make_default_look() -> dict[str, Any]:
    return {
        "schema": LOOK_SCHEMA,
        "format_version": 1,
        "look_name": "sandbox_look",
        "tilt_deg": 24.0,
        "fov_deg": 42.0,
        "camera_height": 1.25,
        "zoom": 1.0,
        "dof_enabled": True,
        "focal_distance": 0.52,
        "aperture_blur": 0.42,
        "near_falloff": 0.22,
        "far_falloff": 0.24,
        "shadows_enabled": True,
        "sun_azimuth_deg": 38.0,
        "sun_elevation_deg": 42.0,
        "shadow_softness": 0.35,
        "shadow_opacity": 0.58,
        "weather_mood": "clear_day",
        "floodlight_intensity": 0.35,
        "rim_light_strength": 0.45,
        "ambient_r": 0.96,
        "ambient_g": 0.98,
        "ambient_b": 1.00,
        "bloom_threshold": 0.72,
        "bloom_intensity": 0.32,
        "contrast": 1.05,
        "saturation": 1.08,
        "warmth": 0.02,
        "lut_cube_path": "",
        "lut_intensity": 0.85,
        "texture_tier": "classic_1x",
        "sprite_folder_override": "",
        "turf_dust_rate": 0.55,
        "kick_spark_intensity": 0.65,
        "rain_density": 0.0,
        "show_cutin_overlay": False,
        "show_pixel_grid": False,
    }


def _is_within(path: Path, parent: Path) -> bool:
    p = os.path.normcase(os.path.abspath(path))
    q = os.path.normcase(os.path.abspath(parent))
    return p == q or p.startswith(q.rstrip("\\/") + os.sep)


def check_safe_sandbox_output_path(path: Path, *, repo_root: Path = REPO_ROOT) -> Path:
    resolved = Path(os.path.abspath(path))
    for root in {Path(os.path.abspath(repo_root)), Path(os.path.realpath(repo_root))}:
        if _is_within(resolved, root) or _is_within(Path(os.path.realpath(resolved)), root):
            raise ValueError(f"Refusing to write Toybox preset inside Git repo: {resolved}")
    if validator.has_link_component(resolved):
        raise ValueError(f"Toybox output traverses symlink/reparse point: {resolved}")
    return resolved


def save_look_json_outside_repo(path: Path, look: dict[str, Any], *, repo_root: Path = REPO_ROOT) -> Path:
    target = check_safe_sandbox_output_path(path, repo_root=repo_root)
    payload = dict(make_default_look())
    payload.update(look)
    payload["schema"] = LOOK_SCHEMA
    payload["format_version"] = 1
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp, target)
    return target


def load_look_json(path: Path) -> dict[str, Any]:
    raw = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(raw, dict) or raw.get("schema") != LOOK_SCHEMA:
        raise ValueError("Invalid HD-2D Toybox look JSON schema")
    merged = make_default_look()
    merged.update(raw)
    return merged


def _xml_escape(text: str) -> str:
    return (
        text.replace("&", "&amp;")
        .replace("<", "&lt;")
        .replace(">", "&gt;")
        .replace('"', "&quot;")
    )


def look_to_asc_cdl(look: dict[str, Any]) -> dict[str, Any]:
    """Convert Toybox color-grade controls into an ASC-CDL dictionary."""
    contrast = max(0.0, float(look.get("contrast", 1.0)))
    saturation = max(0.0, float(look.get("saturation", 1.0)))
    warmth = float(look.get("warmth", 0.0))
    amb_r = max(0.0, float(look.get("ambient_r", 1.0)))
    amb_g = max(0.0, float(look.get("ambient_g", 1.0)))
    amb_b = max(0.0, float(look.get("ambient_b", 1.0)))

    slope = [contrast * amb_r, contrast * amb_g, contrast * amb_b]
    base_off = 0.5 * (1.0 - contrast)
    offset = [
        base_off + warmth * 0.08,
        base_off + warmth * 0.02,
        base_off - warmth * 0.08,
    ]
    power = [1.0, 1.0, 1.0]
    look_id = str(look.get("look_name") or "sandbox_look").strip()[:64] or "sandbox_look"
    return {
        "id": look_id,
        "slope": [round(v, 6) for v in slope],
        "offset": [round(v, 6) for v in offset],
        "power": power,
        "saturation": round(saturation, 6),
    }


def format_asc_cdl_xml(cdl: dict[str, Any], *, description: str = "") -> str:
    """Format an ASC-CDL dictionary as standard DaVinci Resolve .cdl XML (v1.01)."""
    cid = _xml_escape(str(cdl.get("id", "sandbox_look")))
    slope = " ".join(f"{float(v):.6f}" for v in cdl.get("slope", (1.0, 1.0, 1.0)))
    offset = " ".join(f"{float(v):.6f}" for v in cdl.get("offset", (0.0, 0.0, 0.0)))
    power = " ".join(f"{float(v):.6f}" for v in cdl.get("power", (1.0, 1.0, 1.0)))
    sat = f"{float(cdl.get('saturation', 1.0)):.6f}"
    desc_line = f"            <Description>{_xml_escape(description)}</Description>\n" if description else ""
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<ColorDecisionList xmlns="urn:ASC:CDL:v1.01">\n'
        "    <ColorDecision>\n"
        f'        <ColorCorrection id="{cid}">\n'
        f"{desc_line}"
        "            <SOPNode>\n"
        f"                <Slope>{slope}</Slope>\n"
        f"                <Offset>{offset}</Offset>\n"
        f"                <Power>{power}</Power>\n"
        "            </SOPNode>\n"
        "            <SatNode>\n"
        f"                <Saturation>{sat}</Saturation>\n"
        "            </SatNode>\n"
        "        </ColorCorrection>\n"
        "    </ColorDecision>\n"
        "</ColorDecisionList>\n"
    )


def save_cdl_outside_repo(path: Path, look: dict[str, Any], *, repo_root: Path = REPO_ROOT) -> Path:
    """Export DaVinci Resolve ASC-CDL (.cdl XML) strictly outside the Git repository."""
    target = check_safe_sandbox_output_path(path, repo_root=repo_root)
    cdl = look_to_asc_cdl(look)
    xml_text = format_asc_cdl_xml(cdl, description=f"Captain Tsubasa II HD-2D Toybox ({cdl['id']})")
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(xml_text, encoding="utf-8", newline="\n")
    os.replace(tmp, target)
    return target


def format_cube_lut_text(look: dict[str, Any], *, size: int = 17) -> str:
    """Bake Toybox ambient/contrast/saturation/warmth into a DaVinci Resolve 3D .cube LUT."""
    sz = max(2, min(33, int(size)))
    title = str(look.get("look_name") or "sandbox_look").replace('"', "'")
    contrast = float(look.get("contrast", 1.0))
    saturation = float(look.get("saturation", 1.0))
    warmth = float(look.get("warmth", 0.0))
    amb_r = float(look.get("ambient_r", 1.0))
    amb_g = float(look.get("ambient_g", 1.0))
    amb_b = float(look.get("ambient_b", 1.0))

    lines = [
        f'TITLE "{title}"',
        f"LUT_3D_SIZE {sz}",
        "DOMAIN_MIN 0.0 0.0 0.0",
        "DOMAIN_MAX 1.0 1.0 1.0",
    ]
    denom = float(sz - 1)
    for bi in range(sz):
        b0 = bi / denom
        for gi in range(sz):
            g0 = gi / denom
            for ri in range(sz):
                r0 = ri / denom
                r = (r0 * amb_r - 0.5) * contrast + 0.5
                g = (g0 * amb_g - 0.5) * contrast + 0.5
                b = (b0 * amb_b - 0.5) * contrast + 0.5
                lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
                r = min(1.0, max(0.0, lum + (r - lum) * saturation + warmth * 0.08))
                g = min(1.0, max(0.0, lum + (g - lum) * saturation + warmth * 0.02))
                b = min(1.0, max(0.0, lum + (b - lum) * saturation - warmth * 0.08))
                lines.append(f"{r:.6f} {g:.6f} {b:.6f}")
    return "\n".join(lines) + "\n"


def save_cube_lut_outside_repo(
    path: Path, look: dict[str, Any], *, size: int = 17, repo_root: Path = REPO_ROOT
) -> Path:
    """Export a DaVinci Resolve 3D .cube LUT strictly outside the Git repository."""
    target = check_safe_sandbox_output_path(path, repo_root=repo_root)
    cube_text = format_cube_lut_text(look, size=size)
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(cube_text, encoding="utf-8", newline="\n")
    os.replace(tmp, target)
    return target


def compute_hot_reload_signature(sprite_folder: str, lut_paths: Sequence[str] = ()) -> tuple[Any, ...]:
    """Return a deterministic mtime/size snapshot for active PNG sprite folder and .cube LUT files."""
    sprite_entries: list[tuple[str, int, int]] = []
    if sprite_folder:
        sdir = Path(sprite_folder)
        try:
            if sdir.is_dir():
                for item in sorted(sdir.iterdir(), key=lambda p: p.name.lower()):
                    if item.is_file() and item.suffix.lower() == ".png":
                        st = item.stat()
                        sprite_entries.append((item.name, int(st.st_mtime_ns), int(st.st_size)))
        except OSError:
            pass

    lut_entries: list[tuple[str, int, int]] = []
    for lp in lut_paths:
        if not lp:
            continue
        p = Path(lp)
        try:
            if p.is_file():
                st = p.stat()
                lut_entries.append((str(p), int(st.st_mtime_ns), int(st.st_size)))
        except OSError:
            pass

    return (tuple(sprite_entries), tuple(lut_entries))


def find_toybox_binary(build_dir: Path | None = None) -> Path | None:
    exe_name = "captain-hd2d-toybox.exe" if os.name == "nt" else "captain-hd2d-toybox"
    candidates: list[Path] = []
    if build_dir is not None:
        candidates.append(Path(build_dir) / exe_name)
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR", "")
    if env_dir:
        candidates.append(Path(env_dir) / exe_name)
    candidates.extend([
        REPO_ROOT / "build" / "task013-msvc-final" / exe_name,
        REPO_ROOT / "build" / "task013-debug-final" / exe_name,
        REPO_ROOT / "build" / exe_name,
        Path(__file__).resolve().parent / exe_name,
    ])
    for cand in candidates:
        if cand.is_file() and not validator.is_link(cand):
            return cand.resolve()
    return None


def _decode_png_rgba(path: Path) -> tuple[int, int, bytes] | None:
    """Decode a small sprite PNG (<=256x256) to packed RGBA8888 using PIL or QImage."""
    try:
        from PIL import Image  # type: ignore[import-not-found]
    except ImportError:
        Image = None

    if Image is not None:
        try:
            with Image.open(path) as im:
                rgba = im.convert("RGBA")
                w, h = rgba.size
                if 0 < w <= 256 and 0 < h <= 256:
                    return w, h, rgba.tobytes()
        except Exception:
            return None
        return None

    try:
        from PySide6.QtGui import QImage  # type: ignore[import-not-found]
    except Exception:
        return None

    qimg = QImage(str(path))
    if qimg.isNull():
        return None
    w = qimg.width()
    h = qimg.height()
    if w <= 0 or h <= 0 or w > 256 or h > 256:
        return None
    rgba_img = qimg.convertToFormat(QImage.Format.Format_RGBA8888)
    bpl = rgba_img.bytesPerLine()
    raw = bytes(rgba_img.constBits())
    row_bytes = w * 4
    if bpl == row_bytes:
        return w, h, raw[: row_bytes * h]
    packed = bytearray(row_bytes * h)
    for y in range(h):
        src_off = y * bpl
        dst_off = y * row_bytes
        packed[dst_off : dst_off + row_bytes] = raw[src_off : src_off + row_bytes]
    return w, h, bytes(packed)


def _write_rgb24_bmp(path: Path, width: int, height: int) -> None:
    """Write an uncompressed 24-bit BMP placeholder frame using stdlib only."""
    w = max(1, int(width))
    h = max(1, int(height))
    row_stride = (w * 3 + 3) & ~3
    pixel_size = row_stride * h
    file_size = 54 + pixel_size

    buf = bytearray(pixel_size)
    sky_start_from_bottom = h - (h // 3)
    cx = w // 2
    # Bottom-up BGR rows: pitch green (34, 118, 48), top-third sky blue (40, 88, 168), white center line.
    for row_idx in range(h):
        row_off = row_idx * row_stride
        is_sky = row_idx >= sky_start_from_bottom
        bgr = (168, 88, 40) if is_sky else (48, 118, 34)
        for x in range(w):
            px = row_off + x * 3
            if not is_sky and abs(x - cx) <= 1:
                buf[px : px + 3] = b"\xf0\xf0\xf0"
            else:
                buf[px] = bgr[0]
                buf[px + 1] = bgr[1]
                buf[px + 2] = bgr[2]

    file_header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
    info_header = struct.pack("<IIIHHIIIIII", 40, w, h, 1, 24, 0, pixel_size, 2835, 2835, 0, 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(file_header + info_header + bytes(buf))


def scan_sprite_folder_overrides(folder: Path, scratch_dir: Path) -> list[tuple[int, int, int, Path]]:
    """Decode optional striker/defender/ball PNG overrides into raw RGBA scratch files for C++."""
    if not folder.is_dir():
        return []
    slot_candidates: list[tuple[int, tuple[str, ...]]] = [
        (0, ("striker.png", "player.png", "tsubasa.png")),
        (1, ("defender.png", "keeper.png", "opponent.png")),
        (2, ("ball.png",)),
    ]
    pngs = sorted(p for p in folder.iterdir() if p.is_file() and p.suffix.lower() == ".png")
    assigned: dict[int, Path] = {}
    used: set[Path] = set()
    for slot, names in slot_candidates:
        match = next((folder / n for n in names if (folder / n).is_file()), None)
        if match is not None and match not in used:
            assigned[slot] = match
            used.add(match)
    for slot, _names in slot_candidates:
        if slot in assigned:
            continue
        match = next((p for p in pngs if p not in used), None)
        if match is not None:
            assigned[slot] = match
            used.add(match)

    out: list[tuple[int, int, int, Path]] = []
    for slot, _names in slot_candidates:
        match = assigned.get(slot)
        if match is None:
            continue
        decoded = _decode_png_rgba(match)
        if decoded is None:
            continue
        w, h, raw_bytes = decoded
        raw_path = scratch_dir / f"sprite_slot_{slot}.rgba"
        raw_path.write_bytes(raw_bytes)
        out.append((slot, w, h, raw_path))
    return out


def render_toybox_bmp(
    toybox_exe: Path | None,
    look_a: dict[str, Any],
    look_b: dict[str, Any],
    *,
    compare_mode: str = "slot_a",
    split_ratio: float = 0.5,
    frame_num: int = 1,
    width: int = 640,
    height: int = 360,
    bursts: Sequence[str] = (),
    lut_override: str = "",
    sprite_folder: str = "",
    out_bmp: Path,
) -> dict[str, Any]:
    with tempfile.TemporaryDirectory(prefix="captain_toybox_run_") as tmp:
        tdir = Path(tmp)
        path_a = tdir / "look_a.json"
        path_b = tdir / "look_b.json"
        path_a.write_text(json.dumps(look_a), encoding="utf-8")
        path_b.write_text(json.dumps(look_b), encoding="utf-8")

        if toybox_exe is not None and toybox_exe.is_file():
            cmd = [
                str(toybox_exe),
                "--render-bmp",
                str(out_bmp),
                "--look",
                str(path_a),
                "--look-b",
                str(path_b),
                "--compare",
                compare_mode,
                "--split-ratio",
                f"{split_ratio:.4f}",
                "--frame",
                str(max(1, int(frame_num))),
                "--width",
                str(int(width)),
                "--height",
                str(int(height)),
            ]
            eff_lut = lut_override or str(look_a.get("lut_cube_path") or "")
            if eff_lut and Path(eff_lut).is_file():
                cmd.extend(["--lut", eff_lut])
            for b in bursts:
                cmd.extend(["--trigger-burst", b])
            if sprite_folder:
                for slot, sw, sh, raw_p in scan_sprite_folder_overrides(Path(sprite_folder), tdir):
                    cmd.extend(["--sprite-rgba", str(slot), str(sw), str(sh), str(raw_p)])
            startupinfo = None
            if os.name == "nt":
                startupinfo = subprocess.STARTUPINFO()
                startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startupinfo.wShowWindow = 0
            proc = subprocess.run(
                cmd,
                cwd=str(REPO_ROOT),
                startupinfo=startupinfo,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=30,
            )
            if proc.returncode != 0:
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox failed")
            return json.loads(proc.stdout.strip().splitlines()[-1])

        # Pure-Python stdlib fallback frame when running offline without compiled binary.
        _write_rgb24_bmp(out_bmp, int(width), int(height))
        return {"ok": True, "width": int(width), "height": int(height), "fallback": True}


def push_look_to_live_host_rpc(look: dict[str, Any], *, port: int = 47820) -> dict[str, Any]:
    """Push compatible Look-Dev fields to a running Enhanced/Rebirth host over localhost JSON-RPC."""
    params = {
        "hd2d_camera": {
            "pitch_tilt_deg": float(look.get("tilt_deg", 24.0)),
            "fov_deg": float(look.get("fov_deg", 42.0)),
            "camera_height": float(look.get("camera_height", 1.25)),
            "dof_focal_distance": float(look.get("focal_distance", 0.52)),
            "dof_strength": float(look.get("aperture_blur", 0.42)) if look.get("dof_enabled", True) else 0.0,
            "ground_shadow_opacity": float(look.get("shadow_opacity", 0.58)) if look.get("shadows_enabled", True) else 0.0,
            "shadow_softness": float(look.get("shadow_softness", 0.35)),
            "ambient_contrast": float(look.get("contrast", 1.05)),
        },
        "dof_bloom": {
            "focal_y": float(look.get("focal_distance", 0.52)),
            "focal_band": float(look.get("far_falloff", 0.24)),
            "bloom_threshold": float(look.get("bloom_threshold", 0.72)),
            "bloom_knee": float(look.get("bloom_intensity", 0.32)),
        },
        "color_grade": {
            "contrast": float(look.get("contrast", 1.05)),
            "saturation": float(look.get("saturation", 1.08)),
            "vignette": 0.18,
            "shadow_tint_r": float(look.get("ambient_r", 0.96)) * 0.12,
            "shadow_tint_g": float(look.get("ambient_g", 0.98)) * 0.12,
            "shadow_tint_b": float(look.get("ambient_b", 1.00)) * 0.14,
        },
        "name": str(look.get("look_name", "toybox_live"))[:47] or "toybox_live",
    }
    req = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "apply_hd2d_look_bundle", "params": params}) + "\n"
    try:
        with socket.create_connection(("127.0.0.1", int(port)), timeout=1.5) as sock:
            sock.sendall(req.encode("utf-8"))
            raw = sock.recv(65536).decode("utf-8", errors="replace").strip()
        resp = json.loads(raw) if raw else {}
        if "error" in resp:
            return {"ok": False, "error": resp["error"]}
        return {"ok": True, "response": resp}
    except Exception as exc:
        return {"ok": False, "error": str(exc)}


def launch_toybox_ui(build_dir: Path | None = None, parent_widget: Any | None = None) -> Any:
    """Create and show the interactive PySide6 HD-2D Look-Dev Toybox window."""
    from PySide6.QtCore import QEvent, QRectF, QSize, Qt, QTimer  # type: ignore[import-not-found]
    from PySide6.QtGui import QColor, QPainter, QPen, QPixmap  # type: ignore[import-not-found]
    from PySide6.QtWidgets import (  # type: ignore[import-not-found]
        QCheckBox,
        QComboBox,
        QDoubleSpinBox,
        QFileDialog,
        QFormLayout,
        QGroupBox,
        QHBoxLayout,
        QLabel,
        QMainWindow,
        QPushButton,
        QScrollArea,
        QSlider,
        QVBoxLayout,
        QWidget,
    )

    class ToyboxPreviewLabel(QLabel):
        """Interactive preview viewport supporting Split-Wipe drag, hairline overlay, and double-click reset."""

        def __init__(self, owner: "Hd2dLookDevToyboxWindow", parent: QWidget | None = None) -> None:
            super().__init__("Rendering sandbox...", parent)
            self._owner = owner
            self._dragging_split = False
            self.setAlignment(Qt.AlignmentFlag.AlignCenter)
            self.setMinimumSize(640, 360)
            self.setStyleSheet("background-color: #12151c; border: 1px solid #2b3344;")
            self.setMouseTracking(True)

        def image_rect(self) -> QRectF:
            pm = self.pixmap()
            if pm is None or pm.isNull():
                return QRectF(0.0, 0.0, float(max(1, self.width())), float(max(1, self.height())))
            pw = float(pm.width())
            ph = float(pm.height())
            x = max(0.0, (float(self.width()) - pw) * 0.5)
            y = max(0.0, (float(self.height()) - ph) * 0.5)
            return QRectF(x, y, max(1.0, pw), max(1.0, ph))

        def _ratio_from_pos_x(self, pos_x: float) -> float:
            rect = self.image_rect()
            ratio = (pos_x - rect.left()) / max(1.0, rect.width())
            return max(0.0, min(1.0, ratio))

        def mousePressEvent(self, event: Any) -> None:  # noqa: N802
            if event.button() == Qt.MouseButton.LeftButton and self._owner.compare_mode == "split_wipe":
                self._dragging_split = True
                self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=True)
                event.accept()
                return
            super().mousePressEvent(event)

        def mouseMoveEvent(self, event: Any) -> None:  # noqa: N802
            if self._owner.compare_mode == "split_wipe":
                self.setCursor(Qt.CursorShape.SplitHCursor)
                if self._dragging_split and (event.buttons() & Qt.MouseButton.LeftButton):
                    self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=True)
                    event.accept()
                    return
            else:
                self.setCursor(Qt.CursorShape.ArrowCursor)
            super().mouseMoveEvent(event)

        def mouseReleaseEvent(self, event: Any) -> None:  # noqa: N802
            if event.button() == Qt.MouseButton.LeftButton and self._dragging_split:
                self._dragging_split = False
                self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=True)
                event.accept()
                return
            super().mouseReleaseEvent(event)

        def mouseDoubleClickEvent(self, event: Any) -> None:  # noqa: N802
            if event.button() == Qt.MouseButton.LeftButton:
                self._dragging_split = False
                self._owner.reset_viewport()
                event.accept()
                return
            super().mouseDoubleClickEvent(event)

        def paintEvent(self, event: Any) -> None:  # noqa: N802
            super().paintEvent(event)
            if self._owner.compare_mode != "split_wipe":
                return
            pm = self.pixmap()
            if pm is None or pm.isNull():
                return
            rect = self.image_rect()
            split_x = rect.left() + self._owner.split_ratio * rect.width()
            painter = QPainter(self)
            painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
            painter.setPen(QPen(QColor(12, 16, 24, 210), 3.0))
            painter.drawLine(int(round(split_x)), int(round(rect.top())), int(round(split_x)), int(round(rect.bottom())))
            painter.setPen(QPen(QColor(120, 230, 255, 245), 1.5))
            painter.drawLine(int(round(split_x)), int(round(rect.top())), int(round(split_x)), int(round(rect.bottom())))

            mid_y = rect.top() + rect.height() * 0.5
            handle = QRectF(split_x - 10.0, mid_y - 16.0, 20.0, 32.0)
            painter.setBrush(QColor(18, 24, 36, 220))
            painter.setPen(QPen(QColor(120, 230, 255, 240), 1.5))
            painter.drawRoundedRect(handle, 5.0, 5.0)
            painter.setPen(QPen(QColor(240, 248, 255, 230), 1.2))
            for dx in (-3, 0, 3):
                painter.drawLine(int(round(split_x + dx)), int(round(mid_y - 8)), int(round(split_x + dx)), int(round(mid_y + 8)))

            if rect.width() >= 220.0:
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(QColor(14, 18, 26, 175))
                painter.drawRoundedRect(QRectF(rect.left() + 8.0, rect.top() + 8.0, 74.0, 20.0), 4.0, 4.0)
                painter.drawRoundedRect(QRectF(rect.right() - 78.0, rect.top() + 8.0, 70.0, 20.0), 4.0, 4.0)
                painter.setPen(QColor(235, 242, 255, 235))
                painter.drawText(QRectF(rect.left() + 8.0, rect.top() + 8.0, 74.0, 20.0), Qt.AlignmentFlag.AlignCenter, "CLASSIC")
                painter.drawText(QRectF(rect.right() - 78.0, rect.top() + 8.0, 70.0, 20.0), Qt.AlignmentFlag.AlignCenter, "HD-2D")
            painter.end()

    class Hd2dLookDevToyboxWindow(QMainWindow):
        def __init__(self, bdir: Path | None = None, parent: QWidget | None = None) -> None:
            super().__init__(parent)
            self.setWindowTitle("Captain Tsubasa II — HD-2D Look-Dev Toybox (Phase 0.5)")
            self.resize(1320, 780)
            self.toybox_exe = find_toybox_binary(bdir)
            self.look_a = make_default_look()
            self.look_b = make_default_look()
            self.look_b.update(MOOD_STARTERS["golden_sunset"])
            self.compare_mode = "split_wipe"
            self.split_ratio = 0.50
            self.zoom_mode = "Fit"
            self.frame_num = 1
            self.pending_bursts: list[str] = []
            self.hot_reload_count = 0
            self._tmp_dir = tempfile.TemporaryDirectory(prefix="captain_toybox_ui_")
            self._preview_bmp = Path(self._tmp_dir.name) / "preview.bmp"
            self._last_pixmap: QPixmap | None = None
            self._updating_controls = False

            central = QWidget(self)
            self.setCentralWidget(central)
            root_layout = QHBoxLayout(central)

            # Left: Live Viewport + Comparison / Zoom Bar
            left_col = QVBoxLayout()
            compare_bar = QHBoxLayout()
            self.compare_combo = QComboBox()
            self.compare_combo.addItems(["split_wipe", "slot_a", "slot_b", "classic_original"])
            self.compare_combo.currentTextChanged.connect(self._on_compare_changed)

            self.split_slider = QSlider(Qt.Orientation.Horizontal)
            self.split_slider.setRange(0, 100)
            self.split_slider.setValue(50)
            self.split_slider.valueChanged.connect(self._on_split_changed)

            self.zoom_combo = QComboBox()
            self.zoom_combo.addItems(["Fit", "1x", "2x"])
            self.zoom_combo.currentTextChanged.connect(self.set_zoom_mode)

            self.copy_a_to_b_btn = QPushButton("Copy A -> B")
            self.copy_a_to_b_btn.clicked.connect(self.copy_a_to_b)
            self.play_anim_chk = QCheckBox("Animate")
            self.play_anim_chk.toggled.connect(self._on_animate_toggled)

            compare_bar.addWidget(QLabel("View:"))
            compare_bar.addWidget(self.compare_combo)
            compare_bar.addWidget(QLabel("Split Wipe:"))
            compare_bar.addWidget(self.split_slider, 1)
            compare_bar.addWidget(QLabel("Zoom:"))
            compare_bar.addWidget(self.zoom_combo)
            compare_bar.addWidget(self.copy_a_to_b_btn)
            compare_bar.addWidget(self.play_anim_chk)
            left_col.addLayout(compare_bar)

            self.preview_label = ToyboxPreviewLabel(self)
            self.preview_scroll = QScrollArea()
            self.preview_scroll.setWidgetResizable(False)
            self.preview_scroll.setAlignment(Qt.AlignmentFlag.AlignCenter)
            self.preview_scroll.setStyleSheet("background-color: #12151c; border: 1px solid #2b3344;")
            self.preview_scroll.setMinimumSize(640, 360)
            self.preview_scroll.setWidget(self.preview_label)
            self.preview_scroll.viewport().installEventFilter(self)
            left_col.addWidget(self.preview_scroll, 1)

            self.status_label = QLabel(
                f"Backend: {self.toybox_exe.name if self.toybox_exe else 'Python fallback'} | Drag preview to wipe, double-click to reset"
            )
            left_col.addWidget(self.status_label)
            root_layout.addLayout(left_col, 3)

            # Right: Director Control Deck
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            deck_widget = QWidget()
            deck_layout = QVBoxLayout(deck_widget)
            self._spin_controls: dict[str, QDoubleSpinBox] = {}
            self._check_controls: dict[str, QCheckBox] = {}

            def add_spin(form: QFormLayout, key: str, label: str, lo: float, hi: float, step: float) -> QDoubleSpinBox:
                sp = QDoubleSpinBox()
                sp.setRange(lo, hi)
                sp.setSingleStep(step)
                sp.setDecimals(2)
                sp.setValue(float(self.look_a[key]))
                sp.valueChanged.connect(lambda val, k=key: self._set_field(k, float(val)))
                self._spin_controls[key] = sp
                form.addRow(label, sp)
                return sp

            def add_chk(form: QFormLayout, key: str, label: str) -> QCheckBox:
                cb = QCheckBox(label)
                cb.setChecked(bool(self.look_a[key]))
                cb.toggled.connect(lambda val, k=key: self._set_field(k, bool(val)))
                self._check_controls[key] = cb
                form.addRow(cb)
                return cb

            cam_grp = QGroupBox("Camera")
            cam_form = QFormLayout(cam_grp)
            add_spin(cam_form, "tilt_deg", "Tilt (deg)", 0.0, 45.0, 1.0)
            add_spin(cam_form, "fov_deg", "FOV (deg)", 25.0, 75.0, 1.0)
            add_spin(cam_form, "camera_height", "Height", 0.5, 3.0, 0.05)
            add_spin(cam_form, "zoom", "Zoom", 0.5, 2.0, 0.05)
            deck_layout.addWidget(cam_grp)

            dof_grp = QGroupBox("Optical Depth of Field (DoF)")
            dof_form = QFormLayout(dof_grp)
            add_chk(dof_form, "dof_enabled", "Enable Optical DoF")
            add_spin(dof_form, "focal_distance", "Focal Distance", 0.0, 1.0, 0.02)
            add_spin(dof_form, "aperture_blur", "Aperture Blur", 0.0, 1.0, 0.02)
            add_spin(dof_form, "near_falloff", "Near Falloff", 0.02, 1.0, 0.02)
            add_spin(dof_form, "far_falloff", "Far Falloff", 0.02, 1.0, 0.02)
            deck_layout.addWidget(dof_grp)

            sh_grp = QGroupBox("Grounded Directional Shadows")
            sh_form = QFormLayout(sh_grp)
            add_chk(sh_form, "shadows_enabled", "Enable Shadows")
            add_spin(sh_form, "sun_azimuth_deg", "Sun Azimuth", -180.0, 180.0, 5.0)
            add_spin(sh_form, "sun_elevation_deg", "Sun Elevation", 10.0, 85.0, 2.0)
            add_spin(sh_form, "shadow_softness", "Shadow Softness", 0.0, 1.0, 0.05)
            add_spin(sh_form, "shadow_opacity", "Shadow Opacity", 0.0, 1.0, 0.05)
            deck_layout.addWidget(sh_grp)

            lit_grp = QGroupBox("Lighting, Weather Mood & Resolve .cube LUT")
            lit_form = QFormLayout(lit_grp)
            self.mood_combo = QComboBox()
            self.mood_combo.addItems(list(MOOD_STARTERS.keys()))
            self.mood_combo.currentTextChanged.connect(self.apply_mood_starter)
            lit_form.addRow("Mood Starter", self.mood_combo)
            add_spin(lit_form, "floodlight_intensity", "Floodlights", 0.0, 2.0, 0.05)
            add_spin(lit_form, "rim_light_strength", "Rim Highlight", 0.0, 2.0, 0.05)
            add_spin(lit_form, "bloom_intensity", "Bloom", 0.0, 2.0, 0.05)
            add_spin(lit_form, "contrast", "Contrast", 0.5, 1.8, 0.05)
            add_spin(lit_form, "saturation", "Saturation", 0.0, 2.0, 0.05)
            add_spin(lit_form, "warmth", "Warmth", -1.0, 1.0, 0.05)
            add_spin(lit_form, "lut_intensity", "Resolve LUT Blend", 0.0, 1.0, 0.05)
            lut_row = QHBoxLayout()
            self.load_lut_btn = QPushButton("Load .cube LUT...")
            self.load_lut_btn.clicked.connect(self._on_browse_lut)
            self.clear_lut_btn = QPushButton("Clear LUT")
            self.clear_lut_btn.clicked.connect(self.clear_lut)
            lut_row.addWidget(self.load_lut_btn)
            lut_row.addWidget(self.clear_lut_btn)
            lit_form.addRow(lut_row)
            deck_layout.addWidget(lit_grp)

            sp_grp = QGroupBox("Sprites (1x/2x/Hybrid), Particles & Cut-In")
            sp_form = QFormLayout(sp_grp)
            self.tier_combo = QComboBox()
            self.tier_combo.addItems(["classic_1x", "detailed_2x", "hybrid"])
            self.tier_combo.currentTextChanged.connect(lambda val: self._set_field("texture_tier", val))
            sp_form.addRow("Texture Tier", self.tier_combo)
            sprite_row = QHBoxLayout()
            self.hot_reload_btn = QPushButton("Hot-Reload Sprite Folder...")
            self.hot_reload_btn.clicked.connect(self._on_browse_sprites)
            self.auto_reload_chk = QCheckBox("Auto Hot-Reload")
            self.auto_reload_chk.toggled.connect(self._on_auto_reload_toggled)
            sprite_row.addWidget(self.hot_reload_btn)
            sprite_row.addWidget(self.auto_reload_chk)
            sp_form.addRow(sprite_row)
            add_chk(sp_form, "show_cutin_overlay", "Show Duel Cut-In Overlay")
            add_chk(sp_form, "show_pixel_grid", "Pixel-Grid Overlay")
            add_spin(sp_form, "rain_density", "Rain Density", 0.0, 1.0, 0.05)
            burst_row = QHBoxLayout()
            self.dust_btn = QPushButton("Kick Turf Dust")
            self.dust_btn.clicked.connect(lambda: self.trigger_burst("dust"))
            self.spark_btn = QPushButton("Shot Sparks")
            self.spark_btn.clicked.connect(lambda: self.trigger_burst("spark"))
            burst_row.addWidget(self.dust_btn)
            burst_row.addWidget(self.spark_btn)
            sp_form.addRow(burst_row)
            deck_layout.addWidget(sp_grp)

            io_row = QHBoxLayout()
            self.save_btn = QPushButton("Save Look JSON...")
            self.save_btn.clicked.connect(self._on_save_look)
            self.load_btn = QPushButton("Load Look JSON...")
            self.load_btn.clicked.connect(self._on_load_look)
            self.push_rpc_btn = QPushButton("Push to Live Game")
            self.push_rpc_btn.clicked.connect(self._on_push_rpc)
            io_row.addWidget(self.save_btn)
            io_row.addWidget(self.load_btn)
            io_row.addWidget(self.push_rpc_btn)
            deck_layout.addLayout(io_row)

            export_row = QHBoxLayout()
            self.export_cdl_btn = QPushButton("Export .cdl XML...")
            self.export_cdl_btn.clicked.connect(self._on_export_cdl)
            self.export_cube_btn = QPushButton("Export .cube LUT...")
            self.export_cube_btn.clicked.connect(self._on_export_cube)
            export_row.addWidget(self.export_cdl_btn)
            export_row.addWidget(self.export_cube_btn)
            deck_layout.addLayout(export_row)
            deck_layout.addStretch(1)

            scroll.setWidget(deck_widget)
            root_layout.addWidget(scroll, 2)

            self._anim_timer = QTimer(self)
            self._anim_timer.setInterval(80)
            self._anim_timer.timeout.connect(self._on_anim_tick)

            self._watch_timer = QTimer(self)
            self._watch_timer.setInterval(400)
            self._watch_timer.timeout.connect(self.poll_hot_reload)
            self._watch_signature = self._current_watch_signature()

            self.refresh_preview()

        def _active_look(self) -> dict[str, Any]:
            return self.look_b if self.compare_mode == "slot_b" else self.look_a

        def _current_watch_signature(self) -> tuple[Any, ...]:
            active = self._active_look()
            return compute_hot_reload_signature(
                str(active.get("sprite_folder_override") or ""),
                [
                    str(self.look_a.get("lut_cube_path") or ""),
                    str(self.look_b.get("lut_cube_path") or ""),
                ],
            )

        def _reset_watch_baseline(self) -> None:
            self._watch_signature = self._current_watch_signature()

        def set_auto_hot_reload(self, enabled: bool) -> None:
            self.auto_reload_chk.setChecked(bool(enabled))

        def _on_auto_reload_toggled(self, enabled: bool) -> None:
            self._reset_watch_baseline()
            if enabled:
                self._watch_timer.start()
                self.status_label.setText("Auto Hot-Reload active (watching Sprite PNGs & .cube LUT)")
            else:
                self._watch_timer.stop()
                self.status_label.setText("Auto Hot-Reload paused")

        def poll_hot_reload(self) -> bool:
            sig = self._current_watch_signature()
            if sig == self._watch_signature:
                return False
            self._watch_signature = sig
            self.hot_reload_count += 1
            self.refresh_preview()
            self.status_label.setText(f"Auto hot-reloaded external assets (#{self.hot_reload_count})")
            return True

        def _set_field(self, key: str, value: Any) -> None:
            if self._updating_controls:
                return
            self._active_look()[key] = value
            self.refresh_preview()

        def _sync_controls_from_look(self) -> None:
            self._updating_controls = True
            try:
                active = self._active_look()
                for key, sp in self._spin_controls.items():
                    if key in active:
                        sp.setValue(float(active[key]))
                for key, cb in self._check_controls.items():
                    if key in active:
                        cb.setChecked(bool(active[key]))
                self.mood_combo.setCurrentText(str(active.get("weather_mood", "clear_day")))
                self.tier_combo.setCurrentText(str(active.get("texture_tier", "classic_1x")))
            finally:
                self._updating_controls = False

        def apply_mood_starter(self, mood: str) -> None:
            if self._updating_controls or mood not in MOOD_STARTERS:
                return
            self._active_look().update(MOOD_STARTERS[mood])
            self._sync_controls_from_look()
            self.refresh_preview()

        def copy_a_to_b(self) -> None:
            self.look_b = dict(self.look_a)
            self._reset_watch_baseline()
            self.status_label.setText("Copied Look A -> Look B")
            self.refresh_preview()

        def _on_compare_changed(self, mode: str) -> None:
            self.compare_mode = mode
            self._sync_controls_from_look()
            self._reset_watch_baseline()
            self.refresh_preview()

        def set_split_ratio(self, ratio: float, *, refresh: bool = True) -> None:
            clamped = max(0.0, min(1.0, float(ratio)))
            self.split_ratio = clamped
            slider_val = int(round(clamped * 100.0))
            self.split_slider.blockSignals(True)
            self.split_slider.setValue(slider_val)
            self.split_slider.blockSignals(False)
            self.preview_label.update()
            if refresh and self.compare_mode == "split_wipe":
                self.refresh_preview()

        def _on_split_changed(self, val: int) -> None:
            self.split_ratio = float(val) / 100.0
            self.preview_label.update()
            if self.compare_mode == "split_wipe":
                self.refresh_preview()

        def set_zoom_mode(self, mode: str) -> None:
            if mode not in ("Fit", "1x", "2x"):
                return
            self.zoom_mode = mode
            if self.zoom_combo.currentText() != mode:
                self.zoom_combo.blockSignals(True)
                self.zoom_combo.setCurrentText(mode)
                self.zoom_combo.blockSignals(False)
            self._apply_preview_pixmap()

        def reset_viewport(self) -> None:
            self.set_zoom_mode("Fit")
            self.set_split_ratio(0.50, refresh=True)
            self.status_label.setText("Reset preview zoom (Fit) and Split Wipe (50%)")

        def _on_animate_toggled(self, enabled: bool) -> None:
            if enabled:
                self._anim_timer.start()
            else:
                self._anim_timer.stop()

        def _on_anim_tick(self) -> None:
            self.frame_num += 1
            self.refresh_preview()

        def trigger_burst(self, kind: str) -> None:
            self.pending_bursts.append(kind)
            self.frame_num += 1
            self.refresh_preview()

        def clear_lut(self) -> None:
            self._active_look()["lut_cube_path"] = ""
            self._reset_watch_baseline()
            self.status_label.setText("Cleared Resolve .cube LUT")
            self.refresh_preview()

        def _on_browse_lut(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Load DaVinci Resolve 3D .cube LUT", str(DEFAULT_SANDBOX_PACK_DIR), "3D LUT (*.cube)"
            )
            if chosen:
                self._active_look()["lut_cube_path"] = chosen
                self._reset_watch_baseline()
                self.status_label.setText(f"Loaded LUT: {Path(chosen).name}")
                self.refresh_preview()

        def _on_browse_sprites(self) -> None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Sprite PNG Folder (striker.png / defender.png / ball.png)")
            if chosen:
                self._active_look()["sprite_folder_override"] = chosen
                self._reset_watch_baseline()
                self.status_label.setText(f"Hot-reloaded sprites: {chosen}")
                self.refresh_preview()

        def _on_save_look(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Save HD-2D Look Preset (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / "my_look.json"),
                "JSON (*.json)",
            )
            if chosen:
                try:
                    out_p = save_look_json_outside_repo(Path(chosen), self._active_look())
                    self.status_label.setText(f"Saved look preset: {out_p}")
                except Exception as exc:
                    self.status_label.setText(f"Save rejected: {exc}")

        def _on_load_look(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Load HD-2D Look Preset", str(DEFAULT_SANDBOX_PACK_DIR), "JSON (*.json)"
            )
            if chosen:
                try:
                    loaded = load_look_json(Path(chosen))
                    if self.compare_mode == "slot_b":
                        self.look_b = loaded
                    else:
                        self.look_a = loaded
                    self._sync_controls_from_look()
                    self._reset_watch_baseline()
                    self.status_label.setText(f"Loaded look preset: {Path(chosen).name}")
                    self.refresh_preview()
                except Exception as exc:
                    self.status_label.setText(f"Load failed: {exc}")

        def _on_export_cdl(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Export DaVinci Resolve ASC-CDL (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / "my_look.cdl"),
                "ASC CDL XML (*.cdl)",
            )
            if chosen:
                try:
                    out_p = save_cdl_outside_repo(Path(chosen), self._active_look())
                    self.status_label.setText(f"Exported Resolve ASC-CDL: {out_p}")
                except Exception as exc:
                    self.status_label.setText(f"CDL export rejected: {exc}")

        def _on_export_cube(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Export DaVinci Resolve 3D .cube LUT (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / "my_look.cube"),
                "3D LUT (*.cube)",
            )
            if chosen:
                try:
                    out_p = save_cube_lut_outside_repo(Path(chosen), self._active_look())
                    self.status_label.setText(f"Exported Resolve .cube LUT: {out_p}")
                except Exception as exc:
                    self.status_label.setText(f"LUT export rejected: {exc}")

        def _on_push_rpc(self) -> None:
            res = push_look_to_live_host_rpc(self._active_look())
            if res.get("ok"):
                self.status_label.setText("Applied compatible Look fields to live host (127.0.0.1:47820)")
            else:
                self.status_label.setText(f"Live host not updated: {res.get('error')}")

        def eventFilter(self, watched: Any, event: Any) -> bool:  # noqa: N802
            if watched is self.preview_scroll.viewport() and event.type() == QEvent.Type.Resize:
                if self.zoom_mode == "Fit":
                    self._apply_preview_pixmap()
            return super().eventFilter(watched, event)

        def _apply_preview_pixmap(self) -> None:
            pm = self._last_pixmap
            if pm is None or pm.isNull():
                return
            if self.zoom_mode == "1x":
                target = pm.size()
                self.preview_label.resize(target)
                self.preview_label.setPixmap(pm)
            elif self.zoom_mode == "2x":
                target = QSize(pm.width() * 2, pm.height() * 2)
                self.preview_label.resize(target)
                self.preview_label.setPixmap(
                    pm.scaled(target, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.FastTransformation)
                )
            else:
                vp_size = self.preview_scroll.viewport().size()
                target = QSize(max(640, vp_size.width()), max(360, vp_size.height()))
                self.preview_label.resize(target)
                self.preview_label.setPixmap(
                    pm.scaled(target, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.FastTransformation)
                )
            self.preview_label.update()

        def refresh_preview(self) -> dict[str, Any]:
            bursts = list(self.pending_bursts)
            self.pending_bursts.clear()
            active = self._active_look()
            stats = render_toybox_bmp(
                self.toybox_exe,
                self.look_a,
                self.look_b,
                compare_mode=self.compare_mode,
                split_ratio=self.split_ratio,
                frame_num=self.frame_num,
                width=640,
                height=360,
                bursts=bursts,
                lut_override=str(active.get("lut_cube_path") or ""),
                sprite_folder=str(active.get("sprite_folder_override") or ""),
                out_bmp=self._preview_bmp,
            )
            pm = QPixmap(str(self._preview_bmp))
            if not pm.isNull():
                self._last_pixmap = pm
                self._apply_preview_pixmap()
            return stats

        def closeEvent(self, event: Any) -> None:  # noqa: N802
            self._anim_timer.stop()
            self._watch_timer.stop()
            self._tmp_dir.cleanup()
            super().closeEvent(event)

    win = Hd2dLookDevToyboxWindow(build_dir, parent_widget)
    win.show()
    return win


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=None)
    parser.add_argument("--headless-smoke", action="store_true")
    args = parser.parse_args(argv)

    if args.headless_smoke:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

    from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]

    app = QApplication.instance() or QApplication(sys.argv[:1])
    win = launch_toybox_ui(build_dir=args.build_dir)
    if args.headless_smoke:
        stats = win.refresh_preview()
        win.close()
        print(json.dumps({"ok": bool(stats.get("ok")), "stats": stats}))
        return 0 if stats.get("ok") else 1
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
