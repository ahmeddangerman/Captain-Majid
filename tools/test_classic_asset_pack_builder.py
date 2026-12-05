#!/usr/bin/env python3
"""Synthetic, temporary-only tests; run: python tools/test_classic_asset_pack_builder.py.

No ROM, image/audio dependency, compiler, build tree or engine executable is used.
The expected JSON field names below are the contracts of the four AGY loaders.
"""

from __future__ import annotations

import copy
import hashlib
import json
import os
from pathlib import Path
import stat
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock
import zlib

# Running the requested command must not create tools/__pycache__ alongside the
# two owned files. Child CLI processes also disable bytecode writes.
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import classic_asset_pack_builder as builder


def png_chunk(tag: bytes, payload: bytes = b"") -> bytes:
    return (struct.pack(">I", len(payload)) + tag + payload +
            struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))


def png_bytes(width: int = 4, height: int = 3, *, depth: int = 8,
              color: int = 6, raw: bytes | None = None,
              before: bytes = b"", after: bytes = b"",
              interlace: int = 0, compression: int = 0, filtering: int = 0,
              compressed: bytes | None = None) -> bytes:
    ihdr = struct.pack(">IIBBBBB", width, height, depth, color,
                       compression, filtering, interlace)
    if raw is None:
        channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color, 4)
        row_bytes = (max(1, width) * channels * depth + 7) // 8
        raw = (b"\0" + bytes(row_bytes)) * max(1, height)
    return (builder.PNG_SIGNATURE + png_chunk(b"IHDR", ihdr) + before +
            png_chunk(b"IDAT", zlib.compress(raw) if compressed is None else compressed) +
            after + png_chunk(b"IEND"))


def riff_chunk(tag: bytes, payload: bytes) -> bytes:
    return tag + struct.pack("<I", len(payload)) + payload + (b"\0" if len(payload) & 1 else b"")


def riff_bytes(*chunks: bytes) -> bytes:
    payload = b"WAVE" + b"".join(chunks)
    return b"RIFF" + struct.pack("<I", len(payload)) + payload


def wav_fmt(*, encoding: int = 1, channels: int = 1, rate: int = 22050,
            bits: int = 16, align: int | None = None,
            byte_rate: int | None = None, extensible: bool = False,
            valid_bits: int | None = None, guid_tail: bytes | None = None,
            extra_size: int = 22) -> bytes:
    if align is None:
        align = channels * (bits // 8)
    if byte_rate is None:
        byte_rate = rate * align
    fmt = struct.pack("<HHIIHH", 0xFFFE if extensible else encoding,
                      channels, rate, byte_rate, align, bits)
    if extensible:
        fmt += struct.pack("<HHII", extra_size, bits if valid_bits is None else valid_bits,
                           0, encoding)
        fmt += (bytes.fromhex("00001000800000aa00389b71") if guid_tail is None else guid_tail)
    return riff_chunk(b"fmt ", fmt)


def wav_bytes(*, encoding: int = 1, channels: int = 1, rate: int = 22050,
              bits: int = 16, frames: int = 8, samples: bytes | None = None,
              before: bytes = b"", after: bytes = b"", **fmt_options) -> bytes:
    if samples is None:
        if encoding == 3:
            samples = struct.pack("<f", 0.25) * (frames * channels)
        elif bits == 8:
            samples = bytes([128]) * (frames * channels)
        else:
            samples = bytes((bits // 8) * frames * channels)
    return riff_bytes(before, wav_fmt(encoding=encoding, channels=channels, rate=rate,
                                     bits=bits, **fmt_options),
                      riff_chunk(b"data", samples), after)


def json_bytes(value) -> bytes:
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode("utf-8")


def rehash(directory: Path) -> None:
    """Independent sha256sum-style writer for adversarial schema tests."""
    rows = []
    for path in sorted(directory.rglob("*"), key=lambda p: p.relative_to(directory).as_posix()):
        if path.is_file() and path.name != "SHA256SUMS":
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            rows.append(f"{digest}  {path.relative_to(directory).as_posix()}\n")
    (directory / "SHA256SUMS").write_bytes("".join(rows).encode("utf-8"))


class PackFixture(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="classic-asset-builder-test-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.source = self.root / "source"
        self.source.mkdir()
        self.output = self.root / "pack"

    def put(self, relative: str, data: bytes) -> Path:
        path = self.source.joinpath(*relative.split("/"))
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def assets(self):
        self.put("sprites/player_idle.png", png_bytes())
        self.put("portraits/portrait_actor_1.png", png_bytes(3, 4))
        self.put("music/title_theme.wav", wav_bytes(channels=2, frames=12))
        self.put("sfx/menu_confirm.wav", wav_bytes(bits=8, rate=8000, frames=7))
        self.put("sfx/ball_kick_pass.wav", wav_bytes(encoding=3, bits=32, channels=2, rate=48000))

    def metadata(self):
        return {
            "pack_id": "sample-art_2", "version": "2.3.4",
            "title": {"en": "Sample art", "ar": "رسومات تجريبية", "ja": "サンプル"},
            "description": {"en": "Synthetic\nassets", "ar": "أصول اختبار"},
            "author": "Test Artist", "license": "CC0-1.0",
            "target_engine_api": "1.0.0", "tile_size": 8, "default_scale": 2,
        }

    def characters(self):
        return {"version": 1, "characters": [
            {"id": 300, "names": {"en": "New player"}},
            {"id": 1, "names": {"en": "Player", "ar": "ماجد", "ja": "つばさ"},
             "kit_palette": {"jersey": 0x112233FF, "transparent": 0},
             "field_clips": {"run": {"frames": ["sprites/player_idle.png",
                                                   "portraits/portrait_actor_1.png"],
                                        "frame_ticks": 3, "loop": True}},
             "portraits": {"neutral": "portraits/portrait_actor_1.png"},
             "cinema_layers": {"background": "sprites/player_idle.png"},
             "special_moves": {"42": {"visual": "sprites/player_idle.png",
                                        "sfx": "sfx/ball_kick_pass.wav",
                                        "bgm": "music/title_theme.wav"}}},
        ]}

    def build(self, **kwargs):
        return builder.build_pack(self.source, self.output, **kwargs)

    def read_json(self, name):
        return json.loads((self.output / name).read_text(encoding="utf-8"))

    def alter_json(self, name, change):
        obj = self.read_json(name)
        change(obj)
        (self.output / name).write_bytes(json_bytes(obj))
        rehash(self.output)

    def assert_clean_failure(self, **kwargs):
        with self.assertRaises((builder.PackBuildError, OSError)):
            self.build(**kwargs)
        self.assertFalse(self.output.exists())
        self.assertFalse(list(self.root.glob(".classic-assets-*")))

    def cli(self, *args):
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONIOENCODING="utf-8")
        return subprocess.run([sys.executable, "-B", str(Path(builder.__file__)), *map(str, args)],
                              cwd=self.root, env=env, capture_output=True,
                              text=True, encoding="utf-8", timeout=30)


class FullBuildTests(PackFixture):
    def test_full_pack_matches_all_four_engine_schemas_and_checksums(self):
        self.assets()
        self.put("pack_metadata.json", json_bytes(self.metadata()))
        self.put("character_metadata.json", json_bytes(self.characters()))
        result = self.build()
        self.assertEqual(result, self.output)
        self.assertEqual(set(p.name for p in self.output.iterdir() if p.is_file()),
                         {"sprite_pack.json", "audio_pack.json", "character_assets.json",
                          "mod_manifest.json", "SHA256SUMS"})
        sprite = self.read_json("sprite_pack.json")
        self.assertEqual(set(sprite), {"format_version", "pack_name", "author", "tile_size",
                                      "default_scale", "sheets", "sprites"})
        self.assertEqual((sprite["format_version"], sprite["tile_size"], sprite["default_scale"]), (1, 8, 2))
        self.assertEqual(sprite["sheets"]["sprites/player_idle.png"],
                         {"image": "sprites/player_idle.png", "format": "png"})
        idle = sprite["sprites"]["player_idle"]
        self.assertEqual(idle, {"sheet": "sprites/player_idle.png", "x": 0, "y": 0,
                               "w": 4, "h": 3, "anchor_x": 2, "anchor_y": 2,
                               "flip_x": False, "flip_y": False, "palette_swap": True})
        audio = self.read_json("audio_pack.json")
        self.assertEqual(set(audio), {"format_version", "pack_name", "track_overrides"})
        self.assertEqual(audio["format_version"], 1)
        self.assertEqual(audio["track_overrides"]["title_theme"], {
            "path": "music/title_theme.wav", "loop_start_sample": 0,
            "loop_end_sample": 12, "gain_db": 0.0})
        self.assertEqual(audio["track_overrides"]["menu_confirm"]["loop_end_sample"], 7)
        characters = self.read_json("character_assets.json")
        self.assertEqual(set(characters), {"version", "characters"})
        self.assertEqual(characters["version"], 1)
        self.assertEqual([row["id"] for row in characters["characters"]], [1, 300])
        player = characters["characters"][0]
        self.assertEqual(set(player), {"id", "names", "kit_palette", "field_clips",
                                      "portraits", "cinema_layers", "special_moves"})
        self.assertEqual(player["names"]["ar"], "ماجد")
        self.assertEqual(player["names"]["ja"], "つばさ")
        self.assertEqual(player["kit_palette"]["transparent"], 0)
        self.assertEqual(player["special_moves"]["42"]["sfx"], "sfx/ball_kick_pass.wav")
        mod = self.read_json("mod_manifest.json")
        self.assertEqual(set(mod), {"schema_version", "pack_id", "version", "title",
                                   "description", "author", "license", "target_engine_api", "layers"})
        self.assertEqual(mod["schema_version"], 1)
        self.assertEqual(mod["pack_id"], "sample-art_2")
        self.assertEqual(mod["layers"], {"sprites": "sprite_pack.json", "audio": "audio_pack.json"})
        self.assertNotIn("characters", mod["layers"])
        builder.validate_mod_manifest(mod)
        actual_hashes = builder.validate_pack(self.output)
        lines = (self.output / "SHA256SUMS").read_bytes().decode("utf-8").splitlines()
        names = []
        for line in lines:
            digest, name = line.split("  ", 1)
            names.append(name)
            data = (self.output / name).read_bytes()
            self.assertEqual(digest, hashlib.sha256(data).hexdigest())
            self.assertEqual(actual_hashes[name], digest)
            if name.endswith((".png", ".wav")):
                self.assertEqual(data, (self.source / name).read_bytes())
        self.assertEqual(names, sorted(names))
        self.assertEqual(len(names), 9)

    def test_defaults_create_no_rights_claim_and_empty_character_catalog(self):
        self.put("ball_idle.png", png_bytes(2, 2))
        self.build()
        self.assertEqual(self.read_json("character_assets.json"), {"version": 1, "characters": []})
        mod = self.read_json("mod_manifest.json")
        self.assertEqual((mod["pack_id"], mod["author"], mod["license"]),
                         ("custom-assets", "Unknown", "NOASSERTION"))
        self.assertEqual(self.read_json("audio_pack.json")["track_overrides"], {})
        ball = self.read_json("sprite_pack.json")["sprites"]["ball_idle"]
        self.assertEqual((ball["anchor_x"], ball["anchor_y"], ball["palette_swap"]), (1, 1, False))

    def test_audio_only_source_and_uppercase_media_extensions(self):
        self.put("title_theme.WAV", wav_bytes())
        self.build()
        self.assertEqual(self.read_json("sprite_pack.json")["sprites"], {})
        self.assertEqual(self.read_json("audio_pack.json")["track_overrides"]["title_theme"]["path"], "title_theme.WAV")
        builder.validate_pack(self.output)

    def test_explicit_atlas_rectangles_and_audio_cue_mapping(self):
        self.put("atlas/players.PNG", png_bytes(12, 10))
        self.put("music/custom-name.wav", wav_bytes(frames=20))
        meta = self.metadata()
        meta.update({"sprites": {"player_run": {"image": "atlas/players.PNG", "x": 4,
                     "y": 2, "w": 6, "h": 7, "anchor_x": -2, "anchor_y": 9,
                     "flip_x": True, "palette_swap": False}},
                     "track_overrides": {
                         "home_possession_bgm": {"path": "music/custom-name.wav",
                              "loop_start_sample": 4, "loop_end_sample": 18, "gain_db": -6},
                         "away_possession_bgm": {"path": "music/custom-name.wav"}}})
        self.build(metadata=meta)
        sprite = self.read_json("sprite_pack.json")["sprites"]["player_run"]
        self.assertEqual((sprite["x"], sprite["y"], sprite["w"], sprite["h"]), (4, 2, 6, 7))
        self.assertEqual((sprite["anchor_x"], sprite["anchor_y"], sprite["flip_x"]), (-2, 9, True))
        track = self.read_json("audio_pack.json")["track_overrides"]["home_possession_bgm"]
        self.assertEqual((track["loop_start_sample"], track["loop_end_sample"], track["gain_db"]), (4, 18, -6.0))

    def test_character_only_audio_reference_needs_no_global_cue(self):
        self.put("sprites/player_idle.png", png_bytes())
        self.put("portraits/portrait_actor_1.png", png_bytes())
        self.put("custom-effect.wav", wav_bytes())
        catalog = {"version": 1, "characters": [{"id": 1, "special_moves": {
            "0": {"sfx": "custom-effect.wav"}}}]}
        self.build(characters=catalog)
        self.assertEqual(self.read_json("audio_pack.json")["track_overrides"], {})

    def test_nested_metadata_paths_and_programmatic_inputs_are_not_mutated(self):
        self.assets()
        meta, catalog = self.metadata(), self.characters()
        saved_meta, saved_catalog = copy.deepcopy(meta), copy.deepcopy(catalog)
        self.put("metadata/pack.json", json_bytes(meta))
        self.put("metadata/people.json", json_bytes(catalog))
        self.build(metadata="metadata/pack.json", characters="metadata/people.json")
        self.assertFalse((self.output / "metadata").exists())
        second = self.root / "other-pack"
        builder.build_pack(self.source, second, metadata=meta, characters=catalog)
        self.assertEqual(meta, saved_meta)
        self.assertEqual(catalog, saved_catalog)
        self.assertEqual((self.output / "SHA256SUMS").read_bytes(), (second / "SHA256SUMS").read_bytes())

    def test_bytes_repeat_across_source_order_location_metadata_order_and_mtime(self):
        self.assets()
        meta, catalog = self.metadata(), self.characters()
        self.build(metadata=meta, characters=catalog)
        second_source = self.root / "elsewhere"
        second_source.mkdir()
        for path in reversed(list(self.source.rglob("*"))):
            if path.is_file():
                target = second_source / path.relative_to(self.source)
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(path.read_bytes())
                os.utime(target, (1000000000, 1000000000))
        reversed_catalog = copy.deepcopy(catalog)
        reversed_catalog["characters"].reverse()
        other = self.root / "again"
        builder.build_pack(second_source, other,
                           metadata=dict(reversed(list(meta.items()))), characters=reversed_catalog)
        first_files = {p.relative_to(self.output).as_posix(): p.read_bytes()
                       for p in self.output.rglob("*") if p.is_file()}
        next_files = {p.relative_to(other).as_posix(): p.read_bytes()
                      for p in other.rglob("*") if p.is_file()}
        self.assertEqual(first_files, next_files)

    def test_safe_unrelated_files_are_scanned_but_not_copied(self):
        self.put("player_idle.png", png_bytes())
        self.put("README.txt", b"Synthetic test assets")
        self.build()
        self.assertFalse((self.output / "README.txt").exists())

    def test_unicode_asset_paths_and_non_lf_line_separators_roundtrip(self):
        relative = "صور\u0085\u2028/player_idle.png"
        self.put(relative, png_bytes())
        self.build()
        hashes = builder.validate_pack(self.output)
        self.assertIn(relative, hashes)
        self.assertEqual((self.output / relative).read_bytes(), png_bytes())
        self.assertIn(relative, (self.output / "SHA256SUMS").read_text(encoding="utf-8"))


class PngTests(unittest.TestCase):
    def test_supported_png_depths_and_color_types(self):
        for color, depths in {0: (1, 2, 4, 8, 16), 2: (8, 16),
                              3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}.items():
            for depth in depths:
                with self.subTest(color=color, depth=depth):
                    before = png_chunk(b"PLTE", bytes(6)) if color == 3 else b""
                    result = builder.inspect_png(png_bytes(5, 2, color=color, depth=depth, before=before))
                    self.assertEqual((result.width, result.height, result.color_type, result.bit_depth),
                                     (5, 2, color, depth))

    def test_png_filters_ancillary_chunks_and_split_idat(self):
        for filter_id in range(5):
            with self.subTest(filter=filter_id):
                result = builder.inspect_png(png_bytes(2, 2, raw=(bytes([filter_id]) + bytes(8)) * 2,
                                                       before=png_chunk(b"tEXt", b"Note\0Synthetic")))
                self.assertEqual(result.width, 2)
        raw = b"\0" + bytes(16)
        compressed = zlib.compress(raw)
        image = (builder.PNG_SIGNATURE + png_chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 1, 8, 6, 0, 0, 0)) +
                 png_chunk(b"IDAT", compressed[:3]) + png_chunk(b"IDAT", compressed[3:]) + png_chunk(b"IEND"))
        self.assertEqual(builder.inspect_png(image).height, 1)

    def test_indexed_png_filters_and_transparency(self):
        palette = png_chunk(b"PLTE", b"\0\0\0\xff\xff\xff") + png_chunk(b"tRNS", b"\0\xff")
        rows = {
            0: b"\0\0\1\0\0\1\0\1",  # rows [0,1,0] and [1,0,1]
            1: b"\1\0\1\xff\1\1\xff\1",
            2: b"\2\0\1\0\2\1\xff\1",
            3: b"\3\0\1\0\3\1\xff\1",
            4: b"\4\0\1\xff\4\1\xff\1",
        }
        # Filters 3/4 are also covered with all-zero pixels, whose encoded
        # prediction is exactly zero for each row and each filter.
        for filter_id in range(5):
            raw = (bytes([filter_id]) + bytes(3)) * 2
            result = builder.inspect_png(png_bytes(3, 2, color=3, raw=raw, before=palette))
            self.assertEqual(result.color_type, 3)
        for filter_id in range(5):
            builder.inspect_png(png_bytes(3, 2, color=3, raw=rows[filter_id], before=palette))

    def test_malformed_png_matrix(self):
        valid = png_bytes()
        ihdr = png_chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 3, 8, 6, 0, 0, 0))
        corrupt_crc = bytearray(valid)
        corrupt_crc[29] ^= 1
        cases = {
            "signature": b"not a PNG", "short chunk header": valid[:12],
            "truncated chunk": valid[:-3], "CRC": bytes(corrupt_crc),
            "zero width": png_bytes(0, 1), "too wide": png_bytes(8193, 1),
            "too high": png_bytes(1, 8193), "invalid depth": png_bytes(depth=3),
            "invalid color": png_bytes(color=1), "interlace": png_bytes(interlace=1),
            "compression": png_bytes(compression=1), "filter method": png_bytes(filtering=1),
            "scanline filter": png_bytes(1, 1, raw=b"\5\0\0\0\0"),
            "bad zlib": png_bytes(compressed=b"garbage"),
            "truncated zlib": png_bytes(compressed=zlib.compress(bytes(51))[:-1]),
            "too few pixels": png_bytes(raw=bytes(50)), "too many pixels": png_bytes(raw=bytes(52)),
            "trailing compressed": png_bytes(compressed=zlib.compress(bytes(51)) + b"trailing"),
            "missing IEND": valid[:-12], "trailing bytes": valid + b"x",
            "no IHDR": builder.PNG_SIGNATURE + png_chunk(b"IDAT", b"x") + png_chunk(b"IEND"),
            "duplicate IHDR": png_bytes(before=ihdr),
            "no IDAT": builder.PNG_SIGNATURE + ihdr + png_chunk(b"IEND"),
            "nonempty IEND": valid[:-12] + png_chunk(b"IEND", b"x"),
            "critical chunk": png_bytes(before=png_chunk(b"ABCD")),
            "invalid chunk tag": png_bytes(before=png_chunk(b"a1CD")),
            "reserved chunk bit": png_bytes(before=png_chunk(b"abca")),
            "indexed missing palette": png_bytes(color=3),
            "palette bad length": png_bytes(color=3, before=png_chunk(b"PLTE", bytes(4))),
            "palette index": png_bytes(1, 1, color=3, raw=b"\0\2", before=png_chunk(b"PLTE", bytes(6))),
            "palette over bitdepth": png_bytes(1, 1, color=3, depth=1, before=png_chunk(b"PLTE", bytes(9))),
            "bad transparency": png_bytes(before=png_chunk(b"tRNS", bytes(2))),
            "late palette": png_bytes(after=png_chunk(b"PLTE", bytes(6))),
        }
        for label, data in cases.items():
            with self.subTest(label=label), self.assertRaises(builder.PackBuildError):
                builder.inspect_png(data)

    def test_nonconsecutive_idat_rejected(self):
        header = png_chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
        compressed = zlib.compress(bytes(5))
        image = (builder.PNG_SIGNATURE + header + png_chunk(b"IDAT", compressed[:2]) +
                 png_chunk(b"tEXt", b"x\0y") + png_chunk(b"IDAT", compressed[2:]) + png_chunk(b"IEND"))
        with self.assertRaisesRegex(builder.PackBuildError, "consecutive"):
            builder.inspect_png(image)

    def test_dimension_bound_stops_compression_bomb(self):
        data = png_bytes(1, 1, compressed=zlib.compress(bytes(2 * 1024 * 1024)))
        with self.assertRaisesRegex(builder.PackBuildError, "dimensions"):
            builder.inspect_png(data)

    def test_multiblock_inflate_accepts_large_valid_image(self):
        self.assertEqual(builder.inspect_png(png_bytes(1024, 300)).height, 300)


class WavTests(unittest.TestCase):
    def test_pcm8_pcm16_float32_mono_stereo_and_sample_rate_boundaries(self):
        for encoding, bits, name in ((1, 8, "PCM8"), (1, 16, "PCM16"), (3, 32, "Float32")):
            for channels in (1, 2):
                for rate in (8000, 22050, 44100, 48000, 192000):
                    with self.subTest(encoding=name, channels=channels, rate=rate):
                        info = builder.inspect_wav(wav_bytes(encoding=encoding, bits=bits,
                                                             channels=channels, rate=rate, frames=7))
                        self.assertEqual((info.encoding, info.channels, info.sample_rate,
                                          info.bits_per_sample, info.frame_count), (name, channels, rate, bits, 7))

    def test_extensible_wav_formats(self):
        for encoding, bits in ((1, 8), (1, 16), (3, 32)):
            for valid_bits in (0, bits):
                with self.subTest(encoding=encoding, bits=bits, valid_bits=valid_bits):
                    result = builder.inspect_wav(wav_bytes(encoding=encoding, bits=bits,
                                                           extensible=True, valid_bits=valid_bits))
                    self.assertEqual(result.bits_per_sample, bits)

    def test_unknown_odd_chunks_reordered_chunks_and_zero_byte_rate(self):
        data = wav_bytes(before=riff_chunk(b"JUNK", b"odd"), after=riff_chunk(b"LIST", b"info"), byte_rate=0)
        self.assertEqual(builder.inspect_wav(data).frame_count, 8)
        self.assertEqual(builder.inspect_wav(riff_bytes(riff_chunk(b"data", bytes(4)), wav_fmt())).frame_count, 2)

    def test_finite_float_samples_outside_unit_range_are_supported(self):
        data = wav_bytes(encoding=3, bits=32, samples=struct.pack("<fff", -2, 0, 1e20))
        self.assertEqual(builder.inspect_wav(data).frame_count, 3)

    def test_malformed_wav_matrix(self):
        valid = wav_bytes()
        truncated_chunk = b"data" + struct.pack("<I", 8) + bytes(2)
        cases = {
            "short header": b"RIFF", "signature": b"RIFX" + valid[4:],
            "wrong form": valid[:8] + b"AVI " + valid[12:],
            "truncated RIFF": valid[:-1], "trailing data": valid + b"payload",
            "short chunk header": riff_bytes(b"abc"),
            "truncated chunk payload": riff_bytes(wav_fmt(), truncated_chunk),
            "no fmt": riff_bytes(riff_chunk(b"data", bytes(4))),
            "no data": riff_bytes(wav_fmt()),
            "empty data": wav_bytes(samples=b""),
            "duplicate fmt": riff_bytes(wav_fmt(), wav_fmt(), riff_chunk(b"data", bytes(4))),
            "duplicate data": wav_bytes(after=riff_chunk(b"data", bytes(4))),
            "short fmt": riff_bytes(riff_chunk(b"fmt ", bytes(8)), riff_chunk(b"data", bytes(4))),
            "compressed format": wav_bytes(encoding=6),
            "PCM24": wav_bytes(bits=24), "float16": wav_bytes(encoding=3, bits=16),
            "zero channels": wav_bytes(channels=0), "surround": wav_bytes(channels=3),
            "low rate": wav_bytes(rate=7999), "high rate": wav_bytes(rate=192001),
            "block align": wav_bytes(align=1), "byte rate": wav_bytes(byte_rate=1),
            "partial frame": wav_bytes(samples=b"\0\0\0"),
            "missing pad": riff_bytes(wav_fmt(bits=8), b"data\1\0\0\0\x80"),
            "short extensible": riff_bytes(riff_chunk(b"fmt ", struct.pack("<HHIIHH", 0xFFFE, 1, 22050, 44100, 2, 16)),
                                           riff_chunk(b"data", bytes(4))),
            "extensible valid bits": wav_bytes(extensible=True, valid_bits=12),
            "extensible GUID": wav_bytes(extensible=True, guid_tail=bytes(12)),
            "extensible size": wav_bytes(extensible=True, extra_size=21),
            "extensible format": wav_bytes(encoding=6, extensible=True),
        }
        for number in (float("nan"), float("inf"), -float("inf")):
            cases[str(number)] = wav_bytes(encoding=3, bits=32, samples=struct.pack("<f", number))
        for label, data in cases.items():
            with self.subTest(label=label), self.assertRaises(builder.PackBuildError):
                builder.inspect_wav(data)


class SafetyTests(PackFixture):
    def test_required_forbidden_extensions_and_disguised_suffixes(self):
        self.put("player_idle.png", png_bytes())
        for extension in ("nes", "ips", "cmjpack", "cmjpdist", "cmjball", "ram", "exe", "dll"):
            for suffix in (f".{extension}", f".{extension.upper()}", f".{extension}.png"):
                with self.subTest(suffix=suffix):
                    bad = self.put("hidden/payload" + suffix, b"private")
                    try:
                        with self.assertRaisesRegex(builder.PackBuildError, "Forbidden"):
                            self.build()
                        self.assertFalse(self.output.exists())
                    finally:
                        bad.unlink()

    def test_forbidden_directory_components_and_other_engine_bans(self):
        for path in ("private.nes/file.png", "payload.cmjpdist/file.wav", "save.state108",
                     "sound.nsf.wav", "art.zip", "game.bps.json", "private.chr", "plugin.so.1"):
            with self.subTest(path=path), self.assertRaises(builder.PackBuildError):
                builder.validate_relative_path(path)
        directory = self.source / "private.cmjpack"
        directory.mkdir()
        self.put("player_idle.png", png_bytes())
        self.assert_clean_failure()

    def test_traversal_absolute_encoded_and_windows_alias_paths(self):
        paths = ("", ".", "..", "../x.png", "a/../x.png", "a/./x.png", "a//x.png",
                 "a/", "/x.png", "\\x.png", "C:/x.png", "C:x.png", "//host/share/x.png",
                 "a\\x.png", "a%2f..%2fx.png", "a.png:stream", "a. /x.png", "a./x.png",
                 "a /x.png", "CON.png", "aux/x.png", "NUL.png", "COM1.png", "lpt0.wav",
                 "COM\u00b9.png", "CONIN$.png", "a\n.png", "a\0.png", "a\x7f.png",
                 "a?.png", "a*.png", 'a".png', "a|.png", "a<.png", "a>.png", "x" * 261)
        for path in paths:
            with self.subTest(path=repr(path)), self.assertRaises(builder.PackBuildError):
                builder.validate_relative_path(path)
        self.assertEqual(builder.validate_relative_path("sprites/player_1-idle.png"), "sprites/player_1-idle.png")
        self.assertEqual(builder.validate_relative_path("صور/لاعب.png"), "صور/لاعب.png")
        with self.assertRaises(builder.PackBuildError):
            builder.validate_relative_path("صور/لاعب.png", character=True)

    def test_metadata_cannot_traverse_or_be_absolute(self):
        self.put("player_idle.png", png_bytes())
        for path in ("../meta.json", "a/../meta.json", str(self.root / "meta.json")):
            with self.subTest(path=path):
                self.assert_clean_failure(metadata=path)

    def test_renamed_rom_or_executable_is_rejected_as_malformed_media(self):
        path = self.put("player_idle.png", b"NES\x1a" + bytes(64))
        self.assert_clean_failure()
        path.unlink()
        self.put("title_theme.wav", b"MZ" + bytes(64))
        self.assert_clean_failure()

    def test_all_media_is_validated_even_if_metadata_does_not_reference_it(self):
        self.put("player_idle.png", png_bytes())
        self.put("unused.png", b"broken")
        self.assert_clean_failure(metadata={"sprites": {}})

    def test_malformed_wav_prevents_any_output(self):
        self.put("player_idle.png", png_bytes())
        self.put("title_theme.wav", wav_bytes()[:-3])
        self.assert_clean_failure()

    def test_existing_output_is_preserved(self):
        self.put("player_idle.png", png_bytes())
        self.output.mkdir()
        marker = self.output / "owned-by-someone-else.txt"
        marker.write_bytes(b"preserve")
        with self.assertRaisesRegex(builder.PackBuildError, "already exists"):
            self.build()
        self.assertEqual(marker.read_bytes(), b"preserve")

    def test_source_output_nesting_and_missing_parent_rejected(self):
        self.put("player_idle.png", png_bytes())
        for output in (self.source, self.source / "pack", self.root,
                       self.root / "missing-parent" / "pack"):
            with self.subTest(output=output), self.assertRaises(builder.PackBuildError):
                builder.build_pack(self.source, output)

    def test_missing_non_directory_and_empty_sources(self):
        for source in (self.root / "missing", self.put("notes.txt", b"nothing"), self.source):
            with self.subTest(source=source), self.assertRaises(builder.PackBuildError):
                builder.build_pack(source, self.output)

    def test_symlink_and_windows_reparse_guards(self):
        target = self.put("player_idle.png", png_bytes())
        for info in (SimpleNamespace(st_mode=stat.S_IFLNK, st_file_attributes=0),
                     SimpleNamespace(st_mode=stat.S_IFDIR, st_file_attributes=0x400)):
            with self.subTest(info=info), mock.patch.object(Path, "lstat", return_value=info):
                with self.assertRaisesRegex(builder.PackBuildError, "Symlink/reparse"):
                    builder._no_links(target)
        link = self.source / "linked.png"
        try:
            link.symlink_to(target)
        except (OSError, NotImplementedError):
            # Windows may deny symlink creation. The lstat/reparse contract
            # above still runs, without requiring Developer Mode or elevation.
            return
        self.assert_clean_failure()

    def test_casefold_collisions_reject_before_opening_second_file(self):
        path = self.put("Player.png", png_bytes())
        alias = self.source / "player.PNG"
        with mock.patch.object(Path, "iterdir", return_value=iter([path, alias])):
            with self.assertRaisesRegex(builder.PackBuildError, "collision"):
                builder._inventory(self.source)

    def test_generated_filename_directory_collision_cleans_staging(self):
        self.put("sprite_pack.json/hero.png", png_bytes())
        self.assert_clean_failure()

    def test_changed_source_asset_during_staging_is_rejected(self):
        asset = self.put("player_idle.png", png_bytes())
        real_read = builder._read
        reads = 0

        def changing_read(path, limit):
            nonlocal reads
            if path == asset:
                reads += 1
                if reads == 2:
                    return png_bytes(2, 2)
            return real_read(path, limit)

        with mock.patch.object(builder, "_read", side_effect=changing_read):
            self.assert_clean_failure()

    def test_staged_validation_failure_cleans_output(self):
        self.put("player_idle.png", png_bytes())
        with mock.patch.object(builder, "validate_pack", side_effect=builder.PackBuildError("injected")):
            self.assert_clean_failure()

    def test_asset_file_size_limit_applied_before_read(self):
        path = self.put("player_idle.png", png_bytes())
        with self.assertRaisesRegex(builder.PackBuildError, "exceeds"):
            builder._read(path, 16)


class MetadataTests(PackFixture):
    def setUp(self):
        super().setUp()
        self.assets()

    def test_mod_manifest_invalid_schema_metadata_versions_and_paths(self):
        self.build(metadata=self.metadata())
        valid = self.read_json("mod_manifest.json")
        changes = [
            ("schema_version", True), ("schema_version", 2), ("schema_version", 1.0),
            ("pack_id", "Bad"), ("pack_id", "a..b"), ("pack_id", "-a"),
            ("pack_id", "a-"), ("pack_id", "x" * 65),
            ("version", "1.0"), ("version", "01.0.0"), ("version", "1.0.0-beta"),
            ("version", "4294967296.0.0"), ("target_engine_api", "2.0.0"),
            ("target_engine_api", "1.0.1"), ("target_engine_api", "0.9.0"),
            ("title", {"en": " \n"}), ("title", {"fr": "Title"}), ("title", "Title"),
            ("title", {"en": "x" * 65537}), ("author", ""), ("license", "\t"),
            ("author", "bad\0author"), ("description", {"en": "bad\x7f"}),
            ("layers", {"characters": "character_assets.json"}),
            ("layers", {"audio": "../audio_pack.json"}),
            ("layers", {"audio": "private.cmjpdist"}),
            ("layers", {"sprites": "C:/sprite_pack.json"}),
            ("checksums", {}),
        ]
        for key, value in changes:
            changed = copy.deepcopy(valid)
            changed[key] = value
            with self.subTest(key=key, value=repr(value)), self.assertRaises(builder.PackBuildError):
                builder.validate_mod_manifest(changed)
        for missing in valid.keys() - {"description"}:
            changed = dict(valid)
            del changed[missing]
            with self.subTest(missing=missing), self.assertRaises(builder.PackBuildError):
                builder.validate_mod_manifest(changed)

    def test_unknown_pack_metadata_rejects_without_output(self):
        self.assert_clean_failure(metadata={"unknown": True})

    def test_duplicate_keys_invalid_utf8_trailing_json_and_nonfinite_numbers(self):
        for data in (b'{"author":"A","author":"B"}', b'{"author":"\xff"}',
                     b'{} {}', b'{"x":NaN}', b'{"x":Infinity}', b'[]', b'{',
                     b'{"title":{"en":"\\ud800"}}'):
            with self.subTest(data=data):
                self.put("pack_metadata.json", data)
                self.assert_clean_failure()

    def test_missing_or_non_json_metadata_path_rejected(self):
        self.put("meta.txt", b"{}")
        for path in ("missing.json", "meta.txt"):
            with self.subTest(path=path):
                self.assert_clean_failure(metadata=path)

    def test_json_depth_and_node_limits(self):
        nested = b"[" * 34 + b"0" + b"]" * 34
        self.put("pack_metadata.json", nested)
        self.assert_clean_failure()
        with self.assertRaisesRegex(builder.PackBuildError, "resource"):
            builder._resource_check([0] * 262144)

    def test_oversized_json_file(self):
        self.put("pack_metadata.json", b" " * (8 * 1024 * 1024 + 1))
        self.assert_clean_failure()

    def test_sprite_rectangle_keys_and_scale_bounds(self):
        base = {"image": "sprites/player_idle.png"}
        changes = {"image": "missing.png", "x": -1, "y": 3, "w": 5, "h": 0,
                   "anchor_x": 1 << 31, "anchor_y": True, "flip_x": 1,
                   "flip_y": None, "palette_swap": "yes", "mystery": 1}
        for key, value in changes.items():
            definition = dict(base, **{key: value})
            with self.subTest(key=key):
                self.assert_clean_failure(metadata={"sprites": {"player_idle": definition}})
        for field, value in (("tile_size", 0), ("tile_size", 257), ("default_scale", 0),
                             ("default_scale", 7), ("default_scale", True)):
            with self.subTest(field=field, value=value):
                self.assert_clean_failure(metadata={field: value})
        self.assert_clean_failure(metadata={"sprites": {"bad/key": base}})

    def test_duplicate_inferred_sprite_names_require_explicit_keys(self):
        self.put("other/player_idle.png", png_bytes())
        self.assert_clean_failure()
        self.build(metadata={"sprites": {"player_idle": {"image": "sprites/player_idle.png"},
                                          "player_alternate": {"image": "other/player_idle.png"}}})

    def test_unknown_unmapped_and_duplicate_audio_cues(self):
        path = self.put("music/custom.wav", wav_bytes())
        self.assert_clean_failure()
        path.unlink()
        self.assert_clean_failure(metadata={"track_overrides": {"invented_cue": {"path": "music/title_theme.wav"}}})
        self.put("other/title_theme.wav", wav_bytes())
        self.assert_clean_failure()

    def test_audio_path_loop_gain_and_entry_key_bounds(self):
        base = {"path": "music/title_theme.wav"}
        changes = {"path": "../title_theme.wav", "loop_start_sample": 12,
                   "loop_end_sample": 13, "gain_db": 25, "unknown": 0}
        entries = [dict(base, **{key: value}) for key, value in changes.items()]
        entries += [dict(base, loop_start_sample=-1), dict(base, loop_start_sample=True),
                    dict(base, loop_end_sample=0), dict(base, loop_end_sample=1.5),
                    dict(base, loop_start_sample=5, loop_end_sample=5),
                    dict(base, gain_db=-61), dict(base, gain_db=True),
                    dict(base, gain_db=float("nan")), dict(base, gain_db=float("inf")),
                    dict(base, gain_db=10 ** 400)]
        # Keep the two other WAV files mapped so each failure tests this entry.
        for index, entry in enumerate(entries):
            overrides = {"title_theme": entry, "menu_confirm": {"path": "sfx/menu_confirm.wav"},
                         "ball_kick_pass": {"path": "sfx/ball_kick_pass.wav"}}
            with self.subTest(index=index):
                self.assert_clean_failure(metadata={"track_overrides": overrides})

    def test_character_profile_validation_matrix(self):
        bad_profiles = [
            {"id": True}, {"id": -1}, {"id": 1.0}, {"id": 1 << 32}, {"names": {}},
            {"id": 1, "unknown": {}}, {"id": 1, "names": {"fr": "Nom"}},
            {"id": 1, "names": {"ar": "bad\nname"}},
            {"id": 1, "names": {"en": "x" * 1025}},
            {"id": 1, "kit_palette": {"bad/key": 0}},
            {"id": 1, "kit_palette": {"jersey": -1}},
            {"id": 1, "kit_palette": {"jersey": 1 << 32}},
            {"id": 1, "kit_palette": {"jersey": True}},
            {"id": 1, "portraits": {"angry": "sprites/player_idle.png"}},
            {"id": 1, "cinema_layers": {"bad/key": "sprites/player_idle.png"}},
            {"id": 1, "special_moves": {"01": {}}},
            {"id": 1, "special_moves": {"4294967296": {}}},
            {"id": 1, "special_moves": {"0": {"unknown": "sprites/player_idle.png"}}},
            {"id": 1, "special_moves": {"0": {"sfx": "sprites/player_idle.png"}}},
        ]
        for index, profile in enumerate(bad_profiles):
            with self.subTest(index=index):
                self.assert_clean_failure(characters={"version": 1, "characters": [profile]})

    def test_character_asset_path_and_reference_matrix(self):
        for path in ("../sprites/player_idle.png", "sprites\\player_idle.png", "missing.png",
                     "bad.exe.png", "image%2epng", "", "C:/sprite.png", "sprites/player_idle.png/.."):
            for field in ("portraits", "cinema_layers", "field_clips", "special_moves"):
                if field == "field_clips":
                    value = {"idle": {"frames": [path], "frame_ticks": 1, "loop": True}}
                elif field == "special_moves":
                    value = {"1": {"visual": path}}
                else:
                    value = {"neutral" if field == "portraits" else "face": path}
                with self.subTest(path=path, field=field):
                    self.assert_clean_failure(characters={"version": 1, "characters": [{"id": 0, field: value}]})

    def test_character_clips_and_catalog_bounds(self):
        base = {"frames": ["sprites/player_idle.png"], "frame_ticks": 1, "loop": True}
        clips = [dict(base, frames=[]), dict(base, frames="image.png"),
                 dict(base, frames=["sprites/player_idle.png"] * 4097),
                 dict(base, frame_ticks=0), dict(base, frame_ticks=True),
                 dict(base, frame_ticks=1 << 32), dict(base, loop=1),
                 {"frames": base["frames"], "loop": True}, dict(base, unknown=0)]
        for index, clip in enumerate(clips):
            with self.subTest(index=index):
                self.assert_clean_failure(characters={"version": 1, "characters": [{"id": 0, "field_clips": {"idle": clip}}]})
        bad_catalogs = [
            {"version": 2, "characters": []}, {"version": True, "characters": []},
            {"version": 1, "characters": {}}, {"version": 1, "characters": [], "unknown": 0},
            {"version": 1, "characters": [{"id": 1}, {"id": 1}]},
            {"version": 1, "characters": [{"id": i} for i in range(4097)]},
            {"version": 1, "characters": [{"id": 1, "field_clips": {"fly": base}}]},
            {"version": 1, "characters": [{"id": 1, "kit_palette": {f"c{i}": 0 for i in range(4097)}}]},
        ]
        for index, catalog in enumerate(bad_catalogs):
            with self.subTest(catalog=index):
                self.assert_clean_failure(characters=catalog)


class PackValidationTests(PackFixture):
    def setUp(self):
        super().setUp()
        self.assets()
        self.build(metadata=self.metadata(), characters=self.characters())

    def test_changed_asset_fails_checksum(self):
        (self.output / "sprites/player_idle.png").write_bytes(png_bytes(2, 2))
        with self.assertRaisesRegex(builder.PackBuildError, "SHA-256 mismatch"):
            builder.validate_pack(self.output)

    def test_missing_document_and_missing_asset_fail(self):
        for name in ("sprite_pack.json", "sprites/player_idle.png"):
            path = self.output / name
            data = path.read_bytes()
            path.unlink()
            try:
                with self.subTest(name=name), self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
            finally:
                path.write_bytes(data)

    def test_unlisted_or_unexpected_files_fail(self):
        extra = self.output / "extra.png"
        extra.write_bytes(png_bytes())
        with self.assertRaisesRegex(builder.PackBuildError, "file list"):
            builder.validate_pack(self.output)
        extra.unlink()
        extra = self.output / "unexpected.txt"
        extra.write_bytes(b"extra")
        rehash(self.output)
        with self.assertRaisesRegex(builder.PackBuildError, "Unexpected"):
            builder.validate_pack(self.output)

    def test_forbidden_file_rejected_even_with_valid_checksum(self):
        (self.output / "hidden.NES").write_bytes(b"private")
        rehash(self.output)
        with self.assertRaisesRegex(builder.PackBuildError, "Forbidden"):
            builder.validate_pack(self.output)

    def test_checksum_index_malformed_duplicate_self_traversal_and_unsorted(self):
        path = self.output / "SHA256SUMS"
        original = path.read_bytes()
        first = original.splitlines(keepends=True)[0]
        cases = [b"bad\n", original + first, original + b"0" * 64 + b"  SHA256SUMS\n",
                 b"0" * 64 + b"  ../outside.png\n", original.replace(b"\n", b"\r\n"),
                 b"".join(reversed(original.splitlines(keepends=True))), b"\xff", b""]
        for index, data in enumerate(cases):
            with self.subTest(index=index):
                path.write_bytes(data)
                with self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
        path.write_bytes(original)

    def test_rehashed_unknown_manifest_fields_are_still_rejected(self):
        for name in builder.JSON_FILES:
            path = self.output / name
            original = path.read_bytes()
            self.alter_json(name, lambda obj: obj.update({"injected": 1}))
            try:
                with self.subTest(name=name), self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
            finally:
                path.write_bytes(original)
                rehash(self.output)

    def test_rehashed_manifest_path_attacks_are_rejected(self):
        changes = [
            ("mod_manifest.json", lambda obj: obj["layers"].update(audio="../outside.json")),
            ("audio_pack.json", lambda obj: obj["track_overrides"]["title_theme"].update(path="../outside.wav")),
            ("sprite_pack.json", lambda obj: obj["sheets"]["sprites/player_idle.png"].update(image="../outside.png")),
            ("character_assets.json", lambda obj: obj["characters"][0]["portraits"].update(neutral="../outside.png")),
        ]
        for name, change in changes:
            path = self.output / name
            original = path.read_bytes()
            self.alter_json(name, change)
            try:
                with self.subTest(name=name), self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
            finally:
                path.write_bytes(original)
                rehash(self.output)

    def test_rehashed_invalid_rectangles_loops_and_missing_sheets_rejected(self):
        changes = [
            ("sprite_pack.json", lambda obj: obj["sprites"]["player_idle"].update(w=999)),
            ("sprite_pack.json", lambda obj: obj["sprites"]["player_idle"].update(sheet="missing")),
            ("audio_pack.json", lambda obj: obj["track_overrides"]["title_theme"].update(loop_end_sample=999)),
        ]
        for name, change in changes:
            path = self.output / name
            original = path.read_bytes()
            self.alter_json(name, change)
            try:
                with self.subTest(name=name), self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
            finally:
                path.write_bytes(original)
                rehash(self.output)

    def test_rehashed_duplicate_json_members_rejected(self):
        (self.output / "mod_manifest.json").write_bytes(b'{"schema_version":1,"schema_version":1}')
        rehash(self.output)
        with self.assertRaisesRegex(builder.PackBuildError, "Duplicate"):
            builder.validate_pack(self.output)

    def test_rehashed_malformed_media_rejected(self):
        for name in ("sprites/player_idle.png", "music/title_theme.wav"):
            path = self.output / name
            original = path.read_bytes()
            path.write_bytes(original[:-4])
            rehash(self.output)
            try:
                with self.subTest(name=name), self.assertRaises(builder.PackBuildError):
                    builder.validate_pack(self.output)
            finally:
                path.write_bytes(original)
                rehash(self.output)


class CliTests(PackFixture):
    def test_cli_build_and_validate_from_unrelated_working_directory(self):
        self.assets()
        self.put("metadata/pack.json", json_bytes(self.metadata()))
        self.put("metadata/characters.json", json_bytes(self.characters()))
        result = self.cli(self.source, "--output", self.output, "--metadata", "metadata/pack.json",
                          "--characters", "metadata/characters.json")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PASS", result.stdout)
        checked = self.cli(self.output, "--validate")
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertIn("SHA-256", checked.stdout)

    def test_cli_positional_destination(self):
        self.put("player_idle.png", png_bytes())
        result = self.cli(self.source, self.output)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_cli_rejections_and_help(self):
        self.put("player_idle.png", b"broken")
        for args in ((self.source, "-o", self.output),
                     (self.root / "missing", "--validate")):
            with self.subTest(args=args):
                result = self.cli(*args)
                self.assertEqual(result.returncode, 1)
                self.assertIn("ERROR:", result.stderr)
                self.assertNotIn("Traceback", result.stderr)
        for args in ((self.source,), (self.source, self.output, "-o", self.output),
                     (self.source, "--validate", "-o", self.output)):
            with self.subTest(args=args):
                self.assertEqual(self.cli(*args).returncode, 2)
        self.assertEqual(self.cli("--help").returncode, 0)

    def test_portrait_palette_presets_and_generated_pixel_portrait(self):
        preset = builder.CLASSIC_PORTRAIT_PALETTE_PRESETS["musashi_crimson"]
        png_data = builder.generate_pixel_portrait_png(preset, expression="determined", size=32)
        info = builder.inspect_png(png_data)
        self.assertEqual((info.width, info.height), (32, 32))

        merged = builder.merge_character_palette({"id": 32, "kit_palette": {"jersey": 0x112233FF}}, preset)
        self.assertEqual(merged["kit_palette"]["jersey"], preset["jersey"])
        with self.assertRaises(builder.PackBuildError):
            builder.merge_character_palette(merged, {"bad key": 0xFFFFFFFF})
        with self.assertRaises(builder.PackBuildError):
            builder.merge_character_palette(merged, {"jersey": -1})

        self.put("portraits/misugi_determined.png", png_data)
        self.put("sfx.wav", wav_bytes())
        chars = {"version": 1, "characters": [{
            "id": 32,
            "names": {"en": "Misugi", "ar": "مازن", "ja": "三杉"},
            "kit_palette": preset,
            "portraits": {"determined": "portraits/misugi_determined.png"},
        }]}
        built = builder.build_pack(self.source, self.output,
                                   metadata={"track_overrides": {"menu_confirm": {"path": "sfx.wav"}}},
                                   characters=chars)
        self.assertTrue((built / "character_assets.json").is_file())

    def test_import_png_and_quantize_portrait_16x16_32x32_and_safety(self):
        from tools import classic_scene_renderer as renderer

        # 64x64 RGBA PNG with transparent corner and off-palette blue/red pixels.
        w, h = 64, 64
        buf = bytearray(w * h * 4)
        for y in range(h):
            for x in range(w):
                off = (y * w + x) * 4
                if x < 8 and y < 8:
                    buf[off:off + 4] = b"\x00\x00\x00\x00"
                elif x < 32:
                    buf[off:off + 4] = bytes((24, 112, 220, 255))
                else:
                    buf[off:off + 4] = bytes((165, 40, 45, 255))
        raw_png = renderer.ImageRGBA(w, h, bytes(buf)).to_png()
        src_png = self.source / "custom_hero.png"
        src_png.parent.mkdir(parents=True, exist_ok=True)
        src_png.write_bytes(raw_png)

        q16 = builder.import_png_and_quantize_portrait(src_png, target_size=16, palette="nankatsu_blue")
        info16 = builder.inspect_png(q16)
        self.assertEqual((info16.width, info16.height), (16, 16))
        img16 = renderer.decode_png(q16)
        self.assertEqual(img16.pixel(0, 0), (0, 0, 0, 0))
        allowed = set(builder.CLASSIC_PORTRAIT_PALETTE_PRESETS["nankatsu_blue"].values()) | {0x10141EFF, 0xFFFFFFFF}
        for py in range(16):
            for px in range(16):
                r, g, b, a = img16.pixel(px, py)
                if a:
                    packed = (r << 24) | (g << 16) | (b << 8) | a
                    self.assertIn(packed, allowed)

        q32 = builder.import_png_and_quantize_portrait(raw_png, target_size=32)
        self.assertEqual((builder.inspect_png(q32).width, builder.inspect_png(q32).height), (32, 32))

        with self.assertRaises(builder.PackBuildError):
            builder.import_png_and_quantize_portrait(b"not a png", target_size=16)


if __name__ == "__main__":
    unittest.main(verbosity=2)
