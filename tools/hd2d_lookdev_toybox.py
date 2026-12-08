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
import copy
import json
import math
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Callable, Sequence
import xml.etree.ElementTree as ET
import zlib

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_mod_validator as validator  # noqa: E402

LOOK_SCHEMA = "captain.hd2d.toybox_look.v1"
RESOLVE_BUNDLE_SCHEMA = "captain.hd2d.toybox_resolve_bundle.v1"
FAVORITES_SCHEMA = "captain.hd2d.toybox_favorites.v1"
DEFAULT_SANDBOX_PACK_DIR = REPO_ROOT.parent / "Captain-Majid-analysis" / "hd2d_sandbox_packs"
COMPARE_MODES: tuple[str, ...] = (
    "split_wipe",
    "slot_a",
    "slot_b",
    "classic_original",
    "depth_map",
    "side_by_side",
)
SHOWCASE_SCENES: tuple[str, ...] = (
    "dribble",
    "duel_clash",
    "special_shot",
    "ball_flight",
    "keeper_save",
    "goal_celebration",
    "penalty_kick",
    "story_cutscene",
)
SHOWCASE_SCENE_LABELS: dict[str, str] = {
    "dribble": "Midfield Dribble",
    "duel_clash": "Midfield Duel Clash",
    "special_shot": "Special Shot Wind-Up",
    "ball_flight": "Ball Flight Arc",
    "keeper_save": "Keeper Save Dive",
    "goal_celebration": "Goal Net Celebration",
    "penalty_kick": "Penalty Kick Standoff",
    "story_cutscene": "Story Cutscene Portraits",
}


def normalize_showcase_scene(scene: str) -> str:
    norm = str(scene or "").strip().lower()
    if norm not in SHOWCASE_SCENES:
        raise ValueError(f"Invalid showcase_scene {scene!r}; expected one of {SHOWCASE_SCENES}")
    return norm


CAMERA_VIEWS: tuple[str, ...] = ("ct2_eye_level", "diorama_3d")
CAMERA_VIEW_LABELS: dict[str, str] = {
    "ct2_eye_level": "CT2 Eye-Level Action Camera",
    "diorama_3d": "HD-2D Tilt-Shift Diorama 3D",
}


def normalize_camera_view(view: str) -> str:
    norm = str(view or "").strip().lower()
    aliases = {
        "ct2_eye_level": "ct2_eye_level",
        "eye_level": "ct2_eye_level",
        "eye": "ct2_eye_level",
        "classic_eye_level": "ct2_eye_level",
        "diorama_3d": "diorama_3d",
        "diorama": "diorama_3d",
        "tilt_shift": "diorama_3d",
    }
    if norm not in aliases:
        raise ValueError(f"Invalid camera_view {view!r}; expected one of {CAMERA_VIEWS}")
    return aliases[norm]
EXPORT_RESOLUTIONS: dict[str, tuple[int, int]] = {
    "640x360": (640, 360),
    "1280x720 (HD)": (1280, 720),
    "1920x1080 (Full HD)": (1920, 1080),
}
DEFAULT_EXPORT_RESOLUTION_LABEL = "1280x720 (HD)"
MOOD_CONTACT_SHEET_ORDER: tuple[str, ...] = (
    "clear_day",
    "golden_sunset",
    "night_floodlight",
    "rain_derby",
)
WEATHER_TOD_PRESETS: tuple[str, ...] = (
    "afternoon",
    "sunset",
    "night",
    "rain",
    "snow",
)
WEATHER_TOD_TO_INTERNAL_MOOD: dict[str, str] = {
    "afternoon": "clear_day",
    "sunset": "golden_sunset",
    "night": "night_floodlight",
    "rain": "rain_derby",
    "snow": "snow",
}
INTERNAL_MOOD_TO_WEATHER_TOD: dict[str, str] = {
    "clear_day": "afternoon",
    "golden_sunset": "sunset",
    "night_floodlight": "night",
    "rain_derby": "rain",
    "snow": "snow",
}
MOOD_DISPLAY_LABELS: dict[str, str] = {
    "clear_day": "CLEAR DAY",
    "golden_sunset": "GOLDEN SUNSET",
    "night_floodlight": "NIGHT FLOODLIGHT",
    "rain_derby": "RAIN DERBY",
    "snow": "WINTER SNOW",
}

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
        "horizon_haze": 0.14,
        "bloom_threshold": 0.72,
        "bloom_intensity": 0.30,
        "contrast": 1.05,
        "saturation": 1.08,
        "warmth": 0.03,
        "rain_density": 0.0,
        "snow_density": 0.0,
        "lut_mood_preset": "classic_neutral",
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
        "horizon_haze": 0.38,
        "bloom_threshold": 0.68,
        "bloom_intensity": 0.54,
        "contrast": 1.08,
        "saturation": 1.14,
        "warmth": 0.34,
        "rain_density": 0.0,
        "snow_density": 0.0,
        "lut_mood_preset": "stadium_golden_hour",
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
        "horizon_haze": 0.26,
        "bloom_threshold": 0.62,
        "bloom_intensity": 0.76,
        "contrast": 1.14,
        "saturation": 1.04,
        "warmth": -0.18,
        "rain_density": 0.0,
        "snow_density": 0.0,
        "lut_mood_preset": "championship_night",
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
        "horizon_haze": 0.58,
        "bloom_threshold": 0.64,
        "bloom_intensity": 0.62,
        "contrast": 1.10,
        "saturation": 0.90,
        "warmth": -0.12,
        "rain_density": 0.78,
        "snow_density": 0.0,
        "lut_mood_preset": "cool_drizzle",
    },
    "snow": {
        "look_name": "mood_snow",
        "weather_mood": "snow",
        "sun_azimuth_deg": -18.0,
        "sun_elevation_deg": 36.0,
        "shadow_softness": 0.82,
        "shadow_opacity": 0.36,
        "floodlight_intensity": 0.85,
        "rim_light_strength": 0.72,
        "ambient_r": 0.86,
        "ambient_g": 0.94,
        "ambient_b": 1.08,
        "horizon_haze": 0.66,
        "bloom_threshold": 0.66,
        "bloom_intensity": 0.56,
        "contrast": 1.03,
        "saturation": 0.86,
        "warmth": -0.24,
        "rain_density": 0.0,
        "snow_density": 0.82,
        "lut_mood_preset": "cool_drizzle",
    },
}


def normalize_weather_mood(name: str) -> str:
    norm = str(name or "").strip().lower()
    if norm in WEATHER_TOD_TO_INTERNAL_MOOD:
        return WEATHER_TOD_TO_INTERNAL_MOOD[norm]
    if norm in ("snow_match", "snow_derby"):
        return "snow"
    if norm in MOOD_STARTERS:
        return norm
    raise ValueError(
        f"Unsupported weather mood {name!r}; expected one of {WEATHER_TOD_PRESETS} or {tuple(MOOD_STARTERS)}"
    )


def weather_mood_to_tod(name: str) -> str:
    internal = normalize_weather_mood(name)
    return INTERNAL_MOOD_TO_WEATHER_TOD.get(internal, "afternoon")


def make_default_look() -> dict[str, Any]:
    return {
        "schema": LOOK_SCHEMA,
        "format_version": 1,
        "look_name": "sandbox_look",
        "camera_view": "ct2_eye_level",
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
        "showcase_scene": "dribble",
        "floodlight_intensity": 0.35,
        "rim_light_strength": 0.45,
        "ambient_r": 0.96,
        "ambient_g": 0.98,
        "ambient_b": 1.00,
        "horizon_haze": 0.14,
        "bloom_threshold": 0.72,
        "bloom_intensity": 0.32,
        "contrast": 1.05,
        "saturation": 1.08,
        "warmth": 0.02,
        "lut_cube_path": "",
        "lut_mood_preset": "",
        "lut_intensity": 0.85,
        "synth_lut": {
            "preset": "classic_neutral",
            "title": "classic_neutral",
            "size": 17,
            "lift": [0.0, 0.0, 0.0],
            "gamma": [1.0, 1.0, 1.0],
            "gain": [1.0, 1.0, 1.0],
            "contrast": 1.0,
            "saturation": 1.0,
            "warmth": 0.0,
            "highlight_rolloff": 0.0,
        },
        "custom_glsl_path": "",
        "texture_tier": "classic_1x",
        "sprite_folder_override": "",
        "turf_dust_rate": 0.55,
        "kick_spark_intensity": 0.65,
        "rain_density": 0.0,
        "snow_density": 0.0,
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
    payload = copy.deepcopy(make_default_look())
    payload.update(look)
    payload["schema"] = LOOK_SCHEMA
    payload["format_version"] = 1
    payload["weather_mood"] = normalize_weather_mood(str(payload.get("weather_mood") or "clear_day"))
    payload["showcase_scene"] = normalize_showcase_scene(str(payload.get("showcase_scene") or "dribble"))
    payload["camera_view"] = normalize_camera_view(str(payload.get("camera_view") or "ct2_eye_level"))
    payload["synth_lut"] = _extract_synth_lut_from_payload(payload)
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp, target)
    return target


def load_look_json(path: Path) -> dict[str, Any]:
    raw = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(raw, dict) or raw.get("schema") != LOOK_SCHEMA:
        raise ValueError("Invalid HD-2D Toybox look JSON schema")
    merged = copy.deepcopy(make_default_look())
    merged.update(raw)
    if "weather_mood" in raw:
        merged["weather_mood"] = normalize_weather_mood(str(raw["weather_mood"]))
    if "showcase_scene" in raw:
        merged["showcase_scene"] = normalize_showcase_scene(str(raw["showcase_scene"]))
    if "camera_view" in raw:
        merged["camera_view"] = normalize_camera_view(str(raw["camera_view"]))
    if has_explicit_synth_lut_fields(raw):
        merged["synth_lut"] = _extract_synth_lut_from_payload(raw)
    else:
        merged["synth_lut"] = clamp_lut_synth_params(merged.get("synth_lut") or {})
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


_CDL_FORBIDDEN_DECL_RE = re.compile(r"<!\s*(?:DOCTYPE|ENTITY)\b", re.IGNORECASE)


def _xml_local_name(tag: str) -> str:
    return tag.split("}", 1)[-1] if "}" in tag else tag


def _parse_cdl_triplet(text: str | None, field_name: str, *, min_val: float | None = None) -> list[float]:
    if text is None or not text.strip():
        raise ValueError(f"Missing ASC-CDL {field_name} values")
    parts = text.strip().split()
    if len(parts) != 3:
        raise ValueError(f"ASC-CDL {field_name} must contain exactly 3 floats, got {len(parts)}")
    vals: list[float] = []
    for raw in parts:
        try:
            v = float(raw)
        except ValueError as exc:
            raise ValueError(f"Invalid float in ASC-CDL {field_name}: {raw!r}") from exc
        if not math.isfinite(v):
            raise ValueError(f"Non-finite float in ASC-CDL {field_name}: {raw!r}")
        if min_val is not None and v < min_val:
            raise ValueError(f"ASC-CDL {field_name} value {v} is below minimum {min_val}")
        vals.append(v)
    return vals


def import_asc_cdl_xml(xml_text: str) -> dict[str, Any]:
    """Parse DaVinci Resolve ASC-CDL XML safely using stdlib ElementTree only."""
    if not isinstance(xml_text, str):
        raise ValueError("ASC-CDL XML payload must be a string")
    if not xml_text.strip():
        raise ValueError("Empty ASC-CDL XML payload")
    if len(xml_text) > 262144:
        raise ValueError("ASC-CDL XML exceeds 256 KiB safety limit")
    if "\x00" in xml_text:
        raise ValueError("Null byte is forbidden in ASC-CDL XML")
    if _CDL_FORBIDDEN_DECL_RE.search(xml_text):
        raise ValueError("DOCTYPE/ENTITY declarations are forbidden in ASC-CDL XML")

    try:
        root = ET.fromstring(xml_text)
    except ET.ParseError as exc:
        raise ValueError(f"Malformed ASC-CDL XML: {exc}") from exc

    root_name = _xml_local_name(root.tag)
    if root_name not in ("ColorDecisionList", "ColorCorrection"):
        raise ValueError(f"Unsupported ASC-CDL root element: {root_name!r}")

    corr = root if root_name == "ColorCorrection" else None
    if corr is None:
        for el in root.iter():
            if _xml_local_name(el.tag) == "ColorCorrection":
                corr = el
                break
    if corr is None:
        raise ValueError("Missing ColorCorrection element in ASC-CDL XML")

    cid = str(corr.attrib.get("id") or "imported_cdl").strip()[:64] or "imported_cdl"

    sop_node = None
    sat_node = None
    for child in corr:
        cname = _xml_local_name(child.tag)
        if cname == "SOPNode" and sop_node is None:
            sop_node = child
        elif cname == "SatNode" and sat_node is None:
            sat_node = child

    if sop_node is None and sat_node is None:
        raise ValueError("ColorCorrection must contain SOPNode or SatNode")

    slope = [1.0, 1.0, 1.0]
    offset = [0.0, 0.0, 0.0]
    power = [1.0, 1.0, 1.0]
    if sop_node is not None:
        for sub in sop_node:
            sname = _xml_local_name(sub.tag)
            if sname == "Slope":
                slope = _parse_cdl_triplet(sub.text, "Slope", min_val=0.0)
            elif sname == "Offset":
                offset = _parse_cdl_triplet(sub.text, "Offset")
            elif sname == "Power":
                power = _parse_cdl_triplet(sub.text, "Power", min_val=1e-4)

    saturation = 1.0
    if sat_node is not None:
        for sub in sat_node:
            if _xml_local_name(sub.tag) == "Saturation":
                if sub.text is None or not sub.text.strip():
                    raise ValueError("Missing ASC-CDL Saturation value")
                try:
                    sat_val = float(sub.text.strip())
                except ValueError as exc:
                    raise ValueError(f"Invalid ASC-CDL Saturation: {sub.text!r}") from exc
                if not math.isfinite(sat_val) or sat_val < 0.0:
                    raise ValueError(f"Invalid ASC-CDL Saturation range: {sat_val}")
                saturation = sat_val

    return {
        "id": cid,
        "slope": [round(v, 6) for v in slope],
        "offset": [round(v, 6) for v in offset],
        "power": [round(v, 6) for v in power],
        "saturation": round(saturation, 6),
    }


def load_cdl_xml_file(path: Path) -> dict[str, Any]:
    """Load and safely parse an external .cdl XML file."""
    p = Path(path)
    raw = p.read_text(encoding="utf-8")
    return import_asc_cdl_xml(raw)


def apply_cdl_to_look(cdl: dict[str, Any], look: dict[str, Any]) -> dict[str, Any]:
    """Map an ASC-CDL dict back onto Toybox color-grade controls (roundtrip-compatible)."""
    if not isinstance(cdl, dict):
        raise ValueError("cdl must be a dictionary")
    slope = cdl.get("slope", (1.0, 1.0, 1.0))
    offset = cdl.get("offset", (0.0, 0.0, 0.0))
    power = cdl.get("power", (1.0, 1.0, 1.0))
    if len(slope) != 3 or len(offset) != 3 or len(power) != 3:
        raise ValueError("ASC-CDL slope, offset, and power must each have 3 components")

    sr, sg, sb = (float(slope[0]), float(slope[1]), float(slope[2]))
    or_, og, ob = (float(offset[0]), float(offset[1]), float(offset[2]))
    pr, pg, pb = (float(power[0]), float(power[1]), float(power[2]))
    sat = float(cdl.get("saturation", look.get("saturation", 1.0)))
    for v in (sr, sg, sb, or_, og, ob, pr, pg, pb, sat):
        if not math.isfinite(v):
            raise ValueError("Non-finite value in ASC-CDL")

    warmth = (or_ - ob) / 0.16
    base_off = 0.5 * (or_ + ob)
    contrast = 1.0 - 2.0 * base_off

    avg_power = (pr + pg + pb) / 3.0
    if abs(avg_power - 1.0) > 1e-5:
        contrast += (avg_power - 1.0) * 0.35
    if abs(or_ - ob) < 1e-6 and abs(pr - pb) > 1e-5:
        warmth += (pb - pr) * 0.5

    contrast = max(0.5, min(1.8, contrast))
    warmth = max(-1.0, min(1.0, warmth))
    sat = max(0.0, min(2.0, sat))

    amb_r = max(0.1, min(1.8, sr / contrast))
    amb_g = max(0.1, min(1.8, sg / contrast))
    amb_b = max(0.1, min(1.8, sb / contrast))

    updated = dict(make_default_look())
    updated.update(look)
    cid = str(cdl.get("id") or "").strip()
    if cid:
        updated["look_name"] = cid[:64]
    updated["contrast"] = round(contrast, 4)
    updated["saturation"] = round(sat, 4)
    updated["warmth"] = round(warmth, 4)
    updated["ambient_r"] = round(amb_r, 4)
    updated["ambient_g"] = round(amb_g, 4)
    updated["ambient_b"] = round(amb_b, 4)
    return updated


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


LUT_SYNTH_PRESETS: dict[str, dict[str, Any]] = {
    "classic_neutral": {
        "lift": (0.0, 0.0, 0.0),
        "gamma": (1.0, 1.0, 1.0),
        "gain": (1.0, 1.0, 1.0),
        "contrast": 1.0,
        "saturation": 1.0,
        "warmth": 0.0,
        "highlight_rolloff": 0.0,
    },
    "stadium_golden_hour": {
        "lift": (-0.010, -0.004, 0.014),
        "gamma": (1.05, 1.00, 0.91),
        "gain": (1.12, 1.02, 0.84),
        "contrast": 1.08,
        "saturation": 1.14,
        "warmth": 0.28,
        "highlight_rolloff": 0.35,
    },
    "championship_night": {
        "lift": (-0.024, -0.004, 0.036),
        "gamma": (0.95, 1.00, 1.08),
        "gain": (0.96, 1.02, 1.12),
        "contrast": 1.14,
        "saturation": 1.04,
        "warmth": -0.16,
        "highlight_rolloff": 0.40,
    },
    "cool_drizzle": {
        "lift": (-0.015, 0.005, 0.025),
        "gamma": (0.96, 0.99, 1.04),
        "gain": (0.92, 0.97, 1.05),
        "contrast": 1.04,
        "saturation": 0.84,
        "warmth": -0.22,
        "highlight_rolloff": 0.25,
    },
    "retro_crt_warm": {
        "lift": (0.018, 0.012, 0.004),
        "gamma": (1.06, 1.02, 0.94),
        "gain": (1.06, 1.00, 0.90),
        "contrast": 1.06,
        "saturation": 1.10,
        "warmth": 0.22,
        "highlight_rolloff": 0.45,
    },
}


def _clamp_finite(val: Any, lo: float, hi: float, fallback: float) -> float:
    try:
        f = float(val)
    except (TypeError, ValueError):
        return fallback
    if not math.isfinite(f):
        return fallback
    return max(lo, min(hi, f))


def clamp_lut_synth_params(params: dict[str, Any]) -> dict[str, Any]:
    if not isinstance(params, dict):
        params = {}
    raw_preset = params.get("preset") if params.get("preset") is not None else params.get("synth_lut_preset")
    preset = str(raw_preset or "classic_neutral").strip()
    if preset not in LUT_SYNTH_PRESETS:
        preset = "classic_neutral"
    size_raw = params.get("size") if params.get("size") is not None else params.get("synth_lut_size", 17)
    try:
        sz = int(size_raw)
    except (TypeError, ValueError):
        sz = 17
    sz = max(2, min(65, sz))
    title = str(params.get("title") or preset).replace('"', "'").strip()[:64] or preset

    def _triplet(key: str, lo: float, hi: float, default_v: float) -> list[float]:
        raw = params.get(key)
        if not isinstance(raw, (list, tuple)) or len(raw) != 3:
            rk, gk, bk = f"{key}_r", f"{key}_g", f"{key}_b"
            if rk in params or gk in params or bk in params:
                raw = (params.get(rk, default_v), params.get(gk, default_v), params.get(bk, default_v))
            else:
                raw = (default_v, default_v, default_v)
        return [round(_clamp_finite(raw[i], lo, hi, default_v), 4) for i in range(3)]

    raw_rolloff = params["highlight_rolloff"] if "highlight_rolloff" in params else params.get("rolloff", 0.0)
    return {
        "preset": preset,
        "title": title,
        "size": sz,
        "lift": _triplet("lift", -0.5, 0.5, 0.0),
        "gamma": _triplet("gamma", 0.25, 3.0, 1.0),
        "gain": _triplet("gain", 0.25, 2.5, 1.0),
        "contrast": round(_clamp_finite(params.get("contrast", 1.0), 0.5, 1.8, 1.0), 4),
        "saturation": round(_clamp_finite(params.get("saturation", 1.0), 0.0, 2.0, 1.0), 4),
        "warmth": round(_clamp_finite(params.get("warmth", 0.0), -1.0, 1.0, 0.0), 4),
        "highlight_rolloff": round(_clamp_finite(raw_rolloff, 0.0, 1.0, 0.0), 4),
    }


def make_lut_synth_params(
    preset: str = "classic_neutral",
    *,
    size: int = 17,
    **overrides: Any,
) -> dict[str, Any]:
    norm_preset = str(preset).strip()
    if norm_preset not in LUT_SYNTH_PRESETS:
        raise ValueError(f"Unknown 3D LUT synth preset: {preset!r}")
    base = dict(LUT_SYNTH_PRESETS[norm_preset])
    payload: dict[str, Any] = {
        "preset": norm_preset,
        "title": norm_preset,
        "size": int(size),
        "lift": list(base["lift"]),
        "gamma": list(base["gamma"]),
        "gain": list(base["gain"]),
        "contrast": float(base["contrast"]),
        "saturation": float(base["saturation"]),
        "warmth": float(base["warmth"]),
        "highlight_rolloff": float(base["highlight_rolloff"]),
    }
    payload.update(overrides)
    return clamp_lut_synth_params(payload)


_SYNTH_LUT_FLAT_KEYS: tuple[str, ...] = (
    "synth_lut_preset",
    "synth_lut_size",
    "synth_lut_title",
    "synth_lut_lift",
    "synth_lut_gamma",
    "synth_lut_gain",
    "synth_lut_contrast",
    "synth_lut_saturation",
    "synth_lut_warmth",
    "synth_lut_highlight_rolloff",
    "synth_lut_rolloff",
)


def has_explicit_synth_lut_fields(payload: dict[str, Any]) -> bool:
    if not isinstance(payload, dict):
        return False
    if isinstance(payload.get("synth_lut"), dict):
        return True
    return any(k in payload and payload[k] is not None for k in _SYNTH_LUT_FLAT_KEYS)


def _native_cli_look_payload(look: dict[str, Any]) -> dict[str, Any]:
    """Strip bridge-only metadata fields before passing a look JSON to captain-hd2d-toybox CLI."""
    out = dict(look)
    out.pop("showcase_scene", None)
    out.pop("synth_lut", None)
    for fk in _SYNTH_LUT_FLAT_KEYS:
        out.pop(fk, None)
    return out


def _extract_synth_lut_from_payload(
    payload: dict[str, Any],
    *,
    fallback_preset: str = "classic_neutral",
    fallback_size: int = 17,
) -> dict[str, Any]:
    """Normalize nested ``synth_lut`` or flat ``synth_lut_*`` keys into clamped LUT synth params."""
    src = payload if isinstance(payload, dict) else {}
    sub = dict(src["synth_lut"]) if isinstance(src.get("synth_lut"), dict) else {}
    raw_preset = (
        src.get("synth_lut_preset")
        if src.get("synth_lut_preset") is not None
        else (
            sub.get("preset")
            if sub.get("preset") is not None
            else sub.get("synth_lut_preset", fallback_preset)
        )
    )
    preset = str(raw_preset or fallback_preset).strip()
    if preset not in LUT_SYNTH_PRESETS:
        preset = fallback_preset if fallback_preset in LUT_SYNTH_PRESETS else "classic_neutral"
    raw_size = (
        src.get("synth_lut_size")
        if src.get("synth_lut_size") is not None
        else (
            sub.get("size")
            if sub.get("size") is not None
            else sub.get("synth_lut_size", fallback_size)
        )
    )
    try:
        eff_size = int(raw_size)
    except (TypeError, ValueError):
        eff_size = fallback_size
    merged = make_lut_synth_params(preset, size=max(2, min(65, eff_size)))
    if sub:
        for k in ("title", "lift", "gamma", "gain", "contrast", "saturation", "warmth", "highlight_rolloff"):
            if k in sub and sub[k] is not None:
                merged[k] = sub[k]
        if "highlight_rolloff" not in sub and "rolloff" in sub and sub["rolloff"] is not None:
            merged["highlight_rolloff"] = sub["rolloff"]
        for axis in ("lift", "gamma", "gain"):
            if axis not in sub and any(f"{axis}_{ch}" in sub for ch in ("r", "g", "b")):
                merged[axis] = [
                    sub.get(f"{axis}_r", merged[axis][0]),
                    sub.get(f"{axis}_g", merged[axis][1]),
                    sub.get(f"{axis}_b", merged[axis][2]),
                ]
    flat_map = (
        ("synth_lut_title", "title"),
        ("synth_lut_lift", "lift"),
        ("synth_lut_gamma", "gamma"),
        ("synth_lut_gain", "gain"),
        ("synth_lut_contrast", "contrast"),
        ("synth_lut_saturation", "saturation"),
        ("synth_lut_warmth", "warmth"),
        ("synth_lut_rolloff", "highlight_rolloff"),
        ("synth_lut_highlight_rolloff", "highlight_rolloff"),
    )
    for fk, target_k in flat_map:
        if fk in src and src[fk] is not None:
            merged[target_k] = src[fk]
    return clamp_lut_synth_params(merged)


def _apply_highlight_rolloff_py(v: float, amount: float) -> float:
    pos = max(0.0, v)
    if amount <= 0.0:
        return min(1.0, pos)
    knee = 0.60
    span = 1.0 - knee
    if pos <= knee:
        return pos
    excess = pos - knee
    soft = knee + span * (excess / (excess + span))
    hard = min(1.0, pos)
    return max(0.0, min(1.0, hard + (soft - hard) * amount))


def evaluate_lut_synth_rgb(
    params: dict[str, Any], r_in: float, g_in: float, b_in: float
) -> tuple[float, float, float]:
    p = clamp_lut_synth_params(params)
    lift = p["lift"]
    gamma = p["gamma"]
    gain = p["gain"]
    contrast = p["contrast"]
    saturation = p["saturation"]
    warmth = p["warmth"]
    rolloff = p["highlight_rolloff"]

    def _lgg(x: float, l_v: float, gm_v: float, gn_v: float) -> float:
        xc = max(0.0, min(1.0, x))
        lg = max(0.0, xc * gn_v + l_v * (1.0 - xc))
        if abs(gm_v - 1.0) <= 1e-6:
            return lg
        return math.pow(lg, 1.0 / gm_v)

    r = (_lgg(r_in, lift[0], gamma[0], gain[0]) - 0.5) * contrast + 0.5
    g = (_lgg(g_in, lift[1], gamma[1], gain[1]) - 0.5) * contrast + 0.5
    b = (_lgg(b_in, lift[2], gamma[2], gain[2]) - 0.5) * contrast + 0.5
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    r = lum + (r - lum) * saturation + warmth * 0.08
    g = lum + (g - lum) * saturation + warmth * 0.02
    b = lum + (b - lum) * saturation - warmth * 0.08
    return (
        _apply_highlight_rolloff_py(r, rolloff),
        _apply_highlight_rolloff_py(g, rolloff),
        _apply_highlight_rolloff_py(b, rolloff),
    )


def format_synth_cube_lut_text(params: dict[str, Any]) -> str:
    p = clamp_lut_synth_params(params)
    sz = int(p["size"])
    lines = [
        f'TITLE "{p["title"]}"',
        f"LUT_3D_SIZE {sz}",
        "DOMAIN_MIN 0.000000 0.000000 0.000000",
        "DOMAIN_MAX 1.000000 1.000000 1.000000",
    ]
    denom = float(sz - 1)
    for bi in range(sz):
        fb = bi / denom
        for gi in range(sz):
            fg = gi / denom
            for ri in range(sz):
                fr = ri / denom
                rr, gg, bb = evaluate_lut_synth_rgb(p, fr, fg, fb)
                lines.append(f"{rr:.6f} {gg:.6f} {bb:.6f}")
    return "\n".join(lines) + "\n"


def synthesize_cube_lut_outside_repo(
    out_path: Path,
    params: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Synthesize a procedural 3D .cube LUT and write it strictly outside the Git repo."""
    target = check_safe_sandbox_output_path(Path(out_path), repo_root=repo_root)
    if target.suffix.lower() != ".cube":
        raise ValueError(f"LUT export path must use .cube extension: {target}")
    clean = clamp_lut_synth_params(params)
    if toybox_exe is not None and Path(toybox_exe).is_file():
        cmd = [
            str(toybox_exe),
            "--synth-lut-preset",
            str(clean["preset"]),
            "--synth-lut-size",
            str(clean["size"]),
            "--synth-lut-title",
            str(clean["title"]),
            "--synth-lut-lift",
            *(f"{float(v):.6f}" for v in clean["lift"]),
            "--synth-lut-gamma",
            *(f"{float(v):.6f}" for v in clean["gamma"]),
            "--synth-lut-gain",
            *(f"{float(v):.6f}" for v in clean["gain"]),
            "--synth-lut-contrast",
            f"{float(clean['contrast']):.6f}",
            "--synth-lut-saturation",
            f"{float(clean['saturation']):.6f}",
            "--synth-lut-warmth",
            f"{float(clean['warmth']):.6f}",
            "--synth-lut-rolloff",
            f"{float(clean['highlight_rolloff']):.6f}",
            "--export-cube",
            str(target),
            "--repo-root",
            str(repo_root),
            "--print-synth-lut-json",
        ]
        proc = subprocess.run(
            cmd,
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=20,
            check=True,
        )
        doc = json.loads(proc.stdout.strip())
        doc["backend"] = "native_cli"
        return doc

    cube_text = format_synth_cube_lut_text(clean)
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(cube_text, encoding="utf-8", newline="\n")
    os.replace(tmp, target)
    return {
        "ok": True,
        "backend": "python_fallback",
        "size": int(clean["size"]),
        "entries_count": int(clean["size"]) ** 3,
        "synth": clean,
        "exported_cube": str(target),
    }


def make_weather_mood_lut_synth_params(mood: str, *, size: int = 17) -> dict[str, Any]:
    internal = normalize_weather_mood(mood)
    if internal == "clear_day":
        return make_lut_synth_params("classic_neutral", size=size)
    if internal == "golden_sunset":
        return make_lut_synth_params("stadium_golden_hour", size=size)
    if internal == "night_floodlight":
        return make_lut_synth_params("championship_night", size=size)
    if internal == "rain_derby":
        return make_lut_synth_params("cool_drizzle", size=size)
    return make_lut_synth_params(
        "cool_drizzle",
        size=size,
        title="winter_snow",
        lift=[-0.008, 0.004, 0.022],
        gamma=[0.98, 1.01, 1.06],
        gain=[0.98, 1.02, 1.08],
        contrast=1.03,
        saturation=0.86,
        warmth=-0.24,
        highlight_rolloff=0.35,
    )


def _validate_cube_lut_text_py(cube_text: str) -> int:
    if not cube_text or not cube_text.strip():
        raise ValueError("Empty .cube LUT file")
    if len(cube_text.encode("utf-8", errors="replace")) > 16 * 1024 * 1024:
        raise ValueError(".cube LUT file exceeds 16 MiB limit")
    lut_size: int | None = None
    row_count = 0
    for raw_line in cube_text.splitlines():
        line = raw_line.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("TITLE") and (len(line) == 5 or line[5] in (" ", "\t")):
            continue
        toks = line.split()
        if not toks:
            continue
        if toks[0] == "LUT_1D_SIZE":
            raise ValueError("1D .cube LUTs are not supported")
        if toks[0] == "LUT_3D_SIZE":
            if lut_size is not None or len(toks) != 2:
                raise ValueError("Duplicate or malformed LUT_3D_SIZE header")
            sz = int(toks[1])
            if sz < 2 or sz > 65:
                raise ValueError(f"LUT_3D_SIZE {sz} out of supported [2..65] range")
            lut_size = sz
            continue
        if toks[0] in ("DOMAIN_MIN", "DOMAIN_MAX"):
            if len(toks) != 4:
                raise ValueError(f"Malformed {toks[0]} row")
            for raw_v in toks[1:]:
                val = float(raw_v)
                if not math.isfinite(val):
                    raise ValueError(f"Non-finite value in {toks[0]}")
            continue
        if toks[0] == "LUT_3D_INPUT_RANGE":
            continue
        if lut_size is None:
            raise ValueError("RGB entries found before LUT_3D_SIZE")
        if len(toks) != 3:
            raise ValueError("Malformed RGB triplet in .cube LUT")
        for raw_v in toks:
            val = float(raw_v)
            if not math.isfinite(val):
                raise ValueError("Non-finite RGB entry in .cube LUT")
        row_count += 1
        if row_count > lut_size ** 3:
            raise ValueError("Too many RGB rows for declared LUT_3D_SIZE")
    if lut_size is None or row_count != lut_size ** 3:
        raise ValueError("Incomplete or missing RGB lattice rows in .cube LUT")
    return lut_size


def export_look_pack_outside_repo(
    pack_dir: Path | str,
    look: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    lut_size: int = 17,
    lut_synth_params: dict[str, Any] | None = None,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Export a Look Pack folder (look_preset.json + grade.cube + grade.cdl) strictly outside Git."""
    target_dir = check_safe_sandbox_output_path(Path(pack_dir), repo_root=repo_root)
    if target_dir.is_file():
        raise ValueError(f"Look Pack target path is an existing file: {target_dir}")

    merged_look = dict(make_default_look())
    merged_look.update(look)
    merged_look["schema"] = LOOK_SCHEMA
    merged_look["format_version"] = 1
    internal_mood = normalize_weather_mood(str(merged_look.get("weather_mood") or "clear_day"))
    merged_look["weather_mood"] = internal_mood

    eff_synth = (
        clamp_lut_synth_params(lut_synth_params)
        if lut_synth_params is not None
        else make_weather_mood_lut_synth_params(internal_mood, size=lut_size)
    )

    if toybox_exe is not None and Path(toybox_exe).is_file():
        with tempfile.TemporaryDirectory(prefix="captain_toybox_pack_exp_") as tmp:
            tdir = Path(tmp)
            look_tmp = tdir / "look_in.json"
            look_in = _native_cli_look_payload(merged_look)
            eff_lut_file = str(look_in.get("lut_cube_path") or "").strip()
            has_valid_ext_lut = bool(eff_lut_file and Path(eff_lut_file).is_file())
            if not has_valid_ext_lut:
                look_in["lut_cube_path"] = ""
            look_tmp.write_text(json.dumps(look_in, indent=2), encoding="utf-8")
            cmd = [
                str(toybox_exe),
                "--look",
                str(look_tmp),
                "--export-look-pack",
                str(target_dir),
                "--repo-root",
                str(repo_root),
            ]
            if not has_valid_ext_lut:
                cmd.extend(
                    [
                        "--synth-lut-preset",
                        str(eff_synth["preset"]),
                        "--synth-lut-size",
                        str(eff_synth["size"]),
                        "--synth-lut-title",
                        str(eff_synth["title"]),
                        "--synth-lut-lift",
                        *(f"{float(v):.6f}" for v in eff_synth["lift"]),
                        "--synth-lut-gamma",
                        *(f"{float(v):.6f}" for v in eff_synth["gamma"]),
                        "--synth-lut-gain",
                        *(f"{float(v):.6f}" for v in eff_synth["gain"]),
                        "--synth-lut-contrast",
                        f"{float(eff_synth['contrast']):.6f}",
                        "--synth-lut-saturation",
                        f"{float(eff_synth['saturation']):.6f}",
                        "--synth-lut-warmth",
                        f"{float(eff_synth['warmth']):.6f}",
                        "--synth-lut-rolloff",
                        f"{float(eff_synth['highlight_rolloff']):.6f}",
                    ]
                )
            proc = subprocess.run(
                cmd,
                cwd=str(repo_root),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=30,
            )
            if proc.returncode != 0:
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --export-look-pack failed")
            doc = json.loads(proc.stdout.strip().splitlines()[-1])
            doc["backend"] = "native_cli"
            return doc

    json_path = check_safe_sandbox_output_path(target_dir / "look_preset.json", repo_root=repo_root)
    cube_path = check_safe_sandbox_output_path(target_dir / "grade.cube", repo_root=repo_root)
    cdl_path = check_safe_sandbox_output_path(target_dir / "grade.cdl", repo_root=repo_root)

    packed_look = dict(merged_look)
    packed_look["lut_cube_path"] = "grade.cube"
    if not packed_look.get("lut_mood_preset"):
        packed_look["lut_mood_preset"] = str(eff_synth.get("preset") or "classic_neutral")

    ext_cube = str(merged_look.get("lut_cube_path") or "").strip()
    if ext_cube and Path(ext_cube).is_file() and not validator.has_link_component(Path(ext_cube)):
        cube_text = Path(ext_cube).read_text(encoding="utf-8")
        actual_lut_size = _validate_cube_lut_text_py(cube_text)
    else:
        cube_text = format_synth_cube_lut_text(eff_synth)
        actual_lut_size = int(eff_synth["size"])

    cdl = look_to_asc_cdl(packed_look)
    cdl_text = format_asc_cdl_xml(cdl, description=f"Captain Tsubasa II HD-2D Toybox ({cdl['id']})")
    json_text = json.dumps(packed_look, indent=2, ensure_ascii=False) + "\n"

    dir_existed = target_dir.exists()
    target_dir.mkdir(parents=True, exist_ok=True)
    tmp_files = [
        json_path.with_suffix(".json.tmp"),
        cube_path.with_suffix(".cube.tmp"),
        cdl_path.with_suffix(".cdl.tmp"),
    ]
    try:
        tmp_files[0].write_text(json_text, encoding="utf-8", newline="\n")
        tmp_files[1].write_text(cube_text, encoding="utf-8", newline="\n")
        tmp_files[2].write_text(cdl_text, encoding="utf-8", newline="\n")
        os.replace(tmp_files[0], json_path)
        os.replace(tmp_files[1], cube_path)
        os.replace(tmp_files[2], cdl_path)
    except Exception:
        for tf in tmp_files:
            tf.unlink(missing_ok=True)
        if not dir_existed:
            try:
                if not any(target_dir.iterdir()):
                    target_dir.rmdir()
            except OSError:
                pass
        raise

    return {
        "ok": True,
        "backend": "python_fallback",
        "pack_dir": str(target_dir),
        "weather_mood": internal_mood,
        "weather_tod": weather_mood_to_tod(internal_mood),
        "lut_size": actual_lut_size,
        "files": {
            "look_preset": str(json_path),
            "cube": str(cube_path),
            "cdl": str(cdl_path),
        },
    }


def import_look_pack(
    pack_dir: Path | str,
    *,
    toybox_exe: Path | None = None,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Validate and load a Look Pack folder (look_preset.json + .cube + .cdl) atomically."""
    raw_dir = Path(pack_dir)
    resolved_dir = Path(os.path.abspath(raw_dir))
    if validator.has_link_component(resolved_dir) or validator.is_link(resolved_dir):
        raise ValueError(f"Look Pack path traverses symlink/reparse point: {resolved_dir}")
    if not resolved_dir.is_dir():
        raise ValueError(f"Look Pack directory not found: {resolved_dir}")

    json_path = resolved_dir / "look_preset.json"
    if validator.is_link(json_path) or not json_path.is_file():
        raise ValueError(f"Look Pack missing look_preset.json: {resolved_dir}")
    loaded_look = load_look_json(json_path)

    rel_lut = str(loaded_look.get("lut_cube_path") or "").strip()
    if rel_lut:
        if "\\" in rel_lut or ":" in rel_lut or rel_lut.startswith("/") or "\x00" in rel_lut:
            raise ValueError(f"Look Pack lut_cube_path must be relative inside pack: {rel_lut!r}")
        rel_p = Path(rel_lut)
        if rel_p.is_absolute() or ".." in rel_p.parts or rel_p.suffix.lower() != ".cube":
            raise ValueError(f"Look Pack lut_cube_path invalid or escapes pack: {rel_lut!r}")
        cube_path = Path(os.path.abspath(resolved_dir / rel_p))
        if not _is_within(cube_path, resolved_dir):
            raise ValueError(f"Look Pack .cube escapes directory: {cube_path}")
    else:
        cube_path = resolved_dir / "grade.cube"

    if validator.has_link_component(cube_path) or validator.is_link(cube_path) or not cube_path.is_file():
        raise ValueError(f"Look Pack missing .cube LUT: {cube_path}")
    lut_size = _validate_cube_lut_text_py(cube_path.read_text(encoding="utf-8"))

    cdl_path = resolved_dir / "grade.cdl"
    if not cdl_path.exists():
        cdl_candidates = [
            p
            for p in sorted(resolved_dir.iterdir(), key=lambda item: item.name.lower())
            if not validator.is_link(p) and p.is_file() and p.suffix.lower() == ".cdl"
        ]
        if len(cdl_candidates) == 1:
            cdl_path = cdl_candidates[0]
    if validator.has_link_component(cdl_path) or validator.is_link(cdl_path) or not cdl_path.is_file():
        raise ValueError(f"Look Pack missing .cdl file: {cdl_path}")
    cdl_data = load_cdl_xml_file(cdl_path)

    if toybox_exe is not None and Path(toybox_exe).is_file():
        proc = subprocess.run(
            [
                str(toybox_exe),
                "--import-look-pack",
                str(resolved_dir),
                "--width",
                "160",
                "--height",
                "90",
            ],
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )
        if proc.returncode != 0:
            raise ValueError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --import-look-pack failed")

    loaded_look["lut_cube_path"] = str(cube_path)
    internal_mood = normalize_weather_mood(str(loaded_look.get("weather_mood") or "clear_day"))
    return {
        "ok": True,
        "pack_dir": str(resolved_dir),
        "look": loaded_look,
        "cube_path": str(cube_path),
        "cdl_path": str(cdl_path),
        "cdl": cdl_data,
        "lut_size": lut_size,
        "weather_mood": internal_mood,
        "weather_tod": weather_mood_to_tod(internal_mood),
    }


def format_starter_custom_frag_shader() -> str:
    """Return a clean, compilable starter GLSL 3.30 Core fragment shader for the Toybox."""
    return (
        "#version 330 core\n"
        "// Captain Tsubasa II HD-2D Look-Dev Toybox - Starter Custom Fragment Shader\n"
        "// Edit and save externally with Auto Hot-Reload enabled to live-reload OpenGL 3.3.\n"
        "\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "\n"
        "uniform sampler2D uSceneTex;\n"
        "uniform sampler2D uDepthTex;\n"
        "uniform sampler3D uLutTex;\n"
        "uniform vec2 uResolution;\n"
        "uniform vec2 uTexelSize;\n"
        "\n"
        "uniform float uFocalDistance;\n"
        "uniform float uApertureBlur;\n"
        "uniform float uBloomThreshold;\n"
        "uniform float uBloomIntensity;\n"
        "uniform float uRimLightStrength;\n"
        "uniform float uFloodlightIntensity;\n"
        "uniform vec3 uAmbient;\n"
        "uniform float uContrast;\n"
        "uniform float uSaturation;\n"
        "uniform float uWarmth;\n"
        "uniform float uLutIntensity;\n"
        "uniform float uLutSize;\n"
        "uniform vec3 uLutDomainMin;\n"
        "uniform vec3 uLutDomainMax;\n"
        "uniform int uCompareMode;\n"
        "uniform float uSplitRatio;\n"
        "uniform int uShowPixelGrid;\n"
        "\n"
        "void main() {\n"
        "    vec2 halfTexel = 0.5 * uTexelSize;\n"
        "    vec2 uv = clamp(vTexCoord, halfTexel, max(halfTexel, vec2(1.0) - halfTexel));\n"
        "    vec4 baseSample = texture(uSceneTex, uv);\n"
        "\n"
        "    int ix = int(floor(clamp(vTexCoord.x, 0.0, 0.999999) * uResolution.x));\n"
        "    int iy = int(floor(clamp(vTexCoord.y, 0.0, 0.999999) * uResolution.y));\n"
        "    int splitX = int(floor(clamp(uSplitRatio, 0.0, 1.0) * uResolution.x + 0.5));\n"
        "\n"
        "    if (uCompareMode == 2) {\n"
        "        FragColor = baseSample;\n"
        "        return;\n"
        "    }\n"
        "\n"
        "    float depth = texture(uDepthTex, uv).r;\n"
        "    vec3 col = baseSample.rgb;\n"
        "\n"
        "    if (uRimLightStrength > 0.01) {\n"
        "        float dR = texture(uDepthTex, min(uv + vec2(uTexelSize.x, 0.0), vec2(1.0) - halfTexel)).r;\n"
        "        float dD = texture(uDepthTex, min(uv + vec2(0.0, uTexelSize.y), vec2(1.0) - halfTexel)).r;\n"
        "        float edge = clamp((max(dR, dD) - depth - 0.04) * 6.0, 0.0, 1.0);\n"
        "        col = clamp(col + vec3(0.95, 0.92, 0.84) * (edge * uRimLightStrength * 0.25), 0.0, 1.0);\n"
        "    }\n"
        "\n"
        "    float floodBoost = 1.0 + clamp(uFloodlightIntensity, 0.0, 2.0) * 0.04;\n"
        "    col = clamp(col * clamp(uAmbient, 0.0, 2.0) * floodBoost, 0.0, 1.0);\n"
        "    col = clamp((col - vec3(0.5)) * uContrast + vec3(0.5), 0.0, 1.0);\n"
        "    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
        "    col = vec3(luma) + (col - vec3(luma)) * uSaturation;\n"
        "    col += vec3(uWarmth * 0.08, uWarmth * 0.02, -uWarmth * 0.08);\n"
        "\n"
        "    vec2 centered = vTexCoord - vec2(0.5);\n"
        "    float vig = 1.0 - dot(centered, centered) * 0.35;\n"
        "    col = clamp(col * vig, 0.0, 1.0);\n"
        "\n"
        "    if (uLutIntensity > 0.001 && uLutSize >= 2.0) {\n"
        "        vec3 domSpan = max(uLutDomainMax - uLutDomainMin, vec3(0.00001));\n"
        "        vec3 lutNorm = clamp((col - uLutDomainMin) / domSpan, 0.0, 1.0);\n"
        "        vec3 lutCoord = (lutNorm * (uLutSize - 1.0) + 0.5) / uLutSize;\n"
        "        vec3 lutCol = clamp(texture(uLutTex, lutCoord).rgb, 0.0, 1.0);\n"
        "        col = mix(col, lutCol, clamp(uLutIntensity, 0.0, 1.0));\n"
        "    }\n"
        "\n"
        "    if (uShowPixelGrid != 0) {\n"
        "        bool gx = (ix - (ix / 3) * 3) == 0;\n"
        "        bool gy = (iy - (iy / 3) * 3) == 0;\n"
        "        if (gx || gy) {\n"
        "            col *= (gx && gy) ? 0.80 : 0.88;\n"
        "        }\n"
        "    }\n"
        "\n"
        "    if (uCompareMode == 3) {\n"
        "        if (ix + 1 >= splitX && ix <= splitX + 1) {\n"
        "            col = vec3(250.0 / 255.0);\n"
        "        } else if (ix < splitX) {\n"
        "            col = baseSample.rgb;\n"
        "        }\n"
        "    }\n"
        "\n"
        "    FragColor = vec4(clamp(col, 0.0, 1.0), baseSample.a);\n"
        "}\n"
    )


def save_starter_frag_outside_repo(
    path: Path,
    *,
    source: str | None = None,
    repo_root: Path = REPO_ROOT,
) -> Path:
    """Export a starter GLSL 3.30 .frag shader strictly outside the Git repository."""
    target = check_safe_sandbox_output_path(path, repo_root=repo_root)
    glsl_text = format_starter_custom_frag_shader() if source is None else str(source)
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(glsl_text, encoding="utf-8", newline="\n")
    os.replace(tmp, target)
    return target


def compute_hot_reload_signature(
    sprite_folder: str,
    lut_paths: Sequence[str] = (),
    custom_glsl_paths: Sequence[str] | str = (),
    *,
    custom_glsl_path: str = "",
) -> tuple[Any, ...]:
    """Return a deterministic mtime/size/CRC snapshot for PNG sprites, .cube LUTs, and .frag shaders."""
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

    frag_inputs: list[str] = []
    if isinstance(custom_glsl_paths, (str, Path)):
        if str(custom_glsl_paths):
            frag_inputs.append(str(custom_glsl_paths))
    else:
        for gp in custom_glsl_paths:
            if gp:
                frag_inputs.append(str(gp))
    if custom_glsl_path:
        frag_inputs.append(str(custom_glsl_path))

    glsl_entries: list[tuple[str, int, int, int]] = []
    for gp in frag_inputs:
        p = Path(gp)
        try:
            if p.is_file():
                st = p.stat()
                crc = (zlib.crc32(p.read_bytes()) & 0xFFFFFFFF) if st.st_size <= 65536 else 0
                glsl_entries.append((str(p), int(st.st_mtime_ns), int(st.st_size), crc))
        except OSError:
            pass

    return (tuple(sprite_entries), tuple(lut_entries), tuple(glsl_entries))


def find_toybox_binary(build_dir: Path | None = None) -> Path | None:
    exe_name = "captain-hd2d-toybox.exe" if os.name == "nt" else "captain-hd2d-toybox"
    candidates: list[Path] = []
    if build_dir is not None:
        candidates.append(Path(build_dir) / exe_name)
    else:
        env_exe = os.environ.get("CAPTAIN_TOYBOX_EXE", "").strip()
        if env_exe:
            candidates.append(Path(env_exe))
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR", "")
    if env_dir:
        candidates.append(Path(env_dir) / exe_name)
    candidates.extend([
        REPO_ROOT / "build" / "w" / "rel" / exe_name,
        REPO_ROOT / "build" / "w" / "dbg" / exe_name,
        REPO_ROOT / "build" / "rel" / exe_name,
        REPO_ROOT / "build" / "dbg" / exe_name,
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
    """Decode a small sprite PNG (<=256x256) to packed RGBA8888 using PySide6.QtGui.QImage."""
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


def _clamp_u8(val: float) -> int:
    return max(0, min(255, int(round(val))))


def _apply_fallback_look_to_bgr(bgr: tuple[int, int, int], look: dict[str, Any] | None) -> tuple[int, int, int]:
    if not look:
        return bgr
    amb_r = float(look.get("ambient_r", 1.0))
    amb_g = float(look.get("ambient_g", 1.0))
    amb_b = float(look.get("ambient_b", 1.0))
    contrast = float(look.get("contrast", 1.0))
    saturation = float(look.get("saturation", 1.0))
    warmth = float(look.get("warmth", 0.0))
    flood = float(look.get("floodlight_intensity", 0.35))

    bloom = float(look.get("bloom_intensity", 0.32))
    gain = 0.88 + min(0.45, max(0.0, flood) * 0.14) + (bloom - 0.32) * 0.05
    r = ((bgr[2] / 255.0) * amb_r * gain - 0.5) * contrast + 0.5
    g = ((bgr[1] / 255.0) * amb_g * gain - 0.5) * contrast + 0.5
    b = ((bgr[0] / 255.0) * amb_b * gain - 0.5) * contrast + 0.5
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    r = lum + (r - lum) * saturation + warmth * 0.10
    g = lum + (g - lum) * saturation + warmth * 0.02
    b = lum + (b - lum) * saturation - warmth * 0.10
    return (_clamp_u8(b * 255.0), _clamp_u8(g * 255.0), _clamp_u8(r * 255.0))


def _write_rgb24_bmp(
    path: Path,
    width: int,
    height: int,
    look: dict[str, Any] | None = None,
    *,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
) -> None:
    """Write an uncompressed 24-bit BMP placeholder frame using stdlib only."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    w = max(1, int(width))
    h = max(1, int(height))
    row_stride = (w * 3 + 3) & ~3
    pixel_size = row_stride * h
    file_size = 54 + pixel_size

    is_classic_flat = compare_mode == "classic_original"
    eff_look = None if is_classic_flat else look
    if is_classic_flat:
        sky_bgr = (245, 148, 66)
        turf_bgr = (41, 163, 20)
        line_bgr = (240, 240, 240)
    else:
        sky_bgr = _apply_fallback_look_to_bgr((168, 88, 40), eff_look)
        turf_bgr = _apply_fallback_look_to_bgr((48, 118, 34), eff_look)
        line_bgr = _apply_fallback_look_to_bgr((240, 240, 240), eff_look)
    rain_density = float(eff_look.get("rain_density", 0.0)) if eff_look else 0.0
    snow_density = float(eff_look.get("snow_density", 0.0)) if eff_look else 0.0
    horizon_haze = float(eff_look.get("horizon_haze", 0.14)) if eff_look else 0.0
    raw_mood = str((eff_look or {}).get("weather_mood") or "clear_day")
    if raw_mood == "snow" or snow_density > 0.2:
        frost = max(0.25 if raw_mood == "snow" else 0.0, snow_density * 0.65)
        turf_bgr = (
            _clamp_u8(turf_bgr[0] + frost * 52.0),
            _clamp_u8(turf_bgr[1] + frost * 34.0),
            _clamp_u8(turf_bgr[2] + frost * 32.0),
        )
    if horizon_haze > 0.01:
        if raw_mood in ("golden_sunset", "sunset"):
            haze_bgr = (98, 158, 244)
        elif raw_mood in ("night_floodlight", "night"):
            haze_bgr = (96, 56, 36)
        elif raw_mood in ("rain_derby", "rain"):
            haze_bgr = (132, 108, 88)
        elif raw_mood == "snow":
            haze_bgr = (242, 220, 198)
        else:
            haze_bgr = (242, 208, 174)
        hz_k = min(0.45, max(0.0, horizon_haze) * 0.42)
        sky_bgr = (
            _clamp_u8(sky_bgr[0] + (haze_bgr[0] - sky_bgr[0]) * hz_k),
            _clamp_u8(sky_bgr[1] + (haze_bgr[1] - sky_bgr[1]) * hz_k),
            _clamp_u8(sky_bgr[2] + (haze_bgr[2] - sky_bgr[2]) * hz_k),
        )
    rain_bgr = (
        min(255, sky_bgr[0] + 55),
        min(255, sky_bgr[1] + 55),
        min(255, sky_bgr[2] + 55),
    )
    snow_bgr = (255, 244, 236)

    buf = bytearray(pixel_size)
    cam_view = normalize_camera_view(str((look or {}).get("camera_view") or "ct2_eye_level"))
    is_eye_level = cam_view == "ct2_eye_level"
    tilt_deg = _clamp_float(float((look or {}).get("tilt_deg", 24.0)), 0.0, 45.0)
    fov_deg = _clamp_float(float((look or {}).get("fov_deg", 42.0)), 25.0, 75.0)
    tilt_shift = 0 if compare_mode == "classic_original" else int(round((24.0 - tilt_deg) * (h / 360.0) * (0.25 if is_eye_level else 0.55)))
    base_sky_bottom = (h - int(round(h * 0.48))) if is_eye_level else (h - (h // 3))
    sky_start_from_bottom = max(h // 4, min(h - max(4, h // 6), base_sky_bottom + tilt_shift))
    cx = w // 2
    scene_line_shift = {
        "dribble": 0,
        "duel_clash": int(round(w * 0.02)),
        "special_shot": -int(round(w * 0.16)),
        "ball_flight": -int(round(w * 0.09)),
        "keeper_save": -int(round(w * 0.24)),
        "goal_celebration": -int(round(w * 0.20)),
        "penalty_kick": -int(round(w * 0.22)),
        "story_cutscene": int(round(w * 0.05)),
    }[scene_arg]
    fov_shift = 0 if compare_mode == "classic_original" else int(round((fov_deg - 42.0) * (w / 640.0) * 0.25))
    scene_cx = max(2, min(w - 3, cx + scene_line_shift + fov_shift))
    if compare_mode == "depth_map":
        focal = _clamp_float(float((look or {}).get("focal_distance", 0.52)), 0.0, 1.0)
        near_fall = max(0.02, _clamp_float(float((look or {}).get("near_falloff", 0.22)), 0.02, 1.0))
        far_fall = max(0.02, _clamp_float(float((look or {}).get("far_falloff", 0.24)), 0.02, 1.0))
        deadzone = max(0.032, min(0.060, 0.032 + 0.045 * min(near_fall, far_fall)))
        for row_idx in range(h):
            row_off = row_idx * row_stride
            v = float(h - 1 - row_idx) / float(max(1, h - 1))
            d = sample_scene_depth_fallback_at_uv(look or {}, 0.5, v, showcase_scene=scene_arg)
            dist = d - focal
            abs_dist = abs(dist)
            if abs_dist <= deadzone:
                heat = (118, 226, 28)  # BGR emerald
            elif dist < 0.0:
                t = min(1.0, (-dist - deadzone) / near_fall)
                heat = (_clamp_u8(32), _clamp_u8((0.68 - 0.50 * t) * 240.0), 242)  # BGR amber-red
            else:
                t = min(1.0, (dist - deadzone) / far_fall)
                heat = (242, _clamp_u8((0.82 - 0.50 * t) * 240.0), 28)  # BGR cyan-blue
            for x in range(w):
                px = row_off + x * 3
                if abs(x - scene_cx) <= 1 and v >= 0.28:
                    buf[px] = min(255, heat[0] + 45)
                    buf[px + 1] = min(255, heat[1] + 45)
                    buf[px + 2] = min(255, heat[2] + 45)
                else:
                    buf[px] = heat[0]
                    buf[px + 1] = heat[1]
                    buf[px + 2] = heat[2]
    elif compare_mode == "side_by_side":
        classic_sky_bgr = (245, 148, 66)
        classic_turf_bgr = (41, 163, 20)
        classic_line_bgr = (240, 240, 240)
        half_w = w // 2
        left_cx = max(0, min(half_w - 1, half_w // 2 + scene_line_shift // 2))
        right_cx = max(half_w, min(w - 1, half_w + (w - half_w) // 2 + scene_line_shift // 2))
        div_bgr = (238, 232, 228)
        for row_idx in range(h):
            row_off = row_idx * row_stride
            is_sky = row_idx >= sky_start_from_bottom
            for x in range(w):
                px = row_off + x * 3
                if w >= 2 and half_w > 0 and x in (half_w - 1, half_w):
                    bgr = div_bgr
                elif x < half_w:
                    if not is_sky and abs(x - left_cx) <= 1:
                        bgr = classic_line_bgr
                    else:
                        bgr = classic_sky_bgr if is_sky else classic_turf_bgr
                else:
                    if snow_density > 0.15 and ((x * 11 + row_idx * 5) % 41 == 0) and ((row_idx + x) % 4 < 2):
                        bgr = snow_bgr
                    elif rain_density > 0.15 and ((x * 7 + row_idx * 3) % 29 == 0) and (row_idx % 5 < 3):
                        bgr = rain_bgr
                    elif not is_sky and abs(x - right_cx) <= 1:
                        bgr = line_bgr
                    else:
                        bgr = sky_bgr if is_sky else turf_bgr
                buf[px] = bgr[0]
                buf[px + 1] = bgr[1]
                buf[px + 2] = bgr[2]
    else:
        # Bottom-up BGR rows: pitch green, sky + stadium horizon, perspective stripes / pitch line, optional rain streaks.
        for row_idx in range(h):
            row_off = row_idx * row_stride
            is_sky = row_idx >= sky_start_from_bottom
            if is_eye_level and not is_sky:
                ground_v = float(sky_start_from_bottom - 1 - row_idx) / float(max(1, sky_start_from_bottom))
                band = int(1.15 / max(0.08, 0.10 + ground_v * 0.90)) & 1
                row_turf = (
                    turf_bgr
                    if band == 0
                    else (max(0, turf_bgr[0] - 8), max(0, turf_bgr[1] - 18), max(0, turf_bgr[2] - 6))
                )
                base_bgr = row_turf
            else:
                base_bgr = sky_bgr if is_sky else turf_bgr
            for x in range(w):
                px = row_off + x * 3
                if snow_density > 0.15 and ((x * 11 + row_idx * 5) % 41 == 0) and ((row_idx + x) % 4 < 2):
                    bgr = snow_bgr
                elif rain_density > 0.15 and ((x * 7 + row_idx * 3) % 29 == 0) and (row_idx % 5 < 3):
                    bgr = rain_bgr
                elif not is_sky and abs(x - scene_cx) <= 1:
                    bgr = line_bgr
                else:
                    bgr = base_bgr
                buf[px] = bgr[0]
                buf[px + 1] = bgr[1]
                buf[px + 2] = bgr[2]

        # Distinct deterministic scene marker silhouette in fallback mode so all 8 scenes render uniquely.
        scene_markers_source: dict[str, tuple[tuple[float, float, float, float, tuple[int, int, int]], ...]] = (
            {
                "dribble": (
                    (0.50, 0.45, 0.14, 0.45, (236, 124, 32)),
                    (0.60, 0.80, 0.08, 0.11, (245, 245, 245)),
                    (0.82, 0.46, 0.08, 0.19, (52, 48, 216)),
                ),
                "duel_clash": (
                    (0.38, 0.45, 0.14, 0.45, (236, 124, 32)),
                    (0.64, 0.46, 0.14, 0.43, (52, 48, 216)),
                    (0.51, 0.72, 0.09, 0.11, (118, 220, 252)),
                ),
                "special_shot": (
                    (0.34, 0.44, 0.15, 0.46, (236, 124, 32)),
                    (0.66, 0.56, 0.10, 0.14, (72, 186, 252)),
                ),
                "ball_flight": (
                    (0.27, 0.48, 0.14, 0.43, (236, 124, 32)),
                    (0.56, 0.42, 0.09, 0.12, (245, 245, 245)),
                    (0.74, 0.46, 0.10, 0.26, (52, 48, 216)),
                ),
                "keeper_save": (
                    (0.62, 0.42, 0.15, 0.36, (36, 184, 240)),
                    (0.46, 0.58, 0.09, 0.12, (255, 224, 136)),
                    (0.22, 0.58, 0.12, 0.35, (236, 124, 32)),
                ),
                "goal_celebration": (
                    (0.41, 0.43, 0.14, 0.44, (236, 124, 32)),
                    (0.79, 0.62, 0.08, 0.10, (245, 245, 245)),
                    (0.68, 0.48, 0.10, 0.28, (36, 184, 240)),
                ),
                "penalty_kick": (
                    (0.29, 0.47, 0.14, 0.44, (236, 124, 32)),
                    (0.47, 0.76, 0.09, 0.12, (245, 245, 245)),
                    (0.68, 0.44, 0.12, 0.31, (36, 184, 240)),
                ),
                "story_cutscene": (
                    (0.35, 0.46, 0.14, 0.44, (236, 124, 32)),
                    (0.67, 0.46, 0.14, 0.43, (52, 48, 216)),
                    (0.51, 0.80, 0.08, 0.11, (245, 245, 245)),
                ),
            }
            if is_eye_level
            else {
                "dribble": (
                    (0.46, 0.56, 0.04, 0.13, (236, 124, 32)),
                    (0.56, 0.65, 0.03, 0.05, (245, 245, 245)),
                    (0.67, 0.43, 0.03, 0.10, (52, 48, 216)),
                ),
                "duel_clash": (
                    (0.39, 0.57, 0.05, 0.14, (236, 124, 32)),
                    (0.59, 0.54, 0.05, 0.14, (52, 48, 216)),
                    (0.49, 0.56, 0.04, 0.06, (118, 220, 252)),
                ),
                "special_shot": (
                    (0.30, 0.57, 0.04, 0.14, (236, 124, 32)),
                    (0.54, 0.46, 0.03, 0.11, (52, 48, 216)),
                    (0.66, 0.44, 0.05, 0.07, (72, 186, 252)),
                ),
                "ball_flight": (
                    (0.24, 0.61, 0.04, 0.13, (236, 124, 32)),
                    (0.50, 0.36, 0.03, 0.06, (245, 245, 245)),
                    (0.62, 0.48, 0.03, 0.10, (52, 48, 216)),
                ),
                "keeper_save": (
                    (0.68, 0.43, 0.05, 0.13, (36, 184, 240)),
                    (0.56, 0.39, 0.03, 0.05, (255, 224, 136)),
                    (0.25, 0.63, 0.05, 0.15, (236, 124, 32)),
                ),
                "goal_celebration": (
                    (0.43, 0.50, 0.05, 0.14, (236, 124, 32)),
                    (0.80, 0.46, 0.03, 0.05, (245, 245, 245)),
                    (0.59, 0.43, 0.03, 0.11, (52, 48, 216)),
                ),
                "penalty_kick": (
                    (0.38, 0.58, 0.04, 0.14, (236, 124, 32)),
                    (0.54, 0.61, 0.03, 0.05, (245, 245, 245)),
                    (0.78, 0.44, 0.04, 0.12, (36, 184, 240)),
                ),
                "story_cutscene": (
                    (0.35, 0.56, 0.05, 0.15, (236, 124, 32)),
                    (0.65, 0.54, 0.05, 0.15, (52, 48, 216)),
                    (0.50, 0.69, 0.03, 0.05, (245, 245, 245)),
                ),
            }
        )
        for mx, my_top, mw, mh, raw_mbgr in scene_markers_source[scene_arg]:
            mbgr = raw_mbgr if is_classic_flat else _apply_fallback_look_to_bgr(raw_mbgr, eff_look)
            x0 = max(0, int(round((mx - mw * 0.5) * w)))
            x1 = min(w, max(x0 + 2, int(round((mx + mw * 0.5) * w))))
            # top-down y -> bottom-up row_idx = h - 1 - y
            y_top_px = max(0, int(round(my_top * h)))
            y_bot_px = min(h, max(y_top_px + 2, int(round((my_top + mh) * h))))
            for y_td in range(y_top_px, y_bot_px):
                row_off = (h - 1 - y_td) * row_stride
                for x in range(x0, x1):
                    px = row_off + x * 3
                    buf[px] = mbgr[0]
                    buf[px + 1] = mbgr[1]
                    buf[px + 2] = mbgr[2]

    file_header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
    info_header = struct.pack("<IIIHHIIIIII", 40, w, h, 1, 24, 0, pixel_size, 2835, 2835, 0, 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(file_header + info_header + bytes(buf))
    os.replace(tmp, path)


_FONT_5X7: dict[str, tuple[str, ...]] = {
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
    "-": ("00000", "00000", "00000", "11111", "00000", "00000", "00000"),
    "_": ("00000", "00000", "00000", "00000", "00000", "00000", "11111"),
    ":": ("00000", "00100", "00100", "00000", "00100", "00100", "00000"),
    ".": ("00000", "00000", "00000", "00000", "00000", "00100", "00100"),
    "/": ("00001", "00010", "00010", "00100", "01000", "01000", "10000"),
    "0": ("01110", "10001", "10011", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00110", "01000", "10000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "11110", "00001", "00001", "10001", "01110"),
    "6": ("00110", "01000", "10000", "11110", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00010", "01100"),
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01110", "10001", "10000", "10000", "10000", "10001", "01110"),
    "D": ("11100", "10010", "10001", "10001", "10001", "10010", "11100"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01110", "10001", "10000", "10111", "10001", "10001", "01110"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("01110", "00100", "00100", "00100", "00100", "00100", "01110"),
    "J": ("00111", "00010", "00010", "00010", "10010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "11011", "10001"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
}


def _decode_bmp_bytes_top_down_bgr24(raw: bytes | bytearray | memoryview) -> tuple[int, int, bytearray]:
    """Decode uncompressed 24/32-bit BMP bytes into a top-down tightly packed BGR24 buffer."""
    mv = memoryview(raw)
    if len(mv) < 54 or bytes(mv[:2]) != b"BM":
        raise ValueError("Invalid BMP header (expected 'BM' signature and >= 54 bytes)")

    pixel_offset, dib_size = struct.unpack_from("<II", mv, 10)
    if dib_size < 40 or pixel_offset < 54:
        raise ValueError(f"Unsupported BMP DIB header: dib={dib_size}, offset={pixel_offset}")

    width, height_signed, planes, bpp, compression = struct.unpack_from("<iiHHI", mv, 18)
    abs_h = abs(height_signed)
    if width <= 0 or abs_h <= 0 or width > 8192 or abs_h > 8192:
        raise ValueError(f"Unsupported BMP dimensions: {width}x{height_signed}")
    if planes != 1 or bpp not in (24, 32):
        raise ValueError(f"Unsupported BMP format: planes={planes}, bpp={bpp}")
    if compression not in (0, 3) or (compression == 3 and bpp != 32):
        raise ValueError(f"Unsupported BMP compression: {compression} at {bpp}bpp")

    bytes_per_px = bpp // 8
    src_stride = (width * bytes_per_px + 3) & ~3
    required_end = pixel_offset + src_stride * abs_h
    if required_end > len(mv):
        raise ValueError(f"Truncated BMP pixel data: need {required_end} bytes, got {len(mv)}")

    dst_stride = width * 3
    out = bytearray(dst_stride * abs_h)
    top_down_src = height_signed < 0

    for y in range(abs_h):
        src_row = y if top_down_src else (abs_h - 1 - y)
        src_off = pixel_offset + src_row * src_stride
        dst_off = y * dst_stride
        if bpp == 24:
            out[dst_off : dst_off + dst_stride] = mv[src_off : src_off + dst_stride]
        else:
            row_mv = mv[src_off : src_off + width * 4]
            for x in range(width):
                si = x * 4
                di = dst_off + x * 3
                out[di] = row_mv[si]
                out[di + 1] = row_mv[si + 1]
                out[di + 2] = row_mv[si + 2]
    return width, abs_h, out


def _read_bmp_top_down_bgr24(bmp_path: Path | str) -> tuple[int, int, bytearray]:
    """Decode an uncompressed 24/32-bit BMP into a top-down tightly packed BGR24 buffer."""
    return _decode_bmp_bytes_top_down_bgr24(Path(bmp_path).read_bytes())


def _write_top_down_bgr24_bmp(path: Path, width: int, height: int, top_down_bgr: bytes | bytearray) -> Path:
    """Write a top-down BGR24 buffer as a standard uncompressed bottom-up 24-bit BMP."""
    w = int(width)
    h = int(height)
    if w <= 0 or h <= 0:
        raise ValueError(f"Invalid BMP output dimensions: {w}x{h}")
    src_stride = w * 3
    if len(top_down_bgr) != src_stride * h:
        raise ValueError(f"Expected {src_stride * h} BGR bytes, got {len(top_down_bgr)}")

    dst_stride = (w * 3 + 3) & ~3
    pixel_size = dst_stride * h
    file_size = 54 + pixel_size
    buf = bytearray(pixel_size)
    mv = memoryview(top_down_bgr)
    for y in range(h):
        src_row = h - 1 - y
        src_off = src_row * src_stride
        dst_off = y * dst_stride
        buf[dst_off : dst_off + src_stride] = mv[src_off : src_off + src_stride]

    file_header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, 54)
    info_header = struct.pack("<IIIHHIIIIII", 40, w, h, 1, 24, 0, pixel_size, 2835, 2835, 0, 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(file_header + info_header + bytes(buf))
    os.replace(tmp, path)
    return path


def _fill_rect_bgr24(
    canvas: bytearray,
    canvas_w: int,
    canvas_h: int,
    x: int,
    y: int,
    w: int,
    h: int,
    bgr: tuple[int, int, int],
) -> None:
    x0 = max(0, x)
    y0 = max(0, y)
    x1 = min(canvas_w, x + w)
    y1 = min(canvas_h, y + h)
    if x0 >= x1 or y0 >= y1:
        return
    row_bytes = bytes(bgr) * (x1 - x0)
    stride = canvas_w * 3
    for py in range(y0, y1):
        off = py * stride + x0 * 3
        canvas[off : off + len(row_bytes)] = row_bytes


def _draw_text_5x7_bgr24(
    canvas: bytearray,
    canvas_w: int,
    canvas_h: int,
    x: int,
    y: int,
    text: str,
    bgr: tuple[int, int, int],
    *,
    scale: int = 1,
) -> None:
    sc = max(1, int(scale))
    cursor_x = int(x)
    for ch in text.upper():
        glyph = _FONT_5X7.get(ch, _FONT_5X7[" "])
        for gy, row_bits in enumerate(glyph):
            for gx, bit in enumerate(row_bits):
                if bit == "1":
                    _fill_rect_bgr24(
                        canvas,
                        canvas_w,
                        canvas_h,
                        cursor_x + gx * sc,
                        y + gy * sc,
                        sc,
                        sc,
                        bgr,
                    )
        cursor_x += 6 * sc


def _has_png_encoder() -> bool:
    """Return True if PySide6.QtGui.QImage is importable."""
    try:
        from PySide6.QtGui import QImage  # type: ignore[import-not-found]  # noqa: F401
        return True
    except Exception:
        return False


def _save_bmp_as_png_optional(bmp_path: Path, png_path: Path) -> Path | None:
    """Convert an existing BMP to PNG using PySide6.QtGui.QImage if installed."""
    png_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_png = png_path.with_name(png_path.stem + ".tmp" + png_path.suffix)
    try:
        from PySide6.QtGui import QImage  # type: ignore[import-not-found]
    except Exception:
        return None

    qimg = QImage(str(bmp_path))
    if not qimg.isNull() and qimg.save(str(tmp_png), "PNG"):
        os.replace(tmp_png, png_path)
        return png_path
    if tmp_png.exists():
        tmp_png.unlink(missing_ok=True)
    return None


def build_mood_variant_look(base_look: dict[str, Any], mood: str) -> dict[str, Any]:
    """Create a weather-mood look variant while preserving camera, DoF, shadow toggle, and LUT settings."""
    internal_mood = normalize_weather_mood(mood)
    variant = make_default_look()
    variant.update(base_look)
    base_name = str(base_look.get("look_name") or "sandbox_look").strip()
    variant.update(MOOD_STARTERS[internal_mood])
    variant["weather_mood"] = internal_mood
    if base_name:
        variant["look_name"] = f"{base_name}_{internal_mood}"[:64]
    return variant


def export_mood_contact_sheet_outside_repo(
    out_path: Path,
    look: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    tile_width: int = 320,
    tile_height: int = 180,
    gap: int = 6,
    frame_num: int = 1,
    backend: str = "auto",
    showcase_scene: str = "dribble",
    also_png: bool = True,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Render all 4 weather moods of the active look and compose a 2x2 BMP (and optional PNG) outside Git repo."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    target = check_safe_sandbox_output_path(out_path, repo_root=repo_root)
    tw = max(64, min(1920, int(tile_width)))
    th = max(36, min(1080, int(tile_height)))
    pad = max(0, min(64, int(gap)))

    is_png_target = target.suffix.lower() == ".png"
    bmp_target = check_safe_sandbox_output_path(target.with_suffix(".bmp"), repo_root=repo_root) if is_png_target else target
    if is_png_target:
        png_target: Path | None = target
    elif also_png:
        png_target = check_safe_sandbox_output_path(target.with_suffix(".png"), repo_root=repo_root)
    else:
        png_target = None

    sheet_w = tw * 2 + pad * 3
    sheet_h = th * 2 + pad * 3
    canvas = bytearray(sheet_w * sheet_h * 3)
    # Dark slate canvas (#10141c -> BGR 28, 20, 16)
    _fill_rect_bgr24(canvas, sheet_w, sheet_h, 0, 0, sheet_w, sheet_h, (28, 20, 16))

    merged_base = make_default_look()
    merged_base.update(look)
    variants_meta: list[dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_toybox_sheet_") as tmp:
        tdir = Path(tmp)
        for idx, mood in enumerate(MOOD_CONTACT_SHEET_ORDER):
            variant = build_mood_variant_look(merged_base, mood)
            tile_bmp = tdir / f"tile_{idx}_{mood}.bmp"
            stats = render_toybox_bmp(
                toybox_exe,
                variant,
                variant,
                compare_mode="slot_a",
                showcase_scene=scene_arg,
                frame_num=frame_num,
                width=tw,
                height=th,
                backend=backend,
                lut_override=str(variant.get("lut_cube_path") or ""),
                sprite_folder=str(variant.get("sprite_folder_override") or ""),
                out_bmp=tile_bmp,
            )
            rw, rh, tile_bgr = _read_bmp_top_down_bgr24(tile_bmp)
            if rw != tw or rh != th:
                raise RuntimeError(f"Unexpected tile dimensions for {mood}: {rw}x{rh} != {tw}x{th}")

            col = idx % 2
            row = idx // 2
            ox = pad + col * (tw + pad)
            oy = pad + row * (th + pad)

            if pad >= 2:
                _fill_rect_bgr24(canvas, sheet_w, sheet_h, ox - 1, oy - 1, tw + 2, th + 2, (72, 56, 44))

            src_stride = tw * 3
            dst_stride = sheet_w * 3
            tile_mv = memoryview(tile_bgr)
            for ty in range(th):
                src_off = ty * src_stride
                dst_off = (oy + ty) * dst_stride + ox * 3
                canvas[dst_off : dst_off + src_stride] = tile_mv[src_off : src_off + src_stride]

            label = MOOD_DISPLAY_LABELS.get(mood, mood.upper())
            text_scale = 2 if tw >= 280 else 1
            badge_w = min(tw - 8, len(label) * 6 * text_scale + 10)
            badge_h = 7 * text_scale + 8
            _fill_rect_bgr24(canvas, sheet_w, sheet_h, ox + 4, oy + 4, badge_w, badge_h, (24, 18, 14))
            _draw_text_5x7_bgr24(
                canvas,
                sheet_w,
                sheet_h,
                ox + 9,
                oy + 8,
                label,
                (250, 238, 210),
                scale=text_scale,
            )
            variants_meta.append({"mood": mood, "label": label, "stats": stats})

    _write_top_down_bgr24_bmp(bmp_target, sheet_w, sheet_h, canvas)
    png_written: Path | None = None
    if png_target is not None:
        png_written = _save_bmp_as_png_optional(bmp_target, png_target)
        if is_png_target and png_written is None:
            raise RuntimeError("PNG contact sheet export requires PySide6.QtGui.QImage")

    return {
        "ok": True,
        "bmp_path": str(bmp_target),
        "png_path": str(png_written) if png_written is not None else None,
        "width": sheet_w,
        "height": sheet_h,
        "tile_width": tw,
        "tile_height": th,
        "showcase_scene": scene_arg,
        "moods": list(MOOD_CONTACT_SHEET_ORDER),
        "variants": variants_meta,
    }


def export_resolve_look_bundle_outside_repo(
    bundle_dir: Path,
    look: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    still_width: int = 1280,
    still_height: int = 720,
    lut_size: int = 17,
    frame_num: int = 1,
    backend: str = "auto",
    showcase_scene: str = "dribble",
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Export a self-contained DaVinci Resolve grading bundle strictly outside the Git repository."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    target_dir = check_safe_sandbox_output_path(bundle_dir, repo_root=repo_root)
    sw = max(160, min(1920, int(still_width)))
    sh = max(90, min(1080, int(still_height)))

    merged_look = make_default_look()
    merged_look.update(look)

    spec_path = check_safe_sandbox_output_path(target_dir / "look_spec.json", repo_root=repo_root)
    cube_path = check_safe_sandbox_output_path(target_dir / "grade.cube", repo_root=repo_root)
    cdl_path = check_safe_sandbox_output_path(target_dir / "grade.cdl", repo_root=repo_root)
    still_path = check_safe_sandbox_output_path(target_dir / "toybox_still.bmp", repo_root=repo_root)
    readme_path = check_safe_sandbox_output_path(target_dir / "README_RESOLVE.txt", repo_root=repo_root)

    target_dir.mkdir(parents=True, exist_ok=True)
    saved_spec = save_look_json_outside_repo(spec_path, merged_look, repo_root=repo_root)
    saved_cube = save_cube_lut_outside_repo(cube_path, merged_look, size=lut_size, repo_root=repo_root)
    saved_cdl = save_cdl_outside_repo(cdl_path, merged_look, repo_root=repo_root)

    still_tmp = still_path.with_suffix(".bmp.tmp")
    still_stats = render_toybox_bmp(
        toybox_exe,
        merged_look,
        merged_look,
        compare_mode="slot_a",
        showcase_scene=scene_arg,
        frame_num=frame_num,
        width=sw,
        height=sh,
        backend=backend,
        lut_override=str(merged_look.get("lut_cube_path") or ""),
        sprite_folder=str(merged_look.get("sprite_folder_override") or ""),
        out_bmp=still_tmp,
    )
    os.replace(still_tmp, still_path)

    look_name = str(merged_look.get("look_name") or "sandbox_look")
    mood = str(merged_look.get("weather_mood") or "clear_day")
    readme_text = "\n".join(
        [
            f"Captain Tsubasa II HD-2D Look-Dev Toybox — DaVinci Resolve Bundle ({look_name})",
            "=" * 74,
            "",
            f"Look Name    : {look_name}",
            f"Weather Mood : {mood}",
            f"Reference    : toybox_still.bmp ({sw}x{sh} uncompressed 24-bit BMP)",
            f"3D LUT       : grade.cube ({max(2, min(33, int(lut_size)))}^3 DaVinci .cube)",
            "ASC-CDL      : grade.cdl (ASC CDL v1.01 XML)",
            "Toybox Spec  : look_spec.json (full camera, DoF, shadow & mood preset)",
            "",
            "1. Grade in DaVinci Resolve:",
            "   - Import toybox_still.bmp into the Media Pool and place it on a Timeline.",
            "   - Open the Color page and either load grade.cube as a 3D LUT or import",
            "     grade.cdl (Color -> Color Decision List / Import CDL) as your starting grade.",
            "   - Adjust Lift/Gamma/Gain, Slope/Offset/Power, or Saturation as desired.",
            "",
            "2. Roundtrip Back into the HD-2D Toybox:",
            "   - Export a 3D .cube LUT (17x17 or 33x33) from Resolve and click",
            "     'Load .cube LUT...' in the Toybox.",
            "   - Or export an ASC-CDL (.cdl) from Resolve and click 'Import .cdl XML...'",
            "     in the Toybox to map Slope/Offset/Power/Saturation directly onto sliders.",
            "",
            "Note: Keep all sandbox packs, LUTs, and stills outside the Git repository.",
            "",
        ]
    )
    readme_tmp = readme_path.with_suffix(".txt.tmp")
    readme_tmp.write_text(readme_text, encoding="utf-8", newline="\n")
    os.replace(readme_tmp, readme_path)

    return {
        "ok": True,
        "bundle_dir": str(target_dir),
        "files": {
            "look_spec": str(saved_spec),
            "grade_cube": str(saved_cube),
            "grade_cdl": str(saved_cdl),
            "toybox_still": str(still_path),
            "readme": str(readme_path),
        },
        "still_width": sw,
        "still_height": sh,
        "showcase_scene": scene_arg,
        "still_stats": still_stats,
    }


def resolve_export_resolution(spec: str | tuple[int, int] | list[int] | None = None) -> tuple[int, int]:
    """Resolve an export resolution label or (width, height) pair into clamped (width, height)."""
    if spec is None:
        return EXPORT_RESOLUTIONS[DEFAULT_EXPORT_RESOLUTION_LABEL]
    if isinstance(spec, (tuple, list)):
        if len(spec) != 2:
            raise ValueError(f"Expected (width, height) resolution pair, got {spec!r}")
        return max(64, min(1920, int(spec[0]))), max(36, min(1080, int(spec[1])))
    text = str(spec).strip()
    if text in EXPORT_RESOLUTIONS:
        return EXPORT_RESOLUTIONS[text]
    for label, wh in EXPORT_RESOLUTIONS.items():
        if text == f"{wh[0]}x{wh[1]}" or text.lower() == label.lower():
            return wh
    m = re.fullmatch(r"(\d+)\s*[xX]\s*(\d+)(?:\s*\([^)]*\))?", text)
    if m:
        w = int(m.group(1))
        h = int(m.group(2))
        if 64 <= w <= 1920 and 36 <= h <= 1080:
            return w, h
    raise ValueError(
        f"Unsupported export resolution {spec!r}; expected one of {tuple(EXPORT_RESOLUTIONS)} or WxH"
    )


def export_rendered_still_outside_repo(
    out_path: Path,
    look_a: dict[str, Any],
    look_b: dict[str, Any] | None = None,
    *,
    toybox_exe: Path | None = None,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    split_ratio: float = 0.5,
    frame_num: int = 1,
    width: int = 1920,
    height: int = 1080,
    backend: str = "auto",
    bursts: Sequence[str] = (),
    lut_override: str = "",
    custom_glsl_override: str = "",
    sprite_folder: str = "",
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Render a BMP or PNG still frame at the requested resolution strictly outside Git."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    target = check_safe_sandbox_output_path(out_path, repo_root=repo_root)
    ext = target.suffix.lower()
    if ext not in (".bmp", ".png"):
        raise ValueError(f"Unsupported still export format {target.suffix!r}; expected .bmp or .png")

    sw = max(64, min(1920, int(width)))
    sh = max(36, min(1080, int(height)))
    is_png = ext == ".png"
    if is_png and not _has_png_encoder():
        raise RuntimeError("PNG still export requires PySide6.QtGui.QImage")

    merged_a = make_default_look()
    merged_a.update(look_a)
    merged_b = make_default_look()
    merged_b.update(look_b if look_b is not None else merged_a)
    active_for_assets = merged_b if compare_mode == "slot_b" else merged_a
    eff_lut = lut_override or str(active_for_assets.get("lut_cube_path") or "")
    eff_spr = sprite_folder or str(active_for_assets.get("sprite_folder_override") or "")

    if is_png:
        with tempfile.TemporaryDirectory(prefix="captain_toybox_still_") as tmp:
            tmp_bmp = Path(tmp) / "still.bmp"
            stats = render_toybox_bmp(
                toybox_exe,
                merged_a,
                merged_b,
                compare_mode=compare_mode,
                showcase_scene=scene_arg,
                split_ratio=split_ratio,
                frame_num=frame_num,
                width=sw,
                height=sh,
                backend=backend,
                bursts=bursts,
                lut_override=eff_lut,
                custom_glsl_override=custom_glsl_override,
                sprite_folder=eff_spr,
                out_bmp=tmp_bmp,
            )
            png_written = _save_bmp_as_png_optional(tmp_bmp, target)
            if png_written is None:
                raise RuntimeError("PNG still export requires PySide6.QtGui.QImage")
    else:
        target.parent.mkdir(parents=True, exist_ok=True)
        tmp_bmp = target.with_name(target.stem + ".tmp.bmp")
        try:
            stats = render_toybox_bmp(
                toybox_exe,
                merged_a,
                merged_b,
                compare_mode=compare_mode,
                showcase_scene=scene_arg,
                split_ratio=split_ratio,
                frame_num=frame_num,
                width=sw,
                height=sh,
                backend=backend,
                bursts=bursts,
                lut_override=eff_lut,
                custom_glsl_override=custom_glsl_override,
                sprite_folder=eff_spr,
                out_bmp=tmp_bmp,
            )
            os.replace(tmp_bmp, target)
        finally:
            if tmp_bmp.exists():
                tmp_bmp.unlink(missing_ok=True)

    return {
        "ok": True,
        "path": str(target),
        "format": "png" if is_png else "bmp",
        "width": sw,
        "height": sh,
        "compare_mode": compare_mode,
        "showcase_scene": scene_arg,
        "frame_num": int(frame_num),
        "requested_backend": str(stats.get("requested_backend") or normalize_toybox_backend(backend)),
        "active_backend": str(stats.get("active_backend") or "cpu"),
        "render_ms": float(stats.get("render_ms", 0.0)),
        "stats": stats,
    }


SEQUENCE_MANIFEST_SCHEMA = "captain.hd2d.toybox_sequence_manifest.v1"


def export_toybox_sequence_outside_repo(
    out_dir: Path,
    look_a: dict[str, Any],
    look_b: dict[str, Any] | None = None,
    *,
    toybox_exe: Path | None = None,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    split_ratio: float = 0.5,
    start_frame: int = 1,
    frame_count: int = 24,
    width: int = 640,
    height: int = 360,
    fps: float = 24.0,
    backend: str = "auto",
    bursts_by_frame: dict[int, Sequence[str]] | None = None,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Render a deterministic BMP image sequence + DaVinci Resolve manifest strictly outside Git."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    target_dir = check_safe_sandbox_output_path(out_dir, repo_root=repo_root)
    count = max(1, min(60, int(frame_count)))
    f_start = max(1, int(start_frame))
    sw = max(64, min(1920, int(width)))
    sh = max(36, min(1080, int(height)))
    fps_val = max(1.0, min(120.0, float(fps)))

    merged_a = make_default_look()
    merged_a.update(look_a)
    merged_b = make_default_look()
    merged_b.update(look_b if look_b is not None else merged_a)

    manifest_path = check_safe_sandbox_output_path(target_dir / "sequence_manifest.json", repo_root=repo_root)
    target_dir.mkdir(parents=True, exist_ok=True)

    active_for_assets = merged_b if compare_mode == "slot_b" else merged_a
    eff_lut = str(active_for_assets.get("lut_cube_path") or "")
    eff_spr = str(active_for_assets.get("sprite_folder_override") or "")

    written_frames: list[Path] = []
    frame_entries: list[dict[str, Any]] = []
    for idx in range(1, count + 1):
        f_num = f_start + idx - 1
        fname = f"seq_{idx:04d}.bmp"
        fpath = check_safe_sandbox_output_path(target_dir / fname, repo_root=repo_root)
        tmp_bmp = fpath.with_suffix(".bmp.tmp")
        frame_bursts = tuple(bursts_by_frame.get(f_num, ())) if bursts_by_frame else ()
        stats = render_toybox_bmp(
            toybox_exe,
            merged_a,
            merged_b,
            compare_mode=compare_mode,
            showcase_scene=scene_arg,
            split_ratio=split_ratio,
            frame_num=f_num,
            width=sw,
            height=sh,
            backend=backend,
            bursts=frame_bursts,
            lut_override=eff_lut,
            sprite_folder=eff_spr,
            out_bmp=tmp_bmp,
        )
        os.replace(tmp_bmp, fpath)
        written_frames.append(fpath)
        frame_entries.append(
            {
                "index": idx,
                "file": fname,
                "frame_num": f_num,
                "stats": stats,
            }
        )

    manifest = {
        "schema": SEQUENCE_MANIFEST_SCHEMA,
        "format_version": 1,
        "sequence_pattern": "seq_%04d.bmp",
        "start_index": 1,
        "end_index": count,
        "frame_count": count,
        "start_frame_num": f_start,
        "fps": fps_val,
        "width": sw,
        "height": sh,
        "compare_mode": compare_mode,
        "showcase_scene": scene_arg,
        "split_ratio": round(float(split_ratio), 4),
        "look_name": str(merged_a.get("look_name") or "sandbox_look"),
        "weather_mood": str(merged_a.get("weather_mood") or "clear_day"),
        "frames": frame_entries,
        "resolve_import_note": (
            f"Import seq_0001.bmp..seq_{count:04d}.bmp in DaVinci Resolve Media Storage "
            "with Frame Display Mode set to Sequence."
        ),
    }
    tmp_manifest = manifest_path.with_suffix(".json.tmp")
    tmp_manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp_manifest, manifest_path)

    return {
        "ok": True,
        "output_dir": str(target_dir),
        "manifest_path": str(manifest_path),
        "frame_count": count,
        "width": sw,
        "height": sh,
        "fps": fps_val,
        "showcase_scene": scene_arg,
        "frames": [str(p) for p in written_frames],
        "manifest": manifest,
    }


CAMERA_SWEEP_SCHEMA = "captain.hd2d.toybox_camera_sweep.v1"
MOOD_MATRIX_SCHEMA = "captain.hd2d.toybox_mood_matrix.v1"


def smoothstep(t: float) -> float:
    """Deterministic cubic Hermite smoothstep in [0.0, 1.0]."""
    try:
        val = float(t)
    except (TypeError, ValueError):
        return 0.0
    if not math.isfinite(val):
        return 0.0
    u = max(0.0, min(1.0, val))
    return u * u * (3.0 - 2.0 * u)


def clamp_camera_keyframe(kf: dict[str, Any]) -> dict[str, float]:
    return {
        "tilt_deg": round(_clamp_finite(kf.get("tilt_deg", 24.0), 0.0, 45.0, 24.0), 4),
        "fov_deg": round(_clamp_finite(kf.get("fov_deg", 42.0), 25.0, 75.0, 42.0), 4),
        "camera_height": round(_clamp_finite(kf.get("camera_height", 1.25), 0.5, 3.0, 1.25), 4),
        "zoom": round(_clamp_finite(kf.get("zoom", 1.0), 0.5, 2.0, 1.0), 4),
        "focal_distance": round(_clamp_finite(kf.get("focal_distance", 0.52), 0.0, 1.0, 0.52), 4),
        "aperture_blur": round(_clamp_finite(kf.get("aperture_blur", 0.42), 0.0, 1.0, 0.42), 4),
        "bloom_intensity": round(_clamp_finite(kf.get("bloom_intensity", 0.32), 0.0, 2.0, 0.32), 4),
    }


def make_default_camera_sweep_keyframes(base_look: dict[str, Any]) -> tuple[dict[str, float], dict[str, float]]:
    base = clamp_camera_keyframe(base_look)
    start_kf = clamp_camera_keyframe(
        {
            **base,
            "tilt_deg": base["tilt_deg"] - 6.0,
            "fov_deg": base["fov_deg"] - 4.0,
            "focal_distance": base["focal_distance"] - 0.08,
        }
    )
    end_kf = clamp_camera_keyframe(
        {
            **base,
            "tilt_deg": base["tilt_deg"] + 8.0,
            "fov_deg": base["fov_deg"] + 6.0,
            "focal_distance": base["focal_distance"] + 0.08,
            "aperture_blur": base["aperture_blur"] + 0.12,
            "bloom_intensity": base["bloom_intensity"] + 0.14,
        }
    )
    return start_kf, end_kf


def interpolate_camera_keyframe(
    start_kf: dict[str, Any],
    end_kf: dict[str, Any],
    t: float,
) -> dict[str, float]:
    a = clamp_camera_keyframe(start_kf)
    b = clamp_camera_keyframe(end_kf)
    s = smoothstep(t)
    return clamp_camera_keyframe({key: a[key] + (b[key] - a[key]) * s for key in a})


def apply_camera_keyframe_to_look(kf: dict[str, Any], look: dict[str, Any]) -> dict[str, Any]:
    out = make_default_look()
    out.update(look)
    out.update(clamp_camera_keyframe(kf))
    return out


def export_camera_sweep_outside_repo(
    out_dir: Path,
    look_a: dict[str, Any],
    look_b: dict[str, Any] | None = None,
    *,
    start_keyframe: dict[str, Any] | None = None,
    end_keyframe: dict[str, Any] | None = None,
    toybox_exe: Path | None = None,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    split_ratio: float = 0.5,
    start_frame: int = 1,
    frame_count: int = 24,
    width: int = 640,
    height: int = 360,
    fps: float = 24.0,
    backend: str = "auto",
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Export an interpolated smoothstep camera-sweep BMP sequence + camera_sweep.json strictly outside Git."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    backend_arg = normalize_toybox_backend(backend)
    target_dir = check_safe_sandbox_output_path(Path(out_dir), repo_root=repo_root)
    if target_dir.is_file():
        raise ValueError(f"Camera sweep target path is an existing file: {target_dir}")

    count = max(1, min(60, int(frame_count)))
    f_start = max(1, int(start_frame))
    sw = max(64, min(1920, int(width)))
    sh = max(36, min(1080, int(height)))
    fps_val = max(1.0, min(120.0, float(fps)))

    merged_a = make_default_look()
    merged_a.update(look_a)
    merged_b = make_default_look()
    merged_b.update(look_b if look_b is not None else merged_a)
    active_base = merged_b if compare_mode == "slot_b" else merged_a
    def_start, def_end = make_default_camera_sweep_keyframes(active_base)
    kf_start = clamp_camera_keyframe(start_keyframe) if start_keyframe is not None else def_start
    kf_end = clamp_camera_keyframe(end_keyframe) if end_keyframe is not None else def_end

    manifest_path = check_safe_sandbox_output_path(target_dir / "camera_sweep.json", repo_root=repo_root)
    if toybox_exe is not None and Path(toybox_exe).is_file():
        with tempfile.TemporaryDirectory(prefix="captain_toybox_sweep_") as tmp:
            tdir = Path(tmp)
            path_a = tdir / "look_a.json"
            path_b = tdir / "look_b.json"
            path_a.write_text(json.dumps(_native_cli_look_payload(merged_a)), encoding="utf-8")
            path_b.write_text(json.dumps(_native_cli_look_payload(merged_b)), encoding="utf-8")
            cmd = [
                str(toybox_exe),
                "--export-camera-sweep",
                str(target_dir),
                "--look",
                str(path_a),
                "--look-b",
                str(path_b),
                "--compare",
                compare_mode,
                "--scene",
                scene_arg,
                "--split-ratio",
                f"{split_ratio:.4f}",
                "--backend",
                backend_arg,
                "--frame",
                str(f_start),
                "--width",
                str(sw),
                "--height",
                str(sh),
                "--sweep-frames",
                str(count),
                "--sweep-fps",
                f"{fps_val:.4f}",
                "--sweep-start-tilt",
                f"{kf_start['tilt_deg']:.4f}",
                "--sweep-end-tilt",
                f"{kf_end['tilt_deg']:.4f}",
                "--sweep-start-fov",
                f"{kf_start['fov_deg']:.4f}",
                "--sweep-end-fov",
                f"{kf_end['fov_deg']:.4f}",
                "--sweep-start-height",
                f"{kf_start['camera_height']:.4f}",
                "--sweep-end-height",
                f"{kf_end['camera_height']:.4f}",
                "--sweep-start-zoom",
                f"{kf_start['zoom']:.4f}",
                "--sweep-end-zoom",
                f"{kf_end['zoom']:.4f}",
                "--sweep-start-focal",
                f"{kf_start['focal_distance']:.4f}",
                "--sweep-end-focal",
                f"{kf_end['focal_distance']:.4f}",
                "--sweep-start-dof",
                f"{kf_start['aperture_blur']:.4f}",
                "--sweep-end-dof",
                f"{kf_end['aperture_blur']:.4f}",
                "--sweep-start-bloom",
                f"{kf_start['bloom_intensity']:.4f}",
                "--sweep-end-bloom",
                f"{kf_end['bloom_intensity']:.4f}",
                "--repo-root",
                str(repo_root),
            ]
            eff_lut = str(active_base.get("lut_cube_path") or "").strip()
            if eff_lut and Path(eff_lut).is_file():
                cmd.extend(["--lut", eff_lut])
            eff_frag = (
                ""
                if compare_mode in ("classic_original", "depth_map")
                else str(active_base.get("custom_glsl_path") or "").strip()
            )
            if eff_frag and Path(eff_frag).is_file():
                cmd.extend(["--custom-glsl", eff_frag])
            eff_spr = str(active_base.get("sprite_folder_override") or "").strip()
            if eff_spr:
                for slot, spr_w, spr_h, raw_p in scan_sprite_folder_overrides(Path(eff_spr), tdir):
                    cmd.extend(["--sprite-rgba", str(slot), str(spr_w), str(spr_h), str(raw_p)])
            startupinfo = None
            if os.name == "nt":
                startupinfo = subprocess.STARTUPINFO()
                startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startupinfo.wShowWindow = 0
            proc = subprocess.run(
                cmd,
                cwd=str(repo_root),
                startupinfo=startupinfo,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=60,
            )
            if proc.returncode != 0:
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --export-camera-sweep failed")
            doc = json.loads(proc.stdout.strip().splitlines()[-1])
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            frames_written = [str(target_dir / str(f["file"])) for f in manifest.get("frames", ())]
            return {
                **doc,
                "backend": "native_cli",
                "frames": frames_written,
                "manifest": manifest,
            }

    target_dir.mkdir(parents=True, exist_ok=True)
    written_frames: list[Path] = []
    frame_entries: list[dict[str, Any]] = []
    for idx in range(count):
        t = 0.0 if count <= 1 else float(idx) / float(count - 1)
        s_t = smoothstep(t)
        kf = interpolate_camera_keyframe(kf_start, kf_end, t)
        frame_look_a = apply_camera_keyframe_to_look(kf, merged_a)
        frame_look_b = apply_camera_keyframe_to_look(kf, merged_b) if compare_mode == "slot_b" else merged_b
        f_num = f_start + idx
        fname = f"sweep_{idx + 1:04d}.bmp"
        fpath = check_safe_sandbox_output_path(target_dir / fname, repo_root=repo_root)
        tmp_bmp = fpath.with_suffix(".bmp.tmp")
        _write_rgb24_bmp(
            tmp_bmp,
            sw,
            sh,
            look=frame_look_b if compare_mode == "slot_b" else frame_look_a,
            compare_mode=compare_mode,
            showcase_scene=scene_arg,
        )
        os.replace(tmp_bmp, fpath)
        written_frames.append(fpath)
        frame_hash = zlib.crc32(fpath.read_bytes()) & 0xFFFFFFFF
        frame_entries.append(
            {
                "index": idx + 1,
                "file": fname,
                "frame_num": f_num,
                "t": round(t, 6),
                "smooth_t": round(s_t, 6),
                "frame_hash": frame_hash,
                "keyframe": kf,
            }
        )

    active_mood = str(active_base.get("weather_mood") or "clear_day")
    manifest = {
        "schema": CAMERA_SWEEP_SCHEMA,
        "format_version": 1,
        "sequence_pattern": "sweep_%04d.bmp",
        "interpolation": "smoothstep",
        "frame_count": count,
        "start_frame_num": f_start,
        "fps": fps_val,
        "width": sw,
        "height": sh,
        "compare_mode": compare_mode,
        "showcase_scene": scene_arg,
        "weather_mood": active_mood,
        "weather_tod": weather_mood_to_tod(active_mood),
        "active_backend": "cpu",
        "start_keyframe": kf_start,
        "end_keyframe": kf_end,
        "frames": frame_entries,
    }
    tmp_manifest = manifest_path.with_suffix(".json.tmp")
    tmp_manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp_manifest, manifest_path)
    return {
        "ok": True,
        "action": "export_camera_sweep",
        "backend": "python_fallback",
        "output_dir": str(target_dir),
        "manifest_path": str(manifest_path),
        "frame_count": count,
        "width": sw,
        "height": sh,
        "showcase_scene": scene_arg,
        "weather_mood": active_mood,
        "weather_tod": weather_mood_to_tod(active_mood),
        "active_backend": "cpu",
        "frames": [str(p) for p in written_frames],
        "manifest": manifest,
    }


def preset_favorite_id(kind: str, identifier: str) -> str:
    clean_kind = str(kind or "").strip().lower()
    if clean_kind not in ("synth", "external"):
        raise ValueError(f"Unsupported favorite preset kind {kind!r}")
    clean_id = str(identifier or "").strip()
    if not clean_id:
        raise ValueError("Preset favorite identifier cannot be empty")
    return f"{clean_kind}:{clean_id}"


def save_favorites_outside_repo(
    path: Path,
    favorites: Sequence[str] | set[str],
    *,
    repo_root: Path = REPO_ROOT,
) -> Path:
    """Persist toybox preset favorites strictly outside the Git repository."""
    target = check_safe_sandbox_output_path(Path(path), repo_root=repo_root)
    cleaned = sorted({str(x).strip() for x in favorites if str(x).strip()})
    payload = {
        "schema": FAVORITES_SCHEMA,
        "format_version": 1,
        "favorites": cleaned,
    }
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(target.suffix + ".tmp")
    tmp.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp, target)
    return target


def load_favorites_outside_repo(
    path: Path,
    *,
    repo_root: Path = REPO_ROOT,
) -> list[str]:
    """Load toybox preset favorites strictly outside the Git repository."""
    target = check_safe_sandbox_output_path(Path(path), repo_root=repo_root)
    if not target.is_file():
        return []
    raw = json.loads(target.read_text(encoding="utf-8"))
    if not isinstance(raw, dict) or raw.get("schema") != FAVORITES_SCHEMA:
        raise ValueError("Invalid HD-2D Toybox favorites JSON schema")
    items = raw.get("favorites")
    if not isinstance(items, list):
        raise ValueError("Invalid HD-2D Toybox favorites list")
    return sorted({str(x).strip() for x in items if isinstance(x, str) and x.strip()})


def filter_external_preset_entries(
    entries: Sequence[dict[str, Any]],
    *,
    search_text: str = "",
    favorites: set[str] | None = None,
    favorites_only: bool = False,
) -> list[dict[str, Any]]:
    query = str(search_text or "").strip().lower()
    favs = favorites or set()
    out: list[dict[str, Any]] = []
    for entry in entries:
        rel_or_path = str(entry.get("rel_path") or entry.get("path") or entry.get("name") or "")
        fav_id = preset_favorite_id("external", rel_or_path) if rel_or_path else ""
        if favorites_only and fav_id not in favs:
            continue
        if query:
            hay = " ".join(
                [
                    str(entry.get("name") or ""),
                    str(entry.get("label") or ""),
                    str(entry.get("rel_path") or ""),
                    str(entry.get("kind") or ""),
                ]
            ).lower()
            if query not in hay:
                continue
        out.append(entry)
    return out


def filter_synth_preset_names(
    preset_names: Sequence[str],
    *,
    search_text: str = "",
    favorites: set[str] | None = None,
    favorites_only: bool = False,
) -> list[str]:
    query = str(search_text or "").strip().lower()
    favs = favorites or set()
    out: list[str] = []
    for name in preset_names:
        fav_id = preset_favorite_id("synth", name)
        if favorites_only and fav_id not in favs:
            continue
        if query:
            preset_meta = LUT_SYNTH_PRESETS.get(name, {})
            hay = f"{name} {preset_meta.get('title', '')}".lower()
            if query not in hay:
                continue
        out.append(name)
    return out


def export_resolve_reference_bundle_outside_repo(
    bundle_dir: Path,
    look: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    width: int = 1280,
    height: int = 720,
    lut_size: int = 17,
    frame_num: int = 1,
    backend: str = "auto",
    showcase_scene: str = "dribble",
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Export Phase 2.0 DaVinci Resolve reference bundle strictly outside the Git repository."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    backend_arg = normalize_toybox_backend(backend)
    target_dir = check_safe_sandbox_output_path(Path(bundle_dir), repo_root=repo_root)
    if target_dir.is_file():
        raise ValueError(f"Resolve bundle target path is an existing file: {target_dir}")

    sw = max(160, min(1920, int(width)))
    sh = max(90, min(1080, int(height)))
    f_num = max(1, int(frame_num))
    l_sz = max(2, min(33, int(lut_size)))

    merged_look = make_default_look()
    merged_look.update(look)
    merged_look["schema"] = LOOK_SCHEMA
    merged_look["format_version"] = 1

    bundle_filenames = (
        "classic_ref.bmp",
        "hd2d_ref.bmp",
        "depth_ref.bmp",
        "look.cube",
        "look.cdl",
        "camera_sweep.json",
        "resolve_import_guide.txt",
        "resolve_bundle.json",
    )
    for fname in bundle_filenames:
        check_safe_sandbox_output_path(target_dir / fname, repo_root=repo_root)

    if toybox_exe is not None and Path(toybox_exe).is_file():
        with tempfile.TemporaryDirectory(prefix="captain_toybox_resref_") as tmp:
            tmp_look = Path(tmp) / "look.json"
            tmp_look.write_text(json.dumps(_native_cli_look_payload(merged_look), indent=2), encoding="utf-8")
            cmd = [
                str(toybox_exe),
                "--look",
                str(tmp_look),
                "--scene",
                scene_arg,
                "--backend",
                backend_arg,
                "--width",
                str(sw),
                "--height",
                str(sh),
                "--frame",
                str(f_num),
                "--export-resolve-bundle",
                str(target_dir),
                "--repo-root",
                str(repo_root),
            ]
            lut_path = str(merged_look.get("lut_cube_path") or "").strip()
            if lut_path and Path(lut_path).is_file():
                cmd.extend(["--lut", lut_path])
            startupinfo = None
            if os.name == "nt":
                startupinfo = subprocess.STARTUPINFO()
                startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startupinfo.wShowWindow = 0
            proc = subprocess.run(
                cmd,
                cwd=str(repo_root),
                startupinfo=startupinfo,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=60,
            )
            if proc.returncode != 0:
                raise RuntimeError(
                    (proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --export-resolve-bundle failed"
                )
            doc = json.loads(proc.stdout.strip().splitlines()[-1])
            manifest = json.loads((target_dir / "resolve_bundle.json").read_text(encoding="utf-8"))
            return {
                **doc,
                "backend": "native_cli",
                "bundle_dir": str(target_dir),
                "manifest": manifest,
            }

    dir_existed = target_dir.exists()
    target_dir.mkdir(parents=True, exist_ok=True)
    try:
        classic_path = target_dir / "classic_ref.bmp"
        hd2d_path = target_dir / "hd2d_ref.bmp"
        depth_path = target_dir / "depth_ref.bmp"
        cube_path = target_dir / "look.cube"
        cdl_path = target_dir / "look.cdl"
        sweep_path = target_dir / "camera_sweep.json"
        guide_path = target_dir / "resolve_import_guide.txt"
        manifest_path = target_dir / "resolve_bundle.json"

        for bmp_path, cmp_mode in (
            (classic_path, "classic_original"),
            (hd2d_path, "slot_a"),
            (depth_path, "depth_map"),
        ):
            tmp_bmp = bmp_path.with_suffix(".bmp.tmp")
            _write_rgb24_bmp(
                tmp_bmp,
                sw,
                sh,
                look=merged_look,
                compare_mode=cmp_mode,
                showcase_scene=scene_arg,
            )
            os.replace(tmp_bmp, bmp_path)

        save_cube_lut_outside_repo(cube_path, merged_look, size=l_sz, repo_root=repo_root)
        save_cdl_outside_repo(cdl_path, merged_look, repo_root=repo_root)

        kf_start, kf_end = make_default_camera_sweep_keyframes(merged_look)
        sweep_frames = []
        sweep_count = 24
        for idx in range(sweep_count):
            t = float(idx) / float(sweep_count - 1)
            sweep_frames.append(
                {
                    "index": idx + 1,
                    "frame_num": f_num + idx,
                    "t": round(t, 6),
                    "smooth_t": round(smoothstep(t), 6),
                    "keyframe": interpolate_camera_keyframe(kf_start, kf_end, t),
                }
            )
        active_mood = str(merged_look.get("weather_mood") or "clear_day")
        sweep_manifest = {
            "schema": CAMERA_SWEEP_SCHEMA,
            "format_version": 1,
            "interpolation": "smoothstep",
            "frame_count": sweep_count,
            "start_frame_num": f_num,
            "fps": 24.0,
            "width": sw,
            "height": sh,
            "showcase_scene": scene_arg,
            "weather_mood": active_mood,
            "weather_tod": weather_mood_to_tod(active_mood),
            "active_backend": "cpu",
            "start_keyframe": kf_start,
            "end_keyframe": kf_end,
            "frames": sweep_frames,
        }
        tmp_sweep = sweep_path.with_suffix(".json.tmp")
        tmp_sweep.write_text(json.dumps(sweep_manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        os.replace(tmp_sweep, sweep_path)

        look_name = str(merged_look.get("look_name") or "sandbox_look")
        guide_lines = [
            f"Captain Tsubasa II HD-2D Look-Dev Toybox — DaVinci Resolve Reference Bundle ({look_name})",
            "=" * 74,
            "",
            f"Look Name    : {look_name}",
            f"Scene        : {scene_arg}",
            f"Weather Mood : {active_mood} ({weather_mood_to_tod(active_mood)})",
            f"Resolution   : {sw}x{sh} (frame {f_num})",
            "",
            "Bundle Contents:",
            "  - classic_ref.bmp        : Flat ungraded Classic reference frame",
            "  - hd2d_ref.bmp           : Current HD-2D graded target frame",
            "  - depth_ref.bmp          : Optical DoF depth heatmap (emerald=focus, amber=near, blue=far)",
            f"  - look.cube              : 3D LUT ({l_sz}^3 DaVinci .cube)",
            "  - look.cdl               : ASC-CDL v1.01 XML grade",
            "  - camera_sweep.json      : Smoothstep camera turntable keyframe schedule",
            "  - resolve_bundle.json    : Bundle manifest & full Toybox look parameters",
            "",
            "DaVinci Resolve Setup Steps:",
            "  1. Import classic_ref.bmp, hd2d_ref.bmp, and depth_ref.bmp into the Media Pool.",
            "  2. Place classic_ref.bmp on V1 and hd2d_ref.bmp on V2 (or Reference Stills) to compare Classic vs HD-2D.",
            "  3. In the Color page, load look.cube as a 3D LUT or import look.cdl via Color -> Import CDL.",
            "  4. Use depth_ref.bmp as a visual matte guide when tuning DoF blur and haze.",
            "  5. Export updated .cube / .cdl files outside the Git repository to roundtrip into the Toybox.",
            "",
        ]
        tmp_guide = guide_path.with_suffix(".txt.tmp")
        tmp_guide.write_text("\n".join(guide_lines), encoding="utf-8", newline="\n")
        os.replace(tmp_guide, guide_path)

        classic_hash = zlib.crc32(classic_path.read_bytes()) & 0xFFFFFFFF
        hd2d_hash = zlib.crc32(hd2d_path.read_bytes()) & 0xFFFFFFFF
        depth_hash = zlib.crc32(depth_path.read_bytes()) & 0xFFFFFFFF
        manifest_look = dict(merged_look)
        manifest_look["lut_cube_path"] = "look.cube"
        manifest = {
            "schema": RESOLVE_BUNDLE_SCHEMA,
            "format_version": 1,
            "look_name": look_name,
            "width": sw,
            "height": sh,
            "frame_num": f_num,
            "lut_size": l_sz,
            "showcase_scene": scene_arg,
            "weather_mood": active_mood,
            "weather_tod": weather_mood_to_tod(active_mood),
            "active_backend": "cpu",
            "frame_hashes": {
                "classic_ref": classic_hash,
                "hd2d_ref": hd2d_hash,
                "depth_ref": depth_hash,
            },
            "files": {
                "classic_ref": "classic_ref.bmp",
                "hd2d_ref": "hd2d_ref.bmp",
                "depth_ref": "depth_ref.bmp",
                "cube": "look.cube",
                "cdl": "look.cdl",
                "camera_sweep": "camera_sweep.json",
                "import_guide": "resolve_import_guide.txt",
                "manifest": "resolve_bundle.json",
            },
            "look": manifest_look,
        }
        tmp_manifest = manifest_path.with_suffix(".json.tmp")
        tmp_manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        os.replace(tmp_manifest, manifest_path)

        return {
            "ok": True,
            "action": "export_resolve_bundle",
            "backend": "python_fallback",
            "output_dir": str(target_dir),
            "bundle_dir": str(target_dir),
            "manifest_path": str(manifest_path),
            "width": sw,
            "height": sh,
            "frame_num": f_num,
            "lut_size": l_sz,
            "classic_frame_hash": classic_hash,
            "hd2d_frame_hash": hd2d_hash,
            "depth_frame_hash": depth_hash,
            "showcase_scene": scene_arg,
            "weather_mood": active_mood,
            "weather_tod": weather_mood_to_tod(active_mood),
            "active_backend": "cpu",
            "files": {
                "classic_ref": str(classic_path),
                "hd2d_ref": str(hd2d_path),
                "depth_ref": str(depth_path),
                "cube": str(cube_path),
                "cdl": str(cdl_path),
                "camera_sweep": str(sweep_path),
                "import_guide": str(guide_path),
                "manifest": str(manifest_path),
            },
            "manifest": manifest,
        }
    except Exception:
        for fname in bundle_filenames:
            tmp_f = target_dir / (fname + ".tmp")
            if tmp_f.exists():
                try:
                    tmp_f.unlink()
                except OSError:
                    pass
        if not dir_existed:
            import shutil

            shutil.rmtree(target_dir, ignore_errors=True)
        raise


def export_mood_matrix_outside_repo(
    out_dir: Path,
    look: dict[str, Any],
    *,
    toybox_exe: Path | None = None,
    showcase_scene: str = "dribble",
    frame_num: int = 1,
    width: int = 640,
    height: int = 360,
    backend: str = "auto",
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """Batch-export all 5 weather moods (BMP stills + Look Packs + matrix_manifest.json) strictly outside Git."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    backend_arg = normalize_toybox_backend(backend)
    target_dir = check_safe_sandbox_output_path(Path(out_dir), repo_root=repo_root)
    if target_dir.is_file():
        raise ValueError(f"Mood matrix target path is an existing file: {target_dir}")

    sw = max(64, min(1920, int(width)))
    sh = max(36, min(1080, int(height)))
    f_num = max(1, int(frame_num))
    merged_look = make_default_look()
    merged_look.update(look)

    manifest_path = check_safe_sandbox_output_path(target_dir / "matrix_manifest.json", repo_root=repo_root)
    if toybox_exe is not None and Path(toybox_exe).is_file():
        with tempfile.TemporaryDirectory(prefix="captain_toybox_matrix_") as tmp:
            tdir = Path(tmp)
            look_p = tdir / "look_in.json"
            look_p.write_text(json.dumps(_native_cli_look_payload(merged_look)), encoding="utf-8")
            cmd = [
                str(toybox_exe),
                "--export-mood-matrix",
                str(target_dir),
                "--look",
                str(look_p),
                "--scene",
                scene_arg,
                "--backend",
                backend_arg,
                "--frame",
                str(f_num),
                "--width",
                str(sw),
                "--height",
                str(sh),
                "--repo-root",
                str(repo_root),
            ]
            eff_frag = str(merged_look.get("custom_glsl_path") or "").strip()
            if eff_frag and Path(eff_frag).is_file():
                cmd.extend(["--custom-glsl", eff_frag])
            eff_spr = str(merged_look.get("sprite_folder_override") or "").strip()
            if eff_spr:
                for slot, spr_w, spr_h, raw_p in scan_sprite_folder_overrides(Path(eff_spr), tdir):
                    cmd.extend(["--sprite-rgba", str(slot), str(spr_w), str(spr_h), str(raw_p)])
            startupinfo = None
            if os.name == "nt":
                startupinfo = subprocess.STARTUPINFO()
                startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startupinfo.wShowWindow = 0
            proc = subprocess.run(
                cmd,
                cwd=str(repo_root),
                startupinfo=startupinfo,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=60,
            )
            if proc.returncode != 0:
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --export-mood-matrix failed")
            doc = json.loads(proc.stdout.strip().splitlines()[-1])
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            return {
                **doc,
                "backend": "native_cli",
                "manifest": manifest,
            }

    target_dir.mkdir(parents=True, exist_ok=True)
    entries: list[dict[str, Any]] = []
    for idx, tod in enumerate(WEATHER_TOD_PRESETS):
        variant = build_mood_variant_look(merged_look, tod)
        variant["lut_cube_path"] = ""
        internal_mood = str(variant["weather_mood"])
        bmp_name = f"{tod}.bmp"
        bmp_path = check_safe_sandbox_output_path(target_dir / bmp_name, repo_root=repo_root)
        tmp_bmp = bmp_path.with_suffix(".bmp.tmp")
        _write_rgb24_bmp(
            tmp_bmp,
            sw,
            sh,
            look=variant,
            compare_mode="slot_a",
            showcase_scene=scene_arg,
        )
        os.replace(tmp_bmp, bmp_path)
        pack_dir = target_dir / tod
        pack_res = export_look_pack_outside_repo(
            pack_dir,
            variant,
            toybox_exe=None,
            lut_size=17,
            repo_root=repo_root,
        )
        frame_hash = zlib.crc32(bmp_path.read_bytes()) & 0xFFFFFFFF
        entries.append(
            {
                "index": idx,
                "weather_tod": tod,
                "weather_mood": internal_mood,
                "label": MOOD_DISPLAY_LABELS.get(internal_mood, tod.upper()),
                "bmp": bmp_name,
                "pack_dir": tod,
                "look_preset": f"{tod}/look_preset.json",
                "cube": f"{tod}/grade.cube",
                "cdl": f"{tod}/grade.cdl",
                "lut_size": int(pack_res["lut_size"]),
                "frame_hash": frame_hash,
            }
        )

    manifest = {
        "schema": MOOD_MATRIX_SCHEMA,
        "format_version": 1,
        "mood_count": len(entries),
        "width": sw,
        "height": sh,
        "frame_num": f_num,
        "showcase_scene": scene_arg,
        "active_backend": "cpu",
        "moods": entries,
    }
    tmp_manifest = manifest_path.with_suffix(".json.tmp")
    tmp_manifest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp_manifest, manifest_path)
    return {
        "ok": True,
        "action": "export_mood_matrix",
        "backend": "python_fallback",
        "output_dir": str(target_dir),
        "manifest_path": str(manifest_path),
        "mood_count": len(entries),
        "width": sw,
        "height": sh,
        "showcase_scene": scene_arg,
        "active_backend": "cpu",
        "moods": entries,
        "manifest": manifest,
    }


def _looks_equal(a: dict[str, Any], b: dict[str, Any]) -> bool:
    if a.keys() != b.keys():
        return False
    for k, va in a.items():
        vb = b[k]
        if isinstance(va, bool) or isinstance(vb, bool):
            if type(va) is not type(vb) or va != vb:
                return False
        elif isinstance(va, (int, float)) and isinstance(vb, (int, float)):
            if not math.isclose(float(va), float(vb), rel_tol=1e-9, abs_tol=1e-7):
                return False
        elif va != vb:
            return False
    return True


class LookHistoryStack:
    """Bounded pure-Python undo/redo history stack tracking (slot_name, look_dict) edits."""

    def __init__(
        self,
        max_steps: int = 32,
        *,
        initial_looks: dict[str, dict[str, Any]] | None = None,
    ) -> None:
        self.max_steps = max(1, int(max_steps))
        self._current: dict[str, dict[str, Any]] = {}
        self._undo_stack: list[tuple[str, dict[str, Any], dict[str, Any]]] = []
        self._redo_stack: list[tuple[str, dict[str, Any], dict[str, Any]]] = []
        if initial_looks:
            for slot_name, look_dict in initial_looks.items():
                self.seed(slot_name, look_dict)

    def seed(self, slot_name: str, look_dict: dict[str, Any]) -> None:
        """Set baseline state for a slot without pushing an undo step."""
        self._current[str(slot_name)] = copy.deepcopy(dict(look_dict))

    def push(self, slot_name: str, look_dict: dict[str, Any]) -> bool:
        """Record a look edit for ``slot_name``. Deduplicates no-op edits; returns True if pushed."""
        slot = str(slot_name)
        new_state = copy.deepcopy(dict(look_dict))
        if slot not in self._current:
            self._current[slot] = new_state
            return False
        prev_state = self._current[slot]
        if _looks_equal(prev_state, new_state):
            return False
        self._undo_stack.append((slot, copy.deepcopy(prev_state), copy.deepcopy(new_state)))
        if len(self._undo_stack) > self.max_steps:
            overflow = len(self._undo_stack) - self.max_steps
            del self._undo_stack[:overflow]
        self._current[slot] = new_state
        self._redo_stack.clear()
        return True

    def record(self, slot_name: str, look_dict: dict[str, Any]) -> bool:
        """Alias for ``push``."""
        return self.push(slot_name, look_dict)

    @property
    def can_undo(self) -> bool:
        return bool(self._undo_stack)

    @property
    def can_redo(self) -> bool:
        return bool(self._redo_stack)

    @property
    def undo_count(self) -> int:
        return len(self._undo_stack)

    @property
    def redo_count(self) -> int:
        return len(self._redo_stack)

    def undo(self) -> tuple[str, dict[str, Any]] | None:
        """Revert the latest edit and return ``(slot_name, restored_look_dict)``."""
        if not self._undo_stack:
            return None
        slot, before_state, after_state = self._undo_stack.pop()
        self._redo_stack.append((slot, before_state, after_state))
        self._current[slot] = copy.deepcopy(before_state)
        return slot, copy.deepcopy(before_state)

    def redo(self) -> tuple[str, dict[str, Any]] | None:
        """Re-apply the last undone edit and return ``(slot_name, restored_look_dict)``."""
        if not self._redo_stack:
            return None
        slot, before_state, after_state = self._redo_stack.pop()
        self._undo_stack.append((slot, before_state, after_state))
        self._current[slot] = copy.deepcopy(after_state)
        return slot, copy.deepcopy(after_state)

    def current_look(self, slot_name: str) -> dict[str, Any] | None:
        cur = self._current.get(str(slot_name))
        return copy.deepcopy(cur) if cur is not None else None

    def clear(self, *, keep_baselines: bool = True) -> None:
        self._undo_stack.clear()
        self._redo_stack.clear()
        if not keep_baselines:
            self._current.clear()


def scan_external_look_library(
    folder: Path,
    *,
    repo_root: Path = REPO_ROOT,
    max_depth: int = 3,
) -> list[dict[str, Any]]:
    """Scan an external folder strictly outside Git for .cube, .cdl, and Toybox .json files."""
    if folder is None or not str(folder).strip():
        return []
    resolved = Path(os.path.abspath(folder))
    for root in {Path(os.path.abspath(repo_root)), Path(os.path.realpath(repo_root))}:
        if _is_within(resolved, root) or _is_within(Path(os.path.realpath(resolved)), root):
            raise ValueError(f"Refusing to scan Toybox library inside Git repo: {resolved}")
    if validator.has_link_component(resolved):
        raise ValueError(f"Toybox library folder traverses symlink/reparse point: {resolved}")
    if not resolved.is_dir():
        return []

    entries: list[dict[str, Any]] = []

    def _walk(cur_dir: Path, depth: int) -> None:
        if depth > max_depth:
            return
        try:
            children = sorted(cur_dir.iterdir(), key=lambda p: p.name.lower())
        except OSError:
            return
        for item in children:
            if validator.is_link(item):
                continue
            if item.is_dir():
                _walk(item, depth + 1)
                continue
            if not item.is_file():
                continue
            suf = item.suffix.lower()
            if suf not in (".cube", ".cdl", ".json"):
                continue
            rel = item.relative_to(resolved).as_posix()
            if suf == ".json":
                try:
                    raw = json.loads(item.read_text(encoding="utf-8"))
                except Exception:
                    continue
                if not isinstance(raw, dict) or raw.get("schema") != LOOK_SCHEMA:
                    continue
                look_name = str(raw.get("look_name") or item.stem).strip() or item.stem
                entries.append(
                    {
                        "kind": "json",
                        "name": look_name,
                        "label": f"[JSON] {rel}",
                        "path": str(item.resolve()),
                        "rel_path": rel,
                    }
                )
            elif suf == ".cube":
                entries.append(
                    {
                        "kind": "cube",
                        "name": item.stem,
                        "label": f"[CUBE] {rel}",
                        "path": str(item.resolve()),
                        "rel_path": rel,
                    }
                )
            elif suf == ".cdl":
                cdl_id = item.stem
                try:
                    cdl_data = load_cdl_xml_file(item)
                    cdl_id = str(cdl_data.get("id") or item.stem)
                except Exception:
                    pass
                entries.append(
                    {
                        "kind": "cdl",
                        "name": cdl_id,
                        "label": f"[CDL] {rel}",
                        "path": str(item.resolve()),
                        "rel_path": rel,
                    }
                )

    _walk(resolved, 0)
    entries.sort(key=lambda e: (e["rel_path"].lower(), e["kind"]))
    return entries


def compute_bmp_scope_metrics(bmp_path: Path | str | bytes | bytearray | memoryview, bins: int = 64) -> dict[str, Any]:
    """Analyze an uncompressed 24/32-bit BMP into deterministic RGB/Luma scope metrics (zero PIL)."""
    n_bins = int(bins)
    if n_bins < 2 or n_bins > 256:
        raise ValueError(f"bins must be between 2 and 256, got {bins}")

    raw = bytes(bmp_path) if isinstance(bmp_path, (bytes, bytearray, memoryview)) else Path(bmp_path).read_bytes()
    if len(raw) < 54 or raw[:2] != b"BM":
        raise ValueError("Invalid BMP header (expected 'BM' signature and >= 54 bytes)")

    pixel_offset, dib_size = struct.unpack_from("<II", raw, 10)
    if dib_size < 40 or pixel_offset < 54:
        raise ValueError(f"Unsupported BMP DIB header: dib={dib_size}, offset={pixel_offset}")

    width, height_signed, planes, bpp, compression = struct.unpack_from("<iiHHI", raw, 18)
    abs_h = abs(height_signed)
    if width <= 0 or abs_h <= 0 or width > 8192 or abs_h > 8192:
        raise ValueError(f"Unsupported BMP dimensions: {width}x{height_signed}")
    if planes != 1 or bpp not in (24, 32):
        raise ValueError(f"Unsupported BMP format: planes={planes}, bpp={bpp}")
    if compression not in (0, 3) or (compression == 3 and bpp != 32):
        raise ValueError(f"Unsupported BMP compression: {compression} at {bpp}bpp")

    bytes_per_px = bpp // 8
    row_stride = (width * bytes_per_px + 3) & ~3
    required_end = pixel_offset + row_stride * abs_h
    if required_end > len(raw):
        raise ValueError(f"Truncated BMP pixel data: need {required_end} bytes, got {len(raw)}")

    r_hist = [0] * n_bins
    g_hist = [0] * n_bins
    b_hist = [0] * n_bins
    luma_hist = [0] * n_bins

    waveform_cols = min(64, width)
    luma_waveform = [[0] * n_bins for _ in range(waveform_cols)]
    r_parade = [[0] * n_bins for _ in range(waveform_cols)]
    g_parade = [[0] * n_bins for _ in range(waveform_cols)]
    b_parade = [[0] * n_bins for _ in range(waveform_cols)]

    bin_map = [min(n_bins - 1, (v * n_bins) >> 8) for v in range(256)]
    col_map = [(x * waveform_cols) // width for x in range(width)]

    luma_sum = 0
    r_sum = 0
    g_sum = 0
    b_sum = 0
    min_luma_u8 = 255
    max_luma_u8 = 0
    shadow_clip = 0
    highlight_clip = 0
    ch_shadow_crush = 0
    ch_highlight_clip = 0
    mv = memoryview(raw)
    row_bytes_len = width * bytes_per_px

    for row in range(abs_h):
        row_start = pixel_offset + row * row_stride
        row_mv = mv[row_start : row_start + row_bytes_len]
        for x in range(width):
            px_off = x * bytes_per_px
            bv = row_mv[px_off]
            gv = row_mv[px_off + 1]
            rv = row_mv[px_off + 2]

            rb = bin_map[rv]
            gb = bin_map[gv]
            bb = bin_map[bv]
            r_hist[rb] += 1
            g_hist[gb] += 1
            b_hist[bb] += 1

            luma_u8 = (218 * rv + 732 * gv + 74 * bv + 512) >> 10
            lb = bin_map[luma_u8]
            luma_hist[lb] += 1

            col = col_map[x]
            luma_waveform[col][lb] += 1
            r_parade[col][rb] += 1
            g_parade[col][gb] += 1
            b_parade[col][bb] += 1

            luma_sum += luma_u8
            r_sum += rv
            g_sum += gv
            b_sum += bv
            if luma_u8 < min_luma_u8:
                min_luma_u8 = luma_u8
            if luma_u8 > max_luma_u8:
                max_luma_u8 = luma_u8
            if luma_u8 <= 4:
                shadow_clip += 1
            elif luma_u8 >= 251:
                highlight_clip += 1
            if rv <= 4 or gv <= 4 or bv <= 4:
                ch_shadow_crush += 1
            if rv >= 251 or gv >= 251 or bv >= 251:
                ch_highlight_clip += 1

    pixel_count = width * abs_h
    shadow_pct = round(100.0 * shadow_clip / pixel_count, 4)
    highlight_pct = round(100.0 * highlight_clip / pixel_count, 4)
    return {
        "width": width,
        "height": abs_h,
        "bins": n_bins,
        "pixel_count": pixel_count,
        "waveform_cols": waveform_cols,
        "r_hist": r_hist,
        "g_hist": g_hist,
        "b_hist": b_hist,
        "luma_hist": luma_hist,
        "luma_waveform": luma_waveform,
        "r_parade": r_parade,
        "g_parade": g_parade,
        "b_parade": b_parade,
        "avg_luma": round(luma_sum / (255.0 * pixel_count), 6),
        "shadow_clip_pct": shadow_pct,
        "highlight_clip_pct": highlight_pct,
        "shadow_crush_pct": shadow_pct,
        "channel_shadow_crush_pct": round(100.0 * ch_shadow_crush / pixel_count, 4),
        "channel_highlight_clip_pct": round(100.0 * ch_highlight_clip / pixel_count, 4),
        "min_luma": round(min_luma_u8 / 255.0, 6),
        "max_luma": round(max_luma_u8 / 255.0, 6),
        "mean_rgb": (
            round(r_sum / (255.0 * pixel_count), 6),
            round(g_sum / (255.0 * pixel_count), 6),
            round(b_sum / (255.0 * pixel_count), 6),
        ),
    }


def _coerce_bmp_bytes(src: bytes | bytearray | memoryview | Path | str) -> bytes | bytearray | memoryview:
    if isinstance(src, (bytes, bytearray, memoryview)):
        return src
    if isinstance(src, (Path, str)):
        return Path(src).read_bytes()
    raise ValueError(f"Expected BMP bytes or Path/str, got {type(src).__name__}")


def compute_classic_vs_hd2d_delta_metrics(
    classic_bmp_bytes: bytes | bytearray | memoryview | Path | str,
    hd2d_bmp_bytes: bytes | bytearray | memoryview | Path | str,
) -> dict[str, Any]:
    """Compare Classic vs HD-2D BMP frames in pure Python stdlib (zero PIL)."""
    cw, ch, c_bgr = _decode_bmp_bytes_top_down_bgr24(_coerce_bmp_bytes(classic_bmp_bytes))
    hw, hh, h_bgr = _decode_bmp_bytes_top_down_bgr24(_coerce_bmp_bytes(hd2d_bmp_bytes))
    if (cw, ch) != (hw, hh):
        raise ValueError(f"BMP dimensions must match for delta comparison: classic={cw}x{ch}, hd2d={hw}x{hh}")

    c_bytes = bytes(c_bgr)
    h_bytes = bytes(h_bgr)
    pixel_count = cw * ch
    total_bytes = pixel_count * 3

    c_luma_sum = 0
    h_luma_sum = 0
    classic_hi_clip = 0
    classic_sh_crush = 0
    hd2d_hi_clip = 0
    hd2d_sh_crush = 0
    hd2d_ch_hi_clip = 0
    hd2d_ch_sh_crush = 0
    sq_diff_sum = 0
    max_ch_delta_u8 = 0
    changed_pixels = 0

    for i in range(0, total_bytes, 3):
        cb = c_bytes[i]
        cg = c_bytes[i + 1]
        cr = c_bytes[i + 2]
        hb = h_bytes[i]
        hg = h_bytes[i + 1]
        hr = h_bytes[i + 2]

        c_luma = (218 * cr + 732 * cg + 74 * cb + 512) >> 10
        h_luma = (218 * hr + 732 * hg + 74 * hb + 512) >> 10
        c_luma_sum += c_luma
        h_luma_sum += h_luma

        if c_luma >= 251:
            classic_hi_clip += 1
        elif c_luma <= 4:
            classic_sh_crush += 1

        if h_luma >= 251:
            hd2d_hi_clip += 1
        elif h_luma <= 4:
            hd2d_sh_crush += 1

        if hr >= 251 or hg >= 251 or hb >= 251:
            hd2d_ch_hi_clip += 1
        if hr <= 4 or hg <= 4 or hb <= 4:
            hd2d_ch_sh_crush += 1

        db = hb - cb
        dg = hg - cg
        dr = hr - cr
        sq_diff_sum += db * db + dg * dg + dr * dr
        adb = -db if db < 0 else db
        adg = -dg if dg < 0 else dg
        adr = -dr if dr < 0 else dr
        px_max = adr if adr >= adg and adr >= adb else (adg if adg >= adb else adb)
        if px_max > max_ch_delta_u8:
            max_ch_delta_u8 = px_max
        if px_max > 0:
            changed_pixels += 1

    rms_u8 = math.sqrt(sq_diff_sum / (3.0 * pixel_count))
    luma_delta_u8 = (h_luma_sum - c_luma_sum) / pixel_count
    hi_pct = round(100.0 * hd2d_hi_clip / pixel_count, 4)
    sh_pct = round(100.0 * hd2d_sh_crush / pixel_count, 4)
    c_hi_pct = round(100.0 * classic_hi_clip / pixel_count, 4)
    c_sh_pct = round(100.0 * classic_sh_crush / pixel_count, 4)
    return {
        "width": cw,
        "height": ch,
        "pixel_count": pixel_count,
        "highlight_clip_pct": hi_pct,
        "shadow_crush_pct": sh_pct,
        "classic_highlight_clip_pct": c_hi_pct,
        "classic_shadow_crush_pct": c_sh_pct,
        "highlight_clip_delta_pct": round(100.0 * (hd2d_hi_clip - classic_hi_clip) / pixel_count, 4),
        "shadow_crush_delta_pct": round(100.0 * (hd2d_sh_crush - classic_sh_crush) / pixel_count, 4),
        "channel_highlight_clip_pct": round(100.0 * hd2d_ch_hi_clip / pixel_count, 4),
        "channel_shadow_crush_pct": round(100.0 * hd2d_ch_sh_crush / pixel_count, 4),
        "classic_avg_luma": round(c_luma_sum / (255.0 * pixel_count), 6),
        "hd2d_avg_luma": round(h_luma_sum / (255.0 * pixel_count), 6),
        "mean_luma_delta": round(luma_delta_u8 / 255.0, 6),
        "mean_luma_delta_pct": round(100.0 * luma_delta_u8 / 255.0, 4),
        "rms_color_diff": round(rms_u8 / 255.0, 6),
        "rms_color_diff_u8": round(rms_u8, 4),
        "max_channel_delta": round(max_ch_delta_u8 / 255.0, 6),
        "max_channel_delta_u8": int(max_ch_delta_u8),
        "changed_pixel_pct": round(100.0 * changed_pixels / pixel_count, 4),
    }


def apply_clipping_overlay_bgr24(
    top_down_bgr: bytes | bytearray | memoryview,
    width: int,
    height: int,
    *,
    highlight_threshold: int = 251,
    shadow_threshold: int = 4,
) -> tuple[bytearray, int, int]:
    """Highlight clipped highlights (amber-red) and crushed shadows (cyan) in a BGR24 buffer."""
    w = int(width)
    h = int(height)
    expected = w * h * 3
    src = bytes(top_down_bgr)
    if w <= 0 or h <= 0 or len(src) != expected:
        raise ValueError(f"Expected {expected} BGR bytes for {w}x{h}, got {len(src)}")

    out = bytearray(expected)
    hi_count = 0
    sh_count = 0
    hi_thr = int(highlight_threshold)
    sh_thr = int(shadow_threshold)

    for i in range(0, expected, 3):
        bv = src[i]
        gv = src[i + 1]
        rv = src[i + 2]
        luma_u8 = (218 * rv + 732 * gv + 74 * bv + 512) >> 10
        if luma_u8 >= hi_thr:
            out[i] = 48
            out[i + 1] = 92
            out[i + 2] = 255
            hi_count += 1
        elif luma_u8 <= sh_thr:
            out[i] = 255
            out[i + 1] = 210
            out[i + 2] = 40
            sh_count += 1
        else:
            out[i] = (bv * 3) >> 2
            out[i + 1] = (gv * 3) >> 2
            out[i + 2] = (rv * 3) >> 2
    return out, hi_count, sh_count


def format_scope_telemetry_summary(
    scope_metrics: dict[str, Any] | None,
    delta_metrics: dict[str, Any] | None = None,
) -> str:
    """Format concise live clipping + Classic-vs-HD-2D delta readout for the Scopes panel."""
    if not scope_metrics and not delta_metrics:
        return "Telemetry: awaiting render..."

    src_clip = scope_metrics if scope_metrics is not None else delta_metrics
    hi_pct = float((src_clip or {}).get("highlight_clip_pct", 0.0))
    sh_pct = float((src_clip or {}).get("shadow_crush_pct", (src_clip or {}).get("shadow_clip_pct", 0.0)))
    parts = [f"HiClip {hi_pct:.2f}%", f"ShadCrush {sh_pct:.2f}%"]
    if delta_metrics:
        dl_pct = float(delta_metrics.get("mean_luma_delta_pct", float(delta_metrics.get("mean_luma_delta", 0.0)) * 100.0))
        rms_n = float(delta_metrics.get("rms_color_diff", 0.0))
        rms_u8 = float(delta_metrics.get("rms_color_diff_u8", rms_n * 255.0))
        max_u8 = int(delta_metrics.get("max_channel_delta_u8", round(float(delta_metrics.get("max_channel_delta", 0.0)) * 255.0)))
        parts.append(f"Classic->HD2D dLuma {dl_pct:+.2f}%")
        parts.append(f"RMS {rms_n:.4f} ({rms_u8:.1f})")
        parts.append(f"MaxCh {max_u8}")
    else:
        parts.append("Classic->HD2D: --")
    return " | ".join(parts)


TOYBOX_SHORTCUTS: tuple[dict[str, str], ...] = (
    {"shortcut": "1", "scope": "View Mode", "action": "Switch preview to Look A (slot_a)"},
    {"shortcut": "2", "scope": "View Mode", "action": "Switch preview to Look B (slot_b)"},
    {"shortcut": "3", "scope": "View Mode", "action": "Switch preview to Classic Original (classic_original)"},
    {"shortcut": "4", "scope": "View Mode", "action": "Switch preview to Split Wipe (split_wipe)"},
    {"shortcut": "5", "scope": "View Mode", "action": "Switch preview to Depth Map heatmap (depth_map)"},
    {"shortcut": "6", "scope": "View Mode", "action": "Switch preview to Side-by-Side Classic | HD-2D (side_by_side)"},
    {
        "shortcut": "F1 .. F8",
        "scope": "Showcase Scene",
        "action": (
            "Switch camera scene (dribble, duel_clash, special_shot, ball_flight, "
            "keeper_save, goal_celebration, penalty_kick, story_cutscene)"
        ),
    },
    {"shortcut": "Space", "scope": "Playback", "action": "Play / Pause frame animation"},
    {"shortcut": "[ / ]", "scope": "Playback", "action": "Step animation frame backward (-1) / forward (+1)"},
    {"shortcut": "Ctrl+Z / Ctrl+Y", "scope": "History", "action": "Undo / Redo look edit (32-step history stack)"},
    {"shortcut": "Ctrl+S", "scope": "File", "action": "Save active Look JSON preset outside Git repository"},
    {"shortcut": "Shift+Left-Click", "scope": "Optical DoF", "action": "Pick DoF Focal Distance from sampled depth at cursor UV"},
    {"shortcut": "Left-Drag", "scope": "Viewport", "action": "Drag Split Wipe curtain left / right (in split_wipe mode)"},
    {"shortcut": "Right-Drag / Alt+Left-Drag", "scope": "Viewport", "action": "Adjust camera Tilt & Height (hold Shift for Height only)"},
    {"shortcut": "Mouse Wheel", "scope": "Optical DoF", "action": "Scrub DoF Focal Distance (Shift coarse, Ctrl fine)"},
    {"shortcut": "Double-Click", "scope": "Viewport", "action": "Reset preview Zoom (Fit) and Split Wipe (50%)"},
    {"shortcut": "?", "scope": "Help", "action": "Open Shortcuts / Quick Guide dialog"},
)


def format_toybox_shortcuts_guide(*, format: str = "markdown") -> dict[str, Any]:
    """Build deterministic pure-Python Shortcuts / Quick Guide reference for the HD-2D Toybox."""
    fmt = str(format or "markdown").strip().lower()
    if fmt not in ("markdown", "text"):
        raise ValueError(f"Unsupported shortcut guide format {format!r}; expected 'markdown' or 'text'")

    md_lines = [
        "# HD-2D Look-Dev Toybox — Shortcuts & Quick Guide",
        "",
        "| Shortcut | Scope | Action |",
        "|---|---|---|",
    ]
    txt_lines = ["HD-2D Look-Dev Toybox — Shortcuts & Quick Guide"]
    for item in TOYBOX_SHORTCUTS:
        md_lines.append(f"| `{item['shortcut']}` | {item['scope']} | {item['action']} |")
        txt_lines.append(f"[{item['scope']}] {item['shortcut']}: {item['action']}")
    markdown_text = "\n".join(md_lines)
    plain_text = "\n".join(txt_lines)
    return {
        "ok": True,
        "count": len(TOYBOX_SHORTCUTS),
        "shortcuts": [dict(x) for x in TOYBOX_SHORTCUTS],
        "markdown": markdown_text,
        "text": plain_text,
        "formatted_text": plain_text if fmt == "text" else markdown_text,
        "summary": f"HD-2D Look-Dev Toybox Shortcuts ({len(TOYBOX_SHORTCUTS)} bindings).",
    }


def compute_look_pair_delta_metrics(
    toybox_exe: Path | None,
    look_ref: dict[str, Any],
    look_cmp: dict[str, Any],
    *,
    showcase_scene: str = "dribble",
    frame_num: int = 1,
    width: int = 320,
    height: int = 180,
    backend: str = "auto",
    ref_label: str = "Look A",
    cmp_label: str = "Look B",
) -> dict[str, Any]:
    """Render two Looks under identical scene/frame settings and compute pure-Python delta metrics."""
    if not isinstance(look_ref, dict) or not isinstance(look_cmp, dict):
        raise ValueError("Both reference and comparison looks must be valid look dictionaries")
    norm_scene = normalize_showcase_scene(showcase_scene)
    norm_backend = normalize_toybox_backend(backend)
    w = max(64, int(width))
    h = max(36, int(height))
    f_num = max(1, int(frame_num))

    with tempfile.TemporaryDirectory(prefix="captain_toybox_pair_delta_") as tmp:
        troot = Path(tmp)
        ref_bmp = troot / "ref_look.bmp"
        cmp_bmp = troot / "cmp_look.bmp"
        render_toybox_bmp(
            toybox_exe,
            look_ref,
            look_ref,
            compare_mode="slot_a",
            showcase_scene=norm_scene,
            split_ratio=0.5,
            frame_num=f_num,
            width=w,
            height=h,
            backend=norm_backend,
            lut_override=str(look_ref.get("lut_cube_path") or ""),
            sprite_folder=str(look_ref.get("sprite_folder_override") or ""),
            out_bmp=ref_bmp,
        )
        render_toybox_bmp(
            toybox_exe,
            look_cmp,
            look_cmp,
            compare_mode="slot_a",
            showcase_scene=norm_scene,
            split_ratio=0.5,
            frame_num=f_num,
            width=w,
            height=h,
            backend=norm_backend,
            lut_override=str(look_cmp.get("lut_cube_path") or ""),
            sprite_folder=str(look_cmp.get("sprite_folder_override") or ""),
            out_bmp=cmp_bmp,
        )
        raw = compute_classic_vs_hd2d_delta_metrics(ref_bmp.read_bytes(), cmp_bmp.read_bytes())

    out = dict(raw)
    out.update(
        {
            "ok": True,
            "ref_label": str(ref_label or "Ref"),
            "cmp_label": str(cmp_label or "Cmp"),
            "ref_look_name": str(look_ref.get("look_name") or ref_label or "Ref"),
            "cmp_look_name": str(look_cmp.get("look_name") or cmp_label or "Cmp"),
            "showcase_scene": norm_scene,
            "frame_num": f_num,
            "ref_avg_luma": raw["classic_avg_luma"],
            "cmp_avg_luma": raw["hd2d_avg_luma"],
            "ref_highlight_clip_pct": raw["classic_highlight_clip_pct"],
            "cmp_highlight_clip_pct": raw["highlight_clip_pct"],
            "ref_shadow_crush_pct": raw["classic_shadow_crush_pct"],
            "cmp_shadow_crush_pct": raw["shadow_crush_pct"],
        }
    )
    return out


def format_snapshot_delta_summary(
    delta_metrics: dict[str, Any] | None,
    *,
    ref_label: str = "",
    cmp_label: str = "",
) -> str:
    """Format concise A-vs-B snapshot delta readout (RMS / Luma / Peak / Changed%)."""
    if not delta_metrics:
        return "Snap Delta: -- (save a Snapshot slot or choose Look A vs Look B)"
    lhs = str(ref_label or delta_metrics.get("ref_label") or "Ref")
    rhs = str(cmp_label or delta_metrics.get("cmp_label") or "Cmp")
    rms_n = float(delta_metrics.get("rms_color_diff", 0.0))
    rms_u8 = float(delta_metrics.get("rms_color_diff_u8", rms_n * 255.0))
    dl_pct = float(
        delta_metrics.get("mean_luma_delta_pct", float(delta_metrics.get("mean_luma_delta", 0.0)) * 100.0)
    )
    peak_u8 = int(
        delta_metrics.get(
            "max_channel_delta_u8",
            round(float(delta_metrics.get("max_channel_delta", 0.0)) * 255.0),
        )
    )
    changed_pct = float(delta_metrics.get("changed_pixel_pct", 0.0))
    return (
        f"{lhs} vs {rhs} | RMS {rms_n:.4f} ({rms_u8:.1f}) | "
        f"dLuma {dl_pct:+.2f}% | Peak {peak_u8}/255 | Changed {changed_pct:.1f}%"
    )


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


def normalize_toybox_backend(backend: str) -> str:
    val = str(backend or "auto").strip().lower()
    if val in ("auto", "cpu", "gl33"):
        return val
    if val in ("gpu", "gpu gl33", "gpu_gl33", "opengl", "opengl33"):
        return "gl33"
    raise ValueError(f"Unsupported backend {backend!r}; expected auto, gl33, or cpu")


def format_active_backend_label(stats: dict[str, Any] | None) -> str:
    if not stats:
        return "CPU Reference"
    active = str(stats.get("active_backend") or "").strip().lower()
    if active == "gl33":
        return "GPU: OpenGL 3.3"
    if stats.get("fallback"):
        return "CPU Reference (Python fallback)"
    return "CPU Reference"


def render_toybox_bmp(
    toybox_exe: Path | None,
    look_a: dict[str, Any],
    look_b: dict[str, Any],
    *,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    split_ratio: float = 0.5,
    frame_num: int = 1,
    width: int = 640,
    height: int = 360,
    backend: str = "auto",
    bursts: Sequence[str] = (),
    lut_override: str = "",
    custom_glsl_override: str = "",
    sprite_folder: str = "",
    stage: int | None = None,
    chr_rom: str = "",
    sprite_pack: str = "",
    live_scene_snapshot: str = "",
    out_bmp: Path,
) -> dict[str, Any]:
    backend_arg = normalize_toybox_backend(backend)
    scene_arg = normalize_showcase_scene(showcase_scene)
    if stage is not None and not (1 <= int(stage) <= 34):
        raise ValueError(f"stage must be in 1..34 (got {stage!r})")
    with tempfile.TemporaryDirectory(prefix="captain_toybox_run_") as tmp:
        tdir = Path(tmp)
        path_a = tdir / "look_a.json"
        path_b = tdir / "look_b.json"
        path_a.write_text(json.dumps(_native_cli_look_payload(look_a)), encoding="utf-8")
        path_b.write_text(json.dumps(_native_cli_look_payload(look_b)), encoding="utf-8")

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
                "--scene",
                scene_arg,
                "--split-ratio",
                f"{split_ratio:.4f}",
                "--backend",
                backend_arg,
                "--frame",
                str(max(1, int(frame_num))),
                "--width",
                str(int(width)),
                "--height",
                str(int(height)),
            ]
            if stage is not None:
                cmd.extend(["--stage", str(int(stage))])
            if chr_rom:
                cmd.extend(["--chr-rom", str(chr_rom)])
            if sprite_pack:
                cmd.extend(["--sprite-pack", str(sprite_pack)])
            if live_scene_snapshot:
                cmd.extend(["--live-scene-snapshot", str(live_scene_snapshot)])
            eff_lut = lut_override or str(look_a.get("lut_cube_path") or "")
            if eff_lut and Path(eff_lut).is_file():
                cmd.extend(["--lut", eff_lut])
            frag_source_look = look_b if compare_mode == "slot_b" else look_a
            eff_frag = custom_glsl_override or (
                ""
                if compare_mode in ("classic_original", "depth_map")
                else str(frag_source_look.get("custom_glsl_path") or "")
            )
            if eff_frag and Path(eff_frag).is_file():
                cmd.extend(["--custom-glsl", eff_frag])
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
            t0 = time.perf_counter()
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
            render_ms = round(max(0.0, (time.perf_counter() - t0) * 1000.0), 3)
            if proc.returncode != 0:
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox failed")
            stats = json.loads(proc.stdout.strip().splitlines()[-1])
            if isinstance(stats, dict):
                stats["render_ms"] = render_ms
            return stats

        if backend_arg == "gl33":
            raise RuntimeError("OpenGL 3.3 backend requires compiled captain-hd2d-toybox binary")

        # Pure-Python stdlib fallback frame when running offline without compiled binary.
        t0 = time.perf_counter()
        _write_rgb24_bmp(
            out_bmp,
            int(width),
            int(height),
            look=look_a,
            compare_mode=compare_mode,
            showcase_scene=scene_arg,
        )
        render_ms = round(max(0.0, (time.perf_counter() - t0) * 1000.0), 3)
        return {
            "ok": True,
            "width": int(width),
            "height": int(height),
            "fallback": True,
            "requested_backend": backend_arg,
            "active_backend": "cpu",
            "showcase_scene": scene_arg,
            "render_ms": render_ms,
        }


def benchmark_toybox_backends(
    toybox_exe: Path | None,
    look_a: dict[str, Any],
    look_b: dict[str, Any] | None = None,
    *,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    split_ratio: float = 0.5,
    frame_num: int = 1,
    width: int = 1280,
    height: int = 720,
    iterations: int = 3,
    bursts: Sequence[str] = (),
    lut_override: str = "",
    custom_glsl_override: str = "",
    sprite_folder: str = "",
) -> dict[str, Any]:
    """Deterministically benchmark cpu vs gl33 frame render latency at the requested resolution."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    iters = max(1, min(20, int(iterations)))
    sw = max(64, min(1920, int(width)))
    sh = max(36, min(1080, int(height)))

    merged_a = make_default_look()
    merged_a.update(look_a)
    merged_b = make_default_look()
    merged_b.update(look_b if look_b is not None else merged_a)
    active_for_assets = merged_b if compare_mode == "slot_b" else merged_a
    eff_lut = lut_override or str(active_for_assets.get("lut_cube_path") or "")
    eff_spr = sprite_folder or str(active_for_assets.get("sprite_folder_override") or "")

    cpu_times: list[float] = []
    cpu_hashes: list[Any] = []
    cpu_stats_last: dict[str, Any] = {}
    gl33_times: list[float] = []
    gl33_hashes: list[Any] = []
    gl33_available = False
    gl33_error = ""

    with tempfile.TemporaryDirectory(prefix="captain_toybox_bench_") as tmp:
        tdir = Path(tmp)
        cpu_bmp = tdir / "bench_cpu.bmp"
        gl_bmp = tdir / "bench_gl33.bmp"

        for _ in range(iters):
            st = render_toybox_bmp(
                toybox_exe,
                merged_a,
                merged_b,
                compare_mode=compare_mode,
                showcase_scene=scene_arg,
                split_ratio=split_ratio,
                frame_num=frame_num,
                width=sw,
                height=sh,
                backend="cpu",
                bursts=bursts,
                lut_override=eff_lut,
                custom_glsl_override=custom_glsl_override,
                sprite_folder=eff_spr,
                out_bmp=cpu_bmp,
            )
            cpu_stats_last = st
            cpu_times.append(round(float(st.get("render_ms", 0.0)), 3))
            if "frame_hash" in st:
                cpu_hashes.append(st["frame_hash"])

        try:
            for _ in range(iters):
                st_gl = render_toybox_bmp(
                    toybox_exe,
                    merged_a,
                    merged_b,
                    compare_mode=compare_mode,
                    showcase_scene=scene_arg,
                    split_ratio=split_ratio,
                    frame_num=frame_num,
                    width=sw,
                    height=sh,
                    backend="gl33",
                    bursts=bursts,
                    lut_override=eff_lut,
                    custom_glsl_override=custom_glsl_override,
                    sprite_folder=eff_spr,
                    out_bmp=gl_bmp,
                )
                if str(st_gl.get("active_backend") or "").lower() != "gl33":
                    raise RuntimeError(
                        f"Requested gl33 but active_backend={st_gl.get('active_backend')!r}"
                    )
                gl33_times.append(round(float(st_gl.get("render_ms", 0.0)), 3))
                if "frame_hash" in st_gl:
                    gl33_hashes.append(st_gl["frame_hash"])
            gl33_available = True
        except Exception as exc:
            gl33_available = False
            gl33_error = str(exc)
            gl33_times = []
            gl33_hashes = []

    cpu_avg = round(sum(cpu_times) / len(cpu_times), 3)
    cpu_min = round(min(cpu_times), 3)
    cpu_max = round(max(cpu_times), 3)

    if gl33_available and gl33_times:
        gl_avg = round(sum(gl33_times) / len(gl33_times), 3)
        gl_min = round(min(gl33_times), 3)
        gl_max = round(max(gl33_times), 3)
        speedup: float | None = round(cpu_avg / max(0.001, gl_avg), 2)
        summary = f"GL33 {gl_avg:.1f}ms vs CPU {cpu_avg:.1f}ms ({speedup:.2f}x) @ {sw}x{sh}"
    else:
        gl_avg = None
        gl_min = None
        gl_max = None
        speedup = None
        summary = f"CPU {cpu_avg:.1f}ms | GL33 unavailable @ {sw}x{sh}"

    return {
        "ok": True,
        "width": sw,
        "height": sh,
        "iterations": iters,
        "compare_mode": compare_mode,
        "showcase_scene": scene_arg,
        "frame_num": int(frame_num),
        "cpu_available": True,
        "cpu_active_backend": str(cpu_stats_last.get("active_backend") or "cpu"),
        "cpu_fallback": bool(cpu_stats_last.get("fallback", False)),
        "cpu_times_ms": cpu_times,
        "cpu_avg_ms": cpu_avg,
        "cpu_min_ms": cpu_min,
        "cpu_max_ms": cpu_max,
        "cpu_frame_hash": cpu_hashes[0] if cpu_hashes else None,
        "cpu_deterministic": len(set(cpu_hashes)) <= 1,
        "gl33_available": gl33_available,
        "gl33_error": gl33_error,
        "gl33_times_ms": gl33_times,
        "gl33_avg_ms": gl_avg,
        "gl33_min_ms": gl_min,
        "gl33_max_ms": gl_max,
        "gl33_frame_hash": gl33_hashes[0] if gl33_hashes else None,
        "gl33_deterministic": (len(set(gl33_hashes)) <= 1) if gl33_available else None,
        "speedup": speedup,
        "summary": summary,
    }


def sample_scene_depth_fallback_at_uv(
    look: dict[str, Any],
    u: float,
    v: float,
    *,
    frame_num: int = 1,
    classic_flat: bool = False,
    showcase_scene: str = "dribble",
) -> float:
    """Pure-Python deterministic normalized [0.0, 1.0] depth fallback matching C++ scene geometry."""
    scene_arg = normalize_showcase_scene(showcase_scene)
    uc = _clamp_float(u, 0.0, 1.0)
    vc = _clamp_float(v, 0.0, 1.0)
    tilt_deg = _clamp_float(float(look.get("tilt_deg", 24.0)), 0.0, 45.0)
    fov_deg = _clamp_float(float(look.get("fov_deg", 42.0)), 25.0, 75.0)
    cam_h = _clamp_float(float(look.get("camera_height", 1.25)), 0.5, 3.0)
    zoom = _clamp_float(float(look.get("zoom", 1.0)), 0.5, 2.0)

    scene_cam = {
        "dribble": (0.0, 1.0, 0.0),
        "duel_clash": (0.02, 1.18, -0.02),
        "special_shot": (-0.22, 1.14, -0.015),
        "ball_flight": (-0.12, 1.12, 0.03),
        "keeper_save": (-0.34, 1.26, 0.02),
        "goal_celebration": (-0.28, 1.16, -0.03),
        "penalty_kick": (-0.30, 1.22, -0.01),
        "story_cutscene": (0.06, 1.28, 0.04),
    }[scene_arg]
    pan_x, pitch_zoom, horizon_bias = scene_cam
    cam_view = normalize_camera_view(str(look.get("camera_view") or "ct2_eye_level"))
    eye_level = cam_view == "ct2_eye_level"

    tilt_norm = 0.0 if classic_flat else _clamp_float(tilt_deg / 45.0, 0.0, 1.0)
    if eye_level:
        horizon_frac = (
            0.48
            if classic_flat
            else _clamp_float(0.47 + (tilt_norm - 0.49) * 0.14 - (cam_h - 1.25) * 0.06 + horizon_bias * 0.35, 0.36, 0.56)
        )
    else:
        horizon_frac = (
            0.28
            if classic_flat
            else _clamp_float(0.18 + tilt_norm * 0.16 - (cam_h - 1.25) * 0.06 + horizon_bias, 0.12, 0.42)
        )
    eff_zoom = 1.0 if classic_flat else zoom * (42.0 / fov_deg)
    anim_phase = float(max(0, int(frame_num)) % 180) / 180.0
    wave = math.sin(anim_phase * 2.0 * math.pi)
    abs_wave = abs(wave)
    run_bob = wave * 0.008

    if not classic_flat and (bool(look.get("show_cutin_overlay", False)) or scene_arg == "story_cutscene"):
        if (1.0 / 36.0) <= uc <= (1.0 / 36.0 + 0.25) and (1.0 / 24.0) <= vc <= (1.0 / 24.0 + 0.20):
            return _clamp_float(float(look.get("focal_distance", 0.52)), 0.0, 1.0)
        if scene_arg == "story_cutscene" and (1.0 - 1.0 / 36.0 - 0.25) <= uc <= (1.0 - 1.0 / 36.0) and (1.0 / 24.0) <= vc <= (1.0 / 24.0 + 0.20):
            return _clamp_float(float(look.get("focal_distance", 0.52)), 0.0, 1.0)

    if eye_level:
        if scene_arg == "dribble":
            actors = (
                (0.60, 0.91, 0.0, 0.49, 4.0 * eff_zoom, 8, 8),
                (0.48, 0.90 + run_bob * 0.6, 0.0, 0.50, 7.6 * eff_zoom, 12, 16),
                (0.82, 0.65, 0.0, 0.72, 3.6 * eff_zoom, 12, 16),
            )
        elif scene_arg == "duel_clash":
            actors = (
                (0.51, 0.86, 10.0 + abs_wave * 2.5, 0.46, 4.2 * eff_zoom, 8, 8),
                (0.38, 0.90 + run_bob * 0.5, 0.0, 0.48, 7.6 * eff_zoom, 12, 16),
                (0.64, 0.89, 0.0, 0.49, 7.2 * eff_zoom, 12, 16),
            )
        elif scene_arg == "special_shot":
            actors = (
                (0.66, 0.76, 18.0 + wave * 3.0, 0.45, 4.8 * eff_zoom, 8, 8),
                (0.34, 0.90 + run_bob * 0.35, 0.0, 0.49, 7.8 * eff_zoom, 12, 16),
            )
        elif scene_arg == "ball_flight":
            actors = (
                (0.27, 0.91 + run_bob * 0.4, 0.0, 0.47, 7.2 * eff_zoom, 12, 16),
                (0.56, 0.66, 46.0 + wave * 4.5, 0.48, 4.6 * eff_zoom, 8, 8),
                (0.74, 0.72, 0.0, 0.64, 4.8 * eff_zoom, 12, 16),
            )
        elif scene_arg == "keeper_save":
            actors = (
                (0.22, 0.93, 0.0, 0.39, 5.8 * eff_zoom, 12, 16),
                (0.46, 0.76, 22.0, 0.48, 4.4 * eff_zoom, 8, 8),
                (0.62, 0.84, 14.0 + abs_wave * 4.5, 0.51, 7.0 * eff_zoom, 12, 16),
            )
        elif scene_arg == "penalty_kick":
            actors = (
                (0.29, 0.91 + run_bob * 0.4, 0.0, 0.47, 7.4 * eff_zoom, 12, 16),
                (0.47, 0.88, 0.0, 0.49, 4.4 * eff_zoom, 8, 8),
                (0.68, 0.75, 0.0, 0.59, 5.8 * eff_zoom, 12, 16),
            )
        elif scene_arg == "story_cutscene":
            actors = (
                (0.51, 0.91, 0.0, 0.47, 4.0 * eff_zoom, 8, 8),
                (0.35, 0.90, 0.0, 0.48, 7.4 * eff_zoom, 12, 16),
                (0.67, 0.89, 0.0, 0.49, 7.2 * eff_zoom, 12, 16),
            )
        else:  # goal_celebration
            actors = (
                (0.41, 0.90, 12.0 * abs_wave, 0.47, 7.6 * eff_zoom, 12, 16),
                (0.79, 0.74, 6.0 + abs_wave * 2.0, 0.58, 3.8 * eff_zoom, 8, 8),
                (0.68, 0.76, 0.0, 0.60, 5.2 * eff_zoom, 12, 16),
            )
    elif scene_arg == "dribble":
        actors = (
            (0.56, 0.70, 0.0, 0.48, 2.2 * eff_zoom, 8, 8),
            (0.46, 0.69 + run_bob, 0.0, 0.49, 3.1 * eff_zoom, 12, 16),
            (0.67, 0.53, 0.0, 0.62, 2.5 * eff_zoom, 12, 16),
        )
    elif scene_arg == "duel_clash":
        actors = (
            (0.49, 0.64, 6.0 + abs_wave * 2.5, 0.41, 2.4 * eff_zoom, 8, 8),
            (0.39, 0.71 + run_bob * 0.6, 0.0, 0.42, 3.5 * eff_zoom, 12, 16),
            (0.59, 0.68, 0.0, 0.45, 3.4 * eff_zoom, 12, 16),
            (0.74, 0.48, 0.0, 0.70, 2.1 * eff_zoom, 12, 16),
        )
    elif scene_arg == "special_shot":
        actors = (
            (0.66, 0.56, 18.0 + wave * 3.5, 0.40, 2.5 * eff_zoom, 8, 8),
            (0.30, 0.71 + run_bob * 0.4, 0.0, 0.46, 3.3 * eff_zoom, 12, 16),
            (0.54, 0.57, 0.0, 0.56, 2.6 * eff_zoom, 12, 16),
        )
    elif scene_arg == "ball_flight":
        actors = (
            (0.24, 0.74 + run_bob * 0.5, 0.0, 0.39, 3.2 * eff_zoom, 12, 16),
            (0.50, 0.55, 34.0 + wave * 4.5, 0.44, 2.5 * eff_zoom, 8, 8),
            (0.62, 0.58, 0.0, 0.55, 2.7 * eff_zoom, 12, 16),
        )
    elif scene_arg == "keeper_save":
        actors = (
            (0.25, 0.78, 0.0, 0.34, 3.4 * eff_zoom, 12, 16),
            (0.56, 0.52, 23.0, 0.45, 2.4 * eff_zoom, 8, 8),
            (0.68, 0.58, 11.0 + abs_wave * 5.0, 0.54, 3.1 * eff_zoom, 12, 16),
        )
    elif scene_arg == "penalty_kick":
        actors = (
            (0.38, 0.72 + run_bob * 0.4, 0.0, 0.42, 3.4 * eff_zoom, 12, 16),
            (0.54, 0.66, 0.0, 0.48, 2.3 * eff_zoom, 8, 8),
            (0.78, 0.54, 0.0, 0.63, 2.6 * eff_zoom, 12, 16),
        )
    elif scene_arg == "story_cutscene":
        actors = (
            (0.50, 0.75, 0.0, 0.40, 2.1 * eff_zoom, 8, 8),
            (0.35, 0.71, 0.0, 0.44, 3.5 * eff_zoom, 12, 16),
            (0.65, 0.69, 0.0, 0.47, 3.4 * eff_zoom, 12, 16),
        )
    else:  # goal_celebration
        actors = (
            (0.43, 0.67, 12.0 * abs_wave, 0.43, 3.4 * eff_zoom, 12, 16),
            (0.80, 0.53, 4.0 + abs_wave * 2.0, 0.60, 2.1 * eff_zoom, 8, 8),
            (0.59, 0.54, 0.0, 0.64, 2.4 * eff_zoom, 12, 16),
        )

    best_actor_depth: float | None = None
    for cx, foot_y, height_px, depth, scale, spr_w, spr_h in actors:
        px_scale = scale * (360.0 / 270.0)
        box_w = (spr_w * px_scale) / 640.0
        box_h = (spr_h * px_scale) / 360.0
        y1 = foot_y - (height_px * eff_zoom) / 360.0
        x0 = cx - box_w * 0.5
        y0 = y1 - box_h
        if x0 <= uc <= x0 + box_w and y0 <= vc <= y1:
            if best_actor_depth is None or depth < best_actor_depth:
                best_actor_depth = depth
    if best_actor_depth is not None:
        return best_actor_depth

    if eye_level:
        if vc < horizon_frac:
            stand_top = max(0.16, horizon_frac - 0.23)
            return 0.86 if vc >= stand_top else 0.94
        ground_v = _clamp_float((vc - horizon_frac) / max(0.001, 1.0 - horizon_frac), 0.0, 1.0)
        return _clamp_float(0.84 - ground_v * 0.60, 0.20, 0.86)

    if vc < horizon_frac:
        return 0.92

    ground_v = _clamp_float((vc - horizon_frac) / max(0.001, 1.0 - horizon_frac), 0.0, 1.0)
    base_div = 1.0 if classic_flat else (0.35 + ground_v * 0.95) / eff_zoom
    proj_div = base_div * pitch_zoom
    world_x = (uc - 0.5) / max(0.20, proj_div) + 0.5 - pan_x
    if ground_v < 0.065 and 0.04 <= world_x <= 0.96:
        return 0.89
    return _clamp_float(1.0 - ground_v * 0.78, 0.15, 0.90)


def pick_focus_depth_at_uv(
    toybox_exe: Path | None,
    look_a: dict[str, Any],
    look_b: dict[str, Any] | None = None,
    *,
    u: float,
    v: float,
    compare_mode: str = "slot_a",
    showcase_scene: str = "dribble",
    frame_num: int = 1,
    width: int = 640,
    height: int = 360,
    backend: str = "cpu",
    sprite_folder: str = "",
) -> dict[str, Any]:
    """Query exact normalized [0.0, 1.0] scene depth at (u, v) via C++ binary or offline fallback."""
    uc = _clamp_float(u, 0.0, 1.0)
    vc = _clamp_float(v, 0.0, 1.0)
    backend_arg = normalize_toybox_backend(backend)
    scene_arg = normalize_showcase_scene(showcase_scene)
    merged_a = make_default_look()
    merged_a.update(look_a)
    merged_b = make_default_look()
    merged_b.update(look_b if look_b is not None else merged_a)

    if toybox_exe is not None and toybox_exe.is_file():
        with tempfile.TemporaryDirectory(prefix="captain_toybox_pick_") as tmp:
            tdir = Path(tmp)
            path_a = tdir / "look_a.json"
            path_b = tdir / "look_b.json"
            path_a.write_text(json.dumps(_native_cli_look_payload(merged_a)), encoding="utf-8")
            path_b.write_text(json.dumps(_native_cli_look_payload(merged_b)), encoding="utf-8")
            cmd = [
                str(toybox_exe),
                "--pick-focus-uv",
                f"{uc:.6f}",
                f"{vc:.6f}",
                "--look",
                str(path_a),
                "--look-b",
                str(path_b),
                "--compare",
                compare_mode,
                "--scene",
                scene_arg,
                "--backend",
                backend_arg,
                "--frame",
                str(max(1, int(frame_num))),
                "--width",
                str(max(16, int(width))),
                "--height",
                str(max(16, int(height))),
            ]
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
                raise RuntimeError((proc.stderr or proc.stdout).strip() or "captain-hd2d-toybox --pick-focus-uv failed")
            doc = json.loads(proc.stdout.strip().splitlines()[-1])
            doc["depth"] = _clamp_float(float(doc.get("depth", 0.52)), 0.0, 1.0)
            doc["focal_distance"] = doc["depth"]
            return doc

    active = merged_b if compare_mode == "slot_b" else merged_a
    if compare_mode == "side_by_side":
        sub_u = uc * 2.0 if uc < 0.5 else (uc - 0.5) * 2.0
        depth = sample_scene_depth_fallback_at_uv(
            active,
            sub_u,
            vc,
            frame_num=frame_num,
            classic_flat=(uc < 0.5),
            showcase_scene=scene_arg,
        )
    else:
        depth = sample_scene_depth_fallback_at_uv(
            active,
            uc,
            vc,
            frame_num=frame_num,
            classic_flat=(compare_mode == "classic_original"),
            showcase_scene=scene_arg,
        )
    return {
        "ok": True,
        "u": round(uc, 6),
        "v": round(vc, 6),
        "depth": round(depth, 4),
        "focal_distance": round(depth, 4),
        "width": int(width),
        "height": int(height),
        "compare_mode": compare_mode,
        "showcase_scene": scene_arg,
        "fallback": True,
        "requested_backend": backend_arg,
        "active_backend": "cpu",
    }


class _WorkerUnsupportedError(RuntimeError):
    """Raised when the Toybox binary does not support persistent --stdio-server mode."""


class _ToyboxWorkerClient:
    """Persistent stdio client keeping a warm captain-hd2d-toybox GL33/CPU session."""

    def __init__(self, toybox_exe: Path, work_dir: Path) -> None:
        self.toybox_exe = Path(toybox_exe)
        self.work_dir = Path(work_dir)
        self.work_dir.mkdir(parents=True, exist_ok=True)
        self._look_a_path = self.work_dir / "worker_look_a.json"
        self._look_b_path = self.work_dir / "worker_look_b.json"
        self._sprite_dir = self.work_dir / "worker_sprites"
        self._sprite_dir.mkdir(parents=True, exist_ok=True)
        self._proc: subprocess.Popen[str] | None = None
        self._unsupported = False
        self._last_a_text: str | None = None
        self._last_b_text: str | None = None

    def _start(self) -> subprocess.Popen[str]:
        if self._unsupported:
            raise _WorkerUnsupportedError("--stdio-server unsupported")
        if self._proc is not None and self._proc.poll() is None:
            return self._proc
        startupinfo = None
        if os.name == "nt":
            startupinfo = subprocess.STARTUPINFO()
            startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
            startupinfo.wShowWindow = 0
        self._proc = subprocess.Popen(
            [str(self.toybox_exe), "--stdio-server", "--backend", "auto"],
            cwd=str(REPO_ROOT),
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            startupinfo=startupinfo,
            text=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1,
        )
        return self._proc

    @staticmethod
    def _close_pipes(proc: subprocess.Popen[str]) -> None:
        for stream in (proc.stdin, proc.stdout, proc.stderr):
            if stream is not None:
                try:
                    stream.close()
                except Exception:
                    pass

    def _kill_proc(self) -> None:
        proc = self._proc
        self._proc = None
        if proc is None:
            return
        try:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(timeout=1.5)
        except Exception:
            try:
                proc.kill()
            except Exception:
                pass
        self._close_pipes(proc)

    def close(self) -> None:
        proc = self._proc
        if proc is not None and proc.poll() is None and proc.stdin is not None:
            try:
                proc.stdin.write('{"cmd":"quit"}\n')
                proc.stdin.flush()
                proc.wait(timeout=1.5)
                self._close_pipes(proc)
                self._proc = None
                return
            except Exception:
                pass
        self._kill_proc()

    def _request(self, payload: dict[str, Any]) -> dict[str, Any]:
        if self._unsupported:
            raise _WorkerUnsupportedError("--stdio-server unsupported")
        line_in = json.dumps(payload) + "\n"
        last_exc: Exception | None = None
        for attempt in range(2):
            proc = self._start()
            try:
                assert proc.stdin is not None and proc.stdout is not None
                proc.stdin.write(line_in)
                proc.stdin.flush()
                resp_line = proc.stdout.readline()
                if not resp_line:
                    rc = proc.poll()
                    err_txt = ""
                    if proc.stderr is not None:
                        try:
                            err_txt = proc.stderr.read().strip()
                        except Exception:
                            err_txt = ""
                    self._kill_proc()
                    if rc == 2 or "Unknown or incomplete option" in err_txt:
                        self._unsupported = True
                        raise _WorkerUnsupportedError(err_txt or "--stdio-server unsupported")
                    raise RuntimeError(err_txt or "Toybox worker exited unexpectedly")
                doc = json.loads(resp_line)
                if not isinstance(doc, dict):
                    raise RuntimeError("Invalid JSON response from Toybox worker")
                if not doc.get("ok"):
                    raise RuntimeError(str(doc.get("error") or "Toybox worker request failed"))
                return doc
            except _WorkerUnsupportedError:
                raise
            except Exception as exc:
                last_exc = exc
                self._kill_proc()
                if attempt == 0 and isinstance(exc, (BrokenPipeError, OSError)):
                    continue
                raise
        raise RuntimeError(str(last_exc or "Toybox worker failed"))

    def _sync_looks(self, look_a: dict[str, Any], look_b: dict[str, Any]) -> None:
        a_text = json.dumps(_native_cli_look_payload(look_a))
        b_text = json.dumps(_native_cli_look_payload(look_b))
        if a_text != self._last_a_text or not self._look_a_path.is_file():
            self._look_a_path.write_text(a_text, encoding="utf-8")
            self._last_a_text = a_text
        if b_text != self._last_b_text or not self._look_b_path.is_file():
            self._look_b_path.write_text(b_text, encoding="utf-8")
            self._last_b_text = b_text

    def _build_sprite_rgba_payload(self, sprite_folder: str) -> list[dict[str, Any]]:
        if not sprite_folder:
            return []
        out: list[dict[str, Any]] = []
        for slot, sw, sh, raw_p in scan_sprite_folder_overrides(Path(sprite_folder), self._sprite_dir):
            out.append({"slot": int(slot), "w": int(sw), "h": int(sh), "path": str(raw_p)})
        return out

    def render(
        self,
        look_a: dict[str, Any],
        look_b: dict[str, Any] | None = None,
        *,
        compare_mode: str = "slot_a",
        showcase_scene: str = "dribble",
        split_ratio: float = 0.5,
        frame_num: int = 1,
        width: int = 640,
        height: int = 360,
        backend: str = "auto",
        bursts: Sequence[str] = (),
        lut_override: str = "",
        custom_glsl_override: str = "",
        sprite_folder: str = "",
        stage: int | None = None,
        chr_rom: str = "",
        sprite_pack: str = "",
        live_scene_snapshot: str = "",
        out_bmp: Path,
        include_scopes: bool = False,
        include_delta: bool = False,
    ) -> dict[str, Any]:
        if compare_mode not in COMPARE_MODES:
            raise ValueError(f"Unsupported compare_mode: {compare_mode!r}")
        scene_arg = normalize_showcase_scene(showcase_scene)
        backend_arg = normalize_toybox_backend(backend)
        if stage is not None and not (1 <= int(stage) <= 34):
            raise ValueError(f"stage must be in 1..34 (got {stage!r})")
        merged_b = copy.deepcopy(look_a if look_b is None else look_b)
        self._sync_looks(look_a, merged_b)
        eff_lut = lut_override or str(look_a.get("lut_cube_path") or "")
        frag_source_look = merged_b if compare_mode == "slot_b" else look_a
        eff_frag = custom_glsl_override or (
            ""
            if compare_mode in ("classic_original", "depth_map")
            else str(frag_source_look.get("custom_glsl_path") or "")
        )
        req: dict[str, Any] = {
            "cmd": "render",
            "out_bmp": str(out_bmp),
            "look_a_path": str(self._look_a_path),
            "look_b_path": str(self._look_b_path),
            "compare": compare_mode,
            "scene": scene_arg,
            "camera_view": normalize_camera_view(str((frag_source_look if compare_mode == "slot_b" else look_a).get("camera_view") or "ct2_eye_level")),
            "split_ratio": float(split_ratio),
            "frame": max(1, int(frame_num)),
            "width": int(width),
            "height": int(height),
            "backend": backend_arg,
            "stage": int(stage) if stage is not None else 1,
            "chr_rom": str(chr_rom or ""),
            "sprite_pack": str(sprite_pack or ""),
            "live_scene_snapshot": str(live_scene_snapshot or ""),
            "lut": eff_lut if (eff_lut and Path(eff_lut).is_file()) else "",
            "custom_glsl": eff_frag if (eff_frag and Path(eff_frag).is_file()) else "",
            "bursts": [str(b) for b in bursts],
            "sprite_rgba": self._build_sprite_rgba_payload(sprite_folder),
            "include_scopes": bool(include_scopes),
            "include_delta": bool(include_delta),
        }
        t0 = time.perf_counter()
        stats = self._request(req)
        stats["render_ms"] = round(max(0.0, (time.perf_counter() - t0) * 1000.0), 3)
        return stats

    def pick_focus_uv(
        self,
        look_a: dict[str, Any],
        look_b: dict[str, Any] | None = None,
        *,
        u: float = 0.5,
        v: float = 0.5,
        compare_mode: str = "slot_a",
        showcase_scene: str = "dribble",
        frame_num: int = 1,
        width: int = 640,
        height: int = 360,
        backend: str = "auto",
        sprite_folder: str = "",
    ) -> dict[str, Any]:
        uc = _clamp_float(u, 0.0, 1.0)
        vc = _clamp_float(v, 0.0, 1.0)
        scene_arg = normalize_showcase_scene(showcase_scene)
        backend_arg = normalize_toybox_backend(backend)
        merged_a = copy.deepcopy(make_default_look())
        merged_a.update(copy.deepcopy(look_a))
        merged_b = copy.deepcopy(make_default_look())
        merged_b.update(copy.deepcopy(look_a if look_b is None else look_b))
        self._sync_looks(merged_a, merged_b)
        req: dict[str, Any] = {
            "cmd": "pick_focus_uv",
            "u": float(uc),
            "v": float(vc),
            "look_a_path": str(self._look_a_path),
            "look_b_path": str(self._look_b_path),
            "compare": compare_mode,
            "scene": scene_arg,
            "frame": max(1, int(frame_num)),
            "width": max(16, int(width)),
            "height": max(16, int(height)),
            "backend": backend_arg,
            "sprite_rgba": self._build_sprite_rgba_payload(sprite_folder),
        }
        doc = self._request(req)
        doc["depth"] = _clamp_float(float(doc.get("depth", 0.52)), 0.0, 1.0)
        doc["focal_distance"] = doc["depth"]
        return doc


def _recv_jsonrpc_line(sock: socket.socket, *, max_bytes: int = 65536) -> str:
    chunks: list[bytes] = []
    total = 0
    while total < max_bytes:
        chunk = sock.recv(4096)
        if not chunk:
            break
        chunks.append(chunk)
        total += len(chunk)
        if b"\n" in chunk:
            break
    return b"".join(chunks).decode("utf-8", errors="replace").strip()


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
            raw = _recv_jsonrpc_line(sock)
        if not raw:
            return {"ok": False, "error": "Empty response from live host"}
        line = raw.splitlines()[0].strip()
        resp = json.loads(line)
        if not isinstance(resp, dict):
            return {"ok": False, "error": "Invalid JSON-RPC response payload"}
        if "error" in resp:
            return {"ok": False, "error": resp["error"]}
        if "result" not in resp:
            return {"ok": False, "error": "JSON-RPC response missing 'result'"}
        return {"ok": True, "response": resp}
    except Exception as exc:
        return {"ok": False, "error": str(exc)}


def _normalize_live_snapshot_dict(raw: dict[str, Any]) -> dict[str, Any]:
    """Normalize either a captain.hd2d.toybox_live_snapshot.v1 dict or supervisory telemetry into a snapshot payload."""
    if not isinstance(raw, dict):
        raise ValueError("Live snapshot payload must be a JSON object")
    schema = raw.get("schema")
    if schema is not None and str(schema) != "captain.hd2d.toybox_live_snapshot.v1":
        raise ValueError(f"Unsupported live snapshot schema: {schema!r}")

    # Direct scene or mapped from supervisory match_phase
    scene_raw = str(raw.get("scene") or raw.get("showcase_scene") or "").strip().lower()
    if scene_raw in SHOWCASE_SCENES:
        scene = scene_raw
    else:
        phase = str(raw.get("match_phase") or "").strip().lower()
        if "penalty" in phase:
            scene = "penalty_kick"
        elif "celebrat" in phase or "goal_scored" in phase:
            scene = "goal_celebration"
        elif "keeper" in phase or "save" in phase or "catch" in phase:
            scene = "keeper_save"
        elif "flight" in phase or "pass" in phase:
            scene = "ball_flight"
        elif "shot" in phase:
            scene = "special_shot"
        elif "duel" in phase or "contact" in phase or "tackle" in phase or "menu" in phase:
            scene = "duel_clash"
        elif "story" in phase or "cutscene" in phase or "halftime" in phase:
            scene = "story_cutscene"
        else:
            scene = "dribble"

    stage_raw = raw.get("stage", raw.get("stage1"))
    if stage_raw is None and raw.get("stage0") is not None:
        stage_val = int(raw["stage0"]) + 1
    elif stage_raw is not None:
        stage_val = int(stage_raw)
    else:
        stage_val = 1
    if not (1 <= stage_val <= 34):
        raise ValueError(f"stage must be in 1..34 (got {stage_val!r})")

    snap: dict[str, Any] = {
        "schema": "captain.hd2d.toybox_live_snapshot.v1",
        "scene": scene,
        "stage": stage_val,
        "frame_num": max(1, int(raw.get("frame_num", raw.get("frame_index", raw.get("frame", 1))) or 1)),
        "home_goals": max(0, int(raw.get("home_goals", raw.get("score_home", 0)) or 0)),
        "away_goals": max(0, int(raw.get("away_goals", raw.get("score_away", 0)) or 0)),
    }
    if isinstance(raw.get("camera"), dict) or isinstance(raw.get("hd2d_camera"), dict):
        cam_src = raw.get("camera") if isinstance(raw.get("camera"), dict) else raw["hd2d_camera"]
        cam_out: dict[str, float] = {}
        tilt = cam_src.get("tilt_deg", cam_src.get("pitch_tilt_deg"))
        if tilt is not None:
            cam_out["tilt_deg"] = _clamp_float(float(tilt), 0.0, 45.0)
        if cam_src.get("fov_deg") is not None:
            cam_out["fov_deg"] = _clamp_float(float(cam_src["fov_deg"]), 25.0, 75.0)
        if cam_src.get("camera_height") is not None:
            hv = float(cam_src["camera_height"])
            cam_out["camera_height"] = (
                _clamp_float(0.5 + ((_clamp_float(hv, 60.0, 400.0) - 60.0) / 340.0) * 2.5, 0.5, 3.0)
                if hv > 10.0
                else _clamp_float(hv, 0.5, 3.0)
            )
        if cam_src.get("zoom") is not None:
            cam_out["zoom"] = _clamp_float(float(cam_src["zoom"]), 0.5, 2.0)
        focal = cam_src.get("focal_distance", cam_src.get("dof_focal_distance"))
        if focal is not None:
            fv = float(focal)
            cam_out["focal_distance"] = (
                _clamp_float((_clamp_float(fv, 50.0, 500.0) - 50.0) / 450.0, 0.0, 1.0)
                if fv > 2.0
                else _clamp_float(fv, 0.0, 1.0)
            )
        if cam_out:
            snap["camera"] = cam_out
    if isinstance(raw.get("actors"), list):
        snap["actors"] = raw["actors"]
    if isinstance(raw.get("ball"), dict):
        snap["ball"] = raw["ball"]
    return snap


def capture_live_frame_from_host_or_file(
    *,
    snapshot_path: Path | None = None,
    port: int = 47820,
    timeout: float = 0.45,
) -> dict[str, Any]:
    """Capture live telemetry from a running host (port 47820) or load/normalize a snapshot/recording JSON."""
    if snapshot_path is not None:
        p = Path(snapshot_path)
        if validator.has_link_component(p) or not p.is_file():
            return {"ok": False, "error": f"Snapshot file not found or invalid: {p}"}
        try:
            raw_obj = json.loads(p.read_text(encoding="utf-8"))
            snap = _normalize_live_snapshot_dict(raw_obj)
            return {"ok": True, "source": "snapshot_file", "path": str(p), "snapshot": snap}
        except Exception as exc:
            return {"ok": False, "error": str(exc)}

    req = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "get_telemetry", "params": {}}) + "\n"
    try:
        with socket.create_connection(("127.0.0.1", int(port)), timeout=timeout) as sock:
            sock.sendall(req.encode("utf-8"))
            raw = _recv_jsonrpc_line(sock)
        if not raw:
            return {"ok": False, "error": "Empty telemetry response from live host"}
        resp = json.loads(raw.splitlines()[0].strip())
        if not isinstance(resp, dict) or "error" in resp or "result" not in resp:
            return {"ok": False, "error": f"Invalid telemetry response: {resp!r}"}
        snap = _normalize_live_snapshot_dict(resp["result"])
        return {"ok": True, "source": "live_rpc", "snapshot": snap}
    except Exception as exc:
        return {"ok": False, "error": str(exc)}


def _clamp_float(value: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, float(value)))


def _validate_optional_cube_lut_path(raw_path: Any) -> str:
    """Return normalized path string only if *raw_path* points to an existing regular .cube file."""
    text = str(raw_path or "").strip()
    if not text or any(ord(ch) < 32 or ord(ch) == 127 for ch in text):
        return ""
    p = Path(text)
    if p.suffix.lower() != ".cube":
        return ""
    if validator.has_link_component(p) or not p.is_file():
        return ""
    return str(p)


def studio_preset_to_toybox_look(
    studio_preset: dict[str, Any],
    *,
    lut_cube_path: str = "",
    base_look: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Convert a Creator Studio HD-2D Look Preset payload to a Toybox look dict (captain.hd2d.toybox_look.v1)."""
    if not isinstance(studio_preset, dict):
        raise ValueError("studio_preset must be a dictionary")

    cam = studio_preset.get("hd2d_camera") if isinstance(studio_preset.get("hd2d_camera"), dict) else studio_preset

    def _pick(key: str, default: float) -> float:
        raw = studio_preset.get(key)
        if raw is None:
            raw = cam.get(key, default)
        val = float(raw)
        if not math.isfinite(val):
            raise ValueError(f"Non-finite studio preset value for {key!r}")
        return val

    db = studio_preset.get("dof_bloom") if isinstance(studio_preset.get("dof_bloom"), dict) else {}
    cg = studio_preset.get("color_grade") if isinstance(studio_preset.get("color_grade"), dict) else {}
    at = studio_preset.get("atmosphere") if isinstance(studio_preset.get("atmosphere"), dict) else {}
    rim = studio_preset.get("sprite_rim") if isinstance(studio_preset.get("sprite_rim"), dict) else {}

    look = copy.deepcopy(make_default_look())
    if isinstance(base_look, dict):
        look.update(copy.deepcopy(base_look))
    look["schema"] = LOOK_SCHEMA
    look["format_version"] = 1

    raw_name = str(studio_preset.get("look_bundle_name") or studio_preset.get("preset") or "studio_look").strip()
    look["look_name"] = raw_name[:64] or "studio_look"

    preset_tag = str(studio_preset.get("preset") or studio_preset.get("look_bundle_name") or "").strip().lower()
    weather_sheen = _clamp_float(float(at.get("weather_sheen", 0.0)), 0.0, 1.0)
    sun_shaft = _clamp_float(float(at.get("sun_shaft_intensity", 0.0)), 0.0, 1.0)
    sr = _clamp_float(float(cg.get("shadow_tint_r", 1.0)), 0.0, 1.0)
    sg = _clamp_float(float(cg.get("shadow_tint_g", 1.0)), 0.0, 1.0)
    sb = _clamp_float(float(cg.get("shadow_tint_b", 1.0)), 0.0, 1.0)

    raw_weather_mood = studio_preset.get("weather_mood")
    if raw_weather_mood is not None and str(raw_weather_mood).strip():
        weather_mood = normalize_weather_mood(str(raw_weather_mood))
    elif "snow" in preset_tag:
        weather_mood = "snow"
    elif "rain" in preset_tag or weather_sheen >= 0.45:
        weather_mood = "rain_derby"
    elif "night" in preset_tag or "floodlight" in preset_tag or ((sb - sr) >= 0.15 and sun_shaft >= 0.65):
        weather_mood = "night_floodlight"
    elif "sunset" in preset_tag or "dusk" in preset_tag or "golden" in preset_tag or (sr - sb) >= 0.15:
        weather_mood = "golden_sunset"
    else:
        weather_mood = "clear_day"
    look["weather_mood"] = weather_mood

    raw_scene = studio_preset.get("showcase_scene")
    if raw_scene is not None and str(raw_scene).strip():
        look["showcase_scene"] = normalize_showcase_scene(str(raw_scene))
    else:
        look["showcase_scene"] = normalize_showcase_scene(str(look.get("showcase_scene") or "dribble"))

    look["tilt_deg"] = round(_clamp_float(_pick("pitch_tilt_deg", 0.0), 0.0, 45.0), 4)
    look["fov_deg"] = round(_clamp_float(_pick("fov_deg", 45.0), 25.0, 75.0), 4)
    studio_h = _clamp_float(_pick("camera_height", 180.0), 60.0, 400.0)
    look["camera_height"] = round(0.5 + ((studio_h - 60.0) / 340.0) * 2.5, 4)

    studio_dof_dist = _clamp_float(_pick("dof_focal_distance", 180.0), 50.0, 500.0)
    look["focal_distance"] = round((studio_dof_dist - 50.0) / 450.0, 4)
    dof_str = _clamp_float(_pick("dof_strength", 0.0), 0.0, 1.0)
    look["aperture_blur"] = round(dof_str, 4)
    look["dof_enabled"] = dof_str > 0.0

    focal_band = _clamp_float(float(db.get("focal_band", 1.0)), 0.10, 1.00)
    look["far_falloff"] = round(focal_band, 4)
    look["near_falloff"] = round(_clamp_float(focal_band * 0.85, 0.02, 1.00), 4)
    look["bloom_threshold"] = round(_clamp_float(float(db.get("bloom_threshold", 0.78)), 0.35, 1.00), 4)
    bloom_knee = _clamp_float(float(db.get("bloom_knee", 0.15)), 0.00, 0.50)
    look["bloom_intensity"] = round(_clamp_float(bloom_knee * 2.0, 0.0, 2.0), 4)

    shadow_str = _clamp_float(_pick("ground_shadow_strength", 0.0), 0.0, 1.0)
    look["shadow_opacity"] = round(shadow_str, 4)
    look["shadows_enabled"] = shadow_str > 0.0
    look["shadow_softness"] = round(_clamp_float(_pick("shadow_softness", 0.0), 0.0, 1.0), 4)

    raw_az = float(at.get("sun_azimuth_deg", 45.0))
    az = raw_az % 360.0
    if az > 180.0:
        az -= 360.0
    look["sun_azimuth_deg"] = round(az, 4)

    cg_contrast = float(cg["contrast"]) if "contrast" in cg else _pick("ambient_contrast", 1.0)
    look["contrast"] = round(_clamp_float(cg_contrast, 0.5, 1.8), 4)
    look["saturation"] = round(_clamp_float(float(cg.get("saturation", 1.0)), 0.0, 2.0), 4)
    look["ambient_r"] = round(sr, 4)
    look["ambient_g"] = round(sg, 4)
    look["ambient_b"] = round(sb, 4)
    look["warmth"] = round(_clamp_float((sr - sb) * 0.75, -1.0, 1.0), 4)

    look["floodlight_intensity"] = round(_clamp_float(sun_shaft * 1.5, 0.0, 2.0), 4)
    if weather_mood == "snow":
        look["rain_density"] = 0.0
        if "snow_density" in studio_preset and studio_preset["snow_density"] is not None:
            look["snow_density"] = round(_clamp_float(float(studio_preset["snow_density"]), 0.0, 1.0), 4)
        elif weather_sheen > 0.0:
            look["snow_density"] = round(weather_sheen, 4)
        else:
            look["snow_density"] = float(MOOD_STARTERS["snow"]["snow_density"])
    else:
        look["rain_density"] = round(weather_sheen, 4)
        look["snow_density"] = 0.0
    rim_int = _clamp_float(float(rim.get("intensity", 0.0)), 0.0, 1.0)
    look["rim_light_strength"] = round(_clamp_float(rim_int * 1.25, 0.0, 2.0), 4)

    if has_explicit_synth_lut_fields(studio_preset):
        synth_p = _extract_synth_lut_from_payload(studio_preset)
        look["synth_lut"] = synth_p
        look["lut_mood_preset"] = str(synth_p["preset"])
    else:
        look["synth_lut"] = _extract_synth_lut_from_payload(look)

    raw_lut = lut_cube_path if lut_cube_path else studio_preset.get("lut_cube_path", "")
    look["lut_cube_path"] = _validate_optional_cube_lut_path(raw_lut)
    return look


def toybox_look_to_studio_preset(toybox_look: dict[str, Any]) -> dict[str, Any]:
    """Convert a Toybox Look dict (captain.hd2d.toybox_look.v1) to a Creator Studio Look Preset."""
    if not isinstance(toybox_look, dict):
        raise ValueError("toybox_look must be a dictionary")
    schema = toybox_look.get("schema")
    if schema is not None and schema != LOOK_SCHEMA:
        raise ValueError("Invalid HD-2D Toybox look JSON schema")

    src = copy.deepcopy(make_default_look())
    src.update(copy.deepcopy(toybox_look))

    tilt_deg = round(_clamp_float(float(src["tilt_deg"]), 0.0, 45.0), 4)
    fov_deg = round(_clamp_float(float(src["fov_deg"]), 20.0, 75.0), 4)
    toy_h = _clamp_float(float(src["camera_height"]), 0.5, 3.0)
    camera_height = round(60.0 + ((toy_h - 0.5) / 2.5) * 340.0, 4)

    toy_focal = _clamp_float(float(src["focal_distance"]), 0.0, 1.0)
    dof_focal_distance = round(50.0 + toy_focal * 450.0, 4)
    dof_strength = round(_clamp_float(float(src["aperture_blur"]), 0.0, 1.0), 4) if bool(src.get("dof_enabled", True)) else 0.0
    focal_band = round(_clamp_float(float(src["far_falloff"]), 0.10, 1.00), 4)
    bloom_threshold = round(_clamp_float(float(src["bloom_threshold"]), 0.35, 1.00), 4)
    bloom_knee = round(_clamp_float(float(src["bloom_intensity"]) * 0.5, 0.00, 0.50), 4)

    ground_shadow_strength = (
        round(_clamp_float(float(src["shadow_opacity"]), 0.0, 1.0), 4)
        if bool(src.get("shadows_enabled", True))
        else 0.0
    )
    shadow_softness = round(_clamp_float(float(src["shadow_softness"]), 0.0, 1.0), 4)

    contrast = round(_clamp_float(float(src["contrast"]), 0.50, 1.50), 4)
    saturation = round(_clamp_float(float(src["saturation"]), 0.00, 2.00), 4)
    amb_r = _clamp_float(float(src["ambient_r"]), 0.00, 1.50)
    amb_g = _clamp_float(float(src["ambient_g"]), 0.00, 1.50)
    amb_b = _clamp_float(float(src["ambient_b"]), 0.00, 1.50)
    warmth = _clamp_float(float(src["warmth"]), -1.0, 1.0)
    base_warmth = _clamp_float((amb_r - amb_b) * 0.75, -1.0, 1.0)
    warmth_delta = warmth - base_warmth
    shadow_tint_r = round(_clamp_float(amb_r + warmth_delta * 0.25, 0.00, 1.00), 4)
    shadow_tint_g = round(_clamp_float(amb_g, 0.00, 1.00), 4)
    shadow_tint_b = round(_clamp_float(amb_b - warmth_delta * 0.25, 0.00, 1.00), 4)

    mood = normalize_weather_mood(str(src.get("weather_mood") or "clear_day"))
    showcase_scene = normalize_showcase_scene(str(src.get("showcase_scene") or "dribble"))
    synth_lut = _extract_synth_lut_from_payload(src)

    is_flat = (
        tilt_deg == 0.0
        and dof_strength == 0.0
        and ground_shadow_strength == 0.0
        and shadow_softness == 0.0
        and float(src.get("floodlight_intensity", 0.0)) == 0.0
        and float(src.get("rim_light_strength", 0.0)) == 0.0
        and float(src.get("rain_density", 0.0)) == 0.0
        and float(src.get("snow_density", 0.0)) == 0.0
    )
    if mood == "rain_derby":
        horizon_fog_density, sky_horizon_mix, vignette_strength = 0.78, 0.68, 0.38
    elif mood == "snow":
        horizon_fog_density, sky_horizon_mix, vignette_strength = 0.66, 0.72, 0.22
    elif mood == "night_floodlight":
        horizon_fog_density, sky_horizon_mix, vignette_strength = 0.48, 0.32, 0.44
    elif mood == "golden_sunset":
        horizon_fog_density, sky_horizon_mix, vignette_strength = 0.30, 0.58, 0.24
    else:
        horizon_fog_density = 0.0 if is_flat else 0.22
        sky_horizon_mix = 0.0 if is_flat else 0.46
        vignette_strength = 0.0 if is_flat else 0.14

    sun_azimuth_deg = round(float(src["sun_azimuth_deg"]) % 360.0, 4)
    sun_shaft_intensity = round(_clamp_float(float(src["floodlight_intensity"]) / 1.5, 0.00, 1.00), 4)
    eff_sheen = float(src.get("snow_density", 0.0)) if (mood == "snow" and float(src.get("rain_density", 0.0)) == 0.0) else float(src.get("rain_density", 0.0))
    weather_sheen = round(_clamp_float(eff_sheen, 0.00, 1.00), 4)

    rim_intensity = round(_clamp_float(float(src["rim_light_strength"]) / 1.25, 0.00, 1.00), 4)
    rim_r = 1.0 if is_flat else round(_clamp_float(amb_r, 0.0, 1.0), 4)
    rim_g = 0.92 if is_flat else round(_clamp_float(amb_g, 0.0, 1.0), 4)
    rim_b = 0.72 if is_flat else round(_clamp_float(amb_b, 0.0, 1.0), 4)

    raw_name = "".join(ch for ch in str(src.get("look_name") or "").strip() if ord(ch) >= 0x20 and ord(ch) != 0x7F)
    clean_name = raw_name[:47].strip()

    preset_out: dict[str, Any] = {
        "schema_version": 1,
        "preset": "classic_flat" if (is_flat and clean_name == "classic_flat") else "custom",
        "pitch_tilt_deg": tilt_deg,
        "fov_deg": fov_deg,
        "camera_height": camera_height,
        "dof_focal_distance": dof_focal_distance,
        "dof_strength": dof_strength,
        "horizon_fog_density": horizon_fog_density,
        "ground_shadow_strength": ground_shadow_strength,
        "shadow_softness": shadow_softness,
        "ambient_contrast": contrast,
        "dof_bloom": {
            "focal_y": 0.50,
            "focal_band": focal_band,
            "bloom_threshold": bloom_threshold,
            "bloom_knee": bloom_knee,
        },
        "color_grade": {
            "vignette_strength": vignette_strength,
            "shadow_tint_r": shadow_tint_r,
            "shadow_tint_g": shadow_tint_g,
            "shadow_tint_b": shadow_tint_b,
            "saturation": saturation,
            "contrast": contrast,
        },
        "atmosphere": {
            "sky_horizon_mix": sky_horizon_mix,
            "sun_shaft_intensity": sun_shaft_intensity,
            "sun_azimuth_deg": sun_azimuth_deg,
            "weather_sheen": weather_sheen,
        },
        "sprite_rim": {
            "intensity": rim_intensity,
            "thickness_px": 1.5 if is_flat else 2.0,
            "r": rim_r,
            "g": rim_g,
            "b": rim_b,
            "angle_deg": sun_azimuth_deg,
        },
        "weather_mood": mood,
        "showcase_scene": showcase_scene,
        "synth_lut": {
            "preset": str(synth_lut["preset"]),
            "size": int(synth_lut["size"]),
            "lift": list(synth_lut["lift"]),
            "gamma": list(synth_lut["gamma"]),
            "gain": list(synth_lut["gain"]),
            "contrast": float(synth_lut["contrast"]),
            "saturation": float(synth_lut["saturation"]),
            "warmth": float(synth_lut["warmth"]),
            "highlight_rolloff": float(synth_lut["highlight_rolloff"]),
        },
        "morph_frames": 0,
    }
    if clean_name and clean_name != "classic_flat":
        preset_out["look_bundle_name"] = clean_name
    return preset_out


def launch_toybox_ui(
    build_dir: Path | None = None,
    parent_widget: Any | None = None,
    *,
    initial_look_a: dict[str, Any] | None = None,
    favorites_path: Path | None = None,
) -> Any:
    """Create and show the interactive PySide6 HD-2D Look-Dev Toybox window."""
    from PySide6.QtCore import QEvent, QPointF, QRectF, QSize, Qt, QTimer  # type: ignore[import-not-found]
    from PySide6.QtGui import (  # type: ignore[import-not-found]
        QColor,
        QFont,
        QIcon,
        QImage,
        QKeySequence,
        QPainter,
        QPen,
        QPixmap,
        QShortcut,
    )
    from PySide6.QtWidgets import (  # type: ignore[import-not-found]
        QAbstractSpinBox,
        QApplication,
        QCheckBox,
        QComboBox,
        QDialog,
        QDialogButtonBox,
        QDoubleSpinBox,
        QFileDialog,
        QFormLayout,
        QGroupBox,
        QHBoxLayout,
        QHeaderView,
        QLabel,
        QLineEdit,
        QMainWindow,
        QPushButton,
        QScrollArea,
        QSizePolicy,
        QSlider,
        QSpinBox,
        QTableWidget,
        QTableWidgetItem,
        QVBoxLayout,
        QWidget,
    )

    class _WheelSafeSpinBox(QDoubleSpinBox):
        """QDoubleSpinBox that ignores accidental wheel events unless explicitly focused."""

        def __init__(self, parent: QWidget | None = None) -> None:
            super().__init__(parent)
            self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
            if self.lineEdit() is not None:
                self.lineEdit().installEventFilter(self)

        def eventFilter(self, watched: Any, event: Any) -> bool:  # noqa: N802
            if watched is self.lineEdit() and event.type() == QEvent.Type.ShortcutOverride:
                mods = event.modifiers()
                if not (mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.AltModifier)):
                    if event.key() in (
                        Qt.Key.Key_0,
                        Qt.Key.Key_1,
                        Qt.Key.Key_2,
                        Qt.Key.Key_3,
                        Qt.Key.Key_4,
                        Qt.Key.Key_5,
                        Qt.Key.Key_6,
                        Qt.Key.Key_7,
                        Qt.Key.Key_8,
                        Qt.Key.Key_9,
                        Qt.Key.Key_Period,
                        Qt.Key.Key_Minus,
                    ):
                        event.accept()
                        return True
            return super().eventFilter(watched, event)

        def wheelEvent(self, event: Any) -> None:  # noqa: N802
            if not self.hasFocus():
                event.ignore()
                return
            super().wheelEvent(event)

    class _WheelSafeIntSpinBox(QSpinBox):
        """QSpinBox that ignores accidental wheel events unless explicitly focused."""

        def __init__(self, parent: QWidget | None = None) -> None:
            super().__init__(parent)
            self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
            if self.lineEdit() is not None:
                self.lineEdit().installEventFilter(self)

        def eventFilter(self, watched: Any, event: Any) -> bool:  # noqa: N802
            if watched is self.lineEdit() and event.type() == QEvent.Type.ShortcutOverride:
                mods = event.modifiers()
                if not (mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.AltModifier)):
                    if Qt.Key.Key_0 <= event.key() <= Qt.Key.Key_9:
                        event.accept()
                        return True
            return super().eventFilter(watched, event)

        def wheelEvent(self, event: Any) -> None:  # noqa: N802
            if not self.hasFocus():
                event.ignore()
                return
            super().wheelEvent(event)

    class ToyboxScopesWidget(QWidget):
        """DaVinci-style RGB Parade + Luma Histogram + Shadow/Highlight Clipping scope panel."""

        def __init__(self, parent: QWidget | None = None) -> None:
            super().__init__(parent)
            self._metrics: dict[str, Any] | None = None
            self._delta_metrics: dict[str, Any] | None = None
            self._snapshot_delta_metrics: dict[str, Any] | None = None
            self._metrics_seq: int = 0
            self._scope_cache_pm: QPixmap | None = None
            self._scope_cache_key: tuple[Any, ...] | None = None
            self.setMinimumHeight(164)
            self.setMaximumHeight(196)
            self.setMinimumWidth(520)

            layout = QVBoxLayout(self)
            layout.setContentsMargins(6, 0, 6, 4)
            layout.setSpacing(0)
            layout.addStretch(1)
            self.telemetry_label = QLabel("Telemetry: awaiting render...", self)
            self.telemetry_label.setAlignment(Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft)
            self.telemetry_label.setStyleSheet(
                "QLabel { color: #b8cbe2; background-color: transparent; font-size: 10px; padding: 1px 2px; }"
            )
            layout.addWidget(self.telemetry_label)

        def _refresh_telemetry_label(self) -> None:
            summary = format_scope_telemetry_summary(self._metrics, self._delta_metrics)
            self.telemetry_label.setText(summary)
            tip_parts: list[str] = []
            if self._delta_metrics:
                d = self._delta_metrics
                tip_parts.append(
                    f"Classic vs HD-2D: Classic Luma={float(d.get('classic_avg_luma', 0.0)) * 100.0:.2f}%, "
                    f"HD-2D Luma={float(d.get('hd2d_avg_luma', 0.0)) * 100.0:.2f}%, "
                    f"Mean Luma Delta={float(d.get('mean_luma_delta', 0.0)):+.6f} "
                    f"({float(d.get('mean_luma_delta_pct', 0.0)):+.2f}%), "
                    f"RMS Diff={float(d.get('rms_color_diff', 0.0)):.6f} "
                    f"({float(d.get('rms_color_diff_u8', 0.0)):.2f}/255), "
                    f"Max Channel Delta={int(d.get('max_channel_delta_u8', 0))}/255, "
                    f"Changed Pixels={float(d.get('changed_pixel_pct', 0.0)):.2f}%"
                )
            if self._snapshot_delta_metrics:
                tip_parts.append(format_snapshot_delta_summary(self._snapshot_delta_metrics))
            self.telemetry_label.setToolTip("\n".join(tip_parts))

        def set_metrics(self, metrics: dict[str, Any] | None) -> None:
            self._metrics = metrics
            self._metrics_seq += 1
            self._scope_cache_pm = None
            self._refresh_telemetry_label()
            self.update()

        def set_delta_metrics(self, delta_metrics: dict[str, Any] | None) -> None:
            self._delta_metrics = delta_metrics
            self._refresh_telemetry_label()
            self.update()

        def set_snapshot_delta_metrics(self, delta_metrics: dict[str, Any] | None) -> None:
            self._snapshot_delta_metrics = delta_metrics
            self._refresh_telemetry_label()

        def _render_scopes_to_painter(self, painter: QPainter, w: float, h: float, footer_h: float) -> None:
            painter.setRenderHint(QPainter.RenderHint.Antialiasing, False)
            painter.fillRect(QRectF(0.0, 0.0, w, h), QColor(14, 17, 24))
            painter.setPen(QPen(QColor(43, 51, 68), 1.0))
            painter.drawRect(QRectF(0.5, 0.5, max(1.0, w - 1.0), max(1.0, h - 1.0)))

            header_h = 20.0
            font = QFont()
            font.setPointSize(8)
            painter.setFont(font)

            metrics = self._metrics
            if not metrics:
                painter.setPen(QColor(150, 165, 190))
                painter.drawText(QRectF(8.0, 4.0, w - 16.0, max(20.0, h - 26.0)), Qt.AlignmentFlag.AlignCenter, "Scopes awaiting render...")
                return

            avg_pct = float(metrics.get("avg_luma", 0.0)) * 100.0
            sh_pct = float(metrics.get("shadow_crush_pct", metrics.get("shadow_clip_pct", 0.0)))
            hi_pct = float(metrics.get("highlight_clip_pct", 0.0))

            painter.setPen(QColor(135, 195, 235))
            painter.drawText(QRectF(8.0, 2.0, 220.0, header_h), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, "SCOPES: RGB PARADE | LUMA HIST")

            clip_x = max(210.0, w - 340.0)
            painter.setPen(QColor(210, 220, 236))
            painter.drawText(
                QRectF(clip_x, 2.0, 110.0, header_h),
                Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight,
                f"Avg: {avg_pct:.1f}%",
            )
            painter.setPen(QColor(100, 210, 255) if sh_pct <= 1.0 else QColor(255, 112, 67))
            painter.drawText(
                QRectF(clip_x + 112.0, 2.0, 108.0, header_h),
                Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight,
                f"Shad: {sh_pct:.2f}%",
            )
            painter.setPen(QColor(210, 220, 236) if hi_pct <= 1.0 else QColor(255, 180, 75))
            painter.drawText(
                QRectF(clip_x + 220.0, 2.0, w - (clip_x + 228.0), header_h),
                Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight,
                f"Hi: {hi_pct:.2f}%",
            )

            pad_x = 8.0
            pad_bot = 6.0 + footer_h
            gap = 10.0
            scope_top = header_h + 2.0
            scope_h = max(24.0, h - scope_top - pad_bot)
            parade_w = max(120.0, (w - pad_x * 2.0 - gap) * 0.58)
            hist_x = pad_x + parade_w + gap
            hist_w = max(80.0, w - pad_x - hist_x)

            # Graticule lines across both scopes
            for rect in (QRectF(pad_x, scope_top, parade_w, scope_h), QRectF(hist_x, scope_top, hist_w, scope_h)):
                painter.fillRect(rect, QColor(10, 13, 19))
                painter.setPen(QPen(QColor(30, 37, 52), 1.0))
                for frac in (0.25, 0.5, 0.75):
                    gy = rect.top() + rect.height() * frac
                    painter.drawLine(int(round(rect.left())), int(round(gy)), int(round(rect.right())), int(round(gy)))
                painter.setPen(QPen(QColor(40, 48, 66), 1.0))
                painter.drawRect(rect)

            # RGB Parade (3 side-by-side waveforms)
            sub_w = parade_w / 3.0
            n_bins = max(2, int(metrics.get("bins", 64)))
            channels = (
                ("R", metrics.get("r_parade", ()), QColor(242, 82, 82)),
                ("G", metrics.get("g_parade", ()), QColor(92, 214, 112)),
                ("B", metrics.get("b_parade", ()), QColor(82, 168, 250)),
            )
            for idx, (label, parade, base_col) in enumerate(channels):
                sx = pad_x + idx * sub_w
                if idx > 0:
                    painter.setPen(QPen(QColor(36, 44, 60), 1.0))
                    painter.drawLine(int(round(sx)), int(round(scope_top)), int(round(sx)), int(round(scope_top + scope_h)))
                n_cols = max(1, len(parade))
                col_w = max(1.0, (sub_w - 2.0) / n_cols)
                bin_h = max(1.0, scope_h / n_bins)
                rect_w = max(1.0, col_w)
                rect_h = max(1.2, bin_h)
                for cx_i, col_bins in enumerate(parade):
                    col_max = max(col_bins) if col_bins else 0
                    if col_max <= 0:
                        continue
                    denom = math.log1p(float(col_max))
                    px = sx + 1.0 + cx_i * col_w
                    for b_i, cnt in enumerate(col_bins):
                        if cnt <= 0:
                            continue
                        norm = math.log1p(float(cnt)) / denom if denom > 0.0 else 1.0
                        alpha = min(250, max(55, int(round(55.0 + norm * 195.0))))
                        col = QColor(base_col.red(), base_col.green(), base_col.blue(), alpha)
                        py = scope_top + scope_h - ((b_i + 1) / n_bins) * scope_h
                        painter.fillRect(QRectF(px, py, rect_w, rect_h), col)
                painter.setPen(QColor(base_col.red(), base_col.green(), base_col.blue(), 220))
                painter.drawText(QRectF(sx + 4.0, scope_top + 2.0, 18.0, 14.0), Qt.AlignmentFlag.AlignLeft, label)

            # Luma Histogram bars
            l_hist = metrics.get("luma_hist", ())
            max_l = max(l_hist) if l_hist else 0
            if max_l > 0 and len(l_hist) > 0:
                n_h = len(l_hist)
                bar_w = max(1.0, (hist_w - 4.0) / n_h)
                denom_l = math.log1p(float(max_l))
                for b_i, cnt in enumerate(l_hist):
                    if cnt <= 0:
                        continue
                    # Blend linear and log height so peaks and shadows both read cleanly.
                    lin = float(cnt) / float(max_l)
                    logv = math.log1p(float(cnt)) / denom_l if denom_l > 0.0 else lin
                    frac = 0.45 * lin + 0.55 * logv
                    bh = max(1.5, frac * (scope_h - 6.0))
                    bx = hist_x + 2.0 + b_i * bar_w
                    by = scope_top + scope_h - bh
                    if b_i == 0 and sh_pct > 1.0:
                        bar_col = QColor(90, 200, 255, 225)
                    elif b_i == n_h - 1 and hi_pct > 1.0:
                        bar_col = QColor(255, 190, 80, 230)
                    else:
                        bar_col = QColor(210, 222, 238, 210)
                    painter.fillRect(QRectF(bx, by, max(1.0, bar_w - 0.5), bh), bar_col)
            painter.setPen(QColor(180, 195, 218, 210))
            painter.drawText(QRectF(hist_x + 5.0, scope_top + 2.0, hist_w - 10.0, 14.0), Qt.AlignmentFlag.AlignLeft, "LUMA")

        def paintEvent(self, event: Any) -> None:  # noqa: N802
            iw = max(1, int(self.width()))
            ih = max(1, int(self.height()))
            footer_h = float(max(18, self.telemetry_label.height() + 4)) if self.telemetry_label.isVisible() else 0.0
            cache_key = (self._metrics_seq, iw, ih, int(round(footer_h)))
            if self._scope_cache_pm is None or self._scope_cache_key != cache_key:
                pm = QPixmap(iw, ih)
                pm.fill(QColor(14, 17, 24))
                p = QPainter(pm)
                self._render_scopes_to_painter(p, float(iw), float(ih), footer_h)
                p.end()
                self._scope_cache_pm = pm
                self._scope_cache_key = cache_key
            painter = QPainter(self)
            painter.drawPixmap(0, 0, self._scope_cache_pm)
            painter.end()

    class ToyboxPreviewLabel(QLabel):
        """Interactive preview viewport: Split-Wipe drag, Right/Alt+Left camera drag, Wheel DoF scrub, dbl-click reset."""

        def __init__(self, owner: "Hd2dLookDevToyboxWindow", parent: QWidget | None = None) -> None:
            super().__init__("Rendering sandbox...", parent)
            self._owner = owner
            self._dragging_split = False
            self._dragging_camera = False
            self._cam_drag_last = QPointF(0.0, 0.0)
            self.setAlignment(Qt.AlignmentFlag.AlignCenter)
            self.setMinimumSize(640, 360)
            self.setStyleSheet("background-color: #12151c; border: 1px solid #2b3344;")
            self.setContextMenuPolicy(Qt.ContextMenuPolicy.NoContextMenu)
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

        def _uv_from_pos(self, pos_x: float, pos_y: float) -> tuple[float, float]:
            rect = self.image_rect()
            u = (pos_x - rect.left()) / max(1.0, rect.width())
            v = (pos_y - rect.top()) / max(1.0, rect.height())
            return max(0.0, min(1.0, u)), max(0.0, min(1.0, v))

        def mousePressEvent(self, event: Any) -> None:  # noqa: N802
            mods = event.modifiers()
            alt_held = bool(mods & Qt.KeyboardModifier.AltModifier)
            shift_held = bool(mods & Qt.KeyboardModifier.ShiftModifier)
            if event.button() == Qt.MouseButton.RightButton or (
                event.button() == Qt.MouseButton.LeftButton and alt_held
            ):
                self._dragging_camera = True
                self._cam_drag_last = QPointF(float(event.position().x()), float(event.position().y()))
                self._owner.begin_gesture_edit()
                self.setCursor(Qt.CursorShape.ClosedHandCursor)
                event.accept()
                return
            if event.button() == Qt.MouseButton.LeftButton and (shift_held or self._owner.pick_focus_mode):
                u, v = self._uv_from_pos(float(event.position().x()), float(event.position().y()))
                self._owner.pick_focus_at_uv(u, v)
                event.accept()
                return
            if event.button() == Qt.MouseButton.LeftButton and self._owner.compare_mode == "split_wipe":
                self._dragging_split = True
                self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=True)
                event.accept()
                return
            super().mousePressEvent(event)

        def mouseMoveEvent(self, event: Any) -> None:  # noqa: N802
            if self._dragging_camera and (
                (event.buttons() & Qt.MouseButton.RightButton)
                or (event.buttons() & Qt.MouseButton.LeftButton)
            ):
                pos = QPointF(float(event.position().x()), float(event.position().y()))
                dx = pos.x() - self._cam_drag_last.x()
                dy = pos.y() - self._cam_drag_last.y()
                self._cam_drag_last = pos
                height_only = bool(event.modifiers() & Qt.KeyboardModifier.ShiftModifier)
                self._owner.nudge_camera_from_drag(dx, dy, height_only=height_only, debounce=True)
                event.accept()
                return
            if self._owner.pick_focus_mode or (event.modifiers() & Qt.KeyboardModifier.ShiftModifier):
                self.setCursor(Qt.CursorShape.CrossCursor)
            elif self._owner.compare_mode == "split_wipe":
                self.setCursor(Qt.CursorShape.SplitHCursor)
                if self._dragging_split and (event.buttons() & Qt.MouseButton.LeftButton):
                    self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=False)
                    self._owner.request_preview_refresh()
                    event.accept()
                    return
            else:
                self.setCursor(Qt.CursorShape.ArrowCursor)
            super().mouseMoveEvent(event)

        def mouseReleaseEvent(self, event: Any) -> None:  # noqa: N802
            if self._dragging_camera and event.button() in (
                Qt.MouseButton.RightButton,
                Qt.MouseButton.LeftButton,
            ):
                self._dragging_camera = False
                self._owner.end_gesture_edit()
                self.setCursor(
                    Qt.CursorShape.SplitHCursor
                    if self._owner.compare_mode == "split_wipe"
                    else Qt.CursorShape.ArrowCursor
                )
                event.accept()
                return
            if event.button() == Qt.MouseButton.LeftButton and self._dragging_split:
                self._dragging_split = False
                self._owner.set_split_ratio(self._ratio_from_pos_x(float(event.position().x())), refresh=True)
                event.accept()
                return
            super().mouseReleaseEvent(event)

        def wheelEvent(self, event: Any) -> None:  # noqa: N802
            mods = event.modifiers()
            has_mod = bool(mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.ShiftModifier))
            if self._owner.zoom_mode == "2x" and not has_mod:
                super().wheelEvent(event)
                return
            dy = float(event.angleDelta().y())
            if abs(dy) > 0.0:
                steps = dy / 120.0
            else:
                steps = float(event.pixelDelta().y()) / 60.0
            if abs(steps) < 1e-4:
                super().wheelEvent(event)
                return
            if mods & Qt.KeyboardModifier.ShiftModifier:
                step_size = 0.08
            elif mods & Qt.KeyboardModifier.ControlModifier:
                step_size = 0.02
            else:
                step_size = 0.04
            self._owner.scrub_dof_focal_distance(steps * step_size, debounce=True)
            event.accept()

        def mouseDoubleClickEvent(self, event: Any) -> None:  # noqa: N802
            if event.button() == Qt.MouseButton.LeftButton:
                self._dragging_split = False
                if self._dragging_camera:
                    self._dragging_camera = False
                    self._owner.end_gesture_edit()
                self._owner.reset_viewport()
                event.accept()
                return
            super().mouseDoubleClickEvent(event)

        def paintEvent(self, event: Any) -> None:  # noqa: N802
            super().paintEvent(event)
            pm = self.pixmap()
            if pm is None or pm.isNull():
                return
            rect = self.image_rect()
            if self._owner.compare_mode == "depth_map":
                painter = QPainter(self)
                painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
                focal = float(self._owner._active_look().get("focal_distance", 0.52))
                legend = QRectF(rect.left() + 8.0, rect.top() + 8.0, min(rect.width() - 16.0, 360.0), 22.0)
                painter.setPen(QPen(QColor(46, 58, 78, 220), 1.0))
                painter.setBrush(QColor(12, 16, 24, 200))
                painter.drawRoundedRect(legend, 4.0, 4.0)
                lfont = QFont()
                lfont.setPointSize(8)
                lfont.setBold(True)
                painter.setFont(lfont)
                painter.setPen(QColor(246, 130, 62))
                painter.drawText(QRectF(legend.left() + 8.0, legend.top(), 84.0, legend.height()), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, "NEAR: AMBER")
                painter.setPen(QColor(68, 236, 146))
                painter.drawText(QRectF(legend.left() + 94.0, legend.top(), 96.0, legend.height()), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, "FOCUS: EMERALD")
                painter.setPen(QColor(72, 204, 248))
                painter.drawText(QRectF(legend.left() + 194.0, legend.top(), 72.0, legend.height()), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, "FAR: BLUE")
                painter.setPen(QColor(235, 244, 255))
                painter.drawText(QRectF(legend.left() + 266.0, legend.top(), 86.0, legend.height()), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight, f"F={focal:.3f}")
                picked = self._owner.last_picked_uv
                if picked is not None:
                    px = rect.left() + picked[0] * rect.width()
                    py = rect.top() + picked[1] * rect.height()
                    painter.setPen(QPen(QColor(12, 16, 24, 220), 3.0))
                    painter.drawEllipse(QPointF(px, py), 7.0, 7.0)
                    painter.setPen(QPen(QColor(96, 255, 168, 245), 1.5))
                    painter.drawEllipse(QPointF(px, py), 7.0, 7.0)
                    painter.drawLine(int(round(px - 11.0)), int(round(py)), int(round(px - 3.0)), int(round(py)))
                    painter.drawLine(int(round(px + 3.0)), int(round(py)), int(round(px + 11.0)), int(round(py)))
                    painter.drawLine(int(round(px)), int(round(py - 11.0)), int(round(px)), int(round(py - 3.0)))
                    painter.drawLine(int(round(px)), int(round(py + 3.0)), int(round(px)), int(round(py + 11.0)))
                painter.end()
                return
            if self._owner.compare_mode == "side_by_side":
                painter = QPainter(self)
                painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
                badge_w = min(max(140.0, rect.width() - 16.0), 268.0)
                badge_x = rect.left() + (rect.width() - badge_w) * 0.5
                badge_rect = QRectF(badge_x, rect.top() + 8.0, badge_w, 22.0)
                painter.setPen(QPen(QColor(72, 92, 122, 230), 1.0))
                painter.setBrush(QColor(12, 16, 24, 210))
                painter.drawRoundedRect(badge_rect, 4.0, 4.0)
                bfont = QFont()
                bfont.setPointSize(8)
                bfont.setBold(True)
                painter.setFont(bfont)
                painter.setPen(QColor(235, 242, 255))
                painter.drawText(badge_rect, Qt.AlignmentFlag.AlignCenter, "[SIDE BY SIDE: CLASSIC | HD-2D]")
                if rect.width() >= 420.0:
                    painter.setPen(Qt.PenStyle.NoPen)
                    painter.setBrush(QColor(14, 18, 26, 175))
                    painter.drawRoundedRect(QRectF(rect.left() + 8.0, rect.top() + 8.0, 70.0, 20.0), 4.0, 4.0)
                    painter.drawRoundedRect(QRectF(rect.right() - 74.0, rect.top() + 8.0, 66.0, 20.0), 4.0, 4.0)
                    painter.setPen(QColor(235, 242, 255, 235))
                    painter.drawText(QRectF(rect.left() + 8.0, rect.top() + 8.0, 70.0, 20.0), Qt.AlignmentFlag.AlignCenter, "CLASSIC")
                    painter.drawText(QRectF(rect.right() - 74.0, rect.top() + 8.0, 66.0, 20.0), Qt.AlignmentFlag.AlignCenter, "HD-2D")
                painter.end()
                return
            if self._owner.compare_mode != "split_wipe":
                return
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
        def __init__(
            self,
            bdir: Path | None = None,
            parent: QWidget | None = None,
            *,
            seed_look_a: dict[str, Any] | None = None,
            favorites_path: Path | None = None,
        ) -> None:
            super().__init__(parent)
            self.setWindowTitle("Captain Tsubasa II — HD-2D Look-Dev Toybox (Phase 2.0)")
            self.resize(1380, 900)
            self.toybox_exe = find_toybox_binary(bdir)
            self.look_a = copy.deepcopy(make_default_look())
            if isinstance(seed_look_a, dict):
                self.look_a.update(copy.deepcopy(seed_look_a))
                self.look_a["schema"] = LOOK_SCHEMA
                self.look_a["format_version"] = 1
                self.look_a["weather_mood"] = normalize_weather_mood(
                    str(self.look_a.get("weather_mood") or "clear_day")
                )
                self.look_a["showcase_scene"] = normalize_showcase_scene(
                    str(self.look_a.get("showcase_scene") or "dribble")
                )
                self.look_a["synth_lut"] = _extract_synth_lut_from_payload(self.look_a)
            self.look_b = copy.deepcopy(make_default_look())
            self.look_b.update(MOOD_STARTERS["golden_sunset"])
            self.compare_mode = "split_wipe"
            self.showcase_scene = normalize_showcase_scene(str(self.look_a.get("showcase_scene") or "dribble"))
            self.stage = max(1, min(34, int(self.look_a.get("stage", 1) or 1)))
            self.chr_rom_path = ""
            self.sprite_pack_path = ""
            self.live_snapshot_path = ""
            self.split_ratio = 0.50
            self.zoom_mode = "Fit"
            self.backend_mode = "auto"
            self.active_backend = "cpu"
            self.pick_focus_mode = False
            self.last_picked_uv: tuple[float, float] | None = None
            self.last_render_stats: dict[str, Any] = {}
            self.last_benchmark_result: dict[str, Any] | None = None
            self.frame_num = 1
            self.pending_bursts: list[str] = []
            self.hot_reload_count = 0
            self.last_scope_metrics: dict[str, Any] | None = None
            self.last_delta_metrics: dict[str, Any] | None = None
            self.last_snapshot_delta_metrics: dict[str, Any] | None = None
            self.highlight_clip_overlay = False
            self._classic_bmp_cache: tuple[tuple[Any, ...], bytes] | None = None
            self._hd2d_bmp_cache: tuple[tuple[Any, ...], bytes] | None = None
            self._snap_bmp_cache: dict[str, tuple[tuple[Any, ...], bytes]] = {}
            self._shortcuts_dialog: QDialog | None = None
            self.snapshots: list[dict[str, Any] | None] = [None, None, None, None]
            self.history = LookHistoryStack(
                max_steps=32,
                initial_looks={"slot_a": self.look_a, "slot_b": self.look_b},
            )
            self.external_library_dir: Path | None = None
            self.external_library_entries: list[dict[str, Any]] = []
            self.filtered_library_entries: list[dict[str, Any]] = []
            self.filtered_synth_presets: list[str] = list(LUT_SYNTH_PRESETS.keys())
            self.preset_search_query: str = ""
            self.favorites_only: bool = False
            self.favorites_path: Path | None = (
                check_safe_sandbox_output_path(Path(favorites_path), repo_root=REPO_ROOT)
                if favorites_path is not None
                else None
            )
            self.favorite_presets: set[str] = (
                set(load_favorites_outside_repo(self.favorites_path, repo_root=REPO_ROOT))
                if self.favorites_path is not None
                else set()
            )
            self.lut_synth_params: dict[str, Any] = _extract_synth_lut_from_payload(self.look_a)
            self.look_a["synth_lut"] = copy.deepcopy(self.lut_synth_params)
            self._in_gesture_edit = False
            self._updating_library = False
            self._updating_lut_synth = False
            self._tmp_dir = tempfile.TemporaryDirectory(prefix="captain_toybox_ui_")
            self._preview_bmp = Path(self._tmp_dir.name) / "preview.bmp"
            self._captured_snapshot_tmp_json = Path(self._tmp_dir.name) / "captured_live_snapshot.json"
            self._worker_client: _ToyboxWorkerClient | None = None
            self._render_in_flight = False
            self._last_pixmap: QPixmap | None = None
            self._updating_controls = False

            central = QWidget(self)
            self.setCentralWidget(central)
            root_layout = QHBoxLayout(central)

            # Left: Live Viewport + Comparison / Zoom Bar + Scopes + 4-Slot Snapshot Shelf
            left_col = QVBoxLayout()
            compare_bar = QHBoxLayout()
            self.compare_combo = QComboBox()
            self.compare_combo.addItems(list(COMPARE_MODES))
            self.compare_combo.currentTextChanged.connect(self._on_compare_changed)

            self.scene_combo = QComboBox()
            for idx, sc_name in enumerate(SHOWCASE_SCENES):
                self.scene_combo.addItem(sc_name, sc_name)
                self.scene_combo.setItemData(
                    idx,
                    f"F{idx + 1}: {SHOWCASE_SCENE_LABELS.get(sc_name, sc_name)}",
                    Qt.ItemDataRole.ToolTipRole,
                )
            self.scene_combo.setToolTip(
                "Showcase Match Camera Scene (F1..F8: dribble, duel_clash, special_shot, ball_flight, "
                "keeper_save, goal_celebration, penalty_kick, story_cutscene)"
            )
            self.scene_combo.setCurrentText(self.showcase_scene)
            self.scene_combo.currentTextChanged.connect(self._on_scene_changed)

            self.split_slider = QSlider(Qt.Orientation.Horizontal)
            self.split_slider.setRange(0, 100)
            self.split_slider.setValue(50)
            self.split_slider.setMinimumWidth(65)
            self.split_slider.valueChanged.connect(self._on_split_changed)

            self.zoom_combo = QComboBox()
            self.zoom_combo.addItems(["Fit", "1x", "2x"])
            self.zoom_combo.currentTextChanged.connect(self.set_zoom_mode)

            self.backend_combo = QComboBox()
            self.backend_combo.addItem("auto", "auto")
            self.backend_combo.addItem("gpu gl33", "gl33")
            self.backend_combo.addItem("cpu", "cpu")
            self.backend_combo.setToolTip("Select rendering backend (auto / gpu gl33 / cpu)")
            self.backend_combo.currentIndexChanged.connect(self._on_backend_combo_changed)

            self.copy_a_to_b_btn = QPushButton("Copy A -> B")
            self.copy_a_to_b_btn.clicked.connect(self.copy_a_to_b)
            self.undo_btn = QPushButton("Undo")
            self.undo_btn.setToolTip("Undo look edit (Ctrl+Z)")
            self.undo_btn.setEnabled(False)
            self.undo_btn.clicked.connect(self.undo_look)
            self.redo_btn = QPushButton("Redo")
            self.redo_btn.setToolTip("Redo look edit (Ctrl+Y)")
            self.redo_btn.setEnabled(False)
            self.redo_btn.clicked.connect(self.redo_look)
            self.play_anim_chk = QCheckBox("Animate")
            self.play_anim_chk.setToolTip("Play/Pause frame animation (Space)")
            self.play_anim_chk.toggled.connect(self._on_animate_toggled)
            self.scopes_chk = QCheckBox("Scopes")
            self.scopes_chk.setChecked(True)
            self.scopes_chk.toggled.connect(self.set_scopes_visible)
            self.clip_overlay_chk = QCheckBox("Clip Overlay")
            self.clip_overlay_chk.setChecked(False)
            self.clip_overlay_chk.setToolTip(
                "Overlay clipped highlights (amber-red, luma >= 251) and crushed shadows (cyan, luma <= 4) on preview"
            )
            self.clip_overlay_chk.toggled.connect(self.set_highlight_clip_overlay)
            self.shortcuts_btn = QPushButton("?")
            self.shortcuts_btn.setFixedWidth(28)
            self.shortcuts_btn.setToolTip("Shortcuts / Quick Guide (?)")
            self.shortcuts_btn.clicked.connect(lambda _checked=False: self.show_shortcuts_dialog())

            compare_bar.addWidget(QLabel("View:"))
            compare_bar.addWidget(self.compare_combo)
            compare_bar.addWidget(QLabel("Scene:"))
            compare_bar.addWidget(self.scene_combo)
            compare_bar.addWidget(QLabel("Split Wipe:"))
            compare_bar.addWidget(self.split_slider, 1)
            compare_bar.addWidget(QLabel("Zoom:"))
            compare_bar.addWidget(self.zoom_combo)
            compare_bar.addWidget(QLabel("Backend:"))
            compare_bar.addWidget(self.backend_combo)
            compare_bar.addWidget(self.copy_a_to_b_btn)
            compare_bar.addWidget(self.undo_btn)
            compare_bar.addWidget(self.redo_btn)
            compare_bar.addWidget(self.play_anim_chk)
            compare_bar.addWidget(self.scopes_chk)
            compare_bar.addWidget(self.clip_overlay_chk)
            compare_bar.addWidget(self.shortcuts_btn)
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

            self.scopes_widget = ToyboxScopesWidget(self)
            left_col.addWidget(self.scopes_widget)

            snap_grp = QGroupBox("Look Snapshot Shelf (Click Thumbnail to Recall)")
            snap_vbox = QVBoxLayout(snap_grp)
            snap_vbox.setContentsMargins(6, 4, 6, 4)
            snap_vbox.setSpacing(4)
            snap_row = QHBoxLayout()
            snap_ctrl = QVBoxLayout()
            snap_ctrl.addWidget(QLabel("Recall ->"))
            self.snap_target_combo = QComboBox()
            self.snap_target_combo.addItems(["Look A", "Look B"])
            snap_ctrl.addWidget(self.snap_target_combo)
            snap_ctrl.addStretch(1)
            snap_row.addLayout(snap_ctrl)

            self.snap_thumb_btns: list[QPushButton] = []
            self.snap_save_btns: list[QPushButton] = []
            for slot_idx in range(4):
                slot_col = QVBoxLayout()
                slot_col.setSpacing(2)
                thumb_btn = QPushButton(f"Snap {slot_idx + 1}\n(Empty)")
                thumb_btn.setFixedSize(124, 66)
                thumb_btn.setIconSize(QSize(116, 60))
                thumb_btn.setStyleSheet(
                    "QPushButton { background-color: #161b26; color: #9cb0cc; border: 1px solid #2d374c; font-size: 11px; }"
                    "QPushButton:hover { border-color: #5ea8e8; }"
                )
                thumb_btn.clicked.connect(
                    lambda _checked=False, idx=slot_idx: self.recall_snapshot(idx, self.snap_target_combo.currentText())
                )
                save_btn = QPushButton(f"Save Snap {slot_idx + 1}")
                save_btn.setFixedHeight(22)
                save_btn.clicked.connect(lambda _checked=False, idx=slot_idx: self.save_snapshot(idx))
                slot_col.addWidget(thumb_btn)
                slot_col.addWidget(save_btn)
                snap_row.addLayout(slot_col)
                self.snap_thumb_btns.append(thumb_btn)
                self.snap_save_btns.append(save_btn)
            snap_row.addStretch(1)
            snap_vbox.addLayout(snap_row)

            snap_delta_row = QHBoxLayout()
            snap_delta_row.setSpacing(6)
            snap_delta_row.addWidget(QLabel("Delta Compare:"))
            self.snap_compare_a_combo = QComboBox()
            for lbl, spec in (
                ("Snap 1", "snap:0"),
                ("Snap 2", "snap:1"),
                ("Snap 3", "snap:2"),
                ("Snap 4", "snap:3"),
                ("Look A", "slot_a"),
                ("Look B", "slot_b"),
                ("Current", "current"),
            ):
                self.snap_compare_a_combo.addItem(lbl, spec)
            self.snap_compare_a_combo.setCurrentIndex(0)
            self.snap_compare_a_combo.setToolTip("Reference source (A) for Snapshot Delta comparison")

            self.snap_compare_b_combo = QComboBox()
            for lbl, spec in (
                ("Current", "current"),
                ("Snap 1", "snap:0"),
                ("Snap 2", "snap:1"),
                ("Snap 3", "snap:2"),
                ("Snap 4", "snap:3"),
                ("Look A", "slot_a"),
                ("Look B", "slot_b"),
            ):
                self.snap_compare_b_combo.addItem(lbl, spec)
            self.snap_compare_b_combo.setCurrentIndex(0)
            self.snap_compare_b_combo.setToolTip("Comparison target (B) for Snapshot Delta comparison")

            self.snap_compare_btn = QPushButton("Compare")
            self.snap_compare_btn.setToolTip(
                "Compare two Look Snapshots (or Snapshot vs Current) in pure Python (RMS / Luma / Peak / Changed%)"
            )
            self.snap_compare_a_combo.currentIndexChanged.connect(lambda _idx: self.compare_snapshot_slots())
            self.snap_compare_b_combo.currentIndexChanged.connect(lambda _idx: self.compare_snapshot_slots())
            self.snap_compare_btn.clicked.connect(lambda _checked=False: self.compare_snapshot_slots())

            snap_delta_row.addWidget(self.snap_compare_a_combo)
            snap_delta_row.addWidget(QLabel("vs"))
            snap_delta_row.addWidget(self.snap_compare_b_combo)
            snap_delta_row.addWidget(self.snap_compare_btn)
            snap_delta_row.addStretch(1)
            snap_vbox.addLayout(snap_delta_row)

            self.snap_delta_label = QLabel(format_snapshot_delta_summary(None))
            self.snap_delta_label.setStyleSheet(
                "QLabel { color: #9cd6ff; background-color: #111620; border: 1px solid #263146; "
                "border-radius: 3px; font-size: 11px; padding: 2px 6px; }"
            )
            self.snap_delta_label.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Preferred)
            snap_vbox.addWidget(self.snap_delta_label)
            left_col.addWidget(snap_grp)

            export_bar = QHBoxLayout()
            export_bar.addWidget(QLabel("Export Res:"))
            self.export_res_combo = QComboBox()
            self.export_res_combo.addItems(list(EXPORT_RESOLUTIONS.keys()))
            self.export_res_combo.setCurrentText(DEFAULT_EXPORT_RESOLUTION_LABEL)
            self.export_res_combo.setToolTip("Output resolution for Still, Sequence, Resolve Bundle, and Benchmark")
            self.export_res_combo.currentTextChanged.connect(self._on_export_resolution_changed)
            export_bar.addWidget(self.export_res_combo)

            self.export_still_btn = QPushButton("Export Still (BMP/PNG)...")
            self.export_still_btn.setToolTip("Render and export a BMP or PNG still outside Git at selected resolution")
            self.export_still_btn.clicked.connect(self._on_export_still)
            export_bar.addWidget(self.export_still_btn)

            export_bar.addStretch(1)

            self.bench_backends_btn = QPushButton("Bench GL33 vs CPU")
            self.bench_backends_btn.setToolTip("Benchmark OpenGL 3.3 vs CPU frame render latency at current look & export resolution")
            self.bench_backends_btn.clicked.connect(self._on_bench_backends)
            export_bar.addWidget(self.bench_backends_btn)
            left_col.addLayout(export_bar)

            status_bar = QHBoxLayout()
            self.status_label = QLabel(
                f"Backend: {self.toybox_exe.name if self.toybox_exe else 'Python fallback'} | "
                "Space: Play | [: ] Frame | 1-6: View | F1-F8: Scene | Ctrl+Z/Y: Undo/Redo | Ctrl+S: Save | ?: Guide"
            )
            self.status_label.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Preferred)
            self.status_label.setMinimumWidth(140)
            self.timing_label = QLabel("Frame: -- ms")
            self.timing_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            self.timing_label.setStyleSheet(
                "QLabel { padding: 2px 8px; border-radius: 3px; font-weight: bold; "
                "background-color: #18202c; color: #9cd6ff; border: 1px solid #30415c; }"
            )
            self.backend_status_label = QLabel("CPU Reference")
            self.backend_status_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            self.backend_status_label.setStyleSheet(
                "QLabel { padding: 2px 8px; border-radius: 3px; font-weight: bold; "
                "background-color: #1f2735; color: #b8c7dc; border: 1px solid #354158; }"
            )
            status_bar.addWidget(self.status_label, 1)
            status_bar.addWidget(self.timing_label)
            status_bar.addWidget(self.backend_status_label)
            left_col.addLayout(status_bar)
            root_layout.addLayout(left_col, 3)

            # Right: Director Control Deck
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            scroll.setMinimumWidth(380)
            deck_widget = QWidget()
            deck_layout = QVBoxLayout(deck_widget)
            self._spin_controls: dict[str, QDoubleSpinBox] = {}
            self._check_controls: dict[str, QCheckBox] = {}

            def add_spin(form: QFormLayout, key: str, label: str, lo: float, hi: float, step: float) -> QDoubleSpinBox:
                sp = _WheelSafeSpinBox()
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
            self.camera_view_combo = QComboBox()
            self.camera_view_combo.addItems(list(CAMERA_VIEWS))
            self.camera_view_combo.setToolTip("ct2_eye_level: authentic CT2 horizon cinema pitch; diorama_3d: elevated HD-2D tilt-shift stadium")
            self.camera_view_combo.currentTextChanged.connect(self._on_camera_view_changed)
            cam_form.addRow("Camera View", self.camera_view_combo)
            add_spin(cam_form, "tilt_deg", "Tilt (deg)", 0.0, 45.0, 1.0)
            add_spin(cam_form, "fov_deg", "FOV (deg)", 25.0, 75.0, 1.0)
            add_spin(cam_form, "camera_height", "Height", 0.5, 3.0, 0.05)
            add_spin(cam_form, "zoom", "Zoom", 0.5, 2.0, 0.05)
            deck_layout.addWidget(cam_grp)

            dof_grp = QGroupBox("Optical Depth of Field (DoF)")
            dof_form = QFormLayout(dof_grp)
            add_chk(dof_form, "dof_enabled", "Enable Optical DoF")
            focal_spin = add_spin(dof_form, "focal_distance", "Focal Distance", 0.0, 1.0, 0.02)
            focal_spin.setDecimals(3)
            add_spin(dof_form, "aperture_blur", "Aperture Blur", 0.0, 1.0, 0.02)
            add_spin(dof_form, "near_falloff", "Near Falloff", 0.02, 1.0, 0.02)
            add_spin(dof_form, "far_falloff", "Far Falloff", 0.02, 1.0, 0.02)
            self.pick_focus_chk = QCheckBox("Pick Focus on Click")
            self.pick_focus_chk.setToolTip("When checked, Left-Click on preview snaps Focal Distance to clicked depth (or hold Shift+Click anytime)")
            self.pick_focus_chk.toggled.connect(self.set_pick_focus_mode)
            dof_form.addRow(self.pick_focus_chk)
            self.dof_inspector_label = QLabel("Shift+Click preview to pick focus depth")
            self.dof_inspector_label.setStyleSheet("color: #7ef2be;")
            dof_form.addRow(self.dof_inspector_label)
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
            self.weather_tod_combo = QComboBox()
            self.weather_tod_combo.addItems(list(WEATHER_TOD_PRESETS))
            self.weather_tod_combo.setToolTip("Weather / Time-of-Day preset (afternoon, sunset, night, rain, snow)")
            self.weather_tod_combo.currentTextChanged.connect(self._on_weather_tod_changed)
            lit_form.addRow("Weather / Time-of-Day", self.weather_tod_combo)
            self.mood_combo = QComboBox()
            self.mood_combo.addItems(list(MOOD_STARTERS.keys()))
            self.mood_combo.currentTextChanged.connect(self.apply_mood_starter)
            lit_form.addRow("Mood Starter", self.mood_combo)
            add_spin(lit_form, "horizon_haze", "Horizon Haze", 0.0, 1.0, 0.05)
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

            preset_filter_grp = QGroupBox("Preset Search & Favorites (★)")
            preset_filter_row = QHBoxLayout(preset_filter_grp)
            self.preset_search_edit = QLineEdit()
            self.preset_search_edit.setPlaceholderText("Search external / synth presets...")
            self.preset_search_edit.setClearButtonEnabled(True)
            self.preset_search_edit.installEventFilter(self)
            self.preset_search_edit.textChanged.connect(self.set_preset_search_query)
            self.favorites_only_btn = QPushButton("★")
            self.favorites_only_btn.setCheckable(True)
            self.favorites_only_btn.setToolTip("Filter external & synth presets to Favorites (★) only")
            self.favorites_only_btn.setMaximumWidth(42)
            self.favorites_only_btn.toggled.connect(self.set_favorites_only)
            preset_filter_row.addWidget(self.preset_search_edit, 1)
            preset_filter_row.addWidget(self.favorites_only_btn)
            deck_layout.addWidget(preset_filter_grp)

            lut_synth_grp = QGroupBox("3D LUT Synth")
            lut_synth_form = QFormLayout(lut_synth_grp)
            synth_preset_row = QHBoxLayout()
            self.lut_synth_preset_combo = QComboBox()
            self.lut_synth_preset_combo.currentTextChanged.connect(self.apply_lut_synth_preset)
            self.synth_favorite_btn = QPushButton("☆")
            self.synth_favorite_btn.setCheckable(True)
            self.synth_favorite_btn.setMaximumWidth(34)
            self.synth_favorite_btn.setToolTip("Toggle Favorite (★) for selected synth preset")
            self.synth_favorite_btn.clicked.connect(self.toggle_favorite_current_synth_preset)
            synth_preset_row.addWidget(self.lut_synth_preset_combo, 1)
            synth_preset_row.addWidget(self.synth_favorite_btn)
            lut_synth_form.addRow("Synth Preset", synth_preset_row)
            self._populate_lut_synth_preset_combo()

            self.lut_synth_size_combo = QComboBox()
            self.lut_synth_size_combo.addItem("17x17x17", 17)
            self.lut_synth_size_combo.addItem("33x33x33", 33)
            self.lut_synth_size_combo.currentIndexChanged.connect(self._on_lut_synth_size_changed)
            lut_synth_form.addRow("Cube Size", self.lut_synth_size_combo)

            self.lut_synth_sliders: dict[str, QSlider] = {}
            self.lut_synth_value_labels: dict[str, QLabel] = {}
            self._lut_synth_slider_specs: dict[str, tuple[float, float]] = {
                "lift_r": (-0.50, 0.50),
                "lift_g": (-0.50, 0.50),
                "lift_b": (-0.50, 0.50),
                "gamma_r": (0.25, 2.50),
                "gamma_g": (0.25, 2.50),
                "gamma_b": (0.25, 2.50),
                "gain_r": (0.25, 2.00),
                "gain_g": (0.25, 2.00),
                "gain_b": (0.25, 2.00),
                "contrast": (0.50, 1.80),
                "saturation": (0.00, 2.00),
                "warmth": (-1.00, 1.00),
                "highlight_rolloff": (0.00, 1.00),
            }
            slider_labels = (
                ("lift_r", "Lift R"),
                ("lift_g", "Lift G"),
                ("lift_b", "Lift B"),
                ("gamma_r", "Gamma R"),
                ("gamma_g", "Gamma G"),
                ("gamma_b", "Gamma B"),
                ("gain_r", "Gain R"),
                ("gain_g", "Gain G"),
                ("gain_b", "Gain B"),
                ("contrast", "LUT Contrast"),
                ("saturation", "LUT Saturation"),
                ("warmth", "LUT Warmth"),
                ("highlight_rolloff", "Highlight Rolloff"),
            )
            for skey, slabel in slider_labels:
                lo, hi = self._lut_synth_slider_specs[skey]
                row_w = QWidget()
                row_h = QHBoxLayout(row_w)
                row_h.setContentsMargins(0, 0, 0, 0)
                slider = QSlider(Qt.Orientation.Horizontal)
                slider.setRange(int(round(lo * 100.0)), int(round(hi * 100.0)))
                slider.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
                val_lbl = QLabel("0.00")
                val_lbl.setMinimumWidth(42)
                val_lbl.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
                slider.valueChanged.connect(lambda v, k=skey: self._on_lut_synth_slider_changed(k, v))
                row_h.addWidget(slider, 1)
                row_h.addWidget(val_lbl)
                self.lut_synth_sliders[skey] = slider
                self.lut_synth_value_labels[skey] = val_lbl
                lut_synth_form.addRow(slabel, row_w)

            synth_btn_row = QHBoxLayout()
            self.apply_lut_synth_btn = QPushButton("Apply to Live Toybox")
            self.apply_lut_synth_btn.clicked.connect(self._on_apply_lut_synth)
            self.export_lut_synth_btn = QPushButton("Export .cube Outside Repo")
            self.export_lut_synth_btn.clicked.connect(self._on_export_lut_synth)
            self.reset_lut_synth_btn = QPushButton("Reset")
            self.reset_lut_synth_btn.clicked.connect(
                lambda: self.apply_lut_synth_preset(self.lut_synth_preset_combo.currentText())
            )
            synth_btn_row.addWidget(self.apply_lut_synth_btn)
            synth_btn_row.addWidget(self.export_lut_synth_btn)
            synth_btn_row.addWidget(self.reset_lut_synth_btn)
            lut_synth_form.addRow(synth_btn_row)
            self._sync_lut_synth_controls()
            deck_layout.addWidget(lut_synth_grp)

            glsl_grp = QGroupBox("Custom GLSL 3.30 Shader (.frag)")
            glsl_vbox = QVBoxLayout(glsl_grp)
            self.custom_frag_label = QLabel("(Built-in HD-2D shader active)")
            self.custom_frag_label.setStyleSheet("color: #9cb0cc;")
            glsl_vbox.addWidget(self.custom_frag_label)
            glsl_btn_row = QHBoxLayout()
            self.load_frag_btn = QPushButton("Load Custom .frag...")
            self.load_frag_btn.clicked.connect(self._on_browse_frag)
            self.clear_frag_btn = QPushButton("Clear .frag")
            self.clear_frag_btn.clicked.connect(self.clear_custom_frag)
            self.export_starter_frag_btn = QPushButton("Export Starter .frag...")
            self.export_starter_frag_btn.clicked.connect(self._on_export_starter_frag)
            glsl_btn_row.addWidget(self.load_frag_btn)
            glsl_btn_row.addWidget(self.clear_frag_btn)
            glsl_btn_row.addWidget(self.export_starter_frag_btn)
            glsl_vbox.addLayout(glsl_btn_row)
            deck_layout.addWidget(glsl_grp)

            lib_grp = QGroupBox("External LUT / Preset Library (Outside Git)")
            lib_vbox = QVBoxLayout(lib_grp)
            lib_btn_row = QHBoxLayout()
            self.library_folder_btn = QPushButton("Library Folder...")
            self.library_folder_btn.clicked.connect(self._on_browse_library)
            self.library_reload_btn = QPushButton("Reload")
            self.library_reload_btn.clicked.connect(self.reload_external_library)
            self.library_apply_btn = QPushButton("Apply")
            self.library_apply_btn.clicked.connect(self._on_apply_library_clicked)
            lib_btn_row.addWidget(self.library_folder_btn)
            lib_btn_row.addWidget(self.library_reload_btn)
            lib_btn_row.addWidget(self.library_apply_btn)
            lib_vbox.addLayout(lib_btn_row)
            lib_combo_row = QHBoxLayout()
            self.library_combo = QComboBox()
            self.library_combo.addItem("(No external library folder selected)", None)
            self.library_combo.currentIndexChanged.connect(self._on_library_combo_changed)
            self.library_favorite_btn = QPushButton("☆")
            self.library_favorite_btn.setCheckable(True)
            self.library_favorite_btn.setMaximumWidth(34)
            self.library_favorite_btn.setToolTip("Toggle Favorite (★) for selected external preset")
            self.library_favorite_btn.clicked.connect(self.toggle_favorite_current_library_entry)
            lib_combo_row.addWidget(self.library_combo, 1)
            lib_combo_row.addWidget(self.library_favorite_btn)
            lib_vbox.addLayout(lib_combo_row)
            deck_layout.addWidget(lib_grp)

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
            add_spin(sp_form, "snow_density", "Snow Density", 0.0, 1.0, 0.05)
            burst_row = QHBoxLayout()
            self.dust_btn = QPushButton("Kick Turf Dust")
            self.dust_btn.clicked.connect(lambda: self.trigger_burst("dust"))
            self.spark_btn = QPushButton("Shot Sparks")
            self.spark_btn.clicked.connect(lambda: self.trigger_burst("spark"))
            self.snow_btn = QPushButton("Snow Flakes")
            self.snow_btn.clicked.connect(lambda: self.trigger_burst("snow"))
            burst_row.addWidget(self.dust_btn)
            burst_row.addWidget(self.spark_btn)
            burst_row.addWidget(self.snow_btn)
            sp_form.addRow(burst_row)
            deck_layout.addWidget(sp_grp)

            ct2_grp = QGroupBox("Authentic CT2 Graphics, Stage Kit (1..34) & Live Snapshot")
            ct2_form = QFormLayout(ct2_grp)
            self.stage_spin = _WheelSafeIntSpinBox()
            self.stage_spin.setRange(1, 34)
            self.stage_spin.setValue(self.stage)
            self.stage_spin.setToolTip("Select Stage 1..34 team & opponent kit palette")
            self.stage_spin.valueChanged.connect(self.set_stage)
            ct2_form.addRow("Stage Kit (1..34)", self.stage_spin)

            tex_btn_row = QHBoxLayout()
            self.chr_rom_btn = QPushButton("Load CHR ROM (.nes)...")
            self.chr_rom_btn.setToolTip("Load 2bpp iNES CHR ROM (.nes) tiles via ClassicSpritePackRenderer")
            self.chr_rom_btn.clicked.connect(self._on_browse_chr_rom)
            self.sprite_pack_btn = QPushButton("Load Sprite Pack...")
            self.sprite_pack_btn.setToolTip("Load CT2 sprite_pack.json / manifest directory (e.g. local_ct2_texture_pack)")
            self.sprite_pack_btn.clicked.connect(self._on_browse_sprite_pack)
            self.clear_classic_tex_btn = QPushButton("Auto-Discover Local")
            self.clear_classic_tex_btn.setToolTip("Clear explicit overrides and auto-discover local texture pack / CHR ROM")
            self.clear_classic_tex_btn.clicked.connect(self.clear_classic_texture_overrides)
            tex_btn_row.addWidget(self.chr_rom_btn)
            tex_btn_row.addWidget(self.sprite_pack_btn)
            tex_btn_row.addWidget(self.clear_classic_tex_btn)
            ct2_form.addRow(tex_btn_row)

            self.texture_source_label = QLabel("Source: auto-discover | Stage 1")
            self.texture_source_label.setStyleSheet(
                "QLabel { color: #9cd6ff; background-color: #111620; border: 1px solid #263146; "
                "border-radius: 3px; font-size: 11px; padding: 2px 6px; }"
            )
            ct2_form.addRow("Active Source", self.texture_source_label)

            live_row = QHBoxLayout()
            self.capture_live_btn = QPushButton("Capture Live Frame from Game / Recording")
            self.capture_live_btn.setToolTip(
                "Query running host (127.0.0.1:47820) telemetry or load a saved live scene snapshot/recording JSON"
            )
            self.capture_live_btn.clicked.connect(self._on_capture_live_frame)
            self.clear_live_snapshot_btn = QPushButton("Clear Live Snapshot")
            self.clear_live_snapshot_btn.setToolTip("Return from live-captured scene snapshot to showcase defaults")
            self.clear_live_snapshot_btn.clicked.connect(self.clear_live_scene_snapshot)
            live_row.addWidget(self.capture_live_btn, 1)
            live_row.addWidget(self.clear_live_snapshot_btn)
            ct2_form.addRow(live_row)
            deck_layout.addWidget(ct2_grp)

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

            pack_row = QHBoxLayout()
            self.export_look_pack_btn = QPushButton("Export Look Pack Outside Repo")
            self.export_look_pack_btn.setToolTip("Export look_preset.json + .cube + .cdl folder strictly outside Git")
            self.export_look_pack_btn.clicked.connect(self._on_export_look_pack)
            self.import_look_pack_btn = QPushButton("Import Look Pack")
            self.import_look_pack_btn.setToolTip("Import and validate a Look Pack folder (look_preset.json + .cube + .cdl)")
            self.import_look_pack_btn.clicked.connect(self._on_import_look_pack)
            pack_row.addWidget(self.export_look_pack_btn)
            pack_row.addWidget(self.import_look_pack_btn)
            deck_layout.addLayout(pack_row)

            export_row = QHBoxLayout()
            self.export_cdl_btn = QPushButton("Export .cdl XML...")
            self.export_cdl_btn.clicked.connect(self._on_export_cdl)
            self.import_cdl_btn = QPushButton("Import .cdl XML...")
            self.import_cdl_btn.clicked.connect(self._on_import_cdl)
            self.export_cube_btn = QPushButton("Export .cube LUT...")
            self.export_cube_btn.clicked.connect(self._on_export_cube)
            export_row.addWidget(self.export_cdl_btn)
            export_row.addWidget(self.import_cdl_btn)
            export_row.addWidget(self.export_cube_btn)
            deck_layout.addLayout(export_row)

            phase07_row = QHBoxLayout()
            self.export_sheet_btn = QPushButton("Export 4-Mood Sheet...")
            self.export_sheet_btn.clicked.connect(self._on_export_mood_sheet)
            self.export_resolve_bundle_btn = QPushButton("Export Resolve Bundle...")
            self.export_resolve_bundle_btn.clicked.connect(self._on_export_resolve_bundle)
            phase07_row.addWidget(self.export_sheet_btn)
            phase07_row.addWidget(self.export_resolve_bundle_btn)
            deck_layout.addLayout(phase07_row)

            phase20_row = QHBoxLayout()
            self.export_resolve_ref_bundle_btn = QPushButton("Export Resolve Bundle Outside Repo")
            self.export_resolve_ref_bundle_btn.setToolTip(
                "Export Phase 2.0 Resolve Reference Bundle (classic_ref.bmp, hd2d_ref.bmp, depth_ref.bmp, "
                "look.cube, look.cdl, camera_sweep.json, resolve_import_guide.txt, resolve_bundle.json) outside Git"
            )
            self.export_resolve_ref_bundle_btn.clicked.connect(self._on_export_resolve_reference_bundle)
            phase20_row.addWidget(self.export_resolve_ref_bundle_btn)
            deck_layout.addLayout(phase20_row)

            phase08_row = QHBoxLayout()
            phase08_row.addWidget(QLabel("Seq Frames:"))
            self.seq_frames_spin = _WheelSafeIntSpinBox()
            self.seq_frames_spin.setRange(1, 60)
            self.seq_frames_spin.setValue(24)
            self.seq_frames_spin.setMinimumWidth(78)
            self.seq_frames_spin.setMaximumWidth(92)
            self.export_sequence_btn = QPushButton("Export Sequence...")
            self.export_sequence_btn.clicked.connect(self._on_export_sequence)
            phase08_row.addWidget(self.seq_frames_spin)
            phase08_row.addWidget(self.export_sequence_btn, 1)
            deck_layout.addLayout(phase08_row)

            sweep_grp = QGroupBox("Camera Sweep Turntable & 5-Mood Matrix (Phase 1.9)")
            sweep_form = QFormLayout(sweep_grp)
            def_s_kf, def_e_kf = make_default_camera_sweep_keyframes(self.look_a)

            def add_sweep_pair(
                key: str,
                label: str,
                lo: float,
                hi: float,
                step: float,
                decimals: int = 2,
            ) -> tuple[_WheelSafeSpinBox, _WheelSafeSpinBox]:
                row_w = QWidget()
                row_h = QHBoxLayout(row_w)
                row_h.setContentsMargins(0, 0, 0, 0)
                s_sp = _WheelSafeSpinBox()
                s_sp.setRange(lo, hi)
                s_sp.setSingleStep(step)
                s_sp.setDecimals(decimals)
                s_sp.setValue(float(def_s_kf[key]))
                e_sp = _WheelSafeSpinBox()
                e_sp.setRange(lo, hi)
                e_sp.setSingleStep(step)
                e_sp.setDecimals(decimals)
                e_sp.setValue(float(def_e_kf[key]))
                row_h.addWidget(QLabel("Start:"))
                row_h.addWidget(s_sp, 1)
                row_h.addWidget(QLabel("End:"))
                row_h.addWidget(e_sp, 1)
                sweep_form.addRow(label, row_w)
                return s_sp, e_sp

            self.sweep_start_tilt_spin, self.sweep_end_tilt_spin = add_sweep_pair("tilt_deg", "Sweep Tilt (deg)", 0.0, 45.0, 1.0)
            self.sweep_start_fov_spin, self.sweep_end_fov_spin = add_sweep_pair("fov_deg", "Sweep FOV (deg)", 25.0, 75.0, 1.0)
            self.sweep_start_focal_spin, self.sweep_end_focal_spin = add_sweep_pair("focal_distance", "Sweep Focal Dist", 0.0, 1.0, 0.02, 3)
            self.sweep_start_dof_spin, self.sweep_end_dof_spin = add_sweep_pair("aperture_blur", "Sweep DoF Blur", 0.0, 1.0, 0.02)
            self.sweep_start_bloom_spin, self.sweep_end_bloom_spin = add_sweep_pair("bloom_intensity", "Sweep Bloom", 0.0, 2.0, 0.05)

            sweep_ctrl_row = QHBoxLayout()
            sweep_ctrl_row.addWidget(QLabel("Sweep Frames:"))
            self.sweep_frames_spin = _WheelSafeIntSpinBox()
            self.sweep_frames_spin.setRange(1, 60)
            self.sweep_frames_spin.setValue(12)
            self.sweep_frames_spin.setMinimumWidth(68)
            self.seed_sweep_from_look_btn = QPushButton("Seed from Look")
            self.seed_sweep_from_look_btn.setToolTip("Initialize smoothstep camera sweep start/end around the active look")
            self.seed_sweep_from_look_btn.clicked.connect(self.seed_camera_sweep_from_active_look)
            sweep_ctrl_row.addWidget(self.sweep_frames_spin)
            sweep_ctrl_row.addWidget(self.seed_sweep_from_look_btn, 1)
            sweep_form.addRow(sweep_ctrl_row)

            sweep_btn_row = QHBoxLayout()
            self.export_camera_sweep_btn = QPushButton("Camera Sweep Export")
            self.export_camera_sweep_btn.setToolTip("Export smoothstep interpolated camera-sweep BMP sequence + camera_sweep.json outside Git")
            self.export_camera_sweep_btn.clicked.connect(self._on_export_camera_sweep)
            self.export_mood_matrix_btn = QPushButton("Export 5-Mood Matrix Outside Repo")
            self.export_mood_matrix_btn.setToolTip("Batch-export all 5 weather moods (BMP + Look Packs + matrix_manifest.json) strictly outside Git")
            self.export_mood_matrix_btn.clicked.connect(self._on_export_mood_matrix)
            sweep_btn_row.addWidget(self.export_camera_sweep_btn)
            sweep_btn_row.addWidget(self.export_mood_matrix_btn)
            sweep_form.addRow(sweep_btn_row)
            deck_layout.addWidget(sweep_grp)
            deck_layout.addStretch(1)

            scroll.setWidget(deck_widget)
            root_layout.addWidget(scroll, 2)

            self.undo_shortcut = QShortcut(QKeySequence("Ctrl+Z"), self)
            self.undo_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.undo_shortcut.activated.connect(self.undo_look)

            self.redo_shortcut = QShortcut(QKeySequence("Ctrl+Y"), self)
            self.redo_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.redo_shortcut.activated.connect(self.redo_look)

            self.save_shortcut = QShortcut(QKeySequence("Ctrl+S"), self)
            self.save_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.save_shortcut.activated.connect(self._on_save_look)

            self.play_shortcut = QShortcut(QKeySequence(Qt.Key.Key_Space), self)
            self.play_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.play_shortcut.activated.connect(lambda: self._run_if_not_text_focused(self.toggle_animate))

            self.prev_frame_shortcut = QShortcut(QKeySequence("["), self)
            self.prev_frame_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.prev_frame_shortcut.activated.connect(lambda: self._run_if_not_text_focused(lambda: self.step_frame(-1)))

            self.next_frame_shortcut = QShortcut(QKeySequence("]"), self)
            self.next_frame_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.next_frame_shortcut.activated.connect(lambda: self._run_if_not_text_focused(lambda: self.step_frame(1)))

            self.shortcuts_help_shortcut = QShortcut(QKeySequence("?"), self)
            self.shortcuts_help_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.shortcuts_help_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(self.show_shortcuts_dialog)
            )

            self.slot_a_shortcut = QShortcut(QKeySequence("1"), self)
            self.slot_a_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.slot_a_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("slot_a"))
            )

            self.slot_b_shortcut = QShortcut(QKeySequence("2"), self)
            self.slot_b_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.slot_b_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("slot_b"))
            )

            self.classic_shortcut = QShortcut(QKeySequence("3"), self)
            self.classic_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.classic_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("classic_original"))
            )

            self.split_shortcut = QShortcut(QKeySequence("4"), self)
            self.split_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.split_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("split_wipe"))
            )

            self.depth_map_shortcut = QShortcut(QKeySequence("5"), self)
            self.depth_map_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.depth_map_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("depth_map"))
            )

            self.side_by_side_shortcut = QShortcut(QKeySequence("6"), self)
            self.side_by_side_shortcut.setContext(Qt.ShortcutContext.WindowShortcut)
            self.side_by_side_shortcut.activated.connect(
                lambda: self._run_if_not_text_focused(lambda: self.set_compare_mode("side_by_side"))
            )

            self.scene_shortcuts: dict[str, QShortcut] = {}
            for sc_idx, sc_name in enumerate(SHOWCASE_SCENES):
                sc_key = QShortcut(QKeySequence(f"F{sc_idx + 1}"), self)
                sc_key.setContext(Qt.ShortcutContext.WindowShortcut)
                sc_key.activated.connect(lambda s=sc_name: self.set_showcase_scene(s))
                self.scene_shortcuts[sc_name] = sc_key

            self._anim_timer = QTimer(self)
            self._anim_timer.setInterval(33)
            self._anim_timer.timeout.connect(self._on_anim_tick)

            self._debounce_timer = QTimer(self)
            self._debounce_timer.setSingleShot(True)
            self._debounce_timer.setInterval(16)
            self._debounce_timer.timeout.connect(self._on_debounced_refresh)

            self._watch_timer = QTimer(self)
            self._watch_timer.setInterval(400)
            self._watch_timer.timeout.connect(self.poll_hot_reload)
            self._watch_signature = self._current_watch_signature()

            self._sync_controls_from_look()
            init_stats = self.refresh_preview()
            self._set_idle_backend_status(init_stats)

        def set_look_slot_a(self, look: dict[str, Any]) -> dict[str, Any]:
            merged = copy.deepcopy(make_default_look())
            merged.update(copy.deepcopy(look))
            merged["schema"] = LOOK_SCHEMA
            merged["format_version"] = 1
            merged["weather_mood"] = normalize_weather_mood(str(merged.get("weather_mood") or "clear_day"))
            merged["showcase_scene"] = normalize_showcase_scene(str(merged.get("showcase_scene") or "dribble"))
            merged["camera_view"] = normalize_camera_view(str(merged.get("camera_view") or "ct2_eye_level"))
            merged["synth_lut"] = _extract_synth_lut_from_payload(merged)
            self.look_a = merged
            self._sync_controls_from_look()
            self._record_history("slot_a")
            self._reset_watch_baseline()
            self.refresh_preview()
            return copy.deepcopy(self.look_a)

        def _active_look(self) -> dict[str, Any]:
            return self.look_b if self.compare_mode == "slot_b" else self.look_a

        def _active_slot_name(self) -> str:
            return "slot_b" if self.compare_mode == "slot_b" else "slot_a"

        def _update_undo_redo_buttons(self) -> None:
            self.undo_btn.setEnabled(self.history.can_undo)
            self.redo_btn.setEnabled(self.history.can_redo)

        def _record_history(self, slot_name: str | None = None) -> bool:
            slot = slot_name or self._active_slot_name()
            target = self.look_b if slot == "slot_b" else self.look_a
            pushed = self.history.push(slot, target)
            self._update_undo_redo_buttons()
            return pushed

        def begin_gesture_edit(self) -> None:
            self._in_gesture_edit = True

        def end_gesture_edit(self) -> None:
            if self._in_gesture_edit:
                self._in_gesture_edit = False
                self._record_history()

        def undo_look(self) -> tuple[str, dict[str, Any]] | None:
            res = self.history.undo()
            if res is None:
                self._update_undo_redo_buttons()
                self.status_label.setText("Nothing to undo")
                return None
            slot, restored = res
            if slot == "slot_b":
                self.look_b = restored
            else:
                self.look_a = restored
            self._sync_controls_from_look()
            self._reset_watch_baseline()
            self._update_undo_redo_buttons()
            self.status_label.setText(f"Undo ({slot}) — {self.history.undo_count} left")
            self.refresh_preview()
            return slot, dict(restored)

        def redo_look(self) -> tuple[str, dict[str, Any]] | None:
            res = self.history.redo()
            if res is None:
                self._update_undo_redo_buttons()
                self.status_label.setText("Nothing to redo")
                return None
            slot, restored = res
            if slot == "slot_b":
                self.look_b = restored
            else:
                self.look_a = restored
            self._sync_controls_from_look()
            self._reset_watch_baseline()
            self._update_undo_redo_buttons()
            self.status_label.setText(f"Redo ({slot}) — {self.history.redo_count} left")
            self.refresh_preview()
            return slot, dict(restored)

        def set_compare_mode(self, mode: str) -> None:
            if mode not in COMPARE_MODES:
                return
            if self.compare_combo.currentText() != mode:
                self.compare_combo.setCurrentText(mode)
            else:
                self._on_compare_changed(mode)

        def set_showcase_scene(self, scene: str) -> dict[str, Any]:
            norm = normalize_showcase_scene(scene)
            self.showcase_scene = norm
            self.look_a["showcase_scene"] = norm
            self.look_b["showcase_scene"] = norm
            if self.scene_combo.currentText() != norm:
                self.scene_combo.blockSignals(True)
                self.scene_combo.setCurrentText(norm)
                self.scene_combo.blockSignals(False)
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(
                    f"Scene: {norm} ({SHOWCASE_SCENE_LABELS.get(norm, norm)})"
                )
            return stats

        def _on_scene_changed(self, scene: str) -> None:
            if scene in SHOWCASE_SCENES:
                self.set_showcase_scene(scene)

        def set_camera_view(self, view: str) -> dict[str, Any]:
            norm = normalize_camera_view(view)
            self.look_a["camera_view"] = norm
            self.look_b["camera_view"] = norm
            if hasattr(self, "camera_view_combo") and self.camera_view_combo.currentText() != norm:
                self.camera_view_combo.blockSignals(True)
                self.camera_view_combo.setCurrentText(norm)
                self.camera_view_combo.blockSignals(False)
            self._record_history()
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(
                    f"Camera View: {norm} ({CAMERA_VIEW_LABELS.get(norm, norm)})"
                )
            return stats

        def _on_camera_view_changed(self, view: str) -> None:
            if self._updating_controls:
                return
            if view in CAMERA_VIEWS:
                self.set_camera_view(view)

        def set_stage(self, stage: int) -> dict[str, Any]:
            clamped = max(1, min(34, int(stage)))
            self.stage = clamped
            if hasattr(self, "stage_spin") and self.stage_spin.value() != clamped:
                self.stage_spin.blockSignals(True)
                self.stage_spin.setValue(clamped)
                self.stage_spin.blockSignals(False)
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(f"Stage Kit {clamped}/34 applied")
            return stats

        def set_chr_rom_path(self, path: str | Path) -> dict[str, Any]:
            self.chr_rom_path = str(path or "").strip()
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(f"Loaded CHR ROM: {Path(self.chr_rom_path).name if self.chr_rom_path else 'auto'}")
            return stats

        def set_sprite_pack_path(self, path: str | Path) -> dict[str, Any]:
            self.sprite_pack_path = str(path or "").strip()
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(f"Loaded Sprite Pack: {Path(self.sprite_pack_path).name if self.sprite_pack_path else 'auto'}")
            return stats

        def clear_classic_texture_overrides(self) -> dict[str, Any]:
            self.chr_rom_path = ""
            self.sprite_pack_path = ""
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText("Reset classic texture overrides to local auto-discovery")
            return stats

        def load_live_scene_snapshot_path(self, snapshot_path: str | Path) -> dict[str, Any]:
            res = capture_live_frame_from_host_or_file(snapshot_path=Path(snapshot_path))
            if not res.get("ok"):
                self.status_label.setText(f"Live snapshot rejected: {res.get('error')}")
                return res
            return self._apply_captured_snapshot_result(res)

        def _apply_captured_snapshot_result(self, res: dict[str, Any]) -> dict[str, Any]:
            snap = dict(res.get("snapshot") or {})
            self._captured_snapshot_tmp_json.write_text(json.dumps(snap, indent=2), encoding="utf-8")
            self.live_snapshot_path = str(self._captured_snapshot_tmp_json)
            if snap.get("scene") in SHOWCASE_SCENES:
                self.showcase_scene = str(snap["scene"])
                self.look_a["showcase_scene"] = self.showcase_scene
                self.look_b["showcase_scene"] = self.showcase_scene
                if self.scene_combo.currentText() != self.showcase_scene:
                    self.scene_combo.blockSignals(True)
                    self.scene_combo.setCurrentText(self.showcase_scene)
                    self.scene_combo.blockSignals(False)
            if snap.get("stage") is not None:
                self.stage = max(1, min(34, int(snap["stage"])))
                if hasattr(self, "stage_spin") and self.stage_spin.value() != self.stage:
                    self.stage_spin.blockSignals(True)
                    self.stage_spin.setValue(self.stage)
                    self.stage_spin.blockSignals(False)
            cam = snap.get("camera")
            if isinstance(cam, dict):
                for ck in ("tilt_deg", "fov_deg", "camera_height", "zoom", "focal_distance"):
                    if ck in cam:
                        self.look_a[ck] = float(cam[ck])
                self._sync_controls_from_look()
            stats = self.refresh_preview()
            return {"ok": bool(stats.get("ok")), "source": res.get("source"), "snapshot": snap, "stats": stats}

        def capture_live_frame_from_game_or_recording(
            self,
            snapshot_path: Path | None = None,
            *,
            port: int = 47820,
        ) -> dict[str, Any]:
            res = capture_live_frame_from_host_or_file(snapshot_path=snapshot_path, port=port)
            if not res.get("ok"):
                self.status_label.setText(f"Live capture unavailable: {res.get('error')}")
                return res
            out = self._apply_captured_snapshot_result(res)
            if out.get("ok"):
                src = str(res.get("source") or "live")
                self.status_label.setText(
                    f"Captured live frame ({src}): scene={self.showcase_scene}, stage={self.stage}"
                )
            return out

        def clear_live_scene_snapshot(self) -> dict[str, Any]:
            self.live_snapshot_path = ""
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText("Cleared live scene snapshot; showing showcase stage")
            return stats

        def _on_browse_chr_rom(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Load iNES CHR ROM (.nes)", str(REPO_ROOT.parent / "Captain-Majid-analysis"), "NES ROM (*.nes *.chr)"
            )
            if chosen:
                self.set_chr_rom_path(chosen)

        def _on_browse_sprite_pack(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self,
                "Load CT2 Sprite Pack Manifest (sprite_pack.json)",
                str(REPO_ROOT.parent / "Captain-Majid-analysis" / "local_ct2_texture_pack"),
                "Sprite Pack Manifest (*.json)",
            )
            if chosen:
                self.set_sprite_pack_path(chosen)

        def _on_capture_live_frame(self) -> None:
            res = capture_live_frame_from_host_or_file(port=47820)
            if res.get("ok"):
                self._apply_captured_snapshot_result(res)
                self.status_label.setText(
                    f"Captured live frame from running host: scene={self.showcase_scene}, stage={self.stage}"
                )
                return
            chosen, _ = QFileDialog.getOpenFileName(
                self,
                "Open Live Scene Snapshot or Recording JSON",
                str(REPO_ROOT.parent / "Captain-Majid-analysis"),
                "JSON (*.json)",
            )
            if chosen:
                self.capture_live_frame_from_game_or_recording(snapshot_path=Path(chosen))
            else:
                self.status_label.setText(
                    f"No live game host on 127.0.0.1:47820 ({res.get('error')}) and no snapshot selected"
                )

        def set_pick_focus_mode(self, enabled: bool) -> None:
            self.pick_focus_mode = bool(enabled)
            if self.pick_focus_chk.isChecked() != self.pick_focus_mode:
                self.pick_focus_chk.blockSignals(True)
                self.pick_focus_chk.setChecked(self.pick_focus_mode)
                self.pick_focus_chk.blockSignals(False)
            self.preview_label.setCursor(
                Qt.CursorShape.CrossCursor
                if self.pick_focus_mode
                else (
                    Qt.CursorShape.SplitHCursor
                    if self.compare_mode == "split_wipe"
                    else Qt.CursorShape.ArrowCursor
                )
            )
            self.status_label.setText(
                "Pick Focus on Click enabled (Left-Click preview to snap Focal Distance)"
                if self.pick_focus_mode
                else "Pick Focus on Click disabled (Shift+Left-Click still picks focus)"
            )

        def _get_worker_client(self) -> _ToyboxWorkerClient | None:
            if self.toybox_exe is None or not self.toybox_exe.is_file():
                return None
            if self._worker_client is None or self._worker_client.toybox_exe != self.toybox_exe:
                if self._worker_client is not None:
                    self._worker_client.close()
                self._worker_client = _ToyboxWorkerClient(self.toybox_exe, Path(self._tmp_dir.name))
            return self._worker_client

        def request_preview_refresh(self) -> None:
            self._debounce_timer.start()

        def _on_debounced_refresh(self) -> None:
            if not self._render_in_flight:
                self.refresh_preview()

        def pick_focus_at_uv(self, u: float, v: float) -> dict[str, Any]:
            uc = _clamp_float(u, 0.0, 1.0)
            vc = _clamp_float(v, 0.0, 1.0)
            active = self._active_look()
            sprite_folder = str(active.get("sprite_folder_override") or "")
            res: dict[str, Any] | None = None
            worker = self._get_worker_client()
            if worker is not None:
                try:
                    res = worker.pick_focus_uv(
                        self.look_a,
                        self.look_b,
                        u=uc,
                        v=vc,
                        compare_mode=self.compare_mode,
                        showcase_scene=self.showcase_scene,
                        frame_num=self.frame_num,
                        width=640,
                        height=360,
                        backend="cpu",
                        sprite_folder=sprite_folder,
                    )
                except _WorkerUnsupportedError:
                    res = None
                except Exception:
                    res = None
            if res is None:
                res = pick_focus_depth_at_uv(
                    self.toybox_exe,
                    self.look_a,
                    self.look_b,
                    u=uc,
                    v=vc,
                    compare_mode=self.compare_mode,
                    showcase_scene=self.showcase_scene,
                    frame_num=self.frame_num,
                    width=640,
                    height=360,
                    backend="cpu",
                    sprite_folder=sprite_folder,
                )
            depth = _clamp_float(float(res["depth"]), 0.0, 1.0)
            active["focal_distance"] = round(depth, 4)
            self.last_picked_uv = (uc, vc)
            self._sync_controls_from_look()
            self._record_history()
            self.dof_inspector_label.setText(f"Picked UV ({uc:.2f}, {vc:.2f}) -> depth {depth:.3f}")
            self.status_label.setText(f"Picked DoF Focus at UV ({uc:.2f}, {vc:.2f}) -> depth {depth:.3f}")
            self.refresh_preview()
            return res

        def _is_text_input_focused(self) -> bool:
            focused = QApplication.focusWidget()
            return isinstance(focused, (QAbstractSpinBox, QLineEdit))

        def _run_if_not_text_focused(self, fn: Callable[[], Any]) -> None:
            if not self._is_text_input_focused():
                fn()

        def step_frame(self, delta: int = 1) -> int:
            self.frame_num = max(1, int(self.frame_num) + int(delta))
            self.refresh_preview()
            self.status_label.setText(f"Frame: {self.frame_num}")
            return self.frame_num

        def show_shortcuts_dialog(self) -> QDialog:
            existing = self._shortcuts_dialog
            if existing is not None:
                existing.show()
                existing.raise_()
                existing.activateWindow()
                return existing

            guide = format_toybox_shortcuts_guide(format="markdown")
            dlg = QDialog(self)
            dlg.setWindowTitle("HD-2D Look-Dev Toybox — Shortcuts & Quick Guide")
            dlg.setModal(True)
            dlg.resize(640, 480)
            dlg.setStyleSheet(
                "QDialog { background-color: #141923; color: #e2eaf6; }"
                "QLabel { color: #c7d6ec; }"
                "QTableWidget { background-color: #0e131b; color: #e6eef8; gridline-color: #283347; "
                "border: 1px solid #2d3950; selection-background-color: #214063; }"
                "QHeaderView::section { background-color: #1a2230; color: #9cd6ff; font-weight: bold; "
                "border: 1px solid #283347; padding: 4px; }"
                "QPushButton { background-color: #1f2b3d; color: #e6eef8; border: 1px solid #354764; "
                "border-radius: 3px; padding: 5px 14px; }"
                "QPushButton:hover { border-color: #5ea8e8; }"
            )

            vbox = QVBoxLayout(dlg)
            vbox.setContentsMargins(12, 12, 12, 12)
            vbox.setSpacing(8)

            hdr = QLabel("Keyboard Shortcuts & Viewport Controls", dlg)
            hdr.setStyleSheet("font-size: 14px; font-weight: bold; color: #9cd6ff;")
            vbox.addWidget(hdr)

            table = QTableWidget(len(TOYBOX_SHORTCUTS), 3, dlg)
            table.setHorizontalHeaderLabels(["Shortcut", "Scope", "Action"])
            table.setEditTriggers(QTableWidget.EditTrigger.NoEditTriggers)
            table.setSelectionBehavior(QTableWidget.SelectionBehavior.SelectRows)
            table.setAlternatingRowColors(False)
            table.verticalHeader().setVisible(False)
            header = table.horizontalHeader()
            header.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
            header.setSectionResizeMode(1, QHeaderView.ResizeMode.ResizeToContents)
            header.setSectionResizeMode(2, QHeaderView.ResizeMode.Stretch)
            for r_idx, row in enumerate(TOYBOX_SHORTCUTS):
                sc_item = QTableWidgetItem(row["shortcut"])
                sc_font = sc_item.font()
                sc_font.setBold(True)
                sc_item.setFont(sc_font)
                table.setItem(r_idx, 0, sc_item)
                table.setItem(r_idx, 1, QTableWidgetItem(row["scope"]))
                table.setItem(r_idx, 2, QTableWidgetItem(row["action"]))
            vbox.addWidget(table, 1)

            guide_note = QLabel(
                "Quick Guide: Save presets/LUTs/stills strictly outside Git (Ctrl+S). "
                "Use Look Snapshot Shelf Delta Compare to measure pure-Python RMS, Luma, Peak, "
                "and Changed% between any two saved snapshots or Slot A vs Current Look.",
                dlg,
            )
            guide_note.setWordWrap(True)
            guide_note.setStyleSheet("color: #9cb0cc; font-size: 11px;")
            vbox.addWidget(guide_note)

            btn_box = QDialogButtonBox(QDialogButtonBox.StandardButton.Close, dlg)
            btn_box.rejected.connect(dlg.close)
            btn_box.accepted.connect(dlg.close)
            vbox.addWidget(btn_box)

            dlg.shortcuts_table = table  # type: ignore[attr-defined]
            dlg.guide_markdown = guide["markdown"]  # type: ignore[attr-defined]
            dlg.finished.connect(lambda _res=0: setattr(self, "_shortcuts_dialog", None))
            self._shortcuts_dialog = dlg
            dlg.open()
            return dlg

        def toggle_animate(self) -> bool:
            next_state = not self.play_anim_chk.isChecked()
            self.play_anim_chk.setChecked(next_state)
            self.status_label.setText("Animation playing" if next_state else "Animation paused")
            return next_state

        def keyPressEvent(self, event: Any) -> None:  # noqa: N802
            key = event.key()
            mods = event.modifiers()
            if mods & Qt.KeyboardModifier.ControlModifier:
                if key == Qt.Key.Key_Z:
                    self.undo_look()
                    event.accept()
                    return
                if key == Qt.Key.Key_Y:
                    self.redo_look()
                    event.accept()
                    return
                if key == Qt.Key.Key_S:
                    self._on_save_look()
                    event.accept()
                    return
            if not (mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.AltModifier)):
                scene_key_map = {
                    Qt.Key.Key_F1: SHOWCASE_SCENES[0],
                    Qt.Key.Key_F2: SHOWCASE_SCENES[1],
                    Qt.Key.Key_F3: SHOWCASE_SCENES[2],
                    Qt.Key.Key_F4: SHOWCASE_SCENES[3],
                    Qt.Key.Key_F5: SHOWCASE_SCENES[4],
                    Qt.Key.Key_F6: SHOWCASE_SCENES[5],
                    Qt.Key.Key_F7: SHOWCASE_SCENES[6],
                    Qt.Key.Key_F8: SHOWCASE_SCENES[7],
                }
                if key in scene_key_map:
                    self.set_showcase_scene(scene_key_map[key])
                    event.accept()
                    return
            in_text = self._is_text_input_focused()
            if not in_text and not (mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.AltModifier)):
                mode_map = {
                    Qt.Key.Key_1: "slot_a",
                    Qt.Key.Key_2: "slot_b",
                    Qt.Key.Key_3: "classic_original",
                    Qt.Key.Key_4: "split_wipe",
                    Qt.Key.Key_5: "depth_map",
                    Qt.Key.Key_6: "side_by_side",
                }
                if key in mode_map:
                    self.set_compare_mode(mode_map[key])
                    event.accept()
                    return
                if key == Qt.Key.Key_Space:
                    self.toggle_animate()
                    event.accept()
                    return
                if key == Qt.Key.Key_BracketLeft:
                    self.step_frame(-1)
                    event.accept()
                    return
                if key == Qt.Key.Key_BracketRight:
                    self.step_frame(1)
                    event.accept()
                    return
                if key == Qt.Key.Key_Question:
                    self.show_shortcuts_dialog()
                    event.accept()
                    return
            super().keyPressEvent(event)

        def _current_watch_signature(self) -> tuple[Any, ...]:
            active = self._active_look()
            return compute_hot_reload_signature(
                str(active.get("sprite_folder_override") or ""),
                [
                    str(self.look_a.get("lut_cube_path") or ""),
                    str(self.look_b.get("lut_cube_path") or ""),
                ],
                [
                    str(self.look_a.get("custom_glsl_path") or ""),
                    str(self.look_b.get("custom_glsl_path") or ""),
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
                self.status_label.setText("Auto Hot-Reload active (watching Sprite PNGs, .cube LUT & .frag Shader)")
            else:
                self._watch_timer.stop()
                self.status_label.setText("Auto Hot-Reload paused")

        def poll_hot_reload(self) -> bool:
            sig = self._current_watch_signature()
            if sig == self._watch_signature:
                return False
            self._watch_signature = sig
            self.hot_reload_count += 1
            stats = self.refresh_preview()
            if stats.get("ok"):
                self.status_label.setText(f"Auto hot-reloaded external assets (#{self.hot_reload_count})")
            return True

        def _set_field(self, key: str, value: Any) -> None:
            if self._updating_controls:
                return
            self._active_look()[key] = value
            self._record_history()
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
                raw_mood = str(active.get("weather_mood", "clear_day"))
                try:
                    internal_mood = normalize_weather_mood(raw_mood)
                    tod_mood = weather_mood_to_tod(internal_mood)
                except ValueError:
                    internal_mood = "clear_day"
                    tod_mood = "afternoon"
                self.mood_combo.setCurrentText(internal_mood)
                self.weather_tod_combo.blockSignals(True)
                self.weather_tod_combo.setCurrentText(tod_mood)
                self.weather_tod_combo.blockSignals(False)
                raw_scene = str(active.get("showcase_scene") or self.showcase_scene or "dribble")
                try:
                    norm_scene = normalize_showcase_scene(raw_scene)
                except ValueError:
                    norm_scene = "dribble"
                self.showcase_scene = norm_scene
                self.scene_combo.blockSignals(True)
                self.scene_combo.setCurrentText(norm_scene)
                self.scene_combo.blockSignals(False)
                if has_explicit_synth_lut_fields(active):
                    self.lut_synth_params = _extract_synth_lut_from_payload(active)
                    self._sync_lut_synth_controls()
                raw_view = str(active.get("camera_view") or "ct2_eye_level")
                try:
                    norm_view = normalize_camera_view(raw_view)
                except ValueError:
                    norm_view = "ct2_eye_level"
                if hasattr(self, "camera_view_combo"):
                    self.camera_view_combo.blockSignals(True)
                    self.camera_view_combo.setCurrentText(norm_view)
                    self.camera_view_combo.blockSignals(False)
                self.tier_combo.setCurrentText(str(active.get("texture_tier", "classic_1x")))
                self._sync_custom_frag_label()
            finally:
                self._updating_controls = False

        def _sync_custom_frag_label(self) -> None:
            frag_path = str(self._active_look().get("custom_glsl_path") or "").strip()
            if frag_path:
                self.custom_frag_label.setText(f"Active .frag: {Path(frag_path).name}")
                self.custom_frag_label.setToolTip(frag_path)
                self.custom_frag_label.setStyleSheet("color: #7ef2be; font-weight: bold;")
            else:
                self.custom_frag_label.setText("(Built-in HD-2D shader active)")
                self.custom_frag_label.setToolTip("")
                self.custom_frag_label.setStyleSheet("color: #9cb0cc;")

        def apply_mood_starter(self, mood: str) -> None:
            if self._updating_controls:
                return
            try:
                internal_mood = normalize_weather_mood(mood)
            except ValueError:
                return
            self._active_look().update(MOOD_STARTERS[internal_mood])
            self._sync_controls_from_look()
            self._record_history()
            self.refresh_preview()

        def apply_weather_mood(self, mood_name: str, *, apply_lut: bool = True) -> dict[str, Any]:
            internal_mood = normalize_weather_mood(mood_name)
            tod_mood = weather_mood_to_tod(internal_mood)
            active = self._active_look()
            active.update(MOOD_STARTERS[internal_mood])
            if apply_lut:
                synth_p = make_weather_mood_lut_synth_params(internal_mood, size=int(self.lut_synth_params.get("size", 17)))
                self.lut_synth_params = synth_p
                active["synth_lut"] = copy.deepcopy(synth_p)
                self._sync_lut_synth_controls()
                slot_name = self._active_slot_name()
                out_cube = Path(self._tmp_dir.name) / f"weather_mood_{slot_name}_{tod_mood}.cube"
                synthesize_cube_lut_outside_repo(
                    out_cube,
                    synth_p,
                    toybox_exe=self.toybox_exe,
                    repo_root=REPO_ROOT,
                )
                active["lut_cube_path"] = str(out_cube)
            self._sync_controls_from_look()
            self._record_history()
            self._reset_watch_baseline()
            stats = self.refresh_preview()
            self.status_label.setText(f"Applied Weather / Time-of-Day mood: {tod_mood}")
            return {"ok": bool(stats.get("ok")), "weather_tod": tod_mood, "weather_mood": internal_mood, "stats": stats}

        def _on_weather_tod_changed(self, mood_name: str) -> None:
            if self._updating_controls:
                return
            if mood_name in WEATHER_TOD_PRESETS:
                self.apply_weather_mood(mood_name, apply_lut=True)

        def export_look_pack(
            self,
            pack_dir: Path | str,
            *,
            repo_root: Path = REPO_ROOT,
            lut_size: int = 17,
        ) -> dict[str, Any]:
            res = export_look_pack_outside_repo(
                Path(pack_dir),
                self._active_look(),
                toybox_exe=self.toybox_exe,
                lut_size=lut_size,
                repo_root=repo_root,
            )
            self.status_label.setText(f"Exported Look Pack outside repo: {res['pack_dir']}")
            return res

        def import_look_pack_dir(self, pack_dir: Path | str) -> dict[str, Any]:
            res = import_look_pack(
                Path(pack_dir),
                toybox_exe=self.toybox_exe,
                repo_root=REPO_ROOT,
            )
            loaded = dict(res["look"])
            if self.compare_mode == "slot_b":
                self.look_b = loaded
            else:
                self.look_a = loaded
            self._sync_controls_from_look()
            self._record_history()
            self._reset_watch_baseline()
            stats = self.refresh_preview()
            self.status_label.setText(f"Imported Look Pack: {Path(res['pack_dir']).name} ({res['weather_tod']})")
            return {**res, "stats": stats}

        def _on_export_look_pack(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Export Look Pack Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_look_pack"
                    self.export_look_pack(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"Look Pack export rejected: {exc}")

        def _on_import_look_pack(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Import Look Pack Folder (look_preset.json + .cube + .cdl)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    self.import_look_pack_dir(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"Look Pack import rejected (rolled back): {exc}")

        def current_camera_sweep_config(self) -> dict[str, Any]:
            active = self._active_look()
            start_kf = clamp_camera_keyframe(
                {
                    "tilt_deg": self.sweep_start_tilt_spin.value(),
                    "fov_deg": self.sweep_start_fov_spin.value(),
                    "camera_height": active.get("camera_height", 1.25),
                    "zoom": active.get("zoom", 1.0),
                    "focal_distance": self.sweep_start_focal_spin.value(),
                    "aperture_blur": self.sweep_start_dof_spin.value(),
                    "bloom_intensity": self.sweep_start_bloom_spin.value(),
                }
            )
            end_kf = clamp_camera_keyframe(
                {
                    "tilt_deg": self.sweep_end_tilt_spin.value(),
                    "fov_deg": self.sweep_end_fov_spin.value(),
                    "camera_height": active.get("camera_height", 1.25),
                    "zoom": active.get("zoom", 1.0),
                    "focal_distance": self.sweep_end_focal_spin.value(),
                    "aperture_blur": self.sweep_end_dof_spin.value(),
                    "bloom_intensity": self.sweep_end_bloom_spin.value(),
                }
            )
            return {
                "start": start_kf,
                "end": end_kf,
                "frame_count": int(self.sweep_frames_spin.value()),
            }

        def seed_camera_sweep_from_active_look(self) -> tuple[dict[str, float], dict[str, float]]:
            s_kf, e_kf = make_default_camera_sweep_keyframes(self._active_look())
            self.sweep_start_tilt_spin.setValue(float(s_kf["tilt_deg"]))
            self.sweep_end_tilt_spin.setValue(float(e_kf["tilt_deg"]))
            self.sweep_start_fov_spin.setValue(float(s_kf["fov_deg"]))
            self.sweep_end_fov_spin.setValue(float(e_kf["fov_deg"]))
            self.sweep_start_focal_spin.setValue(float(s_kf["focal_distance"]))
            self.sweep_end_focal_spin.setValue(float(e_kf["focal_distance"]))
            self.sweep_start_dof_spin.setValue(float(s_kf["aperture_blur"]))
            self.sweep_end_dof_spin.setValue(float(e_kf["aperture_blur"]))
            self.sweep_start_bloom_spin.setValue(float(s_kf["bloom_intensity"]))
            self.sweep_end_bloom_spin.setValue(float(e_kf["bloom_intensity"]))
            self.status_label.setText("Seeded Camera Sweep keyframes from active look")
            return s_kf, e_kf

        def export_camera_sweep(
            self,
            out_dir: Path | str,
            *,
            frame_count: int | None = None,
            width: int | None = None,
            height: int | None = None,
            start_frame: int | None = None,
            fps: float = 24.0,
            repo_root: Path = REPO_ROOT,
        ) -> dict[str, Any]:
            cfg = self.current_camera_sweep_config()
            count = int(cfg["frame_count"]) if frame_count is None else int(frame_count)
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            f_start = self.frame_num if start_frame is None else int(start_frame)
            res = export_camera_sweep_outside_repo(
                Path(out_dir),
                self.look_a,
                self.look_b,
                start_keyframe=cfg["start"],
                end_keyframe=cfg["end"],
                toybox_exe=self.toybox_exe,
                compare_mode=self.compare_mode,
                showcase_scene=self.showcase_scene,
                split_ratio=self.split_ratio,
                start_frame=f_start,
                frame_count=count,
                width=sw,
                height=sh,
                fps=fps,
                backend=self.backend_mode,
                repo_root=repo_root,
            )
            self.status_label.setText(
                f"Exported {res['frame_count']}-frame Camera Sweep ({sw}x{sh}) -> {res['output_dir']}"
            )
            return res

        def _on_export_camera_sweep(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose Camera Sweep Output Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_camera_sweep"
                    self.export_camera_sweep(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"Camera Sweep export rejected: {exc}")

        def export_mood_matrix(
            self,
            out_dir: Path | str,
            *,
            width: int | None = None,
            height: int | None = None,
            frame_num: int | None = None,
            repo_root: Path = REPO_ROOT,
        ) -> dict[str, Any]:
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            f_num = self.frame_num if frame_num is None else int(frame_num)
            res = export_mood_matrix_outside_repo(
                Path(out_dir),
                self._active_look(),
                toybox_exe=self.toybox_exe,
                showcase_scene=self.showcase_scene,
                frame_num=f_num,
                width=sw,
                height=sh,
                backend=self.backend_mode,
                repo_root=repo_root,
            )
            self.status_label.setText(
                f"Exported 5-Mood Matrix ({sw}x{sh}) -> {res['output_dir']}"
            )
            return res

        def _on_export_mood_matrix(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose 5-Mood Matrix Output Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_mood_matrix"
                    self.export_mood_matrix(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"5-Mood Matrix export rejected: {exc}")

        def copy_a_to_b(self) -> None:
            self.look_b = copy.deepcopy(self.look_a)
            self._record_history("slot_b")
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
                if self.split_slider.isSliderDown():
                    self.request_preview_refresh()
                else:
                    self.refresh_preview()

        def _set_idle_backend_status(self, stats: dict[str, Any] | None = None) -> None:
            label = format_active_backend_label(stats if stats is not None else self.last_render_stats)
            self.status_label.setText(
                f"Backend: {label} | Scene: {self.showcase_scene} | Stage {self.stage} | "
                "Space: Play | [: ] Frame | 1-6: View | F1-F8: Scene | Ctrl+Z/Y: Undo/Redo | Ctrl+S: Save | ?: Guide"
            )

        def _update_timing_hud(self, stats: dict[str, Any] | None = None) -> None:
            parts: list[str] = []
            if stats and stats.get("ok"):
                active_b = str(stats.get("active_backend") or "cpu").upper()
                render_ms = float(stats.get("render_ms", 0.0))
                parts.append(f"Frame ({active_b}): {render_ms:.1f}ms")
            bench = self.last_benchmark_result
            if bench and bench.get("ok"):
                if bench.get("gl33_available"):
                    parts.append(
                        f"GL33 {float(bench['gl33_avg_ms']):.1f}ms vs "
                        f"CPU {float(bench['cpu_avg_ms']):.1f}ms ({float(bench['speedup']):.2f}x) "
                        f"@ {bench['width']}x{bench['height']}"
                    )
                else:
                    parts.append(
                        f"CPU {float(bench['cpu_avg_ms']):.1f}ms | GL33 N/A @ {bench['width']}x{bench['height']}"
                    )
            self.timing_label.setText(" | ".join(parts) if parts else "Frame: -- ms")

        def _update_backend_badge(self, stats: dict[str, Any] | None, *, error_text: str = "") -> None:
            if error_text:
                self.backend_status_label.setText("GL33 Unavailable")
                self.backend_status_label.setStyleSheet(
                    "QLabel { padding: 2px 8px; border-radius: 3px; font-weight: bold; "
                    "background-color: #3d1d22; color: #ffb3b8; border: 1px solid #8a3a45; }"
                )
                return
            label = format_active_backend_label(stats)
            self.backend_status_label.setText(label)
            if str((stats or {}).get("active_backend") or "").lower() == "gl33":
                self.backend_status_label.setStyleSheet(
                    "QLabel { padding: 2px 8px; border-radius: 3px; font-weight: bold; "
                    "background-color: #13382c; color: #7ef2be; border: 1px solid #2b7a5d; }"
                )
            else:
                self.backend_status_label.setStyleSheet(
                    "QLabel { padding: 2px 8px; border-radius: 3px; font-weight: bold; "
                    "background-color: #1f2735; color: #e2c578; border: 1px solid #4e5b73; }"
                )

        def set_backend_mode(self, mode: str) -> dict[str, Any]:
            norm = normalize_toybox_backend(mode)
            self.backend_mode = norm
            idx = self.backend_combo.findData(norm)
            if idx >= 0 and self.backend_combo.currentIndex() != idx:
                self.backend_combo.blockSignals(True)
                self.backend_combo.setCurrentIndex(idx)
                self.backend_combo.blockSignals(False)
            stats = self.refresh_preview()
            if stats.get("ok"):
                self._set_idle_backend_status(stats)
            return stats

        def _on_backend_combo_changed(self, index: int) -> None:
            if index < 0:
                return
            data = self.backend_combo.itemData(index)
            mode = str(data if data is not None else self.backend_combo.currentText())
            self.set_backend_mode(mode)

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

        def set_scopes_visible(self, visible: bool) -> None:
            show = bool(visible)
            self.scopes_widget.setVisible(show)
            if self.scopes_chk.isChecked() != show:
                self.scopes_chk.blockSignals(True)
                self.scopes_chk.setChecked(show)
                self.scopes_chk.blockSignals(False)
            if show and self._preview_bmp.is_file():
                self._update_scopes_from_preview()

        def set_highlight_clip_overlay(self, enabled: bool) -> None:
            show = bool(enabled)
            self.highlight_clip_overlay = show
            if self.clip_overlay_chk.isChecked() != show:
                self.clip_overlay_chk.blockSignals(True)
                self.clip_overlay_chk.setChecked(show)
                self.clip_overlay_chk.blockSignals(False)
            self._apply_preview_pixmap()
            self.status_label.setText(
                "Clipping Overlay enabled (amber-red: highlight clip, cyan: shadow crush)"
                if show
                else "Clipping Overlay disabled"
            )

        def nudge_camera_from_drag(
            self,
            dx: float,
            dy: float,
            *,
            height_only: bool = False,
            debounce: bool = False,
        ) -> None:
            active = self._active_look()
            if not height_only:
                tilt = max(0.0, min(45.0, float(active.get("tilt_deg", 24.0)) - float(dy) * 0.22))
                active["tilt_deg"] = round(tilt, 3)
            h_delta = (-float(dy) * 0.012) if height_only else (-float(dy) * 0.006 + float(dx) * 0.004)
            cam_h = max(0.5, min(3.0, float(active.get("camera_height", 1.25)) + h_delta))
            active["camera_height"] = round(cam_h, 3)
            self._sync_controls_from_look()
            if not self._in_gesture_edit:
                self._record_history()
            self.status_label.setText(
                f"Camera Tilt: {float(active['tilt_deg']):.1f} deg | Height: {float(active['camera_height']):.2f}"
            )
            if debounce:
                self.request_preview_refresh()
            else:
                self.refresh_preview()

        def scrub_dof_focal_distance(self, delta: float, *, debounce: bool = False) -> None:
            active = self._active_look()
            focal = max(0.0, min(1.0, float(active.get("focal_distance", 0.52)) + float(delta)))
            active["focal_distance"] = round(focal, 4)
            self._sync_controls_from_look()
            self._record_history()
            self.status_label.setText(f"DoF Focal Distance: {focal:.2f}")
            if debounce:
                self.request_preview_refresh()
            else:
                self.refresh_preview()

        def save_snapshot(self, slot_index: int) -> dict[str, Any]:
            if slot_index < 0 or slot_index >= len(self.snapshots):
                raise IndexError(f"Snapshot slot out of range: {slot_index}")
            snap_look = copy.deepcopy(self._active_look())
            pm = self._last_pixmap
            thumb_pm: QPixmap | None = None
            if pm is not None and not pm.isNull():
                thumb_pm = pm.scaled(
                    QSize(116, 60),
                    Qt.AspectRatioMode.KeepAspectRatio,
                    Qt.TransformationMode.SmoothTransformation,
                ).copy()
                painter = QPainter(thumb_pm)
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(QColor(12, 16, 24, 190))
                painter.drawRoundedRect(QRectF(3.0, 3.0, 26.0, 15.0), 3.0, 3.0)
                painter.setPen(QColor(135, 225, 255))
                badge_font = QFont()
                badge_font.setPointSize(7)
                badge_font.setBold(True)
                painter.setFont(badge_font)
                painter.drawText(QRectF(3.0, 3.0, 26.0, 15.0), Qt.AlignmentFlag.AlignCenter, f"S{slot_index + 1}")
                painter.end()

            self.snapshots[slot_index] = {"look": snap_look, "pixmap": thumb_pm}
            btn = self.snap_thumb_btns[slot_index]
            name = str(snap_look.get("look_name") or f"snap_{slot_index + 1}")
            mood = str(snap_look.get("weather_mood") or "clear_day")
            if thumb_pm is not None and not thumb_pm.isNull():
                btn.setText("")
                btn.setIcon(QIcon(thumb_pm))
            else:
                btn.setIcon(QIcon())
                btn.setText(f"Snap {slot_index + 1}\n{name[:12]}")
            btn.setToolTip(f"Snap {slot_index + 1}: {name} ({mood}) — Click to recall")
            self.status_label.setText(f"Saved Look Snapshot {slot_index + 1} ({name})")
            self._refresh_snapshot_delta_if_ready()
            return dict(snap_look)

        def _normalize_snapshot_source_spec(self, source_spec: str | int) -> str:
            if isinstance(source_spec, int):
                if 0 <= source_spec < len(self.snapshots):
                    return f"snap:{source_spec}"
                raise IndexError(f"Snapshot slot out of range: {source_spec}")
            raw = str(source_spec or "").strip().lower()
            if raw in ("0", "1", "2", "3"):
                return f"snap:{int(raw)}"
            if raw.startswith("snap:") and len(raw) == 6 and raw[5] in "0123":
                return raw
            if raw.startswith("snap") and raw.replace(" ", "") in ("snap1", "snap2", "snap3", "snap4"):
                return f"snap:{int(raw.replace(' ', '')[-1]) - 1}"
            if raw in ("current", "active"):
                return "current"
            if raw in ("slot_a", "look a", "look_a", "a"):
                return "slot_a"
            if raw in ("slot_b", "look b", "look_b", "b"):
                return "slot_b"
            raise ValueError(f"Unsupported snapshot compare source: {source_spec!r}")

        def _resolve_snapshot_source(self, source_spec: str | int) -> tuple[str, dict[str, Any] | None]:
            norm = self._normalize_snapshot_source_spec(source_spec)
            if norm.startswith("snap:"):
                idx = int(norm.split(":", 1)[1])
                entry = self.snapshots[idx]
                lbl = f"Snap {idx + 1}"
                return lbl, (copy.deepcopy(entry["look"]) if entry is not None else None)
            if norm == "slot_a":
                return "Look A", copy.deepcopy(self.look_a)
            if norm == "slot_b":
                return "Look B", copy.deepcopy(self.look_b)
            return "Current", copy.deepcopy(self._active_look())

        def _render_cached_look_bmp_bytes(
            self,
            cache_slot: str,
            look: dict[str, Any],
            *,
            width: int = 320,
            height: int = 180,
        ) -> bytes:
            lut_override = str(look.get("lut_cube_path") or "")
            sprite_folder = str(look.get("sprite_folder_override") or "")
            cache_key = (
                json.dumps(_native_cli_look_payload(look), sort_keys=True),
                str(self.toybox_exe or ""),
                self.showcase_scene,
                int(self.frame_num),
                int(width),
                int(height),
                self.backend_mode,
                lut_override,
                sprite_folder,
            )
            cached = self._snap_bmp_cache.get(cache_slot)
            if cached is not None and cached[0] == cache_key:
                return cached[1]
            tmp_bmp = Path(self._tmp_dir.name) / f"snap_cmp_{re.sub(r'[^A-Za-z0-9_]+', '_', cache_slot)}.bmp"
            render_toybox_bmp(
                self.toybox_exe,
                look,
                look,
                compare_mode="slot_a",
                showcase_scene=self.showcase_scene,
                split_ratio=0.5,
                frame_num=self.frame_num,
                width=int(width),
                height=int(height),
                backend=self.backend_mode,
                lut_override=lut_override,
                sprite_folder=sprite_folder,
                out_bmp=tmp_bmp,
            )
            raw_bytes = tmp_bmp.read_bytes()
            self._snap_bmp_cache[cache_slot] = (cache_key, raw_bytes)
            return raw_bytes

        def compare_snapshot_slots(
            self,
            source_a: str | int | None = None,
            source_b: str | int | None = None,
        ) -> dict[str, Any] | None:
            if source_a is not None:
                norm_a = self._normalize_snapshot_source_spec(source_a)
                idx_a = self.snap_compare_a_combo.findData(norm_a)
                if idx_a >= 0 and self.snap_compare_a_combo.currentIndex() != idx_a:
                    self.snap_compare_a_combo.blockSignals(True)
                    self.snap_compare_a_combo.setCurrentIndex(idx_a)
                    self.snap_compare_a_combo.blockSignals(False)
            else:
                norm_a = str(self.snap_compare_a_combo.currentData() or "snap:0")

            if source_b is not None:
                norm_b = self._normalize_snapshot_source_spec(source_b)
                idx_b = self.snap_compare_b_combo.findData(norm_b)
                if idx_b >= 0 and self.snap_compare_b_combo.currentIndex() != idx_b:
                    self.snap_compare_b_combo.blockSignals(True)
                    self.snap_compare_b_combo.setCurrentIndex(idx_b)
                    self.snap_compare_b_combo.blockSignals(False)
            else:
                norm_b = str(self.snap_compare_b_combo.currentData() or "current")

            label_a, look_a = self._resolve_snapshot_source(norm_a)
            label_b, look_b = self._resolve_snapshot_source(norm_b)
            if look_a is None or look_b is None:
                missing = [lbl for lbl, lk in ((label_a, look_a), (label_b, look_b)) if lk is None]
                self.last_snapshot_delta_metrics = None
                self.snap_delta_label.setText(f"Snap Delta: {' & '.join(missing)} empty (save snapshot first)")
                self.snap_delta_label.setToolTip("")
                self.scopes_widget.set_snapshot_delta_metrics(None)
                return None

            bytes_a = self._render_cached_look_bmp_bytes(f"a_{norm_a}", look_a, width=320, height=180)
            bytes_b = self._render_cached_look_bmp_bytes(f"b_{norm_b}", look_b, width=320, height=180)
            raw = compute_classic_vs_hd2d_delta_metrics(bytes_a, bytes_b)
            delta = dict(raw)
            delta.update(
                {
                    "ok": True,
                    "ref_label": label_a,
                    "cmp_label": label_b,
                    "ref_source": norm_a,
                    "cmp_source": norm_b,
                    "ref_look_name": str(look_a.get("look_name") or label_a),
                    "cmp_look_name": str(look_b.get("look_name") or label_b),
                    "showcase_scene": self.showcase_scene,
                    "frame_num": int(self.frame_num),
                    "ref_avg_luma": raw["classic_avg_luma"],
                    "cmp_avg_luma": raw["hd2d_avg_luma"],
                    "ref_highlight_clip_pct": raw["classic_highlight_clip_pct"],
                    "cmp_highlight_clip_pct": raw["highlight_clip_pct"],
                    "ref_shadow_crush_pct": raw["classic_shadow_crush_pct"],
                    "cmp_shadow_crush_pct": raw["shadow_crush_pct"],
                }
            )
            self.last_snapshot_delta_metrics = delta
            self.snap_delta_label.setText(format_snapshot_delta_summary(delta, ref_label=label_a, cmp_label=label_b))
            self.snap_delta_label.setToolTip(
                f"{label_a} ({delta['ref_look_name']}) vs {label_b} ({delta['cmp_look_name']}): "
                f"Avg Luma {float(delta['ref_avg_luma']) * 100.0:.2f}% -> {float(delta['cmp_avg_luma']) * 100.0:.2f}%, "
                f"Mean Luma Delta={float(delta['mean_luma_delta']):+.6f} ({float(delta['mean_luma_delta_pct']):+.2f}%), "
                f"RMS={float(delta['rms_color_diff']):.6f} ({float(delta['rms_color_diff_u8']):.2f}/255), "
                f"Peak={int(delta['max_channel_delta_u8'])}/255, Changed={float(delta['changed_pixel_pct']):.2f}%"
            )
            self.scopes_widget.set_snapshot_delta_metrics(delta)
            return delta

        def _refresh_snapshot_delta_if_ready(self) -> None:
            norm_a = str(self.snap_compare_a_combo.currentData() or "snap:0")
            norm_b = str(self.snap_compare_b_combo.currentData() or "current")
            _la, look_a = self._resolve_snapshot_source(norm_a)
            _lb, look_b = self._resolve_snapshot_source(norm_b)
            if look_a is not None and look_b is not None:
                self.compare_snapshot_slots()

        def recall_snapshot(self, slot_index: int, target: str = "slot_a") -> dict[str, Any] | None:
            if slot_index < 0 or slot_index >= len(self.snapshots):
                raise IndexError(f"Snapshot slot out of range: {slot_index}")
            entry = self.snapshots[slot_index]
            if entry is None:
                self.status_label.setText(f"Snapshot {slot_index + 1} is empty")
                return None
            recalled = copy.deepcopy(entry["look"])
            norm_target = str(target).strip().lower()
            is_b = norm_target in ("slot_b", "look b", "b")
            if is_b:
                self.look_b = recalled
                dest_label = "Look B"
                hist_slot = "slot_b"
            else:
                self.look_a = recalled
                dest_label = "Look A"
                hist_slot = "slot_a"
            self._sync_controls_from_look()
            self._record_history(hist_slot)
            self._reset_watch_baseline()
            self.status_label.setText(f"Recalled Snapshot {slot_index + 1} -> {dest_label}")
            self.refresh_preview()
            return dict(recalled)

        def _on_animate_toggled(self, enabled: bool) -> None:
            if enabled:
                self._anim_timer.start()
            else:
                self._anim_timer.stop()

        def _on_anim_tick(self) -> None:
            if self._render_in_flight:
                return
            self.frame_num += 1
            self.refresh_preview()

        def trigger_burst(self, kind: str) -> None:
            self.pending_bursts.append(kind)
            self.frame_num += 1
            self.refresh_preview()

        def clear_lut(self) -> None:
            self._active_look()["lut_cube_path"] = ""
            self._record_history()
            self._reset_watch_baseline()
            self.status_label.setText("Cleared Resolve .cube LUT")
            self.refresh_preview()

        def load_custom_frag(self, path: Path | str) -> dict[str, Any]:
            p = Path(path)
            if not p.is_file():
                msg = f"Custom .frag not found: {p}"
                self.status_label.setText(msg)
                return {"ok": False, "error": msg}
            active = self._active_look()
            prev_path = str(active.get("custom_glsl_path") or "")
            active["custom_glsl_path"] = str(p)
            stats = self.refresh_preview()
            if not stats.get("ok"):
                active["custom_glsl_path"] = prev_path
                self._sync_custom_frag_label()
                return stats
            self._record_history()
            self._reset_watch_baseline()
            self._sync_custom_frag_label()
            self.status_label.setText(f"Loaded custom GLSL .frag: {p.name}")
            return stats

        def clear_custom_frag(self) -> None:
            self._active_look()["custom_glsl_path"] = ""
            self._record_history()
            self._reset_watch_baseline()
            self._sync_custom_frag_label()
            self.status_label.setText("Cleared custom GLSL .frag (built-in shader active)")
            self.refresh_preview()

        def export_starter_frag(self, out_path: Path | str) -> Path:
            out_p = save_starter_frag_outside_repo(Path(out_path))
            self.status_label.setText(f"Exported starter GLSL .frag: {out_p}")
            return out_p

        def _on_browse_frag(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen, _ = QFileDialog.getOpenFileName(
                self,
                "Load Custom GLSL 3.30 Fragment Shader (.frag)",
                str(DEFAULT_SANDBOX_PACK_DIR),
                "GLSL Fragment Shader (*.frag *.glsl)",
            )
            if chosen:
                self.load_custom_frag(Path(chosen))

        def _on_export_starter_frag(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Export Starter GLSL 3.30 .frag Shader (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / "custom_hd2d_starter.frag"),
                "GLSL Fragment Shader (*.frag)",
            )
            if chosen:
                try:
                    self.export_starter_frag(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"Starter .frag export rejected: {exc}")

        def _on_browse_lut(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Load DaVinci Resolve 3D .cube LUT", str(DEFAULT_SANDBOX_PACK_DIR), "3D LUT (*.cube)"
            )
            if chosen:
                self._active_look()["lut_cube_path"] = chosen
                self._record_history()
                self._reset_watch_baseline()
                self.status_label.setText(f"Loaded LUT: {Path(chosen).name}")
                self.refresh_preview()

        def _on_browse_sprites(self) -> None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Sprite PNG Folder (striker.png / defender.png / ball.png)")
            if chosen:
                self._active_look()["sprite_folder_override"] = chosen
                self._record_history()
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
                    self._record_history()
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

        def import_cdl_text(self, xml_text: str) -> dict[str, Any]:
            cdl = import_asc_cdl_xml(xml_text)
            updated = apply_cdl_to_look(cdl, self._active_look())
            if self.compare_mode == "slot_b":
                self.look_b = updated
            else:
                self.look_a = updated
            self._sync_controls_from_look()
            self._record_history()
            self._reset_watch_baseline()
            self.status_label.setText(f"Imported Resolve ASC-CDL: {cdl['id']}")
            self.refresh_preview()
            return cdl

        def _on_import_cdl(self) -> None:
            chosen, _ = QFileDialog.getOpenFileName(
                self,
                "Import DaVinci Resolve ASC-CDL XML",
                str(DEFAULT_SANDBOX_PACK_DIR),
                "ASC CDL XML (*.cdl *.xml)",
            )
            if chosen:
                try:
                    xml_text = Path(chosen).read_text(encoding="utf-8")
                    self.import_cdl_text(xml_text)
                except Exception as exc:
                    self.status_label.setText(f"CDL import rejected: {exc}")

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

        def current_lut_synth_params(self) -> dict[str, Any]:
            return clamp_lut_synth_params(self.lut_synth_params)

        def _sync_lut_synth_controls(self) -> None:
            self._updating_lut_synth = True
            try:
                p = clamp_lut_synth_params(self.lut_synth_params)
                self.lut_synth_params = p
                preset_key = str(p["preset"])
                p_idx = self.lut_synth_preset_combo.findData(preset_key)
                if p_idx >= 0:
                    self.lut_synth_preset_combo.setCurrentIndex(p_idx)
                else:
                    self.lut_synth_preset_combo.setCurrentText(preset_key)
                self._sync_favorite_buttons()
                sz_idx = self.lut_synth_size_combo.findData(int(p["size"]))
                if sz_idx >= 0:
                    self.lut_synth_size_combo.setCurrentIndex(sz_idx)
                flat_vals = {
                    "lift_r": float(p["lift"][0]),
                    "lift_g": float(p["lift"][1]),
                    "lift_b": float(p["lift"][2]),
                    "gamma_r": float(p["gamma"][0]),
                    "gamma_g": float(p["gamma"][1]),
                    "gamma_b": float(p["gamma"][2]),
                    "gain_r": float(p["gain"][0]),
                    "gain_g": float(p["gain"][1]),
                    "gain_b": float(p["gain"][2]),
                    "contrast": float(p["contrast"]),
                    "saturation": float(p["saturation"]),
                    "warmth": float(p["warmth"]),
                    "highlight_rolloff": float(p["highlight_rolloff"]),
                }
                for key, fval in flat_vals.items():
                    sl = self.lut_synth_sliders[key]
                    sl.blockSignals(True)
                    sl.setValue(int(round(fval * 100.0)))
                    sl.blockSignals(False)
                    self.lut_synth_value_labels[key].setText(f"{fval:.2f}")
            finally:
                self._updating_lut_synth = False

        def set_lut_synth_params(self, params: dict[str, Any]) -> dict[str, Any]:
            self.lut_synth_params = clamp_lut_synth_params(params)
            self._active_look()["synth_lut"] = copy.deepcopy(self.lut_synth_params)
            self._active_look()["lut_mood_preset"] = str(self.lut_synth_params["preset"])
            self._sync_lut_synth_controls()
            return copy.deepcopy(self.lut_synth_params)

        def apply_lut_synth_preset(self, preset: str) -> dict[str, Any]:
            clean = str(preset or "").lstrip("★ ").strip()
            if self._updating_lut_synth or clean not in LUT_SYNTH_PRESETS:
                return self.current_lut_synth_params()
            sz = int(self.lut_synth_size_combo.currentData() or 17)
            self.lut_synth_params = make_lut_synth_params(clean, size=sz)
            self._active_look()["synth_lut"] = copy.deepcopy(self.lut_synth_params)
            self._active_look()["lut_mood_preset"] = str(self.lut_synth_params["preset"])
            self._sync_lut_synth_controls()
            self.status_label.setText(f"Loaded 3D LUT Synth preset: {clean} ({sz}^3)")
            return copy.deepcopy(self.lut_synth_params)

        def _on_lut_synth_size_changed(self, index: int) -> None:
            if self._updating_lut_synth or index < 0:
                return
            sz = int(self.lut_synth_size_combo.itemData(index) or 17)
            self.lut_synth_params["size"] = sz
            self.lut_synth_params = clamp_lut_synth_params(self.lut_synth_params)
            self._active_look()["synth_lut"] = copy.deepcopy(self.lut_synth_params)

        def _on_lut_synth_slider_changed(self, key: str, raw_int: int) -> None:
            fval = float(raw_int) / 100.0
            self.lut_synth_value_labels[key].setText(f"{fval:.2f}")
            if self._updating_lut_synth:
                return
            if key.startswith("lift_"):
                idx = ("lift_r", "lift_g", "lift_b").index(key)
                self.lut_synth_params["lift"][idx] = fval
            elif key.startswith("gamma_"):
                idx = ("gamma_r", "gamma_g", "gamma_b").index(key)
                self.lut_synth_params["gamma"][idx] = fval
            elif key.startswith("gain_"):
                idx = ("gain_r", "gain_g", "gain_b").index(key)
                self.lut_synth_params["gain"][idx] = fval
            else:
                self.lut_synth_params[key] = fval
            self.lut_synth_params = clamp_lut_synth_params(self.lut_synth_params)
            self._active_look()["synth_lut"] = copy.deepcopy(self.lut_synth_params)

        def apply_synthesized_lut_to_live_toybox(self) -> dict[str, Any]:
            params = self.current_lut_synth_params()
            slot_name = self._active_slot_name()
            out_cube = Path(self._tmp_dir.name) / f"synth_live_{slot_name}.cube"
            synth_res = synthesize_cube_lut_outside_repo(
                out_cube,
                params,
                toybox_exe=self.toybox_exe,
                repo_root=REPO_ROOT,
            )
            active = self._active_look()
            active["lut_cube_path"] = str(out_cube)
            self._record_history()
            self._reset_watch_baseline()
            stats = self.refresh_preview()
            self.status_label.setText(
                f"Applied synthesized {params['size']}^3 LUT ({params['preset']}) to {slot_name}"
            )
            return {"ok": bool(stats.get("ok")), "synth": synth_res, "stats": stats, "cube_path": str(out_cube)}

        def _on_apply_lut_synth(self) -> None:
            try:
                self.apply_synthesized_lut_to_live_toybox()
            except Exception as exc:
                self.status_label.setText(f"LUT Synth apply failed: {exc}")

        def export_synthesized_cube_outside_repo(
            self,
            out_path: Path | str,
            *,
            repo_root: Path = REPO_ROOT,
        ) -> dict[str, Any]:
            params = self.current_lut_synth_params()
            res = synthesize_cube_lut_outside_repo(
                Path(out_path),
                params,
                toybox_exe=self.toybox_exe,
                repo_root=repo_root,
            )
            self.status_label.setText(
                f"Exported synthesized {params['size']}^3 .cube LUT: {res.get('exported_cube', out_path)}"
            )
            return res

        def _on_export_lut_synth(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            preset = str(self.lut_synth_params.get("preset") or "synth_lut")
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Export Synthesized 3D .cube LUT (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / f"{preset}.cube"),
                "3D LUT (*.cube)",
            )
            if chosen:
                try:
                    self.export_synthesized_cube_outside_repo(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"LUT Synth export rejected: {exc}")

        def export_mood_contact_sheet(
            self,
            out_path: Path,
            *,
            tile_width: int = 320,
            tile_height: int = 180,
            also_png: bool = True,
        ) -> dict[str, Any]:
            res = export_mood_contact_sheet_outside_repo(
                out_path,
                self._active_look(),
                toybox_exe=self.toybox_exe,
                tile_width=tile_width,
                tile_height=tile_height,
                frame_num=self.frame_num,
                backend=self.backend_mode,
                showcase_scene=self.showcase_scene,
                also_png=also_png,
            )
            msg = f"Exported 4-Mood Contact Sheet: {res['bmp_path']}"
            if res.get("png_path"):
                msg += f" (+ PNG)"
            self.status_label.setText(msg)
            return res

        def _on_export_mood_sheet(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                "Export 4-Mood Comparison Contact Sheet (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / f"{slug}_4mood_sheet.bmp"),
                "BMP Contact Sheet (*.bmp);;PNG Contact Sheet (*.png)",
            )
            if chosen:
                try:
                    self.export_mood_contact_sheet(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"4-Mood sheet export rejected: {exc}")

        def selected_export_resolution(self) -> tuple[int, int]:
            return resolve_export_resolution(self.export_res_combo.currentText())

        def set_export_resolution(self, resolution: str | tuple[int, int]) -> tuple[int, int]:
            wh = resolve_export_resolution(resolution)
            target_text = next(
                (label for label, pair in EXPORT_RESOLUTIONS.items() if pair == wh),
                None,
            )
            if target_text is not None and self.export_res_combo.currentText() != target_text:
                self.export_res_combo.setCurrentText(target_text)
            elif target_text is None:
                custom_label = f"{wh[0]}x{wh[1]}"
                if self.export_res_combo.findText(custom_label) < 0:
                    self.export_res_combo.addItem(custom_label)
                self.export_res_combo.setCurrentText(custom_label)
            return wh

        def _on_export_resolution_changed(self, text: str) -> None:
            try:
                sw, sh = resolve_export_resolution(text)
            except Exception:
                return
            self.status_label.setText(
                f"Export resolution set to {sw}x{sh} (applies to Still, Sequence & Resolve Bundle)"
            )

        def export_rendered_still(
            self,
            out_path: Path,
            *,
            width: int | None = None,
            height: int | None = None,
            frame_num: int | None = None,
        ) -> dict[str, Any]:
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            f_num = self.frame_num if frame_num is None else int(frame_num)
            res = export_rendered_still_outside_repo(
                out_path,
                self.look_a,
                self.look_b,
                toybox_exe=self.toybox_exe,
                compare_mode=self.compare_mode,
                showcase_scene=self.showcase_scene,
                split_ratio=self.split_ratio,
                frame_num=f_num,
                width=sw,
                height=sh,
                backend=self.backend_mode,
            )
            self.status_label.setText(
                f"Exported {res['width']}x{res['height']} {res['format'].upper()} still: "
                f"{res['path']} ({res['render_ms']:.1f} ms)"
            )
            return res

        def _on_export_still(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
            sw, sh = self.selected_export_resolution()
            chosen, _ = QFileDialog.getSaveFileName(
                self,
                f"Export HD-2D Still {sw}x{sh} (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR / f"{slug}_{sw}x{sh}.png"),
                "PNG Image (*.png);;BMP Image (*.bmp)",
            )
            if chosen:
                try:
                    self.export_rendered_still(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"Still export rejected: {exc}")

        def run_backend_benchmark(
            self,
            *,
            iterations: int = 2,
            width: int | None = None,
            height: int | None = None,
        ) -> dict[str, Any]:
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            res = benchmark_toybox_backends(
                self.toybox_exe,
                self.look_a,
                self.look_b,
                compare_mode=self.compare_mode,
                showcase_scene=self.showcase_scene,
                split_ratio=self.split_ratio,
                frame_num=self.frame_num,
                width=sw,
                height=sh,
                iterations=iterations,
            )
            self.last_benchmark_result = res
            self._update_timing_hud(self.last_render_stats)
            self.status_label.setText(f"Bench: {res['summary']}")
            return res

        def _on_bench_backends(self) -> None:
            self.run_backend_benchmark()

        def export_resolve_bundle(
            self,
            bundle_dir: Path,
            *,
            still_width: int | None = None,
            still_height: int | None = None,
            lut_size: int = 17,
        ) -> dict[str, Any]:
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if still_width is None else int(still_width)
            sh = sel_h if still_height is None else int(still_height)
            res = export_resolve_look_bundle_outside_repo(
                bundle_dir,
                self._active_look(),
                toybox_exe=self.toybox_exe,
                still_width=sw,
                still_height=sh,
                lut_size=lut_size,
                frame_num=self.frame_num,
                backend=self.backend_mode,
                showcase_scene=self.showcase_scene,
            )
            self.status_label.setText(f"Exported DaVinci Resolve Bundle ({sw}x{sh}): {res['bundle_dir']}")
            return res

        def _on_export_resolve_bundle(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose Resolve Bundle Output Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_resolve_bundle"
                    self.export_resolve_bundle(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"Resolve bundle export rejected: {exc}")

        def export_resolve_reference_bundle(
            self,
            bundle_dir: Path,
            *,
            width: int | None = None,
            height: int | None = None,
            lut_size: int = 17,
        ) -> dict[str, Any]:
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            res = export_resolve_reference_bundle_outside_repo(
                bundle_dir,
                self._active_look(),
                toybox_exe=self.toybox_exe,
                width=sw,
                height=sh,
                lut_size=lut_size,
                frame_num=self.frame_num,
                backend=self.backend_mode,
                showcase_scene=self.showcase_scene,
            )
            self.status_label.setText(
                f"Exported Resolve Reference Bundle ({sw}x{sh}): {res['bundle_dir']}"
            )
            return res

        def _on_export_resolve_reference_bundle(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose Resolve Reference Bundle Output Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_resolve_ref_bundle"
                    self.export_resolve_reference_bundle(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"Resolve reference bundle export rejected: {exc}")

        def _entry_favorite_id(self, entry: dict[str, Any]) -> str:
            ident = str(entry.get("rel_path") or entry.get("path") or entry.get("name") or "")
            return preset_favorite_id("external", ident)

        def is_synth_preset_favorite(self, preset_name: str) -> bool:
            return preset_favorite_id("synth", str(preset_name)) in self.favorite_presets

        def is_library_entry_favorite(self, entry: dict[str, Any]) -> bool:
            return self._entry_favorite_id(entry) in self.favorite_presets

        def _persist_favorites_if_configured(self) -> None:
            if self.favorites_path is not None:
                save_favorites_outside_repo(self.favorites_path, self.favorite_presets, repo_root=REPO_ROOT)

        def _sync_favorite_buttons(self) -> None:
            if hasattr(self, "synth_favorite_btn"):
                cur_synth = str(self.lut_synth_preset_combo.currentData() or self.lut_synth_params.get("preset") or "")
                s_fav = bool(cur_synth) and self.is_synth_preset_favorite(cur_synth)
                self.synth_favorite_btn.blockSignals(True)
                self.synth_favorite_btn.setChecked(s_fav)
                self.synth_favorite_btn.setText("★" if s_fav else "☆")
                self.synth_favorite_btn.blockSignals(False)
            if hasattr(self, "library_favorite_btn"):
                cur_entry = self.library_combo.currentData()
                l_fav = isinstance(cur_entry, dict) and self.is_library_entry_favorite(cur_entry)
                self.library_favorite_btn.blockSignals(True)
                self.library_favorite_btn.setChecked(l_fav)
                self.library_favorite_btn.setText("★" if l_fav else "☆")
                self.library_favorite_btn.blockSignals(False)

        def set_preset_favorite(self, fav_id: str, starred: bool) -> bool:
            clean_id = str(fav_id or "").strip()
            if starred:
                self.favorite_presets.add(clean_id)
            else:
                self.favorite_presets.discard(clean_id)
            self._persist_favorites_if_configured()
            self._populate_lut_synth_preset_combo()
            self._populate_library_combo()
            self._sync_favorite_buttons()
            return starred

        def toggle_favorite_current_synth_preset(self) -> bool:
            preset_key = str(self.lut_synth_preset_combo.currentData() or self.lut_synth_params.get("preset") or "")
            if not preset_key or preset_key not in LUT_SYNTH_PRESETS:
                return False
            fav_id = preset_favorite_id("synth", preset_key)
            next_state = fav_id not in self.favorite_presets
            self.set_preset_favorite(fav_id, next_state)
            self.status_label.setText(
                f"{'Starred ★' if next_state else 'Unstarred'} synth preset: {preset_key}"
            )
            return next_state

        def toggle_favorite_current_library_entry(self) -> bool:
            entry = self.library_combo.currentData()
            if not isinstance(entry, dict):
                self.status_label.setText("Select an external library item to star")
                return False
            fav_id = self._entry_favorite_id(entry)
            next_state = fav_id not in self.favorite_presets
            self.set_preset_favorite(fav_id, next_state)
            self.status_label.setText(
                f"{'Starred ★' if next_state else 'Unstarred'} external preset: {entry.get('name', '')}"
            )
            return next_state

        def set_preset_search_query(self, query: str) -> None:
            self.preset_search_query = str(query or "")
            if self.preset_search_edit.text() != self.preset_search_query:
                self.preset_search_edit.blockSignals(True)
                self.preset_search_edit.setText(self.preset_search_query)
                self.preset_search_edit.blockSignals(False)
            self._populate_lut_synth_preset_combo()
            self._populate_library_combo()

        def set_favorites_only(self, enabled: bool) -> None:
            self.favorites_only = bool(enabled)
            if self.favorites_only_btn.isChecked() != self.favorites_only:
                self.favorites_only_btn.blockSignals(True)
                self.favorites_only_btn.setChecked(self.favorites_only)
                self.favorites_only_btn.blockSignals(False)
            self._populate_lut_synth_preset_combo()
            self._populate_library_combo()

        def _populate_lut_synth_preset_combo(self) -> None:
            cur_data = self.lut_synth_preset_combo.currentData()
            active_key = str(cur_data or self.lut_synth_params.get("preset") or "")
            filtered = filter_synth_preset_names(
                list(LUT_SYNTH_PRESETS.keys()),
                search_text=self.preset_search_query,
                favorites=self.favorite_presets,
                favorites_only=self.favorites_only,
            )
            self.filtered_synth_presets = filtered
            self._updating_lut_synth = True
            self.lut_synth_preset_combo.blockSignals(True)
            try:
                self.lut_synth_preset_combo.clear()
                if not filtered:
                    self.lut_synth_preset_combo.addItem("(No matching synth presets)", None)
                else:
                    for key in filtered:
                        label = f"★ {key}" if self.is_synth_preset_favorite(key) else key
                        self.lut_synth_preset_combo.addItem(label, key)
                    idx = self.lut_synth_preset_combo.findData(active_key)
                    if idx >= 0:
                        self.lut_synth_preset_combo.setCurrentIndex(idx)
            finally:
                self.lut_synth_preset_combo.blockSignals(False)
                self._updating_lut_synth = False
            self._sync_favorite_buttons()

        def set_external_library_folder(self, folder: Path) -> list[dict[str, Any]]:
            entries = scan_external_look_library(folder)
            self.external_library_dir = Path(os.path.abspath(folder))
            self.external_library_entries = entries
            self._populate_library_combo()
            self.status_label.setText(
                f"Scanned library ({len(entries)} items): {self.external_library_dir.name}"
            )
            return entries

        def reload_external_library(self) -> list[dict[str, Any]]:
            if self.external_library_dir is None:
                self.status_label.setText("Choose an external library folder first")
                return []
            return self.set_external_library_folder(self.external_library_dir)

        def _populate_library_combo(self) -> None:
            cur_entry = self.library_combo.currentData()
            cur_path = str(cur_entry.get("path") or "") if isinstance(cur_entry, dict) else ""
            filtered = filter_external_preset_entries(
                self.external_library_entries,
                search_text=self.preset_search_query,
                favorites=self.favorite_presets,
                favorites_only=self.favorites_only,
            )
            self.filtered_library_entries = filtered
            self._updating_library = True
            self.library_combo.blockSignals(True)
            try:
                self.library_combo.clear()
                if not self.external_library_entries:
                    msg = "(No .cube / .cdl / Toybox .json files found)" if self.external_library_dir else "(No external library folder selected)"
                    self.library_combo.addItem(msg, None)
                    return
                if not filtered:
                    self.library_combo.addItem(
                        f"(No matching presets out of {len(self.external_library_entries)})",
                        None,
                    )
                    return
                is_filtered = bool(self.preset_search_query.strip()) or self.favorites_only
                hdr_count = (
                    f"{len(filtered)}/{len(self.external_library_entries)}"
                    if is_filtered
                    else str(len(self.external_library_entries))
                )
                self.library_combo.addItem(
                    f"(Select from {hdr_count} external grades/presets...)",
                    None,
                )
                restore_idx = 0
                for idx, entry in enumerate(filtered, start=1):
                    lbl = f"★ {entry['label']}" if self.is_library_entry_favorite(entry) else entry["label"]
                    self.library_combo.addItem(lbl, entry)
                    if cur_path and str(entry.get("path") or "") == cur_path:
                        restore_idx = idx
                if restore_idx > 0:
                    self.library_combo.setCurrentIndex(restore_idx)
            finally:
                self.library_combo.blockSignals(False)
                self._updating_library = False
                self._sync_favorite_buttons()

        def apply_external_library_entry(self, entry: dict[str, Any]) -> bool:
            kind = str(entry.get("kind") or "")
            fpath = Path(str(entry.get("path") or ""))
            if not fpath.is_file():
                self.status_label.setText(f"Library item missing: {fpath.name}")
                return False
            if kind == "cube":
                self._active_look()["lut_cube_path"] = str(fpath)
                self._record_history()
                self._reset_watch_baseline()
                self.status_label.setText(f"Applied library .cube LUT: {fpath.name}")
                self.refresh_preview()
                return True
            if kind == "cdl":
                xml_text = fpath.read_text(encoding="utf-8")
                self.import_cdl_text(xml_text)
                return True
            if kind == "json":
                loaded = load_look_json(fpath)
                if self.compare_mode == "slot_b":
                    self.look_b = loaded
                else:
                    self.look_a = loaded
                self._sync_controls_from_look()
                self._record_history()
                self._reset_watch_baseline()
                self.status_label.setText(f"Applied library Look JSON: {fpath.name}")
                self.refresh_preview()
                return True
            return False

        def _on_library_combo_changed(self, index: int) -> None:
            self._sync_favorite_buttons()
            if self._updating_library or index < 0:
                return
            entry = self.library_combo.itemData(index)
            if isinstance(entry, dict):
                try:
                    self.apply_external_library_entry(entry)
                except Exception as exc:
                    self.status_label.setText(f"Library apply failed: {exc}")

        def _on_apply_library_clicked(self) -> None:
            entry = self.library_combo.currentData()
            if not isinstance(entry, dict):
                self.status_label.setText("Select a .cube, .cdl, or .json item from the library dropdown")
                return
            try:
                self.apply_external_library_entry(entry)
            except Exception as exc:
                self.status_label.setText(f"Library apply failed: {exc}")

        def _on_browse_library(self) -> None:
            start_dir = str(self.external_library_dir or DEFAULT_SANDBOX_PACK_DIR)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose External LUT / Preset Library Folder (OUTSIDE Git repo)",
                start_dir,
            )
            if chosen:
                try:
                    self.set_external_library_folder(Path(chosen))
                except Exception as exc:
                    self.status_label.setText(f"Library folder rejected: {exc}")

        def export_sequence(
            self,
            out_dir: Path,
            *,
            frame_count: int | None = None,
            width: int | None = None,
            height: int | None = None,
            start_frame: int | None = None,
            fps: float = 24.0,
        ) -> dict[str, Any]:
            count = int(self.seq_frames_spin.value()) if frame_count is None else int(frame_count)
            f_start = self.frame_num if start_frame is None else int(start_frame)
            sel_w, sel_h = self.selected_export_resolution()
            sw = sel_w if width is None else int(width)
            sh = sel_h if height is None else int(height)
            res = export_toybox_sequence_outside_repo(
                out_dir,
                self.look_a,
                self.look_b,
                toybox_exe=self.toybox_exe,
                compare_mode=self.compare_mode,
                showcase_scene=self.showcase_scene,
                split_ratio=self.split_ratio,
                start_frame=f_start,
                frame_count=count,
                width=sw,
                height=sh,
                fps=fps,
                backend=self.backend_mode,
            )
            self.status_label.setText(
                f"Exported {res['frame_count']}-frame Resolve sequence ({sw}x{sh}) -> {res['output_dir']}"
            )
            return res

        def _on_export_sequence(self) -> None:
            DEFAULT_SANDBOX_PACK_DIR.mkdir(parents=True, exist_ok=True)
            chosen = QFileDialog.getExistingDirectory(
                self,
                "Choose Image Sequence Output Folder (OUTSIDE Git repo)",
                str(DEFAULT_SANDBOX_PACK_DIR),
            )
            if chosen:
                try:
                    chosen_path = Path(chosen)
                    if chosen_path.resolve() == DEFAULT_SANDBOX_PACK_DIR.resolve():
                        slug = re.sub(r"[^A-Za-z0-9_-]+", "_", str(self._active_look().get("look_name") or "my_look")).strip("_") or "my_look"
                        chosen_path = chosen_path / f"{slug}_sequence"
                    self.export_sequence(chosen_path)
                except Exception as exc:
                    self.status_label.setText(f"Sequence export rejected: {exc}")

        def push_to_live_host(self, *, port: int = 47820) -> dict[str, Any]:
            res = push_look_to_live_host_rpc(self._active_look(), port=port)
            if res.get("ok"):
                self.status_label.setText(f"Applied compatible Look fields to live host (127.0.0.1:{int(port)})")
            else:
                err = res.get("error")
                if isinstance(err, dict):
                    err_text = f"{err.get('message', err)} (code {err.get('code', '?')})"
                else:
                    err_text = str(err)
                self.status_label.setText(f"Live host not updated: {err_text}")
            return res

        def _on_push_rpc(self) -> None:
            self.push_to_live_host()

        def eventFilter(self, watched: Any, event: Any) -> bool:  # noqa: N802
            preview_scroll = getattr(self, "preview_scroll", None)
            preset_search = getattr(self, "preset_search_edit", None)
            if preview_scroll is not None and watched is preview_scroll.viewport() and event.type() == QEvent.Type.Resize:
                if self.zoom_mode == "Fit":
                    self._apply_preview_pixmap()
            elif preset_search is not None and watched is preset_search and event.type() == QEvent.Type.ShortcutOverride:
                mods = event.modifiers()
                if not (mods & (Qt.KeyboardModifier.ControlModifier | Qt.KeyboardModifier.AltModifier)):
                    event.accept()
                    return True
            return super().eventFilter(watched, event)

        def _display_pixmap(self) -> QPixmap | None:
            pm = self._last_pixmap
            if pm is None or pm.isNull():
                return None
            if not self.highlight_clip_overlay or not self._preview_bmp.is_file():
                return pm
            try:
                w, h, bgr = _decode_bmp_bytes_top_down_bgr24(self._preview_bmp.read_bytes())
                overlaid, _hi_n, _sh_n = apply_clipping_overlay_bgr24(bgr, w, h)
                qimg = QImage(bytes(overlaid), w, h, w * 3, QImage.Format.Format_BGR888).copy()
                over_pm = QPixmap.fromImage(qimg)
                return over_pm if not over_pm.isNull() else pm
            except Exception:
                return pm

        def _apply_preview_pixmap(self) -> None:
            pm = self._display_pixmap()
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

        def _update_scopes_from_preview(self) -> None:
            if not self._preview_bmp.is_file():
                return
            try:
                preview_bytes = self._preview_bmp.read_bytes()
                metrics = compute_bmp_scope_metrics(preview_bytes, bins=64)
            except Exception:
                return
            self.last_scope_metrics = metrics
            self.scopes_widget.set_metrics(metrics)

            delta_metrics: dict[str, Any] | None = None
            try:
                active = self._active_look()
                sprite_folder = str(active.get("sprite_folder_override") or "")
                lut_override = str(active.get("lut_cube_path") or "")
                classic_key = (
                    str(self.toybox_exe or ""),
                    self.showcase_scene,
                    int(self.frame_num),
                    640,
                    360,
                    self.backend_mode,
                    sprite_folder,
                )
                if self.compare_mode == "classic_original":
                    classic_bytes = preview_bytes
                    self._classic_bmp_cache = (classic_key, classic_bytes)
                elif self._classic_bmp_cache is not None and self._classic_bmp_cache[0] == classic_key:
                    classic_bytes = self._classic_bmp_cache[1]
                else:
                    classic_ref = Path(self._tmp_dir.name) / "classic_scope_ref.bmp"
                    render_toybox_bmp(
                        self.toybox_exe,
                        self.look_a,
                        self.look_b,
                        compare_mode="classic_original",
                        showcase_scene=self.showcase_scene,
                        split_ratio=0.5,
                        frame_num=self.frame_num,
                        width=640,
                        height=360,
                        backend=self.backend_mode,
                        sprite_folder=sprite_folder,
                        out_bmp=classic_ref,
                    )
                    classic_bytes = classic_ref.read_bytes()
                    self._classic_bmp_cache = (classic_key, classic_bytes)

                hd2d_look = self.look_b if self.compare_mode == "slot_b" else self.look_a
                hd2d_mode = "slot_b" if self.compare_mode == "slot_b" else "slot_a"
                hd2d_key = (
                    json.dumps(_native_cli_look_payload(hd2d_look), sort_keys=True),
                    str(self.toybox_exe or ""),
                    self.showcase_scene,
                    int(self.frame_num),
                    640,
                    360,
                    self.backend_mode,
                    lut_override,
                    sprite_folder,
                )
                if self.compare_mode in ("slot_a", "slot_b"):
                    hd2d_bytes = preview_bytes
                    self._hd2d_bmp_cache = (hd2d_key, hd2d_bytes)
                elif self._hd2d_bmp_cache is not None and self._hd2d_bmp_cache[0] == hd2d_key:
                    hd2d_bytes = self._hd2d_bmp_cache[1]
                else:
                    hd2d_ref = Path(self._tmp_dir.name) / "hd2d_scope_ref.bmp"
                    render_toybox_bmp(
                        self.toybox_exe,
                        self.look_a,
                        self.look_b,
                        compare_mode=hd2d_mode,
                        showcase_scene=self.showcase_scene,
                        split_ratio=0.5,
                        frame_num=self.frame_num,
                        width=640,
                        height=360,
                        backend=self.backend_mode,
                        lut_override=lut_override,
                        sprite_folder=sprite_folder,
                        out_bmp=hd2d_ref,
                    )
                    hd2d_bytes = hd2d_ref.read_bytes()
                    self._hd2d_bmp_cache = (hd2d_key, hd2d_bytes)

                delta_metrics = compute_classic_vs_hd2d_delta_metrics(classic_bytes, hd2d_bytes)
            except Exception:
                delta_metrics = None
            self.last_delta_metrics = delta_metrics
            self.scopes_widget.set_delta_metrics(delta_metrics)

        def refresh_preview(self) -> dict[str, Any]:
            if self._debounce_timer.isActive():
                self._debounce_timer.stop()
            bursts = list(self.pending_bursts)
            self.pending_bursts.clear()
            active = self._active_look()
            want_scopes = bool(self.scopes_chk.isChecked())
            self._render_in_flight = True
            stats: dict[str, Any] | None = None
            try:
                worker = self._get_worker_client()
                if worker is not None:
                    try:
                        stats = worker.render(
                            self.look_a,
                            self.look_b,
                            compare_mode=self.compare_mode,
                            showcase_scene=self.showcase_scene,
                            split_ratio=self.split_ratio,
                            frame_num=self.frame_num,
                            width=640,
                            height=360,
                            backend=self.backend_mode,
                            bursts=bursts,
                            lut_override=str(active.get("lut_cube_path") or ""),
                            sprite_folder=str(active.get("sprite_folder_override") or ""),
                            stage=self.stage,
                            chr_rom=self.chr_rom_path,
                            sprite_pack=self.sprite_pack_path,
                            live_scene_snapshot=self.live_snapshot_path,
                            out_bmp=self._preview_bmp,
                            include_scopes=want_scopes,
                            include_delta=want_scopes,
                        )
                    except _WorkerUnsupportedError:
                        stats = None
                if stats is None:
                    stats = render_toybox_bmp(
                        self.toybox_exe,
                        self.look_a,
                        self.look_b,
                        compare_mode=self.compare_mode,
                        showcase_scene=self.showcase_scene,
                        split_ratio=self.split_ratio,
                        frame_num=self.frame_num,
                        width=640,
                        height=360,
                        backend=self.backend_mode,
                        bursts=bursts,
                        lut_override=str(active.get("lut_cube_path") or ""),
                        sprite_folder=str(active.get("sprite_folder_override") or ""),
                        stage=self.stage,
                        chr_rom=self.chr_rom_path,
                        sprite_pack=self.sprite_pack_path,
                        live_scene_snapshot=self.live_snapshot_path,
                        out_bmp=self._preview_bmp,
                    )
            except Exception as exc:
                self._render_in_flight = False
                self._update_backend_badge(None, error_text=str(exc))
                self.status_label.setText(f"Render error ({self.backend_mode}): {exc}")
                return {"ok": False, "error": str(exc), "active_backend": self.active_backend}

            self.active_backend = str(stats.get("active_backend") or "cpu")
            self.last_render_stats = dict(stats)
            self._update_backend_badge(stats)
            self._update_timing_hud(stats)
            if hasattr(self, "texture_source_label"):
                tex_src = str(stats.get("texture_source") or "synthetic_fallback")
                sp_cnt = int(stats.get("pack_sprite_count", 0) or 0)
                chr_cnt = int(stats.get("chr_tile_count", 0) or 0)
                live_tag = " | LIVE" if stats.get("live_snapshot_active") else ""
                self.texture_source_label.setText(
                    f"{tex_src} ({sp_cnt} sprites, {chr_cnt} CHR tiles) | Stage {self.stage}{live_tag}"
                )

            img = QImage(str(self._preview_bmp))
            pm = QPixmap.fromImage(img) if not img.isNull() else QPixmap()
            if not pm.isNull():
                self._last_pixmap = pm
                self._apply_preview_pixmap()
            if want_scopes:
                worker_scopes = stats.get("scope_metrics")
                if isinstance(worker_scopes, dict):
                    self.last_scope_metrics = worker_scopes
                    self.scopes_widget.set_metrics(worker_scopes)
                    worker_delta = stats.get("delta_metrics")
                    self.last_delta_metrics = worker_delta if isinstance(worker_delta, dict) else None
                    self.scopes_widget.set_delta_metrics(self.last_delta_metrics)
                else:
                    self._update_scopes_from_preview()
            self._refresh_snapshot_delta_if_ready()
            self._render_in_flight = False
            return stats

        def closeEvent(self, event: Any) -> None:  # noqa: N802
            self._anim_timer.stop()
            self._watch_timer.stop()
            self._debounce_timer.stop()
            if self._worker_client is not None:
                self._worker_client.close()
                self._worker_client = None
            if self._shortcuts_dialog is not None:
                self._shortcuts_dialog.close()
                self._shortcuts_dialog = None
            self._tmp_dir.cleanup()
            super().closeEvent(event)

    win = Hd2dLookDevToyboxWindow(
        build_dir,
        parent_widget,
        seed_look_a=initial_look_a,
        favorites_path=favorites_path,
    )
    win.show()
    return win


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=None)
    parser.add_argument("--scene", type=str, default="dribble", choices=SHOWCASE_SCENES)
    parser.add_argument("--camera-view", type=str, default=None, choices=CAMERA_VIEWS)
    parser.add_argument("--stage", type=int, default=1)
    parser.add_argument("--chr-rom", type=str, default="")
    parser.add_argument("--sprite-pack", type=str, default="")
    parser.add_argument("--live-scene-snapshot", type=str, default="")
    parser.add_argument("--headless-smoke", action="store_true")
    args = parser.parse_args(argv)

    if args.headless_smoke:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

    from PySide6.QtWidgets import QApplication  # type: ignore[import-not-found]

    app = QApplication.instance() or QApplication(sys.argv[:1])
    win = launch_toybox_ui(build_dir=args.build_dir)
    if args.chr_rom:
        win.chr_rom_path = str(args.chr_rom)
    if args.sprite_pack:
        win.sprite_pack_path = str(args.sprite_pack)
    if args.stage and int(args.stage) != 1:
        win.stage = max(1, min(34, int(args.stage)))
        win.stage_spin.blockSignals(True)
        win.stage_spin.setValue(win.stage)
        win.stage_spin.blockSignals(False)
    if args.live_scene_snapshot:
        win.load_live_scene_snapshot_path(args.live_scene_snapshot)
    if args.scene and args.scene != "dribble":
        win.set_showcase_scene(args.scene)
    if args.camera_view:
        win.set_camera_view(args.camera_view)
    if args.headless_smoke:
        stats = win.refresh_preview()
        win.close()
        print(json.dumps({"ok": bool(stats.get("ok")), "stats": stats}))
        return 0 if stats.get("ok") else 1
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
