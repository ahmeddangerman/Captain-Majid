#!/usr/bin/env python3
"""Build portable, data-only Classic asset packs (Python 3.10+, stdlib only).

Usage::

    python tools/classic_asset_pack_builder.py SOURCE --output NEW_PACK
    python tools/classic_asset_pack_builder.py NEW_PACK --validate

SOURCE is scanned recursively, including files that will not be copied. Only PNG
and WAV assets are copied, preserving their relative names. All four engine JSON
documents and SHA256SUMS are generated. The destination must not already exist;
source and destination must not nest, and the destination parent must exist.
SHA256SUMS covers every asset and JSON document; it intentionally excludes itself.

Optional SOURCE/pack_metadata.json (or --metadata SOURCE_RELATIVE_PATH) accepts::

    {"pack_id":"my-art", "version":"1.0.0", "title":{"en":"My art"},
     "author":"Artist", "license":"CC0-1.0", "target_engine_api":"1.0.0",
     "description":{"ar":"..."}, "pack_name":"My art", "tile_size":16,
     "default_scale":1,
     "sprites":{"player_idle":{"image":"sprites/player.png", "x":0,
                 "y":0, "w":16, "h":16, "anchor_x":8, "anchor_y":13}},
     "track_overrides":{"title_theme":{"path":"music/theme.wav",
                        "loop_start_sample":0, "gain_db":0}}}

All metadata fields are optional. Without sprite metadata, each PNG's filename
stem is its sprite key. Without track_overrides, WAV stems must be engine cue IDs
(e.g. title_theme or ball_kick_pass), unless referenced only by character assets.
Explicit sprites and track_overrides replace their respective inferred maps.

Optional SOURCE/character_metadata.json (or --characters SOURCE_RELATIVE_PATH)
uses the engine's {"version":1,"characters":[...]} schema directly. References
must name existing PNG/WAV assets in SOURCE, using safe forward-slash paths.
character_assets.json is a separate catalog: the mod schema has no character
layer, so no invented layer is added. Defaults use author "Unknown" and license
"NOASSERTION"; the builder does not infer ownership or grant rights.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import sys
import tempfile
from dataclasses import dataclass
from typing import Any, Mapping
import zlib


class PackBuildError(ValueError):
    """Invalid or unsafe pack input, with a user-facing diagnostic."""


# Union of the engine's manifest and character bans, plus all private formats
# explicitly excluded by the builder contract. Inspect EVERY suffix/component.
FORBIDDEN_EXTENSIONS = frozenset((
    "nes fds unf unif sfc smc gb gbc gba n64 z64 v64 nds 3ds cia wad nsp xci "
    "iso bin cue chd img rom mdf mds ccd sub pbp cso gcm ips bps ups xdelta "
    "vcdiff ppf patch sav srm sra sram fcs st0 sta ram dump dmp dat chr prg "
    "nsf nsfe mem pack pak zip 7z rar tar gz bz2 xz zst cmjpack cmjpdist "
    "cmjball exe dll com bat cmd ps1 psm1 sh bash vbs vbe js jse wsf wsh "
    "hta so dylib o obj lib a pdb msi msp scr cpl sys drv ocx jar class wasm "
    "pyc pyo lnk url"
).split())
FIELD_ANIMATIONS = frozenset((
    "idle run dribble shoot pass tackle block intercept stunned celebrate"
).split())
PORTRAIT_EXPRESSIONS = frozenset((
    "neutral determined shocked shouting smiling exhausted"
).split())
AUDIO_CUES = (
    "title_theme", "pre_match_briefing", "home_possession_bgm",
    "away_possession_bgm", "penalty_area_tension_bgm", "special_duel_bgm",
    "halftime_tactics_bgm", "victory_result_bgm", "defeat_result_bgm",
    "penalty_shootout_bgm", "menu_cursor", "menu_confirm", "menu_cancel",
    "referee_whistle_short", "referee_whistle_long", "ball_kick_pass",
    "ball_kick_shot", "special_shot_charge", "special_shot_roar",
    "tackle_impact", "player_blow_away", "keeper_catch", "keeper_punch",
    "goal_post_clang", "crowd_goal_cheer", "text_typewriter_blip",
)
CLASSIC_AUDIO_CUES = AUDIO_CUES
LAYERS = frozenset("rules roster events dialogue sprites audio shader".split())
JSON_FILES = (
    "sprite_pack.json", "audio_pack.json", "character_assets.json",
    "mod_manifest.json",
)
CHECKSUM_FILE = "SHA256SUMS"
MAX_ASSET_BYTES = 128 * 1024 * 1024
MAX_JSON_BYTES = 8 * 1024 * 1024
UINT32_MAX = (1 << 32) - 1
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def _require(condition: bool, message: str) -> None:
    if not condition:
        raise PackBuildError(message)


def _object(value: Any, where: str, allowed: set | frozenset | None = None,
            required: set | frozenset = frozenset()) -> dict:
    _require(isinstance(value, dict), f"{where} must be an object")
    _require(all(isinstance(key, str) for key in value), f"{where}: non-string key")
    if allowed is not None:
        _require(not (value.keys() - allowed), f"{where}: unknown field(s): "
                 + ", ".join(sorted(value.keys() - allowed)))
    _require(not (required - value.keys()), f"{where}: missing field(s): "
             + ", ".join(sorted(required - value.keys())))
    return value


def _integer(value: Any, where: str, minimum: int = 0,
             maximum: int = UINT32_MAX) -> int:
    _require(type(value) is int and minimum <= value <= maximum,
             f"{where} must be an integer in {minimum}..{maximum}")
    return value


def _boolean(value: Any, where: str) -> bool:
    _require(type(value) is bool, f"{where} must be boolean")
    return value


def _text(value: Any, where: str, limit: int = 65536, *,
          nonblank: bool = False, multiline: bool = True) -> str:
    _require(isinstance(value, str), f"{where} must be a string")
    try:
        size = len(value.encode("utf-8"))
    except UnicodeError as exc:
        raise PackBuildError(f"{where}: invalid UTF-8") from exc
    _require(size <= limit, f"{where} exceeds {limit} UTF-8 bytes")
    _require(all(ord(c) >= 32 and ord(c) != 127 or
                 (multiline and c in "\r\n\t") for c in value),
             f"{where}: control character")
    _require(not nonblank or bool(value.strip(" \r\n\t")), f"{where} is blank")
    return value


def _localized(value: Any, where: str, *, names: bool = False) -> dict:
    obj = _object(value, where, {"en", "ar", "ja"})
    return {lang: _text(obj.get(lang, ""), f"{where}.{lang}",
                        1024 if names else 65536, multiline=not names)
            for lang in ("en", "ar", "ja")}


def _semantic_version(value: Any, where: str) -> tuple[int, int, int]:
    _require(isinstance(value, str) and
             re.fullmatch(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", value)
             is not None, f"{where} must be strict major.minor.patch")
    _require(all(len(part) <= 10 for part in value.split(".")), f"{where}: overflow")
    parts = tuple(int(part) for part in value.split("."))
    _require(all(part <= UINT32_MAX for part in parts), f"{where}: overflow")
    return parts


def validate_relative_path(path: Any, *, character: bool = False) -> str:
    """Validate before Path normalization can erase traversal or empty segments."""
    _text(path, "relative path", 512 if character else 260, nonblank=True,
          multiline=False)
    _require(not path.startswith(("/", "\\")) and
             not any(c in path for c in '\\:%?*"<>|'), f"Unsafe relative path: {path!r}")
    if character:
        _require(re.fullmatch(r"[A-Za-z0-9_./-]+", path) is not None,
                 f"Character asset path must be portable ASCII: {path!r}")
    for component in path.split("/"):
        _require(component not in ("", ".", "..") and
                 not component.endswith((".", " ")) and
                 len(component.encode("utf-8")) <= 255,
                 f"Unsafe relative path component: {path!r}")
        stem = component.split(".", 1)[0].rstrip(" ").lower()
        _require(stem not in {"con", "prn", "aux", "nul", "conin$", "conout$"}
                 and re.fullmatch(r"(?:com|lpt)[0-9\u00b9\u00b2\u00b3]", stem) is None,
                 f"Windows device path: {path!r}")
        for suffix in component.lower().split(".")[1:]:
            _require(suffix not in FORBIDDEN_EXTENSIONS and
                     re.fullmatch(r"state[0-9]*", suffix) is None,
                     f"Forbidden asset extension in {path!r}")
    return path


def _no_links(path: Path) -> os.stat_result:
    info = path.lstat()
    _require(not stat.S_ISLNK(info.st_mode) and not
             (getattr(info, "st_file_attributes", 0) &
              getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)),
             f"Symlink/reparse point is not allowed: {path}")
    return info


def _absolute_no_links(path: os.PathLike | str) -> Path:
    raw = Path(path)
    _require(".." not in raw.parts, f"Traversal in filesystem path: {path}")
    result = Path(os.path.abspath(raw))
    # Check ancestors as well as the final entry; do not resolve links first.
    for entry in reversed((result, *result.parents)):
        if os.path.lexists(entry):
            _no_links(entry)
    # Windows temporary directories can use an 8.3 ancestor alias. Compare
    # canonical long names on both sides after rejecting links/reparse points.
    return result.resolve()


def _inside(path: Path, root: Path) -> bool:
    try:
        path.relative_to(root)
        return True
    except ValueError:
        return False


def _inventory(root: Path) -> dict[str, Path]:
    root = _absolute_no_links(root)
    _require(root.is_dir(), f"Not a directory: {root}")
    files: dict[str, Path] = {}
    aliases: set[str] = set()

    def visit(directory: Path) -> None:
        for child in sorted(directory.iterdir(), key=lambda item: item.name):
            relative = child.relative_to(root).as_posix()
            validate_relative_path(relative)
            alias = relative.casefold()
            _require(alias not in aliases, f"Case-insensitive path collision: {relative}")
            aliases.add(alias)
            info = _no_links(child)
            _require(_inside(child.resolve(), root), f"Asset escapes source root: {relative}")
            if stat.S_ISDIR(info.st_mode):
                visit(child)
            else:
                _require(stat.S_ISREG(info.st_mode), f"Not a regular file: {relative}")
                files[relative] = child

    visit(root)
    return files


def _read(path: Path, limit: int) -> bytes:
    info = _no_links(path)
    _require(stat.S_ISREG(info.st_mode), f"Not a regular file: {path}")
    _require(info.st_size <= limit, f"File exceeds {limit} bytes: {path}")
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    _require(len(data) <= limit, f"File exceeds {limit} bytes: {path}")
    return data


def _unique_object(pairs: list) -> dict:
    obj: dict = {}
    for key, value in pairs:
        _require(key not in obj, f"Duplicate JSON member: {key}")
        obj[key] = value
    return obj


def _resource_check(value: Any, depth: int = 0, budget: list | None = None) -> None:
    if budget is None:
        budget = [262144]
    budget[0] -= 1
    _require(depth <= 32 and budget[0] >= 0, "JSON resource limit exceeded")
    if isinstance(value, dict):
        for child in value.values():
            _resource_check(child, depth + 1, budget)
    elif isinstance(value, list):
        for child in value:
            _resource_check(child, depth + 1, budget)


def _json_bytes(value: Any, limit: int = MAX_JSON_BYTES) -> bytes:
    try:
        data = (json.dumps(value, ensure_ascii=False, allow_nan=False,
                           sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")
    except (ValueError, TypeError, UnicodeError, RecursionError) as exc:
        raise PackBuildError(f"Invalid JSON value: {exc}") from exc
    _require(len(data) <= limit, f"JSON exceeds {limit} bytes")
    return data


def _parse_json(data: bytes, where: str) -> Any:
    def invalid_constant(token: str) -> None:
        raise PackBuildError(f"{where}: non-finite JSON number {token}")

    _require(len(data) <= MAX_JSON_BYTES, f"{where}: JSON exceeds 8 MiB")
    try:
        value = json.loads(data.decode("utf-8"), object_pairs_hook=_unique_object,
                           parse_constant=invalid_constant)
    except (UnicodeError, ValueError, RecursionError) as exc:
        raise PackBuildError(f"{where}: {exc}") from exc
    _resource_check(value)
    return value


@dataclass(frozen=True)
class PngInfo:
    width: int
    height: int
    bit_depth: int
    color_type: int


def _check_png_pixels(compressed: bytes, info: PngInfo, palette_size: int) -> None:
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[info.color_type]
    row_bytes = (info.width * channels * info.bit_depth + 7) // 8
    row_size = row_bytes + 1
    expected = row_size * info.height
    inflater = zlib.decompressobj()
    pending = bytearray()
    total = 0
    previous = bytes(row_bytes) if info.color_type == 3 else b""

    def accept(block: bytes) -> None:
        nonlocal total, previous
        total += len(block)
        _require(total <= expected, "PNG decompressed byte count exceeds dimensions")
        pending.extend(block)
        consumed = 0
        while len(pending) - consumed >= row_size:
            filter_id = pending[consumed]
            _require(filter_id <= 4, "PNG invalid scanline filter")
            if info.color_type == 3:
                row = bytearray(pending[consumed + 1:consumed + row_size])
                # Indexed pixels use a one-byte filter distance at every depth.
                for index in range(row_bytes):
                    left = row[index - 1] if index else 0
                    up = previous[index]
                    upper_left = previous[index - 1] if index else 0
                    if filter_id == 1:
                        predictor = left
                    elif filter_id == 2:
                        predictor = up
                    elif filter_id == 3:
                        predictor = (left + up) // 2
                    elif filter_id == 4:
                        p = left + up - upper_left
                        distances = (abs(p - left), abs(p - up), abs(p - upper_left))
                        predictor = (left, up, upper_left)[distances.index(min(distances))]
                    else:
                        predictor = 0
                    row[index] = (row[index] + predictor) & 255
                mask = (1 << info.bit_depth) - 1
                for pixel in range(info.width):
                    bit = pixel * info.bit_depth
                    index = (row[bit // 8] >> (8 - info.bit_depth - bit % 8)) & mask
                    _require(index < palette_size, "PNG palette index out of range")
                previous = row
            consumed += row_size
        if consumed:
            del pending[:consumed]

    try:
        for offset in range(0, len(compressed), 65536):
            chunk = compressed[offset:offset + 65536]
            while chunk:
                accept(inflater.decompress(chunk, 1024 * 1024))
                chunk = inflater.unconsumed_tail
            _require(not inflater.unused_data, "PNG trailing compressed data")
    except zlib.error as exc:
        raise PackBuildError(f"PNG invalid zlib stream: {exc}") from exc
    _require(inflater.eof and total == expected and not pending,
             "PNG incomplete stream or decompressed byte count mismatch")


def inspect_png(data: bytes) -> PngInfo:
    """Inspect dimensions and validate chunks, CRCs and bounded pixel data."""
    _require(data.startswith(PNG_SIGNATURE), "PNG invalid signature")
    offset = 8
    info = None
    seen: set[bytes] = set()
    compressed = bytearray()
    palette_size = 0
    after_idat = False
    while offset < len(data):
        _require(offset + 12 <= len(data), "PNG truncated chunk header")
        length, tag = struct.unpack_from(">I4s", data, offset)
        end = offset + 12 + length
        _require(end <= len(data), "PNG truncated chunk payload")
        _require(re.fullmatch(rb"[A-Za-z]{4}", tag) is not None and 65 <= tag[2] <= 90,
                 "PNG invalid chunk type")
        payload = data[offset + 8:end - 4]
        crc = struct.unpack_from(">I", data, end - 4)[0]
        _require(zlib.crc32(tag + payload) & UINT32_MAX == crc, "PNG corrupt chunk CRC")
        _require(info is not None or tag == b"IHDR", "PNG must start with IHDR")
        if tag == b"IHDR":
            _require(info is None and length == 13, "PNG invalid/duplicate IHDR")
            width, height, depth, color, compression, filtering, interlace = struct.unpack(
                ">IIBBBBB", payload)
            _require(1 <= width <= 8192 and 1 <= height <= 8192,
                     "PNG dimensions must be in 1..8192")
            _require((compression, filtering, interlace) == (0, 0, 0),
                     "PNG unsupported compression/filter/interlace method")
            valid_depths = {0: (1, 2, 4, 8, 16), 2: (8, 16),
                            3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}
            _require(depth in valid_depths.get(color, ()), "PNG unsupported bit depth/color type")
            info = PngInfo(width, height, depth, color)
        elif tag == b"PLTE":
            _require(tag not in seen and b"IDAT" not in seen and
                     0 < length <= 768 and length % 3 == 0 and info.color_type not in (0, 4),
                     "PNG invalid PLTE chunk")
            palette_size = length // 3
            _require(info.color_type != 3 or palette_size <= 1 << info.bit_depth,
                     "PNG palette exceeds bit depth")
        elif tag == b"tRNS":
            _require(tag not in seen and b"IDAT" not in seen, "PNG invalid tRNS order")
            _require((info.color_type == 0 and length == 2) or
                     (info.color_type == 2 and length == 6) or
                     (info.color_type == 3 and 0 < length <= palette_size),
                     "PNG invalid transparency chunk")
        elif tag == b"IDAT":
            _require(not after_idat, "PNG IDAT chunks must be consecutive")
            _require(info.color_type != 3 or palette_size > 0, "PNG indexed image missing PLTE")
            compressed.extend(payload)
        elif tag == b"IEND":
            _require(length == 0 and compressed and end == len(data),
                     "PNG incomplete stream or trailing data after IEND")
            _check_png_pixels(bytes(compressed), info, palette_size)
            return info
        else:
            _require(tag[0] >= 97, "PNG unsupported critical chunk")
        if b"IDAT" in seen and tag != b"IDAT":
            after_idat = True
        seen.add(tag)
        offset = end
    raise PackBuildError("PNG missing IEND")


@dataclass(frozen=True)
class WavInfo:
    sample_rate: int
    channels: int
    bits_per_sample: int
    frame_count: int
    encoding: str


def inspect_wav(data: bytes) -> WavInfo:
    """Validate RIFF PCM8/PCM16/Float32 (including extensible), mono/stereo."""
    _require(12 <= len(data) <= MAX_ASSET_BYTES, "WAV truncated or oversized RIFF header")
    _require(data[:4] == b"RIFF" and data[8:12] == b"WAVE", "WAV invalid RIFF/WAVE signature")
    end = struct.unpack_from("<I", data, 4)[0] + 8
    _require(end == len(data), "WAV RIFF size mismatch (truncated or trailing data)")
    offset = 12
    fmt = None
    samples = None
    while offset < end:
        _require(offset + 8 <= end, "WAV truncated RIFF chunk header")
        tag, size = struct.unpack_from("<4sI", data, offset)
        start = offset + 8
        _require(start + size <= end, "WAV truncated RIFF chunk payload")
        payload = memoryview(data)[start:start + size]
        if tag == b"fmt ":
            _require(fmt is None, "WAV duplicate fmt chunk")
            _require(size >= 16, "WAV truncated fmt chunk")
            encoding, channels, rate, byte_rate, align, bits = struct.unpack_from("<HHIIHH", payload)
            if encoding == 0xFFFE:
                _require(size >= 40, "WAV truncated extensible fmt chunk")
                extra, valid_bits = struct.unpack_from("<HH", payload, 16)
                subformat = struct.unpack_from("<I", payload, 24)[0]
                _require(22 <= extra <= size - 18 and valid_bits in (0, bits) and
                         bytes(payload[28:40]) == bytes.fromhex("00001000800000aa00389b71") and
                         subformat in (1, 3), "WAV unsupported extensible subformat")
                encoding = subformat
            _require(channels in (1, 2), "WAV channels must be mono or stereo")
            _require(8000 <= rate <= 192000, "WAV sample rate must be 8000..192000 Hz")
            _require((encoding == 1 and bits in (8, 16)) or (encoding == 3 and bits == 32),
                     "WAV format must be PCM8, PCM16 or Float32")
            _require(align == channels * (bits // 8), "WAV inconsistent block_align")
            _require(byte_rate in (0, rate * align), "WAV inconsistent byte_rate")
            fmt = (encoding, channels, rate, align, bits)
        elif tag == b"data":
            _require(samples is None, "WAV duplicate data chunk")
            samples = payload
        offset = start + size + (size & 1)
        _require(offset <= end, "WAV missing odd-chunk padding")
    _require(fmt is not None and samples is not None and len(samples) > 0,
             "WAV missing fmt/data chunks or audio frames")
    encoding, channels, rate, align, bits = fmt
    _require(len(samples) % align == 0, "WAV truncated trailing frame")
    frames = len(samples) // align
    _require(frames <= MAX_ASSET_BYTES // 2, "WAV frame count exceeds engine limit")
    if encoding == 3:
        _require(all(math.isfinite(sample[0]) for sample in struct.iter_unpack("<f", samples)),
                 "WAV Float32 sample is non-finite (NaN/Inf)")
    return WavInfo(rate, channels, bits, frames, "Float32" if encoding == 3 else f"PCM{bits}")


def validate_mod_manifest(manifest: Any) -> None:
    """Validate the strict engine mod-manifest schema, without filesystem IO."""
    required = {"schema_version", "pack_id", "version", "title", "author",
                "license", "target_engine_api", "layers"}
    obj = _object(manifest, "mod manifest", required | {"description"}, required)
    _integer(obj["schema_version"], "schema_version", 1, 1)
    pack_id = _text(obj["pack_id"], "pack_id", 64, nonblank=True, multiline=False)
    _require(re.fullmatch(r"[a-z0-9](?:[a-z0-9._-]*[a-z0-9])?", pack_id) is not None and
             ".." not in pack_id, "Invalid pack_id")
    _semantic_version(obj["version"], "version")
    api = _semantic_version(obj["target_engine_api"], "target_engine_api")
    _require(api[0] == 1 and api <= (1, 0, 0), "Incompatible target_engine_api")
    title = _localized(obj["title"], "title")
    _require(any(text.strip(" \t\r\n") for text in title.values()), "Title is blank")
    _localized(obj.get("description", {}), "description")
    _text(obj["author"], "author", nonblank=True)
    _text(obj["license"], "license", nonblank=True)
    layers = _object(obj["layers"], "layers", LAYERS)
    for path in layers.values():
        validate_relative_path(path)
    _json_bytes(obj, 4 * 1024 * 1024)


def _asset_reference(path: Any, assets: Mapping, suffix: str | None = None,
                     *, character: bool = False) -> str:
    validate_relative_path(path, character=character)
    _require(path in assets, f"Missing asset: {path}")
    _require(suffix is None or PurePosixPath(path).suffix.lower() == suffix,
             f"Asset must be {suffix}: {path}")
    return path


def _key(key: Any, where: str) -> str:
    _require(isinstance(key, str) and re.fullmatch(r"[A-Za-z0-9_-]{1,64}", key) is not None,
             f"{where} must be 1..64 ASCII letters/digits/underscore/hyphen")
    return key


def validate_character_assets(catalog: Any, assets: Mapping) -> dict:
    """Validate references and return the complete, deterministically ordered catalog."""
    obj = _object(catalog, "character catalog", {"version", "characters"}, {"version", "characters"})
    _integer(obj["version"], "character version", 1, 1)
    rows = obj["characters"]
    _require(isinstance(rows, list) and len(rows) <= 4096, "characters must be an array of <=4096 profiles")
    normalized = []
    seen = set()
    for row in rows:
        profile = _object(row, "character", {"id", "names", "kit_palette", "field_clips",
                          "portraits", "cinema_layers", "special_moves"}, {"id"})
        cid = _integer(profile["id"], "character id")
        _require(cid not in seen, f"Duplicate character id: {cid}")
        seen.add(cid)
        result = {"id": cid, "names": _localized(profile.get("names", {}), "names", names=True)}
        for field in ("kit_palette", "field_clips", "portraits", "cinema_layers", "special_moves"):
            entries = _object(profile.get(field, {}), field)
            _require(len(entries) <= 4096, f"Too many {field} entries")
            result[field] = {}
            for key, value in entries.items():
                if field == "kit_palette":
                    _key(key, field)
                    result[field][key] = _integer(value, "kit color")
                elif field == "field_clips":
                    _require(key in FIELD_ANIMATIONS, f"Unknown field animation: {key}")
                    clip = _object(value, "clip", {"frames", "frame_ticks", "loop"},
                                   {"frames", "frame_ticks", "loop"})
                    frames = clip["frames"]
                    _require(isinstance(frames, list) and 1 <= len(frames) <= 4096,
                             "Clip requires 1..4096 frames")
                    result[field][key] = {
                        "frames": [_asset_reference(frame, assets, ".png", character=True) for frame in frames],
                        "frame_ticks": _integer(clip["frame_ticks"], "frame_ticks", 1),
                        "loop": _boolean(clip["loop"], "loop"),
                    }
                elif field in ("portraits", "cinema_layers"):
                    if field == "portraits":
                        _require(key in PORTRAIT_EXPRESSIONS, f"Unknown portrait expression: {key}")
                    else:
                        _key(key, field)
                    result[field][key] = _asset_reference(value, assets, ".png", character=True)
                else:
                    _require(re.fullmatch(r"0|[1-9][0-9]{0,9}", key) is not None and
                             int(key) <= UINT32_MAX, f"Invalid special move id: {key}")
                    move = _object(value, "special move", {"visual", "sfx", "bgm"})
                    result[field][key] = {
                        part: _asset_reference(path, assets, ".png" if part == "visual" else ".wav",
                                               character=True)
                        for part, path in move.items()
                    }
        normalized.append(result)
    result = {"version": 1, "characters": sorted(normalized, key=lambda row: row["id"])}
    _resource_check(result)
    _json_bytes(result)
    return result


def _sprite_definition(key: str, source: Any, images: Mapping) -> dict:
    _key(key, "sprite key")
    allowed = {"image", "x", "y", "w", "h", "anchor_x", "anchor_y",
               "flip_x", "flip_y", "palette_swap"}
    obj = _object(source, f"sprite {key}", allowed, {"image"})
    image = _asset_reference(obj["image"], images, ".png")
    info = images[image]
    x = _integer(obj.get("x", 0), "sprite x", 0, info.width - 1)
    y = _integer(obj.get("y", 0), "sprite y", 0, info.height - 1)
    w = _integer(obj.get("w", info.width - x), "sprite w", 1, info.width - x)
    h = _integer(obj.get("h", info.height - y), "sprite h", 1, info.height - y)
    actor = key.startswith(("player_", "keeper_"))
    centered = actor or key.startswith("ball_")
    return {
        "sheet": image, "x": x, "y": y, "w": w, "h": h,
        "anchor_x": _integer(obj.get("anchor_x", w // 2 if centered else 0),
                             "anchor_x", -(1 << 31), (1 << 31) - 1),
        "anchor_y": _integer(obj.get("anchor_y", h * 5 // 6 if actor else h // 2 if centered else 0),
                             "anchor_y", -(1 << 31), (1 << 31) - 1),
        "flip_x": _boolean(obj.get("flip_x", False), "flip_x"),
        "flip_y": _boolean(obj.get("flip_y", False), "flip_y"),
        "palette_swap": _boolean(obj.get("palette_swap", actor or key.startswith("portrait_actor_")),
                                  "palette_swap"),
    }


def _audio_entries(entries: Any, sounds: Mapping) -> dict:
    result = {}
    for cue, value in _object(entries, "track_overrides").items():
        _require(cue in AUDIO_CUES, f"Unknown audio cue: {cue}")
        obj = _object(value, f"audio cue {cue}",
                      {"path", "loop_start_sample", "loop_end_sample", "gain_db"}, {"path"})
        path = _asset_reference(obj["path"], sounds, ".wav")
        frames = sounds[path].frame_count
        start = _integer(obj.get("loop_start_sample", 0), "loop_start_sample", 0, frames - 1)
        end = _integer(obj.get("loop_end_sample", frames), "loop_end_sample", start + 1, frames)
        gain = obj.get("gain_db", 0.0)
        _require(type(gain) in (int, float) and -60 <= gain <= 24 and math.isfinite(gain),
                 "gain_db must be finite and in -60..24")
        result[cue] = {"path": path, "loop_start_sample": start,
                       "loop_end_sample": end, "gain_db": float(gain)}
    return result


def _configuration(value: Mapping | os.PathLike | str | None, default: str,
                   files: Mapping[str, Path], fallback: dict) -> dict:
    if isinstance(value, Mapping):
        return _object(_parse_json(_json_bytes(dict(value)), default), default)
    name = default if value is None else os.fspath(value)
    validate_relative_path(name)
    if value is None and name not in files:
        return fallback
    _require(name in files, f"Missing metadata file: {name}")
    _require(PurePosixPath(name).suffix.lower() == ".json", "Metadata must be a JSON file")
    return _object(_parse_json(_read(files[name], MAX_JSON_BYTES), name), name)


def _documents(metadata: Any, catalog: Any, images: Mapping, sounds: Mapping) -> dict:
    meta = _object(metadata, "pack metadata", {
        "pack_id", "version", "title", "description", "author", "license",
        "target_engine_api", "pack_name", "tile_size", "default_scale", "sprites", "track_overrides",
    })
    title = _localized(meta.get("title", {"en": "Custom asset pack"}), "title")
    name = _text(meta.get("pack_name", next((v for v in title.values() if v), "Custom asset pack")),
                 "pack_name", nonblank=True)
    author = meta.get("author", "Unknown")
    mod = {"schema_version": 1, "pack_id": meta.get("pack_id", "custom-assets"),
           "version": meta.get("version", "1.0.0"), "title": title,
           "description": _localized(meta.get("description", {}), "description"),
           "author": author, "license": meta.get("license", "NOASSERTION"),
           "target_engine_api": meta.get("target_engine_api", "1.0.0"),
           "layers": {"sprites": "sprite_pack.json", "audio": "audio_pack.json"}}
    validate_mod_manifest(mod)
    characters = validate_character_assets(catalog, {**images, **sounds})
    if "sprites" in meta:
        definitions = _object(meta["sprites"], "sprites")
    else:
        definitions = {}
        for image in images:
            key = PurePosixPath(image).stem
            _require(key not in definitions, f"Duplicate sprite key {key}; supply sprites metadata")
            definitions[key] = {"image": image}
    sprite = {"format_version": 1, "pack_name": name, "author": author,
              "tile_size": _integer(meta.get("tile_size", 16), "tile_size", 1, 256),
              "default_scale": _integer(meta.get("default_scale", 1), "default_scale", 1, 6),
              "sheets": {path: {"image": path, "format": "png"} for path in images},
              "sprites": {key: _sprite_definition(key, value, images) for key, value in definitions.items()}}
    if "track_overrides" in meta:
        overrides = meta["track_overrides"]
    else:
        overrides = {}
        for path in sounds:
            cue = PurePosixPath(path).stem
            if cue in AUDIO_CUES:
                _require(cue not in overrides, f"Duplicate audio cue {cue}; supply track_overrides metadata")
                overrides[cue] = {"path": path}
    audio = {"format_version": 1, "pack_name": name,
             "track_overrides": _audio_entries(overrides, sounds)}
    referenced_sounds = {entry["path"] for entry in audio["track_overrides"].values()}
    for row in characters["characters"]:
        for move in row["special_moves"].values():
            referenced_sounds.update(path for part, path in move.items() if part in ("sfx", "bgm"))
    for path in sounds:
        _require(path in referenced_sounds,
                 f"Unmapped WAV {path}; use an engine cue filename or track_overrides metadata")
    return dict(zip(JSON_FILES, (sprite, audio, characters, mod)))


def _inspect_assets(files: Mapping[str, Path]) -> tuple[dict, dict, dict]:
    images, sounds, hashes = {}, {}, {}
    for relative, path in files.items():
        suffix = PurePosixPath(relative).suffix.lower()
        if suffix not in (".png", ".wav"):
            continue
        data = _read(path, MAX_ASSET_BYTES)
        try:
            if suffix == ".png":
                images[relative] = inspect_png(data)
            else:
                sounds[relative] = inspect_wav(data)
        except PackBuildError as exc:
            raise PackBuildError(f"{relative}: {exc}") from exc
        hashes[relative] = hashlib.sha256(data).hexdigest()
    return images, sounds, hashes


def build_pack(source: os.PathLike | str, output: os.PathLike | str, *,
               metadata: Mapping | os.PathLike | str | None = None,
               characters: Mapping | os.PathLike | str | None = None) -> Path:
    """Validate first, stage privately, then publish a new pack directory."""
    root = _absolute_no_links(source)
    destination = _absolute_no_links(output)
    _require(not _inside(destination, root) and not _inside(root, destination),
             "Source and output directories must be separate, without nesting")
    _require(not os.path.lexists(destination), f"Output already exists: {destination}")
    _require(destination.parent.is_dir(), f"Output parent must already exist: {destination.parent}")
    files = _inventory(root)
    images, sounds, hashes = _inspect_assets(files)
    _require(bool(images or sounds), "Source contains no PNG or WAV assets")
    meta = _configuration(metadata, "pack_metadata.json", files, {})
    catalog = _configuration(characters, "character_metadata.json", files,
                             {"version": 1, "characters": []})
    documents = _documents(meta, catalog, images, sounds)
    encoded = {name: _json_bytes(value, MAX_JSON_BYTES if name == "character_assets.json"
                                else 4 * 1024 * 1024) for name, value in documents.items()}
    # Never replace an existing folder, even when validation/staging fails.
    with tempfile.TemporaryDirectory(prefix=".classic-assets-", dir=destination.parent) as temp:
        stage = Path(temp) / "pack"
        stage.mkdir()
        for relative in sorted(hashes):
            source_path = _absolute_no_links(files[relative])
            data = _read(source_path, MAX_ASSET_BYTES)
            _require(hashlib.sha256(data).hexdigest() == hashes[relative],
                     f"Source asset changed during build: {relative}")
            target = stage.joinpath(*relative.split("/"))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        for name, data in encoded.items():
            target = stage / name
            _require(not target.exists(), f"Source path collides with generated file: {name}")
            target.write_bytes(data)
            hashes[name] = hashlib.sha256(data).hexdigest()
        checksum_text = "".join(f"{hashes[name]}  {name}\n" for name in sorted(hashes))
        (stage / CHECKSUM_FILE).write_bytes(checksum_text.encode("utf-8"))
        validate_pack(stage)
        _absolute_no_links(destination)
        _require(not os.path.lexists(destination), f"Output already exists: {destination}")
        stage.rename(destination)
    return destination


def _validate_sprite_manifest(obj: Any, images: Mapping) -> None:
    fields = {"format_version", "pack_name", "author", "tile_size", "default_scale", "sheets", "sprites"}
    root = _object(obj, "sprite manifest", fields, fields)
    _integer(root["format_version"], "sprite format_version", 1, 1)
    _text(root["pack_name"], "sprite pack_name", nonblank=True)
    _text(root["author"], "sprite author", nonblank=True)
    _integer(root["tile_size"], "tile_size", 1, 256)
    _integer(root["default_scale"], "default_scale", 1, 6)
    sheets = _object(root["sheets"], "sheets")
    for entry in sheets.values():
        sheet = _object(entry, "sheet", {"image", "format"}, {"image", "format"})
        _require(sheet["format"] == "png", "Sheet format must be png")
        _asset_reference(sheet["image"], images, ".png")
    for key, entry in _object(root["sprites"], "sprites").items():
        definition = _object(entry, "sprite", {"sheet", "x", "y", "w", "h", "anchor_x",
                             "anchor_y", "flip_x", "flip_y", "palette_swap"}, {"sheet"})
        sheet_id = definition["sheet"]
        _require(isinstance(sheet_id, str) and sheet_id in sheets, "Sprite references unknown sheet")
        _sprite_definition(key, {"image": sheets[sheet_id]["image"],
                                **{k: v for k, v in definition.items() if k != "sheet"}}, images)


def validate_pack(directory: os.PathLike | str) -> dict[str, str]:
    """Verify the builder's pack schemas, all references, media and SHA256SUMS.

    This checks accidental changes and unsafe contents, not publisher identity:
    an attacker who can rewrite assets and the checksum index can rehash a pack.
    """
    root = _absolute_no_links(directory)
    files = _inventory(root)
    _require(all(name in files for name in (*JSON_FILES, CHECKSUM_FILE)),
             "Pack missing required JSON documents or SHA256SUMS")
    for name in files:
        _require(name in (*JSON_FILES, CHECKSUM_FILE) or
                 PurePosixPath(name).suffix.lower() in (".png", ".wav"),
                 f"Unexpected file in built pack: {name}")
    try:
        index = _read(files[CHECKSUM_FILE], MAX_JSON_BYTES).decode("utf-8")
    except UnicodeError as exc:
        raise PackBuildError("SHA256SUMS is not UTF-8") from exc
    hashes = {}
    _require(index.endswith("\n"), "SHA256SUMS must end with LF")
    # Unicode path components may contain U+0085/U+2028, which splitlines()
    # treats as newlines. The index's only delimiter is the literal LF byte.
    for line in index.split("\n")[:-1]:
        _require(re.fullmatch(r"[0-9a-f]{64}  .+", line) is not None, "Malformed SHA256SUMS line")
        digest, name = line[:64], line[66:]
        validate_relative_path(name)
        _require(name != CHECKSUM_FILE and name not in hashes, "Duplicate/self checksum entry")
        hashes[name] = digest
    _require(set(hashes) == files.keys() - {CHECKSUM_FILE}, "SHA256SUMS file list mismatch")
    _require(index == "".join(f"{hashes[name]}  {name}\n" for name in sorted(hashes)),
             "SHA256SUMS must be sorted with LF line endings")
    for name, digest in hashes.items():
        _require(hashlib.sha256(_read(files[name], MAX_ASSET_BYTES)).hexdigest() == digest,
                 f"SHA-256 mismatch: {name}")
    images, sounds, _ = _inspect_assets(files)
    documents = {name: _parse_json(_read(files[name], MAX_JSON_BYTES), name) for name in JSON_FILES}
    for name, document in documents.items():
        _json_bytes(document, MAX_JSON_BYTES if name == "character_assets.json" else 4 * 1024 * 1024)
        _require(files[name].stat().st_size <= (MAX_JSON_BYTES if name == "character_assets.json"
                                              else 4 * 1024 * 1024), f"{name}: JSON too large")
    _validate_sprite_manifest(documents["sprite_pack.json"], images)
    audio = _object(documents["audio_pack.json"], "audio manifest",
                    {"format_version", "pack_name", "track_overrides"},
                    {"format_version", "pack_name", "track_overrides"})
    _integer(audio["format_version"], "audio format_version", 1, 1)
    _text(audio["pack_name"], "audio pack_name", nonblank=True)
    _audio_entries(audio["track_overrides"], sounds)
    validate_character_assets(documents["character_assets.json"], {**images, **sounds})
    mod = documents["mod_manifest.json"]
    validate_mod_manifest(mod)
    _require(mod["layers"] == {"sprites": "sprite_pack.json", "audio": "audio_pack.json"},
             "Builder pack must declare its sprite and audio manifests")
    return hashes


CLASSIC_PORTRAIT_PALETTE_PRESETS = {
    "nankatsu_blue": {"jersey": 0x1E6BD6FF, "trim": 0xFFFFFFFF, "shorts": 0x112244FF, "skin": 0xF5C29BFF, "hair": 0x241B18FF},
    "toho_navy": {"jersey": 0x1B263BFF, "trim": 0xE0E1DDFF, "shorts": 0x0D1B2AFF, "skin": 0xEEB890FF, "hair": 0x161414FF},
    "furano_green": {"jersey": 0x2D6A4FFF, "trim": 0xF8F9FAFF, "shorts": 0x1B4332FF, "skin": 0xF4C5A0FF, "hair": 0x4A2E20FF},
    "musashi_crimson": {"jersey": 0x9E2A2BFF, "trim": 0xFFF3B0FF, "shorts": 0x540B0EFF, "skin": 0xF7C9A6FF, "hair": 0x2B2120FF},
    "azumaichi_gold": {"jersey": 0xD99A22FF, "trim": 0x1D2D44FF, "shorts": 0x1D2D44FF, "skin": 0xEEB68EFF, "hair": 0x1E1A18FF},
}


def merge_character_palette(profile: Mapping[str, Any], updates: Mapping[str, int]) -> dict[str, Any]:
    """Validate and apply RRGGBBAA palette overrides onto a copy of a character profile."""
    _require(isinstance(profile, Mapping), "Character profile must be a mapping")
    _require(isinstance(updates, Mapping), "Palette updates must be a mapping")
    merged = dict(profile)
    palette = dict(merged.get("kit_palette", {}))
    for key, color in updates.items():
        _require(isinstance(key, str) and re.fullmatch(r"[A-Za-z0-9_-]{1,64}", key) is not None,
                 f"Invalid palette slot key: {key!r}")
        palette[key] = _integer(color, f"kit_palette.{key}", 0, UINT32_MAX)
    merged["kit_palette"] = palette
    return merged


def generate_pixel_portrait_png(palette: Mapping[str, int] | None = None, *,
                                expression: str = "neutral", size: int = 32) -> bytes:
    """Generate a deterministic RGBA PNG pixel-art portrait usable inside asset packs."""
    try:
        from tools import classic_scene_renderer as renderer
    except ImportError:
        import classic_scene_renderer as renderer
    profile = {"id": 0, "names": {"en": "", "ar": "", "ja": ""}, "kit_palette": dict(palette or {})}
    return renderer.render_character_thumbnail_png(
        profile, expression=expression, size=size, show_swatches=False, allow_pillow=False
    )


def import_png_and_quantize_portrait(src_png: str | os.PathLike | bytes,
                                     *,
                                     target_size: int | tuple[int, int] = 16,
                                     palette: str | Mapping[str, int] | Sequence[int] | None = None,
                                     output_path: str | os.PathLike | None = None) -> bytes:
    """Load any custom PNG (file path or bytes), quantize to Classic palette, and downsample to target_size."""
    try:
        from tools import classic_scene_renderer as renderer
    except ImportError:
        import classic_scene_renderer as renderer

    if isinstance(src_png, (bytes, bytearray)):
        raw = bytes(src_png)
        _require(len(raw) <= MAX_ASSET_BYTES, "PNG exceeds maximum allowed asset size")
    else:
        src = Path(src_png)
        _no_links(src)
        _require(src.is_file(), f"Portrait PNG not found: {src_png}")
        raw = _read(src, MAX_ASSET_BYTES)

    inspect_png(raw)
    try:
        img = renderer._decode_image(raw, allow_pillow=True)
    except renderer.ValidationError as exc:
        raise PackBuildError(str(exc)) from exc

    resolved_palette = palette
    if isinstance(palette, str):
        _require(palette in CLASSIC_PORTRAIT_PALETTE_PRESETS, f"Unknown Classic palette preset: {palette}")
        preset_colors = list(CLASSIC_PORTRAIT_PALETTE_PRESETS[palette].values())
        for base_col in (0x10141EFF, 0xFFFFFFFF):
            if base_col not in preset_colors:
                preset_colors.append(base_col)
        resolved_palette = preset_colors

    try:
        quantized, _ = renderer.quantize_rgba_image(img, palette=resolved_palette, target_size=target_size)
    except renderer.ValidationError as exc:
        raise PackBuildError(str(exc)) from exc

    out_bytes = renderer.encode_png(quantized)
    if output_path is not None:
        out = Path(output_path)
        _no_links(out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(out_bytes)
    return out_bytes


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", type=Path, help="Source folder (or built pack with --validate)")
    parser.add_argument("destination", nargs="?", type=Path, help="New output folder")
    parser.add_argument("-o", "--output", type=Path, help="New output folder (alternative to destination)")
    parser.add_argument("--metadata", help="Source-relative pack metadata JSON; defaults to pack_metadata.json")
    parser.add_argument("--characters", "--character-metadata", dest="characters",
                        help="Source-relative character catalog JSON; defaults to character_metadata.json")
    parser.add_argument("--validate", action="store_true", help="Validate an existing builder pack and its checksums")
    args = parser.parse_args(argv)
    if args.validate:
        if args.destination or args.output or args.metadata or args.characters:
            parser.error("--validate accepts only the built pack directory")
    elif bool(args.destination) == bool(args.output):
        parser.error("supply exactly one destination or --output")
    try:
        if args.validate:
            hashes = validate_pack(args.source)
            print(f"PASS: {len(hashes)} files; media, manifests and SHA-256 checksums verified")
        else:
            result = build_pack(args.source, args.output or args.destination,
                                metadata=args.metadata, characters=args.characters)
            print(f"PASS: built {result}; checksums in {CHECKSUM_FILE}")
    except (PackBuildError, OSError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
