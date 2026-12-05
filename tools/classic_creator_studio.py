"""Classic Creator Studio: optional PySide6 UI over a display-free authoring core.

Python 3.10+. No third-party dependency is needed for the model, validation, or
export. Install PySide6 to launch the desktop editor. Examples::

    python tools/classic_creator_studio.py
    python tools/classic_creator_studio.py project.json
    python tools/classic_creator_studio.py --validate-project project.json
    python tools/classic_creator_studio.py --export-kit project.json output-kit

The four native AGY headers define the scene, character, script, and manifest
wire formats. The studio project is a separate, versioned authoring envelope.
Exported scenes/0000.json, characters.json, scripts.json and mod_manifest.json
use those native formats without adding unsupported manifest layer kinds.
Declared layers are copied as supplied, never inferred from a different schema.

Scene preview is deterministic authoring preview, not original-game rendering.
Scripts are parsed/type-checked, never executed by Python. Asset checks reject
unsafe paths, links, forbidden extensions and recognizable ROM/patch/binary
headers; they cannot establish provenance or identify every disguised payload.
Export is staged and published only to a new directory. Limits: 64 MiB per
asset and 256 MiB aggregate copied assets. No ROM or private pack is needed.
"""
from __future__ import annotations

import argparse
import copy
import csv
from dataclasses import dataclass, field
from datetime import datetime, timezone
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shlex
import stat
import struct
import subprocess
import sys
import tempfile
from typing import Any, Callable
import unicodedata
import wave
import zipfile


LANGUAGES = ("en", "ar", "ja")
LAYER_KINDS = ("background", "speed_lines", "character_sprite", "portrait", "overlay_fx")
FIELD_ANIMATIONS = ("idle", "run", "dribble", "shoot", "pass", "tackle", "block",
                    "intercept", "stunned", "celebrate")
PORTRAIT_EXPRESSIONS = ("neutral", "determined", "shocked", "shouting", "smiling", "exhausted")
SCRIPT_HOOKS = ("on_kickoff", "on_stamina_tick", "on_shot_compare", "on_keeper_duel",
                "on_special_check", "on_halftime", "on_goal", "on_custom_qol")
MANIFEST_LAYERS = ("rules", "roster", "events", "dialogue", "sprites", "audio", "shader")
SCRIPT_TYPES = ("integer", "basis_points", "boolean")
UINT32_MAX = 2**32 - 1
INT64_MIN, INT64_MAX = -(2**63), 2**63 - 1
IMAGE_EXTENSIONS = {"png", "bmp", "webp", "jpg", "jpeg", "gif"}
AUDIO_EXTENSIONS = {"ogg", "wav", "flac", "mp3", "opus", "mid"}
FORBIDDEN_EXTENSIONS = set("""
nes fds unf unif sfc smc gb gbc gba n64 z64 v64 nds 3ds cia wad nsp xci
iso bin cue chd img rom mdf mds ccd sub pbp cso gcm ips bps ups xdelta vcdiff
ppf patch sav srm sra sram fcs st0 sta ram dump dmp dat chr prg nsf nsfe mem
pack pak cmjpack zip 7z rar tar gz bz2 xz zst exe dll com bat cmd ps1 psm1 sh
bash vbs vbe js jse wsf wsh hta so dylib o obj lib a pdb msi msp scr cpl sys
drv ocx jar class wasm pyc pyo lnk url
""".split())
_IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z_0-9]{0,63}\Z", re.ASCII)
_SAFE_KEY = re.compile(r"[A-Za-z0-9_-]{1,64}\Z", re.ASCII)
_RESERVED = {"if", "else", "while", "true", "false", "min", "max", "clamp", "scale"}


class ValidationError(ValueError):
    """A user-facing schema, syntax, or zero-ROM safety failure."""


def _require(condition: bool, message: str) -> None:
    if not condition:
        raise ValidationError(message)


def _integer(value: Any, minimum: int, maximum: int, label: str) -> int:
    _require(type(value) is int and minimum <= value <= maximum,
             f"{label}: expected integer in {minimum}..{maximum}")
    return value


def _boolean(value: Any, label: str) -> bool:
    _require(type(value) is bool, f"{label}: expected boolean")
    return value


def _string(value: Any, label: str, maximum: int = 65536, multiline: bool = True) -> str:
    _require(isinstance(value, str), f"{label}: expected text")
    try:
        encoded = value.encode("utf-8", "strict")
    except UnicodeError as error:
        raise ValidationError(f"{label}: invalid UTF-8") from error
    _require(len(encoded) <= maximum, f"{label}: text exceeds {maximum} bytes")
    _require(all(ord(c) >= 32 and ord(c) != 127 or multiline and c in "\n\r\t" for c in value),
             f"{label}: forbidden control character")
    return value


def _keys(value: Any, required=(), optional=(), label: str = "object") -> dict:
    _require(type(value) is dict, f"{label}: expected object")
    _require(all(type(k) is str for k in value), f"{label}: expected text keys")
    missing = set(required) - value.keys()
    unknown = value.keys() - set(required) - set(optional)
    _require(not missing and not unknown,
             f"{label}: missing keys {sorted(missing)}; unknown keys {sorted(unknown)}")
    return value


def _array(value: Any, label: str, maximum: int = 10000) -> list:
    _require(type(value) is list and len(value) <= maximum, f"{label}: expected array, <= {maximum} entries")
    return value


def _enum(value: Any, choices, label: str) -> str:
    _require(type(value) is str and value in choices, f"{label}: expected one of {', '.join(choices)}")
    return value


def _text(value: Any, required: bool = False, partial: bool = False, maximum: int = 65536,
          multiline: bool = True) -> dict:
    _keys(value, () if partial else LANGUAGES, LANGUAGES if partial else (), "localized text")
    result = {lang: _string(value.get(lang, ""), lang, maximum, multiline) for lang in LANGUAGES}
    if required:
        _require(all(v.strip(" \r\n\t") for v in result.values()), "EN/AR/JA text must all be nonblank")
    return result


def _id(value: Any, label: str = "ID") -> str:
    _string(value, label, 128)
    _require(bool(value) and not any(c in " \r\n\t" for c in value), f"{label}: blank or whitespace in ID")
    return value


def _unique(records: list, key: str, label: str) -> None:
    seen = set()
    for record in records:
        identity = record[key]
        _require(identity not in seen, f"{label}: duplicate {key} {identity!r}")
        seen.add(identity)


def _json_tree(value: Any, max_nodes: int = 262144, *, allow_floats: bool = False) -> None:
    pending = [(value, 0)]
    nodes = 0
    while pending:
        item, depth = pending.pop()
        nodes += 1
        _require(depth <= 32 and nodes <= max_nodes, "JSON nesting/node resource limit exceeded")
        if type(item) is dict:
            _require(all(type(k) is str for k in item), "JSON object keys must be strings")
            for key in item:
                try:
                    key.encode("utf-8")
                except UnicodeError as error:
                    raise ValidationError("Invalid UTF-8 JSON key") from error
            pending.extend((v, depth + 1) for v in item.values())
        elif type(item) is list:
            pending.extend((v, depth + 1) for v in item)
        elif type(item) is str:
            try:
                item.encode("utf-8")
            except UnicodeError as error:
                raise ValidationError("Invalid UTF-8 JSON string") from error
        elif allow_floats and type(item) is float:
            import math
            _require(math.isfinite(item), "JSON requires finite float numbers")
        else:
            _require(type(item) in (int, bool, type(None)), "JSON requires exact integer numbers")


def strict_json_loads(source: str | bytes, max_bytes: int = 8 * 1024 * 1024,
                      max_nodes: int = 262144, *, allow_floats: bool = False) -> Any:
    """Reject duplicate fields, noninteger numbers (unless allow_floats), invalid Unicode and excess depth."""
    def reject_number(value):
        raise ValidationError(f"Noninteger JSON number: {value}")

    def finite_float(value):
        import math
        parsed = float(value)
        _require(math.isfinite(parsed), f"Non-finite JSON number: {value}")
        return parsed

    def pairs(entries):
        result = {}
        for key, value in entries:
            _require(key not in result, f"Duplicate JSON member: {key}")
            result[key] = value
        return result

    try:
        _require(isinstance(source, (str, bytes)), "JSON source must be UTF-8 text or bytes")
        if isinstance(source, bytes):
            _require(len(source) <= max_bytes, "JSON byte resource limit exceeded")
            source = source.decode("utf-8", "strict")
        _require(len(source.encode("utf-8")) <= max_bytes, "JSON byte resource limit exceeded")
        value = json.loads(
            source,
            object_pairs_hook=pairs,
            parse_float=finite_float if allow_floats else reject_number,
            parse_constant=reject_number,
        )
        _json_tree(value, max_nodes, allow_floats=allow_floats)
        return value
    except (UnicodeError, RecursionError, ValueError) as error:
        if isinstance(error, ValidationError):
            raise
        raise ValidationError(f"Invalid JSON: {error}") from error


def _dump(value: Any, max_bytes: int = 8 * 1024 * 1024, max_nodes: int = 262144) -> str:
    _json_tree(value, max_nodes)
    output = json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
    _require(len(output.encode("utf-8")) <= max_bytes, "Serialized JSON byte resource limit exceeded")
    return output


def is_rtl_language(code: str) -> bool:
    return code.lower().split("-", 1)[0].split("_", 1)[0] == "ar"


def validate_asset_path(path: str, *, ascii_only: bool = True, max_bytes: int = 512) -> None:
    """Portable lexical validation; all components are checked for payload suffixes."""
    _string(path, "asset path", max_bytes, False)
    _require(bool(path) and not path.startswith(("/", "\\")), "Asset path must be relative")
    _require(not any(c in '\\:%?*"<>|' for c in path), "Unsafe or encoded asset path")
    if ascii_only:
        _require(re.fullmatch(r"[A-Za-z0-9_./-]+", path, re.ASCII) is not None,
                 "Asset path must use portable ASCII characters")
    for part in path.split("/"):
        _require(bool(part) and part not in (".", "..") and not part.endswith((".", " ")),
                 "Unsafe asset path component")
        _require(len(part.encode("utf-8")) <= 255, "Asset component exceeds 255 bytes")
        stem = part.split(".", 1)[0].rstrip(" ").lower()
        _require(stem not in {"con", "prn", "aux", "nul", "conin$", "conout$"}
                 and re.fullmatch(r"(?:com|lpt)[0-9¹²³]", stem) is None, "Windows device path")
        for extension in part.lower().split(".")[1:]:
            _require(extension not in FORBIDDEN_EXTENSIONS
                     and re.fullmatch(r"state[0-9]*", extension) is None
                     and re.fullmatch(r"cmj[a-z0-9_]*pack", extension) is None,
                     f"Zero-ROM safety: forbidden extension {extension!r}")


def _scene_asset(path: Any, audio: bool = False) -> None:
    validate_asset_path(path, max_bytes=1024)
    _require(path.startswith("assets/") and all(not p.startswith(".") for p in path.split("/")),
             "Scene assets must use normalized assets/... paths")
    _require(path.rsplit(".", 1)[-1].lower() in (AUDIO_EXTENSIONS if audio else IMAGE_EXTENSIONS),
             "Scene asset has unsupported audio/image extension")


class _Document:
    max_bytes = 8 * 1024 * 1024
    max_nodes = 262144

    def __init__(self, data: dict):
        data = copy.deepcopy(data)
        _json_tree(data, self.max_nodes)
        self._data = self._normalize(data)
        _dump(self._data, self.max_bytes, self.max_nodes)

    def _normalize(self, data: dict) -> dict:
        raise NotImplementedError

    @classmethod
    def from_dict(cls, data: dict):
        return cls(data)

    @classmethod
    def from_json(cls, source: str | bytes):
        return cls(strict_json_loads(source, cls.max_bytes, cls.max_nodes))

    def to_dict(self) -> dict:
        return copy.deepcopy(self._data)

    def to_json(self) -> str:
        return _dump(self._data, self.max_bytes, self.max_nodes)


def new_layer_key(tick: int = 0) -> dict:
    return dict(tick=tick, x=0, y=0, scale_bp=10000, opacity_bp=10000, flip_x=False,
                flip_y=False, frame_index=0, easing="step")


def new_camera_key(tick: int = 0) -> dict:
    return dict(tick=tick, pan_x=0, pan_y=0, zoom_bp=10000, shake_amplitude=0,
                flash_alpha=0, easing="step")


class SceneDocument(_Document):
    max_nodes = 200000

    @classmethod
    def new(cls, scene_id: str = "scene", duration_ticks: int = 180, fps: int = 60):
        return cls(dict(format_version=1, id=scene_id, duration_ticks=duration_ticks, fps=fps,
                        layers=[], camera_track=[], audio_cues=[], dialogue_cues=[], markers=[]))

    def _normalize(self, data):
        _keys(data, ("format_version", "id", "duration_ticks", "fps", "layers", "camera_track",
                     "audio_cues", "dialogue_cues", "markers"), label="scene")
        _integer(data["format_version"], 1, 1, "format_version")
        _id(data["id"], "scene ID")
        duration = _integer(data["duration_ticks"], 1, 1000000000, "duration_ticks")
        _integer(data["fps"], 1, 240, "fps")
        records = 0
        for name in ("layers", "camera_track", "audio_cues", "dialogue_cues", "markers"):
            records += len(_array(data[name], name))

        def tick(value):
            return _integer(value, 0, duration - 1, "tick")

        def keys(sequence, camera=False):
            nonlocal records
            _array(sequence, "keyframes")
            last = -1
            for key in sequence:
                template = new_camera_key() if camera else new_layer_key()
                _keys(key, template, label="keyframe")
                now = tick(key["tick"])
                _require(now > last, "Keyframe ticks must be strictly increasing")
                last = now
                _enum(key["easing"], ("step", "linear"), "easing")
                bounds = {"pan_x": (-1000000, 1000000), "pan_y": (-1000000, 1000000),
                          "zoom_bp": (1, 100000), "shake_amplitude": (0, 100000),
                          "flash_alpha": (0, 10000)} if camera else {
                              "x": (-1000000, 1000000), "y": (-1000000, 1000000),
                              "scale_bp": (1, 100000), "opacity_bp": (0, 10000),
                              "frame_index": (0, 1000000)}
                for field_name, (lo, hi) in bounds.items():
                    _integer(key[field_name], lo, hi, field_name)
                if not camera:
                    _boolean(key["flip_x"], "flip_x")
                    _boolean(key["flip_y"], "flip_y")

        for layer in data["layers"]:
            _keys(layer, ("id", "kind", "asset_path", "keyframes"), label="layer")
            _id(layer["id"], "layer ID")
            _enum(layer["kind"], LAYER_KINDS, "layer kind")
            _scene_asset(layer["asset_path"])
            keys(layer["keyframes"])
            records += len(layer["keyframes"])
        _unique(data["layers"], "id", "layers")
        keys(data["camera_track"], True)
        for marker in data["markers"]:
            _keys(marker, ("id", "tick"), label="marker")
            _id(marker["id"], "marker ID")
            tick(marker["tick"])
        _unique(data["markers"], "id", "markers")
        targets = {m["id"] for m in data["markers"]}
        last = -1
        for cue in data["audio_cues"]:
            _keys(cue, ("id", "tick", "bgm_cue", "sfx_cue"), label="audio cue")
            _id(cue["id"], "audio ID")
            now = tick(cue["tick"])
            _require(now >= last, "Audio cue ticks must be nondecreasing")
            last = now
            for name in ("bgm_cue", "sfx_cue"):
                _string(cue[name], name, 1024, False)
                if cue[name]:
                    _scene_asset(cue[name], True)
            _require(bool(cue["bgm_cue"] or cue["sfx_cue"]), "Audio cue needs BGM or SFX")
        _unique(data["audio_cues"], "id", "audio cues")
        last = -1
        for cue in data["dialogue_cues"]:
            _keys(cue, ("id", "start_tick", "end_tick", "speaker", "text", "choices"), label="dialogue cue")
            _id(cue["id"], "dialogue ID")
            now = tick(cue["start_tick"])
            _require(now >= last, "Dialogue start ticks must be nondecreasing")
            last = now
            _integer(cue["end_tick"], now + 1, duration, "end_tick")
            _text(cue["speaker"])
            _text(cue["text"], required=True)
            records += len(_array(cue["choices"], "choices"))
            for choice in cue["choices"]:
                _keys(choice, ("id", "label", "target_id"), label="choice")
                _id(choice["id"], "choice ID")
                _text(choice["label"], required=True)
                _id(choice["target_id"], "choice target")
                _require(choice["target_id"] in targets, "Choice target must name a scene marker")
            _unique(cue["choices"], "id", "choices")
        _unique(data["dialogue_cues"], "id", "dialogue cues")
        _require(records <= 10000, "Scene exceeds 10000 records")
        return data


def new_character(character_id: int = 256) -> dict:
    return {"id": character_id, "names": dict.fromkeys(LANGUAGES, ""), "kit_palette": {},
            "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}}


class CharacterCatalog(_Document):
    @classmethod
    def new(cls):
        return cls({"version": 1, "characters": []})

    def _normalize(self, data):
        _keys(data, ("version", "characters"), label="character catalog")
        _integer(data["version"], 1, 1, "version")
        _array(data["characters"], "characters", 4096)
        profiles = []
        for raw in data["characters"]:
            _keys(raw, ("id",), tuple(k for k in new_character() if k != "id"), "character")
            profile = new_character(_integer(raw["id"], 0, UINT32_MAX, "character ID"))
            profile.update(raw)
            profile["names"] = _text(profile["names"], partial=True, maximum=1024, multiline=False)
            for name in ("kit_palette", "field_clips", "portraits", "cinema_layers", "special_moves"):
                mapping = profile[name]
                _require(type(mapping) is dict and len(mapping) <= 4096, f"{name}: expected map <=4096 entries")
                for key, value in mapping.items():
                    _require(type(key) is str, f"{name}: expected text key")
                    if name == "kit_palette":
                        _require(_SAFE_KEY.fullmatch(key) is not None, "Invalid kit palette key")
                        _integer(value, 0, UINT32_MAX, "RRGGBBAA palette color")
                    elif name == "field_clips":
                        _enum(key, FIELD_ANIMATIONS, "field animation")
                        _keys(value, ("frames", "frame_ticks", "loop"), label="animation clip")
                        frames = _array(value["frames"], "frames", 4096)
                        _require(bool(frames), "Animation clip must have frames")
                        for path in frames:
                            validate_asset_path(path)
                        _integer(value["frame_ticks"], 1, UINT32_MAX, "frame_ticks")
                        _boolean(value["loop"], "loop")
                    elif name in ("portraits", "cinema_layers"):
                        if name == "portraits":
                            _enum(key, PORTRAIT_EXPRESSIONS, "portrait expression")
                        else:
                            _require(_SAFE_KEY.fullmatch(key) is not None, "Invalid cinema layer key")
                        validate_asset_path(value)
                    else:
                        _require(re.fullmatch(r"0|[1-9][0-9]{0,9}", key, re.ASCII) is not None,
                                 "Special move key must be a canonical decimal uint32")
                        _integer(int(key), 0, UINT32_MAX, "special move ID")
                        _keys(value, (), ("visual", "sfx", "bgm"), "special move")
                        for path in value.values():
                            validate_asset_path(path)
                profile[name] = dict(sorted(mapping.items(), key=lambda x: int(x[0]) if name == "special_moves" else x[0]))
            profiles.append(profile)
        _unique(profiles, "id", "characters")
        return {"version": 1, "characters": sorted(profiles, key=lambda p: p["id"])}


@dataclass(frozen=True)
class ScriptDiagnostic:
    message: str
    offset: int = 0
    line: int = 1
    column: int = 1


class _ScriptFault(Exception):
    def __init__(self, message: str, position: int):
        self.message, self.position = message, position


def _validate_variables(variables: list) -> None:
    _array(variables, "variables", 64)
    for variable in variables:
        _keys(variable, ("name", "type", "min", "max", "initial", "writable"), label="script variable")
        name = variable["name"]
        _require(type(name) is str and _IDENTIFIER.fullmatch(name) is not None and name not in _RESERVED,
                 "Invalid or reserved variable name")
        kind = _enum(variable["type"], SCRIPT_TYPES, "variable type")
        low = _integer(variable["min"], INT64_MIN, INT64_MAX, "min")
        high = _integer(variable["max"], low, INT64_MAX, "max")
        _integer(variable["initial"], low, high, "initial")
        _boolean(variable["writable"], "writable")
        if kind == "boolean":
            _require(0 <= low <= high <= 1, "Boolean variable bounds must be within 0..1")
    _unique(variables, "name", "variables")


class _ScriptValidator:
    """Typed recursive-descent/Pratt parser for the native VM's small grammar.

    Counts emitted instructions and checks native parsing depth. It performs no
    runtime arithmetic and does not promise that a script will fit its runtime
    budget or avoid context-dependent overflow/division/bounds errors.
    """
    _token = re.compile(r"//[^\n]*|/\*[\s\S]*?\*/|[ \n\r\t]+|[A-Za-z_][A-Za-z_0-9]*|"
                        r"[0-9]+(?:\.[0-9]*)?(?:bp)?|==|!=|<=|>=|&&|\|\||[{}();,=+*/%<>!\-]", re.ASCII)
    _precedence = {"||": 1, "&&": 2, "==": 3, "!=": 3, "<": 4, "<=": 4, ">": 4,
                   ">=": 4, "+": 5, "-": 5, "*": 6, "/": 6, "%": 6}

    def __init__(self, source: str, variables: list):
        self.variables = {v["name"]: v for v in variables}
        self.tokens = []
        cursor = 0
        while cursor < len(source):
            match = self._token.match(source, cursor)
            if not match:
                raise _ScriptFault("Unexpected character in expression", cursor)
            token = match.group()
            if token.startswith("/*") or token.startswith("//") or token[0] in " \r\n\t":
                cursor = match.end()
                continue
            self.tokens.append((token, cursor))
            cursor = match.end()
        self.tokens.append(("", len(source)))
        self.index, self.depth, self.instructions = 0, 0, 1  # final halt

    @property
    def token(self):
        return self.tokens[self.index][0]

    def fail(self, message):
        raise _ScriptFault(message, self.tokens[self.index][1])

    def emit(self, count=1):
        self.instructions += count
        if self.instructions > 4096:
            self.fail("Script instruction limit exceeded")

    def enter(self):
        self.depth += 1
        if self.depth > 64:
            self.fail("Script nesting limit exceeded")

    def take(self, value):
        if self.token != value:
            return False
        self.index += 1
        return True

    def expect(self, value):
        if not self.take(value):
            self.fail(f"Expected {value!r}")

    def boolean(self, kind):
        if kind != "boolean":
            self.fail("Condition requires boolean")

    def statement(self):
        self.enter()
        try:
            if self.take(";"):
                return
            if self.take("{"):
                while self.token != "}":
                    if not self.token:
                        self.fail("Unterminated block")
                    self.statement()
                self.expect("}")
                return
            if self.token in ("if", "while"):
                kind = self.token
                self.index += 1
                self.expect("(")
                self.boolean(self.expression())
                self.expect(")")
                self.emit()
                self.statement()
                if kind == "while":
                    self.emit()
                elif self.take("else"):
                    self.emit()
                    self.statement()
                return
            variable = self.variables.get(self.token)
            if variable is None:
                self.fail("Unknown assignment variable")
            if not variable["writable"]:
                self.fail("Assignment to read-only variable")
            self.index += 1
            self.expect("=")
            if self.expression() != variable["type"]:
                self.fail("Assignment type mismatch")
            self.expect(";")
            self.emit()
        finally:
            self.depth -= 1

    def binary(self, op, left, right):
        numeric = left != "boolean" and right != "boolean"
        if op in ("&&", "||"):
            self.boolean(left)
            self.boolean(right)
            return "boolean"
        if op in ("==", "!=") and left == right:
            return "boolean"
        if op in ("<", "<=", ">", ">=") and left == right and numeric:
            return "boolean"
        if op in ("+", "-", "min", "max", "clamp") and left == right and numeric:
            return left
        if op == "*" and numeric:
            return "basis_points" if "basis_points" in (left, right) else "integer"
        if op == "/" and numeric and (left == right or right == "integer"):
            return left
        if op == "%" and left == right == "integer":
            return "integer"
        if op == "scale" and left == "integer" and right == "basis_points":
            return "integer"
        self.fail("Incompatible expression types")

    def expression(self, minimum=1):
        self.enter()
        try:
            left = self.unary()
            while self._precedence.get(self.token, 0) >= minimum:
                op = self.token
                self.index += 1
                right = self.expression(self._precedence[op] + 1)
                left = self.binary(op, left, right)
                self.emit(3 if op in ("&&", "||") else 1)
            return left
        finally:
            self.depth -= 1

    def number(self, negative=False):
        raw = self.token.endswith("bp")
        value = self.token[:-2] if raw else self.token
        fixed = "." in value
        def magnitude(digits):
            digits = digits.lstrip("0") or "0"
            if len(digits) > 19:
                self.fail("Integer literal overflow")
            return int(digits)
        if fixed:
            parts = value.split(".")
            if raw or not 1 <= len(parts[1]) <= 4:
                self.fail("Fixed literal requires one to four decimal digits")
            number = magnitude(parts[0]) * 10000 + magnitude(parts[1].ljust(4, "0"))
        else:
            number = magnitude(value)
        number = -number if negative else number
        if not INT64_MIN <= number <= INT64_MAX:
            self.fail("Integer literal overflow")
        self.index += 1
        self.emit()
        return "basis_points" if raw or fixed else "integer"

    def unary(self):
        self.enter()
        try:
            if self.token in ("-", "+", "!"):
                op = self.token
                self.index += 1
                if op == "-" and self.token and self.token[0].isascii() and self.token[0].isdigit():
                    return self.number(True)
                kind = self.unary()
                if op == "!":
                    self.boolean(kind)
                elif kind == "boolean":
                    self.fail("Numeric expression required")
                if op != "+":
                    self.emit()
                return kind
            if self.take("("):
                result = self.expression()
                self.expect(")")
                return result
            if self.token in ("true", "false"):
                self.index += 1
                self.emit()
                return "boolean"
            if self.token and self.token[0] in "0123456789":
                return self.number()
            name = self.token
            if name in ("min", "max", "clamp", "scale"):
                self.index += 1
                self.expect("(")
                left = self.expression()
                self.expect(",")
                right = self.expression()
                result = self.binary(name, left, right)
                if name == "clamp":
                    self.expect(",")
                    if self.expression() != left:
                        self.fail("Clamp type mismatch")
                self.expect(")")
                self.emit()
                return result
            if name not in self.variables:
                self.fail("Expected expression or known variable")
            self.index += 1
            self.emit()
            return self.variables[name]["type"]
        finally:
            self.depth -= 1

    def validate(self):
        while self.token:
            self.statement()


def validate_script(source: str, variables: list) -> list[ScriptDiagnostic]:
    """Return diagnostics instead of importing Qt or invoking a Python evaluator."""
    try:
        # Script comments may contain Unicode; VM source has its own byte limit.
        _string(source, "script source", 65536)
        _validate_variables(variables)
        _ScriptValidator(source, variables).validate()
        return []
    except _ScriptFault as error:
        prefix = source[:error.position]
        return [ScriptDiagnostic(error.message, len(prefix.encode("utf-8")),
                                 prefix.count("\n") + 1, len(prefix.rsplit("\n", 1)[-1]) + 1)]
    except (ValidationError, ValueError, RecursionError) as error:
        return [ScriptDiagnostic(str(error))]


class ScriptPack(_Document):
    max_bytes = 1024 * 1024

    @classmethod
    def new(cls):
        return cls({"version": 1, "variables": [], "scripts": []})

    def _normalize(self, data):
        _keys(data, ("version", "variables", "scripts"), label="script pack")
        _integer(data["version"], 1, 1, "version")
        _validate_variables(data["variables"])
        _array(data["scripts"], "scripts", 64)
        total = 0
        for script in data["scripts"]:
            _keys(script, ("id", "hook", "enabled", "source"), label="script entry")
            _require(type(script["id"]) is str and _IDENTIFIER.fullmatch(script["id"]) is not None,
                     "Invalid script ID")
            _enum(script["hook"], SCRIPT_HOOKS, "gameplay hook")
            _boolean(script["enabled"], "enabled")
            _string(script["source"], "script source", 65536)
            total += len(script["source"].encode("utf-8"))
            issues = validate_script(script["source"], data["variables"])
            if issues:
                issue = issues[0]
                raise ValidationError(f"Script {script['id']}, line {issue.line}, column {issue.column}: {issue.message}")
        _require(total <= 256 * 1024, "Aggregate script source exceeds 256 KiB")
        _unique(data["scripts"], "id", "scripts")
        return {"version": 1, "variables": sorted(data["variables"], key=lambda v: v["name"]),
                "scripts": sorted(data["scripts"], key=lambda s: s["id"])}


SCRIPT_MAX_VARIABLES = 64
SCRIPT_MAX_SCRIPTS = 64
SCRIPT_MAX_INSTRUCTIONS = 4096
SCRIPT_MAX_SOURCE_BYTES = 65536
SCRIPT_MAX_AGGREGATE_SOURCE_BYTES = 256 * 1024
SCRIPT_MAX_JSON_BYTES = 1024 * 1024
SCRIPT_HOST_HOOK_BUDGET = 10000

CLASSIC_HOST_SCRIPT_VARIABLES = (
    {"name": "active_stamina", "type": "integer", "min": 0, "max": 2000, "initial": 0, "writable": False},
    {"name": "away_score", "type": "integer", "min": 0, "max": 99, "initial": 0, "writable": False},
    {"name": "banner_code", "type": "integer", "min": 0, "max": 9999, "initial": 0, "writable": True},
    {"name": "banner_triggered", "type": "boolean", "min": 0, "max": 1, "initial": 0, "writable": True},
    {"name": "clock_remaining", "type": "integer", "min": 0, "max": 999, "initial": 0, "writable": False},
    {"name": "difficulty_id", "type": "integer", "min": 0, "max": 3, "initial": 0, "writable": False},
    {"name": "goals_observed", "type": "integer", "min": 0, "max": 99, "initial": 0, "writable": True},
    {"name": "halftime_recovery_bonus_bps", "type": "basis_points", "min": -2500, "max": 5000, "initial": 0, "writable": True},
    {"name": "home_score", "type": "integer", "min": 0, "max": 99, "initial": 0, "writable": False},
    {"name": "is_fragile_actor", "type": "boolean", "min": 0, "max": 1, "initial": 0, "writable": False},
    {"name": "match_period", "type": "integer", "min": 0, "max": 5, "initial": 1, "writable": False},
    {"name": "stamina_drain_scale_bps", "type": "basis_points", "min": 2500, "max": 25000, "initial": 10000, "writable": True},
    {"name": "stamina_ticks", "type": "integer", "min": 0, "max": 100000, "initial": 0, "writable": True},
)


def _vm_quote(text: str) -> str:
    """Match C++ classic_agy_script_vm.cpp canonical string quoting for FNV-1a parity."""
    pieces = ['"']
    for ch in text:
        code = ord(ch)
        if ch == '"':
            pieces.append('\\"')
        elif ch == '\\':
            pieces.append('\\\\')
        elif code < 0x20:
            pieces.append(f"\\u00{code:02x}")
        else:
            pieces.append(ch)
    pieces.append('"')
    return "".join(pieces)


def _encode_script_pack_wire(data: dict[str, Any], *, active_only: bool) -> str:
    parts = ['{"version":1,"variables":[']
    for idx, var in enumerate(data["variables"]):
        if idx:
            parts.append(',')
        parts.append(
            f'{{"name":{_vm_quote(var["name"])},"type":{_vm_quote(var["type"])},'
            f'"min":{var["min"]},"max":{var["max"]},"initial":{var["initial"]},'
            f'"writable":{"true" if var["writable"] else "false"}}}'
        )
    parts.append('],"scripts":[')
    first = True
    for entry in data["scripts"]:
        if active_only and not entry["enabled"]:
            continue
        if not first:
            parts.append(',')
        first = False
        parts.append(
            f'{{"id":{_vm_quote(entry["id"])},"hook":{_vm_quote(entry["hook"])},'
            f'"enabled":{"true" if entry["enabled"] else "false"},'
            f'"source":{_vm_quote(entry["source"])}}}'
        )
    parts.append(']}')
    return "".join(parts)


def script_pack_fingerprint(pack: ScriptPack | dict[str, Any]) -> int:
    """Compute the exact 64-bit FNV-1a agreement token matching active_script_fingerprint()."""
    normalized = pack.to_dict() if isinstance(pack, ScriptPack) else ScriptPack.from_dict(pack).to_dict()
    payload = ("captain.agy.script-vm.v1\n" + _encode_script_pack_wire(normalized, active_only=True)).encode("utf-8")
    h = 14695981039346656037
    for byte in payload:
        h = ((h ^ byte) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def analyze_script_source(source: str, variables: list) -> tuple[list[ScriptDiagnostic], int, bool]:
    """Return (diagnostics, estimated_instructions, has_loop) matching classic_agy_script_vm.hpp."""
    try:
        _string(source, "script source", SCRIPT_MAX_SOURCE_BYTES)
        _validate_variables(variables)
        validator = _ScriptValidator(source, variables)
        validator.validate()
        has_loop = any(tok == "while" for tok, _ in validator.tokens)
        return [], validator.instructions, has_loop
    except _ScriptFault as error:
        prefix = source[:error.position]
        return [ScriptDiagnostic(error.message, len(prefix.encode("utf-8")),
                                 prefix.count("\n") + 1, len(prefix.rsplit("\n", 1)[-1]) + 1)], 0, False
    except (ValidationError, ValueError, RecursionError) as error:
        return [ScriptDiagnostic(str(error))], 0, False


def validate_script_pack_diagnostics(pack: ScriptPack | dict[str, Any]) -> dict[str, Any]:
    """Dry-run validate a ScriptPack against classic_agy_script_vm.hpp limits and return diagnostics."""
    errors: list[dict[str, Any]] = []
    warnings: list[str] = []
    try:
        normalized = pack.to_dict() if isinstance(pack, ScriptPack) else ScriptPack.from_dict(pack).to_dict()
    except (ValidationError, ValueError, TypeError) as error:
        return {
            "valid": False,
            "errors": [{"script_id": "", "message": str(error), "line": 1, "column": 1, "offset": 0}],
            "warnings": [],
            "variable_count": 0,
            "script_count": 0,
            "enabled_count": 0,
            "total_source_bytes": 0,
            "hook_counts": {},
            "hook_instruction_estimates": {},
            "per_script": [],
            "fingerprint": 0,
            "fingerprint_hex": "0000000000000000",
        }

    variables = normalized["variables"]
    scripts = normalized["scripts"]
    hook_counts: dict[str, int] = {}
    hook_instructions: dict[str, int] = {}
    per_script: list[dict[str, Any]] = []
    total_source_bytes = 0
    enabled_count = 0

    for entry in scripts:
        src = entry["source"]
        src_bytes = len(src.encode("utf-8"))
        total_source_bytes += src_bytes
        issues, est_instructions, has_loop = analyze_script_source(src, variables)
        if issues:
            for issue in issues:
                errors.append({
                    "script_id": entry["id"],
                    "message": issue.message,
                    "line": issue.line,
                    "column": issue.column,
                    "offset": issue.offset,
                })
        hook = entry["hook"]
        hook_counts[hook] = hook_counts.get(hook, 0) + (1 if entry["enabled"] else 0)
        if entry["enabled"]:
            enabled_count += 1
            hook_instructions[hook] = hook_instructions.get(hook, 0) + est_instructions
            if has_loop:
                warnings.append(
                    f"Script '{entry['id']}' ({hook}) uses a while loop; host execution clamps at {SCRIPT_HOST_HOOK_BUDGET} instructions."
                )
        per_script.append({
            "id": entry["id"],
            "hook": hook,
            "enabled": entry["enabled"],
            "source_bytes": src_bytes,
            "estimated_instructions": est_instructions,
            "has_loop": has_loop,
        })

    for hook, total_inst in sorted(hook_instructions.items()):
        if total_inst > SCRIPT_HOST_HOOK_BUDGET:
            warnings.append(
                f"Hook '{hook}' static instruction estimate ({total_inst}) exceeds {SCRIPT_HOST_HOOK_BUDGET} host hook budget."
            )

    fp = script_pack_fingerprint(normalized) if not errors else 0
    return {
        "valid": not errors,
        "errors": errors,
        "warnings": warnings,
        "variable_count": len(variables),
        "script_count": len(scripts),
        "enabled_count": enabled_count,
        "total_source_bytes": total_source_bytes,
        "hook_counts": hook_counts,
        "hook_instruction_estimates": hook_instructions,
        "per_script": per_script,
        "fingerprint": fp,
        "fingerprint_hex": f"{fp:016x}",
    }


def validate_script_pack_json(source: str | bytes) -> dict[str, Any]:
    """Parse strict ScriptPack JSON and return dry-run validation diagnostics."""
    try:
        pack = ScriptPack.from_json(source)
    except (ValidationError, ValueError, TypeError) as error:
        return {
            "valid": False,
            "errors": [{"script_id": "", "message": str(error), "line": 1, "column": 1, "offset": 0}],
            "warnings": [],
            "variable_count": 0,
            "script_count": 0,
            "enabled_count": 0,
            "total_source_bytes": 0,
            "hook_counts": {},
            "hook_instruction_estimates": {},
            "per_script": [],
            "fingerprint": 0,
            "fingerprint_hex": "0000000000000000",
        }
    return validate_script_pack_diagnostics(pack)


class _ScriptRuntimeFault(Exception):
    def __init__(self, code: str, message: str):
        super().__init__(message)
        self.code = code
        self.message = message


def _vm_trunc_div(a: int, b: int) -> int:
    if b == 0:
        raise _ScriptRuntimeFault("division_by_zero", "Division by zero")
    q = abs(a) // abs(b)
    return -q if (a < 0) != (b < 0) else q


def _vm_trunc_mod(a: int, b: int) -> int:
    if b == 0:
        raise _ScriptRuntimeFault("division_by_zero", "Modulo by zero")
    return a - _vm_trunc_div(a, b) * b


def _check_i64(value: int) -> int:
    if value < INT64_MIN or value > INT64_MAX:
        raise _ScriptRuntimeFault("overflow", "64-bit integer overflow")
    return value


class _ScriptInterpreter:
    """Bounded deterministic interpreter matching classic_agy_script_vm.hpp semantics."""

    def __init__(self, source: str, schema_by_name: dict[str, dict[str, Any]],
                 values: dict[str, int], budget: int):
        parser = _ScriptValidator(source, list(schema_by_name.values()))
        self.tokens = parser.tokens
        self.schema = schema_by_name
        self.values = values
        self.budget = budget
        self.instructions = 0
        self.index = 0
        self.depth = 0

    @property
    def token(self) -> str:
        return self.tokens[self.index][0]

    def step(self, count: int = 1) -> None:
        self.instructions += count
        if self.instructions > self.budget:
            self.instructions = self.budget
            raise _ScriptRuntimeFault("budget_exceeded", f"Instruction budget ({self.budget}) exceeded")

    def take(self, value: str) -> bool:
        if self.token != value:
            return False
        self.index += 1
        return True

    def expect(self, value: str) -> None:
        if not self.take(value):
            raise _ScriptRuntimeFault("syntax", f"Expected {value!r}")

    def _skip_statement(self) -> None:
        if self.take(";"):
            return
        if self.take("{"):
            while self.token != "}":
                self._skip_statement()
            self.expect("}")
            return
        if self.token in ("if", "while"):
            kind = self.token
            self.index += 1
            self.expect("(")
            depth = 1
            while depth > 0:
                tok = self.token
                self.index += 1
                if tok == "(":
                    depth += 1
                elif tok == ")":
                    depth -= 1
            self._skip_statement()
            if kind == "if" and self.take("else"):
                self._skip_statement()
            return
        while self.token and self.token != ";":
            self.index += 1
        self.expect(";")

    def run(self) -> None:
        while self.token:
            self._exec_statement()
        self.step(1)  # halt

    def _exec_statement(self) -> None:
        self.depth += 1
        if self.depth > 64:
            raise _ScriptRuntimeFault("limit", "Statement nesting limit exceeded")
        try:
            if self.take(";"):
                return
            if self.take("{"):
                while self.token != "}":
                    self._exec_statement()
                self.expect("}")
                return
            if self.token == "if":
                self.index += 1
                self.expect("(")
                cond, _ = self._eval_expr(1)
                self.expect(")")
                self.step(1)  # jump_if_false
                if cond:
                    self._exec_statement()
                    if self.take("else"):
                        self.step(1)  # jump over else
                        self._skip_statement()
                else:
                    self._skip_statement()
                    if self.take("else"):
                        self._exec_statement()
                return
            if self.token == "while":
                self.index += 1
                cond_start = self.index
                while True:
                    self.index = cond_start
                    self.expect("(")
                    cond, _ = self._eval_expr(1)
                    self.expect(")")
                    self.step(1)  # jump_if_false
                    if not cond:
                        self._skip_statement()
                        break
                    self._exec_statement()
                    self.step(1)  # loop jump back
                return
            name = self.token
            var = self.schema[name]
            if not var["writable"]:
                raise _ScriptRuntimeFault("context", f"Read-only variable: {name}")
            self.index += 1
            self.expect("=")
            val, _ = self._eval_expr(1)
            self.expect(";")
            self.step(1)  # store
            if val < var["min"] or val > var["max"]:
                raise _ScriptRuntimeFault("bounds", f"Value {val} out of bounds for {name} ({var['min']}..{var['max']})")
            self.values[name] = val
        finally:
            self.depth -= 1

    def _skip_expr(self, min_prec: int) -> None:
        depth = 0
        while self.token:
            tok = self.token
            if tok == "(":
                depth += 1
                self.index += 1
            elif tok == ")":
                if depth == 0:
                    return
                depth -= 1
                self.index += 1
            elif depth == 0 and (tok in (";", ",", "}") or _ScriptValidator._precedence.get(tok, 0) < min_prec
                                 and tok not in ("-", "+", "!", "true", "false", "min", "max", "clamp", "scale")
                                 and not tok[0].isdigit() and tok not in self.schema):
                return
            elif depth == 0 and tok in _ScriptValidator._precedence and _ScriptValidator._precedence[tok] < min_prec:
                return
            else:
                self.index += 1

    def _eval_expr(self, min_prec: int) -> tuple[int, str]:
        self.depth += 1
        if self.depth > 64:
            raise _ScriptRuntimeFault("limit", "Expression nesting limit exceeded")
        try:
            left_val, left_type = self._eval_unary()
            while _ScriptValidator._precedence.get(self.token, 0) >= min_prec:
                op = self.token
                prec = _ScriptValidator._precedence[op]
                self.index += 1
                if op == "&&":
                    self.step(2)  # jump_if_false / short-circuit
                    if not left_val:
                        self._skip_expr(prec + 1)
                        left_val, left_type = 0, "boolean"
                    else:
                        right_val, _ = self._eval_expr(prec + 1)
                        self.step(1)
                        left_val, left_type = (1 if right_val else 0), "boolean"
                    continue
                if op == "||":
                    self.step(2)
                    if left_val:
                        self._skip_expr(prec + 1)
                        left_val, left_type = 1, "boolean"
                    else:
                        right_val, _ = self._eval_expr(prec + 1)
                        self.step(1)
                        left_val, left_type = (1 if right_val else 0), "boolean"
                    continue
                right_val, right_type = self._eval_expr(prec + 1)
                self.step(1)
                if op == "+":
                    left_val = _check_i64(left_val + right_val)
                elif op == "-":
                    left_val = _check_i64(left_val - right_val)
                elif op == "*":
                    if left_type == "basis_points" and right_type == "basis_points":
                        left_val = _check_i64(_vm_trunc_div(left_val * right_val, 10000))
                        left_type = "basis_points"
                    else:
                        left_val = _check_i64(left_val * right_val)
                        left_type = "basis_points" if "basis_points" in (left_type, right_type) else "integer"
                elif op == "/":
                    if left_type == "basis_points" and right_type == "basis_points":
                        if right_val == 0:
                            raise _ScriptRuntimeFault("division_by_zero", "Division by zero")
                        left_val = _check_i64(_vm_trunc_div(left_val * 10000, right_val))
                    else:
                        left_val = _check_i64(_vm_trunc_div(left_val, right_val))
                elif op == "%":
                    left_val = _check_i64(_vm_trunc_mod(left_val, right_val))
                elif op == "==":
                    left_val, left_type = (1 if left_val == right_val else 0), "boolean"
                elif op == "!=":
                    left_val, left_type = (1 if left_val != right_val else 0), "boolean"
                elif op == "<":
                    left_val, left_type = (1 if left_val < right_val else 0), "boolean"
                elif op == "<=":
                    left_val, left_type = (1 if left_val <= right_val else 0), "boolean"
                elif op == ">":
                    left_val, left_type = (1 if left_val > right_val else 0), "boolean"
                elif op == ">=":
                    left_val, left_type = (1 if left_val >= right_val else 0), "boolean"
            return left_val, left_type
        finally:
            self.depth -= 1

    def _eval_number(self, negative: bool = False) -> tuple[int, str]:
        tok = self.token
        raw = tok.endswith("bp")
        body = tok[:-2] if raw else tok
        if "." in body:
            whole, frac = body.split(".")
            val = int(whole) * 10000 + int(frac.ljust(4, "0"))
            kind = "basis_points"
        else:
            val = int(body)
            kind = "basis_points" if raw else "integer"
        val = _check_i64(-val if negative else val)
        self.index += 1
        self.step(1)  # push
        return val, kind

    def _eval_unary(self) -> tuple[int, str]:
        if self.token in ("-", "+", "!"):
            op = self.token
            self.index += 1
            if op == "-" and self.token and self.token[0].isascii() and self.token[0].isdigit():
                return self._eval_number(True)
            val, kind = self._eval_unary()
            if op == "!":
                self.step(1)
                return (0 if val else 1), "boolean"
            if op == "-":
                self.step(1)
                return _check_i64(-val), kind
            return val, kind
        if self.take("("):
            val, kind = self._eval_expr(1)
            self.expect(")")
            return val, kind
        if self.token == "true":
            self.index += 1
            self.step(1)
            return 1, "boolean"
        if self.token == "false":
            self.index += 1
            self.step(1)
            return 0, "boolean"
        if self.token and self.token[0].isdigit():
            return self._eval_number()
        name = self.token
        if name in ("min", "max", "clamp", "scale"):
            self.index += 1
            self.expect("(")
            a, a_kind = self._eval_expr(1)
            self.expect(",")
            b, _ = self._eval_expr(1)
            if name == "clamp":
                self.expect(",")
                hi, _ = self._eval_expr(1)
                self.expect(")")
                self.step(1)
                if b > hi:
                    raise _ScriptRuntimeFault("bounds", "clamp(value, lo, hi) requires lo <= hi")
                return min(max(a, b), hi), a_kind
            self.expect(")")
            self.step(1)
            if name == "min":
                return min(a, b), a_kind
            if name == "max":
                return max(a, b), a_kind
            return _check_i64(_vm_trunc_div(a * b, 10000)), "integer"
        self.index += 1
        self.step(1)  # load
        return self.values[name], self.schema[name]["type"]


def sample_hook_scenario(preset: str = "halftime_trailing") -> dict[str, Any]:
    """Return deterministic sample match-state inputs for offline ScriptHook dry-run simulation."""
    presets = {
        "kickoff": {
            "hook": "on_kickoff", "difficulty": "story", "period": 1, "clock_remaining": 180,
            "home_score": 0, "away_score": 0, "active_stamina": 700, "is_fragile_actor": False,
        },
        "halftime_trailing": {
            "hook": "on_halftime", "difficulty": "story", "period": 1, "clock_remaining": 0,
            "home_score": 0, "away_score": 2, "active_stamina": 280, "is_fragile_actor": False,
        },
        "halftime_original": {
            "hook": "on_halftime", "difficulty": "original", "period": 1, "clock_remaining": 0,
            "home_score": 0, "away_score": 2, "active_stamina": 280, "is_fragile_actor": True,
        },
        "goal_scored": {
            "hook": "on_goal", "difficulty": "story", "period": 2, "clock_remaining": 95,
            "home_score": 2, "away_score": 1, "active_stamina": 510, "is_fragile_actor": False,
        },
        "stamina_tick": {
            "hook": "on_stamina_tick", "difficulty": "hard", "period": 1, "clock_remaining": 120,
            "home_score": 1, "away_score": 1, "active_stamina": 420, "is_fragile_actor": True,
        },
    }
    _require(preset in presets, f"Unknown simulation preset: {preset}")
    return dict(presets[preset])


def _format_simulated_banners(hook: str, banner_code: int, halftime_bonus_bps: int,
                              mod_title: str) -> dict[str, str]:
    labels = {
        "en": {"on_kickoff": "Kickoff hook", "on_halftime": "Halftime hook",
               "on_goal": "Goal hook", "on_stamina_tick": "Stamina hook"},
        "ar": {"on_kickoff": "ركلة البداية", "on_halftime": "استراحة الشوط",
               "on_goal": "هدف", "on_stamina_tick": "معدل اللياقة"},
        "ja": {"on_kickoff": "キックオフ", "on_halftime": "ハーフタイム",
               "on_goal": "ゴール", "on_stamina_tick": "スタミナ"},
    }
    suffix = f" #{banner_code}" if banner_code > 0 else ""
    if halftime_bonus_bps != 0:
        sign = "+" if halftime_bonus_bps > 0 else ""
        suffix += f" ({sign}{halftime_bonus_bps} bps)"
    return {
        lang: f"[{mod_title}] {labels[lang].get(hook, hook)}{suffix}"
        for lang in LANGUAGES
    }


def simulate_script_hook(
    pack: ScriptPack | dict[str, Any],
    hook: str,
    *,
    difficulty: str = "story",
    period: int = 1,
    clock_remaining: int = 180,
    home_score: int = 0,
    away_score: int = 0,
    active_stamina: int = 400,
    is_fragile_actor: bool = False,
    register_overrides: dict[str, int | bool] | None = None,
    budget: int = SCRIPT_HOST_HOOK_BUDGET,
    language: str = "en",
    mod_title: str = "Creator Studio Mod",
) -> dict[str, Any]:
    """Dry-run a ScriptPack hook deterministically with ClassicHostModManager budget/Original rules."""
    _enum(hook, SCRIPT_HOOKS, "gameplay hook")
    diff_map = {"original": 0, "story": 1, "hard": 2, "custom": 3}
    _require(difficulty in diff_map, f"Unsupported simulation difficulty: {difficulty}")
    _enum(language, LANGUAGES, "language")
    normalized = pack.to_dict() if isinstance(pack, ScriptPack) else ScriptPack.from_dict(pack).to_dict()
    diag = validate_script_pack_diagnostics(normalized)
    if not diag["valid"]:
        first = diag["errors"][0]
        raise ValidationError(f"Script pack invalid: {first['message']}")

    effective_budget = max(0, min(int(budget), SCRIPT_HOST_HOOK_BUDGET))
    schema_by_name = {v["name"]: v for v in normalized["variables"]}
    registers = {v["name"]: int(v["initial"]) for v in normalized["variables"]}

    for name, raw_val in (register_overrides or {}).items():
        _require(name in schema_by_name, f"Unknown script register: {name}")
        var = schema_by_name[name]
        _require(var["writable"], f"Script register is read-only: {name}")
        val = int(raw_val) if type(raw_val) is bool else raw_val
        _require(type(val) is int, f"Register {name} expects integer/boolean")
        if var["type"] == "boolean":
            _require(val in (0, 1), f"Boolean register {name} requires 0 or 1")
        _require(var["min"] <= val <= var["max"], f"Register {name} out of bounds")
        registers[name] = val

    host_inputs = {
        "difficulty_id": diff_map[difficulty],
        "match_period": int(period),
        "clock_remaining": int(clock_remaining),
        "home_score": int(home_score),
        "away_score": int(away_score),
        "active_stamina": int(active_stamina),
        "is_fragile_actor": 1 if is_fragile_actor else 0,
    }
    for name, raw_val in host_inputs.items():
        if name in schema_by_name:
            var = schema_by_name[name]
            clamped = max(var["min"], min(var["max"], raw_val))
            if var["type"] == "boolean":
                clamped = max(var["min"], min(var["max"], 1 if clamped else 0))
            registers[name] = clamped

    if "banner_triggered" in schema_by_name and schema_by_name["banner_triggered"]["writable"]:
        var = schema_by_name["banner_triggered"]
        registers["banner_triggered"] = max(var["min"], min(var["max"], 0))

    pre_values = dict(registers)
    working = dict(registers)
    instructions_used = 0
    for entry in normalized["scripts"]:
        if not entry["enabled"] or entry["hook"] != hook:
            continue
        remaining = effective_budget - instructions_used
        interp = _ScriptInterpreter(entry["source"], schema_by_name, working, remaining)
        try:
            interp.run()
            instructions_used += interp.instructions
        except _ScriptRuntimeFault as fault:
            instructions_used = min(effective_budget, instructions_used + interp.instructions)
            return {
                "ok": False,
                "executed": False,
                "hook": hook,
                "difficulty": difficulty,
                "instructions_used": instructions_used,
                "effective_budget": effective_budget,
                "error_code": fault.code,
                "error_message": fault.message,
                "registers": pre_values,
                "changes": {},
                "banner_triggered": False,
                "banner_code": pre_values.get("banner_code", 0),
                "halftime_recovery_bonus_bps": 0,
                "stamina_drain_scale_bps": 10000,
                "has_notification": False,
                "banner_text": "",
                "banners": {"en": "", "ar": "", "ja": ""},
                "telemetry_summary": (
                    f"[sim] hook={hook} error={fault.message} "
                    f"instructions={instructions_used}/{effective_budget}"
                ),
            }

    executed = instructions_used > 0
    changes = {
        name: {"before": pre_values[name], "after": working[name]}
        for name in sorted(working) if working[name] != pre_values[name]
    }
    banner_triggered = bool(working.get("banner_triggered", 0))
    banner_code = int(working.get("banner_code", 0))
    raw_ht = max(-2500, min(5000, int(working.get("halftime_recovery_bonus_bps", 0))))
    raw_drain = max(2500, min(25000, int(working.get("stamina_drain_scale_bps", 10000))))
    is_original = difficulty == "original"
    ht_bonus = 0 if is_original else raw_ht
    drain_scale = 10000 if is_original else raw_drain

    modifier_triggered = (not is_original) and (
        ("halftime_recovery_bonus_bps" in changes and ht_bonus != 0)
        or ("stamina_drain_scale_bps" in changes and drain_scale != 10000)
    )
    has_notification = (
        banner_triggered
        or ("banner_code" in changes and banner_code > 0)
        or modifier_triggered
    )
    banners = (_format_simulated_banners(hook, banner_code, ht_bonus, mod_title)
               if has_notification else {"en": "", "ar": "", "ja": ""})
    delta_str = ",".join(f"{k}:{v['before']}->{v['after']}" for k, v in changes.items())
    telemetry = f"[sim] hook={hook} instructions={instructions_used}/{effective_budget}"
    if delta_str:
        telemetry += f" changes=[{delta_str}]"
    if is_original and (raw_ht != 0 or raw_drain != 10000):
        telemetry += " (modifiers locked in Original)"

    return {
        "ok": True,
        "executed": executed,
        "hook": hook,
        "difficulty": difficulty,
        "instructions_used": instructions_used,
        "effective_budget": effective_budget,
        "error_code": "none",
        "error_message": "",
        "registers": working,
        "changes": changes,
        "banner_triggered": banner_triggered,
        "banner_code": banner_code,
        "halftime_recovery_bonus_bps": ht_bonus,
        "stamina_drain_scale_bps": drain_scale,
        "has_notification": has_notification,
        "banner_text": banners[language],
        "banners": banners,
        "telemetry_summary": telemetry,
    }


def _semver(value: Any) -> tuple[int, int, int]:
    _string(value, "semantic version", 32, False)
    _require(re.fullmatch(r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", value, re.ASCII)
             is not None, "Expected strict major.minor.patch version")
    return tuple(_integer(int(v), 0, UINT32_MAX, "version component") for v in value.split("."))


class ModManifest(_Document):
    max_bytes = 4 * 1024 * 1024

    @classmethod
    def new(cls, pack_id: str = "creator.pack"):
        return cls(dict(schema_version=1, pack_id=pack_id, version="1.0.0",
                        title={"en": "Creator Pack", "ar": "حزمة إبداعية", "ja": "クリエイターパック"},
                        description=dict.fromkeys(LANGUAGES, ""), author="Creator", license="All rights reserved",
                        target_engine_api="1.0.0", layers={}))

    def _normalize(self, data):
        _keys(data, ("schema_version", "pack_id", "version", "title", "author", "license",
                     "target_engine_api", "layers"), ("description",), "mod manifest")
        _integer(data["schema_version"], 1, 1, "schema_version")
        identifier = _string(data["pack_id"], "pack_id", 64, False)
        _require(re.fullmatch(r"[a-z0-9](?:[a-z0-9_.-]*[a-z0-9])?", identifier, re.ASCII) is not None
                 and ".." not in identifier, "Invalid pack ID")
        _semver(data["version"])
        api = _semver(data["target_engine_api"])
        _require(api[0] == 1 and api <= (1, 0, 0), "Incompatible target engine API")
        data["title"] = _text(data["title"], partial=True)
        _require(any(v.strip(" \r\n\t") for v in data["title"].values()), "Title must contain nonblank text")
        data["description"] = _text(data.get("description", {}), partial=True)
        for name in ("author", "license"):
            _require(bool(_string(data[name], name).strip(" \r\n\t")), f"{name} must be nonblank")
        _keys(data["layers"], (), MANIFEST_LAYERS, "manifest layers")
        for path in data["layers"].values():
            validate_asset_path(path, ascii_only=False, max_bytes=260)
        return {key: data[key] for key in ("schema_version", "pack_id", "version", "title", "description",
                                         "author", "license", "target_engine_api", "layers")}


@dataclass
class StudioProject:
    """Authoring envelope; each contained document retains its own native schema."""
    manifest: ModManifest = field(default_factory=ModManifest.new)
    scenes: list[SceneDocument] = field(default_factory=list)
    characters: CharacterCatalog = field(default_factory=CharacterCatalog.new)
    scripts: ScriptPack = field(default_factory=ScriptPack.new)
    # Authoring-only locator, relative to the project file. Export rebases it to
    # '.', so an exported kit never leaks the creator's machine-specific root.
    asset_root: str = "."

    @classmethod
    def new(cls):
        return cls()

    def validate(self):
        _string(self.asset_root, "project asset root", 4096, False)
        _require(bool(self.asset_root), "Project asset root cannot be empty")
        _require(isinstance(self.manifest, ModManifest) and isinstance(self.characters, CharacterCatalog)
                 and isinstance(self.scripts, ScriptPack), "Invalid project document types")
        _array(self.scenes, "scenes", 1000)
        identifiers = []
        for scene in self.scenes:
            _require(isinstance(scene, SceneDocument), "Expected SceneDocument")
            identifiers.append({"id": scene.to_dict()["id"]})
        _unique(identifiers, "id", "project scenes")

    def to_dict(self):
        self.validate()
        return {"studio_version": 1, "manifest": self.manifest.to_dict(),
                "scenes": [s.to_dict() for s in self.scenes], "characters": self.characters.to_dict(),
                "scripts": self.scripts.to_dict(), "asset_root": self.asset_root}

    def to_json(self):
        return _dump(self.to_dict(), 32 * 1024 * 1024, 1000000)

    @classmethod
    def from_dict(cls, data):
        _keys(data, ("studio_version", "manifest", "scenes", "characters", "scripts"),
              ("asset_root",), label="studio project")
        _integer(data["studio_version"], 1, 1, "studio_version")
        project = cls(ModManifest.from_dict(data["manifest"]),
                      [SceneDocument.from_dict(s) for s in _array(data["scenes"], "scenes", 1000)],
                      CharacterCatalog.from_dict(data["characters"]), ScriptPack.from_dict(data["scripts"]),
                      data.get("asset_root", "."))
        project.validate()
        return project

    @classmethod
    def from_json(cls, source):
        return cls.from_dict(strict_json_loads(source, 32 * 1024 * 1024, 1000000))


class StudioController:
    """Copy/validate/commit transactions. Failed edits never change the revision."""
    def __init__(self, project: StudioProject | None = None):
        self._project = copy.deepcopy(project or StudioProject.new())
        self._project.validate()
        self.revision = 0

    @property
    def project(self):
        return copy.deepcopy(self._project)

    def _commit(self, operation: Callable[[StudioProject], None]):
        candidate = copy.deepcopy(self._project)
        operation(candidate)
        candidate.validate()
        self._project = candidate
        self.revision += 1

    @staticmethod
    def _index(records, identity, key="id"):
        for index, record in enumerate(records):
            if record[key] == identity:
                return index
        raise ValidationError(f"Unknown {key}: {identity}")

    def add_scene(self, scene: SceneDocument):
        self._commit(lambda p: p.scenes.append(copy.deepcopy(scene)))

    def replace_scene(self, identity: str, scene: SceneDocument):
        def change(p):
            index = self._index([s.to_dict() for s in p.scenes], identity)
            p.scenes[index] = copy.deepcopy(scene)
        self._commit(change)

    def delete_scene(self, identity: str):
        def change(p):
            index = self._index([s.to_dict() for s in p.scenes], identity)
            p.scenes.pop(index)
        self._commit(change)

    def _edit_record(self, scene_id, collection, record, identity, track_id, action):
        _require(collection in ("layers", "keyframes", "camera_track", "audio_cues", "dialogue_cues", "markers"),
                 "Unknown scene collection")
        def change(p):
            scene_index = self._index([s.to_dict() for s in p.scenes], scene_id)
            data = p.scenes[scene_index].to_dict()
            if collection == "keyframes":
                layer = data["layers"][self._index(data["layers"], track_id)]
                sequence = layer["keyframes"]
            else:
                sequence = data[collection]
            key = "tick" if collection in ("keyframes", "camera_track") else "id"
            if action == "add":
                sequence.append(copy.deepcopy(record))
            elif action == "replace":
                sequence[self._index(sequence, identity, key)] = copy.deepcopy(record)
            else:
                sequence.pop(self._index(sequence, identity, key))
            order = "start_tick" if collection == "dialogue_cues" else "tick"
            if collection in ("keyframes", "camera_track", "audio_cues", "dialogue_cues"):
                # Explicit authoring operations insert in timeline order; imports stay strict.
                _require(all(type(r) is dict and type(r.get(order)) is int for r in sequence), "Invalid timeline record")
                sequence.sort(key=lambda r: r[order])
            p.scenes[scene_index] = SceneDocument.from_dict(data)
        self._commit(change)

    def add_record(self, scene_id, collection, record, *, track_id=None):
        self._edit_record(scene_id, collection, record, None, track_id, "add")

    def replace_record(self, scene_id, collection, identity, record, *, track_id=None):
        self._edit_record(scene_id, collection, record, identity, track_id, "replace")

    def delete_record(self, scene_id, collection, identity, *, track_id=None):
        self._edit_record(scene_id, collection, None, identity, track_id, "delete")

    def _edit_document_list(self, attribute, collection, identity, record, action, key="id"):
        def change(p):
            document = getattr(p, attribute)
            data = document.to_dict()
            sequence = data[collection]
            if action == "add":
                sequence.append(copy.deepcopy(record))
            elif action == "replace":
                sequence[self._index(sequence, identity, key)] = copy.deepcopy(record)
            else:
                sequence.pop(self._index(sequence, identity, key))
            setattr(p, attribute, type(document).from_dict(data))
        self._commit(change)

    def add_character(self, profile):
        self._edit_document_list("characters", "characters", None, profile, "add")

    def replace_character(self, identity, profile):
        self._edit_document_list("characters", "characters", identity, profile, "replace")

    def delete_character(self, identity):
        self._edit_document_list("characters", "characters", identity, None, "delete")

    def add_script(self, script):
        self._edit_document_list("scripts", "scripts", None, script, "add")

    def replace_script(self, identity, script):
        self._edit_document_list("scripts", "scripts", identity, script, "replace")

    def delete_script(self, identity):
        self._edit_document_list("scripts", "scripts", identity, None, "delete")

    def set_variables(self, variables):
        def change(p):
            data = p.scripts.to_dict()
            data["variables"] = copy.deepcopy(variables)
            p.scripts = ScriptPack.from_dict(data)
        self._commit(change)

    def set_manifest(self, manifest: ModManifest):
        self._commit(lambda p: setattr(p, "manifest", copy.deepcopy(manifest)))

    def set_script_pack(self, pack: ScriptPack):
        self._commit(lambda p: setattr(p, "scripts", copy.deepcopy(pack)))

    def replace_project(self, project: StudioProject):
        candidate = copy.deepcopy(project)
        candidate.validate()
        self._project = candidate
        self.revision += 1


def _trunc_div(numerator, denominator):
    result = abs(numerator) // abs(denominator)
    return -result if (numerator < 0) != (denominator < 0) else result


def _sample_keys(keys: list, tick: int, default: dict, numeric_fields: tuple) -> tuple[dict, bool]:
    earlier = [k for k in keys if k["tick"] <= tick]
    value = copy.deepcopy(earlier[-1] if earlier else default)
    if earlier:
        previous = earlier[-1]
        following = next((k for k in keys if k["tick"] > tick), None)
        if previous["easing"] == "linear" and following:
            for name in numeric_fields:
                value[name] = previous[name] + _trunc_div((following[name] - previous[name]) * (tick - previous["tick"]),
                                                        following["tick"] - previous["tick"])
    value["tick"] = tick
    return value, bool(earlier)


def evaluate_scene(scene: SceneDocument, tick: int) -> dict:
    data = scene.to_dict()
    _integer(tick, 0, data["duration_ticks"] - 1, "preview tick")
    layers = []
    for layer in data["layers"]:
        value, present = _sample_keys(layer["keyframes"], tick, new_layer_key(),
                                      ("x", "y", "scale_bp", "opacity_bp"))
        layers.append({"id": layer["id"], "kind": layer["kind"], "asset_path": layer["asset_path"],
                       "visible": present and value["opacity_bp"] != 0, "value": value})
    value, _ = _sample_keys(data["camera_track"], tick, new_camera_key(),
                            ("pan_x", "pan_y", "zoom_bp", "shake_amplitude", "flash_alpha"))
    amplitude = value["shake_amplitude"]
    shake_x, shake_y = ((amplitude, 0), (0, -amplitude), (-amplitude, 0), (0, amplitude))[tick % 4]
    bgm = ""
    for cue in data["audio_cues"]:
        if cue["tick"] <= tick and cue["bgm_cue"]:
            bgm = cue["bgm_cue"]
    return {"scene_id": data["id"], "tick": tick, "layers": layers,
            "camera": {"value": value, "shake_x": shake_x, "shake_y": shake_y,
                       "resolved_pan_x": value["pan_x"] + shake_x, "resolved_pan_y": value["pan_y"] + shake_y},
            "active_bgm": bgm, "audio_cues": [c for c in data["audio_cues"] if c["tick"] == tick],
            "dialogue": [{"cue": cue, "en_rtl": False, "ar_rtl": True, "ja_rtl": False}
                         for cue in data["dialogue_cues"] if cue["start_tick"] <= tick < cue["end_tick"]]}


CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS: dict[str, dict[str, Any]] = {
    "drive_shot": {
        "actor_id": 1,
        "speaker": {"en": "Tsubasa Oozora", "ar": "تسوباسا أوزورا", "ja": "大空翼"},
        "setup_text": {
            "en": "Here comes the curve... Drive Shot!",
            "ar": "تتجه الكرة بدوران حاد... التسديدة اللولبية!",
            "ja": "いくぞ……ドライブシュート！",
        },
        "release_text": {
            "en": "Drive Shot!! Watch it dip!",
            "ar": "التسديدة اللولبية!! انطلقي نحو المرمى!",
            "ja": "ドライブシュート！！落ちろ！",
        },
    },
    "twin_shot": {
        "actor_id": 1,
        "speaker": {"en": "Tsubasa & Misaki", "ar": "تسوباسا وميساكي", "ja": "翼＆岬"},
        "setup_text": {
            "en": "Now, Misaki! On three!",
            "ar": "الآن يا ميساكي! لنسدد معاً!",
            "ja": "いくよ、岬くん！呼吸を合わせて！",
        },
        "release_text": {
            "en": "Twin Shot!!",
            "ar": "التسديدة المزدوجة!!",
            "ja": "ツインシュート！！",
        },
    },
    "tiger_shot": {
        "actor_id": 4,
        "speaker": {"en": "Kojiro Hyuga", "ar": "كوجيرو هيوغا", "ja": "日向小次郎"},
        "setup_text": {
            "en": "Blast straight through the wall!",
            "ar": "سأخترق الدفاع بهذه التسديدة!",
            "ja": "壁ごとぶち抜くぜ！",
        },
        "release_text": {
            "en": "Tiger Shot!!",
            "ar": "تسديدة النمر!!",
            "ja": "タイガーショット！！",
        },
    },
    "sggk_catch": {
        "actor_id": 3,
        "speaker": {"en": "Wakabayashi", "ar": "واكاباياشي", "ja": "若林源三"},
        "setup_text": {
            "en": "Not inside my penalty box!",
            "ar": "لن تمر الكرة من منطقة الجزاء!",
            "ja": "ペナルティエリア外からは止められる！",
        },
        "release_text": {
            "en": "S.G.G.K. Catch!",
            "ar": "الصد الخارق!",
            "ja": "S.G.G.K.キャッチ！",
        },
    },
}


def build_special_move_preview_scene(move_id: str = "drive_shot",
                                     *,
                                     actor_id: int | None = None,
                                     duration_ticks: int = 60,
                                     fps: int = 30) -> SceneDocument:
    """Build a deterministic Special-Move cutscene with portrait swaps, flash/shake FX, and Arabic RTL text."""
    _require(move_id in CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS, f"Unknown special move preview preset: {move_id}")
    _integer(duration_ticks, 20, 600, "duration_ticks")
    _integer(fps, 1, 120, "fps")
    spec = CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS[move_id]
    aid = spec["actor_id"] if actor_id is None else _integer(actor_id, 1, MAX_CLASSIC_ACTOR_ID, "actor_id")
    mid = duration_ticks // 2
    flash_peak = min(duration_ticks - 1, mid + 2)
    tail_tick = min(duration_ticks - 1, mid + max(4, duration_ticks // 4))

    return SceneDocument.from_dict({
        "format_version": 1,
        "id": f"special_move_{move_id}",
        "duration_ticks": duration_ticks,
        "fps": fps,
        "layers": [
            {
                "id": "bg_stadium",
                "kind": "background",
                "asset_path": "assets/scenes/stadium.png",
                "keyframes": [new_layer_key(0)],
            },
            {
                "id": "fx_speed_lines",
                "kind": "speed_lines",
                "asset_path": "assets/scenes/speed_lines.png",
                "keyframes": [
                    dict(new_layer_key(0), opacity_bp=2500),
                    dict(new_layer_key(mid), opacity_bp=9500, easing="linear"),
                ],
            },
            {
                "id": f"character:{aid}:portrait:determined",
                "kind": "portrait",
                "asset_path": f"assets/portraits/actor_{aid}_determined.png",
                "keyframes": [
                    dict(new_layer_key(0), x=12, y=36, opacity_bp=10000),
                    dict(new_layer_key(mid), x=12, y=36, opacity_bp=0),
                ],
            },
            {
                "id": f"character:{aid}:portrait:shouting",
                "kind": "portrait",
                "asset_path": f"assets/portraits/actor_{aid}_shouting.png",
                "keyframes": [
                    dict(new_layer_key(0), x=12, y=36, opacity_bp=0),
                    dict(new_layer_key(mid), x=12, y=36, opacity_bp=10000),
                ],
            },
        ],
        "camera_track": [
            dict(new_camera_key(0), zoom_bp=10000, shake_amplitude=0, flash_alpha=0, easing="linear"),
            dict(new_camera_key(max(1, mid - 4)), zoom_bp=11500, shake_amplitude=3, flash_alpha=2500, easing="linear"),
            dict(new_camera_key(mid), zoom_bp=12500, shake_amplitude=6, flash_alpha=8500, easing="linear"),
            dict(new_camera_key(flash_peak), zoom_bp=12200, shake_amplitude=5, flash_alpha=4500, easing="linear"),
            dict(new_camera_key(tail_tick), zoom_bp=10800, shake_amplitude=1, flash_alpha=0, easing="step"),
        ],
        "audio_cues": [],
        "dialogue_cues": [
            {
                "id": "move_setup",
                "start_tick": 0,
                "end_tick": mid,
                "speaker": dict(spec["speaker"]),
                "text": dict(spec["setup_text"]),
                "choices": [],
            },
            {
                "id": "move_release",
                "start_tick": mid,
                "end_tick": duration_ticks,
                "speaker": dict(spec["speaker"]),
                "text": dict(spec["release_text"]),
                "choices": [],
            },
        ],
        "markers": [],
    })


class ScenePreviewController:
    def __init__(self, scene: SceneDocument):
        self.scene = copy.deepcopy(scene)
        self.tick, self.playing, self._entry_pending = 0, False, True

    def snapshot(self, events=False):
        result = evaluate_scene(self.scene, self.tick)
        if not events:
            result["audio_cues"] = []
        return result

    def seek(self, tick):
        _integer(tick, 0, self.scene.to_dict()["duration_ticks"] - 1, "preview tick")
        self.tick, self.playing, self._entry_pending = tick, False, True
        return self.snapshot()

    def play(self):
        events = self._entry_pending
        self._entry_pending, self.playing = False, True
        return self.snapshot(events)

    def pause(self):
        self.playing = False

    def advance(self):
        if not self.playing:
            return self.snapshot()
        if self.tick + 1 >= self.scene.to_dict()["duration_ticks"]:
            self.playing = False
            return self.snapshot()
        self.tick += 1
        return self.snapshot(True)


def load_project(path: str | Path) -> StudioProject:
    path = Path(path)
    if path.is_dir():
        path = path / "creator_project.json"
    _require(path.stat().st_size <= 32 * 1024 * 1024, "Project exceeds 32 MiB")
    return StudioProject.from_json(path.read_bytes())


def resolve_project_asset_root(project: StudioProject, project_path: str | Path) -> Path:
    path = Path(project_path).absolute()
    parent = path if path.is_dir() else path.parent
    locator = Path(project.asset_root)
    unresolved = locator if locator.is_absolute() else parent / locator
    _reject_links(unresolved.absolute())
    return unresolved.resolve()


def save_project(project: StudioProject, path: str | Path) -> None:
    payload = project.to_json().encode("utf-8")
    path = Path(path).absolute()
    _require(not path.is_symlink(), "Cannot save over a symbolic link")
    _reject_links(path.parent)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".creator-save-", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(payload)
        os.replace(temporary, path)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()


@dataclass(frozen=True)
class SafetyViolation:
    path: str
    reason: str


@dataclass
class SafetyReport:
    violations: list[SafetyViolation] = field(default_factory=list)

    @property
    def passed(self):
        return not self.violations


def _reject_links(path: Path) -> None:
    for part in (path, *path.parents):
        if part.exists() or part.is_symlink():
            info = part.lstat()
            _require(not stat.S_ISLNK(info.st_mode)
                     and not (getattr(info, "st_file_attributes", 0) & 0x400),
                     f"Symlink/junction/reparse path rejected: {part}")


def safe_asset_file(root: str | Path, relative: str) -> Path:
    validate_asset_path(relative, ascii_only=False, max_bytes=260)
    root = Path(root).absolute()
    candidate = root.joinpath(*relative.split("/"))
    _reject_links(candidate)
    _require(root.is_dir(), f"Asset root does not exist: {root}")
    _require(candidate.resolve().is_relative_to(root.resolve()), f"Asset escapes root: {relative}")
    _require(candidate.is_file(), f"Missing asset file: {relative}")
    info = candidate.stat()
    _require(stat.S_ISREG(info.st_mode) and info.st_size <= 64 * 1024 * 1024,
             f"Asset must be a regular file <=64 MiB: {relative}")
    return candidate


def _check_signature(payload: bytes, relative: str) -> None:
    forbidden = (b"NES\x1a", b"UNIF", b"FDS\x1a", b"PATCH", b"BPS1", b"UPS1", b"\xd6\xc3\xc4",
                 b"MZ", b"\x7fELF", b"PK\x03\x04", b"PK\x05\x06", b"7z\xbc\xaf\x27\x1c",
                 b"Rar!", b"\x1f\x8b", b"CMJ", b"FCSX", b"FCEU", b"\xca\xfe\xba\xbe")
    _require(not any(payload.startswith(header) for header in forbidden),
             f"Zero-ROM safety: forbidden ROM/patch/private/binary signature in {relative}")


def _asset_bytes(root: Path, relative: str) -> bytes:
    path = safe_asset_file(root, relative)
    before = path.stat()
    descriptor = os.open(path, os.O_RDONLY | getattr(os, "O_BINARY", 0) | getattr(os, "O_NOFOLLOW", 0))
    with os.fdopen(descriptor, "rb") as stream:
        current = os.fstat(stream.fileno())
        _require(stat.S_ISREG(current.st_mode) and (before.st_dev, before.st_ino) == (current.st_dev, current.st_ino),
                 f"Asset changed during safety check: {relative}")
        payload = stream.read(64 * 1024 * 1024 + 1)
    _require(len(payload) <= 64 * 1024 * 1024, f"Asset exceeds 64 MiB: {relative}")
    _reject_links(path)
    _check_signature(payload, relative)
    return payload


def _asset_bytes_or_staged(root: Path, relative: str, staged_assets: dict[str, bytes] | None = None) -> bytes:
    validate_asset_path(relative, ascii_only=False, max_bytes=260)
    if isinstance(staged_assets, dict) and relative in staged_assets:
        payload = staged_assets[relative]
        _require(isinstance(payload, (bytes, bytearray)), f"Staged asset must be bytes: {relative}")
        raw = bytes(payload)
        _require(len(raw) <= 64 * 1024 * 1024, f"Asset exceeds 64 MiB: {relative}")
        _check_signature(raw, relative)
        return raw
    return _asset_bytes(root, relative)


def project_asset_paths(project: StudioProject) -> list[str]:
    project.validate()
    paths = set(project.manifest.to_dict()["layers"].values())
    for scene in project.scenes:
        data = scene.to_dict()
        paths.update(layer["asset_path"] for layer in data["layers"])
        for cue in data["audio_cues"]:
            paths.update(p for p in (cue["bgm_cue"], cue["sfx_cue"]) if p)
    for profile in project.characters.to_dict()["characters"]:
        for clip in profile["field_clips"].values():
            paths.update(clip["frames"])
        paths.update(profile["portraits"].values())
        paths.update(profile["cinema_layers"].values())
        for move in profile["special_moves"].values():
            paths.update(move.values())
    return sorted(paths)


def validate_project_files(project: StudioProject, asset_root: str | Path) -> SafetyReport:
    report = SafetyReport()
    total = 0
    staged = getattr(project, "_staged_assets", None)
    for relative in project_asset_paths(project):
        try:
            total += len(_asset_bytes_or_staged(Path(asset_root), relative, staged))
            _require(total <= 256 * 1024 * 1024, "Kit assets exceed 256 MiB")
        except (ValidationError, OSError) as error:
            report.violations.append(SafetyViolation(relative, str(error)))
    return report


def scan_pack_tree(root: str | Path) -> SafetyReport:
    """Scan every output file, including files absent from the manifest."""
    root = Path(root).absolute()
    report = SafetyReport()
    try:
        _reject_links(root)
        _require(root.is_dir(), "Pack folder does not exist")
        seen = set()
        def walk_error(error):
            report.violations.append(SafetyViolation(str(error.filename), str(error)))
        for directory, dirs, files in os.walk(root, followlinks=False, onerror=walk_error):
            for name in dirs + files:
                path = Path(directory) / name
                relative = path.relative_to(root).as_posix()
                try:
                    validate_asset_path(relative, ascii_only=False, max_bytes=260)
                    _reject_links(path)
                    folded = relative.casefold()
                    _require(folded not in seen, "Case-insensitive pack path collision")
                    seen.add(folded)
                    if name in files:
                        _asset_bytes(root, relative)
                except (ValidationError, OSError) as error:
                    report.violations.append(SafetyViolation(relative, str(error)))
    except (ValidationError, OSError) as error:
        report.violations.append(SafetyViolation(".", str(error)))
    return report


def export_kit(project: StudioProject, destination: str | Path, asset_root: str | Path = ".") -> Path:
    """Write native documents and referenced resources, with no partial final kit."""
    project.validate()
    asset_root = Path(asset_root).absolute()
    _reject_links(asset_root)
    _require(asset_root.is_dir(), "Asset root must be an existing directory")
    destination = Path(destination).absolute()
    _reject_links(destination)
    _require(not destination.exists(), "Export destination already exists; choose a new folder")
    _require(destination.parent.is_dir(), "Export parent folder must already exist")
    portable_project = copy.deepcopy(project)
    portable_project.asset_root = "."
    generated = {"mod_manifest.json": project.manifest.to_json().encode("utf-8"),
                 "characters.json": project.characters.to_json().encode("utf-8"),
                 "scripts.json": project.scripts.to_json().encode("utf-8"),
                 "creator_project.json": portable_project.to_json().encode("utf-8")}
    generated.update({f"scenes/{index:04d}.json": scene.to_json().encode("utf-8")
                      for index, scene in enumerate(project.scenes)})
    copied, total = {}, 0
    staged_assets = getattr(project, "_staged_assets", None)
    for relative in project_asset_paths(project):
        folded = relative.casefold()
        for existing in (*generated, *copied):
            other = existing.casefold()
            _require(folded != other and not folded.startswith(other + "/") and not other.startswith(folded + "/"),
                     f"Export path collision: {relative} and {existing}")
        payload = _asset_bytes_or_staged(Path(asset_root), relative, staged_assets)
        total += len(payload)
        _require(total <= 256 * 1024 * 1024, "Kit assets exceed 256 MiB")
        copied[relative] = payload
    with tempfile.TemporaryDirectory(prefix=".creator-export-", dir=destination.parent) as temporary:
        stage = Path(temporary) / "kit"
        stage.mkdir()
        for relative, payload in {**generated, **copied}.items():
            path = stage.joinpath(*relative.split("/"))
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(payload)
        report = scan_pack_tree(stage)
        _require(report.passed, "Export safety checks failed: " + "; ".join(v.reason for v in report.violations))
        _reject_links(destination)
        _require(not destination.exists(), "Export destination appeared during export")
        stage.rename(destination)
    return destination


def _import_tool_sibling(module_name: str):
    """Import a sibling module under `tools/` regardless of sys.path entry style."""
    import importlib
    try:
        return importlib.import_module(f"tools.{module_name}")
    except ImportError:
        tools_dir = str(Path(__file__).resolve().parent)
        if tools_dir not in sys.path:
            sys.path.insert(0, tools_dir)
        return importlib.import_module(module_name)


DEFAULT_BUNDLE_AUDIO_CUES = (
    "text_typewriter_blip",
    "referee_whistle_short",
    "ball_kick_shot",
    "crowd_goal_cheer",
)

CLASSIC_AUDIO_CUES: tuple[str, ...] = (
    "title_theme", "pre_match_briefing", "home_possession_bgm",
    "away_possession_bgm", "penalty_area_tension_bgm", "special_duel_bgm",
    "halftime_tactics_bgm", "victory_result_bgm", "defeat_result_bgm",
    "penalty_shootout_bgm", "menu_cursor", "menu_confirm", "menu_cancel",
    "referee_whistle_short", "referee_whistle_long", "ball_kick_pass",
    "ball_kick_shot", "special_shot_charge", "special_shot_roar",
    "tackle_impact", "player_blow_away", "keeper_catch", "keeper_punch",
    "goal_post_clang", "crowd_goal_cheer", "text_typewriter_blip",
)

CLASSIC_AUDIO_CUE_ALIASES: dict[str, str] = {
    "kickoff": "pre_match_briefing",
    "home_possession": "home_possession_bgm",
    "away_possession": "away_possession_bgm",
    "halftime": "halftime_tactics_bgm",
    "victory": "victory_result_bgm",
    "defeat": "defeat_result_bgm",
    "penalty_shootout": "penalty_shootout_bgm",
    "special_duel": "special_duel_bgm",
}

CORE_CLASSIC_AUDIO_ROUTING_CUES: tuple[str, ...] = (
    "pre_match_briefing",
    "home_possession_bgm",
    "away_possession_bgm",
    "halftime_tactics_bgm",
    "victory_result_bgm",
    "ball_kick_pass",
    "ball_kick_shot",
    "keeper_catch",
    "keeper_punch",
    "crowd_goal_cheer",
    "referee_whistle_short",
    "referee_whistle_long",
)


def build_classic_story_pack(project: StudioProject) -> dict[str, Any]:
    """Convert a StudioProject's scenes and manifest into a ClassicStoryScript dictionary."""
    project.validate()
    manifest_data = project.manifest.to_dict()
    all_scene_ids = {
        (str(scene.to_dict().get("id", "preview_scene")) or "preview_scene")
        for scene in project.scenes
    }
    scenes_out = []
    for scene in project.scenes:
        sd = scene.to_dict()
        lines_out = []
        for cue in sd.get("dialogue_cues", []):
            line_entry: dict[str, Any] = {
                "speaker": copy.deepcopy(cue.get("speaker", {"en": "Narrator", "ar": "الراوي", "ja": "ナレーター"})),
                "body": copy.deepcopy(cue.get("text", {"en": "...", "ar": "...", "ja": "..."})),
            }
            choices_out = []
            for choice in cue.get("choices", []):
                ch_entry: dict[str, Any] = {
                    "choice_id": str(choice.get("id", "")),
                    "label": copy.deepcopy(choice.get("label", {"en": "Continue", "ar": "متابعة", "ja": "次へ"})),
                }
                target_id = str(choice.get("target_id", ""))
                if target_id and target_id in all_scene_ids:
                    ch_entry["next_scene_id"] = target_id
                choices_out.append(ch_entry)
            if choices_out:
                line_entry["choices"] = choices_out
            lines_out.append(line_entry)
        if not lines_out:
            lines_out.append({
                "speaker": copy.deepcopy(manifest_data.get("title", {"en": "Studio", "ar": "الاستوديو", "ja": "スタジオ"})),
                "body": copy.deepcopy(manifest_data.get("description", {"en": "Preview ready.", "ar": "المعاينة جاهزة.", "ja": "プレビュー準備完了。"})),
            })
        scenes_out.append({
            "scene_id": str(sd.get("id", "preview_scene")) or "preview_scene",
            "background_key": "pitch_kickoff",
            "provenance": "custom_script",
            "skippable": True,
            "lines": lines_out,
        })
    if not scenes_out:
        scenes_out.append({
            "scene_id": "preview_scene",
            "background_key": "pitch_kickoff",
            "provenance": "custom_script",
            "skippable": True,
            "lines": [{
                "speaker": copy.deepcopy(manifest_data.get("title", {"en": "Studio", "ar": "الاستوديو", "ja": "スタジオ"})),
                "body": copy.deepcopy(manifest_data.get("description", {"en": "Preview ready.", "ar": "المعاينة جاهزة.", "ja": "プレビュー準備完了。"})),
            }],
        })
    return {
        "format_version": 1,
        "script_id": str(manifest_data.get("pack_id", "creator_preview")),
        "entry_scene_id": scenes_out[0]["scene_id"],
        "scenes": scenes_out,
    }


def _collect_story_nodes_from_source(source: Any) -> tuple[str, list[dict[str, Any]], bool, bool]:
    """Normalize StudioProject, story_pack dict/file, or generic nodes dict into unified graph nodes."""
    is_scene_document_project = False
    explicit_non_project = False
    data: dict[str, Any] | None = None

    if isinstance(source, (str, os.PathLike)):
        path = Path(source)
        _reject_links(path)
        _require(path.is_file(), f"Story pack file not found: {path}")
        raw_bytes = path.read_bytes()
        _require(len(raw_bytes) <= 4 * 1024 * 1024, f"Story pack exceeds 4 MiB: {path}")
        try:
            data = json.loads(raw_bytes.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise ValidationError(f"Invalid story JSON {path}: {exc}") from exc
        explicit_non_project = True
    elif isinstance(source, StudioProject):
        is_scene_document_project = True
        raw_scenes = [scene.to_dict() for scene in source.scenes]
        if not raw_scenes:
            return "", [], True, False
        entry_id = str(raw_scenes[0].get("id") or "preview_scene")
        nodes: list[dict[str, Any]] = []
        for idx, sd in enumerate(raw_scenes):
            sid = str(sd.get("id") or f"scene_{idx}").strip()
            markers = {
                str(m.get("id", "")).strip()
                for m in sd.get("markers", [])
                if isinstance(m, dict) and str(m.get("id", "")).strip()
            }
            lines = list(sd.get("dialogue_cues", []))
            nodes.append({
                "id": sid,
                "index": idx,
                "markers": markers,
                "lines": lines,
                "raw": sd,
            })
        return entry_id, nodes, is_scene_document_project, explicit_non_project
    elif isinstance(source, dict):
        data = source
        explicit_non_project = True
    else:
        raise ValidationError("analyze_story_branch_graph expects StudioProject, dict, or JSON path")

    _require(isinstance(data, dict), "Story document must be a JSON object")
    if "scenes" in data:
        raw_list = data.get("scenes") or []
        _require(isinstance(raw_list, list), "story_pack.scenes must be a list")
        entry_id = str(
            data.get("entry_scene_id")
            or data.get("entry_node_id")
            or (raw_list[0].get("scene_id") or raw_list[0].get("id") if raw_list and isinstance(raw_list[0], dict) else "")
        ).strip()
        nodes = []
        for idx, item in enumerate(raw_list):
            if not isinstance(item, dict):
                continue
            sid = str(item.get("scene_id") or item.get("id") or f"scene_{idx}").strip()
            lines = list(item.get("lines") or item.get("dialogue_cues") or [])
            if not lines and isinstance(item.get("choices"), list):
                lines = [{
                    "speaker": item.get("speaker"),
                    "body": item.get("body") or item.get("prompt") or item.get("text"),
                    "choices": item.get("choices", []),
                }]
            nodes.append({
                "id": sid,
                "index": idx,
                "markers": set(),
                "lines": lines,
                "raw": item,
            })
        return entry_id, nodes, False, explicit_non_project

    if "nodes" in data:
        raw_nodes = data.get("nodes") or []
        _require(isinstance(raw_nodes, list), "story.nodes must be a list")
        entry_id = str(
            data.get("entry_node_id")
            or data.get("entry_scene_id")
            or data.get("root")
            or (raw_nodes[0].get("id") or raw_nodes[0].get("node_id") if raw_nodes and isinstance(raw_nodes[0], dict) else "")
        ).strip()
        nodes = []
        for idx, item in enumerate(raw_nodes):
            if not isinstance(item, dict):
                continue
            nid = str(item.get("id") or item.get("node_id") or item.get("scene_id") or f"node_{idx}").strip()
            raw_choices = list(item.get("choices") or [])
            if not raw_choices and item.get("next_node"):
                raw_choices = [{"choice_id": "next", "next_node": str(item.get("next_node"))}]
            elif not raw_choices and item.get("next_scene_id"):
                raw_choices = [{"choice_id": "next", "next_scene_id": str(item.get("next_scene_id"))}]
            lines = list(item.get("lines") or [])
            if not lines:
                lines = [{
                    "speaker": item.get("speaker"),
                    "body": item.get("prompt") or item.get("body") or item.get("text"),
                    "choices": raw_choices,
                }]
            nodes.append({
                "id": nid,
                "index": idx,
                "markers": set(),
                "lines": lines,
                "raw": item,
            })
        return entry_id, nodes, False, explicit_non_project

    raise ValidationError("Story document must define 'scenes' or 'nodes'")


def analyze_story_branch_graph(source: StudioProject | dict[str, Any] | str | os.PathLike,
                               *,
                               strict_orphans: bool = False) -> dict[str, Any]:
    """Analyze story_pack.json or StudioProject dialogue branches for orphans, broken targets, missing text, and cycle traps."""
    entry_id, raw_nodes, is_project, explicit_non_project = _collect_story_nodes_from_source(source)
    findings: list[dict[str, str]] = []

    def emit(severity: str, code: str, scene_id: str, message: str):
        findings.append({
            "severity": severity,
            "code": code,
            "scene_id": scene_id,
            "message": message,
        })

    if not raw_nodes:
        if explicit_non_project:
            emit("error", "STORY_EMPTY", "", "Story contains zero scenes/nodes")
        errors = sum(1 for f in findings if f["severity"] == "error")
        warnings = sum(1 for f in findings if f["severity"] == "warning")
        return {
            "ok": errors == 0,
            "valid": errors == 0,
            "entry_scene_id": "",
            "node_count": 0,
            "edge_count": 0,
            "reachable_scenes": [],
            "orphan_scenes": [],
            "ending_scenes": [],
            "broken_targets": [],
            "cycle_traps": [],
            "missing_trilingual": [],
            "nodes": [],
            "edges": [],
            "errors": errors,
            "warnings": warnings,
            "findings": findings,
            "ascii_flowchart": "(no scenes)",
            "summary": "Story Graph: 0 scene(s) (empty)." if not explicit_non_project else "Story Graph ERROR: empty story.",
        }

    scene_ids_ordered: list[str] = []
    nodes_by_id: dict[str, dict[str, Any]] = {}
    for node in raw_nodes:
        sid = node["id"]
        if sid in nodes_by_id:
            emit("error", "STORY_DUPLICATE_SCENE_ID", sid, f"Duplicate story scene/node ID: {sid!r}")
            continue
        scene_ids_ordered.append(sid)
        nodes_by_id[sid] = node

    valid_scene_set = set(scene_ids_ordered)
    if entry_id not in valid_scene_set:
        emit("error", "STORY_ENTRY_MISSING", entry_id,
             f"Entry scene/node ID {entry_id!r} does not exist in story scenes")

    edges: list[dict[str, Any]] = []
    adj: dict[str, list[str]] = {sid: [] for sid in scene_ids_ordered}
    rev_adj: dict[str, list[str]] = {sid: [] for sid in scene_ids_ordered}
    broken_targets: list[dict[str, str]] = []
    missing_trilingual: list[dict[str, Any]] = []
    ending_candidates: set[str] = set()
    node_has_broken: set[str] = set()
    node_has_missing_text: set[str] = set()

    def check_trilingual(mapping: Any, scene_id: str, field_label: str):
        if not isinstance(mapping, dict):
            return
        missing = [lang for lang in LANGUAGES if not str(mapping.get(lang, "")).strip()]
        if missing:
            missing_trilingual.append({
                "scene_id": scene_id,
                "field": field_label,
                "missing_langs": missing,
            })
            node_has_missing_text.add(scene_id)
            emit("warning", "STORY_MISSING_TRILINGUAL_TEXT", scene_id,
                 f"Scene '{scene_id}' {field_label} missing {', '.join(missing)} text")

    for sid in scene_ids_ordered:
        node = nodes_by_id[sid]
        lines = node["lines"]
        markers = node["markers"]
        last_choice_line_idx = -1
        for lidx, line in enumerate(lines):
            if not isinstance(line, dict):
                continue
            if "speaker" in line and line["speaker"] is not None:
                check_trilingual(line["speaker"], sid, f"line[{lidx}].speaker")
            body_obj = line.get("body") if "body" in line else line.get("text")
            if body_obj is not None:
                check_trilingual(body_obj, sid, f"line[{lidx}].body")
            if line.get("choices"):
                last_choice_line_idx = lidx

        can_finish_locally = False
        has_any_scene_choice = False
        for lidx, line in enumerate(lines):
            if not isinstance(line, dict):
                continue
            for cidx, choice in enumerate(line.get("choices") or []):
                if not isinstance(choice, dict):
                    continue
                cid = str(choice.get("choice_id") or choice.get("id") or f"choice_{lidx}_{cidx}").strip()
                label_obj = choice.get("label")
                if label_obj is not None:
                    check_trilingual(label_obj, sid, f"line[{lidx}].choice[{cid}].label")
                target_raw = (
                    choice.get("next_scene_id")
                    if "next_scene_id" in choice
                    else (choice.get("next_node") if "next_node" in choice else choice.get("target_id"))
                )
                target = str(target_raw or "").strip()
                if not target:
                    if lidx == last_choice_line_idx:
                        can_finish_locally = True
                    edges.append({
                        "from_scene": sid,
                        "to_scene": "",
                        "choice_id": cid,
                        "label": copy.deepcopy(label_obj) if isinstance(label_obj, dict) else {},
                        "valid": True,
                        "edge_kind": "terminal",
                    })
                elif target in valid_scene_set:
                    has_any_scene_choice = True
                    if target not in adj[sid]:
                        adj[sid].append(target)
                    if sid not in rev_adj[target]:
                        rev_adj[target].append(sid)
                    edges.append({
                        "from_scene": sid,
                        "to_scene": target,
                        "choice_id": cid,
                        "label": copy.deepcopy(label_obj) if isinstance(label_obj, dict) else {},
                        "valid": True,
                        "edge_kind": "scene",
                    })
                elif is_project and target in markers:
                    if lidx == last_choice_line_idx:
                        can_finish_locally = True
                    edges.append({
                        "from_scene": sid,
                        "to_scene": sid,
                        "marker_id": target,
                        "choice_id": cid,
                        "label": copy.deepcopy(label_obj) if isinstance(label_obj, dict) else {},
                        "valid": True,
                        "edge_kind": "marker",
                    })
                else:
                    node_has_broken.add(sid)
                    broken_targets.append({
                        "from_scene": sid,
                        "choice_id": cid,
                        "target_id": target,
                    })
                    edges.append({
                        "from_scene": sid,
                        "to_scene": target,
                        "choice_id": cid,
                        "label": copy.deepcopy(label_obj) if isinstance(label_obj, dict) else {},
                        "valid": False,
                        "edge_kind": "broken",
                    })
                    emit("error", "STORY_BROKEN_TARGET", sid,
                         f"Scene '{sid}' choice '{cid}' targets missing scene/node '{target}'")

        if not has_any_scene_choice or can_finish_locally or (last_choice_line_idx >= 0 and last_choice_line_idx < len(lines) - 1):
            if sid not in node_has_broken or has_any_scene_choice is False and not node_has_broken:
                ending_candidates.add(sid)

    # BFS reachability from entry scene
    depth_by_id: dict[str, int] = {}
    reachable_scenes: list[str] = []
    if entry_id in valid_scene_set:
        queue = [entry_id]
        depth_by_id[entry_id] = 0
        while queue:
            curr = queue.pop(0)
            reachable_scenes.append(curr)
            for nxt in adj[curr]:
                if nxt not in depth_by_id:
                    depth_by_id[nxt] = depth_by_id[curr] + 1
                    queue.append(nxt)

    reachable_set = set(reachable_scenes)
    orphan_scenes = [sid for sid in scene_ids_ordered if sid not in reachable_set]
    for orphan in orphan_scenes:
        emit("error" if strict_orphans else "warning", "STORY_ORPHAN_SCENE", orphan,
             f"Orphan scene '{orphan}' is unreachable from entry scene '{entry_id}'")

    # Reverse BFS from valid endings to detect cycle-only infinite traps
    can_reach_ending: set[str] = set(ending_candidates)
    rev_queue = list(ending_candidates)
    while rev_queue:
        curr = rev_queue.pop(0)
        for prev in rev_adj[curr]:
            if prev not in can_reach_ending:
                can_reach_ending.add(prev)
                rev_queue.append(prev)

    # Detect reachable nodes that cannot reach an ending and participate in / enter a cycle
    def _can_reach_cycle(start_id: str) -> bool:
        visited: set[str] = set()
        stack = list(adj[start_id])
        while stack:
            curr = stack.pop()
            if curr == start_id:
                return True
            if curr not in visited:
                visited.add(curr)
                stack.extend(adj[curr])
        return False

    cycle_traps: list[str] = []
    for sid in reachable_scenes:
        if sid not in can_reach_ending:
            # Check if trapped inside or leading solely into a non-ending cycle
            seen_forward: set[str] = {sid}
            fwd_q = [sid]
            enters_cycle = False
            while fwd_q:
                u = fwd_q.pop(0)
                if _can_reach_cycle(u):
                    enters_cycle = True
                    break
                for v in adj[u]:
                    if v not in seen_forward:
                        seen_forward.add(v)
                        fwd_q.append(v)
            if enters_cycle:
                cycle_traps.append(sid)
                emit("error", "STORY_CYCLE_TRAP", sid,
                     f"Scene '{sid}' is trapped in an infinite cycle with no ending path")

    trap_set = set(cycle_traps)
    ending_scenes = [sid for sid in reachable_scenes if sid in ending_candidates]
    ending_set = set(ending_scenes)

    node_records: list[dict[str, Any]] = []
    for idx, sid in enumerate(scene_ids_ordered):
        node = nodes_by_id[sid]
        lines = node["lines"]
        first_speaker = ""
        first_body = ""
        for line in lines:
            if isinstance(line, dict):
                sp = line.get("speaker")
                bd = line.get("body") if "body" in line else line.get("text")
                if isinstance(sp, dict):
                    first_speaker = str(sp.get("en") or sp.get("ar") or sp.get("ja") or "")
                elif isinstance(sp, str):
                    first_speaker = sp
                if isinstance(bd, dict):
                    first_body = str(bd.get("en") or bd.get("ar") or bd.get("ja") or "")
                elif isinstance(bd, str):
                    first_body = bd
                if first_speaker or first_body:
                    break
        out_edges = [e for e in edges if e["from_scene"] == sid]
        if sid in node_has_broken:
            status = "broken"
        elif sid in trap_set:
            status = "trap"
        elif sid not in reachable_set:
            status = "orphan"
        elif sid in node_has_missing_text:
            status = "warning"
        elif sid in ending_set and sid != entry_id:
            status = "ending"
        elif sid == entry_id:
            status = "entry"
        else:
            status = "ok"

        node_records.append({
            "id": sid,
            "index": idx,
            "is_entry": sid == entry_id,
            "reachable": sid in reachable_set,
            "is_orphan": sid not in reachable_set,
            "is_ending": sid in ending_set,
            "in_cycle_trap": sid in trap_set,
            "has_broken_edge": sid in node_has_broken,
            "has_missing_text": sid in node_has_missing_text,
            "status": status,
            "depth": depth_by_id.get(sid),
            "line_count": len(lines),
            "choice_count": len(out_edges),
            "speaker_preview": first_speaker,
            "body_preview": first_body[:80],
            "edges": out_edges,
        })

    # Build clean deterministic ASCII flowchart
    ascii_lines: list[str] = []
    if entry_id in valid_scene_set:
        visited_ascii: set[str] = set()

        def _render_ascii(sid: str, prefix: str = "", label_prefix: str = ""):
            rec = next(n for n in node_records if n["id"] == sid)
            tag = f"[{rec['status'].upper()}]"
            already = sid in visited_ascii
            suffix = " (cycle/visited)" if already else ""
            ascii_lines.append(f"{prefix}{label_prefix}{sid} {tag}{suffix}")
            if already:
                return
            visited_ascii.add(sid)
            node_edges = rec["edges"]
            for eidx, edge in enumerate(node_edges):
                is_last = eidx == len(node_edges) - 1
                branch = "`-- " if is_last else "|-- "
                child_prefix = prefix + ("    " if is_last else "|   ")
                cid = edge["choice_id"]
                if edge["edge_kind"] == "terminal":
                    ascii_lines.append(f"{prefix}{branch}[{cid}] -> (END)")
                elif edge["edge_kind"] == "marker":
                    ascii_lines.append(f"{prefix}{branch}[{cid}] -> #{edge['marker_id']} (marker)")
                elif edge["edge_kind"] == "broken":
                    ascii_lines.append(f"{prefix}{branch}[{cid}] -> !MISSING:{edge['to_scene']}!")
                else:
                    _render_ascii(edge["to_scene"], child_prefix, f"[{cid}] -> ")
                if not is_last and edge["edge_kind"] == "scene":
                    pass

        _render_ascii(entry_id)
    if orphan_scenes:
        ascii_lines.append("")
        ascii_lines.append("Orphan scenes (unreachable from entry):")
        for orphan in orphan_scenes:
            ascii_lines.append(f"  ! {orphan} [ORPHAN]")

    errors = sum(1 for f in findings if f["severity"] == "error")
    warnings = sum(1 for f in findings if f["severity"] == "warning")
    summary = (
        f"Story Graph: {len(scene_ids_ordered)} scene(s), {len(edges)} branch(es), "
        f"{len(reachable_scenes)} reachable, {len(orphan_scenes)} orphan(s), "
        f"{len(broken_targets)} broken, {len(cycle_traps)} cycle trap(s) "
        f"({errors} error(s), {warnings} warning(s))."
    )
    return {
        "ok": errors == 0,
        "valid": errors == 0,
        "entry_scene_id": entry_id,
        "node_count": len(scene_ids_ordered),
        "edge_count": len(edges),
        "reachable_scenes": reachable_scenes,
        "orphan_scenes": orphan_scenes,
        "ending_scenes": ending_scenes,
        "broken_targets": broken_targets,
        "cycle_traps": cycle_traps,
        "missing_trilingual": missing_trilingual,
        "nodes": node_records,
        "edges": edges,
        "errors": errors,
        "warnings": warnings,
        "findings": findings,
        "ascii_flowchart": "\n".join(ascii_lines) if ascii_lines else "(empty)",
        "summary": summary,
    }


def lint_project_localization(project: StudioProject,
                              *,
                              arabic_names: str = "classic-dub",
                              max_columns: int = 36,
                              max_lines_per_page: int = 3,
                              page_budget: int = 1) -> dict[str, Any]:
    """Lint manifest, character names, and dialogue cues via classic_localization_studio."""
    project.validate()
    loc = _import_tool_sibling("classic_localization_studio")
    layout = loc.ClassicDialogueLayoutConfig(max_columns, max_lines_per_page, False)
    story_pack = build_classic_story_pack(project)
    raw_diags = list(loc.lint_script(story_pack, arabic_names=arabic_names, layout=layout, page_budget=page_budget))
    diagnostics = [
        {"severity": d.severity, "code": d.code, "path": d.path, "message": d.message}
        for d in raw_diags
    ]

    # Check manifest title/description and character names using the same trilingual + RTL/BiDi checks.
    extra_entries: list[tuple[str, dict[str, str], bool]] = []
    manifest_data = project.manifest.to_dict()
    extra_entries.append(("manifest.title", manifest_data.get("title", {}), True))
    desc = manifest_data.get("description", {})
    if any(str(v).strip() for v in desc.values()):
        extra_entries.append(("manifest.description", desc, False))
    for idx, ch in enumerate(project.characters.to_dict().get("characters", [])):
        names = ch.get("names", {})
        if any(str(v).strip() for v in names.values()):
            extra_entries.append((f"characters[{idx}].names", names, False))

    for base_path, mapping, require_all in extra_entries:
        has_any = any(bool(str(mapping.get(lang, "")).strip()) for lang in LANGUAGES)
        for lang in LANGUAGES:
            val = str(mapping.get(lang, ""))
            stripped = loc._strip_controls(val) if hasattr(loc, "_strip_controls") else val.strip()
            path = f"{base_path}.{lang}"
            if "\ufffd" in val:
                diagnostics.append({"severity": "error", "code": "REPLACEMENT_CHAR", "path": path,
                                    "message": "Text contains Unicode replacement character U+FFFD"})
            if not stripped and (require_all or has_any):
                diagnostics.append({"severity": "error", "code": "MISSING_TRANSLATION", "path": path,
                                    "message": f"Missing {lang} translation"})
                continue
            if lang == "ar" and stripped:
                has_ar = any("\u0600" <= ch <= "\u06ff" or "\u0750" <= ch <= "\u077f" or "\u08a0" <= ch <= "\u08ff"
                             for ch in stripped)
                if not has_ar:
                    diagnostics.append({"severity": "warning", "code": "ARABIC_SCRIPT_MISSING", "path": path,
                                        "message": "Arabic slot contains no Arabic letters"})

    errors = sum(1 for d in diagnostics if d["severity"] == "error")
    warnings = sum(1 for d in diagnostics if d["severity"] == "warning")
    summary = f"Localization QA: {errors} error(s), {warnings} warning(s)."
    return {
        "ok": errors == 0,
        "errors": errors,
        "warnings": warnings,
        "diagnostics": diagnostics,
        "summary": summary,
    }


def synthesize_classic_cue_wav(cue: str, *, duration: float | None = None, sample_rate: int = 44100) -> tuple[bytes, dict[str, Any]]:
    """Synthesize a Classic SFX/BGM cue into deterministic RIFF WAV bytes and audio telemetry."""
    audio_mod = _import_tool_sibling("classic_audio_previewer")
    _require(cue in audio_mod.CUE_IDS, f"Unknown Classic audio cue: {cue}")
    effective_duration = (0.5 if cue in audio_mod.BGM_CUES and duration is None else duration)
    buf = audio_mod.synthesize_cue(cue, duration=effective_duration, sample_rate=sample_rate)
    payload = audio_mod.wav_bytes(buf)
    metrics = audio_mod.analyze_audio(buf)
    metrics["wav_bytes"] = len(payload)
    metrics["cue"] = cue
    return payload, metrics


def resolve_classic_audio_cue_id(cue_name: str) -> str:
    """Resolve canonical ClassicAudioCue ID or friendly alias (e.g. 'kickoff' -> 'pre_match_briefing')."""
    _require(isinstance(cue_name, str) and bool(cue_name.strip()), "Audio cue ID must be a non-empty string")
    raw = cue_name.strip()
    canonical = CLASSIC_AUDIO_CUE_ALIASES.get(raw, raw)
    _require(canonical in CLASSIC_AUDIO_CUES, f"Unknown Classic audio cue: {cue_name}")
    return canonical


def import_png_and_quantize_portrait(src_png: str | os.PathLike | bytes,
                                     *,
                                     target_size: int | tuple[int, int] = 16,
                                     palette: Any = None,
                                     output_path: str | Path | None = None) -> bytes:
    """Quantize and downsample any custom PNG portrait/sprite to 16x16/32x32 Classic RGBA PNG."""
    builder = _import_tool_sibling("classic_asset_pack_builder")
    try:
        return builder.import_png_and_quantize_portrait(
            src_png, target_size=target_size, palette=palette, output_path=output_path
        )
    except (builder.PackBuildError, OSError, ValueError) as exc:
        raise ValidationError(str(exc)) from exc


def stage_quantized_portrait_on_project(project: StudioProject,
                                        actor_id: int,
                                        src_png: str | os.PathLike | bytes,
                                        *,
                                        expression: str = "neutral",
                                        target_size: int | tuple[int, int] = 16,
                                        palette: Any = None) -> tuple[StudioProject, str, bytes]:
    """Quantize a PNG portrait, assign assets/portraits/actor_<id>_<expr>.png on character, and stage PNG bytes."""
    _require(not isinstance(actor_id, bool) and isinstance(actor_id, int) and 0 <= actor_id <= 0xFFFFFFFF,
             "actor_id must be a uint32")
    _require(expression in PORTRAIT_EXPRESSIONS, f"Unsupported portrait expression: {expression}")
    png_bytes = import_png_and_quantize_portrait(src_png, target_size=target_size, palette=palette)
    rel_path = f"assets/portraits/actor_{actor_id}_{expression}.png"

    updated = copy.deepcopy(project)
    chars = updated.characters.to_dict().get("characters", [])
    target_idx = next((i for i, c in enumerate(chars) if int(c["id"]) == actor_id), None)
    if target_idx is None:
        profile = new_character(actor_id)
        dub = next((row for row in CLASSIC_DEFAULT_DUB_ACTORS if row["actor_id"] == actor_id), None)
        profile["names"] = (
            {lang: dub[lang] for lang in LANGUAGES}
            if dub is not None
            else {"en": f"Player {actor_id}", "ar": f"لاعب {actor_id}", "ja": f"選手{actor_id}"}
        )
        chars.append(profile)
        target_idx = len(chars) - 1
    else:
        profile = copy.deepcopy(chars[target_idx])
    portraits = dict(profile.get("portraits", {}))
    portraits[expression] = rel_path
    profile["portraits"] = portraits
    if isinstance(palette, str):
        builder = _import_tool_sibling("classic_asset_pack_builder")
        if palette in builder.CLASSIC_PORTRAIT_PALETTE_PRESETS:
            profile = builder.merge_character_palette(profile, builder.CLASSIC_PORTRAIT_PALETTE_PRESETS[palette])
    chars[target_idx] = profile
    chars.sort(key=lambda c: int(c["id"]))
    updated.characters = CharacterCatalog.from_dict({"version": 1, "characters": chars})
    staged = dict(getattr(project, "_staged_assets", None) or {})
    staged[rel_path] = png_bytes
    object.__setattr__(updated, "_staged_assets", staged)
    return updated, rel_path, png_bytes


def normalize_audio_cue_routes(routes: Any) -> dict[str, dict[str, Any]]:
    """Normalize synth_audio_cues list OR per-cue router dict into validated ClassicAudioCue overrides."""
    if not routes:
        return {}
    audio_mod = _import_tool_sibling("classic_audio_previewer")
    raw_items: list[tuple[str, Any]] = []
    if isinstance(routes, (list, tuple)):
        for item in routes:
            if isinstance(item, str):
                cue_id = resolve_classic_audio_cue_id(item)
                raw_items.append((cue_id, {"mode": "synth", "preset": cue_id}))
            elif isinstance(item, dict):
                cue_name = item.get("cue") or item.get("cue_id") or ""
                raw_items.append((resolve_classic_audio_cue_id(cue_name), item))
            else:
                raise ValidationError("Audio cue list entries must be strings or objects")
    elif isinstance(routes, dict):
        for k, v in routes.items():
            raw_items.append((resolve_classic_audio_cue_id(str(k)), v))
    else:
        raise ValidationError("audio_routes must be a sequence or mapping")

    normalized: dict[str, dict[str, Any]] = {}
    for cue_id, spec in raw_items:
        if isinstance(spec, str):
            spec_obj = {"mode": "synth", "preset": resolve_classic_audio_cue_id(spec)}
        elif isinstance(spec, dict):
            spec_obj = dict(spec)
        else:
            raise ValidationError(f"Audio route spec for {cue_id} must be a string or object")

        mode = str(spec_obj.get("mode", "synth")).strip().lower()
        _require(mode in ("builtin", "synth", "wav"),
                 f"Unsupported audio route mode {mode!r} for {cue_id} (expected builtin, synth, or wav)")
        if mode == "builtin":
            normalized.pop(cue_id, None)
            continue

        entry: dict[str, Any] = {"mode": mode}
        if mode == "synth":
            preset_raw = str(spec_obj.get("preset") or cue_id)
            preset_id = resolve_classic_audio_cue_id(preset_raw)
            _require(preset_id in audio_mod.CUE_IDS, f"Unknown Classic synth audio preset: {preset_raw}")
            entry["preset"] = preset_id
        else:
            wav_bytes = spec_obj.get("wav_bytes")
            wav_path = str(spec_obj.get("wav_path") or spec_obj.get("path") or "").strip()
            _require(bool(wav_bytes) or bool(wav_path),
                     f"WAV audio route for {cue_id} requires 'wav_path' or 'wav_bytes'")
            if wav_path:
                _require(wav_path.lower().endswith(".wav"), f"Custom audio route for {cue_id} must be a .wav file")
                entry["wav_path"] = wav_path
            if wav_bytes is not None:
                _require(isinstance(wav_bytes, (bytes, bytearray)), f"wav_bytes for {cue_id} must be bytes")
                entry["wav_bytes"] = bytes(wav_bytes)

        if "gain_db" in spec_obj and spec_obj["gain_db"] is not None:
            gain = float(spec_obj["gain_db"])
            _require(-60.0 <= gain <= 12.0, f"gain_db for {cue_id} must be in [-60.0, 12.0]")
            entry["gain_db"] = gain
        if "loop_start_sample" in spec_obj and spec_obj["loop_start_sample"] is not None:
            lstart = int(spec_obj["loop_start_sample"])
            _require(lstart >= 0, f"loop_start_sample for {cue_id} must be >= 0")
            entry["loop_start_sample"] = lstart
        if "loop_end_sample" in spec_obj and spec_obj["loop_end_sample"] is not None:
            lend = int(spec_obj["loop_end_sample"])
            _require(lend > entry.get("loop_start_sample", 0),
                     f"loop_end_sample for {cue_id} must exceed loop_start_sample")
            entry["loop_end_sample"] = lend

        normalized[cue_id] = entry
    return normalized


def _resolve_custom_wav_bytes(spec: dict[str, Any],
                              *,
                              asset_root: Path,
                              staged_assets: dict[str, bytes] | None = None) -> bytes:
    builder = _import_tool_sibling("classic_asset_pack_builder")
    if "wav_bytes" in spec:
        payload = spec["wav_bytes"]
    else:
        rel_or_abs = spec["wav_path"]
        p = Path(rel_or_abs)
        if not p.is_absolute() and isinstance(staged_assets, dict) and rel_or_abs in staged_assets:
            payload = staged_assets[rel_or_abs]
        elif not p.is_absolute() and isinstance(staged_assets, dict) and f"audio_pack/{rel_or_abs}" in staged_assets:
            payload = staged_assets[f"audio_pack/{rel_or_abs}"]
        else:
            if p.is_absolute():
                _reject_links(p)
                _require(p.is_file(), f"Custom WAV file not found: {rel_or_abs}")
                target = p
            else:
                validate_asset_path(rel_or_abs, ascii_only=False, max_bytes=260)
                target = safe_asset_file(asset_root, rel_or_abs)
            _require(target.stat().st_size <= 64 * 1024 * 1024, f"WAV exceeds 64 MiB: {rel_or_abs}")
            payload = target.read_bytes()
    _check_signature(payload, spec.get("wav_path", "custom.wav"))
    try:
        builder.inspect_wav(payload)
    except builder.PackBuildError as exc:
        raise ValidationError(f"Invalid WAV asset ({spec.get('wav_path', 'inline')}): {exc}") from exc
    return payload


def build_classic_audio_pack_files(cues: tuple[str, ...] | list[str] | dict[str, Any],
                                   *,
                                   pack_name: str = "Creator Studio Audio",
                                   sample_rate: int = 44100,
                                   duration: float | None = None,
                                   asset_root: str | Path = ".",
                                   staged_assets: dict[str, bytes] | None = None) -> dict[str, bytes]:
    """Build WAV files + C++-valid audio_manifest.json from synth cue names or full audio_routes."""
    routes = normalize_audio_cue_routes(cues)
    _require(bool(routes), "At least one audio cue must be specified")
    builder = _import_tool_sibling("classic_asset_pack_builder")
    root_path = Path(asset_root).absolute()
    files: dict[str, bytes] = {}
    overrides: dict[str, dict[str, Any]] = {}

    for cue_id in sorted(routes):
        spec = routes[cue_id]
        if spec["mode"] == "synth":
            wav_payload, _ = synthesize_classic_cue_wav(
                spec["preset"], duration=duration, sample_rate=sample_rate
            )
            try:
                builder.inspect_wav(wav_payload)
            except builder.PackBuildError as exc:
                raise ValidationError(f"Synthesized WAV failed validation for {cue_id}: {exc}") from exc
        else:
            wav_payload = _resolve_custom_wav_bytes(
                spec, asset_root=root_path, staged_assets=staged_assets
            )
        filename = f"{cue_id}.wav"
        files[f"audio_pack/{filename}"] = wav_payload
        ov: dict[str, Any] = {"path": filename}
        for opt_key in ("gain_db", "loop_start_sample", "loop_end_sample"):
            if opt_key in spec:
                ov[opt_key] = spec[opt_key]
        overrides[cue_id] = ov

    manifest_obj = {
        "format_version": 1,
        "pack_name": pack_name or "Creator Studio Audio",
        "track_overrides": overrides,
    }
    files["audio_pack/audio_manifest.json"] = json.dumps(manifest_obj, ensure_ascii=False, indent=2).encode("utf-8")
    return files


CLASSIC_AUDIO_PACK_SLOTS: tuple[dict[str, str], ...] = (
    {"cue_id": "text_typewriter_blip", "kind": "sfx", "label": "Dialogue Typewriter Blip"},
    {"cue_id": "referee_whistle_short", "kind": "sfx", "label": "Referee Whistle (Short)"},
    {"cue_id": "referee_whistle_long", "kind": "sfx", "label": "Referee Whistle (Long)"},
    {"cue_id": "ball_kick_pass", "kind": "sfx", "label": "Ball Kick / Pass"},
    {"cue_id": "ball_kick_shot", "kind": "sfx", "label": "Ball Kick / Shot"},
    {"cue_id": "special_shot_charge", "kind": "sfx", "label": "Special Shot Charge"},
    {"cue_id": "special_shot_roar", "kind": "sfx", "label": "Special Shot Roar"},
    {"cue_id": "tackle_impact", "kind": "sfx", "label": "Tackle Impact"},
    {"cue_id": "player_blow_away", "kind": "sfx", "label": "Player Blow Away"},
    {"cue_id": "keeper_catch", "kind": "sfx", "label": "Keeper Catch"},
    {"cue_id": "keeper_punch", "kind": "sfx", "label": "Keeper Punch"},
    {"cue_id": "goal_post_clang", "kind": "sfx", "label": "Goal Post Clang"},
    {"cue_id": "crowd_goal_cheer", "kind": "sfx", "label": "Crowd Goal Cheer"},
    {"cue_id": "menu_cursor", "kind": "sfx", "label": "Menu Cursor"},
    {"cue_id": "menu_confirm", "kind": "sfx", "label": "Menu Confirm"},
    {"cue_id": "menu_cancel", "kind": "sfx", "label": "Menu Cancel"},
    {"cue_id": "title_theme", "kind": "bgm", "label": "Title Theme BGM"},
    {"cue_id": "pre_match_briefing", "kind": "bgm", "label": "Pre-Match Briefing BGM"},
    {"cue_id": "home_possession_bgm", "kind": "bgm", "label": "Home Possession BGM"},
    {"cue_id": "away_possession_bgm", "kind": "bgm", "label": "Away Possession BGM"},
    {"cue_id": "penalty_area_tension_bgm", "kind": "bgm", "label": "Penalty Area Tension BGM"},
    {"cue_id": "special_duel_bgm", "kind": "bgm", "label": "Special Duel BGM"},
    {"cue_id": "halftime_tactics_bgm", "kind": "bgm", "label": "Halftime Tactics BGM"},
    {"cue_id": "victory_result_bgm", "kind": "bgm", "label": "Victory Result BGM"},
    {"cue_id": "defeat_result_bgm", "kind": "bgm", "label": "Defeat Result BGM"},
    {"cue_id": "penalty_shootout_bgm", "kind": "bgm", "label": "Penalty Shootout BGM"},
)


def inspect_wav_metadata(wav_source: str | os.PathLike | bytes | bytearray | memoryview) -> dict[str, Any]:
    """Verify RIFF/WAVE uncompressed PCM header via stdlib `wave` and return deterministic WAV metadata."""
    if isinstance(wav_source, (bytes, bytearray, memoryview)):
        payload = bytes(wav_source)
        label = "inline.wav"
    else:
        path = Path(wav_source)
        _reject_links(path)
        _require(path.is_file(), f"WAV file does not exist: {path}")
        info = path.stat()
        _require(stat.S_ISREG(info.st_mode) and info.st_size <= 128 * 1024 * 1024,
                 f"WAV file must be a regular file <=128 MiB: {path}")
        payload = path.read_bytes()
        label = path.name

    _require(len(payload) >= 44 and payload[:4] == b"RIFF" and payload[8:12] == b"WAVE",
             f"Invalid WAV header in {label}: expected RIFF/WAVE signature")
    _check_signature(payload, label)
    try:
        with wave.open(io.BytesIO(payload), "rb") as wf:
            channels = int(wf.getnchannels())
            sample_width = int(wf.getsampwidth())
            sample_rate = int(wf.getframerate())
            frame_count = int(wf.getnframes())
            comptype = str(wf.getcomptype())
    except (wave.Error, EOFError, OSError) as exc:
        raise ValidationError(f"Corrupt or non-PCM WAV data in {label}: {exc}") from exc

    _require(comptype == "NONE", f"WAV in {label} must use uncompressed PCM (found {comptype!r})")
    _require(channels in (1, 2), f"WAV in {label} must be mono or stereo (found {channels} channels)")
    _require(sample_width in (1, 2), f"WAV in {label} must be PCM8 or PCM16 (found {sample_width * 8}-bit)")
    _require(8000 <= sample_rate <= 192000, f"WAV sample rate in {label} must be 8000..192000 Hz (found {sample_rate})")
    _require(frame_count > 0, f"WAV in {label} contains zero audio frames")

    builder = _import_tool_sibling("classic_asset_pack_builder")
    try:
        builder.inspect_wav(payload)
    except builder.PackBuildError as exc:
        raise ValidationError(f"WAV chunk validation failed for {label}: {exc}") from exc

    return {
        "channels": channels,
        "sample_width": sample_width,
        "bits_per_sample": sample_width * 8,
        "sample_rate": sample_rate,
        "frame_count": frame_count,
        "duration_seconds": round(frame_count / sample_rate, 6),
        "comptype": comptype,
        "byte_size": len(payload),
        "valid": True,
    }


def _resolve_audio_manifest_target(path: str | os.PathLike, *, for_write: bool = False) -> tuple[Path, Path]:
    target = Path(path)
    _reject_links(target)
    if target.suffix.lower() == ".json" or target.is_file():
        return target.parent, target
    if (target / "audio_manifest.json").is_file() or target.name == "audio_pack":
        return target, target / "audio_manifest.json"
    if (target / "audio_pack" / "audio_manifest.json").is_file():
        return target / "audio_pack", target / "audio_pack" / "audio_manifest.json"
    if for_write and ((target / "pack.json").is_file() or (target / "audio_pack").is_dir()):
        return target / "audio_pack", target / "audio_pack" / "audio_manifest.json"
    return target, target / "audio_manifest.json"


def _normalize_audio_manifest_dict(data: Any) -> dict[str, Any]:
    _require(isinstance(data, dict), "audio_manifest.json must be a JSON object")
    allowed_top = {"format_version", "pack_name", "track_overrides"}
    extra_top = set(data.keys()) - allowed_top
    _require(not extra_top, f"audio_manifest.json has unsupported field(s): {', '.join(sorted(extra_top))}")
    fmt_ver = data.get("format_version", 1)
    _require(type(fmt_ver) is int and fmt_ver == 1, "audio_manifest.json format_version must be integer 1")
    pack_name_raw = data.get("pack_name", "Classic Studio Audio")
    _require(isinstance(pack_name_raw, str) and bool(pack_name_raw.strip()),
             "audio_manifest.json pack_name must be a non-empty string")
    pack_name = pack_name_raw.strip()

    raw_overrides = data.get("track_overrides", {})
    _require(isinstance(raw_overrides, dict), "audio_manifest.json track_overrides must be a JSON object")
    overrides: dict[str, dict[str, Any]] = {}
    allowed_entry = {"path", "gain_db", "loop_start_sample", "loop_end_sample"}

    for raw_cue, entry in raw_overrides.items():
        _require(isinstance(raw_cue, str) and raw_cue in CLASSIC_AUDIO_CUES,
                 f"Unknown ClassicAudioCue in track_overrides: {raw_cue!r}")
        _require(isinstance(entry, dict), f"track_overrides.{raw_cue} must be an object")
        extra_entry = set(entry.keys()) - allowed_entry
        _require(not extra_entry,
                 f"track_overrides.{raw_cue} has unsupported field(s): {', '.join(sorted(extra_entry))}")
        rel_path = entry.get("path")
        _require(isinstance(rel_path, str) and bool(rel_path.strip()),
                 f"track_overrides.{raw_cue}.path must be a non-empty relative .wav path")
        validate_asset_path(rel_path, ascii_only=False, max_bytes=260)
        _require(rel_path.lower().endswith(".wav"),
                 f"track_overrides.{raw_cue}.path must point to a .wav file: {rel_path!r}")

        norm_entry: dict[str, Any] = {"path": rel_path}
        if "gain_db" in entry and entry["gain_db"] is not None:
            gain_raw = entry["gain_db"]
            _require(not isinstance(gain_raw, bool) and isinstance(gain_raw, (int, float)),
                     f"track_overrides.{raw_cue}.gain_db must be numeric")
            gain = float(gain_raw)
            _require(-60.0 <= gain <= 24.0, f"track_overrides.{raw_cue}.gain_db must be in [-60.0, 24.0]")
            norm_entry["gain_db"] = gain
        if "loop_start_sample" in entry and entry["loop_start_sample"] is not None:
            lstart = entry["loop_start_sample"]
            _require(type(lstart) is int and lstart >= 0,
                     f"track_overrides.{raw_cue}.loop_start_sample must be a non-negative integer")
            norm_entry["loop_start_sample"] = lstart
        if "loop_end_sample" in entry and entry["loop_end_sample"] is not None:
            lend = entry["loop_end_sample"]
            _require(type(lend) is int and lend > norm_entry.get("loop_start_sample", 0),
                     f"track_overrides.{raw_cue}.loop_end_sample must exceed loop_start_sample")
            norm_entry["loop_end_sample"] = lend
        overrides[raw_cue] = norm_entry

    return {
        "format_version": 1,
        "pack_name": pack_name,
        "track_overrides": overrides,
    }


def load_audio_manifest(path: str | os.PathLike) -> dict[str, Any]:
    """Read and validate `audio_manifest.json` (accepts manifest file, `audio_pack/` dir, or mod root dir)."""
    _, manifest_path = _resolve_audio_manifest_target(path, for_write=False)
    _reject_links(manifest_path)
    _require(manifest_path.is_file(), f"Audio manifest not found: {manifest_path}")
    info = manifest_path.stat()
    _require(stat.S_ISREG(info.st_mode) and info.st_size <= 4 * 1024 * 1024,
             f"Audio manifest exceeds 4 MiB or is not a regular file: {manifest_path}")
    try:
        raw_text = manifest_path.read_text(encoding="utf-8")
        data = json.loads(raw_text)
    except (UnicodeDecodeError, json.JSONDecodeError, OSError) as exc:
        raise ValidationError(f"Failed to parse audio manifest {manifest_path}: {exc}") from exc
    return _normalize_audio_manifest_dict(data)


def save_audio_manifest(path: str | os.PathLike,
                        manifest: dict[str, Any],
                        *,
                        create_backup: bool = True) -> dict[str, Any]:
    """Validate and atomically write `audio_manifest.json`, backing up any existing manifest to `.studio_backups/`."""
    normalized = _normalize_audio_manifest_dict(manifest)
    audio_dir, manifest_path = _resolve_audio_manifest_target(path, for_write=True)
    _reject_links(audio_dir)
    audio_dir.mkdir(parents=True, exist_ok=True)
    _reject_links(manifest_path)

    backup_path = backup_studio_file(manifest_path) if (create_backup and manifest_path.is_file()) else None
    payload = (json.dumps(normalized, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    tmp = manifest_path.parent / f".{manifest_path.name}.tmp.{os.getpid()}"
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(manifest_path)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "manifest_path": str(manifest_path),
        "audio_dir": str(audio_dir),
        "backup_path": str(backup_path) if backup_path is not None else None,
        "manifest": normalized,
    }


def assign_audio_event_wav(pack_or_audio_dir: str | os.PathLike,
                           cue_id: str,
                           source_wav: str | os.PathLike | bytes | bytearray | memoryview,
                           *,
                           target_rel_path: str | None = None,
                           gain_db: float | None = None,
                           loop_start_sample: int | None = None,
                           loop_end_sample: int | None = None,
                           pack_name: str | None = None,
                           create_backup: bool = True) -> dict[str, Any]:
    """Validate a WAV asset via stdlib `wave`, copy it safely into `audio_pack/`, and update `audio_manifest.json`."""
    canonical_cue = resolve_classic_audio_cue_id(cue_id)
    if isinstance(source_wav, (bytes, bytearray, memoryview)):
        wav_bytes = bytes(source_wav)
    else:
        src_path = Path(source_wav)
        _reject_links(src_path)
        _require(src_path.is_file(), f"Source WAV file not found: {src_path}")
        wav_bytes = src_path.read_bytes()
    wav_info = inspect_wav_metadata(wav_bytes)

    rel_path = (target_rel_path if target_rel_path is not None else f"{canonical_cue}.wav").strip()
    validate_asset_path(rel_path, ascii_only=False, max_bytes=260)
    _require(rel_path.lower().endswith(".wav"), f"Assigned audio file must have a .wav extension: {rel_path!r}")

    audio_dir, manifest_path = _resolve_audio_manifest_target(pack_or_audio_dir, for_write=True)
    audio_dir_abs = audio_dir.absolute()
    _reject_links(audio_dir_abs)
    audio_dir_abs.mkdir(parents=True, exist_ok=True)

    dest_wav = audio_dir_abs.joinpath(*rel_path.split("/"))
    dest_wav.parent.mkdir(parents=True, exist_ok=True)
    _reject_links(dest_wav)
    _require(dest_wav.resolve().is_relative_to(audio_dir_abs.resolve()),
             f"Destination WAV path escapes audio directory: {rel_path}")

    if manifest_path.is_file():
        manifest = load_audio_manifest(manifest_path)
    else:
        manifest = {
            "format_version": 1,
            "pack_name": (pack_name.strip() if isinstance(pack_name, str) and pack_name.strip() else "Classic Studio Audio"),
            "track_overrides": {},
        }
    if isinstance(pack_name, str) and pack_name.strip():
        manifest["pack_name"] = pack_name.strip()

    entry: dict[str, Any] = {"path": rel_path}
    if gain_db is not None:
        entry["gain_db"] = float(gain_db)
    if loop_start_sample is not None:
        entry["loop_start_sample"] = int(loop_start_sample)
    if loop_end_sample is not None:
        _require(int(loop_end_sample) <= int(wav_info["frame_count"]),
                 f"loop_end_sample ({loop_end_sample}) exceeds WAV frame_count ({wav_info['frame_count']})")
        entry["loop_end_sample"] = int(loop_end_sample)

    candidate_manifest = copy.deepcopy(manifest)
    candidate_manifest["track_overrides"][canonical_cue] = entry
    _normalize_audio_manifest_dict(candidate_manifest)

    tmp_wav = dest_wav.parent / f".{dest_wav.name}.tmp.{os.getpid()}"
    _reject_links(tmp_wav)
    try:
        tmp_wav.write_bytes(wav_bytes)
        tmp_wav.replace(dest_wav)
    finally:
        if tmp_wav.exists():
            tmp_wav.unlink(missing_ok=True)

    save_res = save_audio_manifest(manifest_path, candidate_manifest, create_backup=create_backup)
    return {
        "ok": True,
        "cue_id": canonical_cue,
        "path": rel_path,
        "wav_file": str(dest_wav),
        "manifest_path": save_res["manifest_path"],
        "backup_path": save_res["backup_path"],
        "wav_info": wav_info,
        "manifest": save_res["manifest"],
    }


def validate_audio_pack_files(pack_or_audio_dir: str | os.PathLike) -> dict[str, Any]:
    """Validate `audio_manifest.json` and every referenced WAV file (no traversal, valid RIFF/WAVE PCM)."""
    audio_dir, manifest_path = _resolve_audio_manifest_target(pack_or_audio_dir, for_write=False)
    errors: list[dict[str, str]] = []
    warnings: list[dict[str, str]] = []
    tracks: dict[str, dict[str, Any]] = {}
    pack_name = ""

    try:
        manifest = load_audio_manifest(manifest_path)
        pack_name = manifest["pack_name"]
    except ValidationError as exc:
        return {
            "valid": False,
            "audio_dir": str(audio_dir),
            "manifest_path": str(manifest_path),
            "pack_name": "",
            "track_count": 0,
            "tracks": {},
            "errors": [{"path": str(manifest_path), "message": str(exc)}],
            "warnings": [],
        }

    for cue_id, spec in sorted(manifest["track_overrides"].items()):
        rel_path = spec["path"]
        try:
            wav_file = safe_asset_file(audio_dir, rel_path)
            meta = inspect_wav_metadata(wav_file)
            if "loop_end_sample" in spec:
                _require(int(spec["loop_end_sample"]) <= int(meta["frame_count"]),
                         f"loop_end_sample ({spec['loop_end_sample']}) exceeds WAV frames ({meta['frame_count']})")
            tracks[cue_id] = {
                "cue_id": cue_id,
                "path": rel_path,
                "wav_file": str(wav_file),
                **meta,
                **{k: spec[k] for k in ("gain_db", "loop_start_sample", "loop_end_sample") if k in spec},
            }
        except ValidationError as exc:
            errors.append({"path": f"{cue_id}:{rel_path}", "message": str(exc)})

    return {
        "valid": len(errors) == 0,
        "audio_dir": str(audio_dir),
        "manifest_path": str(manifest_path),
        "pack_name": pack_name,
        "track_count": len(tracks),
        "tracks": tracks,
        "errors": errors,
        "warnings": warnings,
    }


def build_shader_preset_json(preset: str | dict) -> bytes:
    """Validate and serialize a Classic shader preset JSON document matching shader_preset.json."""
    renderer = _import_tool_sibling("classic_scene_renderer")
    spec = renderer.normalize_shader_preset(preset)
    return json.dumps(spec, ensure_ascii=False, indent=2).encode("utf-8")


CLASSIC_FORMATIONS = (
    (0, "4-4-2 Classic"),
    (1, "4-3-3 Wing Attack"),
    (2, "3-5-2 Midfield Control"),
    (3, "3-4-3 All-Out"),
)
CLASSIC_DEFENSE_TACTICS = (
    (0, "Balanced"),
    (1, "Counter / Deep Block"),
    (2, "High Press"),
    (3, "Zone Trap"),
)
CLASSIC_PLAYER_FLAG_GK = 1
CLASSIC_PLAYER_FLAG_CAPTAIN = 2
CLASSIC_PLAYER_FLAG_ACE = 4
CLASSIC_PLAYER_FLAG_FRAGILE = 32
DEFAULT_STARTER_ACTOR_IDS = (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11)
DEFAULT_BENCH_ACTOR_IDS = (12, 13, 14, 15)


def default_team_lineup() -> dict[str, Any]:
    """Return a valid default 11-starter + 4-bench ClassicTeamMod dictionary."""
    return {
        "team_id": 1,
        "team_name": {"en": "Nankatsu Custom", "ar": "نانكاتسو المخصص", "ja": "南葛カスタム"},
        "formation_id": 0,
        "ai_strategy_id": 0,
        "starting_actor_ids": list(DEFAULT_STARTER_ACTOR_IDS),
        "bench_actor_ids": list(DEFAULT_BENCH_ACTOR_IDS),
        "captain_actor_id": 10,
        "ace_actor_id": 11,
        "primary_rgb": {"r": 30, "g": 107, "b": 214},
        "secondary_rgb": {"r": 255, "g": 255, "b": 255},
    }


def _validate_rgb_dict(value: Any, label: str) -> dict[str, int]:
    _require(isinstance(value, dict), f"{label} must be an object")
    _keys(value, ("r", "g", "b"), label=label)
    return {ch: _integer(value[ch], 0, 255, f"{label}.{ch}") for ch in ("r", "g", "b")}


def validate_team_lineup(lineup: dict[str, Any]) -> dict[str, Any]:
    """Validate ClassicTeamMod starter/bench uniqueness, formation, tactic, and captain/ace flags."""
    _require(isinstance(lineup, dict), "Team lineup must be an object")
    _keys(
        lineup,
        ("team_id", "team_name", "formation_id", "ai_strategy_id", "starting_actor_ids"),
        ("bench_actor_ids", "captain_actor_id", "ace_actor_id", "primary_rgb", "secondary_rgb"),
        "team lineup",
    )
    team_id = _integer(lineup["team_id"], 0, 63, "team_id")
    team_name = _text(copy.deepcopy(lineup["team_name"]), required=True)
    for lang in LANGUAGES:
        _require(bool(team_name[lang].strip()), f"team_name.{lang} must be non-empty")
    formation_id = _integer(lineup["formation_id"], 0, 15, "formation_id")
    ai_strategy_id = _integer(lineup["ai_strategy_id"], 0, 15, "ai_strategy_id")

    starters_raw = _array(lineup["starting_actor_ids"], "starting_actor_ids", 11)
    _require(len(starters_raw) == 11, "starting_actor_ids must contain exactly 11 unique actor IDs (1 GK + 10 outfield)")
    starters: list[int] = []
    seen_starters: set[int] = set()
    for idx, raw_id in enumerate(starters_raw):
        aid = _integer(raw_id, 1, 255, f"starting_actor_ids[{idx}]")
        _require(aid not in seen_starters, f"Duplicate starting actor ID: {aid}")
        seen_starters.add(aid)
        starters.append(aid)

    bench_raw = _array(lineup.get("bench_actor_ids", []), "bench_actor_ids", 12)
    _require(len(bench_raw) <= 12, "bench_actor_ids cannot exceed 12 substitutes")
    bench: list[int] = []
    seen_bench: set[int] = set()
    for idx, raw_id in enumerate(bench_raw):
        aid = _integer(raw_id, 1, 255, f"bench_actor_ids[{idx}]")
        _require(aid not in seen_starters, f"Bench actor ID {aid} overlaps starting lineup")
        _require(aid not in seen_bench, f"Duplicate bench actor ID: {aid}")
        seen_bench.add(aid)
        bench.append(aid)

    roster_pool = seen_starters | seen_bench
    captain = lineup.get("captain_actor_id")
    if captain is not None:
        captain = _integer(captain, 1, 255, "captain_actor_id")
        _require(captain in roster_pool, f"captain_actor_id {captain} must be in starting_actor_ids or bench_actor_ids")
    ace = lineup.get("ace_actor_id")
    if ace is not None:
        ace = _integer(ace, 1, 255, "ace_actor_id")
        _require(ace in roster_pool, f"ace_actor_id {ace} must be in starting_actor_ids or bench_actor_ids")

    primary_rgb = _validate_rgb_dict(lineup.get("primary_rgb", {"r": 30, "g": 107, "b": 214}), "primary_rgb")
    secondary_rgb = _validate_rgb_dict(lineup.get("secondary_rgb", {"r": 255, "g": 255, "b": 255}), "secondary_rgb")
    return {
        "team_id": team_id,
        "team_name": team_name,
        "formation_id": formation_id,
        "ai_strategy_id": ai_strategy_id,
        "starting_actor_ids": starters,
        "bench_actor_ids": bench,
        "captain_actor_id": captain,
        "ace_actor_id": ace,
        "primary_rgb": primary_rgb,
        "secondary_rgb": secondary_rgb,
    }


CLASSIC_FORMATION_TEMPLATES: dict[int, dict[str, Any]] = {
    0: {
        "formation_id": 0,
        "code": "4-4-2",
        "name": "4-4-2 Classic",
        "slots": (
            {"slot": 0, "role": "GK", "label": "GK", "x": 0.08, "y": 0.50},
            {"slot": 1, "role": "DF", "label": "LB", "x": 0.27, "y": 0.16},
            {"slot": 2, "role": "DF", "label": "LCB", "x": 0.24, "y": 0.39},
            {"slot": 3, "role": "DF", "label": "RCB", "x": 0.24, "y": 0.61},
            {"slot": 4, "role": "DF", "label": "RB", "x": 0.27, "y": 0.84},
            {"slot": 5, "role": "MF", "label": "LM", "x": 0.54, "y": 0.15},
            {"slot": 6, "role": "MF", "label": "LCM", "x": 0.50, "y": 0.39},
            {"slot": 7, "role": "MF", "label": "RCM", "x": 0.50, "y": 0.61},
            {"slot": 8, "role": "MF", "label": "RM", "x": 0.54, "y": 0.85},
            {"slot": 9, "role": "FW", "label": "ST-L", "x": 0.80, "y": 0.36},
            {"slot": 10, "role": "FW", "label": "ST-R", "x": 0.80, "y": 0.64},
        ),
    },
    1: {
        "formation_id": 1,
        "code": "4-3-3",
        "name": "4-3-3 Wing Attack",
        "slots": (
            {"slot": 0, "role": "GK", "label": "GK", "x": 0.08, "y": 0.50},
            {"slot": 1, "role": "DF", "label": "LB", "x": 0.27, "y": 0.15},
            {"slot": 2, "role": "DF", "label": "LCB", "x": 0.24, "y": 0.39},
            {"slot": 3, "role": "DF", "label": "RCB", "x": 0.24, "y": 0.61},
            {"slot": 4, "role": "DF", "label": "RB", "x": 0.27, "y": 0.85},
            {"slot": 5, "role": "MF", "label": "LCM", "x": 0.51, "y": 0.24},
            {"slot": 6, "role": "MF", "label": "CAM", "x": 0.56, "y": 0.50},
            {"slot": 7, "role": "MF", "label": "RCM", "x": 0.51, "y": 0.76},
            {"slot": 8, "role": "FW", "label": "LW", "x": 0.80, "y": 0.18},
            {"slot": 9, "role": "FW", "label": "CF", "x": 0.84, "y": 0.50},
            {"slot": 10, "role": "FW", "label": "RW", "x": 0.80, "y": 0.82},
        ),
    },
    2: {
        "formation_id": 2,
        "code": "3-5-2",
        "name": "3-5-2 Midfield Control",
        "slots": (
            {"slot": 0, "role": "GK", "label": "GK", "x": 0.08, "y": 0.50},
            {"slot": 1, "role": "DF", "label": "LCB", "x": 0.25, "y": 0.24},
            {"slot": 2, "role": "DF", "label": "CB", "x": 0.23, "y": 0.50},
            {"slot": 3, "role": "DF", "label": "RCB", "x": 0.25, "y": 0.76},
            {"slot": 4, "role": "MF", "label": "LWB", "x": 0.52, "y": 0.14},
            {"slot": 5, "role": "MF", "label": "CDM", "x": 0.45, "y": 0.36},
            {"slot": 6, "role": "MF", "label": "CAM", "x": 0.58, "y": 0.50},
            {"slot": 7, "role": "MF", "label": "CM", "x": 0.45, "y": 0.64},
            {"slot": 8, "role": "MF", "label": "RWB", "x": 0.52, "y": 0.86},
            {"slot": 9, "role": "FW", "label": "ST-L", "x": 0.81, "y": 0.36},
            {"slot": 10, "role": "FW", "label": "ST-R", "x": 0.81, "y": 0.64},
        ),
    },
    3: {
        "formation_id": 3,
        "code": "3-4-3",
        "name": "3-4-3 All-Out",
        "slots": (
            {"slot": 0, "role": "GK", "label": "GK", "x": 0.08, "y": 0.50},
            {"slot": 1, "role": "DF", "label": "LCB", "x": 0.25, "y": 0.24},
            {"slot": 2, "role": "DF", "label": "CB", "x": 0.23, "y": 0.50},
            {"slot": 3, "role": "DF", "label": "RCB", "x": 0.25, "y": 0.76},
            {"slot": 4, "role": "MF", "label": "LM", "x": 0.53, "y": 0.16},
            {"slot": 5, "role": "MF", "label": "LCM", "x": 0.49, "y": 0.39},
            {"slot": 6, "role": "MF", "label": "RCM", "x": 0.49, "y": 0.61},
            {"slot": 7, "role": "MF", "label": "RM", "x": 0.53, "y": 0.84},
            {"slot": 8, "role": "FW", "label": "LW", "x": 0.81, "y": 0.20},
            {"slot": 9, "role": "FW", "label": "CF", "x": 0.85, "y": 0.50},
            {"slot": 10, "role": "FW", "label": "RW", "x": 0.81, "y": 0.80},
        ),
    },
}


def resolve_formation_template(formation: int | str = 0) -> dict[str, Any]:
    """Return the 11-slot pitch template for a formation ID (0..3) or code ('4-4-2', '4-3-3', '3-5-2', '3-4-3')."""
    if isinstance(formation, str):
        key = formation.strip().casefold()
        for fid, tmpl in CLASSIC_FORMATION_TEMPLATES.items():
            if key in (str(fid), tmpl["code"].casefold(), tmpl["name"].casefold()):
                return copy.deepcopy(tmpl)
        raise ValidationError(f"Unknown Classic formation template: {formation!r}")
    _require(not isinstance(formation, bool) and isinstance(formation, int),
             f"formation must be int or str, got {type(formation).__name__}")
    fid = formation if formation in CLASSIC_FORMATION_TEMPLATES else 0
    return copy.deepcopy(CLASSIC_FORMATION_TEMPLATES[fid])


def _parse_lineup_slot_ref(ref: str | int | tuple[str, int],
                           starter_count: int,
                           bench_count: int) -> tuple[str, int]:
    if isinstance(ref, bool):
        raise ValidationError("Lineup slot reference cannot be boolean")
    if isinstance(ref, int):
        _require(0 <= ref < starter_count, f"Starter slot index {ref} out of range 0..{starter_count - 1}")
        return "starter", ref
    if isinstance(ref, tuple) and len(ref) == 2:
        kind, idx = str(ref[0]).strip().lower(), ref[1]
        _require(kind in ("starter", "bench") and isinstance(idx, int) and not isinstance(idx, bool),
                 f"Invalid slot tuple {ref!r}")
        limit = starter_count if kind == "starter" else bench_count
        _require(0 <= idx < limit, f"{kind} slot index {idx} out of range 0..{limit - 1}")
        return kind, idx
    if isinstance(ref, str):
        token = ref.strip().lower()
        if token == "gk":
            return "starter", 0
        if token.startswith("starter:"):
            raw = token.split(":", 1)[1]
            _require(raw.isdecimal(), f"Invalid starter slot reference: {ref!r}")
            idx = int(raw)
            _require(0 <= idx < starter_count, f"Starter slot index {idx} out of range 0..{starter_count - 1}")
            return "starter", idx
        if token.startswith("bench:"):
            raw = token.split(":", 1)[1]
            _require(raw.isdecimal(), f"Invalid bench slot reference: {ref!r}")
            idx = int(raw)
            _require(0 <= idx < bench_count, f"Bench slot index {idx} out of range 0..{bench_count - 1}")
            return "bench", idx
        if token.isdecimal():
            idx = int(token)
            _require(0 <= idx < starter_count, f"Starter slot index {idx} out of range 0..{starter_count - 1}")
            return "starter", idx
    raise ValidationError(f"Unsupported lineup slot reference: {ref!r}")


def swap_lineup_slots(lineup: dict[str, Any],
                      slot_a: str | int | tuple[str, int],
                      slot_b: str | int | tuple[str, int]) -> dict[str, Any]:
    """Atomically swap two positions (starter<->starter, starter<->bench, or bench<->bench) in a team lineup."""
    validated = validate_team_lineup(lineup)
    starters = list(validated["starting_actor_ids"])
    bench = list(validated["bench_actor_ids"])
    kind_a, idx_a = _parse_lineup_slot_ref(slot_a, len(starters), len(bench))
    kind_b, idx_b = _parse_lineup_slot_ref(slot_b, len(starters), len(bench))

    val_a = starters[idx_a] if kind_a == "starter" else bench[idx_a]
    val_b = starters[idx_b] if kind_b == "starter" else bench[idx_b]

    if kind_a == "starter":
        starters[idx_a] = val_b
    else:
        bench[idx_a] = val_b
    if kind_b == "starter":
        starters[idx_b] = val_a
    else:
        bench[idx_b] = val_a

    updated = copy.deepcopy(validated)
    updated["starting_actor_ids"] = starters
    updated["bench_actor_ids"] = bench
    return validate_team_lineup(updated)


def save_lineup_to_roster_override(pack_or_roster_path: str | os.PathLike,
                                   lineup: dict[str, Any],
                                   *,
                                   project: StudioProject | None = None,
                                   create_backup: bool = True) -> dict[str, Any]:
    """Validate and persist a Starting-XI + bench + formation lineup to `roster_override.json` with `.studio_backups/`."""
    validated = validate_team_lineup(lineup)
    target = Path(pack_or_roster_path)
    _reject_links(target)
    roster_path = target / "roster_override.json" if (target.is_dir() or target.suffix.lower() != ".json") else target
    _reject_links(roster_path)
    roster_path.parent.mkdir(parents=True, exist_ok=True)

    backup_path = backup_studio_file(roster_path) if (create_backup and roster_path.is_file()) else None
    if roster_path.is_file():
        try:
            doc = json.loads(roster_path.read_text(encoding="utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError, OSError) as exc:
            raise ValidationError(f"Invalid existing roster_override.json {roster_path}: {exc}") from exc
        _require(isinstance(doc, dict), "roster_override.json must be a JSON object")
    else:
        doc = build_classic_roster_override(project or StudioProject.new(), team_lineup=validated) or {
            "schema_version": 1,
            "mod_id": "studio_roster",
            "version": "1.0.0",
            "title": {"en": "Studio Roster", "ar": "قائمة الاستوديو", "ja": "スタジオロスター"},
            "author": "Creator Studio",
            "target_mode": "classic_override",
        }

    players = list(doc.get("players") or [])
    players_by_id = {int(p["actor_id"]): dict(p) for p in players if isinstance(p, dict) and "actor_id" in p}

    gk_id = validated["starting_actor_ids"][0]
    flag_mask = CLASSIC_PLAYER_FLAG_GK | CLASSIC_PLAYER_FLAG_CAPTAIN | CLASSIC_PLAYER_FLAG_ACE
    for entry in players_by_id.values():
        if "player_type_flags" in entry:
            entry["player_type_flags"] = int(entry["player_type_flags"]) & ~flag_mask

    role_flags: dict[int, int] = {gk_id: CLASSIC_PLAYER_FLAG_GK}
    if validated["captain_actor_id"] is not None:
        cid = validated["captain_actor_id"]
        role_flags[cid] = role_flags.get(cid, 0) | CLASSIC_PLAYER_FLAG_CAPTAIN
    if validated["ace_actor_id"] is not None:
        aid = validated["ace_actor_id"]
        role_flags[aid] = role_flags.get(aid, 0) | CLASSIC_PLAYER_FLAG_ACE

    dub_by_id = {int(r["actor_id"]): r for r in CLASSIC_DEFAULT_DUB_ACTORS}
    for actor_id, flags in role_flags.items():
        if actor_id not in players_by_id:
            dub = dub_by_id.get(actor_id)
            disp = (
                {lang: dub[lang] for lang in LANGUAGES}
                if dub is not None
                else {"en": f"Player {actor_id}", "ar": f"لاعب {actor_id}", "ja": f"選手{actor_id}"}
            )
            players_by_id[actor_id] = {
                "actor_id": actor_id,
                "display_name": disp,
                "base_guts": 100,
            }
        players_by_id[actor_id]["player_type_flags"] = int(players_by_id[actor_id].get("player_type_flags", 0)) | flags

    if players_by_id:
        doc["players"] = [players_by_id[aid] for aid in sorted(players_by_id)]

    teams = list(doc.get("teams") or [])
    team_entry = {
        "team_id": validated["team_id"],
        "team_name": validated["team_name"],
        "formation_id": validated["formation_id"],
        "ai_strategy_id": validated["ai_strategy_id"],
        "starting_actor_ids": validated["starting_actor_ids"],
        "bench_actor_ids": validated["bench_actor_ids"],
        "primary_rgb": validated["primary_rgb"],
        "secondary_rgb": validated["secondary_rgb"],
    }
    replaced = False
    for idx, existing in enumerate(teams):
        if isinstance(existing, dict) and int(existing.get("team_id", -1)) == validated["team_id"]:
            teams[idx] = team_entry
            replaced = True
            break
    if not replaced:
        teams.append(team_entry)
    doc["teams"] = teams

    tmp = roster_path.parent / f".{roster_path.name}.tmp.{os.getpid()}"
    _reject_links(tmp)
    try:
        tmp.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        tmp.replace(roster_path)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "ok": True,
        "roster_path": str(roster_path),
        "backup_path": str(backup_path) if backup_path is not None else None,
        "lineup": validated,
        "document": doc,
    }


def build_classic_roster_override(project: StudioProject,
                                  *,
                                  team_lineup: dict[str, Any] | None = None,
                                  stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None) -> dict[str, Any] | None:
    """Build roster_override.json combining CharacterCatalog overrides, optional TeamLineup, and 34-stage overrides."""
    manifest_data = project.manifest.to_dict()
    players_by_id: dict[int, dict[str, Any]] = {}
    for ch in project.characters.to_dict().get("characters", []):
        cid = ch.get("id")
        if isinstance(cid, int) and 1 <= cid <= 255:
            players_by_id[cid] = {
                "actor_id": cid,
                "display_name": copy.deepcopy(ch.get("names", {"en": f"Player {cid}", "ar": f"لاعب {cid}", "ja": f"選手{cid}"})),
                "base_guts": 100,
            }

    teams_out: list[dict[str, Any]] = []
    if team_lineup is not None:
        validated = validate_team_lineup(team_lineup)
        gk_id = validated["starting_actor_ids"][0]
        flag_map: dict[int, int] = {gk_id: CLASSIC_PLAYER_FLAG_GK}
        if validated["captain_actor_id"] is not None:
            cid = validated["captain_actor_id"]
            flag_map[cid] = flag_map.get(cid, 0) | CLASSIC_PLAYER_FLAG_CAPTAIN
        if validated["ace_actor_id"] is not None:
            aid = validated["ace_actor_id"]
            flag_map[aid] = flag_map.get(aid, 0) | CLASSIC_PLAYER_FLAG_ACE
        for actor_id, flags in flag_map.items():
            entry = players_by_id.setdefault(
                actor_id,
                {
                    "actor_id": actor_id,
                    "display_name": {"en": f"Player {actor_id}", "ar": f"لاعب {actor_id}", "ja": f"選手{actor_id}"},
                    "base_guts": 100,
                },
            )
            entry["player_type_flags"] = int(entry.get("player_type_flags", 0)) | flags
        teams_out.append({
            "team_id": validated["team_id"],
            "team_name": validated["team_name"],
            "formation_id": validated["formation_id"],
            "ai_strategy_id": validated["ai_strategy_id"],
            "starting_actor_ids": validated["starting_actor_ids"],
            "bench_actor_ids": validated["bench_actor_ids"],
            "primary_rgb": validated["primary_rgb"],
            "secondary_rgb": validated["secondary_rgb"],
        })

    stages_out: list[dict[str, Any]] = []
    if stage_overrides:
        for st in validate_campaign_stage_overrides(stage_overrides):
            stage_doc: dict[str, Any] = {
                "stage_index": st["stage_id"],
                "opponent_team_id": st["opponent_team_id"],
                "half_length_ticks": st["half_length_ticks"],
                "tie_policy": st["tie_policy"],
            }
            if st["bgm_track_id"]:
                stage_doc["bgm_track_id"] = st["bgm_track_id"]
            stages_out.append(stage_doc)

    if not players_by_id and not teams_out and not stages_out:
        return None
    roster_pack: dict[str, Any] = {
        "schema_version": 1,
        "mod_id": "creator_classic_roster",
        "version": str(manifest_data.get("version", "1.0.0")),
        "title": copy.deepcopy(manifest_data.get("title", {"en": "Studio Roster", "ar": "تشكيلة", "ja": "名簿"})),
        "author": str(manifest_data.get("author", "Creator Studio")),
        "target_mode": "classic_override",
        "players": [players_by_id[k] for k in sorted(players_by_id)],
    }
    if teams_out:
        roster_pack["teams"] = teams_out
    if stages_out:
        roster_pack["stage_overrides"] = stages_out
    return roster_pack


TIE_POLICIES = ("extra_time_and_penalties", "penalties_immediately", "allow_draw")


def validate_stage_override(entry: dict[str, Any]) -> dict[str, Any]:
    """Validate one 34-stage Classic campaign override entry (stage_id 0..33)."""
    _require(isinstance(entry, dict), "Stage override must be an object")
    _keys(
        entry,
        (),
        (
            "stage_id", "stage_index", "opponent_team_id", "half_length_ticks", "tie_policy",
            "bgm_track_id", "enemy_scale_bps", "halftime_recovery_percent", "xp_multiplier_bps", "cutscene_id",
        ),
        "stage override",
    )
    raw_stage = entry["stage_id"] if "stage_id" in entry else entry.get("stage_index")
    _require(raw_stage is not None, "Stage override requires stage_id (0..33)")
    stage_id = _integer(raw_stage, 0, 33, "stage_id")
    opponent_team_id = _integer(entry.get("opponent_team_id", stage_id % 64), 0, 63, "opponent_team_id")
    half_length_ticks = _integer(entry.get("half_length_ticks", 180), 1, 3600, "half_length_ticks")
    tie_policy = entry.get("tie_policy", "extra_time_and_penalties")
    _enum(tie_policy, TIE_POLICIES, "tie_policy")
    bgm_track_id = _string(entry.get("bgm_track_id", ""), "bgm_track_id", 128, False)
    if bgm_track_id:
        audio_mod = _import_tool_sibling("classic_audio_previewer")
        _require(bgm_track_id in audio_mod.CUE_IDS, f"Unknown bgm_track_id: {bgm_track_id}")
    enemy_scale_bps = _integer(entry.get("enemy_scale_bps", 10000), 5000, 25000, "enemy_scale_bps")
    halftime_recovery_percent = _integer(entry.get("halftime_recovery_percent", 100), 0, 200, "halftime_recovery_percent")
    xp_multiplier_bps = _integer(entry.get("xp_multiplier_bps", 10000), 2500, 40000, "xp_multiplier_bps")
    cutscene_id = _string(entry.get("cutscene_id", ""), "cutscene_id", 64, False)
    if cutscene_id:
        _id(cutscene_id, "cutscene_id")
    return {
        "stage_id": stage_id,
        "opponent_team_id": opponent_team_id,
        "half_length_ticks": half_length_ticks,
        "tie_policy": tie_policy,
        "bgm_track_id": bgm_track_id,
        "enemy_scale_bps": enemy_scale_bps,
        "halftime_recovery_percent": halftime_recovery_percent,
        "xp_multiplier_bps": xp_multiplier_bps,
        "cutscene_id": cutscene_id,
    }


def validate_campaign_stage_overrides(entries: list[dict[str, Any]] | tuple[dict[str, Any], ...]) -> list[dict[str, Any]]:
    """Validate and sort a list of unique 34-stage overrides (stage_id 0..33)."""
    _array(entries, "stage_overrides", 34)
    out: list[dict[str, Any]] = []
    seen: set[int] = set()
    for raw in entries:
        item = validate_stage_override(raw)
        sid = item["stage_id"]
        _require(sid not in seen, f"Duplicate stage_id override: {sid}")
        seen.add(sid)
        out.append(item)
    out.sort(key=lambda s: s["stage_id"])
    return out


def build_campaign_triggers_json(stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                 *,
                                 graph_id: str = "creator_campaign_triggers") -> bytes | None:
    """Build triggers.json linking stage cutscene_id overrides to match kickoff events."""
    validated = validate_campaign_stage_overrides(stage_overrides)
    rules = []
    for idx, st in enumerate(validated):
        if not st["cutscene_id"]:
            continue
        rules.append({
            "rule_id": f"stage_{st['stage_id']:02d}_kickoff_cutscene",
            "priority": max(1, 200 - idx),
            "fire_policy": "once_per_match",
            "when": {"kind": "match_event", "event": "kickoff"},
            "then": [{"kind": "play_cutscene", "scene_id": st["cutscene_id"], "pause_clock": True}],
        })
    if not rules:
        return None
    doc = {"schema_version": 1, "graph_id": graph_id, "rules": rules}
    return json.dumps(doc, ensure_ascii=False, indent=2).encode("utf-8")


def build_campaign_stage_scripts(stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                 existing_scripts: ScriptPack | None = None) -> ScriptPack:
    """Merge deterministic non-Original halftime/enemy-scaling hook rules for configured stage overrides."""
    validated = validate_campaign_stage_overrides(stage_overrides)
    base_pack = copy.deepcopy(existing_scripts) if existing_scripts is not None else ScriptPack.new()
    data = base_pack.to_dict()
    custom_stages = [
        st for st in validated
        if st["halftime_recovery_percent"] != 100 or st["enemy_scale_bps"] != 10000
    ]
    if not custom_stages:
        return base_pack

    var_by_name = {v["name"]: copy.deepcopy(v) for v in data["variables"]}
    for reg in CLASSIC_HOST_SCRIPT_VARIABLES:
        var_by_name.setdefault(reg["name"], copy.deepcopy(reg))
    data["variables"] = list(var_by_name.values())

    # Apply the primary custom stage halftime/stamina rule cleanly with Original difficulty lock.
    primary = custom_stages[0]
    bonus_bps = (primary["halftime_recovery_percent"] - 100) * 100
    bonus_bps = max(-5000, min(10000, bonus_bps))
    drain_scale_bps = max(2500, min(25000, primary["enemy_scale_bps"]))
    source = (
        f"if (difficulty_id != 0) {{ "
        f"halftime_recovery_bonus_bps = {bonus_bps}bp; "
        f"stamina_drain_scale_bps = {drain_scale_bps}bp; "
        f"banner_code = {primary['stage_id'] + 1}; banner_triggered = true; }}"
    )
    script_id = "campaign_stage_progression_curve"
    scripts_list = [s for s in data["scripts"] if s["id"] != script_id]
    scripts_list.append({
        "id": script_id,
        "hook": "on_halftime",
        "enabled": True,
        "source": source,
    })
    data["scripts"] = scripts_list
    return ScriptPack.from_dict(data)


def analyze_mod_asset_health(project: StudioProject,
                             asset_root: str | Path = ".",
                             *,
                             pack_dir: str | Path | None = None) -> dict[str, Any]:
    """Verify portrait/clip/scene PNG headers and declared sprite_pack JSON + sheet integrity."""
    asset_builder = _import_tool_sibling("classic_asset_pack_builder")
    root = Path(asset_root).absolute()
    staged = getattr(project, "_staged_assets", None)
    findings: list[dict[str, str]] = []
    checked_images = 0
    checked_json = 0

    def _read_rel(rel: str) -> bytes | None:
        if isinstance(staged, dict) and rel in staged:
            return bytes(staged[rel])
        candidate = (root / rel).resolve()
        if candidate.is_relative_to(root.resolve()) and candidate.is_file():
            return candidate.read_bytes()
        if pack_dir is not None:
            p_root = Path(pack_dir).resolve()
            p_cand = (p_root / rel).resolve()
            if p_cand.is_relative_to(p_root) and p_cand.is_file():
                return p_cand.read_bytes()
        return None

    def _check_image(rel: str, tab_hint: str, context: str):
        nonlocal checked_images
        raw = _read_rel(rel)
        if raw is None:
            findings.append({
                "severity": "error",
                "code": "ASSET_MISSING",
                "tab_hint": tab_hint,
                "path": rel,
                "message": f"Missing {context} asset '{rel}'",
            })
            return
        if rel.lower().endswith(".png"):
            checked_images += 1
            try:
                asset_builder.inspect_png(raw)
            except (ValueError, OSError) as exc:
                findings.append({
                    "severity": "error",
                    "code": "ASSET_CORRUPT_PNG",
                    "tab_hint": tab_hint,
                    "path": rel,
                    "message": f"Corrupt PNG header/chunks in '{rel}': {exc}",
                })

    seen_paths: set[tuple[str, str]] = set()
    for profile in project.characters.to_dict().get("characters", []):
        cid = profile.get("id")
        for expr, rel in sorted((profile.get("portraits") or {}).items()):
            if rel and (rel, "Character Asset Manager") not in seen_paths:
                seen_paths.add((rel, "Character Asset Manager"))
                _check_image(rel, "Character Asset Manager", f"character {cid} portrait ({expr})")
        for clip_id, clip in sorted((profile.get("field_clips") or {}).items()):
            for rel in clip.get("frames", []):
                if rel and (rel, "Character Asset Manager") not in seen_paths:
                    seen_paths.add((rel, "Character Asset Manager"))
                    _check_image(rel, "Character Asset Manager", f"character {cid} clip ({clip_id})")
        for layer_id, rel in sorted((profile.get("cinema_layers") or {}).items()):
            if rel and (rel, "Character Asset Manager") not in seen_paths:
                seen_paths.add((rel, "Character Asset Manager"))
                _check_image(rel, "Character Asset Manager", f"character {cid} cinema layer ({layer_id})")
        for move_id, spec in sorted((profile.get("special_moves") or {}).items()):
            if isinstance(spec, dict):
                vis = spec.get("visual")
                if vis and (vis, "Character Asset Manager") not in seen_paths:
                    seen_paths.add((vis, "Character Asset Manager"))
                    _check_image(vis, "Character Asset Manager", f"character {cid} move {move_id}")

    for scene in project.scenes:
        sdict = scene.to_dict()
        for lyr in sdict.get("layers", []):
            rel = lyr.get("asset_path", "")
            if rel and (rel, "Scene Builder") not in seen_paths:
                seen_paths.add((rel, "Scene Builder"))
                _check_image(rel, "Scene Builder", f"scene {sdict['id']} layer ({lyr['id']})")

    sprites_rel = (project.manifest.to_dict().get("layers") or {}).get("sprites", "")
    if not sprites_rel and pack_dir is not None:
        for fallback in ("sprite_pack.json", "sprites/manifest.json", "sprites/sprite_pack.json"):
            if (Path(pack_dir) / fallback).is_file():
                sprites_rel = fallback
                break
    if sprites_rel:
        raw_json = _read_rel(sprites_rel)
        if raw_json is None:
            findings.append({
                "severity": "error",
                "code": "ASSET_MISSING",
                "tab_hint": "Mod Pack Exporter",
                "path": sprites_rel,
                "message": f"Missing declared sprite_pack JSON '{sprites_rel}'",
            })
        else:
            checked_json += 1
            try:
                sprite_doc = strict_json_loads(raw_json.decode("utf-8", errors="strict"))
                _require(isinstance(sprite_doc, dict), "Sprite manifest root must be a JSON object")
                sheet_refs: list[str] = []
                def _walk_refs(node: Any):
                    if isinstance(node, dict):
                        for k, v in node.items():
                            if k in ("image", "sheet", "path", "src", "texture") and isinstance(v, str) and v.strip():
                                sheet_refs.append(v.strip())
                            else:
                                _walk_refs(v)
                    elif isinstance(node, list):
                        for item in node:
                            _walk_refs(item)
                _walk_refs(sprite_doc)
                for ref in sorted(set(sheet_refs)):
                    if (ref, "Mod Pack Exporter") not in seen_paths:
                        seen_paths.add((ref, "Mod Pack Exporter"))
                        _check_image(ref, "Mod Pack Exporter", f"sprite_pack ({sprites_rel})")
            except (ValidationError, UnicodeDecodeError, ValueError) as exc:
                findings.append({
                    "severity": "error",
                    "code": "ASSET_SPRITE_JSON_INVALID",
                    "tab_hint": "Mod Pack Exporter",
                    "path": sprites_rel,
                    "message": f"Invalid sprite_pack JSON '{sprites_rel}': {exc}",
                })

    if pack_dir is not None:
        portraits_dir = Path(pack_dir) / "portraits"
        if portraits_dir.is_dir():
            for png_path in sorted(portraits_dir.rglob("*.png")):
                rel = png_path.relative_to(Path(pack_dir)).as_posix()
                if (rel, "Character Asset Manager") not in seen_paths:
                    seen_paths.add((rel, "Character Asset Manager"))
                    _check_image(rel, "Character Asset Manager", "pack portraits/")

    error_count = sum(1 for f in findings if f["severity"] == "error")
    return {
        "ok": error_count == 0,
        "error_count": error_count,
        "checked_images": checked_images,
        "checked_json": checked_json,
        "findings": findings,
        "summary": (
            f"Asset Health PASS · verified {checked_images} PNG(s) and {checked_json} sprite JSON(s)."
            if error_count == 0
            else f"Asset Health FAIL · {error_count} error(s) across {checked_images} PNG(s) / {checked_json} sprite JSON(s)."
        ),
    }


def run_studio_self_audit(project: StudioProject,
                          asset_root: str | Path = ".",
                          *,
                          team_lineup: dict[str, Any] | None = None,
                          rules_config: dict[str, Any] | str | None = None,
                          stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                          shader_preset: str | dict | None = None,
                          synth_audio_cues: tuple[str, ...] | list[str] | None = None,
                          audio_routes: dict[str, Any] | list[Any] | None = None) -> dict[str, Any]:
    """Audit schema/assets, Arabic RTL lint, Script VM Original-vs-Hard matrix, lineup/stages, and mod validator."""
    findings: list[dict[str, str]] = []
    hook_matrix: list[dict[str, Any]] = []

    def emit(severity: str, category: str, tab_hint: str, code: str, message: str):
        findings.append({
            "severity": severity,
            "category": category,
            "tab_hint": tab_hint,
            "code": code,
            "message": message,
        })

    # 1. Schema & Asset Safety + Portrait/Sprite Health Check
    asset_health: dict[str, Any] | None = None
    safety_paths: set[str] = set()
    try:
        project.validate()
        safety = validate_project_files(project, asset_root)
        if not safety.passed:
            for v in safety.violations:
                safety_paths.add(v.path)
                emit("error", "schema_assets", "Mod Pack Exporter", "ASSET_SAFETY", f"{v.path}: {v.reason}")
        asset_health = analyze_mod_asset_health(project, asset_root)
        for af in asset_health["findings"]:
            if af["code"] == "ASSET_MISSING" and af["path"] in safety_paths:
                continue
            emit(af["severity"], "asset_health", af["tab_hint"], af["code"], af["message"])
    except (ValidationError, OSError, ValueError) as exc:
        emit("error", "schema_assets", "Mod Pack Exporter", "PROJECT_SCHEMA", str(exc))

    # 2. Arabic RTL & Trilingual Localization
    try:
        loc_res = lint_project_localization(project)
        for d in loc_res["diagnostics"]:
            hint = "Scene Builder" if d["path"].startswith("scenes") else (
                "Character Asset Manager" if d["path"].startswith("characters") else "Mod Pack Exporter"
            )
            emit(d["severity"], "localization_rtl", hint, d["code"], f"{d['path']}: {d['message']}")
    except (ValidationError, OSError, ValueError) as exc:
        emit("error", "localization_rtl", "Mod Pack Exporter", "LINT_FAILED", str(exc))

    # 2b. Story Branch & Choice Graph
    story_graph: dict[str, Any] | None = None
    try:
        story_graph = analyze_story_branch_graph(project)
        for gf in story_graph["findings"]:
            emit(gf["severity"], "story_graph", "Scene Builder", gf["code"], gf["message"])
    except (ValidationError, OSError, ValueError) as exc:
        emit("error", "story_graph", "Scene Builder", "STORY_GRAPH_FAILED", str(exc))

    # 3. Script VM Diagnostics + Original vs Hard Matrix
    extras = getattr(project, "_mod_extras", None) or {}
    if team_lineup is None:
        team_lineup = extras.get("team_lineup")
    if rules_config is None:
        rules_config = extras.get("rules_config")
    if stage_overrides is None:
        stage_overrides = extras.get("stage_overrides")
    if shader_preset is None:
        shader_preset = extras.get("shader_preset")
    if audio_routes is None:
        audio_routes = extras.get("audio_routes")
    if synth_audio_cues is None:
        synth_audio_cues = extras.get("synth_audio_cues")

    effective_scripts = (
        build_campaign_stage_scripts(stage_overrides, project.scripts)
        if stage_overrides else project.scripts
    )
    script_diag = validate_script_pack_diagnostics(effective_scripts)
    if not script_diag["valid"]:
        for err in script_diag["errors"]:
            emit("error", "script_vm", "Script & Logic Editor", "SCRIPT_INVALID",
                 f"{err.get('script_id') or 'pack'} line {err['line']}: {err['message']}")
    else:
        for warn in script_diag["warnings"]:
            emit("warning", "script_vm", "Script & Logic Editor", "SCRIPT_LOOP_BUDGET", str(warn))
        for entry in effective_scripts.to_dict().get("scripts", []):
            if entry.get("enabled"):
                src = entry.get("source", "")
                mutates_match = any(
                    tok in src for tok in ("halftime_recovery_bonus_bps", "stamina_drain_scale_bps", "banner_triggered")
                )
                if mutates_match and "difficulty_id" not in src:
                    emit(
                        "warning",
                        "script_vm",
                        "Script & Logic Editor",
                        "ORIGINAL_DIFFICULTY_UNGUARDED",
                        f"Script '{entry['id']}' mutates match registers without checking difficulty_id != 0",
                    )
        hook_presets = (
            ("on_kickoff", "kickoff"),
            ("on_halftime", "halftime_trailing"),
            ("on_goal", "goal_scored"),
        )
        for hook_name, preset_name in hook_presets:
            preset = sample_hook_scenario(preset_name)
            for diff in ("original", "hard"):
                res = simulate_script_hook(
                    effective_scripts,
                    hook_name,
                    difficulty=diff,
                    period=preset["period"],
                    clock_remaining=preset["clock_remaining"],
                    home_score=preset["home_score"],
                    away_score=preset["away_score"],
                    active_stamina=preset["active_stamina"],
                    is_fragile_actor=preset["is_fragile_actor"],
                )
                hook_matrix.append({
                    "hook": hook_name,
                    "difficulty": diff,
                    "ok": res["ok"],
                    "instructions_used": res["instructions_used"],
                    "halftime_recovery_bonus_bps": res["halftime_recovery_bonus_bps"],
                    "stamina_drain_scale_bps": res["stamina_drain_scale_bps"],
                    "has_notification": res["has_notification"],
                })
                if not res["ok"]:
                    emit("error", "script_vm", "Script & Logic Editor", "SCRIPT_RUNTIME_FAULT",
                         f"{hook_name} ({diff}): {res['error_message']}")
                elif diff == "original" and (
                    res["halftime_recovery_bonus_bps"] != 0
                    or res["stamina_drain_scale_bps"] != 10000
                ):
                    emit("error", "script_vm", "Script & Logic Editor", "ORIGINAL_LOCK_VIOLATION",
                         f"{hook_name} modified Original gameplay state")

    # 4. Lineup, Rules & 34-Stage Overrides
    if team_lineup is not None:
        try:
            validated_lineup = validate_team_lineup(team_lineup)
            starters = validated_lineup["starting_actor_ids"]
            if len(set(starters)) != 11 or starters[0] <= 0:
                emit("error", "lineup_campaign", "Team Lineup & Tactics", "LINEUP_GK_OR_UNIQUENESS_INVALID",
                     "Starting XI must have 11 unique actor IDs with a valid GK in slot 0")
        except ValidationError as exc:
            emit("error", "lineup_campaign", "Team Lineup & Tactics", "LINEUP_INVALID", str(exc))
    else:
        disk_roster = Path(asset_root) / "roster_override.json"
        if disk_roster.is_file() and not disk_roster.is_symlink():
            try:
                raw_roster = json.loads(disk_roster.read_text(encoding="utf-8"))
                for t_idx, raw_team in enumerate(raw_roster.get("teams") or []):
                    if not isinstance(raw_team, dict):
                        emit("error", "lineup_campaign", "Team Lineup & Tactics", "LINEUP_INVALID",
                             f"roster_override.json teams[{t_idx}] must be an object")
                        continue
                    try:
                        validate_team_lineup(raw_team)
                    except ValidationError as exc:
                        emit("error", "lineup_campaign", "Team Lineup & Tactics", "LINEUP_INVALID",
                             f"roster_override.json teams[{t_idx}]: {exc}")
            except (UnicodeDecodeError, json.JSONDecodeError, OSError):
                pass
    if rules_config is not None:
        try:
            build_classic_rules_json(rules_config)
        except ValidationError as exc:
            emit("error", "lineup_campaign", "Team Lineup & Tactics", "RULES_INVALID", str(exc))
    if stage_overrides is not None:
        try:
            validate_campaign_stage_overrides(stage_overrides)
        except ValidationError as exc:
            emit("error", "lineup_campaign", "Team Lineup & Tactics", "STAGE_OVERRIDE_INVALID", str(exc))

    # 5. Mod Validator Staged Export Readiness
    validator_ready = False
    pre_errors = sum(1 for f in findings if f["severity"] == "error")
    if pre_errors == 0:
        try:
            with tempfile.TemporaryDirectory(prefix="cmj-self-audit-") as tmp:
                dest = export_classic_mod_pack(
                    project,
                    Path(tmp) / "audit_pack",
                    asset_root,
                    shader_preset=shader_preset,
                    synth_audio_cues=synth_audio_cues,
                    audio_routes=audio_routes,
                    team_lineup=team_lineup,
                    rules_config=rules_config,
                    stage_overrides=stage_overrides,
                )
                vrep = inspect_classic_mod_pack(dest)
                validator_ready = bool(vrep["valid"])
                for err in vrep["errors"]:
                    emit("error", "mod_validator", "Mod Pack Exporter",
                         str(err.get("code", "VALIDATOR_ERROR")),
                         f"{err.get('path', '.')}: {err.get('message', '')}")
        except (ValidationError, OSError, ValueError) as exc:
            emit("error", "mod_validator", "Mod Pack Exporter", "EXPORT_STAGE_FAILED", str(exc))

    errors = sum(1 for f in findings if f["severity"] == "error")
    warnings = sum(1 for f in findings if f["severity"] == "warning")
    ok = (errors == 0) and validator_ready
    summary = (
        f"SELF-AUDIT PASS · {errors} error(s), {warnings} warning(s), validator_ready={validator_ready}, "
        f"{len(hook_matrix)} VM checks"
        if ok else
        f"SELF-AUDIT FAIL · {errors} error(s), {warnings} warning(s), validator_ready={validator_ready}"
    )
    lines = [summary]
    for f in findings[:35]:
        lines.append(f"[{f['severity'].upper()}][{f['tab_hint']}] {f['code']}: {f['message']}")
    return {
        "ok": ok,
        "errors": errors,
        "warnings": warnings,
        "validator_ready": validator_ready,
        "findings": findings,
        "hook_matrix": hook_matrix,
        "asset_health": asset_health,
        "story_graph": story_graph,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def build_classic_rules_json(rules_config: dict[str, Any] | str) -> bytes:
    """Validate and serialize a ClassicLogicRuleset JSON document matching rules.json."""
    if isinstance(rules_config, str):
        rules_config = {"preset": rules_config}
    _require(isinstance(rules_config, dict), "rules_config must be a preset name or object")
    preset = rules_config.get("preset", "original")
    _enum(preset, ("original", "story", "hard", "custom"), "rules preset")
    out: dict[str, Any] = {"schema_version": 1, "preset": preset}
    if "halftime_recovery_percent" in rules_config and rules_config["halftime_recovery_percent"] is not None:
        out["halftime_recovery_percent"] = _integer(
            rules_config["halftime_recovery_percent"], 0, 200, "halftime_recovery_percent"
        )
    for bkey in ("enable_extra_time", "enable_penalty_shootout"):
        if bkey in rules_config and rules_config[bkey] is not None:
            out[bkey] = _boolean(rules_config[bkey], bkey)
    for pkey in ("carrier_speed_scale_permille", "defender_speed_scale_permille", "pass_speed_scale_permille"):
        if pkey in rules_config and rules_config[pkey] is not None:
            out[pkey] = _integer(rules_config[pkey], 100, 5000, pkey)
    return json.dumps(out, ensure_ascii=False, indent=2).encode("utf-8")


def inspect_classic_mod_pack(folder: str | Path) -> dict[str, Any]:
    """Run classic_mod_validator.validate_pack on a pack directory and return structured UI diagnostics."""
    validator = _import_tool_sibling("classic_mod_validator")
    report = validator.validate_pack(folder)
    errors = list(report.get("errors", []))
    file_count = len(report.get("files", []))
    sha = str(report.get("sha256", ""))
    valid = bool(report.get("valid", False))
    summary = (
        f"PASS · {file_count} files validated (sha256 {sha[:12]})"
        if valid else
        f"FAIL · {len(errors)} validation error(s) across {file_count} file(s)"
    )
    lines = [summary]
    for err in errors[:40]:
        lines.append(f"[{err.get('code', 'error')}] {err.get('path', '.')}: {err.get('message', '')}")
    return {
        "valid": valid,
        "sha256": sha,
        "file_count": file_count,
        "errors": errors,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def export_classic_mod_pack(project: StudioProject,
                            destination: str | Path,
                            asset_root: str | Path = ".",
                            *,
                            shader_preset: str | dict | None = None,
                            synth_audio_cues: tuple[str, ...] | list[str] | None = None,
                            audio_routes: dict[str, Any] | list[Any] | None = None,
                            synth_sample_rate: int = 44100,
                            team_lineup: dict[str, Any] | None = None,
                            rules_config: dict[str, Any] | str | None = None,
                            stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                            campaign_bracket: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None) -> Path:
    """Export a host-ready `--mod-pack` folder (manifest, story, optional roster/rules/triggers/scripts/audio/shader)."""
    extras = getattr(project, "_mod_extras", None) or {}
    if shader_preset is None:
        shader_preset = extras.get("shader_preset")
    if audio_routes is None:
        audio_routes = extras.get("audio_routes")
    if synth_audio_cues is None:
        synth_audio_cues = extras.get("synth_audio_cues")
    effective_audio = audio_routes if audio_routes else synth_audio_cues
    if team_lineup is None:
        team_lineup = extras.get("team_lineup")
    if rules_config is None:
        rules_config = extras.get("rules_config")
    if stage_overrides is None:
        stage_overrides = extras.get("stage_overrides")
    if campaign_bracket is None:
        campaign_bracket = extras.get("campaign_bracket")

    bracket_report: dict[str, Any] | None = None
    if campaign_bracket:
        bracket_report = validate_campaign_schedule_graph(campaign_bracket)
        _require(
            bracket_report["valid"],
            "Invalid campaign schedule bracket: " + "; ".join(f["message"] for f in bracket_report["errors"]),
        )
        if not stage_overrides:
            stage_overrides = bracket_report["stage_overrides"]

    effective_scripts = (
        build_campaign_stage_scripts(stage_overrides, project.scripts)
        if stage_overrides else project.scripts
    )
    script_diag = validate_script_pack_diagnostics(effective_scripts)
    if not script_diag["valid"]:
        first = script_diag["errors"][0]
        raise ValidationError(
            f"Script pack validation failed ({first.get('script_id') or 'pack'}): {first['message']}"
        )
    shader_bytes = build_shader_preset_json(shader_preset) if shader_preset is not None else None
    audio_files = (
        build_classic_audio_pack_files(
            effective_audio,
            pack_name=project.manifest.to_dict()["title"].get("en") or "Creator Studio Audio",
            sample_rate=synth_sample_rate,
            asset_root=asset_root,
            staged_assets=getattr(project, "_staged_assets", None),
        )
        if effective_audio else None
    )
    roster_pack = build_classic_roster_override(project, team_lineup=team_lineup, stage_overrides=stage_overrides)
    effective_rules = rules_config
    if effective_rules is None and stage_overrides:
        validated_stages = validate_campaign_stage_overrides(stage_overrides)
        custom = [s for s in validated_stages if s["halftime_recovery_percent"] != 100 or s["enemy_scale_bps"] != 10000]
        if custom:
            first_st = custom[0]
            effective_rules = {
                "preset": "custom",
                "halftime_recovery_percent": first_st["halftime_recovery_percent"],
                "defender_speed_scale_permille": max(100, min(5000, first_st["enemy_scale_bps"] // 10)),
            }
    rules_bytes = build_classic_rules_json(effective_rules) if effective_rules is not None else None
    triggers_bytes = build_campaign_triggers_json(stage_overrides) if stage_overrides else None
    if triggers_bytes is None and extras.get("triggers_doc") is not None:
        triggers_bytes = json.dumps(extras["triggers_doc"], ensure_ascii=False, indent=2).encode("utf-8")

    dest = export_kit(project, destination, asset_root)
    manifest_data = project.manifest.to_dict()
    scripts_data = effective_scripts.to_dict()
    scripts_path = dest / "scripts.json"
    if scripts_data.get("scripts") or scripts_data.get("variables"):
        scripts_path.write_text(effective_scripts.to_json(), encoding="utf-8")
    elif scripts_path.exists():
        scripts_path.unlink()

    story_pack = build_classic_story_pack(project)
    if bracket_report is not None:
        story_pack["campaign_bracket"] = list(bracket_report["stages"])
    (dest / "story_pack.json").write_text(json.dumps(story_pack, ensure_ascii=False, indent=2), encoding="utf-8")

    layers = dict(manifest_data.get("layers", {}))
    layers["dialogue"] = "story_pack.json"

    if shader_bytes is not None:
        (dest / "shader_preset.json").write_bytes(shader_bytes)
        layers["shader"] = "shader_preset.json"

    if audio_files is not None:
        for rel_path, payload in audio_files.items():
            target = dest.joinpath(*rel_path.split("/"))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(payload)
        layers["audio"] = "audio_pack/audio_manifest.json"

    if roster_pack is not None:
        (dest / "roster_override.json").write_text(json.dumps(roster_pack, ensure_ascii=False, indent=2), encoding="utf-8")
        layers["roster"] = "roster_override.json"

    if rules_bytes is not None:
        (dest / "rules.json").write_bytes(rules_bytes)
        layers["rules"] = "rules.json"

    if triggers_bytes is not None:
        (dest / "triggers.json").write_bytes(triggers_bytes)
        layers["events"] = "triggers.json"

    classic_manifest = dict(manifest_data)
    classic_manifest["layers"] = layers
    (dest / "manifest.json").write_text(json.dumps(classic_manifest, ensure_ascii=False, indent=2), encoding="utf-8")

    report = scan_pack_tree(dest)
    _require(report.passed, "Classic mod pack safety checks failed: " + "; ".join(v.reason for v in report.violations))
    return dest


def _safe_pack_member(root: Path, rel: str) -> Path:
    validate_asset_path(rel, ascii_only=False, max_bytes=260)
    candidate = root.joinpath(*rel.split("/")).resolve()
    _require(candidate.is_relative_to(root), f"Path escapes mod pack root: {rel}")
    _reject_links(candidate)
    return candidate


def import_classic_mod_bundle(folder: str | Path) -> dict[str, Any]:
    """Import an exported Classic mod pack directory into an editable StudioProject + mod layers."""
    root = Path(folder).resolve()
    _reject_links(root)
    _require(root.is_dir(), f"Mod pack directory does not exist: {folder}")
    safety = scan_pack_tree(root)
    _require(safety.passed, "Cannot import unsafe mod pack: " + "; ".join(v.reason for v in safety.violations))

    manifest_path = root / "manifest.json"
    if not manifest_path.is_file():
        manifest_path = root / "mod_manifest.json"
    _require(manifest_path.is_file(), "Mod pack is missing manifest.json")
    raw_manifest = strict_json_loads(manifest_path.read_bytes(), ModManifest.max_bytes, 100000)
    _require(isinstance(raw_manifest, dict), "manifest.json must be a JSON object")
    orig_layers = raw_manifest.get("layers", {})
    _require(isinstance(orig_layers, dict), "manifest.layers must be an object")
    clean_manifest_dict = {
        "schema_version": raw_manifest.get("schema_version", 1),
        "pack_id": raw_manifest.get("pack_id", "imported.classic.mod"),
        "version": raw_manifest.get("version", "1.0.0"),
        "title": raw_manifest.get("title", {"en": "Imported Pack", "ar": "حزمة مستوردة", "ja": "インポート"}),
        "description": raw_manifest.get("description", {"en": "Imported mod.", "ar": "تعديل مستورد.", "ja": "取り込みモッド。"}),
        "author": raw_manifest.get("author", "Creator"),
        "license": raw_manifest.get("license", "MIT"),
        "target_engine_api": raw_manifest.get("target_engine_api", "1.0.0"),
        "layers": {},
    }
    manifest = ModManifest.from_dict(clean_manifest_dict)

    # 1. Story pack -> SceneDocument list
    scenes: list[SceneDocument] = []
    dialogue_rel = orig_layers.get("dialogue") or ("story_pack.json" if (root / "story_pack.json").is_file() else "")
    if dialogue_rel:
        story_path = _safe_pack_member(root, dialogue_rel)
        if story_path.is_file():
            story_doc = strict_json_loads(story_path.read_bytes(), SceneDocument.max_bytes, 200000)
            for sidx, raw_scene in enumerate(story_doc.get("scenes", [])):
                sid = str(raw_scene.get("scene_id") or f"scene_{sidx}")
                markers_by_id: dict[str, dict[str, Any]] = {}
                dialogue_cues: list[dict[str, Any]] = []
                for lidx, raw_line in enumerate(raw_scene.get("lines", [])):
                    start_tick = lidx * 30
                    end_tick = start_tick + 30
                    choices_out = []
                    for cidx, raw_choice in enumerate(raw_line.get("choices", [])):
                        cid = str(raw_choice.get("choice_id") or f"choice_{lidx}_{cidx}")
                        next_sid = str(raw_choice.get("next_scene_id") or "")
                        target_id = next_sid if next_sid else cid
                        markers_by_id.setdefault(target_id, {"id": target_id, "tick": 0})
                        label_map = raw_choice.get("label") or {"en": "Continue", "ar": "متابعة", "ja": "次へ"}
                        choices_out.append({
                            "id": cid,
                            "label": {lang: str(label_map.get(lang, "")) for lang in LANGUAGES},
                            "target_id": target_id,
                        })
                    sp = raw_line.get("speaker") or dict.fromkeys(LANGUAGES, "")
                    bd = raw_line.get("body") or {"en": "...", "ar": "...", "ja": "..."}
                    dialogue_cues.append({
                        "id": f"line_{lidx}",
                        "start_tick": start_tick,
                        "end_tick": end_tick,
                        "speaker": {lang: str(sp.get(lang, "")) for lang in LANGUAGES},
                        "text": {lang: str(bd.get(lang, "")) for lang in LANGUAGES},
                        "choices": choices_out,
                    })
                duration_ticks = max(60, len(dialogue_cues) * 30 + 10)
                scenes.append(SceneDocument.from_dict({
                    "format_version": 1,
                    "id": sid,
                    "duration_ticks": duration_ticks,
                    "fps": 30,
                    "layers": [],
                    "camera_track": [],
                    "audio_cues": [],
                    "dialogue_cues": dialogue_cues,
                    "markers": list(markers_by_id.values()),
                }))

    # 2. Roster override + optional characters.json metadata -> CharacterCatalog + TeamLineup + StageOverrides
    characters = CharacterCatalog.new()
    staged_assets: dict[str, bytes] = {}
    native_chars_by_id: dict[int, dict[str, Any]] = {}
    if (root / "characters.json").is_file():
        cpath = _safe_pack_member(root, "characters.json")
        cdoc = strict_json_loads(cpath.read_bytes(), CharacterCatalog.max_bytes, 200000)
        for ch in cdoc.get("characters", []):
            if isinstance(ch, dict) and isinstance(ch.get("id"), int):
                native_chars_by_id[int(ch["id"])] = ch

    team_lineup: dict[str, Any] | None = None
    stage_overrides: list[dict[str, Any]] | None = None
    roster_rel = orig_layers.get("roster") or ("roster_override.json" if (root / "roster_override.json").is_file() else "")
    if roster_rel:
        roster_path = _safe_pack_member(root, roster_rel)
        if roster_path.is_file():
            roster_doc = strict_json_loads(roster_path.read_bytes(), CharacterCatalog.max_bytes, 200000)
            chars_out = []
            seen_ids: set[int] = set()
            flags_by_actor: dict[int, int] = {}
            for p in roster_doc.get("players", []):
                aid = int(p["actor_id"])
                seen_ids.add(aid)
                flags_by_actor[aid] = int(p.get("player_type_flags", 0))
                dn = p.get("display_name") or {"en": f"Player {aid}", "ar": f"لاعب {aid}", "ja": f"選手{aid}"}
                native = native_chars_by_id.get(aid, {})
                chars_out.append({
                    "id": aid,
                    "names": {lang: str(dn.get(lang, "")) for lang in LANGUAGES},
                    "kit_palette": copy.deepcopy(native.get("kit_palette", {})),
                    "field_clips": copy.deepcopy(native.get("field_clips", {})),
                    "portraits": copy.deepcopy(native.get("portraits", {})),
                    "cinema_layers": copy.deepcopy(native.get("cinema_layers", {})),
                    "special_moves": copy.deepcopy(native.get("special_moves", {})),
                })
            for cid, native in sorted(native_chars_by_id.items()):
                if cid not in seen_ids:
                    chars_out.append(copy.deepcopy(native))
            if chars_out:
                characters = CharacterCatalog.from_dict({"version": 1, "characters": chars_out})
            teams = roster_doc.get("teams", [])
            if teams:
                t0 = teams[0]
                starters = [int(x) for x in t0["starting_actor_ids"]]
                bench = [int(x) for x in t0.get("bench_actor_ids", [])]
                roster_pool = starters + bench
                captain = next((a for a in roster_pool if flags_by_actor.get(a, 0) & CLASSIC_PLAYER_FLAG_CAPTAIN), None)
                ace = next((a for a in roster_pool if flags_by_actor.get(a, 0) & CLASSIC_PLAYER_FLAG_ACE), None)
                team_lineup = validate_team_lineup({
                    "team_id": int(t0["team_id"]),
                    "team_name": t0["team_name"],
                    "formation_id": int(t0.get("formation_id", 0)),
                    "ai_strategy_id": int(t0.get("ai_strategy_id", 0)),
                    "starting_actor_ids": starters,
                    "bench_actor_ids": bench,
                    "captain_actor_id": captain,
                    "ace_actor_id": ace,
                    "primary_rgb": t0.get("primary_rgb", {"r": 30, "g": 107, "b": 214}),
                    "secondary_rgb": t0.get("secondary_rgb", {"r": 255, "g": 255, "b": 255}),
                })
            raw_stages = roster_doc.get("stage_overrides", [])
            if raw_stages:
                stage_inputs: list[dict[str, Any]] = []
                for st in raw_stages:
                    s_entry: dict[str, Any] = {
                        "stage_id": int(st["stage_index"]),
                        "opponent_team_id": int(st["opponent_team_id"]),
                        "half_length_ticks": int(st["half_length_ticks"]),
                        "tie_policy": st.get("tie_policy", "extra_time_and_penalties"),
                        "bgm_track_id": st.get("bgm_track_id", ""),
                    }
                    for opt_k in ("enemy_scale_bps", "halftime_recovery_percent", "xp_multiplier_bps", "cutscene_id"):
                        if opt_k in st:
                            s_entry[opt_k] = st[opt_k]
                    stage_inputs.append(s_entry)
                stage_overrides = validate_campaign_stage_overrides(stage_inputs)

    # 3. Scripts
    scripts = ScriptPack.new()
    scripts_path = root / "scripts.json"
    if scripts_path.is_file():
        _reject_links(scripts_path)
        scripts = ScriptPack.from_json(scripts_path.read_bytes())

    # 4. Rules, Shader, Audio, Triggers
    rules_config: dict[str, Any] | None = None
    rules_rel = orig_layers.get("rules") or ("rules.json" if (root / "rules.json").is_file() else "")
    if rules_rel:
        rpath = _safe_pack_member(root, rules_rel)
        if rpath.is_file():
            rules_config = strict_json_loads(rpath.read_bytes(), 1024 * 1024, 10000)

    shader_preset: dict[str, Any] | str | None = None
    shader_rel = orig_layers.get("shader") or ("shader_preset.json" if (root / "shader_preset.json").is_file() else "")
    if shader_rel:
        spath = _safe_pack_member(root, shader_rel)
        if spath.is_file():
            raw_shader = strict_json_loads(spath.read_bytes(), 1024 * 1024, 10000, allow_floats=True)
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            shader_preset = renderer_mod.normalize_shader_preset(raw_shader)

    synth_audio_cues: tuple[str, ...] | None = None
    audio_routes: dict[str, dict[str, Any]] | None = None
    audio_rel = orig_layers.get("audio") or (
        "audio_pack/audio_manifest.json" if (root / "audio_pack" / "audio_manifest.json").is_file() else ""
    )
    if audio_rel:
        apath = _safe_pack_member(root, audio_rel)
        if apath.is_dir() and (apath / "audio_manifest.json").is_file():
            apath = apath / "audio_manifest.json"
        if apath.is_file():
            audio_doc = strict_json_loads(apath.read_bytes(), 4 * 1024 * 1024, 50000, allow_floats=True)
            audio_mod = _import_tool_sibling("classic_audio_previewer")
            builder_mod = _import_tool_sibling("classic_asset_pack_builder")
            cues_found = tuple(c for c in audio_doc.get("track_overrides", {}) if c in audio_mod.CUE_IDS)
            if cues_found:
                synth_audio_cues = cues_found
            routes_found: dict[str, dict[str, Any]] = {}
            audio_base_rel = apath.parent.relative_to(root).as_posix()
            for cue_key, ov in audio_doc.get("track_overrides", {}).items():
                if cue_key not in CLASSIC_AUDIO_CUES or not isinstance(ov, dict):
                    continue
                ov_rel = str(ov.get("path", "")).strip()
                if not ov_rel:
                    continue
                pack_rel = f"{audio_base_rel}/{ov_rel}" if audio_base_rel and audio_base_rel != "." else ov_rel
                wav_member = _safe_pack_member(root, pack_rel)
                _require(wav_member.is_file(), f"Missing audio override WAV: {pack_rel}")
                wav_data = wav_member.read_bytes()
                _check_signature(wav_data, pack_rel)
                try:
                    builder_mod.inspect_wav(wav_data)
                except builder_mod.PackBuildError as exc:
                    raise ValidationError(f"Invalid audio override WAV ({pack_rel}): {exc}") from exc
                staged_assets[pack_rel] = wav_data
                route_entry: dict[str, Any] = {"mode": "wav", "wav_path": pack_rel, "wav_bytes": wav_data}
                for opt_key in ("gain_db", "loop_start_sample", "loop_end_sample"):
                    if opt_key in ov:
                        route_entry[opt_key] = ov[opt_key]
                routes_found[cue_key] = route_entry
            if routes_found:
                audio_routes = routes_found

    triggers_doc: dict[str, Any] | None = None
    events_rel = orig_layers.get("events") or ("triggers.json" if (root / "triggers.json").is_file() else "")
    if events_rel:
        tpath = _safe_pack_member(root, events_rel)
        if tpath.is_file():
            triggers_doc = strict_json_loads(tpath.read_bytes(), 4 * 1024 * 1024, 50000)

    project = StudioProject(
        manifest=manifest,
        scenes=scenes,
        characters=characters,
        scripts=scripts,
        asset_root=".",
    )
    for asset_rel in project_asset_paths(project):
        if asset_rel not in staged_assets:
            member = _safe_pack_member(root, asset_rel)
            if member.is_file():
                staged_assets[asset_rel] = _asset_bytes(root, asset_rel)
    if staged_assets:
        object.__setattr__(project, "_staged_assets", staged_assets)
    # Optional campaign_bracket / approved_arabic_overrides from story_pack.json
    campaign_bracket: list[dict[str, Any]] | None = None
    approved_arabic_overrides: dict[str, Any] | None = None
    if dialogue_rel:
        story_path_extra = _safe_pack_member(root, dialogue_rel)
        if story_path_extra.is_file():
            try:
                sdoc_extra = strict_json_loads(story_path_extra.read_bytes(), SceneDocument.max_bytes, 200000)
                if isinstance(sdoc_extra, dict):
                    if isinstance(sdoc_extra.get("campaign_bracket"), list) and sdoc_extra["campaign_bracket"]:
                        campaign_bracket = validate_campaign_schedule_graph(sdoc_extra["campaign_bracket"])["stages"]
                    if isinstance(sdoc_extra.get("approved_arabic_overrides"), dict):
                        approved_arabic_overrides = dict(sdoc_extra["approved_arabic_overrides"])
            except ValidationError:
                pass

    extras = {
        "team_lineup": team_lineup,
        "rules_config": rules_config,
        "stage_overrides": stage_overrides,
        "campaign_bracket": campaign_bracket,
        "approved_arabic_overrides": approved_arabic_overrides,
        "shader_preset": shader_preset,
        "synth_audio_cues": synth_audio_cues,
        "audio_routes": audio_routes,
        "triggers_doc": triggers_doc,
        "source_dir": str(root),
    }
    object.__setattr__(project, "_mod_extras", extras)
    return {"project": project, **extras}


def import_classic_mod_pack(folder: str | Path) -> StudioProject:
    """Import an existing Classic mod pack folder into an editable StudioProject (preserving extras for export)."""
    return import_classic_mod_bundle(folder)["project"]


STARTER_PROJECT_TEMPLATES: dict[str, dict[str, Any]] = {
    "arabic_story_episode": {
        "label": "Arabic Story Episode (RTL + Cutscene + NTSC)",
        "pack_id": "starter.arabic.story",
        "title": {"en": "Arabic Story Episode", "ar": "حلقة قصة عربية", "ja": "アラビア語ストーリー編"},
        "description": {"en": "Trilingual RTL story episode.", "ar": "حلقة قصة عربية متكاملة.", "ja": "アラビア語対応ストーリー編。"},
        "shader_preset": "ntsc_warm",
        "audio_cues": ("text_typewriter_blip", "referee_whistle_short"),
        "rules_config": {"preset": "story", "halftime_recovery_percent": 125, "enable_extra_time": True, "enable_penalty_shootout": True},
        "team_lineup": {
            "team_id": 1,
            "team_name": {"en": "Nankatsu Youth", "ar": "فريق المجد", "ja": "南葛ユース"},
            "formation_id": 0,
            "ai_strategy_id": 0,
            "starting_actor_ids": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
            "bench_actor_ids": [12, 13, 14, 15],
            "captain_actor_id": 10,
            "ace_actor_id": 11,
        },
        "stage_overrides": [{
            "stage_id": 0,
            "opponent_team_id": 2,
            "half_length_ticks": 180,
            "tie_policy": "extra_time_and_penalties",
            "bgm_track_id": "home_possession_bgm",
            "enemy_scale_bps": 10000,
            "halftime_recovery_percent": 125,
            "xp_multiplier_bps": 12500,
            "cutscene_id": "opening_briefing",
        }],
        "scenes": [
            {
                "format_version": 1,
                "id": "opening_briefing",
                "duration_ticks": 90,
                "fps": 30,
                "layers": [],
                "camera_track": [],
                "audio_cues": [],
                "dialogue_cues": [{
                    "id": "briefing_1",
                    "start_tick": 0,
                    "end_tick": 45,
                    "speaker": {"en": "Majid", "ar": "ماجد", "ja": "翼"},
                    "text": {"en": "Lead is 2-1 at kickoff!", "ar": "النتيجة \u20662-1\u2069 الآن!", "ja": "リードは2-1だ！"},
                    "choices": [{
                        "id": "enter_pitch",
                        "label": {"en": "Start Match", "ar": "بدء المباراة", "ja": "試合開始"},
                        "target_id": "kickoff_duel",
                    }],
                }],
                "markers": [{"id": "kickoff_duel", "tick": 45}],
            },
            {
                "format_version": 1,
                "id": "kickoff_duel",
                "duration_ticks": 60,
                "fps": 30,
                "layers": [],
                "camera_track": [],
                "audio_cues": [],
                "dialogue_cues": [{
                    "id": "duel_1",
                    "start_tick": 0,
                    "end_tick": 30,
                    "speaker": {"en": "Yassin", "ar": "ياسين", "ja": "岬"},
                    "text": {"en": "Ready on the wing!", "ar": "جاهز على الجناح!", "ja": "サイドで待機中！"},
                    "choices": [],
                }],
                "markers": [],
            },
        ],
        "characters": [
            {"id": 10, "names": {"en": "Majid", "ar": "ماجد", "ja": "翼"}, "kit_palette": {}, "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}},
            {"id": 11, "names": {"en": "Yassin", "ar": "ياسين", "ja": "岬"}, "kit_palette": {}, "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}},
        ],
        "scripts": [{
            "id": "story_kickoff_banner",
            "hook": "on_kickoff",
            "enabled": True,
            "source": "if (difficulty_id != 0) { banner_code = 1; banner_triggered = true; }",
        }],
    },
    "custom_rival_matchup": {
        "label": "Custom Rival Matchup (11-Slot Lineup + Tactics)",
        "pack_id": "starter.custom.rival",
        "title": {"en": "Custom Rival Matchup", "ar": "مواجهة منافس مخصصة", "ja": "カスタムライバル対決"},
        "description": {"en": "Custom 4-3-3 rival squad.", "ar": "تشكيلة منافس مخصصة.", "ja": "カスタムライバル編成。"},
        "shader_preset": "crt_scanlines",
        "audio_cues": ("referee_whistle_short", "ball_kick_shot"),
        "rules_config": {"preset": "story", "halftime_recovery_percent": 110, "enable_extra_time": True, "enable_penalty_shootout": True},
        "team_lineup": {
            "team_id": 2,
            "team_name": {"en": "Toho Striker XI", "ar": "فريق السامر", "ja": "東邦イレブン"},
            "formation_id": 1,
            "ai_strategy_id": 2,
            "starting_actor_ids": [16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26],
            "bench_actor_ids": [27, 28, 29],
            "captain_actor_id": 25,
            "ace_actor_id": 26,
        },
        "stage_overrides": [{
            "stage_id": 1,
            "opponent_team_id": 2,
            "half_length_ticks": 180,
            "tie_policy": "extra_time_and_penalties",
            "bgm_track_id": "away_possession_bgm",
            "enemy_scale_bps": 11500,
            "halftime_recovery_percent": 110,
            "xp_multiplier_bps": 15000,
            "cutscene_id": "rival_intro",
        }],
        "scenes": [{
            "format_version": 1,
            "id": "rival_intro",
            "duration_ticks": 60,
            "fps": 30,
            "layers": [],
            "camera_track": [],
            "audio_cues": [],
            "dialogue_cues": [{
                "id": "rival_line",
                "start_tick": 0,
                "end_tick": 30,
                "speaker": {"en": "Bassam", "ar": "بسام", "ja": "日向"},
                "text": {"en": "High press from minute one!", "ar": "ضغط عال منذ البداية!", "ja": "最初からプレスだ！"},
                "choices": [],
            }],
            "markers": [],
        }],
        "characters": [
            {"id": 25, "names": {"en": "Bassam", "ar": "بسام", "ja": "日向"}, "kit_palette": {}, "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}},
        ],
        "scripts": [{
            "id": "rival_goal_banner",
            "hook": "on_goal",
            "enabled": True,
            "source": "if (difficulty_id != 0) { goals_observed = min(goals_observed + 1, 99); banner_code = 3; banner_triggered = true; }",
        }],
    },
    "hardcore_tournament_rules": {
        "label": "Hardcore Tournament Rules (Stage 33 Final + Hard Curve)",
        "pack_id": "starter.hardcore.cup",
        "title": {"en": "Hardcore Tournament Cup", "ar": "بطولة التحدي الصعبة", "ja": "ハードコア大会"},
        "description": {"en": "Strict stamina & final rules.", "ar": "قواعد نهائي صارمة.", "ja": "決勝戦ハードルール。"},
        "shader_preset": "crt_aperture_grille",
        "audio_cues": ("crowd_goal_cheer", "referee_whistle_short"),
        "rules_config": {
            "preset": "hard",
            "halftime_recovery_percent": 75,
            "enable_extra_time": True,
            "enable_penalty_shootout": True,
            "defender_speed_scale_permille": 1150,
        },
        "team_lineup": {
            "team_id": 33,
            "team_name": {"en": "World Final XI", "ar": "منتخب النهائي", "ja": "ワールド決勝代表"},
            "formation_id": 3,
            "ai_strategy_id": 3,
            "starting_actor_ids": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
            "bench_actor_ids": [12, 13, 14, 15],
            "captain_actor_id": 10,
            "ace_actor_id": 9,
        },
        "stage_overrides": [{
            "stage_id": 33,
            "opponent_team_id": 33,
            "half_length_ticks": 210,
            "tie_policy": "penalties_immediately",
            "bgm_track_id": "penalty_area_tension_bgm",
            "enemy_scale_bps": 14000,
            "halftime_recovery_percent": 75,
            "xp_multiplier_bps": 20000,
            "cutscene_id": "final_whistle_prep",
        }],
        "scenes": [{
            "format_version": 1,
            "id": "final_whistle_prep",
            "duration_ticks": 60,
            "fps": 30,
            "layers": [],
            "camera_track": [],
            "audio_cues": [],
            "dialogue_cues": [{
                "id": "final_line",
                "start_tick": 0,
                "end_tick": 30,
                "speaker": {"en": "Mazen", "ar": "مازن", "ja": "三杉"},
                "text": {"en": "Conserve stamina for 90 minutes.", "ar": "حافظ على لياقتك طوال المباراة.", "ja": "体力を温存して戦おう。"},
                "choices": [],
            }],
            "markers": [],
        }],
        "characters": [
            {"id": 9, "names": {"en": "Mazen", "ar": "مازن", "ja": "三杉"}, "kit_palette": {}, "field_clips": {}, "portraits": {}, "cinema_layers": {}, "special_moves": {}},
        ],
        "scripts": [{
            "id": "hardcore_halftime_check",
            "hook": "on_halftime",
            "enabled": True,
            "source": "if (difficulty_id != 0) { halftime_recovery_bonus_bps = -1000bp; banner_code = 2; banner_triggered = true; }",
        }],
    },
}


def get_starter_template_bundle(template_id: str) -> dict[str, Any]:
    """Build a complete editable StudioProject + Classic mod extras bundle from a starter template ID."""
    _require(template_id in STARTER_PROJECT_TEMPLATES, f"Unknown starter template: {template_id}")
    spec = copy.deepcopy(STARTER_PROJECT_TEMPLATES[template_id])
    manifest = ModManifest.from_dict({
        "schema_version": 1,
        "pack_id": spec["pack_id"],
        "version": "1.0.0",
        "title": spec["title"],
        "description": spec["description"],
        "author": "Creator Studio",
        "license": "MIT",
        "target_engine_api": "1.0.0",
        "layers": {},
    })
    scenes = [SceneDocument.from_dict(s) for s in spec["scenes"]]
    characters = CharacterCatalog.from_dict({"version": 1, "characters": spec["characters"]})
    scripts = ScriptPack.from_dict({
        "version": 1,
        "variables": list(CLASSIC_HOST_SCRIPT_VARIABLES),
        "scripts": spec["scripts"],
    })
    project = StudioProject(
        manifest=manifest,
        scenes=scenes,
        characters=characters,
        scripts=scripts,
        asset_root=".",
    )
    team_lineup = validate_team_lineup(spec["team_lineup"])
    rules_config = copy.deepcopy(spec["rules_config"])
    stage_overrides = validate_campaign_stage_overrides(spec["stage_overrides"])
    extras = {
        "team_lineup": team_lineup,
        "rules_config": rules_config,
        "stage_overrides": stage_overrides,
        "shader_preset": spec["shader_preset"],
        "synth_audio_cues": tuple(spec["audio_cues"]),
        "triggers_doc": None,
        "template_id": template_id,
    }
    object.__setattr__(project, "_mod_extras", extras)
    return {"project": project, **extras}


def create_project_from_template(template_id: str) -> StudioProject:
    """Create a ready-to-edit trilingual StudioProject pre-populated from STARTER_PROJECT_TEMPLATES."""
    return get_starter_template_bundle(template_id)["project"]


def preview_in_classic_engine(project: StudioProject,
                              asset_root: str | Path = ".",
                              *,
                              language: str = "ar",
                              render_check_path: str | Path | None = None,
                              repo_root: str | Path | None = None) -> Path | None:
    """Export the draft project as a Classic `--mod-pack` and launch `captain-match-window.exe`."""
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    exe = root / "build" / "task013-msvc-final" / "captain-match-window.exe"
    analysis = root.parent / "Captain-Majid-analysis"
    pack = analysis / "field-ai-pipe-20261204.cmjpack"
    dist = analysis / "pass-distance-20261109.cmjpdist"
    vel = analysis / "shot-velocity-20261111.cmjball"
    for req in (exe, pack, dist, vel):
        _require(req.is_file(), f"Missing Classic runtime dependency for preview: {req}")

    with tempfile.TemporaryDirectory(prefix="cmj-studio-preview-") as tmp:
        mod_dir = export_classic_mod_pack(project, Path(tmp) / "mod_bundle", asset_root)
        cmd = [
            str(exe), str(pack), "--first-match",
            "--distance", str(dist),
            "--velocity", str(vel),
            "--language", language,
            "--mod-pack", str(mod_dir),
            "--story-preview",
            "--no-audio",
        ]
        if render_check_path is not None:
            cmd.extend(["--render-check", str(render_check_path)])
            proc = subprocess.run(cmd, capture_output=True, text=True)
            _require(proc.returncode == 0, f"Classic preview failed: {proc.stderr or proc.stdout}")
            return Path(render_check_path)
        subprocess.run(cmd, check=True)
    return None


MAX_CLASSIC_ACTOR_ID = 255
MAX_CLASSIC_TYPE_ID = 63
MAX_CLASSIC_HUD_NAME_COLUMNS = 16
MAX_NAME_BANK_CHARS = 64

# Curated Classic actor IDs (within 1..63; 0 is rejected by decode_player) pre-seeded
# with authentic English, Arabic RTL dub, and Japanese display names.
CLASSIC_DEFAULT_DUB_ACTORS: tuple[dict[str, Any], ...] = (
    {"actor_id": 1, "en": "Tsubasa Oozora", "ar": "كابتن ماجد", "ja": "大空翼"},
    {"actor_id": 2, "en": "Taro Misaki", "ar": "ياسين", "ja": "岬太郎"},
    {"actor_id": 3, "en": "Wakabayashi", "ar": "وليد", "ja": "若林源三"},
    {"actor_id": 4, "en": "Kojiro Hyuga", "ar": "بسام", "ja": "日向小次郎"},
    {"actor_id": 5, "en": "Ken Wakashimazu", "ar": "رعد", "ja": "若島津健"},
    {"actor_id": 6, "en": "Jun Misugi", "ar": "مازن", "ja": "三杉淳"},
    {"actor_id": 7, "en": "Hikaru Matsuyama", "ar": "مالك", "ja": "松山光"},
    {"actor_id": 8, "en": "Ryo Ishizaki", "ar": "عمر", "ja": "石崎了"},
    {"actor_id": 9, "en": "Shun Nitta", "ar": "حسام", "ja": "新田瞬"},
    {"actor_id": 10, "en": "Makoto Soda", "ar": "حازم", "ja": "早田誠"},
    {"actor_id": 11, "en": "Hiroshi Jito", "ar": "حيدر", "ja": "次藤洋"},
    {"actor_id": 12, "en": "Kazuo Tachibana", "ar": "منير", "ja": "立花和夫"},
    {"actor_id": 13, "en": "Masao Tachibana", "ar": "أنور", "ja": "立花政夫"},
    {"actor_id": 14, "en": "Yuzo Morisaki", "ar": "ربيع", "ja": "森崎有三"},
    {"actor_id": 15, "en": "Teppei Kisugi", "ar": "غسان", "ja": "来生哲兵"},
    {"actor_id": 16, "en": "Hajime Taki", "ar": "منصور", "ja": "滝一"},
    {"actor_id": 17, "en": "Mamoru Izawa", "ar": "عمار", "ja": "井沢守"},
    {"actor_id": 18, "en": "Shingo Takasugi", "ar": "طارق", "ja": "高杉真吾"},
    {"actor_id": 19, "en": "Carlos Santana", "ar": "كارلوس", "ja": "サンターナ"},
    {"actor_id": 20, "en": "Karl Schneider", "ar": "شنايدر", "ja": "シュナイダー"},
)


def _visible_display_columns(text: str) -> int:
    """Count visible glyphs/columns while ignoring Unicode combining marks and Cf bidi controls."""
    return sum(
        1 for ch in str(text)
        if unicodedata.category(ch) != "Cf" and not unicodedata.combining(ch)
    )


def normalize_name_bank_entry(raw: dict[str, Any]) -> dict[str, Any]:
    """Normalize a Classic actor dub name entry supporting actor_id (1..255) or type_id (1..63)."""
    _require(isinstance(raw, dict), "Name bank entry must be an object")
    if "actor_id" in raw and raw["actor_id"] not in (None, ""):
        aid_raw = raw["actor_id"]
        _require(not isinstance(aid_raw, bool), "actor_id must be an integer (1..255)")
        try:
            actor_id = int(aid_raw)
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Invalid actor_id {aid_raw!r}; expected integer 1..255") from exc
        _require(1 <= actor_id <= MAX_CLASSIC_ACTOR_ID,
                 f"actor_id {actor_id} out of range (must be 1..{MAX_CLASSIC_ACTOR_ID}; 0 is invalid for decode_player)")
    elif "type_id" in raw and raw["type_id"] not in (None, ""):
        tid_raw = raw["type_id"]
        _require(not isinstance(tid_raw, bool), "type_id must be an integer (1..63)")
        try:
            actor_id = int(tid_raw)
        except (TypeError, ValueError) as exc:
            raise ValidationError(f"Invalid type_id {tid_raw!r}; expected integer 1..{MAX_CLASSIC_TYPE_ID}") from exc
        _require(1 <= actor_id <= MAX_CLASSIC_TYPE_ID,
                 f"type_id {actor_id} out of range (must be 1..{MAX_CLASSIC_TYPE_ID}; 0 is invalid for decode_player)")
    else:
        raise ValidationError("Name bank entry must specify actor_id (1..255) or type_id (1..63)")

    nested = raw.get("display_name") if isinstance(raw.get("display_name"), dict) else raw.get("names")
    names = {}
    for lang in LANGUAGES:
        if nested is not None and lang in nested and raw.get(lang) is None:
            val = nested.get(lang, "")
        else:
            val = raw.get(lang, nested.get(lang, "") if nested else "")
        names[lang] = str("" if val is None else val).strip()
    return {
        "actor_id": actor_id,
        "en": names["en"],
        "ar": names["ar"],
        "ja": names["ja"],
        "display_name": dict(names),
    }


def default_classic_dub_name_bank() -> list[dict[str, Any]]:
    """Return a clean deep copy of starter Classic actor dub names (actor_id 1..20)."""
    return [normalize_name_bank_entry(row) for row in CLASSIC_DEFAULT_DUB_ACTORS]


def validate_name_bank_entries(entries: list[dict[str, Any]] | tuple[dict[str, Any], ...]) -> dict[str, Any]:
    """Validate EN/AR(RTL)/JA player dub name bank rows and emit length/RTL advisories."""
    _require(isinstance(entries, (list, tuple)), "Name bank entries must be a list")
    diagnostics: list[dict[str, Any]] = []
    normalized: list[dict[str, Any]] = []
    seen_ids: set[int] = set()

    for idx, raw in enumerate(entries):
        try:
            entry = normalize_name_bank_entry(raw)
        except ValidationError as exc:
            diagnostics.append({
                "severity": "error",
                "code": "invalid_actor_id",
                "actor_id": raw.get("actor_id", raw.get("type_id")) if isinstance(raw, dict) else None,
                "path": f"name_bank[{idx}]",
                "message": str(exc),
            })
            continue
        aid = entry["actor_id"]
        if aid in seen_ids:
            diagnostics.append({
                "severity": "error",
                "code": "duplicate_actor_id",
                "actor_id": aid,
                "path": f"name_bank[{idx}].actor_id",
                "message": f"Duplicate actor_id {aid} in name bank",
            })
            continue
        seen_ids.add(aid)
        normalized.append(entry)

        for lang in LANGUAGES:
            val = entry[lang]
            path = f"name_bank[actor_id={aid}].{lang}"
            if not val:
                diagnostics.append({
                    "severity": "error",
                    "code": "empty_name",
                    "actor_id": aid,
                    "path": path,
                    "message": f"Actor {aid} is missing {lang.upper()} display name",
                })
                continue
            if "\ufffd" in val:
                diagnostics.append({
                    "severity": "error",
                    "code": "replacement_char",
                    "actor_id": aid,
                    "path": path,
                    "message": f"Actor {aid} {lang.upper()} name contains U+FFFD replacement character",
                })
            if len(val) > MAX_NAME_BANK_CHARS:
                diagnostics.append({
                    "severity": "error",
                    "code": "name_too_long",
                    "actor_id": aid,
                    "path": path,
                    "message": f"Actor {aid} {lang.upper()} name exceeds {MAX_NAME_BANK_CHARS} characters",
                })
            cols = _visible_display_columns(val)
            if cols > MAX_CLASSIC_HUD_NAME_COLUMNS:
                diagnostics.append({
                    "severity": "warning",
                    "code": "classic_hud_overflow",
                    "actor_id": aid,
                    "path": path,
                    "message": (
                        f"Actor {aid} {lang.upper()} name uses {cols} display columns "
                        f"(>{MAX_CLASSIC_HUD_NAME_COLUMNS} Classic HUD limit)"
                    ),
                })
            if lang == "ar":
                has_ar = any("\u0600" <= ch <= "\u06ff" or "\u0750" <= ch <= "\u077f" or "\u08a0" <= ch <= "\u08ff"
                             for ch in val)
                if not has_ar:
                    diagnostics.append({
                        "severity": "warning",
                        "code": "arabic_script_missing",
                        "actor_id": aid,
                        "path": path,
                        "message": f"Actor {aid} Arabic slot contains no Arabic letters",
                    })

    normalized.sort(key=lambda row: row["actor_id"])
    errors = sum(1 for d in diagnostics if d["severity"] == "error")
    warnings = sum(1 for d in diagnostics if d["severity"] == "warning")
    return {
        "ok": errors == 0,
        "errors": errors,
        "warnings": warnings,
        "count": len(normalized),
        "entries": normalized,
        "diagnostics": diagnostics,
        "summary": f"Name bank: {len(normalized)} actors, {errors} error(s), {warnings} warning(s).",
    }


def extract_name_bank_from_project(project: StudioProject) -> list[dict[str, Any]]:
    """Extract Classic actor (1..255) EN/AR/JA dub names from project.characters sorted by actor_id."""
    rows: list[dict[str, Any]] = []
    for ch in project.characters.to_dict().get("characters", []):
        cid = int(ch.get("id", 0))
        if 1 <= cid <= MAX_CLASSIC_ACTOR_ID:
            names = ch.get("names", {})
            rows.append(normalize_name_bank_entry({
                "actor_id": cid,
                "en": names.get("en", ""),
                "ar": names.get("ar", ""),
                "ja": names.get("ja", ""),
            }))
    rows.sort(key=lambda row: row["actor_id"])
    return rows


def apply_name_bank_to_project(project: StudioProject,
                               entries: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                               *,
                               replace_classic_ids: bool = False,
                               strict: bool = True) -> StudioProject:
    """Sync validated Classic actor (1..255) dub names into project.characters while preserving palettes/assets."""
    report = validate_name_bank_entries(entries)
    if strict and not report["ok"]:
        first = report["diagnostics"][0]
        raise ValidationError(first["message"])

    by_actor = {row["actor_id"]: row["display_name"] for row in report["entries"]}
    existing_chars = project.characters.to_dict().get("characters", [])
    updated_chars: list[dict[str, Any]] = []
    seen_classic: set[int] = set()

    for ch in existing_chars:
        cid = int(ch.get("id", 0))
        if cid == 0 or cid > MAX_CLASSIC_ACTOR_ID:
            updated_chars.append(copy.deepcopy(ch))
            continue
        if cid in by_actor:
            copied = copy.deepcopy(ch)
            copied["names"] = dict(by_actor[cid])
            updated_chars.append(copied)
            seen_classic.add(cid)
        elif not replace_classic_ids:
            updated_chars.append(copy.deepcopy(ch))
            seen_classic.add(cid)

    for aid in sorted(by_actor):
        if aid not in seen_classic:
            profile = new_character(aid)
            profile["names"] = dict(by_actor[aid])
            updated_chars.append(profile)

    updated_chars.sort(key=lambda item: int(item["id"]))
    data = project.to_dict()
    data["characters"] = {"version": 1, "characters": updated_chars}
    rebuilt = StudioProject.from_dict(data)
    extras = getattr(project, "_mod_extras", None)
    if extras is not None:
        rebuilt._mod_extras = copy.deepcopy(extras)
    staged = getattr(project, "_staged_assets", None)
    if staged is not None:
        rebuilt._staged_assets = dict(staged)
    return rebuilt


def _resolve_name_bank_rows(source: StudioProject | list[dict[str, Any]] | tuple[dict[str, Any], ...],
                            *,
                            strict: bool = True) -> list[dict[str, Any]]:
    raw = extract_name_bank_from_project(source) if isinstance(source, StudioProject) else list(source)
    report = validate_name_bank_entries(raw)
    if strict and not report["ok"]:
        raise ValidationError(report["diagnostics"][0]["message"])
    return report["entries"]


def export_name_bank_csv(source: StudioProject | list[dict[str, Any]] | tuple[dict[str, Any], ...],
                         output_path: str | Path | None = None,
                         *,
                         create_backup: bool = True) -> str:
    """Export Classic actor dub names to UTF-8 CSV (columns: actor_id,en,ar,ja)."""
    rows = _resolve_name_bank_rows(source, strict=True)
    buf = io.StringIO()
    writer = csv.DictWriter(buf, fieldnames=["actor_id", "en", "ar", "ja"], lineterminator="\n")
    writer.writeheader()
    for row in rows:
        writer.writerow({
            "actor_id": row["actor_id"],
            "en": row["en"],
            "ar": row["ar"],
            "ja": row["ja"],
        })
    csv_text = buf.getvalue()
    if output_path is not None:
        out = Path(output_path)
        _reject_links(out)
        if create_backup and out.is_file():
            backup_studio_file(out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(csv_text, encoding="utf-8")
    return csv_text


def import_name_bank_csv(source: str | Path) -> list[dict[str, Any]]:
    """Parse and validate a Classic actor dub name bank CSV string or file path.

    Supports both exported ``actor_id,en,ar,ja`` CSVs and review template CSVs
    (``type_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes``),
    preferring ``human_arabic_dub`` when non-empty and falling back to
    ``current_arabic_default`` (or ``ar``).
    """
    if isinstance(source, Path):
        _reject_links(source)
        text = source.read_text(encoding="utf-8-sig")
    elif isinstance(source, str):
        if "\n" not in source and "\r" not in source and "," not in source and Path(source).is_file():
            p = Path(source)
            _reject_links(p)
            text = p.read_text(encoding="utf-8-sig")
        else:
            text = source.lstrip("\ufeff")
    else:
        raise ValidationError("CSV source must be a string or file Path")

    reader = csv.DictReader(io.StringIO(text))
    if not reader.fieldnames:
        raise ValidationError("Name bank CSV must include a header row")
    headers = {h.strip() for h in reader.fieldnames if h is not None}
    _require("actor_id" in headers or "type_id" in headers,
             "Name bank CSV header must include 'actor_id' (or 'type_id')")
    _require("en" in headers or "english" in headers,
             "Name bank CSV header must include 'en' (or 'english')")
    _require("ja" in headers or "japanese" in headers,
             "Name bank CSV header must include 'ja' (or 'japanese')")
    _require("ar" in headers or "human_arabic_dub" in headers or "current_arabic_default" in headers,
             "Name bank CSV header must include 'ar' or 'current_arabic_default'/'human_arabic_dub'")

    parsed: list[dict[str, Any]] = []
    for raw_row in reader:
        cleaned = {k.strip(): (v or "") for k, v in raw_row.items() if k is not None}
        if not any(val.strip() for val in cleaned.values()):
            continue
        row: dict[str, Any] = {}
        if cleaned.get("actor_id", "").strip():
            row["actor_id"] = cleaned["actor_id"].strip()
        elif cleaned.get("type_id", "").strip():
            row["type_id"] = cleaned["type_id"].strip()
        row["en"] = (cleaned.get("en") if cleaned.get("en", "").strip() else cleaned.get("english", "")).strip()
        row["ja"] = (cleaned.get("ja") if cleaned.get("ja", "").strip() else cleaned.get("japanese", "")).strip()
        human_dub = cleaned.get("human_arabic_dub", "").strip()
        ar_col = cleaned.get("ar", "").strip()
        ar_default = cleaned.get("current_arabic_default", "").strip()
        row["ar"] = human_dub or ar_col or ar_default
        parsed.append(row)
    report = validate_name_bank_entries(parsed)
    if not report["ok"]:
        raise ValidationError(report["diagnostics"][0]["message"])
    return report["entries"]


def export_name_bank_json(source: StudioProject | list[dict[str, Any]] | tuple[dict[str, Any], ...],
                          output_path: str | Path | None = None) -> dict[str, Any]:
    """Export Classic actor dub names in roster_override-compatible JSON structure."""
    rows = _resolve_name_bank_rows(source, strict=True)
    payload = {
        "version": 1,
        "players": [
            {
                "actor_id": row["actor_id"],
                "display_name": dict(row["display_name"]),
                "base_guts": 100,
            }
            for row in rows
        ],
    }
    if output_path is not None:
        out = Path(output_path)
        _reject_links(out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return payload


def import_name_bank_json(source: str | Path | dict[str, Any] | list[dict[str, Any]]) -> list[dict[str, Any]]:
    """Load and validate a Classic actor dub name bank JSON dict/list/string/file."""
    if isinstance(source, Path):
        _reject_links(source)
        data = json.loads(source.read_text(encoding="utf-8"))
    elif isinstance(source, str):
        stripped = source.lstrip()
        if not stripped.startswith(("{", "[")) and Path(source).is_file():
            p = Path(source)
            _reject_links(p)
            data = json.loads(p.read_text(encoding="utf-8"))
        else:
            data = json.loads(source)
    else:
        data = source

    if isinstance(data, dict):
        if "players" in data:
            raw_entries = data["players"]
        elif "entries" in data:
            raw_entries = data["entries"]
        elif "name_overrides" in data:
            raw_entries = data["name_overrides"]
        else:
            raise ValidationError("Name bank JSON object must contain 'players' or 'entries'")
    elif isinstance(data, list):
        raw_entries = data
    else:
        raise ValidationError("Name bank JSON must be an object or array")

    report = validate_name_bank_entries(raw_entries)
    if not report["ok"]:
        raise ValidationError(report["diagnostics"][0]["message"])
    return report["entries"]


ARABIC_MOVES_UI_REVIEW_COLUMNS: tuple[str, ...] = (
    "id",
    "category",
    "english",
    "japanese",
    "current_arabic_draft",
    "human_approved_arabic_dub",
    "notes",
)

_MOVES_UI_CSV_COLUMN_ALIASES: dict[str, str] = {
    "id": "id",
    "key": "id",
    "category": "category",
    "kind": "category",
    "english": "english",
    "english_text": "english",
    "en": "english",
    "japanese": "japanese",
    "japanese_text": "japanese",
    "ja": "japanese",
    "current_arabic_draft": "current_arabic_draft",
    "ar": "current_arabic_draft",
    "human_approved_arabic_dub": "human_approved_arabic_dub",
    "approved_arabic_dub": "human_approved_arabic_dub",
    "notes": "notes",
    "reviewer_notes": "notes",
}

CLASSIC_REVIEW_MOVE_SPECS: dict[str, dict[str, Any]] = {
    "move_drive_shot": {
        "move_id": 101,
        "category": "shot",
        "stamina_cost": 200,
        "base_power": 180,
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 1,
    },
    "move_twin_shot": {
        "move_id": 102,
        "category": "shot",
        "stamina_cost": 240,
        "base_power": 210,
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 1,
    },
    "move_golden_combi": {
        "move_id": 103,
        "category": "one_two",
        "stamina_cost": 160,
        "base_power": 140,
        "ball_height_mask": ["ground"],
        "required_actor_id": 1,
    },
    "move_tiger_shot": {
        "move_id": 104,
        "category": "shot",
        "stamina_cost": 220,
        "base_power": 195,
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 4,
    },
    "move_sggk_catch": {
        "move_id": 105,
        "category": "keeper_catch",
        "stamina_cost": 180,
        "base_power": 190,
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 3,
    },
    "move_face_block": {
        "move_id": 106,
        "category": "block",
        "stamina_cost": 120,
        "base_power": 150,
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 8,
    },
}

CLASSIC_MOVE_CATEGORY_ENVELOPES: dict[str, dict[str, Any]] = {
    "shot": {"label": "Shot", "baseline_power": 180, "baseline_guts": 200, "min_power": 90, "max_power": 280, "min_guts": 100, "max_guts": 360},
    "pass": {"label": "Pass", "baseline_power": 140, "baseline_guts": 150, "min_power": 70, "max_power": 230, "min_guts": 80, "max_guts": 280},
    "one_two": {"label": "Pass / One-Two", "baseline_power": 140, "baseline_guts": 160, "min_power": 70, "max_power": 230, "min_guts": 80, "max_guts": 280},
    "dribble": {"label": "Dribble", "baseline_power": 145, "baseline_guts": 140, "min_power": 75, "max_power": 240, "min_guts": 70, "max_guts": 260},
    "keeper_catch": {"label": "Catch", "baseline_power": 190, "baseline_guts": 180, "min_power": 100, "max_power": 290, "min_guts": 90, "max_guts": 340},
    "block": {"label": "Block", "baseline_power": 150, "baseline_guts": 120, "min_power": 80, "max_power": 250, "min_guts": 60, "max_guts": 260},
    "tackle": {"label": "Tackle", "baseline_power": 145, "baseline_guts": 120, "min_power": 75, "max_power": 240, "min_guts": 60, "max_guts": 260},
    "intercept": {"label": "Intercept", "baseline_power": 140, "baseline_guts": 115, "min_power": 75, "max_power": 240, "min_guts": 60, "max_guts": 250},
}


def _lookup_special_move_baseline(move_ref: int | str, category: str | None = None) -> tuple[str, int, dict[str, Any]]:
    """Resolve baseline power/guts spec by CLASSIC_REVIEW_MOVE_SPECS key, move_id, or category."""
    if isinstance(move_ref, str):
        raw = move_ref.strip()
        if raw in CLASSIC_REVIEW_MOVE_SPECS:
            spec = CLASSIC_REVIEW_MOVE_SPECS[raw]
            return raw, int(spec["move_id"]), dict(spec)
        if raw.isdecimal():
            move_ref = int(raw)
    if isinstance(move_ref, int) and not isinstance(move_ref, bool):
        for key, spec in CLASSIC_REVIEW_MOVE_SPECS.items():
            if int(spec["move_id"]) == move_ref:
                return key, int(move_ref), dict(spec)
        cat_key = (category or "shot").strip().lower()
        env = CLASSIC_MOVE_CATEGORY_ENVELOPES.get(cat_key, CLASSIC_MOVE_CATEGORY_ENVELOPES["shot"])
        return f"custom_move_{move_ref}", int(move_ref), {
            "move_id": int(move_ref),
            "category": cat_key if cat_key in CLASSIC_MOVE_CATEGORY_ENVELOPES else "shot",
            "stamina_cost": env["baseline_guts"],
            "base_power": env["baseline_power"],
            "ball_height_mask": ["ground", "low", "high"],
            "required_actor_id": 1,
        }
    cat_key = (category or "shot").strip().lower()
    env = CLASSIC_MOVE_CATEGORY_ENVELOPES.get(cat_key, CLASSIC_MOVE_CATEGORY_ENVELOPES["shot"])
    return str(move_ref), 199, {
        "move_id": 199,
        "category": cat_key if cat_key in CLASSIC_MOVE_CATEGORY_ENVELOPES else "shot",
        "stamina_cost": env["baseline_guts"],
        "base_power": env["baseline_power"],
        "ball_height_mask": ["ground", "low", "high"],
        "required_actor_id": 1,
    }


def evaluate_special_move_balance(move_ref: int | str,
                                  custom_power: int,
                                  custom_guts: int,
                                  *,
                                  category: str | None = None,
                                  move_name: dict[str, str] | str | None = None) -> dict[str, Any]:
    """Compare custom special-move power/guts vs Classic baseline and emit delta % & balance envelope warnings."""
    power = _integer(custom_power, 1, 999, "base_power")
    guts = _integer(custom_guts, 1, 999, "stamina_cost")
    key, mid, baseline = _lookup_special_move_baseline(move_ref, category=category)
    cat = str((category or baseline.get("category") or "shot")).strip().lower()
    env = CLASSIC_MOVE_CATEGORY_ENVELOPES.get(cat, CLASSIC_MOVE_CATEGORY_ENVELOPES["shot"])
    base_power = int(baseline["base_power"])
    base_guts = int(baseline["stamina_cost"])

    power_delta_pct = round(100.0 * (power - base_power) / max(1, base_power), 1)
    guts_delta_pct = round(100.0 * (guts - base_guts) / max(1, base_guts), 1)
    efficiency_ratio = round(power / max(1, guts), 3)

    warnings: list[str] = []
    if abs(power_delta_pct) > 25.0:
        warnings.append(f"Power delta {power_delta_pct:+.1f}% exceeds Classic +/-25% balance envelope ({base_power})")
    if abs(guts_delta_pct) > 25.0:
        warnings.append(f"Guts cost delta {guts_delta_pct:+.1f}% exceeds Classic +/-25% balance envelope ({base_guts})")
    if power < env["min_power"] or power > env["max_power"]:
        warnings.append(f"Power {power} outside {env['label']} envelope [{env['min_power']}..{env['max_power']}]")
    if guts < env["min_guts"] or guts > env["max_guts"]:
        warnings.append(f"Guts cost {guts} outside {env['label']} envelope [{env['min_guts']}..{env['max_guts']}]")
    if efficiency_ratio > 1.8:
        warnings.append(f"Power/Guts ratio {efficiency_ratio:.2f} (> 1.80) may make move overly cheap")

    within_envelope = len(warnings) == 0
    badge = "BALANCED" if within_envelope else "OUTSIDE_CLASSIC_ENVELOPE"
    return {
        "key": key,
        "move_id": mid,
        "category": cat,
        "category_label": env["label"],
        "move_name": copy.deepcopy(move_name) if isinstance(move_name, dict) else (str(move_name) if move_name else key),
        "baseline_power": base_power,
        "baseline_guts": base_guts,
        "custom_power": power,
        "custom_guts": guts,
        "power_delta_pct": power_delta_pct,
        "guts_delta_pct": guts_delta_pct,
        "efficiency_ratio": efficiency_ratio,
        "within_classic_envelope": within_envelope,
        "warning_badge": badge,
        "warnings": warnings,
        "ball_height_mask": list(baseline.get("ball_height_mask", ["ground", "low", "high"])),
        "required_actor_id": int(baseline.get("required_actor_id", 1)),
    }


def save_special_move_balance_to_roster_override(pack_or_roster_path: str | os.PathLike,
                                                 move_tunings: list[dict[str, Any]] | tuple[dict[str, Any], ...] | dict[str | int, dict[str, Any]],
                                                 *,
                                                 project: StudioProject | None = None,
                                                 create_backup: bool = True) -> dict[str, Any]:
    """Persist tuned special-move power/guts curves into `roster_override.json` with `.studio_backups/` backup."""
    target = Path(pack_or_roster_path)
    _reject_links(target)
    roster_path = target / "roster_override.json" if (target.is_dir() or target.suffix.lower() != ".json") else target
    _reject_links(roster_path)
    roster_path.parent.mkdir(parents=True, exist_ok=True)

    items = list(move_tunings.values()) if isinstance(move_tunings, dict) else list(move_tunings)
    _require(len(items) > 0, "At least one special move tuning entry is required")

    evaluations: list[dict[str, Any]] = []
    for raw in items:
        _require(isinstance(raw, dict), "Move tuning entry must be an object")
        mref = raw.get("key") or raw.get("move_id")
        _require(mref is not None, "Move tuning entry requires move_id or key")
        ev = evaluate_special_move_balance(
            mref,
            int(raw.get("base_power", raw.get("custom_power", 180))),
            int(raw.get("stamina_cost", raw.get("custom_guts", 200))),
            category=raw.get("category"),
            move_name=raw.get("move_name"),
        )
        if "ball_height_mask" in raw and isinstance(raw["ball_height_mask"], list):
            ev["ball_height_mask"] = [str(x) for x in raw["ball_height_mask"]]
        if "required_actor_id" in raw and raw["required_actor_id"] is not None:
            ev["required_actor_id"] = _integer(int(raw["required_actor_id"]), 1, 255, "required_actor_id")
        evaluations.append(ev)

    backup_path = backup_studio_file(roster_path) if (create_backup and roster_path.is_file()) else None
    if roster_path.is_file():
        try:
            doc = json.loads(roster_path.read_text(encoding="utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError, OSError) as exc:
            raise ValidationError(f"Invalid roster_override.json {roster_path}: {exc}") from exc
        _require(isinstance(doc, dict), "roster_override.json must be a JSON object")
    else:
        doc = build_classic_roster_override(project or StudioProject.new()) or {
            "schema_version": 1,
            "mod_id": "studio_roster",
            "version": "1.0.0",
            "title": {"en": "Studio Roster", "ar": "قائمة الاستوديو", "ja": "スタジオロスター"},
            "author": "Creator Studio",
            "target_mode": "classic_override",
        }

    moves_by_id: dict[int, dict[str, Any]] = {
        int(m["move_id"]): dict(m)
        for m in (doc.get("special_moves") or [])
        if isinstance(m, dict) and "move_id" in m
    }
    review_defaults_by_id = {}
    rev_path = default_arabic_moves_review_csv_path()
    if rev_path.is_file():
        try:
            for r in load_arabic_moves_and_ui_review_csv(rev_path):
                if r["id"] in CLASSIC_REVIEW_MOVE_SPECS:
                    review_defaults_by_id[int(CLASSIC_REVIEW_MOVE_SPECS[r["id"]]["move_id"])] = r
        except ValidationError:
            pass

    for ev in evaluations:
        mid = ev["move_id"]
        existing = moves_by_id.get(mid, {})
        if isinstance(ev["move_name"], dict) and all(str(ev["move_name"].get(l, "")).strip() for l in LANGUAGES):
            mname = copy.deepcopy(ev["move_name"])
        elif isinstance(existing.get("move_name"), dict) and all(str(existing["move_name"].get(l, "")).strip() for l in LANGUAGES):
            mname = copy.deepcopy(existing["move_name"])
        elif mid in review_defaults_by_id:
            rr = review_defaults_by_id[mid]
            mname = {
                "en": rr["english"],
                "ar": rr["human_approved_arabic_dub"] or rr["current_arabic_draft"],
                "ja": rr["japanese"],
            }
        else:
            mname = {"en": f"Special Move {mid}", "ar": f"مهارة خاصة {mid}", "ja": f"必殺技{mid}"}
        moves_by_id[mid] = {
            "move_id": mid,
            "category": ev["category"],
            "move_name": mname,
            "stamina_cost": ev["custom_guts"],
            "base_power": ev["custom_power"],
            "ball_height_mask": ev["ball_height_mask"],
            "required_actor_id": ev["required_actor_id"],
        }

    doc["special_moves"] = [moves_by_id[k] for k in sorted(moves_by_id)]
    tmp = roster_path.parent / f".{roster_path.name}.tmp.{os.getpid()}"
    _reject_links(tmp)
    try:
        tmp.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        tmp.replace(roster_path)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "ok": True,
        "roster_path": str(roster_path),
        "backup_path": str(backup_path) if backup_path is not None else None,
        "evaluations": evaluations,
        "outside_envelope_count": sum(1 for e in evaluations if not e["within_classic_envelope"]),
        "document": doc,
    }


def default_arabic_dub_template_csv_path(repo_root: str | Path | None = None) -> Path:
    """Return the default repo path for `examples/classic_mod_kit/arabic_dub_template.csv`."""
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    return root / "examples" / "classic_mod_kit" / "arabic_dub_template.csv"


def default_arabic_moves_review_csv_path(repo_root: str | Path | None = None) -> Path:
    """Return the default repo path for `examples/classic_mod_kit/arabic_moves_and_ui_review.csv`."""
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    return root / "examples" / "classic_mod_kit" / "arabic_moves_and_ui_review.csv"


_ARABIC_SCRIPT_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF\uFB50-\uFDFF\uFE70-\uFEFF]")
_JAPANESE_SCRIPT_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF\uFF00-\uFFEF]")
_TECHNICAL_REVIEW_TOKENS = frozenset({"4:3", "16:9", "1x", "2x", "4x"})


def _read_review_csv_raw(path: Path, expected_cols: tuple[str, ...], source_label: str,
                         diagnostics: list[dict[str, Any]]) -> list[dict[str, str]] | None:
    """Read a UTF-8-BOM CSV safely into raw row dicts, appending schema/corruption diagnostics on failure."""
    try:
        _reject_links(path)
    except ValidationError as exc:
        diagnostics.append({"severity": "error", "code": "unsafe_csv_path", "source": source_label, "message": str(exc)})
        return None
    if not path.is_file():
        diagnostics.append({"severity": "error", "code": "missing_csv", "source": source_label,
                            "message": f"Missing review CSV: {path}"})
        return None
    raw = path.read_bytes()
    if not raw.startswith(b"\xef\xbb\xbf"):
        diagnostics.append({"severity": "error", "code": "missing_utf8_bom", "source": source_label,
                            "message": f"{path.name} is missing UTF-8 BOM (EF BB BF)"})
    try:
        text = raw.decode("utf-8-sig", errors="strict")
    except UnicodeDecodeError as exc:
        diagnostics.append({"severity": "error", "code": "invalid_utf8", "source": source_label,
                            "message": f"{path.name}: invalid UTF-8 encoding ({exc})"})
        return None
    if "\ufffd" in text or "\x00" in text:
        diagnostics.append({"severity": "error", "code": "corrupted_bytes", "source": source_label,
                            "message": f"{path.name}: contains replacement or NUL bytes"})
        return None
    reader = csv.DictReader(io.StringIO(text))
    if not reader.fieldnames:
        diagnostics.append({"severity": "error", "code": "missing_header", "source": source_label,
                            "message": f"{path.name}: missing CSV header row"})
        return None
    headers = [h.strip() for h in reader.fieldnames if h is not None]
    missing = [col for col in expected_cols if col not in headers]
    if missing:
        diagnostics.append({"severity": "error", "code": "missing_columns", "source": source_label,
                            "message": f"{path.name}: missing columns {', '.join(missing)}"})
        return None
    rows: list[dict[str, str]] = []
    for raw_row in reader:
        if None in raw_row:
            diagnostics.append({"severity": "error", "code": "extra_columns", "source": source_label,
                                "message": f"{path.name}: row has extra unmapped columns"})
            return None
        cleaned = {k.strip(): (v or "") for k, v in raw_row.items() if k is not None}
        if any(val.strip() for val in cleaned.values()):
            rows.append(cleaned)
    if not rows:
        diagnostics.append({"severity": "error", "code": "empty_csv", "source": source_label,
                            "message": f"{path.name}: CSV contains zero data rows"})
        return None
    return rows


def analyze_arabic_dub_readiness(*,
                                 dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                 review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                 dub_template_path: str | Path | None = None,
                                 review_csv_path: str | Path | None = None,
                                 custom_name_bank: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                 repo_root: str | Path | None = None,
                                 require_files: bool = False) -> dict[str, Any]:
    """Compute Arabic dub & mod-kit readiness counts and flag corruption/duplicates without blocking Japanese defaults."""
    diagnostics: list[dict[str, Any]] = []
    dub_cols = ("type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes")

    eff_dub_rows = list(dub_template_rows) if dub_template_rows is not None else None
    if eff_dub_rows is None:
        dpath = Path(dub_template_path) if dub_template_path is not None else default_arabic_dub_template_csv_path(repo_root)
        if dub_template_path is not None or require_files or dpath.is_file():
            eff_dub_rows = _read_review_csv_raw(dpath, dub_cols, "arabic_dub_template.csv", diagnostics)

    eff_review_rows = list(review_rows) if review_rows is not None else None
    if eff_review_rows is None:
        rpath = Path(review_csv_path) if review_csv_path is not None else default_arabic_moves_review_csv_path(repo_root)
        if review_csv_path is not None or require_files or rpath.is_file():
            eff_review_rows = _read_review_csv_raw(
                rpath, ARABIC_MOVES_UI_REVIEW_COLUMNS, "arabic_moves_and_ui_review.csv", diagnostics
            )

    actors_stats = {"total": 0, "approved_custom": 0, "japanese_default": 0, "pending_review": 0}
    if eff_dub_rows is not None:
        seen_type_ids: set[int] = set()
        seen_custom_ar: dict[str, int] = {}
        for idx, raw in enumerate(eff_dub_rows, start=1):
            if not isinstance(raw, dict):
                diagnostics.append({"severity": "error", "code": "invalid_row", "source": "arabic_dub_template.csv",
                                    "message": f"Actor row {idx} is not an object"})
                continue
            actors_stats["total"] += 1
            tid_raw = str(raw.get("type_id", raw.get("actor_id", ""))).strip()
            try:
                tid = int(tid_raw)
                if not (1 <= tid <= MAX_CLASSIC_ACTOR_ID):
                    raise ValueError("range")
            except ValueError:
                diagnostics.append({"severity": "error", "code": "invalid_type_id", "source": "arabic_dub_template.csv",
                                    "message": f"Actor row {idx} has invalid type_id {tid_raw!r}"})
                continue
            if tid in seen_type_ids:
                diagnostics.append({"severity": "error", "code": "duplicate_id", "source": "arabic_dub_template.csv",
                                    "message": f"Duplicate actor type_id {tid}"})
            seen_type_ids.add(tid)
            en_val = str(raw.get("english", raw.get("en", ""))).strip()
            ja_val = str(raw.get("japanese", raw.get("ja", ""))).strip()
            ar_default = str(raw.get("current_arabic_default", raw.get("ar", ""))).strip()
            if not en_val or not ja_val or not ar_default:
                diagnostics.append({"severity": "error", "code": "empty_required_field", "source": "arabic_dub_template.csv",
                                    "message": f"Actor type_id {tid} is missing english/japanese/current_arabic_default"})
            elif not _ARABIC_SCRIPT_RE.search(ar_default):
                diagnostics.append({"severity": "error", "code": "malformed_arabic_default", "source": "arabic_dub_template.csv",
                                    "message": f"Actor type_id {tid} current_arabic_default lacks Arabic script"})
            human_dub = str(raw.get("human_arabic_dub", "")).strip()
            if human_dub:
                actors_stats["approved_custom"] += 1
                if not _ARABIC_SCRIPT_RE.search(human_dub):
                    diagnostics.append({"severity": "error", "code": "malformed_arabic_override", "source": "arabic_dub_template.csv",
                                        "message": f"Actor type_id {tid} human_arabic_dub {human_dub!r} lacks Arabic script"})
                else:
                    if _visible_display_columns(human_dub) > MAX_CLASSIC_HUD_NAME_COLUMNS:
                        diagnostics.append({"severity": "warning", "code": "hud_width_overflow", "source": "arabic_dub_template.csv",
                                            "message": f"Actor type_id {tid} Arabic dub exceeds {MAX_CLASSIC_HUD_NAME_COLUMNS} HUD columns"})
                    folded = human_dub.casefold()
                    if folded in seen_custom_ar:
                        diagnostics.append({"severity": "warning", "code": "duplicate_override_name", "source": "arabic_dub_template.csv",
                                            "message": f"Actor type_id {tid} duplicates custom Arabic dub used by type_id {seen_custom_ar[folded]}"})
                    else:
                        seen_custom_ar[folded] = tid
            else:
                actors_stats["japanese_default"] += 1

    moves_stats = {"total": 0, "approved_custom": 0, "japanese_default": 0, "pending_review": 0}
    if eff_review_rows is not None:
        seen_ids: set[str] = set()
        seen_category_ar: dict[tuple[str, str], str] = {}
        for idx, raw in enumerate(eff_review_rows, start=1):
            if not isinstance(raw, dict):
                diagnostics.append({"severity": "error", "code": "invalid_row", "source": "arabic_moves_and_ui_review.csv",
                                    "message": f"Review row {idx} is not an object"})
                continue
            moves_stats["total"] += 1
            rid = str(raw.get("id", "")).strip()
            cat = str(raw.get("category", "")).strip()
            en_val = str(raw.get("english", "")).strip()
            ja_val = str(raw.get("japanese", "")).strip()
            ar_draft = str(raw.get("current_arabic_draft", "")).strip()
            if not rid:
                diagnostics.append({"severity": "error", "code": "empty_id", "source": "arabic_moves_and_ui_review.csv",
                                    "message": f"Review row {idx} has empty 'id'"})
                continue
            if rid in seen_ids:
                diagnostics.append({"severity": "error", "code": "duplicate_id", "source": "arabic_moves_and_ui_review.csv",
                                    "message": f"Duplicate review row id {rid!r}"})
            seen_ids.add(rid)
            if not cat or not en_val or not ja_val or not ar_draft:
                diagnostics.append({"severity": "error", "code": "empty_required_field", "source": "arabic_moves_and_ui_review.csv",
                                    "message": f"Review row {rid!r} is missing category/english/japanese/current_arabic_draft"})
            elif en_val not in _TECHNICAL_REVIEW_TOKENS and not _ARABIC_SCRIPT_RE.search(ar_draft):
                diagnostics.append({"severity": "error", "code": "malformed_arabic_draft", "source": "arabic_moves_and_ui_review.csv",
                                    "message": f"Review row {rid!r} current_arabic_draft lacks Arabic script"})
            approved = str(raw.get("human_approved_arabic_dub", "")).strip()
            if approved:
                moves_stats["approved_custom"] += 1
                if en_val not in _TECHNICAL_REVIEW_TOKENS and not _ARABIC_SCRIPT_RE.search(approved):
                    diagnostics.append({"severity": "error", "code": "malformed_arabic_override", "source": "arabic_moves_and_ui_review.csv",
                                        "message": f"Review row {rid!r} human_approved_arabic_dub {approved!r} lacks Arabic script"})
                else:
                    ckey = (cat.casefold(), approved.casefold())
                    if ckey in seen_category_ar:
                        diagnostics.append({"severity": "warning", "code": "duplicate_override_phrase", "source": "arabic_moves_and_ui_review.csv",
                                            "message": f"Review row {rid!r} duplicates custom Arabic phrase used by {seen_category_ar[ckey]!r}"})
                    else:
                        seen_category_ar[ckey] = rid
            else:
                moves_stats["pending_review"] += 1

    if custom_name_bank is not None:
        nb_report = validate_name_bank_entries(custom_name_bank)
        for d in nb_report.get("diagnostics", []):
            diagnostics.append({
                "severity": d["severity"],
                "code": d["code"],
                "source": "custom_name_bank",
                "message": d["message"],
            })

    totals = {
        "total": actors_stats["total"] + moves_stats["total"],
        "approved_custom": actors_stats["approved_custom"] + moves_stats["approved_custom"],
        "japanese_default": actors_stats["japanese_default"] + moves_stats["japanese_default"],
        "pending_review": actors_stats["pending_review"] + moves_stats["pending_review"],
    }
    error_count = sum(1 for d in diagnostics if d["severity"] == "error")
    warning_count = sum(1 for d in diagnostics if d["severity"] == "warning")
    ok = error_count == 0
    status_word = "READY" if ok else "BLOCKED"
    summary = (
        f"Arabic Dub Readiness [{status_word}]: "
        f"{totals['approved_custom']} approved_custom · "
        f"{totals['japanese_default']} japanese_default · "
        f"{totals['pending_review']} pending_review "
        f"(total {totals['total']}, {error_count} error(s), {warning_count} warning(s))."
    )
    lines = [summary]
    for d in diagnostics[:20]:
        lines.append(f"[{d['severity'].upper()}] {d['source']} ({d['code']}): {d['message']}")
    return {
        "ok": ok,
        "ready_for_export": ok,
        "error_count": error_count,
        "warning_count": warning_count,
        "actors": actors_stats,
        "moves_and_ui": moves_stats,
        "totals": totals,
        "diagnostics": diagnostics,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def analyze_trilingual_completeness(project: StudioProject | None = None,
                                    *,
                                    mod_dir: str | Path | None = None,
                                    dub_template_path: str | Path | None = None,
                                    review_csv_path: str | Path | None = None,
                                    dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                    review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                    triggers_doc: dict[str, Any] | None = None,
                                    team_lineup: dict[str, Any] | None = None,
                                    stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None) -> dict[str, Any]:
    """Compute per-category EN/AR/JA completeness counts & percentages plus clickable gap targets."""
    pack_dir = Path(mod_dir) if mod_dir is not None else None
    if pack_dir is not None:
        _reject_links(pack_dir)

    categories_meta = (
        ("story_scenes", "Story Scenes & Choices", "Scene Builder"),
        ("moves_ui_csv", "Special Moves & UI Review CSV", "Arabic Dub Review"),
        ("actor_dub_csv", "Actor Dub Names CSV", "Character Asset Manager"),
        ("triggers_events", "Triggers / Events", "Mod Pack Exporter"),
    )
    stats: dict[str, dict[str, Any]] = {
        cid: {
            "id": cid,
            "name": label,
            "tab_target": tab_target,
            "total": 0,
            "counts": {lang: 0 for lang in LANGUAGES},
            "missing_count": 0,
        }
        for cid, label, tab_target in categories_meta
    }
    gaps: list[dict[str, Any]] = []

    def record_trilingual_slot(cat_id: str,
                               tab_target: str,
                               item_id: str,
                               sub_id: str,
                               label: str,
                               mapping: Any):
        st = stats[cat_id]
        st["total"] += 1
        obj = mapping if isinstance(mapping, dict) else {}
        for lang in LANGUAGES:
            val = str(obj.get(lang, "")).strip()
            if val:
                st["counts"][lang] += 1
            else:
                st["missing_count"] += 1
                gaps.append({
                    "category": st["name"],
                    "category_id": cat_id,
                    "tab_target": tab_target,
                    "item_id": item_id,
                    "sub_id": sub_id,
                    "lang": lang,
                    "label": f"{label} [{lang.upper()}]",
                    "reason": "missing_text",
                })

    # 1. Story Scenes & Choices
    known_scene_ids: set[str] = set()
    scene_trilingual_ok: dict[str, dict[str, bool]] = {}
    if project is not None and project.scenes:
        for scene in project.scenes:
            sd = scene.to_dict()
            sid = str(sd.get("id") or "preview_scene")
            known_scene_ids.add(sid)
            ok_map = {lang: True for lang in LANGUAGES}
            for cidx, cue in enumerate(sd.get("dialogue_cues", [])):
                cue_id = str(cue.get("id") or f"cue_{cidx}")
                for field_key in ("speaker", "text"):
                    record_trilingual_slot("story_scenes", "Scene Builder", sid, cue_id, f"Scene {sid} · {cue_id}.{field_key}", cue.get(field_key))
                    blk = cue.get(field_key) or {}
                    for lang in LANGUAGES:
                        if not str(blk.get(lang, "")).strip():
                            ok_map[lang] = False
                for ch_idx, choice in enumerate(cue.get("choices", [])):
                    ch_id = str(choice.get("id") or f"choice_{ch_idx}")
                    record_trilingual_slot("story_scenes", "Scene Builder", sid, ch_id, f"Scene {sid} · choice '{ch_id}'", choice.get("label"))
                    blk = choice.get("label") or {}
                    for lang in LANGUAGES:
                        if not str(blk.get(lang, "")).strip():
                            ok_map[lang] = False
            scene_trilingual_ok[sid] = ok_map
    elif pack_dir is not None and (pack_dir / "story_pack.json").is_file():
        sp_path = pack_dir / "story_pack.json"
        _reject_links(sp_path)
        sp_doc = json.loads(sp_path.read_text(encoding="utf-8"))
        for raw_scene in sp_doc.get("scenes", []):
            sid = str(raw_scene.get("scene_id") or "")
            known_scene_ids.add(sid)
            ok_map = {lang: True for lang in LANGUAGES}
            for lidx, line in enumerate(raw_scene.get("lines", [])):
                for field_key in ("speaker", "body"):
                    if isinstance(line.get(field_key), dict):
                        record_trilingual_slot("story_scenes", "Scene Builder", sid, f"line_{lidx}", f"Scene {sid} · line {lidx}.{field_key}", line[field_key])
                        for lang in LANGUAGES:
                            if not str(line[field_key].get(lang, "")).strip():
                                ok_map[lang] = False
                for ch_idx, choice in enumerate(line.get("choices", [])):
                    ch_id = str(choice.get("choice_id") or f"choice_{ch_idx}")
                    if isinstance(choice.get("label"), dict):
                        record_trilingual_slot("story_scenes", "Scene Builder", sid, ch_id, f"Scene {sid} · choice '{ch_id}'", choice["label"])
                        for lang in LANGUAGES:
                            if not str(choice["label"].get(lang, "")).strip():
                                ok_map[lang] = False
            scene_trilingual_ok[sid] = ok_map

    # 2. Special Moves & UI Review CSV
    eff_review_rows = list(review_rows) if review_rows is not None else None
    if eff_review_rows is None:
        rpath = (
            Path(review_csv_path) if review_csv_path is not None
            else (pack_dir / "arabic_moves_and_ui_review.csv"
                  if pack_dir is not None and (pack_dir / "arabic_moves_and_ui_review.csv").is_file()
                  else default_arabic_moves_review_csv_path())
        )
        if rpath.is_file():
            diag_sink: list[dict[str, Any]] = []
            eff_review_rows = _read_review_csv_raw(rpath, ARABIC_MOVES_UI_REVIEW_COLUMNS, rpath.name, diag_sink)
    if eff_review_rows:
        st = stats["moves_ui_csv"]
        for idx, row in enumerate(eff_review_rows, start=1):
            rid = str(row.get("id") or f"row_{idx}").strip()
            cat = str(row.get("category") or "ui").strip()
            en_val = str(row.get("english", "")).strip()
            ja_val = str(row.get("japanese", "")).strip()
            ar_val = str(row.get("human_approved_arabic_dub", "")).strip()
            st["total"] += 1
            for lang, present, reason in (
                ("en", bool(en_val), "missing_text"),
                ("ar", bool(ar_val), "unapproved_arabic_dub"),
                ("ja", bool(ja_val), "missing_text"),
            ):
                if present:
                    st["counts"][lang] += 1
                else:
                    st["missing_count"] += 1
                    gaps.append({
                        "category": st["name"],
                        "category_id": "moves_ui_csv",
                        "tab_target": "Arabic Dub Review",
                        "item_id": rid,
                        "sub_id": cat,
                        "lang": lang,
                        "label": f"{rid} ({cat}): {en_val or ja_val or rid}",
                        "reason": reason,
                    })

    # 3. Actor Dub Names CSV + Studio Character Profiles
    eff_dub_rows = list(dub_template_rows) if dub_template_rows is not None else None
    if eff_dub_rows is None:
        dpath = (
            Path(dub_template_path) if dub_template_path is not None
            else (pack_dir / "arabic_dub_template.csv"
                  if pack_dir is not None and (pack_dir / "arabic_dub_template.csv").is_file()
                  else default_arabic_dub_template_csv_path())
        )
        if dpath.is_file():
            dub_cols = ("type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes")
            diag_sink = []
            eff_dub_rows = _read_review_csv_raw(dpath, dub_cols, dpath.name, diag_sink)
    if eff_dub_rows:
        st = stats["actor_dub_csv"]
        for idx, row in enumerate(eff_dub_rows, start=1):
            tid = str(row.get("type_id", row.get("actor_id", idx))).strip()
            en_val = str(row.get("english", row.get("en", ""))).strip()
            ja_val = str(row.get("japanese", row.get("ja", ""))).strip()
            ar_val = str(row.get("human_arabic_dub", "")).strip()
            st["total"] += 1
            for lang, present, reason in (
                ("en", bool(en_val), "missing_text"),
                ("ar", bool(ar_val), "unapproved_arabic_dub"),
                ("ja", bool(ja_val), "missing_text"),
            ):
                if present:
                    st["counts"][lang] += 1
                else:
                    st["missing_count"] += 1
                    gaps.append({
                        "category": st["name"],
                        "category_id": "actor_dub_csv",
                        "tab_target": "Character Asset Manager",
                        "item_id": tid,
                        "sub_id": "dub_csv",
                        "lang": lang,
                        "label": f"Actor #{tid} ({en_val or ja_val})",
                        "reason": reason,
                    })
    if project is not None:
        for ch in project.characters.to_dict().get("characters", []):
            cid = str(ch.get("id", ""))
            record_trilingual_slot("actor_dub_csv", "Character Asset Manager", cid, "character_profile", f"Character #{cid} names", ch.get("names"))

    # 4. Triggers / Events + Manifest / Team Metadata
    if project is not None:
        mdata = project.manifest.to_dict()
        record_trilingual_slot("triggers_events", "Mod Pack Exporter", "manifest.title", "manifest", "Mod title", mdata.get("title"))
        record_trilingual_slot("triggers_events", "Mod Pack Exporter", "manifest.description", "manifest", "Mod description", mdata.get("description"))
    elif pack_dir is not None and (pack_dir / "manifest.json").is_file():
        mpath = pack_dir / "manifest.json"
        _reject_links(mpath)
        mdata = json.loads(mpath.read_text(encoding="utf-8"))
        record_trilingual_slot("triggers_events", "Mod Pack Exporter", "manifest.title", "manifest", "Mod title", mdata.get("title"))
        record_trilingual_slot("triggers_events", "Mod Pack Exporter", "manifest.description", "manifest", "Mod description", mdata.get("description"))

    if team_lineup is not None and isinstance(team_lineup, dict):
        record_trilingual_slot(
            "triggers_events", "Team Lineup & Tactics",
            f"team:{team_lineup.get('team_id', 1)}", "team_name",
            "Team Lineup name", team_lineup.get("team_name"),
        )

    eff_triggers = triggers_doc
    if eff_triggers is None and pack_dir is not None and (pack_dir / "triggers.json").is_file():
        tpath = pack_dir / "triggers.json"
        _reject_links(tpath)
        eff_triggers = json.loads(tpath.read_text(encoding="utf-8"))
    if isinstance(eff_triggers, dict):
        st = stats["triggers_events"]
        for ridx, rule in enumerate(eff_triggers.get("rules", [])):
            if not isinstance(rule, dict):
                continue
            rule_id = str(rule.get("rule_id") or f"rule_{ridx}")
            had_inline = False
            for text_key in ("title", "label", "banner_text", "message"):
                if isinstance(rule.get(text_key), dict):
                    had_inline = True
                    record_trilingual_slot(
                        "triggers_events", "Team Lineup & Tactics",
                        rule_id, text_key, f"Trigger {rule_id}.{text_key}", rule[text_key],
                    )
            if not had_inline:
                for act in rule.get("then", []):
                    if isinstance(act, dict) and act.get("kind") == "play_cutscene":
                        target_sid = str(act.get("scene_id") or "").strip()
                        st["total"] += 1
                        if target_sid and (not known_scene_ids or target_sid in known_scene_ids):
                            ok_map = scene_trilingual_ok.get(target_sid, {lang: True for lang in LANGUAGES})
                            for lang in LANGUAGES:
                                if ok_map.get(lang, True):
                                    st["counts"][lang] += 1
                                else:
                                    st["missing_count"] += 1
                                    gaps.append({
                                        "category": st["name"],
                                        "category_id": "triggers_events",
                                        "tab_target": "Scene Builder",
                                        "item_id": target_sid,
                                        "sub_id": rule_id,
                                        "lang": lang,
                                        "label": f"Trigger '{rule_id}' -> Scene '{target_sid}' [{lang.upper()}]",
                                        "reason": "missing_text",
                                    })
                        else:
                            st["missing_count"] += 3
                            for lang in LANGUAGES:
                                gaps.append({
                                    "category": st["name"],
                                    "category_id": "triggers_events",
                                    "tab_target": "Team Lineup & Tactics",
                                    "item_id": rule_id,
                                    "sub_id": target_sid,
                                    "lang": lang,
                                    "label": f"Trigger '{rule_id}' references missing scene '{target_sid}'",
                                    "reason": "missing_cutscene_target",
                                })

    for st_idx, st_ov in enumerate(stage_overrides or ()):
        if isinstance(st_ov, dict) and isinstance(st_ov.get("banner_text"), dict):
            record_trilingual_slot(
                "triggers_events", "Team Lineup & Tactics",
                f"stage:{st_ov.get('stage_id', st_idx)}", "banner_text",
                f"Stage {st_ov.get('stage_id', st_idx)} banner", st_ov["banner_text"],
            )

    categories_out: list[dict[str, Any]] = []
    tot_items = 0
    tot_counts = {lang: 0 for lang in LANGUAGES}
    for cid, _, _ in categories_meta:
        st = stats[cid]
        total = st["total"]
        percents = {
            lang: (round(100.0 * st["counts"][lang] / total, 1) if total > 0 else 100.0)
            for lang in LANGUAGES
        }
        categories_out.append({
            **st,
            "percents": percents,
        })
        tot_items += total
        for lang in LANGUAGES:
            tot_counts[lang] += st["counts"][lang]

    tot_percents = {
        lang: (round(100.0 * tot_counts[lang] / tot_items, 1) if tot_items > 0 else 100.0)
        for lang in LANGUAGES
    }
    summary = (
        f"Trilingual Completeness: {tot_items} item(s) · "
        f"EN {tot_percents['en']}% · AR {tot_percents['ar']}% · JA {tot_percents['ja']}% · "
        f"{len(gaps)} gap(s)."
    )
    return {
        "categories": categories_out,
        "totals": {
            "total": tot_items,
            "counts": tot_counts,
            "percents": tot_percents,
            "gap_count": len(gaps),
        },
        "gaps": gaps,
        "summary": summary,
    }


def normalize_arabic_moves_review_rows(rows: list[dict[str, Any]] | tuple[dict[str, Any], ...]) -> list[dict[str, str]]:
    """Validate and normalize Arabic moves/UI review rows without inventing missing Arabic dubs."""
    _require(isinstance(rows, (list, tuple)) and len(rows) > 0, "Review CSV must contain at least one row")
    seen_ids: set[str] = set()
    normalized: list[dict[str, str]] = []
    for idx, raw in enumerate(rows, start=1):
        _require(isinstance(raw, dict), f"Review row {idx} must be an object")
        row: dict[str, str] = {col: "" for col in ARABIC_MOVES_UI_REVIEW_COLUMNS}
        for key, value in raw.items():
            if key is None:
                continue
            mapped = _MOVES_UI_CSV_COLUMN_ALIASES.get(str(key).strip().lower())
            if mapped:
                text = "" if value is None else str(value).strip()
                if not row[mapped]:
                    row[mapped] = text
        rid = _string(row["id"], f"row[{idx}].id", 128, False).strip()
        _require(bool(rid), f"Review row {idx} is missing non-empty 'id'")
        _require(rid not in seen_ids, f"Duplicate review row id {rid!r}")
        seen_ids.add(rid)
        row["id"] = rid
        for req_col in ("category", "english", "japanese", "current_arabic_draft"):
            val = _string(row[req_col], f"{rid}.{req_col}", 1024, True).strip()
            _require(bool(val), f"Review row {rid!r} is missing required column {req_col!r}")
            row[req_col] = val
        row["human_approved_arabic_dub"] = _string(
            row["human_approved_arabic_dub"], f"{rid}.human_approved_arabic_dub", 1024, True
        ).strip()
        row["notes"] = _string(row["notes"], f"{rid}.notes", 2048, True).strip()
        normalized.append(row)
    return normalized


def load_arabic_moves_and_ui_review_csv(source: str | Path) -> list[dict[str, str]]:
    """Load `arabic_moves_and_ui_review.csv` strictly (UTF-8/UTF-8-BOM) preserving empty approval cells."""
    path = Path(source)
    _reject_links(path)
    _require(path.is_file(), f"Arabic review CSV does not exist: {path}")
    raw = path.read_bytes()
    try:
        text = raw.decode("utf-8-sig", errors="strict")
    except UnicodeDecodeError as exc:
        raise ValidationError(f"Review CSV is not valid UTF-8: {exc}") from exc
    _require("\ufffd" not in text and "\x00" not in text, "Review CSV contains invalid replacement or NUL bytes")
    reader = csv.DictReader(io.StringIO(text))
    _require(bool(reader.fieldnames), "Review CSV is missing header row")
    mapped_headers = {_MOVES_UI_CSV_COLUMN_ALIASES.get(h.strip().lower(), h.strip()) for h in reader.fieldnames if h}
    required = ("id", "category", "english", "japanese", "current_arabic_draft")
    missing = [col for col in required if col not in mapped_headers]
    _require(not missing, f"Review CSV header missing required column(s): {', '.join(missing)}")

    raw_rows: list[dict[str, str]] = []
    for raw_row in reader:
        if None in raw_row:
            raise ValidationError("Review CSV row contains extra unmapped columns")
        cleaned = {k.strip(): (v or "") for k, v in raw_row.items() if k is not None}
        if not any(val.strip() for val in cleaned.values()):
            continue
        raw_rows.append(cleaned)
    return normalize_arabic_moves_review_rows(raw_rows)


def save_arabic_moves_and_ui_review_csv(rows: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                        destination: str | Path,
                                        *,
                                        create_backup: bool = True) -> Path:
    """Save `arabic_moves_and_ui_review.csv` as UTF-8-BOM with canonical columns and empty unapproved cells."""
    normalized = normalize_arabic_moves_review_rows(rows)
    dest = Path(destination)
    _reject_links(dest)
    if create_backup and dest.is_file():
        backup_studio_file(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    buf = io.StringIO()
    writer = csv.DictWriter(buf, fieldnames=list(ARABIC_MOVES_UI_REVIEW_COLUMNS), lineterminator="\n")
    writer.writeheader()
    for row in normalized:
        writer.writerow({col: row[col] for col in ARABIC_MOVES_UI_REVIEW_COLUMNS})
    payload = buf.getvalue().encode("utf-8-sig")
    tmp = dest.with_name(f".{dest.name}.tmp.{os.getpid()}")
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(dest)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)
    return dest


def apply_approved_arabic_dub_to_story_pack(story_pack: dict[str, Any],
                                            review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...]) -> tuple[dict[str, Any], int]:
    """Apply ONLY non-empty `human_approved_arabic_dub` entries to `story_pack.json`, leaving empty rows untouched."""
    out = copy.deepcopy(story_pack)
    normalized = normalize_arabic_moves_review_rows(review_rows) if review_rows else []
    approved = [r for r in normalized if r["human_approved_arabic_dub"]]
    if not approved:
        return out, 0

    by_english = {r["english"].casefold(): r["human_approved_arabic_dub"] for r in approved}
    for scene in out.get("scenes", []):
        for line in scene.get("lines", []):
            for block_key in ("speaker", "body"):
                block = line.get(block_key)
                if isinstance(block, dict):
                    en_val = str(block.get("en", "")).strip().casefold()
                    if en_val in by_english:
                        block["ar"] = by_english[en_val]
            for choice in line.get("choices", []):
                lbl = choice.get("label")
                if isinstance(lbl, dict):
                    en_val = str(lbl.get("en", "")).strip().casefold()
                    if en_val in by_english:
                        lbl["ar"] = by_english[en_val]

    override_lines = [
        {
            "speaker": {
                "en": f"{r['category']} ({r['id']})",
                "ar": f"{r['category']} ({r['id']})",
                "ja": f"{r['category']} ({r['id']})",
            },
            "body": {
                "en": r["english"],
                "ar": r["human_approved_arabic_dub"],
                "ja": r["japanese"],
            },
        }
        for r in approved
    ]
    scenes = list(out.get("scenes", []))
    scenes = [s for s in scenes if s.get("scene_id") != "arabic_dub_review_overrides"]
    scenes.append({
        "scene_id": "arabic_dub_review_overrides",
        "background_key": "pitch_kickoff",
        "provenance": "custom_script",
        "skippable": True,
        "lines": override_lines,
    })
    out["scenes"] = scenes
    if not out.get("entry_scene_id") and scenes:
        out["entry_scene_id"] = scenes[0]["scene_id"]
    out["approved_arabic_overrides"] = {
        r["id"]: {
            "category": r["category"],
            "en": r["english"],
            "ar": r["human_approved_arabic_dub"],
            "ja": r["japanese"],
        }
        for r in approved
    }
    return out, len(approved)


def apply_approved_arabic_dub_to_roster_override(roster_override: dict[str, Any] | None,
                                                 *,
                                                 review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] = (),
                                                 dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] = ()) -> tuple[dict[str, Any] | None, int]:
    """Apply ONLY non-empty approved Arabic move/actor dubs into `roster_override.json`."""
    normalized_reviews = normalize_arabic_moves_review_rows(review_rows) if review_rows else []
    approved_moves = [
        r for r in normalized_reviews
        if r["human_approved_arabic_dub"] and r["id"] in CLASSIC_REVIEW_MOVE_SPECS
    ]
    approved_players = []
    for raw in dub_template_rows or ():
        if not isinstance(raw, dict):
            continue
        ar_dub = str(raw.get("human_arabic_dub", "")).strip()
        if not ar_dub:
            continue
        tid_raw = raw.get("type_id", raw.get("actor_id", ""))
        tid = int(tid_raw)
        approved_players.append({
            "actor_id": tid,
            "en": str(raw.get("english", raw.get("en", ""))).strip(),
            "ar": ar_dub,
            "ja": str(raw.get("japanese", raw.get("ja", ""))).strip(),
        })

    if not approved_moves and not approved_players:
        return copy.deepcopy(roster_override), 0

    out = copy.deepcopy(roster_override) if roster_override is not None else {
        "schema_version": 1,
        "mod_id": "creator_classic_roster",
        "version": "1.0.0",
        "title": {
            "en": "Approved Arabic Dub Overrides",
            "ar": "تعديلات الدبلجة العربية المعتمدة",
            "ja": "アラビア語吹替承認上書き",
        },
        "author": "Creator Studio",
        "target_mode": "classic_override",
        "players": [],
    }

    applied = 0
    if approved_players:
        players_by_id = {int(p["actor_id"]): p for p in out.get("players", []) if isinstance(p, dict) and "actor_id" in p}
        for p in approved_players:
            existing = players_by_id.get(p["actor_id"])
            if existing is None:
                players_by_id[p["actor_id"]] = {
                    "actor_id": p["actor_id"],
                    "display_name": {"en": p["en"], "ar": p["ar"], "ja": p["ja"]},
                    "base_guts": 100,
                }
            else:
                dn = dict(existing.get("display_name", {}))
                dn["ar"] = p["ar"]
                if p["en"] and not dn.get("en"):
                    dn["en"] = p["en"]
                if p["ja"] and not dn.get("ja"):
                    dn["ja"] = p["ja"]
                existing["display_name"] = dn
            applied += 1
        out["players"] = [players_by_id[k] for k in sorted(players_by_id)]

    if approved_moves:
        moves_by_id = {int(m["move_id"]): m for m in out.get("special_moves", []) if isinstance(m, dict) and "move_id" in m}
        for row in approved_moves:
            spec = CLASSIC_REVIEW_MOVE_SPECS[row["id"]]
            mid = int(spec["move_id"])
            moves_by_id[mid] = {
                "move_id": mid,
                "category": spec["category"],
                "move_name": {
                    "en": row["english"],
                    "ar": row["human_approved_arabic_dub"],
                    "ja": row["japanese"],
                },
                "stamina_cost": spec["stamina_cost"],
                "base_power": spec["base_power"],
                "ball_height_mask": list(spec["ball_height_mask"]),
                "required_actor_id": spec["required_actor_id"],
            }
            applied += 1
        out["special_moves"] = [moves_by_id[k] for k in sorted(moves_by_id)]

    return out, applied


def export_approved_arabic_dub_overrides(review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                         mod_pack_dir: str | Path,
                                         *,
                                         dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] = (),
                                         create_backup: bool = True) -> dict[str, Any]:
    """Export non-empty approved Arabic overrides into `story_pack.json` and `roster_override.json` of a mod pack."""
    pack_dir = Path(mod_pack_dir)
    _reject_links(pack_dir)
    _require(pack_dir.is_dir(), f"Mod pack directory does not exist: {pack_dir}")
    normalized = normalize_arabic_moves_review_rows(review_rows) if review_rows else []
    approved_count = sum(1 for r in normalized if r["human_approved_arabic_dub"])
    untouched_count = len(normalized) - approved_count

    manifest_path = pack_dir / "manifest.json"
    story_path = pack_dir / "story_pack.json"
    roster_path = pack_dir / "roster_override.json"

    story_applied = 0
    if story_path.is_file():
        story_doc = json.loads(story_path.read_text(encoding="utf-8"))
        updated_story, story_applied = apply_approved_arabic_dub_to_story_pack(story_doc, normalized)
        if story_applied > 0:
            if create_backup:
                backup_studio_file(story_path)
            story_path.write_text(json.dumps(updated_story, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    existing_roster = json.loads(roster_path.read_text(encoding="utf-8")) if roster_path.is_file() else None
    updated_roster, roster_applied = apply_approved_arabic_dub_to_roster_override(
        existing_roster,
        review_rows=normalized,
        dub_template_rows=dub_template_rows,
    )
    if roster_applied > 0 and updated_roster is not None:
        if create_backup and roster_path.is_file():
            backup_studio_file(roster_path)
        roster_path.write_text(json.dumps(updated_roster, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if manifest_path.is_file():
            manifest_doc = json.loads(manifest_path.read_text(encoding="utf-8"))
            layers = dict(manifest_doc.get("layers", {}))
            if not layers.get("roster"):
                layers["roster"] = "roster_override.json"
                manifest_doc["layers"] = layers
                manifest_path.write_text(json.dumps(manifest_doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    return {
        "applied_count": story_applied + roster_applied,
        "approved_review_rows": approved_count,
        "untouched_empty_rows": untouched_count,
        "story_applied": story_applied,
        "roster_applied": roster_applied,
        "story_path": str(story_path) if story_applied > 0 else None,
        "roster_path": str(roster_path) if roster_applied > 0 else None,
    }


def build_studio_audit_report_markdown(mod_dir: str | Path,
                                       *,
                                       project: StudioProject | None = None,
                                       asset_root: str | Path | None = None,
                                       dub_template_rows=None,
                                       review_rows=None) -> dict[str, Any]:
    """Aggregate validator SHA-256, dub readiness, trilingual heatmap, asset health, and story graph into Markdown."""
    pack_dir = Path(mod_dir)
    _reject_links(pack_dir)
    _require(pack_dir.is_dir(), f"Mod pack directory does not exist: {pack_dir}")

    val_report = inspect_classic_mod_pack(pack_dir)
    eff_project = project
    eff_root = Path(asset_root) if asset_root is not None else pack_dir
    if eff_project is None:
        if (pack_dir / "creator_project.json").is_file():
            try:
                eff_project = load_project(pack_dir / "creator_project.json")
            except ValidationError:
                eff_project = None
        if eff_project is None and (pack_dir / "manifest.json").is_file():
            try:
                eff_project = import_classic_mod_bundle(pack_dir)["project"]
            except (ValidationError, OSError):
                eff_project = None

    dub_report = analyze_arabic_dub_readiness(
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
        dub_template_path=(
            pack_dir / "arabic_dub_template.csv"
            if dub_template_rows is None and (pack_dir / "arabic_dub_template.csv").is_file()
            else None
        ),
        review_csv_path=(
            pack_dir / "arabic_moves_and_ui_review.csv"
            if review_rows is None and (pack_dir / "arabic_moves_and_ui_review.csv").is_file()
            else None
        ),
    )
    trilingual_report = analyze_trilingual_completeness(
        eff_project,
        mod_dir=pack_dir,
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
    )
    asset_report = (
        analyze_mod_asset_health(eff_project, eff_root)
        if eff_project is not None
        else {"ok": True, "checked_images": 0, "checked_json": 0, "error_count": 0, "warning_count": 0,
              "findings": [], "summary": "Asset Health: skipped (no StudioProject metadata)."}
    )
    story_source: Any = (
        (pack_dir / "story_pack.json")
        if (pack_dir / "story_pack.json").is_file()
        else (eff_project if eff_project is not None else {"scenes": []})
    )
    story_report = analyze_story_branch_graph(story_source)

    pack_title = str(eff_project.manifest.to_dict().get("pack_id", pack_dir.name)) if eff_project is not None else pack_dir.name
    overall_valid = bool(
        val_report["valid"]
        and dub_report["ok"]
        and asset_report.get("ok", True)
        and story_report["ok"]
    )
    md: list[str] = [
        f"# Classic Mod Audit Report — `{pack_title}`",
        "",
        f"- **Generated (UTC)**: `{datetime.now(timezone.utc).strftime('%Y-%m-%d %H:%M:%SZ')}`",
        f"- **Pack Directory**: `{pack_dir}`",
        f"- **Overall Audit Status**: `{'PASS' if overall_valid else 'ISSUES_FOUND'}`",
        f"- **Pack SHA-256 (`classic_mod_validator`)**: `{val_report['sha256']}`",
        "",
        "## 1. Mod Pack Validator",
        "",
        f"- **Result**: `{'VALID' if val_report['valid'] else 'INVALID'}` ({val_report['file_count']} files checked, {len(val_report['errors'])} error(s))",
    ]
    for err in val_report["errors"][:25]:
        md.append(f"  - `[{err.get('code', 'error')}]` `{err.get('path', '.')}`: {err.get('message', '')}")

    md.extend([
        "",
        "## 2. Arabic Dub Readiness",
        "",
        f"- {dub_report['summary']}",
        f"- Actors: `{dub_report['actors']['approved_custom']}` approved custom / `{dub_report['actors']['japanese_default']}` Japanese defaults ({dub_report['actors']['total']} total)",
        f"- Moves & UI: `{dub_report['moves_and_ui']['approved_custom']}` approved custom / `{dub_report['moves_and_ui']['pending_review']}` pending ({dub_report['moves_and_ui']['total']} total)",
    ])
    for d in dub_report["diagnostics"][:20]:
        md.append(f"  - `[{d['severity'].upper()}]` `{d['source']}` ({d['code']}): {d['message']}")

    md.extend([
        "",
        "## 3. Trilingual Completeness Heatmap",
        "",
        f"- {trilingual_report['summary']}",
        "",
        "| Category | Items | EN % | AR % | JA % | Gaps |",
        "| --- | ---: | ---: | ---: | ---: | ---: |",
    ])
    for cat in trilingual_report["categories"]:
        md.append(
            f"| {cat['name']} | {cat['total']} | {cat['percents']['en']:.1f}% | "
            f"{cat['percents']['ar']:.1f}% | {cat['percents']['ja']:.1f}% | {cat['missing_count']} |"
        )
    if trilingual_report["gaps"]:
        md.append("")
        md.append("Top missing/unapproved items:")
        for g in trilingual_report["gaps"][:15]:
            md.append(f"- `[{g['lang'].upper()}]` **{g['tab_target']}** (`{g['item_id']}`): {g['label']}")

    md.extend([
        "",
        "## 4. Mod Asset & Portrait Health",
        "",
        f"- {asset_report['summary']}",
    ])
    for af in asset_report.get("findings", [])[:20]:
        md.append(f"  - `[{af['severity'].upper()}]` `{af['code']}` (`{af['path']}`): {af['message']}")

    md.extend([
        "",
        "## 5. Story Branch & Flowchart Graph",
        "",
        f"- {story_report['summary']}",
        "",
        "```text",
        story_report["ascii_flowchart"],
        "```",
    ])
    for gf in story_report["findings"][:20]:
        md.append(f"- `[{gf['severity'].upper()}]` `{gf['code']}` (`{gf['scene_id']}`): {gf['message']}")

    markdown_text = "\n".join(md) + "\n"
    return {
        "overall_valid": overall_valid,
        "sha256": val_report["sha256"],
        "markdown": markdown_text,
        "validator": val_report,
        "dub_readiness": dub_report,
        "trilingual": trilingual_report,
        "asset_health": asset_report,
        "story_graph": story_report,
    }


def export_studio_audit_report(mod_dir: str | Path,
                               out_md_path: str | Path | None = None,
                               *,
                               project: StudioProject | None = None,
                               asset_root: str | Path | None = None,
                               dub_template_rows=None,
                               review_rows=None,
                               create_backup: bool = True) -> dict[str, Any]:
    """Write a clean human-readable Markdown mod audit report with optional `.studio_backups/` snapshot."""
    pack_dir = Path(mod_dir)
    bundle = build_studio_audit_report_markdown(
        pack_dir,
        project=project,
        asset_root=asset_root,
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
    )
    dest = Path(out_md_path) if out_md_path is not None else pack_dir.with_name(f"{pack_dir.name}_AUDIT_REPORT.md")
    _reject_links(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    backup_path = backup_studio_file(dest) if (create_backup and dest.is_file()) else None
    tmp = dest.parent / f".{dest.name}.tmp.{os.getpid()}"
    _reject_links(tmp)
    try:
        tmp.write_text(bundle["markdown"], encoding="utf-8")
        tmp.replace(dest)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "ok": True,
        "report_path": str(dest),
        "backup_path": str(backup_path) if backup_path is not None else None,
        **bundle,
    }


STUDIO_BACKUP_DIR_NAME = ".studio_backups"
DEFAULT_MAX_STUDIO_BACKUPS = 20
_BACKUP_NAME_RE = re.compile(r"^(?P<stem>.+)\.(?P<stamp>\d{8}-\d{6})\.(?P<seq>\d{3})(?P<suffix>\.[^.]+)$")


def _backup_directory_for(target: Path, backup_dir: str | Path | None = None) -> Path:
    return Path(backup_dir) if backup_dir is not None else (target.parent / STUDIO_BACKUP_DIR_NAME)


def backup_studio_file(target_path: str | Path,
                       *,
                       backup_dir: str | Path | None = None,
                       max_backups: int = DEFAULT_MAX_STUDIO_BACKUPS) -> Path | None:
    """Create a rolling UTF-8/BOM-preserving timestamped snapshot in `.studio_backups/` before overwriting."""
    target = Path(target_path)
    _reject_links(target)
    if not target.is_file():
        return None
    _require(max_backups >= 1, "max_backups must be >= 1")
    bdir = _backup_directory_for(target, backup_dir)
    _reject_links(bdir)
    bdir.mkdir(parents=True, exist_ok=True)

    payload = target.read_bytes()
    stamp = datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S")
    stem = target.stem
    suffix = target.suffix
    seq = 0
    while True:
        candidate = bdir / f"{stem}.{stamp}.{seq:03d}{suffix}"
        if not candidate.exists():
            break
        seq += 1
        _require(seq < 1000, f"Too many backups in same second for {target.name}")

    _reject_links(candidate)
    tmp = bdir / f".{candidate.name}.tmp.{os.getpid()}"
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(candidate)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    # Trim oldest rolling backups matching stem + suffix beyond max_backups.
    matching = _sorted_matching_backups(target, bdir)
    for stale in matching[max_backups:]:
        stale.unlink(missing_ok=True)
    return candidate


def _sorted_matching_backups(target: Path, bdir: Path) -> list[Path]:
    if not bdir.is_dir():
        return []
    matches: list[tuple[str, str, Path]] = []
    for entry in bdir.iterdir():
        if not entry.is_file():
            continue
        m = _BACKUP_NAME_RE.fullmatch(entry.name)
        if m is None:
            continue
        if m.group("stem") == target.stem and m.group("suffix") == target.suffix:
            matches.append((m.group("stamp"), m.group("seq"), entry))
    matches.sort(key=lambda item: (item[0], item[1]), reverse=True)
    return [item[2] for item in matches]


def list_studio_backups(target_path: str | Path,
                        *,
                        backup_dir: str | Path | None = None) -> list[dict[str, Any]]:
    """List timestamped rolling backups for `target_path`, newest first."""
    target = Path(target_path)
    _reject_links(target)
    bdir = _backup_directory_for(target, backup_dir)
    _reject_links(bdir)
    out: list[dict[str, Any]] = []
    for path in _sorted_matching_backups(target, bdir):
        m = _BACKUP_NAME_RE.fullmatch(path.name)
        assert m is not None
        out.append({
            "path": str(path),
            "filename": path.name,
            "stem": target.stem,
            "suffix": target.suffix,
            "timestamp": m.group("stamp"),
            "seq": int(m.group("seq")),
            "size": path.stat().st_size,
        })
    return out


def restore_studio_backup(target_path: str | Path,
                          backup_path: str | Path | None = None,
                          *,
                          backup_dir: str | Path | None = None,
                          backup_before_restore: bool = True) -> dict[str, Any]:
    """Restore `target_path` atomically from a `.studio_backups/` snapshot (newest if omitted)."""
    target = Path(target_path)
    _reject_links(target)
    bdir = _backup_directory_for(target, backup_dir)
    _reject_links(bdir)
    if backup_path is None:
        backups = _sorted_matching_backups(target, bdir)
        _require(bool(backups), f"No backups found in {bdir} for {target.name}")
        chosen = backups[0]
    else:
        chosen = Path(backup_path)
        _reject_links(chosen)
        _require(chosen.is_file(), f"Backup file does not exist: {chosen}")
        _require(chosen.resolve().is_relative_to(bdir.resolve()), f"Backup path must reside in {bdir}")

    payload = chosen.read_bytes()
    safety_backup = backup_studio_file(target, backup_dir=bdir) if (backup_before_restore and target.is_file()) else None

    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_name(f".{target.name}.restore.tmp.{os.getpid()}")
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(target)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "restored_path": str(target),
        "from_backup": str(chosen),
        "safety_backup": str(safety_backup) if safety_backup is not None else None,
        "bytes": len(payload),
    }


def save_arabic_dub_template_csv(rows: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                 destination: str | Path,
                                 *,
                                 create_backup: bool = True) -> Path:
    """Save `arabic_dub_template.csv` as UTF-8-BOM with rolling backup protection."""
    dub_cols = ("type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes")
    _require(isinstance(rows, (list, tuple)) and len(rows) > 0, "Dub template CSV must contain at least one row")
    dest = Path(destination)
    _reject_links(dest)
    if create_backup and dest.is_file():
        backup_studio_file(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    buf = io.StringIO()
    writer = csv.DictWriter(buf, fieldnames=list(dub_cols), lineterminator="\n")
    writer.writeheader()
    for raw in rows:
        _require(isinstance(raw, dict), "Dub template row must be an object")
        writer.writerow({col: str(raw.get(col, "")).strip() for col in dub_cols})
    payload = buf.getvalue().encode("utf-8-sig")
    tmp = dest.with_name(f".{dest.name}.tmp.{os.getpid()}")
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(dest)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)
    return dest


CLASSIC_MOD_TEMPLATE_PRESETS: dict[str, dict[str, Any]] = {
    "classic_arabic_dub_kit": {
        "label": "Classic Arabic Dub Kit",
        "starter_template": "arabic_story_episode",
        "pack_id": "studio.template.arabic_dub",
        "title": {
            "en": "Classic Arabic Dub Kit",
            "ar": "حزمة الدبلجة العربية الكلاسيكية",
            "ja": "クラシックアラビア語吹替キット",
        },
        "description": {
            "en": "Ready-to-review Arabic dub template CSVs, starter story dialogue, and crisp pixel preset.",
            "ar": "قوالب مراجعة الدبلجة العربية مع حوار افتتاحي وإعداد بكسل واضح.",
            "ja": "アラビア語吹替テンプレートCSVと導入シナリオを含むスターターキット。",
        },
        "shader_preset": "crisp_pixel",
    },
    "custom_rival_campaign_kit": {
        "label": "Custom Rival Campaign Kit",
        "starter_template": "custom_rival_matchup",
        "pack_id": "studio.template.rival_campaign",
        "title": {
            "en": "Custom Rival Campaign Kit",
            "ar": "حزمة بطولة المنافس المخصصة",
            "ja": "カスタムライバル大会キット",
        },
        "description": {
            "en": "34-stage campaign override starter with custom rival tactics, rules.json, triggers, and review CSVs.",
            "ar": "قالب بطولات مخصص يتضمن خطط المنافسين والقواعد والأحداث وجداول المراجعة.",
            "ja": "対戦相手設定・ルール・イベントトリガー・レビューCSVを含む大会キット。",
        },
        "shader_preset": "ntsc_warm",
    },
    "custom_cutscene_story_kit": {
        "label": "Custom Cutscene Story Kit",
        "starter_template": "arabic_story_episode",
        "pack_id": "studio.template.cutscene_story",
        "title": {
            "en": "Custom Cutscene Story Kit",
            "ar": "حزمة مشاهد القصة والضربات الخاصة",
            "ja": "カスタム必殺技カットシーンキット",
        },
        "description": {
            "en": "Animated special-move cutscene starter (`drive_shot` & `tiger_shot`), CRT scanlines, and RTL dialogue.",
            "ar": "قالب جاهز لمشاهد الضربات الخاصة مع حوار عربي من اليمين إلى اليسار ومرشح التلفاز.",
            "ja": "必殺技カットシーン（ドライブシュート＆タイガーショット）とCRT演出キット。",
        },
        "shader_preset": "crt_scanlines",
        "special_move_scenes": ("drive_shot", "tiger_shot"),
    },
}


def _copy_or_seed_review_csvs(dest: Path) -> tuple[Path, Path]:
    """Populate UTF-8-BOM `arabic_dub_template.csv` and `arabic_moves_and_ui_review.csv` in `dest`."""
    src_dub = default_arabic_dub_template_csv_path()
    src_rev = default_arabic_moves_review_csv_path()
    out_dub = dest / "arabic_dub_template.csv"
    out_rev = dest / "arabic_moves_and_ui_review.csv"

    if src_dub.is_file():
        raw_dub = src_dub.read_bytes()
        if not raw_dub.startswith(b"\xef\xbb\xbf"):
            raw_dub = b"\xef\xbb\xbf" + raw_dub
        out_dub.write_bytes(raw_dub)
    else:
        seeded_dub = [
            {
                "type_id": str(actor["actor_id"]),
                "role_hint": "FW",
                "english": actor["en"],
                "japanese": actor["ja"],
                "current_arabic_default": actor["ar"],
                "human_arabic_dub": "",
                "notes": "Seeded template row",
            }
            for actor in CLASSIC_DEFAULT_DUB_ACTORS
        ]
        save_arabic_dub_template_csv(seeded_dub, out_dub, create_backup=False)

    if src_rev.is_file():
        raw_rev = src_rev.read_bytes()
        if not raw_rev.startswith(b"\xef\xbb\xbf"):
            raw_rev = b"\xef\xbb\xbf" + raw_rev
        out_rev.write_bytes(raw_rev)
    else:
        seeded_rev = [
            {
                "id": f"move_{mid}",
                "category": "special_move",
                "english": spec["release_text"]["en"].rstrip("!"),
                "japanese": spec["release_text"]["ja"].rstrip("！"),
                "current_arabic_draft": spec["release_text"]["ar"].rstrip("!"),
                "human_approved_arabic_dub": "",
                "notes": "Seeded template row",
            }
            for mid, spec in CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS.items()
        ]
        save_arabic_moves_and_ui_review_csv(seeded_rev, out_rev, create_backup=False)
    return out_dub, out_rev


def create_mod_kit_from_template(preset_id: str,
                                 dest_dir: str | Path,
                                 *,
                                 asset_root: str | Path | None = None) -> dict[str, Any]:
    """Create a validated Classic Mod Kit directory from a gallery preset (`CLASSIC_MOD_TEMPLATE_PRESETS`)."""
    _require(preset_id in CLASSIC_MOD_TEMPLATE_PRESETS, f"Unknown template preset: {preset_id}")
    spec = CLASSIC_MOD_TEMPLATE_PRESETS[preset_id]
    dest = Path(dest_dir)
    _reject_links(dest)
    _require(not dest.exists(), f"Template destination already exists; choose a new folder: {dest}")
    _require(dest.parent.is_dir(), f"Template parent folder does not exist: {dest.parent}")

    bundle = get_starter_template_bundle(spec["starter_template"])
    project = bundle["project"]
    manifest_data = project.manifest.to_dict()
    manifest_data["pack_id"] = spec["pack_id"]
    manifest_data["title"] = copy.deepcopy(spec["title"])
    manifest_data["description"] = copy.deepcopy(spec["description"])
    project.manifest = ModManifest.from_dict(manifest_data)

    staged = dict(getattr(project, "_staged_assets", None) or {})
    renderer_mod = _import_tool_sibling("classic_scene_renderer")
    chars_by_id = {int(c["id"]): c for c in project.characters.to_dict().get("characters", [])}

    for move_id in spec.get("special_move_scenes", ()):
        move_scene = build_special_move_preview_scene(move_id)
        move_dict = move_scene.to_dict()
        existing_ids = {s.to_dict()["id"] for s in project.scenes}
        if move_dict["id"] not in existing_ids:
            project.scenes.append(move_scene)
        aid = CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS[move_id]["actor_id"]
        profile = chars_by_id.get(aid) or {"id": aid, "names": CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS[move_id]["speaker"], "kit_palette": {}, "portraits": {}}
        for layer in move_dict.get("layers", []):
            rel = layer.get("asset_path", "")
            if not rel or rel in staged:
                continue
            if layer.get("kind") == "portrait":
                expr = "shouting" if "shouting" in rel else "determined"
                staged[rel] = renderer_mod.render_character_thumbnail_png(
                    profile, None, expression=expr, size=32, show_swatches=False, allow_pillow=False
                )
            else:
                rgba = (12, 54, 92, 255) if layer.get("kind") == "background" else (235, 245, 255, 180)
                staged[rel] = renderer_mod.ImageRGBA(16, 16, bytes(rgba) * (16 * 16)).to_png()
    if staged:
        object.__setattr__(project, "_staged_assets", staged)

    bundle["shader_preset"] = spec.get("shader_preset") or bundle.get("shader_preset")
    root = Path(asset_root) if asset_root is not None else dest.parent

    exported = export_classic_mod_pack(
        project,
        dest,
        root,
        shader_preset=bundle.get("shader_preset"),
        synth_audio_cues=bundle.get("synth_audio_cues"),
        audio_routes=bundle.get("audio_routes"),
        team_lineup=bundle.get("team_lineup"),
        rules_config=bundle.get("rules_config"),
        stage_overrides=bundle.get("stage_overrides"),
    )
    dub_csv, review_csv = _copy_or_seed_review_csvs(exported)

    validator = _import_tool_sibling("classic_mod_validator")
    validator_report = validator.validate_pack(exported)
    _require(
        validator_report["valid"],
        "Generated template kit failed validation: "
        + "; ".join(e["message"] for e in validator_report.get("errors", [])),
    )
    readiness = analyze_arabic_dub_readiness(dub_template_path=dub_csv, review_csv_path=review_csv)
    imported_bundle = import_classic_mod_bundle(exported)
    return {
        "preset_id": preset_id,
        "label": spec["label"],
        "dest_dir": str(exported),
        "dub_template_csv": str(dub_csv),
        "review_csv": str(review_csv),
        "validator_report": validator_report,
        "readiness": readiness,
        "bundle": imported_bundle,
    }


def evaluate_mod_preflight_checklist(project: StudioProject | None = None,
                                     *,
                                     mod_dir: str | Path | None = None,
                                     baseline_dir: str | Path | None = None,
                                     asset_root: str | Path | None = None,
                                     team_lineup: dict[str, Any] | None = None,
                                     rules_config: dict[str, Any] | str | None = None,
                                     stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                     dub_template_rows=None,
                                     review_rows=None) -> dict[str, Any]:
    """Run all 8 modder preflight checks (PASS/WARN/FAIL) with jump targets and optional baseline diff."""
    pack_dir = Path(mod_dir) if mod_dir is not None else None
    if pack_dir is not None:
        _reject_links(pack_dir)
    eff_root = Path(asset_root) if asset_root is not None else (pack_dir if pack_dir is not None else Path("."))

    eff_project = project
    if eff_project is None and pack_dir is not None and pack_dir.is_dir():
        if (pack_dir / "creator_project.json").is_file():
            try:
                eff_project = load_project(pack_dir / "creator_project.json")
            except ValidationError:
                eff_project = None
        if eff_project is None and (pack_dir / "manifest.json").is_file():
            try:
                eff_project = import_classic_mod_bundle(pack_dir)["project"]
            except (ValidationError, OSError):
                eff_project = None

    checks: list[dict[str, Any]] = []

    def add_check(cid: str, title: str, status: str, detail: str, tab_target: str, *, jump_item_id: str = ""):
        checks.append({
            "id": cid,
            "index": len(checks) + 1,
            "title": title,
            "status": status,
            "detail": detail,
            "tab_target": tab_target,
            "jump_item_id": jump_item_id,
        })

    # 1. Manifest & Schema
    validator_report = None
    if pack_dir is not None and pack_dir.is_dir():
        validator_report = inspect_classic_mod_pack(pack_dir)
        if validator_report["valid"]:
            add_check("manifest_schema", "1. Manifest & Schema", "PASS", validator_report["summary"], "Mod Pack Exporter")
        else:
            first_err = validator_report["errors"][0] if validator_report["errors"] else {"message": "Validation failed"}
            add_check("manifest_schema", "1. Manifest & Schema", "FAIL",
                      f"{len(validator_report['errors'])} error(s): {first_err.get('path', '.')}: {first_err.get('message', '')}",
                      "Mod Pack Exporter")
    elif eff_project is not None:
        try:
            eff_project.validate()
            safety = validate_project_files(eff_project, eff_root)
            if safety.passed:
                add_check("manifest_schema", "1. Manifest & Schema", "PASS",
                          f"Schema & paths valid ({eff_project.manifest.to_dict()['pack_id']})", "Mod Pack Exporter")
            else:
                v0 = safety.violations[0]
                add_check("manifest_schema", "1. Manifest & Schema", "FAIL",
                          f"{len(safety.violations)} path safety error(s): {v0.path}: {v0.reason}", "Mod Pack Exporter")
        except (ValidationError, OSError) as exc:
            add_check("manifest_schema", "1. Manifest & Schema", "FAIL", str(exc), "Mod Pack Exporter")
    else:
        add_check("manifest_schema", "1. Manifest & Schema", "WARN", "No project or mod directory provided", "Mod Pack Exporter")

    # 2. UTF-8-BOM Arabic CSV Integrity & 3. Dub Readiness
    dub_path = (
        pack_dir / "arabic_dub_template.csv"
        if pack_dir is not None and (pack_dir / "arabic_dub_template.csv").is_file()
        else None
    )
    rev_path = (
        pack_dir / "arabic_moves_and_ui_review.csv"
        if pack_dir is not None and (pack_dir / "arabic_moves_and_ui_review.csv").is_file()
        else None
    )
    dub_report = analyze_arabic_dub_readiness(
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
        dub_template_path=dub_path if dub_template_rows is None else None,
        review_csv_path=rev_path if review_rows is None else None,
        require_files=(pack_dir is not None and (dub_path is not None or rev_path is not None)),
    )
    csv_errors = [d for d in dub_report["diagnostics"] if d["severity"] == "error"]
    if csv_errors:
        add_check("arabic_csv_integrity", "2. UTF-8-BOM Arabic CSV Integrity", "FAIL",
                  f"{len(csv_errors)} CSV error(s): {csv_errors[0]['source']}: {csv_errors[0]['message']}",
                  "Arabic Dub Review")
    else:
        add_check("arabic_csv_integrity", "2. UTF-8-BOM Arabic CSV Integrity", "PASS",
                  f"UTF-8-BOM headers & rows clean ({dub_report['totals']['total']} row(s))",
                  "Arabic Dub Review")

    if csv_errors:
        add_check("dub_readiness", "3. Dub Readiness & Approved Overrides", "FAIL",
                  dub_report["summary"], "Arabic Dub Review")
    elif dub_report["totals"]["approved_custom"] == 0 or dub_report["warning_count"] > 0:
        add_check("dub_readiness", "3. Dub Readiness & Approved Overrides", "WARN",
                  dub_report["summary"], "Arabic Dub Review")
    else:
        add_check("dub_readiness", "3. Dub Readiness & Approved Overrides", "PASS",
                  dub_report["summary"], "Arabic Dub Review")

    # 4. Trilingual EN/AR/JA Completeness
    trilingual = analyze_trilingual_completeness(
        eff_project,
        mod_dir=pack_dir,
        dub_template_path=dub_path if dub_template_rows is None else None,
        review_csv_path=rev_path if review_rows is None else None,
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
        team_lineup=team_lineup,
        stage_overrides=stage_overrides,
    )
    if trilingual["totals"]["gap_count"] == 0:
        add_check("trilingual_completeness", "4. Trilingual EN/AR/JA Completeness", "PASS",
                  trilingual["summary"], "Mod Pack Exporter")
    else:
        first_gap = trilingual["gaps"][0]
        all_zero_lang = any(
            trilingual["totals"]["total"] > 0 and trilingual["totals"]["percents"][l] == 0.0
            for l in LANGUAGES
        )
        add_check("trilingual_completeness", "4. Trilingual EN/AR/JA Completeness",
                  "FAIL" if all_zero_lang else "WARN",
                  trilingual["summary"],
                  first_gap["tab_target"],
                  jump_item_id=first_gap["item_id"])

    # 5. Portrait / Sprite Asset Health
    asset_health = None
    if eff_project is not None:
        asset_health = analyze_mod_asset_health(eff_project, eff_root)
        if asset_health["error_count"] > 0:
            f0 = next(f for f in asset_health["findings"] if f["severity"] == "error")
            add_check("asset_health", "5. Portrait/Sprite Asset Health", "FAIL",
                      asset_health["summary"] + f" ({f0['code']}: {f0['message']})",
                      f0.get("tab_hint", "Character Asset Manager"))
        elif sum(1 for f in asset_health["findings"] if f["severity"] == "warning") > 0:
            add_check("asset_health", "5. Portrait/Sprite Asset Health", "WARN",
                      asset_health["summary"], "Character Asset Manager")
        else:
            add_check("asset_health", "5. Portrait/Sprite Asset Health", "PASS",
                      asset_health["summary"], "Character Asset Manager")
    else:
        add_check("asset_health", "5. Portrait/Sprite Asset Health", "PASS",
                  "No custom portrait/sprite asset project attached", "Character Asset Manager")

    # 6. Audio Pack WAV Integrity
    audio_validation = None
    has_audio_pack = (
        pack_dir is not None
        and ((pack_dir / "audio_pack" / "audio_manifest.json").is_file() or (pack_dir / "audio_manifest.json").is_file())
    )
    if has_audio_pack and pack_dir is not None:
        audio_validation = validate_audio_pack_files(pack_dir)
        if audio_validation["valid"]:
            add_check("audio_pack", "6. Audio Pack WAV Integrity", "PASS",
                      f"Verified {audio_validation['track_count']} PCM WAV track(s) in '{audio_validation['pack_name']}'",
                      "Audio Pack")
        else:
            e0 = audio_validation["errors"][0]
            add_check("audio_pack", "6. Audio Pack WAV Integrity", "FAIL",
                      f"{len(audio_validation['errors'])} audio error(s): {e0['path']}: {e0['message']}",
                      "Audio Pack")
    else:
        add_check("audio_pack", "6. Audio Pack WAV Integrity", "PASS",
                  "Using Classic built-in mixer defaults (no audio_pack/ overrides)", "Audio Pack")

    # 7. Starting-XI Lineup Uniqueness & GK Check
    lineup_errors: list[str] = []
    if team_lineup is not None:
        try:
            validated_lu = validate_team_lineup(team_lineup)
            if len(set(validated_lu["starting_actor_ids"])) != 11 or validated_lu["starting_actor_ids"][0] <= 0:
                lineup_errors.append("Starting XI must have 11 unique actor IDs with GK in slot 0")
        except ValidationError as exc:
            lineup_errors.append(str(exc))
    roster_file = (pack_dir / "roster_override.json") if (pack_dir is not None and (pack_dir / "roster_override.json").is_file()) else (
        (eff_root / "roster_override.json") if (eff_root / "roster_override.json").is_file() else None
    )
    if roster_file is not None:
        try:
            _reject_links(roster_file)
            rdoc = json.loads(roster_file.read_text(encoding="utf-8"))
            for t_idx, raw_team in enumerate(rdoc.get("teams") or []):
                try:
                    validate_team_lineup(raw_team)
                except ValidationError as exc:
                    lineup_errors.append(f"roster_override.json teams[{t_idx}]: {exc}")
        except (ValidationError, UnicodeDecodeError, json.JSONDecodeError, OSError) as exc:
            lineup_errors.append(f"Invalid roster_override.json: {exc}")
    if lineup_errors:
        add_check("lineup_gk", "7. Starting-XI Lineup Uniqueness & GK Check", "FAIL",
                  "; ".join(lineup_errors), "Team Lineup & Tactics")
    else:
        add_check("lineup_gk", "7. Starting-XI Lineup Uniqueness & GK Check", "PASS",
                  "Lineup 11-player uniqueness & GK slot valid", "Team Lineup & Tactics")

    # 8. Story Branch Reachability
    story_source: Any = (
        (pack_dir / "story_pack.json")
        if pack_dir is not None and (pack_dir / "story_pack.json").is_file()
        else (eff_project if eff_project is not None else {"scenes": []})
    )
    story_graph = analyze_story_branch_graph(story_source)
    if story_graph["errors"] > 0:
        first_sf = next(f for f in story_graph["findings"] if f["severity"] == "error")
        add_check("story_graph", "8. Story Branch Reachability", "FAIL",
                  story_graph["summary"], "Scene Builder", jump_item_id=first_sf.get("scene_id", ""))
    elif story_graph["warnings"] > 0:
        first_sf = story_graph["findings"][0]
        add_check("story_graph", "8. Story Branch Reachability", "WARN",
                  story_graph["summary"], "Scene Builder", jump_item_id=first_sf.get("scene_id", ""))
    else:
        add_check("story_graph", "8. Story Branch Reachability", "PASS",
                  story_graph["summary"], "Scene Builder", jump_item_id=story_graph.get("entry_scene_id", ""))

    baseline_diff = None
    if baseline_dir is not None and pack_dir is not None and pack_dir.is_dir():
        baseline_diff = summarize_mod_changes_vs_baseline(pack_dir, baseline_dir)

    pass_count = sum(1 for c in checks if c["status"] == "PASS")
    warn_count = sum(1 for c in checks if c["status"] == "WARN")
    fail_count = sum(1 for c in checks if c["status"] == "FAIL")
    overall_status = "FAIL" if fail_count > 0 else ("WARN" if warn_count > 0 else "PASS")
    summary = (
        f"Modder Preflight [{overall_status}]: {pass_count}/8 PASS, {warn_count} WARN, {fail_count} FAIL."
    )
    return {
        "ok": fail_count == 0,
        "ready": fail_count == 0,
        "overall_status": overall_status,
        "pass_count": pass_count,
        "warn_count": warn_count,
        "fail_count": fail_count,
        "checks": checks,
        "summary": summary,
        "validator_report": validator_report,
        "dub_readiness": dub_report,
        "trilingual": trilingual,
        "asset_health": asset_health,
        "audio_validation": audio_validation,
        "story_graph": story_graph,
        "baseline_diff": baseline_diff,
    }


def clone_starter_kit_workspace(dest_dir: str | Path,
                                *,
                                project_name: str | None = None,
                                preset_id: str = "classic_arabic_dub_kit",
                                repo_root: str | Path | None = None) -> dict[str, Any]:
    """Clone a starter mod kit into a new isolated workspace directory without mutating `examples/classic_mod_kit`."""
    dest = Path(dest_dir)
    _reject_links(dest)
    _require(not dest.exists(), f"Workspace folder already exists; choose a fresh folder: {dest}")
    _require(dest.parent.is_dir(), f"Workspace parent directory does not exist: {dest.parent}")

    root_repo = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    eff_preset = (preset_id or "classic_arabic_dub_kit").strip()
    if eff_preset in ("classic_mod_kit", "examples_starter_kit", "examples"):
        src_kit = root_repo / "examples" / "classic_mod_kit"
        _reject_links(src_kit)
        _require(src_kit.is_dir(), f"Starter kit folder not found: {src_kit}")
        dest.mkdir(parents=True, exist_ok=True)
        for item in sorted(src_kit.rglob("*")):
            if _is_shareable_excluded(item.relative_to(src_kit).parts):
                continue
            rel = item.relative_to(src_kit)
            out_path = dest / rel
            if item.is_dir():
                out_path.mkdir(parents=True, exist_ok=True)
            elif item.is_file():
                _reject_links(item)
                out_path.parent.mkdir(parents=True, exist_ok=True)
                out_path.write_bytes(item.read_bytes())
        result_meta: dict[str, Any] = {
            "preset_id": eff_preset,
            "label": "Classic Starter Kit (examples/classic_mod_kit)",
            "dest_dir": str(dest),
            "dub_template_csv": str(dest / "arabic_dub_template.csv"),
            "review_csv": str(dest / "arabic_moves_and_ui_review.csv"),
        }
    else:
        created = create_mod_kit_from_template(eff_preset, dest)
        result_meta = {
            "preset_id": created["preset_id"],
            "label": created["label"],
            "dest_dir": created["dest_dir"],
            "dub_template_csv": created["dub_template_csv"],
            "review_csv": created["review_csv"],
        }

    clean_name = str(project_name or "").strip()
    if clean_name:
        slug = re.sub(r"[^a-z0-9]+", "_", clean_name.lower()).strip("_") or "workspace"
        new_pack_id = f"studio.workspace.{slug}"[:60]
        for fname in ("manifest.json", "mod_manifest.json", "creator_project.json"):
            fpath = dest / fname
            if fpath.is_file():
                doc = json.loads(fpath.read_text(encoding="utf-8"))
                target_manifest = doc.get("manifest") if fname == "creator_project.json" else doc
                if isinstance(target_manifest, dict):
                    target_manifest["pack_id"] = new_pack_id
                    if isinstance(target_manifest.get("title"), dict):
                        target_manifest["title"]["en"] = clean_name
                fpath.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    validator = _import_tool_sibling("classic_mod_validator")
    validator_report = validator.validate_pack(dest)
    _require(
        validator_report["valid"],
        "Cloned starter workspace failed validation: "
        + "; ".join(e.get("message", "") for e in validator_report.get("errors", [])),
    )
    bundle = import_classic_mod_bundle(dest)
    preflight = evaluate_mod_preflight_checklist(bundle["project"], mod_dir=dest, asset_root=dest)
    return {
        "ok": True,
        "project_name": clean_name or bundle["project"].manifest.to_dict()["title"]["en"],
        "pack_id": bundle["project"].manifest.to_dict()["pack_id"],
        "validator_report": validator_report,
        "preflight": preflight,
        "readiness": preflight["dub_readiness"],
        "bundle": bundle,
        **result_meta,
    }


_SHARE_EXCLUDED_DIR_NAMES = frozenset({".studio_backups", "__pycache__", ".git", ".venv"})
_SHARE_EXCLUDED_FILE_NAMES = frozenset({"thumbs.db", ".ds_store", "desktop.ini"})


def _is_shareable_excluded(rel_parts: tuple[str, ...]) -> bool:
    for part in rel_parts[:-1]:
        if part in _SHARE_EXCLUDED_DIR_NAMES:
            return True
    name = rel_parts[-1]
    lower = name.lower()
    if lower in _SHARE_EXCLUDED_FILE_NAMES:
        return True
    if name.startswith(".") or ".tmp." in lower or lower.endswith((".tmp", ".bak", ".orig", ".pyc")):
        return True
    return False


def _collect_pack_hashes(root_dir: Path) -> tuple[dict[str, dict[str, Any]], list[str]]:
    """Hash clean mod-pack files (excluding `.studio_backups/` and temporary junk)."""
    _reject_links(root_dir)
    _require(root_dir.is_dir(), f"Mod directory does not exist: {root_dir}")
    hashes: dict[str, dict[str, Any]] = {}
    excluded: list[str] = []
    for path in sorted(root_dir.rglob("*"), key=lambda p: p.as_posix()):
        _reject_links(path)
        if not path.is_file():
            continue
        rel_parts = path.relative_to(root_dir).parts
        rel = path.relative_to(root_dir).as_posix()
        if _is_shareable_excluded(rel_parts):
            excluded.append(rel)
            continue
        data = path.read_bytes()
        hashes[rel] = {
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        }
    return hashes, sorted(excluded)


def _read_roster_maps(pack_dir: Path) -> tuple[dict[int, dict[str, Any]], dict[int, dict[str, Any]]]:
    roster_path = pack_dir / "roster_override.json"
    if not roster_path.is_file():
        return {}, {}
    doc = json.loads(roster_path.read_text(encoding="utf-8"))
    players = {
        int(p["actor_id"]): p
        for p in doc.get("players", [])
        if isinstance(p, dict) and "actor_id" in p
    }
    moves = {
        int(m["move_id"]): m
        for m in doc.get("special_moves", [])
        if isinstance(m, dict) and "move_id" in m
    }
    return players, moves


def _read_dub_overrides_map(pack_dir: Path) -> tuple[dict[int, str], dict[str, str]]:
    actor_dubs: dict[int, str] = {}
    dub_csv = pack_dir / "arabic_dub_template.csv"
    if dub_csv.is_file():
        text = dub_csv.read_bytes().decode("utf-8-sig", errors="replace")
        for row in csv.DictReader(io.StringIO(text)):
            cleaned = {k.strip(): (v or "").strip() for k, v in row.items() if k is not None}
            tid_raw = cleaned.get("type_id", "")
            ar_dub = cleaned.get("human_arabic_dub", "")
            if tid_raw.isdigit() and ar_dub:
                actor_dubs[int(tid_raw)] = ar_dub
    move_dubs: dict[str, str] = {}
    rev_csv = pack_dir / "arabic_moves_and_ui_review.csv"
    if rev_csv.is_file():
        try:
            for row in load_arabic_moves_and_ui_review_csv(rev_csv):
                if row["human_approved_arabic_dub"]:
                    move_dubs[row["id"]] = row["human_approved_arabic_dub"]
        except ValidationError:
            pass
    story_path = pack_dir / "story_pack.json"
    if story_path.is_file():
        try:
            story_doc = json.loads(story_path.read_text(encoding="utf-8"))
            for key, entry in (story_doc.get("approved_arabic_overrides") or {}).items():
                if isinstance(entry, dict) and entry.get("ar"):
                    move_dubs.setdefault(str(key), str(entry["ar"]))
        except (OSError, ValueError):
            pass
    return actor_dubs, move_dubs


def summarize_mod_changes_vs_baseline(mod_dir: str | Path,
                                      baseline_dir: str | Path | None = None,
                                      *,
                                      custom_project: StudioProject | dict[str, Any] | None = None) -> dict[str, Any]:
    """Summarize file diffs, character stat deltas, approved Arabic overrides, and readiness vs baseline."""
    mod_root = Path(mod_dir)
    _reject_links(mod_root)
    _require(mod_root.is_dir(), f"Mod pack directory does not exist: {mod_root}")
    base_root = (
        Path(baseline_dir)
        if baseline_dir is not None
        else (Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit")
    )
    _reject_links(base_root)
    _require(base_root.is_dir(), f"Baseline pack directory does not exist: {base_root}")

    mod_hashes, excluded = _collect_pack_hashes(mod_root)
    base_hashes, _ = _collect_pack_hashes(base_root)

    added_files = sorted(k for k in mod_hashes if k not in base_hashes)
    removed_files = sorted(k for k in base_hashes if k not in mod_hashes)
    modified_files = sorted(
        k for k in mod_hashes
        if k in base_hashes and mod_hashes[k]["sha256"] != base_hashes[k]["sha256"]
    )
    unchanged_count = sum(
        1 for k in mod_hashes
        if k in base_hashes and mod_hashes[k]["sha256"] == base_hashes[k]["sha256"]
    )

    mod_players, mod_moves = _read_roster_maps(mod_root)
    base_players, base_moves = _read_roster_maps(base_root)
    stat_deltas: list[dict[str, Any]] = []
    for aid in sorted(set(mod_players) | set(base_players)):
        cur_p = mod_players.get(aid)
        old_p = base_players.get(aid)
        if cur_p is not None and old_p is None:
            stat_deltas.append({"actor_id": aid, "kind": "added", "changes": {"display_name": cur_p.get("display_name")}})
        elif cur_p is None and old_p is not None:
            stat_deltas.append({"actor_id": aid, "kind": "removed", "changes": {"display_name": old_p.get("display_name")}})
        elif cur_p != old_p:
            changes: dict[str, Any] = {}
            for field_name in sorted(set(cur_p) | set(old_p)):
                if field_name == "actor_id":
                    continue
                if cur_p.get(field_name) != old_p.get(field_name):
                    changes[field_name] = {"baseline": old_p.get(field_name), "current": cur_p.get(field_name)}
            if changes:
                stat_deltas.append({"actor_id": aid, "kind": "modified", "changes": changes})

    move_deltas: list[dict[str, Any]] = []
    for mid in sorted(set(mod_moves) | set(base_moves)):
        cur_m = mod_moves.get(mid)
        old_m = base_moves.get(mid)
        if cur_m != old_m:
            move_deltas.append({
                "move_id": mid,
                "kind": "added" if old_m is None else ("removed" if cur_m is None else "modified"),
                "baseline": old_m,
                "current": cur_m,
            })

    cur_actor_dubs, cur_move_dubs = _read_dub_overrides_map(mod_root)
    base_actor_dubs, base_move_dubs = _read_dub_overrides_map(base_root)
    newly_approved_actors = {
        aid: val for aid, val in sorted(cur_actor_dubs.items())
        if base_actor_dubs.get(aid) != val
    }
    newly_approved_moves = {
        rid: val for rid, val in sorted(cur_move_dubs.items())
        if base_move_dubs.get(rid) != val
    }

    dub_csv = mod_root / "arabic_dub_template.csv"
    rev_csv = mod_root / "arabic_moves_and_ui_review.csv"
    readiness = analyze_arabic_dub_readiness(
        dub_template_path=dub_csv if dub_csv.is_file() else None,
        review_csv_path=rev_csv if rev_csv.is_file() else None,
    )

    pack_diff = None
    if custom_project is not None:
        pack_diff = diff_studio_project_vs_pack(custom_project, base_root)
    elif (mod_root / "manifest.json").is_file() and (base_root / "manifest.json").is_file():
        try:
            pack_diff = diff_studio_project_vs_pack(mod_root, base_root)
        except ValidationError:
            pack_diff = None

    has_changes = bool(
        added_files or removed_files or modified_files
        or stat_deltas or move_deltas
        or newly_approved_actors or newly_approved_moves
    )
    summary = (
        f"Mod Diff vs {base_root.name}: "
        f"+{len(added_files)} added, ~{len(modified_files)} modified, -{len(removed_files)} removed file(s) · "
        f"{len(stat_deltas)} character delta(s) · "
        f"{len(newly_approved_actors)} actor + {len(newly_approved_moves)} move/UI Arabic override(s) · "
        f"approved_custom={readiness['totals']['approved_custom']}"
    )
    lines = [summary, readiness["summary"]]
    for path in added_files[:15]:
        lines.append(f"[FILE ADDED] {path}")
    for path in modified_files[:15]:
        lines.append(f"[FILE MODIFIED] {path}")
    for path in removed_files[:15]:
        lines.append(f"[FILE REMOVED] {path}")
    for d in stat_deltas[:15]:
        lines.append(f"[CHAR {d['kind'].upper()}] actor_id={d['actor_id']} -> {', '.join(sorted(d['changes']))}")
    for aid, val in list(newly_approved_actors.items())[:10]:
        lines.append(f"[AR ACTOR] #{aid}: {val}")
    for rid, val in list(newly_approved_moves.items())[:10]:
        lines.append(f"[AR MOVE/UI] {rid}: {val}")

    return {
        "has_changes": has_changes,
        "mod_dir": str(mod_root),
        "baseline_dir": str(base_root),
        "added_files": added_files,
        "modified_files": modified_files,
        "removed_files": removed_files,
        "unchanged_count": unchanged_count,
        "excluded_files": excluded,
        "stat_deltas": stat_deltas,
        "move_deltas": move_deltas,
        "newly_approved_actors": newly_approved_actors,
        "newly_approved_moves_and_ui": newly_approved_moves,
        "readiness": readiness,
        "pack_diff": pack_diff,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def _collect_backup_snapshot_map(mod_root: Path, backup_timestamp: str | None = None) -> tuple[dict[str, dict[str, Any]], list[dict[str, Any]]]:
    """Collect snapshot files either from `.studio_backups/<timestamp>/` or rolling `.studio_backups/<stem>.<stamp>.<seq><ext>`."""
    bdir = mod_root / STUDIO_BACKUP_DIR_NAME
    if not bdir.is_dir():
        return {}, []
    _reject_links(bdir)

    available: list[dict[str, Any]] = []
    if backup_timestamp is not None:
        ts_dir = bdir / str(backup_timestamp).strip()
        if ts_dir.is_dir():
            _reject_links(ts_dir)
            hashes, _ = _collect_pack_hashes(ts_dir)
            for rel, meta in hashes.items():
                meta["snapshot_file"] = str(ts_dir.joinpath(*rel.split("/")))
            return hashes, [{"timestamp": backup_timestamp, "kind": "folder", "path": str(ts_dir)}]

    cur_hashes, _ = _collect_pack_hashes(mod_root)
    snap_entries: dict[str, dict[str, Any]] = {}

    for sub in sorted(bdir.iterdir()):
        if sub.is_dir() and not sub.is_symlink():
            available.append({"timestamp": sub.name, "kind": "folder", "path": str(sub)})

    for rel in sorted(cur_hashes):
        target_path = mod_root.joinpath(*rel.split("/"))
        for binfo in list_studio_backups(target_path):
            available.append({**binfo, "relative_path": rel, "kind": "rolling"})
            if backup_timestamp and binfo["timestamp"] != backup_timestamp:
                continue
            if rel not in snap_entries:
                bpath = Path(binfo["path"])
                snap_entries[rel] = {
                    "sha256": hashlib.sha256(bpath.read_bytes()).hexdigest(),
                    "size": int(binfo["size"]),
                    "snapshot_file": str(bpath),
                    "timestamp": binfo["timestamp"],
                }
                break

    if not snap_entries and any(e["kind"] == "folder" for e in available):
        folders = sorted((e for e in available if e["kind"] == "folder"), key=lambda x: x["timestamp"], reverse=True)
        ts_dir = Path(folders[0]["path"])
        hashes, _ = _collect_pack_hashes(ts_dir)
        for rel, meta in hashes.items():
            meta["snapshot_file"] = str(ts_dir.joinpath(*rel.split("/")))
        snap_entries = hashes

    return snap_entries, available


def _summarize_json_csv_key_diff(rel_path: str, cur_bytes: bytes | None, ref_bytes: bytes | None) -> dict[str, Any]:
    """Compute concise key-level JSON or row-ID CSV summary diff for a changed file."""
    lower = rel_path.lower()
    if lower.endswith(".json"):
        try:
            cur_obj = json.loads(cur_bytes.decode("utf-8")) if cur_bytes is not None else {}
            ref_obj = json.loads(ref_bytes.decode("utf-8")) if ref_bytes is not None else {}
        except (UnicodeDecodeError, json.JSONDecodeError):
            return {"kind": "binary_or_invalid_json"}
        if not isinstance(cur_obj, dict) or not isinstance(ref_obj, dict):
            return {"kind": "json_value", "changed": cur_obj != ref_obj}
        added_keys = sorted(k for k in cur_obj if k not in ref_obj)
        removed_keys = sorted(k for k in ref_obj if k not in cur_obj)
        changed_keys = sorted(k for k in cur_obj if k in ref_obj and cur_obj[k] != ref_obj[k])
        detail: dict[str, Any] = {
            "kind": "json",
            "added_keys": added_keys,
            "removed_keys": removed_keys,
            "changed_keys": changed_keys,
        }
        if lower == "roster_override.json":
            c_players = {int(p["actor_id"]): p for p in cur_obj.get("players", []) if isinstance(p, dict) and "actor_id" in p}
            r_players = {int(p["actor_id"]): p for p in ref_obj.get("players", []) if isinstance(p, dict) and "actor_id" in p}
            detail["players_changed"] = sorted(
                aid for aid in set(c_players) | set(r_players) if c_players.get(aid) != r_players.get(aid)
            )
            c_moves = {int(m["move_id"]): m for m in cur_obj.get("special_moves", []) if isinstance(m, dict) and "move_id" in m}
            r_moves = {int(m["move_id"]): m for m in ref_obj.get("special_moves", []) if isinstance(m, dict) and "move_id" in m}
            detail["moves_changed"] = sorted(
                mid for mid in set(c_moves) | set(r_moves) if c_moves.get(mid) != r_moves.get(mid)
            )
        elif lower.endswith("audio_manifest.json"):
            c_ov = cur_obj.get("track_overrides", {}) if isinstance(cur_obj.get("track_overrides"), dict) else {}
            r_ov = ref_obj.get("track_overrides", {}) if isinstance(ref_obj.get("track_overrides"), dict) else {}
            detail["tracks_changed"] = sorted(
                cid for cid in set(c_ov) | set(r_ov) if c_ov.get(cid) != r_ov.get(cid)
            )
        return detail

    if lower.endswith(".csv"):
        try:
            def _rows_by_id(raw: bytes | None) -> dict[str, dict[str, str]]:
                if raw is None:
                    return {}
                reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig")))
                out: dict[str, dict[str, str]] = {}
                for idx, row in enumerate(reader):
                    rid = str(row.get("id") or row.get("type_id") or row.get("actor_id") or idx).strip()
                    out[rid] = {str(k).strip(): str(v or "").strip() for k, v in row.items() if k is not None}
                return out

            cur_rows = _rows_by_id(cur_bytes)
            ref_rows = _rows_by_id(ref_bytes)
        except (UnicodeDecodeError, csv.Error):
            return {"kind": "csv_unparsed"}
        added_ids = sorted(k for k in cur_rows if k not in ref_rows)
        removed_ids = sorted(k for k in ref_rows if k not in cur_rows)
        changed_ids = sorted(k for k in cur_rows if k in ref_rows and cur_rows[k] != ref_rows[k])
        return {
            "kind": "csv",
            "added_ids": added_ids,
            "removed_ids": removed_ids,
            "changed_ids": changed_ids,
        }

    return {"kind": "binary"}


def compare_mod_directories(current_dir: str | Path,
                            reference_dir: str | Path | None = None,
                            *,
                            backup_timestamp: str | None = None) -> dict[str, Any]:
    """Compare an active mod directory against another mod dir or `.studio_backups/` snapshot with JSON/CSV key diffs."""
    cur_root = Path(current_dir)
    _reject_links(cur_root)
    _require(cur_root.is_dir(), f"Mod directory does not exist: {cur_root}")

    cur_hashes, _ = _collect_pack_hashes(cur_root)
    _, available_backups = _collect_backup_snapshot_map(cur_root, backup_timestamp=backup_timestamp)

    if reference_dir is not None:
        ref_root = Path(reference_dir)
        _reject_links(ref_root)
        _require(ref_root.is_dir(), f"Reference directory does not exist: {ref_root}")
        ref_hashes, _ = _collect_pack_hashes(ref_root)
        for rel, meta in ref_hashes.items():
            meta["snapshot_file"] = str(ref_root.joinpath(*rel.split("/")))
        ref_label = str(ref_root)
        mode = "directory"
    else:
        ref_hashes, available_backups = _collect_backup_snapshot_map(cur_root, backup_timestamp=backup_timestamp)
        ref_label = f"{cur_root / STUDIO_BACKUP_DIR_NAME}" + (f" ({backup_timestamp})" if backup_timestamp else " (latest)")
        mode = "backup_snapshot"

    added_files = sorted(k for k in cur_hashes if k not in ref_hashes)
    removed_files = sorted(k for k in ref_hashes if k not in cur_hashes)
    modified_files = sorted(
        k for k in cur_hashes if k in ref_hashes and cur_hashes[k]["sha256"] != ref_hashes[k]["sha256"]
    )
    unchanged_files = sorted(
        k for k in cur_hashes if k in ref_hashes and cur_hashes[k]["sha256"] == ref_hashes[k]["sha256"]
    )

    key_diffs: dict[str, dict[str, Any]] = {}
    for rel in sorted(set(added_files) | set(removed_files) | set(modified_files)):
        cur_p = cur_root.joinpath(*rel.split("/")) if rel in cur_hashes else None
        ref_p = Path(ref_hashes[rel]["snapshot_file"]) if rel in ref_hashes else None
        cur_b = cur_p.read_bytes() if (cur_p is not None and cur_p.is_file()) else None
        ref_b = ref_p.read_bytes() if (ref_p is not None and ref_p.is_file()) else None
        key_diffs[rel] = _summarize_json_csv_key_diff(rel, cur_b, ref_b)

    has_changes = bool(added_files or removed_files or modified_files)
    summary = (
        f"Snapshot Diff [{mode}] vs {Path(ref_label).name if reference_dir else '.studio_backups'}: "
        f"+{len(added_files)} added, ~{len(modified_files)} modified, -{len(removed_files)} removed, "
        f"{len(unchanged_files)} unchanged."
    )
    lines = [summary]
    for rel in added_files[:20]:
        lines.append(f"[ADDED] {rel}")
    for rel in modified_files[:20]:
        kd = key_diffs.get(rel, {})
        detail = ""
        if kd.get("kind") == "json" and kd.get("changed_keys"):
            detail = f" keys={','.join(kd['changed_keys'][:6])}"
        elif kd.get("kind") == "csv" and kd.get("changed_ids"):
            detail = f" ids={','.join(kd['changed_ids'][:6])}"
        lines.append(f"[MODIFIED] {rel}{detail}")
    for rel in removed_files[:20]:
        lines.append(f"[REMOVED] {rel}")

    return {
        "ok": True,
        "mode": mode,
        "current_dir": str(cur_root),
        "reference": ref_label,
        "has_changes": has_changes,
        "added_files": added_files,
        "modified_files": modified_files,
        "removed_files": removed_files,
        "unchanged_files": unchanged_files,
        "key_diffs": key_diffs,
        "available_backups": available_backups,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def restore_mod_file_from_snapshot(mod_dir: str | Path,
                                   relative_path: str,
                                   snapshot_source: str | Path | None = None,
                                   *,
                                   backup_timestamp: str | None = None,
                                   backup_before_restore: bool = True) -> dict[str, Any]:
    """Selectively restore one file in `mod_dir` from a reference dir or `.studio_backups/`, creating a safety backup first."""
    mod_root = Path(mod_dir)
    _reject_links(mod_root)
    _require(mod_root.is_dir(), f"Mod directory does not exist: {mod_root}")

    clean_rel = str(relative_path or "").strip()
    validate_asset_path(clean_rel, ascii_only=False, max_bytes=260)
    dest_file = mod_root.joinpath(*clean_rel.split("/"))
    _reject_links(dest_file)
    _require(dest_file.resolve().is_relative_to(mod_root.resolve()),
             f"Restore target escapes mod directory: {clean_rel}")

    src_file: Path | None = None
    if snapshot_source is not None:
        src_cand = Path(snapshot_source)
        _reject_links(src_cand)
        if src_cand.is_dir():
            candidate = src_cand.joinpath(*clean_rel.split("/"))
            _reject_links(candidate)
            _require(candidate.resolve().is_relative_to(src_cand.resolve()),
                     f"Snapshot source escapes reference directory: {clean_rel}")
            _require(candidate.is_file(), f"Snapshot file not found in reference dir: {clean_rel}")
            src_file = candidate
        else:
            _require(src_cand.is_file(), f"Snapshot file does not exist: {src_cand}")
            bdir = mod_root / STUDIO_BACKUP_DIR_NAME
            _require(
                src_cand.resolve().is_relative_to(bdir.resolve()) or src_cand.resolve().is_relative_to(dest_file.parent.resolve()),
                f"Snapshot file must reside inside .studio_backups or target folder: {src_cand}",
            )
            src_file = src_cand
    else:
        backups = list_studio_backups(dest_file)
        if backup_timestamp:
            backups = [b for b in backups if b["timestamp"] == backup_timestamp]
        if backups:
            src_file = Path(backups[0]["path"])
        elif backup_timestamp and (mod_root / STUDIO_BACKUP_DIR_NAME / backup_timestamp).is_dir():
            ts_dir = mod_root / STUDIO_BACKUP_DIR_NAME / backup_timestamp
            candidate = ts_dir.joinpath(*clean_rel.split("/"))
            _reject_links(candidate)
            _require(candidate.resolve().is_relative_to(ts_dir.resolve()),
                     f"Snapshot path escapes timestamp dir: {clean_rel}")
            _require(candidate.is_file(), f"Missing {clean_rel} inside backup {backup_timestamp}")
            src_file = candidate
        _require(src_file is not None and src_file.is_file(),
                 f"No backup snapshot found for {clean_rel}")

    _reject_links(src_file)
    payload = src_file.read_bytes()
    _check_signature(payload, clean_rel)

    safety_backup = backup_studio_file(dest_file) if (backup_before_restore and dest_file.is_file()) else None
    dest_file.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest_file.with_name(f".{dest_file.name}.snaprestore.tmp.{os.getpid()}")
    _reject_links(tmp)
    try:
        tmp.write_bytes(payload)
        tmp.replace(dest_file)
    finally:
        if tmp.exists():
            tmp.unlink(missing_ok=True)

    return {
        "ok": True,
        "relative_path": clean_rel,
        "restored_path": str(dest_file),
        "from_snapshot": str(src_file),
        "safety_backup": str(safety_backup) if safety_backup is not None else None,
        "bytes": len(payload),
        "sha256": hashlib.sha256(payload).hexdigest(),
    }


CLASSIC_RULES_BOUNDS: dict[str, tuple[int, int, int]] = {
    "halftime_recovery_percent": (0, 200, 100),
    "carrier_speed_scale_permille": (100, 5000, 1000),
    "defender_speed_scale_permille": (100, 5000, 1000),
    "pass_speed_scale_permille": (100, 5000, 1000),
}


CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS: tuple[dict[str, Any], ...] = (
    {
        "id": "original",
        "label_en": "Original NES Classic (1990 Balance)",
        "label_ar": "النسخة الكلاسيكية الأصلية (توازن 1990)",
        "label_ja": "オリジナルクラシック (1990バランス)",
        "rules": {
            "preset": "original",
            "halftime_recovery_percent": 100,
            "enable_extra_time": True,
            "enable_penalty_shootout": True,
            "carrier_speed_scale_permille": 1000,
            "defender_speed_scale_permille": 1000,
            "pass_speed_scale_permille": 1000,
        },
        "shader_preset": "crisp_pixel",
        "recommended_enemy_bps": 10000,
        "recommended_xp_bps": 10000,
    },
    {
        "id": "story",
        "label_en": "Story Showcase (Faster Progression & Full Recovery)",
        "label_ar": "طور القصة (تعافٍ كامل وتقدم أسرع)",
        "label_ja": "ストーリー重視 (全回復・成長優遇)",
        "rules": {
            "preset": "story",
            "halftime_recovery_percent": 150,
            "enable_extra_time": True,
            "enable_penalty_shootout": True,
            "carrier_speed_scale_permille": 1080,
            "defender_speed_scale_permille": 920,
            "pass_speed_scale_permille": 1050,
        },
        "shader_preset": "crt_scanlines",
        "recommended_enemy_bps": 9000,
        "recommended_xp_bps": 15000,
    },
    {
        "id": "hard",
        "label_en": "World Tournament Challenge (Tight Guts & High Press)",
        "label_ar": "تحدي البطولة العالمية (ضغط دفاعي واستنزاف أعلى)",
        "label_ja": "ワールドトーナメント高難度 (回復制限・高プレス)",
        "rules": {
            "preset": "hard",
            "halftime_recovery_percent": 65,
            "enable_extra_time": True,
            "enable_penalty_shootout": True,
            "carrier_speed_scale_permille": 960,
            "defender_speed_scale_permille": 1180,
            "pass_speed_scale_permille": 1000,
        },
        "shader_preset": "ntsc_warm",
        "recommended_enemy_bps": 12500,
        "recommended_xp_bps": 12500,
    },
    {
        "id": "custom",
        "label_en": "Custom Ruleset (Manual Bounded Tuning)",
        "label_ar": "قواعد مخصصة (ضبط يدوي مضبوط الحدود)",
        "label_ja": "カスタムルール (範囲保証の手動調整)",
        "rules": {
            "preset": "custom",
            "halftime_recovery_percent": 100,
            "enable_extra_time": True,
            "enable_penalty_shootout": True,
            "carrier_speed_scale_permille": 1000,
            "defender_speed_scale_permille": 1000,
            "pass_speed_scale_permille": 1000,
        },
        "shader_preset": "crisp_pixel",
        "recommended_enemy_bps": 10000,
        "recommended_xp_bps": 10000,
    },
)


def normalize_and_clamp_rules_config(rules_config: dict[str, Any] | str | None = None,
                                     *,
                                     strict: bool = False) -> dict[str, Any]:
    """Normalize Classic rules.json config; strictly validate or safely clamp out-of-range numeric values."""
    if rules_config is None:
        raw: dict[str, Any] = {"preset": "original"}
    elif isinstance(rules_config, str):
        raw = {"preset": rules_config.strip() or "original"}
    else:
        _require(isinstance(rules_config, dict), "rules_config must be a preset string or mapping")
        raw = copy.deepcopy(rules_config)

    if strict:
        validated = json.loads(build_classic_rules_json(raw).decode("utf-8"))
        return {
            "ok": True,
            "rules": validated,
            "clamped_fields": [],
            "warnings": [],
            "serialized_json": build_classic_rules_json(validated).decode("utf-8"),
        }

    warnings: list[str] = []
    clamped_fields: list[str] = []
    preset = str(raw.get("preset", "original") or "original").strip().lower()
    if preset not in ("original", "story", "hard", "custom"):
        warnings.append(f"Unknown rules preset {preset!r}; fell back to 'custom'")
        clamped_fields.append("preset")
        preset = "custom"

    out: dict[str, Any] = {"preset": preset}
    for key, (lo, hi, default_val) in CLASSIC_RULES_BOUNDS.items():
        if key not in raw or raw[key] is None:
            continue
        val = raw[key]
        if isinstance(val, bool) or not isinstance(val, (int, float)):
            try:
                num = int(str(val).strip())
            except (TypeError, ValueError):
                warnings.append(f"{key}={val!r} is non-numeric; reset to {default_val}")
                clamped_fields.append(key)
                out[key] = default_val
                continue
        else:
            num = int(val)
        clamped = max(lo, min(hi, num))
        if clamped != num:
            warnings.append(f"{key}={num} clamped into valid Classic range [{lo}..{hi}] -> {clamped}")
            clamped_fields.append(key)
        out[key] = clamped

    for bkey in ("enable_extra_time", "enable_penalty_shootout"):
        if bkey in raw and raw[bkey] is not None:
            out[bkey] = bool(raw[bkey])

    serialized = build_classic_rules_json(out).decode("utf-8")
    normalized = json.loads(serialized)
    return {
        "ok": True,
        "rules": normalized,
        "clamped_fields": clamped_fields,
        "warnings": warnings,
        "serialized_json": serialized,
    }


def inspect_rules_and_campaign_presets(rules_config: dict[str, Any] | str | None = None,
                                       *,
                                       stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                       shader_preset: str | dict | None = None,
                                       project: StudioProject | None = None) -> dict[str, Any]:
    """Validate rules.json + stage overrides + shader metadata and preview Classic/Rebirth serialization."""
    errors: list[str] = []
    warnings: list[str] = []
    strict_rules: dict[str, Any] | None = None
    serialized_rules = ""
    try:
        strict_res = normalize_and_clamp_rules_config(rules_config, strict=True)
        strict_rules = strict_res["rules"]
        serialized_rules = strict_res["serialized_json"]
    except ValidationError as exc:
        errors.append(f"rules.json: {exc}")

    clamped_res = normalize_and_clamp_rules_config(rules_config, strict=False)
    warnings.extend(clamped_res["warnings"])

    validated_stages: list[dict[str, Any]] = []
    for idx, raw_st in enumerate(stage_overrides or ()):
        try:
            validated_stages.append(validate_stage_override(raw_st))
        except ValidationError as exc:
            errors.append(f"stage[{idx}]: {exc}")

    shader_id = shader_preset.get("id") if isinstance(shader_preset, dict) else shader_preset
    shader_doc: dict[str, Any] | None = None
    if shader_id:
        try:
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            if shader_id in renderer_mod.CLASSIC_SHADER_PRESETS:
                shader_doc = {"id": shader_id, **renderer_mod.CLASSIC_SHADER_PRESETS[shader_id]}
            elif isinstance(shader_preset, dict):
                shader_doc = dict(shader_preset)
            else:
                errors.append(f"shader_preset: unknown preset {shader_id!r}")
        except Exception as exc:
            errors.append(f"shader_preset: {exc}")

    manifest_summary = project.manifest.to_dict() if project is not None else {}
    effective_rules = strict_rules or clamped_res["rules"]
    rebirth_wrapper = {
        "pack_id": manifest_summary.get("pack_id", "rebirth.classic.mod"),
        "title": manifest_summary.get("title", {}),
        "rules": effective_rules,
        "shader_preset": shader_id or "crisp_pixel",
        "stage_override_count": len(validated_stages),
        "stage_overrides": validated_stages,
        "layers": {
            "rules": "rules.json",
            "scripts": "scripts.json" if validated_stages else manifest_summary.get("layers", {}).get("scripts", ""),
            "shader": "shader_preset.json" if shader_doc else "",
        },
    }

    lines = [
        f"Rules & Campaign Inspector: {'PASS' if not errors else 'INVALID'} · preset={effective_rules.get('preset', 'original')}",
        f"Stage overrides: {len(validated_stages)} · Shader: {shader_id or 'default'}",
    ]
    for warn in warnings:
        lines.append(f"[WARN] {warn}")
    for err in errors:
        lines.append(f"[ERROR] {err}")

    return {
        "ok": not errors,
        "valid": not errors,
        "errors": errors,
        "warnings": warnings,
        "rules": effective_rules,
        "clamped_rules": clamped_res["rules"],
        "clamped_fields": clamped_res["clamped_fields"],
        "serialized_rules_json": serialized_rules or clamped_res["serialized_json"],
        "validated_stages": validated_stages,
        "shader_preset": shader_doc,
        "rebirth_wrapper_preview": rebirth_wrapper,
        "summary": lines[0],
        "formatted_report": "\n".join(lines),
    }


def search_mod_workspace_entries(query: str,
                                 project: StudioProject | None = None,
                                 *,
                                 mod_dir: str | Path | None = None,
                                 team_lineup: dict[str, Any] | None = None,
                                 review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                 dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                 audio_routes: dict[str, Any] | None = None,
                                 limit: int = 100) -> dict[str, Any]:
    """Search Teams/Players, Special Moves, Audio/Triggers, Scenes, and Arabic CSVs by EN/AR/JA text or numeric ID."""
    q = str(query or "").strip()
    q_cf = q.casefold()
    q_is_num = q.isdecimal()
    q_num = int(q) if q_is_num else None

    entries: list[dict[str, Any]] = []

    def _maybe_add(*,
                   category: str,
                   item_id: str,
                   numeric_id: int | None,
                   title_en: str = "",
                   title_ar: str = "",
                   title_ja: str = "",
                   extra_text: str = "",
                   tab_target: str,
                   action: str,
                   jump_payload: dict[str, Any] | None = None):
        hay_fields = (item_id, str(numeric_id) if numeric_id is not None else "", title_en, title_ar, title_ja, extra_text)
        score = 1
        if q_cf:
            matched = False
            if q_is_num and numeric_id == q_num:
                score = 120
                matched = True
            elif item_id.casefold() == q_cf:
                score = 110
                matched = True
            else:
                for idx, val in enumerate(hay_fields):
                    s = str(val or "")
                    scf = s.casefold()
                    if not scf:
                        continue
                    if scf == q_cf:
                        score = max(score, 100 - idx)
                        matched = True
                    elif q_cf in scf:
                        score = max(score, 70 - idx)
                        matched = True
            if not matched:
                return
        entries.append({
            "category": category,
            "id": item_id,
            "numeric_id": numeric_id,
            "en": title_en,
            "ar": title_ar,
            "ja": title_ja,
            "preview": extra_text,
            "tab_target": tab_target,
            "action": action,
            "jump_payload": dict(jump_payload or {}),
            "score": score,
        })

    # 1. Teams & Characters + custom Special Moves
    if team_lineup:
        tname = team_lineup.get("team_name") or {}
        tid = int(team_lineup.get("team_id", 0))
        _maybe_add(
            category="team",
            item_id=f"team:{tid}",
            numeric_id=tid,
            title_en=str(tname.get("en", f"Team #{tid}")),
            title_ar=str(tname.get("ar", "")),
            title_ja=str(tname.get("ja", "")),
            extra_text=f"formation={team_lineup.get('formation_id', 0)} tactic={team_lineup.get('ai_strategy_id', 0)}",
            tab_target="Team Lineup & Tactics",
            action="select_lineup",
            jump_payload={"team_id": tid},
        )

    seen_move_keys: set[tuple[int, int]] = set()
    if project is not None:
        for ch in project.characters.to_dict().get("characters", []):
            aid = int(ch.get("id", 0))
            names = ch.get("names") or {}
            _maybe_add(
                category="player",
                item_id=str(aid),
                numeric_id=aid,
                title_en=str(names.get("en", f"Actor #{aid}")),
                title_ar=str(names.get("ar", "")),
                title_ja=str(names.get("ja", "")),
                extra_text=f"actor_id={aid}",
                tab_target="Character Asset Manager",
                action="select_character",
                jump_payload={"actor_id": aid},
            )
            for mid_raw, mspec in (ch.get("special_moves") or {}).items():
                try:
                    mid = int(mid_raw)
                except (TypeError, ValueError):
                    continue
                seen_move_keys.add((aid, mid))
                mnames = (mspec.get("names") if isinstance(mspec, dict) else None) or {}
                spec_bits = " ".join(
                    str(mspec.get(k) or "") for k in ("visual", "sfx", "bgm")
                ).strip() if isinstance(mspec, dict) else ""
                _maybe_add(
                    category="special_move",
                    item_id=f"{aid}:{mid}",
                    numeric_id=mid,
                    title_en=str(mnames.get("en") or (mspec.get("label") if isinstance(mspec, dict) else "") or f"Move #{mid}"),
                    title_ar=str(mnames.get("ar") or ""),
                    title_ja=str(mnames.get("ja") or ""),
                    extra_text=f"actor_id={aid} move_id={mid} {spec_bits}".strip(),
                    tab_target="Character Asset Manager",
                    action="select_move",
                    jump_payload={"actor_id": aid, "move_id": mid},
                )

        # 2. Story scenes, lines, choices & attached triggers
        for scene_doc in project.scenes:
            sc = scene_doc.to_dict() if hasattr(scene_doc, "to_dict") else dict(scene_doc)
            sid = str(sc.get("id", ""))
            lines_list = sc.get("lines") or []
            en_texts = []
            ar_texts = []
            ja_texts = []
            for ln in lines_list:
                txt = ln.get("text") or {}
                if txt.get("en"):
                    en_texts.append(str(txt["en"]))
                if txt.get("ar"):
                    ar_texts.append(str(txt["ar"]))
                if txt.get("ja"):
                    ja_texts.append(str(txt["ja"]))
                for ch_item in (ln.get("choices") or []):
                    clbl = ch_item.get("label") or {}
                    if clbl.get("en"):
                        en_texts.append(str(clbl["en"]))
                    if clbl.get("ar"):
                        ar_texts.append(str(clbl["ar"]))
                    if clbl.get("ja"):
                        ja_texts.append(str(clbl["ja"]))
            trig = sc.get("trigger")
            trig_label = json.dumps(trig, ensure_ascii=False) if isinstance(trig, dict) else str(trig or "")
            _maybe_add(
                category="scene",
                item_id=sid,
                numeric_id=None,
                title_en=" / ".join(en_texts[:2]) or sid,
                title_ar=" / ".join(ar_texts[:2]),
                title_ja=" / ".join(ja_texts[:2]),
                extra_text=f"scene={sid} trigger={trig_label} lines={len(lines_list)}",
                tab_target="Scene Builder",
                action="select_scene",
                jump_payload={"scene_id": sid},
            )
            if trig:
                _maybe_add(
                    category="trigger",
                    item_id=f"trigger:{sid}",
                    numeric_id=None,
                    title_en=trig.get("hook", sid) if isinstance(trig, dict) else str(trig),
                    extra_text=f"scene={sid} trigger={trig_label}",
                    tab_target="Scene Builder",
                    action="select_scene",
                    jump_payload={"scene_id": sid},
                )

        # 3. Scripts
        for scr in project.scripts.to_dict().get("scripts", []):
            sid_str = str(scr.get("id", ""))
            _maybe_add(
                category="script",
                item_id=sid_str,
                numeric_id=None,
                title_en=sid_str,
                extra_text=f"hook={scr.get('hook', '')} {scr.get('source', '')[:120]}",
                tab_target="Script & Logic Editor",
                action="select_script",
                jump_payload={"entry_id": sid_str},
            )

    # 4. Canonical Special Moves catalog
    for move_key, spec in CLASSIC_REVIEW_MOVE_SPECS.items():
        mid = int(spec["move_id"])
        aid = int(spec.get("required_actor_id", 1))
        if (aid, mid) not in seen_move_keys:
            _maybe_add(
                category="special_move",
                item_id=move_key,
                numeric_id=mid,
                title_en=move_key.replace("move_", "").replace("_", " ").title(),
                extra_text=f"move_id={mid} category={spec.get('category', '')} power={spec.get('base_power')} guts={spec.get('stamina_cost')}",
                tab_target="Special Move Balance Tuner",
                action="open_move_tuner",
                jump_payload={"move_key": move_key, "move_id": mid, "actor_id": aid},
            )

    # 5. Audio Pack cues & active routes
    routes_map = dict(audio_routes or {})
    for slot in CLASSIC_AUDIO_PACK_SLOTS:
        cue_id = str(slot["cue_id"])
        route = routes_map.get(cue_id) or {}
        _maybe_add(
            category="audio",
            item_id=cue_id,
            numeric_id=None,
            title_en=str(slot.get("label", cue_id)),
            extra_text=f"kind={slot.get('kind', '')} route={route.get('mode', 'default')} {route.get('wav_path', route.get('preset', ''))}".strip(),
            tab_target="Audio Pack",
            action="select_cue",
            jump_payload={"cue_id": cue_id},
        )

    # 6. Arabic Dub Actor Template CSV
    mod_root = Path(mod_dir) if mod_dir else None
    dub_rows: list[dict[str, str]] = []
    if dub_template_rows is not None:
        dub_rows = [dict(r) for r in dub_template_rows]
    else:
        dub_candidates = []
        if mod_root is not None:
            dub_candidates.append(mod_root / "arabic_dub_template.csv")
        dub_candidates.append(default_arabic_dub_template_csv_path())
        for cand in dub_candidates:
            if cand.is_file():
                try:
                    dub_rows = _load_dub_template_rows_strict(cand)
                    break
                except (OSError, ValidationError):
                    pass
    if not dub_rows:
        for actor in CLASSIC_DEFAULT_DUB_ACTORS:
            dub_rows.append({
                "type_id": str(actor["actor_id"]),
                "role_hint": str(actor.get("role_hint", "")),
                "english": str(actor.get("en", "")),
                "japanese": str(actor.get("ja", "")),
                "current_arabic_default": str(actor.get("ar", "")),
                "human_arabic_dub": "",
                "notes": "",
            })
    for row in dub_rows:
        tid_raw = str(row.get("type_id", "")).strip()
        tid_num = int(tid_raw) if tid_raw.isdigit() else None
        ar_txt = str(row.get("human_arabic_dub") or row.get("current_arabic_default") or "").strip()
        _maybe_add(
            category="arabic_dub_csv",
            item_id=f"dub:{tid_raw}",
            numeric_id=tid_num,
            title_en=str(row.get("english", "")),
            title_ar=ar_txt,
            title_ja=str(row.get("japanese", "")),
            extra_text=f"type_id={tid_raw} role={row.get('role_hint', '')} draft={row.get('current_arabic_default', '')}",
            tab_target="Character Asset Manager",
            action="select_character",
            jump_payload={"actor_id": tid_num if tid_num is not None else tid_raw, "type_id": tid_raw},
        )

    # 7. Arabic Moves & UI Review CSV
    rev_rows: list[dict[str, str]] = []
    if review_rows is not None:
        rev_rows = [dict(r) for r in review_rows]
    else:
        rev_candidates = []
        if mod_root is not None:
            rev_candidates.append(mod_root / "arabic_moves_and_ui_review.csv")
        rev_candidates.append(default_arabic_moves_review_csv_path())
        for cand in rev_candidates:
            if cand.is_file():
                try:
                    rev_rows = load_arabic_moves_and_ui_review_csv(cand)
                    break
                except (OSError, ValidationError):
                    pass
    for row in rev_rows:
        rid = str(row.get("id", "")).strip()
        if not rid:
            continue
        ar_txt = str(row.get("human_approved_arabic_dub") or row.get("current_arabic_draft") or "").strip()
        _maybe_add(
            category="arabic_review_csv",
            item_id=rid,
            numeric_id=None,
            title_en=str(row.get("english", "")),
            title_ar=ar_txt,
            title_ja=str(row.get("japanese", "")),
            extra_text=f"category={row.get('category', '')} draft={row.get('current_arabic_draft', '')}",
            tab_target="Arabic Dub Review",
            action="select_review_row",
            jump_payload={"row_id": rid},
        )

    entries.sort(key=lambda item: (-item["score"], item["category"], item["id"]))
    if limit > 0:
        entries = entries[:limit]

    by_category: dict[str, int] = {}
    for item in entries:
        cat = item["category"]
        by_category[cat] = by_category.get(cat, 0) + 1

    return {
        "ok": True,
        "query": q,
        "count": len(entries),
        "by_category": by_category,
        "results": entries,
        "summary": f"Found {len(entries)} workspace match(es)" + (f" for {q!r}" if q else ""),
    }


CLASSIC_STUDIO_SHORTCUTS: tuple[dict[str, str], ...] = (
    {"shortcut": "Ctrl+N", "scope": "Project", "action": "New Studio project"},
    {"shortcut": "Ctrl+O", "scope": "Project", "action": "Open existing Studio project JSON"},
    {"shortcut": "Ctrl+S", "scope": "Project", "action": "Save active project (including form drafts)"},
    {"shortcut": "Ctrl+Shift+S", "scope": "Project", "action": "Save project As…"},
    {"shortcut": "Ctrl+F", "scope": "Workspace", "action": "Global Mod Content Search & Quick-Jump"},
    {"shortcut": "Ctrl+1 .. Ctrl+7", "scope": "Navigation", "action": "Switch directly between Studio tabs 1..7"},
    {"shortcut": "Ctrl+=", "scope": "View", "action": "Increase UI text scale (+10%)"},
    {"shortcut": "Ctrl+-", "scope": "View", "action": "Decrease UI text scale (-10%)"},
    {"shortcut": "Ctrl+0", "scope": "View", "action": "Reset UI text scale (100%)"},
    {"shortcut": "Ctrl+Shift+T", "scope": "View", "action": "Toggle Classic Dark / High-Contrast theme"},
    {"shortcut": "F1", "scope": "Help", "action": "Open Keyboard Shortcuts & Accessibility Reference"},
)


STUDIO_THEME_PRESETS: dict[str, dict[str, str]] = {
    "dark": {
        "label": "Classic Dark",
        "window_bg": "#172735",
        "fg": "#e5edf3",
        "input_bg": "#0e1c29",
        "input_border": "#385366",
        "select_bg": "#286c70",
        "btn_bg": "#294758",
        "btn_border": "#486777",
        "btn_hover": "#376371",
        "btn_disabled": "#75858d",
        "tab_bg": "#203747",
        "tab_selected": "#305762",
        "accent": "#65d3b6",
        "header_bg": "#294352",
    },
    "high_contrast": {
        "label": "High Contrast",
        "window_bg": "#060b10",
        "fg": "#ffffff",
        "input_bg": "#000000",
        "input_border": "#88c9f2",
        "select_bg": "#1a5276",
        "btn_bg": "#13293d",
        "btn_border": "#ffd166",
        "btn_hover": "#1f4260",
        "btn_disabled": "#7d8b99",
        "tab_bg": "#0d1b2a",
        "tab_selected": "#1b3a4b",
        "accent": "#ffd166",
        "header_bg": "#112233",
    },
}


def build_studio_stylesheet(theme_id: str = "dark", font_scale_percent: int = 100) -> dict[str, Any]:
    """Build deterministic Classic Dark or High-Contrast Qt stylesheet with bounded text scale (85..150%)."""
    key = str(theme_id or "dark").strip().lower()
    _require(key in STUDIO_THEME_PRESETS, f"Unknown studio theme {theme_id!r}; expected one of {', '.join(STUDIO_THEME_PRESETS)}")
    scale_raw = int(font_scale_percent)
    scale = max(85, min(150, scale_raw))
    font_pt = max(8, min(18, round(10 * scale / 100.0)))
    pal = STUDIO_THEME_PRESETS[key]
    qss = f"""
        QMainWindow, QDialog, QWidget {{ background: {pal['window_bg']}; color: {pal['fg']}; font-size: {font_pt}pt; }}
        QLineEdit, QPlainTextEdit, QListWidget, QTreeWidget, QTableWidget {{
            background: {pal['input_bg']}; color: {pal['fg']}; border: 1px solid {pal['input_border']};
            border-radius: 4px; padding: 5px; selection-background-color: {pal['select_bg']};
        }}
        QPushButton {{ background: {pal['btn_bg']}; color: {pal['fg']}; border: 1px solid {pal['btn_border']}; border-radius: 4px; padding: 6px 10px; }}
        QPushButton:hover {{ background: {pal['btn_hover']}; }}
        QPushButton:disabled {{ color: {pal['btn_disabled']}; }}
        QTabBar::tab {{ padding: 11px 16px; background: {pal['tab_bg']}; color: {pal['fg']}; }}
        QTabBar::tab:selected {{ background: {pal['tab_selected']}; border-bottom: 3px solid {pal['accent']}; }}
        QHeaderView::section {{ background: {pal['header_bg']}; color: {pal['fg']}; padding: 5px; border: none; }}
        QComboBox {{ background: {pal['tab_bg']}; color: {pal['fg']}; padding: 5px; border: 1px solid {pal['input_border']}; }}
        QToolTip {{ color: {pal['window_bg']}; background: {pal['fg']}; }}
    """
    return {
        "theme_id": key,
        "label": pal["label"],
        "font_scale_percent": scale,
        "clamped": scale != scale_raw,
        "font_pt": font_pt,
        "stylesheet": qss,
    }


def _resolve_story_and_triggers_sources(source: Any, triggers_source: Any = None) -> tuple[Any, list[dict[str, Any]]]:
    """Load story source + optional triggers list from StudioProject, dict, JSON path, or mod directory."""
    triggers: list[dict[str, Any]] = []
    eff_source = source
    if isinstance(source, (str, Path)) and Path(source).is_dir():
        mod_dir = Path(source)
        story_p = mod_dir / "story_pack.json"
        _require(story_p.is_file(), f"Story pack not found in mod directory: {story_p}")
        eff_source = story_p
        trig_p = mod_dir / "triggers.json"
        if triggers_source is None and trig_p.is_file():
            triggers_source = trig_p
    if triggers_source is not None:
        if isinstance(triggers_source, (str, Path)):
            p = Path(triggers_source)
            if p.is_file():
                tdoc = json.loads(p.read_text(encoding="utf-8"))
                triggers = [dict(t) for t in (tdoc.get("triggers", []) if isinstance(tdoc, dict) else tdoc) if isinstance(t, dict)]
        elif isinstance(triggers_source, dict):
            triggers = [dict(t) for t in triggers_source.get("triggers", []) if isinstance(t, dict)]
        elif isinstance(triggers_source, (list, tuple)):
            triggers = [dict(t) for t in triggers_source if isinstance(t, dict)]
    return eff_source, triggers


class StoryPlaytestSimulator:
    """Interactive step-by-step story cutscene & branching dialogue playtester."""

    def __init__(self,
                 source: StudioProject | dict[str, Any] | str | os.PathLike,
                 *,
                 start_scene_id: str | None = None,
                 triggers_source: Any = None,
                 initial_flags: dict[str, Any] | None = None):
        eff_source, self.triggers = _resolve_story_and_triggers_sources(source, triggers_source)
        entry_id, raw_nodes, _, _ = _collect_story_nodes_from_source(eff_source)
        self.graph_analysis = analyze_story_branch_graph(eff_source)
        self.nodes_by_id: dict[str, dict[str, Any]] = {n["id"]: n for n in raw_nodes}
        self.scene_order: list[str] = [n["id"] for n in raw_nodes]
        self.entry_scene_id: str = entry_id or (self.scene_order[0] if self.scene_order else "")
        self.start_scene_id: str = str(start_scene_id or self.entry_scene_id).strip()
        if self.start_scene_id and self.start_scene_id not in self.nodes_by_id and self.scene_order:
            raise ValidationError(f"Unknown start_scene_id {self.start_scene_id!r}")
        self.initial_flags: dict[str, Any] = copy.deepcopy(initial_flags or {})
        self.reset(self.start_scene_id)

    def reset(self, start_scene_id: str | None = None):
        sid = str(start_scene_id if start_scene_id is not None else (self.start_scene_id or self.entry_scene_id)).strip()
        self.current_scene_id: str = sid
        self.line_index: int = 0
        self.flags: dict[str, Any] = copy.deepcopy(self.initial_flags)
        self.history: list[dict[str, Any]] = []
        self.warnings: list[str] = []
        self.broken_targets_hit: list[str] = []
        self.trigger_log: list[str] = []
        self.finished: bool = not bool(self.current_scene_id and self.current_scene_id in self.nodes_by_id)
        if not self.finished:
            self._enter_scene(self.current_scene_id, line_idx=0)

    def _enter_scene(self, scene_id: str, *, line_idx: int = 0):
        self.current_scene_id = scene_id
        self.line_index = max(0, line_idx)
        node = self.nodes_by_id[scene_id]
        raw_scene = node.get("raw") or {}
        trig = raw_scene.get("trigger")
        if isinstance(trig, dict):
            hook = str(trig.get("hook") or "")
            if hook:
                self.flags[f"visited:{scene_id}"] = True
                self.flags[f"trigger:{hook}"] = True
                self.trigger_log.append(f"{scene_id}: {hook}")
        elif isinstance(trig, str) and trig.strip():
            self.flags[f"trigger:{trig.strip()}"] = True
            self.trigger_log.append(f"{scene_id}: {trig.strip()}")
        for tr in self.triggers:
            target = str(tr.get("scene_id") or tr.get("target") or "").strip()
            if target == scene_id:
                tid = str(tr.get("id") or tr.get("hook") or "trigger")
                self.flags[f"trigger:{tid}"] = True
                self.trigger_log.append(f"trigger[{tid}] -> {scene_id}")
        self._collect_current_line_warnings()

    def _current_line_obj(self) -> dict[str, Any] | None:
        if self.finished or self.current_scene_id not in self.nodes_by_id:
            return None
        lines = self.nodes_by_id[self.current_scene_id].get("lines") or []
        if 0 <= self.line_index < len(lines):
            ln = lines[self.line_index]
            return ln if isinstance(ln, dict) else None
        return None

    def _collect_current_line_warnings(self):
        line = self._current_line_obj()
        if line is None:
            return
        body = line.get("body") if "body" in line else line.get("text")
        if isinstance(body, dict):
            missing = [lang for lang in LANGUAGES if not str(body.get(lang, "")).strip()]
            if missing:
                msg = f"{self.current_scene_id}[{self.line_index}]: missing {', '.join(missing).upper()} dialogue text"
                if msg not in self.warnings:
                    self.warnings.append(msg)
        for cidx, ch in enumerate(line.get("choices") or []):
            if not isinstance(ch, dict):
                continue
            target = str(
                ch.get("next_scene_id")
                if "next_scene_id" in ch
                else (ch.get("next_node") if "next_node" in ch else ch.get("target_id", ""))
            or "").strip()
            markers = self.nodes_by_id[self.current_scene_id].get("markers") or set()
            if target and target != "end" and target not in self.nodes_by_id and target not in markers:
                msg = f"{self.current_scene_id}[{self.line_index}]: broken choice target '{target}'"
                if msg not in self.warnings:
                    self.warnings.append(msg)

    def current_view(self, language: str = "ar") -> dict[str, Any]:
        lang = language if language in LANGUAGES else "en"
        if self.finished or self.current_scene_id not in self.nodes_by_id:
            return {
                "scene_id": self.current_scene_id,
                "line_index": self.line_index,
                "total_lines": 0,
                "language": lang,
                "rtl": lang == "ar",
                "speaker": "",
                "text": "[End of Scene / Playtest Complete]",
                "missing_langs": [],
                "choices": [],
                "finished": True,
                "flags": copy.deepcopy(self.flags),
                "warnings": list(self.warnings),
                "broken_targets_hit": list(self.broken_targets_hit),
                "trigger_log": list(self.trigger_log),
                "history": list(self.history),
            }

        node = self.nodes_by_id[self.current_scene_id]
        lines = node.get("lines") or []
        markers = node.get("markers") or set()
        line = self._current_line_obj() or {}
        speaker_obj = line.get("speaker")
        if isinstance(speaker_obj, dict):
            speaker = str(speaker_obj.get(lang) or speaker_obj.get("en") or "").strip()
        else:
            speaker = str(speaker_obj or "").strip()

        body_obj = line.get("body") if "body" in line else line.get("text")
        missing_langs: list[str] = []
        if isinstance(body_obj, dict):
            missing_langs = [code for code in LANGUAGES if not str(body_obj.get(code, "")).strip()]
            body_text = str(body_obj.get(lang) or "").strip()
            if not body_text:
                fallback = str(body_obj.get("en") or body_obj.get("ar") or body_obj.get("ja") or "").strip()
                body_text = f"[MISSING {lang.upper()}] {fallback}".strip()
        else:
            body_text = str(body_obj or "").strip()

        choices_out: list[dict[str, Any]] = []
        for idx, ch in enumerate(line.get("choices") or []):
            if not isinstance(ch, dict):
                continue
            cid = str(ch.get("choice_id") or ch.get("id") or f"choice_{idx}").strip()
            lbl_obj = ch.get("label")
            if isinstance(lbl_obj, dict):
                lbl_missing = [code for code in LANGUAGES if not str(lbl_obj.get(code, "")).strip()]
                lbl = str(lbl_obj.get(lang) or lbl_obj.get("en") or cid).strip()
                if not str(lbl_obj.get(lang, "")).strip():
                    lbl = f"[MISSING {lang.upper()}] {lbl}"
            else:
                lbl_missing = []
                lbl = str(lbl_obj or cid).strip()
            target = str(
                ch.get("next_scene_id")
                if "next_scene_id" in ch
                else (ch.get("next_node") if "next_node" in ch else ch.get("target_id", ""))
            or "").strip()
            valid_target = (not target) or (target == "end") or (target in self.nodes_by_id) or (target in markers)
            choices_out.append({
                "index": idx,
                "choice_id": cid,
                "label": lbl,
                "target": target,
                "valid_target": valid_target,
                "missing_langs": lbl_missing,
            })

        return {
            "scene_id": self.current_scene_id,
            "line_index": self.line_index,
            "total_lines": len(lines),
            "language": lang,
            "rtl": lang == "ar",
            "speaker": speaker,
            "text": body_text,
            "missing_langs": missing_langs,
            "choices": choices_out,
            "finished": False,
            "flags": copy.deepcopy(self.flags),
            "warnings": list(self.warnings),
            "broken_targets_hit": list(self.broken_targets_hit),
            "trigger_log": list(self.trigger_log),
            "history": list(self.history),
        }

    def advance(self, language: str = "ar") -> dict[str, Any]:
        if self.finished:
            return self.current_view(language)
        node = self.nodes_by_id[self.current_scene_id]
        lines = node.get("lines") or []
        self.history.append({
            "action": "advance",
            "scene_id": self.current_scene_id,
            "line_index": self.line_index,
        })
        if self.line_index + 1 < len(lines):
            self.line_index += 1
            self._collect_current_line_warnings()
        else:
            raw = node.get("raw") or {}
            next_sid = str(raw.get("next_scene_id") or raw.get("next_node") or "").strip()
            if next_sid and next_sid in self.nodes_by_id:
                self._enter_scene(next_sid, line_idx=0)
            else:
                self.finished = True
        return self.current_view(language)

    def choose(self, choice_ref: str | int, language: str = "ar") -> dict[str, Any]:
        if self.finished:
            return self.current_view(language)
        line = self._current_line_obj() or {}
        raw_choices = [c for c in (line.get("choices") or []) if isinstance(c, dict)]
        chosen: dict[str, Any] | None = None
        if isinstance(choice_ref, int) and not isinstance(choice_ref, bool):
            if 0 <= choice_ref < len(raw_choices):
                chosen = raw_choices[choice_ref]
        else:
            cref = str(choice_ref).strip()
            for idx, ch in enumerate(raw_choices):
                cid = str(ch.get("choice_id") or ch.get("id") or f"choice_{idx}").strip()
                if cid == cref:
                    chosen = ch
                    break
        _require(chosen is not None, f"Choice {choice_ref!r} not found at {self.current_scene_id}[{self.line_index}]")

        cid = str(chosen.get("choice_id") or chosen.get("id") or "choice").strip()
        # Apply tracked choice flags / effects cleanly
        if chosen.get("set_flag"):
            self.flags[str(chosen["set_flag"])] = True
        if chosen.get("flag"):
            self.flags[str(chosen["flag"])] = True
        if isinstance(chosen.get("flags"), dict):
            for fk, fv in chosen["flags"].items():
                self.flags[str(fk)] = fv
        self.flags[f"choice:{self.current_scene_id}:{cid}"] = True

        target = str(
            chosen.get("next_scene_id")
            if "next_scene_id" in chosen
            else (chosen.get("next_node") if "next_node" in chosen else chosen.get("target_id", ""))
        or "").strip()
        self.history.append({
            "action": "choose",
            "scene_id": self.current_scene_id,
            "line_index": self.line_index,
            "choice_id": cid,
            "target": target,
        })

        node = self.nodes_by_id[self.current_scene_id]
        markers = node.get("markers") or set()
        if not target or target == "end":
            self.finished = True
        elif target in self.nodes_by_id:
            self._enter_scene(target, line_idx=0)
        elif target in markers:
            raw_markers = (node.get("raw") or {}).get("markers") or []
            mtick = next((int(m.get("tick", 0)) for m in raw_markers if isinstance(m, dict) and m.get("id") == target), 0)
            lines = node.get("lines") or []
            target_idx = next(
                (i for i, ln in enumerate(lines) if isinstance(ln, dict) and int(ln.get("start_tick", 0)) >= mtick),
                self.line_index,
            )
            self.line_index = target_idx
            self._collect_current_line_warnings()
        else:
            self.broken_targets_hit.append(target)
            msg = f"BROKEN_BRANCH_TARGET: '{cid}' points to missing scene/marker '{target}'"
            if msg not in self.warnings:
                self.warnings.append(msg)
            self.finished = True
        return self.current_view(language)


def simulate_story_progression(source: StudioProject | dict[str, Any] | str | os.PathLike,
                               *,
                               start_scene_id: str | None = None,
                               actions: list[Any] | tuple[Any, ...] = (),
                               triggers_source: Any = None,
                               initial_flags: dict[str, Any] | None = None,
                               language: str = "ar") -> dict[str, Any]:
    """Run a scripted playtest sequence over story_pack.json or StudioProject scenes and collect branch/warning telemetry."""
    sim = StoryPlaytestSimulator(
        source,
        start_scene_id=start_scene_id,
        triggers_source=triggers_source,
        initial_flags=initial_flags,
    )
    visited = [sim.current_scene_id] if not sim.finished and sim.current_scene_id else []
    for step in actions:
        if isinstance(step, str):
            if step == "advance":
                view = sim.advance(language=language)
            else:
                view = sim.choose(step, language=language)
        elif isinstance(step, dict):
            if "choose" in step:
                view = sim.choose(step["choose"], language=language)
            elif "jump" in step:
                sid = str(step["jump"]).strip()
                _require(sid in sim.nodes_by_id, f"Unknown jump scene '{sid}'")
                sim._enter_scene(sid, line_idx=0)
                view = sim.current_view(language=language)
            else:
                view = sim.advance(language=language)
        else:
            view = sim.advance(language=language)
        if view.get("scene_id") and (not visited or visited[-1] != view["scene_id"]):
            visited.append(view["scene_id"])

    final_view = sim.current_view(language=language)
    return {
        "ok": True,
        "visited_scenes": visited,
        "flags": final_view["flags"],
        "warnings": final_view["warnings"],
        "broken_targets_hit": final_view["broken_targets_hit"],
        "trigger_log": final_view["trigger_log"],
        "history": final_view["history"],
        "finished": final_view["finished"],
        "current_view": final_view,
        "graph_valid": bool(sim.graph_analysis.get("valid", True)),
    }


KIT_PALETTE_SLOTS: tuple[tuple[str, str], ...] = (
    ("home_primary", "Home Primary"),
    ("home_trim", "Home Trim"),
    ("away_primary", "Away Primary"),
    ("away_trim", "Away Trim"),
    ("gk_primary", "Goalkeeper Primary"),
    ("gk_trim", "Goalkeeper Trim"),
    ("emblem_accent", "Emblem / Accent"),
)


CLASSIC_TEAM_KIT_PRESETS: tuple[dict[str, Any], ...] = (
    {
        "id": "nankatsu_blue",
        "label_en": "Nankatsu / Majid Classic Blue",
        "label_ar": "طقم ماجد الكلاسيكي الأزرق",
        "label_ja": "南葛クラシックブルー",
        "home_primary": "#1E6BD6",
        "home_trim": "#FFFFFF",
        "away_primary": "#F2F5FA",
        "away_trim": "#1E6BD6",
        "gk_primary": "#F5A623",
        "gk_trim": "#16202C",
        "emblem_accent": "#FFD166",
    },
    {
        "id": "toho_black",
        "label_en": "Toho / Bassam Midnight Black",
        "label_ar": "طقم بسام الأسود الكلاسيكي",
        "label_ja": "東邦ミッドナイトブラック",
        "home_primary": "#1A1E29",
        "home_trim": "#F8FAFC",
        "away_primary": "#E2E8F0",
        "away_trim": "#1A1E29",
        "gk_primary": "#2A9D8F",
        "gk_trim": "#FFFFFF",
        "emblem_accent": "#E63946",
    },
    {
        "id": "shutetsu_red",
        "label_en": "Shutetsu / Crimson Striker",
        "label_ar": "طقم المهاجم القرمزي",
        "label_ja": "修哲クリムゾンレッド",
        "home_primary": "#C1121F",
        "home_trim": "#FFFFFF",
        "away_primary": "#FFFFFF",
        "away_trim": "#C1121F",
        "gk_primary": "#264653",
        "gk_trim": "#FFD166",
        "emblem_accent": "#FFD166",
    },
    {
        "id": "musashi_teal",
        "label_en": "Musashi / Mazen Royal Teal",
        "label_ar": "طقم مازن الفيروزي",
        "label_ja": "武蔵ロイヤルティール",
        "home_primary": "#14746F",
        "home_trim": "#FFFFFF",
        "away_primary": "#F4F1DE",
        "away_trim": "#14746F",
        "gk_primary": "#6A4C93",
        "gk_trim": "#FFFFFF",
        "emblem_accent": "#F4A261",
    },
    {
        "id": "brazil_gold",
        "label_en": "Brazil / Seleção Gold & Green",
        "label_ar": "طقم البرازيل الذهبي والأخضر",
        "label_ja": "ブラジル・カナリアゴールド",
        "home_primary": "#F4C430",
        "home_trim": "#0B6E4F",
        "away_primary": "#1446A0",
        "away_trim": "#FFFFFF",
        "gk_primary": "#1D3557",
        "gk_trim": "#F1FAEE",
        "emblem_accent": "#0B6E4F",
    },
    {
        "id": "custom",
        "label_en": "Custom Team Kit Palette",
        "label_ar": "ألوان طقم مخصصة",
        "label_ja": "カスタムユニフォーム配色",
        "home_primary": "#1E6BD6",
        "home_trim": "#FFFFFF",
        "away_primary": "#F2F5FA",
        "away_trim": "#1E6BD6",
        "gk_primary": "#F5A623",
        "gk_trim": "#16202C",
        "emblem_accent": "#FFD166",
    },
)


def parse_hex_rgb(value: Any, label: str = "color") -> tuple[str, dict[str, int], int]:
    """Parse `#RRGGBB`, `#RRGGBBAA`, `RRGGBB`, or `{r,g,b}` into `(#RRGGBB, {r,g,b}, uint32_rrggbbaa)`."""
    if isinstance(value, dict):
        rgb = _validate_rgb_dict(value, label)
        r, g, b = rgb["r"], rgb["g"], rgb["b"]
        return f"#{r:02X}{g:02X}{b:02X}", rgb, (r << 24) | (g << 16) | (b << 8) | 0xFF
    if isinstance(value, int) and not isinstance(value, bool):
        u = _integer(value, 0, UINT32_MAX, label)
        r = (u >> 24) & 0xFF
        g = (u >> 16) & 0xFF
        b = (u >> 8) & 0xFF
        return f"#{r:02X}{g:02X}{b:02X}", {"r": r, "g": g, "b": b}, u
    _require(isinstance(value, str), f"{label}: expected #RRGGBB hex string or RGB object")
    raw = value.strip()
    if raw.startswith("#"):
        raw = raw[1:]
    _require(re.fullmatch(r"[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?", raw) is not None,
             f"{label}: expected #RRGGBB or #RRGGBBAA hex color, got {value!r}")
    r = int(raw[0:2], 16)
    g = int(raw[2:4], 16)
    b = int(raw[4:6], 16)
    a = int(raw[6:8], 16) if len(raw) == 8 else 0xFF
    return f"#{r:02X}{g:02X}{b:02X}", {"r": r, "g": g, "b": b}, (r << 24) | (g << 16) | (b << 8) | a


def evaluate_kit_contrast_ratio(rgb1: dict[str, int], rgb2: dict[str, int]) -> float:
    """Compute WCAG 2.1 contrast ratio between two `{r, g, b}` colors (1.0 .. 21.0)."""
    def _lin(ch: int) -> float:
        s = max(0.0, min(1.0, ch / 255.0))
        return s / 12.92 if s <= 0.03928 else ((s + 0.055) / 1.055) ** 2.4

    def _lum(rgb: dict[str, int]) -> float:
        return 0.2126 * _lin(rgb["r"]) + 0.7152 * _lin(rgb["g"]) + 0.0722 * _lin(rgb["b"])

    l1 = _lum(rgb1)
    l2 = _lum(rgb2)
    hi, lo = max(l1, l2), min(l1, l2)
    return round((hi + 0.05) / (lo + 0.05), 2)


def validate_team_kit_palette(kit_config: dict[str, Any] | str | None = None) -> dict[str, Any]:
    """Validate Home/Away/GK/Emblem kit palette colors, compute contrast telemetry, and emit Classic-safe schemas."""
    defaults = CLASSIC_TEAM_KIT_PRESETS[0]
    if kit_config is None:
        raw: dict[str, Any] = {"preset": defaults["id"]}
    elif isinstance(kit_config, str):
        raw = {"preset": kit_config.strip() or defaults["id"]}
    else:
        _require(isinstance(kit_config, dict), "kit_config must be a preset string or mapping")
        raw = dict(kit_config)

    preset_id = str(raw.get("preset", "custom") or "custom").strip()
    preset_spec = next((p for p in CLASSIC_TEAM_KIT_PRESETS if p["id"] == preset_id), None)
    base = preset_spec if preset_spec is not None else defaults

    hex_map: dict[str, str] = {}
    rgb_map: dict[str, dict[str, int]] = {}
    u32_map: dict[str, int] = {}
    for slot_key, _ in KIT_PALETTE_SLOTS:
        src_val = raw.get(slot_key, base[slot_key])
        hx, rgb, u32 = parse_hex_rgb(src_val, slot_key)
        hex_map[slot_key] = hx
        rgb_map[slot_key] = rgb
        u32_map[slot_key] = u32

    contrasts = {
        "home_trim": evaluate_kit_contrast_ratio(rgb_map["home_primary"], rgb_map["home_trim"]),
        "away_trim": evaluate_kit_contrast_ratio(rgb_map["away_primary"], rgb_map["away_trim"]),
        "gk_trim": evaluate_kit_contrast_ratio(rgb_map["gk_primary"], rgb_map["gk_trim"]),
        "home_vs_away": evaluate_kit_contrast_ratio(rgb_map["home_primary"], rgb_map["away_primary"]),
        "home_vs_gk": evaluate_kit_contrast_ratio(rgb_map["home_primary"], rgb_map["gk_primary"]),
    }

    warnings: list[str] = []
    if contrasts["home_trim"] < 3.0:
        warnings.append(f"Home kit primary/trim contrast {contrasts['home_trim']}:1 is below 3.0:1 readability threshold")
    if contrasts["away_trim"] < 3.0:
        warnings.append(f"Away kit primary/trim contrast {contrasts['away_trim']}:1 is below 3.0:1 readability threshold")
    if contrasts["gk_trim"] < 3.0:
        warnings.append(f"Goalkeeper primary/trim contrast {contrasts['gk_trim']}:1 is below 3.0:1 readability threshold")
    if contrasts["home_vs_away"] < 2.0:
        warnings.append(f"Home vs Away primary kits clash on pitch ({contrasts['home_vs_away']}:1 < 2.0:1)")
    if contrasts["home_vs_gk"] < 1.8:
        warnings.append(f"Home vs Goalkeeper primary kits may look too similar ({contrasts['home_vs_gk']}:1 < 1.8:1)")

    return {
        "ok": True,
        "preset": preset_spec["id"] if preset_spec is not None else "custom",
        "hex": hex_map,
        "rgb": rgb_map,
        "character_kit_palette": u32_map,
        "lineup_colors": {
            "primary_rgb": dict(rgb_map["home_primary"]),
            "secondary_rgb": dict(rgb_map["home_trim"]),
        },
        "contrasts": contrasts,
        "contrast_ok": not warnings,
        "warnings": warnings,
        "summary": (
            f"Kit '{preset_spec['id'] if preset_spec else 'custom'}': "
            f"Home {hex_map['home_primary']}/{hex_map['home_trim']} ({contrasts['home_trim']}:1) · "
            f"Away {hex_map['away_primary']}/{hex_map['away_trim']} · "
            f"GK {hex_map['gk_primary']}/{hex_map['gk_trim']}"
            + (f" · {len(warnings)} contrast warning(s)" if warnings else " · Contrast PASS")
        ),
    }


def extract_team_kit_palette(project: StudioProject | None = None,
                             *,
                             team_lineup: dict[str, Any] | None = None) -> dict[str, Any]:
    """Read team kit palette from CharacterCatalog.kit_palette and optional TeamLineup primary/secondary RGB."""
    raw: dict[str, Any] = {}
    if project is not None:
        for ch in project.characters.to_dict().get("characters", []):
            kp = ch.get("kit_palette") or {}
            if any(k in kp for k, _ in KIT_PALETTE_SLOTS):
                for k, _ in KIT_PALETTE_SLOTS:
                    if k in kp:
                        raw[k] = kp[k]
                break
    if team_lineup is not None:
        if "primary_rgb" in team_lineup and "home_primary" not in raw:
            raw["home_primary"] = team_lineup["primary_rgb"]
        if "secondary_rgb" in team_lineup and "home_trim" not in raw:
            raw["home_trim"] = team_lineup["secondary_rgb"]
    return validate_team_kit_palette(raw if raw else "nankatsu_blue")


def apply_team_kit_palette_to_project(project: StudioProject,
                                      kit_config: dict[str, Any] | str,
                                      *,
                                      team_lineup: dict[str, Any] | None = None,
                                      actor_ids: list[int] | tuple[int, ...] | None = None) -> dict[str, Any]:
    """Validate and apply Team Kit Palette cleanly to CharacterCatalog (`kit_palette`) and TeamLineup RGBs."""
    validated_kit = validate_team_kit_palette(kit_config)
    updated_lineup = copy.deepcopy(team_lineup) if team_lineup is not None else default_team_lineup()
    updated_lineup["primary_rgb"] = dict(validated_kit["lineup_colors"]["primary_rgb"])
    updated_lineup["secondary_rgb"] = dict(validated_kit["lineup_colors"]["secondary_rgb"])
    updated_lineup = validate_team_lineup(updated_lineup)

    cat = project.characters.to_dict()
    chars = list(cat.get("characters", []))
    target_set = {int(a) for a in actor_ids} if actor_ids is not None else None
    updated_ids: list[int] = []
    for ch in chars:
        cid = int(ch["id"])
        if target_set is None or cid in target_set:
            pal = dict(ch.get("kit_palette") or {})
            pal.update(validated_kit["character_kit_palette"])
            ch["kit_palette"] = pal
            updated_ids.append(cid)

    if not chars and actor_ids:
        for aid in actor_ids:
            prof = new_character(int(aid))
            prof["names"] = {"en": f"Actor #{aid}", "ar": f"لاعب #{aid}", "ja": f"選手{aid}"}
            prof["kit_palette"] = dict(validated_kit["character_kit_palette"])
            chars.append(prof)
            updated_ids.append(int(aid))

    project.characters = CharacterCatalog.from_dict({"version": 1, "characters": chars})
    return {
        "ok": True,
        "kit": validated_kit,
        "team_lineup": updated_lineup,
        "updated_actor_ids": updated_ids,
    }


def inspect_custom_sprite_portrait_pack(project: StudioProject | None = None,
                                        asset_root: str | Path = ".",
                                        *,
                                        pack_dir: str | Path | None = None) -> dict[str, Any]:
    """Batch-inspect portrait/sprite PNG dimensions, alpha/indexed status, alignment, and orphan asset files."""
    asset_builder = _import_tool_sibling("classic_asset_pack_builder")
    root = Path(asset_root).absolute()
    _reject_links(root)
    pdir = Path(pack_dir).absolute() if pack_dir is not None else None
    if pdir is not None:
        _reject_links(pdir)

    findings: list[dict[str, Any]] = []
    inspected_assets: list[dict[str, Any]] = []
    referenced_rels: set[str] = set()

    if project is not None:
        base_health = analyze_mod_asset_health(project, root, pack_dir=pdir)
        for f in base_health["findings"]:
            findings.append(dict(f))
        for profile in project.characters.to_dict().get("characters", []):
            for rel in (profile.get("portraits") or {}).values():
                if rel:
                    referenced_rels.add(str(rel).replace("\\", "/"))
            for clip in (profile.get("field_clips") or {}).values():
                for rel in (clip.get("frames") or []):
                    if rel:
                        referenced_rels.add(str(rel).replace("\\", "/"))
            for rel in (profile.get("cinema_layers") or {}).values():
                if rel:
                    referenced_rels.add(str(rel).replace("\\", "/"))
            for mv in (profile.get("special_moves") or {}).values():
                for rel in mv.values():
                    if rel:
                        referenced_rels.add(str(rel).replace("\\", "/"))
        for sc_doc in project.scenes:
            sc = sc_doc.to_dict()
            for field_name in ("backdrop",):
                if sc.get(field_name):
                    referenced_rels.add(str(sc[field_name]).replace("\\", "/"))
            for layer_key in ("backdrop_layers", "actors"):
                for entry in (sc.get(layer_key) or []):
                    for k in ("asset", "portrait"):
                        if isinstance(entry, dict) and entry.get(k):
                            referenced_rels.add(str(entry[k]).replace("\\", "/"))

    staged = dict(getattr(project, "_staged_assets", None) or {}) if project is not None else {}

    def _has_trns_chunk(raw: bytes) -> bool:
        off = 8
        while off + 12 <= len(raw):
            ln, tag = struct.unpack_from(">I4s", raw, off)
            if tag == b"tRNS":
                return True
            if tag == b"IEND":
                break
            off += 12 + ln
        return False

    disk_pngs: dict[str, Path] = {}
    scan_bases = [pdir] if pdir is not None and pdir.is_dir() else [root]
    for base in scan_bases:
        for folder_name in ("assets", "portraits", "sprites"):
            sub = base / folder_name
            if not sub.is_dir():
                continue
            for fp in sorted(sub.rglob("*.png"), key=lambda p: p.as_posix()):
                _reject_links(fp)
                rel = fp.relative_to(base).as_posix()
                disk_pngs.setdefault(rel, fp)

    all_png_rels = sorted(
        {rel for rel in referenced_rels if rel.lower().endswith(".png")}
        | {rel for rel in staged if rel.lower().endswith(".png")}
        | set(disk_pngs)
    )

    orphan_files: list[str] = []
    for rel in all_png_rels:
        raw: bytes | None = None
        if rel in staged:
            raw = bytes(staged[rel])
        elif rel in disk_pngs:
            raw = disk_pngs[rel].read_bytes()
        else:
            for base in (root, pdir):
                if base is None:
                    continue
                cand = (base / rel).resolve()
                if cand.is_relative_to(base.resolve()) and cand.is_file():
                    raw = cand.read_bytes()
                    break

        is_ref = (not referenced_rels) or (rel in referenced_rels)
        if referenced_rels and rel not in referenced_rels and rel in disk_pngs:
            orphan_files.append(rel)
            findings.append({
                "severity": "warning",
                "code": "ORPHAN_ASSET",
                "path": rel,
                "message": f"Unreferenced PNG asset '{rel}' on disk (orphan sprite/portrait)",
            })

        if raw is None:
            continue
        try:
            info = asset_builder.inspect_png(raw)
        except (ValueError, OSError) as exc:
            inspected_assets.append({
                "path": rel,
                "valid": False,
                "width": 0,
                "height": 0,
                "color_type": -1,
                "bit_depth": 0,
                "indexed": False,
                "transparent": False,
                "referenced": is_ref,
                "status": "ERROR",
            })
            if not any(f.get("path") == rel and f.get("code") == "ASSET_CORRUPT_PNG" for f in findings):
                findings.append({
                    "severity": "error",
                    "code": "ASSET_CORRUPT_PNG",
                    "path": rel,
                    "message": f"Corrupt PNG '{rel}': {exc}",
                })
            continue

        indexed = info.color_type == 3
        transparent = info.color_type in (4, 6) or _has_trns_chunk(raw)
        asset_status = "OK"
        if info.width % 8 != 0 or info.height % 8 != 0:
            asset_status = "WARN"
            findings.append({
                "severity": "warning",
                "code": "TILE_ALIGNMENT_WARN",
                "path": rel,
                "message": f"'{rel}' is {info.width}x{info.height} (not aligned to 8px NES tile grid)",
            })
        if info.width > 512 or info.height > 512:
            asset_status = "WARN"
            findings.append({
                "severity": "warning",
                "code": "OVERSIZED_CLASSIC_ASSET",
                "path": rel,
                "message": f"'{rel}' dimensions {info.width}x{info.height} exceed recommended 512x512 Classic envelope",
            })
        if not transparent and not indexed:
            asset_status = "WARN"
            findings.append({
                "severity": "warning",
                "code": "OPAQUE_NO_ALPHA_WARN",
                "path": rel,
                "message": f"'{rel}' has color_type={info.color_type} without alpha/tRNS or indexed palette",
            })
        if rel in orphan_files and asset_status == "OK":
            asset_status = "WARN"

        inspected_assets.append({
            "path": rel,
            "valid": True,
            "width": info.width,
            "height": info.height,
            "color_type": info.color_type,
            "bit_depth": info.bit_depth,
            "indexed": indexed,
            "transparent": transparent,
            "referenced": is_ref,
            "status": asset_status,
        })

    error_count = sum(1 for f in findings if f.get("severity") == "error")
    warning_count = sum(1 for f in findings if f.get("severity") == "warning")
    summary = (
        f"Sprite/Portrait Pack Inspector: {len(inspected_assets)} PNG(s) checked · "
        f"{error_count} error(s), {warning_count} warning(s), {len(orphan_files)} orphan(s)."
    )
    lines = [summary]
    for f in findings[:30]:
        lines.append(f"[{f.get('severity', 'info').upper()}:{f.get('code', '')}] {f.get('path', '')}: {f.get('message', '')}")

    return {
        "ok": error_count == 0,
        "valid": error_count == 0,
        "checked_count": len(inspected_assets),
        "referenced_count": len(referenced_rels),
        "orphan_files": orphan_files,
        "assets": inspected_assets,
        "findings": findings,
        "error_count": error_count,
        "warning_count": warning_count,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES: tuple[dict[str, Any], ...] = (
    {
        "stage_id": 0,
        "opponent_team_id": 2,
        "rival_name": {"en": "Shutetsu", "ar": "شوتيتسو (فريق وليد)", "ja": "修哲小"},
        "difficulty_preset": "original",
        "unlock_condition": "start",
        "unlock_after_stage_id": None,
        "half_length_ticks": 180,
        "tie_policy": "extra_time_and_penalties",
        "cutscene_id": "",
    },
    {
        "stage_id": 1,
        "opponent_team_id": 5,
        "rival_name": {"en": "Musashi", "ar": "موساشي (مازن)", "ja": "武蔵"},
        "difficulty_preset": "story",
        "unlock_condition": "win_previous",
        "unlock_after_stage_id": 0,
        "half_length_ticks": 180,
        "tie_policy": "extra_time_and_penalties",
        "cutscene_id": "",
    },
    {
        "stage_id": 2,
        "opponent_team_id": 8,
        "rival_name": {"en": "Furano", "ar": "فورانو (رعد)", "ja": "ふらの"},
        "difficulty_preset": "original",
        "unlock_condition": "win_previous",
        "unlock_after_stage_id": 1,
        "half_length_ticks": 180,
        "tie_policy": "extra_time_and_penalties",
        "cutscene_id": "",
    },
    {
        "stage_id": 3,
        "opponent_team_id": 12,
        "rival_name": {"en": "Toho Academy", "ar": "أكاديمية توهو (بسام)", "ja": "東邦学園"},
        "difficulty_preset": "hard",
        "unlock_condition": "win_previous",
        "unlock_after_stage_id": 2,
        "half_length_ticks": 180,
        "tie_policy": "extra_time_and_penalties",
        "cutscene_id": "",
    },
    {
        "stage_id": 4,
        "opponent_team_id": 31,
        "rival_name": {"en": "Brazil Youth", "ar": "منتخب البرازيل للشباب", "ja": "ブラジルユース"},
        "difficulty_preset": "hard",
        "unlock_condition": "win_previous",
        "unlock_after_stage_id": 3,
        "half_length_ticks": 180,
        "tie_policy": "extra_time_and_penalties",
        "cutscene_id": "",
    },
)


def validate_campaign_schedule_graph(stages: list[dict[str, Any]] | tuple[dict[str, Any], ...],
                                     *,
                                     entry_stage_id: int | None = None) -> dict[str, Any]:
    """Validate campaign bracket progression graph for duplicate stage IDs, broken prerequisites, cycles, and unreachable stages."""
    _require(isinstance(stages, (list, tuple)) and len(stages) > 0, "Campaign schedule must contain at least one stage")
    errors: list[dict[str, Any]] = []
    warnings: list[dict[str, Any]] = []
    normalized: list[dict[str, Any]] = []
    seen_ids: set[int] = set()

    def _emit(target_list: list[dict[str, Any]], code: str, stage_id: int | None, msg: str):
        target_list.append({"code": code, "stage_id": stage_id, "message": msg})

    for idx, raw in enumerate(stages):
        _require(isinstance(raw, dict), f"Stage entry[{idx}] must be an object")
        sid = _integer(raw.get("stage_id"), 0, 33, f"stages[{idx}].stage_id")
        if sid in seen_ids:
            _emit(errors, "DUPLICATE_STAGE_ID", sid, f"Duplicate stage_id #{sid} in campaign schedule")
        seen_ids.add(sid)

        opp_id = _integer(raw.get("opponent_team_id", (sid + 2) % 64), 0, 63, f"stage[{sid}].opponent_team_id")
        rival_raw = raw.get("rival_name")
        if isinstance(rival_raw, dict):
            rival_name = _text(copy.deepcopy(rival_raw), partial=True)
            missing_langs = [lang for lang in LANGUAGES if not rival_name[lang].strip()]
            if missing_langs:
                _emit(warnings, "MISSING_RIVAL_LANG", sid,
                      f"Stage #{sid} rival_name missing {', '.join(missing_langs).upper()}")
        else:
            label = str(rival_raw or f"Stage #{sid} Rival").strip()
            rival_name = {"en": label, "ar": label, "ja": label}

        diff = str(raw.get("difficulty_preset", "original") or "original").strip().lower()
        _enum(diff, ("original", "story", "hard", "custom"), f"stage[{sid}].difficulty_preset")
        unlock_cond = str(raw.get("unlock_condition", "start" if idx == 0 else "win_previous") or "win_previous").strip()
        _require(bool(unlock_cond) and len(unlock_cond) <= 64, f"stage[{sid}].unlock_condition must be 1..64 chars")

        prereq_raw = raw.get("unlock_after_stage_id")
        prereq = None if prereq_raw in (None, "") else _integer(prereq_raw, 0, 33, f"stage[{sid}].unlock_after_stage_id")

        half_ticks = _integer(raw.get("half_length_ticks", 180), 1, 3600, f"stage[{sid}].half_length_ticks")
        tie_pol = str(raw.get("tie_policy", "extra_time_and_penalties") or "extra_time_and_penalties").strip()
        _enum(tie_pol, TIE_POLICIES, f"stage[{sid}].tie_policy")
        cutscene_id = str(raw.get("cutscene_id", "") or "").strip()

        normalized.append({
            "stage_id": sid,
            "opponent_team_id": opp_id,
            "rival_name": rival_name,
            "difficulty_preset": diff,
            "unlock_condition": unlock_cond,
            "unlock_after_stage_id": prereq,
            "half_length_ticks": half_ticks,
            "tie_policy": tie_pol,
            "cutscene_id": cutscene_id,
        })

    by_id = {st["stage_id"]: st for st in normalized}
    roots = [st["stage_id"] for st in normalized if st["unlock_after_stage_id"] is None]
    eff_entry = entry_stage_id if entry_stage_id is not None else (roots[0] if roots else normalized[0]["stage_id"])
    if eff_entry not in by_id:
        _emit(errors, "BROKEN_ENTRY_STAGE", eff_entry, f"Entry stage #{eff_entry} does not exist")

    adj: dict[int, list[int]] = {sid: [] for sid in by_id}
    for st in normalized:
        sid = st["stage_id"]
        pre = st["unlock_after_stage_id"]
        if pre is None:
            continue
        if pre == sid:
            _emit(errors, "SELF_UNLOCK_LOOP", sid, f"Stage #{sid} cannot unlock after itself")
        elif pre not in by_id:
            _emit(errors, "BROKEN_UNLOCK_TARGET", sid, f"Stage #{sid} requires missing prerequisite stage #{pre}")
        else:
            adj[pre].append(sid)

    # Cycle detection via DFS color states (0=unvisited, 1=visiting, 2=done)
    color: dict[int, int] = {sid: 0 for sid in by_id}
    cycle_nodes: set[int] = set()

    def _dfs(u: int):
        color[u] = 1
        for v in adj.get(u, ()):
            if color[v] == 1:
                cycle_nodes.add(v)
                _emit(errors, "CYCLE_DETECTED", v, f"Cycle detected in campaign unlock chain involving stage #{v}")
            elif color[v] == 0:
                _dfs(v)
        color[u] = 2

    for sid in by_id:
        if color[sid] == 0:
            _dfs(sid)

    # Reachability BFS from root stages (and eff_entry if no cycle blocks entry)
    reachable: set[int] = set()
    queue = list(roots) if roots else ([eff_entry] if eff_entry in by_id else [])
    for qid in queue:
        if qid not in reachable and qid not in cycle_nodes:
            reachable.add(qid)
    head = 0
    while head < len(queue):
        cur = queue[head]
        head += 1
        for nxt in adj.get(cur, ()):
            if nxt not in reachable:
                reachable.add(nxt)
                queue.append(nxt)

    unreachable_ids = sorted(sid for sid in by_id if sid not in reachable)
    for uid in unreachable_ids:
        _emit(errors, "UNREACHABLE_STAGE", uid, f"Stage #{uid} is unreachable from root campaign stages")

    # Convert cleanly into valid Classic stage_overrides entries
    stage_overrides: list[dict[str, Any]] = []
    scale_by_diff = {"story": 9000, "original": 10000, "hard": 12500, "custom": 11000}
    ht_by_diff = {"story": 150, "original": 100, "hard": 65, "custom": 100}
    xp_by_diff = {"story": 14000, "original": 10000, "hard": 12500, "custom": 11000}
    for st in sorted(normalized, key=lambda x: x["stage_id"]):
        diff = st["difficulty_preset"]
        stage_overrides.append(validate_stage_override({
            "stage_id": st["stage_id"],
            "opponent_team_id": st["opponent_team_id"],
            "half_length_ticks": st["half_length_ticks"],
            "tie_policy": st["tie_policy"],
            "enemy_scale_bps": scale_by_diff[diff],
            "halftime_recovery_percent": ht_by_diff[diff],
            "xp_multiplier_bps": xp_by_diff[diff],
            "cutscene_id": st["cutscene_id"],
        }))

    valid = not errors
    summary = (
        f"Campaign Bracket: {'PASS' if valid else 'INVALID'} · {len(normalized)} stage(s) · "
        f"{len(reachable)}/{len(by_id)} reachable · {len(errors)} error(s), {len(warnings)} warning(s)."
    )
    lines = [summary]
    for e in errors:
        lines.append(f"[ERROR:{e['code']}] {e['message']}")
    for w in warnings:
        lines.append(f"[WARN:{w['code']}] {w['message']}")

    return {
        "ok": valid,
        "valid": valid,
        "entry_stage_id": eff_entry,
        "stages": normalized,
        "stage_overrides": stage_overrides,
        "reachable_ids": sorted(reachable),
        "unreachable_ids": unreachable_ids,
        "errors": errors,
        "warnings": warnings,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


STUDIO_EXPORT_PROFILES: dict[str, dict[str, Any]] = {
    "arabic_dub_review": {
        "id": "arabic_dub_review",
        "label": "Arabic Dub Review Pack",
        "description": "Prioritizes story_pack.json, actor/move Arabic review CSVs, and trilingual completeness without extra audio/rules overrides.",
        "include_lineup": False,
        "include_rules": False,
        "bundle_audio_cues": False,
        "shader_preset": "",
        "include_campaign_bracket": False,
        "priority_checks": ("arabic_csv_integrity", "dub_readiness", "trilingual_completeness"),
    },
    "rebirth_full_pack": {
        "id": "rebirth_full_pack",
        "label": "Rebirth Full Enhancement Pack",
        "description": "Full bundle: lineup, rules.json, CRT scanlines shader, synthesized/custom audio cues, and campaign bracket.",
        "include_lineup": True,
        "include_rules": True,
        "bundle_audio_cues": True,
        "shader_preset": "crt_scanlines",
        "include_campaign_bracket": True,
        "priority_checks": ("manifest_schema", "asset_health", "audio_pack", "lineup_gk", "story_graph", "trilingual_completeness"),
    },
    "balance_patch": {
        "id": "balance_patch",
        "label": "Classic Balance & Rules Patch",
        "description": "Focuses on rules.json, Starting-XI tactics, move power/guts balance, and 34-stage difficulty overrides.",
        "include_lineup": True,
        "include_rules": True,
        "bundle_audio_cues": False,
        "shader_preset": "",
        "include_campaign_bracket": True,
        "priority_checks": ("lineup_gk", "manifest_schema"),
    },
}


def resolve_studio_export_profile(profile_id: str) -> dict[str, Any]:
    """Resolve and return a normalized Classic Mod export profile preset."""
    key = str(profile_id or "").strip().lower()
    _require(key in STUDIO_EXPORT_PROFILES,
             f"Unknown export profile {profile_id!r}; expected one of {', '.join(STUDIO_EXPORT_PROFILES)}")
    return copy.deepcopy(STUDIO_EXPORT_PROFILES[key])


_MOJIBAKE_RE = re.compile(r"(?:\ufffd|[ØÙ][^\sA-Za-z0-9]|Ã[©ª«¬­®¯±²³´µ¶·¸¹º»¼½¾¿]|â€[\x98-\x9f™œ])")


def detect_csv_encoding_and_mojibake(source: str | Path | bytes) -> dict[str, Any]:
    """Verify strict UTF-8/UTF-8-BOM CSV bytes without NUL bytes and detect Arabic/Japanese mojibake markers."""
    if isinstance(source, bytes):
        raw = source
        label = "<bytes>"
    else:
        path = Path(source)
        _reject_links(path)
        _require(path.is_file(), f"CSV file does not exist: {path}")
        raw = path.read_bytes()
        label = str(path)

    has_bom = raw.startswith(b"\xef\xbb\xbf")
    if b"\x00" in raw:
        raise ValidationError(f"CSV '{label}' contains NUL bytes (likely binary or UTF-16 corrupt export)")
    try:
        text = raw.decode("utf-8-sig", errors="strict")
    except UnicodeDecodeError as exc:
        raise ValidationError(
            f"CSV '{label}' is not valid UTF-8 / UTF-8-BOM (byte offset {exc.start}): {exc.reason}"
        ) from exc

    mojibake_lines: list[dict[str, Any]] = []
    for lno, line in enumerate(text.splitlines(), start=1):
        if _MOJIBAKE_RE.search(line) or any(0x80 <= ord(ch) <= 0x9F for ch in line):
            mojibake_lines.append({"line": lno, "sample": line[:96]})

    return {
        "ok": not mojibake_lines,
        "label": label,
        "has_bom": has_bom,
        "text": text,
        "mojibake_lines": mojibake_lines,
    }


def _detect_arabic_csv_kind(headers: list[str]) -> str:
    norm = {str(h or "").strip().lower() for h in headers if h is not None}
    dub_req = {"type_id", "english", "japanese", "current_arabic_default", "human_arabic_dub"}
    rev_req = {"id", "category", "english", "japanese", "current_arabic_draft", "human_approved_arabic_dub"}
    if dub_req <= norm:
        return "dub_template"
    if rev_req <= norm:
        return "moves_review"
    raise ValidationError(
        "Unrecognized CSV header columns; expected arabic_dub_template.csv "
        "(type_id, english, japanese, current_arabic_default, human_arabic_dub) or "
        "arabic_moves_and_ui_review.csv (id, category, english, japanese, current_arabic_draft, human_approved_arabic_dub)"
    )


def preview_and_merge_arabic_review_csv(base_csv: str | Path,
                                        external_csv: str | Path,
                                        *,
                                        preserve_existing_approved: bool = True,
                                        apply: bool = False,
                                        backup_before_write: bool = True,
                                        strict: bool = False) -> dict[str, Any]:
    """Safely preview or incrementally merge an external UTF-8/BOM Arabic review CSV with backup & encoding guards."""
    base_path = Path(base_csv)
    ext_path = Path(external_csv)
    base_enc = detect_csv_encoding_and_mojibake(base_path)
    ext_enc = detect_csv_encoding_and_mojibake(ext_path)

    base_reader = csv.DictReader(io.StringIO(base_enc["text"]))
    ext_reader = csv.DictReader(io.StringIO(ext_enc["text"]))
    base_kind = _detect_arabic_csv_kind(list(base_reader.fieldnames or ()))
    ext_kind = _detect_arabic_csv_kind(list(ext_reader.fieldnames or ()))
    _require(base_kind == ext_kind, f"CSV schema mismatch: target is {base_kind} but external file is {ext_kind}")

    id_col = "type_id" if base_kind == "dub_template" else "id"
    target_col = "human_arabic_dub" if base_kind == "dub_template" else "human_approved_arabic_dub"
    cols = (
        ("type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes")
        if base_kind == "dub_template" else ARABIC_MOVES_UI_REVIEW_COLUMNS
    )

    def _clean_rows(reader) -> list[dict[str, str]]:
        out = []
        for raw in reader:
            cleaned = {str(k).strip(): str(v or "").strip() for k, v in raw.items() if k is not None}
            if any(cleaned.values()):
                out.append(cleaned)
        return out

    base_rows = _clean_rows(base_reader)
    ext_rows = _clean_rows(ext_reader)

    blocking_errors: list[dict[str, str]] = []
    warnings: list[dict[str, str]] = []
    for ml in ext_enc["mojibake_lines"]:
        warnings.append({
            "code": "MOJIBAKE_WARNING",
            "id": f"line:{ml['line']}",
            "message": f"Possible encoding/mojibake artifact at line {ml['line']}: {ml['sample']}",
        })
    if not ext_enc["has_bom"]:
        warnings.append({
            "code": "MISSING_UTF8_BOM",
            "id": ext_path.name,
            "message": "External CSV lacks UTF-8 BOM (accepted as UTF-8, output will be normalized to UTF-8-BOM).",
        })

    ext_by_id: dict[str, dict[str, str]] = {}
    for idx, row in enumerate(ext_rows, start=1):
        rid = row.get(id_col, "").strip()
        if not rid:
            blocking_errors.append({
                "code": "MISSING_ROW_ID",
                "id": f"row:{idx}",
                "message": f"External CSV row {idx} is missing required '{id_col}'",
            })
            continue
        if rid in ext_by_id:
            blocking_errors.append({
                "code": "DUPLICATE_EXTERNAL_ID",
                "id": rid,
                "message": f"Duplicate '{id_col}' {rid!r} inside external CSV",
            })
            continue
        status_val = (row.get("status") or row.get("approval_status") or "").strip().lower()
        incoming_val = row.get(target_col, "").strip()
        if status_val == "approved" and not incoming_val:
            blocking_errors.append({
                "code": "BLANK_APPROVED_OVERRIDE",
                "id": rid,
                "message": f"Row {rid!r} is marked status='approved' but '{target_col}' is blank",
            })
        if incoming_val and _MOJIBAKE_RE.search(incoming_val):
            warnings.append({
                "code": "MOJIBAKE_IN_OVERRIDE",
                "id": rid,
                "message": f"Incoming '{target_col}' for {rid!r} contains suspected mojibake ({incoming_val!r})",
            })
        if incoming_val and not _ARABIC_SCRIPT_RE.search(incoming_val):
            blocking_errors.append({
                "code": "NON_ARABIC_OVERRIDE",
                "id": rid,
                "message": f"Incoming '{target_col}' for {rid!r} ({incoming_val!r}) must contain Arabic script",
            })
        ext_by_id[rid] = row

    merged_rows: list[dict[str, str]] = []
    changes: list[dict[str, str]] = []
    conflicts: list[dict[str, str]] = []
    unchanged: list[dict[str, str]] = []
    base_ids: set[str] = set()

    for raw in base_rows:
        rid = raw.get(id_col, "").strip()
        base_ids.add(rid)
        row_out = {c: raw.get(c, "").strip() for c in cols}
        ext_row = ext_by_id.get(rid)
        cur_val = row_out.get(target_col, "").strip()
        if ext_row is None:
            unchanged.append({"status": "UNCHANGED", "id": rid, "current": cur_val, "incoming": "", "result": cur_val, "note": "Not in external CSV"})
            merged_rows.append(row_out)
            continue

        inc_val = ext_row.get(target_col, "").strip()
        inc_notes = ext_row.get("notes", "").strip()
        if not inc_val:
            if inc_notes and not row_out.get("notes", ""):
                row_out["notes"] = inc_notes
            unchanged.append({"status": "UNCHANGED", "id": rid, "current": cur_val, "incoming": "", "result": cur_val, "note": "Incoming override empty (kept existing)"})
            merged_rows.append(row_out)
            continue

        if inc_val == cur_val:
            if inc_notes and inc_notes != row_out.get("notes", ""):
                row_out["notes"] = inc_notes
            unchanged.append({"status": "UNCHANGED", "id": rid, "current": cur_val, "incoming": inc_val, "result": cur_val, "note": "Already identical"})
            merged_rows.append(row_out)
            continue

        if cur_val and preserve_existing_approved:
            conflicts.append({
                "status": "CONFLICT_PRESERVED",
                "id": rid,
                "current": cur_val,
                "incoming": inc_val,
                "result": cur_val,
                "note": "Preserved existing approved Arabic dub (conflict skipped)",
            })
            merged_rows.append(row_out)
            continue

        row_out[target_col] = inc_val
        if inc_notes:
            row_out["notes"] = inc_notes
        changes.append({
            "status": "OVERWRITTEN" if cur_val else "CHANGED",
            "id": rid,
            "current": cur_val,
            "incoming": inc_val,
            "result": inc_val,
            "note": "Updated approved override" if cur_val else "Filled new approved override",
        })
        merged_rows.append(row_out)

    unknown_ids = sorted(rid for rid in ext_by_id if rid not in base_ids)
    for uid in unknown_ids:
        warnings.append({
            "code": "UNKNOWN_EXTERNAL_ID",
            "id": uid,
            "message": f"External CSV row {uid!r} is not in base CSV (ignored cleanly)",
        })

    if strict and blocking_errors:
        raise ValidationError("; ".join(e["message"] for e in blocking_errors))

    backup_path: str | None = None
    applied = False
    if apply:
        _require(not blocking_errors, "Merge blocked by localization guard: " + "; ".join(e["message"] for e in blocking_errors))
        if backup_before_write and base_path.is_file():
            backup_path = str(backup_studio_file(base_path))
        if base_kind == "dub_template":
            save_arabic_dub_template_csv(merged_rows, base_path, create_backup=False)
        else:
            save_arabic_moves_and_ui_review_csv(merged_rows, base_path, create_backup=False)
        applied = True

    ok = not blocking_errors
    summary = (
        f"CSV Merge [{base_kind}]: {'APPLIED' if applied else ('READY' if ok else 'BLOCKED')} · "
        f"{len(changes)} change(s), {len(conflicts)} preserved conflict(s), {len(unchanged)} unchanged · "
        f"{len(blocking_errors)} error(s), {len(warnings)} warning(s)."
    )
    lines = [summary]
    for e in blocking_errors[:20]:
        lines.append(f"[ERROR:{e['code']}] {e['id']}: {e['message']}")
    for w in warnings[:20]:
        lines.append(f"[WARN:{w['code']}] {w['id']}: {w['message']}")

    return {
        "ok": ok,
        "applied": applied,
        "csv_kind": base_kind,
        "base_path": str(base_path),
        "external_path": str(ext_path),
        "has_bom": ext_enc["has_bom"],
        "preserve_existing_approved": preserve_existing_approved,
        "changed_count": len(changes),
        "conflict_count": len(conflicts),
        "unchanged_count": len(unchanged),
        "warning_count": len(warnings),
        "error_count": len(blocking_errors),
        "unknown_ids": unknown_ids,
        "changes": changes,
        "conflicts": conflicts,
        "unchanged": unchanged,
        "warnings": warnings,
        "blocking_errors": blocking_errors,
        "merged_rows": merged_rows,
        "backup_path": backup_path,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def _collect_workspace_quick_fixes(mod_root: Path) -> list[dict[str, Any]]:
    """Inspect a mod workspace for safe, reversible auto-fixes that never alter human Arabic translations."""
    fixes: list[dict[str, Any]] = []
    for csv_name in ("arabic_dub_template.csv", "arabic_moves_and_ui_review.csv"):
        csv_path = mod_root / csv_name
        if not csv_path.is_file():
            continue
        try:
            enc = detect_csv_encoding_and_mojibake(csv_path)
            if not enc["has_bom"]:
                fixes.append({
                    "fix_id": "rewrite_csv_utf8_bom",
                    "path": csv_name,
                    "description": f"Add UTF-8-BOM header to '{csv_name}' for Excel/Sheets safety without altering text",
                })
        except ValidationError:
            pass

    rules_path = mod_root / "rules.json"
    if rules_path.is_file():
        try:
            raw_rules = json.loads(rules_path.read_text(encoding="utf-8"))
            try:
                normalize_and_clamp_rules_config(raw_rules, strict=True)
            except ValidationError:
                clamped = normalize_and_clamp_rules_config(raw_rules, strict=False)
                fixes.append({
                    "fix_id": "normalize_rules_bounds",
                    "path": "rules.json",
                    "description": "Clamp out-of-range numeric rules.json bounds: " + "; ".join(clamped["warnings"]),
                })
        except (OSError, ValueError):
            pass

    audio_manifest = mod_root / "audio_pack" / "audio_manifest.json"
    if audio_manifest.is_file():
        try:
            adoc = json.loads(audio_manifest.read_text(encoding="utf-8"))
            if isinstance(adoc, dict):
                missing_fields = [k for k in ("format_version", "pack_name", "track_overrides") if k not in adoc]
                if missing_fields or not isinstance(adoc.get("track_overrides"), dict):
                    fixes.append({
                        "fix_id": "repair_audio_manifest_defaults",
                        "path": "audio_pack/audio_manifest.json",
                        "description": f"Restore missing audio_manifest.json keys ({', '.join(missing_fields) or 'track_overrides'})",
                    })
        except (OSError, ValueError):
            pass

    return fixes


def apply_quick_fix_to_workspace(mod_dir: str | Path,
                                 fix_id: str | None = None,
                                 *,
                                 backup_before_write: bool = True) -> dict[str, Any]:
    """Apply safe, backed-up quick fixes (UTF-8-BOM CSV rewrite, rules bounds clamp, audio manifest defaults)."""
    mod_root = Path(mod_dir)
    _reject_links(mod_root)
    _require(mod_root.is_dir(), f"Mod workspace directory does not exist: {mod_root}")
    valid_ids = ("rewrite_csv_utf8_bom", "normalize_rules_bounds", "repair_audio_manifest_defaults")
    if fix_id is not None:
        _require(fix_id in valid_ids, f"Unknown workspace quick-fix '{fix_id}'")

    candidates = _collect_workspace_quick_fixes(mod_root)
    selected = [f for f in candidates if fix_id is None or f["fix_id"] == fix_id]
    applied_fixes: list[dict[str, Any]] = []
    backups: list[str] = []

    for fx in selected:
        fid = fx["fix_id"]
        target = mod_root.joinpath(*fx["path"].split("/"))
        _reject_links(target)
        if not target.is_file():
            continue
        if fid == "rewrite_csv_utf8_bom":
            enc = detect_csv_encoding_and_mojibake(target)
            if not enc["has_bom"]:
                if backup_before_write:
                    backups.append(str(backup_studio_file(target)))
                payload = enc["text"].encode("utf-8-sig")
                tmp = target.with_name(f".{target.name}.bomfix.tmp.{os.getpid()}")
                _reject_links(tmp)
                try:
                    tmp.write_bytes(payload)
                    tmp.replace(target)
                finally:
                    if tmp.exists():
                        tmp.unlink(missing_ok=True)
                applied_fixes.append({**fx, "status": "applied"})
        elif fid == "normalize_rules_bounds":
            raw_rules = json.loads(target.read_text(encoding="utf-8"))
            clamped = normalize_and_clamp_rules_config(raw_rules, strict=False)
            if backup_before_write:
                backups.append(str(backup_studio_file(target)))
            tmp = target.with_name(f".{target.name}.rulesfix.tmp.{os.getpid()}")
            _reject_links(tmp)
            try:
                tmp.write_text(clamped["serialized_json"] + "\n", encoding="utf-8")
                tmp.replace(target)
            finally:
                if tmp.exists():
                    tmp.unlink(missing_ok=True)
            applied_fixes.append({**fx, "status": "applied", "clamped_fields": clamped["clamped_fields"]})
        elif fid == "repair_audio_manifest_defaults":
            adoc = json.loads(target.read_text(encoding="utf-8"))
            if isinstance(adoc, dict):
                if backup_before_write:
                    backups.append(str(backup_studio_file(target)))
                repaired = {
                    "format_version": int(adoc.get("format_version") or adoc.get("schema_version") or 1),
                    "pack_name": str(adoc.get("pack_name") or mod_root.name or "studio_audio_pack"),
                    "track_overrides": adoc.get("track_overrides") if isinstance(adoc.get("track_overrides"), dict) else {},
                }
                for extra_k in ("author", "license", "notes"):
                    if extra_k in adoc:
                        repaired[extra_k] = adoc[extra_k]
                tmp = target.with_name(f".{target.name}.audiofix.tmp.{os.getpid()}")
                _reject_links(tmp)
                try:
                    tmp.write_text(json.dumps(repaired, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
                    tmp.replace(target)
                finally:
                    if tmp.exists():
                        tmp.unlink(missing_ok=True)
                applied_fixes.append({**fx, "status": "applied"})

    return {
        "ok": True,
        "mod_dir": str(mod_root),
        "applied_count": len(applied_fixes),
        "applied_fixes": applied_fixes,
        "backups": backups,
        "summary": f"Applied {len(applied_fixes)} safe quick-fix(es) with {len(backups)} backup(s).",
    }


def audit_and_repair_mod_workspace(mod_dir: str | Path | None = None,
                                   *,
                                   project: StudioProject | None = None,
                                   asset_root: str | Path = ".",
                                   campaign_bracket: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                   apply_fixes: bool = False) -> dict[str, Any]:
    """Aggregate CSV encoding, dub readiness, sprite alignment, audio slots, rules & bracket health + optional safe quick-fixes."""
    mod_root = Path(mod_dir) if mod_dir is not None else None
    if mod_root is not None:
        _reject_links(mod_root)
        _require(mod_root.is_dir(), f"Mod workspace directory does not exist: {mod_root}")

    fix_result = None
    if apply_fixes and mod_root is not None:
        fix_result = apply_quick_fix_to_workspace(mod_root)

    errors: list[dict[str, Any]] = []
    warnings: list[dict[str, Any]] = []
    available_fixes = _collect_workspace_quick_fixes(mod_root) if mod_root is not None else []

    # 1. CSV Encoding / BOM / Mojibake
    if mod_root is not None:
        for csv_name in ("arabic_dub_template.csv", "arabic_moves_and_ui_review.csv"):
            cpath = mod_root / csv_name
            if cpath.is_file():
                try:
                    enc = detect_csv_encoding_and_mojibake(cpath)
                    if not enc["has_bom"]:
                        warnings.append({"code": "MISSING_UTF8_BOM", "source": csv_name, "message": f"{csv_name} lacks UTF-8 BOM"})
                    for ml in enc["mojibake_lines"]:
                        warnings.append({"code": "MOJIBAKE_WARNING", "source": csv_name, "message": f"{csv_name} line {ml['line']} mojibake marker"})
                except ValidationError as exc:
                    errors.append({"code": "CSV_ENCODING_ERROR", "source": csv_name, "message": str(exc)})

    # 2. Arabic Dub & UI Readiness
    dub_path = (mod_root / "arabic_dub_template.csv") if (mod_root and (mod_root / "arabic_dub_template.csv").is_file()) else None
    rev_path = (mod_root / "arabic_moves_and_ui_review.csv") if (mod_root and (mod_root / "arabic_moves_and_ui_review.csv").is_file()) else None
    dub_report = analyze_arabic_dub_readiness(dub_template_path=dub_path, review_csv_path=rev_path)
    for diag in dub_report["diagnostics"]:
        bucket = errors if diag.get("severity") == "error" else warnings
        bucket.append({"code": diag.get("code", "DUB"), "source": diag.get("source", ""), "message": diag.get("message", "")})

    # 3. Sprite / Portrait Alignment & Pack Health
    eff_project = project
    if eff_project is None and mod_root is not None and (mod_root / "manifest.json").is_file():
        try:
            eff_project = import_classic_mod_bundle(mod_root)["project"]
        except (ValidationError, OSError):
            eff_project = None
    asset_report = inspect_custom_sprite_portrait_pack(eff_project, asset_root, pack_dir=mod_root)
    for af in asset_report["findings"]:
        bucket = errors if af.get("severity") == "error" else warnings
        bucket.append({"code": af.get("code", "ASSET"), "source": af.get("path", ""), "message": af.get("message", "")})

    # 4. Audio Manifest Slots & WAV Integrity
    if mod_root is not None and ((mod_root / "audio_pack" / "audio_manifest.json").is_file() or (mod_root / "audio_manifest.json").is_file()):
        audio_res = validate_audio_pack_files(mod_root)
        for ae in audio_res.get("errors", []):
            errors.append({"code": ae.get("code", "AUDIO"), "source": ae.get("path", ""), "message": ae.get("message", "")})
        valid_cues = {s["cue_id"] for s in CLASSIC_AUDIO_PACK_SLOTS}
        for cue in audio_res.get("tracks", ()):
            cid = str(cue.get("cue_id", "") if isinstance(cue, dict) else cue)
            if cid and cid not in valid_cues:
                warnings.append({"code": "UNKNOWN_AUDIO_SLOT", "source": cid, "message": f"Audio cue '{cid}' is outside standard CLASSIC_AUDIO_PACK_SLOTS"})

    # 5. Rules & Campaign Bracket Checks
    if mod_root is not None and (mod_root / "rules.json").is_file():
        try:
            raw_r = json.loads((mod_root / "rules.json").read_text(encoding="utf-8"))
            normalize_and_clamp_rules_config(raw_r, strict=True)
        except (ValidationError, OSError, ValueError) as exc:
            errors.append({"code": "RULES_BOUNDS_ERROR", "source": "rules.json", "message": str(exc)})

    eff_bracket = campaign_bracket
    if eff_bracket is None and mod_root is not None and (mod_root / "story_pack.json").is_file():
        try:
            sdoc = json.loads((mod_root / "story_pack.json").read_text(encoding="utf-8"))
            if isinstance(sdoc, dict) and isinstance(sdoc.get("campaign_bracket"), list) and sdoc["campaign_bracket"]:
                eff_bracket = sdoc["campaign_bracket"]
        except (OSError, ValueError):
            pass
    if eff_bracket:
        brep = validate_campaign_schedule_graph(eff_bracket)
        for be in brep["errors"]:
            errors.append({"code": be["code"], "source": f"stage:{be['stage_id']}", "message": be["message"]})
        for bw in brep["warnings"]:
            warnings.append({"code": bw["code"], "source": f"stage:{bw['stage_id']}", "message": bw["message"]})

    ok = not errors
    summary = (
        f"Recovery Audit: {'PASS' if ok else 'ISSUES FOUND'} · "
        f"{len(errors)} error(s), {len(warnings)} warning(s), {len(available_fixes)} auto-fix(es) available."
    )
    lines = [summary]
    for e in errors[:20]:
        lines.append(f"[ERROR:{e['code']}] {e['source']}: {e['message']}")
    for w in warnings[:20]:
        lines.append(f"[WARN:{w['code']}] {w['source']}: {w['message']}")
    for fx in available_fixes[:10]:
        lines.append(f"[FIXABLE:{fx['fix_id']}] {fx['description']}")

    return {
        "ok": ok,
        "valid": ok,
        "errors": errors,
        "warnings": warnings,
        "available_fixes": available_fixes,
        "fix_result": fix_result,
        "dub_readiness": dub_report,
        "asset_health": asset_report,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def run_exported_mod_host_smoke(mod_or_project: StudioProject | str | Path,
                                asset_root: str | Path = ".",
                                *,
                                host: str = "win32",
                                preview_scene: str = "campaign_intro",
                                languages: tuple[str, ...] | list[str] = ("en", "ar", "ja"),
                                repo_root: str | Path | None = None,
                                runner=None,
                                dry_run: bool = False,
                                shader_preset: str | dict | None = None,
                                team_lineup: dict[str, Any] | None = None,
                                rules_config: dict[str, Any] | str | None = None,
                                stage_overrides=None,
                                campaign_bracket=None) -> dict[str, Any]:
    """Export/validate a Classic mod pack and verify EN/AR(RTL)/JA `--no-audio --render-check` parity on host."""
    _require(host in ("sdl", "win32"), f"Unsupported host '{host}'")
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    exe = resolve_classic_host_executable(root, host=host)
    eff_host = host
    if exe is None:
        alt_host = "sdl" if host == "win32" else "win32"
        alt_exe = resolve_classic_host_executable(root, host=alt_host)
        if alt_exe is not None:
            exe = alt_exe
            eff_host = alt_host

    analysis = root.parent / "Captain-Majid-analysis"
    pack = analysis / "field-ai-pipe-20261204.cmjpack"
    dist = analysis / "pass-distance-20261109.cmjpdist"
    vel = analysis / "shot-velocity-20261111.cmjball"

    with tempfile.TemporaryDirectory(prefix="cmj-host-smoke-") as tmp:
        tmp_path = Path(tmp)
        if isinstance(mod_or_project, StudioProject):
            mod_dir = export_classic_mod_pack(
                mod_or_project,
                tmp_path / "smoke_mod_pack",
                asset_root,
                shader_preset=shader_preset,
                team_lineup=team_lineup,
                rules_config=rules_config,
                stage_overrides=stage_overrides,
                campaign_bracket=campaign_bracket,
            )
        else:
            mod_dir = Path(mod_or_project)
            _reject_links(mod_dir)
            _require(mod_dir.is_dir(), f"Mod pack folder does not exist: {mod_dir}")

        val = inspect_classic_mod_pack(mod_dir)
        _require(val["valid"], f"Host smoke aborted — validator failed: {val['summary']}")

        scene_id, scene_flags = _resolve_preview_scene_flags(preview_scene, exe)
        exe_str = str(exe) if exe is not None else str(
            root / "build" / "task013-msvc-final" / ("captain-classic-sdl.exe" if eff_host == "sdl" else "captain-match-window.exe")
        )
        lang_flag = "--lang" if eff_host == "sdl" else "--language"

        missing: list[str] = []
        if exe is None or not exe.is_file():
            missing.append(exe_str)
        for req in (pack, dist, vel):
            if not req.is_file():
                missing.append(str(req))

        commands: dict[str, list[str]] = {}
        bmp_paths: dict[str, Path] = {}
        for lang in languages:
            _require(lang in LANGUAGES, f"Unsupported language '{lang}'")
            out_bmp = tmp_path / f"smoke_{eff_host}_{lang}.bmp"
            bmp_paths[lang] = out_bmp
            cmd = [
                exe_str,
                str(pack),
                "--first-match",
                "--no-audio",
                "--render-check",
                str(out_bmp),
                "--distance",
                str(dist),
                "--velocity",
                str(vel),
                lang_flag,
                lang,
                "--mod-pack",
                str(mod_dir),
                *scene_flags,
            ]
            commands[lang] = cmd

        if missing or dry_run:
            reason = (
                "Dry-run host smoke command preview"
                if dry_run and not missing
                else "Skipped host render smoke (missing runtime dependency: " + ", ".join(missing) + ")"
            )
            return {
                "ok": True,
                "skipped": True,
                "skip_reason": reason,
                "host": eff_host,
                "validator_valid": True,
                "validator_sha256": val["sha256"],
                "preview_scene": scene_id,
                "commands": commands,
                "digests": {},
                "distinct_count": 0,
                "summary": f"Host Smoke [SKIPPED] · validator PASS · {reason}",
            }

        digests: dict[str, str] = {}
        env = os.environ.copy()
        if eff_host == "sdl":
            env.setdefault("SDL_VIDEODRIVER", "dummy")
        for lang, cmd in commands.items():
            if runner is not None:
                runner(cmd, bmp_paths[lang], lang)
            else:
                proc = subprocess.run(cmd, cwd=exe.parent, env=env, capture_output=True, text=True, timeout=30)
                _require(proc.returncode == 0, f"Host smoke ({eff_host}/{lang}) failed: {proc.stderr or proc.stdout}")
            out_bmp = bmp_paths[lang]
            _require(out_bmp.is_file() and out_bmp.stat().st_size > 54, f"Missing BMP render for {lang}")
            raw_bmp = out_bmp.read_bytes()
            _require(raw_bmp.startswith(b"BM"), f"Invalid BMP signature for {lang}")
            digests[lang] = hashlib.sha256(raw_bmp).hexdigest()

        distinct_count = len(set(digests.values()))
        _require(distinct_count == len(languages),
                 f"Expected {len(languages)} distinct EN/AR/JA host renders, got {distinct_count}: {digests}")
        return {
            "ok": True,
            "skipped": False,
            "skip_reason": None,
            "host": eff_host,
            "validator_valid": True,
            "validator_sha256": val["sha256"],
            "preview_scene": scene_id,
            "commands": commands,
            "digests": digests,
            "distinct_count": distinct_count,
            "summary": f"Host Smoke [PASS] ({eff_host}/{scene_id}) · validator PASS · {distinct_count}/{len(languages)} distinct EN/AR/JA renders.",
        }


ARABIC_LINE_FIT_BUDGETS: dict[str, dict[str, Any]] = {
    "actor": {
        "label": "Actor Nameplate (960x720 / 1200x760)",
        "recommended_max_chars": 14,
        "wrap_max_chars": MAX_CLASSIC_HUD_NAME_COLUMNS,
        "max_lines": 1,
        "px_per_col": 11,
        "max_box_px": 210,
    },
    "special_move": {
        "label": "Special Move Slot (960x720 / 1200x760)",
        "recommended_max_chars": 18,
        "wrap_max_chars": 24,
        "max_lines": 1,
        "px_per_col": 11,
        "max_box_px": 270,
    },
    "ui": {
        "label": "UI / Tactics Box (960x720 / 1200x760)",
        "recommended_max_chars": 22,
        "wrap_max_chars": 30,
        "max_lines": 2,
        "px_per_col": 11,
        "max_box_px": 330,
    },
    "dialogue": {
        "label": "Cutscene Dialogue (3 lines x 36 cols)",
        "recommended_max_chars": 36,
        "wrap_max_chars": 48,
        "max_lines": 3,
        "px_per_col": 10,
        "max_box_px": 540,
    },
}


def _resolve_arabic_fit_budget(category: str | None) -> tuple[str, dict[str, Any]]:
    raw = str(category or "ui").strip().casefold()
    if raw in ("actor", "actor_name", "player", "dub_actor", "name_bank"):
        key = "actor"
    elif "move" in raw or "shot" in raw:
        key = "special_move"
    elif raw in ("dialogue", "cutscene", "story", "script"):
        key = "dialogue"
    else:
        key = "ui"
    return key, ARABIC_LINE_FIT_BUDGETS[key]


def preview_arabic_line_fit_diagnostics(
    text: str = "",
    *,
    category: str = "ui",
    rows: list[dict[str, str]] | tuple[dict[str, str], ...] | None = None,
    dub_template_rows: list[dict[str, str]] | tuple[dict[str, str], ...] | None = None,
) -> dict[str, Any]:
    """Non-blocking Classic 960x720 / 1200x760 Arabic RTL line-fit & alignment diagnostic."""
    budget_key, budget = _resolve_arabic_fit_budget(category)
    raw_text = str(text or "")
    stripped = raw_text.strip()
    lines = raw_text.splitlines() if raw_text else []
    line_count = len(lines)
    longest_line_chars = max((_visible_display_columns(ln) for ln in lines), default=0)
    total_visible_chars = _visible_display_columns(raw_text)
    estimated_px = longest_line_chars * int(budget["px_per_col"])
    rec_max = int(budget["recommended_max_chars"])
    wrap_max = int(budget["wrap_max_chars"])
    max_lines = int(budget["max_lines"])
    max_box_px = int(budget["max_box_px"])
    has_arabic = bool(_ARABIC_SCRIPT_RE.search(stripped)) if stripped else False
    has_mixed_ltr = bool(re.search(r"[A-Za-z0-9]", stripped)) if stripped else False
    fill_pct = round((longest_line_chars / rec_max) * 100.0, 1) if rec_max > 0 else 0.0

    if not stripped:
        status = "empty"
        badge_label = "EMPTY"
        hint_text = f"[EMPTY] No Arabic text · RTL aligned · budget <= {rec_max} cols ({budget['label']})"
    elif longest_line_chars > wrap_max or (budget_key == "dialogue" and line_count > max_lines):
        status = "likely_wrap"
        badge_label = "LIKELY_WRAP"
        hint_text = (
            f"[LIKELY_WRAP] {longest_line_chars}/{wrap_max} max cols (~{estimated_px}/{max_box_px}px) · "
            f"likely to wrap/clip in {budget['label']}"
        )
    elif longest_line_chars > rec_max or (line_count > max_lines):
        status = "tight"
        badge_label = "TIGHT"
        hint_text = (
            f"[TIGHT] {longest_line_chars}/{rec_max} rec cols (<= {wrap_max} max, ~{estimated_px}/{max_box_px}px) · "
            f"may feel cramped in {budget['label']}"
        )
    else:
        status = "ok"
        badge_label = "FITS"
        hint_text = (
            f"[FITS] {longest_line_chars}/{rec_max} cols (~{estimated_px}/{max_box_px}px · RTL right-aligned)"
        )

    if stripped and has_arabic and has_mixed_ltr:
        hint_text += " · mixed LTR/digits: check BiDi alignment"
    elif stripped and not has_arabic:
        hint_text += " · non-Arabic script"

    result: dict[str, Any] = {
        "ok": True,
        "non_blocking": True,
        "category": str(category or "ui"),
        "budget_kind": budget_key,
        "budget_label": budget["label"],
        "status": status,
        "badge_label": badge_label,
        "rtl_alignment": "right",
        "has_arabic": has_arabic,
        "has_mixed_ltr": has_mixed_ltr,
        "visible_chars": longest_line_chars,
        "longest_line_chars": longest_line_chars,
        "total_visible_chars": total_visible_chars,
        "raw_chars": len(raw_text),
        "line_count": line_count,
        "recommended_max_chars": rec_max,
        "wrap_max_chars": wrap_max,
        "estimated_px": estimated_px,
        "max_box_px": max_box_px,
        "fill_pct": fill_pct,
        "hint_text": hint_text,
    }

    if rows is not None or dub_template_rows is not None:
        items: list[dict[str, Any]] = []
        counts = {"ok": 0, "tight": 0, "likely_wrap": 0, "empty": 0}
        for raw_row in (dub_template_rows or ()):
            if not isinstance(raw_row, dict):
                continue
            tid = str(raw_row.get("type_id", raw_row.get("actor_id", ""))).strip()
            approved = str(raw_row.get("human_arabic_dub", "")).strip()
            default_ar = str(raw_row.get("current_arabic_default", raw_row.get("ar", ""))).strip()
            effective = approved or default_ar
            diag = preview_arabic_line_fit_diagnostics(effective, category="actor")
            counts[diag["status"]] = counts.get(diag["status"], 0) + 1
            items.append({
                "id": f"actor_{tid}" if tid else "actor",
                "source": "arabic_dub_template.csv",
                "approved": bool(approved),
                "text": effective,
                **diag,
            })
        for raw_row in (rows or ()):
            if not isinstance(raw_row, dict):
                continue
            rid = str(raw_row.get("id", "")).strip()
            rcat = str(raw_row.get("category", "ui")).strip() or "ui"
            approved = str(raw_row.get("human_approved_arabic_dub", "")).strip()
            draft = str(raw_row.get("current_arabic_draft", "")).strip()
            effective = approved or draft
            diag = preview_arabic_line_fit_diagnostics(effective, category=rcat)
            counts[diag["status"]] = counts.get(diag["status"], 0) + 1
            items.append({
                "id": rid,
                "source": "arabic_moves_and_ui_review.csv",
                "approved": bool(approved),
                "text": effective,
                **diag,
            })
        cramped = [it for it in items if it["status"] in ("tight", "likely_wrap")]
        result.update({
            "items": items,
            "checked_count": len(items),
            "fits_count": counts["ok"],
            "tight_count": counts["tight"],
            "likely_wrap_count": counts["likely_wrap"],
            "empty_count": counts["empty"],
            "cramped_items": cramped,
            "batch_summary": (
                f"RTL Line-Fit (960x720 / 1200x760): {counts['ok']}/{len(items)} fit cleanly · "
                f"{counts['tight']} tight · {counts['likely_wrap']} likely wrap (non-blocking)"
            ),
        })
    return result


def generate_mod_release_summary_markdown(
    mod_dir: str | Path | None = None,
    *,
    project: StudioProject | None = None,
    baseline_dir: str | Path | None = None,
    team_lineup: dict[str, Any] | None = None,
    rules_config: dict[str, Any] | None = None,
    stage_overrides: list[dict[str, Any]] | None = None,
    campaign_bracket: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
    audio_routes: dict[str, Any] | None = None,
    review_rows: list[dict[str, str]] | None = None,
    dub_template_rows: list[dict[str, str]] | None = None,
    output_dir: str | Path | None = None,
    filename: str = "MOD_RELEASE_SUMMARY.md",
    write: bool = False,
) -> dict[str, Any]:
    """Build deterministic Release Notes & Translation Audit Markdown (+ optional clean save)."""
    mod_root = Path(mod_dir) if mod_dir is not None else None
    if mod_root is not None:
        _reject_links(mod_root)
        _require(mod_root.is_dir(), f"Mod pack directory does not exist: {mod_root}")

    repo_root = Path(__file__).resolve().parent.parent
    default_kit = repo_root / "examples" / "classic_mod_kit"
    base_root: Path | None = None
    if baseline_dir is not None:
        base_root = Path(baseline_dir)
        _reject_links(base_root)
        _require(base_root.is_dir(), f"Baseline pack directory does not exist: {base_root}")
    elif default_kit.is_dir():
        _reject_links(default_kit)
        base_root = default_kit

    validator_report = None
    if mod_root is not None:
        validator_report = inspect_classic_mod_pack(mod_root)

    eff_project = project
    bundle_extras: dict[str, Any] = {}
    if eff_project is None and mod_root is not None:
        if (mod_root / "creator_project.json").is_file():
            try:
                eff_project = load_project(mod_root / "creator_project.json")
            except ValidationError:
                eff_project = None
        if eff_project is None and (mod_root / "manifest.json").is_file():
            try:
                bundle = import_classic_mod_bundle(mod_root)
                eff_project = bundle["project"]
                bundle_extras = bundle
            except (ValidationError, OSError):
                eff_project = None

    eff_lineup = team_lineup if team_lineup is not None else bundle_extras.get("team_lineup")
    eff_rules = rules_config if rules_config is not None else bundle_extras.get("rules_config")
    eff_stages = stage_overrides if stage_overrides is not None else bundle_extras.get("stage_overrides")
    eff_routes = audio_routes if audio_routes is not None else bundle_extras.get("audio_routes")
    eff_bracket = list(campaign_bracket) if campaign_bracket is not None else None

    if mod_root is not None:
        roster_path = mod_root / "roster_override.json"
        if roster_path.is_file():
            try:
                rdoc = json.loads(roster_path.read_text(encoding="utf-8"))
                if isinstance(rdoc, dict):
                    if eff_lineup is None and isinstance(rdoc.get("teams"), list) and rdoc["teams"]:
                        eff_lineup = rdoc["teams"][0]
                    if eff_stages is None and isinstance(rdoc.get("stage_overrides"), list):
                        eff_stages = rdoc["stage_overrides"]
            except (OSError, ValueError):
                pass
        if eff_rules is None and (mod_root / "rules.json").is_file():
            try:
                raw_rules = json.loads((mod_root / "rules.json").read_text(encoding="utf-8"))
                if isinstance(raw_rules, dict):
                    eff_rules = raw_rules
            except (OSError, ValueError):
                pass
        if eff_bracket is None and (mod_root / "story_pack.json").is_file():
            try:
                sdoc = json.loads((mod_root / "story_pack.json").read_text(encoding="utf-8"))
                if isinstance(sdoc, dict) and isinstance(sdoc.get("campaign_bracket"), list) and sdoc["campaign_bracket"]:
                    eff_bracket = sdoc["campaign_bracket"]
            except (OSError, ValueError):
                pass

    diff_info = None
    if mod_root is not None and base_root is not None:
        diff_info = summarize_mod_changes_vs_baseline(mod_root, base_root, custom_project=eff_project)
    elif eff_project is not None and base_root is not None:
        try:
            pack_diff = diff_studio_project_vs_pack(eff_project, base_root)
            diff_info = {"pack_diff": pack_diff, "stat_deltas": [], "move_deltas": [], "added_files": [], "modified_files": [], "removed_files": []}
        except ValidationError:
            diff_info = None

    # Teams & kit palette summary
    base_teams: dict[int, dict[str, Any]] = {}
    if base_root is not None and (base_root / "roster_override.json").is_file():
        try:
            bdoc = json.loads((base_root / "roster_override.json").read_text(encoding="utf-8"))
            for t in (bdoc.get("teams") or []):
                if isinstance(t, dict) and "team_id" in t:
                    base_teams[int(t["team_id"])] = t
        except (OSError, ValueError):
            pass

    team_entries: list[dict[str, Any]] = []
    raw_teams: list[dict[str, Any]] = []
    if mod_root is not None and (mod_root / "roster_override.json").is_file():
        try:
            rdoc = json.loads((mod_root / "roster_override.json").read_text(encoding="utf-8"))
            if isinstance(rdoc.get("teams"), list):
                raw_teams = [t for t in rdoc["teams"] if isinstance(t, dict)]
        except (OSError, ValueError):
            pass
    if not raw_teams and isinstance(eff_lineup, dict):
        raw_teams = [eff_lineup]
    def _rgb_triple(raw_val: Any, fallback: tuple[int, int, int]) -> tuple[int, int, int]:
        if isinstance(raw_val, dict):
            return (
                max(0, min(255, int(raw_val.get("r", fallback[0])))),
                max(0, min(255, int(raw_val.get("g", fallback[1])))),
                max(0, min(255, int(raw_val.get("b", fallback[2])))),
            )
        if isinstance(raw_val, (list, tuple)) and len(raw_val) >= 3:
            return (
                max(0, min(255, int(raw_val[0]))),
                max(0, min(255, int(raw_val[1]))),
                max(0, min(255, int(raw_val[2]))),
            )
        return fallback

    for raw_t in raw_teams:
        tid = int(raw_t.get("team_id", 1) or 1)
        pri_rgb = _rgb_triple(raw_t.get("primary_rgb"), (240, 240, 240))
        sec_rgb = _rgb_triple(raw_t.get("secondary_rgb"), (20, 48, 96))
        pri_hex = "#{:02X}{:02X}{:02X}".format(*pri_rgb)
        sec_hex = "#{:02X}{:02X}{:02X}".format(*sec_rgb)
        ratio = evaluate_kit_contrast_ratio(
            {"r": pri_rgb[0], "g": pri_rgb[1], "b": pri_rgb[2]},
            {"r": sec_rgb[0], "g": sec_rgb[1], "b": sec_rgb[2]},
        )
        dname = raw_t.get("display_name") or {}
        if isinstance(dname, dict):
            team_name = dname.get("en") or dname.get("ar") or f"Team {tid}"
        else:
            team_name = str(dname or f"Team {tid}")
        edited_vs_base = (base_teams.get(tid) != raw_t) if tid in base_teams else True
        team_entries.append({
            "team_id": tid,
            "name": str(team_name),
            "formation_id": str(raw_t.get("formation_id", "")),
            "primary_hex": pri_hex,
            "secondary_hex": sec_hex,
            "contrast_ratio": round(float(ratio), 2),
            "edited": edited_vs_base,
        })

    # Adjusted stats & special moves summary
    stat_deltas = list((diff_info or {}).get("stat_deltas") or ())
    move_deltas = list((diff_info or {}).get("move_deltas") or ())
    if not stat_deltas and eff_project is not None:
        base_actors = {a["actor_id"]: a for a in CLASSIC_DEFAULT_DUB_ACTORS}
        for ch in eff_project.characters.to_dict().get("characters", ()):
            cid = int(ch.get("id", 0) or 0)
            base_a = base_actors.get(cid)
            en_name = (ch.get("names") or {}).get("en", "")
            if cid and (base_a is None or en_name != base_a.get("en")):
                stat_deltas.append({"actor_id": cid, "kind": "project_entry", "changes": {"display_name": en_name}})

    # Campaign stage schedule & rules summary
    bracket_report = validate_campaign_schedule_graph(eff_bracket) if eff_bracket else None
    stage_rows = list(eff_stages or ())

    # Custom audio cues summary (merge exported audio_manifest.json + live studio routes)
    custom_audio_cues: list[dict[str, Any]] = []
    seen_cues: set[str] = set()
    if isinstance(eff_routes, dict):
        for cue_id, spec in sorted(eff_routes.items()):
            if isinstance(spec, dict) and spec.get("mode", "builtin") != "builtin":
                cid = str(cue_id)
                seen_cues.add(cid)
                custom_audio_cues.append({
                    "cue_id": cid,
                    "mode": str(spec.get("mode")),
                    "target": str(spec.get("preset") or spec.get("wav_path") or ""),
                })
    if mod_root is not None and ((mod_root / "audio_pack" / "audio_manifest.json").is_file() or (mod_root / "audio_manifest.json").is_file()):
        try:
            ares = validate_audio_pack_files(mod_root)
            for tr in ares.get("tracks", ()):
                if isinstance(tr, dict):
                    cid = str(tr.get("cue_id", ""))
                    if cid and cid not in seen_cues:
                        seen_cues.add(cid)
                        custom_audio_cues.append({
                            "cue_id": cid,
                            "mode": "wav",
                            "target": str(tr.get("wav_path", "")),
                        })
        except ValidationError:
            pass

    # Arabic dub & UI completion counts (`approved` vs `needs_human_review`)
    eff_dub_path = None
    if dub_template_rows is None:
        if mod_root is not None and (mod_root / "arabic_dub_template.csv").is_file():
            eff_dub_path = mod_root / "arabic_dub_template.csv"
        elif base_root is not None and (base_root / "arabic_dub_template.csv").is_file():
            eff_dub_path = base_root / "arabic_dub_template.csv"
    eff_rev_path = None
    if review_rows is None:
        if mod_root is not None and (mod_root / "arabic_moves_and_ui_review.csv").is_file():
            eff_rev_path = mod_root / "arabic_moves_and_ui_review.csv"
        elif base_root is not None and (base_root / "arabic_moves_and_ui_review.csv").is_file():
            eff_rev_path = base_root / "arabic_moves_and_ui_review.csv"

    dub_readiness = analyze_arabic_dub_readiness(
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
        dub_template_path=eff_dub_path,
        review_csv_path=eff_rev_path,
    )
    loaded_rev_rows = list(review_rows) if review_rows is not None else (
        load_arabic_moves_and_ui_review_csv(eff_rev_path) if eff_rev_path is not None else []
    )
    loaded_dub_rows = list(dub_template_rows) if dub_template_rows is not None else []
    if not loaded_dub_rows and eff_dub_path is not None:
        try:
            with eff_dub_path.open("r", encoding="utf-8-sig", newline="") as fh:
                loaded_dub_rows = [
                    {str(k).strip(): str(v or "").strip() for k, v in row.items() if k is not None}
                    for row in csv.DictReader(fh)
                ]
        except OSError:
            loaded_dub_rows = []
    line_fit = preview_arabic_line_fit_diagnostics(
        "",
        category="ui",
        rows=loaded_rev_rows,
        dub_template_rows=loaded_dub_rows,
    )

    actors_approved = int(dub_readiness["actors"]["approved_custom"])
    actors_review = int(dub_readiness["actors"]["japanese_default"])
    moves_approved = int(dub_readiness["moves_and_ui"]["approved_custom"])
    moves_review = int(dub_readiness["moves_and_ui"]["pending_review"])
    arabic_audit = {
        "approved": actors_approved + moves_approved,
        "needs_human_review": actors_review + moves_review,
        "actors_approved": actors_approved,
        "actors_needs_human_review": actors_review,
        "actors_total": int(dub_readiness["actors"]["total"]),
        "moves_ui_approved": moves_approved,
        "moves_ui_needs_human_review": moves_review,
        "moves_ui_total": int(dub_readiness["moves_and_ui"]["total"]),
    }

    manifest_meta = eff_project.manifest.to_dict() if eff_project is not None else {}
    pack_id = str(manifest_meta.get("pack_id") or (mod_root.name if mod_root is not None else "classic-mod-workspace"))
    version = str(manifest_meta.get("version") or "0.1.0")
    val_status = (
        ("VALID" if validator_report["valid"] else "INVALID")
        if validator_report is not None
        else "PENDING_EXPORT"
    )
    val_sha = str(validator_report.get("sha256", "")) if validator_report is not None else ""

    md: list[str] = [
        f"# Mod Release Notes & Translation Audit — `{pack_id}` (`v{version}`)",
        "",
        "## 1. Validator Receipt",
        "",
        f"- **Pack / Workspace**: `{pack_id}`",
        f"- **Validator Status**: `{val_status}`" + (
            f" ({validator_report['file_count']} file(s), {len(validator_report['errors'])} error(s))"
            if validator_report is not None
            else " (run Export Classic Mod to generate SHA-256 receipt)"
        ),
        f"- **Validator SHA-256**: `{val_sha or 'PENDING_EXPORT'}`",
        "",
        "## 2. Teams & Kit Palettes",
        "",
    ]
    if team_entries:
        for te in team_entries:
            tag = "edited" if te["edited"] else "baseline"
            md.append(
                f"- **Team #{te['team_id']} ({te['name']})** [{tag}] · formation `{te['formation_id'] or 'default'}` · "
                f"kit `{te['primary_hex']}` / `{te['secondary_hex']}` (contrast `{te['contrast_ratio']}:1`)"
            )
    else:
        md.append("- Using Classic built-in team rosters & kit palettes.")

    md.extend(["", "## 3. Adjusted Stats & Special Moves", ""])
    if stat_deltas:
        for sd in stat_deltas[:25]:
            md.append(f"- **Actor #{sd['actor_id']}** ({sd['kind']}): `{', '.join(sorted(sd.get('changes', {})))}`")
    else:
        md.append("- No character stat overrides vs baseline.")
    if move_deltas:
        for md_item in move_deltas[:25]:
            md.append(f"- **Special Move #{md_item['move_id']}** ({md_item['kind']})")
    else:
        md.append("- No special-move stat overrides vs baseline.")

    md.extend(["", "## 4. Campaign Schedule & Match Rules", ""])
    if eff_bracket:
        b_sum = bracket_report["summary"] if bracket_report else f"{len(eff_bracket)} stage(s)"
        md.append(f"- **Campaign Bracket**: {b_sum}")
        for st in eff_bracket[:16]:
            rival = st.get("rival_name")
            if isinstance(rival, dict):
                rival_label = rival.get("en") or rival.get("ar") or rival.get("ja") or ""
            else:
                rival_label = str(rival or st.get("opponent_id") or f"Team #{st.get('opponent_team_id', '?')}")
            md.append(
                f"  - Stage {st.get('stage_id', '?')}: `{rival_label}` · "
                f"difficulty `{st.get('difficulty_preset', 'original')}` · "
                f"half `{st.get('half_length_ticks', 180)} ticks`"
            )
    elif stage_rows:
        for sr in stage_rows[:16]:
            md.append(
                f"- Stage {sr.get('stage_index', '?')}: enemy `{sr.get('enemy_scale_bps', 10000)} bps` · "
                f"HT `{sr.get('halftime_recovery_pct', 100)}%` · XP `{sr.get('xp_multiplier_bps', 10000)} bps`"
            )
    else:
        md.append("- Using Classic default campaign schedule & match rules.")
    if isinstance(eff_rules, dict) and eff_rules:
        md.append(f"- **Rules Config Keys**: `{', '.join(sorted(eff_rules.keys()))}`")

    md.extend(["", "## 5. Custom Audio Cues", ""])
    if custom_audio_cues:
        for ac in custom_audio_cues:
            md.append(f"- `{ac['cue_id']}` -> `{ac['mode']}` ({ac['target']})")
    else:
        md.append("- Using Classic built-in mixer audio defaults.")

    md.extend([
        "",
        "## 6. Arabic Dub & UI Translation Audit",
        "",
        f"- **Combined Status**: `{arabic_audit['approved']}` approved / `{arabic_audit['needs_human_review']}` needs_human_review",
        f"- **Actor Names (`arabic_dub_template.csv`)**: `approved={actors_approved}`, `needs_human_review={actors_review}` (`{arabic_audit['actors_total']}` total)",
        f"- **Moves & UI (`arabic_moves_and_ui_review.csv`)**: `approved={moves_approved}`, `needs_human_review={moves_review}` (`{arabic_audit['moves_ui_total']}` total)",
        f"- **RTL Line-Fit Check**: {line_fit.get('batch_summary', 'N/A')}",
    ])
    for ci in (line_fit.get("cramped_items") or [])[:10]:
        md.append(f"  - `[{ci['badge_label']}]` `{ci['id']}` ({ci['visible_chars']}/{ci['recommended_max_chars']} cols): {ci['text']}")

    md.extend(["", "## 7. File Diff vs Baseline", ""])
    if diff_info and (diff_info.get("added_files") or diff_info.get("modified_files") or diff_info.get("removed_files")):
        md.append(
            f"- Added: `{len(diff_info.get('added_files', []))}`, Modified: `{len(diff_info.get('modified_files', []))}`, "
            f"Removed: `{len(diff_info.get('removed_files', []))}`"
        )
        for p in (diff_info.get("added_files") or [])[:10]:
            md.append(f"  - `+ {p}`")
        for p in (diff_info.get("modified_files") or [])[:10]:
            md.append(f"  - `~ {p}`")
    else:
        md.append("- No workspace file diffs vs baseline.")

    markdown_text = "\n".join(md) + "\n"
    written_path: Path | None = None
    if write:
        target_dir = Path(output_dir) if output_dir is not None else mod_root
        _require(target_dir is not None, "output_dir or mod_dir is required when write=True")
        _reject_links(target_dir)
        clean_name = str(filename or "MOD_RELEASE_SUMMARY.md").strip()
        _require(
            bool(clean_name)
            and "/" not in clean_name
            and "\\" not in clean_name
            and not clean_name.startswith(".")
            and clean_name.lower().endswith(".md")
            and ".." not in clean_name,
            f"Unsafe summary filename {clean_name!r}; expected a plain .md basename",
        )
        target_dir.mkdir(parents=True, exist_ok=True)
        dest = target_dir / clean_name
        _reject_links(dest)
        dest.write_text(markdown_text, encoding="utf-8")
        written_path = dest

    summary_line = (
        f"Release Summary [{pack_id}] · validator={val_status} · "
        f"AR approved={arabic_audit['approved']}, needs_human_review={arabic_audit['needs_human_review']} · "
        f"fit tight={line_fit.get('tight_count', 0)}, wrap={line_fit.get('likely_wrap_count', 0)}"
    )
    if written_path is not None:
        summary_line += f" · saved {written_path.name}"

    return {
        "ok": True,
        "pack_id": pack_id,
        "version": version,
        "validator_valid": validator_report["valid"] if validator_report is not None else None,
        "validator_sha256": val_sha,
        "validator_status": val_status,
        "teams": team_entries,
        "stat_deltas": stat_deltas,
        "move_deltas": move_deltas,
        "campaign_stages": eff_bracket or stage_rows,
        "custom_audio_cues": custom_audio_cues,
        "arabic_audit": arabic_audit,
        "line_fit": line_fit,
        "markdown": markdown_text,
        "output_path": str(written_path) if written_path is not None else None,
        "summary": summary_line,
    }


def load_exported_mod_pack_into_project(folder: str | Path) -> dict[str, Any]:
    """Safely validate schema + path safety first, then re-import an exported mod-pack folder without disk mutation."""
    raw_dir = Path(folder)
    _reject_links(raw_dir)
    _require(raw_dir.is_dir(), f"Exported mod pack folder does not exist: {folder}")
    root = raw_dir.resolve()
    _reject_links(root)

    val_report = inspect_classic_mod_pack(root)
    if not val_report["valid"]:
        first_errs = "; ".join(f"{e.get('path', '.')}: {e.get('message', '')}" for e in val_report["errors"][:3])
        raise ValidationError(f"Exported mod pack failed validation: {first_errs}")

    manifest_file = root / "manifest.json"
    _require(manifest_file.is_file(), "Exported mod pack is missing manifest.json")
    manifest_raw = strict_json_loads(manifest_file.read_bytes(), ModManifest.max_bytes, 100000)
    layers = manifest_raw.get("layers", {}) if isinstance(manifest_raw, dict) else {}
    _require(isinstance(layers, dict), "manifest.layers must be an object")
    for layer_name, layer_rel in layers.items():
        if isinstance(layer_rel, str) and layer_rel.strip():
            _safe_pack_member(root, layer_rel.strip())

    bundle = import_classic_mod_bundle(root)
    project = bundle["project"]
    kit_palette = extract_team_kit_palette(project, team_lineup=bundle.get("team_lineup"))

    arabic_csv_refs: dict[str, Any] = {
        "dub_template_csv": None,
        "review_csv": None,
        "dub_template_rows": [],
        "review_rows": [],
    }
    dub_path = root / "arabic_dub_template.csv"
    if dub_path.is_file():
        _safe_pack_member(root, "arabic_dub_template.csv")
        enc_dub = detect_csv_encoding_and_mojibake(dub_path)
        _require(not enc_dub["mojibake_lines"], "arabic_dub_template.csv contains mojibake markers")
        with dub_path.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = [
                {str(k).strip(): str(v or "").strip() for k, v in row.items() if k is not None}
                for row in csv.DictReader(fh)
            ]
        arabic_csv_refs["dub_template_csv"] = str(dub_path)
        arabic_csv_refs["dub_template_rows"] = dub_rows

    rev_path = root / "arabic_moves_and_ui_review.csv"
    if rev_path.is_file():
        _safe_pack_member(root, "arabic_moves_and_ui_review.csv")
        enc_rev = detect_csv_encoding_and_mojibake(rev_path)
        _require(not enc_rev["mojibake_lines"], "arabic_moves_and_ui_review.csv contains mojibake markers")
        rev_rows = load_arabic_moves_and_ui_review_csv(rev_path)
        arabic_csv_refs["review_csv"] = str(rev_path)
        arabic_csv_refs["review_rows"] = rev_rows

    extras = getattr(project, "_mod_extras", None) or {}
    extras["kit_palette"] = kit_palette
    extras["arabic_csv_refs"] = arabic_csv_refs
    extras["validator_sha256"] = val_report["sha256"]
    object.__setattr__(project, "_mod_extras", extras)

    mdata = project.manifest.to_dict()
    stages_n = len(bundle.get("campaign_bracket") or bundle.get("stage_overrides") or ())
    audio_n = len(bundle.get("audio_routes") or {})
    summary = (
        f"Loaded Exported Pack [{mdata.get('pack_id', root.name)}] · "
        f"SHA-256={val_report['sha256'][:12]} · "
        f"{len(project.scenes)} scene(s), {len(project.characters.to_dict().get('characters', []))} actor(s), "
        f"{stages_n} stage entry(ies), {audio_n} custom audio route(s)."
    )
    return {
        **bundle,
        "kit_palette": kit_palette,
        "arabic_csv_refs": arabic_csv_refs,
        "validator_report": val_report,
        "validator_sha256": val_report["sha256"],
        "summary": summary,
    }


def validate_and_batch_approve_arabic_rows(
    rows: list[dict[str, str]] | tuple[dict[str, str], ...],
    candidate_translations: dict[str, str] | None = None,
    *,
    mark_verified_note: bool = False,
) -> tuple[list[dict[str, str]], dict[str, Any]]:
    """Atomically validate non-empty human Arabic translations without inventing/filling empty rows."""
    updated = [dict(r) for r in rows]
    by_id = {r.get("id", ""): idx for idx, r in enumerate(updated) if r.get("id")}

    newly_applied_ids: list[str] = []
    verified_existing_ids: list[str] = []
    rejected: list[dict[str, str]] = []

    def _check_ar_text(rid: str, text: str) -> str:
        clean = str(text or "").strip()
        if not clean:
            return ""
        _require("\x00" not in clean and "\ufffd" not in clean, f"{rid}: invalid control/replacement character")
        has_mojibake = any(
            pair in clean for pair in ("Ã˜", "Ã™", "Ø§", "Ø¨", "Øª", "Ù„", "Ù…", "ÙŠ")
        )
        _require(not has_mojibake, f"{rid}: possible UTF-8 mojibake in Arabic translation")
        _require(bool(_ARABIC_SCRIPT_RE.search(clean)), f"{rid}: human Arabic translation must contain Arabic script")
        return clean

    if candidate_translations is not None:
        # Validate all candidates atomically before modifying updated rows.
        staged_updates: list[tuple[int, str, str]] = []
        for rid, raw_val in candidate_translations.items():
            clean_id = str(rid).strip()
            _require(clean_id in by_id, f"Unknown review row id {clean_id!r}")
            clean_val = _check_ar_text(clean_id, raw_val)
            if not clean_val:
                continue  # Never blank or fill empty rows automatically.
            staged_updates.append((by_id[clean_id], clean_id, clean_val))
        for idx, rid, val in staged_updates:
            updated[idx]["human_approved_arabic_dub"] = val
            if mark_verified_note:
                prev_note = updated[idx].get("notes", "").strip()
                if "[batch-approved]" not in prev_note:
                    updated[idx]["notes"] = f"{prev_note}; [batch-approved]".strip("; ")
            newly_applied_ids.append(rid)
    else:
        for row in updated:
            rid = row.get("id", "")
            val = row.get("human_approved_arabic_dub", "").strip()
            if not val:
                continue  # Leave empty defaults completely untouched.
            try:
                _check_ar_text(rid, val)
            except ValidationError as exc:
                rejected.append({"id": rid, "reason": str(exc)})
            else:
                if mark_verified_note:
                    prev_note = row.get("notes", "").strip()
                    if "[batch-approved]" not in prev_note:
                        row["notes"] = f"{prev_note}; [batch-approved]".strip("; ")
                verified_existing_ids.append(rid)

    _require(not rejected, "Invalid human Arabic entries: " + "; ".join(r["reason"] for r in rejected[:3]))
    approved_count = sum(1 for r in updated if r.get("human_approved_arabic_dub", "").strip())
    empty_count = len(updated) - approved_count
    summary = (
        f"Batch Approve: {len(newly_applied_ids)} applied, {len(verified_existing_ids)} verified · "
        f"{approved_count}/{len(updated)} approved ({empty_count} empty defaults preserved)."
    )
    return updated, {
        "ok": True,
        "approved_count": approved_count,
        "preserved_empty_count": empty_count,
        "newly_applied_ids": newly_applied_ids,
        "verified_existing_ids": verified_existing_ids,
        "rejected": rejected,
        "summary": summary,
    }


def compute_mod_balance_delta_table(
    mod_dir_or_project: StudioProject | str | Path | None = None,
    *,
    rules_config: dict[str, Any] | None = None,
    team_lineup: dict[str, Any] | None = None,
    stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
    special_moves: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
    baseline_dir: str | Path | None = None,
) -> dict[str, Any]:
    """Compare rules.json, team/player overrides, stages & special moves vs Classic baseline + flag pacing alerts."""
    mod_root: Path | None = None
    eff_project: StudioProject | None = None
    if isinstance(mod_dir_or_project, StudioProject):
        eff_project = mod_dir_or_project
    elif mod_dir_or_project is not None:
        mod_root = Path(mod_dir_or_project)
        _reject_links(mod_root)
        _require(mod_root.is_dir(), f"Mod pack directory does not exist: {mod_dir_or_project}")

    repo_root = Path(__file__).resolve().parent.parent
    default_kit = repo_root / "examples" / "classic_mod_kit"
    base_root: Path | None = None
    if baseline_dir is not None:
        base_root = Path(baseline_dir)
        _reject_links(base_root)
        _require(base_root.is_dir(), f"Baseline directory does not exist: {baseline_dir}")
    elif default_kit.is_dir():
        _reject_links(default_kit)
        base_root = default_kit

    eff_rules = copy.deepcopy(rules_config) if rules_config is not None else None
    raw_roster: dict[str, Any] = {}
    if mod_root is not None:
        if eff_rules is None and (mod_root / "rules.json").is_file():
            try:
                eff_rules = json.loads((mod_root / "rules.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                eff_rules = None
        if (mod_root / "roster_override.json").is_file():
            try:
                raw_roster = json.loads((mod_root / "roster_override.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                raw_roster = {}
        if eff_project is None and (mod_root / "manifest.json").is_file():
            try:
                eff_project = import_classic_mod_bundle(mod_root)["project"]
            except (ValidationError, OSError):
                eff_project = None

    normalized_rules = normalize_and_clamp_rules_config(eff_rules, strict=False)["rules"]
    base_rules = dict(CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS[0]["rules"])

    rows: list[dict[str, Any]] = []
    alerts: list[dict[str, str]] = []

    def _pct_delta(cur: float, base: float) -> float:
        return round(100.0 * (cur - base) / base, 1) if base else 0.0

    def _add_row(category: str, item_id: str, metric: str, base_val: Any, cur_val: Any, delta_pct: float, alert: str = ""):
        rows.append({
            "category": category,
            "id": item_id,
            "metric": metric,
            "baseline": base_val,
            "current": cur_val,
            "delta_pct": delta_pct,
            "status": "ALERT" if alert else ("MODIFIED" if cur_val != base_val else "BASELINE"),
            "alert": alert,
        })
        if alert:
            alerts.append({"category": category, "id": item_id, "metric": metric, "message": alert})

    # 1. Rules & Speed Pacing
    ht_cur = int(normalized_rules.get("halftime_recovery_percent", 100))
    ht_base = int(base_rules.get("halftime_recovery_percent", 100))
    ht_alert = ""
    if ht_cur < 30:
        ht_alert = f"Halftime recovery {ht_cur}% (< 30%) risks extreme late-match stamina starvation"
    elif ht_cur > 160:
        ht_alert = f"Halftime recovery {ht_cur}% (> 160%) may trivialize stamina attrition"
    _add_row("rules", "halftime", "halftime_recovery_percent", ht_base, ht_cur, _pct_delta(ht_cur, ht_base), ht_alert)

    for skey in ("carrier_speed_scale_permille", "defender_speed_scale_permille", "pass_speed_scale_permille"):
        cur_s = int(normalized_rules.get(skey, 1000))
        base_s = int(base_rules.get(skey, 1000))
        s_alert = ""
        if cur_s > 2000:
            s_alert = f"{skey}={cur_s}‰ (> 2000‰) exceeds balanced Classic pacing"
        elif cur_s < 400:
            s_alert = f"{skey}={cur_s}‰ (< 400‰) may feel overly sluggish"
        _add_row("rules", skey, skey, base_s, cur_s, _pct_delta(cur_s, base_s), s_alert)

    carrier_s = int(normalized_rules.get("carrier_speed_scale_permille", 1000))
    def_s = int(normalized_rules.get("defender_speed_scale_permille", 1000))
    if abs(carrier_s - def_s) > 800:
        alerts.append({
            "category": "rules",
            "id": "speed_gap",
            "metric": "carrier_vs_defender_gap",
            "message": f"Carrier vs defender speed gap ({carrier_s}‰ vs {def_s}‰) > 800‰ skews duel frequency",
        })

    # 2. Team Kit Contrast & Player Base Guts
    base_players, base_moves = _read_roster_maps(base_root) if base_root is not None else ({}, {})
    eff_teams = [team_lineup] if isinstance(team_lineup, dict) else [
        t for t in (raw_roster.get("teams") or ()) if isinstance(t, dict)
    ]
    for tidx, t_obj in enumerate(eff_teams):
        tid = int(t_obj.get("team_id", tidx + 1))
        pri = t_obj.get("primary_rgb") or {"r": 30, "g": 107, "b": 214}
        sec = t_obj.get("secondary_rgb") or {"r": 255, "g": 255, "b": 255}
        if isinstance(pri, (list, tuple)):
            pri = {"r": int(pri[0]), "g": int(pri[1]), "b": int(pri[2])}
        if isinstance(sec, (list, tuple)):
            sec = {"r": int(sec[0]), "g": int(sec[1]), "b": int(sec[2])}
        ratio = round(float(evaluate_kit_contrast_ratio(pri, sec)), 2)
        k_alert = f"Team #{tid} kit contrast {ratio}:1 (< 3.0:1) may reduce pitch readability" if ratio < 3.0 else ""
        _add_row("team_kit", f"team_{tid}", "kit_contrast_ratio", 5.09, ratio, _pct_delta(ratio, 5.09), k_alert)

    for p_obj in (raw_roster.get("players") or ()):
        if not isinstance(p_obj, dict) or "actor_id" not in p_obj:
            continue
        aid = int(p_obj["actor_id"])
        cur_g = int(p_obj.get("base_guts", 100))
        base_g = int((base_players.get(aid) or {}).get("base_guts", 100))
        g_alert = ""
        if cur_g > 250:
            g_alert = f"Actor #{aid} base_guts={cur_g} (> 250) enables excessive special-move spam"
        elif cur_g < 40:
            g_alert = f"Actor #{aid} base_guts={cur_g} (< 40) severely limits special moves"
        if cur_g != base_g or g_alert:
            _add_row("player", f"actor_{aid}", "base_guts", base_g, cur_g, _pct_delta(cur_g, base_g), g_alert)

    # 3. Special Moves (reusing evaluate_special_move_balance)
    moves_list: list[dict[str, Any]] = list(special_moves or ())
    if not moves_list and isinstance(raw_roster.get("special_moves"), list):
        moves_list = [m for m in raw_roster["special_moves"] if isinstance(m, dict)]
    if not moves_list and eff_project is not None:
        for ch in eff_project.characters.to_dict().get("characters", ()):
            sm_map = ch.get("special_moves") or {}
            if isinstance(sm_map, dict):
                for mkey, mval in sm_map.items():
                    if isinstance(mval, dict) and ("base_power" in mval or "stamina_cost" in mval):
                        moves_list.append({"move_id": mval.get("move_id", mkey), **mval})

    for m_obj in moves_list:
        mref = m_obj.get("move_id", m_obj.get("key", 1))
        cur_p = int(m_obj.get("base_power", 40))
        cur_g = int(m_obj.get("stamina_cost", 40))
        ev = evaluate_special_move_balance(mref, cur_p, cur_g, category=m_obj.get("category"))
        m_alert = "; ".join(ev["warnings"]) if not ev["within_classic_envelope"] else ""
        _add_row(
            "special_move",
            f"move_{ev['move_id']}",
            "power_to_guts_ratio",
            round(ev["baseline_power"] / max(1, ev["baseline_guts"]), 2),
            ev["efficiency_ratio"],
            ev["power_delta_pct"],
            m_alert,
        )

    # 4. Campaign Stage Overrides
    eff_stages = list(stage_overrides or ())
    if not eff_stages and isinstance(raw_roster.get("stage_overrides"), list):
        eff_stages = [s for s in raw_roster["stage_overrides"] if isinstance(s, dict)]
    for st in eff_stages:
        sid = st.get("stage_id", st.get("stage_index", 0))
        e_bps = int(st.get("enemy_scale_bps", 10000))
        xp_bps = int(st.get("xp_multiplier_bps", 10000))
        st_alert = ""
        if e_bps > 20000:
            st_alert = f"Stage {sid} enemy_scale_bps={e_bps} (> 20000) creates severe stat spike"
        elif xp_bps > 25000:
            st_alert = f"Stage {sid} xp_multiplier_bps={xp_bps} (> 25000) accelerates level progression"
        if e_bps != 10000 or xp_bps != 10000 or st_alert:
            _add_row("stage", f"stage_{sid}", "enemy_scale_bps", 10000, e_bps, _pct_delta(e_bps, 10000), st_alert)

    delta_count = sum(1 for r in rows if abs(float(r["delta_pct"])) > 0.0)
    summary = (
        f"Balance Pacing Comparator: {len(rows)} metric(s) checked · "
        f"{delta_count} delta(s) vs Classic · {len(alerts)} pacing alert(s) (non-blocking)."
    )
    lines = [summary]
    for r in rows:
        lines.append(
            f"[{r['status']}] {r['category']}/{r['id']} {r['metric']}: "
            f"base={r['baseline']} -> cur={r['current']} ({r['delta_pct']:+.1f}%)"
            + (f" — {r['alert']}" if r["alert"] else "")
        )
    for a in alerts:
        if a["id"] == "speed_gap":
            lines.append(f"[ALERT] {a['message']}")

    return {
        "ok": True,
        "non_blocking": True,
        "rows": rows,
        "alerts": alerts,
        "alert_count": len(alerts),
        "delta_count": delta_count,
        "rules": normalized_rules,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def next_unapproved_arabic_row(
    rows: list[dict[str, str]] | tuple[dict[str, str], ...] | None = None,
    *,
    dub_template_rows: list[dict[str, str]] | tuple[dict[str, str], ...] | None = None,
    after_id: str | None = None,
) -> dict[str, Any]:
    """Locate the next unapproved Arabic move/UI or actor row with RTL line-fit check without inventing text."""
    eff_rows = list(rows or ())
    candidates: list[dict[str, Any]] = []
    for r in eff_rows:
        if not isinstance(r, dict):
            continue
        if not str(r.get("human_approved_arabic_dub", "")).strip():
            rid = str(r.get("id", "")).strip()
            draft = str(r.get("current_arabic_draft", "")).strip()
            fit = preview_arabic_line_fit_diagnostics(draft, category=str(r.get("category", "ui")))
            candidates.append({
                "source": "arabic_moves_and_ui_review.csv",
                "id": rid,
                "category": str(r.get("category", "ui")),
                "english": str(r.get("english", "")),
                "japanese": str(r.get("japanese", "")),
                "draft_arabic": draft,
                "line_fit": fit,
            })
    for a in (dub_template_rows or ()):
        if not isinstance(a, dict):
            continue
        if not str(a.get("human_arabic_dub", "")).strip():
            tid = str(a.get("type_id", a.get("actor_id", ""))).strip()
            default_ar = str(a.get("current_arabic_default", a.get("ar", ""))).strip()
            fit = preview_arabic_line_fit_diagnostics(default_ar, category="actor")
            candidates.append({
                "source": "arabic_dub_template.csv",
                "id": f"actor_{tid}" if tid else "actor",
                "type_id": tid,
                "category": "actor",
                "english": str(a.get("english", a.get("en", ""))),
                "japanese": str(a.get("japanese", a.get("ja", ""))),
                "draft_arabic": default_ar,
                "line_fit": fit,
            })

    if not candidates:
        return {
            "found": False,
            "remaining_count": 0,
            "entry": None,
            "summary": "All Arabic dub & move/UI rows have approved overrides.",
        }

    chosen = candidates[0]
    if after_id is not None:
        anchor = str(after_id).strip()
        for idx, cand in enumerate(candidates):
            if cand["id"] == anchor:
                chosen = candidates[(idx + 1) % len(candidates)]
                break

    return {
        "found": True,
        "remaining_count": len(candidates),
        "entry": chosen,
        "summary": (
            f"Next Unapproved [{chosen['source']}] {chosen['id']} ({chosen['english']}) · "
            f"{chosen['line_fit']['badge_label']} · {len(candidates)} remaining"
        ),
    }


def export_shareable_mod_package(source_dir: str | Path,
                                 out_path: str | Path,
                                 *,
                                 format: str = "zip",
                                 readme_notes: str | None = None) -> dict[str, Any]:
    """Validate and export a clean standalone `.zip` or folder package with README + SHA256SUMS.txt (excluding backups)."""
    _require(format in ("zip", "folder"), f"Unsupported shareable format '{format}'; expected 'zip' or 'folder'")
    src = Path(source_dir)
    _reject_links(src)
    _require(src.is_dir(), f"Source mod pack directory does not exist: {src}")
    dest = Path(out_path)
    _reject_links(dest)
    _require(not dest.exists(), f"Shareable package output already exists; choose a new path: {dest}")
    _require(dest.parent.is_dir(), f"Output parent folder does not exist: {dest.parent}")

    validator = _import_tool_sibling("classic_mod_validator")
    clean_hashes, excluded = _collect_pack_hashes(src)
    _require(bool(clean_hashes), f"Source mod directory has no shareable files: {src}")

    with tempfile.TemporaryDirectory(prefix=".cmj-share-", dir=dest.parent) as tmp:
        stage = Path(tmp) / "package"
        stage.mkdir()
        for rel in sorted(clean_hashes):
            src_file = src.joinpath(*rel.split("/"))
            dst_file = stage.joinpath(*rel.split("/"))
            dst_file.parent.mkdir(parents=True, exist_ok=True)
            payload = src_file.read_bytes()
            if rel in ("arabic_dub_template.csv", "arabic_moves_and_ui_review.csv") and not payload.startswith(b"\xef\xbb\xbf"):
                payload = b"\xef\xbb\xbf" + payload
            dst_file.write_bytes(payload)

        readme_path = stage / "README.md"
        if not readme_path.is_file():
            manifest_info = {}
            if (stage / "manifest.json").is_file():
                manifest_info = json.loads((stage / "manifest.json").read_text(encoding="utf-8"))
            title_en = (manifest_info.get("title") or {}).get("en") or manifest_info.get("pack_id") or src.name
            pack_id = manifest_info.get("pack_id") or src.name
            version = manifest_info.get("version") or "1.0.0"
            author = manifest_info.get("author") or "Creator Studio"
            notes_line = f"\nNotes: {readme_notes.strip()}\n" if readme_notes and readme_notes.strip() else ""
            readme_path.write_text(
                f"# {title_en}\n\n"
                f"- Pack ID: `{pack_id}`\n"
                f"- Version: `{version}`\n"
                f"- Author: {author}\n"
                f"{notes_line}\n"
                "## Usage\n\n"
                "Launch Classic with `--mod-pack <folder>` (for example `captain-classic-sdl.exe --mod-pack .`).\n",
                encoding="utf-8",
            )

        pre_report = validator.validate_pack(stage)
        _require(
            pre_report["valid"],
            "Shareable package validation failed: "
            + "; ".join(f"{e['path']}: {e['message']}" for e in pre_report.get("errors", [])),
        )

        # Write deterministic SHA256SUMS.txt covering every staged file except SHA256SUMS.txt itself.
        sum_lines = []
        for entry in sorted(pre_report["files"], key=lambda item: item["path"]):
            if entry["path"] == "SHA256SUMS.txt":
                continue
            sum_lines.append(f"{entry['sha256']}  {entry['path']}\n")
        (stage / "SHA256SUMS.txt").write_text("".join(sum_lines), encoding="utf-8")

        final_report = validator.validate_pack(stage)
        _require(
            final_report["valid"],
            "Final shareable package validation failed: "
            + "; ".join(f"{e['path']}: {e['message']}" for e in final_report.get("errors", [])),
        )

        if format == "folder":
            _reject_links(dest)
            _require(not dest.exists(), f"Output folder appeared during export: {dest}")
            stage.rename(dest)
        else:
            tmp_zip = dest.with_name(f".{dest.name}.tmp.{os.getpid()}")
            _reject_links(tmp_zip)
            try:
                with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
                    for entry in sorted(final_report["files"], key=lambda item: item["path"]):
                        rel = entry["path"]
                        fpath = stage.joinpath(*rel.split("/"))
                        zinfo = zipfile.ZipInfo(rel, date_time=(2026, 1, 1, 0, 0, 0))
                        zinfo.compress_type = zipfile.ZIP_DEFLATED
                        zf.writestr(zinfo, fpath.read_bytes())
                tmp_zip.replace(dest)
            finally:
                if tmp_zip.exists():
                    tmp_zip.unlink(missing_ok=True)

    return {
        "format": format,
        "output_path": str(dest),
        "source_dir": str(src),
        "file_count": len(final_report["files"]),
        "excluded_files": excluded,
        "sha256sums_path": "SHA256SUMS.txt",
        "validator_report": final_report,
        "summary": f"PASS · exported shareable {format} mod package ({len(final_report['files'])} files, validated).",
    }


def _safe_zip_member_rel(raw_name: str) -> str:
    """Validate and normalize a zip archive entry path, rejecting Zip Slip traversal."""
    normalized = raw_name.replace("\\", "/")
    _require(bool(normalized) and not normalized.startswith("/"), f"Unsafe archive path: {raw_name!r}")
    _require(":" not in normalized, f"Drive-qualified archive path rejected: {raw_name!r}")
    parts = [p for p in normalized.split("/") if p != ""]
    _require(bool(parts), f"Empty archive path: {raw_name!r}")
    _require(all(p not in (".", "..") for p in parts), f"Zip Slip path traversal rejected: {raw_name!r}")
    rel = "/".join(parts)
    validate_asset_path(rel, ascii_only=False, max_bytes=260)
    return rel


def _verify_sha256sums_file(root: Path, sums_path: Path) -> int:
    """Strictly verify SHA256SUMS.txt digests against extracted/copied files."""
    try:
        text = sums_path.read_text(encoding="utf-8", errors="strict")
    except UnicodeError as exc:
        raise ValidationError(f"SHA256SUMS.txt is not valid UTF-8: {exc}") from exc
    verified = 0
    for lineno, raw_line in enumerate(text.splitlines(), start=1):
        line = raw_line.strip()
        if not line:
            continue
        match = re.fullmatch(r"([0-9a-fA-F]{64})\s+\*?(.+)", line)
        _require(match is not None, f"SHA256SUMS.txt line {lineno}: invalid format")
        expected_hex = match.group(1).lower()
        rel = _safe_zip_member_rel(match.group(2).strip())
        target = root.joinpath(*rel.split("/")).resolve()
        _require(target.is_relative_to(root.resolve()), f"SHA256SUMS.txt escapes root: {rel}")
        _reject_links(target)
        _require(target.is_file(), f"SHA256SUMS.txt references missing file: {rel}")
        actual_hex = hashlib.sha256(target.read_bytes()).hexdigest()
        _require(
            actual_hex == expected_hex,
            f"SHA256SUMS.txt mismatch for '{rel}': expected {expected_hex}, got {actual_hex}",
        )
        verified += 1
    return verified


def import_shareable_mod_package(pkg_path: str | Path,
                                 dest_dir: str | Path) -> dict[str, Any]:
    """Safely verify and import a standalone `.zip` or folder shareable mod package."""
    src = Path(pkg_path)
    _reject_links(src)
    _require(src.exists(), f"Shareable mod package does not exist: {src}")
    dest = Path(dest_dir)
    _reject_links(dest)
    _require(not dest.exists(), f"Import destination already exists; choose a new folder: {dest}")
    _require(dest.parent.is_dir(), f"Import parent folder does not exist: {dest.parent}")

    validator = _import_tool_sibling("classic_mod_validator")
    with tempfile.TemporaryDirectory(prefix=".cmj-import-", dir=dest.parent) as tmp:
        stage = Path(tmp) / "extracted"
        stage.mkdir()
        stage_resolved = stage.resolve()

        if src.is_file():
            _require(zipfile.is_zipfile(src), f"Not a valid .zip archive: {src}")
            total_bytes = 0
            with zipfile.ZipFile(src, "r") as zf:
                for info in zf.infolist():
                    mode = info.external_attr >> 16
                    _require(not stat.S_ISLNK(mode), f"Symlink entry rejected in archive: {info.filename!r}")
                    if info.is_dir():
                        _safe_zip_member_rel(info.filename.rstrip("/"))
                        continue
                    rel = _safe_zip_member_rel(info.filename)
                    _require(
                        not _is_shareable_excluded(tuple(rel.split("/"))),
                        f"Unsafe or excluded file in archive: {rel}",
                    )
                    _require(info.file_size <= 64 * 1024 * 1024, f"Archive member exceeds 64 MiB: {rel}")
                    total_bytes += info.file_size
                    _require(total_bytes <= 256 * 1024 * 1024, "Archive uncompressed size exceeds 256 MiB")
                    out_file = (stage / Path(*rel.split("/"))).resolve()
                    _require(out_file.is_relative_to(stage_resolved), f"Zip Slip path rejected: {info.filename!r}")
                    out_file.parent.mkdir(parents=True, exist_ok=True)
                    payload = zf.read(info.filename)
                    out_file.write_bytes(payload)
        elif src.is_dir():
            hashes, _ = _collect_pack_hashes(src)
            _require(bool(hashes), f"Shareable mod folder contains no pack files: {src}")
            for rel in sorted(hashes):
                rel_safe = _safe_zip_member_rel(rel)
                src_file = src.joinpath(*rel_safe.split("/"))
                dst_file = (stage / Path(*rel_safe.split("/"))).resolve()
                _require(dst_file.is_relative_to(stage_resolved), f"Path escapes root: {rel}")
                dst_file.parent.mkdir(parents=True, exist_ok=True)
                dst_file.write_bytes(src_file.read_bytes())
        else:
            raise ValidationError(f"Unsupported package path type: {src}")

        sums_path = stage / "SHA256SUMS.txt"
        has_sums = sums_path.is_file()
        verified_count = _verify_sha256sums_file(stage, sums_path) if has_sums else 0

        report = validator.validate_pack(stage)
        _require(
            report["valid"],
            "Imported shareable package failed validation: "
            + "; ".join(f"{e['path']}: {e['message']}" for e in report.get("errors", [])),
        )
        _reject_links(dest)
        _require(not dest.exists(), f"Import destination appeared during extraction: {dest}")
        stage.rename(dest)

    dub_csv = dest / "arabic_dub_template.csv"
    rev_csv = dest / "arabic_moves_and_ui_review.csv"
    readiness = analyze_arabic_dub_readiness(
        dub_template_path=dub_csv if dub_csv.is_file() else None,
        review_csv_path=rev_csv if rev_csv.is_file() else None,
    )
    bundle = import_classic_mod_bundle(dest)
    return {
        "source_package": str(src),
        "dest_dir": str(dest),
        "sha256_verified": has_sums,
        "verified_file_count": verified_count,
        "validator_report": report,
        "readiness": readiness,
        "bundle": bundle,
        "dub_template_csv": str(dub_csv) if dub_csv.is_file() else None,
        "review_csv": str(rev_csv) if rev_csv.is_file() else None,
        "summary": f"PASS · imported & verified shareable package ({len(report['files'])} files) into {dest.name}.",
    }


def _load_dub_template_rows_strict(path: Path) -> list[dict[str, str]]:
    """Read UTF-8-BOM `arabic_dub_template.csv` cleanly into row dicts."""
    _reject_links(path)
    _require(path.is_file(), f"Arabic dub template CSV does not exist: {path}")
    raw = path.read_bytes()
    _require(raw.startswith(b"\xef\xbb\xbf"), f"{path.name}: missing UTF-8 BOM")
    text = raw.decode("utf-8-sig", errors="strict")
    reader = csv.DictReader(io.StringIO(text))
    rows: list[dict[str, str]] = []
    for raw_row in reader:
        cleaned = {k.strip(): (v or "").strip() for k, v in raw_row.items() if k is not None}
        if any(cleaned.values()):
            rows.append(cleaned)
    return rows


def preview_and_apply_arabic_dub_batch_sync(mod_dir: str | Path,
                                            *,
                                            dub_template_path: str | Path | None = None,
                                            review_csv_path: str | Path | None = None,
                                            dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                            review_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                                            apply: bool = True,
                                            create_backup: bool = True) -> dict[str, Any]:
    """Validate both Arabic review CSVs, preview every non-empty override, backup, and sync to pack JSONs."""
    pack_dir = Path(mod_dir)
    _reject_links(pack_dir)
    _require(pack_dir.is_dir(), f"Mod pack directory does not exist: {pack_dir}")

    eff_dub_path = (
        Path(dub_template_path) if dub_template_path is not None
        else (pack_dir / "arabic_dub_template.csv" if (pack_dir / "arabic_dub_template.csv").is_file()
              else default_arabic_dub_template_csv_path())
    )
    eff_rev_path = (
        Path(review_csv_path) if review_csv_path is not None
        else (pack_dir / "arabic_moves_and_ui_review.csv" if (pack_dir / "arabic_moves_and_ui_review.csv").is_file()
              else default_arabic_moves_review_csv_path())
    )

    readiness = analyze_arabic_dub_readiness(
        dub_template_rows=dub_template_rows,
        review_rows=review_rows,
        dub_template_path=None if dub_template_rows is not None else eff_dub_path,
        review_csv_path=None if review_rows is not None else eff_rev_path,
        require_files=(dub_template_rows is None or review_rows is None),
    )
    if not readiness["ok"]:
        errors = [f"{d['source']} ({d['code']}): {d['message']}" for d in readiness["diagnostics"] if d["severity"] == "error"]
        return {
            "ok": False,
            "applied": False,
            "mod_dir": str(pack_dir),
            "dub_template_path": str(eff_dub_path),
            "review_csv_path": str(eff_rev_path),
            "readiness": readiness,
            "errors": errors,
            "actor_overrides": [],
            "move_and_ui_overrides": [],
            "preview_count": 0,
            "untouched_defaults_count": readiness["totals"]["japanese_default"] + readiness["totals"]["pending_review"],
            "override_report": None,
            "validator_report": None,
            "summary": f"Batch Sync BLOCKED ({len(errors)} error(s)): {errors[0]}",
            "formatted_report": readiness["formatted_report"],
        }

    eff_dub_rows = list(dub_template_rows) if dub_template_rows is not None else _load_dub_template_rows_strict(eff_dub_path)
    eff_rev_rows = normalize_arabic_moves_review_rows(review_rows) if review_rows is not None else load_arabic_moves_and_ui_review_csv(eff_rev_path)

    actor_overrides = [
        {
            "actor_id": int(r.get("type_id", r.get("actor_id", 0))),
            "en": str(r.get("english", r.get("en", ""))).strip(),
            "ar": str(r.get("human_arabic_dub", "")).strip(),
            "ja": str(r.get("japanese", r.get("ja", ""))).strip(),
            "default_ar": str(r.get("current_arabic_default", "")).strip(),
        }
        for r in eff_dub_rows
        if str(r.get("human_arabic_dub", "")).strip()
    ]
    move_and_ui_overrides = [
        {
            "id": r["id"],
            "category": r["category"],
            "en": r["english"],
            "ar": r["human_approved_arabic_dub"],
            "ja": r["japanese"],
            "draft_ar": r["current_arabic_draft"],
        }
        for r in eff_rev_rows
        if r["human_approved_arabic_dub"]
    ]
    preview_count = len(actor_overrides) + len(move_and_ui_overrides)
    untouched = readiness["totals"]["japanese_default"] + readiness["totals"]["pending_review"]

    override_report = None
    validator_report = None
    if apply:
        override_report = export_approved_arabic_dub_overrides(
            eff_rev_rows,
            pack_dir,
            dub_template_rows=eff_dub_rows,
            create_backup=create_backup,
        )
        validator = _import_tool_sibling("classic_mod_validator")
        validator_report = validator.validate_pack(pack_dir)
        _require(
            validator_report["valid"],
            "Mod pack validation failed after batch sync: "
            + "; ".join(f"{e['path']}: {e['message']}" for e in validator_report.get("errors", [])),
        )

    action_word = "Applied" if apply else "Preview"
    summary = (
        f"Arabic Dub Batch Sync [{action_word}]: {len(actor_overrides)} actor + "
        f"{len(move_and_ui_overrides)} move/UI override(s) · {untouched} default/empty row(s) untouched."
    )
    lines = [summary, readiness["summary"]]
    for item in actor_overrides[:20]:
        lines.append(f"[ACTOR #{item['actor_id']}] {item['en']} -> {item['ar']} (default: {item['default_ar']})")
    for item in move_and_ui_overrides[:20]:
        lines.append(f"[{item['category'].upper()}] {item['id']}: {item['en']} -> {item['ar']}")

    return {
        "ok": True,
        "applied": bool(apply),
        "mod_dir": str(pack_dir),
        "dub_template_path": str(eff_dub_path),
        "review_csv_path": str(eff_rev_path),
        "readiness": readiness,
        "errors": [],
        "actor_overrides": actor_overrides,
        "move_and_ui_overrides": move_and_ui_overrides,
        "preview_count": preview_count,
        "untouched_defaults_count": untouched,
        "override_report": override_report,
        "validator_report": validator_report,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


def resolve_classic_host_executable(repo_root: str | Path | None = None,
                                    host: str = "sdl") -> Path | None:
    """Locate the Classic native host binary (`captain-classic-sdl` or `captain-match-window`)."""
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    exe_names = (
        ("captain-classic-sdl.exe", "captain-classic-sdl")
        if host == "sdl"
        else ("captain-match-window.exe", "captain-match-window")
    )
    candidates = [
        root / "build" / "task013-msvc-final",
        root / "build" / "w",
        root / "build" / "msvc",
        root / "build",
    ]
    for folder in candidates:
        for name in exe_names:
            candidate = folder / name
            if candidate.is_file():
                return candidate
    return None


CLASSIC_PREVIEW_SCENES: tuple[dict[str, Any], ...] = (
    {"id": "match_default", "label": "Match Default", "flags": ()},
    {"id": "duel_clash", "label": "Duel Clash", "flags": ("--preview-stats-compare",)},
    {"id": "campaign_intro", "label": "Campaign Intro", "flags": ("--story-preview",)},
    {"id": "set_piece", "label": "Set-Piece", "flags": ("--preview-set-piece",)},
    {"id": "xp_card", "label": "XP & Level-Up Card", "flags": ("--preview-xp-card",)},
    {"id": "special_banner", "label": "Special Banner", "flags": ("--preview-special-banner",)},
    {"id": "frontend", "label": "Frontend Dashboard", "flags": ("--preview-frontend",)},
    {"id": "mod_browser", "label": "Mod Browser", "flags": ("--preview-mod-browser",)},
)


def _resolve_preview_scene_flags(preview_scene: str, exe_path: Path | None) -> tuple[str, list[str]]:
    key = str(preview_scene or "match_default").strip() or "match_default"
    spec = next((s for s in CLASSIC_PREVIEW_SCENES if s["id"] == key), None)
    _require(spec is not None, f"Unknown Classic preview scene '{preview_scene}'")
    flags = list(spec["flags"])
    if "--preview-xp-card" in flags and exe_path is not None and exe_path.is_file():
        try:
            if b"--preview-xp-card" not in exe_path.read_bytes():
                flags = ["--preview-goal-flash" if f == "--preview-xp-card" else f for f in flags]
        except OSError:
            pass
    return key, flags


def build_classic_launch_command(mod_pack_dir: str | Path,
                                 *,
                                 repo_root: str | Path | None = None,
                                 host: str = "sdl",
                                 language: str = "ar",
                                 shader_preset: str | None = None,
                                 story_preview: bool = False,
                                 preview_scene: str = "match_default",
                                 extra_flags: tuple[str, ...] | list[str] = (),
                                 no_audio: bool = True,
                                 allow_missing_binaries: bool = True) -> dict[str, Any]:
    """Build the exact Classic host CLI command for a validated `--mod-pack` directory."""
    _require(host in ("sdl", "win32"), f"Unsupported Classic host '{host}'; expected 'sdl' or 'win32'")
    _require(language in LANGUAGES, f"Unsupported language '{language}'")
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parent.parent
    exe = resolve_classic_host_executable(root, host=host)
    exe_str = str(exe) if exe is not None else str(
        root / "build" / "task013-msvc-final" / ("captain-classic-sdl.exe" if host == "sdl" else "captain-match-window.exe")
    )
    analysis = root.parent / "Captain-Majid-analysis"
    pack = analysis / "field-ai-pipe-20261204.cmjpack"
    dist = analysis / "pass-distance-20261109.cmjpdist"
    vel = analysis / "shot-velocity-20261111.cmjball"

    missing: list[str] = []
    if exe is None or not exe.is_file():
        missing.append(exe_str)
    for req in (pack, dist, vel):
        if not req.is_file():
            missing.append(str(req))
    if not allow_missing_binaries and missing:
        raise ValidationError("Missing Classic runtime dependency: " + ", ".join(missing))

    scene_id, scene_flags = _resolve_preview_scene_flags(preview_scene, exe)
    cmd = [
        exe_str,
        str(pack),
        "--first-match",
        "--distance",
        str(dist),
        "--velocity",
        str(vel),
        "--lang" if host == "sdl" else "--language",
        language,
        "--mod-pack",
        str(Path(mod_pack_dir)),
    ]
    if shader_preset:
        cmd.extend(["--shader", str(shader_preset)])
    if story_preview and "--story-preview" not in scene_flags:
        cmd.append("--story-preview")
    for flg in scene_flags:
        if flg not in cmd:
            cmd.append(flg)
    for flg in extra_flags:
        sflg = str(flg).strip()
        if sflg and sflg not in cmd:
            cmd.append(sflg)
    if no_audio:
        cmd.append("--no-audio")

    command_line = subprocess.list2cmdline(cmd) if os.name == "nt" else " ".join(shlex.quote(arg) for arg in cmd)
    return {
        "host": host,
        "language": language,
        "preview_scene": scene_id,
        "preview_flags": scene_flags,
        "executable": exe_str,
        "command": cmd,
        "command_line": command_line,
        "ready_to_launch": not missing,
        "missing_requirements": missing,
    }


def launch_studio_classic_preview(mod_or_project: StudioProject | str | Path,
                                  asset_root: str | Path = ".",
                                  *,
                                  host: str = "sdl",
                                  language: str = "ar",
                                  preview_scene: str = "match_default",
                                  shader_preset: str | dict | None = None,
                                  no_audio: bool = True,
                                  dry_run: bool = False,
                                  runner=None,
                                  repo_root: str | Path | None = None) -> dict[str, Any]:
    """Launch compiled Classic Win32 or SDL2 host with selected language & preview scene (with clean headless fallback)."""
    temp_dir_obj = None
    try:
        if isinstance(mod_or_project, StudioProject):
            temp_dir_obj = tempfile.TemporaryDirectory(prefix="cmj-live-preview-")
            mod_dir = export_classic_mod_pack(
                mod_or_project,
                Path(temp_dir_obj.name) / "preview_mod_pack",
                asset_root,
                shader_preset=shader_preset,
            )
        else:
            mod_dir = Path(mod_or_project)
            _reject_links(mod_dir)
            _require(mod_dir.is_dir(), f"Mod pack folder does not exist: {mod_dir}")

        shader_id = shader_preset["id"] if isinstance(shader_preset, dict) else shader_preset
        launch = build_classic_launch_command(
            mod_dir,
            repo_root=repo_root,
            host=host,
            language=language,
            shader_preset=shader_id,
            preview_scene=preview_scene,
            no_audio=no_audio,
            allow_missing_binaries=True,
        )
        launched = False
        fallback_reason = None
        if not dry_run:
            if not launch["ready_to_launch"]:
                fallback_reason = "Missing Classic runtime dependency: " + ", ".join(launch["missing_requirements"])
            elif runner is not None:
                runner(launch["command"])
                launched = True
            else:
                subprocess.run(launch["command"], check=True)
                launched = True
        return {
            "ok": True,
            "mod_dir": str(mod_dir),
            "launched": launched,
            "fallback": fallback_reason is not None,
            "fallback_reason": fallback_reason,
            **launch,
        }
    finally:
        if temp_dir_obj is not None:
            temp_dir_obj.cleanup()


def run_classic_mod_wizard(project: StudioProject,
                           output_dir: str | Path,
                           asset_root: str | Path = ".",
                           *,
                           shader_preset: str | dict | None = None,
                           synth_audio_cues: tuple[str, ...] | list[str] | None = None,
                           audio_routes: dict[str, Any] | list[Any] | None = None,
                           team_lineup: dict[str, Any] | None = None,
                           rules_config: dict[str, Any] | str | None = None,
                           stage_overrides: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                           review_csv_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                           dub_template_rows: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                           dub_template_path: str | Path | None = None,
                           review_csv_path: str | Path | None = None,
                           custom_name_bank: list[dict[str, Any]] | tuple[dict[str, Any], ...] | None = None,
                           repo_root: str | Path | None = None,
                           host: str = "sdl",
                           language: str = "ar",
                           story_preview: bool = False,
                           no_audio: bool = True,
                           launch: bool = False,
                           runner: Callable[[list[str]], Any] | None = None) -> dict[str, Any]:
    """One-click Validate -> Export -> Validate Pack -> Launch Classic pipeline (blocking on any error)."""
    errors: list[str] = []
    audit: dict[str, Any] | None = None
    readiness: dict[str, Any] | None = None
    dest = Path(output_dir)

    try:
        _reject_links(dest)
        if dest.exists():
            errors.append(f"Export destination already exists; choose a new folder: {dest}")
        elif not dest.parent.is_dir():
            errors.append(f"Export parent folder does not exist: {dest.parent}")
        safety = validate_project_files(project, asset_root)
        if not safety.passed:
            errors.extend(f"{v.path}: {v.reason}" for v in safety.violations)
        audit = run_studio_self_audit(
            project,
            asset_root,
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=stage_overrides,
            shader_preset=shader_preset,
            synth_audio_cues=synth_audio_cues,
            audio_routes=audio_routes,
        )
        for diag in audit.get("findings", []):
            if diag.get("severity") == "error":
                errors.append(f"{diag.get('code')}: {diag.get('message')}")
        readiness = analyze_arabic_dub_readiness(
            dub_template_rows=dub_template_rows,
            review_rows=review_csv_rows,
            dub_template_path=dub_template_path,
            review_csv_path=review_csv_path,
            custom_name_bank=custom_name_bank,
            repo_root=repo_root,
        )
        for diag in readiness.get("diagnostics", []):
            if diag.get("severity") == "error":
                errors.append(f"{diag['source']} ({diag['code']}): {diag['message']}")
    except (ValidationError, OSError, ValueError) as exc:
        errors.append(str(exc))

    if errors:
        return {
            "ok": False,
            "stage": "validate",
            "errors": errors,
            "summary": f"Wizard blocked at Validate ({len(errors)} error(s)): {errors[0]}",
            "audit": audit,
            "readiness": readiness,
            "exported_dir": None,
            "validator_report": None,
            "override_report": None,
            "launch_info": None,
            "launched": False,
        }

    exported = export_classic_mod_pack(
        project,
        dest,
        asset_root,
        shader_preset=shader_preset,
        synth_audio_cues=synth_audio_cues,
        audio_routes=audio_routes,
        team_lineup=team_lineup,
        rules_config=rules_config,
        stage_overrides=stage_overrides,
    )
    override_report = None
    if review_csv_rows or dub_template_rows:
        override_report = export_approved_arabic_dub_overrides(
            review_csv_rows or (),
            exported,
            dub_template_rows=dub_template_rows or (),
        )

    validator = _import_tool_sibling("classic_mod_validator")
    validator_report = validator.validate_pack(exported)
    if not validator_report["valid"]:
        pack_errors = [
            f"{e['code']} ({e['path']}): {e['message']}"
            for e in validator_report["errors"]
        ]
        return {
            "ok": False,
            "stage": "post_validate",
            "errors": pack_errors,
            "summary": f"Wizard blocked by classic_mod_validator ({len(pack_errors)} error(s)).",
            "audit": audit,
            "readiness": readiness,
            "exported_dir": str(exported),
            "validator_report": validator_report,
            "override_report": override_report,
            "launch_info": None,
            "launched": False,
        }

    shader_id = shader_preset["id"] if isinstance(shader_preset, dict) else shader_preset
    launch_info = build_classic_launch_command(
        exported,
        repo_root=repo_root,
        host=host,
        language=language,
        shader_preset=shader_id,
        story_preview=story_preview,
        no_audio=no_audio,
        allow_missing_binaries=(not launch or runner is not None),
    )

    launched = False
    if launch:
        if runner is not None:
            runner(launch_info["command"])
        else:
            subprocess.Popen(launch_info["command"])
        launched = True

    return {
        "ok": True,
        "stage": "launched" if launched else "ready",
        "errors": [],
        "summary": (
            f"PASS · validated ({len(validator_report['files'])} files) -> exported {exported.name}"
            + (" -> launched Classic" if launched else " -> command ready")
        ),
        "audit": audit,
        "readiness": readiness,
        "exported_dir": str(exported),
        "validator_report": validator_report,
        "override_report": override_report,
        "launch_info": launch_info,
        "launched": launched,
    }


def _snapshot_for_diff(source: StudioProject | dict[str, Any] | str | Path) -> dict[str, Any]:
    """Normalize a StudioProject, mod bundle dict, or exported Classic mod folder into diff sections."""
    if isinstance(source, (str, Path)):
        path = Path(source)
        _reject_links(path)
        if path.is_dir():
            bundle = import_classic_mod_bundle(path)
        elif path.is_file():
            bundle = {"project": load_project(path)}
        else:
            raise ValidationError(f"Baseline path not found: {source}")
    elif isinstance(source, dict) and "project" in source:
        bundle = dict(source)
    elif isinstance(source, StudioProject):
        extras = getattr(source, "_mod_extras", None) or {}
        bundle = {"project": source, **copy.deepcopy(extras)}
    else:
        raise ValidationError("Diff source must be a StudioProject, mod bundle dict, or pack folder")

    project = bundle["project"]
    _require(isinstance(project, StudioProject), "Diff bundle 'project' must be a StudioProject")
    script_diag = validate_script_pack_diagnostics(project.scripts)
    scripts_dict = project.scripts.to_dict()
    vars_list = scripts_dict.get("variables", [])
    scripts_map: dict[str, Any] = {}
    for s in scripts_dict.get("scripts", []):
        sid = str(s["id"])
        single_fp = f"{script_pack_fingerprint({'version': 1, 'variables': vars_list, 'scripts': [s]}):016x}"
        scripts_map[sid] = {
            "hook": s.get("hook", ""),
            "enabled": bool(s.get("enabled", True)),
            "source": s.get("source", ""),
            "fingerprint_hex": single_fp,
        }

    shader = bundle.get("shader_preset")
    shader_norm = shader["id"] if isinstance(shader, dict) and "id" in shader else shader
    cues_raw = bundle.get("synth_audio_cues")
    if cues_raw:
        cues_norm = sorted(str(c) for c in cues_raw)
    elif bundle.get("audio_routes"):
        cues_norm = sorted(normalize_audio_cue_routes(bundle["audio_routes"]).keys())
    else:
        cues_norm = None
    stages_map = {
        int(st["stage_id"]): copy.deepcopy(st)
        for st in (bundle.get("stage_overrides") or ())
    }
    chars_map = {
        int(ch["id"]): copy.deepcopy(ch)
        for ch in project.characters.to_dict().get("characters", [])
    }
    names_map = {
        row["actor_id"]: dict(row["display_name"])
        for row in extract_name_bank_from_project(project)
    }
    scenes_map = {
        str(sc["id"]): sc
        for sc in (scene.to_dict() for scene in project.scenes)
    }
    return {
        "manifest": project.manifest.to_dict(),
        "characters": chars_map,
        "name_overrides": names_map,
        "scenes": scenes_map,
        "scripts": scripts_map,
        "scripts_fingerprint_hex": script_diag["fingerprint_hex"],
        "team_lineup": copy.deepcopy(bundle.get("team_lineup")),
        "rules_config": copy.deepcopy(bundle.get("rules_config")),
        "stage_overrides": stages_map,
        "shader_preset": shader_norm,
        "synth_audio_cues": cues_norm,
    }


def _diff_mapping(cur_map: dict[Any, Any],
                  base_map: dict[Any, Any],
                  *,
                  category: str,
                  tab_hint: str,
                  label_prefix: str = "") -> tuple[dict[str, Any], list[dict[str, Any]]]:
    cur_keys = set(cur_map)
    base_keys = set(base_map)
    added = sorted(cur_keys - base_keys, key=str)
    removed = sorted(base_keys - cur_keys, key=str)
    modified: list[dict[str, Any]] = []
    entries: list[dict[str, Any]] = []

    for key in added:
        klabel = f"{label_prefix}{key}"
        entries.append({
            "category": category,
            "kind": "added",
            "key": klabel,
            "detail": f"Added {category} entry '{klabel}'",
            "tab_hint": tab_hint,
        })
    for key in removed:
        klabel = f"{label_prefix}{key}"
        entries.append({
            "category": category,
            "kind": "removed",
            "key": klabel,
            "detail": f"Removed {category} entry '{klabel}'",
            "tab_hint": tab_hint,
        })
    for key in sorted(cur_keys & base_keys, key=str):
        cur_val, base_val = cur_map[key], base_map[key]
        if cur_val != base_val:
            if isinstance(cur_val, dict) and isinstance(base_val, dict):
                changed_fields = sorted(
                    k for k in set(cur_val) | set(base_val)
                    if cur_val.get(k) != base_val.get(k)
                )
            else:
                changed_fields = []
            klabel = f"{label_prefix}{key}"
            field_desc = ", ".join(changed_fields) if changed_fields else "value"
            modified.append({"key": key, "changed_fields": changed_fields})
            entries.append({
                "category": category,
                "kind": "modified",
                "key": klabel,
                "detail": f"Modified {category} '{klabel}' ({field_desc})",
                "tab_hint": tab_hint,
            })
    return {"added": added, "removed": removed, "modified": modified}, entries


def diff_studio_project_vs_pack(current: StudioProject | dict[str, Any] | str | Path,
                                baseline: StudioProject | dict[str, Any] | str | Path) -> dict[str, Any]:
    """Compare an edited StudioProject/bundle against a baseline pack folder, bundle, or project."""
    cur = _snapshot_for_diff(current)
    base = _snapshot_for_diff(baseline)
    entries: list[dict[str, Any]] = []

    manifest_sec, manifest_entries = _diff_mapping(
        cur["manifest"], base["manifest"], category="manifest", tab_hint="Mod Pack Exporter"
    )
    entries.extend(manifest_entries)

    chars_sec, chars_entries = _diff_mapping(
        cur["characters"], base["characters"], category="characters", tab_hint="Character Asset Manager", label_prefix="id="
    )
    entries.extend(chars_entries)

    names_sec, names_entries = _diff_mapping(
        cur["name_overrides"], base["name_overrides"], category="name_overrides", tab_hint="Character Asset Manager", label_prefix="actor="
    )
    entries.extend(names_entries)

    scenes_sec, scenes_entries = _diff_mapping(
        cur["scenes"], base["scenes"], category="scenes", tab_hint="Scene Builder"
    )
    entries.extend(scenes_entries)

    scripts_sec, scripts_entries = _diff_mapping(
        cur["scripts"], base["scripts"], category="scripts", tab_hint="Script & Logic Editor"
    )
    scripts_sec["baseline_fingerprint_hex"] = base["scripts_fingerprint_hex"]
    scripts_sec["current_fingerprint_hex"] = cur["scripts_fingerprint_hex"]
    scripts_sec["fingerprint_changed"] = base["scripts_fingerprint_hex"] != cur["scripts_fingerprint_hex"]
    entries.extend(scripts_entries)

    stages_sec, stages_entries = _diff_mapping(
        cur["stage_overrides"], base["stage_overrides"], category="stage_overrides", tab_hint="Team Lineup & Tactics", label_prefix="stage="
    )
    entries.extend(stages_entries)

    sections: dict[str, Any] = {
        "manifest": manifest_sec,
        "characters": chars_sec,
        "name_overrides": names_sec,
        "scenes": scenes_sec,
        "scripts": scripts_sec,
        "stage_overrides": stages_sec,
    }

    for key, cat, tab_hint in (
        ("team_lineup", "team_lineup", "Team Lineup & Tactics"),
        ("rules_config", "rules_config", "Team Lineup & Tactics"),
        ("shader_preset", "shader_preset", "Mod Pack Exporter"),
        ("synth_audio_cues", "synth_audio_cues", "Mod Pack Exporter"),
    ):
        c_val, b_val = cur[key], base[key]
        changed = c_val != b_val
        if c_val is None and b_val is None:
            status = "unchanged"
        elif b_val is None and c_val is not None:
            status = "added"
        elif b_val is not None and c_val is None:
            status = "removed"
        elif changed:
            status = "modified"
        else:
            status = "unchanged"
        sections[key] = {"status": status, "changed": changed, "baseline": b_val, "current": c_val}
        if changed:
            entries.append({
                "category": cat,
                "kind": status,
                "key": key,
                "detail": f"{status.capitalize()} {cat}: {b_val!r} -> {c_val!r}",
                "tab_hint": tab_hint,
            })

    has_changes = bool(entries)
    counts = {
        "added": sum(1 for e in entries if e["kind"] == "added"),
        "removed": sum(1 for e in entries if e["kind"] == "removed"),
        "modified": sum(1 for e in entries if e["kind"] == "modified"),
    }
    if not has_changes:
        summary = f"No changes vs baseline pack (scripts FNV-1a {cur['scripts_fingerprint_hex']})."
    else:
        summary = (
            f"Diff vs baseline: {len(entries)} change(s) "
            f"({counts['added']} added, {counts['modified']} modified, {counts['removed']} removed; "
            f"scripts {base['scripts_fingerprint_hex']} -> {cur['scripts_fingerprint_hex']})."
        )
    lines = [summary]
    for e in entries[:40]:
        lines.append(f"[{e['kind'].upper()}] {e['category']} ({e['key']}) -> {e['detail']} [{e['tab_hint']}]")
    if len(entries) > 40:
        lines.append(f"... and {len(entries) - 40} more change(s).")
    return {
        "has_changes": has_changes,
        "total_changes": len(entries),
        "counts": counts,
        "sections": sections,
        "entries": entries,
        "summary": summary,
        "formatted_report": "\n".join(lines),
    }


# Qt is intentionally imported below this boundary, on demand only.
_QT_TYPES = None


def create_window(controller: StudioController | None = None, asset_root: str | Path = "."):
    types = _qt_types()
    types["ensure_fonts"]()
    return types["CreatorStudioWindow"](controller or StudioController(), Path(asset_root))


def _qt_types():
    global _QT_TYPES
    if _QT_TYPES is not None:
        return _QT_TYPES
    try:
        from PySide6.QtCore import Qt, QTimer, QRectF, Signal
        from PySide6.QtGui import (
            QAction, QColor, QFont, QFontDatabase, QImage, QImageReader,
            QKeySequence, QPainter, QPen, QPixmap, QShortcut, QTransform,
        )
        from PySide6.QtWidgets import (
            QAbstractItemView, QApplication, QCheckBox, QColorDialog, QComboBox, QDialog, QDialogButtonBox, QFileDialog,
            QFormLayout, QFrame, QGraphicsItemGroup, QGraphicsScene, QGraphicsView, QGridLayout, QGroupBox,
            QHBoxLayout, QInputDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem, QMainWindow,
            QMessageBox, QPlainTextEdit, QProgressBar, QPushButton, QScrollArea, QSlider, QSpinBox,
            QSplitter, QTableWidget, QTableWidgetItem, QTabWidget, QToolBar, QTreeWidget, QTreeWidgetItem,
            QVBoxLayout, QWidget,
        )
    except ImportError as error:
        raise ValidationError("PySide6 is required for the desktop UI; CLI validation/export work without it") from error

    # UI classes are defined here so importing the module never imports Qt.
    # Their controller methods share exactly the same validation as the CLI.

    def ensure_fonts():
        # Windows' offscreen plugin can expose an empty font database. Load
        # existing system fonts only in that case; no assets or installation.
        if not QFontDatabase.families():
            if os.name == "nt":
                root = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
                for filename in ("segoeui.ttf", "seguisb.ttf", "arial.ttf", "consola.ttf", "YuGothR.ttc"):
                    path = root / filename
                    if path.is_file():
                        QFontDatabase.addApplicationFont(str(path))
            if "Segoe UI" in QFontDatabase.families():
                QApplication.setFont(QFont("Segoe UI", 10))

    class FormDialog(QDialog):
        """Typed small-record editor. Nested JSON is reserved for advanced fields."""
        def __init__(self, title, data, specs, parent=None):
            super().__init__(parent)
            self.setWindowTitle(title)
            self.resize(540, 420)
            self.original, self.fields = copy.deepcopy(data), {}
            self.specs = specs
            outer = QVBoxLayout(self)
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            body = QWidget()
            form = QFormLayout(body)
            for name, spec in specs.items():
                value = data.get(name, "")
                if isinstance(spec, tuple):
                    widget = QComboBox()
                    widget.addItems(spec)
                    widget.setCurrentText(str(value))
                elif spec == "bool":
                    widget = QCheckBox()
                    widget.setChecked(bool(value))
                elif spec in ("multiline", "json", "paths"):
                    widget = QPlainTextEdit()
                    widget.setMaximumHeight(120)
                    content = json.dumps(value, ensure_ascii=False, indent=2) if spec == "json" else (
                        "\n".join(value) if spec == "paths" else str(value))
                    widget.setPlainText(content)
                else:
                    widget = QLineEdit(str(value))
                if name.endswith("ar"):
                    widget.setLayoutDirection(Qt.RightToLeft)
                    if isinstance(widget, QLineEdit):
                        widget.setAlignment(Qt.AlignRight)
                self.fields[name] = widget
                form.addRow(name.replace("_", " "), widget)
            scroll.setWidget(body)
            outer.addWidget(scroll)
            buttons = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
            buttons.accepted.connect(self.accept)
            buttons.rejected.connect(self.reject)
            outer.addWidget(buttons)

        def values(self):
            result = copy.deepcopy(self.original)
            for name, widget in self.fields.items():
                spec = self.specs[name]
                if isinstance(widget, QComboBox):
                    value = widget.currentText()
                elif isinstance(widget, QCheckBox):
                    value = widget.isChecked()
                else:
                    value = widget.toPlainText() if isinstance(widget, QPlainTextEdit) else widget.text()
                    if spec == "int":
                        _require(re.fullmatch(r"-?[0-9]+", value, re.ASCII) is not None, f"{name}: expected integer")
                        value = int(value)
                    elif spec == "json":
                        value = strict_json_loads(value)
                    elif spec == "paths":
                        value = value.splitlines()
                result[name] = value
            return result

    class JsonDialog(QDialog):
        def __init__(self, title, data, parent=None):
            super().__init__(parent)
            self.setWindowTitle(title)
            self.resize(720, 580)
            layout = QVBoxLayout(self)
            self.editor = QPlainTextEdit()
            self.editor.setFont(QFont("Consolas", 10))
            self.editor.setPlainText(json.dumps(data, ensure_ascii=False, indent=2))
            layout.addWidget(self.editor)
            buttons = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
            buttons.accepted.connect(self.accept)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

        def values(self):
            return strict_json_loads(self.editor.toPlainText())

    class Page(QWidget):
        def __init__(self, window):
            super().__init__()
            self.window = window
            self.controller = window.controller

        def run(self, action, refresh=True):
            try:
                result = action()
                if refresh:
                    self.refresh()
                    self.window.update_title()
                return result
            except (ValidationError, OSError, ValueError) as error:
                QMessageBox.warning(self, "Check your changes", str(error))
                return None

        def button(self, text, action, layout):
            button = QPushButton(text)
            button.clicked.connect(lambda checked=False: action())
            layout.addWidget(button)
            return button

        def form_edit(self, title, data, specs, commit):
            dialog = FormDialog(title, data, specs, self)
            while dialog.exec() == QDialog.Accepted:
                try:
                    commit(dialog.values())
                    self.refresh()
                    self.window.update_title()
                    return
                except (ValidationError, ValueError, OSError) as error:
                    QMessageBox.warning(dialog, "Check your changes", str(error))

        def json_edit(self, title, data, commit):
            dialog = JsonDialog(title, data, self)
            while dialog.exec() == QDialog.Accepted:
                try:
                    commit(dialog.values())
                    self.refresh()
                    self.window.update_title()
                    return
                except (ValidationError, ValueError, OSError) as error:
                    QMessageBox.warning(dialog, "Check your changes", str(error))

    class SceneCanvas(QGraphicsView):
        def __init__(self):
            super().__init__()
            self.setScene(QGraphicsScene(self))
            self.setSceneRect(0, 0, 320, 240)
            self.setMinimumSize(360, 270)
            self.setBackgroundBrush(QColor("#101b28"))
            self.setRenderHint(QPainter.Antialiasing)
            self.snapshot_data = None
            self.root = Path(".")

        def render_snapshot(self, snapshot, root):
            self.snapshot_data, self.root = snapshot, root
            scene = self.scene()
            scene.clear()
            group = QGraphicsItemGroup()
            scene.addItem(group)
            for layer in snapshot["layers"]:
                if not layer["visible"]:
                    continue
                value = layer["value"]
                pixmap = QPixmap()
                try:
                    path = safe_asset_file(root, layer["asset_path"])
                    _check_signature(_asset_bytes(root, layer["asset_path"])[:32], layer["asset_path"])
                    reader = QImageReader(str(path))
                    size = reader.size()
                    if size.isValid() and size.width() * size.height() <= 16000000:
                        index = value["frame_index"] if reader.supportsAnimation() else 0
                        _require(index < 4096, "Animated preview frame exceeds decode limit")
                        if index and reader.jumpToImage(index):
                            image = reader.read()
                        else:
                            pixels = 0
                            for _ in range(index + 1):
                                image = reader.read()
                                if image.isNull():
                                    break
                                pixels += image.width() * image.height()
                                _require(pixels <= 64000000, "Animated preview pixel budget exceeded")
                        pixmap = QPixmap.fromImage(image)
                except (ValidationError, OSError):
                    pass
                if pixmap.isNull():
                    item = scene.addRect(0, 0, 84, 64, QPen(QColor("#64c9c0")), QColor("#234656"))
                    caption = scene.addSimpleText(layer["id"])
                    caption.setBrush(QColor("white"))
                    caption.setParentItem(item)
                    caption.setPos(4, 4)
                    item.setToolTip("Asset unavailable for preview: " + layer["asset_path"])
                else:
                    item = scene.addPixmap(pixmap)
                    item.setToolTip(layer["asset_path"] + f" · frame {value['frame_index']}")
                group.addToGroup(item)
                item.setPos(value["x"], value["y"])
                scale = value["scale_bp"] / 10000
                item.setTransform(QTransform().scale(-scale if value["flip_x"] else scale,
                                                     -scale if value["flip_y"] else scale))
                item.setOpacity(value["opacity_bp"] / 10000)
            camera = snapshot["camera"]
            group.setScale(camera["value"]["zoom_bp"] / 10000)
            group.setPos(-camera["resolved_pan_x"], -camera["resolved_pan_y"])
            if camera["value"]["flash_alpha"]:
                flash = scene.addRect(0, 0, 320, 240, QPen(Qt.NoPen), QColor("white"))
                flash.setOpacity(camera["value"]["flash_alpha"] / 10000)
                flash.setZValue(100000)
            self.fitInView(self.sceneRect(), Qt.KeepAspectRatio)

        def resizeEvent(self, event):
            super().resizeEvent(event)
            self.fitInView(self.sceneRect(), Qt.KeepAspectRatio)

    class Timeline(QWidget):
        scrub = Signal(int)

        def __init__(self):
            super().__init__()
            self.data, self.tick = None, 0
            self.setMinimumHeight(120)
            self.setToolTip("Click a track to scrub its frame")

        def paintEvent(self, event):
            painter = QPainter(self)
            painter.fillRect(self.rect(), QColor("#132434"))
            if not self.data:
                return
            rows = [(layer["id"], [k["tick"] for k in layer["keyframes"]]) for layer in self.data["layers"]]
            rows += [("Camera", [k["tick"] for k in self.data["camera_track"]]),
                     ("Dialogue", [c["start_tick"] for c in self.data["dialogue_cues"]]),
                     ("Audio", [c["tick"] for c in self.data["audio_cues"]])]
            width = max(1, self.width() - 130)
            duration = max(1, self.data["duration_ticks"] - 1)
            row_height = 23
            self.setMinimumHeight(26 + row_height * len(rows))
            for i in range(5):
                x = 120 + width * i / 4
                painter.setPen(QColor("#355267"))
                painter.drawLine(int(x), 20, int(x), self.height())
                painter.setPen(QColor("#a9c2d5"))
                painter.drawText(int(x), 15, str(round(duration * i / 4)))
            for index, (label, keys) in enumerate(rows):
                y = 38 + index * row_height
                painter.setPen(QColor("#dce9f0"))
                painter.drawText(6, y + 4, label[:17])
                for tick in keys:
                    x = 120 + width * tick / duration
                    painter.fillRect(QRectF(x - 3, y - 4, 7, 9), QColor("#51d1b3"))
            x = 120 + width * self.tick / duration
            painter.setPen(QPen(QColor("#ffbe6f"), 2))
            painter.drawLine(int(x), 22, int(x), self.height())

        def mousePressEvent(self, event):
            if self.data:
                position = (event.position().x() - 120) / max(1, self.width() - 130)
                self.scrub.emit(max(0, min(self.data["duration_ticks"] - 1,
                                           round(position * (self.data["duration_ticks"] - 1)))))

    class SceneBuilderTab(Page):
        def __init__(self, window):
            super().__init__(window)
            self.preview = None
            self.timer = QTimer(self)
            self.timer.timeout.connect(self.advance)
            layout = QVBoxLayout(self)
            toolbar = QHBoxLayout()
            self.scenes = QComboBox()
            self.scenes.setMinimumWidth(160)
            self.scenes.currentIndexChanged.connect(self.select_scene)
            toolbar.addWidget(self.scenes)
            self.button("New scene", self.new_scene, toolbar)
            self.button("Scene settings", self.scene_settings, toolbar)
            self.button("Delete scene", self.delete_scene, toolbar)
            toolbar.addWidget(QLabel("Special Move:"))
            self.special_move_combo = QComboBox()
            self.special_move_combo.setAccessibleName("Special move preview preset")
            for move_id in CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS:
                self.special_move_combo.addItem(move_id, move_id)
            toolbar.addWidget(self.special_move_combo)
            self.preview_move_button = self.button("Preview Move", self.load_special_move_preview, toolbar)
            self.flowchart_button = self.button("Story Flowchart…", self.open_story_flowchart, toolbar)
            self.story_simulator_button = self.button("Playtest Story…", lambda: self.window.open_story_simulator(), toolbar)
            toolbar.addStretch()
            layout.addLayout(toolbar)
            splitter = QSplitter()
            left = QWidget()
            left_layout = QVBoxLayout(left)
            self.tree = QTreeWidget()
            self.tree.setHeaderLabels(["Track / cue", "Frame", "Details"])
            self.tree.setColumnWidth(0, 145)
            self.tree.itemDoubleClicked.connect(lambda item, col: self.edit_selected())
            left_layout.addWidget(self.tree)
            actions = QHBoxLayout()
            self.add_kind = QComboBox()
            self.add_kind.addItems(["Layer", "Layer keyframe", "Camera keyframe", "Dialogue cue", "Audio cue", "Marker"])
            actions.addWidget(self.add_kind)
            self.button("Add", self.add_selected, actions)
            self.button("Edit", self.edit_selected, actions)
            self.button("Delete", self.delete_selected, actions)
            left_layout.addLayout(actions)
            splitter.addWidget(left)
            right = QWidget()
            right_layout = QVBoxLayout(right)
            preview_bar = QHBoxLayout()
            preview_bar.addWidget(QLabel("Live authoring preview · 320 × 240"))
            preview_bar.addStretch()
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            self.shader_preset_combo = QComboBox()
            self.shader_preset_combo.setAccessibleName("Scene shader preset")
            self.shader_preset_combo.addItem("(none)", "")
            for preset_id in renderer_mod.CLASSIC_SHADER_PRESETS:
                self.shader_preset_combo.addItem(preset_id, preset_id)
            self.shader_preset_combo.currentIndexChanged.connect(lambda *_: self.update_rendered_thumbnail())
            preview_bar.addWidget(QLabel("Shader"))
            preview_bar.addWidget(self.shader_preset_combo)
            self.preview_language = QComboBox()
            self.preview_language.setAccessibleName("Preview language direction")
            for lang_code, lang_label in (("en", "EN (LTR)"), ("ar", "AR (RTL)"), ("ja", "JA (LTR)")):
                self.preview_language.addItem(lang_label, lang_code)
            self.preview_language.setCurrentIndex(self.preview_language.findData("ar"))
            self.preview_language.currentIndexChanged.connect(lambda *_: self.update_rendered_thumbnail())
            preview_bar.addWidget(self.preview_language)
            right_layout.addLayout(preview_bar)

            preview_stage = QHBoxLayout()
            self.canvas = SceneCanvas()
            preview_stage.addWidget(self.canvas, 1)
            side_preview = QVBoxLayout()
            self.rendered_preview_label = QLabel("Frame preview")
            self.rendered_preview_label.setFixedSize(160, 120)
            self.rendered_preview_label.setAlignment(Qt.AlignCenter)
            self.rendered_preview_label.setStyleSheet("border: 1px solid #385366; background: #0e1c29;")
            side_preview.addWidget(self.rendered_preview_label)

            self.portrait_slot_container = QWidget()
            portrait_row = QHBoxLayout(self.portrait_slot_container)
            portrait_row.setContentsMargins(0, 0, 0, 0)
            self.playback_portrait_label = QLabel("Portrait")
            self.playback_portrait_label.setFixedSize(64, 64)
            self.playback_portrait_label.setAlignment(Qt.AlignCenter)
            self.playback_portrait_label.setStyleSheet("border: 1px solid #385366; background: #0e1c29;")
            portrait_row.addWidget(self.playback_portrait_label)
            portrait_meta = QVBoxLayout()
            self.playback_portrait_info = QLabel("Portrait: —")
            self.playback_portrait_info.setWordWrap(True)
            portrait_meta.addWidget(self.playback_portrait_info)
            self.fx_indicator_label = QLabel("FX: Steady")
            self.fx_indicator_label.setWordWrap(True)
            self.fx_indicator_label.setStyleSheet("padding: 2px 6px; border: 1px solid #385366; background: #10202e;")
            portrait_meta.addWidget(self.fx_indicator_label)
            portrait_row.addLayout(portrait_meta, 1)
            self.portrait_slot_container.setLayoutDirection(Qt.RightToLeft)
            side_preview.addWidget(self.portrait_slot_container)
            preview_stage.addLayout(side_preview)
            right_layout.addLayout(preview_stage, 1)

            self.rtl_live_banner = QLabel()
            self.rtl_live_banner.setTextFormat(Qt.PlainText)
            self.rtl_live_banner.setWordWrap(True)
            self.rtl_live_banner.setMinimumHeight(34)
            self.rtl_live_banner.setLayoutDirection(Qt.RightToLeft)
            self.rtl_live_banner.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            self.rtl_live_banner.setStyleSheet("border: 1px solid #385366; background: #0e1c29; padding: 4px 8px; color: #f6eedc;")
            right_layout.addWidget(self.rtl_live_banner)

            self.dialogue_labels = {}
            for lang in LANGUAGES:
                line = QLabel()
                line.setTextFormat(Qt.PlainText)
                line.setWordWrap(True)
                line.setMinimumHeight(28)
                line.setLayoutDirection(Qt.RightToLeft if lang == "ar" else Qt.LeftToRight)
                line.setAlignment(Qt.AlignRight if lang == "ar" else Qt.AlignLeft)
                self.dialogue_labels[lang] = line
                right_layout.addWidget(line)
            self.frame_info = QLabel()
            self.frame_info.setTextFormat(Qt.PlainText)
            right_layout.addWidget(self.frame_info)
            splitter.addWidget(right)
            splitter.setSizes([510, 500])
            layout.addWidget(splitter, 1)
            timeline_scroll = QScrollArea()
            timeline_scroll.setWidgetResizable(True)
            timeline_scroll.setMaximumHeight(200)
            self.timeline = Timeline()
            timeline_scroll.setWidget(self.timeline)
            self.timeline.scrub.connect(lambda tick: self.scrubber.setValue(tick))
            layout.addWidget(timeline_scroll)
            playback = QHBoxLayout()
            self.play_button = self.button("Play", self.toggle_play, playback)
            self.button("◀", lambda: self.scrubber.setValue(self.scrubber.value() - 1), playback)
            self.scrubber = QSlider(Qt.Horizontal)
            self.scrubber.valueChanged.connect(self.scrub)
            playback.addWidget(self.scrubber, 1)
            self.tick_spinbox = QSpinBox()
            self.tick_spinbox.setAccessibleName("Timeline tick")
            self.tick_spinbox.setRange(0, 0)
            self.tick_spinbox.valueChanged.connect(self._on_tick_spinbox)
            playback.addWidget(self.tick_spinbox)
            self.button("▶", lambda: self.scrubber.setValue(self.scrubber.value() + 1), playback)
            self.loop_checkbox = QCheckBox("Loop")
            playback.addWidget(self.loop_checkbox)
            layout.addLayout(playback)

            self.story_flowchart_card = QGroupBox("Story Branch Flowchart")
            self.story_flowchart_card.setMaximumHeight(92)
            card_row = QHBoxLayout(self.story_flowchart_card)
            card_meta = QVBoxLayout()
            self.story_graph_status_label = QLabel("Story Graph: —")
            self.story_graph_status_label.setWordWrap(True)
            self.story_graph_ascii_label = QLabel("(no scenes)")
            self.story_graph_ascii_label.setTextFormat(Qt.PlainText)
            self.story_graph_ascii_label.setWordWrap(True)
            card_meta.addWidget(self.story_graph_status_label)
            card_meta.addWidget(self.story_graph_ascii_label)
            card_row.addLayout(card_meta, 1)
            self.story_inspect_button = self.button("Open Flowchart…", self.open_story_flowchart, card_row)
            layout.addWidget(self.story_flowchart_card)
            self._story_flowchart_dialog = None

        def _refresh_story_flowchart_card(self):
            report = analyze_story_branch_graph(self.controller.project)
            self.story_graph_status_label.setText(report["summary"])
            if report["errors"] > 0:
                self.story_graph_status_label.setStyleSheet("color: #ff9e9e;")
            elif report["warnings"] > 0:
                self.story_graph_status_label.setStyleSheet("color: #ffd88a;")
            else:
                self.story_graph_status_label.setStyleSheet("color: #8fe8c8;")
            compact_lines = [line for line in report["ascii_flowchart"].splitlines() if line.strip()][:2]
            self.story_graph_ascii_label.setText(" | ".join(compact_lines) if compact_lines else "(empty)")
            if getattr(self, "_story_flowchart_dialog", None) is not None and self._story_flowchart_dialog.isVisible():
                self._story_flowchart_dialog.load_source(self.controller.project)

        def select_scene_by_id(self, scene_id: str) -> bool:
            idx = self.scenes.findText(str(scene_id))
            if idx < 0:
                return False
            self.scenes.setCurrentIndex(idx)
            return True

        def _jump_from_flowchart(self, scene_id: str):
            if hasattr(self.window, "tabs"):
                self.window.tabs.setCurrentWidget(self)
            self.select_scene_by_id(scene_id)

        def open_story_flowchart(self, story_source=None, *, show: bool = True):
            source = self.controller.project if story_source is None or isinstance(story_source, bool) else story_source
            if self._story_flowchart_dialog is None:
                self._story_flowchart_dialog = StoryFlowchartDialog(
                    source,
                    on_jump_to_scene=self._jump_from_flowchart,
                    parent=self,
                )
            else:
                self._story_flowchart_dialog.load_source(source)
            if show:
                self._story_flowchart_dialog.show()
                self._story_flowchart_dialog.raise_()
            return self._story_flowchart_dialog

        def selected_document(self):
            identity = self.scenes.currentText()
            return next((s for s in self.controller.project.scenes if s.to_dict()["id"] == identity), None)

        def refresh(self):
            identity, tick = self.scenes.currentText(), self.scrubber.value()
            self.timer.stop()
            self.scenes.blockSignals(True)
            self.scenes.clear()
            self.scenes.addItems([s.to_dict()["id"] for s in self.controller.project.scenes])
            if identity:
                self.scenes.setCurrentIndex(max(0, self.scenes.findText(identity)))
            self.scenes.blockSignals(False)
            self.select_scene()
            self.scrubber.setValue(min(tick, self.scrubber.maximum()))
            self._refresh_story_flowchart_card()

        def select_scene(self, *args):
            self.timer.stop()
            self.play_button.setText("Play")
            self.tree.clear()
            document = self.selected_document()
            self.preview = ScenePreviewController(document) if document else None
            self.scrubber.setEnabled(document is not None)
            self.tick_spinbox.setEnabled(document is not None)
            self.play_button.setEnabled(document is not None)
            self.timeline.data = document.to_dict() if document else None
            if not document:
                self.canvas.scene().clear()
                self.rendered_preview_label.clear()
                self.rendered_preview_label.setText("No scene")
                self.playback_portrait_label.clear()
                self.playback_portrait_label.setText("Portrait")
                self.playback_portrait_info.setText("Portrait: —")
                self.fx_indicator_label.setText("FX: Steady")
                self.fx_indicator_label.setStyleSheet("padding: 2px 6px; border: 1px solid #385366; background: #10202e;")
                self.rtl_live_banner.clear()
                self.tick_spinbox.blockSignals(True)
                self.tick_spinbox.setRange(0, 0)
                self.tick_spinbox.setValue(0)
                self.tick_spinbox.blockSignals(False)
                self.frame_info.setText("Create a scene to begin.")
                for label in self.dialogue_labels.values():
                    label.clear()
                self.timeline.update()
                return
            data = document.to_dict()
            self.scrubber.blockSignals(True)
            self.scrubber.setRange(0, data["duration_ticks"] - 1)
            self.scrubber.setValue(0)
            self.scrubber.blockSignals(False)
            self.tick_spinbox.blockSignals(True)
            self.tick_spinbox.setRange(0, data["duration_ticks"] - 1)
            self.tick_spinbox.setValue(0)
            self.tick_spinbox.blockSignals(False)
            self.timer.setInterval(max(1, round(1000 / data["fps"])))

            def row(parent, label, frame, details, collection, record, track=None):
                item = QTreeWidgetItem(parent, [label, str(frame), details])
                item.setData(0, Qt.UserRole, (collection, record, track))
                return item

            for layer in data["layers"]:
                item = row(self.tree, layer["id"], "", layer["kind"], "layers", layer)
                for key in layer["keyframes"]:
                    row(item, "Keyframe", key["tick"], f"x {key['x']}, y {key['y']} · {key['easing']}",
                        "keyframes", key, layer["id"])
                item.setExpanded(True)
            for key in data["camera_track"]:
                row(self.tree, "Camera", key["tick"], f"pan {key['pan_x']},{key['pan_y']} · zoom {key['zoom_bp']}",
                    "camera_track", key)
            for cue in data["dialogue_cues"]:
                row(self.tree, cue["id"], f"{cue['start_tick']}–{cue['end_tick']}", cue["text"]["en"][:45],
                    "dialogue_cues", cue)
            for cue in data["audio_cues"]:
                row(self.tree, cue["id"], cue["tick"], cue["bgm_cue"] or cue["sfx_cue"], "audio_cues", cue)
            for marker in data["markers"]:
                row(self.tree, marker["id"], marker["tick"], "Marker", "markers", marker)
            self.scrub(0)

        def show_snapshot(self, snapshot):
            self.canvas.render_snapshot(snapshot, self.window.asset_root)
            for lang, label in self.dialogue_labels.items():
                lines = []
                for item in snapshot["dialogue"]:
                    cue = item["cue"]
                    speaker = cue["speaker"][lang]
                    lines.append((speaker + ": " if speaker else "") + cue["text"][lang])
                label.setText("\n".join(lines))
            duration = self.preview.scene.to_dict()["duration_ticks"]
            camera = snapshot["camera"]["value"]
            flash_pct = round(camera["flash_alpha"] / 100)
            shake_amp = camera["shake_amplitude"]
            fx_parts = []
            if flash_pct > 0:
                fx_parts.append(f"FLASH {flash_pct}%")
            if shake_amp > 0:
                fx_parts.append(f"SHAKE ±{shake_amp}px ({snapshot['camera']['shake_x']},{snapshot['camera']['shake_y']})")
            if fx_parts:
                self.fx_indicator_label.setText(" · ".join(fx_parts))
                self.fx_indicator_label.setStyleSheet(
                    "padding: 2px 6px; border: 1px solid #ffbe6f; background: #5a2824; color: #fff3b0; font-weight: bold;"
                )
            else:
                self.fx_indicator_label.setText("FX: Steady")
                self.fx_indicator_label.setStyleSheet("padding: 2px 6px; border: 1px solid #385366; background: #10202e;")
            fx_summary = " · ".join(fx_parts) if fx_parts else "Steady"
            self.frame_info.setText(
                f"Frame {snapshot['tick']} / {duration - 1}  ·  "
                f"Zoom {camera['zoom_bp'] / 100:g}%  ·  {fx_summary}  ·  BGM {snapshot['active_bgm'] or '—'}"
            )
            self.timeline.tick = snapshot["tick"]
            self.timeline.update()
            self.tick_spinbox.blockSignals(True)
            self.tick_spinbox.setValue(snapshot["tick"])
            self.tick_spinbox.blockSignals(False)
            self.update_rendered_thumbnail(snapshot["tick"])

        def _on_tick_spinbox(self, value):
            if self.scrubber.value() != value:
                self.scrubber.setValue(value)

        def _apply_preview_direction(self, lang: str):
            is_rtl = (lang == "ar")
            self.rtl_live_banner.setLayoutDirection(Qt.RightToLeft if is_rtl else Qt.LeftToRight)
            self.rtl_live_banner.setAlignment((Qt.AlignRight if is_rtl else Qt.AlignLeft) | Qt.AlignVCenter)
            self.portrait_slot_container.setLayoutDirection(Qt.RightToLeft if is_rtl else Qt.LeftToRight)
            for code, lbl in self.dialogue_labels.items():
                if code == lang:
                    lbl.setStyleSheet("border: 1px solid #65d3b6; background: #162b3b; padding: 3px 6px; border-radius: 3px;")
                else:
                    lbl.setStyleSheet("")

        def _update_live_rtl_and_portrait(self, document, tick: int, lang: str, shader):
            snapshot = evaluate_scene(document, tick)
            self._apply_preview_direction(lang)
            live_lines = []
            for item in snapshot["dialogue"]:
                cue = item["cue"]
                speaker = cue["speaker"].get(lang, "")
                live_lines.append((speaker + ": " if speaker else "") + cue["text"].get(lang, ""))
            self.rtl_live_banner.setText("\n".join(live_lines) if live_lines else "—")

            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            staged = getattr(self.controller.project, "_staged_assets", None)
            portrait_info = renderer_mod.resolve_scene_portrait_for_tick(
                document.to_dict(),
                catalog=self.controller.project.characters.to_dict(),
                tick=tick,
                asset_root=self.window.asset_root,
                language=lang,
                shader_preset=shader,
                staged_assets=staged,
                size=64,
                allow_pillow=False,
            )
            if portrait_info is not None:
                self.playback_portrait_label.setPixmap(QPixmap.fromImage(QImage.fromData(portrait_info["png"], "PNG")))
                self.playback_portrait_info.setText(
                    f"{portrait_info['label'] or ('Actor #' + str(portrait_info['actor_id']))} · {portrait_info['expression']}"
                )
            else:
                self.playback_portrait_label.clear()
                self.playback_portrait_label.setText("No portrait")
                self.playback_portrait_info.setText("Portrait: —")

        def render_scrubbed_frame_png(self, tick=None) -> bytes | None:
            document = self.selected_document()
            if not document:
                return None
            t = int(self.scrubber.value() if tick is None else tick)
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            shader = self.shader_preset_combo.currentData() or None
            lang = self.preview_language.currentData() or "ar"
            staged = getattr(self.controller.project, "_staged_assets", None)
            doc_dict = document.to_dict()
            try:
                return renderer_mod.render_scene_thumbnail_png(
                    doc_dict,
                    self.window.asset_root,
                    tick=t,
                    width=160,
                    height=120,
                    language=lang,
                    catalog=self.controller.project.characters.to_dict(),
                    allow_pillow=False,
                    shader_preset=shader,
                    staged_assets=staged,
                )
            except renderer_mod.ValidationError as exc:
                if "frame_index" not in str(exc):
                    raise
                preview_doc = copy.deepcopy(doc_dict)
                for lyr in preview_doc.get("layers", []):
                    for kf in lyr.get("keyframes", []):
                        kf["frame_index"] = 0
                return renderer_mod.render_scene_thumbnail_png(
                    preview_doc,
                    self.window.asset_root,
                    tick=t,
                    width=160,
                    height=120,
                    language=lang,
                    catalog=self.controller.project.characters.to_dict(),
                    allow_pillow=False,
                    shader_preset=shader,
                    staged_assets=staged,
                )

        def update_rendered_thumbnail(self, tick=None):
            document = self.selected_document()
            t = int(self.scrubber.value() if tick is None else tick)
            lang = self.preview_language.currentData() or "ar"
            shader = self.shader_preset_combo.currentData() or None
            self._apply_preview_direction(lang)
            if document is not None:
                self._update_live_rtl_and_portrait(document, t, lang, shader)
            try:
                png = self.render_scrubbed_frame_png(t)
            except (ValidationError, OSError, ValueError):
                png = None
            if not png:
                self.rendered_preview_label.clear()
                self.rendered_preview_label.setText("No preview")
                return
            self.rendered_preview_label.setPixmap(QPixmap.fromImage(QImage.fromData(png, "PNG")))

        def scrub(self, tick):
            if self.preview:
                self.timer.stop()
                self.play_button.setText("Play")
                self.show_snapshot(self.preview.seek(tick))

        def toggle_play(self):
            if not self.preview:
                return
            if self.preview.playing:
                self.timer.stop()
                self.preview.pause()
                self.play_button.setText("Play")
            else:
                duration = self.preview.scene.to_dict()["duration_ticks"]
                if self.preview.tick + 1 >= duration:
                    self.preview.seek(0)
                    self.scrubber.blockSignals(True)
                    self.scrubber.setValue(0)
                    self.scrubber.blockSignals(False)
                self.show_snapshot(self.preview.play())
                self.play_button.setText("Pause")
                self.timer.start()

        def advance(self):
            if self.preview:
                duration = self.preview.scene.to_dict()["duration_ticks"]
                if self.preview.tick + 1 >= duration and self.loop_checkbox.isChecked():
                    self.preview.seek(0)
                    snapshot = self.preview.play()
                else:
                    snapshot = self.preview.advance()
                self.scrubber.blockSignals(True)
                self.scrubber.setValue(snapshot["tick"])
                self.scrubber.blockSignals(False)
                self.show_snapshot(snapshot)
                if not self.preview.playing:
                    self.timer.stop()
                    self.play_button.setText("Play")

        def load_special_move_preview(self, move_id: str | None = None, *, autoplay: bool = False):
            chosen = move_id if isinstance(move_id, str) and move_id else (self.special_move_combo.currentData() or "drive_shot")
            scene_doc = build_special_move_preview_scene(chosen)
            scene_id = scene_doc.to_dict()["id"]
            aid = CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS[chosen]["actor_id"]
            existing_chars = self.controller.project.characters.to_dict().get("characters", [])
            if not any(int(c["id"]) == aid for c in existing_chars):
                spec_speaker = CLASSIC_SPECIAL_MOVE_PREVIEW_PRESETS[chosen]["speaker"]
                dub = next((row for row in CLASSIC_DEFAULT_DUB_ACTORS if row["actor_id"] == aid), None)
                char_entry = new_character(aid)
                if dub:
                    char_entry["names"] = {
                        "en": dub["en"],
                        "ar": spec_speaker["ar"] if aid != 1 or chosen != "twin_shot" else "تسوباسا أوزورا",
                        "ja": dub["ja"],
                    }
                else:
                    char_entry["names"] = dict(spec_speaker)
                updated_project = copy.deepcopy(self.controller.project)
                existing_chars.append(char_entry)
                existing_chars.sort(key=lambda c: int(c["id"]))
                updated_project.characters = CharacterCatalog.from_dict({"version": 1, "characters": existing_chars})
                self.controller.replace_project(updated_project)
            if any(s.to_dict()["id"] == scene_id for s in self.controller.project.scenes):
                self.controller.replace_scene(scene_id, scene_doc)
            else:
                self.controller.add_scene(scene_doc)
            self.refresh()
            self.scenes.setCurrentText(scene_id)
            if autoplay:
                self.toggle_play()
            return scene_doc

        def new_scene(self):
            identity, ok = QInputDialog.getText(self, "New scene", "Scene ID")
            if ok:
                self.run(lambda: self.controller.add_scene(SceneDocument.new(identity)))
                self.scenes.setCurrentText(identity)

        def scene_settings(self):
            document = self.selected_document()
            if document:
                data = document.to_dict()
                self.form_edit("Scene settings", data, {"id": "text", "duration_ticks": "int", "fps": "int"},
                               lambda edited: self.controller.replace_scene(data["id"], SceneDocument.from_dict(edited)))

        def delete_scene(self):
            document = self.selected_document()
            if document and self.window.confirm_delete("Delete this scene and its tracks?"):
                self.run(lambda: self.controller.delete_scene(document.to_dict()["id"]))

        def edit_record(self, collection, record, track=None, identity=None):
            scene_id = self.scenes.currentText()
            if collection == "dialogue_cues":
                editable = {k: v for k, v in record.items() if k not in ("text", "speaker")}
                editable.update({f"{group}_{lang}": record[group][lang]
                                 for group in ("speaker", "text") for lang in LANGUAGES})
                specs = {"id": "text", "start_tick": "int", "end_tick": "int"}
                specs.update({f"speaker_{lang}": "text" for lang in LANGUAGES})
                specs.update({f"text_{lang}": "multiline" for lang in LANGUAGES})
                specs["choices"] = "json"
            else:
                editable = record
                specs = {name: ("bool" if type(value) is bool else "int" if type(value) is int else "text")
                         for name, value in record.items() if name != "keyframes"}
                if "kind" in specs:
                    specs["kind"] = LAYER_KINDS
                if "easing" in specs:
                    specs["easing"] = ("step", "linear")

            def commit(edited):
                if collection == "dialogue_cues":
                    for group in ("text", "speaker"):
                        edited[group] = {lang: edited.pop(f"{group}_{lang}") for lang in LANGUAGES}
                if identity is None:
                    self.controller.add_record(scene_id, collection, edited, track_id=track)
                else:
                    self.controller.replace_record(scene_id, collection, identity, edited, track_id=track)
            self.form_edit(collection.replace("_", " ").title(), editable, specs, commit)

        def selected_record(self):
            item = self.tree.currentItem()
            return item.data(0, Qt.UserRole) if item else None

        def add_selected(self):
            if not self.preview:
                return
            tick = self.scrubber.value()
            kind = self.add_kind.currentIndex()
            if kind == 0:
                self.edit_record("layers", {"id": "new_layer", "kind": "character_sprite",
                                           "asset_path": "assets/character.png", "keyframes": [new_layer_key(0)]})
            elif kind == 1:
                selected = self.selected_record()
                if not selected or selected[0] not in ("layers", "keyframes"):
                    QMessageBox.information(self, "Select a layer", "Select a layer or one of its keyframes first.")
                    return
                track = selected[1]["id"] if selected[0] == "layers" else selected[2]
                self.edit_record("keyframes", new_layer_key(tick), track)
            elif kind == 2:
                self.edit_record("camera_track", new_camera_key(tick))
            elif kind == 3:
                self.edit_record("dialogue_cues", {"id": "new_line", "start_tick": tick,
                    "end_tick": min(tick + 60, self.preview.scene.to_dict()["duration_ticks"]),
                    "speaker": dict.fromkeys(LANGUAGES, ""),
                    "text": {"en": "Your line", "ar": "اكتب الحوار", "ja": "セリフ"}, "choices": []})
            elif kind == 4:
                self.edit_record("audio_cues", {"id": "new_audio", "tick": tick, "bgm_cue": "", "sfx_cue": "assets/cue.wav"})
            else:
                self.edit_record("markers", {"id": "new_marker", "tick": tick})

        def edit_selected(self):
            selected = self.selected_record()
            if selected:
                collection, record, track = selected
                identity = record["tick"] if collection in ("keyframes", "camera_track") else record["id"]
                self.edit_record(collection, record, track, identity)

        def delete_selected(self):
            selected = self.selected_record()
            if selected and self.window.confirm_delete("Delete the selected track or cue?"):
                collection, record, track = selected
                identity = record["tick"] if collection in ("keyframes", "camera_track") else record["id"]
                self.run(lambda: self.controller.delete_record(self.scenes.currentText(), collection, identity, track_id=track))

    class PlayerNameBankTable(QWidget):
        """Tabular EN / Arabic(RTL) / JA dub name-bank editor for Classic actor IDs 1..255."""

        def __init__(self, parent=None):
            super().__init__(parent)
            self._updating = False
            outer = QVBoxLayout(self)
            outer.setContentsMargins(0, 0, 0, 0)
            outer.setSpacing(6)
            self.table = QTableWidget(0, 4)
            self.table.setHorizontalHeaderLabels(["Actor ID", "English", "Arabic (RTL)", "Japanese"])
            self.table.setColumnWidth(0, 72)
            self.table.setColumnWidth(1, 150)
            self.table.setColumnWidth(2, 160)
            self.table.setColumnWidth(3, 140)
            self.table.setMinimumHeight(130)
            self.table.setMaximumHeight(190)
            self.table.itemChanged.connect(self._on_table_changed)
            self.table.currentCellChanged.connect(self._on_current_cell_changed)
            outer.addWidget(self.table)

            preview_row = QHBoxLayout()
            preview_row.addWidget(QLabel("RTL Preview:"))
            self.rtl_preview = QLabel("—")
            self.rtl_preview.setLayoutDirection(Qt.RightToLeft)
            self.rtl_preview.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            self.rtl_preview.setStyleSheet("border: 1px solid #385366; background: #0e1c29; padding: 4px 8px; border-radius: 4px;")
            preview_row.addWidget(self.rtl_preview, 1)
            outer.addLayout(preview_row)

            self.diagnostics_label = QLabel("Name bank: 0 actors, 0 error(s), 0 warning(s).")
            self.diagnostics_label.setWordWrap(True)
            outer.addWidget(self.diagnostics_label)

        def load_entries(self, entries):
            self._updating = True
            try:
                self.table.setRowCount(0)
                for row_data in entries:
                    row = self.table.rowCount()
                    self.table.insertRow(row)
                    aid = row_data.get("actor_id", "")
                    names = row_data.get("display_name") if isinstance(row_data.get("display_name"), dict) else row_data
                    vals = (
                        str(aid),
                        str(row_data.get("en", names.get("en", ""))),
                        str(row_data.get("ar", names.get("ar", ""))),
                        str(row_data.get("ja", names.get("ja", ""))),
                    )
                    for col, text in enumerate(vals):
                        item = QTableWidgetItem(text)
                        if col == 2:
                            item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                        self.table.setItem(row, col, item)
            finally:
                self._updating = False
            self.validate_entries()

        def select_actor_row(self, actor_id: int | str) -> bool:
            target = str(actor_id).strip()
            for row in range(self.table.rowCount()):
                item = self.table.item(row, 0)
                if item and item.text().strip() == target:
                    self.table.setCurrentCell(row, 2)
                    self.table.scrollToItem(self.table.item(row, 2))
                    return True
            return False
            self._update_rtl_preview(0 if self.table.rowCount() else -1)

        def raw_entries(self):
            rows = []
            for row in range(self.table.rowCount()):
                aid_item = self.table.item(row, 0)
                en_item = self.table.item(row, 1)
                ar_item = self.table.item(row, 2)
                ja_item = self.table.item(row, 3)
                aid_text = aid_item.text().strip() if aid_item else ""
                en_text = en_item.text() if en_item else ""
                ar_text = ar_item.text() if ar_item else ""
                ja_text = ja_item.text() if ja_item else ""
                if not (aid_text or en_text.strip() or ar_text.strip() or ja_text.strip()):
                    continue
                rows.append({
                    "actor_id": aid_text,
                    "en": en_text,
                    "ar": ar_text,
                    "ja": ja_text,
                })
            return rows

        def add_empty_row(self, actor_id=None):
            used = set()
            for r in self.raw_entries():
                try:
                    used.add(int(r["actor_id"]))
                except (TypeError, ValueError):
                    pass
            if actor_id is None:
                actor_id = next((i for i in range(1, MAX_CLASSIC_ACTOR_ID + 1) if i not in used), 1)
            self._updating = True
            try:
                row = self.table.rowCount()
                self.table.insertRow(row)
                for col, text in enumerate((str(actor_id), "", "", "")):
                    item = QTableWidgetItem(text)
                    if col == 2:
                        item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                    self.table.setItem(row, col, item)
                self.table.setCurrentCell(row, 1)
            finally:
                self._updating = False
            self.validate_entries()

        def select_actor_row(self, actor_id: int | str) -> bool:
            target = str(actor_id).strip()
            for row in range(self.table.rowCount()):
                item = self.table.item(row, 0)
                if item and item.text().strip() == target:
                    self.table.setCurrentCell(row, 2)
                    self.table.scrollToItem(self.table.item(row, 2))
                    return True
            return False

        def validate_entries(self):
            report = validate_name_bank_entries(self.raw_entries())
            notes = ""
            if report["diagnostics"]:
                top = "; ".join(d["message"] for d in report["diagnostics"][:3])
                notes = f" · {top}"
            self.diagnostics_label.setText(f"{report['summary']}{notes}")
            return report

        def _update_rtl_preview(self, row):
            if row < 0 or row >= self.table.rowCount():
                self.rtl_preview.setText("—")
                return
            aid_item = self.table.item(row, 0)
            ar_item = self.table.item(row, 2)
            ar_text = (ar_item.text() if ar_item else "").strip()
            aid_text = (aid_item.text() if aid_item else "").strip()
            if ar_text:
                fit = preview_arabic_line_fit_diagnostics(ar_text, category="actor")
                self.rtl_preview.setText(f"#{aid_text}: {ar_text}  |  {fit['hint_text']}")
            else:
                self.rtl_preview.setText("—")

        def _on_current_cell_changed(self, row, _col, _prev_row, _prev_col):
            self._update_rtl_preview(row)

        def _on_table_changed(self, item):
            if self._updating:
                return
            self.validate_entries()
            self._update_rtl_preview(item.row())

    class CharacterManagerTab(Page):
        def __init__(self, window):
            super().__init__(window)
            self.identity = None
            self._drafts = {}
            layout = QHBoxLayout(self)
            sidebar = QVBoxLayout()
            sidebar.addWidget(QLabel("Classic IDs 0–255 · new characters 256+"))
            self.characters = QListWidget()
            self.characters.currentRowChanged.connect(self.select_character)
            sidebar.addWidget(self.characters, 1)
            buttons = QHBoxLayout()
            self.button("New", self.new_profile, buttons)
            self.button("Delete", self.delete_profile, buttons)
            sidebar.addLayout(buttons)
            layout.addLayout(sidebar, 1)
            right = QVBoxLayout()
            form = QFormLayout()
            self.id_field = QLineEdit()
            form.addRow("Character ID", self.id_field)
            self.name_fields = {}
            for lang in LANGUAGES:
                widget = QLineEdit()
                if lang == "ar":
                    widget.setLayoutDirection(Qt.RightToLeft)
                    widget.setAlignment(Qt.AlignRight)
                self.name_fields[lang] = widget
                form.addRow("Name " + lang.upper(), widget)
            right.addLayout(form)
            buttons = QHBoxLayout()
            self.button("Apply ID / names", self.apply_names, buttons)
            self.button("Palette / special moves / profile JSON", self.advanced, buttons)
            self.formation_swap_button = self.button("Formation / Swap…", self.open_formation_editor, buttons)
            self.kit_palette_customizer_button = self.button(
                "Team Kit & Asset Pack…",
                lambda: self.window.open_team_kit_palette_customizer(),
                buttons,
            )
            right.addLayout(buttons)

            preview_row = QHBoxLayout()
            self.thumbnail_label = QLabel("Portrait preview")
            self.thumbnail_label.setFixedSize(72, 72)
            self.thumbnail_label.setAlignment(Qt.AlignCenter)
            self.thumbnail_label.setStyleSheet("border: 1px solid #385366; background: #0e1c29;")
            preview_row.addWidget(self.thumbnail_label)
            palette_col = QVBoxLayout()
            palette_controls = QHBoxLayout()
            self.preview_expression = QComboBox()
            self.preview_expression.addItems(PORTRAIT_EXPRESSIONS)
            self.preview_expression.currentIndexChanged.connect(lambda *_: self.update_thumbnail_preview())
            palette_controls.addWidget(QLabel("Expr"))
            palette_controls.addWidget(self.preview_expression)
            self.palette_preset = QComboBox()
            self.palette_preset.addItems(["nankatsu_blue", "toho_navy", "furano_green", "musashi_crimson", "azumaichi_gold"])
            palette_controls.addWidget(QLabel("Palette"))
            palette_controls.addWidget(self.palette_preset)
            self.button("Apply palette", self.apply_palette_preset, palette_controls)
            self.portrait_quantize_size = QComboBox()
            self.portrait_quantize_size.addItem("16x16", 16)
            self.portrait_quantize_size.addItem("32x32", 32)
            palette_controls.addWidget(self.portrait_quantize_size)
            self.import_portrait_button = self.button("Import & Quantize PNG…", self.import_and_quantize_portrait, palette_controls)
            palette_col.addLayout(palette_controls)
            self.palette_summary = QLabel("Kit palette: default")
            self.palette_summary.setWordWrap(True)
            palette_col.addWidget(self.palette_summary)
            preview_row.addLayout(palette_col, 1)
            right.addLayout(preview_row)

            self.assets = QTreeWidget()
            self.assets.setHeaderLabels(["Asset slot", "Frames / path", "Timing"])
            self.assets.setColumnWidth(0, 180)
            self.assets.itemDoubleClicked.connect(lambda item, col: self.edit_asset())
            right.addWidget(self.assets, 1)
            buttons = QHBoxLayout()
            self.asset_kind = QComboBox()
            self.asset_kind.addItems(["Field animation clip", "Portrait expression", "Cinema cut-in layer"])
            buttons.addWidget(self.asset_kind)
            self.button("Add asset", self.add_asset, buttons)
            self.button("Edit", self.edit_asset, buttons)
            self.button("Delete asset", self.delete_asset, buttons)
            right.addLayout(buttons)

            self.special_moves_tree = QTreeWidget()
            self.special_moves_tree.setHeaderLabels(["Special move ID", "Visual / SFX / BGM"])
            self.special_moves_tree.setColumnWidth(0, 140)
            self.special_moves_tree.setMaximumHeight(110)
            self.special_moves_tree.itemDoubleClicked.connect(lambda item, col: self.edit_special_move())
            right.addWidget(self.special_moves_tree)
            move_buttons = QHBoxLayout()
            self.button("Add special move", self.add_special_move, move_buttons)
            self.button("Edit move", self.edit_special_move, move_buttons)
            self.button("Delete move", self.delete_special_move, move_buttons)
            self.move_balance_button = self.button("Tune Move Balance…", self.open_move_balance_tuner, move_buttons)
            right.addLayout(move_buttons)

            name_bank_group = QGroupBox("Classic Actor Dub Name Bank (1–255)")
            nb_layout = QVBoxLayout(name_bank_group)
            self.name_bank_widget = PlayerNameBankTable()
            self.name_bank_table = self.name_bank_widget.table
            self.name_bank_rtl_preview = self.name_bank_widget.rtl_preview
            nb_layout.addWidget(self.name_bank_widget)
            nb_buttons = QHBoxLayout()
            self.load_name_defaults_button = self.button("Load Classic Defaults", self.load_classic_name_bank_defaults, nb_buttons)
            self.add_name_row_button = self.button("Add Row", self.add_name_bank_row, nb_buttons)
            self.import_name_bank_button = self.button("Import CSV/JSON…", self.import_name_bank, nb_buttons)
            self.export_name_bank_button = self.button("Export CSV…", self.export_name_bank, nb_buttons)
            self.apply_name_bank_button = self.button("Apply Name Bank", self.apply_name_bank, nb_buttons)
            nb_layout.addLayout(nb_buttons)
            self.dub_readiness_label = QLabel("Arabic Dub Readiness: checking…")
            self.dub_readiness_label.setWordWrap(True)
            nb_layout.addWidget(self.dub_readiness_label)
            self.name_bank_table.itemChanged.connect(lambda *_: self._refresh_dub_readiness())
            right.addWidget(name_bank_group)

            self.safety = QLabel("Relative paths only · no ROM, patches, private packs, or executable assets")
            self.safety.setWordWrap(True)
            right.addWidget(self.safety)
            layout.addLayout(right, 3)

        def profile(self):
            return next((p for p in self.controller.project.characters.to_dict()["characters"]
                         if p["id"] == self.identity), None)

        def refresh(self):
            self.capture_draft()
            previous = self.identity
            profiles = self.controller.project.characters.to_dict()["characters"]
            self._drafts = {key: value for key, value in self._drafts.items()
                            if any(p["id"] == key for p in profiles)}
            self.characters.blockSignals(True)
            self.characters.clear()
            for profile in profiles:
                self.characters.addItem(f"{profile['id']} · {profile['names']['en'] or profile['names']['ar'] or 'Unnamed'}")
                self.characters.item(self.characters.count() - 1).setData(Qt.UserRole, profile["id"])
            index = next((i for i, p in enumerate(profiles) if p["id"] == previous), 0)
            self.characters.setCurrentRow(index if profiles else -1)
            self.characters.blockSignals(False)
            self.select_character()
            self.name_bank_widget.load_entries(extract_name_bank_from_project(self.controller.project))
            self._refresh_dub_readiness()

        def _refresh_dub_readiness(self):
            report = analyze_arabic_dub_readiness(custom_name_bank=self.name_bank_widget.raw_entries())
            self.dub_readiness_label.setText(report["summary"])
            return report

        def load_classic_name_bank_defaults(self):
            existing = {r["actor_id"]: r for r in validate_name_bank_entries(self.name_bank_widget.raw_entries())["entries"]}
            for row in default_classic_dub_name_bank():
                existing.setdefault(row["actor_id"], row)
            self.name_bank_widget.load_entries(sorted(existing.values(), key=lambda r: r["actor_id"]))

        def add_name_bank_row(self):
            self.name_bank_widget.add_empty_row()

        def import_name_bank(self, file_path=None):
            if file_path is None or isinstance(file_path, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, "Import Classic Actor Name Bank", "", "Name Bank (*.csv *.json);;All Files (*)"
                )
                if not chosen:
                    return None
                target = Path(chosen)
            else:
                target = Path(file_path)
            def do_import():
                entries = (
                    import_name_bank_json(target)
                    if target.suffix.lower() == ".json"
                    else import_name_bank_csv(target)
                )
                self.name_bank_widget.load_entries(entries)
                return entries
            return self.run(do_import, refresh=False)

        def export_name_bank(self, file_path=None):
            if file_path is None or isinstance(file_path, bool):
                chosen, _ = QFileDialog.getSaveFileName(
                    self, "Export Classic Actor Name Bank", "classic_name_bank.csv", "CSV (*.csv);;JSON (*.json)"
                )
                if not chosen:
                    return None
                target = Path(chosen)
            else:
                target = Path(file_path)
            def do_export():
                raw = self.name_bank_widget.raw_entries()
                if target.suffix.lower() == ".json":
                    export_name_bank_json(raw, target)
                else:
                    export_name_bank_csv(raw, target)
                return target
            return self.run(do_export, refresh=False)

        def apply_name_bank(self):
            def do_apply():
                updated = apply_name_bank_to_project(
                    self.controller.project,
                    self.name_bank_widget.raw_entries(),
                    replace_classic_ids=True,
                    strict=True,
                )
                self._drafts.clear()
                self.controller.replace_project(updated)
                self.show_profile_fields(self.profile())
            self.run(do_apply)

        def select_character(self, *args):
            self.capture_draft()
            item = self.characters.currentItem()
            self.identity = item.data(Qt.UserRole) if item else None
            profile = self.profile()
            self.assets.clear()
            self.special_moves_tree.clear()
            self.show_profile_fields(profile, self._drafts.get(self.identity))
            self.update_thumbnail_preview(profile)
            if not profile:
                self.palette_summary.setText("Kit palette: none selected")
                return
            pal = profile.get("kit_palette", {})
            self.palette_summary.setText(
                "Kit palette: " + (", ".join(f"{k}=#{v:08X}" for k, v in sorted(pal.items())) if pal else "default")
            )
            for collection in ("field_clips", "portraits", "cinema_layers"):
                for key, value in profile[collection].items():
                    path = ", ".join(value["frames"]) if collection == "field_clips" else value
                    timing = f"{value['frame_ticks']} ticks · {'loop' if value['loop'] else 'hold'}" if collection == "field_clips" else ""
                    row = QTreeWidgetItem(self.assets, [f"{collection}: {key}", path, timing])
                    row.setData(0, Qt.UserRole, (collection, key))
            for move_id, spec in sorted(profile.get("special_moves", {}).items(), key=lambda kv: int(kv[0])):
                summary = ", ".join(f"{k}={v}" for k, v in sorted(spec.items())) or "(empty)"
                row = QTreeWidgetItem(self.special_moves_tree, [f"Move {move_id}", summary])
                row.setData(0, Qt.UserRole, move_id)

        def show_profile_fields(self, profile, draft=None):
            self.id_field.setText(draft["id"] if draft else str(profile["id"]) if profile else "")
            for lang, widget in self.name_fields.items():
                widget.setText(draft["names"][lang] if draft else profile["names"][lang] if profile else "")

        def capture_draft(self):
            profile = self.profile()
            if profile:
                draft = {"id": self.id_field.text(), "names": {lang: widget.text() for lang, widget in self.name_fields.items()}}
                if draft == {"id": str(profile["id"]), "names": profile["names"]}:
                    self._drafts.pop(self.identity, None)
                else:
                    self._drafts[self.identity] = draft

        def pending_profiles(self):
            self.capture_draft()
            profiles = {p["id"]: p for p in self.controller.project.characters.to_dict()["characters"]}
            result = []
            for identity, draft in self._drafts.items():
                _require(re.fullmatch(r"[0-9]+", draft["id"], re.ASCII) is not None, "Character ID must be a uint32")
                profile = copy.deepcopy(profiles[identity])
                profile.update(id=int(draft["id"]), names=copy.deepcopy(draft["names"]))
                result.append((identity, profile))
            return result

        def new_profile(self):
            used = {p["id"] for p in self.controller.project.characters.to_dict()["characters"]}
            default = next((i for i in range(256, 4353) if i not in used), 0)
            value, ok = QInputDialog.getText(self, "New character", "Character ID", text=str(default))
            if ok:
                def add():
                    _require(re.fullmatch(r"[0-9]+", value, re.ASCII) is not None, "Character ID must be a uint32")
                    identity = int(value)
                    self.capture_draft()
                    self.controller.add_character(new_character(identity))
                    self.identity = identity
                    self.show_profile_fields(self.profile())
                self.run(add)

        def delete_profile(self):
            if self.identity is not None and self.window.confirm_delete("Delete this character profile?"):
                self.run(lambda: self.controller.delete_character(self.identity))

        def apply_names(self):
            profile = self.profile()
            if profile:
                def apply():
                    value = self.id_field.text()
                    _require(re.fullmatch(r"[0-9]+", value, re.ASCII) is not None, "Character ID must be a uint32")
                    profile["id"] = int(value)
                    profile["names"] = {lang: widget.text() for lang, widget in self.name_fields.items()}
                    self.controller.replace_character(self.identity, profile)
                    self._drafts.pop(self.identity, None)
                    self.identity = profile["id"]
                self.run(apply)

        def advanced(self):
            profile = self.profile()
            if profile:
                identity = self.identity
                self.capture_draft()
                draft = self._drafts.get(identity)
                if draft:
                    profile["id"] = int(draft["id"]) if re.fullmatch(r"[0-9]+", draft["id"], re.ASCII) else draft["id"]
                    profile["names"] = copy.deepcopy(draft["names"])
                def commit(data):
                    self.controller.replace_character(identity, data)
                    self._drafts.pop(identity, None)
                    self.identity = data["id"]
                    self.show_profile_fields(self.profile())
                self.json_edit("Character profile", profile, commit)

        def asset_dialog(self, collection, key=None):
            profile = self.profile()
            if not profile:
                return
            if collection == "field_clips":
                clip = profile[collection].get(key, {"frames": ["assets/character.png"], "frame_ticks": 1, "loop": True})
                data = {"action": key or "idle", **clip}
                specs = {"action": FIELD_ANIMATIONS, "frames": "paths", "frame_ticks": "int", "loop": "bool"}
                slot = "action"
            else:
                slot = "expression" if collection == "portraits" else "layer"
                data = {slot: key or ("neutral" if slot == "expression" else "face"),
                        "asset_path": profile[collection].get(key, "assets/portrait.png")}
                specs = {slot: PORTRAIT_EXPRESSIONS if slot == "expression" else "text", "asset_path": "text"}

            def commit(edited):
                updated = copy.deepcopy(profile)
                name = edited.pop(slot)
                _require(name == key or name not in updated[collection], "Asset slot already exists")
                if key is not None:
                    del updated[collection][key]
                updated[collection][name] = edited if collection == "field_clips" else edited["asset_path"]
                self.controller.replace_character(profile["id"], updated)
            self.form_edit(collection.replace("_", " ").title(), data, specs, commit)

        def add_asset(self):
            self.asset_dialog(("field_clips", "portraits", "cinema_layers")[self.asset_kind.currentIndex()])

        def edit_asset(self):
            item = self.assets.currentItem()
            if item:
                self.asset_dialog(*item.data(0, Qt.UserRole))

        def delete_asset(self):
            item, profile = self.assets.currentItem(), self.profile()
            if item and profile and self.window.confirm_delete("Delete this asset override?"):
                collection, key = item.data(0, Qt.UserRole)
                del profile[collection][key]
                self.run(lambda: self.controller.replace_character(self.identity, profile))

        def render_current_thumbnail_bytes(self, profile=None):
            target = profile if profile is not None else self.profile()
            if not target:
                return b""
            try:
                from tools import classic_scene_renderer as renderer
            except ImportError:
                import classic_scene_renderer as renderer
            expr = self.preview_expression.currentText() or "neutral"
            return renderer.render_character_thumbnail_png(
                target, self.window.asset_root, expression=expr, size=64, show_swatches=True, allow_pillow=True,
                staged_assets=getattr(self.controller.project, "_staged_assets", None),
            )

        def update_thumbnail_preview(self, profile=None):
            png = self.render_current_thumbnail_bytes(profile)
            if not png:
                self.thumbnail_label.clear()
                self.thumbnail_label.setText("No hero")
                return
            image = QImage.fromData(png, "PNG")
            self.thumbnail_label.setPixmap(QPixmap.fromImage(image))

        def import_and_quantize_portrait(self, src_png=None, target_size=None):
            profile = self.profile()
            if not profile:
                return None
            if src_png is None or isinstance(src_png, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, "Choose PNG Portrait / Sprite to Quantize", "", "PNG Images (*.png)"
                )
                if not chosen:
                    return None
                source = Path(chosen)
            else:
                source = src_png
            size_val = target_size if isinstance(target_size, int) and not isinstance(target_size, bool) else (
                self.portrait_quantize_size.currentData() or 16
            )
            expr = self.preview_expression.currentText() or "neutral"
            pal = profile.get("kit_palette") or self.palette_preset.currentText()
            def do_quantize():
                updated, rel_path, _ = stage_quantized_portrait_on_project(
                    self.controller.project,
                    int(profile["id"]),
                    source,
                    expression=expr,
                    target_size=int(size_val),
                    palette=pal,
                )
                self._drafts.pop(self.identity, None)
                self.controller.replace_project(updated)
                self.show_profile_fields(self.profile())
                return rel_path
            return self.run(do_quantize)

        def apply_palette_preset(self):
            profile = self.profile()
            if not profile:
                return
            try:
                from tools import classic_asset_pack_builder as builder
            except ImportError:
                import classic_asset_pack_builder as builder
            preset_name = self.palette_preset.currentText()
            colors = builder.CLASSIC_PORTRAIT_PALETTE_PRESETS.get(preset_name, {})
            updated = builder.merge_character_palette(profile, colors)
            self.run(lambda: self.controller.replace_character(profile["id"], updated))

        def special_move_dialog(self, move_id=None):
            profile = self.profile()
            if not profile:
                return
            existing = profile.get("special_moves", {}).get(move_id, {})
            data = {
                "move_id": move_id or "101",
                "visual": existing.get("visual", "assets/drive_shot.png"),
                "sfx": existing.get("sfx", ""),
                "bgm": existing.get("bgm", ""),
            }
            specs = {"move_id": "text", "visual": "text", "sfx": "text", "bgm": "text"}

            def commit(edited):
                updated = copy.deepcopy(profile)
                new_id = edited["move_id"].strip()
                _require(re.fullmatch(r"0|[1-9][0-9]{0,9}", new_id, re.ASCII) is not None,
                         "Special move ID must be a decimal uint32")
                _require(new_id == move_id or new_id not in updated["special_moves"],
                         "Special move ID already exists")
                spec = {k: edited[k].strip() for k in ("visual", "sfx", "bgm") if edited[k].strip()}
                if move_id is not None:
                    del updated["special_moves"][move_id]
                updated["special_moves"][new_id] = spec
                self.controller.replace_character(profile["id"], updated)

            self.form_edit("Special Move", data, specs, commit)

        def add_special_move(self):
            self.special_move_dialog(None)

        def edit_special_move(self):
            item = self.special_moves_tree.currentItem()
            if item:
                self.special_move_dialog(item.data(0, Qt.UserRole))

        def delete_special_move(self):
            item, profile = self.special_moves_tree.currentItem(), self.profile()
            if item and profile and self.window.confirm_delete("Delete this special move?"):
                move_id = item.data(0, Qt.UserRole)
                del profile["special_moves"][move_id]
                self.run(lambda: self.controller.replace_character(self.identity, profile))

        def open_formation_editor(self, *, show: bool = True):
            return self.window.open_formation_editor(show=show)

        def select_character_by_id(self, actor_id: int | str) -> bool:
            found = False
            try:
                target_id = int(str(actor_id).strip())
            except ValueError:
                target_id = None
            if target_id is not None:
                for row in range(self.characters.count()):
                    item = self.characters.item(row)
                    if item and item.data(Qt.UserRole) == target_id:
                        self.characters.setCurrentRow(row)
                        found = True
                        break
            if self.name_bank_widget.select_actor_row(actor_id):
                found = True
            return found

        def select_special_move(self, actor_id: int | str, move_id: int | str | None = None) -> bool:
            found = self.select_character_by_id(actor_id)
            if move_id is None:
                return found
            try:
                target_mid = str(int(str(move_id).strip()))
            except ValueError:
                target_mid = str(move_id).strip()
            for idx in range(self.special_moves_tree.topLevelItemCount()):
                item = self.special_moves_tree.topLevelItem(idx)
                if item and str(item.data(0, Qt.UserRole)) == target_mid:
                    self.special_moves_tree.setCurrentItem(item)
                    return True
            return found

        def open_move_balance_tuner(self, *, show: bool = True):
            return self.window.open_move_balance_tuner(show=show)

    class ScriptEditorTab(Page):
        def __init__(self, window):
            super().__init__(window)
            self.identity = None
            self._drafts = {}
            layout = QVBoxLayout(self)
            splitter = QSplitter()
            sidebar = QWidget()
            side = QVBoxLayout(sidebar)
            side.addWidget(QLabel("Gameplay hooks"))
            self.entries = QListWidget()
            self.entries.currentRowChanged.connect(self.select_script)
            side.addWidget(self.entries, 1)
            buttons = QHBoxLayout()
            self.button("New script", self.new_script, buttons)
            self.button("Delete", self.delete_script, buttons)
            side.addLayout(buttons)
            side.addWidget(QLabel("Context variables · explicit types and bounds"))
            self.variables = QTreeWidget()
            self.variables.setHeaderLabels(["Name", "Type", "Bounds / initial"])
            self.variables.itemDoubleClicked.connect(lambda item, col: self.edit_variable())
            side.addWidget(self.variables, 1)
            buttons = QHBoxLayout()
            self.button("Add", lambda: self.variable_dialog(), buttons)
            self.button("Edit", self.edit_variable, buttons)
            self.button("Delete", self.delete_variable, buttons)
            side.addLayout(buttons)
            splitter.addWidget(sidebar)
            editor = QWidget()
            right = QVBoxLayout(editor)
            form = QFormLayout()
            self.id_field, self.hook, self.enabled = QLineEdit(), QComboBox(), QCheckBox("Enabled")
            self.hook.addItems(SCRIPT_HOOKS)
            form.addRow("Script ID", self.id_field)
            form.addRow("Hook", self.hook)
            form.addRow("State", self.enabled)
            right.addLayout(form)
            self.source = QPlainTextEdit()
            self.source.setFont(QFont("Consolas", 11))
            self.source.setPlaceholderText("if (ready) { stamina = clamp(stamina + 5, 0, 999); }")
            self.source.textChanged.connect(self.schedule_validation)
            right.addWidget(self.source, 1)
            self.diagnostics = QLabel()
            self.diagnostics.setTextFormat(Qt.PlainText)
            self.diagnostics.setWordWrap(True)
            right.addWidget(self.diagnostics)
            buttons = QHBoxLayout()
            self.button("Validate syntax", self.validate_source, buttons)
            self.button("Apply script", self.apply_script, buttons)
            self.button("Add Classic registers", self.add_classic_registers, buttons)
            self.button("Whole pack JSON", self.advanced, buttons)
            right.addLayout(buttons)

            sim_row = QHBoxLayout()
            self.sim_preset = QComboBox()
            self.sim_preset.addItems(["kickoff", "halftime_trailing", "halftime_original", "goal_scored", "stamina_tick"])
            self.sim_difficulty = QComboBox()
            self.sim_difficulty.addItems(["story", "original", "hard"])
            sim_row.addWidget(QLabel("Scenario"))
            sim_row.addWidget(self.sim_preset)
            sim_row.addWidget(QLabel("Difficulty"))
            sim_row.addWidget(self.sim_difficulty)
            self.button("Dry-run hook", self.dry_run_hook, sim_row)
            right.addLayout(sim_row)

            self.simulation_output = QLabel("Dry-run simulator ready (budget <= 10000).")
            self.simulation_output.setTextFormat(Qt.PlainText)
            self.simulation_output.setWordWrap(True)
            right.addWidget(self.simulation_output)

            hint = QLabel("Typed integers, basis points and booleans · if / while / min / max / clamp / scale\n"
                          "Syntax checks do not execute scripts. Save and export include your pending edits.")
            hint.setWordWrap(True)
            right.addWidget(hint)
            splitter.addWidget(editor)
            splitter.setSizes([380, 650])
            layout.addWidget(splitter)
            self.validation_timer = QTimer(self)
            self.validation_timer.setSingleShot(True)
            self.validation_timer.setInterval(250)
            self.validation_timer.timeout.connect(self.validate_source)

        def refresh(self):
            self.capture_draft()
            previous = self.identity
            pack = self.controller.project.scripts.to_dict()
            self._drafts = {key: value for key, value in self._drafts.items()
                            if any(s["id"] == key for s in pack["scripts"])}
            self.entries.blockSignals(True)
            self.entries.clear()
            for script in pack["scripts"]:
                self.entries.addItem(f"{script['id']} · {script['hook']}")
                self.entries.item(self.entries.count() - 1).setData(Qt.UserRole, script["id"])
            index = next((i for i, s in enumerate(pack["scripts"]) if s["id"] == previous), 0)
            self.entries.setCurrentRow(index if pack["scripts"] else -1)
            self.entries.blockSignals(False)
            self.variables.clear()
            for variable in pack["variables"]:
                item = QTreeWidgetItem(self.variables, [variable["name"], variable["type"],
                    f"{variable['min']}..{variable['max']} / {variable['initial']}" + (" · read only" if not variable["writable"] else "")])
                item.setData(0, Qt.UserRole, variable["name"])
            self.select_script()

        def select_script(self, *args):
            self.capture_draft()
            item = self.entries.currentItem()
            self.identity = item.data(Qt.UserRole) if item else None
            script = next((s for s in self.controller.project.scripts.to_dict()["scripts"] if s["id"] == self.identity), None)
            script = self._drafts.get(self.identity, script)
            self.show_entry_fields(script)
            self.validate_source()

        def show_entry_fields(self, script):
            self.id_field.setText(script["id"] if script else "")
            self.hook.setCurrentText(script["hook"] if script else "on_custom_qol")
            self.enabled.setChecked(script["enabled"] if script else True)
            self.source.setPlainText(script["source"] if script else "")

        def draft_entry(self):
            return {"id": self.id_field.text(), "hook": self.hook.currentText(),
                    "enabled": self.enabled.isChecked(), "source": self.source.toPlainText()}

        def capture_draft(self):
            if self.identity is None:
                return
            current = next((s for s in self.controller.project.scripts.to_dict()["scripts"]
                            if s["id"] == self.identity), None)
            if current:
                draft = self.draft_entry()
                if draft == current:
                    self._drafts.pop(self.identity, None)
                else:
                    self._drafts[self.identity] = draft

        def pending_scripts(self):
            self.capture_draft()
            return list(self._drafts.items())

        def select_script_by_id(self, script_id: str) -> bool:
            target = str(script_id or "").strip()
            if not target:
                return False
            for row in range(self.entries.count()):
                item = self.entries.item(row)
                if item and str(item.data(Qt.UserRole)) == target:
                    self.entries.setCurrentRow(row)
                    return True
            return False

        def schedule_validation(self):
            self.validation_timer.start()

        def validate_source(self):
            variables = self.controller.project.scripts.to_dict()["variables"]
            issues, est_instructions, has_loop = analyze_script_source(self.source.toPlainText(), variables)
            if issues:
                self.diagnostics.setText("\n".join(f"Line {d.line}, column {d.column} (byte {d.offset}): {d.message}" for d in issues))
                self.diagnostics.setStyleSheet("color: #e4a972")
                return False
            loop_note = f" · while-loop clamped at {SCRIPT_HOST_HOOK_BUDGET} instr/hook" if has_loop else ""
            self.diagnostics.setText(
                f"Syntax and types valid (~{est_instructions}/{SCRIPT_HOST_HOOK_BUDGET} host instr{loop_note})."
            )
            self.diagnostics.setStyleSheet("color: #64cfb2")
            return True

        def apply_script(self):
            if self.identity is not None:
                entry = self.draft_entry()
                def apply():
                    self.controller.replace_script(self.identity, entry)
                    self._drafts.pop(self.identity, None)
                    self.identity = entry["id"]
                self.run(apply)

        def add_classic_registers(self):
            existing = {v["name"]: v for v in self.controller.project.scripts.to_dict()["variables"]}
            for reg in CLASSIC_HOST_SCRIPT_VARIABLES:
                existing.setdefault(reg["name"], copy.deepcopy(reg))
            self.run(lambda: self.controller.set_variables(list(existing.values())))

        def dry_run_hook(self):
            self.capture_draft()
            data = self.controller.project.scripts.to_dict()
            data["scripts"] = [copy.deepcopy(self._drafts.get(entry["id"], entry)) for entry in data["scripts"]]
            hook_name = self.hook.currentText() or "on_kickoff"
            preset = sample_hook_scenario(self.sim_preset.currentText() or "kickoff")
            difficulty = self.sim_difficulty.currentText() or "story"
            try:
                res = simulate_script_hook(
                    data, hook_name,
                    difficulty=difficulty,
                    period=preset["period"],
                    clock_remaining=preset["clock_remaining"],
                    home_score=preset["home_score"],
                    away_score=preset["away_score"],
                    active_stamina=preset["active_stamina"],
                    is_fragile_actor=preset["is_fragile_actor"],
                )
            except (ValidationError, ValueError) as error:
                self.simulation_output.setText(f"Dry-run rejected: {error}")
                self.simulation_output.setStyleSheet("color: #e4a972")
                return None
            if not res["ok"]:
                self.simulation_output.setText(res["telemetry_summary"])
                self.simulation_output.setStyleSheet("color: #e4a972")
                return res
            banner = f" · Banner: {res['banner_text']}" if res["has_notification"] else ""
            self.simulation_output.setText(f"{res['telemetry_summary']}{banner}")
            self.simulation_output.setStyleSheet("color: #64cfb2")
            return res

        def new_script(self):
            identity, ok = QInputDialog.getText(self, "New script", "Script ID")
            if ok:
                def add():
                    self.capture_draft()
                    entry = {"id": identity, "hook": "on_custom_qol", "enabled": True, "source": ""}
                    self.controller.add_script(entry)
                    self.identity = identity
                    self.show_entry_fields(entry)
                self.run(add)

        def delete_script(self):
            if self.identity is not None and self.window.confirm_delete("Delete this script?"):
                self.run(lambda: self.controller.delete_script(self.identity))

        def variable_dialog(self, name=None):
            variables = self.controller.project.scripts.to_dict()["variables"]
            variable = next((v for v in variables if v["name"] == name),
                            {"name": "new_value", "type": "integer", "min": 0, "max": 999, "initial": 0, "writable": True})
            def commit(edited):
                values = copy.deepcopy(variables)
                if name is None:
                    values.append(edited)
                else:
                    values[next(i for i, v in enumerate(values) if v["name"] == name)] = edited
                self.controller.set_variables(values)
            self.form_edit("Context variable", variable, {"name": "text", "type": SCRIPT_TYPES,
                "min": "int", "max": "int", "initial": "int", "writable": "bool"}, commit)

        def edit_variable(self):
            item = self.variables.currentItem()
            if item:
                self.variable_dialog(item.data(0, Qt.UserRole))

        def delete_variable(self):
            item = self.variables.currentItem()
            if item and self.window.confirm_delete("Delete this variable? Scripts that still use it will prevent deletion."):
                name = item.data(0, Qt.UserRole)
                variables = [v for v in self.controller.project.scripts.to_dict()["variables"] if v["name"] != name]
                self.run(lambda: self.controller.set_variables(variables))

        def advanced(self):
            self.capture_draft()
            data = self.controller.project.scripts.to_dict()
            data["scripts"] = [copy.deepcopy(self._drafts.get(entry["id"], entry)) for entry in data["scripts"]]
            def commit(data):
                pack = ScriptPack.from_dict(data)
                self.controller.set_script_pack(pack)
                self._drafts.clear()
                entries = pack.to_dict()["scripts"]
                entry = next((s for s in entries if s["id"] == self.identity), entries[0] if entries else None)
                self.identity = entry["id"] if entry else None
                self.show_entry_fields(entry)
            self.json_edit("Script pack", data, commit)

    class ModExporterTab(Page):
        def __init__(self, window):
            super().__init__(window)
            self.last_exported_pack = None
            layout = QVBoxLayout(self)
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            body = QWidget()
            form = QFormLayout(body)
            self.fields = {}
            for name in ("pack_id", "version", "author", "license", "target_engine_api"):
                widget = QLineEdit()
                form.addRow(name.replace("_", " ").title(), widget)
                self.fields[name] = widget
            for group in ("title", "description"):
                for lang in LANGUAGES:
                    widget = QLineEdit() if group == "title" else QPlainTextEdit()
                    if isinstance(widget, QPlainTextEdit):
                        widget.setMaximumHeight(65)
                    if lang == "ar":
                        widget.setLayoutDirection(Qt.RightToLeft)
                        if isinstance(widget, QLineEdit):
                            widget.setAlignment(Qt.AlignRight)
                    self.fields[f"{group}_{lang}"] = widget
                    form.addRow(f"{group.title()} {lang.upper()}", widget)
            self.layer_fields = {}
            for name in MANIFEST_LAYERS:
                widget = QLineEdit()
                widget.setPlaceholderText("Optional relative path")
                self.layer_fields[name] = widget
                form.addRow(name.title() + " layer", widget)
            scroll.setWidget(body)
            layout.addWidget(scroll, 1)
            buttons = QHBoxLayout()
            self.button("Apply manifest", self.apply_manifest, buttons)
            layout.addLayout(buttons)

            mod_tools_row = QHBoxLayout()
            shader_col = QFormLayout()
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            self.shader_preset_combo = QComboBox()
            self.shader_preset_combo.addItem("(none)", "")
            for preset_id in renderer_mod.CLASSIC_SHADER_PRESETS:
                self.shader_preset_combo.addItem(preset_id, preset_id)
            self.shader_preset_combo.currentIndexChanged.connect(lambda *_: self.update_shader_preview())
            shader_col.addRow("Shader preset", self.shader_preset_combo)

            audio_mod = _import_tool_sibling("classic_audio_previewer")
            audio_row = QHBoxLayout()
            self.audio_cue_combo = QComboBox()
            for cue_id in audio_mod.CUE_IDS:
                self.audio_cue_combo.addItem(cue_id, cue_id)
            self.preview_audio_button = self.button("Preview audio cue", self.preview_audio_cue, audio_row)
            audio_row.insertWidget(0, self.audio_cue_combo, 1)
            shader_col.addRow("Audio synth", audio_row)

            self.bundle_audio_cues = QCheckBox("Bundle starter SFX cues in audio_pack/ on Classic mod export")
            self.bundle_audio_cues.setChecked(False)
            shader_col.addRow(self.bundle_audio_cues)

            audio_router_box = QGroupBox("ClassicAudioCue BGM / SFX Pack Router")
            router_layout = QVBoxLayout(audio_router_box)
            self.audio_route_table = QTableWidget(len(CORE_CLASSIC_AUDIO_ROUTING_CUES), 3)
            self.audio_route_table.setHorizontalHeaderLabels(["ClassicAudioCue", "Route Mode", "Synth Preset / Custom .wav"])
            self.audio_route_table.setColumnWidth(0, 190)
            self.audio_route_table.setColumnWidth(1, 105)
            self.audio_route_table.setColumnWidth(2, 240)
            self.audio_route_table.setMaximumHeight(135)
            self._audio_route_wav_bytes = {}
            for ridx, cue_id in enumerate(CORE_CLASSIC_AUDIO_ROUTING_CUES):
                cue_item = QTableWidgetItem(cue_id)
                cue_item.setFlags(cue_item.flags() & ~Qt.ItemIsEditable)
                self.audio_route_table.setItem(ridx, 0, cue_item)
                mode_combo = QComboBox()
                mode_combo.addItem("builtin", "builtin")
                mode_combo.addItem("synth", "synth")
                mode_combo.addItem("wav", "wav")
                self.audio_route_table.setCellWidget(ridx, 1, mode_combo)
                target_item = QTableWidgetItem(cue_id)
                self.audio_route_table.setItem(ridx, 2, target_item)
            router_layout.addWidget(self.audio_route_table)
            router_btns = QHBoxLayout()
            self.assign_audio_wav_button = self.button("Assign .wav to Selected Cue…", self.assign_wav_to_selected_cue, router_btns)
            self.clear_audio_routes_button = self.button("Reset Cue Routes", self.reset_audio_routes, router_btns)
            router_layout.addLayout(router_btns)
            shader_col.addRow(audio_router_box)
            tmpl_row = QHBoxLayout()
            self.template_combo = QComboBox()
            for tid, tspec in STARTER_PROJECT_TEMPLATES.items():
                self.template_combo.addItem(tspec["label"], tid)
            self.new_from_template_button = self.button("New From Template…", self.load_starter_template, tmpl_row)
            self.import_mod_button = self.button("Import Classic Mod…", self.import_classic_mod, tmpl_row)
            self.load_exported_pack_button = self.button("Load Exported Pack…", self.load_exported_mod_pack, tmpl_row)
            tmpl_row.insertWidget(0, self.template_combo, 1)
            shader_col.addRow("Templates / Import", tmpl_row)
            mod_tools_row.addLayout(shader_col, 1)

            self.shader_preview_label = QLabel("Shader preview")
            self.shader_preview_label.setFixedSize(96, 72)
            self.shader_preview_label.setAlignment(Qt.AlignCenter)
            self.shader_preview_label.setStyleSheet("border: 1px solid #385366; background: #0e1c29;")
            mod_tools_row.addWidget(self.shader_preview_label)
            layout.addLayout(mod_tools_row)

            form = QFormLayout()
            self.asset_root_field, self.output_field = QLineEdit(), QLineEdit()
            for label, widget, browse in (("Asset root", self.asset_root_field, self.choose_root),
                                          ("New output folder", self.output_field, self.choose_output)):
                row = QHBoxLayout()
                row.addWidget(widget)
                self.button("Browse…", browse, row)
                form.addRow(label, row)
            layout.addLayout(form)
            buttons = QHBoxLayout()
            self.button("Check project safety", self.check_safety, buttons)
            self.lint_localization_button = self.button("Lint AR RTL & Text", self.lint_localization, buttons)
            self.self_audit_button = self.button("Run Studio Self-Audit", self.run_self_audit, buttons)
            self.preflight_button = self.button("Preflight Checklist…", self.open_preflight_dashboard, buttons)
            self.clone_workspace_button = self.button("Clone Starter Kit…", self.clone_starter_workspace, buttons)
            self.export_audit_report_button = self.button("Export Audit Report…", self.export_audit_report, buttons)
            self.inspect_pack_button = self.button("Inspect Exported Pack…", self.inspect_exported_pack, buttons)
            self.diff_baseline_button = self.button("Compare vs Baseline Pack…", self.compare_vs_baseline, buttons)
            self.button("Export kit", self.export, buttons)
            self.button("Export Classic mod", self.export_classic_mod, buttons)
            self.mod_diff_button = self.button("Mod Diff Summary…", self.open_mod_diff_summary, buttons)
            self.share_export_button = self.button("Export Shareable Package…", self.export_shareable_package, buttons)
            self.share_import_button = self.button("Import Shareable Package…", self.import_shareable_package, buttons)
            self.template_gallery_button = self.button("Template Gallery…", self.open_template_gallery, buttons)
            self.wizard_button = self.button("Validate -> Export -> Launch Wizard…", self.open_mod_wizard, buttons)
            self.snapshot_diff_button = self.button("Snapshot Diff / Restore…", self.open_snapshot_diff_restore, buttons)
            self.button("Preview in Classic", self.preview_classic, buttons)
            layout.addLayout(buttons)

            preview_bar = QHBoxLayout()
            preview_bar.addWidget(QLabel("Live Classic Preview:"))
            self.preview_host_combo = QComboBox()
            self.preview_host_combo.addItem("captain-classic-sdl (--lang)", "sdl")
            self.preview_host_combo.addItem("captain-match-window (--language)", "win32")
            preview_bar.addWidget(self.preview_host_combo)

            self.preview_lang_combo = QComboBox()
            for lang_code, lang_lbl in (("ar", "AR (RTL)"), ("en", "EN"), ("ja", "JA")):
                self.preview_lang_combo.addItem(lang_lbl, lang_code)
            preview_bar.addWidget(self.preview_lang_combo)

            self.preview_scene_combo = QComboBox()
            for sc in CLASSIC_PREVIEW_SCENES:
                self.preview_scene_combo.addItem(sc["label"], sc["id"])
            preview_bar.addWidget(self.preview_scene_combo)

            self.launch_live_preview_button = self.button("Launch Live Preview…", self.launch_live_preview, preview_bar)
            preview_bar.addWidget(QLabel("Export Profile:"))
            self.export_profile_combo = QComboBox()
            for pid, pspec in STUDIO_EXPORT_PROFILES.items():
                self.export_profile_combo.addItem(pspec["label"], pid)
            preview_bar.addWidget(self.export_profile_combo)
            self.apply_export_profile_button = self.button("Apply Profile", self.apply_export_profile, preview_bar)
            self.campaign_bracket_button = self.button(
                "Campaign Bracket…",
                lambda: self.window.open_campaign_bracket_designer(),
                preview_bar,
            )
            self.recovery_audit_button = self.button("Recovery Audit & Fix", lambda: self.run_recovery_audit(apply_fixes=True), preview_bar)
            self.host_smoke_button = self.button("Host Smoke Verify", lambda: self.run_host_smoke_verify(), preview_bar)
            self.release_summary_button = self.button("Release Summary (MD)…", lambda: self.generate_release_summary(), preview_bar)
            self.balance_comparator_button = self.button("Balance Pacing Diff", lambda: self.compare_balance_pacing(), preview_bar)
            preview_bar.addStretch()
            layout.addLayout(preview_bar)
            self.active_export_profile = None
            self.campaign_bracket_stages = []
            self.report = QPlainTextEdit()
            self.report.setReadOnly(True)
            self.report.setMaximumHeight(110)
            self.report.setPlainText("Export includes native scene, character, script and manifest documents plus referenced assets.\n"
                                     "Checks cover paths, links and recognizable binary signatures; asset provenance requires your review.")
            layout.addWidget(self.report)
            self.pack_issues_tree = QTreeWidget()
            self.pack_issues_tree.setHeaderLabels(["Code", "Path / Tab", "Detail"])
            self.pack_issues_tree.setColumnWidth(0, 140)
            self.pack_issues_tree.setColumnWidth(1, 220)
            self.pack_issues_tree.setMaximumHeight(95)
            self.pack_issues_tree.itemDoubleClicked.connect(self._jump_to_finding_tab)
            layout.addWidget(self.pack_issues_tree)

        def apply_extras(self, shader_preset=None, synth_audio_cues=None, audio_routes=None):
            shader_id = shader_preset["id"] if isinstance(shader_preset, dict) else (shader_preset or "")
            idx = self.shader_preset_combo.findData(shader_id)
            self.shader_preset_combo.setCurrentIndex(max(0, idx) if shader_id else 0)
            self.bundle_audio_cues.setChecked(bool(synth_audio_cues))
            self.reset_audio_routes()
            if audio_routes:
                norm_routes = normalize_audio_cue_routes(audio_routes)
                for cue_id, spec in norm_routes.items():
                    self.set_audio_cue_route(
                        cue_id,
                        spec["mode"],
                        spec.get("preset") if spec["mode"] == "synth" else spec.get("wav_path", ""),
                        wav_bytes=spec.get("wav_bytes"),
                    )
            elif synth_audio_cues:
                for cue_id in synth_audio_cues:
                    resolved = resolve_classic_audio_cue_id(cue_id)
                    self.set_audio_cue_route(resolved, "synth", resolved)
            self.update_shader_preview()

        def reset_audio_routes(self):
            self._audio_route_wav_bytes.clear()
            for ridx, cue_id in enumerate(CORE_CLASSIC_AUDIO_ROUTING_CUES):
                combo = self.audio_route_table.cellWidget(ridx, 1)
                if combo is not None:
                    combo.setCurrentIndex(0)
                item = self.audio_route_table.item(ridx, 2)
                if item is not None:
                    item.setText(cue_id)

        def set_audio_cue_route(self, cue_name, mode, target="", *, wav_bytes=None):
            cue_id = resolve_classic_audio_cue_id(cue_name)
            row = next((i for i, c in enumerate(CORE_CLASSIC_AUDIO_ROUTING_CUES) if c == cue_id), None)
            if row is None:
                row = self.audio_route_table.rowCount()
                self.audio_route_table.insertRow(row)
                cue_item = QTableWidgetItem(cue_id)
                cue_item.setFlags(cue_item.flags() & ~Qt.ItemIsEditable)
                self.audio_route_table.setItem(row, 0, cue_item)
                mode_combo = QComboBox()
                for m in ("builtin", "synth", "wav"):
                    mode_combo.addItem(m, m)
                self.audio_route_table.setCellWidget(row, 1, mode_combo)
                self.audio_route_table.setItem(row, 2, QTableWidgetItem(cue_id))
            combo = self.audio_route_table.cellWidget(row, 1)
            midx = combo.findData(mode)
            if midx >= 0:
                combo.setCurrentIndex(midx)
            self.audio_route_table.item(row, 2).setText(str(target or cue_id))
            if wav_bytes is not None:
                self._audio_route_wav_bytes[cue_id] = bytes(wav_bytes)
            else:
                self._audio_route_wav_bytes.pop(cue_id, None)

        def assign_wav_to_selected_cue(self, wav_path=None):
            row = max(0, self.audio_route_table.currentRow())
            cue_item = self.audio_route_table.item(row, 0)
            if cue_item is None:
                return None
            cue_id = cue_item.text()
            if wav_path is None or isinstance(wav_path, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, f"Assign RIFF .wav for {cue_id}", "", "WAV Audio (*.wav)"
                )
                if not chosen:
                    return None
                path = str(chosen)
            else:
                path = str(wav_path)
            self.set_audio_cue_route(cue_id, "wav", path)
            return path

        def audio_routes_config(self):
            routes = {}
            for row in range(self.audio_route_table.rowCount()):
                cue_item = self.audio_route_table.item(row, 0)
                combo = self.audio_route_table.cellWidget(row, 1)
                target_item = self.audio_route_table.item(row, 2)
                if cue_item is None or combo is None:
                    continue
                cue_id = cue_item.text().strip()
                mode = combo.currentData() or "builtin"
                if mode == "builtin":
                    continue
                target = target_item.text().strip() if target_item else ""
                if mode == "synth":
                    routes[cue_id] = {"mode": "synth", "preset": target or cue_id}
                else:
                    entry = {"mode": "wav", "wav_path": target}
                    if cue_id in self._audio_route_wav_bytes:
                        entry["wav_bytes"] = self._audio_route_wav_bytes[cue_id]
                    routes[cue_id] = entry
            if not routes and self.bundle_audio_cues.isChecked():
                return {c: {"mode": "synth", "preset": c} for c in DEFAULT_BUNDLE_AUDIO_CUES}
            return routes or None

        def load_starter_template(self, template_id=None):
            tid = template_id if isinstance(template_id, str) and template_id else self.template_combo.currentData()
            def do_load():
                bundle = get_starter_template_bundle(tid)
                self.window.load_mod_bundle(bundle)
                self.report.setPlainText(f"PASS · Loaded starter template '{tid}' ({bundle['project'].manifest.to_dict()['pack_id']}).")
                return bundle
            return self.run(do_load, refresh=False)

        def import_classic_mod(self, folder=None):
            if folder is None or isinstance(folder, bool):
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to import")
                if not chosen:
                    return None
                target = chosen
            else:
                target = str(folder)
            def do_import():
                bundle = load_exported_mod_pack_into_project(target)
                self.window.load_mod_bundle(bundle)
                self.last_exported_pack = Path(target)
                self.report.setPlainText(bundle["summary"])
                return bundle
            return self.run(do_import, refresh=False)

        def load_exported_mod_pack(self, folder=None):
            return self.import_classic_mod(folder)

        def refresh(self):
            manifest = self.controller.project.manifest.to_dict()
            for name, widget in self.fields.items():
                if name.startswith(("title_", "description_")):
                    group, lang = name.rsplit("_", 1)
                    value = manifest[group][lang]
                else:
                    value = manifest[name]
                if isinstance(widget, QPlainTextEdit):
                    widget.setPlainText(value)
                else:
                    widget.setText(value)
            for name, widget in self.layer_fields.items():
                widget.setText(manifest["layers"].get(name, ""))
            self.asset_root_field.setText(str(self.window.asset_root))
            self.update_shader_preview()

        def render_shader_preview_bytes(self) -> bytes:
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            preset = self.shader_preset_combo.currentData() or None
            project = self.controller.project
            if project.scenes:
                return renderer_mod.render_scene_thumbnail_png(
                    project.scenes[0].to_dict(),
                    self.window.asset_root,
                    tick=0,
                    width=96,
                    height=72,
                    language="ar",
                    catalog=project.characters.to_dict(),
                    allow_pillow=False,
                    shader_preset=preset,
                )
            chars = project.characters.to_dict().get("characters", [])
            profile = chars[0] if chars else {"id": 1, "names": {"en": "Tsubasa"}, "kit_palette": {}, "portraits": {}}
            return renderer_mod.render_character_thumbnail_png(
                profile,
                self.window.asset_root,
                size=72,
                allow_pillow=False,
                shader_preset=preset,
            )

        def update_shader_preview(self):
            try:
                png = self.render_shader_preview_bytes()
            except (ValidationError, OSError, ValueError):
                self.shader_preview_label.clear()
                self.shader_preview_label.setText("No preview")
                return
            self.shader_preview_label.setPixmap(QPixmap.fromImage(QImage.fromData(png, "PNG")))

        def preview_audio_cue(self):
            cue = self.audio_cue_combo.currentData() or self.audio_cue_combo.currentText()
            def run_preview():
                payload, metrics = synthesize_classic_cue_wav(cue, sample_rate=44100)
                peak_db = f"{metrics['peak_dbfs']:.1f} dBFS" if metrics.get("peak_dbfs") is not None else "silent"
                warns = ", ".join(metrics.get("warnings", [])) or "none"
                self.report.setPlainText(
                    f"AUDIO SYNTH · {cue} ({metrics['duration_seconds']:.2f}s @ {metrics['sample_rate']} Hz, "
                    f"stereo PCM16, {len(payload)} bytes, peak {peak_db}, warnings: {warns})"
                )
                return payload
            return self.run(run_preview, refresh=False)

        def lint_localization(self):
            def run_lint():
                res = lint_project_localization(self.prepared_project())
                if not res["diagnostics"]:
                    self.report.setPlainText(f"PASS · {res['summary']} Zero errors or RTL warnings.")
                else:
                    lines = [res["summary"]]
                    for d in res["diagnostics"][:30]:
                        lines.append(f"[{d['severity'].upper()}] {d['code']} ({d['path']}): {d['message']}")
                    self.report.setPlainText("\n".join(lines))
                return res
            return self.run(run_lint, refresh=False)

        def manifest_from_form(self):
            data = self.controller.project.manifest.to_dict()
            for name, widget in self.fields.items():
                value = widget.toPlainText() if isinstance(widget, QPlainTextEdit) else widget.text()
                if name.startswith(("title_", "description_")):
                    group, lang = name.rsplit("_", 1)
                    data[group][lang] = value
                else:
                    data[name] = value
            data["layers"] = {name: widget.text() for name, widget in self.layer_fields.items() if widget.text()}
            return ModManifest.from_dict(data)

        def apply_manifest(self):
            def apply():
                self.controller.set_manifest(self.manifest_from_form())
                self.window.asset_root = Path(self.asset_root_field.text()).absolute()
                self.window.scene_tab.scrub(self.window.scene_tab.scrubber.value())
            self.run(apply)

        def choose_root(self):
            folder = QFileDialog.getExistingDirectory(self, "Asset root", self.asset_root_field.text())
            if folder:
                self.asset_root_field.setText(folder)
                self.window.asset_root = Path(folder)
                self.window.scene_tab.scrub(self.window.scene_tab.scrubber.value())

        def choose_output(self):
            folder = QFileDialog.getExistingDirectory(self, "Choose a parent for the new kit folder")
            if folder:
                data = self.controller.project.manifest.to_dict()
                self.output_field.setText(str(Path(folder) / f"{data['pack_id']}-{data['version']}"))

        def prepared_project(self):
            return self.window.project_with_pending_edits()

        def check_safety(self):
            def check():
                report = validate_project_files(self.prepared_project(), self.asset_root_field.text())
                self.report.setPlainText("PASS · schema, reference paths and asset signatures checked."
                                         if report.passed else "\n".join(f"{v.path}: {v.reason}" for v in report.violations))
            self.run(check, refresh=False)

        def export(self):
            def action():
                _require(bool(self.output_field.text()), "Choose a new output folder")
                root = self.window.pending_asset_root()
                project = self.prepared_project()
                result = export_kit(project, self.output_field.text(), root)
                self.window.apply_prepared_edits(project, root)
                self.report.setPlainText(f"PASS · exported kit to {result}\nAll output files passed the zero-ROM safety checks.")
                self.window.update_title()
            self.run(action, refresh=False)

        def _jump_to_finding_tab(self, item, _column=0):
            tab_hint = item.data(0, Qt.UserRole)
            if not tab_hint:
                return
            for idx in range(self.window.tabs.count()):
                if self.window.tabs.tabText(idx) == tab_hint:
                    self.window.tabs.setCurrentIndex(idx)
                    break

        def run_self_audit(self):
            def do_audit():
                root = self.window.pending_asset_root()
                project = self.prepared_project()
                selected_shader = self.shader_preset_combo.currentData() or None
                routes = self.audio_routes_config()
                cues = tuple(routes.keys()) if routes else (DEFAULT_BUNDLE_AUDIO_CUES if self.bundle_audio_cues.isChecked() else None)
                lineup_tab = getattr(self.window, "lineup_tab", None)
                team_lineup = lineup_tab.lineup_config() if lineup_tab is not None else None
                rules_config = lineup_tab.rules_config() if lineup_tab is not None else None
                stage_overrides = lineup_tab.stage_overrides() if lineup_tab is not None else None
                res = run_studio_self_audit(
                    project,
                    root,
                    team_lineup=team_lineup,
                    rules_config=rules_config,
                    stage_overrides=stage_overrides,
                    shader_preset=selected_shader,
                    synth_audio_cues=cues,
                    audio_routes=routes,
                )
                self.pack_issues_tree.clear()
                if res["findings"]:
                    for f in res["findings"]:
                        row = QTreeWidgetItem(
                            self.pack_issues_tree,
                            [f"[{f['severity'].upper()}] {f['code']}", f"{f['category']} · {f['tab_hint']}", f["message"]],
                        )
                        row.setData(0, Qt.UserRole, f["tab_hint"])
                else:
                    row = QTreeWidgetItem(self.pack_issues_tree, ["PASS", "All Tabs", res["summary"]])
                    row.setData(0, Qt.UserRole, "Mod Pack Exporter")
                self.report.setPlainText(res["formatted_report"])
                return res
            return self.run(do_audit, refresh=False)

        def inspect_exported_pack(self, folder=None):
            if folder is None or isinstance(folder, bool):
                target_text = str(self.last_exported_pack or self.output_field.text() or "").strip()
                if not target_text or not Path(target_text).is_dir():
                    chosen = QFileDialog.getExistingDirectory(self, "Choose exported Classic Mod Pack folder")
                    if not chosen:
                        return None
                    target_text = chosen
            else:
                target_text = str(folder)
            def run_inspect():
                res = inspect_classic_mod_pack(target_text)
                self.pack_issues_tree.clear()
                if res["errors"]:
                    for err in res["errors"]:
                        QTreeWidgetItem(
                            self.pack_issues_tree,
                            [str(err.get("code", "")), str(err.get("path", "")), str(err.get("message", ""))],
                        )
                else:
                    QTreeWidgetItem(self.pack_issues_tree, ["PASS", ".", res["summary"]])
                self.report.setPlainText(res["formatted_report"])
                return res
            return self.run(run_inspect, refresh=False)

        def compare_vs_baseline(self, baseline=None):
            if baseline is None or isinstance(baseline, bool):
                target = self.window.baseline_bundle
                if target is None:
                    candidate = str(self.last_exported_pack or "").strip()
                    if candidate and Path(candidate).is_dir():
                        target = candidate
                    else:
                        chosen = QFileDialog.getExistingDirectory(self, "Choose baseline Classic Mod Pack folder")
                        if not chosen:
                            return None
                        target = chosen
            else:
                target = baseline
            def run_diff():
                project = self.prepared_project()
                selected_shader = self.shader_preset_combo.currentData() or None
                routes = self.audio_routes_config()
                cues = tuple(routes.keys()) if routes else (DEFAULT_BUNDLE_AUDIO_CUES if self.bundle_audio_cues.isChecked() else None)
                lineup_tab = getattr(self.window, "lineup_tab", None)
                current_bundle = {
                    "project": project,
                    "team_lineup": lineup_tab.lineup_config() if lineup_tab is not None else None,
                    "rules_config": lineup_tab.rules_config() if lineup_tab is not None else None,
                    "stage_overrides": lineup_tab.stage_overrides() if lineup_tab is not None else None,
                    "shader_preset": selected_shader,
                    "synth_audio_cues": cues,
                    "audio_routes": routes,
                }
                res = diff_studio_project_vs_pack(current_bundle, target)
                self.pack_issues_tree.clear()
                if res["entries"]:
                    for item in res["entries"]:
                        row = QTreeWidgetItem(
                            self.pack_issues_tree,
                            [f"{item['kind'].upper()} · {item['category']}", f"{item['key']} · {item['tab_hint']}", item["detail"]],
                        )
                        row.setData(0, Qt.UserRole, item["tab_hint"])
                else:
                    row = QTreeWidgetItem(self.pack_issues_tree, ["NO DIFF", "All Tabs", res["summary"]])
                    row.setData(0, Qt.UserRole, "Mod Pack Exporter")
                self.report.setPlainText(res["formatted_report"])
                return res
            return self.run(run_diff, refresh=False)

        def export_audit_report(self, mod_dir=None, out_path=None):
            target_dir = (
                str(mod_dir).strip()
                if mod_dir is not None and not isinstance(mod_dir, bool)
                else str(self.last_exported_pack or self.output_field.text() or "").strip()
            )
            if not target_dir or not Path(target_dir).is_dir():
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to audit")
                if not chosen:
                    return None
                target_dir = chosen

            eff_out = out_path
            if eff_out is None and (mod_dir is None or isinstance(mod_dir, bool)):
                default_md = str(Path(target_dir).with_name(f"{Path(target_dir).name}_AUDIT_REPORT.md"))
                chosen_md, _ = QFileDialog.getSaveFileName(
                    self, "Export Mod Audit Report (Markdown)", default_md, "Markdown (*.md)"
                )
                if not chosen_md:
                    return None
                eff_out = chosen_md

            def do_export():
                res = export_studio_audit_report(
                    target_dir,
                    eff_out,
                    project=self.prepared_project(),
                    asset_root=self.window.pending_asset_root(),
                    review_rows=self.window.arabic_review_tab.review_widget.rows(),
                )
                self.report.setPlainText(
                    f"AUDIT REPORT EXPORTED -> {res['report_path']}\n"
                    f"overall_valid={res['overall_valid']} · sha256={res['sha256'][:12]}\n"
                    + res["trilingual"]["summary"]
                )
                return res

            return self.run(do_export, refresh=False)

        def open_preflight_dashboard(self, mod_dir=None, *, show: bool = True):
            return self.window.open_preflight_dashboard(mod_dir=mod_dir, show=show)

        def clone_starter_workspace(self, dest_dir=None, *, project_name=None, preset_id: str = "classic_arabic_dub_kit", dry_run: bool = False):
            return self.window.clone_starter_workspace(
                dest_dir=dest_dir, project_name=project_name, preset_id=preset_id, dry_run=dry_run
            )

        def apply_export_profile(self, profile_id: str | None = None) -> dict[str, Any]:
            pid = profile_id if (isinstance(profile_id, str) and profile_id) else (self.export_profile_combo.currentData() or "rebirth_full_pack")
            spec = resolve_studio_export_profile(pid)
            self.active_export_profile = spec
            pidx = self.export_profile_combo.findData(spec["id"])
            if pidx >= 0:
                self.export_profile_combo.setCurrentIndex(pidx)
            self.bundle_audio_cues.setChecked(bool(spec["bundle_audio_cues"]))
            shader = spec.get("shader_preset") or ""
            sidx = self.shader_preset_combo.findData(shader)
            self.shader_preset_combo.setCurrentIndex(max(0, sidx) if shader else 0)
            self.update_shader_preview()
            lineup_tab = getattr(self.window, "lineup_tab", None)
            if lineup_tab is not None:
                lineup_tab.include_lineup.setChecked(bool(spec["include_lineup"]))
                lineup_tab.include_rules.setChecked(bool(spec["include_rules"]))
            if spec["include_campaign_bracket"] and not self.campaign_bracket_stages:
                self.campaign_bracket_stages = [copy.deepcopy(s) for s in CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES]
            self.report.setPlainText(
                f"EXPORT PROFILE [{spec['id']}]: {spec['label']}\n"
                f"{spec['description']}\n"
                f"Priority checks: {', '.join(spec['priority_checks'])}"
            )
            return spec

        def open_snapshot_diff_restore(self, current_dir=None, reference_dir=None, *, show: bool = True):
            return self.window.open_snapshot_diff_restore(
                current_dir=current_dir, reference_dir=reference_dir, show=show
            )

        def launch_live_preview(self, *, host=None, language=None, preview_scene=None, dry_run: bool = False, runner=None):
            eff_host = host if isinstance(host, str) and host else (self.preview_host_combo.currentData() or "sdl")
            eff_lang = language if isinstance(language, str) and language else (self.preview_lang_combo.currentData() or "ar")
            eff_scene = (
                preview_scene
                if isinstance(preview_scene, str) and preview_scene
                else (self.preview_scene_combo.currentData() or "match_default")
            )
            selected_shader = self.shader_preset_combo.currentData() or None
            def do_launch():
                res = launch_studio_classic_preview(
                    self.prepared_project(),
                    self.window.pending_asset_root(),
                    host=eff_host,
                    language=eff_lang,
                    preview_scene=eff_scene,
                    shader_preset=selected_shader,
                    dry_run=dry_run,
                    runner=runner,
                )
                status = "LAUNCHED" if res["launched"] else ("DRY-RUN" if dry_run else "FALLBACK")
                note = f" ({res['fallback_reason']})" if res.get("fallback_reason") else ""
                self.report.setPlainText(
                    f"LIVE PREVIEW [{status}] host={eff_host} lang={eff_lang} scene={eff_scene}{note}\n"
                    f"Command: {res['command_line']}"
                )
                return res
            if dry_run or runner is not None:
                return do_launch()
            return self.run(do_launch, refresh=False)

        def run_recovery_audit(self, mod_dir=None, *, apply_fixes: bool = False):
            eff_dir = mod_dir or self.last_exported_pack or (
                self.window.asset_root if (self.window.asset_root / "manifest.json").is_file() else None
            )
            res = audit_and_repair_mod_workspace(
                eff_dir,
                project=self.prepared_project(),
                asset_root=self.asset_root_field.text().strip() or self.window.asset_root,
                campaign_bracket=self.campaign_bracket_stages or None,
                apply_fixes=apply_fixes,
            )
            self.report.setPlainText(res["formatted_report"])
            self.window.statusBar().showMessage(res["summary"])
            return res

        def run_host_smoke_verify(self, *, host=None, preview_scene=None, dry_run: bool = False, runner=None, repo_root=None):
            eff_host = host if isinstance(host, str) and host else (self.preview_host_combo.currentData() or "win32")
            eff_scene = (
                preview_scene
                if isinstance(preview_scene, str) and preview_scene
                else (self.preview_scene_combo.currentData() or "campaign_intro")
            )
            lineup_tab = getattr(self.window, "lineup_tab", None)
            def do_smoke():
                res = run_exported_mod_host_smoke(
                    self.prepared_project(),
                    self.window.pending_asset_root(),
                    host=eff_host,
                    preview_scene=eff_scene,
                    repo_root=repo_root,
                    runner=runner,
                    dry_run=dry_run,
                    shader_preset=self.shader_preset_combo.currentData() or None,
                    team_lineup=lineup_tab.lineup_config() if lineup_tab is not None else None,
                    rules_config=lineup_tab.rules_config() if lineup_tab is not None else None,
                    stage_overrides=lineup_tab.stage_overrides() if lineup_tab is not None else None,
                    campaign_bracket=self.campaign_bracket_stages or None,
                )
                self.report.setPlainText(res["summary"])
                self.window.statusBar().showMessage(res["summary"])
                return res
            if dry_run or runner is not None:
                return do_smoke()
            return self.run(do_smoke, refresh=False)

        def generate_release_summary(self,
                                     mod_dir=None,
                                     output_dir=None,
                                     *,
                                     write: bool = True,
                                     dry_run: bool = False):
            eff_mod = mod_dir or self.last_exported_pack or (
                self.window.asset_root if (self.window.asset_root / "manifest.json").is_file() else None
            )
            eff_out = output_dir
            if write and eff_out is None and not dry_run:
                candidate = str(eff_mod or self.output_field.text() or "").strip()
                if candidate and Path(candidate).is_dir():
                    eff_out = candidate
                else:
                    chosen = QFileDialog.getExistingDirectory(self, "Choose output folder for MOD_RELEASE_SUMMARY.md")
                    if not chosen:
                        return None
                    eff_out = chosen
            lineup_tab = getattr(self.window, "lineup_tab", None)
            review_tab = getattr(self.window, "arabic_review_tab", None)
            routes = self.audio_routes_config()
            res = generate_mod_release_summary_markdown(
                eff_mod,
                project=self.prepared_project(),
                team_lineup=lineup_tab.lineup_config() if lineup_tab is not None else None,
                rules_config=lineup_tab.rules_config() if lineup_tab is not None else None,
                stage_overrides=lineup_tab.stage_overrides() if lineup_tab is not None else None,
                campaign_bracket=self.campaign_bracket_stages or None,
                audio_routes=routes or None,
                review_rows=review_tab.review_widget.rows() if review_tab is not None else None,
                output_dir=eff_out,
                write=bool(write and eff_out is not None and not dry_run),
            )
            self.report.setPlainText(res["markdown"])
            self.window.statusBar().showMessage(res["summary"])
            return res

        def compare_balance_pacing(self, mod_dir=None):
            eff_mod = mod_dir or self.last_exported_pack
            lineup_tab = getattr(self.window, "lineup_tab", None)
            res = compute_mod_balance_delta_table(
                eff_mod if (eff_mod and Path(eff_mod).is_dir()) else self.prepared_project(),
                rules_config=lineup_tab.rules_config() if lineup_tab is not None else None,
                team_lineup=lineup_tab.lineup_config() if lineup_tab is not None else None,
                stage_overrides=lineup_tab.stage_overrides() if lineup_tab is not None else None,
            )
            self.report.setPlainText(res["formatted_report"])
            self.window.statusBar().showMessage(res["summary"])
            return res

        def export_classic_mod(self):
            def action():
                _require(bool(self.output_field.text()), "Choose a new output folder")
                root = self.window.pending_asset_root()
                project = self.prepared_project()
                selected_shader = self.shader_preset_combo.currentData() or None
                routes = self.audio_routes_config()
                cues = tuple(routes.keys()) if routes else (DEFAULT_BUNDLE_AUDIO_CUES if self.bundle_audio_cues.isChecked() else None)
                lineup_tab = getattr(self.window, "lineup_tab", None)
                team_lineup = lineup_tab.lineup_config() if lineup_tab is not None else None
                rules_config = lineup_tab.rules_config() if lineup_tab is not None else None
                stage_overrides = lineup_tab.stage_overrides() if lineup_tab is not None else None
                result = export_classic_mod_pack(
                    project,
                    self.output_field.text(),
                    root,
                    shader_preset=selected_shader,
                    synth_audio_cues=cues,
                    audio_routes=routes,
                    team_lineup=team_lineup,
                    rules_config=rules_config,
                    stage_overrides=stage_overrides,
                    campaign_bracket=self.campaign_bracket_stages or None,
                )
                self.last_exported_pack = result
                self.window.apply_prepared_edits(project, root)
                diag = validate_script_pack_diagnostics(project.scripts)
                script_note = (f"\nscripts.json: {diag['enabled_count']} active scripts "
                               f"(FNV-1a {diag['fingerprint_hex']})"
                               if (result / "scripts.json").is_file() else "\nscripts.json: omitted (no scripts defined)")
                extras = []
                if (result / "shader_preset.json").is_file():
                    extras.append(f"shader={selected_shader}")
                if (result / "audio_pack" / "audio_manifest.json").is_file():
                    extras.append(f"audio={len(cues or ())} cues")
                if team_lineup is not None and (result / "roster_override.json").is_file():
                    extras.append(f"team={team_lineup['team_id']}")
                if stage_overrides:
                    extras.append(f"stages={len(stage_overrides)}")
                if (result / "rules.json").is_file():
                    extras.append("rules.json")
                if (result / "triggers.json").is_file():
                    extras.append("triggers.json")
                extras_note = ("\nExtras: " + ", ".join(extras)) if extras else ""
                self.report.setPlainText(
                    f"PASS · exported Classic --mod-pack to {result}{script_note}{extras_note}\n"
                    "All output files passed zero-ROM safety checks."
                )
                self.window.update_title()
            self.run(action, refresh=False)

        def preview_classic(self):
            def action():
                root = self.window.pending_asset_root()
                project = self.prepared_project()
                preview_in_classic_engine(project, root, language="ar")
                self.report.setPlainText("PASS · launched Classic Engine preview with current draft mod bundle.")
            self.run(action, refresh=False)

        def open_mod_wizard(self, output_dir=None, *, launch=False, dry_run=False, runner=None):
            default_out = output_dir or self.output_field.text().strip()
            if not default_out:
                data = self.controller.project.manifest.to_dict()
                default_out = str(self.window.asset_root / f"{data['pack_id']}-{data['version']}-wizard")
            dialog = ClassicModWizardDialog(
                project_provider=self.prepared_project,
                asset_root_provider=self.window.pending_asset_root,
                extras_provider=lambda: {
                    "shader_preset": self.shader_preset_combo.currentData() or None,
                    "audio_routes": self.audio_routes_config(),
                    "synth_audio_cues": (
                        tuple(self.audio_routes_config().keys())
                        if self.audio_routes_config()
                        else (DEFAULT_BUNDLE_AUDIO_CUES if self.bundle_audio_cues.isChecked() else None)
                    ),
                    "team_lineup": self.window.lineup_tab.lineup_config() if hasattr(self.window, "lineup_tab") else None,
                    "rules_config": self.window.lineup_tab.rules_config() if hasattr(self.window, "lineup_tab") else None,
                    "stage_overrides": self.window.lineup_tab.stage_overrides() if hasattr(self.window, "lineup_tab") else None,
                    "review_csv_rows": (
                        self.window.arabic_review_tab.review_widget.rows()
                        if hasattr(self.window, "arabic_review_tab") else None
                    ),
                },
                default_output=default_out,
                parent=self,
                on_exported=lambda res: setattr(self, "last_exported_pack", Path(res["exported_dir"])) if res.get("exported_dir") else None,
            )
            if dry_run:
                return dialog.run_wizard(launch=launch, runner=runner)
            dialog.exec()
            return dialog.last_result

        def open_template_gallery(self, preset_id=None, dest_dir=None, *, dry_run=False):
            dialog = TemplateGalleryDialog(
                default_parent=str(self.window.asset_root),
                parent=self,
                on_created=self._on_template_created,
            )
            if dry_run:
                chosen_preset = preset_id or next(iter(CLASSIC_MOD_TEMPLATE_PRESETS))
                chosen_dest = dest_dir or str(self.window.asset_root / f"{chosen_preset}-kit")
                return dialog.create_and_open(chosen_preset, chosen_dest)
            dialog.exec()
            return dialog.last_created

        def _on_template_created(self, created: dict[str, Any]):
            self.window.load_mod_bundle(created["bundle"])
            self.last_exported_pack = Path(created["dest_dir"])
            if hasattr(self.window, "arabic_review_tab"):
                self.window.arabic_review_tab.review_widget.load_csv(created["review_csv"])
                self.window.arabic_review_tab.review_widget.refresh_readiness(
                    dub_template_path=created["dub_template_csv"]
                )
            if hasattr(self.window, "character_tab"):
                self.window.character_tab._refresh_dub_readiness()
            self.report.setPlainText(
                f"PASS · created template '{created['label']}' in {created['dest_dir']}\n"
                + created["readiness"]["summary"]
            )

        def open_mod_diff_summary(self, mod_dir=None, baseline_dir=None, *, dry_run=False):
            target = str(mod_dir or self.last_exported_pack or self.output_field.text() or "").strip()
            if not target or not Path(target).is_dir():
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to summarize")
                if not chosen:
                    return None
                target = chosen
            project = self.prepared_project()
            summary = summarize_mod_changes_vs_baseline(target, baseline_dir, custom_project=project)
            self.report.setPlainText(summary["formatted_report"])
            dialog = ModChangeSummaryDialog(summary, parent=self)
            if dry_run:
                return summary
            dialog.exec()
            return summary

        def export_shareable_package(self, source_dir=None, out_path=None, *, format: str = "zip", dry_run=False):
            src = str(source_dir or self.last_exported_pack or self.output_field.text() or "").strip()
            if not src or not Path(src).is_dir():
                chosen = QFileDialog.getExistingDirectory(self, "Choose validated Classic Mod Pack folder to package")
                if not chosen:
                    return None
                src = chosen
            dest = out_path
            if dest is None or isinstance(dest, bool):
                default_name = f"{Path(src).name}-shareable.zip" if format == "zip" else f"{Path(src).name}-shareable"
                if format == "zip":
                    chosen, _ = QFileDialog.getSaveFileName(self, "Export Shareable Mod Package (.zip)", default_name, "ZIP Archive (*.zip)")
                else:
                    chosen = QFileDialog.getExistingDirectory(self, "Choose parent folder for clean shareable folder")
                    if chosen:
                        chosen = str(Path(chosen) / default_name)
                if not chosen:
                    return None
                dest = chosen
            res = export_shareable_mod_package(src, dest, format=format)
            self.report.setPlainText(f"{res['summary']}\nOutput: {res['output_path']}")
            return res

        def import_shareable_package(self, pkg_path=None, dest_dir=None, *, dry_run=False):
            src = pkg_path
            if src is None or isinstance(src, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, "Import Shareable Mod Package (.zip)", str(self.window.asset_root), "ZIP Archive (*.zip)"
                )
                if not chosen:
                    chosen = QFileDialog.getExistingDirectory(
                        self, "Or choose Shareable Mod folder", str(self.window.asset_root)
                    )
                if not chosen:
                    return None
                src = chosen
            dest = dest_dir
            if dest is None or isinstance(dest, bool):
                parent = QFileDialog.getExistingDirectory(
                    self, "Choose parent folder for extracted Classic Mod Pack", str(self.window.asset_root)
                )
                if not parent:
                    return None
                stem = Path(src).stem if Path(src).is_file() else Path(src).name
                dest = str(Path(parent) / f"{stem}-imported")
            def do_import():
                res = import_shareable_mod_package(src, dest)
                self.window.load_mod_bundle(res["bundle"])
                self.last_exported_pack = Path(res["dest_dir"])
                if res.get("review_csv") and hasattr(self.window, "arabic_review_tab"):
                    self.window.arabic_review_tab.review_widget.load_csv(res["review_csv"])
                    self.window.arabic_review_tab.review_widget.refresh_readiness(
                        dub_template_path=res.get("dub_template_csv")
                    )
                if hasattr(self.window, "character_tab"):
                    self.window.character_tab._refresh_dub_readiness()
                self.report.setPlainText(f"{res['summary']}\n{res['readiness']['summary']}")
                return res
            if dry_run:
                return do_import()
            return self.run(do_import, refresh=False)

    class ArabicMovesReviewWidget(QWidget):
        """Side-by-side EN / JA / Arabic Draft / Approved Arabic Dub CSV editor (UTF-8-BOM)."""

        def __init__(self, default_csv: Path | None = None, parent=None):
            super().__init__(parent)
            self._rows: list[dict[str, str]] = []
            self._filtered_indices: list[int] = []
            self._batch_undo_stack: list[list[dict[str, str]]] = []
            self._dub_template_path: Path | None = None
            self._updating_table = False
            self.csv_path: Path | None = None

            outer = QVBoxLayout(self)
            file_row = QHBoxLayout()
            self.csv_path_edit = QLineEdit()
            self.csv_path_edit.setPlaceholderText("examples/classic_mod_kit/arabic_moves_and_ui_review.csv")
            file_row.addWidget(QLabel("Review CSV:"))
            file_row.addWidget(self.csv_path_edit, 1)
            self.load_button = QPushButton("Load CSV…")
            self.load_button.clicked.connect(lambda: self.load_csv())
            self.save_button = QPushButton("Save CSV")
            self.save_button.clicked.connect(lambda: self.save_csv())
            self.save_as_button = QPushButton("Save CSV As…")
            self.save_as_button.clicked.connect(lambda: self.save_csv_as())
            self.export_overrides_button = QPushButton("Export Approved Overrides…")
            self.export_overrides_button.clicked.connect(lambda: self.export_overrides())
            self.batch_sync_button = QPushButton("Arabic Dub Batch Sync…")
            self.batch_sync_button.clicked.connect(lambda: self.open_batch_sync())
            self.merge_csv_button = QPushButton("Merge External CSV…")
            self.merge_csv_button.clicked.connect(lambda: self.open_merge_csv_wizard())
            self.batch_approve_button = QPushButton("Batch Approve Valid…")
            self.batch_approve_button.clicked.connect(lambda: self.batch_approve_valid_rows())
            self.undo_batch_button = QPushButton("Undo Batch")
            self.undo_batch_button.setEnabled(False)
            self.undo_batch_button.clicked.connect(lambda: self.undo_last_batch_approve())
            self.restore_backup_button = QPushButton("Restore Backup…")
            self.restore_backup_button.clicked.connect(lambda: self.restore_backup())
            for btn in (self.load_button, self.save_button, self.save_as_button,
                        self.export_overrides_button, self.batch_sync_button,
                        self.merge_csv_button, self.batch_approve_button,
                        self.undo_batch_button, self.restore_backup_button):
                file_row.addWidget(btn)
            outer.addLayout(file_row)

            filter_row = QHBoxLayout()
            self.category_filter = QComboBox()
            self.category_filter.addItem("All Categories", "")
            self.category_filter.currentIndexChanged.connect(lambda *_: self._populate_table())
            self.status_filter = QComboBox()
            self.status_filter.setAccessibleName("Translation status filter")
            for label, code in (
                ("All", ""),
                ("Needs Translation", "needs_translation"),
                ("Approved Custom", "approved_custom"),
                ("Japanese Default", "japanese_default"),
                ("RTL Fit Warnings (Tight + Wrap)", "rtl_fit_warnings"),
                ("RTL Fit: Likely Wrap", "rtl_likely_wrap"),
                ("RTL Fit: Tight", "rtl_tight"),
            ):
                self.status_filter.addItem(label, code)
            self.status_filter.currentIndexChanged.connect(lambda *_: self._populate_table())
            self.search_edit = QLineEdit()
            self.search_edit.setPlaceholderText("Filter by ID, English, Japanese, or Arabic text…")
            self.search_edit.textChanged.connect(lambda *_: self._populate_table())
            self.next_untranslated_button = QPushButton("Next Untranslated")
            self.next_untranslated_button.clicked.connect(lambda: self.jump_to_next_untranslated())
            self.remaining_badge_label = QLabel("Remaining to review: 0 / 0")
            self.remaining_badge_label.setStyleSheet(
                "border: 1px solid #385366; background: #10202e; padding: 3px 8px; border-radius: 4px; color: #ffbe6f;"
            )
            filter_row.addWidget(QLabel("Category:"))
            filter_row.addWidget(self.category_filter)
            filter_row.addWidget(QLabel("Status:"))
            filter_row.addWidget(self.status_filter)
            filter_row.addWidget(QLabel("Search:"))
            filter_row.addWidget(self.search_edit, 1)
            filter_row.addWidget(self.next_untranslated_button)
            filter_row.addWidget(self.remaining_badge_label)
            outer.addLayout(filter_row)

            self.table = QTableWidget(0, 7)
            self.table.setHorizontalHeaderLabels([
                "ID", "Category", "English", "Japanese",
                "Arabic Draft", "Approved Arabic Dub (RTL)", "Reviewer Notes",
            ])
            self.table.setColumnWidth(0, 175)
            self.table.setColumnWidth(1, 100)
            self.table.setColumnWidth(2, 175)
            self.table.setColumnWidth(3, 165)
            self.table.setColumnWidth(4, 185)
            self.table.setColumnWidth(5, 200)
            self.table.setColumnWidth(6, 220)
            self.table.itemChanged.connect(self._on_item_changed)
            self.table.currentCellChanged.connect(self._on_current_cell_changed)
            outer.addWidget(self.table, 1)

            preview_box = QGroupBox("Side-by-Side Reference & Arabic RTL Preview")
            preview_layout = QFormLayout(preview_box)
            self.reference_preview_label = QLabel("—")
            self.reference_preview_label.setWordWrap(True)
            self.rtl_preview_label = QLabel("—")
            self.rtl_preview_label.setLayoutDirection(Qt.RightToLeft)
            self.rtl_preview_label.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            self.rtl_preview_label.setWordWrap(True)
            self.rtl_preview_label.setStyleSheet(
                "border: 1px solid #385366; background: #0e1c29; padding: 6px 10px; border-radius: 4px; color: #f6e7cb;"
            )
            self.rtl_fit_hint_label = QLabel("—")
            self.rtl_fit_hint_label.setWordWrap(True)
            self.rtl_fit_hint_label.setStyleSheet(
                "border: 1px solid #385366; background: #0e1c29; padding: 4px 8px; border-radius: 4px; color: #65d3b6;"
            )
            preview_layout.addRow("EN / JA", self.reference_preview_label)
            preview_layout.addRow("Arabic RTL", self.rtl_preview_label)
            preview_layout.addRow("RTL Fit (960×720 / 1200×760)", self.rtl_fit_hint_label)
            outer.addWidget(preview_box)

            meter_row = QHBoxLayout()
            self.completion_meter_label = QLabel(
                "Actors Reviewed: 0/0 · Moves/UI Approved: 0/0 · RTL Fit Warnings: 0"
            )
            self.completion_meter_label.setStyleSheet(
                "border: 1px solid #385366; background: #0e1c29; padding: 3px 8px; border-radius: 4px; color: #b7d7e8;"
            )
            self.completion_progress_bar = QProgressBar()
            self.completion_progress_bar.setRange(0, 100)
            self.completion_progress_bar.setValue(0)
            self.completion_progress_bar.setMaximumWidth(180)
            meter_row.addWidget(self.completion_meter_label, 1)
            meter_row.addWidget(self.completion_progress_bar)
            outer.addLayout(meter_row)

            self.readiness_box = QGroupBox("Arabic Dub & Mod-Kit Readiness")
            readiness_layout = QVBoxLayout(self.readiness_box)
            self.readiness_summary_label = QLabel("Arabic Dub Readiness: ready")
            self.readiness_summary_label.setWordWrap(True)
            self.readiness_detail_label = QLabel("")
            self.readiness_detail_label.setWordWrap(True)
            readiness_layout.addWidget(self.readiness_summary_label)
            readiness_layout.addWidget(self.readiness_detail_label)
            outer.addWidget(self.readiness_box)

            self.status_label = QLabel("Ready · empty 'Approved Arabic Dub' cells preserve C++ Japanese defaults.")
            self.status_label.setWordWrap(True)
            outer.addWidget(self.status_label)

            candidate = default_csv if default_csv is not None else default_arabic_moves_review_csv_path()
            if candidate and Path(candidate).is_file():
                try:
                    self.load_csv(candidate)
                except (ValidationError, OSError):
                    pass
            self.refresh_readiness()

        def rows(self) -> list[dict[str, str]]:
            return [dict(r) for r in self._rows]

        def approved_rows(self) -> list[dict[str, str]]:
            return [dict(r) for r in self._rows if r.get("human_approved_arabic_dub", "").strip()]

        def readiness_report(self, *, dub_template_rows=None, dub_template_path=None) -> dict[str, Any]:
            return analyze_arabic_dub_readiness(
                dub_template_rows=dub_template_rows,
                review_rows=self._rows if self._rows else None,
                dub_template_path=dub_template_path,
            )

        def refresh_readiness(self, *, dub_template_rows=None, dub_template_path=None) -> dict[str, Any]:
            if dub_template_path is not None:
                self._dub_template_path = Path(dub_template_path)
            eff_dub_path = dub_template_path if dub_template_path is not None else self._dub_template_path
            report = self.readiness_report(dub_template_rows=dub_template_rows, dub_template_path=eff_dub_path)
            self.readiness_summary_label.setText(report["summary"])
            if report["diagnostics"]:
                self.readiness_detail_label.setText(
                    " · ".join(f"[{d['severity'].upper()}] {d['message']}" for d in report["diagnostics"][:3])
                )
            else:
                self.readiness_detail_label.setText(
                    "Japanese-transliterated defaults stay intact until human Arabic approvals are entered."
                )
            border = "#65d3b6" if report["ok"] else "#d9534f"
            self.readiness_box.setStyleSheet(f"QGroupBox {{ border: 1px solid {border}; border-radius: 4px; margin-top: 6px; padding-top: 8px; }}")
            return report

        def load_csv(self, file_path=None):
            if file_path is None or isinstance(file_path, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, "Open Arabic Moves & UI Review CSV", str(self.csv_path_edit.text() or ""), "CSV (*.csv)"
                )
                if not chosen:
                    return []
                target = Path(chosen)
            else:
                target = Path(file_path)
            loaded = load_arabic_moves_and_ui_review_csv(target)
            self._rows = loaded
            self.csv_path = target
            self.csv_path_edit.setText(str(target))
            self._refresh_categories()
            self._populate_table()
            self._update_status()
            return self.rows()

        def save_csv(self, destination=None):
            target = destination or self.csv_path or self.csv_path_edit.text().strip()
            if not target:
                return self.save_csv_as()
            saved = save_arabic_moves_and_ui_review_csv(self._rows, target)
            self.csv_path = saved
            self.csv_path_edit.setText(str(saved))
            self._update_status(f"Saved {len(self._rows)} rows (UTF-8-BOM) to {saved.name}.")
            return saved

        def save_csv_as(self):
            chosen, _ = QFileDialog.getSaveFileName(
                self, "Save Arabic Moves & UI Review CSV",
                str(self.csv_path_edit.text() or "arabic_moves_and_ui_review.csv"), "CSV (*.csv)"
            )
            if not chosen:
                return None
            return self.save_csv(chosen)

        def restore_backup(self, backup_path=None):
            target = self.csv_path or (Path(self.csv_path_edit.text().strip()) if self.csv_path_edit.text().strip() else None)
            if target is None:
                return None
            backups = list_studio_backups(target)
            if not backups:
                self._update_status(f"No .studio_backups snapshots found for {target.name}.")
                return None
            chosen = backup_path
            if chosen is None:
                if len(backups) == 1:
                    chosen = backups[0]["path"]
                else:
                    labels = [f"{b['filename']} ({b['size']} bytes)" for b in backups]
                    picked, ok = QInputDialog.getItem(
                        self, "Restore CSV Backup", "Choose timestamped backup:", labels, 0, False
                    )
                    if not ok:
                        return None
                    chosen = backups[labels.index(picked)]["path"]
            res = restore_studio_backup(target, chosen)
            self.load_csv(target)
            self._update_status(f"Restored {target.name} from {Path(res['from_backup']).name}.")
            return res

        def open_batch_sync(self, mod_pack_dir=None, *, dub_template_path=None, dry_run=False, apply=True):
            target = mod_pack_dir
            if target is None or isinstance(target, bool):
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder for Arabic Dub Batch Sync")
                if not chosen:
                    return None
                target = chosen
            dlg = ArabicDubBatchSyncDialog(
                default_mod_dir=str(target),
                default_dub_path=str(dub_template_path or (Path(target) / "arabic_dub_template.csv" if (Path(target) / "arabic_dub_template.csv").is_file() else default_arabic_dub_template_csv_path())),
                default_review_path=str(self.csv_path or default_arabic_moves_review_csv_path()),
                review_rows=self._rows,
                parent=self,
            )
            if dry_run:
                res = dlg.run_sync(apply=apply)
                if res.get("summary"):
                    self._update_status(res["summary"])
                return res
            dlg.exec()
            return dlg.last_result

        def set_category_filter(self, category: str):
            idx = self.category_filter.findData(category)
            self.category_filter.setCurrentIndex(max(0, idx))

        def set_status_filter(self, status_code: str):
            idx = self.status_filter.findData(status_code)
            if idx < 0:
                idx = self.status_filter.findText(status_code)
            self.status_filter.setCurrentIndex(max(0, idx))

        def jump_to_next_untranslated(self) -> str | None:
            if not self._filtered_indices:
                return None
            current = self.table.currentRow()
            total_visible = len(self._filtered_indices)
            start = (current + 1) % total_visible if current >= 0 else 0
            for offset in range(total_visible):
                trow = (start + offset) % total_visible
                row = self._rows[self._filtered_indices[trow]]
                if not row.get("human_approved_arabic_dub", "").strip():
                    self.table.setCurrentCell(trow, 5)
                    self.table.scrollToItem(self.table.item(trow, 5))
                    self._update_preview_for_table_row(trow)
                    return row["id"]
            self._update_status("All visible items translated!")
            return None

        def next_unapproved_arabic_row(self,
                                       after_id: str | None = None,
                                       *,
                                       dub_template_rows=None,
                                       select_in_table: bool = True) -> dict[str, Any]:
            if after_id is None and 0 <= self.table.currentRow() < len(self._filtered_indices):
                after_id = self._rows[self._filtered_indices[self.table.currentRow()]]["id"]
            res = next_unapproved_arabic_row(
                self._rows, dub_template_rows=dub_template_rows, after_id=after_id
            )
            if select_in_table and res["found"] and res["entry"]["source"] == "arabic_moves_and_ui_review.csv":
                self.select_row(res["entry"]["id"])
            return res

        @staticmethod
        def _row_matches_status(row: dict[str, str], status_code: str) -> bool:
            if not status_code:
                return True
            approved = bool(row.get("human_approved_arabic_dub", "").strip())
            if status_code == "approved_custom":
                return approved
            if status_code in ("needs_translation", "japanese_default"):
                return not approved
            if status_code in ("rtl_fit_warnings", "rtl_likely_wrap", "rtl_tight"):
                effective = row.get("human_approved_arabic_dub", "").strip() or row.get("current_arabic_draft", "").strip()
                fit = preview_arabic_line_fit_diagnostics(effective, category=row.get("category", "ui"))
                if status_code == "rtl_likely_wrap":
                    return fit["status"] == "likely_wrap"
                if status_code == "rtl_tight":
                    return fit["status"] == "tight"
                return fit["status"] in ("tight", "likely_wrap")
            return True

        def completion_stats(self, *, dub_template_rows=None, dub_template_path=None) -> dict[str, Any]:
            eff_dub_path = dub_template_path if dub_template_path is not None else self._dub_template_path
            readiness = self.readiness_report(dub_template_rows=dub_template_rows, dub_template_path=eff_dub_path)
            fit = self.line_fit_summary(dub_template_rows=dub_template_rows)
            actors_rev = int(readiness["actors"]["approved_custom"])
            actors_tot = int(readiness["actors"]["total"])
            moves_app = int(readiness["moves_and_ui"]["approved_custom"])
            moves_tot = int(readiness["moves_and_ui"]["total"])
            rtl_warns = int(fit.get("tight_count", 0)) + int(fit.get("likely_wrap_count", 0))
            denom = max(1, actors_tot + moves_tot)
            pct = int(round(((actors_rev + moves_app) * 100.0) / denom))
            return {
                "actors_reviewed": actors_rev,
                "actors_total": actors_tot,
                "moves_ui_approved": moves_app,
                "moves_ui_total": moves_tot,
                "rtl_fit_warnings": rtl_warns,
                "tight_count": int(fit.get("tight_count", 0)),
                "likely_wrap_count": int(fit.get("likely_wrap_count", 0)),
                "percent": max(0, min(100, pct)),
                "summary": (
                    f"Actors Reviewed: {actors_rev}/{actors_tot} · "
                    f"Moves/UI Approved: {moves_app}/{moves_tot} · "
                    f"RTL Fit Warnings: {rtl_warns}"
                ),
            }

        def batch_approve_valid_rows(self,
                                     candidate_translations: dict[str, str] | None = None,
                                     *,
                                     save_to_disk: bool = True,
                                     mark_verified_note: bool = False) -> dict[str, Any]:
            snapshot = [dict(r) for r in self._rows]
            updated, report = validate_and_batch_approve_arabic_rows(
                self._rows,
                candidate_translations,
                mark_verified_note=mark_verified_note,
            )
            self._batch_undo_stack.append(snapshot)
            self._rows = updated
            if save_to_disk and self.csv_path is not None:
                save_arabic_moves_and_ui_review_csv(self._rows, self.csv_path, create_backup=True)
            self.undo_batch_button.setEnabled(bool(self._batch_undo_stack))
            self._populate_table()
            self._update_status(report["summary"])
            return {**report, "undo_depth": len(self._batch_undo_stack)}

        def undo_last_batch_approve(self, *, save_to_disk: bool = True) -> dict[str, Any]:
            _require(bool(self._batch_undo_stack), "No batch approval to undo")
            prev = self._batch_undo_stack.pop()
            self._rows = [dict(r) for r in prev]
            if save_to_disk and self.csv_path is not None:
                save_arabic_moves_and_ui_review_csv(self._rows, self.csv_path, create_backup=True)
            self.undo_batch_button.setEnabled(bool(self._batch_undo_stack))
            self._populate_table()
            self._update_status("Undid last batch Arabic approval.")
            return {"ok": True, "undone": True, "undo_depth": len(self._batch_undo_stack)}

        def visible_row_ids(self) -> list[str]:
            return [self._rows[idx]["id"] for idx in self._filtered_indices]

        def select_row(self, row_id: str) -> bool:
            target = str(row_id).strip()
            if not any(self._rows[idx]["id"] == target for idx in self._filtered_indices):
                self.category_filter.setCurrentIndex(0)
                self.status_filter.setCurrentIndex(0)
                self.search_edit.setText("")
                self._populate_table()
            for trow, idx in enumerate(self._filtered_indices):
                if self._rows[idx]["id"] == target:
                    self.table.setCurrentCell(trow, 5)
                    self.table.scrollToItem(self.table.item(trow, 5))
                    self._update_preview_for_table_row(trow)
                    return True
            return False

        def set_row_approval(self, row_id: str, approved_arabic: str, notes: str | None = None) -> bool:
            for idx, row in enumerate(self._rows):
                if row["id"] == row_id:
                    row["human_approved_arabic_dub"] = str(approved_arabic).strip()
                    if notes is not None:
                        row["notes"] = str(notes).strip()
                    self._populate_table()
                    self._update_status()
                    return True
            return False

        def export_overrides(self, mod_pack_dir=None, *, dub_template_rows=()):
            if mod_pack_dir is None or isinstance(mod_pack_dir, bool):
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder for approved Arabic overrides")
                if not chosen:
                    return None
                target = Path(chosen)
            else:
                target = Path(mod_pack_dir)
            report = export_approved_arabic_dub_overrides(self._rows, target, dub_template_rows=dub_template_rows)
            if report["applied_count"] == 0:
                self._update_status(
                    f"No approved Arabic dub rows to export ({report['untouched_empty_rows']} empty rows left untouched)."
                )
            else:
                self._update_status(
                    f"Exported {report['approved_review_rows']} approved Arabic override(s) to {target.name} "
                    f"({report['untouched_empty_rows']} empty row(s) left untouched)."
                )
            return report

        def _refresh_categories(self):
            prev = self.category_filter.currentData() or ""
            self.category_filter.blockSignals(True)
            self.category_filter.clear()
            self.category_filter.addItem("All Categories", "")
            seen: list[str] = []
            for row in self._rows:
                cat = row["category"]
                if cat not in seen:
                    seen.append(cat)
                    self.category_filter.addItem(cat, cat)
            idx = self.category_filter.findData(prev)
            self.category_filter.setCurrentIndex(max(0, idx))
            self.category_filter.blockSignals(False)

        def _populate_table(self):
            cat_filter = self.category_filter.currentData() or ""
            status_code = self.status_filter.currentData() or ""
            query = self.search_edit.text().strip().casefold()
            self._filtered_indices = []
            for idx, row in enumerate(self._rows):
                if cat_filter and row["category"] != cat_filter:
                    continue
                if not self._row_matches_status(row, status_code):
                    continue
                if query and not any(query in row[col].casefold() for col in ARABIC_MOVES_UI_REVIEW_COLUMNS):
                    continue
                self._filtered_indices.append(idx)

            self._updating_table = True
            try:
                self.table.setRowCount(0)
                for row_idx in self._filtered_indices:
                    row = self._rows[row_idx]
                    trow = self.table.rowCount()
                    self.table.insertRow(trow)
                    for col_idx, col_key in enumerate(ARABIC_MOVES_UI_REVIEW_COLUMNS):
                        item = QTableWidgetItem(row[col_key])
                        if col_idx == 0:
                            item.setData(Qt.UserRole, row_idx)
                        if col_idx < 5:
                            item.setFlags(item.flags() & ~Qt.ItemIsEditable)
                        if col_idx in (4, 5):
                            item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                        self.table.setItem(trow, col_idx, item)
            finally:
                self._updating_table = False
            self._update_preview_for_table_row(0 if self.table.rowCount() else -1)

        def _on_item_changed(self, item):
            if self._updating_table:
                return
            trow = item.row()
            col = item.column()
            if col not in (5, 6):
                return
            id_item = self.table.item(trow, 0)
            if id_item is None:
                return
            src_idx = id_item.data(Qt.UserRole)
            if src_idx is None or not (0 <= src_idx < len(self._rows)):
                return
            key = ARABIC_MOVES_UI_REVIEW_COLUMNS[col]
            self._rows[src_idx][key] = item.text().strip()
            self._update_preview_for_table_row(trow)
            self._update_status()

        def _on_current_cell_changed(self, row, _col, _prev_row, _prev_col):
            self._update_preview_for_table_row(row)

        def current_line_fit_report(self) -> dict[str, Any]:
            trow = self.table.currentRow()
            if trow < 0 or trow >= len(self._filtered_indices):
                return preview_arabic_line_fit_diagnostics("", category="ui")
            row = self._rows[self._filtered_indices[trow]]
            effective = row["human_approved_arabic_dub"].strip() or row["current_arabic_draft"].strip()
            return preview_arabic_line_fit_diagnostics(effective, category=row["category"])

        def line_fit_summary(self, *, dub_template_rows=None) -> dict[str, Any]:
            eff_dub = dub_template_rows
            if eff_dub is None:
                dpath = (
                    (self.csv_path.parent / "arabic_dub_template.csv")
                    if (self.csv_path is not None and (self.csv_path.parent / "arabic_dub_template.csv").is_file())
                    else default_arabic_dub_template_csv_path()
                )
                if dpath is not None and Path(dpath).is_file():
                    try:
                        with Path(dpath).open("r", encoding="utf-8-sig", newline="") as fh:
                            eff_dub = [
                                {str(k).strip(): str(v or "").strip() for k, v in r.items() if k is not None}
                                for r in csv.DictReader(fh)
                            ]
                    except OSError:
                        eff_dub = None
            return preview_arabic_line_fit_diagnostics(
                "", category="ui", rows=self._rows, dub_template_rows=eff_dub
            )

        def _update_preview_for_table_row(self, table_row: int):
            if table_row < 0 or table_row >= len(self._filtered_indices):
                self.reference_preview_label.setText("—")
                self.rtl_preview_label.setText("—")
                self.rtl_fit_hint_label.setText("—")
                return
            row = self._rows[self._filtered_indices[table_row]]
            self.reference_preview_label.setText(f"[{row['category']}] {row['english']}  |  {row['japanese']}")
            approved = row["human_approved_arabic_dub"].strip()
            effective_ar = approved or row["current_arabic_draft"].strip()
            if approved:
                self.rtl_preview_label.setText(f"المعتمد: {approved}  (المسودة: {row['current_arabic_draft']})")
            else:
                self.rtl_preview_label.setText(f"المسودة الحالية: {row['current_arabic_draft']}  (غير معتمد بعد — الافتراضي محفوظ)")
            fit = preview_arabic_line_fit_diagnostics(effective_ar, category=row["category"])
            color_map = {
                "ok": "#65d3b6",
                "tight": "#ffbe6f",
                "likely_wrap": "#ff8f6b",
                "empty": "#9db4c4",
            }
            tint = color_map.get(fit["status"], "#65d3b6")
            self.rtl_fit_hint_label.setText(fit["hint_text"])
            self.rtl_fit_hint_label.setStyleSheet(
                f"border: 1px solid #385366; background: #0e1c29; padding: 4px 8px; border-radius: 4px; color: {tint};"
            )

        def _update_status(self, prefix: str | None = None):
            approved = len(self.approved_rows())
            remaining = len(self._rows) - approved
            self.remaining_badge_label.setText(f"Remaining to review: {remaining} / {len(self._rows)}")
            base = (
                f"{len(self._rows)} entries ({len(self._filtered_indices)} shown) · "
                f"{approved} approved Arabic override(s) · "
                f"{remaining} empty (defaults preserved)."
            )
            self.status_label.setText(f"{prefix} · {base}" if prefix else base)
            self.refresh_readiness()
            stats = self.completion_stats()
            self.completion_meter_label.setText(stats["summary"])
            self.completion_progress_bar.setValue(stats["percent"])

        def open_merge_csv_wizard(self,
                                  base_csv: str | Path | None = None,
                                  external_csv: str | Path | None = None,
                                  *,
                                  preserve_existing_approved: bool = True,
                                  show: bool = True):
            target_base = base_csv or self.csv_path or default_arabic_moves_review_csv_path()

            def _after_apply(res: dict[str, Any]):
                if res.get("applied") and res.get("csv_kind") == "moves_review":
                    self.load_csv(Path(res["base_path"]))
                    self._update_status(f"Merged +{res['changed_count']} row(s)")

            dlg = ArabicCsvMergeWizardDialog(
                target_base,
                external_csv,
                preserve_existing_approved=preserve_existing_approved,
                on_applied=_after_apply,
                parent=self,
            )
            if show:
                dlg.exec()
            return dlg

    class ArabicDubReviewTab(Page):
        """Dedicated Classic Creator Studio tab for side-by-side Arabic moves & UI review."""

        def __init__(self, window):
            super().__init__(window)
            layout = QVBoxLayout(self)
            self.review_widget = ArabicMovesReviewWidget(parent=self)
            self.review_widget.export_overrides_button.clicked.disconnect()
            self.review_widget.export_overrides_button.clicked.connect(lambda: self.export_approved_overrides())
            self.rtl_fit_summary_label = QLabel("RTL Line-Fit: checking…")
            self.rtl_fit_summary_label.setWordWrap(True)
            self.rtl_fit_summary_label.setStyleSheet(
                "border: 1px solid #385366; background: #0e1c29; padding: 4px 8px; border-radius: 4px; color: #b7d7e8;"
            )
            guide_row = QHBoxLayout()
            guide_row.addWidget(self.rtl_fit_summary_label, 1)
            self.next_unapproved_export_button = QPushButton("Next Unapproved & Export Patch")
            self.next_unapproved_export_button.clicked.connect(lambda: self.next_unapproved_and_export_patch())
            guide_row.addWidget(self.next_unapproved_export_button)
            layout.addLayout(guide_row)
            layout.addWidget(self.review_widget)
            self.review_widget.table.itemChanged.connect(lambda *_: self._refresh_fit_summary())
            self._refresh_fit_summary()

        def export_approved_overrides(self, mod_pack_dir=None):
            def do_export():
                target = mod_pack_dir
                if target is None or isinstance(target, bool):
                    candidate = str(
                        self.window.exporter_tab.last_exported_pack
                        or self.window.exporter_tab.output_field.text()
                        or ""
                    ).strip()
                    if candidate and Path(candidate).is_dir():
                        target = candidate
                return self.review_widget.export_overrides(target)
            return self.run(do_export, refresh=False)

        def open_batch_sync(self, mod_pack_dir=None, *, dub_template_path=None, dry_run=False, apply=True):
            target = mod_pack_dir
            if target is None or isinstance(target, bool):
                candidate = str(
                    self.window.exporter_tab.last_exported_pack
                    or self.window.exporter_tab.output_field.text()
                    or ""
                ).strip()
                if candidate and Path(candidate).is_dir():
                    target = candidate
            return self.review_widget.open_batch_sync(
                target, dub_template_path=dub_template_path, dry_run=dry_run, apply=apply
            )

        def open_merge_csv_wizard(self,
                                  base_csv=None,
                                  external_csv=None,
                                  *,
                                  preserve_existing_approved: bool = True,
                                  show: bool = True):
            return self.review_widget.open_merge_csv_wizard(
                base_csv=base_csv,
                external_csv=external_csv,
                preserve_existing_approved=preserve_existing_approved,
                show=show,
            )

        def _refresh_fit_summary(self, *, dub_template_rows=None):
            fit = self.review_widget.line_fit_summary(dub_template_rows=dub_template_rows)
            self.rtl_fit_summary_label.setText(fit.get("batch_summary", "RTL Line-Fit ready."))
            return fit

        def line_fit_summary(self, *, dub_template_rows=None):
            return self._refresh_fit_summary(dub_template_rows=dub_template_rows)

        def next_unapproved_arabic_row(self, after_id: str | None = None, *, dub_template_rows=None, select_in_table: bool = True):
            return self.review_widget.next_unapproved_arabic_row(
                after_id=after_id, dub_template_rows=dub_template_rows, select_in_table=select_in_table
            )

        def next_unapproved_and_export_patch(self,
                                             output_dir=None,
                                             *,
                                             after_id: str | None = None,
                                             dub_template_rows=None,
                                             save_csv: bool = True,
                                             dry_run: bool = False):
            next_res = self.next_unapproved_arabic_row(
                after_id=after_id, dub_template_rows=dub_template_rows, select_in_table=True
            )
            fit_res = self._refresh_fit_summary(dub_template_rows=dub_template_rows)
            saved_csv = None
            if save_csv and not dry_run and self.review_widget.csv_path is not None:
                saved_csv = str(self.review_widget.save_csv())

            export_report = None
            if not dry_run:
                target = output_dir
                if target is None or isinstance(target, bool):
                    candidate = str(
                        self.window.exporter_tab.last_exported_pack
                        or self.window.exporter_tab.output_field.text()
                        or ""
                    ).strip()
                    if candidate and Path(candidate).is_dir():
                        target = candidate
                    else:
                        chosen = QFileDialog.getExistingDirectory(self, "Choose output folder for Arabic Override Patch")
                        if chosen:
                            target = chosen
                if target is not None:
                    tpath = Path(target)
                    if tpath.is_dir() and (tpath / "manifest.json").is_file():
                        export_report = export_approved_arabic_dub_overrides(
                            self.review_widget.rows(), tpath, dub_template_rows=dub_template_rows or ()
                        )
                    else:
                        export_classic_mod_pack(
                            self.window.exporter_tab.prepared_project(),
                            tpath,
                            self.window.pending_asset_root(),
                        )
                        export_report = export_approved_arabic_dub_overrides(
                            self.review_widget.rows(), tpath, dub_template_rows=dub_template_rows or ()
                        )
                    self.window.exporter_tab.last_exported_pack = tpath
            msg = next_res["summary"]
            if export_report is not None:
                msg += f" · Patch exported ({export_report['approved_review_rows']} approved)"
            self.window.statusBar().showMessage(msg)
            return {
                "ok": True,
                "next_unapproved": next_res,
                "line_fit": fit_res,
                "saved_csv": saved_csv,
                "export_report": export_report,
                "summary": msg,
            }

        def refresh(self):
            self.review_widget._update_status()
            self._refresh_fit_summary()

    class ClassicModWizardDialog(QDialog):
        """One-click Validate -> Export -> Launch Classic wizard dialog."""

        def __init__(self,
                     *,
                     project_provider,
                     asset_root_provider,
                     extras_provider=None,
                     default_output: str = "",
                     parent=None,
                     on_exported=None):
            super().__init__(parent)
            self.setWindowTitle("Classic Mod Wizard — Validate → Export → Launch")
            self.resize(680, 440)
            self._project_provider = project_provider
            self._asset_root_provider = asset_root_provider
            self._extras_provider = extras_provider or (lambda: {})
            self._on_exported = on_exported
            self.last_result = None

            layout = QVBoxLayout(self)
            form = QFormLayout()
            out_row = QHBoxLayout()
            self.output_edit = QLineEdit(default_output)
            self.browse_button = QPushButton("Browse…")
            self.browse_button.clicked.connect(self._choose_output)
            out_row.addWidget(self.output_edit, 1)
            out_row.addWidget(self.browse_button)
            form.addRow("New mod pack folder", out_row)

            opts_row = QHBoxLayout()
            self.host_combo = QComboBox()
            self.host_combo.addItem("captain-classic-sdl", "sdl")
            self.host_combo.addItem("captain-match-window", "win32")
            self.language_combo = QComboBox()
            for code in LANGUAGES:
                self.language_combo.addItem(code.upper(), code)
            self.language_combo.setCurrentIndex(1)  # Default AR
            self.story_preview_check = QCheckBox("--story-preview")
            self.apply_overrides_check = QCheckBox("Apply approved Arabic CSV overrides")
            self.apply_overrides_check.setChecked(True)
            opts_row.addWidget(QLabel("Host"))
            opts_row.addWidget(self.host_combo)
            opts_row.addWidget(QLabel("Lang"))
            opts_row.addWidget(self.language_combo)
            opts_row.addWidget(self.story_preview_check)
            opts_row.addWidget(self.apply_overrides_check)
            form.addRow("Launch options", opts_row)
            layout.addLayout(form)

            steps_box = QGroupBox("Pipeline Steps")
            steps_layout = QVBoxLayout(steps_box)
            self.readiness_card_label = QLabel()
            self.readiness_card_label.setWordWrap(True)
            self.readiness_card_label.setStyleSheet("padding: 4px 6px; border: 1px solid #385366; background: #0e1c29;")
            self.step_validate_label = QLabel("1. Validate: pending")
            self.step_export_label = QLabel("2. Export + classic_mod_validator: pending")
            self.step_launch_label = QLabel("3. Launch Classic: pending")
            for lbl in (self.readiness_card_label, self.step_validate_label, self.step_export_label, self.step_launch_label):
                steps_layout.addWidget(lbl)
            layout.addWidget(steps_box)
            self.refresh_readiness_card()

            self.command_preview_edit = QPlainTextEdit()
            self.command_preview_edit.setReadOnly(True)
            self.command_preview_edit.setMaximumHeight(68)
            self.command_preview_edit.setPlaceholderText("Classic CLI command preview appears after validation & export…")
            layout.addWidget(self.command_preview_edit)

            self.log_edit = QPlainTextEdit()
            self.log_edit.setReadOnly(True)
            self.log_edit.setMaximumHeight(110)
            layout.addWidget(self.log_edit)

            btns = QHBoxLayout()
            self.preview_cmd_button = QPushButton("Validate & Export (Preview Command)")
            self.preview_cmd_button.clicked.connect(lambda: self.run_wizard(launch=False))
            self.launch_button = QPushButton("Validate → Export → Launch Classic")
            self.launch_button.clicked.connect(lambda: self.run_wizard(launch=True))
            self.close_button = QPushButton("Close")
            self.close_button.clicked.connect(self.accept)
            btns.addStretch()
            btns.addWidget(self.preview_cmd_button)
            btns.addWidget(self.launch_button)
            btns.addWidget(self.close_button)
            layout.addLayout(btns)

        def refresh_readiness_card(self, readiness: dict[str, Any] | None = None) -> dict[str, Any]:
            if readiness is None:
                extras = self._extras_provider() or {}
                readiness = analyze_arabic_dub_readiness(
                    dub_template_rows=extras.get("dub_template_rows"),
                    review_rows=extras.get("review_csv_rows"),
                    dub_template_path=extras.get("dub_template_path"),
                    review_csv_path=extras.get("review_csv_path"),
                )
            self.readiness_card_label.setText(readiness["summary"])
            border = "#65d3b6" if readiness["ok"] else "#d9534f"
            self.readiness_card_label.setStyleSheet(f"padding: 4px 6px; border: 1px solid {border}; background: #0e1c29;")
            return readiness

        def _choose_output(self):
            parent = QFileDialog.getExistingDirectory(self, "Choose parent folder for wizard export")
            if parent:
                self.output_edit.setText(str(Path(parent) / "classic-mod-wizard-pack"))

        def run_wizard(self, *, launch: bool = False, runner=None) -> dict[str, Any]:
            target = self.output_edit.text().strip()
            if not target:
                res = {
                    "ok": False,
                    "stage": "validate",
                    "errors": ["Choose a new mod pack output folder"],
                    "summary": "Wizard blocked at Validate: output folder is required.",
                    "exported_dir": None,
                    "validator_report": None,
                    "override_report": None,
                    "launch_info": None,
                    "launched": False,
                }
                self._apply_result(res)
                return res

            extras = self._extras_provider() or {}
            review_rows = extras.get("review_csv_rows") if self.apply_overrides_check.isChecked() else None
            try:
                project = self._project_provider()
                asset_root = self._asset_root_provider()
            except (ValidationError, OSError, ValueError) as exc:
                res = {
                    "ok": False,
                    "stage": "validate",
                    "errors": [str(exc)],
                    "summary": f"Wizard blocked at Validate: {exc}",
                    "exported_dir": None,
                    "validator_report": None,
                    "override_report": None,
                    "launch_info": None,
                    "launched": False,
                }
                self._apply_result(res)
                return res

            try:
                res = run_classic_mod_wizard(
                    project,
                    target,
                    asset_root,
                    shader_preset=extras.get("shader_preset"),
                    synth_audio_cues=extras.get("synth_audio_cues"),
                    audio_routes=extras.get("audio_routes"),
                    team_lineup=extras.get("team_lineup"),
                    rules_config=extras.get("rules_config"),
                    stage_overrides=extras.get("stage_overrides"),
                    review_csv_rows=review_rows,
                    dub_template_rows=extras.get("dub_template_rows"),
                    dub_template_path=extras.get("dub_template_path"),
                    review_csv_path=extras.get("review_csv_path"),
                    host=self.host_combo.currentData() or "sdl",
                    language=self.language_combo.currentData() or "ar",
                    story_preview=self.story_preview_check.isChecked(),
                    launch=launch,
                    runner=runner,
                )
            except (ValidationError, OSError, ValueError) as exc:
                res = {
                    "ok": False,
                    "stage": "launch",
                    "errors": [str(exc)],
                    "summary": f"Wizard launch failed: {exc}",
                    "exported_dir": str(target),
                    "validator_report": None,
                    "override_report": None,
                    "launch_info": None,
                    "launched": False,
                }
            self._apply_result(res)
            if res.get("ok") and self._on_exported is not None:
                self._on_exported(res)
            return res

        def _apply_result(self, res: dict[str, Any]):
            self.last_result = res
            if res.get("readiness"):
                self.refresh_readiness_card(res["readiness"])
            stage = res.get("stage")
            if stage == "validate" and not res.get("ok"):
                self.step_validate_label.setText("1. Validate: BLOCKED")
                self.step_export_label.setText("2. Export + classic_mod_validator: skipped")
                self.step_launch_label.setText("3. Launch Classic: skipped")
            elif stage == "post_validate":
                self.step_validate_label.setText("1. Validate: PASS")
                self.step_export_label.setText("2. Export + classic_mod_validator: BLOCKED")
                self.step_launch_label.setText("3. Launch Classic: skipped")
            elif res.get("ok"):
                self.step_validate_label.setText("1. Validate: PASS")
                self.step_export_label.setText("2. Export + classic_mod_validator: PASS")
                self.step_launch_label.setText(
                    "3. Launch Classic: LAUNCHED" if res.get("launched") else "3. Launch Classic: COMMAND READY"
                )
            else:
                self.step_validate_label.setText("1. Validate: PASS")
                self.step_export_label.setText("2. Export + classic_mod_validator: PASS")
                self.step_launch_label.setText("3. Launch Classic: FAILED")

            launch_info = res.get("launch_info") or {}
            self.command_preview_edit.setPlainText(launch_info.get("command_line", ""))
            lines = [res.get("summary", "")]
            lines.extend(res.get("errors", []))
            self.log_edit.setPlainText("\n".join(line for line in lines if line))

    class TemplateGalleryDialog(QDialog):
        """Interactive Mod-Kit Template Gallery dialog generating validated kits."""

        def __init__(self, *, default_parent: str = "", parent=None, on_created=None):
            super().__init__(parent)
            self.setWindowTitle("Classic Mod-Kit Template Gallery")
            self.resize(660, 380)
            self._default_parent = default_parent or "."
            self._on_created = on_created
            self.last_created = None

            layout = QVBoxLayout(self)
            self.preset_list = QListWidget()
            for pid, spec in CLASSIC_MOD_TEMPLATE_PRESETS.items():
                self.preset_list.addItem(f"{spec['label']} — {spec['description']['en']}")
                self.preset_list.item(self.preset_list.count() - 1).setData(Qt.UserRole, pid)
            self.preset_list.currentRowChanged.connect(self._sync_default_dest)
            layout.addWidget(self.preset_list, 1)

            self.detail_label = QLabel()
            self.detail_label.setWordWrap(True)
            self.detail_label.setLayoutDirection(Qt.RightToLeft)
            self.detail_label.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            layout.addWidget(self.detail_label)

            dest_row = QHBoxLayout()
            self.dest_edit = QLineEdit()
            self.browse_button = QPushButton("Browse…")
            self.browse_button.clicked.connect(self._choose_dest)
            dest_row.addWidget(QLabel("Target folder:"))
            dest_row.addWidget(self.dest_edit, 1)
            dest_row.addWidget(self.browse_button)
            layout.addLayout(dest_row)

            btns = QHBoxLayout()
            self.create_button = QPushButton("Create & Open Kit")
            self.create_button.clicked.connect(lambda: self.create_and_open())
            self.close_button = QPushButton("Close")
            self.close_button.clicked.connect(self.reject)
            btns.addStretch()
            btns.addWidget(self.create_button)
            btns.addWidget(self.close_button)
            layout.addLayout(btns)
            self.preset_list.setCurrentRow(0)

        def _sync_default_dest(self, row: int):
            item = self.preset_list.item(row)
            if item is None:
                return
            pid = item.data(Qt.UserRole)
            spec = CLASSIC_MOD_TEMPLATE_PRESETS[pid]
            self.detail_label.setText(f"{spec['title']['ar']} · {spec['description']['ar']}")
            self.dest_edit.setText(str(Path(self._default_parent) / f"{pid}-kit"))

        def _choose_dest(self):
            parent = QFileDialog.getExistingDirectory(self, "Choose parent folder for new template kit", self._default_parent)
            if parent:
                item = self.preset_list.currentItem()
                pid = item.data(Qt.UserRole) if item else "classic_mod_kit"
                self.dest_edit.setText(str(Path(parent) / f"{pid}-kit"))

        def create_and_open(self, preset_id: str | None = None, dest_dir: str | Path | None = None) -> dict[str, Any]:
            item = self.preset_list.currentItem()
            pid = preset_id or (item.data(Qt.UserRole) if item else "classic_arabic_dub_kit")
            target = str(dest_dir or self.dest_edit.text().strip())
            created = create_mod_kit_from_template(pid, target)
            self.last_created = created
            if self._on_created is not None:
                self._on_created(created)
            if self.isVisible():
                self.accept()
            return created

    class ModChangeSummaryDialog(QDialog):
        """Structured live Mod Diff & Change Summary dialog comparing a mod pack vs baseline."""

        def __init__(self, summary_report: dict[str, Any], parent=None):
            super().__init__(parent)
            self.setWindowTitle("Live Mod Diff & Change Summary")
            self.resize(700, 440)
            self.summary_report = summary_report
            layout = QVBoxLayout(self)

            self.headline_label = QLabel(summary_report["summary"])
            self.headline_label.setWordWrap(True)
            layout.addWidget(self.headline_label)

            self.readiness_label = QLabel(summary_report["readiness"]["summary"])
            self.readiness_label.setWordWrap(True)
            layout.addWidget(self.readiness_label)

            self.details_edit = QPlainTextEdit()
            self.details_edit.setReadOnly(True)
            self.details_edit.setPlainText(summary_report["formatted_report"])
            layout.addWidget(self.details_edit, 1)

            btns = QHBoxLayout()
            close_btn = QPushButton("Close")
            close_btn.clicked.connect(self.accept)
            btns.addStretch()
            btns.addWidget(close_btn)
            layout.addLayout(btns)

    class ArabicDubBatchSyncDialog(QDialog):
        """Unified preview -> backup -> apply batch sync dialog for actor + move/UI Arabic dubs."""

        def __init__(self,
                     *,
                     default_mod_dir: str = "",
                     default_dub_path: str = "",
                     default_review_path: str = "",
                     review_rows: list[dict[str, str]] | None = None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Unified Arabic Dub Batch Sync")
            self.resize(700, 440)
            self._review_rows = review_rows
            self._default_review_path = str(default_review_path or default_arabic_moves_review_csv_path())
            self.last_result = None

            layout = QVBoxLayout(self)
            form = QFormLayout()
            self.mod_dir_edit = QLineEdit(default_mod_dir)
            self.dub_csv_edit = QLineEdit(default_dub_path or str(default_arabic_dub_template_csv_path()))
            self.review_csv_edit = QLineEdit(self._default_review_path)
            form.addRow("Target mod pack", self.mod_dir_edit)
            form.addRow("Actors dub CSV", self.dub_csv_edit)
            form.addRow("Moves/UI CSV", self.review_csv_edit)
            layout.addLayout(form)

            self.readiness_label = QLabel()
            self.readiness_label.setWordWrap(True)
            layout.addWidget(self.readiness_label)

            self.preview_edit = QPlainTextEdit()
            self.preview_edit.setReadOnly(True)
            layout.addWidget(self.preview_edit, 1)

            btns = QHBoxLayout()
            self.preview_btn = QPushButton("Preview Sync")
            self.preview_btn.clicked.connect(lambda: self.run_sync(apply=False))
            self.apply_btn = QPushButton("Apply Batch Sync")
            self.apply_btn.clicked.connect(lambda: self.run_sync(apply=True))
            self.close_btn = QPushButton("Close")
            self.close_btn.clicked.connect(self.accept)
            btns.addStretch()
            btns.addWidget(self.preview_btn)
            btns.addWidget(self.apply_btn)
            btns.addWidget(self.close_btn)
            layout.addLayout(btns)
            if default_mod_dir and Path(default_mod_dir).is_dir():
                self.run_sync(apply=False)

        def run_sync(self, *, apply: bool = True) -> dict[str, Any]:
            mod_dir = self.mod_dir_edit.text().strip()
            dub_path = self.dub_csv_edit.text().strip() or None
            rev_path = self.review_csv_edit.text().strip() or None
            use_rows = self._review_rows if (self._review_rows is not None and rev_path == self._default_review_path) else None
            res = preview_and_apply_arabic_dub_batch_sync(
                mod_dir,
                dub_template_path=dub_path,
                review_csv_path=rev_path,
                review_rows=use_rows,
                apply=apply,
            )
            self.last_result = res
            self.readiness_label.setText(res["readiness"]["summary"])
            self.preview_edit.setPlainText(res["formatted_report"])
            return res

    class LineupTacticsTab(Page):
        """Author Classic 11-slot starting lineup, bench, formation, tactics, captain/ace flags, and rules.json."""
        def __init__(self, window):
            super().__init__(window)
            defaults = default_team_lineup()
            self._primary_rgb = copy.deepcopy(defaults["primary_rgb"])
            self._secondary_rgb = copy.deepcopy(defaults["secondary_rgb"])
            outer = QVBoxLayout(self)
            scroll = QScrollArea()
            scroll.setWidgetResizable(True)
            body = QWidget()
            form_root = QVBoxLayout(body)

            toggles = QHBoxLayout()
            self.include_lineup = QCheckBox("Include Team Lineup & Tactics in Classic Mod export (roster_override.json)")
            self.include_lineup.setChecked(False)
            self.include_rules = QCheckBox("Export custom rules.json")
            self.include_rules.setChecked(False)
            self.pitch_preview_button = self.button("Visual Pitch Formation…", self.open_formation_editor, toggles)
            toggles.addWidget(self.include_lineup)
            toggles.addWidget(self.include_rules)
            toggles.addStretch()
            form_root.addLayout(toggles)

            meta_form = QFormLayout()
            self.team_id_spin = QSpinBox()
            self.team_id_spin.setRange(0, 63)
            self.team_id_spin.setValue(defaults["team_id"])
            meta_form.addRow("Team ID (0..63)", self.team_id_spin)

            self.team_names = {}
            names_row = QHBoxLayout()
            for lang in LANGUAGES:
                fld = QLineEdit(defaults["team_name"][lang])
                if lang == "ar":
                    fld.setLayoutDirection(Qt.RightToLeft)
                    fld.setAlignment(Qt.AlignRight)
                self.team_names[lang] = fld
                names_row.addWidget(QLabel(lang.upper()))
                names_row.addWidget(fld, 1)
            meta_form.addRow("Team name (EN/AR/JA)", names_row)

            tactics_row = QHBoxLayout()
            self.formation_combo = QComboBox()
            for fid, fname in CLASSIC_FORMATIONS:
                self.formation_combo.addItem(f"{fid}: {fname}", fid)
            self.tactic_combo = QComboBox()
            for tid, tname in CLASSIC_DEFENSE_TACTICS:
                self.tactic_combo.addItem(f"{tid}: {tname}", tid)
            tactics_row.addWidget(QLabel("Formation"))
            tactics_row.addWidget(self.formation_combo, 1)
            tactics_row.addWidget(QLabel("Defense tactic"))
            tactics_row.addWidget(self.tactic_combo, 1)
            meta_form.addRow("Formation & AI", tactics_row)

            flags_row = QHBoxLayout()
            self.captain_spin = QSpinBox()
            self.captain_spin.setRange(1, 255)
            self.captain_spin.setValue(defaults["captain_actor_id"])
            self.ace_spin = QSpinBox()
            self.ace_spin.setRange(1, 255)
            self.ace_spin.setValue(defaults["ace_actor_id"])
            flags_row.addWidget(QLabel("Captain actor ID"))
            flags_row.addWidget(self.captain_spin)
            flags_row.addWidget(QLabel("Ace actor ID"))
            flags_row.addWidget(self.ace_spin)
            flags_row.addStretch()
            meta_form.addRow("Captain / Ace flags", flags_row)
            form_root.addLayout(meta_form)

            starters_box = QGroupBox("Starting XI (Slot 0 = GK, Slots 1..10 = Outfield)")
            starters_grid = QGridLayout(starters_box)
            self.starter_spins = []
            for slot in range(11):
                spin = QSpinBox()
                spin.setRange(1, 255)
                spin.setValue(defaults["starting_actor_ids"][slot])
                spin.setAccessibleName(f"Starter slot {slot}")
                self.starter_spins.append(spin)
                row, col = divmod(slot, 4)
                label = "GK #0" if slot == 0 else f"Slot #{slot}"
                starters_grid.addWidget(QLabel(label), row, col * 2)
                starters_grid.addWidget(spin, row, col * 2 + 1)
            form_root.addWidget(starters_box)

            bench_form = QFormLayout()
            self.bench_field = QLineEdit(", ".join(str(x) for x in defaults["bench_actor_ids"]))
            self.bench_field.setPlaceholderText("Comma-separated substitute actor IDs (1..255, up to 12)")
            bench_form.addRow("Bench actor IDs", self.bench_field)

            rules_row = QHBoxLayout()
            self.rules_preset_combo = QComboBox()
            for preset_name in ("original", "story", "hard", "custom"):
                self.rules_preset_combo.addItem(preset_name, preset_name)
            self.halftime_recovery_spin = QSpinBox()
            self.halftime_recovery_spin.setRange(0, 200)
            self.halftime_recovery_spin.setValue(100)
            self.extra_time_check = QCheckBox("Extra time")
            self.extra_time_check.setChecked(True)
            self.penalties_check = QCheckBox("Penalties")
            self.penalties_check.setChecked(True)
            rules_row.addWidget(QLabel("Preset"))
            rules_row.addWidget(self.rules_preset_combo)
            rules_row.addWidget(QLabel("Halftime recovery %"))
            rules_row.addWidget(self.halftime_recovery_spin)
            rules_row.addWidget(self.extra_time_check)
            rules_row.addWidget(self.penalties_check)
            bench_form.addRow("Classic rules.json", rules_row)

            rules_speed_row = QHBoxLayout()
            self.carrier_speed_spin = QSpinBox()
            self.carrier_speed_spin.setRange(100, 5000)
            self.carrier_speed_spin.setSingleStep(50)
            self.carrier_speed_spin.setValue(1000)
            self.defender_speed_spin = QSpinBox()
            self.defender_speed_spin.setRange(100, 5000)
            self.defender_speed_spin.setSingleStep(50)
            self.defender_speed_spin.setValue(1000)
            self.pass_speed_spin = QSpinBox()
            self.pass_speed_spin.setRange(100, 5000)
            self.pass_speed_spin.setSingleStep(50)
            self.pass_speed_spin.setValue(1000)
            self.rules_inspector_button = self.button(
                "Rules & Campaign Inspector…",
                lambda: self.window.open_rules_campaign_inspector(),
                rules_speed_row,
            )
            rules_speed_row.insertWidget(0, QLabel("Pass ‰"))
            rules_speed_row.insertWidget(1, self.pass_speed_spin)
            rules_speed_row.insertWidget(0, QLabel("Defender ‰"))
            rules_speed_row.insertWidget(1, self.defender_speed_spin)
            rules_speed_row.insertWidget(0, QLabel("Carrier ‰"))
            rules_speed_row.insertWidget(1, self.carrier_speed_spin)
            bench_form.addRow("Speed scale (100..5000‰)", rules_speed_row)
            form_root.addLayout(bench_form)

            actions = QHBoxLayout()
            self.validate_lineup_button = self.button("Validate lineup & rules", self.validate_current, actions)
            actions.addStretch()
            form_root.addLayout(actions)
            self.validation_status = QLabel("Team lineup ready (toggle export checkboxes to bundle into Classic mod).")
            self.validation_status.setTextFormat(Qt.PlainText)
            self.validation_status.setWordWrap(True)
            form_root.addWidget(self.validation_status)

            self.stage_overrides_by_id = {}
            stages_box = QGroupBox("34-Stage Campaign Progression & Difficulty Overrides (stage_id 0..33)")
            stages_layout = QVBoxLayout(stages_box)
            stage_row1 = QHBoxLayout()
            self.stage_id_spin = QSpinBox()
            self.stage_id_spin.setRange(0, 33)
            self.stage_opp_spin = QSpinBox()
            self.stage_opp_spin.setRange(0, 63)
            self.stage_half_ticks_spin = QSpinBox()
            self.stage_half_ticks_spin.setRange(1, 3600)
            self.stage_half_ticks_spin.setValue(180)
            self.stage_tie_combo = QComboBox()
            for tp in TIE_POLICIES:
                self.stage_tie_combo.addItem(tp, tp)
            stage_row1.addWidget(QLabel("Stage"))
            stage_row1.addWidget(self.stage_id_spin)
            stage_row1.addWidget(QLabel("Opp team"))
            stage_row1.addWidget(self.stage_opp_spin)
            stage_row1.addWidget(QLabel("Half ticks"))
            stage_row1.addWidget(self.stage_half_ticks_spin)
            stage_row1.addWidget(QLabel("Tie"))
            stage_row1.addWidget(self.stage_tie_combo, 1)
            stages_layout.addLayout(stage_row1)

            stage_row2 = QHBoxLayout()
            self.stage_enemy_scale_spin = QSpinBox()
            self.stage_enemy_scale_spin.setRange(5000, 25000)
            self.stage_enemy_scale_spin.setSingleStep(500)
            self.stage_enemy_scale_spin.setValue(10000)
            self.stage_ht_recovery_spin = QSpinBox()
            self.stage_ht_recovery_spin.setRange(0, 200)
            self.stage_ht_recovery_spin.setValue(100)
            self.stage_xp_mult_spin = QSpinBox()
            self.stage_xp_mult_spin.setRange(2500, 40000)
            self.stage_xp_mult_spin.setSingleStep(500)
            self.stage_xp_mult_spin.setValue(10000)
            self.stage_cutscene_edit = QLineEdit()
            self.stage_cutscene_edit.setPlaceholderText("Optional cutscene scene_id")
            audio_mod = _import_tool_sibling("classic_audio_previewer")
            self.stage_bgm_combo = QComboBox()
            self.stage_bgm_combo.addItem("(default)", "")
            for cue_id in audio_mod.BGM_CUES:
                self.stage_bgm_combo.addItem(cue_id, cue_id)
            stage_row2.addWidget(QLabel("Enemy bps"))
            stage_row2.addWidget(self.stage_enemy_scale_spin)
            stage_row2.addWidget(QLabel("HT %"))
            stage_row2.addWidget(self.stage_ht_recovery_spin)
            stage_row2.addWidget(QLabel("XP bps"))
            stage_row2.addWidget(self.stage_xp_mult_spin)
            stage_row2.addWidget(QLabel("Cutscene"))
            stage_row2.addWidget(self.stage_cutscene_edit, 1)
            stage_row2.addWidget(QLabel("BGM"))
            stage_row2.addWidget(self.stage_bgm_combo)
            stages_layout.addLayout(stage_row2)

            stage_btns = QHBoxLayout()
            self.add_stage_button = self.button("Add / Update stage override", self.add_or_update_stage_override, stage_btns)
            self.remove_stage_button = self.button("Remove stage override", self.remove_selected_stage_override, stage_btns)
            stage_btns.addStretch()
            stages_layout.addLayout(stage_btns)

            self.stage_table = QTreeWidget()
            self.stage_table.setHeaderLabels(["Stage", "Opp", "Half", "Tie", "Enemy bps", "HT %", "XP bps", "Cutscene / BGM"])
            self.stage_table.setMaximumHeight(110)
            stages_layout.addWidget(self.stage_table)
            form_root.addWidget(stages_box)

            scroll.setWidget(body)
            outer.addWidget(scroll, 1)

        def refresh(self):
            pass

        def add_or_update_stage_override(self):
            try:
                entry = validate_stage_override({
                    "stage_id": int(self.stage_id_spin.value()),
                    "opponent_team_id": int(self.stage_opp_spin.value()),
                    "half_length_ticks": int(self.stage_half_ticks_spin.value()),
                    "tie_policy": self.stage_tie_combo.currentData() or "extra_time_and_penalties",
                    "bgm_track_id": self.stage_bgm_combo.currentData() or "",
                    "enemy_scale_bps": int(self.stage_enemy_scale_spin.value()),
                    "halftime_recovery_percent": int(self.stage_ht_recovery_spin.value()),
                    "xp_multiplier_bps": int(self.stage_xp_mult_spin.value()),
                    "cutscene_id": self.stage_cutscene_edit.text().strip(),
                })
                self.stage_overrides_by_id[entry["stage_id"]] = entry
                self._refresh_stage_table()
                self.validation_status.setText(f"PASS · Saved Stage #{entry['stage_id']} override.")
                return entry
            except ValidationError as error:
                self.validation_status.setText(f"INVALID STAGE · {error}")
                return None

        def remove_selected_stage_override(self):
            item = self.stage_table.currentItem()
            if item is not None:
                sid = item.data(0, Qt.UserRole)
                self.stage_overrides_by_id.pop(sid, None)
            else:
                self.stage_overrides_by_id.pop(int(self.stage_id_spin.value()), None)
            self._refresh_stage_table()

        def _refresh_stage_table(self):
            self.stage_table.clear()
            for sid in sorted(self.stage_overrides_by_id):
                st = self.stage_overrides_by_id[sid]
                extra = " / ".join(x for x in (st["cutscene_id"], st["bgm_track_id"]) if x) or "—"
                row = QTreeWidgetItem(self.stage_table, [
                    str(st["stage_id"]), str(st["opponent_team_id"]), str(st["half_length_ticks"]),
                    st["tie_policy"], str(st["enemy_scale_bps"]), str(st["halftime_recovery_percent"]),
                    str(st["xp_multiplier_bps"]), extra,
                ])
                row.setData(0, Qt.UserRole, sid)

        def stage_overrides(self) -> list[dict[str, Any]] | None:
            if not self.stage_overrides_by_id:
                return None
            return [copy.deepcopy(self.stage_overrides_by_id[k]) for k in sorted(self.stage_overrides_by_id)]

        def _parse_bench_ids(self) -> list[int]:
            raw = self.bench_field.text().strip()
            if not raw:
                return []
            ids = []
            for token in raw.replace(";", ",").split(","):
                part = token.strip()
                if not part:
                    continue
                _require(part.isdecimal(), f"Invalid bench actor ID: {part!r}")
                ids.append(int(part))
            return ids

        def build_lineup_dict(self) -> dict[str, Any]:
            candidate = {
                "team_id": int(self.team_id_spin.value()),
                "team_name": {lang: fld.text().strip() for lang, fld in self.team_names.items()},
                "formation_id": int(self.formation_combo.currentData()),
                "ai_strategy_id": int(self.tactic_combo.currentData()),
                "starting_actor_ids": [int(s.value()) for s in self.starter_spins],
                "bench_actor_ids": self._parse_bench_ids(),
                "captain_actor_id": int(self.captain_spin.value()),
                "ace_actor_id": int(self.ace_spin.value()),
                "primary_rgb": copy.deepcopy(self._primary_rgb),
                "secondary_rgb": copy.deepcopy(self._secondary_rgb),
            }
            return validate_team_lineup(candidate)

        def build_rules_dict(self) -> dict[str, Any]:
            return {
                "preset": self.rules_preset_combo.currentData() or "original",
                "halftime_recovery_percent": int(self.halftime_recovery_spin.value()),
                "enable_extra_time": self.extra_time_check.isChecked(),
                "enable_penalty_shootout": self.penalties_check.isChecked(),
                "carrier_speed_scale_permille": int(self.carrier_speed_spin.value()),
                "defender_speed_scale_permille": int(self.defender_speed_spin.value()),
                "pass_speed_scale_permille": int(self.pass_speed_spin.value()),
            }

        def lineup_config(self) -> dict[str, Any] | None:
            if not self.include_lineup.isChecked():
                return None
            return self.build_lineup_dict()

        def rules_config(self) -> dict[str, Any] | None:
            if not self.include_rules.isChecked():
                return None
            return self.build_rules_dict()

        def validate_current(self):
            try:
                lineup = self.build_lineup_dict()
                rules_bytes = build_classic_rules_json(self.build_rules_dict())
                self.validation_status.setText(
                    f"PASS · Team {lineup['team_id']} (formation {lineup['formation_id']}, "
                    f"tactic {lineup['ai_strategy_id']}, {len(lineup['starting_actor_ids'])} starters + "
                    f"{len(lineup['bench_actor_ids'])} bench, captain #{lineup['captain_actor_id']}, "
                    f"ace #{lineup['ace_actor_id']}; rules.json {len(rules_bytes)}B valid)."
                )
                return True
            except ValidationError as error:
                self.validation_status.setText(f"INVALID · {error}")
                return False

        def apply_extras(self, team_lineup=None, rules_config=None, stage_overrides=None):
            if team_lineup is not None:
                self.include_lineup.setChecked(True)
                self.team_id_spin.setValue(int(team_lineup["team_id"]))
                for lang in LANGUAGES:
                    self.team_names[lang].setText(team_lineup["team_name"].get(lang, ""))
                self.formation_combo.setCurrentIndex(max(0, self.formation_combo.findData(int(team_lineup["formation_id"]))))
                self.tactic_combo.setCurrentIndex(max(0, self.tactic_combo.findData(int(team_lineup["ai_strategy_id"]))))
                for spin, aid in zip(self.starter_spins, team_lineup["starting_actor_ids"]):
                    spin.setValue(int(aid))
                self.bench_field.setText(", ".join(str(x) for x in team_lineup.get("bench_actor_ids", [])))
                if team_lineup.get("captain_actor_id") is not None:
                    self.captain_spin.setValue(int(team_lineup["captain_actor_id"]))
                if team_lineup.get("ace_actor_id") is not None:
                    self.ace_spin.setValue(int(team_lineup["ace_actor_id"]))
                if isinstance(team_lineup.get("primary_rgb"), dict):
                    self._primary_rgb = copy.deepcopy(team_lineup["primary_rgb"])
                if isinstance(team_lineup.get("secondary_rgb"), dict):
                    self._secondary_rgb = copy.deepcopy(team_lineup["secondary_rgb"])
            else:
                self.include_lineup.setChecked(False)

            if rules_config is not None:
                self.include_rules.setChecked(True)
                preset = rules_config.get("preset", "original")
                self.rules_preset_combo.setCurrentIndex(max(0, self.rules_preset_combo.findData(preset)))
                if "halftime_recovery_percent" in rules_config:
                    self.halftime_recovery_spin.setValue(int(rules_config["halftime_recovery_percent"]))
                if "enable_extra_time" in rules_config:
                    self.extra_time_check.setChecked(bool(rules_config["enable_extra_time"]))
                if "enable_penalty_shootout" in rules_config:
                    self.penalties_check.setChecked(bool(rules_config["enable_penalty_shootout"]))
                self.carrier_speed_spin.setValue(int(rules_config.get("carrier_speed_scale_permille", 1000)))
                self.defender_speed_spin.setValue(int(rules_config.get("defender_speed_scale_permille", 1000)))
                self.pass_speed_spin.setValue(int(rules_config.get("pass_speed_scale_permille", 1000)))
            else:
                self.include_rules.setChecked(False)

            self.stage_overrides_by_id.clear()
            for st in (stage_overrides or ()):
                self.stage_overrides_by_id[int(st["stage_id"])] = copy.deepcopy(st)
            self._refresh_stage_table()

        def open_formation_editor(self, *, show: bool = True):
            return self.window.open_formation_editor(show=show)

        def select_character_by_id(self, actor_id: int | str) -> bool:
            found = False
            try:
                target_id = int(str(actor_id).strip())
            except ValueError:
                target_id = None
            if target_id is not None:
                for row in range(self.characters.count()):
                    item = self.characters.item(row)
                    if item and item.data(Qt.UserRole) == target_id:
                        self.characters.setCurrentRow(row)
                        found = True
                        break
            if self.name_bank_widget.select_actor_row(actor_id):
                found = True
            return found

        def open_move_balance_tuner(self, *, show: bool = True):
            return self.window.open_move_balance_tuner(show=show)

    class AudioPackEditorWidget(QWidget):
        """Reusable Sound Assignment & Audio Pack Editor widget for Studio & Rebirth Editor."""

        def __init__(self,
                     *,
                     audio_dir: str | Path | None = None,
                     on_routes_changed=None,
                     preview_hook=None,
                     parent=None):
            super().__init__(parent)
            self._on_routes_changed = on_routes_changed
            self._preview_hook = preview_hook
            self._routes: dict[str, dict[str, Any]] = {}
            self._visible_cues: list[str] = []
            self.last_preview: dict[str, Any] | None = None
            self.last_export_report: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            top_form = QFormLayout()
            self.pack_name_edit = QLineEdit("Classic Studio Audio")
            top_form.addRow("Audio pack name", self.pack_name_edit)

            dir_row = QHBoxLayout()
            self.audio_dir_edit = QLineEdit(str(audio_dir or ""))
            self.browse_dir_button = QPushButton("Browse…")
            self.browse_dir_button.clicked.connect(self.choose_audio_dir)
            self.load_manifest_button = QPushButton("Load Manifest")
            self.load_manifest_button.clicked.connect(lambda: self.load_manifest_dir())
            self.validate_pack_button = QPushButton("Validate Audio Pack")
            self.validate_pack_button.clicked.connect(lambda: self.validate_current_dir())
            dir_row.addWidget(self.audio_dir_edit, 1)
            dir_row.addWidget(self.browse_dir_button)
            dir_row.addWidget(self.load_manifest_button)
            dir_row.addWidget(self.validate_pack_button)
            top_form.addRow("Audio pack folder", dir_row)
            layout.addLayout(top_form)

            filter_row = QHBoxLayout()
            self.filter_kind_combo = QComboBox()
            self.filter_kind_combo.addItem("All Cues", "")
            self.filter_kind_combo.addItem("SFX Only", "sfx")
            self.filter_kind_combo.addItem("BGM Only", "bgm")
            self.filter_kind_combo.addItem("Assigned WAVs", "wav")
            self.filter_kind_combo.currentIndexChanged.connect(lambda *_: self._populate_table())
            self.search_edit = QLineEdit()
            self.search_edit.setPlaceholderText("Filter cues (e.g. typewriter, whistle, kick, bgm)…")
            self.search_edit.textChanged.connect(lambda *_: self._populate_table())
            filter_row.addWidget(QLabel("Filter"))
            filter_row.addWidget(self.filter_kind_combo)
            filter_row.addWidget(self.search_edit, 1)
            layout.addLayout(filter_row)

            self.slots_table = QTableWidget(0, 7)
            self.slots_table.setHorizontalHeaderLabels(
                ["Cue ID", "Type", "Description", "WAV Path / Target", "Duration", "Sample Rate / Ch", "Mode"]
            )
            self.slots_table.setSelectionBehavior(QAbstractItemView.SelectRows)
            self.slots_table.setSelectionMode(QAbstractItemView.SingleSelection)
            self.slots_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
            self.slots_table.setColumnWidth(0, 195)
            self.slots_table.setColumnWidth(1, 55)
            self.slots_table.setColumnWidth(2, 200)
            self.slots_table.setColumnWidth(3, 210)
            self.slots_table.setColumnWidth(4, 90)
            self.slots_table.setColumnWidth(5, 165)
            self.slots_table.setColumnWidth(6, 75)
            self.slots_table.itemSelectionChanged.connect(self._on_selection_changed)
            layout.addWidget(self.slots_table, 1)

            btn_row = QHBoxLayout()
            self.import_wav_button = QPushButton("Import WAV to Slot…")
            self.import_wav_button.clicked.connect(lambda: self.import_wav_to_slot())
            self.preview_button = QPushButton("Preview / Inspect Cue")
            self.preview_button.clicked.connect(lambda: self.preview_selected_slot())
            self.assign_synth_button = QPushButton("Use Synth Preview")
            self.assign_synth_button.clicked.connect(lambda: self.assign_synth_to_slot())
            self.clear_slot_button = QPushButton("Reset to Built-in")
            self.clear_slot_button.clicked.connect(lambda: self.clear_slot())
            self.export_audio_pack_button = QPushButton("Export audio_pack/…")
            self.export_audio_pack_button.clicked.connect(lambda: self.export_audio_pack())
            for btn in (
                self.import_wav_button,
                self.preview_button,
                self.assign_synth_button,
                self.clear_slot_button,
                self.export_audio_pack_button,
            ):
                btn_row.addWidget(btn)
            layout.addLayout(btn_row)

            self.preview_label = QLabel("Select a ClassicAudioCue slot to inspect WAV duration/rate or preview synth audio.")
            self.preview_label.setWordWrap(True)
            self.preview_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.preview_label)

            self.status_label = QLabel("Ready · 0 custom audio slot(s) configured.")
            self.status_label.setWordWrap(True)
            layout.addWidget(self.status_label)

            self._populate_table()
            if audio_dir and Path(audio_dir).exists():
                try:
                    self.load_manifest_dir(audio_dir)
                except ValidationError:
                    pass

        def _emit_routes_changed(self):
            if callable(self._on_routes_changed):
                self._on_routes_changed(self.exportable_routes())

        def exportable_routes(self) -> dict[str, dict[str, Any]]:
            out: dict[str, dict[str, Any]] = {}
            for cue_id, spec in sorted(self._routes.items()):
                mode = spec.get("mode", "builtin")
                if mode == "wav":
                    entry: dict[str, Any] = {
                        "mode": "wav",
                        "wav_path": spec.get("wav_path") or f"{cue_id}.wav",
                    }
                    if "wav_bytes" in spec:
                        entry["wav_bytes"] = bytes(spec["wav_bytes"])
                    for opt in ("gain_db", "loop_start_sample", "loop_end_sample"):
                        if opt in spec:
                            entry[opt] = spec[opt]
                    out[cue_id] = entry
                elif mode == "synth":
                    out[cue_id] = {"mode": "synth", "preset": spec.get("preset") or cue_id}
            return out

        def _selected_cue_id(self) -> str:
            row = self.slots_table.currentRow()
            if 0 <= row < len(self._visible_cues):
                return self._visible_cues[row]
            if self._visible_cues:
                return self._visible_cues[0]
            return CLASSIC_AUDIO_PACK_SLOTS[0]["cue_id"]

        def select_cue(self, cue_id: str) -> int:
            canonical = resolve_classic_audio_cue_id(cue_id)
            if canonical not in self._visible_cues:
                self.filter_kind_combo.setCurrentIndex(0)
                self.search_edit.setText("")
                self._populate_table()
            idx = self._visible_cues.index(canonical)
            self.slots_table.selectRow(idx)
            self.slots_table.setCurrentCell(idx, 0)
            return idx

        def choose_audio_dir(self):
            chosen = QFileDialog.getExistingDirectory(self, "Choose Audio Pack or Classic Mod Pack folder")
            if chosen:
                self.audio_dir_edit.setText(chosen)
                manifest_target = Path(chosen)
                if (manifest_target / "audio_manifest.json").is_file() or (manifest_target / "audio_pack" / "audio_manifest.json").is_file():
                    self.load_manifest_dir(chosen)
            return chosen or None

        def _populate_table(self):
            kind_filter = self.filter_kind_combo.currentData() or ""
            query = self.search_edit.text().strip().casefold()
            prev_cue = self._visible_cues[self.slots_table.currentRow()] if 0 <= self.slots_table.currentRow() < len(self._visible_cues) else None
            self._visible_cues = []
            self.slots_table.setRowCount(0)

            for slot in CLASSIC_AUDIO_PACK_SLOTS:
                cue_id = slot["cue_id"]
                kind = slot["kind"]
                label = slot["label"]
                spec = self._routes.get(cue_id, {})
                mode = spec.get("mode", "builtin")
                if kind_filter == "wav" and mode != "wav":
                    continue
                if kind_filter in ("sfx", "bgm") and kind != kind_filter:
                    continue
                if query and query not in cue_id.casefold() and query not in label.casefold():
                    continue

                ridx = self.slots_table.rowCount()
                self.slots_table.insertRow(ridx)
                self._visible_cues.append(cue_id)

                target_text = ""
                dur_text = "—"
                rate_text = "built-in APU/mixer"
                if mode == "wav":
                    target_text = str(spec.get("wav_path", f"{cue_id}.wav"))
                    meta = spec.get("metadata") or {}
                    if meta:
                        dur_text = f"{meta['duration_seconds']:.3f} s"
                        rate_text = f"{meta['sample_rate']} Hz · {meta['channels']}ch PCM{meta['bits_per_sample']}"
                elif mode == "synth":
                    target_text = str(spec.get("preset", cue_id))
                    rate_text = "deterministic synth"

                values = (cue_id, kind.upper(), label, target_text, dur_text, rate_text, mode)
                for cidx, text in enumerate(values):
                    item = QTableWidgetItem(text)
                    if cidx == 0:
                        item.setData(Qt.UserRole, cue_id)
                    self.slots_table.setItem(ridx, cidx, item)

            if prev_cue and prev_cue in self._visible_cues:
                self.slots_table.selectRow(self._visible_cues.index(prev_cue))
            elif self._visible_cues:
                self.slots_table.selectRow(0)
            self._update_status_summary()

        def _update_status_summary(self, custom_message: str | None = None):
            if custom_message is not None:
                self.status_label.setText(custom_message)
                return
            wav_count = sum(1 for s in self._routes.values() if s.get("mode") == "wav")
            synth_count = sum(1 for s in self._routes.values() if s.get("mode") == "synth")
            self.status_label.setText(
                f"Ready · {wav_count} WAV slot(s), {synth_count} synth slot(s) configured "
                f"({len(CLASSIC_AUDIO_PACK_SLOTS)} total cues)."
            )

        def _on_selection_changed(self):
            row = self.slots_table.currentRow()
            if not (0 <= row < len(self._visible_cues)):
                return
            cue_id = self._visible_cues[row]
            spec = self._routes.get(cue_id)
            if spec and spec.get("mode") == "wav":
                meta = spec.get("metadata")
                if meta:
                    self.preview_label.setText(
                        f"Selected [WAV] {cue_id} -> {spec.get('wav_path')} · "
                        f"{meta['duration_seconds']:.3f} s · {meta['sample_rate']} Hz · "
                        f"{meta['channels']}ch PCM{meta['bits_per_sample']}"
                    )
                else:
                    self.preview_label.setText(f"Selected [WAV] {cue_id} -> {spec.get('wav_path')}")
            elif spec and spec.get("mode") == "synth":
                self.preview_label.setText(f"Selected [SYNTH] {cue_id} -> preset {spec.get('preset', cue_id)}")
            else:
                self.preview_label.setText(f"Selected [BUILTIN] {cue_id} (click Preview / Inspect Cue or Import WAV to Slot…)")

        def apply_routes(self, audio_routes: dict[str, Any] | None = None, *, synth_audio_cues=None):
            self._routes.clear()
            if audio_routes:
                norm = normalize_audio_cue_routes(audio_routes)
                for cue_id, spec in norm.items():
                    entry = dict(spec)
                    if spec["mode"] == "wav" and "wav_bytes" in spec:
                        entry["metadata"] = inspect_wav_metadata(spec["wav_bytes"])
                    elif spec["mode"] == "wav" and spec.get("wav_path"):
                        p = Path(spec["wav_path"])
                        if not p.is_absolute() and self.audio_dir_edit.text().strip():
                            cand = Path(self.audio_dir_edit.text().strip()) / p
                            if cand.is_file():
                                p = cand
                        if p.is_file():
                            payload = p.read_bytes()
                            entry["wav_bytes"] = payload
                            entry["metadata"] = inspect_wav_metadata(payload)
                    self._routes[cue_id] = entry
            elif synth_audio_cues:
                for cue_name in synth_audio_cues:
                    cue_id = resolve_classic_audio_cue_id(cue_name)
                    self._routes[cue_id] = {"mode": "synth", "preset": cue_id}
            self._populate_table()

        def load_manifest_dir(self, path: str | Path | None = None) -> dict[str, Any] | None:
            target = str(path if path is not None and not isinstance(path, bool) else self.audio_dir_edit.text()).strip()
            if not target:
                chosen = QFileDialog.getExistingDirectory(self, "Choose folder containing audio_manifest.json")
                if not chosen:
                    return None
                target = chosen
            report = validate_audio_pack_files(target)
            if not report["valid"]:
                detail = "; ".join(f"{e['path']}: {e['message']}" for e in report["errors"])
                self._update_status_summary(f"ERROR · Audio pack validation failed: {detail}")
                raise ValidationError(f"Audio pack validation failed: {detail}")

            self.audio_dir_edit.setText(report["audio_dir"])
            self.pack_name_edit.setText(report["pack_name"])
            self._routes.clear()
            for cue_id, track in report["tracks"].items():
                wav_bytes = Path(track["wav_file"]).read_bytes()
                self._routes[cue_id] = {
                    "mode": "wav",
                    "wav_path": track["path"],
                    "wav_bytes": wav_bytes,
                    "metadata": {
                        "channels": track["channels"],
                        "sample_width": track["sample_width"],
                        "bits_per_sample": track["bits_per_sample"],
                        "sample_rate": track["sample_rate"],
                        "frame_count": track["frame_count"],
                        "duration_seconds": track["duration_seconds"],
                        "comptype": track["comptype"],
                        "byte_size": track["byte_size"],
                        "valid": True,
                    },
                }
                for opt in ("gain_db", "loop_start_sample", "loop_end_sample"):
                    if opt in track:
                        self._routes[cue_id][opt] = track[opt]
            self._populate_table()
            self._emit_routes_changed()
            self._update_status_summary(
                f"PASS · Loaded '{report['pack_name']}' ({report['track_count']} verified WAV track(s))."
            )
            return report

        def validate_current_dir(self, path: str | Path | None = None) -> dict[str, Any]:
            target = str(path if path is not None and not isinstance(path, bool) else self.audio_dir_edit.text()).strip()
            _require(bool(target), "Specify an audio_pack folder to validate")
            report = validate_audio_pack_files(target)
            if report["valid"]:
                self._update_status_summary(
                    f"PASS · Verified audio_manifest.json + {report['track_count']} PCM WAV track(s) in {report['audio_dir']}."
                )
            else:
                detail = "; ".join(f"{e['path']}: {e['message']}" for e in report["errors"])
                self._update_status_summary(f"INVALID · {detail}")
            return report

        def import_wav_to_slot(self,
                               wav_path: str | Path | None = None,
                               cue_id: str | None = None,
                               *,
                               target_rel_path: str | None = None,
                               persist_to_dir: bool = False) -> dict[str, Any] | None:
            cue = resolve_classic_audio_cue_id(cue_id or self._selected_cue_id())
            self.select_cue(cue)
            interactive = wav_path is None or isinstance(wav_path, bool)
            if interactive:
                chosen, _ = QFileDialog.getOpenFileName(
                    self, f"Import PCM .wav for {cue}", "", "WAV Audio (*.wav)"
                )
                if not chosen:
                    return None
                src = chosen
            else:
                src = str(wav_path)

            try:
                src_path = Path(src)
                _reject_links(src_path)
                _require(src_path.is_file(), f"WAV file does not exist: {src_path}")
                payload = src_path.read_bytes()
                meta = inspect_wav_metadata(payload)
                rel_path = (target_rel_path if target_rel_path is not None else f"{cue}.wav").strip()
                validate_asset_path(rel_path, ascii_only=False, max_bytes=260)
                _require(rel_path.lower().endswith(".wav"), f"Target path must end with .wav: {rel_path}")
            except ValidationError as exc:
                self._update_status_summary(f"ERROR · {exc}")
                if interactive:
                    QMessageBox.warning(self, "Invalid WAV asset", str(exc))
                    return None
                raise

            if persist_to_dir and self.audio_dir_edit.text().strip():
                res = assign_audio_event_wav(
                    self.audio_dir_edit.text().strip(),
                    cue,
                    payload,
                    target_rel_path=rel_path,
                    pack_name=self.pack_name_edit.text().strip() or None,
                    create_backup=True,
                )
                rel_path = res["path"]

            self._routes[cue] = {
                "mode": "wav",
                "wav_path": rel_path,
                "wav_bytes": payload,
                "metadata": meta,
            }
            self._populate_table()
            self.select_cue(cue)
            self._on_selection_changed()
            self._emit_routes_changed()
            self._update_status_summary(
                f"Imported WAV for {cue} ({rel_path} · {meta['duration_seconds']:.3f} s @ {meta['sample_rate']} Hz)."
            )
            return {
                "cue_id": cue,
                "wav_path": rel_path,
                "metadata": meta,
            }

        def assign_synth_to_slot(self, cue_id: str | None = None):
            cue = resolve_classic_audio_cue_id(cue_id or self._selected_cue_id())
            self._routes[cue] = {"mode": "synth", "preset": cue}
            self._populate_table()
            self.select_cue(cue)
            self._on_selection_changed()
            self._emit_routes_changed()
            return cue

        def clear_slot(self, cue_id: str | None = None):
            cue = resolve_classic_audio_cue_id(cue_id or self._selected_cue_id())
            self._routes.pop(cue, None)
            self._populate_table()
            self.select_cue(cue)
            self._on_selection_changed()
            self._emit_routes_changed()
            return cue

        def preview_selected_slot(self, cue_id: str | None = None) -> dict[str, Any]:
            cue = resolve_classic_audio_cue_id(cue_id or self._selected_cue_id())
            spec = self._routes.get(cue, {})
            if spec.get("mode") == "wav" and "wav_bytes" in spec:
                payload = bytes(spec["wav_bytes"])
                meta = inspect_wav_metadata(payload)
                source_kind = "wav"
                metrics = None
            else:
                payload, metrics = synthesize_classic_cue_wav(cue)
                meta = inspect_wav_metadata(payload)
                source_kind = "synth" if spec.get("mode") == "synth" else "builtin_synth_preview"

            info = {
                "cue_id": cue,
                "source": source_kind,
                "metadata": meta,
                "metrics": metrics,
                "wav_bytes": len(payload),
            }
            if callable(self._preview_hook):
                self._preview_hook(cue, payload, info)
            self.last_preview = info
            self.preview_label.setText(
                f"PREVIEW [{source_kind.upper()}] {cue} · {meta['duration_seconds']:.3f} s · "
                f"{meta['sample_rate']} Hz · {meta['channels']}ch PCM{meta['bits_per_sample']} · {len(payload)} B"
            )
            return info

        def export_audio_pack(self, dest_dir: str | Path | None = None, *, create_backup: bool = True) -> dict[str, Any] | None:
            target = (
                str(dest_dir).strip()
                if dest_dir is not None and not isinstance(dest_dir, bool)
                else self.audio_dir_edit.text().strip()
            )
            if not target:
                chosen = QFileDialog.getExistingDirectory(self, "Choose output folder for audio_pack/")
                if not chosen:
                    return None
                target = chosen

            audio_dir, manifest_path = _resolve_audio_manifest_target(target, for_write=True)
            audio_dir_abs = audio_dir.absolute()
            _reject_links(audio_dir_abs)
            audio_dir_abs.mkdir(parents=True, exist_ok=True)

            pack_name = self.pack_name_edit.text().strip() or "Classic Studio Audio"
            overrides: dict[str, dict[str, Any]] = {}
            written_wavs: list[str] = []

            for cue_id, spec in sorted(self._routes.items()):
                mode = spec.get("mode", "builtin")
                if mode == "builtin":
                    continue
                if mode == "synth":
                    payload, _ = synthesize_classic_cue_wav(spec.get("preset", cue_id))
                    rel_path = f"{cue_id}.wav"
                else:
                    payload = spec.get("wav_bytes")
                    if payload is None and spec.get("wav_path"):
                        src_candidate = Path(spec["wav_path"])
                        if not src_candidate.is_absolute():
                            src_candidate = audio_dir_abs / src_candidate
                        payload = src_candidate.read_bytes()
                    _require(payload is not None, f"Missing WAV payload for cue {cue_id}")
                    rel_path = str(spec.get("wav_path") or f"{cue_id}.wav").strip()
                inspect_wav_metadata(payload)
                validate_asset_path(rel_path, ascii_only=False, max_bytes=260)
                _require(rel_path.lower().endswith(".wav"), f"Audio file must be .wav: {rel_path}")
                dest_wav = audio_dir_abs.joinpath(*rel_path.split("/"))
                dest_wav.parent.mkdir(parents=True, exist_ok=True)
                _reject_links(dest_wav)
                _require(dest_wav.resolve().is_relative_to(audio_dir_abs.resolve()),
                         f"Destination WAV path escapes audio directory: {rel_path}")
                tmp_wav = dest_wav.parent / f".{dest_wav.name}.tmp.{os.getpid()}"
                _reject_links(tmp_wav)
                try:
                    tmp_wav.write_bytes(bytes(payload))
                    tmp_wav.replace(dest_wav)
                finally:
                    if tmp_wav.exists():
                        tmp_wav.unlink(missing_ok=True)
                written_wavs.append(rel_path)
                ov: dict[str, Any] = {"path": rel_path}
                for opt in ("gain_db", "loop_start_sample", "loop_end_sample"):
                    if opt in spec:
                        ov[opt] = spec[opt]
                overrides[cue_id] = ov

            manifest_obj = {
                "format_version": 1,
                "pack_name": pack_name,
                "track_overrides": overrides,
            }
            save_res = save_audio_manifest(manifest_path, manifest_obj, create_backup=create_backup)
            validation = validate_audio_pack_files(audio_dir_abs)
            _require(
                validation["valid"],
                "Exported audio pack failed validation: "
                + "; ".join(f"{e['path']}: {e['message']}" for e in validation["errors"]),
            )
            self.audio_dir_edit.setText(str(audio_dir_abs))
            report = {
                "ok": True,
                "audio_dir": str(audio_dir_abs),
                "manifest_path": save_res["manifest_path"],
                "backup_path": save_res["backup_path"],
                "written_wavs": written_wavs,
                "track_count": validation["track_count"],
                "validation": validation,
            }
            self.last_export_report = report
            self._emit_routes_changed()
            self._update_status_summary(
                f"PASS · Exported audio_manifest.json + {validation['track_count']} WAV track(s) to {audio_dir_abs}."
            )
            return report

    class AudioPackTab(Page):
        """Dedicated Classic Creator Studio tab for Audio Pack editing & SFX/BGM WAV routing."""

        def __init__(self, window):
            super().__init__(window)
            layout = QVBoxLayout(self)
            default_audio = window.asset_root / "audio_pack" if (window.asset_root / "audio_pack").is_dir() else None
            self.editor_widget = AudioPackEditorWidget(
                audio_dir=None,
                on_routes_changed=self._sync_to_exporter,
                parent=self,
            )
            if default_audio is not None:
                self.editor_widget.audio_dir_edit.setText(str(default_audio))
            layout.addWidget(self.editor_widget)

        def _sync_to_exporter(self, routes: dict[str, dict[str, Any]]):
            exporter = getattr(self.window, "exporter_tab", None)
            if exporter is None:
                return
            exporter.reset_audio_routes()
            for cue_id, spec in sorted(routes.items()):
                if spec.get("mode") == "wav":
                    exporter.set_audio_cue_route(
                        cue_id,
                        "wav",
                        spec.get("wav_path", f"{cue_id}.wav"),
                        wav_bytes=spec.get("wav_bytes"),
                    )
                elif spec.get("mode") == "synth":
                    exporter.set_audio_cue_route(cue_id, "synth", spec.get("preset", cue_id))

        def apply_routes(self, audio_routes=None, *, synth_audio_cues=None):
            self.editor_widget.apply_routes(audio_routes, synth_audio_cues=synth_audio_cues)

        def refresh(self):
            self.editor_widget._update_status_summary()

    class StoryFlowchartWidget(QWidget):
        """Interactive Story Branch & Choice Graph inspector with color-coded flowchart & jump-to-edit."""

        nodeSelected = Signal(str)

        def __init__(self, story_source=None, *, on_jump_to_scene=None, parent=None):
            super().__init__(parent)
            self._on_jump_to_scene = on_jump_to_scene
            self._source = story_source
            self.analysis: dict[str, Any] | None = None
            self._node_items: dict[str, QTreeWidgetItem] = {}
            self._graph_rects: dict[str, Any] = {}
            self.selected_node_id: str | None = None

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            self.summary_label = QLabel("Story Flowchart")
            self.summary_label.setWordWrap(True)
            self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            top.addWidget(self.summary_label, 1)
            self.open_json_button = QPushButton("Open story_pack.json…")
            self.open_json_button.clicked.connect(lambda: self.choose_story_file())
            self.refresh_button = QPushButton("Refresh Graph")
            self.refresh_button.clicked.connect(lambda: self.reload())
            top.addWidget(self.open_json_button)
            top.addWidget(self.refresh_button)
            layout.addLayout(top)

            splitter = QSplitter()
            self.node_tree = QTreeWidget()
            self.node_tree.setHeaderLabels(["Scene / Node ID", "Status", "Branches", "Preview"])
            self.node_tree.setColumnWidth(0, 175)
            self.node_tree.setColumnWidth(1, 90)
            self.node_tree.setColumnWidth(2, 180)
            self.node_tree.itemClicked.connect(self._on_tree_item_clicked)
            self.node_tree.itemActivated.connect(self._on_tree_item_clicked)
            splitter.addWidget(self.node_tree)

            right = QWidget()
            right_layout = QVBoxLayout(right)
            self.graph_scene = QGraphicsScene(self)
            self.graph_view = QGraphicsView(self.graph_scene)
            self.graph_view.setMinimumHeight(210)
            right_layout.addWidget(self.graph_view, 1)

            self.ascii_preview = QPlainTextEdit()
            self.ascii_preview.setReadOnly(True)
            self.ascii_preview.setMaximumHeight(170)
            right_layout.addWidget(self.ascii_preview)
            splitter.addWidget(right)
            splitter.setSizes([470, 490])
            layout.addWidget(splitter, 1)

            self.detail_label = QLabel("Click a scene node to inspect branches or jump directly to Scene Builder.")
            self.detail_label.setWordWrap(True)
            self.detail_label.setStyleSheet("padding: 5px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.detail_label)

            if story_source is not None:
                self.load_source(story_source)

        def choose_story_file(self):
            chosen, _ = QFileDialog.getOpenFileName(self, "Open story_pack.json", "", "JSON (*.json)")
            if chosen:
                self.load_source(Path(chosen))
            return chosen or None

        def reload(self):
            if self._source is not None:
                self.load_source(self._source)

        def _status_colors(self, status: str) -> tuple[str, str]:
            if status in ("broken", "trap"):
                return "#6b2329", "#ffd8dc"
            if status in ("orphan", "warning"):
                return "#664917", "#ffe8b3"
            return "#1d4f3d", "#d4f7e8"

        def load_source(self, story_source) -> dict[str, Any]:
            self._source = story_source
            report = analyze_story_branch_graph(story_source)
            self.analysis = report
            self._node_items.clear()
            self._graph_rects.clear()
            self.node_tree.clear()
            self.graph_scene.clear()

            if report["errors"] > 0:
                self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #a94442; background: #36171a; color: #ffd8dc;")
            elif report["warnings"] > 0:
                self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #8a6d3b; background: #332712; color: #ffe8b3;")
            else:
                self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #2e7d5b; background: #102a20; color: #d4f7e8;")
            self.summary_label.setText(report["summary"])

            for node in report["nodes"]:
                branch_parts = []
                for edge in node["edges"]:
                    if edge["edge_kind"] == "terminal":
                        branch_parts.append(f"{edge['choice_id']}->END")
                    elif edge["edge_kind"] == "marker":
                        branch_parts.append(f"{edge['choice_id']}->#{edge['marker_id']}")
                    elif edge["edge_kind"] == "broken":
                        branch_parts.append(f"{edge['choice_id']}->!{edge['to_scene']}!")
                    else:
                        branch_parts.append(f"{edge['choice_id']}->{edge['to_scene']}")
                branches_text = ", ".join(branch_parts) if branch_parts else "(terminal)"
                preview_text = node["speaker_preview"] or node["body_preview"] or f"{node['line_count']} line(s)"
                item = QTreeWidgetItem(
                    self.node_tree,
                    [node["id"], node["status"].upper(), branches_text, preview_text],
                )
                item.setData(0, Qt.UserRole, node["id"])
                bg_hex, fg_hex = self._status_colors(node["status"])
                for col in range(4):
                    item.setBackground(col, QColor(bg_hex))
                    item.setForeground(col, QColor(fg_hex))
                self._node_items[node["id"]] = item

            # Visual BFS-depth node card & edge layout on QGraphicsScene
            depth_buckets: dict[int, list[dict[str, Any]]] = {}
            orphan_idx = 0
            max_depth = 0
            for n in report["nodes"]:
                d = n["depth"] if n["depth"] is not None else -1
                if d >= 0:
                    max_depth = max(max_depth, d)
                depth_buckets.setdefault(d, []).append(n)
            coords: dict[str, tuple[float, float]] = {}
            for d, bucket in sorted(depth_buckets.items()):
                col_x = float((max_depth + 1) * 210 if d < 0 else d * 210)
                for r_idx, n in enumerate(bucket):
                    row_y = float(r_idx * 82)
                    coords[n["id"]] = (col_x, row_y)

            box_w, box_h = 165.0, 54.0
            for edge in report["edges"]:
                if edge["edge_kind"] == "scene" and edge["from_scene"] in coords and edge["to_scene"] in coords:
                    x1, y1 = coords[edge["from_scene"]]
                    x2, y2 = coords[edge["to_scene"]]
                    self.graph_scene.addLine(
                        x1 + box_w, y1 + box_h / 2.0, x2, y2 + box_h / 2.0, QPen(QColor("#65d3b6"), 2)
                    )
                elif edge["edge_kind"] == "broken" and edge["from_scene"] in coords:
                    x1, y1 = coords[edge["from_scene"]]
                    self.graph_scene.addLine(
                        x1 + box_w, y1 + box_h / 2.0, x1 + box_w + 35.0, y1 + box_h / 2.0, QPen(QColor("#ff6b6b"), 2)
                    )

            for n in report["nodes"]:
                x, y = coords[n["id"]]
                bg_hex, fg_hex = self._status_colors(n["status"])
                rect = self.graph_scene.addRect(
                    x, y, box_w, box_h,
                    QPen(QColor(fg_hex), 1.5),
                    QColor(bg_hex),
                )
                self._graph_rects[n["id"]] = rect
                lbl = self.graph_scene.addText(f"{n['id']}\n[{n['status'].upper()}]")
                lbl.setDefaultTextColor(QColor(fg_hex))
                lbl.setPos(x + 6.0, y + 6.0)

            findings_text = "\n".join(
                f"[{f['severity'].upper()}] {f['code']}: {f['message']}" for f in report["findings"]
            )
            full_text = report["ascii_flowchart"] + (f"\n\nFindings:\n{findings_text}" if findings_text else "")
            self.ascii_preview.setPlainText(full_text)
            return report

        def _on_tree_item_clicked(self, item, _column=0):
            scene_id = item.data(0, Qt.UserRole)
            if scene_id:
                self.select_node(str(scene_id))

        def select_node(self, scene_id: str) -> bool:
            item = self._node_items.get(scene_id)
            if item is None:
                return False
            self.node_tree.setCurrentItem(item)
            self.selected_node_id = scene_id
            node = next((n for n in (self.analysis or {}).get("nodes", []) if n["id"] == scene_id), None)
            if node is not None:
                self.detail_label.setText(
                    f"Selected '{scene_id}' [{node['status'].upper()}] · {node['line_count']} line(s), "
                    f"{node['choice_count']} branch(es) · {node['body_preview'] or '(no dialogue)'}"
                )
            self.nodeSelected.emit(scene_id)
            if callable(self._on_jump_to_scene):
                self._on_jump_to_scene(scene_id)
            return True

    class StoryFlowchartDialog(QDialog):
        """Standalone dialog wrapping StoryFlowchartWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self, story_source=None, *, on_jump_to_scene=None, parent=None):
            super().__init__(parent)
            self.setWindowTitle("Story Branch Validator & Interactive Flowchart")
            self.resize(980, 620)
            layout = QVBoxLayout(self)
            self.flowchart_widget = StoryFlowchartWidget(
                story_source,
                on_jump_to_scene=on_jump_to_scene,
                parent=self,
            )
            layout.addWidget(self.flowchart_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

        def load_source(self, story_source):
            return self.flowchart_widget.load_source(story_source)

        def select_node(self, scene_id: str) -> bool:
            return self.flowchart_widget.select_node(scene_id)

    class PitchCanvas(QWidget):
        """2D soccer pitch canvas displaying 11 clickable formation slots (supports RTL horizontal flip)."""

        def __init__(self, on_slot_clicked, parent=None):
            super().__init__(parent)
            self._on_slot_clicked = on_slot_clicked
            self.formation_id = 0
            self.starters = list(DEFAULT_STARTER_ACTOR_IDS)
            self.pending_starter: int | None = None
            self.rtl_flip = False
            self.actor_names: dict[int, str] = {}
            self.setMinimumSize(460, 290)

            self.slot_buttons: list[QPushButton] = []
            for idx in range(11):
                btn = QPushButton(self)
                btn.setFixedSize(76, 36)
                btn.clicked.connect(lambda _checked=False, s=idx: self._on_slot_clicked("starter", s))
                self.slot_buttons.append(btn)
            self._refresh_buttons()

        def set_state(self, *, formation_id: int, starters: list[int], pending_starter: int | None, rtl_flip: bool, actor_names: dict[int, str]):
            self.formation_id = formation_id
            self.starters = list(starters)
            self.pending_starter = pending_starter
            self.rtl_flip = bool(rtl_flip)
            self.actor_names = dict(actor_names)
            self._refresh_buttons()

        def _refresh_buttons(self):
            tmpl = resolve_formation_template(self.formation_id)
            w = max(self.width(), 460)
            h = max(self.height(), 290)
            role_colors = {
                "GK": ("#7a5a14", "#fff1c2", "#f5c542"),
                "DF": ("#1b4978", "#d6ecff", "#5aa9ff"),
                "MF": ("#165c52", "#d4fff5", "#56d6be"),
                "FW": ("#732929", "#ffe0e0", "#ff7a7a"),
            }
            for idx, slot in enumerate(tmpl["slots"]):
                btn = self.slot_buttons[idx]
                aid = self.starters[idx] if idx < len(self.starters) else idx + 1
                name = self.actor_names.get(aid, f"#{aid}")
                btn.setText(f"{slot['label']}\n#{aid}")
                btn.setToolTip(f"Slot {idx + 1} ({slot['role']} / {slot['label']}): #{aid} {name}")
                bg, fg, border = role_colors.get(slot["role"], ("#294758", "#e5edf3", "#65d3b6"))
                if self.pending_starter == idx:
                    border = "#ffe066"
                    btn.setStyleSheet(
                        f"QPushButton {{ background: {bg}; color: {fg}; border: 3px solid {border}; border-radius: 6px; font-weight: bold; font-size: 11px; }}"
                    )
                else:
                    btn.setStyleSheet(
                        f"QPushButton {{ background: {bg}; color: {fg}; border: 1px solid {border}; border-radius: 6px; font-size: 11px; }}"
                    )
                norm_x = (1.0 - slot["x"]) if self.rtl_flip else slot["x"]
                px = max(8, min(w - btn.width() - 8, round(norm_x * w - btn.width() / 2)))
                py = max(8, min(h - btn.height() - 8, round(slot["y"] * h - btn.height() / 2)))
                btn.move(px, py)
            self.update()

        def resizeEvent(self, event):
            super().resizeEvent(event)
            self._refresh_buttons()

        def paintEvent(self, event):
            super().paintEvent(event)
            p = QPainter(self)
            p.setRenderHint(QPainter.Antialiasing)
            w, h = self.width(), self.height()
            p.fillRect(0, 0, w, h, QColor("#195736"))
            stripe_w = max(24, w // 10)
            for s in range(0, w, stripe_w * 2):
                p.fillRect(s, 0, stripe_w, h, QColor("#1e633e"))

            pen = QPen(QColor("#d9f2e4"), 2)
            p.setPen(pen)
            pad = 10
            pw = max(20, w - pad * 2)
            ph = max(20, h - pad * 2)
            p.drawRect(pad, pad, pw, ph)
            p.drawLine(w // 2, pad, w // 2, pad + ph)
            cr = max(18, min(pw, ph) // 6)
            p.drawEllipse(w // 2 - cr, h // 2 - cr, cr * 2, cr * 2)

            box_w = max(36, pw // 7)
            box_h = max(60, ph // 2)
            p.drawRect(pad, h // 2 - box_h // 2, box_w, box_h)
            p.drawRect(pad + pw - box_w, h // 2 - box_h // 2, box_w, box_h)
            p.end()

    class FormationPitchWidget(QWidget):
        """Interactive Starting-XI pitch formation visualizer & two-click slot swap editor."""

        lineupChanged = Signal(dict)

        def __init__(self,
                     lineup: dict[str, Any] | None = None,
                     *,
                     project: StudioProject | None = None,
                     default_roster_path: str | Path | None = None,
                     on_lineup_changed=None,
                     parent=None):
            super().__init__(parent)
            self._on_lineup_changed = on_lineup_changed
            self._project = project
            self.lineup = validate_team_lineup(lineup or default_team_lineup())
            self.pending_slot: tuple[str, int] | None = None
            self.last_save_report: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            top.addWidget(QLabel("Formation"))
            self.formation_combo = QComboBox()
            for fid, fname in CLASSIC_FORMATIONS:
                self.formation_combo.addItem(f"{fid}: {fname}", fid)
            self.formation_combo.currentIndexChanged.connect(self._on_formation_changed)
            top.addWidget(self.formation_combo)

            self.rtl_flip_check = QCheckBox("RTL Pitch Flip")
            self.rtl_flip_check.toggled.connect(lambda *_: self._refresh_view())
            top.addWidget(self.rtl_flip_check)

            self.clear_selection_button = QPushButton("Clear Selection")
            self.clear_selection_button.clicked.connect(self.clear_selection)
            top.addWidget(self.clear_selection_button)
            top.addStretch()
            layout.addLayout(top)

            body = QHBoxLayout()
            self.pitch_canvas = PitchCanvas(self.click_slot, parent=self)
            body.addWidget(self.pitch_canvas, 3)

            bench_col = QVBoxLayout()
            bench_col.addWidget(QLabel("Bench Substitutes (click to swap)"))
            self.bench_list = QListWidget()
            self.bench_list.itemClicked.connect(self._on_bench_item_clicked)
            bench_col.addWidget(self.bench_list, 1)
            body.addLayout(bench_col, 1)
            layout.addLayout(body, 1)

            self.selection_label = QLabel("Click any two starter/bench slots to swap players.")
            self.selection_label.setWordWrap(True)
            self.selection_label.setStyleSheet("padding: 5px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.selection_label)

            save_row = QHBoxLayout()
            self.roster_path_edit = QLineEdit(str(default_roster_path or ""))
            self.roster_path_edit.setPlaceholderText("Path to roster_override.json or mod pack folder…")
            self.browse_roster_button = QPushButton("Browse…")
            self.browse_roster_button.clicked.connect(self.choose_roster_target)
            self.save_roster_button = QPushButton("Save roster_override.json…")
            self.save_roster_button.clicked.connect(lambda: self.save_roster_override())
            save_row.addWidget(self.roster_path_edit, 1)
            save_row.addWidget(self.browse_roster_button)
            save_row.addWidget(self.save_roster_button)
            layout.addLayout(save_row)

            self.status_label = QLabel("Ready · 11 unique starters (Slot #1 = GK).")
            self.status_label.setWordWrap(True)
            layout.addWidget(self.status_label)

            self.set_lineup(self.lineup, project=project, emit=False)

        def _actor_name_map(self) -> dict[int, str]:
            names = {
                int(r["actor_id"]): str(r.get("en") or r.get("ar") or f"#{r['actor_id']}")
                for r in CLASSIC_DEFAULT_DUB_ACTORS
            }
            if self._project is not None:
                for ch in self._project.characters.to_dict().get("characters", []):
                    cid = int(ch.get("id", 0))
                    nm = ch.get("names", {})
                    label = str(nm.get("en") or nm.get("ar") or nm.get("ja") or "").strip()
                    if cid > 0 and label:
                        names[cid] = label
            return names

        def _emit_changed(self):
            payload = copy.deepcopy(self.lineup)
            self.lineupChanged.emit(payload)
            if callable(self._on_lineup_changed):
                self._on_lineup_changed(payload)

        def set_lineup(self, lineup: dict[str, Any], *, project: StudioProject | None = None, emit: bool = False):
            if project is not None:
                self._project = project
            self.lineup = validate_team_lineup(lineup)
            self.pending_slot = None
            self.formation_combo.blockSignals(True)
            fidx = self.formation_combo.findData(int(self.lineup["formation_id"]))
            self.formation_combo.setCurrentIndex(max(0, fidx))
            self.formation_combo.blockSignals(False)
            self._refresh_view()
            if emit:
                self._emit_changed()

        def _on_formation_changed(self):
            fid = int(self.formation_combo.currentData() or 0)
            updated = copy.deepcopy(self.lineup)
            updated["formation_id"] = fid
            self.lineup = validate_team_lineup(updated)
            self._refresh_view()
            self._emit_changed()

        def _refresh_view(self):
            names = self._actor_name_map()
            pending_starter = self.pending_slot[1] if (self.pending_slot and self.pending_slot[0] == "starter") else None
            self.pitch_canvas.set_state(
                formation_id=int(self.lineup["formation_id"]),
                starters=list(self.lineup["starting_actor_ids"]),
                pending_starter=pending_starter,
                rtl_flip=self.rtl_flip_check.isChecked(),
                actor_names=names,
            )
            self.bench_list.clear()
            pending_bench = self.pending_slot[1] if (self.pending_slot and self.pending_slot[0] == "bench") else None
            for bidx, aid in enumerate(self.lineup.get("bench_actor_ids", [])):
                marker = " [SELECTED]" if pending_bench == bidx else ""
                item = QListWidgetItem(f"Bench #{bidx + 1}: #{aid} {names.get(aid, '')}{marker}")
                item.setData(Qt.UserRole, bidx)
                self.bench_list.addItem(item)
            tmpl = resolve_formation_template(int(self.lineup["formation_id"]))
            self.status_label.setText(
                f"Formation {tmpl['code']} · GK #{self.lineup['starting_actor_ids'][0]} · "
                f"{len(self.lineup['starting_actor_ids'])} unique starters, "
                f"{len(self.lineup.get('bench_actor_ids', []))} bench."
            )

        def clear_selection(self):
            self.pending_slot = None
            self.selection_label.setText("Click any two starter/bench slots to swap players.")
            self._refresh_view()

        def _on_bench_item_clicked(self, item):
            bidx = item.data(Qt.UserRole)
            if isinstance(bidx, int):
                self.click_slot("bench", bidx)

        def click_slot(self, kind: str, index: int):
            ref = (str(kind), int(index))
            if self.pending_slot is None:
                self.pending_slot = ref
                aid = (
                    self.lineup["starting_actor_ids"][index]
                    if ref[0] == "starter"
                    else self.lineup["bench_actor_ids"][index]
                )
                self.selection_label.setText(
                    f"Pending swap: {ref[0]} slot #{index + 1} (Actor #{aid}) — click a second slot to swap."
                )
                self._refresh_view()
                return self.lineup
            if self.pending_slot == ref:
                self.clear_selection()
                return self.lineup
            first = self.pending_slot
            return self.swap_slots(first, ref)

        def swap_slots(self, slot_a, slot_b) -> dict[str, Any]:
            self.lineup = swap_lineup_slots(self.lineup, slot_a, slot_b)
            self.pending_slot = None
            self.selection_label.setText(f"Swapped {slot_a} <-> {slot_b} (GK slot is #{self.lineup['starting_actor_ids'][0]}).")
            self._refresh_view()
            self._emit_changed()
            return copy.deepcopy(self.lineup)

        def slot_center_x(self, slot_index: int) -> int:
            btn = self.pitch_canvas.slot_buttons[slot_index]
            return btn.x() + btn.width() // 2

        def choose_roster_target(self):
            chosen, _ = QFileDialog.getSaveFileName(
                self, "Save roster_override.json", self.roster_path_edit.text() or "roster_override.json", "JSON (*.json)"
            )
            if chosen:
                self.roster_path_edit.setText(chosen)
            return chosen or None

        def save_roster_override(self, target_path: str | Path | None = None, *, create_backup: bool = True) -> dict[str, Any] | None:
            raw_target = (
                str(target_path).strip()
                if target_path is not None and not isinstance(target_path, bool)
                else self.roster_path_edit.text().strip()
            )
            if not raw_target:
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder for roster_override.json")
                if not chosen:
                    return None
                raw_target = chosen
            res = save_lineup_to_roster_override(
                raw_target,
                self.lineup,
                project=self._project,
                create_backup=create_backup,
            )
            self.roster_path_edit.setText(res["roster_path"])
            self.last_save_report = res
            self.status_label.setText(
                f"Saved roster_override.json ({res['roster_path']}) · GK #{self.lineup['starting_actor_ids'][0]}"
                + (" · backup created." if res["backup_path"] else ".")
            )
            return res

    class FormationSwapDialog(QDialog):
        """Modal/non-modal dialog wrapping FormationPitchWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     lineup: dict[str, Any] | None = None,
                     *,
                     project: StudioProject | None = None,
                     default_roster_path: str | Path | None = None,
                     on_lineup_changed=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Starting-XI Pitch Formation & Quick-Swap Editor")
            self.resize(860, 560)
            layout = QVBoxLayout(self)
            self.pitch_widget = FormationPitchWidget(
                lineup,
                project=project,
                default_roster_path=default_roster_path,
                on_lineup_changed=on_lineup_changed,
                parent=self,
            )
            layout.addWidget(self.pitch_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class TrilingualHeatmapWidget(QWidget):
        """Visual EN/AR/JA completeness heatmap & clickable missing-field jumper."""

        gapSelected = Signal(dict)

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     review_rows=None,
                     dub_template_rows=None,
                     on_jump_to_gap=None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self._mod_dir = Path(mod_dir) if mod_dir is not None else None
            self._review_rows = review_rows
            self._dub_template_rows = dub_template_rows
            self._on_jump_to_gap = on_jump_to_gap
            self.analysis: dict[str, Any] | None = None
            self._visible_gaps: list[dict[str, Any]] = []
            self.last_jumped_gap: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            self.summary_label = QLabel("Trilingual Completeness Heatmap")
            self.summary_label.setWordWrap(True)
            self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            top.addWidget(self.summary_label, 1)
            self.refresh_button = QPushButton("Refresh Heatmap")
            self.refresh_button.clicked.connect(lambda: self.refresh_analysis())
            top.addWidget(self.refresh_button)
            layout.addLayout(top)

            self.heatmap_table = QTableWidget(0, 5)
            self.heatmap_table.setHorizontalHeaderLabels(["Category", "Items", "EN %", "AR %", "JA %"])
            self.heatmap_table.setColumnWidth(0, 240)
            self.heatmap_table.setColumnWidth(1, 75)
            self.heatmap_table.setColumnWidth(2, 125)
            self.heatmap_table.setColumnWidth(3, 125)
            self.heatmap_table.setColumnWidth(4, 125)
            self.heatmap_table.setMaximumHeight(175)
            layout.addWidget(self.heatmap_table)

            filter_row = QHBoxLayout()
            filter_row.addWidget(QLabel("Missing / Unapproved Language"))
            self.lang_filter_combo = QComboBox()
            self.lang_filter_combo.addItem("All Languages", "")
            for lang in LANGUAGES:
                self.lang_filter_combo.addItem(lang.upper(), lang)
            self.lang_filter_combo.currentIndexChanged.connect(lambda *_: self._populate_gaps())
            filter_row.addWidget(self.lang_filter_combo)
            self.jump_button = QPushButton("Jump to Selected Gap")
            self.jump_button.clicked.connect(lambda: self.jump_to_gap())
            filter_row.addStretch()
            filter_row.addWidget(self.jump_button)
            layout.addLayout(filter_row)

            self.gaps_table = QTableWidget(0, 5)
            self.gaps_table.setHorizontalHeaderLabels(["Lang", "Category", "Item ID", "Detail", "Target Tab"])
            self.gaps_table.setColumnWidth(0, 60)
            self.gaps_table.setColumnWidth(1, 195)
            self.gaps_table.setColumnWidth(2, 145)
            self.gaps_table.setColumnWidth(3, 280)
            self.gaps_table.setColumnWidth(4, 165)
            self.gaps_table.itemDoubleClicked.connect(lambda item: self.jump_to_gap(item.row()))
            layout.addWidget(self.gaps_table, 1)

            self.status_label = QLabel("Double-click any gap row (or click Jump to Selected Gap) to edit it directly.")
            self.status_label.setWordWrap(True)
            layout.addWidget(self.status_label)

            self.refresh_analysis()

        @staticmethod
        def _heat_colors(pct: float) -> tuple[str, str]:
            if pct >= 95.0:
                return "#1d4f3d", "#d4f7e8"
            if pct >= 50.0:
                return "#664917", "#ffe8b3"
            return "#6b2329", "#ffd8dc"

        def refresh_analysis(self,
                             project: StudioProject | None = None,
                             *,
                             mod_dir: str | Path | None = None,
                             review_rows=None,
                             dub_template_rows=None) -> dict[str, Any]:
            if project is not None:
                self._project = project
            if mod_dir is not None:
                self._mod_dir = Path(mod_dir)
            if review_rows is not None:
                self._review_rows = review_rows
            if dub_template_rows is not None:
                self._dub_template_rows = dub_template_rows

            report = analyze_trilingual_completeness(
                self._project,
                mod_dir=self._mod_dir,
                review_rows=self._review_rows,
                dub_template_rows=self._dub_template_rows,
            )
            self.analysis = report
            self.summary_label.setText(report["summary"])

            cats = report["categories"]
            self.heatmap_table.setRowCount(len(cats))
            for ridx, cat in enumerate(cats):
                self.heatmap_table.setItem(ridx, 0, QTableWidgetItem(cat["name"]))
                self.heatmap_table.setItem(ridx, 1, QTableWidgetItem(str(cat["total"])))
                for cidx, lang in enumerate(LANGUAGES, start=2):
                    pct = cat["percents"][lang]
                    cnt = cat["counts"][lang]
                    item = QTableWidgetItem(f"{pct:.1f}% ({cnt}/{cat['total']})")
                    bg_hex, fg_hex = self._heat_colors(pct)
                    item.setBackground(QColor(bg_hex))
                    item.setForeground(QColor(fg_hex))
                    self.heatmap_table.setItem(ridx, cidx, item)
            self._populate_gaps()
            return report

        def _populate_gaps(self):
            lang_filter = self.lang_filter_combo.currentData() or ""
            gaps = (self.analysis or {}).get("gaps", [])
            self._visible_gaps = [g for g in gaps if not lang_filter or g["lang"] == lang_filter]
            self.gaps_table.setRowCount(len(self._visible_gaps))
            for ridx, gap in enumerate(self._visible_gaps):
                vals = (
                    gap["lang"].upper(),
                    gap["category"],
                    gap["item_id"],
                    gap["label"],
                    gap["tab_target"],
                )
                for cidx, text in enumerate(vals):
                    item = QTableWidgetItem(text)
                    if cidx == 0:
                        item.setData(Qt.UserRole, ridx)
                    self.gaps_table.setItem(ridx, cidx, item)
            if self._visible_gaps:
                self.gaps_table.selectRow(0)

        def jump_to_gap(self, row_index: int | None = None) -> dict[str, Any] | None:
            if not self._visible_gaps:
                return None
            ridx = row_index if row_index is not None else max(0, self.gaps_table.currentRow())
            if not (0 <= ridx < len(self._visible_gaps)):
                return None
            gap = copy.deepcopy(self._visible_gaps[ridx])
            self.gaps_table.selectRow(ridx)
            self.last_jumped_gap = gap
            self.status_label.setText(f"Jumped to [{gap['lang'].upper()}] {gap['tab_target']} -> {gap['item_id']}")
            self.gapSelected.emit(gap)
            if callable(self._on_jump_to_gap):
                self._on_jump_to_gap(gap)
            return gap

        def jump_to_item(self, item_id: str, lang: str | None = None) -> dict[str, Any] | None:
            target = str(item_id).strip()
            for idx, gap in enumerate(self._visible_gaps):
                if gap["item_id"] == target and (lang is None or gap["lang"] == lang):
                    return self.jump_to_gap(idx)
            self.lang_filter_combo.setCurrentIndex(0)
            self._populate_gaps()
            for idx, gap in enumerate(self._visible_gaps):
                if gap["item_id"] == target and (lang is None or gap["lang"] == lang):
                    return self.jump_to_gap(idx)
            return None

    class TrilingualHeatmapDialog(QDialog):
        """Dialog wrapping TrilingualHeatmapWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     review_rows=None,
                     dub_template_rows=None,
                     on_jump_to_gap=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Trilingual Completeness Heatmap & Missing-Field Jumper")
            self.resize(960, 620)
            layout = QVBoxLayout(self)
            self.heatmap_widget = TrilingualHeatmapWidget(
                project,
                mod_dir=mod_dir,
                review_rows=review_rows,
                dub_template_rows=dub_template_rows,
                on_jump_to_gap=on_jump_to_gap,
                parent=self,
            )
            layout.addWidget(self.heatmap_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class SpecialMoveBalanceWidget(QWidget):
        """Interactive Classic Special-Move Power & Guts Cost Curve Tuner."""

        def __init__(self,
                     *,
                     project: StudioProject | None = None,
                     default_roster_path: str | Path | None = None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self.last_save_report: dict[str, Any] | None = None
            self._tunings: dict[str, dict[str, Any]] = {}
            for key, spec in CLASSIC_REVIEW_MOVE_SPECS.items():
                self._tunings[key] = {
                    "key": key,
                    "move_id": int(spec["move_id"]),
                    "category": str(spec["category"]),
                    "base_power": int(spec["base_power"]),
                    "stamina_cost": int(spec["stamina_cost"]),
                    "ball_height_mask": list(spec["ball_height_mask"]),
                    "required_actor_id": int(spec["required_actor_id"]),
                }
            self._ordered_keys = list(self._tunings.keys())

            layout = QVBoxLayout(self)
            self.table = QTableWidget(0, 8)
            self.table.setHorizontalHeaderLabels([
                "Move Key / ID", "Category", "Base Power", "Custom Power",
                "Base Guts", "Custom Guts", "Delta % (P / G)", "Balance Envelope",
            ])
            self.table.setColumnWidth(0, 165)
            self.table.setColumnWidth(1, 105)
            self.table.setColumnWidth(2, 85)
            self.table.setColumnWidth(3, 95)
            self.table.setColumnWidth(4, 85)
            self.table.setColumnWidth(5, 95)
            self.table.setColumnWidth(6, 130)
            self.table.setColumnWidth(7, 175)
            self.table.currentCellChanged.connect(lambda r, _c, _pr, _pc: self._load_selected_into_controls(r))
            layout.addWidget(self.table, 1)

            ctrl_row = QHBoxLayout()
            ctrl_row.addWidget(QLabel("Category"))
            self.category_combo = QComboBox()
            for cat_key, cspec in CLASSIC_MOVE_CATEGORY_ENVELOPES.items():
                self.category_combo.addItem(cspec["label"], cat_key)
            ctrl_row.addWidget(self.category_combo)
            ctrl_row.addWidget(QLabel("Power"))
            self.power_spin = QSpinBox()
            self.power_spin.setRange(1, 999)
            ctrl_row.addWidget(self.power_spin)
            ctrl_row.addWidget(QLabel("Guts Cost"))
            self.guts_spin = QSpinBox()
            self.guts_spin.setRange(1, 999)
            ctrl_row.addWidget(self.guts_spin)
            self.apply_tuning_button = QPushButton("Apply Tuning")
            self.apply_tuning_button.clicked.connect(lambda: self.apply_selected_tuning())
            self.reset_move_button = QPushButton("Reset Classic Baseline")
            self.reset_move_button.clicked.connect(lambda: self.reset_selected_to_baseline())
            ctrl_row.addWidget(self.apply_tuning_button)
            ctrl_row.addWidget(self.reset_move_button)
            layout.addLayout(ctrl_row)

            self.warning_badge_label = QLabel("BALANCED · Within Classic envelope")
            self.warning_badge_label.setWordWrap(True)
            self.warning_badge_label.setStyleSheet("padding: 6px; border: 1px solid #2e7d5b; background: #102a20; color: #d4f7e8;")
            layout.addWidget(self.warning_badge_label)

            save_row = QHBoxLayout()
            self.roster_path_edit = QLineEdit(str(default_roster_path or ""))
            self.roster_path_edit.setPlaceholderText("Path to roster_override.json or mod pack folder…")
            self.browse_roster_button = QPushButton("Browse…")
            self.browse_roster_button.clicked.connect(self.choose_roster_target)
            self.save_roster_button = QPushButton("Save Tunings to roster_override.json…")
            self.save_roster_button.clicked.connect(lambda: self.save_to_roster_override())
            save_row.addWidget(self.roster_path_edit, 1)
            save_row.addWidget(self.browse_roster_button)
            save_row.addWidget(self.save_roster_button)
            layout.addLayout(save_row)

            self._populate_table()
            if self._ordered_keys:
                self.table.selectRow(0)
                self._load_selected_into_controls(0)

        def _populate_table(self):
            prev_row = max(0, self.table.currentRow())
            self.table.blockSignals(True)
            self.table.setRowCount(len(self._ordered_keys))
            for ridx, key in enumerate(self._ordered_keys):
                raw = self._tunings[key]
                ev = evaluate_special_move_balance(
                    key, raw["base_power"], raw["stamina_cost"], category=raw["category"]
                )
                vals = (
                    f"{key} (#{ev['move_id']})",
                    ev["category_label"],
                    str(ev["baseline_power"]),
                    str(ev["custom_power"]),
                    str(ev["baseline_guts"]),
                    str(ev["custom_guts"]),
                    f"{ev['power_delta_pct']:+.1f}% / {ev['guts_delta_pct']:+.1f}%",
                    "OK · Balanced" if ev["within_classic_envelope"] else "WARN · Outside Envelope",
                )
                for cidx, text in enumerate(vals):
                    item = QTableWidgetItem(text)
                    if cidx == 0:
                        item.setData(Qt.UserRole, key)
                    if cidx == 7:
                        if ev["within_classic_envelope"]:
                            item.setBackground(QColor("#1d4f3d"))
                            item.setForeground(QColor("#d4f7e8"))
                        else:
                            item.setBackground(QColor("#664917"))
                            item.setForeground(QColor("#ffe8b3"))
                    self.table.setItem(ridx, cidx, item)
            self.table.blockSignals(False)
            if self._ordered_keys:
                self.table.selectRow(min(prev_row, len(self._ordered_keys) - 1))

        def _selected_key(self) -> str:
            row = max(0, self.table.currentRow())
            if 0 <= row < len(self._ordered_keys):
                return self._ordered_keys[row]
            return self._ordered_keys[0]

        def select_move(self, move_key_or_id: str | int) -> bool:
            target = str(move_key_or_id).strip()
            for ridx, key in enumerate(self._ordered_keys):
                if key == target or str(self._tunings[key]["move_id"]) == target:
                    self.table.selectRow(ridx)
                    self._load_selected_into_controls(ridx)
                    return True
            return False

        def _load_selected_into_controls(self, row: int):
            if not (0 <= row < len(self._ordered_keys)):
                return
            key = self._ordered_keys[row]
            raw = self._tunings[key]
            cidx = self.category_combo.findData(raw["category"])
            self.category_combo.setCurrentIndex(max(0, cidx))
            self.power_spin.setValue(int(raw["base_power"]))
            self.guts_spin.setValue(int(raw["stamina_cost"]))
            ev = evaluate_special_move_balance(key, raw["base_power"], raw["stamina_cost"], category=raw["category"])
            if ev["within_classic_envelope"]:
                self.warning_badge_label.setStyleSheet(
                    "padding: 6px; border: 1px solid #2e7d5b; background: #102a20; color: #d4f7e8;"
                )
                self.warning_badge_label.setText(
                    f"BALANCED · {key} (Power {ev['custom_power']} vs {ev['baseline_power']}, "
                    f"Guts {ev['custom_guts']} vs {ev['baseline_guts']})"
                )
            else:
                self.warning_badge_label.setStyleSheet(
                    "padding: 6px; border: 1px solid #8a6d3b; background: #332712; color: #ffe8b3;"
                )
                self.warning_badge_label.setText(
                    f"OUTSIDE CLASSIC ENVELOPE ({key}): " + "; ".join(ev["warnings"])
                )

        def apply_selected_tuning(self,
                                  power: int | None = None,
                                  guts: int | None = None,
                                  *,
                                  category: str | None = None,
                                  move_key: str | None = None) -> dict[str, Any]:
            if move_key is not None:
                self.select_move(move_key)
            key = self._selected_key()
            raw = self._tunings[key]
            if category is not None:
                raw["category"] = str(category).strip().lower()
            else:
                raw["category"] = str(self.category_combo.currentData() or raw["category"])
            raw["base_power"] = int(power if power is not None else self.power_spin.value())
            raw["stamina_cost"] = int(guts if guts is not None else self.guts_spin.value())
            self._populate_table()
            self._load_selected_into_controls(self._ordered_keys.index(key))
            return evaluate_special_move_balance(key, raw["base_power"], raw["stamina_cost"], category=raw["category"])

        def reset_selected_to_baseline(self, move_key: str | None = None):
            if move_key is not None:
                self.select_move(move_key)
            key = self._selected_key()
            base = CLASSIC_REVIEW_MOVE_SPECS[key]
            self._tunings[key]["category"] = str(base["category"])
            self._tunings[key]["base_power"] = int(base["base_power"])
            self._tunings[key]["stamina_cost"] = int(base["stamina_cost"])
            self._populate_table()
            self._load_selected_into_controls(self._ordered_keys.index(key))

        def choose_roster_target(self):
            chosen, _ = QFileDialog.getSaveFileName(
                self, "Save tuned moves to roster_override.json", self.roster_path_edit.text() or "roster_override.json", "JSON (*.json)"
            )
            if chosen:
                self.roster_path_edit.setText(chosen)
            return chosen or None

        def save_to_roster_override(self, target_path: str | Path | None = None, *, create_backup: bool = True) -> dict[str, Any] | None:
            raw_target = (
                str(target_path).strip()
                if target_path is not None and not isinstance(target_path, bool)
                else self.roster_path_edit.text().strip()
            )
            if not raw_target:
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder for roster_override.json")
                if not chosen:
                    return None
                raw_target = chosen
            res = save_special_move_balance_to_roster_override(
                raw_target,
                list(self._tunings.values()),
                project=self._project,
                create_backup=create_backup,
            )
            self.roster_path_edit.setText(res["roster_path"])
            self.last_save_report = res
            return res

    class SpecialMoveBalanceDialog(QDialog):
        """Dialog wrapping SpecialMoveBalanceWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     *,
                     project: StudioProject | None = None,
                     default_roster_path: str | Path | None = None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Special-Move Power & Guts Cost Curve Tuner")
            self.resize(940, 560)
            layout = QVBoxLayout(self)
            self.balance_widget = SpecialMoveBalanceWidget(
                project=project,
                default_roster_path=default_roster_path,
                parent=self,
            )
            layout.addWidget(self.balance_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class ModPreflightWidget(QWidget):
        """Live 8-check Modder Preflight Checklist Dashboard with Fix/Jump, Markdown export, and Starter Cloner."""

        fixRequested = Signal(dict)

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     baseline_dir: str | Path | None = None,
                     asset_root: str | Path | None = None,
                     team_lineup=None,
                     rules_config=None,
                     stage_overrides=None,
                     review_rows=None,
                     on_fix_check=None,
                     on_clone_workspace=None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self._mod_dir = Path(mod_dir) if mod_dir is not None else None
            self._baseline_dir = Path(baseline_dir) if baseline_dir is not None else None
            self._asset_root = Path(asset_root) if asset_root is not None else None
            self._team_lineup = team_lineup
            self._rules_config = rules_config
            self._stage_overrides = stage_overrides
            self._review_rows = review_rows
            self._on_fix_check = on_fix_check
            self._on_clone_workspace = on_clone_workspace
            self.analysis: dict[str, Any] | None = None
            self.last_markdown_report: dict[str, Any] | None = None
            self.last_fixed_check: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            self.summary_label = QLabel("Modder Preflight Checklist")
            self.summary_label.setWordWrap(True)
            self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            top.addWidget(self.summary_label, 1)
            self.refresh_button = QPushButton("Refresh Preflight")
            self.refresh_button.clicked.connect(lambda: self.refresh_preflight())
            top.addWidget(self.refresh_button)
            layout.addLayout(top)

            self.checklist_table = QTableWidget(0, 4)
            self.checklist_table.setHorizontalHeaderLabels(["Preflight Check", "Status", "Detail", "Fix Tab"])
            self.checklist_table.setColumnWidth(0, 240)
            self.checklist_table.setColumnWidth(1, 80)
            self.checklist_table.setColumnWidth(2, 415)
            self.checklist_table.setColumnWidth(3, 170)
            self.checklist_table.itemDoubleClicked.connect(lambda item: self.fix_selected(item.row()))
            layout.addWidget(self.checklist_table, 1)

            btn_row = QHBoxLayout()
            self.fix_button = QPushButton("Fix / Jump…")
            self.fix_button.clicked.connect(lambda: self.fix_selected())
            self.export_md_button = QPushButton("Export Preflight Markdown…")
            self.export_md_button.clicked.connect(lambda: self.export_preflight_markdown())
            self.clone_button = QPushButton("Clone Starter Kit to Workspace…")
            self.clone_button.clicked.connect(lambda: self._trigger_clone())
            for btn in (self.fix_button, self.export_md_button, self.clone_button):
                btn_row.addWidget(btn)
            btn_row.addStretch()
            layout.addLayout(btn_row)

            self.status_label = QLabel("Double-click any row or click Fix / Jump… to open the target Studio editor.")
            self.status_label.setWordWrap(True)
            layout.addWidget(self.status_label)

            self.refresh_preflight()

        @staticmethod
        def _status_colors(status: str) -> tuple[str, str]:
            if status == "FAIL":
                return "#6b2329", "#ffd8dc"
            if status == "WARN":
                return "#664917", "#ffe8b3"
            return "#1d4f3d", "#d4f7e8"

        def refresh_preflight(self,
                              project: StudioProject | None = None,
                              *,
                              mod_dir: str | Path | None = None,
                              baseline_dir: str | Path | None = None,
                              asset_root: str | Path | None = None,
                              team_lineup=None,
                              rules_config=None,
                              stage_overrides=None,
                              review_rows=None) -> dict[str, Any]:
            if project is not None:
                self._project = project
            if mod_dir is not None:
                self._mod_dir = Path(mod_dir)
            if baseline_dir is not None:
                self._baseline_dir = Path(baseline_dir)
            if asset_root is not None:
                self._asset_root = Path(asset_root)
            if team_lineup is not None:
                self._team_lineup = team_lineup
            if rules_config is not None:
                self._rules_config = rules_config
            if stage_overrides is not None:
                self._stage_overrides = stage_overrides
            if review_rows is not None:
                self._review_rows = review_rows

            report = evaluate_mod_preflight_checklist(
                self._project,
                mod_dir=self._mod_dir,
                baseline_dir=self._baseline_dir,
                asset_root=self._asset_root,
                team_lineup=self._team_lineup,
                rules_config=self._rules_config,
                stage_overrides=self._stage_overrides,
                review_rows=self._review_rows,
            )
            self.analysis = report
            bg, fg = self._status_colors(report["overall_status"])
            self.summary_label.setStyleSheet(f"padding: 6px; border: 1px solid {fg}; background: {bg}; color: {fg};")
            self.summary_label.setText(report["summary"])

            checks = report["checks"]
            self.checklist_table.setRowCount(len(checks))
            for ridx, chk in enumerate(checks):
                vals = (chk["title"], chk["status"], chk["detail"], chk["tab_target"])
                c_bg, c_fg = self._status_colors(chk["status"])
                for cidx, text in enumerate(vals):
                    item = QTableWidgetItem(text)
                    if cidx == 0:
                        item.setData(Qt.UserRole, chk["id"])
                    if cidx == 1:
                        item.setBackground(QColor(c_bg))
                        item.setForeground(QColor(c_fg))
                    self.checklist_table.setItem(ridx, cidx, item)
            if checks:
                self.checklist_table.selectRow(0)
            return report

        def fix_selected(self, row_index: int | None = None) -> dict[str, Any] | None:
            checks = (self.analysis or {}).get("checks", [])
            if not checks:
                return None
            ridx = row_index if row_index is not None else max(0, self.checklist_table.currentRow())
            if not (0 <= ridx < len(checks)):
                return None
            chk = copy.deepcopy(checks[ridx])
            self.checklist_table.selectRow(ridx)
            self.last_fixed_check = chk
            self.status_label.setText(f"Jump -> {chk['tab_target']} ({chk['title']})")
            self.fixRequested.emit(chk)
            if callable(self._on_fix_check):
                self._on_fix_check(chk)
            return chk

        def fix_check(self, check_id: str) -> dict[str, Any] | None:
            checks = (self.analysis or {}).get("checks", [])
            for idx, chk in enumerate(checks):
                if chk["id"] == check_id:
                    return self.fix_selected(idx)
            return None

        def export_preflight_markdown(self, out_md_path: str | Path | None = None, *, mod_dir: str | Path | None = None) -> dict[str, Any] | None:
            eff_dir = Path(mod_dir) if mod_dir is not None else self._mod_dir
            if eff_dir is None or not eff_dir.is_dir():
                chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to audit")
                if not chosen:
                    return None
                eff_dir = Path(chosen)
            eff_out = out_md_path
            if eff_out is None and mod_dir is None:
                default_md = str(eff_dir.with_name(f"{eff_dir.name}_AUDIT_REPORT.md"))
                chosen_md, _ = QFileDialog.getSaveFileName(
                    self, "Export Preflight Markdown Report", default_md, "Markdown (*.md)"
                )
                if not chosen_md:
                    return None
                eff_out = chosen_md
            res = export_studio_audit_report(
                eff_dir,
                eff_out,
                project=self._project,
                asset_root=self._asset_root or eff_dir,
                review_rows=self._review_rows,
            )
            self.last_markdown_report = res
            self.status_label.setText(f"Exported Preflight Markdown -> {res['report_path']}")
            return res

        def _trigger_clone(self):
            if callable(self._on_clone_workspace):
                return self._on_clone_workspace()
            return None

    class ModPreflightDialog(QDialog):
        """Dialog wrapping ModPreflightWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     baseline_dir: str | Path | None = None,
                     asset_root: str | Path | None = None,
                     team_lineup=None,
                     rules_config=None,
                     stage_overrides=None,
                     review_rows=None,
                     on_fix_check=None,
                     on_clone_workspace=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Modder Preflight Checklist Dashboard")
            self.resize(980, 580)
            layout = QVBoxLayout(self)
            self.preflight_widget = ModPreflightWidget(
                project,
                mod_dir=mod_dir,
                baseline_dir=baseline_dir,
                asset_root=asset_root,
                team_lineup=team_lineup,
                rules_config=rules_config,
                stage_overrides=stage_overrides,
                review_rows=review_rows,
                on_fix_check=on_fix_check,
                on_clone_workspace=on_clone_workspace,
                parent=self,
            )
            layout.addWidget(self.preflight_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class SnapshotDiffRestoreWidget(QWidget):
        """Compare active mod directory against `.studio_backups/` or reference dir with selective file rollback."""

        def __init__(self,
                     current_dir: str | Path | None = None,
                     reference_dir: str | Path | None = None,
                     *,
                     parent=None):
            super().__init__(parent)
            self.analysis: dict[str, Any] | None = None
            self.last_restore: dict[str, Any] | None = None
            self._diff_rows: list[dict[str, Any]] = []

            layout = QVBoxLayout(self)
            form = QFormLayout()
            cur_row = QHBoxLayout()
            self.current_dir_edit = QLineEdit(str(current_dir or ""))
            self.browse_cur_button = QPushButton("Browse…")
            self.browse_cur_button.clicked.connect(self._choose_current_dir)
            cur_row.addWidget(self.current_dir_edit, 1)
            cur_row.addWidget(self.browse_cur_button)
            form.addRow("Active mod folder", cur_row)

            ref_row = QHBoxLayout()
            self.reference_dir_edit = QLineEdit(str(reference_dir or ""))
            self.reference_dir_edit.setPlaceholderText("(leave blank to diff against .studio_backups/)")
            self.browse_ref_button = QPushButton("Browse…")
            self.browse_ref_button.clicked.connect(self._choose_reference_dir)
            self.compare_button = QPushButton("Compare Diff")
            self.compare_button.clicked.connect(lambda: self.refresh_diff())
            ref_row.addWidget(self.reference_dir_edit, 1)
            ref_row.addWidget(self.browse_ref_button)
            ref_row.addWidget(self.compare_button)
            form.addRow("Reference / snapshot folder", ref_row)
            layout.addLayout(form)

            self.summary_label = QLabel("Snapshot Diff ready.")
            self.summary_label.setWordWrap(True)
            self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.summary_label)

            self.diff_table = QTableWidget(0, 3)
            self.diff_table.setHorizontalHeaderLabels(["Change", "Relative Path", "Key / Row Summary"])
            self.diff_table.setColumnWidth(0, 95)
            self.diff_table.setColumnWidth(1, 250)
            self.diff_table.setColumnWidth(2, 490)
            layout.addWidget(self.diff_table, 1)

            btn_row = QHBoxLayout()
            self.restore_file_button = QPushButton("Restore Selected File…")
            self.restore_file_button.clicked.connect(lambda: self.restore_selected_file())
            btn_row.addWidget(self.restore_file_button)
            btn_row.addStretch()
            layout.addLayout(btn_row)

            self.status_label = QLabel("Select a MODIFIED or REMOVED file to restore selectively (creates safety backup first).")
            self.status_label.setWordWrap(True)
            layout.addWidget(self.status_label)

            if current_dir and Path(current_dir).is_dir():
                self.refresh_diff()

        def _choose_current_dir(self):
            chosen = QFileDialog.getExistingDirectory(self, "Choose active Classic Mod Pack folder")
            if chosen:
                self.current_dir_edit.setText(chosen)
                self.refresh_diff()

        def _choose_reference_dir(self):
            chosen = QFileDialog.getExistingDirectory(self, "Choose reference mod/snapshot folder")
            if chosen:
                self.reference_dir_edit.setText(chosen)
                self.refresh_diff()

        def refresh_diff(self, current_dir: str | Path | None = None, reference_dir: str | Path | None = None) -> dict[str, Any]:
            if current_dir is not None:
                self.current_dir_edit.setText(str(current_dir))
            if reference_dir is not None:
                self.reference_dir_edit.setText(str(reference_dir))
            cur = self.current_dir_edit.text().strip()
            _require(bool(cur), "Specify an active mod pack folder")
            ref_raw = self.reference_dir_edit.text().strip() or None
            report = compare_mod_directories(cur, ref_raw)
            self.analysis = report
            self.summary_label.setText(report["summary"])

            self._diff_rows = []
            for rel in report["modified_files"]:
                self._diff_rows.append({"kind": "MODIFIED", "path": rel, "diff": report["key_diffs"].get(rel, {})})
            for rel in report["added_files"]:
                self._diff_rows.append({"kind": "ADDED", "path": rel, "diff": report["key_diffs"].get(rel, {})})
            for rel in report["removed_files"]:
                self._diff_rows.append({"kind": "REMOVED", "path": rel, "diff": report["key_diffs"].get(rel, {})})

            self.diff_table.setRowCount(len(self._diff_rows))
            for ridx, entry in enumerate(self._diff_rows):
                kd = entry["diff"]
                if kd.get("kind") == "json":
                    detail = f"changed_keys={kd.get('changed_keys', [])}"
                elif kd.get("kind") == "csv":
                    detail = f"changed_ids={kd.get('changed_ids', [])}"
                else:
                    detail = kd.get("kind", "")
                for cidx, val in enumerate((entry["kind"], entry["path"], detail)):
                    item = QTableWidgetItem(val)
                    if cidx == 0:
                        if entry["kind"] == "MODIFIED":
                            item.setBackground(QColor("#664917"))
                            item.setForeground(QColor("#ffe8b3"))
                        elif entry["kind"] == "ADDED":
                            item.setBackground(QColor("#1d4f3d"))
                            item.setForeground(QColor("#d4f7e8"))
                        else:
                            item.setBackground(QColor("#6b2329"))
                            item.setForeground(QColor("#ffd8dc"))
                    self.diff_table.setItem(ridx, cidx, item)
            if self._diff_rows:
                self.diff_table.selectRow(0)
            return report

        def restore_selected_file(self, relative_path: str | None = None) -> dict[str, Any] | None:
            cur = self.current_dir_edit.text().strip()
            _require(bool(cur), "Specify an active mod pack folder")
            rel = relative_path
            if rel is None:
                row = self.diff_table.currentRow()
                if not (0 <= row < len(self._diff_rows)):
                    return None
                rel = self._diff_rows[row]["path"]
            ref_raw = self.reference_dir_edit.text().strip() or None
            res = restore_mod_file_from_snapshot(cur, rel, ref_raw)
            self.last_restore = res
            self.status_label.setText(
                f"Restored '{res['relative_path']}' from {Path(res['from_snapshot']).name}"
                + (" (safety backup created)." if res["safety_backup"] else ".")
            )
            self.refresh_diff()
            return res

    class SnapshotDiffRestoreDialog(QDialog):
        """Dialog wrapping SnapshotDiffRestoreWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self, current_dir=None, reference_dir=None, *, parent=None):
            super().__init__(parent)
            self.setWindowTitle("Snapshot & Mod-Pack Diff / Selective Restore")
            self.resize(920, 560)
            layout = QVBoxLayout(self)
            self.diff_widget = SnapshotDiffRestoreWidget(current_dir, reference_dir, parent=self)
            layout.addWidget(self.diff_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class GlobalWorkspaceSearchWidget(QWidget):
        """Unified search panel across Players/Teams, Moves, Scenes, Triggers, Audio & Arabic CSVs."""

        resultActivated = Signal(dict)

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     team_lineup: dict[str, Any] | None = None,
                     review_rows=None,
                     audio_routes=None,
                     on_jump_to_result=None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self._mod_dir = mod_dir
            self._team_lineup = team_lineup
            self._review_rows = review_rows
            self._audio_routes = audio_routes
            self._on_jump_to_result = on_jump_to_result
            self.last_report: dict[str, Any] | None = None
            self._rows: list[dict[str, Any]] = []

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            self.query_edit = QLineEdit()
            self.query_edit.setPlaceholderText("Search EN / AR / JA text or numeric ID (e.g. ماجد, Drive, 10, whistle)…")
            self.query_edit.returnPressed.connect(lambda: self.run_search())
            self.search_button = QPushButton("Search")
            self.search_button.clicked.connect(lambda: self.run_search())
            self.jump_button = QPushButton("Jump to Selected")
            self.jump_button.clicked.connect(lambda: self.jump_to_selected())
            top.addWidget(self.query_edit, 1)
            top.addWidget(self.search_button)
            top.addWidget(self.jump_button)
            layout.addLayout(top)

            self.summary_label = QLabel("Enter EN/AR/JA text or numeric ID to search workspace items.")
            self.summary_label.setWordWrap(True)
            self.summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.summary_label)

            self.results_table = QTableWidget(0, 6)
            self.results_table.setHorizontalHeaderLabels(["Category", "ID", "EN", "AR", "JA", "Target Tab / Details"])
            self.results_table.setColumnWidth(0, 115)
            self.results_table.setColumnWidth(1, 125)
            self.results_table.setColumnWidth(2, 165)
            self.results_table.setColumnWidth(3, 165)
            self.results_table.setColumnWidth(4, 145)
            self.results_table.setColumnWidth(5, 220)
            self.results_table.setSelectionBehavior(QAbstractItemView.SelectRows)
            self.results_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
            self.results_table.itemDoubleClicked.connect(lambda *_: self.jump_to_selected())
            layout.addWidget(self.results_table, 1)

        def run_search(self,
                       query: str | None = None,
                       *,
                       project: StudioProject | None = None,
                       mod_dir: str | Path | None = None,
                       team_lineup: dict[str, Any] | None = None,
                       review_rows=None,
                       audio_routes=None) -> dict[str, Any]:
            if query is not None:
                self.query_edit.setText(str(query))
            if project is not None:
                self._project = project
            if mod_dir is not None:
                self._mod_dir = mod_dir
            if team_lineup is not None:
                self._team_lineup = team_lineup
            if review_rows is not None:
                self._review_rows = review_rows
            if audio_routes is not None:
                self._audio_routes = audio_routes

            report = search_mod_workspace_entries(
                self.query_edit.text(),
                self._project,
                mod_dir=self._mod_dir,
                team_lineup=self._team_lineup,
                review_rows=self._review_rows,
                audio_routes=self._audio_routes,
            )
            self.last_report = report
            self._rows = list(report["results"])
            self.summary_label.setText(report["summary"])
            self.results_table.setRowCount(len(self._rows))
            for ridx, entry in enumerate(self._rows):
                target_note = f"{entry['tab_target']} · {entry['preview']}".strip(" ·")
                vals = (entry["category"], entry["id"], entry["en"], entry["ar"], entry["ja"], target_note)
                for cidx, val in enumerate(vals):
                    item = QTableWidgetItem(str(val or ""))
                    if cidx == 3:
                        item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                    self.results_table.setItem(ridx, cidx, item)
            if self._rows:
                self.results_table.selectRow(0)
            return report

        def jump_to_selected(self, row: int | None = None) -> dict[str, Any] | None:
            ridx = self.results_table.currentRow() if row is None else int(row)
            if not (0 <= ridx < len(self._rows)):
                return None
            entry = copy.deepcopy(self._rows[ridx])
            self.resultActivated.emit(entry)
            if callable(self._on_jump_to_result):
                self._on_jump_to_result(entry)
            return entry

    class GlobalWorkspaceSearchDialog(QDialog):
        """Dialog wrapping GlobalWorkspaceSearchWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     project: StudioProject | None = None,
                     *,
                     mod_dir: str | Path | None = None,
                     team_lineup: dict[str, Any] | None = None,
                     review_rows=None,
                     audio_routes=None,
                     on_jump_to_result=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Global Mod Content Search & Quick-Jump")
            self.resize(980, 560)
            layout = QVBoxLayout(self)
            self.search_widget = GlobalWorkspaceSearchWidget(
                project,
                mod_dir=mod_dir,
                team_lineup=team_lineup,
                review_rows=review_rows,
                audio_routes=audio_routes,
                on_jump_to_result=on_jump_to_result,
                parent=self,
            )
            layout.addWidget(self.search_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class RulesCampaignInspectorWidget(QWidget):
        """Bounded Classic rules.json & Campaign Difficulty Preset Inspector for Studio & Rebirth Editor."""

        rulesApplied = Signal(dict)

        def __init__(self,
                     rules_config: dict[str, Any] | None = None,
                     *,
                     stage_overrides=None,
                     shader_preset: str | dict | None = None,
                     project: StudioProject | None = None,
                     on_apply=None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self._stage_overrides = list(stage_overrides or ())
            self._on_apply = on_apply
            self.last_inspection: dict[str, Any] | None = None
            self.last_pacing_report: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            form = QFormLayout()

            preset_row = QHBoxLayout()
            self.preset_combo = QComboBox()
            for spec in CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS:
                self.preset_combo.addItem(f"{spec['id']} — {spec['label_en']}", spec["id"])
            self.apply_preset_button = QPushButton("Load Preset Defaults")
            self.apply_preset_button.clicked.connect(lambda: self.load_preset_defaults())
            preset_row.addWidget(self.preset_combo, 1)
            preset_row.addWidget(self.apply_preset_button)
            form.addRow("Campaign / Rules Preset", preset_row)

            self.halftime_spin = QSpinBox()
            self.halftime_spin.setRange(-999, 999)
            self.halftime_spin.setValue(100)
            self.extra_time_check = QCheckBox("Enable Extra Time")
            self.extra_time_check.setChecked(True)
            self.penalties_check = QCheckBox("Enable Penalty Shootout")
            self.penalties_check.setChecked(True)
            flags_row = QHBoxLayout()
            flags_row.addWidget(QLabel("Halftime % (0..200)"))
            flags_row.addWidget(self.halftime_spin)
            flags_row.addWidget(self.extra_time_check)
            flags_row.addWidget(self.penalties_check)
            form.addRow("Match Rules", flags_row)

            speed_row = QHBoxLayout()
            self.carrier_speed_spin = QSpinBox()
            self.carrier_speed_spin.setRange(-1000, 9999)
            self.carrier_speed_spin.setValue(1000)
            self.defender_speed_spin = QSpinBox()
            self.defender_speed_spin.setRange(-1000, 9999)
            self.defender_speed_spin.setValue(1000)
            self.pass_speed_spin = QSpinBox()
            self.pass_speed_spin.setRange(-1000, 9999)
            self.pass_speed_spin.setValue(1000)
            speed_row.addWidget(QLabel("Carrier ‰"))
            speed_row.addWidget(self.carrier_speed_spin)
            speed_row.addWidget(QLabel("Defender ‰"))
            speed_row.addWidget(self.defender_speed_spin)
            speed_row.addWidget(QLabel("Pass ‰"))
            speed_row.addWidget(self.pass_speed_spin)
            form.addRow("Speed Scaling (100..5000‰)", speed_row)

            self.shader_combo = QComboBox()
            self.shader_combo.addItem("(default / none)", "")
            renderer_mod = _import_tool_sibling("classic_scene_renderer")
            for pid in renderer_mod.CLASSIC_SHADER_PRESETS:
                self.shader_combo.addItem(pid, pid)
            form.addRow("Shader Preset", self.shader_combo)
            layout.addLayout(form)

            actions = QHBoxLayout()
            self.clamp_button = QPushButton("Clamp to Safe Classic Range")
            self.clamp_button.clicked.connect(lambda: self.clamp_inputs())
            self.refresh_button = QPushButton("Inspect & Preview")
            self.refresh_button.clicked.connect(lambda: self.refresh_inspection())
            self.apply_button = QPushButton("Apply to Workspace")
            self.apply_button.clicked.connect(lambda: self.apply_to_workspace())
            actions.addWidget(self.clamp_button)
            actions.addWidget(self.refresh_button)
            actions.addWidget(self.apply_button)
            actions.addStretch()
            layout.addLayout(actions)

            self.status_label = QLabel("Inspecting Classic rules.json & Campaign Preset metadata.")
            self.status_label.setWordWrap(True)
            self.status_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.status_label)

            self.preview_text = QPlainTextEdit()
            self.preview_text.setReadOnly(True)
            self.preview_text.setFont(QFont("Consolas", 10))
            layout.addWidget(self.preview_text, 1)

            self.load_state(rules_config=rules_config, stage_overrides=stage_overrides, shader_preset=shader_preset, project=project)

        def load_state(self,
                       *,
                       rules_config: dict[str, Any] | None = None,
                       stage_overrides=None,
                       shader_preset: str | dict | None = None,
                       project: StudioProject | None = None):
            if project is not None:
                self._project = project
            if stage_overrides is not None:
                self._stage_overrides = list(stage_overrides)
            rc = dict(rules_config or {"preset": "original"})
            pidx = self.preset_combo.findData(rc.get("preset", "original"))
            self.preset_combo.setCurrentIndex(max(0, pidx))
            self.halftime_spin.setValue(int(rc.get("halftime_recovery_percent", 100)))
            self.extra_time_check.setChecked(bool(rc.get("enable_extra_time", True)))
            self.penalties_check.setChecked(bool(rc.get("enable_penalty_shootout", True)))
            self.carrier_speed_spin.setValue(int(rc.get("carrier_speed_scale_permille", 1000)))
            self.defender_speed_spin.setValue(int(rc.get("defender_speed_scale_permille", 1000)))
            self.pass_speed_spin.setValue(int(rc.get("pass_speed_scale_permille", 1000)))
            sid = shader_preset.get("id") if isinstance(shader_preset, dict) else (shader_preset or "")
            sidx = self.shader_combo.findData(sid)
            self.shader_combo.setCurrentIndex(max(0, sidx) if sid else 0)
            self.refresh_inspection()

        def current_raw_rules(self) -> dict[str, Any]:
            return {
                "preset": self.preset_combo.currentData() or "original",
                "halftime_recovery_percent": int(self.halftime_spin.value()),
                "enable_extra_time": self.extra_time_check.isChecked(),
                "enable_penalty_shootout": self.penalties_check.isChecked(),
                "carrier_speed_scale_permille": int(self.carrier_speed_spin.value()),
                "defender_speed_scale_permille": int(self.defender_speed_spin.value()),
                "pass_speed_scale_permille": int(self.pass_speed_spin.value()),
            }

        def load_preset_defaults(self, preset_id: str | None = None) -> dict[str, Any]:
            pid = preset_id or (self.preset_combo.currentData() or "original")
            spec = next((s for s in CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS if s["id"] == pid), CLASSIC_CAMPAIGN_DIFFICULTY_PRESETS[0])
            self.load_state(
                rules_config=spec["rules"],
                shader_preset=spec.get("shader_preset"),
                stage_overrides=self._stage_overrides,
                project=self._project,
            )
            return spec

        def clamp_inputs(self) -> dict[str, Any]:
            res = normalize_and_clamp_rules_config(self.current_raw_rules(), strict=False)
            self.load_state(
                rules_config=res["rules"],
                shader_preset=self.shader_combo.currentData() or "",
                stage_overrides=self._stage_overrides,
                project=self._project,
            )
            return res

        def refresh_inspection(self) -> dict[str, Any]:
            report = inspect_rules_and_campaign_presets(
                self.current_raw_rules(),
                stage_overrides=self._stage_overrides,
                shader_preset=self.shader_combo.currentData() or None,
                project=self._project,
            )
            parsed_rules = json.loads(report["serialized_rules_json"])
            pacing = compute_mod_balance_delta_table(
                self._project,
                rules_config=parsed_rules,
                stage_overrides=self._stage_overrides,
            )
            self.last_inspection = report
            self.last_pacing_report = pacing
            self.status_label.setText(report["formatted_report"] + "\n" + pacing["summary"])
            preview_payload = {
                "rules_json": parsed_rules,
                "rebirth_wrapper": report["rebirth_wrapper_preview"],
                "pacing_comparator": {
                    "summary": pacing["summary"],
                    "alerts": pacing["alerts"],
                    "rows": pacing["rows"],
                },
            }
            self.preview_text.setPlainText(json.dumps(preview_payload, ensure_ascii=False, indent=2))
            return report

        def apply_to_workspace(self) -> dict[str, Any]:
            clamped = self.clamp_inputs()
            payload = {
                "rules_config": clamped["rules"],
                "shader_preset": self.shader_combo.currentData() or "",
                "clamped_fields": clamped["clamped_fields"],
            }
            self.rulesApplied.emit(payload)
            if callable(self._on_apply):
                self._on_apply(payload)
            return payload

    class RulesCampaignInspectorDialog(QDialog):
        """Dialog wrapping RulesCampaignInspectorWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     rules_config: dict[str, Any] | None = None,
                     *,
                     stage_overrides=None,
                     shader_preset: str | dict | None = None,
                     project: StudioProject | None = None,
                     on_apply=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Classic Rules & Campaign Preset Inspector")
            self.resize(840, 580)
            layout = QVBoxLayout(self)
            self.inspector_widget = RulesCampaignInspectorWidget(
                rules_config,
                stage_overrides=stage_overrides,
                shader_preset=shader_preset,
                project=project,
                on_apply=on_apply,
                parent=self,
            )
            layout.addWidget(self.inspector_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class StoryFlowSimulatorWidget(QWidget):
        """Interactive step-by-step cutscene & branching dialogue playtest widget."""

        def __init__(self,
                     story_source=None,
                     *,
                     triggers_source=None,
                     start_scene_id: str | None = None,
                     language: str = "ar",
                     parent=None):
            super().__init__(parent)
            self._story_source = story_source
            self._triggers_source = triggers_source
            self.simulator: StoryPlaytestSimulator | None = None
            self.last_view: dict[str, Any] | None = None
            self._choice_buttons: list[QPushButton] = []

            layout = QVBoxLayout(self)
            controls = QHBoxLayout()
            self.scene_combo = QComboBox()
            self.lang_combo = QComboBox()
            for code, lbl in (("ar", "AR (RTL)"), ("en", "EN"), ("ja", "JA")):
                self.lang_combo.addItem(lbl, code)
            lidx = self.lang_combo.findData(language if language in LANGUAGES else "ar")
            self.lang_combo.setCurrentIndex(max(0, lidx))
            self.lang_combo.currentIndexChanged.connect(lambda *_: self._render_current())

            self.restart_button = QPushButton("Restart Scene")
            self.restart_button.clicked.connect(lambda: self.restart_playtest())
            self.advance_button = QPushButton("Next Line →")
            self.advance_button.clicked.connect(lambda: self.step_advance())
            controls.addWidget(QLabel("Start Scene:"))
            controls.addWidget(self.scene_combo, 1)
            controls.addWidget(QLabel("Lang:"))
            controls.addWidget(self.lang_combo)
            controls.addWidget(self.restart_button)
            controls.addWidget(self.advance_button)
            layout.addLayout(controls)

            self.speaker_label = QLabel("Speaker")
            self.speaker_label.setStyleSheet("font-weight: bold; padding: 4px; background: #203747;")
            layout.addWidget(self.speaker_label)

            self.dialogue_view = QPlainTextEdit()
            self.dialogue_view.setReadOnly(True)
            self.dialogue_view.setMaximumHeight(140)
            layout.addWidget(self.dialogue_view)

            self.choices_group = QGroupBox("Branching Choices")
            self.choices_layout = QHBoxLayout(self.choices_group)
            layout.addWidget(self.choices_group)

            self.warnings_label = QLabel("No missing text or broken branch targets detected.")
            self.warnings_label.setWordWrap(True)
            self.warnings_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.warnings_label)

            self.flags_text = QPlainTextEdit()
            self.flags_text.setReadOnly(True)
            self.flags_text.setFont(QFont("Consolas", 9))
            layout.addWidget(self.flags_text, 1)

            if story_source is not None:
                self.load_story(story_source, triggers_source=triggers_source, start_scene_id=start_scene_id)

        def load_story(self, story_source, *, triggers_source=None, start_scene_id: str | None = None):
            self._story_source = story_source
            if triggers_source is not None:
                self._triggers_source = triggers_source
            self.simulator = StoryPlaytestSimulator(
                story_source,
                start_scene_id=start_scene_id,
                triggers_source=self._triggers_source,
            )
            self.scene_combo.blockSignals(True)
            self.scene_combo.clear()
            for sid in self.simulator.scene_order:
                self.scene_combo.addItem(sid, sid)
            sidx = self.scene_combo.findData(self.simulator.start_scene_id)
            self.scene_combo.setCurrentIndex(max(0, sidx))
            self.scene_combo.blockSignals(False)
            self._render_current()

        def restart_playtest(self, scene_id: str | None = None):
            if self.simulator is None:
                return None
            sid = scene_id if scene_id is not None else (self.scene_combo.currentData() or None)
            self.simulator.reset(sid)
            return self._render_current()

        def step_advance(self) -> dict[str, Any] | None:
            if self.simulator is None:
                return None
            lang = self.lang_combo.currentData() or "ar"
            self.simulator.advance(language=lang)
            return self._render_current()

        def choose_branch(self, choice_ref: str | int) -> dict[str, Any] | None:
            if self.simulator is None:
                return None
            lang = self.lang_combo.currentData() or "ar"
            self.simulator.choose(choice_ref, language=lang)
            return self._render_current()

        def _render_current(self) -> dict[str, Any] | None:
            if self.simulator is None:
                return None
            lang = self.lang_combo.currentData() or "ar"
            view = self.simulator.current_view(language=lang)
            self.last_view = view

            direction = Qt.RightToLeft if view["rtl"] else Qt.LeftToRight
            self.speaker_label.setLayoutDirection(direction)
            self.dialogue_view.setLayoutDirection(direction)
            prog = f"({view['line_index'] + 1}/{max(1, view['total_lines'])})" if not view["finished"] else "(DONE)"
            self.speaker_label.setText(
                f"{view['scene_id']} {prog} — {view['speaker'] or 'Narrator'}"
            )
            self.dialogue_view.setPlainText(view["text"])

            for btn in self._choice_buttons:
                btn.deleteLater()
            self._choice_buttons.clear()
            while self.choices_layout.count():
                item = self.choices_layout.takeAt(0)
                if item.widget() is not None:
                    item.widget().deleteLater()

            if view["choices"]:
                for ch in view["choices"]:
                    tag = f"{ch['label']} -> {ch['target'] or 'END'}"
                    if not ch["valid_target"]:
                        tag += " [BROKEN!]"
                    btn = QPushButton(tag)
                    btn.setLayoutDirection(direction)
                    btn.clicked.connect(lambda checked=False, cid=ch["choice_id"]: self.choose_branch(cid))
                    self.choices_layout.addWidget(btn)
                    self._choice_buttons.append(btn)
            else:
                self.choices_layout.addWidget(QLabel("No branching choices on this line (use Next Line →)."))
            self.choices_layout.addStretch()

            if view["warnings"] or view["broken_targets_hit"]:
                self.warnings_label.setText("WARNINGS: " + " | ".join(view["warnings"]))
                self.warnings_label.setStyleSheet("padding: 6px; border: 1px solid #d18f4b; background: #4a2a12; color: #ffe4c4;")
            else:
                self.warnings_label.setText("PASS · All visited dialogue/choices cleanly localized and linked.")
                self.warnings_label.setStyleSheet("padding: 6px; border: 1px solid #3c7a69; background: #12332a; color: #ccf7ea;")

            self.advance_button.setEnabled(not view["finished"])
            self.flags_text.setPlainText(
                json.dumps(
                    {
                        "flags": view["flags"],
                        "trigger_log": view["trigger_log"],
                        "history": view["history"],
                    },
                    ensure_ascii=False,
                    indent=2,
                )
            )
            return view

    class StoryFlowSimulatorDialog(QDialog):
        """Dialog wrapping StoryFlowSimulatorWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     story_source=None,
                     *,
                     triggers_source=None,
                     start_scene_id: str | None = None,
                     language: str = "ar",
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Interactive Story Cutscene & Branching Dialogue Playtester")
            self.resize(860, 600)
            layout = QVBoxLayout(self)
            self.simulator_widget = StoryFlowSimulatorWidget(
                story_source,
                triggers_source=triggers_source,
                start_scene_id=start_scene_id,
                language=language,
                parent=self,
            )
            layout.addWidget(self.simulator_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class CreatorShortcutsHelpDialog(QDialog):
        """Accessible Keyboard Shortcuts & Theme/Text-Scale reference dialog (F1)."""

        def __init__(self, *, on_toggle_theme=None, on_set_scale=None, parent=None):
            super().__init__(parent)
            self.setWindowTitle("Classic Creator Studio — Keyboard Shortcuts & Accessibility")
            self.resize(700, 440)
            layout = QVBoxLayout(self)
            info = QLabel("Keyboard shortcuts & quick accessibility controls for long EN / AR (RTL) / JA sessions:")
            info.setWordWrap(True)
            layout.addWidget(info)

            self.shortcuts_table = QTableWidget(len(CLASSIC_STUDIO_SHORTCUTS), 3)
            self.shortcuts_table.setHorizontalHeaderLabels(["Shortcut", "Scope", "Action"])
            self.shortcuts_table.setColumnWidth(0, 145)
            self.shortcuts_table.setColumnWidth(1, 110)
            self.shortcuts_table.setColumnWidth(2, 400)
            self.shortcuts_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
            for idx, entry in enumerate(CLASSIC_STUDIO_SHORTCUTS):
                self.shortcuts_table.setItem(idx, 0, QTableWidgetItem(entry["shortcut"]))
                self.shortcuts_table.setItem(idx, 1, QTableWidgetItem(entry["scope"]))
                self.shortcuts_table.setItem(idx, 2, QTableWidgetItem(entry["action"]))
            layout.addWidget(self.shortcuts_table, 1)

            row = QHBoxLayout()
            if callable(on_toggle_theme):
                theme_btn = QPushButton("Toggle Dark / High-Contrast Theme")
                theme_btn.clicked.connect(lambda: on_toggle_theme())
                row.addWidget(theme_btn)
            if callable(on_set_scale):
                for pct in (100, 115, 130):
                    sbtn = QPushButton(f"Scale {pct}%")
                    sbtn.clicked.connect(lambda checked=False, p=pct: on_set_scale(p))
                    row.addWidget(sbtn)
            row.addStretch()
            layout.addLayout(row)

            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class TeamKitPaletteWidget(QWidget):
        """Team Home/Away/GK Kit Palette customizer with live swatches & batch Sprite/Portrait Pack inspector."""

        kitApplied = Signal(dict)

        def __init__(self,
                     project: StudioProject | None = None,
                     asset_root: str | Path = ".",
                     *,
                     team_lineup: dict[str, Any] | None = None,
                     pack_dir: str | Path | None = None,
                     on_apply=None,
                     parent=None):
            super().__init__(parent)
            self._project = project
            self._asset_root = Path(asset_root)
            self._pack_dir = Path(pack_dir) if pack_dir else None
            self._team_lineup = team_lineup
            self._on_apply = on_apply
            self.last_kit_report: dict[str, Any] | None = None
            self.last_asset_report: dict[str, Any] | None = None

            layout = QVBoxLayout(self)

            kit_box = QGroupBox("Team Kit Palette (Home / Away / Goalkeeper / Emblem)")
            kit_layout = QVBoxLayout(kit_box)

            preset_row = QHBoxLayout()
            self.preset_combo = QComboBox()
            for spec in CLASSIC_TEAM_KIT_PRESETS:
                self.preset_combo.addItem(f"{spec['id']} — {spec['label_en']}", spec["id"])
            self.load_preset_button = QPushButton("Load Kit Preset")
            self.load_preset_button.clicked.connect(lambda: self.load_preset_colors())
            self.apply_kit_button = QPushButton("Apply Kit Palette")
            self.apply_kit_button.clicked.connect(lambda: self.apply_kit())
            preset_row.addWidget(QLabel("Preset:"))
            preset_row.addWidget(self.preset_combo, 1)
            preset_row.addWidget(self.load_preset_button)
            preset_row.addWidget(self.apply_kit_button)
            kit_layout.addLayout(preset_row)

            grid = QGridLayout()
            self.color_edits: dict[str, QLineEdit] = {}
            self.pick_buttons: dict[str, QPushButton] = {}
            for idx, (slot_key, label) in enumerate(KIT_PALETTE_SLOTS):
                r, c = divmod(idx, 2)
                fld = QLineEdit()
                fld.setMaximumWidth(105)
                fld.editingFinished.connect(lambda: self.refresh_kit_preview())
                pbtn = QPushButton("Pick")
                pbtn.clicked.connect(lambda checked=False, k=slot_key: self._pick_color(k))
                row_w = QHBoxLayout()
                row_w.addWidget(fld)
                row_w.addWidget(pbtn)
                self.color_edits[slot_key] = fld
                self.pick_buttons[slot_key] = pbtn
                grid.addWidget(QLabel(label), r, c * 2)
                grid.addLayout(row_w, r, c * 2 + 1)
            kit_layout.addLayout(grid)

            swatch_row = QHBoxLayout()
            self.swatch_cards: dict[str, QLabel] = {}
            for card_key, title in (("home", "HOME KIT"), ("away", "AWAY KIT"), ("gk", "GK KIT")):
                card = QLabel(title)
                card.setAlignment(Qt.AlignCenter)
                card.setMinimumHeight(46)
                card.setFrameShape(QFrame.Box)
                swatch_row.addWidget(card, 1)
                self.swatch_cards[card_key] = card
            kit_layout.addLayout(swatch_row)

            self.contrast_label = QLabel("Kit contrast check ready.")
            self.contrast_label.setWordWrap(True)
            self.contrast_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            kit_layout.addWidget(self.contrast_label)
            layout.addWidget(kit_box)

            asset_box = QGroupBox("Portrait & Sprite Override Pack Health Inspector")
            asset_layout = QVBoxLayout(asset_box)
            top_a = QHBoxLayout()
            self.asset_root_edit = QLineEdit(str(self._pack_dir or self._asset_root))
            self.inspect_assets_button = QPushButton("Inspect Sprites & Portraits")
            self.inspect_assets_button.clicked.connect(lambda: self.inspect_assets())
            top_a.addWidget(self.asset_root_edit, 1)
            top_a.addWidget(self.inspect_assets_button)
            asset_layout.addLayout(top_a)

            self.asset_summary_label = QLabel("Asset pack inspection ready.")
            self.asset_summary_label.setWordWrap(True)
            self.asset_summary_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            asset_layout.addWidget(self.asset_summary_label)

            self.asset_table = QTableWidget(0, 5)
            self.asset_table.setHorizontalHeaderLabels(["Status", "Path", "Dimensions", "Format / Alpha", "Referenced"])
            self.asset_table.setColumnWidth(0, 75)
            self.asset_table.setColumnWidth(1, 240)
            self.asset_table.setColumnWidth(2, 100)
            self.asset_table.setColumnWidth(3, 170)
            self.asset_table.setColumnWidth(4, 90)
            self.asset_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
            asset_layout.addWidget(self.asset_table, 1)
            layout.addWidget(asset_box, 1)

            initial_kit = extract_team_kit_palette(project, team_lineup=team_lineup)
            self.load_kit_dict({"preset": initial_kit["preset"], **initial_kit["hex"]})
            self.inspect_assets()

        def _pick_color(self, slot_key: str):
            cur = QColor(self.color_edits[slot_key].text().strip() or "#FFFFFF")
            chosen = QColorDialog.getColor(cur, self, f"Choose {slot_key}")
            if chosen.isValid():
                self.color_edits[slot_key].setText(chosen.name(QColor.HexRgb).upper())
                self.refresh_kit_preview()

        def load_preset_colors(self, preset_id: str | None = None):
            pid = preset_id or (self.preset_combo.currentData() or "nankatsu_blue")
            spec = next((p for p in CLASSIC_TEAM_KIT_PRESETS if p["id"] == pid), CLASSIC_TEAM_KIT_PRESETS[0])
            self.load_kit_dict(spec)
            return self.last_kit_report

        def load_kit_dict(self, kit_config: dict[str, Any] | str):
            report = validate_team_kit_palette(kit_config)
            self.last_kit_report = report
            pidx = self.preset_combo.findData(report["preset"])
            self.preset_combo.setCurrentIndex(max(0, pidx))
            for slot_key, _ in KIT_PALETTE_SLOTS:
                self.color_edits[slot_key].setText(report["hex"][slot_key])
            self.refresh_kit_preview()

        def current_raw_kit(self) -> dict[str, Any]:
            out: dict[str, Any] = {"preset": self.preset_combo.currentData() or "custom"}
            for slot_key, _ in KIT_PALETTE_SLOTS:
                out[slot_key] = self.color_edits[slot_key].text().strip()
            return out

        def refresh_kit_preview(self) -> dict[str, Any] | None:
            try:
                rep = validate_team_kit_palette(self.current_raw_kit())
                self.last_kit_report = rep
            except ValidationError as exc:
                self.contrast_label.setText(f"INVALID COLOR: {exc}")
                self.contrast_label.setStyleSheet("padding: 6px; border: 1px solid #d9534f; background: #4a1919; color: #ffd8dc;")
                return None

            hx = rep["hex"]
            for card_key, p_key, t_key, title in (
                ("home", "home_primary", "home_trim", "HOME"),
                ("away", "away_primary", "away_trim", "AWAY"),
                ("gk", "gk_primary", "gk_trim", "GK"),
            ):
                self.swatch_cards[card_key].setText(f"{title}\n{hx[p_key]} / {hx[t_key]}")
                self.swatch_cards[card_key].setStyleSheet(
                    f"background: {hx[p_key]}; color: {hx[t_key]}; "
                    f"border: 3px solid {hx['emblem_accent']}; font-weight: bold; padding: 6px;"
                )
            if rep["warnings"]:
                self.contrast_label.setText(rep["summary"] + "\n" + " | ".join(rep["warnings"]))
                self.contrast_label.setStyleSheet("padding: 6px; border: 1px solid #d18f4b; background: #4a2a12; color: #ffe4c4;")
            else:
                self.contrast_label.setText(rep["summary"])
                self.contrast_label.setStyleSheet("padding: 6px; border: 1px solid #3c7a69; background: #12332a; color: #ccf7ea;")
            return rep

        def apply_kit(self) -> dict[str, Any] | None:
            rep = self.refresh_kit_preview()
            if rep is None:
                return None
            payload = {
                "kit": rep,
                "kit_config": self.current_raw_kit(),
            }
            if self._project is not None:
                applied = apply_team_kit_palette_to_project(
                    self._project,
                    self.current_raw_kit(),
                    team_lineup=self._team_lineup,
                )
                payload["applied"] = applied
                self._team_lineup = applied["team_lineup"]
            self.kitApplied.emit(payload)
            if callable(self._on_apply):
                self._on_apply(payload)
            return payload

        def inspect_assets(self,
                           project: StudioProject | None = None,
                           asset_root: str | Path | None = None,
                           pack_dir: str | Path | None = None) -> dict[str, Any]:
            eff_project = project if project is not None else self._project
            eff_root = Path(asset_root) if asset_root is not None else self._asset_root
            edit_txt = self.asset_root_edit.text().strip()
            eff_pack = Path(pack_dir) if pack_dir is not None else (Path(edit_txt) if edit_txt and Path(edit_txt).is_dir() else self._pack_dir)
            report = inspect_custom_sprite_portrait_pack(eff_project, eff_root, pack_dir=eff_pack)
            self.last_asset_report = report
            self.asset_summary_label.setText(report["formatted_report"])
            if report["error_count"] > 0:
                self.asset_summary_label.setStyleSheet("padding: 6px; border: 1px solid #d9534f; background: #4a1919; color: #ffd8dc;")
            elif report["warning_count"] > 0:
                self.asset_summary_label.setStyleSheet("padding: 6px; border: 1px solid #d18f4b; background: #4a2a12; color: #ffe4c4;")
            else:
                self.asset_summary_label.setStyleSheet("padding: 6px; border: 1px solid #3c7a69; background: #12332a; color: #ccf7ea;")

            rows = report["assets"]
            self.asset_table.setRowCount(len(rows))
            for ridx, a in enumerate(rows):
                fmt = f"ct={a['color_type']} {'idx' if a['indexed'] else 'rgb'} {'alpha' if a['transparent'] else 'opaque'}"
                vals = (
                    a["status"],
                    a["path"],
                    f"{a['width']}x{a['height']}",
                    fmt,
                    "yes" if a["referenced"] else "ORPHAN",
                )
                for cidx, v in enumerate(vals):
                    self.asset_table.setItem(ridx, cidx, QTableWidgetItem(v))
            return report

    class TeamKitPaletteDialog(QDialog):
        """Dialog wrapping TeamKitPaletteWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     project: StudioProject | None = None,
                     asset_root: str | Path = ".",
                     *,
                     team_lineup: dict[str, Any] | None = None,
                     pack_dir: str | Path | None = None,
                     on_apply=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Team Kit Palette Customizer & Sprite/Portrait Pack Inspector")
            self.resize(900, 660)
            layout = QVBoxLayout(self)
            self.kit_widget = TeamKitPaletteWidget(
                project,
                asset_root,
                team_lineup=team_lineup,
                pack_dir=pack_dir,
                on_apply=on_apply,
                parent=self,
            )
            layout.addWidget(self.kit_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class CampaignBracketWidget(QWidget):
        """Campaign Stage Progression & Bracket Designer widget with graph cycle/reachability validation."""

        bracketApplied = Signal(dict)

        def __init__(self, stages=None, *, on_apply=None, parent=None):
            super().__init__(parent)
            self._on_apply = on_apply
            self._stages: dict[int, dict[str, Any]] = {}
            self.last_validation: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            top = QHBoxLayout()
            self.load_default_button = QPushButton("Load 5-Stage Classic Bracket")
            self.load_default_button.clicked.connect(lambda: self.load_stages(CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))
            self.validate_button = QPushButton("Validate Bracket Graph")
            self.validate_button.clicked.connect(lambda: self.validate_bracket())
            self.apply_button = QPushButton("Apply Bracket to Workspace")
            self.apply_button.clicked.connect(lambda: self.apply_bracket())
            top.addWidget(self.load_default_button)
            top.addWidget(self.validate_button)
            top.addWidget(self.apply_button)
            top.addStretch()
            layout.addLayout(top)

            form = QHBoxLayout()
            self.stage_id_spin = QSpinBox()
            self.stage_id_spin.setRange(0, 33)
            self.opp_team_spin = QSpinBox()
            self.opp_team_spin.setRange(0, 63)
            self.rival_en_edit = QLineEdit("Shutetsu")
            self.rival_ar_edit = QLineEdit("شوتيتسو")
            self.rival_ar_edit.setLayoutDirection(Qt.RightToLeft)
            self.rival_ja_edit = QLineEdit("修哲小")
            self.diff_combo = QComboBox()
            for d in ("original", "story", "hard", "custom"):
                self.diff_combo.addItem(d, d)
            self.unlock_cond_edit = QLineEdit("win_previous")
            self.prereq_spin = QSpinBox()
            self.prereq_spin.setRange(-1, 33)
            self.prereq_spin.setValue(-1)
            self.add_stage_button = QPushButton("Add / Update Stage")
            self.add_stage_button.clicked.connect(lambda: self.add_or_update_stage())
            self.remove_stage_button = QPushButton("Remove Stage")
            self.remove_stage_button.clicked.connect(lambda: self.remove_selected_stage())

            for lbl, w in (
                ("Stage", self.stage_id_spin),
                ("Opp", self.opp_team_spin),
                ("EN", self.rival_en_edit),
                ("AR", self.rival_ar_edit),
                ("JA", self.rival_ja_edit),
                ("Diff", self.diff_combo),
                ("Cond", self.unlock_cond_edit),
                ("Prereq (-1=root)", self.prereq_spin),
            ):
                form.addWidget(QLabel(lbl))
                form.addWidget(w)
            form.addWidget(self.add_stage_button)
            form.addWidget(self.remove_stage_button)
            layout.addLayout(form)

            self.stage_tree = QTreeWidget()
            self.stage_tree.setHeaderLabels([
                "Stage", "Opp", "Rival (EN / AR / JA)", "Difficulty", "Unlock", "Prereq", "Reachable"
            ])
            self.stage_tree.setColumnWidth(0, 65)
            self.stage_tree.setColumnWidth(1, 55)
            self.stage_tree.setColumnWidth(2, 260)
            self.stage_tree.setColumnWidth(3, 85)
            self.stage_tree.setColumnWidth(4, 110)
            self.stage_tree.setColumnWidth(5, 70)
            layout.addWidget(self.stage_tree, 1)

            self.status_label = QLabel("Campaign schedule ready.")
            self.status_label.setWordWrap(True)
            self.status_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.status_label)

            self.load_stages(stages if stages else CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)

        def load_stages(self, stages):
            self._stages.clear()
            for st in (stages or ()):
                self._stages[int(st["stage_id"])] = copy.deepcopy(dict(st))
            return self.validate_bracket()

        def stages_list(self) -> list[dict[str, Any]]:
            return [copy.deepcopy(self._stages[k]) for k in sorted(self._stages)]

        def add_or_update_stage(self):
            sid = int(self.stage_id_spin.value())
            pre = int(self.prereq_spin.value())
            self._stages[sid] = {
                "stage_id": sid,
                "opponent_team_id": int(self.opp_team_spin.value()),
                "rival_name": {
                    "en": self.rival_en_edit.text().strip() or f"Rival {sid}",
                    "ar": self.rival_ar_edit.text().strip() or f"منافس {sid}",
                    "ja": self.rival_ja_edit.text().strip() or f"ライバル{sid}",
                },
                "difficulty_preset": self.diff_combo.currentData() or "original",
                "unlock_condition": self.unlock_cond_edit.text().strip() or ("start" if pre < 0 else "win_previous"),
                "unlock_after_stage_id": None if pre < 0 else pre,
                "half_length_ticks": 180,
                "tie_policy": "extra_time_and_penalties",
                "cutscene_id": "",
            }
            return self.validate_bracket()

        def remove_selected_stage(self):
            item = self.stage_tree.currentItem()
            if item is not None:
                sid = item.data(0, Qt.UserRole)
                self._stages.pop(sid, None)
            else:
                self._stages.pop(int(self.stage_id_spin.value()), None)
            if self._stages:
                return self.validate_bracket()
            self.stage_tree.clear()
            self.last_validation = None
            return None

        def validate_bracket(self) -> dict[str, Any]:
            report = validate_campaign_schedule_graph(self.stages_list())
            self.last_validation = report
            reachable_set = set(report["reachable_ids"])
            self.stage_tree.clear()
            for st in report["stages"]:
                rn = st["rival_name"]
                rival_disp = f"{rn['en']} / {rn['ar']} / {rn['ja']}"
                pre_disp = "root" if st["unlock_after_stage_id"] is None else f"#{st['unlock_after_stage_id']}"
                row = QTreeWidgetItem(self.stage_tree, [
                    f"#{st['stage_id']}",
                    str(st["opponent_team_id"]),
                    rival_disp,
                    st["difficulty_preset"],
                    st["unlock_condition"],
                    pre_disp,
                    "YES" if st["stage_id"] in reachable_set else "NO",
                ])
                row.setData(0, Qt.UserRole, st["stage_id"])
            self.status_label.setText(report["formatted_report"])
            if report["valid"]:
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #3c7a69; background: #12332a; color: #ccf7ea;")
            else:
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #d9534f; background: #4a1919; color: #ffd8dc;")
            return report

        def apply_bracket(self) -> dict[str, Any] | None:
            report = self.validate_bracket()
            if not report["valid"]:
                return None
            payload = {
                "stages": report["stages"],
                "stage_overrides": report["stage_overrides"],
                "report": report,
            }
            self.bracketApplied.emit(payload)
            if callable(self._on_apply):
                self._on_apply(payload)
            return payload

    class CampaignBracketDialog(QDialog):
        """Dialog wrapping CampaignBracketWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self, stages=None, *, on_apply=None, parent=None):
            super().__init__(parent)
            self.setWindowTitle("Campaign Stage Schedule & Bracket Designer")
            self.resize(980, 560)
            layout = QVBoxLayout(self)
            self.bracket_widget = CampaignBracketWidget(stages, on_apply=on_apply, parent=self)
            layout.addWidget(self.bracket_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class ArabicCsvMergeWizardWidget(QWidget):
        """Safe incremental UTF-8/BOM Arabic Dub & Review CSV merge preview & apply widget."""

        mergeApplied = Signal(dict)

        def __init__(self,
                     base_csv: str | Path | None = None,
                     external_csv: str | Path | None = None,
                     *,
                     preserve_existing_approved: bool = True,
                     on_applied=None,
                     parent=None):
            super().__init__(parent)
            self._on_applied = on_applied
            self.last_report: dict[str, Any] | None = None

            layout = QVBoxLayout(self)
            form = QFormLayout()

            base_row = QHBoxLayout()
            self.base_csv_edit = QLineEdit(str(base_csv or default_arabic_moves_review_csv_path()))
            self.browse_base_button = QPushButton("Browse Target…")
            self.browse_base_button.clicked.connect(lambda: self._browse_file(self.base_csv_edit, "Select Target Arabic CSV"))
            base_row.addWidget(self.base_csv_edit, 1)
            base_row.addWidget(self.browse_base_button)
            form.addRow("Target Studio CSV", base_row)

            ext_row = QHBoxLayout()
            self.external_csv_edit = QLineEdit(str(external_csv or ""))
            self.external_csv_edit.setPlaceholderText("Path to external translator UTF-8/UTF-8-BOM CSV…")
            self.browse_ext_button = QPushButton("Browse External…")
            self.browse_ext_button.clicked.connect(lambda: self._browse_file(self.external_csv_edit, "Select External Translator CSV"))
            ext_row.addWidget(self.external_csv_edit, 1)
            ext_row.addWidget(self.browse_ext_button)
            form.addRow("External Translator CSV", ext_row)
            layout.addLayout(form)

            opts = QHBoxLayout()
            self.preserve_approved_check = QCheckBox("Preserve existing approved Arabic strings (skip conflicting overwrites)")
            self.preserve_approved_check.setChecked(preserve_existing_approved)
            self.preview_button = QPushButton("Preview Merge")
            self.preview_button.clicked.connect(lambda: self.preview_merge())
            self.apply_button = QPushButton("Apply Merge (Creates Backup)")
            self.apply_button.clicked.connect(lambda: self.apply_merge())
            opts.addWidget(self.preserve_approved_check, 1)
            opts.addWidget(self.preview_button)
            opts.addWidget(self.apply_button)
            layout.addLayout(opts)

            self.status_label = QLabel("Select target and external CSVs, then click Preview Merge.")
            self.status_label.setWordWrap(True)
            self.status_label.setStyleSheet("padding: 6px; border: 1px solid #385366; background: #0e1c29;")
            layout.addWidget(self.status_label)

            self.diff_table = QTableWidget(0, 5)
            self.diff_table.setHorizontalHeaderLabels(["Status", "ID", "Current Approved", "Incoming External", "Note / Guard"])
            self.diff_table.setColumnWidth(0, 145)
            self.diff_table.setColumnWidth(1, 140)
            self.diff_table.setColumnWidth(2, 180)
            self.diff_table.setColumnWidth(3, 180)
            self.diff_table.setColumnWidth(4, 240)
            self.diff_table.setEditTriggers(QAbstractItemView.NoEditTriggers)
            layout.addWidget(self.diff_table, 1)

            if base_csv and external_csv and Path(base_csv).is_file() and Path(external_csv).is_file():
                self.preview_merge()

        def _browse_file(self, target_edit: QLineEdit, title: str):
            chosen, _ = QFileDialog.getOpenFileName(self, title, target_edit.text() or ".", "CSV (*.csv)")
            if chosen:
                target_edit.setText(chosen)

        def _run_merge(self, *, apply: bool) -> dict[str, Any] | None:
            base = self.base_csv_edit.text().strip()
            ext = self.external_csv_edit.text().strip()
            try:
                res = preview_and_merge_arabic_review_csv(
                    base,
                    ext,
                    preserve_existing_approved=self.preserve_approved_check.isChecked(),
                    apply=apply,
                    backup_before_write=True,
                )
            except (ValidationError, OSError) as exc:
                self.status_label.setText(f"BLOCKED: {exc}")
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #d9534f; background: #4a1919; color: #ffd8dc;")
                self.apply_button.setEnabled(False)
                self.last_report = {"ok": False, "applied": False, "error": str(exc)}
                return None

            self.last_report = res
            self.status_label.setText(res["formatted_report"])
            if not res["ok"]:
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #d9534f; background: #4a1919; color: #ffd8dc;")
            elif res["warnings"] or res["conflicts"]:
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #d18f4b; background: #4a2a12; color: #ffe4c4;")
            else:
                self.status_label.setStyleSheet("padding: 6px; border: 1px solid #3c7a69; background: #12332a; color: #ccf7ea;")
            self.apply_button.setEnabled(bool(res["ok"]))

            rows_view = list(res["changes"]) + list(res["conflicts"])
            for err in res["blocking_errors"]:
                rows_view.append({
                    "status": f"ERROR:{err['code']}",
                    "id": err["id"],
                    "current": "",
                    "incoming": "",
                    "note": err["message"],
                })
            self.diff_table.setRowCount(len(rows_view))
            for ridx, item_row in enumerate(rows_view):
                for cidx, k in enumerate(("status", "id", "current", "incoming", "note")):
                    cell = QTableWidgetItem(str(item_row.get(k, "")))
                    if cidx in (2, 3):
                        cell.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                    self.diff_table.setItem(ridx, cidx, cell)

            if res["applied"]:
                self.mergeApplied.emit(res)
                if callable(self._on_applied):
                    self._on_applied(res)
            return res

        def preview_merge(self) -> dict[str, Any] | None:
            return self._run_merge(apply=False)

        def apply_merge(self) -> dict[str, Any] | None:
            return self._run_merge(apply=True)

    class ArabicCsvMergeWizardDialog(QDialog):
        """Dialog wrapping ArabicCsvMergeWizardWidget cleanly for Studio & Rebirth Editor."""

        def __init__(self,
                     base_csv: str | Path | None = None,
                     external_csv: str | Path | None = None,
                     *,
                     preserve_existing_approved: bool = True,
                     on_applied=None,
                     parent=None):
            super().__init__(parent)
            self.setWindowTitle("Safe Incremental Arabic Dub CSV Merge Wizard")
            self.resize(940, 560)
            layout = QVBoxLayout(self)
            self.merge_widget = ArabicCsvMergeWizardWidget(
                base_csv,
                external_csv,
                preserve_existing_approved=preserve_existing_approved,
                on_applied=on_applied,
                parent=self,
            )
            layout.addWidget(self.merge_widget, 1)
            buttons = QDialogButtonBox(QDialogButtonBox.Close)
            buttons.rejected.connect(self.reject)
            layout.addWidget(buttons)

    class CreatorStudioWindow(QMainWindow):
        def __init__(self, controller, asset_root):
            super().__init__()
            self.controller, self.asset_root = controller, asset_root.absolute()
            self.saved_asset_root = self.asset_root.resolve()
            self.project_path = None
            self.baseline_bundle = None
            self.saved_revision = controller.revision
            self.resize(1200, 870)
            self.setMinimumSize(880, 650)
            self.tabs = QTabWidget()
            self.scene_tab = SceneBuilderTab(self)
            self.character_tab = CharacterManagerTab(self)
            self.script_tab = ScriptEditorTab(self)
            self.exporter_tab = ModExporterTab(self)
            self.lineup_tab = LineupTacticsTab(self)
            self.arabic_review_tab = ArabicDubReviewTab(self)
            self.audio_pack_tab = AudioPackTab(self)
            for page, title in ((self.scene_tab, "Scene Builder"), (self.character_tab, "Character Asset Manager"),
                                (self.script_tab, "Script & Logic Editor"), (self.exporter_tab, "Mod Pack Exporter"),
                                (self.lineup_tab, "Team Lineup & Tactics"),
                                (self.arabic_review_tab, "Arabic Dub Review"),
                                (self.audio_pack_tab, "Audio Pack")):
                self.tabs.addTab(page, title)
            self.setCentralWidget(self.tabs)
            menu = self.menuBar().addMenu("Project")
            for title, shortcut, action in (("New", "Ctrl+N", self.new_project),
                                            ("New From Template…", "", self.new_from_template),
                                            ("Template Gallery…", "", self.open_template_gallery),
                                            ("Open…", "Ctrl+O", self.open_project),
                                            ("Import Classic Mod…", "", self.import_classic_mod),
                                            ("Import / Load Exported Pack…", "", self.load_exported_mod_pack),
                                            ("Classic Mod Wizard…", "", self.open_classic_mod_wizard),
                                            ("Search Mod Workspace…", "Ctrl+F", self.open_workspace_search),
                                            ("Rules & Campaign Preset Inspector…", "", self.open_rules_campaign_inspector),
                                            ("Mod Diff / Change Summary…", "", self.open_mod_diff_summary),
                                            ("Snapshot Diff / Selective Restore…", "", self.open_snapshot_diff_restore),
                                            ("Export Shareable Package…", "", self.export_shareable_package),
                                            ("Import Shareable Package…", "", self.import_shareable_package),
                                            ("Arabic Dub Batch Sync…", "", self.open_arabic_dub_batch_sync),
                                            ("Incremental Arabic CSV Merge Wizard…", "", self.open_arabic_csv_merge_wizard),
                                            ("Story Branch Flowchart…", "", self.open_story_flowchart),
                                            ("Story Cutscene Playtest Simulator…", "", self.open_story_simulator),
                                            ("Formation / Starting-XI Swap…", "", self.open_formation_editor),
                                            ("Campaign Stage Bracket Designer…", "", self.open_campaign_bracket_designer),
                                            ("Team Kit Palette & Asset Inspector…", "", self.open_team_kit_palette_customizer),
                                            ("Special-Move Balance Tuner…", "", self.open_move_balance_tuner),
                                            ("Trilingual Heatmap…", "", self.open_trilingual_heatmap),
                                            ("Modder Preflight Checklist…", "", self.open_preflight_dashboard),
                                            ("Workspace Recovery Audit & Quick-Fix", "", lambda: self.run_recovery_audit(apply_fixes=True)),
                                            ("Headless Host Smoke Verify", "", self.run_host_smoke_verify),
                                            ("Generate Mod Release Summary (MD)…", "", self.generate_mod_release_summary),
                                            ("Compare Classic vs Custom Balance Pacing", "", self.compare_mod_balance_pacing),
                                            ("Clone Starter Kit to Workspace…", "", self.clone_starter_workspace),
                                            ("Export Audit Report…", "", self.export_audit_report),
                                            ("Restore File Backup…", "", self.restore_backup_for_file),
                                            ("Save", "Ctrl+S", self.save), ("Save As…", "Ctrl+Shift+S", self.save_as)):
                item = QAction(title, self)
                if shortcut:
                    item.setShortcut(shortcut)
                item.triggered.connect(lambda checked=False, callback=action: callback())
                menu.addAction(item)
            self.workspace_search_toolbar = QToolBar("Workspace Quick Search")
            self.workspace_search_toolbar.setMovable(False)
            self.workspace_search_edit = QLineEdit()
            self.workspace_search_edit.setPlaceholderText("Quick search EN/AR/JA or ID (Ctrl+F)…")
            self.workspace_search_edit.setMaximumWidth(320)
            self.workspace_search_edit.returnPressed.connect(lambda: self.open_workspace_search(self.workspace_search_edit.text()))
            self.workspace_search_button = QPushButton("Search Workspace…")
            self.workspace_search_button.clicked.connect(lambda: self.open_workspace_search(self.workspace_search_edit.text()))
            self.rules_inspector_toolbar_button = QPushButton("Rules & Presets…")
            self.rules_inspector_toolbar_button.clicked.connect(lambda: self.open_rules_campaign_inspector())
            self.workspace_search_toolbar.addWidget(QLabel(" Search: "))
            self.workspace_search_toolbar.addWidget(self.workspace_search_edit)
            self.workspace_search_toolbar.addWidget(self.workspace_search_button)
            self.workspace_search_toolbar.addWidget(self.rules_inspector_toolbar_button)
            self.addToolBar(self.workspace_search_toolbar)
            self.ui_theme = "dark"
            self.ui_font_scale = 100
            view_menu = self.menuBar().addMenu("View")
            for vtitle, vshort, vcb in (
                ("Keyboard Shortcuts & Help…", "F1", self.open_shortcuts_help),
                ("Theme: Classic Dark", "", lambda: self.set_studio_theme("dark")),
                ("Theme: High Contrast", "", lambda: self.set_studio_theme("high_contrast")),
                ("Toggle Dark / High Contrast", "Ctrl+Shift+T", self.toggle_studio_theme),
                ("Text Scale: 100% (Reset)", "Ctrl+0", lambda: self.set_ui_font_scale(100)),
                ("Text Scale: 115%", "", lambda: self.set_ui_font_scale(115)),
                ("Text Scale: 130%", "", lambda: self.set_ui_font_scale(130)),
                ("Increase Text Scale", "Ctrl+=", lambda: self.adjust_ui_font_scale(10)),
                ("Decrease Text Scale", "Ctrl+-", lambda: self.adjust_ui_font_scale(-10)),
            ):
                vact = QAction(vtitle, self)
                if vshort:
                    vact.setShortcut(vshort)
                vact.triggered.connect(lambda checked=False, cb=vcb: cb())
                view_menu.addAction(vact)
            self._tab_shortcuts = []
            for tab_idx in range(self.tabs.count()):
                sc = QShortcut(QKeySequence(f"Ctrl+{tab_idx + 1}"), self)
                sc.activated.connect(lambda idx=tab_idx: self.tabs.setCurrentIndex(idx))
                self._tab_shortcuts.append(sc)
            self.statusBar().showMessage("Classic Creator Studio · save includes pending form edits · authoring preview")
            self.apply_ui_preferences()
            self.refresh()

        def update_title(self):
            dirty = " *" if self.saved_revision != self.controller.revision or self.has_pending_edits() else ""
            self.setWindowTitle(f"Classic Creator Studio — {self.project_path.name if self.project_path else 'Untitled'}{dirty}")

        def refresh(self):
            for page in (self.scene_tab, self.character_tab, self.script_tab,
                         self.exporter_tab, self.lineup_tab, self.arabic_review_tab,
                         self.audio_pack_tab):
                page.refresh()
            self.update_title()

        def load_mod_bundle(self, bundle):
            project = bundle["project"] if isinstance(bundle, dict) else bundle
            extras = bundle if isinstance(bundle, dict) else (getattr(project, "_mod_extras", None) or {})
            baseline_project = StudioProject.from_dict(project.to_dict())
            if getattr(project, "_staged_assets", None):
                object.__setattr__(baseline_project, "_staged_assets", dict(project._staged_assets))
            self.baseline_bundle = {
                "project": baseline_project,
                "team_lineup": copy.deepcopy(extras.get("team_lineup")),
                "rules_config": copy.deepcopy(extras.get("rules_config")),
                "stage_overrides": copy.deepcopy(extras.get("stage_overrides")),
                "shader_preset": copy.deepcopy(extras.get("shader_preset")),
                "synth_audio_cues": copy.deepcopy(extras.get("synth_audio_cues")),
                "audio_routes": copy.deepcopy(extras.get("audio_routes")),
            }
            self.replace_project(project)
            self.lineup_tab.apply_extras(
                extras.get("team_lineup"),
                extras.get("rules_config"),
                extras.get("stage_overrides"),
            )
            self.exporter_tab.apply_extras(
                extras.get("shader_preset"),
                extras.get("synth_audio_cues"),
                extras.get("audio_routes"),
            )
            self.audio_pack_tab.apply_routes(
                extras.get("audio_routes"),
                synth_audio_cues=extras.get("synth_audio_cues"),
            )
            self.exporter_tab.campaign_bracket_stages = copy.deepcopy(extras.get("campaign_bracket") or [])
            if extras.get("source_dir") and Path(str(extras["source_dir"])).is_dir():
                self.exporter_tab.last_exported_pack = Path(str(extras["source_dir"]))
            csv_refs = extras.get("arabic_csv_refs") or {}
            rev_csv = csv_refs.get("review_csv")
            dub_csv = csv_refs.get("dub_template_csv")
            if rev_csv and Path(str(rev_csv)).is_file():
                self.arabic_review_tab.review_widget.load_csv(rev_csv)
            if dub_csv and Path(str(dub_csv)).is_file():
                self.arabic_review_tab.review_widget.refresh_readiness(dub_template_path=dub_csv)
                self.arabic_review_tab._refresh_fit_summary()

        def new_from_template(self, template_id=None):
            if not template_id or isinstance(template_id, bool):
                choices = list(STARTER_PROJECT_TEMPLATES.keys())
                chosen, ok = QInputDialog.getItem(self, "New From Template", "Starter template", choices, 0, False)
                if not ok:
                    return None
                template_id = chosen
            return self.exporter_tab.load_starter_template(template_id)

        def import_classic_mod(self, folder=None):
            return self.exporter_tab.import_classic_mod(folder)

        def load_exported_mod_pack(self, folder=None):
            return self.exporter_tab.load_exported_mod_pack(folder)

        def open_classic_mod_wizard(self, output_dir=None, *, launch=False, dry_run=False, runner=None):
            return self.exporter_tab.open_mod_wizard(
                output_dir=output_dir, launch=launch, dry_run=dry_run, runner=runner
            )

        def open_template_gallery(self, preset_id=None, dest_dir=None, *, dry_run=False):
            return self.exporter_tab.open_template_gallery(
                preset_id=preset_id, dest_dir=dest_dir, dry_run=dry_run
            )

        def open_mod_diff_summary(self, mod_dir=None, baseline_dir=None, *, dry_run=False):
            return self.exporter_tab.open_mod_diff_summary(
                mod_dir=mod_dir, baseline_dir=baseline_dir, dry_run=dry_run
            )

        def export_shareable_package(self, source_dir=None, out_path=None, *, format: str = "zip", dry_run=False):
            return self.exporter_tab.export_shareable_package(
                source_dir=source_dir, out_path=out_path, format=format, dry_run=dry_run
            )

        def import_shareable_package(self, pkg_path=None, dest_dir=None, *, dry_run=False):
            return self.exporter_tab.import_shareable_package(
                pkg_path=pkg_path, dest_dir=dest_dir, dry_run=dry_run
            )

        def open_arabic_dub_batch_sync(self, mod_pack_dir=None, *, dub_template_path=None, dry_run=False, apply=True):
            return self.arabic_review_tab.open_batch_sync(
                mod_pack_dir=mod_pack_dir, dub_template_path=dub_template_path, dry_run=dry_run, apply=apply
            )

        def open_arabic_csv_merge_wizard(self,
                                         base_csv=None,
                                         external_csv=None,
                                         *,
                                         preserve_existing_approved: bool = True,
                                         show: bool = True):
            return self.arabic_review_tab.open_merge_csv_wizard(
                base_csv=base_csv,
                external_csv=external_csv,
                preserve_existing_approved=preserve_existing_approved,
                show=show,
            )

        def open_story_flowchart(self, story_source=None, *, show: bool = True):
            return self.scene_tab.open_story_flowchart(story_source, show=show)

        def _apply_formation_swap_to_lineup_tab(self, lineup: dict[str, Any]):
            self.lineup_tab.include_lineup.setChecked(True)
            self.lineup_tab.apply_extras(
                lineup,
                self.lineup_tab.rules_config(),
                self.lineup_tab.stage_overrides(),
            )
            self.update_title()

        def open_formation_editor(self, lineup=None, *, show: bool = True):
            current = (
                lineup
                if lineup is not None and not isinstance(lineup, bool)
                else self.lineup_tab.build_lineup_dict()
            )
            default_roster = self.exporter_tab.last_exported_pack or self.asset_root
            if getattr(self, "_formation_dialog", None) is None:
                self._formation_dialog = FormationSwapDialog(
                    current,
                    project=self.controller.project,
                    default_roster_path=default_roster,
                    on_lineup_changed=self._apply_formation_swap_to_lineup_tab,
                    parent=self,
                )
            else:
                self._formation_dialog.pitch_widget.set_lineup(
                    current, project=self.controller.project, emit=False
                )
            if show:
                self._formation_dialog.show()
                self._formation_dialog.raise_()
            return self._formation_dialog

        def _jump_from_trilingual_heatmap(self, gap: dict[str, Any]):
            tab_target = gap.get("tab_target", "")
            item_id = str(gap.get("item_id", ""))
            if tab_target == "Scene Builder":
                self.tabs.setCurrentWidget(self.scene_tab)
                self.scene_tab.select_scene_by_id(item_id)
            elif tab_target == "Character Asset Manager":
                self.tabs.setCurrentWidget(self.character_tab)
                self.character_tab.select_character_by_id(item_id)
            elif tab_target == "Arabic Dub Review":
                self.tabs.setCurrentWidget(self.arabic_review_tab)
                self.arabic_review_tab.review_widget.select_row(item_id)
            elif tab_target == "Team Lineup & Tactics":
                self.tabs.setCurrentWidget(self.lineup_tab)
            elif tab_target == "Mod Pack Exporter":
                self.tabs.setCurrentWidget(self.exporter_tab)

        def open_trilingual_heatmap(self,
                                    mod_dir: str | Path | None = None,
                                    *,
                                    review_rows=None,
                                    dub_template_rows=None,
                                    show: bool = True):
            eff_dir = mod_dir or self.exporter_tab.last_exported_pack or (
                self.asset_root if (self.asset_root / "manifest.json").is_file() else None
            )
            eff_review = review_rows if review_rows is not None else self.arabic_review_tab.review_widget.rows()
            if getattr(self, "_heatmap_dialog", None) is None:
                self._heatmap_dialog = TrilingualHeatmapDialog(
                    self.controller.project,
                    mod_dir=eff_dir,
                    review_rows=eff_review,
                    dub_template_rows=dub_template_rows,
                    on_jump_to_gap=self._jump_from_trilingual_heatmap,
                    parent=self,
                )
            else:
                self._heatmap_dialog.heatmap_widget.refresh_analysis(
                    self.controller.project,
                    mod_dir=eff_dir,
                    review_rows=eff_review,
                    dub_template_rows=dub_template_rows,
                )
            if show:
                self._heatmap_dialog.show()
                self._heatmap_dialog.raise_()
            return self._heatmap_dialog

        def open_move_balance_tuner(self, *, show: bool = True):
            default_roster = self.exporter_tab.last_exported_pack or self.asset_root
            if getattr(self, "_balance_dialog", None) is None:
                self._balance_dialog = SpecialMoveBalanceDialog(
                    project=self.controller.project,
                    default_roster_path=default_roster,
                    parent=self,
                )
            if show:
                self._balance_dialog.show()
                self._balance_dialog.raise_()
            return self._balance_dialog

        def export_audit_report(self, mod_dir=None, out_path=None):
            return self.exporter_tab.export_audit_report(mod_dir=mod_dir, out_path=out_path)

        def _jump_from_preflight(self, chk: dict[str, Any]):
            tab_target = chk.get("tab_target", "")
            item_id = str(chk.get("jump_item_id", "") or "")
            if tab_target == "Scene Builder":
                self.tabs.setCurrentWidget(self.scene_tab)
                if item_id:
                    self.scene_tab.select_scene_by_id(item_id)
            elif tab_target == "Character Asset Manager":
                self.tabs.setCurrentWidget(self.character_tab)
                if item_id:
                    self.character_tab.select_character_by_id(item_id)
            elif tab_target == "Arabic Dub Review":
                self.tabs.setCurrentWidget(self.arabic_review_tab)
                if item_id:
                    self.arabic_review_tab.review_widget.select_row(item_id)
            elif tab_target == "Audio Pack":
                self.tabs.setCurrentWidget(self.audio_pack_tab)
            elif tab_target == "Team Lineup & Tactics":
                self.tabs.setCurrentWidget(self.lineup_tab)
            else:
                self.tabs.setCurrentWidget(self.exporter_tab)

        def open_preflight_dashboard(self, mod_dir=None, *, show: bool = True):
            eff_dir = mod_dir or self.exporter_tab.last_exported_pack or (
                self.asset_root if (self.asset_root / "manifest.json").is_file() else None
            )
            eff_review = self.arabic_review_tab.review_widget.rows()
            lineup = self.lineup_tab.lineup_config()
            rules = self.lineup_tab.rules_config()
            stages = self.lineup_tab.stage_overrides()
            if getattr(self, "_preflight_dialog", None) is None:
                self._preflight_dialog = ModPreflightDialog(
                    self.controller.project,
                    mod_dir=eff_dir,
                    asset_root=self.asset_root,
                    team_lineup=lineup,
                    rules_config=rules,
                    stage_overrides=stages,
                    review_rows=eff_review,
                    on_fix_check=self._jump_from_preflight,
                    on_clone_workspace=self.clone_starter_workspace,
                    parent=self,
                )
            else:
                self._preflight_dialog.preflight_widget.refresh_preflight(
                    self.controller.project,
                    mod_dir=eff_dir,
                    asset_root=self.asset_root,
                    team_lineup=lineup,
                    rules_config=rules,
                    stage_overrides=stages,
                    review_rows=eff_review,
                )
            if show:
                self._preflight_dialog.show()
                self._preflight_dialog.raise_()
            return self._preflight_dialog

        def clone_starter_workspace(self,
                                    dest_dir=None,
                                    *,
                                    project_name: str | None = None,
                                    preset_id: str = "classic_arabic_dub_kit",
                                    dry_run: bool = False):
            target = dest_dir
            if target is None or isinstance(target, bool):
                chosen = QFileDialog.getExistingDirectory(self, "Choose empty parent folder for Starter Workspace")
                if not chosen:
                    return None
                target = str(Path(chosen) / "classic_mod_workspace")
            name = project_name
            if name is None and not dry_run and (dest_dir is None or isinstance(dest_dir, bool)):
                entered, ok = QInputDialog.getText(self, "Clone Starter Kit", "Workspace mod title (EN):", text="My Classic Mod")
                if not ok:
                    return None
                name = entered
            res = clone_starter_kit_workspace(target, project_name=name, preset_id=preset_id)
            self.load_mod_bundle(res["bundle"])
            self.asset_root = Path(res["dest_dir"]).resolve()
            self.saved_asset_root = self.asset_root
            self.exporter_tab.asset_root_field.setText(res["dest_dir"])
            self.exporter_tab.output_field.setText(res["dest_dir"])
            self.exporter_tab.last_exported_pack = Path(res["dest_dir"])
            if Path(res["review_csv"]).is_file():
                self.arabic_review_tab.review_widget.load_csv(res["review_csv"])
            if getattr(self, "_preflight_dialog", None) is not None:
                self._preflight_dialog.preflight_widget.refresh_preflight(
                    res["bundle"]["project"],
                    mod_dir=res["dest_dir"],
                    asset_root=res["dest_dir"],
                    review_rows=self.arabic_review_tab.review_widget.rows(),
                )
            self.statusBar().showMessage(f"Cloned starter workspace -> {res['dest_dir']}")
            return res

        def open_snapshot_diff_restore(self, current_dir=None, reference_dir=None, *, show: bool = True):
            cur = current_dir or self.exporter_tab.last_exported_pack or (
                self.asset_root if (self.asset_root / "manifest.json").is_file() else None
            )
            if getattr(self, "_snapshot_diff_dialog", None) is None:
                self._snapshot_diff_dialog = SnapshotDiffRestoreDialog(cur, reference_dir, parent=self)
            elif cur is not None:
                self._snapshot_diff_dialog.diff_widget.refresh_diff(cur, reference_dir)
            if show:
                self._snapshot_diff_dialog.show()
                self._snapshot_diff_dialog.raise_()
            return self._snapshot_diff_dialog

        def launch_live_preview(self, *, host=None, language=None, preview_scene=None, dry_run: bool = False, runner=None):
            return self.exporter_tab.launch_live_preview(
                host=host, language=language, preview_scene=preview_scene, dry_run=dry_run, runner=runner
            )

        def run_recovery_audit(self, mod_dir=None, *, apply_fixes: bool = False):
            return self.exporter_tab.run_recovery_audit(mod_dir=mod_dir, apply_fixes=apply_fixes)

        def run_host_smoke_verify(self, *, host=None, preview_scene=None, dry_run: bool = False, runner=None, repo_root=None):
            return self.exporter_tab.run_host_smoke_verify(
                host=host, preview_scene=preview_scene, dry_run=dry_run, runner=runner, repo_root=repo_root
            )

        def jump_to_search_result(self, entry: dict[str, Any]) -> bool:
            tab_target = str(entry.get("tab_target", ""))
            action = str(entry.get("action", ""))
            payload = entry.get("jump_payload") or {}
            if tab_target == "Scene Builder":
                self.tabs.setCurrentWidget(self.scene_tab)
                sid = str(payload.get("scene_id") or entry.get("id") or "")
                return self.scene_tab.select_scene_by_id(sid) if sid else True
            if tab_target == "Character Asset Manager":
                self.tabs.setCurrentWidget(self.character_tab)
                aid = payload.get("actor_id", entry.get("numeric_id", entry.get("id")))
                if action == "select_move":
                    return self.character_tab.select_special_move(aid, payload.get("move_id"))
                return self.character_tab.select_character_by_id(aid)
            if tab_target == "Script & Logic Editor":
                self.tabs.setCurrentWidget(self.script_tab)
                eid = str(payload.get("entry_id") or entry.get("id") or "")
                return self.script_tab.select_script_by_id(eid)
            if tab_target == "Audio Pack":
                self.tabs.setCurrentWidget(self.audio_pack_tab)
                cue_id = str(payload.get("cue_id") or entry.get("id") or "")
                if cue_id:
                    self.audio_pack_tab.editor_widget.select_cue(cue_id)
                return True
            if tab_target == "Arabic Dub Review":
                self.tabs.setCurrentWidget(self.arabic_review_tab)
                rid = str(payload.get("row_id") or entry.get("id") or "")
                return self.arabic_review_tab.review_widget.select_row(rid) if rid else True
            if tab_target == "Team Lineup & Tactics":
                self.tabs.setCurrentWidget(self.lineup_tab)
                return True
            if tab_target == "Special Move Balance Tuner":
                dlg = self.open_move_balance_tuner(show=True)
                mkey = payload.get("move_key") or payload.get("move_id")
                if mkey is not None:
                    dlg.balance_widget.select_move(mkey)
                return True
            self.tabs.setCurrentWidget(self.exporter_tab)
            return True

        def open_workspace_search(self, query: str | None = None, *, show: bool = True):
            q = self.workspace_search_edit.text() if (query is None or isinstance(query, bool)) else str(query)
            mod_dir = self.exporter_tab.last_exported_pack or (
                self.asset_root if (self.asset_root / "manifest.json").is_file() else None
            )
            routes_now = self.audio_pack_tab.editor_widget.exportable_routes()
            if getattr(self, "_workspace_search_dialog", None) is None:
                self._workspace_search_dialog = GlobalWorkspaceSearchDialog(
                    self.controller.project,
                    mod_dir=mod_dir,
                    team_lineup=self.lineup_tab.build_lineup_dict(),
                    review_rows=self.arabic_review_tab.review_widget.rows(),
                    audio_routes=routes_now,
                    on_jump_to_result=self.jump_to_search_result,
                    parent=self,
                )
            self._workspace_search_dialog.search_widget.run_search(
                q,
                project=self.controller.project,
                mod_dir=mod_dir,
                team_lineup=self.lineup_tab.build_lineup_dict(),
                review_rows=self.arabic_review_tab.review_widget.rows(),
                audio_routes=routes_now,
            )
            if show:
                self._workspace_search_dialog.show()
                self._workspace_search_dialog.raise_()
            return self._workspace_search_dialog

        def _apply_rules_inspector_to_tabs(self, payload: dict[str, Any]):
            rules = payload.get("rules_config")
            if rules:
                self.lineup_tab.include_rules.setChecked(True)
                self.lineup_tab.apply_extras(
                    self.lineup_tab.lineup_config(),
                    rules,
                    self.lineup_tab.stage_overrides(),
                )
            shader_id = payload.get("shader_preset")
            if shader_id is not None and hasattr(self.exporter_tab, "shader_combo"):
                sidx = self.exporter_tab.shader_combo.findData(shader_id)
                self.exporter_tab.shader_combo.setCurrentIndex(max(0, sidx) if shader_id else 0)
            self.update_title()

        def open_rules_campaign_inspector(self, *, show: bool = True):
            shader_id = self.exporter_tab.shader_combo.currentData() if hasattr(self.exporter_tab, "shader_combo") else ""
            if getattr(self, "_rules_inspector_dialog", None) is None:
                self._rules_inspector_dialog = RulesCampaignInspectorDialog(
                    self.lineup_tab.build_rules_dict(),
                    stage_overrides=self.lineup_tab.stage_overrides(),
                    shader_preset=shader_id,
                    project=self.controller.project,
                    on_apply=self._apply_rules_inspector_to_tabs,
                    parent=self,
                )
            else:
                self._rules_inspector_dialog.inspector_widget.load_state(
                    rules_config=self.lineup_tab.build_rules_dict(),
                    stage_overrides=self.lineup_tab.stage_overrides(),
                    shader_preset=shader_id,
                    project=self.controller.project,
                )
            if show:
                self._rules_inspector_dialog.show()
                self._rules_inspector_dialog.raise_()
            return self._rules_inspector_dialog

        def apply_ui_preferences(self, *, theme_id: str | None = None, font_scale_percent: int | None = None) -> dict[str, Any]:
            if theme_id is not None:
                self.ui_theme = str(theme_id)
            if font_scale_percent is not None:
                self.ui_font_scale = max(85, min(150, int(font_scale_percent)))
            spec = build_studio_stylesheet(self.ui_theme, self.ui_font_scale)
            self.ui_theme = spec["theme_id"]
            self.ui_font_scale = spec["font_scale_percent"]
            self.setStyleSheet(spec["stylesheet"])
            return spec

        def set_studio_theme(self, theme_id: str) -> dict[str, Any]:
            spec = self.apply_ui_preferences(theme_id=theme_id)
            self.statusBar().showMessage(f"Theme: {spec['label']} · Text Scale: {spec['font_scale_percent']}%")
            return spec

        def toggle_studio_theme(self) -> dict[str, Any]:
            next_theme = "high_contrast" if self.ui_theme != "high_contrast" else "dark"
            return self.set_studio_theme(next_theme)

        def set_ui_font_scale(self, percent: int) -> dict[str, Any]:
            spec = self.apply_ui_preferences(font_scale_percent=percent)
            self.statusBar().showMessage(f"Theme: {spec['label']} · Text Scale: {spec['font_scale_percent']}%")
            return spec

        def adjust_ui_font_scale(self, delta: int) -> dict[str, Any]:
            return self.set_ui_font_scale(self.ui_font_scale + int(delta))

        def open_story_simulator(self, story_source=None, *, triggers_source=None, start_scene_id=None, language="ar", show: bool = True):
            src = story_source if story_source is not None else self.controller.project
            if getattr(self, "_story_simulator_dialog", None) is None:
                self._story_simulator_dialog = StoryFlowSimulatorDialog(
                    src,
                    triggers_source=triggers_source,
                    start_scene_id=start_scene_id,
                    language=language,
                    parent=self,
                )
            else:
                self._story_simulator_dialog.simulator_widget.load_story(
                    src,
                    triggers_source=triggers_source,
                    start_scene_id=start_scene_id,
                )
            if show:
                self._story_simulator_dialog.show()
                self._story_simulator_dialog.raise_()
            return self._story_simulator_dialog

        def open_shortcuts_help(self, *, show: bool = True):
            if getattr(self, "_shortcuts_help_dialog", None) is None:
                self._shortcuts_help_dialog = CreatorShortcutsHelpDialog(
                    on_toggle_theme=self.toggle_studio_theme,
                    on_set_scale=self.set_ui_font_scale,
                    parent=self,
                )
            if show:
                self._shortcuts_help_dialog.show()
                self._shortcuts_help_dialog.raise_()
            return self._shortcuts_help_dialog

        def _apply_team_kit_palette_to_window(self, payload: dict[str, Any]):
            applied = payload.get("applied")
            if applied:
                self.controller.replace_project(self.controller.project)
                self.lineup_tab.apply_extras(
                    applied["team_lineup"],
                    self.lineup_tab.rules_config(),
                    self.lineup_tab.stage_overrides(),
                )
                self.lineup_tab.include_lineup.setChecked(True)
                self.refresh()
            self.statusBar().showMessage(payload["kit"]["summary"])

        def open_team_kit_palette_customizer(self, *, pack_dir=None, show: bool = True):
            eff_pack = pack_dir or self.exporter_tab.last_exported_pack or (
                self.asset_root if (self.asset_root / "manifest.json").is_file() else None
            )
            if getattr(self, "_team_kit_dialog", None) is None:
                self._team_kit_dialog = TeamKitPaletteDialog(
                    self.controller.project,
                    self.asset_root,
                    team_lineup=self.lineup_tab.build_lineup_dict(),
                    pack_dir=eff_pack,
                    on_apply=self._apply_team_kit_palette_to_window,
                    parent=self,
                )
            else:
                self._team_kit_dialog.kit_widget._project = self.controller.project
                self._team_kit_dialog.kit_widget._team_lineup = self.lineup_tab.build_lineup_dict()
                self._team_kit_dialog.kit_widget.inspect_assets(
                    self.controller.project,
                    self.asset_root,
                    pack_dir=eff_pack,
                )
            if show:
                self._team_kit_dialog.show()
                self._team_kit_dialog.raise_()
            return self._team_kit_dialog

        def apply_export_profile(self, profile_id: str | None = None):
            return self.exporter_tab.apply_export_profile(profile_id)

        def generate_mod_release_summary(self, mod_dir=None, output_dir=None, *, write: bool = True, dry_run: bool = False):
            return self.exporter_tab.generate_release_summary(
                mod_dir=mod_dir, output_dir=output_dir, write=write, dry_run=dry_run
            )

        def compare_mod_balance_pacing(self, mod_dir=None):
            return self.exporter_tab.compare_balance_pacing(mod_dir=mod_dir)

        def _apply_campaign_bracket_to_window(self, payload: dict[str, Any]):
            self.exporter_tab.campaign_bracket_stages = copy.deepcopy(payload["stages"])
            self.lineup_tab.apply_extras(
                self.lineup_tab.lineup_config(),
                self.lineup_tab.rules_config(),
                payload["stage_overrides"],
            )
            self.update_title()
            self.statusBar().showMessage(payload["report"]["summary"])

        def open_campaign_bracket_designer(self, stages=None, *, show: bool = True):
            src = stages if stages is not None else (self.exporter_tab.campaign_bracket_stages or CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
            if getattr(self, "_campaign_bracket_dialog", None) is None:
                self._campaign_bracket_dialog = CampaignBracketDialog(
                    src,
                    on_apply=self._apply_campaign_bracket_to_window,
                    parent=self,
                )
            else:
                self._campaign_bracket_dialog.bracket_widget.load_stages(src)
            if show:
                self._campaign_bracket_dialog.show()
                self._campaign_bracket_dialog.raise_()
            return self._campaign_bracket_dialog

        def restore_backup_for_file(self, target_path=None, backup_path=None):
            if target_path is None or isinstance(target_path, bool):
                chosen, _ = QFileDialog.getOpenFileName(
                    self, "Choose file to restore from .studio_backups", str(self.asset_root), "Mod files (*.csv *.json)"
                )
                if not chosen:
                    return None
                target_path = chosen
            return restore_studio_backup(target_path, backup_path)

        def confirm_delete(self, message):
            return QMessageBox.question(self, "Delete", message, QMessageBox.Yes | QMessageBox.No,
                                        QMessageBox.No) == QMessageBox.Yes

        def maybe_save(self):
            if self.saved_revision == self.controller.revision and not self.has_pending_edits():
                return True
            answer = QMessageBox.question(self, "Unsaved project", "Save your project changes?",
                QMessageBox.Save | QMessageBox.Discard | QMessageBox.Cancel, QMessageBox.Save)
            if answer == QMessageBox.Save:
                return self.save()
            return answer == QMessageBox.Discard

        def has_pending_edits(self):
            self.character_tab.capture_draft()
            self.script_tab.capture_draft()
            if self.character_tab._drafts or self.script_tab._drafts:
                return True
            root = self.exporter_tab.asset_root_field.text()
            if not root or Path(root).absolute().resolve() != self.saved_asset_root:
                return True
            try:
                return self.exporter_tab.manifest_from_form().to_dict() != self.controller.project.manifest.to_dict()
            except ValidationError:
                return True

        def project_with_pending_edits(self):
            # Validate every draft against a detached controller. A failure in
            # one tab cannot partly commit a different tab's form changes.
            self.pending_asset_root()
            staged = StudioController(self.controller.project)
            for identity, profile in self.character_tab.pending_profiles():
                staged.replace_character(identity, profile)
            for identity, entry in self.script_tab.pending_scripts():
                staged.replace_script(identity, entry)
            staged.set_manifest(self.exporter_tab.manifest_from_form())
            return staged.project

        def pending_asset_root(self):
            root_text = _string(self.exporter_tab.asset_root_field.text(), "asset root", 4096, False)
            _require(bool(root_text), "Asset root cannot be empty")
            root = Path(root_text).absolute()
            _reject_links(root)
            _require(root.is_dir(), "Asset root must be an existing directory")
            return root

        def commit_pending_edits(self):
            root = self.pending_asset_root()
            project = self.project_with_pending_edits()
            self.apply_prepared_edits(project, root)

        def apply_prepared_edits(self, project, root):
            changed = project.to_dict() != self.controller.project.to_dict()
            character = self.character_tab._drafts.get(self.character_tab.identity)
            script = self.script_tab._drafts.get(self.script_tab.identity)
            if changed:
                self.controller.replace_project(project)
            if character:
                self.character_tab.identity = int(character["id"])
            if script:
                self.script_tab.identity = script["id"]
            self.character_tab._drafts.clear()
            self.script_tab._drafts.clear()
            self.asset_root = root
            self.refresh()

        def replace_project(self, project, path=None):
            self.controller = StudioController(project)
            self.project_path, self.saved_revision = path, self.controller.revision
            if path:
                self.asset_root = resolve_project_asset_root(project, path)
            self.saved_asset_root = self.asset_root.resolve()
            for page in (self.scene_tab, self.character_tab, self.script_tab,
                         self.exporter_tab, self.lineup_tab, self.arabic_review_tab):
                page.controller = self.controller
            self.character_tab._drafts.clear()
            self.script_tab._drafts.clear()
            self.character_tab.identity = self.script_tab.identity = None
            self.refresh()

        def new_project(self):
            if self.maybe_save():
                self.baseline_bundle = None
                self.replace_project(StudioProject.new())

        def open_project(self):
            if not self.maybe_save():
                return
            path, _ = QFileDialog.getOpenFileName(self, "Open studio project", "", "Studio JSON (*.json)")
            if path:
                try:
                    loaded = load_project(path)
                    self.baseline_bundle = {"project": StudioProject.from_dict(loaded.to_dict())}
                    self.replace_project(loaded, Path(path).absolute())
                except (ValidationError, OSError) as error:
                    QMessageBox.warning(self, "Cannot open project", str(error))

        def save(self):
            if self.project_path is None:
                return self.save_as()
            try:
                self.commit_pending_edits()
                project = self.controller.project
                root = Path(self.exporter_tab.asset_root_field.text()).absolute()
                try:
                    project.asset_root = Path(os.path.relpath(root, self.project_path.parent)).as_posix()
                except ValueError:  # Different Windows drives have no relative path.
                    project.asset_root = root.as_posix()
                save_project(project, self.project_path)
                if project.asset_root != self.controller.project.asset_root:
                    self.controller.replace_project(project)
                self.asset_root = root
                self.saved_asset_root = root.resolve()
                self.saved_revision = self.controller.revision
                self.update_title()
                self.statusBar().showMessage("Project saved: " + str(self.project_path))
                return True
            except (ValidationError, OSError) as error:
                QMessageBox.warning(self, "Cannot save project", str(error))
                return False

        def save_as(self):
            path, _ = QFileDialog.getSaveFileName(self, "Save studio project", "creator_project.json", "Studio JSON (*.json)")
            if not path:
                return False
            previous = self.project_path
            self.project_path = Path(path).absolute()
            if self.save():
                return True
            self.project_path = previous
            return False

        def closeEvent(self, event):
            if self.maybe_save():
                self.scene_tab.timer.stop()
                self.script_tab.validation_timer.stop()
                event.accept()
            else:
                event.ignore()

    _QT_TYPES = {"CreatorStudioWindow": CreatorStudioWindow, "FormDialog": FormDialog,
                 "JsonDialog": JsonDialog, "SceneCanvas": SceneCanvas,
                 "SceneEditorTab": SceneBuilderTab, "LineupTacticsTab": LineupTacticsTab,
                 "PlayerNameBankTable": PlayerNameBankTable,
                 "ArabicMovesReviewWidget": ArabicMovesReviewWidget,
                 "ArabicDubReviewTab": ArabicDubReviewTab,
                 "AudioPackEditorWidget": AudioPackEditorWidget,
                 "AudioPackTab": AudioPackTab,
                 "StoryFlowchartWidget": StoryFlowchartWidget,
                 "StoryFlowchartDialog": StoryFlowchartDialog,
                 "FormationPitchWidget": FormationPitchWidget,
                 "FormationSwapDialog": FormationSwapDialog,
                 "TrilingualHeatmapWidget": TrilingualHeatmapWidget,
                 "TrilingualHeatmapDialog": TrilingualHeatmapDialog,
                 "SpecialMoveBalanceWidget": SpecialMoveBalanceWidget,
                 "SpecialMoveBalanceDialog": SpecialMoveBalanceDialog,
                 "ModPreflightWidget": ModPreflightWidget,
                 "ModPreflightDialog": ModPreflightDialog,
                 "SnapshotDiffRestoreWidget": SnapshotDiffRestoreWidget,
                 "SnapshotDiffRestoreDialog": SnapshotDiffRestoreDialog,
                 "GlobalWorkspaceSearchWidget": GlobalWorkspaceSearchWidget,
                 "GlobalWorkspaceSearchDialog": GlobalWorkspaceSearchDialog,
                 "RulesCampaignInspectorWidget": RulesCampaignInspectorWidget,
                 "RulesCampaignInspectorDialog": RulesCampaignInspectorDialog,
                 "StoryFlowSimulatorWidget": StoryFlowSimulatorWidget,
                 "StoryFlowSimulatorDialog": StoryFlowSimulatorDialog,
                 "CreatorShortcutsHelpDialog": CreatorShortcutsHelpDialog,
                 "TeamKitPaletteWidget": TeamKitPaletteWidget,
                 "TeamKitPaletteDialog": TeamKitPaletteDialog,
                 "CampaignBracketWidget": CampaignBracketWidget,
                 "CampaignBracketDialog": CampaignBracketDialog,
                 "ArabicCsvMergeWizardWidget": ArabicCsvMergeWizardWidget,
                 "ArabicCsvMergeWizardDialog": ArabicCsvMergeWizardDialog,
                 "ClassicModWizardDialog": ClassicModWizardDialog,
                 "TemplateGalleryDialog": TemplateGalleryDialog,
                 "ModChangeSummaryDialog": ModChangeSummaryDialog,
                 "ArabicDubBatchSyncDialog": ArabicDubBatchSyncDialog,
                 "ensure_fonts": ensure_fonts}
    return _QT_TYPES


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--validate-project", metavar="PROJECT", help="validate project and all referenced assets without Qt")
    modes.add_argument("--export-kit", nargs=2, metavar=("PROJECT", "OUTPUT"), help="export a zero-ROM kit into a new folder without Qt")
    modes.add_argument("--export-classic-mod", nargs=2, metavar=("PROJECT", "OUTPUT"), help="export a Classic --mod-pack bundle into a new folder without Qt")
    modes.add_argument("--preview-classic-render", nargs=2, metavar=("PROJECT", "BMP"), help="preview draft Classic --mod-pack render to BMP without Qt")
    parser.add_argument("--asset-root", type=Path, help="asset root (default: project file's parent)")
    parser.add_argument("project", nargs="?", type=Path, help="project to open in the desktop editor")
    args = parser.parse_args(argv)
    if args.project and (args.validate_project or args.export_kit or args.export_classic_mod or args.preview_classic_render):
        parser.error("positional project is for desktop mode; supply the project with the CLI mode")
    try:
        if args.validate_project or args.export_kit or args.export_classic_mod or args.preview_classic_render:
            raw_source = (args.validate_project
                          or (args.export_kit and args.export_kit[0])
                          or (args.export_classic_mod and args.export_classic_mod[0])
                          or args.preview_classic_render[0])
            source = Path(raw_source).absolute()
            project = load_project(source)
            root = args.asset_root or resolve_project_asset_root(project, source)
            if args.validate_project:
                report = validate_project_files(project, root)
                if not report.passed:
                    raise ValidationError("; ".join(f"{v.path}: {v.reason}" for v in report.violations))
                print(json.dumps({"valid": True, "project": str(source), "assets_checked": len(project_asset_paths(project))}))
            elif args.export_kit:
                destination = export_kit(project, args.export_kit[1], root)
                print(json.dumps({"exported": str(destination), "valid": True}))
            elif args.export_classic_mod:
                destination = export_classic_mod_pack(project, args.export_classic_mod[1], root)
                print(json.dumps({"exported_classic_mod": str(destination), "valid": True}))
            else:
                out_bmp = preview_in_classic_engine(project, root, language="ar", render_check_path=args.preview_classic_render[1])
                print(json.dumps({"rendered_classic_preview": str(out_bmp), "valid": True}))
            return 0
        _qt_types()
        from PySide6.QtWidgets import QApplication
        app = QApplication.instance() or QApplication([sys.argv[0]])
        project = load_project(args.project) if args.project else StudioProject.new()
        root = args.asset_root or (resolve_project_asset_root(project, args.project) if args.project else Path.cwd())
        window = create_window(StudioController(project), root)
        if args.project:
            window.project_path = args.project.absolute()
            window.update_title()
        window.show()
        return app.exec()
    except (ValidationError, OSError, ValueError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

