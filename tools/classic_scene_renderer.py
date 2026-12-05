"""Deterministic, offline AGY SceneDocument v1 software preview renderer.

Only the standard library is required. PNG output always uses the same built-in
RGBA encoder (no timestamps, host fonts, random state or optional-backend drift).
The built-in PNG reader handles noninterlaced grayscale, RGB, indexed, gray-alpha
and RGBA images, including PNG filters and transparency. Pillow, when available,
adds other image formats and interlaced PNGs. --pure-python disables that fallback.

Scene/camera evaluation follows classic_agy_scene_director.hpp: integer linear
interpolation truncates toward zero, discrete fields step, and shake uses absolute
scene ticks. Layout geometry follows classic_agy_widescreen_layout.hpp. This is
an authoring preview, not an implementation of original-game presentation timing.
Coordinates are top-left positions in a 320x240 logical canvas. Positive camera
pan moves the view right/down; zoom is centered on (160,120). Panoramic framing
exposes more horizontal scenery at uniform scale. RTL mirrors UI, never artwork.
Flash covers the cinema viewport, after scene layers and before screen-space UI.
Portrait tracks stay in world space; the layout reserves a separate UI portrait
panel. Overlapping dialogue cues paint in document order (last on top).

Catalog bindings use existing track IDs, without extending the native JSON:
  character:7:field:run         clip sampled since the track's first keyframe
  character:7:portrait:shouting expression, then neutral, then authored asset
  character:7:cinema:face       named cinema asset, then authored asset
Absent profiles/slots inherit the authored asset. Kit palettes are metadata;
arbitrary artwork has no semantic color indices to recolor safely. A configured
sprite frame size interprets frame_index as a row-major cell, never silently
ignoring a nonzero index on an unconfigured image.

Text stays in logical Unicode order. The small built-in font draws ASCII, with
explicit hexadecimal tiles for other characters; its RTL preview places clusters
right-to-left and preserves Latin/digit runs. For shaped Arabic/full bidi and
Japanese glyphs supply --font FONT.ttf with Pillow (Arabic requires RAQM).
The fallback is deliberately a typography preview, not a complete Unicode shaper.

Examples:
  python tools/classic_scene_renderer.py scene.json --output-dir frames --end 60
  python tools/classic_scene_renderer.py scene.json --aspect 16:9 --framing panoramic \
      --direction rtl --language ar --contact-sheet sheet.png --sheet-only

Ranges are half-open [start,end), with a positive step; fps is metadata. Exports
are silent scrubs: audio is resolved in snapshots but no device is opened.
"""

from __future__ import annotations

import argparse
import copy
from dataclasses import dataclass, fields, replace
from fractions import Fraction
import hashlib
import io
import json
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
import unicodedata
import zlib


MAX_JSON_BYTES = 8 * 1024 * 1024
MAX_PIXELS = 16 * 1024 * 1024
MAX_IMAGE_BYTES = 64 * 1024 * 1024
MAX_CACHED_PIXELS = 16 * 1024 * 1024
MAX_EXPORT_FRAMES = 10000
IMAGE_EXTENSIONS = {".png", ".bmp", ".webp", ".jpg", ".jpeg", ".gif"}
AUDIO_EXTENSIONS = {".ogg", ".wav", ".flac", ".mp3", ".opus", ".mid"}
KINDS = {"background", "speed_lines", "character_sprite", "portrait", "overlay_fx"}
ACTIONS = {"idle", "run", "dribble", "shoot", "pass", "tackle", "block", "intercept", "stunned", "celebrate"}
EXPRESSIONS = {"neutral", "determined", "shocked", "shouting", "smiling", "exhausted"}
LANGUAGES = {"en", "ar", "ja"}
LAYER_DEFAULT = dict(tick=0, x=0, y=0, scale_bp=10000, opacity_bp=10000,
                     flip_x=False, flip_y=False, frame_index=0, easing="step")
CAMERA_DEFAULT = dict(tick=0, pan_x=0, pan_y=0, zoom_bp=10000,
                      shake_amplitude=0, flash_alpha=0, easing="step")


class ValidationError(ValueError):
    """Malformed or unsupported authoring input; no implicit repair is performed."""


def _require(condition, message):
    if not condition:
        raise ValidationError(message)


def _integer(value, low, high, label):
    _require(type(value) is int and low <= value <= high,
             f"{label} must be an integer in [{low},{high}]")
    return value


def _boolean(value, label):
    _require(type(value) is bool, f"{label} must be boolean")
    return value


def _object(value, required=(), optional=(), label="object"):
    _require(type(value) is dict, f"{label} must be an object")
    required, optional = set(required), set(optional)
    keys = set(value)
    _require(all(type(key) is str for key in keys), f"{label} keys must be strings")
    _require(required <= keys and keys <= required | optional,
             f"{label} has missing or unknown fields")
    return value


def _array(value, label, maximum=10000):
    _require(type(value) is list and len(value) <= maximum, f"invalid {label} array")
    return value


def _text(value, label, required=False, maximum=65536, names=False):
    _require(type(value) is str, f"{label} must be text")
    try:
        encoded = value.encode("utf-8", "strict")
    except UnicodeError as exc:
        raise ValidationError(f"{label} is not valid Unicode") from exc
    _require(len(encoded) <= maximum, f"{label} exceeds its UTF-8 byte limit")
    _require(not any((ord(c) < 32 and (names or c not in "\t\r\n")) or ord(c) == 127
                     for c in value), f"control character in {label}")
    _require(not required or bool(value.strip(" \t\r\n")), f"blank {label}")
    return value


def _id(value, label="id"):
    _text(value, label, True, 128)
    _require(not any(c in " \t\r\n" for c in value), f"whitespace in {label}")
    return value


def _localized(value, required):
    _object(value, LANGUAGES, label="SceneText")
    for language in LANGUAGES:
        _text(value[language], language, required)


def _unique(items, label):
    seen = set()
    for item in items:
        identifier = _id(item.get("id"), label)
        _require(identifier not in seen, f"duplicate {label}: {identifier}")
        seen.add(identifier)


def _asset_path(value, *, scene=False, audio=False):
    _text(value, "asset path", True, 1024 if scene else 512)
    _require(re.fullmatch(r"[A-Za-z0-9_./-]+", value) is not None,
             "asset path must be portable ASCII with '/' separators")
    if scene:
        _require(value.startswith("assets/"), "scene asset path must start with assets/")
    denied = {"nes", "ips", "cmjpack", "ram", "exe", "dll", "rom", "bin", "fds",
              "unf", "unif", "bps", "ups", "com", "bat", "cmd", "ps1", "scr", "msi"}
    for part in value.split("/"):
        _require(bool(part) and len(part) <= (1024 if scene else 255)
                 and part not in {".", ".."} and not part.endswith(".")
                 and (not scene or not part.startswith(".")), "unnormalized asset path")
        stem = part.split(".")[0].lower()
        _require(stem not in {"con", "prn", "aux", "nul"}
                 and re.fullmatch(r"(?:com|lpt)[0-9]", stem) is None,
                 "reserved device in asset path")
        _require(not denied.intersection(p.lower() for p in part.split(".")[1:]),
                 "forbidden asset extension")
    if scene:
        allowed = AUDIO_EXTENSIONS if audio else IMAGE_EXTENSIONS
        _require(Path(value).suffix.lower() in allowed, "unsupported scene asset extension")
    return value


def _reject_number(value):
    raise ValidationError(f"noninteger JSON number: {value}")


def _json_integer(value):
    _require(len(value.lstrip("-")) <= 20, "JSON integer exceeds supported bounds")
    return int(value)


def _pairs(pairs):
    result = {}
    for key, value in pairs:
        _require(key not in result, f"duplicate JSON field: {key}")
        result[key] = value
    return result


def _decode_json(raw, max_bytes=MAX_JSON_BYTES, max_nodes=200000):
    _require(type(raw) in (str, bytes), "JSON input must be text or bytes")
    try:
        if type(raw) is bytes:
            _require(len(raw) <= max_bytes, "JSON byte limit exceeded")
            raw = raw.decode("utf-8", "strict")
        _require(0 < len(raw.encode("utf-8", "strict")) <= max_bytes, "JSON byte limit exceeded")
        # Bound nesting before handing input to the recursive stdlib decoder.
        depth = 0
        quoted = escaped = False
        for char in raw:
            if quoted:
                if escaped:
                    escaped = False
                elif char == "\\":
                    escaped = True
                elif char == '"':
                    quoted = False
            elif char == '"':
                quoted = True
            elif char in "[{":
                depth += 1
                _require(depth <= 32, "JSON nesting limit exceeded")
            elif char in "]}":
                depth -= 1
        value = json.loads(raw, object_pairs_hook=_pairs, parse_int=_json_integer, parse_float=_reject_number,
                           parse_constant=_reject_number)
        pending, nodes = [value], 0
        while pending:
            node = pending.pop()
            nodes += 1
            _require(nodes <= max_nodes, "JSON node limit exceeded")
            if type(node) is dict:
                pending.extend(node.values())
                for key in node:
                    key.encode("utf-8", "strict")
            elif type(node) is list:
                pending.extend(node)
            elif type(node) is str:
                node.encode("utf-8", "strict")
        return value
    except (UnicodeError, json.JSONDecodeError, RecursionError) as exc:
        raise ValidationError(f"invalid JSON: {exc}") from exc


def _read_json(path, limit=MAX_JSON_BYTES):
    try:
        with Path(path).open("rb") as stream:
            raw = stream.read(limit + 1)
    except OSError as exc:
        raise ValidationError(f"cannot read JSON {path}: {exc}") from exc
    _require(len(raw) <= limit, "JSON byte limit exceeded")
    return raw


def validate_scene_document(document):
    """Validate the complete native schema, including unused audio/choice fields."""
    _object(document, ("format_version", "id", "duration_ticks", "fps", "layers",
                       "camera_track", "audio_cues", "dialogue_cues", "markers"), label="SceneDocument")
    _integer(document["format_version"], 1, 1, "format_version")
    _id(document["id"], "scene id")
    duration = _integer(document["duration_ticks"], 1, 1000000000, "duration_ticks")
    _integer(document["fps"], 1, 240, "fps")
    records = 0
    for name in ("layers", "camera_track", "audio_cues", "dialogue_cues", "markers"):
        records += len(_array(document[name], name))
    for track in document["layers"]:
        _object(track, ("id", "kind", "asset_path", "keyframes"), label="layer")
        _require(track["kind"] in KINDS if type(track["kind"]) is str else False, "invalid layer kind")
        _asset_path(track["asset_path"], scene=True)
        keys = _array(track["keyframes"], "keyframes")
        records += len(keys)
        _validate_keys(keys, duration, False)
    _unique(document["layers"], "layer id")
    _validate_keys(document["camera_track"], duration, True)
    last = -1
    for cue in document["audio_cues"]:
        _object(cue, ("id", "tick", "bgm_cue", "sfx_cue"), label="audio cue")
        tick = _integer(cue["tick"], 0, duration - 1, "audio tick")
        _require(tick >= last, "audio cues must be nondecreasing")
        last = tick
        for key in ("bgm_cue", "sfx_cue"):
            _text(cue[key], key)
            if cue[key]:
                _asset_path(cue[key], scene=True, audio=True)
        _require(bool(cue["bgm_cue"] or cue["sfx_cue"]), "empty audio cue")
    _unique(document["audio_cues"], "audio id")
    for marker in document["markers"]:
        _object(marker, ("id", "tick"), label="marker")
        _integer(marker["tick"], 0, duration - 1, "marker tick")
    _unique(document["markers"], "marker id")
    targets = {marker["id"] for marker in document["markers"]}
    last = -1
    for cue in document["dialogue_cues"]:
        _object(cue, ("id", "start_tick", "end_tick", "speaker", "text", "choices"), label="dialogue")
        start = _integer(cue["start_tick"], 0, duration - 1, "dialogue start")
        _require(start >= last, "dialogue cues must be nondecreasing")
        last = start
        _integer(cue["end_tick"], start + 1, duration, "dialogue end")
        _localized(cue["speaker"], False)
        _localized(cue["text"], True)
        choices = _array(cue["choices"], "choices")
        records += len(choices)
        for choice in choices:
            _object(choice, ("id", "label", "target_id"), label="choice")
            _localized(choice["label"], True)
            _id(choice["target_id"], "choice target")
            _require(choice["target_id"] in targets, "unresolved choice target")
        _unique(choices, "choice id")
    _unique(document["dialogue_cues"], "dialogue id")
    _require(records <= 10000, "scene exceeds 10000 records")
    return document


def _validate_keys(keys, duration, camera):
    defaults = CAMERA_DEFAULT if camera else LAYER_DEFAULT
    last = -1
    for key in keys:
        _object(key, defaults, label="camera keyframe" if camera else "layer keyframe")
        tick = _integer(key["tick"], 0, duration - 1, "keyframe tick")
        _require(tick > last, "keyframe ticks must be strictly increasing")
        last = tick
        _require(type(key["easing"]) is str and key["easing"] in ("step", "linear"), "invalid easing")
        if camera:
            bounds = {"pan_x": (-1000000, 1000000), "pan_y": (-1000000, 1000000),
                      "zoom_bp": (1, 100000), "shake_amplitude": (0, 100000), "flash_alpha": (0, 10000)}
        else:
            bounds = {"x": (-1000000, 1000000), "y": (-1000000, 1000000),
                      "scale_bp": (1, 100000), "opacity_bp": (0, 10000), "frame_index": (0, 1000000)}
            _boolean(key["flip_x"], "flip_x")
            _boolean(key["flip_y"], "flip_y")
        for name, (low, high) in bounds.items():
            _integer(key[name], low, high, name)


def parse_scene_document_json(raw):
    return validate_scene_document(_decode_json(raw))


def load_scene_document(path):
    return parse_scene_document_json(_read_json(path))


def validate_character_asset_catalog(catalog):
    _object(catalog, ("version", "characters"), label="CharacterAssetCatalog")
    _integer(catalog["version"], 1, 1, "catalog version")
    characters = _array(catalog["characters"], "characters", 4096)
    seen = set()
    for profile in characters:
        _object(profile, ("id",), ("names", "kit_palette", "field_clips", "portraits",
                                  "cinema_layers", "special_moves"), "character profile")
        identifier = _integer(profile["id"], 0, 0xFFFFFFFF, "character id")
        _require(identifier not in seen, "duplicate character id")
        seen.add(identifier)
        names = profile.get("names", {})
        _object(names, (), LANGUAGES, "display names")
        for name in names.values():
            _text(name, "display name", maximum=1024, names=True)
        for name in ("kit_palette", "field_clips", "portraits", "cinema_layers", "special_moves"):
            mapping = profile.get(name, {})
            _object(mapping, (), tuple(mapping) if type(mapping) is dict else (), name)
            _require(len(mapping) <= 4096, f"too many {name} entries")
            for key, value in mapping.items():
                if name in ("kit_palette", "cinema_layers"):
                    _require(re.fullmatch(r"[A-Za-z0-9_-]{1,64}", key) is not None, "invalid semantic slot")
                if name == "kit_palette":
                    _integer(value, 0, 0xFFFFFFFF, "RRGGBBAA palette color")
                elif name == "field_clips":
                    _require(key in ACTIONS, "invalid field animation")
                    _object(value, ("frames", "frame_ticks", "loop"), label="animation clip")
                    frames_ = _array(value["frames"], "clip frames", 4096)
                    _require(bool(frames_), "empty animation clip")
                    for path in frames_:
                        _asset_path(path)
                    _integer(value["frame_ticks"], 1, 0xFFFFFFFF, "frame_ticks")
                    _boolean(value["loop"], "loop")
                elif name == "special_moves":
                    _require(re.fullmatch(r"0|[1-9][0-9]{0,9}", key) is not None, "invalid special move id")
                    _integer(int(key), 0, 0xFFFFFFFF, "special move id")
                    _object(value, (), ("visual", "sfx", "bgm"), "move overrides")
                    for path in value.values():
                        _asset_path(path)
                else:
                    if name == "portraits":
                        _require(key in EXPRESSIONS, "invalid portrait expression")
                    _asset_path(value)
    return catalog


def parse_character_asset_catalog_json(raw):
    return validate_character_asset_catalog(_decode_json(raw, max_nodes=262144))


def load_character_asset_catalog(path):
    return parse_character_asset_catalog_json(_read_json(path))


@dataclass(frozen=True)
class WidescreenLayoutConfig:
    format_version: int = 1
    mode: str = "Classic4x3"
    cinema_mode: str = "Framed4x3WithSideArt"
    margin_permille: int = 20
    gap_permille: int = 10
    scoreboard_permille: int = 100
    action_dock_permille: int = 200
    radar_permille: int = 250
    safe_action_permille: int = 50
    safe_title_permille: int = 100
    dialogue_permille: int = 280
    portrait_permille: int = 240


def validate_widescreen_layout_config(config):
    _require(isinstance(config, WidescreenLayoutConfig), "expected WidescreenLayoutConfig")
    _integer(config.format_version, 1, 1, "layout version")
    _require(config.mode in ("Classic4x3", "Widescreen16x9ExpandedPitch", "Widescreen16x9SideHud"), "invalid layout mode")
    _require(config.cinema_mode in ("Framed4x3WithSideArt", "Panoramic16x9SafeZone"), "invalid cinema mode")
    bounds = {"margin_permille": (0, 80), "gap_permille": (0, 40), "scoreboard_permille": (60, 200),
              "action_dock_permille": (100, 300), "radar_permille": (150, 400),
              "safe_action_permille": (0, 150), "safe_title_permille": (config.safe_action_permille, 200),
              "dialogue_permille": (150, 400), "portrait_permille": (150, 400)}
    # Validate safe_action first, so a malformed value cannot enter another bound.
    for name, (low, high) in bounds.items():
        _integer(getattr(config, name), low, high, name)
    return config


def parse_widescreen_layout_config_json(raw):
    value = _decode_json(raw, 4096)
    _object(value, (field.name for field in fields(WidescreenLayoutConfig)), label="layout config")
    return validate_widescreen_layout_config(WidescreenLayoutConfig(**value))


@dataclass(frozen=True)
class Rect:
    x: int = 0
    y: int = 0
    width: int = 0
    height: int = 0

    @property
    def right(self):
        return self.x + self.width

    @property
    def bottom(self):
        return self.y + self.height

    def inset(self, x, y):
        return Rect(self.x + x, self.y + y, self.width - 2 * x, self.height - 2 * y)

    def mirror(self, canvas):
        return Rect(2 * canvas.x + canvas.width - self.right, self.y, self.width, self.height)


@dataclass(frozen=True)
class CinemaLayout:
    viewport: Rect
    side_art_left: Rect
    side_art_right: Rect
    safe_action: Rect
    safe_title: Rect
    dialogue: Rect
    portrait: Rect


@dataclass(frozen=True)
class WidescreenLayout:
    window_width: int
    window_height: int
    mode: str
    is_rtl: bool
    content: Rect
    pitch_viewport: Rect
    scoreboard_hud: Rect
    radar_panel: Rect
    action_menu_dock: Rect
    cinema: CinemaLayout


def _fit(bounds, w, h):
    unit = min(bounds.width // w, bounds.height // h)
    return Rect(bounds.x + (bounds.width - unit * w) // 2,
                bounds.y + (bounds.height - unit * h) // 2, unit * w, unit * h)


def compute_widescreen_layout(width, height, config=None, is_rtl=False):
    config = validate_widescreen_layout_config(WidescreenLayoutConfig() if config is None else config)
    _integer(width, 1, 32768, "window width")
    _integer(height, 1, 32768, "window height")
    _boolean(is_rtl, "is_rtl")
    classic = config.mode == "Classic4x3"
    content = _fit(Rect(0, 0, width, height), 4 if classic else 16, 3 if classic else 9)
    _require(content.width >= (16 if classic else 64), "window too small for selected layout")
    shorter = min(content.width, content.height)
    margin = shorter * config.margin_permille // 1000
    gap = shorter * config.gap_permille // 1000
    inner = content.inset(margin, margin)
    score_h = max(1, inner.height * config.scoreboard_permille // 1000)
    dock_h = max(1, inner.height * config.action_dock_permille // 1000)
    if config.mode == "Widescreen16x9SideHud":
        fitted = _fit(inner, 4, 3)
        pitch = Rect(inner.x, fitted.y, fitted.width, fitted.height)
        panel_x, panel_w = pitch.right + gap, inner.width - pitch.width - gap
        score = Rect(panel_x, inner.y, panel_w, score_h)
        dock = Rect(panel_x, inner.bottom - dock_h, panel_w, dock_h)
        radar = Rect(panel_x, score.bottom + gap, panel_w, inner.height - score_h - dock_h - 2 * gap)
    else:
        score = Rect(inner.x, inner.y, inner.width, score_h)
        pitch = Rect(inner.x, score.bottom + gap, inner.width, inner.height - score_h - dock_h - 2 * gap)
        radar_w = max(1, inner.width * config.radar_permille // 1000)
        radar = Rect(inner.x, inner.bottom - dock_h, radar_w, dock_h)
        dock = Rect(radar.right + gap, radar.y, inner.width - radar_w - gap, dock_h)
    framed = config.cinema_mode == "Framed4x3WithSideArt"
    viewport = _fit(content, 4 if framed else 16, 3 if framed else 9)
    left = right = Rect()
    if framed and viewport.x > content.x:
        left = Rect(content.x, content.y, viewport.x - content.x, content.height)
        right = Rect(viewport.right, content.y, content.right - viewport.right, content.height)
    action = viewport.inset(viewport.width * config.safe_action_permille // 1000,
                            viewport.height * config.safe_action_permille // 1000)
    title = viewport.inset(viewport.width * config.safe_title_permille // 1000,
                           viewport.height * config.safe_title_permille // 1000)
    band_h = max(1, title.height * config.dialogue_permille // 1000)
    portrait_w = max(1, title.width * config.portrait_permille // 1000)
    cinema_gap = min(gap, title.width // 8)
    portrait = Rect(title.x, title.bottom - band_h, portrait_w, band_h)
    dialogue = Rect(portrait.right + cinema_gap, portrait.y,
                    title.width - portrait_w - cinema_gap, band_h)
    if is_rtl:
        pitch, score, radar, dock, portrait, dialogue = (
            rect.mirror(content) for rect in (pitch, score, radar, dock, portrait, dialogue))
    cinema = CinemaLayout(viewport, left, right, action, title, dialogue, portrait)
    return WidescreenLayout(width, height, config.mode, is_rtl, content, pitch, score, radar, dock, cinema)


def _trunc_div(numerator, denominator):
    return (1 if numerator >= 0 else -1) * (abs(numerator) // denominator)


def _sample(keys, tick, defaults, interpolated):
    previous = None
    following = None
    for key in keys:
        if key["tick"] > tick:
            following = key
            break
        previous = key
    result = dict(previous or defaults)
    if previous is not None and following is not None and previous["easing"] == "linear":
        elapsed, duration = tick - previous["tick"], following["tick"] - previous["tick"]
        for name in interpolated:
            result[name] += _trunc_div((following[name] - previous[name]) * elapsed, duration)
    result["tick"] = tick
    return result, previous is not None


def _evaluate_validated(document, tick):
    _integer(tick, 0, document["duration_ticks"] - 1, "scene tick")
    layers = []
    for track in document["layers"]:
        value, present = _sample(track["keyframes"], tick, LAYER_DEFAULT, ("x", "y", "scale_bp", "opacity_bp"))
        layers.append(dict(id=track["id"], kind=track["kind"], asset_path=track["asset_path"],
                           visible=present and value["opacity_bp"] != 0, value=value))
    value, _ = _sample(document["camera_track"], tick, CAMERA_DEFAULT,
                       ("pan_x", "pan_y", "zoom_bp", "shake_amplitude", "flash_alpha"))
    amplitude = value["shake_amplitude"]
    sx, sy = ((amplitude, 0), (0, -amplitude), (-amplitude, 0), (0, amplitude))[tick % 4]
    camera = dict(value=value, shake_x=sx, shake_y=sy,
                  resolved_pan_x=value["pan_x"] + sx, resolved_pan_y=value["pan_y"] + sy)
    bgm, events = "", []
    for cue in document["audio_cues"]:
        if cue["tick"] > tick:
            break
        if cue["bgm_cue"]:
            bgm = cue["bgm_cue"]
        if cue["tick"] == tick:
            events.append(copy.deepcopy(cue))
    dialogue = [copy.deepcopy(cue) for cue in document["dialogue_cues"]
                if cue["start_tick"] <= tick < cue["end_tick"]]
    return dict(scene_id=document["id"], tick=tick, layers=layers, camera=camera,
                active_bgm=bgm, audio_cues=events, dialogue=dialogue)


def evaluate_scene_at_tick(document, tick):
    return _evaluate_validated(validate_scene_document(document), tick)


def evaluate_character_animation_clip(clip, elapsed_ticks):
    _object(clip, ("frames", "frame_ticks", "loop"), label="animation clip")
    frames_ = _array(clip["frames"], "clip frames", 4096)
    _require(bool(frames_), "empty animation clip")
    for path in frames_:
        _asset_path(path)
    dwell = _integer(clip["frame_ticks"], 1, 0xFFFFFFFF, "frame_ticks")
    _boolean(clip["loop"], "loop")
    _integer(elapsed_ticks, 0, 0xFFFFFFFFFFFFFFFF, "elapsed_ticks")
    return _sample_clip(clip, elapsed_ticks)


def _sample_clip(clip, elapsed_ticks):
    frames_, dwell = clip["frames"], clip["frame_ticks"]
    step = elapsed_ticks // dwell
    index = step % len(frames_) if clip["loop"] else min(step, len(frames_) - 1)
    return dict(frame=frames_[index], frame_index=index, finished=not clip["loop"] and step >= len(frames_))


def _dimensions(width, height):
    _integer(width, 1, 32768, "image width")
    _integer(height, 1, 32768, "image height")
    _require(width * height <= MAX_PIXELS, "image exceeds pixel budget")


@dataclass(frozen=True)
class ImageRGBA:
    width: int
    height: int
    pixels: bytes

    def __post_init__(self):
        _dimensions(self.width, self.height)
        _require(type(self.pixels) is bytes and len(self.pixels) == self.width * self.height * 4,
                 "RGBA byte count does not match dimensions")

    def pixel(self, x, y):
        _integer(x, 0, self.width - 1, "pixel x")
        _integer(y, 0, self.height - 1, "pixel y")
        offset = (y * self.width + x) * 4
        return tuple(self.pixels[offset:offset + 4])

    def to_png(self):
        return encode_png(self)


PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def _png_chunk(kind, payload):
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)


def encode_png(image):
    """Canonical filter-0 PNG with stored DEFLATE blocks, stable across zlib versions."""
    _require(isinstance(image, ImageRGBA), "expected ImageRGBA")
    stride = image.width * 4
    raw = b"".join(b"\0" + image.pixels[y * stride:(y + 1) * stride] for y in range(image.height))
    compressed = bytearray(b"\x78\x01")
    for offset in range(0, len(raw), 65535):
        block = raw[offset:offset + 65535]
        compressed.append(1 if offset + len(block) == len(raw) else 0)
        compressed.extend(struct.pack("<HH", len(block), len(block) ^ 0xFFFF))
        compressed.extend(block)
    compressed.extend(struct.pack(">I", zlib.adler32(raw) & 0xFFFFFFFF))
    header = struct.pack(">IIBBBBB", image.width, image.height, 8, 6, 0, 0, 0)
    return PNG_SIGNATURE + _png_chunk(b"IHDR", header) + _png_chunk(b"IDAT", compressed) + _png_chunk(b"IEND", b"")


class _UnsupportedPNG(ValidationError):
    pass


def _paeth(a, b, c):
    prediction = a + b - c
    pa, pb, pc = abs(prediction - a), abs(prediction - b), abs(prediction - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c


def decode_png(data):
    """Bounded stdlib PNG decoder; rejects CRC errors, truncation and zip bombs."""
    _require(type(data) is bytes and len(data) <= MAX_IMAGE_BYTES and data.startswith(PNG_SIGNATURE), "invalid PNG signature/size")
    offset, header, palette, transparency = 8, None, None, None
    chunks, saw_idat, ended_idat, ended = [], False, False, False
    while offset < len(data):
        _require(offset + 12 <= len(data), "truncated PNG chunk")
        size = struct.unpack_from(">I", data, offset)[0]
        kind = data[offset + 4:offset + 8]
        _require(all(65 <= byte <= 90 or 97 <= byte <= 122 for byte in kind), "invalid PNG chunk name")
        end = offset + 12 + size
        _require(end <= len(data), "truncated PNG payload")
        payload = data[offset + 8:end - 4]
        crc = struct.unpack_from(">I", data, end - 4)[0]
        _require(zlib.crc32(kind + payload) & 0xFFFFFFFF == crc, "PNG CRC mismatch")
        _require(header is not None or kind == b"IHDR", "IHDR must be first")
        if kind == b"IHDR":
            _require(header is None and size == 13, "invalid/duplicate IHDR")
            header = struct.unpack(">IIBBBBB", payload)
            _dimensions(header[0], header[1])
        elif kind == b"PLTE":
            _require(not saw_idat and palette is None and 0 < size <= 768 and size % 3 == 0, "invalid PLTE")
            _require(header[3] not in (0, 4), "grayscale PNG cannot contain PLTE")
            palette = payload
        elif kind == b"tRNS":
            _require(not saw_idat and transparency is None, "invalid tRNS order")
            _require(header[3] != 3 or palette is not None, "indexed tRNS must follow PLTE")
            transparency = payload
        elif kind == b"IDAT":
            _require(not ended_idat, "noncontiguous PNG IDAT")
            chunks.append(payload)
            saw_idat = True
        elif kind == b"IEND":
            _require(size == 0 and saw_idat and end == len(data), "invalid PNG end/trailing bytes")
            ended = True
            break
        elif not kind[0] & 32:
            raise ValidationError(f"unsupported critical PNG chunk {kind!r}")
        if saw_idat and kind != b"IDAT":
            ended_idat = True
        offset = end
    _require(header is not None and ended, "incomplete PNG")
    width, height, depth, color, compression, filtering, interlace = header
    _require(compression == 0 and filtering == 0 and interlace in (0, 1), "invalid PNG methods")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color)
    valid_depths = {0: (1, 2, 4, 8, 16), 2: (8, 16), 3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}
    _require(channels is not None and depth in valid_depths[color], "invalid PNG color/depth")
    if color == 3:
        _require(palette is not None and len(palette) // 3 <= 1 << depth, "missing/oversized palette")
    if transparency is not None:
        _require((color == 0 and len(transparency) == 2) or (color == 2 and len(transparency) == 6)
                 or (color == 3 and palette is not None and 0 < len(transparency) <= len(palette) // 3),
                 "invalid PNG transparency")
    if interlace:
        raise _UnsupportedPNG("interlaced PNG requires Pillow; use a noninterlaced PNG for stdlib mode")
    stride = (width * channels * depth + 7) // 8
    expected = (stride + 1) * height
    _require(expected <= MAX_IMAGE_BYTES + height, "PNG scanline budget exceeded")
    try:
        inflater = zlib.decompressobj()
        raw = inflater.decompress(b"".join(chunks), expected + 1)
        _require(len(raw) == expected and inflater.eof and not inflater.unconsumed_tail
                 and not inflater.unused_data, "PNG decompressed length mismatch")
    except zlib.error as exc:
        raise ValidationError("invalid PNG DEFLATE data") from exc
    bpp = max(1, (channels * depth + 7) // 8)
    previous = bytearray(stride)
    output = bytearray(width * height * 4)
    transparent = struct.unpack(">H" if color == 0 else ">HHH", transparency) if transparency is not None and color in (0, 2) else None
    for y in range(height):
        start = y * (stride + 1)
        method = raw[start]
        _require(method <= 4, "unknown PNG row filter")
        row = bytearray(raw[start + 1:start + 1 + stride])
        if method:
            for x in range(stride):
                a = row[x - bpp] if x >= bpp else 0
                b = previous[x]
                c = previous[x - bpp] if x >= bpp else 0
                predictor = (a, b, (a + b) // 2, _paeth(a, b, c))[method - 1]
                row[x] = (row[x] + predictor) & 255
        if depth == 16:
            samples = [row[x] * 256 + row[x + 1] for x in range(0, stride, 2)]
        elif depth == 8:
            samples = row
        else:
            samples = [(row[(x * depth) // 8] >> (8 - depth - (x * depth) % 8)) & ((1 << depth) - 1)
                       for x in range(width)]
        maximum = (1 << depth) - 1
        for x in range(width):
            values = samples[x * channels:(x + 1) * channels]
            converted = [v * 255 // maximum for v in values]
            if color == 6:
                rgba = converted
            elif color == 2:
                rgba = converted + [0 if transparent is not None and tuple(values) == transparent else 255]
            elif color == 0:
                rgba = [converted[0]] * 3 + [0 if transparent is not None and tuple(values) == transparent else 255]
            elif color == 4:
                rgba = [converted[0]] * 3 + [converted[1]]
            else:
                index = values[0]
                _require(index * 3 + 3 <= len(palette), "palette index out of bounds")
                rgba = list(palette[index * 3:index * 3 + 3]) + [transparency[index] if transparency is not None and index < len(transparency) else 255]
            output[(y * width + x) * 4:(y * width + x + 1) * 4] = bytes(rgba)
        previous = row
    return ImageRGBA(width, height, bytes(output))


CLASSIC_QUANTIZE_PALETTE: tuple[int, ...] = (
    0x10141EFF,  # outline charcoal
    0xFFFFFFFF,  # pure white
    0xC8D4E6FF,  # cool highlight
    0x6C7A89FF,  # slate midtone
    0x1E6BD6FF,  # nankatsu blue
    0x112244FF,  # deep navy
    0x4EA8DEFF,  # sky trim
    0x9E2A2BFF,  # crimson red
    0xE63946FF,  # bright accent red
    0x2D6A4FFF,  # pitch / furano green
    0xD99A22FF,  # gold trim
    0xFFF3B0FF,  # warm cream
    0xF5C29BFF,  # light skin
    0xC98A63FF,  # shaded skin
    0x4A2E20FF,  # chestnut hair
    0x241B18FF,  # dark hair
)


def _normalize_palette_color(value):
    if isinstance(value, str):
        token = value.strip()
        if token.startswith("#"):
            token = token[1:]
        elif token.lower().startswith("0x"):
            token = token[2:]
        if len(token) == 6:
            return (int(token, 16) << 8) | 0xFF
        _require(len(token) == 8, f"palette hex color must be 6 or 8 hex digits: {value!r}")
        return int(token, 16)
    _require(not isinstance(value, bool) and isinstance(value, int) and 0 <= value <= 0xFFFFFFFF,
             f"palette color must be uint32 RRGGBBAA: {value!r}")
    return value


def resolve_quantize_palette(palette=None):
    """Resolve None, a mapping, or a sequence of RRGGBBAA ints/hex strings into non-transparent RGBA tuples."""
    if palette is None:
        raw_colors = CLASSIC_QUANTIZE_PALETTE
    elif isinstance(palette, dict):
        raw_colors = list(palette.values())
    elif isinstance(palette, (list, tuple, set)):
        raw_colors = list(palette)
    else:
        raise ValidationError("palette must be None, a mapping, or a list/tuple of RRGGBBAA colors")

    resolved = []
    seen = set()
    for item in raw_colors:
        packed = _normalize_palette_color(item)
        r = (packed >> 24) & 0xFF
        g = (packed >> 16) & 0xFF
        b = (packed >> 8) & 0xFF
        a = packed & 0xFF
        if a == 0:
            continue
        rgba = (r, g, b, a)
        if rgba not in seen:
            seen.add(rgba)
            resolved.append(rgba)
    _require(bool(resolved), "quantize palette must contain at least one non-transparent color")
    return tuple(resolved)


def quantize_rgba_image(image, palette=None, *, target_size=None, alpha_threshold=128):
    """Downsample (optional) and nearest-color quantize an ImageRGBA to a Classic/NES palette."""
    _require(isinstance(image, ImageRGBA), "expected ImageRGBA")
    _integer(alpha_threshold, 1, 255, "alpha_threshold")
    colors = resolve_quantize_palette(palette)

    if target_size is None:
        tw, th = image.width, image.height
    elif isinstance(target_size, int) and not isinstance(target_size, bool):
        tw = th = target_size
    elif isinstance(target_size, (tuple, list)) and len(target_size) == 2:
        tw, th = target_size
    else:
        raise ValidationError("target_size must be None, int, or (width, height)")
    _integer(tw, 1, 256, "target width")
    _integer(th, 1, 256, "target height")

    src = image.pixels
    sw, sh = image.width, image.height
    out = bytearray(tw * th * 4)

    for ty in range(th):
        y0 = (ty * sh) // th
        y1 = max(y0 + 1, ((ty + 1) * sh) // th)
        for tx in range(tw):
            x0 = (tx * sw) // tw
            x1 = max(x0 + 1, ((tx + 1) * sw) // tw)
            sum_r = sum_g = sum_b = sum_a = count = opaque_count = 0
            for sy in range(y0, y1):
                row_off = sy * sw * 4
                for sx in range(x0, x1):
                    off = row_off + sx * 4
                    a = src[off + 3]
                    sum_a += a
                    count += 1
                    if a >= alpha_threshold:
                        sum_r += src[off]
                        sum_g += src[off + 1]
                        sum_b += src[off + 2]
                        opaque_count += 1
            dst_off = (ty * tw + tx) * 4
            if count == 0 or opaque_count == 0 or (sum_a // count) < alpha_threshold:
                out[dst_off:dst_off + 4] = b"\x00\x00\x00\x00"
                continue
            ar = sum_r // opaque_count
            ag = sum_g // opaque_count
            ab = sum_b // opaque_count
            best = colors[0]
            best_dist = 1 << 30
            for c in colors:
                dr = ar - c[0]
                dg = ag - c[1]
                db = ab - c[2]
                dist = dr * dr + dg * dg + db * db
                if dist < best_dist:
                    best_dist = dist
                    best = c
            out[dst_off:dst_off + 4] = bytes((best[0], best[1], best[2], 255))

    packed_palette = [(c[0] << 24) | (c[1] << 16) | (c[2] << 8) | c[3] for c in colors]
    return ImageRGBA(tw, th, bytes(out)), packed_palette


def _decode_image(data, allow_pillow):
    if data.startswith(PNG_SIGNATURE):
        try:
            return decode_png(data)
        except _UnsupportedPNG:
            if not allow_pillow:
                raise
    _require(allow_pillow, "non-PNG/interlaced assets require Pillow; use PNG in pure-Python mode")
    try:
        from PIL import Image
        with Image.open(io.BytesIO(data)) as source:
            _dimensions(*source.size)
            source.seek(0)  # Animated files have an explicit, deterministic first frame.
            return ImageRGBA(source.width, source.height, source.convert("RGBA").tobytes())
    except ImportError as exc:
        raise ValidationError("Pillow unavailable; noninterlaced PNG assets always work") from exc
    except (OSError, ValueError, SyntaxError, Image.DecompressionBombError) as exc:
        raise ValidationError(f"cannot decode image: {exc}") from exc


class _Canvas:
    def __init__(self, width, height, color=(0, 0, 0, 255)):
        _dimensions(width, height)
        self.width, self.height = width, height
        self.pixels = bytearray(bytes(color) * (width * height))

    def image(self):
        return ImageRGBA(self.width, self.height, bytes(self.pixels))

    def fill(self, rect, color):
        x0, y0, x1, y1 = max(0, rect.x), max(0, rect.y), min(self.width, rect.right), min(self.height, rect.bottom)
        if x0 >= x1 or y0 >= y1:
            return
        line = bytes(color) * (x1 - x0)
        for y in range(y0, y1):
            start = (y * self.width + x0) * 4
            self.pixels[start:start + len(line)] = line

    def blend_pixel(self, x, y, rgba, opacity=10000):
        alpha = (rgba[3] * opacity + 5000) // 10000
        if not alpha:
            return
        offset = (y * self.width + x) * 4
        if alpha == 255:
            self.pixels[offset:offset + 4] = bytes(rgba[:3]) + b"\xff"
            return
        # Canvas is opaque throughout. Integer source-over with nearest rounding.
        for channel in range(3):
            self.pixels[offset + channel] = (rgba[channel] * alpha + self.pixels[offset + channel] * (255 - alpha) + 127) // 255

    def blit(self, image, dest, clip=None, opacity=10000, flip_x=False, flip_y=False, source=None):
        clip = clip or Rect(0, 0, self.width, self.height)
        source = source or Rect(0, 0, image.width, image.height)
        x0, y0 = max(0, dest.x, clip.x), max(0, dest.y, clip.y)
        x1, y1 = min(self.width, dest.right, clip.right), min(self.height, dest.bottom, clip.bottom)
        if dest.width <= 0 or dest.height <= 0 or x0 >= x1 or y0 >= y1:
            return
        indices = [min(source.width - 1, (x - dest.x) * source.width // dest.width) for x in range(x0, x1)]
        if flip_x:
            indices = [source.width - 1 - x for x in indices]
        for y in range(y0, y1):
            sy = min(source.height - 1, (y - dest.y) * source.height // dest.height)
            if flip_y:
                sy = source.height - 1 - sy
            base = ((source.y + sy) * image.width + source.x) * 4
            for x, sx in zip(range(x0, x1), indices):
                offset = base + sx * 4
                self.blend_pixel(x, y, image.pixels[offset:offset + 4], opacity)


# Original compact 5x7 preview glyphs. Lowercase uses the uppercase design.
_FONT_ROWS = {
    " ": "00 00 00 00 00 00 00", "?": "0e 11 01 02 04 00 04",
    "A": "0e 11 11 1f 11 11 11", "B": "1e 11 11 1e 11 11 1e",
    "C": "0e 11 10 10 10 11 0e", "D": "1e 11 11 11 11 11 1e",
    "E": "1f 10 10 1e 10 10 1f", "F": "1f 10 10 1e 10 10 10",
    "G": "0e 11 10 17 11 11 0f", "H": "11 11 11 1f 11 11 11",
    "I": "0e 04 04 04 04 04 0e", "J": "07 02 02 02 12 12 0c",
    "K": "11 12 14 18 14 12 11", "L": "10 10 10 10 10 10 1f",
    "M": "11 1b 15 15 11 11 11", "N": "11 19 15 13 11 11 11",
    "O": "0e 11 11 11 11 11 0e", "P": "1e 11 11 1e 10 10 10",
    "Q": "0e 11 11 11 15 12 0d", "R": "1e 11 11 1e 14 12 11",
    "S": "0f 10 10 0e 01 01 1e", "T": "1f 04 04 04 04 04 04",
    "U": "11 11 11 11 11 11 0e", "V": "11 11 11 11 11 0a 04",
    "W": "11 11 11 15 15 15 0a", "X": "11 11 0a 04 0a 11 11",
    "Y": "11 11 0a 04 04 04 04", "Z": "1f 01 02 04 08 10 1f",
    "0": "0e 11 13 15 19 11 0e", "1": "04 0c 04 04 04 04 0e",
    "2": "0e 11 01 02 04 08 1f", "3": "1e 01 01 0e 01 01 1e",
    "4": "02 06 0a 12 1f 02 02", "5": "1f 10 10 1e 01 01 1e",
    "6": "0e 10 10 1e 11 11 0e", "7": "1f 01 02 04 08 08 08",
    "8": "0e 11 11 0e 11 11 0e", "9": "0e 11 11 0f 01 01 0e",
    ".": "00 00 00 00 00 06 06", ",": "00 00 00 00 06 06 04",
    ":": "00 06 06 00 06 06 00", "!": "04 04 04 04 04 00 04",
    "-": "00 00 00 1f 00 00 00", "+": "00 04 04 1f 04 04 00",
    "/": "01 02 02 04 08 08 10", "(": "02 04 08 08 08 04 02",
    ")": "08 04 02 02 02 04 08", "[": "0e 08 08 08 08 08 0e",
    "]": "0e 02 02 02 02 02 0e", "'": "04 04 00 00 00 00 00",
    '"': "0a 0a 00 00 00 00 00", "=": "00 00 1f 00 1f 00 00",
    "_": "00 00 00 00 00 00 1f", "#": "0a 1f 0a 0a 1f 0a 00",
    ">": "10 08 04 02 04 08 10", "<": "01 02 04 08 04 02 01",
}
_FONT = {key: tuple(int(row, 16) for row in rows.split()) for key, rows in _FONT_ROWS.items()}


def _visual_clusters(text, rtl):
    clusters = []
    for char in text:
        if unicodedata.combining(char) and clusters:
            clusters[-1] += char
        else:
            clusters.append(char)
    if not rtl:
        return clusters
    # A bounded preview fallback; RAQM supplies the full Unicode bidi algorithm.
    runs = []
    for cluster in clusters:
        ltr = unicodedata.bidirectional(cluster[0]) in ("L", "EN", "AN")
        if runs and runs[-1][0] == ltr:
            runs[-1][1].append(cluster)
        else:
            runs.append((ltr, [cluster]))
    return [cluster for ltr, run in reversed(runs) for cluster in (run if ltr else reversed(run))]


def _glyph(cluster):
    if len(cluster) == 1 and cluster.upper() in _FONT:
        return _FONT[cluster.upper()], 5
    # Visible Unicode scalar tile, with 3x5 hex digits in two rows.
    digits = f"{ord(cluster[0]):06X}"
    small = {"0": (7, 5, 5, 5, 7), "1": (2, 6, 2, 2, 7), "2": (7, 1, 7, 4, 7),
             "3": (7, 1, 7, 1, 7), "4": (5, 5, 7, 1, 1), "5": (7, 4, 7, 1, 7),
             "6": (7, 4, 7, 5, 7), "7": (7, 1, 2, 2, 2), "8": (7, 5, 7, 5, 7),
             "9": (7, 5, 7, 1, 7), "A": (2, 5, 7, 5, 5), "B": (6, 5, 6, 5, 6),
             "C": (7, 4, 4, 4, 7), "D": (6, 5, 5, 5, 6), "E": (7, 4, 6, 4, 7), "F": (7, 4, 6, 4, 4)}
    rows = [0x1FFF] + [0x1001] * 11 + [0x1FFF]
    for index, digit in enumerate(digits):
        for y, bits in enumerate(small[digit]):
            rows[1 + index // 3 * 6 + y] |= bits << (9 - index % 3 * 4)
    return tuple(rows), 13


def _builtin_text(canvas, text, rect, color, rtl=False, scale=1):
    if rect.width < 1 or rect.height < 1:
        return
    lines, current, current_width = [], [], 0
    for char in text.replace("\r\n", "\n").replace("\r", "\n").replace("\t", "    "):
        if char == "\n":
            lines.append(current)
            current, current_width = [], 0
            continue
        width = (_glyph(char)[1] + 1) * scale
        if current and current_width + width > rect.width:
            lines.append(current)
            current, current_width = [], 0
        current.append(char)
        current_width += width
        if len(lines) > rect.height // (8 * scale):
            break
    lines.append(current)
    y = rect.y
    for line in lines:
        visual = _visual_clusters("".join(line), rtl)
        glyphs = [_glyph(cluster) for cluster in visual]
        height = max((len(rows) for rows, _ in glyphs), default=7) * scale
        if y + height > rect.bottom:
            break
        width = sum((w + 1) * scale for _, w in glyphs)
        x = rect.right - width if rtl else rect.x
        for rows, w in glyphs:
            for gy, bits in enumerate(rows):
                for gx in range(w):
                    if bits & (1 << (w - 1 - gx)):
                        pixel = Rect(max(x + gx * scale, rect.x), max(y + gy * scale, rect.y), scale, scale)
                        if x + gx * scale >= rect.x and pixel.right <= rect.right:
                            canvas.fill(pixel, color)
            x += (w + 1) * scale
        y += height + scale


def _round_fraction(value):
    return (value.numerator * 2 + value.denominator) // (value.denominator * 2)


class SceneRenderer:
    """Owned scene/catalog snapshots; arbitrary tick order gives identical frames."""

    def __init__(self, document, catalog=None, layout_config=None, *, width=640, height=480,
                 is_rtl=False, language="en", asset_root=".", allow_pillow=True,
                 placeholders=False, frame_size=None, sprite_sheets=None, font_path=None,
                 staged_assets=None):
        self._document = copy.deepcopy(validate_scene_document(document))
        catalog = {"version": 1, "characters": []} if catalog is None else catalog
        self._characters = {p["id"]: copy.deepcopy(p) for p in validate_character_asset_catalog(catalog)["characters"]}
        if type(layout_config) is dict:
            _object(layout_config, (field.name for field in fields(WidescreenLayoutConfig)), label="layout config")
            layout_config = WidescreenLayoutConfig(**layout_config)
        _dimensions(width, height)
        self.layout = compute_widescreen_layout(width, height, layout_config, is_rtl)
        _require(type(language) is str and language in LANGUAGES, "invalid language")
        self.width, self.height, self.language = width, height, language
        self.asset_root = Path(asset_root).resolve()
        _require(self.asset_root.is_dir(), "asset root must be an existing directory")
        self.allow_pillow = _boolean(allow_pillow, "allow_pillow")
        self.placeholders = _boolean(placeholders, "placeholders")
        self.frame_size = self._frame_size(frame_size) if frame_size is not None else None
        _require(sprite_sheets is None or type(sprite_sheets) is dict, "sprite_sheets must be a mapping")
        self.sprite_sheets = {}
        for path, size in (sprite_sheets or {}).items():
            self.sprite_sheets[_asset_path(path)] = self._frame_size(size)
        self._staged_assets = {}
        if staged_assets is not None:
            _require(isinstance(staged_assets, dict), "staged_assets must be a mapping")
            for spath, sdata in staged_assets.items():
                if isinstance(spath, str) and isinstance(sdata, (bytes, bytearray)):
                    self._staged_assets[_asset_path(spath)] = bytes(sdata)
        self._images = {}
        self._cached_pixels = 0
        self._source_paths = set()
        self._font = None
        if font_path is not None:
            _require(allow_pillow, "--font requires Pillow")
            try:
                from PIL import ImageFont, features
                if language == "ar":
                    _require(features.check_feature("raqm"), "shaped Arabic requires Pillow with RAQM")
                size = max(8, self.layout.cinema.viewport.height // 24)
                self._font = ImageFont.truetype(str(font_path), size)
            except (ImportError, OSError) as exc:
                raise ValidationError(f"cannot load Pillow font: {exc}") from exc

    @staticmethod
    def _frame_size(size):
        _require(type(size) in (tuple, list) and len(size) == 2, "frame size must be (width,height)")
        _dimensions(size[0], size[1])
        return tuple(size)

    @property
    def duration_ticks(self):
        return self._document["duration_ticks"]

    def evaluate(self, tick):
        return _evaluate_validated(self._document, tick)

    def _asset_for(self, layer, tick, first_tick):
        path = layer["asset_path"]
        match = re.fullmatch(r"character:(0|[1-9][0-9]{0,9}):(field|portrait|cinema):([A-Za-z0-9_-]+)", layer["id"])
        if match is None:
            return path
        identifier, category, slot = match.groups()
        profile = self._characters.get(int(identifier), {})
        if category == "field":
            _require(slot in ACTIONS, "invalid catalog animation binding")
            clip = profile.get("field_clips", {}).get(slot)
            if clip is not None:
                return _sample_clip(clip, tick - first_tick)["frame"]
        elif category == "portrait":
            _require(slot in EXPRESSIONS, "invalid catalog portrait binding")
            portraits = profile.get("portraits", {})
            return portraits.get(slot, portraits.get("neutral", path))
        else:
            return profile.get("cinema_layers", {}).get(slot, path)
        return path

    def _load_asset(self, path, kind):
        # Resolve every lookup, even cache hits: a changed symlink must not bypass containment.
        candidate = (self.asset_root / path).resolve()
        _require(candidate.is_relative_to(self.asset_root), "asset escapes root through symlink/junction")
        _require(candidate.suffix.lower() in IMAGE_EXTENSIONS, "catalog visual is not an image")
        cache_key = (path, kind)
        if cache_key in self._images:
            return self._images[cache_key]
        if path in self._staged_assets:
            data = self._staged_assets[path]
            _require(len(data) <= MAX_IMAGE_BYTES, "image file exceeds byte budget")
            result = _decode_image(data, self.allow_pillow)
        elif not candidate.is_file():
            _require(self.placeholders, f"missing image asset: {path}")
            digest = hashlib.sha256(path.encode("ascii")).digest()
            size = (320, 240) if kind == "background" else (32, 48) if kind == "character_sprite" else (64, 64)
            canvas = _Canvas(*size, tuple(48 + byte % 160 for byte in digest[:3]) + (255,))
            for y in range(0, size[1], 8):
                for x in range(0, size[0], 8):
                    if (x // 8 + y // 8) % 2:
                        canvas.fill(Rect(x, y, min(8, size[0] - x), min(8, size[1] - y)), (32, 32, 40, 255))
            result = canvas.image()
        else:
            try:
                with candidate.open("rb") as stream:
                    data = stream.read(MAX_IMAGE_BYTES + 1)
            except OSError as exc:
                raise ValidationError(f"cannot read image {path}: {exc}") from exc
            _require(len(data) <= MAX_IMAGE_BYTES, "image file exceeds byte budget")
            result = _decode_image(data, self.allow_pillow)
            self._source_paths.add(candidate)
        pixels = result.width * result.height
        _require(self._cached_pixels + pixels <= MAX_CACHED_PIXELS, "asset cache exceeds pixel budget")
        self._cached_pixels += pixels
        self._images[cache_key] = result
        return result

    def _prepare(self, snapshot):
        prepared = []
        for layer, track in zip(snapshot["layers"], self._document["layers"]):
            if not layer["visible"]:
                continue
            path = self._asset_for(layer, snapshot["tick"], track["keyframes"][0]["tick"])
            image = self._load_asset(path, layer["kind"])
            size = self.sprite_sheets.get(path, self.frame_size)
            index = layer["value"]["frame_index"]
            if size is not None:
                w, h = size
                _require(image.width % w == 0 and image.height % h == 0, "sprite sheet is not divisible by frame size")
                columns, rows = image.width // w, image.height // h
                _require(index < columns * rows, "sprite frame_index exceeds sheet bounds")
                source = Rect(index % columns * w, index // columns * h, w, h)
            else:
                _require(index == 0, "nonzero frame_index requires --frame-size or sprite_sheets")
                source = Rect(0, 0, image.width, image.height)
            prepared.append((layer["value"], image, source))
        return prepared

    def _text(self, canvas, text, rect, color):
        rtl = self.language == "ar"
        if self._font is None:
            _builtin_text(canvas, text, rect, color, rtl, max(1, self.layout.cinema.viewport.height // 240))
            return
        from PIL import Image, ImageDraw
        # Draw on an isolated, clipped UI surface; line widths use the selected font.
        image = Image.new("RGBA", (rect.width, rect.height))
        draw = ImageDraw.Draw(image)
        kwargs = {"direction": "rtl" if rtl else "ltr", "language": self.language} if rtl else {}
        lines, line = [], ""
        for char in text.replace("\r", "").replace("\t", "    "):
            if char == "\n":
                lines.append(line)
                line = ""
            elif line and draw.textlength(line + char, font=self._font, **kwargs) > rect.width:
                lines.append(line)
                line = char
            else:
                line += char
            if len(lines) > rect.height:
                break
        lines.append(line)
        line_h = sum(self._font.getmetrics()) + 1
        for index, line in enumerate(lines):
            if index * line_h >= rect.height:
                break
            draw.text((rect.width if rtl else 0, index * line_h), line, font=self._font,
                      fill=color, anchor="rt" if rtl else "lt", **kwargs)
        canvas.blit(ImageRGBA(rect.width, rect.height, image.tobytes()), rect, rect)

    def _resolve_dialogue_portrait(self, snapshot, cue, portrait_rect):
        target_size = max(16, min(256, min(portrait_rect.width, portrait_rect.height)))
        for layer in reversed(snapshot.get("layers", [])):
            if not layer.get("visible") or layer.get("kind") != "portrait":
                continue
            match = re.fullmatch(r"character:(0|[1-9][0-9]{0,9}):portrait:([A-Za-z0-9_-]+)", layer["id"])
            if match is not None:
                cid, expr = int(match.group(1)), match.group(2)
                if expr in EXPRESSIONS:
                    profile = self._characters.get(cid)
                    if profile is not None:
                        return render_character_thumbnail_rgba(
                            profile, self.asset_root, expression=expr, size=target_size,
                            show_swatches=False, allow_pillow=self.allow_pillow,
                            staged_assets=self._staged_assets,
                        )
            path = layer.get("asset_path", "")
            if path and (path in self._staged_assets or (self.asset_root / path).is_file()):
                return self._load_asset(path, "portrait")
        speaker = cue.get("speaker", {})
        speaker_names = {str(speaker.get(lang, "")).strip().casefold() for lang in LANGUAGES if speaker.get(lang, "").strip()}
        if speaker_names:
            cam = snapshot.get("camera", {}).get("value", {})
            expr = "shouting" if (cam.get("flash_alpha", 0) > 0 or cam.get("shake_amplitude", 0) > 0) else "determined"
            for cid in sorted(self._characters):
                profile = self._characters[cid]
                names = profile.get("names", {})
                if any(str(names.get(lang, "")).strip().casefold() in speaker_names for lang in LANGUAGES):
                    return render_character_thumbnail_rgba(
                        profile, self.asset_root, expression=expr, size=target_size,
                        show_swatches=False, allow_pillow=self.allow_pillow,
                        staged_assets=self._staged_assets,
                    )
        return None

    def render_frame(self, tick):
        snapshot = self.evaluate(tick)
        prepared = self._prepare(snapshot)
        canvas = _Canvas(self.width, self.height)
        cinema, camera = self.layout.cinema, snapshot["camera"]
        for rect in (cinema.side_art_left, cinema.side_art_right):
            canvas.fill(rect, (18, 22, 36, 255))
        canvas.fill(cinema.viewport, (8, 12, 20, 255))
        unit = Fraction(cinema.viewport.height, 240) * Fraction(camera["value"]["zoom_bp"], 10000)
        center_x = Fraction(cinema.viewport.x * 2 + cinema.viewport.width, 2)
        center_y = Fraction(cinema.viewport.y * 2 + cinema.viewport.height, 2)
        for value, image, source in prepared:
            x = _round_fraction(center_x + (value["x"] - 160 - camera["resolved_pan_x"]) * unit)
            y = _round_fraction(center_y + (value["y"] - 120 - camera["resolved_pan_y"]) * unit)
            scale = unit * Fraction(value["scale_bp"], 10000)
            w, h = max(1, _round_fraction(source.width * scale)), max(1, _round_fraction(source.height * scale))
            canvas.blit(image, Rect(x, y, w, h), cinema.viewport, value["opacity_bp"],
                        value["flip_x"], value["flip_y"], source)
        flash = camera["value"]["flash_alpha"]
        if flash:
            rect = cinema.viewport
            if flash == 10000:
                canvas.fill(rect, (255, 255, 255, 255))
            else:
                for y in range(rect.y, rect.bottom):
                    for x in range(rect.x, rect.right):
                        canvas.blend_pixel(x, y, (255, 255, 255, 255), flash)
        for cue in snapshot["dialogue"]:
            box, portrait = cinema.dialogue, cinema.portrait
            canvas.fill(box, (218, 226, 242, 255))
            canvas.fill(box.inset(1, 1), (16, 24, 40, 255))
            canvas.fill(portrait, (30, 44, 66, 255))
            portrait_img = self._resolve_dialogue_portrait(snapshot, cue, portrait)
            if portrait_img is not None:
                canvas.fill(portrait, (218, 226, 242, 255))
                inner_portrait = portrait.inset(1, 1)
                if inner_portrait.width > 0 and inner_portrait.height > 0:
                    canvas.blit(portrait_img, inner_portrait, portrait)
            padding = max(1, cinema.viewport.height // 80)
            interior = box.inset(padding, padding)
            if interior.width > 0 and interior.height > 0:
                speaker = cue["speaker"][self.language]
                content = (speaker + ":\n" if speaker else "") + cue["text"][self.language]
                for index, choice in enumerate(cue["choices"], 1):
                    content += f"\n{index}. " + choice["label"][self.language]
                self._text(canvas, content, interior, (248, 248, 240, 255))
        return canvas.image()

    def render_png(self, tick):
        return self.render_frame(tick).to_png()

    def _guard_output_paths(self, paths, extra_inputs=()):
        inputs = self._source_paths | {Path(path).resolve() for path in extra_inputs if path is not None}
        for path in map(Path, paths):
            resolved = path.resolve()
            _require(resolved not in inputs, f"output would overwrite an input: {path}")
            if path.exists():
                _require(not any(path.samefile(source) for source in inputs if source.exists()),
                         f"output is a hard link to an input: {path}")

    def ticks(self, start=0, end=None, step=1):
        end = self.duration_ticks if end is None else end
        _integer(start, 0, self.duration_ticks - 1, "start tick")
        _integer(end, start + 1, self.duration_ticks, "end tick")
        _integer(step, 1, 1000000000, "tick step")
        ticks = range(start, end, step)
        _require(len(ticks) <= MAX_EXPORT_FRAMES, "export exceeds frame budget; increase --step")
        return ticks

    def _sheet_spec(self, ticks, columns, padding, labels):
        selected = []
        for tick in ticks:
            _integer(tick, 0, self.duration_ticks - 1, "sheet tick")
            selected.append(tick)
            _require(len(selected) <= MAX_EXPORT_FRAMES, "sheet exceeds frame budget")
        _require(bool(selected), "empty contact sheet")
        _integer(columns, 1, MAX_EXPORT_FRAMES, "sheet columns")
        _integer(padding, 0, 1024, "sheet padding")
        _boolean(labels, "sheet labels")
        columns = min(columns, len(selected))
        rows = (len(selected) + columns - 1) // columns
        label_h = 10 if labels else 0
        w = columns * self.width + (columns + 1) * padding
        h = rows * (self.height + label_h) + (rows + 1) * padding
        _dimensions(w, h)
        return selected, columns, padding, label_h, w, h

    def render_contact_sheet(self, ticks, *, columns=4, padding=4, labels=True):
        selected, columns, padding, label_h, w, h = self._sheet_spec(ticks, columns, padding, labels)
        canvas = _Canvas(w, h, (24, 28, 36, 255))
        for index, tick in enumerate(selected):
            x = padding + index % columns * (self.width + padding)
            y = padding + index // columns * (self.height + label_h + padding)
            # All frames are opaque and unscaled; copy rows rather than reblend.
            frame = self.render_frame(tick)
            for row in range(self.height):
                start = ((y + row) * w + x) * 4
                canvas.pixels[start:start + self.width * 4] = frame.pixels[row * self.width * 4:(row + 1) * self.width * 4]
            if label_h:
                _builtin_text(canvas, f"TICK {tick}", Rect(x, y + self.height + 1, self.width, 8), (230, 234, 242, 255))
        return canvas.image()

    def export_frames(self, output_dir, start=0, end=None, step=1, *, contact_sheet=None,
                      columns=4, padding=4, labels=True):
        selected = self.ticks(start, end, step)
        paths = [Path(output_dir) / f"frame_{tick:010d}.png" for tick in selected]
        if contact_sheet is not None:
            self._sheet_spec(selected, columns, padding, labels)
            _require(Path(contact_sheet).resolve() not in {path.resolve() for path in paths},
                     "contact sheet would overwrite a frame")
        # Catch invalid assets/sheet indices at ANY selected tick before writing.
        for tick in selected:
            self._prepare(self.evaluate(tick))
        self._guard_output_paths(paths + ([Path(contact_sheet)] if contact_sheet is not None else []))
        for path, tick in zip(paths, selected):
            _atomic_write(path, self.render_png(tick))
        if contact_sheet is not None:
            _atomic_write(contact_sheet, self.render_contact_sheet(selected, columns=columns, padding=padding, labels=labels).to_png())
        return paths


def _atomic_write(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(prefix=".scene-", suffix=".tmp", dir=path.parent, delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(data)
        os.replace(temporary, path)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()


def _size_argument(value):
    match = re.fullmatch(r"([1-9][0-9]{0,4})[xX]([1-9][0-9]{0,4})", value)
    if match is None:
        raise argparse.ArgumentTypeError("expected WIDTHxHEIGHT")
    return tuple(int(part) for part in match.groups())


DEFAULT_CHARACTER_PALETTE = {
    "jersey": 0x1E6BD6FF,
    "trim": 0xFFFFFFFF,
    "shorts": 0x112244FF,
    "skin": 0xF5C29BFF,
    "hair": 0x241B18FF,
    "bg": 0x101C2EFF,
}

_PORTRAIT_GRID_16X16 = (
    "................",
    "....HHHHHHHH....",
    "...HHHHHHHHHH...",
    "..HHHHHHHHHHHH..",
    "..HHHSSSSSSHHH..",
    "..HHSSSSSSSSHH..",
    "..HHSSSSSSSSHH..",
    "..HHSSSSSSSSHH..",
    "...HSSSSSSSSS...",
    "....SSSSSSSS....",
    "...TTJJJJJJTT...",
    "..JJJJTTTTJJJJ..",
    "..JJJJJJJJJJJJ..",
    "..JJJJJJJJJJJJ..",
    "...RRRRRRRRRR...",
    "................",
)


def rgba_u32_to_tuple(color):
    _integer(color, 0, 0xFFFFFFFF, "RRGGBBAA color")
    return ((color >> 24) & 0xFF, (color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF)


def tuple_to_rgba_u32(rgba):
    _require(type(rgba) in (tuple, list) and len(rgba) == 4, "RGBA tuple must have 4 channels")
    r, g, b, a = (_integer(int(ch), 0, 255, "RGBA channel") for ch in rgba)
    return (r << 24) | (g << 16) | (b << 8) | a


def apply_palette_swap(image, source_palette, target_palette):
    """Return a new ImageRGBA with source_palette RRGGBBAA entries swapped to target_palette."""
    _require(isinstance(image, ImageRGBA), "expected ImageRGBA")
    _require(isinstance(source_palette, dict) and isinstance(target_palette, dict), "expected palette dicts")
    mapping = {}
    for key, src_color in source_palette.items():
        if key in target_palette:
            src_rgba = bytes(rgba_u32_to_tuple(src_color))
            dst_rgba = bytes(rgba_u32_to_tuple(target_palette[key]))
            mapping[src_rgba] = dst_rgba
    if not mapping:
        return image
    out = bytearray(image.pixels)
    for offset in range(0, len(out), 4):
        key = bytes(out[offset:offset + 4])
        replacement = mapping.get(key)
        if replacement is not None:
            out[offset:offset + 4] = replacement
    return ImageRGBA(image.width, image.height, bytes(out))


def _resolve_character_palette(profile, palette_override=None):
    resolved = dict(DEFAULT_CHARACTER_PALETTE)
    raw = profile.get("kit_palette", {}) if isinstance(profile, dict) else {}
    if isinstance(raw, dict):
        for key, value in raw.items():
            if type(value) is int and 0 <= value <= 0xFFFFFFFF:
                resolved[key] = value
    if palette_override:
        for key, value in palette_override.items():
            resolved[key] = _integer(value, 0, 0xFFFFFFFF, f"palette {key}")
    return resolved


def _synthesize_pixel_portrait(palette, expression):
    bg = rgba_u32_to_tuple(palette["bg"])
    hair = rgba_u32_to_tuple(palette["hair"])
    skin = rgba_u32_to_tuple(palette["skin"])
    jersey = rgba_u32_to_tuple(palette["jersey"])
    trim = rgba_u32_to_tuple(palette["trim"])
    shorts = rgba_u32_to_tuple(palette["shorts"])
    ink = (20, 20, 28, 255)
    mouth_col = (196, 72, 72, 255)
    sweat = (120, 210, 255, 255)

    lut = {".": bg, "H": hair, "S": skin, "J": jersey, "T": trim, "R": shorts}
    canvas = _Canvas(16, 16, bg)
    for y, row in enumerate(_PORTRAIT_GRID_16X16):
        for x, ch in enumerate(row):
            if ch != ".":
                canvas.fill(Rect(x, y, 1, 1), lut[ch])

    # Eyes (row 6) + eyebrows (row 5) + mouth (row 8) per expression.
    if expression == "exhausted":
        canvas.fill(Rect(5, 6, 2, 1), ink)
        canvas.fill(Rect(9, 6, 2, 1), ink)
        canvas.fill(Rect(12, 4, 1, 2), sweat)
        canvas.fill(Rect(7, 8, 2, 1), ink)
    elif expression == "determined":
        canvas.fill(Rect(5, 5, 2, 1), hair)
        canvas.fill(Rect(9, 5, 2, 1), hair)
        canvas.fill(Rect(5, 6, 1, 1), ink)
        canvas.fill(Rect(10, 6, 1, 1), ink)
        canvas.fill(Rect(7, 8, 2, 1), ink)
    elif expression == "shocked":
        canvas.fill(Rect(5, 6, 1, 2), ink)
        canvas.fill(Rect(10, 6, 1, 2), ink)
        canvas.fill(Rect(7, 8, 2, 1), mouth_col)
    elif expression == "shouting":
        canvas.fill(Rect(5, 5, 2, 1), hair)
        canvas.fill(Rect(9, 5, 2, 1), hair)
        canvas.fill(Rect(5, 6, 1, 1), ink)
        canvas.fill(Rect(10, 6, 1, 1), ink)
        canvas.fill(Rect(6, 8, 4, 1), mouth_col)
    elif expression == "smiling":
        canvas.fill(Rect(5, 6, 1, 1), ink)
        canvas.fill(Rect(10, 6, 1, 1), ink)
        canvas.fill(Rect(6, 8, 4, 1), trim)
    else:  # neutral
        canvas.fill(Rect(5, 6, 1, 1), ink)
        canvas.fill(Rect(10, 6, 1, 1), ink)
        canvas.fill(Rect(7, 8, 2, 1), ink)
    return canvas.image()


CLASSIC_SHADER_PRESETS: dict[str, dict[str, Any]] = {
    "crisp_pixel": {
        "id": "crisp_pixel",
        "scanline_strength": 0.0,
        "mask_strength": 0.0,
        "curvature": 0.0,
        "bloom_strength": 0.0,
        "gamma": 2.2,
        "saturation": 1.0,
        "warmth": 0.0,
        "vignette_strength": 0.0,
    },
    "crt_scanlines": {
        "id": "crt_scanlines",
        "scanline_strength": 0.45,
        "mask_strength": 0.15,
        "curvature": 0.06,
        "bloom_strength": 0.18,
        "gamma": 2.2,
        "saturation": 1.05,
        "warmth": 0.05,
        "vignette_strength": 0.15,
    },
    "crt_aperture_grille": {
        "id": "crt_aperture_grille",
        "scanline_strength": 0.35,
        "mask_strength": 0.35,
        "curvature": 0.04,
        "bloom_strength": 0.22,
        "gamma": 2.2,
        "saturation": 1.1,
        "warmth": 0.08,
        "vignette_strength": 0.12,
    },
    "ntsc_warm": {
        "id": "ntsc_warm",
        "scanline_strength": 0.25,
        "mask_strength": 0.1,
        "curvature": 0.05,
        "bloom_strength": 0.25,
        "gamma": 2.2,
        "saturation": 1.15,
        "warmth": 0.35,
        "vignette_strength": 0.18,
    },
    "lcd_handheld": {
        "id": "lcd_handheld",
        "scanline_strength": 0.2,
        "mask_strength": 0.45,
        "curvature": 0.0,
        "bloom_strength": 0.05,
        "gamma": 2.2,
        "saturation": 0.95,
        "warmth": -0.05,
        "vignette_strength": 0.05,
    },
}

_SHADER_BOUNDS: dict[str, tuple[float, float]] = {
    "scanline_strength": (0.0, 1.0),
    "mask_strength": (0.0, 1.0),
    "curvature": (0.0, 0.5),
    "bloom_strength": (0.0, 1.0),
    "gamma": (1.0, 3.2),
    "saturation": (0.0, 2.0),
    "warmth": (-1.0, 1.0),
    "vignette_strength": (0.0, 1.0),
}


def normalize_shader_preset(preset: str | dict | None) -> dict[str, Any]:
    """Validate and resolve a Classic shader preset name or override dictionary."""
    if preset is None:
        return dict(CLASSIC_SHADER_PRESETS["crisp_pixel"])
    if isinstance(preset, str):
        _require(preset in CLASSIC_SHADER_PRESETS, f"unsupported shader preset: {preset}")
        return dict(CLASSIC_SHADER_PRESETS[preset])
    _require(isinstance(preset, dict), "shader preset must be a preset name or object")
    preset_id = preset.get("id", "custom_external")
    _require(isinstance(preset_id, str) and bool(preset_id), "shader preset id must be a nonempty string")
    valid_ids = set(CLASSIC_SHADER_PRESETS) | {"custom_external"}
    _require(preset_id in valid_ids, f"unsupported shader preset id: {preset_id}")
    resolved = dict(CLASSIC_SHADER_PRESETS.get(preset_id, CLASSIC_SHADER_PRESETS["crisp_pixel"]))
    resolved["id"] = preset_id
    if "name" in preset and preset["name"] is not None:
        _require(isinstance(preset["name"], str), "shader preset name must be a string")
        resolved["name"] = preset["name"]
    for key, (lo, hi) in _SHADER_BOUNDS.items():
        if key in preset and preset[key] is not None:
            val = preset[key]
            _require(isinstance(val, (int, float)) and type(val) is not bool, f"{key} must be a number")
            fval = float(val)
            _require(fval == fval and abs(fval) != float("inf"), f"{key} must be finite")
            resolved[key] = min(hi, max(lo, fval))
    return resolved


def apply_shader_preview_rgba(image: ImageRGBA, preset: str | dict | None) -> ImageRGBA:
    """Apply a fast deterministic software preview of CRT/NTSC/LCD/crisp shader presets."""
    _require(isinstance(image, ImageRGBA), "image must be ImageRGBA")
    spec = normalize_shader_preset(preset)
    scan_drop = int(spec["scanline_strength"] * 96.0)
    grille_drop = int(spec["mask_strength"] * 32.0)
    warm_shift = int(spec["warmth"] * 18.0)
    lcd_tint = 6 if spec["id"] == "lcd_handheld" else 0
    sat_fp = round(spec["saturation"] * 256.0)
    if scan_drop == 0 and grille_drop == 0 and warm_shift == 0 and lcd_tint == 0 and sat_fp == 256:
        return ImageRGBA(image.width, image.height, bytes(image.pixels))

    src = image.pixels
    out = bytearray(len(src))
    w, h = image.width, image.height
    for y in range(h):
        y_scale = (256 - scan_drop) if (scan_drop > 0 and (y & 1)) else 256
        row_off = y * w * 4
        for x in range(w):
            idx = row_off + x * 4
            scale = max(96, y_scale - grille_drop) if (grille_drop > 0 and (x % 3) == 2) else y_scale
            r = ((src[idx] * scale) >> 8)
            g = ((src[idx + 1] * scale) >> 8)
            b = ((src[idx + 2] * scale) >> 8)
            if sat_fp != 256:
                luma = (r * 77 + g * 150 + b * 29) >> 8
                r = luma + (((r - luma) * sat_fp) >> 8)
                g = luma + (((g - luma) * sat_fp) >> 8)
                b = luma + (((b - luma) * sat_fp) >> 8)
            r = r + warm_shift
            g = g + lcd_tint
            b = b - warm_shift
            out[idx] = 0 if r < 0 else (255 if r > 255 else r)
            out[idx + 1] = 0 if g < 0 else (255 if g > 255 else g)
            out[idx + 2] = 0 if b < 0 else (255 if b > 255 else b)
            out[idx + 3] = src[idx + 3]
    return ImageRGBA(w, h, bytes(out))


def render_character_thumbnail_rgba(profile, asset_root=None, *, expression="neutral", size=64,
                                    show_swatches=True, palette_override=None, allow_pillow=True,
                                    shader_preset=None, staged_assets=None):
    """Render a deterministic pixel-art portrait/swatch thumbnail for a CharacterCatalog entry."""
    _require(isinstance(profile, dict), "character profile must be an object")
    _require(expression in EXPRESSIONS, f"unsupported portrait expression: {expression}")
    _integer(size, 16, 512, "thumbnail size")
    palette = _resolve_character_palette(profile, palette_override)
    bg = rgba_u32_to_tuple(palette["bg"])
    canvas = _Canvas(size, size, bg)

    swatch_h = max(4, size // 10) if show_swatches else 0
    art_rect = Rect(0, 0, size, size - swatch_h)
    loaded = None
    portraits = profile.get("portraits", {})
    rel = portraits.get(expression) or portraits.get("neutral")

    if isinstance(rel, str) and rel:
        try:
            _asset_path(rel)
            if isinstance(staged_assets, dict) and rel in staged_assets:
                data = staged_assets[rel]
                _require(type(data) is bytes and len(data) <= MAX_IMAGE_BYTES, "portrait exceeds byte budget")
                loaded = _decode_image(data, allow_pillow)
                if palette_override:
                    loaded = apply_palette_swap(loaded, _resolve_character_palette(profile), palette)
            elif asset_root is not None:
                root_path = Path(asset_root)
                if root_path.is_dir():
                    root_resolved = root_path.resolve()
                    candidate = (root_resolved / rel).resolve()
                    _require(candidate.is_relative_to(root_resolved), "portrait path escapes asset root")
                    if candidate.is_file() and candidate.suffix.lower() in IMAGE_EXTENSIONS:
                        with candidate.open("rb") as stream:
                            data = stream.read(MAX_IMAGE_BYTES + 1)
                        _require(len(data) <= MAX_IMAGE_BYTES, "portrait exceeds byte budget")
                        loaded = _decode_image(data, allow_pillow)
                        if palette_override:
                            loaded = apply_palette_swap(loaded, _resolve_character_palette(profile), palette)
        except (ValidationError, OSError):
            loaded = None

    sprite = loaded if loaded is not None else _synthesize_pixel_portrait(palette, expression)
    canvas.blit(sprite, art_rect)

    if swatch_h > 0:
        swatch_keys = [k for k in ("jersey", "trim", "shorts", "skin", "hair") if k in palette]
        for extra in sorted(palette):
            if extra not in swatch_keys and extra != "bg":
                swatch_keys.append(extra)
        count = max(1, len(swatch_keys))
        bar_y = size - swatch_h
        for idx, key in enumerate(swatch_keys):
            x0 = (idx * size) // count
            x1 = ((idx + 1) * size) // count
            canvas.fill(Rect(x0, bar_y, max(1, x1 - x0), swatch_h), rgba_u32_to_tuple(palette[key]))
    image = canvas.image()
    if shader_preset is not None:
        image = apply_shader_preview_rgba(image, shader_preset)
    return image


def render_character_thumbnail_png(profile, asset_root=None, *, expression="neutral", size=64,
                                   show_swatches=True, palette_override=None, allow_pillow=True,
                                   shader_preset=None, staged_assets=None):
    return render_character_thumbnail_rgba(
        profile, asset_root, expression=expression, size=size,
        show_swatches=show_swatches, palette_override=palette_override, allow_pillow=allow_pillow,
        shader_preset=shader_preset, staged_assets=staged_assets,
    ).to_png()


def resolve_scene_portrait_for_tick(document, catalog=None, *, tick=0, asset_root=None,
                                    language="ar", shader_preset=None, staged_assets=None,
                                    size=64, allow_pillow=False):
    """Resolve the active portrait swap PNG and metadata at a given scene tick."""
    doc = validate_scene_document(document)
    snapshot = _evaluate_validated(doc, tick)
    cat = {"version": 1, "characters": []} if catalog is None else validate_character_asset_catalog(catalog)
    chars = {int(p["id"]): p for p in cat.get("characters", [])}
    cam = snapshot.get("camera", {}).get("value", {})
    default_expr = "shouting" if (cam.get("flash_alpha", 0) > 0 or cam.get("shake_amplitude", 0) > 0) else "determined"

    chosen_profile = None
    chosen_expr = default_expr
    chosen_label = ""
    for layer in reversed(snapshot.get("layers", [])):
        if not layer.get("visible") or layer.get("kind") != "portrait":
            continue
        match = re.fullmatch(r"character:(0|[1-9][0-9]{0,9}):portrait:([A-Za-z0-9_-]+)", layer["id"])
        if match is not None:
            cid, expr = int(match.group(1)), match.group(2)
            if expr in EXPRESSIONS:
                chosen_expr = expr
                chosen_profile = chars.get(cid) or {"id": cid, "names": {}, "kit_palette": {}, "portraits": {}}
                names = chosen_profile.get("names", {})
                chosen_label = names.get(language) or names.get("en") or f"Actor #{cid}"
                break
        else:
            chosen_label = layer["id"]
            chosen_profile = {"id": 0, "names": {language: chosen_label}, "kit_palette": {}, "portraits": {"neutral": layer["asset_path"]}}
            chosen_expr = "neutral"
            break

    if chosen_profile is None and snapshot.get("dialogue"):
        cue = snapshot["dialogue"][0]
        sp = cue.get("speaker", {})
        sp_names = {str(sp.get(lang, "")).strip().casefold() for lang in LANGUAGES if sp.get(lang, "").strip()}
        for cid in sorted(chars):
            prof = chars[cid]
            pnames = prof.get("names", {})
            if any(str(pnames.get(lang, "")).strip().casefold() in sp_names for lang in LANGUAGES):
                chosen_profile = prof
                chosen_label = sp.get(language) or pnames.get(language) or pnames.get("en") or f"Actor #{cid}"
                break

    if chosen_profile is None:
        return None

    png = render_character_thumbnail_png(
        chosen_profile,
        asset_root,
        expression=chosen_expr,
        size=size,
        show_swatches=False,
        allow_pillow=allow_pillow,
        shader_preset=shader_preset,
        staged_assets=staged_assets,
    )
    return {
        "png": png,
        "actor_id": int(chosen_profile.get("id", 0)),
        "expression": chosen_expr,
        "label": chosen_label,
    }


def render_scene_thumbnail_png(document, asset_root, *, tick=0, width=160, height=120,
                               language="en", catalog=None, allow_pillow=False,
                               shader_preset=None, staged_assets=None):
    """Render a deterministic SceneDocument thumbnail PNG cleanly via SceneRenderer."""
    renderer = SceneRenderer(
        document, catalog=catalog, width=width, height=height,
        is_rtl=(language == "ar"), language=language, asset_root=asset_root,
        allow_pillow=allow_pillow, placeholders=True, staged_assets=staged_assets,
    )
    frame = renderer.render_frame(tick)
    if shader_preset is not None:
        frame = apply_shader_preview_rgba(frame, shader_preset)
    return frame.to_png()


def render_trilingual_scene_preview(document, asset_root, *, tick=0, width=160, height=120,
                                    catalog=None, allow_pillow=False,
                                    shader_preset=None, staged_assets=None):
    """Render AR (RTL), EN (LTR), and JA (LTR) scene frames alongside mirrored slot geometry."""
    previews = {}
    for lang in ("ar", "en", "ja"):
        renderer = SceneRenderer(
            document, catalog=catalog, width=width, height=height,
            is_rtl=(lang == "ar"), language=lang, asset_root=asset_root,
            allow_pillow=allow_pillow, placeholders=True, staged_assets=staged_assets,
        )
        frame = renderer.render_frame(tick)
        if shader_preset is not None:
            frame = apply_shader_preview_rgba(frame, shader_preset)
        portrait = renderer.layout.cinema.portrait
        dialogue = renderer.layout.cinema.dialogue
        previews[lang] = {
            "language": lang,
            "is_rtl": renderer.layout.is_rtl,
            "portrait_rect": (portrait.x, portrait.y, portrait.width, portrait.height),
            "dialogue_rect": (dialogue.x, dialogue.y, dialogue.width, dialogue.height),
            "png": frame.to_png(),
        }
    return previews


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scene", type=Path)
    parser.add_argument("--catalog", type=Path)
    parser.add_argument("--layout", type=Path, help="strict native WidescreenLayoutConfig JSON")
    parser.add_argument("--aspect", choices=("4:3", "16:9"))
    parser.add_argument("--framing", choices=("framed", "panoramic"))
    parser.add_argument("--size", type=_size_argument)
    parser.add_argument("--direction", choices=("ltr", "rtl"), default="ltr")
    parser.add_argument("--language", choices=sorted(LANGUAGES), default="en")
    parser.add_argument("--asset-root", type=Path)
    parser.add_argument("--font", type=Path)
    parser.add_argument("--frame-size", type=_size_argument, help="row-major sprite cell size")
    parser.add_argument("--pure-python", action="store_true")
    parser.add_argument("--placeholders", action="store_true", help="explicit checkerboard stand-ins for missing artwork")
    parser.add_argument("--start", type=int, default=0)
    parser.add_argument("--end", type=int)
    parser.add_argument("--step", type=int, default=1)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--contact-sheet", type=Path)
    parser.add_argument("--sheet-only", action="store_true")
    parser.add_argument("--columns", type=int, default=4)
    parser.add_argument("--padding", type=int, default=4)
    parser.add_argument("--no-labels", action="store_true")
    args = parser.parse_args(argv)
    try:
        _require(args.contact_sheet is not None if args.sheet_only else args.output_dir is not None,
                 "--sheet-only requires --contact-sheet; frame export requires --output-dir")
        config = parse_widescreen_layout_config_json(_read_json(args.layout, 4096)) if args.layout else WidescreenLayoutConfig()
        if args.aspect is not None:
            config = replace(config, mode="Classic4x3" if args.aspect == "4:3" else "Widescreen16x9ExpandedPitch")
        if args.framing is not None:
            config = replace(config, cinema_mode="Framed4x3WithSideArt" if args.framing == "framed" else "Panoramic16x9SafeZone")
        size = args.size or ((640, 480) if config.mode == "Classic4x3" else (640, 360))
        renderer = SceneRenderer(load_scene_document(args.scene),
                                 load_character_asset_catalog(args.catalog) if args.catalog else None,
                                 config, width=size[0], height=size[1], is_rtl=args.direction == "rtl",
                                 language=args.language, asset_root=args.asset_root or args.scene.parent,
                                 allow_pillow=not args.pure_python, placeholders=args.placeholders,
                                 frame_size=args.frame_size, font_path=args.font)
        ticks = renderer.ticks(args.start, args.end, args.step)
        outputs = ([args.contact_sheet] if args.contact_sheet is not None else [])
        if not args.sheet_only:
            outputs += [args.output_dir / f"frame_{tick:010d}.png" for tick in ticks]
        renderer._guard_output_paths(outputs, (args.scene, args.catalog, args.layout, args.font))
        if args.sheet_only:
            sheet = renderer.render_contact_sheet(ticks, columns=args.columns, padding=args.padding, labels=not args.no_labels)
            renderer._guard_output_paths([args.contact_sheet])
            _atomic_write(args.contact_sheet, sheet.to_png())
        else:
            renderer.export_frames(args.output_dir, args.start, args.end, args.step,
                                   contact_sheet=args.contact_sheet, columns=args.columns,
                                   padding=args.padding, labels=not args.no_labels)
        print(f"Rendered {len(ticks)} tick(s), {size[0]}x{size[1]}, {args.direction}; PNG output is deterministic.")
        return 0
    except (ValidationError, OSError) as exc:
        print(f"scene renderer: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
