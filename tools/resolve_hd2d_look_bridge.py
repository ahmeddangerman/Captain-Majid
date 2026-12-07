#!/usr/bin/env python3
"""DaVinci Resolve CDL <-> engine ``hd2d_look_bundle`` bridge (stdlib only).

Converts Resolve/ASC CDL grades (slope/offset/power/saturation, plus optional
DoF/bloom/vignette/atmosphere/camera/sprite-rim hints) into an engine-validated
``hd2d_look_bundle`` object for Creator Studio / ``boss_events.json``, and
converts any engine bundle or named preset back into a CDL + Look-Dev JSON for
round-trip editing on the ``CT2_Original_LookDev_1080p`` Resolve timeline.

Engine parity (mirrored from engine sources, read-only):
  * ranges/defaults: ``engine/include/captain/presentation_ecs.hpp``
  * presets: ``make_hd2d_camera_preset`` / ``make_hd2d_look_bundle_preset`` in
    ``engine/src/presentation_ecs.cpp``
  * field schema + error strings: ``parse_scene_hd2d_look_bundle`` and the
    ``parse_*_object`` helpers in ``engine/include/captain/boss_moment_bindings.hpp``

The validator is a Python mirror for authoring; the C++ loader remains the
authority. ``env_lighting`` and ``camera_track`` are passed through after a
structural type check only (the engine performs their full validation).

CDL mapping (documented, invertible for engine-representable looks):
  * ``color_grade.contrast``   = mean(slope)   (contrast about pivot 0.5)
  * ``color_grade.shadow_tint_c`` = 1 - (0.5*(1-contrast) - offset_c) / 0.1
  * ``color_grade.saturation`` = CDL saturation
  * ``power`` must be 1.0 (the engine has no gamma stage); non-unit power and
    per-channel slope spread are reported as lossy warnings (errors with
    ``--strict``).
  * the engine cannot lift shadows/brightness: an offset brighter than
    ``0.5*(1-slope)`` (e.g. pure gain with zero offset) maps to a shadow tint
    above 1.0 and is rejected unless ``--clamp`` is given (clamps are reported).

Generated files are never written inside the Git checkout unless the target is
under the system temporary directory; writes are all-or-nothing.

Exit codes: 0 success, 1 invalid look data, 2 usage/output refusal.
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import sys
import tempfile
from typing import Any, Dict, Iterable, List, Mapping, Optional, Sequence, Tuple
import xml.etree.ElementTree as ET

REPO_ROOT = Path(__file__).resolve().parent.parent

BUNDLE_CONTEXT = "boss_events.json hd2d_look_bundle"
LOOKDEV_SCHEMA = "captain-majid.resolve-lookdev"
LOOKDEV_SCHEMA_VERSION = 1
LOOKDEV_TIMELINE = "CT2_Original_LookDev_1080p"
LOOKDEV_RESOLUTION = (1920, 1080)
LOOKDEV_FPS = 60
CONTRAST_PIVOT = 0.5
SHADOW_LIFT_SCALE = 0.1
MAX_MORPH_FRAMES = 300
MAX_BUNDLE_NAME_BYTES = 47
MAX_INPUT_BYTES = 1 << 20
DEFAULT_IMPORT_NAME = "resolve_custom_look"
LOSSY_TOLERANCE = 1e-4
FLOAT_SNAP = 1e-9

# (field, min, max, default) in the engine's declared field order.
FieldSpec = Tuple[str, float, float, float]
CAMERA_FIELDS: Tuple[FieldSpec, ...] = (
    ("pitch_tilt_deg", 0.0, 45.0, 0.0),
    ("fov_deg", 20.0, 75.0, 45.0),
    ("camera_height", 60.0, 400.0, 180.0),
    ("dof_focal_distance", 50.0, 500.0, 180.0),
    ("dof_strength", 0.0, 1.0, 0.0),
    ("horizon_fog_density", 0.0, 1.0, 0.0),
    ("ground_shadow_strength", 0.0, 1.0, 0.0),
    ("shadow_softness", 0.0, 1.0, 0.0),
    ("ambient_contrast", 0.5, 1.5, 1.0),
)
SPRITE_RIM_FIELDS: Tuple[FieldSpec, ...] = (
    ("intensity", 0.0, 1.0, 0.0),
    ("thickness_px", 0.5, 4.0, 1.5),
    ("r", 0.0, 1.0, 1.0),
    ("g", 0.0, 1.0, 0.92),
    ("b", 0.0, 1.0, 0.72),
    ("angle_deg", 0.0, 360.0, 45.0),
)
DOF_BLOOM_FIELDS: Tuple[FieldSpec, ...] = (
    ("focal_y", 0.15, 0.85, 0.50),
    ("focal_band", 0.10, 1.00, 1.00),
    ("bloom_threshold", 0.35, 1.00, 0.78),
    ("bloom_knee", 0.00, 0.50, 0.15),
)
COLOR_GRADE_FIELDS: Tuple[FieldSpec, ...] = (
    ("vignette_strength", 0.0, 0.75, 0.0),
    ("shadow_tint_r", 0.0, 1.0, 1.0),
    ("shadow_tint_g", 0.0, 1.0, 1.0),
    ("shadow_tint_b", 0.0, 1.0, 1.0),
    ("saturation", 0.0, 2.0, 1.0),
    ("contrast", 0.5, 1.5, 1.0),
)
ATMOSPHERE_FIELDS: Tuple[FieldSpec, ...] = (
    ("sky_horizon_mix", 0.0, 1.0, 0.0),
    ("sun_shaft_intensity", 0.0, 1.0, 0.0),
    ("sun_azimuth_deg", 0.0, 360.0, 45.0),
    ("weather_sheen", 0.0, 1.0, 0.0),
)
SECTION_FIELDS: Dict[str, Tuple[FieldSpec, ...]] = {
    "hd2d_camera": CAMERA_FIELDS,
    "dof_bloom": DOF_BLOOM_FIELDS,
    "color_grade": COLOR_GRADE_FIELDS,
    "atmosphere": ATMOSPHERE_FIELDS,
    "sprite_rim": SPRITE_RIM_FIELDS,
}
# Output order matches the engine's append_hd2d_look_bundle_json.
SECTION_ORDER = ("hd2d_camera", "dof_bloom", "color_grade", "atmosphere", "sprite_rim")
SECTION_MISSING_FIELD_LABEL = {
    "sprite_rim": "rim field",
    "dof_bloom": "dof_bloom field",
    "color_grade": "color_grade field",
    "atmosphere": "atmosphere field",
}
BUNDLE_KEYS = (
    "name", "preset", "morph_frames", "hd2d_camera_preset", "hd2d_camera", "dof_bloom",
    "color_grade", "atmosphere", "sprite_rim", "camera_track", "env_lighting", "ambient_rig",
)
AMBIENT_RIG_PRESETS = ("daylight", "floodlight_night", "sunset_amber", "overcast_fog")

CAMERA_PRESETS: Dict[str, Tuple[float, ...]] = {
    "classic_flat": tuple(f[3] for f in CAMERA_FIELDS),
    "hd2d_diorama": (28.0, 38.0, 220.0, 185.0, 0.72, 0.25, 0.45, 0.35, 1.08),
    "hd2d_broadcast": (18.0, 45.0, 260.0, 220.0, 0.35, 0.30, 0.35, 0.25, 1.04),
    "hd2d_duel_closeup": (34.0, 32.0, 145.0, 150.0, 0.85, 0.18, 0.65, 0.50, 1.15),
    "hd2d_night_rain": (24.0, 40.0, 210.0, 190.0, 0.58, 0.78, 0.60, 0.60, 1.12),
}
CAMERA_PRESET_ORDER = ("classic_flat", "hd2d_diorama", "hd2d_broadcast", "hd2d_duel_closeup", "hd2d_night_rain")

LOOK_BUNDLE_PRESETS: Dict[str, Dict[str, Tuple[float, ...]]] = {
    "classic_flat": {},
    "tsubasa_hd2d_noon": {
        "hd2d_camera": (28.0, 38.0, 220.0, 185.0, 0.58, 0.22, 0.55, 0.42, 1.12),
        "sprite_rim": (0.55, 2.0, 1.0, 0.94, 0.72, 40.0),
        "dof_bloom": (0.48, 0.34, 0.72, 0.20),
        "color_grade": (0.14, 0.92, 0.98, 1.0, 1.14, 1.08),
        "atmosphere": (0.46, 0.58, 38.0, 0.08),
    },
    "tsubasa_hd2d_night_floodlight": {
        "hd2d_camera": (26.0, 40.0, 215.0, 190.0, 0.64, 0.48, 0.68, 0.68, 1.22),
        "sprite_rim": (0.82, 2.5, 0.80, 0.92, 1.0, 125.0),
        "dof_bloom": (0.50, 0.26, 0.52, 0.34),
        "color_grade": (0.44, 0.70, 0.82, 1.0, 1.18, 1.18),
        "atmosphere": (0.32, 0.82, 132.0, 0.28),
    },
    "tsubasa_hd2d_rain_derby": {
        "hd2d_camera": (24.0, 40.0, 210.0, 190.0, 0.60, 0.78, 0.60, 0.74, 1.16),
        "sprite_rim": (0.68, 2.25, 0.66, 0.84, 1.0, 155.0),
        "dof_bloom": (0.46, 0.28, 0.58, 0.30),
        "color_grade": (0.38, 0.64, 0.78, 0.98, 0.88, 1.15),
        "atmosphere": (0.68, 0.36, 158.0, 0.82),
    },
}
LOOK_BUNDLE_PRESET_ORDER = (
    "classic_flat", "tsubasa_hd2d_noon", "tsubasa_hd2d_night_floodlight", "tsubasa_hd2d_rain_derby",
)
LOOK_BUNDLE_CAMERA_PRESET = {
    "classic_flat": "classic_flat",
    "tsubasa_hd2d_noon": "hd2d_diorama",
    "tsubasa_hd2d_night_floodlight": "hd2d_diorama",
    "tsubasa_hd2d_rain_derby": "hd2d_night_rain",
}


class LookBundleError(ValueError):
    """Engine-equivalent validation failure (first error, fail-fast like the C++ loader)."""


class ResolveImportError(ValueError):
    """Invalid or out-of-range Resolve CDL / hint input."""


class OutputLocationError(ValueError):
    """Refused output destination (repo-internal non-temp path or existing file)."""


# --------------------------------------------------------------------------- utils

def _is_number(value: Any) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _r4(value: float) -> float:
    out = round(float(value), 4)
    return 0.0 if out == 0.0 else out


def _r6(value: float) -> float:
    out = round(float(value), 6)
    return 0.0 if out == 0.0 else out


def _wrap_degrees(value: float) -> float:
    """Mirror std::fmod(v, 360) + negative wrap used by the engine sanitizers."""
    out = math.fmod(value, 360.0)
    if out < 0.0:
        out += 360.0
    return out


def strict_json_loads(text: str) -> Any:
    """Parse JSON rejecting duplicate keys and NaN/Infinity (engine parser parity)."""

    def pairs(items: Iterable[Tuple[str, Any]]) -> Dict[str, Any]:
        result: Dict[str, Any] = {}
        for key, value in items:
            if key in result:
                raise ValueError(f"Duplicate JSON key: {key}")
            result[key] = value
        return result

    def reject_constant(name: str) -> Any:
        raise ValueError(f"Non-finite JSON number: {name}")

    def finite_float(raw: str) -> float:
        value = float(raw)
        if not math.isfinite(value):
            raise ValueError(f"Non-finite JSON number: {raw}")
        return value

    return json.loads(text, object_pairs_hook=pairs, parse_constant=reject_constant, parse_float=finite_float)


def read_text_file(path: Path) -> str:
    data = Path(path).read_bytes()
    if len(data) > MAX_INPUT_BYTES:
        raise ResolveImportError(f"Input file too large (> {MAX_INPUT_BYTES} bytes): {path}")
    try:
        return data.decode("utf-8-sig", errors="strict")
    except UnicodeDecodeError as exc:
        raise ResolveImportError(f"Input file is not valid UTF-8: {path}: {exc}") from exc


def _defaults(fields: Sequence[FieldSpec]) -> Dict[str, float]:
    return {name: float(default) for name, _lo, _hi, default in fields}


def _from_tuple(fields: Sequence[FieldSpec], values: Sequence[float]) -> Dict[str, float]:
    return {spec[0]: float(v) for spec, v in zip(fields, values)}


def camera_preset_values(name: str) -> Dict[str, float]:
    if name not in CAMERA_PRESETS:
        raise LookBundleError(f"unknown hd2d_camera preset: {name}")
    return _from_tuple(CAMERA_FIELDS, CAMERA_PRESETS[name])


def look_bundle_preset_sections(name: str) -> Dict[str, Dict[str, float]]:
    """Return all five sections of a named built-in bundle preset (defaults where unset)."""
    if name not in LOOK_BUNDLE_PRESETS:
        raise LookBundleError(f"unknown hd2d_look_bundle preset: {name}")
    raw = LOOK_BUNDLE_PRESETS[name]
    out: Dict[str, Dict[str, float]] = {}
    for section in SECTION_ORDER:
        fields = SECTION_FIELDS[section]
        out[section] = _from_tuple(fields, raw[section]) if section in raw else _defaults(fields)
    return out


# ---------------------------------------------------------- engine-mirror helpers

def sanitize_section(section: str, values: Mapping[str, float]) -> Dict[str, float]:
    """Mirror sanitize_render_* clamp-to-range (non-finite -> default, angle wrap)."""
    out: Dict[str, float] = {}
    for name, lo, hi, default in SECTION_FIELDS[section]:
        v = values.get(name, default)
        if not _is_number(v) or not math.isfinite(float(v)):
            out[name] = float(default)
            continue
        v = float(v)
        if (section, name) in (("sprite_rim", "angle_deg"), ("atmosphere", "sun_azimuth_deg")):
            out[name] = _wrap_degrees(v)
        else:
            out[name] = lo if v < lo else (hi if v > hi else v)
    return out


def is_section_active(section: str, values: Mapping[str, float]) -> bool:
    eps = 0.0001
    if section == "hd2d_camera":
        return (values["pitch_tilt_deg"] > eps or values["dof_strength"] > eps or
                values["horizon_fog_density"] > eps or values["ground_shadow_strength"] > eps or
                values["shadow_softness"] > eps or abs(values["ambient_contrast"] - 1.0) > eps)
    if section == "sprite_rim":
        return values["intensity"] > eps
    if section == "atmosphere":
        return (values["sky_horizon_mix"] > eps or values["sun_shaft_intensity"] > eps or
                values["weather_sheen"] > eps)
    if section == "color_grade":
        return values["vignette_strength"] > eps or any(
            abs(values[n] - d) > eps for n, _lo, _hi, d in COLOR_GRADE_FIELDS if n != "vignette_strength")
    return any(abs(values[n] - d) > eps for n, _lo, _hi, d in SECTION_FIELDS[section])


def infer_camera_preset(camera: Mapping[str, float]) -> Optional[str]:
    """Mirror infer_hd2d_camera_preset (tolerance 1e-4); None means 'custom'."""
    clean = sanitize_section("hd2d_camera", camera)
    if not is_section_active("hd2d_camera", clean):
        return "classic_flat"
    for name in CAMERA_PRESET_ORDER[1:]:
        preset = camera_preset_values(name)
        if all(abs(clean[k] - preset[k]) < 1e-4 for k in preset):
            return name
    return None


def infer_look_bundle_preset(sections: Mapping[str, Mapping[str, float]]) -> Optional[str]:
    """Mirror infer_hd2d_look_bundle_preset (tolerance 1e-3); None means custom look."""
    clean = {s: sanitize_section(s, sections.get(s, _defaults(SECTION_FIELDS[s]))) for s in SECTION_ORDER}
    if not any(is_section_active(s, clean[s]) for s in SECTION_ORDER):
        return "classic_flat"
    for name in LOOK_BUNDLE_PRESET_ORDER[1:]:
        preset = look_bundle_preset_sections(name)
        if all(abs(clean[s][k] - preset[s][k]) < 1e-3 for s in SECTION_ORDER for k in preset[s]):
            return name
    return None


def _parse_morph_u16(value: Any, context: str, field_name: str) -> int:
    if not _is_int(value) or value < 0:
        raise LookBundleError(f"{context} {field_name} must be integer in 0..300")
    if value > MAX_MORPH_FRAMES:
        raise LookBundleError(f"{context} {field_name} out of range (0..300)")
    return int(value)


def _read_float_opt(obj: Mapping[str, Any], key: str, lo: float, hi: float, dst: Dict[str, float],
                    context: str) -> None:
    if key not in obj:
        return
    v = obj[key]
    if not _is_number(v) or not math.isfinite(float(v)) or float(v) < lo or float(v) > hi:
        raise LookBundleError(f"{context} invalid number for '{key}'")
    dst[key] = float(v)


def _parse_camera_object(val: Any, base: Optional[Mapping[str, float]]) -> Tuple[Dict[str, float], int, bool, bool]:
    """Mirror parse_hd2d_camera_object inside a bundle. Returns (cam, mf, has_mf, has_nested_preset)."""
    ctx = BUNDLE_CONTEXT
    if not isinstance(val, dict):
        raise LookBundleError(f"{ctx} hd2d_camera must be an object")
    any_field = False
    allowed = {f[0] for f in CAMERA_FIELDS} | {"active", "preset"}
    for key in val:
        if key == "morph_frames":
            continue
        if key not in allowed:
            raise LookBundleError(f"Unknown field in {ctx} hd2d_camera: {key}")
        any_field = True
    if not any_field:
        raise LookBundleError(f"{ctx} hd2d_camera requires at least one camera field")
    mf, has_mf = 0, False
    if "morph_frames" in val:
        mf = _parse_morph_u16(val["morph_frames"], f"{ctx} hd2d_camera", "morph_frames")
        has_mf = True
    cam = dict(base) if base is not None else _defaults(CAMERA_FIELDS)
    has_nested_preset = False
    if "preset" in val:
        pr = val["preset"]
        if not isinstance(pr, str):
            raise LookBundleError(f"{ctx} hd2d_camera preset must be a string")
        if pr not in CAMERA_PRESETS:
            raise LookBundleError(f"{ctx} unknown hd2d_camera preset: {pr}")
        cam = camera_preset_values(pr)
        has_nested_preset = True
    active_flag = None
    if "active" in val:
        if not isinstance(val["active"], bool):
            raise LookBundleError(f"{ctx} hd2d_camera active must be a boolean")
        active_flag = val["active"]
    for name, lo, hi, _d in CAMERA_FIELDS:
        _read_float_opt(val, name, lo, hi, cam, ctx)
    if active_flag is False:
        cam.update(pitch_tilt_deg=0.0, dof_strength=0.0, horizon_fog_density=0.0,
                   ground_shadow_strength=0.0, shadow_softness=0.0, ambient_contrast=1.0)
    return cam, mf, has_mf, has_nested_preset


def _parse_simple_section(section: str, val: Any) -> Tuple[Dict[str, float], int, bool]:
    """Mirror parse_{sprite_rim,dof_bloom,color_grade,atmosphere}_object (start from engine defaults)."""
    ctx = BUNDLE_CONTEXT
    fields = SECTION_FIELDS[section]
    if not isinstance(val, dict):
        raise LookBundleError(f"{ctx} {section} must be an object")
    allowed = {f[0] for f in fields} | {"active", "morph_frames"}
    if section == "color_grade":
        allowed.add("shadow_tint_rgb")
    if not val:
        raise LookBundleError(f"{ctx} {section} requires at least one {SECTION_MISSING_FIELD_LABEL[section]}")
    for key in val:
        if key not in allowed:
            raise LookBundleError(f"Unknown field in {ctx} {section}: {key}")
    active_flag = None
    if "active" in val:
        if not isinstance(val["active"], bool):
            raise LookBundleError(f"{ctx} {section} active must be a boolean")
        active_flag = val["active"]
    mf, has_mf = 0, False
    if "morph_frames" in val:
        mf = _parse_morph_u16(val["morph_frames"], ctx, f"{section}.morph_frames")
        has_mf = True
    out = _defaults(fields)
    for name, lo, hi, _d in fields:
        _read_float_opt(val, name, lo, hi, out, ctx)
    if section == "color_grade" and "shadow_tint_rgb" in val:
        rgb = val["shadow_tint_rgb"]
        if not isinstance(rgb, list) or len(rgb) != 3:
            raise LookBundleError(f"{ctx} color_grade.shadow_tint_rgb must be a 3-number array")
        arr = []
        for el in rgb:
            if not _is_number(el) or not math.isfinite(float(el)) or float(el) < 0.0 or float(el) > 1.0:
                raise LookBundleError(f"{ctx} color_grade.shadow_tint_rgb values must be in 0..1")
            arr.append(float(el))
        for idx, ch in enumerate("rgb"):
            key = f"shadow_tint_{ch}"
            if key in val and abs(out[key] - arr[idx]) > 0.001:
                raise LookBundleError(f"{ctx} color_grade conflicting shadow_tint_rgb and scalar shadow_tint_*")
        out["shadow_tint_r"], out["shadow_tint_g"], out["shadow_tint_b"] = arr
    if active_flag is False:
        if section == "sprite_rim":
            out["intensity"] = 0.0
        else:
            out = _defaults(fields)
    return sanitize_section(section, out), mf, has_mf


def _check_bundle_name(value: Any) -> str:
    if (not isinstance(value, str) or not value or len(value.encode("utf-8")) > MAX_BUNDLE_NAME_BYTES or
            any(ord(c) < 0x20 for c in value)):
        raise LookBundleError(f"{BUNDLE_CONTEXT}.name must be printable string (1..47 chars)")
    return value


def resolve_look_bundle(obj: Any) -> Dict[str, Any]:
    """Validate an ``hd2d_look_bundle`` object exactly like the C++ loader and resolve it.

    Returns ``{"name", "camera_preset", "morph_frames", "sections", "passthrough",
    "warnings", "builtin_seed"}``. Raises LookBundleError with the engine's message.
    """
    ctx = BUNDLE_CONTEXT
    if not isinstance(obj, dict) or not obj:
        raise LookBundleError(f"{ctx} must be a non-empty object")
    for key in obj:
        if key not in BUNDLE_KEYS:
            raise LookBundleError(f"Unknown field in {ctx}: {key}")
    warnings: List[str] = []
    morph_frames = 0
    if obj.get("morph_frames") is not None:
        mf = obj["morph_frames"]
        if not _is_int(mf) or mf < 0 or mf > MAX_MORPH_FRAMES:
            raise LookBundleError(f"{ctx} morph_frames must be integer in 0..300")
        morph_frames = int(mf)

    def merge_mf(mf: int, has: bool, message: str) -> None:
        nonlocal morph_frames
        if has and mf > 0:
            if morph_frames > 0 and morph_frames != mf:
                raise LookBundleError(message)
            morph_frames = mf

    name: Optional[str] = None
    name_builtin: Optional[str] = None
    if "name" in obj:
        name = _check_bundle_name(obj["name"])
        if name in LOOK_BUNDLE_PRESETS:
            name_builtin = name

    preset_bundle: Optional[str] = None
    preset_camera: Optional[str] = None
    label_name: Optional[str] = name
    if obj.get("preset") is not None:
        p = obj["preset"]
        if not isinstance(p, str):
            raise LookBundleError(f"{ctx}.preset must be a string")
        if p in LOOK_BUNDLE_PRESETS:
            preset_bundle = p
            if p == "classic_flat":
                preset_camera = "classic_flat"
        elif p in CAMERA_PRESETS:
            preset_camera = p
        else:
            raise LookBundleError(f"{ctx} unknown preset: {p}")
        if name_builtin is not None and preset_bundle is not None and name_builtin != preset_bundle:
            raise LookBundleError("boss_events.json conflicting hd2d_look_bundle.name and hd2d_look_bundle.preset")
        if name_builtin is not None and preset_bundle is None and preset_camera is not None:
            raise LookBundleError("boss_events.json conflicting hd2d_look_bundle.name and camera preset")
        if name is None:
            label_name = p

    builtin = preset_bundle or name_builtin
    seeded = look_bundle_preset_sections(builtin) if builtin else None

    cam: Optional[Dict[str, float]] = None
    cam_label: Optional[str] = None
    has_label = False
    if seeded is not None:
        cam = dict(seeded["hd2d_camera"])
        cam_label, has_label = infer_camera_preset(cam) or "custom", True
    elif preset_camera is not None:
        cam = camera_preset_values(preset_camera)
        cam_label, has_label = preset_camera, True

    if obj.get("hd2d_camera_preset") is not None:
        bp = obj["hd2d_camera_preset"]
        if not isinstance(bp, str):
            raise LookBundleError(f"{ctx}.hd2d_camera_preset must be a string")
        if bp == "custom":
            cam_label, has_label = "custom", True
        elif bp in CAMERA_PRESETS:
            cam = camera_preset_values(bp)
            cam_label, has_label = bp, True
        else:
            raise LookBundleError(f"{ctx} unknown hd2d_camera_preset: {bp}")

    if obj.get("hd2d_camera") is not None:
        cam, mf, has_mf, nested = _parse_camera_object(obj["hd2d_camera"], cam)
        merge_mf(mf, has_mf, "boss_events.json conflicting morph_frames with hd2d_look_bundle")
        if nested:
            cam_label, has_label = infer_camera_preset(cam) or "custom", True

    if cam is None:
        cam = _defaults(CAMERA_FIELDS)
    cam = sanitize_section("hd2d_camera", cam)
    if not has_label:
        cam_label = infer_camera_preset(cam) or "custom"

    sections: Dict[str, Dict[str, float]] = {"hd2d_camera": cam}
    for section in ("sprite_rim", "dof_bloom", "color_grade", "atmosphere"):
        raw = obj.get(section)
        if raw is not None:
            values, mf, has_mf = _parse_simple_section(section, raw)
            merge_mf(mf, has_mf, f"boss_events.json conflicting morph_frames in hd2d_look_bundle.{section}")
            if seeded is not None and isinstance(raw, dict):
                given = {f[0] for f in SECTION_FIELDS[section]} & set(raw)
                if section == "color_grade" and "shadow_tint_rgb" in raw:
                    given |= {"shadow_tint_r", "shadow_tint_g", "shadow_tint_b"}
                reset = [f[0] for f in SECTION_FIELDS[section]
                         if f[0] not in given and abs(seeded[section][f[0]] - f[3]) > 1e-6]
                if reset and raw.get("active") is not False:
                    warnings.append(
                        f"{section}: partial override of built-in '{builtin}' resets unspecified field(s) "
                        f"{', '.join(reset)} to engine defaults, not preset values")
            sections[section] = values
        elif seeded is not None:
            sections[section] = dict(seeded[section])
        else:
            sections[section] = _defaults(SECTION_FIELDS[section])

    passthrough: Dict[str, Any] = {}
    if obj.get("ambient_rig") is not None:
        rig = obj["ambient_rig"]
        if not isinstance(rig, str) or rig not in AMBIENT_RIG_PRESETS:
            raise LookBundleError(f"{ctx} invalid ambient_rig preset")
        passthrough["ambient_rig"] = rig
    for key in ("env_lighting", "camera_track"):
        if obj.get(key) is not None:
            if not isinstance(obj[key], dict):
                raise LookBundleError(f"{ctx}.{key} must be an object")
            passthrough[key] = obj[key]
            warnings.append(f"{key}: structural check only; full validation is performed by the engine loader")

    return {
        "name": label_name,
        "camera_preset": cam_label,
        "morph_frames": morph_frames,
        "sections": {s: sections[s] for s in SECTION_ORDER},
        "passthrough": passthrough,
        "warnings": warnings,
        "builtin_seed": builtin,
    }


def canonical_bundle(resolved: Mapping[str, Any], *, name: Optional[str] = None) -> Dict[str, Any]:
    """Emit a fully explicit bundle (every field, 4-decimal floats) the engine re-reads identically."""
    eff_name = name or resolved.get("name") or infer_look_bundle_preset(resolved["sections"]) or "custom_look"
    _check_bundle_name(eff_name)
    out: Dict[str, Any] = {"name": eff_name, "hd2d_camera_preset": resolved["camera_preset"]}
    if resolved.get("morph_frames"):
        out["morph_frames"] = int(resolved["morph_frames"])
    for section in SECTION_ORDER:
        values = resolved["sections"][section]
        out[section] = {f[0]: _r4(values[f[0]]) for f in SECTION_FIELDS[section]}
    for key in ("ambient_rig", "env_lighting", "camera_track"):
        if key in resolved.get("passthrough", {}):
            out[key] = resolved["passthrough"][key]
    return out


def validate_look_bundle(obj: Any) -> Dict[str, Any]:
    """Non-raising report: ``{"valid", "errors", "warnings", "bundle", "matches_preset"}``."""
    try:
        resolved = resolve_look_bundle(obj)
        bundle = canonical_bundle(resolved)
    except LookBundleError as exc:
        return {"valid": False, "errors": [str(exc)], "warnings": [], "bundle": None, "matches_preset": None}
    return {
        "valid": True,
        "errors": [],
        "warnings": list(resolved["warnings"]),
        "bundle": bundle,
        "matches_preset": infer_look_bundle_preset(resolved["sections"]),
    }


def preset_bundle(name: str) -> Dict[str, Any]:
    """Canonical explicit bundle for a named built-in preset."""
    if name not in LOOK_BUNDLE_PRESETS:
        raise LookBundleError(f"{BUNDLE_CONTEXT} unknown preset: {name}")
    return canonical_bundle(resolve_look_bundle({"name": name}))


def extract_bundle_object(data: Any) -> Any:
    """Accept a bare bundle, ``{"hd2d_look_bundle": {...}}`` wrapper or a full boss_events.json."""
    if isinstance(data, dict) and "hd2d_look_bundle" in data:
        return data["hd2d_look_bundle"]
    return data


# ------------------------------------------------------------- engine -> Resolve

def bundle_to_cdl(bundle: Mapping[str, Any], *, cdl_id: Optional[str] = None) -> Dict[str, Any]:
    """Map a canonical bundle's color_grade to an ASC CDL (power fixed at 1.0)."""
    cg = bundle["color_grade"]
    c = float(cg["contrast"])
    base = CONTRAST_PIVOT * (1.0 - c)
    offset = [_r6(base - SHADOW_LIFT_SCALE * (1.0 - float(cg[f"shadow_tint_{ch}"]))) for ch in "rgb"]
    return {
        "id": cdl_id or bundle.get("name") or "ct2_look",
        "slope": [_r6(c)] * 3,
        "offset": offset,
        "power": [1.0, 1.0, 1.0],
        "saturation": _r6(cg["saturation"]),
    }


def bundle_to_hints(bundle: Mapping[str, Any]) -> Dict[str, Any]:
    cam = bundle["hd2d_camera"]
    db = bundle["dof_bloom"]
    hints: Dict[str, Any] = {
        "dof": {
            "strength": cam["dof_strength"],
            "focal_distance": cam["dof_focal_distance"],
            "focal_y": db["focal_y"],
            "focal_band": db["focal_band"],
        },
        "bloom": {"threshold": db["bloom_threshold"], "knee": db["bloom_knee"]},
        "vignette": {"strength": bundle["color_grade"]["vignette_strength"]},
        "atmosphere": dict(bundle["atmosphere"]),
        "camera": {"preset": bundle.get("hd2d_camera_preset", "custom")},
        "sprite_rim": dict(bundle["sprite_rim"]),
    }
    for key in ("pitch_tilt_deg", "fov_deg", "camera_height", "horizon_fog_density",
                "ground_shadow_strength", "shadow_softness", "ambient_contrast"):
        hints["camera"][key] = cam[key]
    if bundle.get("morph_frames"):
        hints["morph_frames"] = int(bundle["morph_frames"])
    for key in ("ambient_rig", "env_lighting", "camera_track"):
        if key in bundle:
            hints.setdefault("engine_passthrough", {})[key] = bundle[key]
    return hints


def bundle_to_lookdev(bundle_or_raw: Any) -> Dict[str, Any]:
    """Engine bundle (any valid form) -> Resolve Look-Dev JSON document."""
    resolved = resolve_look_bundle(extract_bundle_object(bundle_or_raw))
    bundle = canonical_bundle(resolved)
    return {
        "schema": LOOKDEV_SCHEMA,
        "schema_version": LOOKDEV_SCHEMA_VERSION,
        "timeline": LOOKDEV_TIMELINE,
        "timeline_resolution": list(LOOKDEV_RESOLUTION),
        "timeline_fps": LOOKDEV_FPS,
        "name": bundle["name"],
        "source_preset": infer_look_bundle_preset(resolved["sections"]),
        "cdl": bundle_to_cdl(bundle),
        "hints": bundle_to_hints(bundle),
        "mapping": {
            "contrast_pivot": CONTRAST_PIVOT,
            "shadow_lift_scale": SHADOW_LIFT_SCALE,
            "contrast": "color_grade.contrast = mean(cdl.slope)",
            "shadow_tint": "color_grade.shadow_tint_c = 1 - (pivot*(1-contrast) - cdl.offset_c) / shadow_lift_scale",
            "saturation": "color_grade.saturation = cdl.saturation",
            "power": "engine has no gamma stage; keep power at 1.0",
        },
    }


def _xml_escape(text: str) -> str:
    return (text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            .replace('"', "&quot;"))


def _fmt_triplet(values: Sequence[float]) -> str:
    return " ".join(f"{float(v):.6f}" for v in values)


def cdl_to_xml(cdl: Mapping[str, Any], *, kind: str = "cdl", description: str = "") -> str:
    """Render an ASC CDL as ``.cdl`` (ColorDecisionList) or ``.cc`` (ColorCorrection) XML."""
    cid = _xml_escape(str(cdl.get("id", "ct2_look")))
    desc = f"    <Description>{_xml_escape(description)}</Description>\n" if description else ""
    cc = (
        f'<ColorCorrection id="{cid}">\n'
        f"{desc}"
        "    <SOPNode>\n"
        f"        <Slope>{_fmt_triplet(cdl['slope'])}</Slope>\n"
        f"        <Offset>{_fmt_triplet(cdl['offset'])}</Offset>\n"
        f"        <Power>{_fmt_triplet(cdl['power'])}</Power>\n"
        "    </SOPNode>\n"
        "    <SatNode>\n"
        f"        <Saturation>{float(cdl['saturation']):.6f}</Saturation>\n"
        "    </SatNode>\n"
        "</ColorCorrection>\n"
    )
    header = '<?xml version="1.0" encoding="UTF-8"?>\n'
    if kind == "cc":
        return header + cc.replace("<ColorCorrection ", '<ColorCorrection xmlns="urn:ASC:CDL:v1.01" ', 1)
    if kind != "cdl":
        raise ValueError(f"unknown CDL XML kind: {kind}")
    inner = "".join("        " + line + "\n" if line else "\n" for line in cc.rstrip("\n").split("\n"))
    return (header + '<ColorDecisionList xmlns="urn:ASC:CDL:v1.01">\n    <ColorDecision>\n'
            + inner + "    </ColorDecision>\n</ColorDecisionList>\n")


# ------------------------------------------------------------- Resolve -> engine

def _local(tag: str) -> str:
    return tag.rsplit("}", 1)[-1]


def parse_cdl_xml(text: str, *, cc_id: Optional[str] = None) -> Dict[str, Any]:
    """Parse ASC ``.cdl``/``.cc``/``.ccc`` XML; returns the selected ColorCorrection as a CDL dict."""
    if "<!DOCTYPE" in text or "<!ENTITY" in text:
        raise ResolveImportError("CDL XML must not contain DOCTYPE/ENTITY declarations")
    try:
        root = ET.fromstring(text)
    except ET.ParseError as exc:
        raise ResolveImportError(f"Malformed CDL XML: {exc}") from exc
    corrections = [el for el in root.iter() if _local(el.tag) == "ColorCorrection"]
    if not corrections:
        raise ResolveImportError("CDL XML contains no ColorCorrection element")
    chosen = corrections[0]
    if cc_id is not None:
        matches = [el for el in corrections if el.get("id") == cc_id]
        if not matches:
            raise ResolveImportError(f"CDL XML has no ColorCorrection id={cc_id!r}")
        chosen = matches[0]

    def find_text(name: str) -> Optional[str]:
        for el in chosen.iter():
            if _local(el.tag) == name:
                return (el.text or "").strip()
        return None

    def triplet(name: str, default: Sequence[float]) -> List[float]:
        raw = find_text(name)
        if raw is None:
            return list(default)
        parts = raw.split()
        try:
            values = [float(p) for p in parts]
        except ValueError as exc:
            raise ResolveImportError(f"cdl.{name.lower()} must contain numbers: {raw!r}") from exc
        if len(values) != 3:
            raise ResolveImportError(f"cdl.{name.lower()} must contain exactly 3 numbers")
        return values

    sat_raw = find_text("Saturation")
    try:
        saturation = float(sat_raw) if sat_raw is not None else 1.0
    except ValueError as exc:
        raise ResolveImportError(f"cdl.saturation must be a number: {sat_raw!r}") from exc
    return {
        "id": chosen.get("id") or DEFAULT_IMPORT_NAME,
        "slope": triplet("Slope", (1.0, 1.0, 1.0)),
        "offset": triplet("Offset", (0.0, 0.0, 0.0)),
        "power": triplet("Power", (1.0, 1.0, 1.0)),
        "saturation": saturation,
    }


def _cdl_triplet(cdl: Mapping[str, Any], key: str, default: Sequence[float]) -> List[float]:
    raw = cdl.get(key, list(default))
    if _is_number(raw):
        raw = [raw, raw, raw]
    if not isinstance(raw, list) or len(raw) != 3 or not all(_is_number(v) and math.isfinite(float(v)) for v in raw):
        raise ResolveImportError(f"cdl.{key} must be 3 finite numbers")
    values = [float(v) for v in raw]
    if key == "slope" and any(v < 0.0 for v in values):
        raise ResolveImportError("cdl.slope values must be >= 0")
    if key == "power" and any(v <= 0.0 for v in values):
        raise ResolveImportError("cdl.power values must be > 0")
    return values


class _Ranger:
    """Exact range enforcement with optional recorded clamping."""

    def __init__(self, clamp: bool) -> None:
        self.clamp = clamp
        self.adjustments: List[str] = []

    def fit(self, label: str, value: float, lo: float, hi: float) -> float:
        if not math.isfinite(value):
            raise ResolveImportError(f"{label} must be finite")
        if lo <= value <= hi:
            return value
        if lo - FLOAT_SNAP <= value <= hi + FLOAT_SNAP:
            # Binary floating-point residue from the CDL inversion, not a user range error.
            return lo if value < lo else hi
        if not self.clamp:
            raise ResolveImportError(f"{label}={_r6(value)} outside {_r6(lo)}..{_r6(hi)} (use --clamp to clamp)")
        clamped = lo if value < lo else hi
        self.adjustments.append(f"{label} clamped {_r6(value)} -> {_r6(clamped)}")
        return clamped


HINT_SCHEMA: Dict[str, Dict[str, Tuple[str, str]]] = {
    "dof": {
        "strength": ("hd2d_camera", "dof_strength"),
        "focal_distance": ("hd2d_camera", "dof_focal_distance"),
        "focal_y": ("dof_bloom", "focal_y"),
        "focal_band": ("dof_bloom", "focal_band"),
    },
    "bloom": {"threshold": ("dof_bloom", "bloom_threshold"), "knee": ("dof_bloom", "bloom_knee")},
    "vignette": {"strength": ("color_grade", "vignette_strength")},
    "atmosphere": {f[0]: ("atmosphere", f[0]) for f in ATMOSPHERE_FIELDS},
    "camera": {k: ("hd2d_camera", k) for k in (
        "pitch_tilt_deg", "fov_deg", "camera_height", "horizon_fog_density",
        "ground_shadow_strength", "shadow_softness", "ambient_contrast", "dof_strength", "dof_focal_distance")},
    "sprite_rim": {f[0]: ("sprite_rim", f[0]) for f in SPRITE_RIM_FIELDS},
}
HINT_TOP_KEYS = set(HINT_SCHEMA) | {"morph_frames", "engine_passthrough"}


def _field_bounds(section: str, field: str) -> Tuple[float, float]:
    for name, lo, hi, _d in SECTION_FIELDS[section]:
        if name == field:
            return lo, hi
    raise KeyError(field)


def resolve_to_bundle(
    cdl: Mapping[str, Any],
    hints: Optional[Mapping[str, Any]] = None,
    *,
    name: Optional[str] = None,
    base_preset: str = "classic_flat",
    clamp: bool = False,
    strict: bool = False,
) -> Dict[str, Any]:
    """Resolve CDL (+ hints) -> engine-validated canonical bundle report.

    Returns ``{"bundle", "warnings", "adjustments", "matches_preset"}``; raises
    ResolveImportError / LookBundleError on invalid input.
    """
    if not isinstance(cdl, Mapping):
        raise ResolveImportError("cdl must be an object")
    unknown = set(cdl) - {"id", "slope", "offset", "power", "saturation", "description"}
    if unknown:
        raise ResolveImportError(f"Unknown field in cdl: {sorted(unknown)[0]}")
    if base_preset not in LOOK_BUNDLE_PRESETS:
        raise ResolveImportError(f"unknown base preset: {base_preset}")
    hints = dict(hints or {})
    unknown = set(hints) - HINT_TOP_KEYS
    if unknown:
        raise ResolveImportError(f"Unknown field in hints: {sorted(unknown)[0]}")

    ranger = _Ranger(clamp)
    warnings: List[str] = []

    def lossy(message: str) -> None:
        if strict:
            raise ResolveImportError(f"lossy conversion refused (--strict): {message}")
        warnings.append(message)

    slope = _cdl_triplet(cdl, "slope", (1.0, 1.0, 1.0))
    offset = _cdl_triplet(cdl, "offset", (0.0, 0.0, 0.0))
    power = _cdl_triplet(cdl, "power", (1.0, 1.0, 1.0))
    sat_raw = cdl.get("saturation", 1.0)
    if not _is_number(sat_raw) or not math.isfinite(float(sat_raw)) or float(sat_raw) < 0.0:
        raise ResolveImportError("cdl.saturation must be a finite number >= 0")

    contrast_raw = sum(slope) / 3.0
    if max(slope) - min(slope) > LOSSY_TOLERANCE:
        lossy(f"per-channel cdl.slope {slope} differs; engine contrast uses mean slope {_r6(contrast_raw)}")
    if any(abs(p - 1.0) > LOSSY_TOLERANCE for p in power):
        lossy(f"cdl.power {power} has no engine equivalent (no gamma stage) and was dropped")

    sections = look_bundle_preset_sections(base_preset)
    cg = sections["color_grade"]
    cg["contrast"] = ranger.fit("color_grade.contrast (mean cdl.slope)", contrast_raw, 0.5, 1.5)
    base = CONTRAST_PIVOT * (1.0 - contrast_raw)
    for idx, ch in enumerate("rgb"):
        tint = 1.0 - (base - offset[idx]) / SHADOW_LIFT_SCALE
        cg[f"shadow_tint_{ch}"] = ranger.fit(f"color_grade.shadow_tint_{ch} (cdl.offset[{idx}])", tint, 0.0, 1.0)
    cg["saturation"] = ranger.fit("color_grade.saturation (cdl.saturation)", float(sat_raw), 0.0, 2.0)

    # A camera preset hint seeds the camera first so explicit dof/camera hints always win.
    cam_hint = hints.get("camera")
    if isinstance(cam_hint, Mapping) and "preset" in cam_hint:
        preset = cam_hint["preset"]
        if preset != "custom":
            if not isinstance(preset, str) or preset not in CAMERA_PRESETS:
                raise ResolveImportError(f"hints.camera.preset unknown hd2d_camera preset: {preset!r}")
            sections["hd2d_camera"] = camera_preset_values(preset)
    for group, mapping in HINT_SCHEMA.items():
        if group not in hints:
            continue
        hv = hints[group]
        if group == "vignette" and _is_number(hv):
            hv = {"strength": hv}
        if not isinstance(hv, Mapping):
            raise ResolveImportError(f"hints.{group} must be an object")
        allowed = set(mapping) | ({"preset"} if group == "camera" else set())
        extra = set(hv) - allowed
        if extra:
            raise ResolveImportError(f"Unknown field in hints.{group}: {sorted(extra)[0]}")
        for key in mapping:
            if key not in hv:
                continue
            v = hv[key]
            if not _is_number(v):
                raise ResolveImportError(f"hints.{group}.{key} must be a number")
            section, field = mapping[key]
            lo, hi = _field_bounds(section, field)
            sections[section][field] = ranger.fit(f"hints.{group}.{key} ({section}.{field})", float(v), lo, hi)

    raw_bundle: Dict[str, Any] = {"name": name or str(cdl.get("id") or DEFAULT_IMPORT_NAME)}
    for section in SECTION_ORDER:
        raw_bundle[section] = {f[0]: _r6(sections[section][f[0]]) for f in SECTION_FIELDS[section]}
    # Always explicit: the engine keeps a seeded label unless told otherwise.
    raw_bundle["hd2d_camera_preset"] = infer_camera_preset(sections["hd2d_camera"]) or "custom"
    if "morph_frames" in hints:
        raw_bundle["morph_frames"] = hints["morph_frames"]
    passthrough = hints.get("engine_passthrough") or {}
    if not isinstance(passthrough, Mapping):
        raise ResolveImportError("hints.engine_passthrough must be an object")
    for key, value in passthrough.items():
        if key not in ("ambient_rig", "env_lighting", "camera_track"):
            raise ResolveImportError(f"Unknown field in hints.engine_passthrough: {key}")
        raw_bundle[key] = value

    resolved = resolve_look_bundle(raw_bundle)
    bundle = canonical_bundle(resolved)
    matches = infer_look_bundle_preset(resolved["sections"])
    if bundle["name"] in LOOK_BUNDLE_PRESETS and matches != bundle["name"]:
        warnings.append(
            f"name '{bundle['name']}' is a built-in preset name but the graded values differ from it; "
            "consider --name with a custom look name")
    return {
        "bundle": bundle,
        "warnings": warnings + list(resolved["warnings"]),
        "adjustments": list(ranger.adjustments),
        "matches_preset": matches,
    }


def load_resolve_input(path: Path, *, cc_id: Optional[str] = None) -> Tuple[Dict[str, Any], Dict[str, Any], Optional[str]]:
    """Load ``.json`` (Look-Dev or plain CDL JSON) or ``.cdl/.cc/.ccc`` XML -> (cdl, hints, name)."""
    text = read_text_file(path)
    suffix = Path(path).suffix.lower()
    if suffix in (".cdl", ".cc", ".ccc", ".xml") or text.lstrip().startswith("<"):
        cdl = parse_cdl_xml(text, cc_id=cc_id)
        return cdl, {}, None
    try:
        data = strict_json_loads(text)
    except ValueError as exc:
        raise ResolveImportError(f"Invalid JSON in {path}: {exc}") from exc
    return split_resolve_document(data)


def split_resolve_document(data: Any) -> Tuple[Dict[str, Any], Dict[str, Any], Optional[str]]:
    if not isinstance(data, dict):
        raise ResolveImportError("Resolve input JSON must be an object")
    if data.get("schema") == LOOKDEV_SCHEMA:
        version = data.get("schema_version")
        if version != LOOKDEV_SCHEMA_VERSION:
            raise ResolveImportError(f"Unsupported Look-Dev schema_version: {version!r}")
        cdl = data.get("cdl")
        hints = data.get("hints", {})
        if not isinstance(cdl, dict) or not isinstance(hints, dict):
            raise ResolveImportError("Look-Dev JSON requires object 'cdl' and object 'hints'")
        name = data.get("name")
        return dict(cdl), dict(hints), name if isinstance(name, str) else None
    cdl_keys = {"id", "slope", "offset", "power", "saturation", "description"}
    cdl = {k: v for k, v in data.items() if k in cdl_keys}
    hints = dict(data.get("hints", {})) if isinstance(data.get("hints", {}), dict) else None
    if hints is None:
        raise ResolveImportError("hints must be an object")
    for key in HINT_TOP_KEYS:
        if key in data:
            hints[key] = data[key]
    extra = set(data) - cdl_keys - HINT_TOP_KEYS - {"hints", "name"}
    if extra:
        raise ResolveImportError(f"Unknown field in Resolve input: {sorted(extra)[0]}")
    name = data.get("name")
    return cdl, hints, name if isinstance(name, str) else None


# ------------------------------------------------------------------ safe output

def _is_within(path: Path, parent: Path) -> bool:
    try:
        path.relative_to(parent)
        return True
    except ValueError:
        return False


def ensure_safe_output_path(path: Path, *, repo_root: Path = REPO_ROOT) -> Path:
    """Refuse destinations inside the Git checkout unless under the system temp directory."""
    resolved = Path(os.path.abspath(path)).resolve()
    repo = Path(repo_root).resolve()
    temp_root = Path(tempfile.gettempdir()).resolve()
    if _is_within(resolved, repo) and not _is_within(resolved, temp_root):
        raise OutputLocationError(
            f"Refusing to write generated look-dev output inside the Git repository: {resolved} "
            "(use a temp or external output path)")
    return resolved


def atomic_write_files(files: Mapping[Path, str], *, force: bool = False, repo_root: Path = REPO_ROOT) -> List[Path]:
    """All-or-nothing write: validate every destination, stage temps, then replace."""
    targets: List[Tuple[Path, str]] = []
    for path, text in files.items():
        dest = ensure_safe_output_path(Path(path), repo_root=repo_root)
        if dest.exists() and not force:
            raise OutputLocationError(f"Refusing to overwrite existing file (use --force): {dest}")
        if dest.exists() and not dest.is_file():
            raise OutputLocationError(f"Destination is not a regular file: {dest}")
        targets.append((dest, text))
    staged: List[Tuple[str, Path]] = []
    try:
        for dest, text in targets:
            dest.parent.mkdir(parents=True, exist_ok=True)
            fd, tmp = tempfile.mkstemp(prefix=".ct2look-", suffix=".tmp", dir=str(dest.parent))
            with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as handle:
                handle.write(text)
            staged.append((tmp, dest))
        for tmp, dest in staged:
            os.replace(tmp, dest)
    except BaseException:
        for tmp, _dest in staged:
            try:
                os.unlink(tmp)
            except OSError:
                pass
        raise
    return [dest for dest, _t in targets]


def dumps(data: Any) -> str:
    return json.dumps(data, indent=2, ensure_ascii=False) + "\n"


def safe_file_stem(name: str) -> str:
    stem = "".join(c if c.isalnum() or c in "-_." else "_" for c in name).strip("._")
    return stem or "ct2_look"


def resolve_outputs_for_bundle(bundle_obj: Any, formats: Sequence[str]) -> Dict[str, str]:
    """Return ``{suffix: text}`` for the requested Resolve formats of one bundle."""
    lookdev = bundle_to_lookdev(bundle_obj)
    out: Dict[str, str] = {}
    desc = f"{LOOKDEV_TIMELINE} {lookdev['name']}"
    for fmt in formats:
        if fmt == "lookdev":
            out[".lookdev.json"] = dumps(lookdev)
        elif fmt == "cdl":
            out[".cdl"] = cdl_to_xml(lookdev["cdl"], kind="cdl", description=desc)
        elif fmt == "cc":
            out[".cc"] = cdl_to_xml(lookdev["cdl"], kind="cc", description=desc)
        elif fmt == "bundle":
            out[".hd2d_look_bundle.json"] = dumps({"hd2d_look_bundle": canonical_bundle(
                resolve_look_bundle(extract_bundle_object(bundle_obj)))})
        else:
            raise ValueError(f"unknown format: {fmt}")
    return out


# --------------------------------------------------------------------------- CLI

def _formats(value: str) -> List[str]:
    allowed = ("lookdev", "cdl", "cc", "bundle")
    items = [v.strip() for v in value.split(",") if v.strip()]
    if "all" in items:
        return list(allowed)
    for item in items:
        if item not in allowed:
            raise argparse.ArgumentTypeError(f"unknown format {item!r} (choose from {', '.join(allowed)}, all)")
    if not items:
        raise argparse.ArgumentTypeError("at least one format is required")
    return items


def _load_bundle_arg(args: argparse.Namespace) -> Any:
    if args.preset:
        if args.preset not in LOOK_BUNDLE_PRESETS:
            raise LookBundleError(f"{BUNDLE_CONTEXT} unknown preset: {args.preset}")
        return {"name": args.preset}
    text = read_text_file(Path(args.bundle))
    try:
        data = strict_json_loads(text)
    except ValueError as exc:
        raise LookBundleError(f"Invalid JSON in {args.bundle}: {exc}") from exc
    return extract_bundle_object(data)


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="DaVinci Resolve CDL <-> engine hd2d_look_bundle bridge (stdlib only).")
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("list-presets", help="Print built-in look bundle and camera preset names as JSON.")

    p_val = sub.add_parser("validate", help="Validate a bundle / boss_events.json against engine rules.")
    p_val.add_argument("bundle", type=Path)

    p_to = sub.add_parser("to-resolve", help="Engine bundle or named preset -> Resolve CDL + Look-Dev JSON.")
    src = p_to.add_mutually_exclusive_group(required=True)
    src.add_argument("--preset", help="Built-in bundle preset name.")
    src.add_argument("--bundle", type=Path, help="Bundle JSON / {'hd2d_look_bundle':...} / boss_events.json.")
    p_to.add_argument("--formats", type=_formats, default=["lookdev"],
                      help="Comma list of lookdev,cdl,cc,bundle or 'all' (default: lookdev).")
    p_to.add_argument("--output-dir", type=Path, help="External/temp directory; stdout when omitted.")
    p_to.add_argument("--force", action="store_true", help="Overwrite existing output files.")

    p_from = sub.add_parser("from-resolve", help="Resolve CDL (.cdl/.cc/.json Look-Dev) -> engine bundle JSON.")
    p_from.add_argument("input", type=Path)
    p_from.add_argument("--hints", type=Path, help="Optional JSON hints file (dof/bloom/vignette/...).")
    p_from.add_argument("--cc-id", help="ColorCorrection id to select from a multi-entry CDL.")
    p_from.add_argument("--name", help="Bundle name (1..47 printable bytes).")
    p_from.add_argument("--base-preset", default="classic_flat", choices=LOOK_BUNDLE_PRESET_ORDER,
                        help="Preset seeding fields not covered by the CDL/hints.")
    p_from.add_argument("--clamp", action="store_true", help="Clamp out-of-range values (recorded) instead of failing.")
    p_from.add_argument("--strict", action="store_true", help="Fail on lossy CDL features (power, slope spread).")
    p_from.add_argument("--bare", action="store_true", help="Emit the bare bundle instead of {'hd2d_look_bundle': ...}.")
    p_from.add_argument("--output", type=Path, help="External/temp output file; stdout when omitted.")
    p_from.add_argument("--force", action="store_true")
    p_from.add_argument("--report", action="store_true", help="Print warnings/adjustments report to stderr.")

    p_exp = sub.add_parser("export-presets", help="Write every built-in preset as Resolve files into a directory.")
    p_exp.add_argument("--output-dir", type=Path, required=True)
    p_exp.add_argument("--formats", type=_formats, default=["lookdev", "cdl"])
    p_exp.add_argument("--force", action="store_true")
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    out = sys.stdout
    try:
        if args.command == "list-presets":
            out.write(dumps({
                "look_bundle_presets": list(LOOK_BUNDLE_PRESET_ORDER),
                "camera_presets": list(CAMERA_PRESET_ORDER),
                "ambient_rig_presets": list(AMBIENT_RIG_PRESETS),
                "timeline": LOOKDEV_TIMELINE,
            }))
            return 0
        if args.command == "validate":
            text = read_text_file(args.bundle)
            try:
                data = strict_json_loads(text)
            except ValueError as exc:
                out.write(dumps({"valid": False, "errors": [f"Invalid JSON: {exc}"], "warnings": []}))
                return 1
            report = validate_look_bundle(extract_bundle_object(data))
            out.write(dumps(report))
            return 0 if report["valid"] else 1
        if args.command == "to-resolve":
            bundle_obj = _load_bundle_arg(args)
            outputs = resolve_outputs_for_bundle(bundle_obj, args.formats)
            if args.output_dir is None:
                if len(outputs) == 1:
                    out.write(next(iter(outputs.values())))
                else:
                    out.write(dumps({suffix: text for suffix, text in outputs.items()}))
                return 0
            stem = safe_file_stem(bundle_to_lookdev(bundle_obj)["name"])
            written = atomic_write_files({args.output_dir / (stem + suffix): text for suffix, text in outputs.items()},
                                         force=args.force)
            out.write(dumps({"written": [str(p) for p in written]}))
            return 0
        if args.command == "from-resolve":
            cdl, hints, doc_name = load_resolve_input(args.input, cc_id=args.cc_id)
            if args.hints is not None:
                try:
                    extra = strict_json_loads(read_text_file(args.hints))
                except ValueError as exc:
                    raise ResolveImportError(f"Invalid JSON in {args.hints}: {exc}") from exc
                if not isinstance(extra, dict):
                    raise ResolveImportError("hints file must contain a JSON object")
                hints = {**hints, **extra}
            report = resolve_to_bundle(cdl, hints, name=args.name or doc_name, base_preset=args.base_preset,
                                       clamp=args.clamp, strict=args.strict)
            payload = report["bundle"] if args.bare else {"hd2d_look_bundle": report["bundle"]}
            if args.report or report["warnings"] or report["adjustments"]:
                sys.stderr.write(dumps({"warnings": report["warnings"], "adjustments": report["adjustments"],
                                        "matches_preset": report["matches_preset"]}))
            if args.output is None:
                out.write(dumps(payload))
            else:
                written = atomic_write_files({args.output: dumps(payload)}, force=args.force)
                out.write(dumps({"written": [str(p) for p in written]}))
            return 0
        if args.command == "export-presets":
            files: Dict[Path, str] = {}
            for name in LOOK_BUNDLE_PRESET_ORDER:
                for suffix, text in resolve_outputs_for_bundle({"name": name}, args.formats).items():
                    files[args.output_dir / (name + suffix)] = text
            written = atomic_write_files(files, force=args.force)
            out.write(dumps({"written": [str(p) for p in written]}))
            return 0
    except OutputLocationError as exc:
        sys.stderr.write(f"error: {exc}\n")
        return 2
    except (LookBundleError, ResolveImportError) as exc:
        sys.stderr.write(f"error: {exc}\n")
        return 1
    except OSError as exc:
        sys.stderr.write(f"error: {exc}\n")
        return 2
    parser.error(f"unknown command {args.command}")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
