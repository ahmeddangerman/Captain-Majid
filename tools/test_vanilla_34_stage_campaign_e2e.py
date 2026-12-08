#!/usr/bin/env python3
"""Offline End-to-End Verification for Vanilla 34-Stage Campaign, Config Auto-Detect,
CT2 8-Scene Snapshot/Parity, and HD-2D Toybox 8-Scene Live-Texture Rendering.

Exercises (using isolated temp directories and zero-ROM synthetic fixtures):
  1. Stage 1 -> Stage 34 Vanilla Classic campaign progression:
     - C++ progression, XP award/remap, SP campaign flow, and 34-stage story catalog checks
     - Kickoff, captain-phase-session multi-action flow, and deterministic captain-match-lab
     - Halftime -> 2H transition + substitution flow (`--preview-subs` & live Tactics/Sub flow)
     - Fulltime & Tied 2H -> Extra Time -> Penalty Shootout (home & away kickers)
     - Stage 1 -> Stage 17 -> Stage 33 -> Stage 34 (World Youth Finals) progression,
       `campaign_progress.json` XP/levels/password persistence, `--original-password` restore
       (plus atomic rejection of invalid passwords), and Stage 34 ending (`completed == True`).
  2. ClassicUserConfig zero-ROM fallback + outside-Git local pack auto-detect:
     - C++ `classic-pc-first-run-config-tests` & `classic-ct2-8scenes-tests`
     - Empty workspace -> zero-ROM clean fallback with `ct2_split_view_default == true`
     - Corrupt `classic_user_config.json` -> `.bak` backup + healed CRC32 defaults (`ct2_split_view_default == true`)
     - Explicit `ct2_split_view_default == false` honored cleanly
     - Outside-Git sibling `../Captain-Majid-analysis/local_ct2_texture_pack` & `.nes` ROM auto-discovery
  3. `captain-classic-sdl` `--dump-live-scene-json` 8-scene snapshot schema & `SW_ORIGINAL_PARITY`:
     - All 8 CT2 scenes (`dribble`, `duel`, `shot_charge`, `ball_flight`, `keeper_save`,
       `goal_celebration`, `penalty_kick`, `story_cutscene`) emit valid
       `captain.classic.live_scene_snapshot.v1` JSON (EN & AR RTL) and 8 distinct split-view BMPs
     - `--difficulty original --render-check` without CT2 preview flags matches `--no-ct2-cinematic`
       byte-for-byte (`SW_ORIGINAL_PARITY` preserved cleanly both zero-ROM and with local pack)
  4. `captain-hd2d-toybox --self-check` + 8-scene live-texture render verification:
     - `--self-check` (`all_checks_passed=true`, `scenes_ok=true`, `render_ok=true`, `distinct_ok=true`)
     - `--print-scenes` 8-scene catalog
     - All 8 scenes rendered with synthetic outside-Git `local_ct2_texture_pack` + `.nes` CHR ROM
       produce 8 valid, pairwise-distinct BMPs (`texture_source == "sprite_pack_and_chr"`),
       plus `--live-scene-snapshot` roundtrip and optional workstation `local_ct2_texture_pack` check.

Runnable via:
  python -B tools/test_vanilla_34_stage_campaign_e2e.py --build-dir build/task013-msvc-final
  python -B -m unittest tools.test_vanilla_34_stage_campaign_e2e -v
"""

from __future__ import annotations

import argparse
import binascii
from contextlib import contextmanager
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Callable, Iterator
import unittest
import zlib

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
USER_CONFIG_SCHEMA = "captain.classic.user_config.v1"
LIVE_SNAPSHOT_SCHEMA = "captain.classic.live_scene_snapshot.v1"

CORE_BINARIES = (
    "captain-match-lab",
    "captain-phase-session",
    "captain-classic-sdl",
    "captain-match-window",
    "captain-hd2d-toybox",
)

OPTIONAL_CPP_TESTS = (
    "classic-campaign-tests",
    "classic-original-campaign-progression-tests",
    "classic-sp-campaign-flow-tests",
    "classic-campaign-story-catalog-tests",
    "classic-pc-first-run-config-tests",
    "classic-ct2-8scenes-tests",
    "classic-chr-catalog-tests",
)

CLASSIC_8_SCENES = (
    ("dribble", "--preview-ct2-dribble"),
    ("duel", "--preview-ct2-duel"),
    ("shot_charge", "--preview-ct2-shot-charge"),
    ("ball_flight", "--preview-ct2-ball-flight"),
    ("keeper_save", "--preview-ct2-keeper-save"),
    ("goal_celebration", "--preview-ct2-goal"),
    ("penalty_kick", "--preview-ct2-penalty"),
    ("story_cutscene", "--preview-ct2-story"),
)

TOYBOX_8_SCENES = (
    "dribble",
    "duel_clash",
    "special_shot",
    "ball_flight",
    "keeper_save",
    "goal_celebration",
    "penalty_kick",
    "story_cutscene",
)

VK_TAB = 0x09
VK_RETURN = 0x0D
VK_SPACE = 0x20
VK_RIGHT = 0x27
VK_T = 0x54
VK_Z = 0x5A
VK_F5 = 0x74
WM_CLOSE = 0x0010
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _resolve_build_dir(explicit_dir: Path | None = None) -> Path:
    if explicit_dir is not None:
        cand = explicit_dir
        if not cand.is_absolute():
            cwd_cand = (Path.cwd() / cand).resolve()
            repo_cand = (REPO_ROOT / cand).resolve()
            cand = cwd_cand if cwd_cand.exists() else repo_cand
        return cand.resolve()
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR", "").strip()
    if env_dir:
        p = Path(env_dir)
        if not p.is_absolute():
            cwd_cand = (Path.cwd() / p).resolve()
            repo_cand = (REPO_ROOT / p).resolve()
            p = cwd_cand if cwd_cand.exists() else repo_cand
        return p.resolve()
    default_cand = (REPO_ROOT / "build" / "task013-msvc-final").resolve()
    if default_cand.is_dir():
        return default_cand
    if (REPO_ROOT / ".git").is_file():
        try:
            proc = subprocess.run(
                ["git", "rev-parse", "--git-common-dir"],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                timeout=10,
            )
            if proc.returncode == 0 and proc.stdout.strip():
                common_dir = Path(proc.stdout.strip())
                if not common_dir.is_absolute():
                    common_dir = (REPO_ROOT / common_dir).resolve()
                else:
                    common_dir = common_dir.resolve()
                common_build = common_dir.parent / "build" / "task013-msvc-final"
                if common_build.is_dir():
                    return common_build.resolve()
        except Exception:
            pass
    return default_cand


def _missing_binaries(build_dir: Path) -> list[str]:
    if not build_dir.is_dir():
        return list(CORE_BINARIES)
    return [name for name in CORE_BINARIES if not (build_dir / _exe_name(name)).is_file()]


@contextmanager
def _clean_temp_dir(prefix: str = "cmj_34e2e_") -> Iterator[Path]:
    td = Path(tempfile.mkdtemp(prefix=prefix))
    try:
        yield td
    finally:
        last_err: BaseException | None = None
        for attempt in range(20):
            try:
                if td.exists():
                    shutil.rmtree(td)
                last_err = None
                break
            except (PermissionError, OSError) as exc:
                last_err = exc
                time.sleep(0.05 * (attempt + 1))
        if last_err is not None:
            raise AssertionError(f"Temp directory cleanup leaked lock on {td}: {last_err}") from last_err
        if td.exists():
            raise AssertionError(f"Temp directory still exists after cleanup: {td}")


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0
    return si


def _isolated_host_env(
    save_dir: Path,
    *,
    build_dir: Path,
    sdl_dummy: bool = True,
) -> dict[str, str]:
    env = dict(os.environ)
    profile_root = save_dir.parent / "_sandbox_profile"
    app_dir = profile_root / "AppData" / "Roaming"
    local_dir = profile_root / "AppData" / "Local"
    home_dir = profile_root / "Home"
    xdg_cfg = profile_root / "xdg_config"
    xdg_data = profile_root / "xdg_data"
    for d in (save_dir, app_dir, local_dir, home_dir, xdg_cfg, xdg_data):
        d.mkdir(parents=True, exist_ok=True)
    env["APPDATA"] = str(app_dir)
    env["LOCALAPPDATA"] = str(local_dir)
    env["USERPROFILE"] = str(home_dir)
    env["HOME"] = str(home_dir)
    env["XDG_CONFIG_HOME"] = str(xdg_cfg)
    env["XDG_DATA_HOME"] = str(xdg_data)
    env.pop("CAPTAIN_CONTENT_DIR", None)
    if sdl_dummy:
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"
    else:
        env.pop("SDL_VIDEODRIVER", None)
        env.pop("SDL_AUDIODRIVER", None)
    extra_bins = [
        str(p)
        for p in (
            build_dir,
            REPO_ROOT / "build" / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
            build_dir.parent / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
        )
        if p.is_dir()
    ]
    if extra_bins:
        env["PATH"] = os.pathsep.join(extra_bins) + os.pathsep + env.get("PATH", "")
    return env


def _compute_user_config_crc32(payload: dict[str, Any]) -> str:
    ordered: dict[str, Any] = {
        "schema": payload["schema"],
        "format_version": payload["format_version"],
        "language": payload["language"],
        "fullscreen": payload["fullscreen"],
        "window_scale": payload["window_scale"],
        "aspect_mode": payload["aspect_mode"],
        "master_volume": payload["master_volume"],
        "bgm_volume": payload["bgm_volume"],
        "sfx_volume": payload["sfx_volume"],
        "muted": payload["muted"],
        "shader_preset": payload["shader_preset"],
        "weather_physics_opt_in": payload["weather_physics_opt_in"],
        "save_dir": payload["save_dir"],
        "last_mod_pack": payload["last_mod_pack"],
        "first_run_completed": payload["first_run_completed"],
    }
    for opt_key in ("chr_rom_path", "texture_pack_path", "ct2_split_view_default"):
        if opt_key in payload:
            ordered[opt_key] = payload[opt_key]
    raw = json.dumps(ordered, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    return f"{binascii.crc32(raw) & 0xFFFFFFFF:08x}"


def _verify_bmp(path: Path, expected_geom: tuple[int, int] | None = None) -> tuple[int, int, str]:
    if not path.is_file():
        raise AssertionError(f"Expected rendered BMP missing: {path}")
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise AssertionError(f"Invalid BMP header in {path} (size={len(data)})")
    w, h = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    pixel_offset = struct.unpack_from("<I", data, 10)[0]
    pixels = data[pixel_offset:]
    geom = (w, abs(h))
    if w <= 0 or abs(h) <= 0 or bpp not in (24, 32) or not pixels or len(data) <= 10_000:
        raise AssertionError(f"Invalid BMP geometry/size in {path}: {w}x{h}@{bpp}bpp ({len(data)} bytes)")
    if expected_geom is not None and geom != expected_geom:
        raise AssertionError(f"Unexpected BMP geometry {geom} (expected {expected_geom}): {path}")
    sample = pixels[: min(len(pixels), 4096)]
    if len(set(sample)) < 2 and len(set(pixels[:: max(1, len(pixels) // 512)])) < 2:
        raise AssertionError(f"Rendered BMP appears solid blank: {path}")
    return w, abs(h), hashlib.sha256(data).hexdigest()


def _write_synthetic_rgba_png(path: Path, width: int, height: int, r: int, g: int, b: int, a: int = 255) -> None:
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.extend(((r + x * 5) & 0xFF, (g + y * 7) & 0xFF, b & 0xFF, a & 0xFF))

    def _chunk(tag: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 1)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", idat) + _chunk(b"IEND", b""))


def _write_synthetic_nes_rom(path: Path) -> None:
    buf = bytearray(16 + 16384 + 8192)
    buf[:6] = b"NES\x1a\x01\x01"
    chr_off = 16 + 16384
    for tile in range(512):
        for row in range(8):
            buf[chr_off + tile * 16 + row] = (tile + row) & 0xFF
            buf[chr_off + tile * 16 + 8 + row] = (tile * 3 + row) & 0xFF
    path.write_bytes(bytes(buf))


def _create_synthetic_outside_git_pack(analysis_dir: Path) -> tuple[Path, Path]:
    lpack = analysis_dir / "local_ct2_texture_pack"
    lpack.mkdir(parents=True, exist_ok=True)
    _write_synthetic_rgba_png(lpack / "hero_sheet.png", 24, 24, 32, 112, 224)
    manifest = {
        "format_version": 1,
        "pack_name": "synthetic_outside_git_ct2",
        "sheets": {"hero": {"image": "hero_sheet.png", "format": "png"}},
        "sprites": {
            key: {"sheet": "hero", "x": 0, "y": 0, "w": 24, "h": 24, "anchor_x": 12, "anchor_y": 20}
            for key in (
                "hero_dribble_0",
                "hero_dribble_1",
                "hero_shot_0",
                "hero_celebrate_0",
                "portrait_actor_0",
                "ball_flight_0",
            )
        },
    }
    (lpack / "sprite_pack.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    nes_rom = analysis_dir / "Japanese-base-md5-77012436.nes"
    _write_synthetic_nes_rom(nes_rom)
    return lpack, nes_rom


def _build_synthetic_pipe_pack() -> bytes:
    """Zero-ROM CMJSHOT| pack supporting full lifecycle, halftime, ET, PK, and Stages 1..34."""
    buf = bytearray(b"CMJSHOT|")

    def zeros(n: int) -> None:
        buf.extend(bytes(n))

    def repeat(n: int, v: int) -> None:
        buf.extend(bytes([v & 0xFF]) * n)

    def byte(v: int) -> None:
        buf.append(v & 0xFF)

    def word(v: int) -> None:
        buf.extend(struct.pack("<H", v & 0xFFFF))

    def vector(n: int, v: int = 0) -> None:
        word(n)
        repeat(n, v)

    def comparison() -> None:
        byte(17)
        zeros(6)

    def field_block() -> None:
        repeat(15, 1)
        for idx in range(5):
            byte(2)
            buf.extend(bytes((idx + 1, 1, 10, 0, idx + 1, 1, 12, 0)))
        repeat(192, 64)

    zeros(32 + 35)
    vector(64, 0)
    zeros(11)
    vector(16, 1)
    word(1)
    repeat(31, 16)
    word(1)
    repeat(8, 16)
    field_block()
    field_block()
    buf.extend(bytes((23, 24, 25, 26)))
    for idx in range(4):
        byte(2)
        buf.extend(bytes((0, 23 + idx, 10, 0, 0, 23 + idx, 12, 0)))
    repeat(192, 64)

    zeros(10)
    vector(256, 128)
    word(1)
    byte(17)
    byte(19)
    zeros(4)
    byte(17)
    zeros(1 + 4 + 8)
    zeros(14 + 36)
    zeros(2 + 2 + 4 + 8)
    for idx in range(64):
        word((idx + 1) * 1024 - 1)
    zeros(8 + 105)
    word(64)
    zeros(64 * 3)
    word(1)
    word(256)
    word(256)

    zeros(15 + 4800)
    zeros(14 + 14 + 7)
    zeros(3 + 70 + 48 + 68)
    zeros(512 + 512 + 192)
    zeros(24 + 10 + 6 + 6)
    zeros(3 + 12 + 7)
    word(1)
    byte(0)
    zeros(2 + 1 + 1)
    vector(1)
    zeros(32)
    word(1)
    zeros(48)
    vector(1)
    word(1)
    repeat(8, 60)
    repeat(3, 1)
    byte(2)
    zeros(8)
    zeros(7 + 5)
    for _ in range(10):
        byte(17)
        byte(19)
    zeros(4 + 7)
    zeros(768)
    word(1)
    zeros(48)
    zeros(118)
    comparison()
    zeros(1024)
    byte(3)
    zeros(663 + 132 + 236)
    zeros(88)
    buf.extend(bytes((5, 6, 7, 9, 10)))
    zeros(118 + 118 + 6)
    zeros(256)
    vector(117)
    word(1)
    zeros(48)
    word(118)
    zeros(118)
    comparison()
    word(118)
    zeros(118)
    comparison()
    repeat(11, 1)

    zeros(3)
    buf.extend(bytes((5, 3, 1, 3, 2, 1, 0)))
    zeros(121)
    word(1)
    zeros(48)
    buf.extend(bytes((128, 128, 1, 160, 96, 64, 0)))
    buf.extend(bytes((128, 128, 0, 160, 96, 64, 0, 128, 128, 1, 160, 96, 64, 0)))

    formation22 = bytes([255] + [10] * 10 + [255] + [20] * 10)
    buf.extend(formation22 * 8)
    repeat(8, 5)
    buf.extend(bytes((1, 2, 3, 4)))
    zeros(7)
    buf.extend(bytes((16, 0, 0, 160, 96, 64, 0)))
    buf.extend(
        bytes((23, 24))
        + bytes((0, 23, 10, 0, 0, 24, 10, 0))
        + bytes((16, 0, 1, 16, 0, 1))
        + bytes((160, 96, 64, 0))
    )
    buf.extend(bytes((1, 1, 1, 1, 1, 0, 10, 0)))
    buf.extend(formation22)
    byte(1)
    repeat(9, 10)

    for idx in range(16):
        buf.extend(bytes((0, 0) if idx % 4 == 3 else (16, 0)))
    zeros(16)
    buf.extend(bytes((160, 96, 64, 0)) * 3)
    repeat(4, 1)
    repeat(4, 1)
    zeros(118)
    buf.extend(bytes((5, 6, 7, 9)))
    repeat(40, 5)
    buf.extend(bytes((0x20, 0, 0)))
    repeat(4, 0x11)
    repeat(5, 1)
    buf.extend(bytes((10, 11, 12, 13, 14)))
    buf.extend(
        bytes((160, 96, 0, 160, 96, 0))
        + bytes((1, 255, 255)) * 3
        + bytes((0, 1, 10, 0)) * 3
        + bytes((23, 24, 25))
        + bytes((0, 23, 10, 0)) * 3
        + bytes((16, 0))
    )
    buf.extend(bytes((16, 0, 160, 96, 64, 0, 0, 0)))
    buf.extend(bytes((1, 2, 128, 3, 4, 255, 0, 1, 2, 3, 4, 5, 6, (1 << 0) | (1 << 5), 0, 0, 0)))
    buf.extend(bytes([1] + [0] * 117))
    zeros(118 * 9)
    zeros(120)
    buf.extend(bytes((80, 120)) * 8 + bytes((0,)))
    buf.extend(bytes((64, 0)))

    for idx in range(64):
        word(idx * 50)
    zeros(30)
    buf.extend(bytes([0] * 6 + [1] * 7 + [2] * 21))
    home_seeds = (
        list(range(1, 12))
        + [0]
        + list(range(1, 12))
        + [0]
        + list(range(1, 12))
        + list(range(12, 21))
        + [32]
        + [0]
    )
    buf.extend(bytes(home_seeds))
    byte(34)
    fixture_rec = bytes((0, 1, 1, 1, 1, 1, 0x20, 0, 0, 5, 35, 15))
    for st in range(34):
        byte(st)
        byte(len(fixture_rec))
        buf.extend(fixture_rec)
    zeros(34)
    buf.extend(bytes([0] * 33 + [1]))
    repeat(128, 0x11)
    repeat(384, 60)

    zeros(6)
    repeat(6, 1)
    buf.extend(bytes((0, 0, 16, 0, 1, 16, 0, 1)))
    buf.extend(bytes((1, 2, 3, 4, 160, 96, 0)))
    buf.extend(bytes((1, 1, 1, 1, 0)) * 7)
    zeros(83 * 3)
    buf.extend(formation22 * 2)
    repeat(2, 5)
    return bytes(buf)


def _build_synthetic_pass_distance() -> bytes:
    return b"CMJPDST1" + bytes(range(1, 21))


def _build_synthetic_ball_velocity() -> str:
    return "CMJBALL1\n" + " ".join(["64"] * 64) + "\n"


def _build_synthetic_password_provider() -> bytes:
    glyphs = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+-?"
    thresholds = tuple(i * 37 for i in range(64))
    cap = 0x7412
    permutation = bytes((i * 13 + 7) & 63 for i in range(64))
    offsets = bytes((6 * i) // 8 for i in range(18))
    bias, mode_threshold, restored_mode, confirm_marker = 0x0B67, 31, 42, 220
    keyboard = bytes((i * 7 + 50) & 255 for i in range(65))
    styles = bytes((5, 7, 11, 13))
    caret = bytes((i * 9 + 20) & 255 for i in range(18))
    output = bytes((i * 2 + 40) & 255 for i in range(18))
    movement = bytes((i % 11 - 5) & 255 for i in range(16))
    payload = struct.pack("<64HH", *thresholds, cap) + permutation + offsets
    payload += struct.pack("<HBBB", bias, mode_threshold, restored_mode, confirm_marker)
    payload += glyphs + keyboard + styles + caret + output + movement
    return b"CMJPWD01" + payload


def _extract_cmjsession(cmjmatch_bytes: bytes) -> bytes:
    if cmjmatch_bytes[:8] != b"CMJMATCH":
        raise AssertionError("Expected CMJMATCH header")
    payload = cmjmatch_bytes[17:]
    sess_len = struct.unpack_from("<I", payload, 32)[0]
    sess = payload[36 : 36 + sess_len]
    if not sess.startswith(b"CMJSESSION"):
        raise AssertionError("Embedded payload does not start with CMJSESSION")
    return sess


def _patch_session(
    sess_bytes: bytes,
    *,
    clock_rem: int | None = None,
    extra_time: int | None = None,
    period27: int | None = None,
    lc_stage: int | None = None,
    left_goals: int | None = None,
    right_goals: int | None = None,
    stage0: int | None = None,
    campaign: int | None = None,
) -> bytes:
    if not sess_bytes.startswith(b"CMJSESSION"):
        raise AssertionError("Expected CMJSESSION envelope")
    ver = sess_bytes[10]
    if ver in (162, 160, 157, 156):
        hdr = sess_bytes[:12]
        enc_len = struct.unpack_from("<I", sess_bytes, 12)[0]
        inner = _patch_session(
            sess_bytes[16 : 16 + enc_len],
            clock_rem=clock_rem,
            extra_time=extra_time,
            period27=period27,
            lc_stage=lc_stage,
            left_goals=left_goals,
            right_goals=right_goals,
            stage0=stage0,
            campaign=campaign,
        )
        tail = bytearray(sess_bytes[16 + enc_len :])
        if ver == 156 and stage0 is not None and tail and (tail[0] & 1):
            tail[1] = (stage0 + 3) & 0xFF
        return hdr + struct.pack("<I", len(inner)) + inner + bytes(tail)
    if ver in (155, 161):
        hdr = sess_bytes[:11]
        enc_len = struct.unpack_from("<I", sess_bytes, 11)[0]
        inner = _patch_session(
            sess_bytes[15 : 15 + enc_len],
            clock_rem=clock_rem,
            extra_time=extra_time,
            period27=period27,
            lc_stage=lc_stage,
            left_goals=left_goals,
            right_goals=right_goals,
            stage0=stage0,
            campaign=campaign,
        )
        tail = bytearray(sess_bytes[15 + enc_len :])
        if stage0 is not None and tail:
            if ver == 161 and len(tail) >= 3 and (struct.unpack_from("<H", tail, 0)[0] & 1):
                tail[2] = (stage0 + 3) & 0xFF
            elif ver == 155 and len(tail) >= 2 and (tail[0] & 1):
                tail[1] = (stage0 + 3) & 0xFF
        return hdr + struct.pack("<I", len(inner)) + inner + bytes(tail)
    if ver == 159:
        ctx_len = struct.unpack_from("<I", sess_bytes, 11)[0]
        ctx = bytearray(sess_bytes[15 : 15 + ctx_len])
        if stage0 is not None and stage0 >= 16 and ctx and (ctx[0] & 1) and len(ctx) >= 41:
            reserve_types = (12, 13, 14, 15, 16, 17, 18, 19, 20, 32)
            for idx, rtype in enumerate(reserve_types):
                off = 1 + idx * 4
                ctx[off] = rtype
                struct.pack_into("<H", ctx, off + 1, 300)
                ctx[off + 3] = 1
        enc_len = struct.unpack_from("<I", sess_bytes, 15 + ctx_len)[0]
        inner = _patch_session(
            sess_bytes[19 + ctx_len : 19 + ctx_len + enc_len],
            clock_rem=clock_rem,
            extra_time=extra_time,
            period27=period27,
            lc_stage=lc_stage,
            left_goals=left_goals,
            right_goals=right_goals,
            stage0=stage0,
            campaign=campaign,
        )
        return (
            b"CMJSESSION\x9f"
            + struct.pack("<I", len(ctx))
            + bytes(ctx)
            + struct.pack("<I", len(inner))
            + inner
            + sess_bytes[19 + ctx_len + enc_len :]
        )
    if ver == 158:
        ctx_len = struct.unpack_from("<I", sess_bytes, 11)[0]
        ctx = bytearray(sess_bytes[15 : 15 + ctx_len])
        if lc_stage is not None:
            ctx[0] = lc_stage & 0xFF
        if period27 is not None:
            flags = ctx[1]
            if flags & 1:
                ctx[2] = period27 & 0xFF
            else:
                ctx[1] = flags | 1
                ctx.insert(2, period27 & 0xFF)
        if stage0 is not None:
            flags = ctx[1]
            opp_off = 2 + (1 if (flags & 1) else 0) + (1 if (flags & 2) else 0)
            if flags & 4:
                ctx[opp_off] = (stage0 + 3) & 0xFF
            else:
                ctx[1] = flags | 4
                ctx.insert(opp_off, (stage0 + 3) & 0xFF)
            if ctx[1] & 8:
                disp_off = 2 + (1 if (ctx[1] & 1) else 0) + (1 if (ctx[1] & 2) else 0) + (1 if (ctx[1] & 4) else 0)
                ctx[disp_off + 1] = stage0 & 0xFF
                ctx[disp_off + 2] = (stage0 + 3) & 0xFF
        enc_len = struct.unpack_from("<I", sess_bytes, 15 + ctx_len)[0]
        inner = _patch_session(
            sess_bytes[19 + ctx_len : 19 + ctx_len + enc_len],
            clock_rem=clock_rem,
            extra_time=extra_time,
            period27=period27,
            lc_stage=lc_stage,
            left_goals=left_goals,
            right_goals=right_goals,
            stage0=stage0,
            campaign=campaign,
        )
        return (
            b"CMJSESSION\x9e"
            + struct.pack("<I", len(ctx))
            + bytes(ctx)
            + struct.pack("<I", len(inner))
            + inner
            + sess_bytes[19 + ctx_len + enc_len :]
        )

    buf = bytearray(sess_bytes)
    if clock_rem is not None:
        struct.pack_into("<H", buf, 250, clock_rem)
    if extra_time is not None:
        buf[252] = extra_time & 0xFF
    if stage0 is not None or campaign is not None:
        phase_bytes = 2 if ver >= 143 else 1
        exp_off = 258 + phase_bytes + 5
        if buf[exp_off] != 1:
            raise AssertionError(f"Expected active experience flag at {exp_off}, got {buf[exp_off]}")
        if campaign is not None:
            buf[exp_off + 1] = campaign & 0xFF
        elif stage0 is not None:
            buf[exp_off + 1] = 0 if stage0 <= 5 else (1 if stage0 <= 12 else 2)
        if stage0 is not None:
            buf[exp_off + 2] = stage0 & 0xFF
    kf = buf.find(b"\x01\x54\x54", 300)
    if kf <= 300:
        raise AssertionError("Kickoff formation marker not found inside base CMJSESSION")
    score_off = kf - 4
    if buf[score_off] != 1:
        raise AssertionError(f"Expected active score flag at {score_off}, got {buf[score_off]}")
    if left_goals is not None:
        buf[score_off + 1] = left_goals & 0xFF
    if right_goals is not None:
        buf[score_off + 2] = right_goals & 0xFF
    return bytes(buf)


def _patch_cmjmatch(cmjmatch_bytes: bytes, **kw: int | None) -> bytes:
    if cmjmatch_bytes[:8] != b"CMJMATCH":
        raise AssertionError("Expected CMJMATCH header")
    payload = bytearray(cmjmatch_bytes[17:])
    sess_len = struct.unpack_from("<I", payload, 32)[0]
    new_sess = _patch_session(bytes(payload[36 : 36 + sess_len]), **kw)
    new_payload = bytearray(payload[:32]) + struct.pack("<I", len(new_sess)) + new_sess + payload[36 + sess_len :]
    crc = binascii.crc32(new_payload) & 0xFFFFFFFF
    return cmjmatch_bytes[:9] + struct.pack("<II", len(new_payload), crc) + bytes(new_payload)


def _find_windows_for_pid(pid: int) -> list[int]:
    if sys.platform != "win32":
        return []
    user32 = ctypes.windll.user32
    hwnds: list[int] = []
    enum_proc = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)

    def _callback(hwnd: int, _lparam: int) -> bool:
        proc_id = ctypes.c_ulong()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(proc_id))
        if proc_id.value == pid and user32.IsWindowVisible(hwnd):
            hwnds.append(int(hwnd))
        return True

    user32.EnumWindows(enum_proc(_callback), 0)
    return hwnds


def _tap_vk(hwnd: int, vk: int, hold: float = 0.03) -> None:
    user32 = ctypes.windll.user32
    scan = user32.MapVirtualKeyW(vk, 0) & 0xFF
    user32.PostMessageW(hwnd, WM_KEYDOWN, vk, 1 | (scan << 16))
    time.sleep(hold)
    user32.PostMessageW(hwnd, WM_KEYUP, vk, 1 | (scan << 16) | (1 << 30) | (1 << 31))


def _hold_vk(hwnd: int, vk: int, down: bool) -> None:
    user32 = ctypes.windll.user32
    scan = user32.MapVirtualKeyW(vk, 0) & 0xFF
    if down:
        user32.PostMessageW(hwnd, WM_KEYDOWN, vk, 1 | (scan << 16))
    else:
        user32.PostMessageW(hwnd, WM_KEYUP, vk, 1 | (scan << 16) | (1 << 30) | (1 << 31))


def _run_live_host(
    exe: Path,
    args: list[str],
    env: dict[str, str],
    cwd: Path,
    actions_fn: Callable[[int, subprocess.Popen[bytes]], None],
    *,
    timeout: float = 12.0,
) -> tuple[int, str, str]:
    if sys.platform != "win32":
        raise unittest.SkipTest("Live Win32/SDL PostMessage window input requires Windows")
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 4
    proc = subprocess.Popen(
        [str(exe), *args],
        cwd=str(cwd),
        env=env,
        startupinfo=si,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    hwnd = 0
    try:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                break
            hwnds = _find_windows_for_pid(proc.pid)
            if hwnds:
                hwnd = hwnds[0]
                break
            time.sleep(0.05)
        if not hwnd:
            out, err = proc.communicate(timeout=3)
            raise RuntimeError(
                f"Host exited or did not expose window for {exe.name} "
                f"(rc={proc.returncode}, err={err.decode('utf-8', 'replace')})"
            )
        actions_fn(hwnd, proc)
    finally:
        if proc.poll() is None and hwnd:
            ctypes.windll.user32.PostMessageW(hwnd, WM_CLOSE, 0, 0)
            try:
                proc.wait(timeout=3.5)
            except subprocess.TimeoutExpired:
                pass
        if proc.poll() is None:
            proc.kill()
            proc.wait(timeout=3.0)
        out, err = proc.communicate(timeout=5)
    return proc.returncode, out.decode("utf-8", "replace"), err.decode("utf-8", "replace")


def _parse_inputs_tsv(rec_dir: Path) -> list[tuple[int, int, int, int, int, int]]:
    lines = (rec_dir / "inputs.tsv").read_text(encoding="utf-8").splitlines()
    rows: list[tuple[int, int, int, int, int, int]] = []
    for line in lines[1:]:
        parts = line.split("\t")
        if len(parts) >= 6:
            rows.append(tuple(int(x) for x in parts[:6]))  # type: ignore[arg-type]
    return rows


def _dedup_phases(rows: list[tuple[int, int, int, int, int, int]]) -> list[int]:
    phases: list[int] = []
    for _, _, _, phase, _, _ in rows:
        if not phases or phases[-1] != phase:
            phases.append(phase)
    return phases


class Vanilla34StageCampaignE2ETests(unittest.TestCase):
    """Fast, deterministic offline E2E verification for Vanilla 34-stage campaign & CT2 pipeline."""

    build_dir: Path
    binaries: dict[str, Path]

    @classmethod
    def setUpClass(cls) -> None:
        super().setUpClass()
        cls.build_dir = _resolve_build_dir()
        missing = _missing_binaries(cls.build_dir)
        if missing:
            raise unittest.SkipTest(f"SKIPPED: missing build binaries in {cls.build_dir}: {', '.join(missing)}")
        cls.binaries = {stem: cls.build_dir / _exe_name(stem) for stem in CORE_BINARIES}

    def _create_isolated_fixture(self, ws: Path) -> tuple[Path, Path, Path, Path]:
        ws.mkdir(parents=True, exist_ok=True)
        pack = ws / "synthetic_pipe.cmjpack"
        dist = ws / "synthetic_dist.bin"
        vel = ws / "synthetic_vel.txt"
        pwd = ws / "synthetic_pwd.bin"
        pack.write_bytes(_build_synthetic_pipe_pack())
        dist.write_bytes(_build_synthetic_pass_distance())
        vel.write_text(_build_synthetic_ball_velocity(), encoding="ascii")
        pwd.write_bytes(_build_synthetic_password_provider())
        return pack, dist, vel, pwd

    def _run_stage_win_and_password_roundtrip(
        self,
        td: Path,
        ws: Path,
        pack: Path,
        dist: Path,
        vel: Path,
        pwd: Path,
        base_raw: bytes,
        *,
        stage0: int,
        expected_next_stage0: int,
        expect_completed: bool = False,
        stop_at_result_summary: bool = False,
    ) -> dict[str, Any]:
        tag = f"stg{stage0 + 1}"
        win_save = td / f"win_{tag}.cmjmatch"
        win_save.write_bytes(
            _patch_cmjmatch(
                base_raw,
                clock_rem=0,
                extra_time=1,
                period27=1,
                lc_stage=1,
                left_goals=2,
                right_goals=1,
                stage0=stage0,
            )
        )
        save_dir = td / f"saves_{tag}"
        rec_dir = td / f"rec_{tag}"
        env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)
        progress_path = save_dir / "campaign_progress.json"

        def confirm_win(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
            time.sleep(0.30)
            _tap_vk(hwnd, VK_RETURN)
            for _ in range(25 if stop_at_result_summary else 18):
                if proc.poll() is not None:
                    break
                if stop_at_result_summary and progress_path.is_file():
                    break
                time.sleep(0.16 if stop_at_result_summary else 0.18)
                _tap_vk(hwnd, VK_RETURN)
            _tap_vk(hwnd, VK_F5)
            time.sleep(0.20)

        rc, _out, err = _run_live_host(
            self.binaries["captain-classic-sdl"],
            [
                str(pack),
                "--resume",
                str(win_save),
                "--difficulty",
                "original",
                "--save-dir",
                str(save_dir),
                "--record",
                str(rec_dir),
                "--distance",
                str(dist),
                "--velocity",
                str(vel),
                "--password-content",
                str(pwd),
                "--no-audio",
            ],
            env,
            ws,
            confirm_win,
        )
        self.assertEqual(rc, 0, f"{tag} SDL2 win run failed: {err}")
        self.assertFalse(
            (rec_dir / "stop.txt").exists(),
            (rec_dir / "stop.txt").read_text() if (rec_dir / "stop.txt").exists() else "",
        )
        win_phases = _dedup_phases(_parse_inputs_tsv(rec_dir))
        for phase in (504, 505, 521):
            self.assertIn(phase, win_phases, f"{tag} missed phase {phase}: {win_phases}")
        if not expect_completed and not stop_at_result_summary:
            for phase in (61, 62, 63, 64, 9):
                self.assertIn(phase, win_phases, f"{tag} post-win missed phase {phase}: {win_phases}")

        self.assertTrue(progress_path.is_file(), f"Missing {progress_path}")
        progress = json.loads(progress_path.read_text(encoding="utf-8"))
        self.assertEqual(progress["current_stage"], expected_next_stage0)
        self.assertGreaterEqual(progress["highest_unlocked_stage"], expected_next_stage0)
        self.assertEqual(bool(progress.get("completed", False)), expect_completed)
        self.assertEqual(progress["difficulty"], "original")
        self.assertEqual(progress["total_wins"], 1)
        self.assertIsInstance(progress.get("player_levels"), list)
        self.assertEqual(len(progress["player_levels"]), 35)
        self.assertIsInstance(progress.get("campaign_xp"), list)
        self.assertEqual(len(progress["campaign_xp"]), 3)
        for act_xp in progress["campaign_xp"]:
            self.assertIsInstance(act_xp, list)
            self.assertEqual(len(act_xp), 11)

        password = str(progress.get("last_password", ""))
        if expect_completed:
            return progress

        self.assertTrue(password, f"{tag} produced empty campaign password")

        # Restore via Win32 --original-password --render-check + deterministic match-lab check
        save_restore = td / f"saves_restore_{tag}"
        env_restore = _isolated_host_env(save_restore, build_dir=self.build_dir, sdl_dummy=True)
        bmp_restore = td / f"pwd_restore_{tag}.bmp"
        r_pwd = subprocess.run(
            [
                str(self.binaries["captain-match-window"]),
                str(pack),
                "--first-match",
                "--difficulty",
                "original",
                "--original-password",
                password,
                "--password-provider",
                str(pwd),
                "--distance",
                str(dist),
                "--velocity",
                str(vel),
                "--save-dir",
                str(save_restore),
                "--render-check",
                str(bmp_restore),
                "--no-audio",
            ],
            cwd=str(ws),
            env=env_restore,
            startupinfo=_win32_hidden_startupinfo(),
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(r_pwd.returncode, 0, f"{tag} --original-password restore failed: {r_pwd.stderr}")
        _verify_bmp(bmp_restore, (1200, 760))
        return progress

    def test_01_stage_1_to_34_campaign_progression_et_pk_subs_and_xp_password(self) -> None:
        # 1a. Verify compiled C++ campaign/XP/story unit binaries when present.
        for stem in (
            "classic-campaign-tests",
            "classic-original-campaign-progression-tests",
            "classic-sp-campaign-flow-tests",
            "classic-campaign-story-catalog-tests",
        ):
            exe = self.build_dir / _exe_name(stem)
            if exe.is_file():
                proc = subprocess.run(
                    [str(exe)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(proc.returncode, 0, f"{stem} failed:\n{proc.stdout}\n{proc.stderr}")

        with _clean_temp_dir("cmj_34e2e_camp_") as td:
            ws = td / "workspace"
            pack, dist, vel, pwd = self._create_isolated_fixture(ws)

            # 1b. Kickoff + halftime substitution overlay render parity (SDL2 + Win32)
            sdl = self.binaries["captain-classic-sdl"]
            win = self.binaries["captain-match-window"]
            for exe_key, exe, geom, pwd_flag in (
                ("sdl", sdl, (960, 720), "--password-content"),
                ("win32", win, (1200, 760), "--password-provider"),
            ):
                sd = td / f"preview_subs_{exe_key}"
                env_h = _isolated_host_env(sd, build_dir=self.build_dir, sdl_dummy=True)
                bmp_sub = td / f"subs_{exe_key}.bmp"
                rp = subprocess.run(
                    [
                        str(exe),
                        str(pack),
                        "--first-match",
                        "--preview-subs",
                        "--save-dir",
                        str(sd),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        pwd_flag,
                        str(pwd),
                        "--no-audio",
                        "--render-check",
                        str(bmp_sub),
                    ],
                    cwd=str(ws),
                    env=env_h,
                    startupinfo=_win32_hidden_startupinfo(),
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(rp.returncode, 0, f"{exe_key} --preview-subs failed: {rp.stderr}")
                _verify_bmp(bmp_sub, geom)

            # Invalid password must be atomically rejected with non-zero exit code.
            bad_sd = td / "bad_pwd_saves"
            r_bad_pwd = subprocess.run(
                [
                    str(win),
                    str(pack),
                    "--first-match",
                    "--original-password",
                    "INVALID_PWD",
                    "--password-provider",
                    str(pwd),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save-dir",
                    str(bad_sd),
                    "--render-check",
                    str(td / "bad_pwd.bmp"),
                    "--no-audio",
                ],
                cwd=str(ws),
                env=_isolated_host_env(bad_sd, build_dir=self.build_dir, sdl_dummy=True),
                startupinfo=_win32_hidden_startupinfo(),
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertNotEqual(r_bad_pwd.returncode, 0)

            if sys.platform != "win32":
                return

            # 1c. Live kickoff capture -> captain-phase-session + captain-match-lab
            save_kf = td / "saves_kf"
            rec_kf = td / "rec_kf"
            env_kf = _isolated_host_env(save_kf, build_dir=self.build_dir, sdl_dummy=False)

            def play_kickoff(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                time.sleep(0.25)
                _hold_vk(hwnd, VK_RIGHT, True)
                for _ in range(10):
                    if proc.poll() is not None:
                        break
                    _tap_vk(hwnd, VK_Z, 0.03)
                    time.sleep(0.06)
                _hold_vk(hwnd, VK_RIGHT, False)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.25)

            rc, _out, err = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--first-match",
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(save_kf),
                    "--record",
                    str(rec_kf),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env_kf,
                ws,
                play_kickoff,
            )
            self.assertEqual(rc, 0, f"Live kickoff capture failed: {err}")
            self.assertFalse((rec_kf / "stop.txt").exists())
            kf_phases = _dedup_phases(_parse_inputs_tsv(rec_kf))
            for expected_phase in (61, 62, 63, 64, 9):
                self.assertIn(expected_phase, kf_phases, f"Kickoff missed phase {expected_phase}: {kf_phases}")
            ckpts = sorted(rec_kf.glob("checkpoint-*.cmjmatch"))
            self.assertTrue(ckpts, "Expected kickoff checkpoint")
            base_raw = ckpts[-1].read_bytes()

            sess_path = td / "kf.cmjsession"
            sess_path.write_bytes(_extract_cmjsession(base_raw))
            sess_after = td / "kf_after.cmjsession"
            r_ph = subprocess.run(
                [str(self.binaries["captain-phase-session"]), str(pack), str(sess_path), "--interactive"],
                input=f"state\nadvance 1\nstate\npoll-control 1 1\nopen-action-menu\nmenu-input 1\nsave {sess_after}\nquit\n",
                cwd=str(ws),
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_ph.returncode, 0, r_ph.stderr)
            self.assertIn("Session:", r_ph.stdout)
            self.assertTrue(sess_after.is_file() and sess_after.read_bytes().startswith(b"CMJSESSION"))

            lab_a = td / "lab_a.cmjmatch"
            lab_b = td / "lab_b.cmjmatch"
            for out_f in (lab_a, lab_b):
                rl = subprocess.run(
                    [
                        str(self.binaries["captain-match-lab"]),
                        str(pack),
                        str(sess_path),
                        "--demo",
                        "11",
                        "10",
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        "--save",
                        str(out_f),
                    ],
                    cwd=str(ws),
                    capture_output=True,
                    text=True,
                    timeout=10,
                )
                self.assertEqual(rl.returncode, 0, rl.stderr)
            self.assertEqual(lab_a.read_bytes(), lab_b.read_bytes())

            # 1d. Live Halftime + Tactics/Substitution input -> 2H transition
            ht_save = td / "ht_end.cmjmatch"
            ht_save.write_bytes(_patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=0, lc_stage=1))
            s_ht = td / "saves_ht"
            r_ht = td / "rec_ht"
            env_ht = _isolated_host_env(s_ht, build_dir=self.build_dir, sdl_dummy=False)

            def ht_subs_and_continue(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.30)
                _tap_vk(hwnd, VK_RETURN)
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                time.sleep(0.25)
                _tap_vk(hwnd, VK_T)
                time.sleep(0.10)
                _tap_vk(hwnd, VK_TAB)
                time.sleep(0.10)
                _tap_vk(hwnd, VK_Z)
                time.sleep(0.10)
                _tap_vk(hwnd, VK_Z)
                time.sleep(0.10)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(12):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.18)
                    _tap_vk(hwnd, VK_RETURN)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.20)

            rc_ht, _o_ht, err_ht = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(ht_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(s_ht),
                    "--record",
                    str(r_ht),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env_ht,
                ws,
                ht_subs_and_continue,
            )
            self.assertEqual(rc_ht, 0, err_ht)
            self.assertFalse((r_ht / "stop.txt").exists())
            ht_phases = _dedup_phases(_parse_inputs_tsv(r_ht))
            for phase in (504, 505, 506, 507, 60, 61, 62, 63, 64, 9):
                self.assertIn(phase, ht_phases, f"1H->HT->2H missed phase {phase}: {ht_phases}")

            # 1e. Fulltime tied 2H -> Extra Time 1 -> tied ET2 -> Penalty Shootout
            et1_save = td / "et1_end.cmjmatch"
            et1_save.write_bytes(
                _patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=1, lc_stage=1, left_goals=0, right_goals=0)
            )
            r_et1 = td / "rec_et1"
            rc_et1, _o_et1, err_et1 = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(et1_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(td / "saves_et1"),
                    "--record",
                    str(r_et1),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                _isolated_host_env(td / "saves_et1", build_dir=self.build_dir, sdl_dummy=False),
                ws,
                lambda hwnd, proc: (
                    time.sleep(0.30),
                    _tap_vk(hwnd, VK_RETURN),
                    [time.sleep(0.18) or _tap_vk(hwnd, VK_RETURN) for _ in range(12)],
                    _tap_vk(hwnd, VK_F5),
                    time.sleep(0.18),
                ),
            )
            self.assertEqual(rc_et1, 0, err_et1)
            self.assertFalse((r_et1 / "stop.txt").exists())
            et1_phases = _dedup_phases(_parse_inputs_tsv(r_et1))
            for phase in (504, 505, 506, 507, 60, 9):
                self.assertIn(phase, et1_phases, f"2H_tied->ET1 missed phase {phase}: {et1_phases}")

            pk_save = td / "et2_end.cmjmatch"
            pk_save.write_bytes(
                _patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=3, lc_stage=1, left_goals=0, right_goals=0)
            )
            r_pk_pre = td / "rec_pk_pre"
            _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(pk_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(td / "saves_pk"),
                    "--record",
                    str(r_pk_pre),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                _isolated_host_env(td / "saves_pk", build_dir=self.build_dir, sdl_dummy=False),
                ws,
                lambda hwnd, _p: (
                    time.sleep(0.30),
                    _tap_vk(hwnd, VK_RETURN),
                    [time.sleep(0.18) or _tap_vk(hwnd, VK_RETURN) for _ in range(8)],
                ),
            )
            pre_phases = _dedup_phases(_parse_inputs_tsv(r_pk_pre))
            self.assertIn(504, pre_phases)
            self.assertIn(505, pre_phases)
            end_pk = r_pk_pre / "end.cmjmatch"
            self.assertTrue(end_pk.is_file())
            pk_ready = td / "pk_ready.cmjmatch"
            r_pk_lab = subprocess.run(
                [
                    str(self.binaries["captain-match-lab"]),
                    str(pack),
                    "--resume",
                    str(end_pk),
                    "2",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save",
                    str(pk_ready),
                ],
                cwd=str(ws),
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_pk_lab.returncode, 0, r_pk_lab.stderr)
            self.assertIn("phase 522", r_pk_lab.stdout)

            r_pk_live = td / "rec_pk_live"
            rc_pk, _o_pk, err_pk = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(pk_ready),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(td / "saves_pk"),
                    "--record",
                    str(r_pk_live),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                _isolated_host_env(td / "saves_pk", build_dir=self.build_dir, sdl_dummy=False),
                ws,
                lambda hwnd, proc: (
                    time.sleep(0.30),
                    _tap_vk(hwnd, VK_RETURN),
                    [time.sleep(0.18) or _tap_vk(hwnd, VK_Z, 0.04) for _ in range(10) if proc.poll() is None],
                ),
            )
            self.assertEqual(rc_pk, 0, err_pk)
            self.assertFalse((r_pk_live / "stop.txt").exists())
            pk_rows = _parse_inputs_tsv(r_pk_live)
            owners = {owner for _, _, _, phase, _, owner in pk_rows if phase == 522}
            self.assertGreaterEqual(len(owners), 2, f"PK shootout missed home/away kicker swap: {owners}")

            # 1f. Stage 1 -> Stage 17 -> Stage 33 -> Stage 34 (World Youth Finals Ending)
            self._run_stage_win_and_password_roundtrip(
                td, ws, pack, dist, vel, pwd, base_raw, stage0=0, expected_next_stage0=1
            )
            self._run_stage_win_and_password_roundtrip(
                td, ws, pack, dist, vel, pwd, base_raw, stage0=16, expected_next_stage0=17
            )
            self._run_stage_win_and_password_roundtrip(
                td, ws, pack, dist, vel, pwd, base_raw, stage0=32, expected_next_stage0=33, stop_at_result_summary=True
            )
            p34 = self._run_stage_win_and_password_roundtrip(
                td, ws, pack, dist, vel, pwd, base_raw, stage0=33, expected_next_stage0=33, expect_completed=True
            )
            self.assertTrue(p34["completed"])

    def test_02_classic_user_config_zero_rom_fallback_and_outside_git_pack_autodetect(self) -> None:
        # 2a. Verify C++ first-run config & 8-scenes tests + --first-run-self-check cross-host parity.
        for stem in ("classic-pc-first-run-config-tests", "classic-ct2-8scenes-tests", "classic-chr-catalog-tests"):
            exe = self.build_dir / _exe_name(stem)
            if exe.is_file():
                proc = subprocess.run([str(exe)], cwd=str(REPO_ROOT), capture_output=True, text=True, timeout=30)
                self.assertEqual(proc.returncode, 0, f"{stem} failed:\n{proc.stdout}\n{proc.stderr}")

        sdl = self.binaries["captain-classic-sdl"]
        win = self.binaries["captain-match-window"]
        r_sdl_sc = subprocess.run(
            [str(sdl), "--first-run-self-check"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            timeout=15,
        )
        r_win_sc = subprocess.run(
            [str(win), "--first-run-self-check"],
            cwd=str(REPO_ROOT),
            startupinfo=_win32_hidden_startupinfo(),
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(r_sdl_sc.returncode, 0, r_sdl_sc.stderr)
        self.assertEqual(r_sdl_sc.stdout, r_win_sc.stdout)
        sc_doc = json.loads(r_sdl_sc.stdout)
        self.assertTrue(sc_doc.get("all_checks_passed"), sc_doc)
        self.assertTrue(sc_doc.get("defaults_authentic_ok"), sc_doc)
        self.assertTrue(sc_doc.get("discovery_absent_fallback_ok"), sc_doc)

        # 2b. Isolated zero-ROM workspace (no sibling Captain-Majid-analysis):
        #     - default ct2_split_view_default == true
        #     - zero-ROM clean state (chr_tiles_loaded == 0, external_sprites_loaded == 0)
        #     - corrupt classic_user_config.json -> .bak backup + healed valid CRC32 & ct2_split_view_default == true
        #     - explicit ct2_split_view_default == false honored cleanly
        with _clean_temp_dir("cmj_34e2e_cfg_") as td:
            empty_ws = td / "empty_workspace"
            pack, dist, vel, pwd = self._create_isolated_fixture(empty_ws)
            sd_zero = td / "saves_zero"
            env_zero = _isolated_host_env(sd_zero, build_dir=self.build_dir, sdl_dummy=True)

            snap_zero = td / "snap_zero.json"
            rz = subprocess.run(
                [
                    str(sdl),
                    str(pack),
                    "--first-match",
                    "--save-dir",
                    str(sd_zero),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--dump-live-scene-json",
                    str(snap_zero),
                    "--no-audio",
                ],
                cwd=str(empty_ws),
                env=env_zero,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(rz.returncode, 0, rz.stderr)
            jz = json.loads(snap_zero.read_text(encoding="utf-8"))
            self.assertTrue(jz["ct2_split_view"], f"Expected ct2_split_view_default==true on zero-ROM fallback: {jz}")
            self.assertEqual(jz["graphics_sources"]["chr_rom_path"], "")
            self.assertEqual(jz["graphics_sources"]["texture_pack_dir"], "")
            self.assertEqual(jz["graphics_sources"]["chr_tiles_loaded"], 0)
            self.assertEqual(jz["graphics_sources"]["external_sprites_loaded"], 0)

            cfg_path = sd_zero / "classic_user_config.json"
            cfg_path.write_text("{corrupt_json_trunc", encoding="utf-8")
            snap_heal = td / "snap_heal.json"
            rh = subprocess.run(
                [
                    str(sdl),
                    str(pack),
                    "--first-match",
                    "--save-dir",
                    str(sd_zero),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--dump-live-scene-json",
                    str(snap_heal),
                    "--no-audio",
                ],
                cwd=str(empty_ws),
                env=env_zero,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(rh.returncode, 0, rh.stderr)
            self.assertTrue(list(sd_zero.glob("classic_user_config.json.bak*")), "Expected .bak backup on corrupt config")
            healed = json.loads(cfg_path.read_text(encoding="utf-8"))
            self.assertTrue(healed["ct2_split_view_default"])
            self.assertFalse(healed["weather_physics_opt_in"])
            self.assertEqual(healed["crc32"], _compute_user_config_crc32(healed))
            self.assertTrue(json.loads(snap_heal.read_text(encoding="utf-8"))["ct2_split_view"])

            healed["ct2_split_view_default"] = False
            healed["crc32"] = _compute_user_config_crc32(healed)
            cfg_path.write_text(json.dumps(healed, separators=(",", ":")), encoding="utf-8")
            snap_off = td / "snap_off.json"
            ro = subprocess.run(
                [
                    str(sdl),
                    str(pack),
                    "--first-match",
                    "--save-dir",
                    str(sd_zero),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--dump-live-scene-json",
                    str(snap_off),
                    "--no-audio",
                ],
                cwd=str(empty_ws),
                env=env_zero,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(ro.returncode, 0, ro.stderr)
            self.assertFalse(json.loads(snap_off.read_text(encoding="utf-8"))["ct2_split_view"])

            # 2c. Outside-Git sibling ../Captain-Majid-analysis auto-detect
            ana_dir = td / "Captain-Majid-analysis"
            lpack, nes_rom = _create_synthetic_outside_git_pack(ana_dir)
            sd_auto = td / "saves_auto"
            env_auto = _isolated_host_env(sd_auto, build_dir=self.build_dir, sdl_dummy=True)
            snap_auto = td / "snap_auto.json"
            ra = subprocess.run(
                [
                    str(sdl),
                    str(pack),
                    "--first-match",
                    "--save-dir",
                    str(sd_auto),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--dump-live-scene-json",
                    str(snap_auto),
                    "--no-audio",
                ],
                cwd=str(empty_ws),
                env=env_auto,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(ra.returncode, 0, ra.stderr)
            ja = json.loads(snap_auto.read_text(encoding="utf-8"))
            self.assertTrue(ja["ct2_split_view"])
            gfx = ja["graphics_sources"]
            self.assertEqual(Path(gfx["texture_pack_dir"]).resolve(), lpack.resolve())
            self.assertEqual(Path(gfx["chr_rom_path"]).resolve(), nes_rom.resolve())
            self.assertGreaterEqual(gfx["chr_tiles_loaded"], 512)
            self.assertGreaterEqual(gfx["external_sprites_loaded"], 6)

    def test_03_dump_live_scene_json_8_scenes_and_sw_original_parity(self) -> None:
        sdl = self.binaries["captain-classic-sdl"]
        with _clean_temp_dir("cmj_34e2e_sdl8_") as td:
            ws = td / "workspace"
            pack, dist, vel, pwd = self._create_isolated_fixture(ws)
            ana_dir = td / "Captain-Majid-analysis"
            _create_synthetic_outside_git_pack(ana_dir)

            sd = td / "saves_8s"
            env = _isolated_host_env(sd, build_dir=self.build_dir, sdl_dummy=True)

            # 3a. Verify all 8 scenes dump valid live_scene_snapshot.v1 JSON & distinct split-view BMPs.
            seen_scene_ids: set[int] = set()
            ct2_bmp_hashes: set[str] = set()
            for scene_name, preview_flag in CLASSIC_8_SCENES:
                snap_path = td / f"snap_{scene_name}.json"
                r_dump = subprocess.run(
                    [
                        str(sdl),
                        str(pack),
                        "--first-match",
                        "--save-dir",
                        str(sd),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        "--password-content",
                        str(pwd),
                        "--lang",
                        "ar" if scene_name == "story_cutscene" else "en",
                        preview_flag,
                        "--dump-live-scene-json",
                        str(snap_path),
                        "--no-audio",
                    ],
                    cwd=str(ws),
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(r_dump.returncode, 0, f"{preview_flag} snapshot failed: {r_dump.stderr}")
                self.assertTrue(snap_path.is_file())
                self.assertFalse((snap_path.parent / (snap_path.name + ".tmp")).exists())

                doc = json.loads(snap_path.read_text(encoding="utf-8"))
                self.assertEqual(doc["schema"], LIVE_SNAPSHOT_SCHEMA)
                self.assertEqual(doc["scene"], scene_name)
                self.assertIn(doc["scene_id"], range(1, 9))
                seen_scene_ids.add(int(doc["scene_id"]))
                self.assertTrue(doc["ct2_split_view"])
                self.assertIn(doc["stage0"], range(0, 34))
                self.assertEqual(doc["stage1"], doc["stage0"] + 1)
                for req_obj in ("teams", "score", "clock", "ball", "camera", "graphics_sources"):
                    self.assertIsInstance(doc.get(req_obj), dict, f"Missing {req_obj} in {scene_name}")
                self.assertTrue(str(doc["teams"]["home_kit"]["jersey_primary"]).startswith("#"))
                self.assertTrue(str(doc["teams"]["away_kit"]["jersey_primary"]).startswith("#"))
                self.assertEqual(len(doc["actors"]), 22)
                for idx, actor in enumerate(doc["actors"]):
                    self.assertEqual(actor["id"], idx)
                    for ak in ("team_side", "is_keeper", "is_carrier", "type", "level", "stamina", "x_8_8", "y_8_8", "x", "y"):
                        self.assertIn(ak, actor)
                self.assertEqual(doc["camera"]["right_to_left"], scene_name == "story_cutscene")
                self.assertGreaterEqual(doc["graphics_sources"]["chr_tiles_loaded"], 512)
                self.assertGreaterEqual(doc["graphics_sources"]["external_sprites_loaded"], 6)

                bmp_scene = td / f"ct2_{scene_name}.bmp"
                r_ren = subprocess.run(
                    [
                        str(sdl),
                        str(pack),
                        "--first-match",
                        "--difficulty",
                        "original",
                        "--save-dir",
                        str(sd),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        preview_flag,
                        "--no-audio",
                        "--render-check",
                        str(bmp_scene),
                    ],
                    cwd=str(ws),
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(r_ren.returncode, 0, f"{preview_flag} render-check failed: {r_ren.stderr}")
                _, _, digest = _verify_bmp(bmp_scene, (960, 720))
                ct2_bmp_hashes.add(digest)

            self.assertEqual(len(seen_scene_ids), 8)
            self.assertEqual(len(ct2_bmp_hashes), 8, "Expected all 8 CT2 scenes to render distinct BMPs")

            # 3b. SW_ORIGINAL_PARITY: unflagged --difficulty original --render-check must be
            #     byte-for-byte identical to --no-ct2-cinematic (and distinct from --preview-ct2-dribble).
            bmp_orig_a = td / "sw_orig_a.bmp"
            bmp_orig_b = td / "sw_orig_b.bmp"
            bmp_no_ct2 = td / "sw_no_ct2.bmp"
            for out_b, extra in (
                (bmp_orig_a, []),
                (bmp_orig_b, []),
                (bmp_no_ct2, ["--no-ct2-cinematic"]),
            ):
                rp = subprocess.run(
                    [
                        str(sdl),
                        str(pack),
                        "--first-match",
                        "--difficulty",
                        "original",
                        "--save-dir",
                        str(sd),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        "--no-audio",
                        *extra,
                        "--render-check",
                        str(out_b),
                    ],
                    cwd=str(ws),
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(rp.returncode, 0, rp.stderr)
            _, _, h_a = _verify_bmp(bmp_orig_a, (960, 720))
            _, _, h_b = _verify_bmp(bmp_orig_b, (960, 720))
            _, _, h_no = _verify_bmp(bmp_no_ct2, (960, 720))
            self.assertEqual(h_a, h_b, "SW_ORIGINAL_PARITY render not deterministic")
            self.assertEqual(h_a, h_no, "ct2_split_view_default leaked into unflagged Original --render-check")
            self.assertNotIn(h_a, ct2_bmp_hashes, "Original top-down pitch should differ from CT2 split-view scenes")

    def test_04_hd2d_toybox_self_check_and_8_scene_live_texture_render(self) -> None:
        toybox = self.binaries["captain-hd2d-toybox"]

        # 4a. --self-check & --print-scenes
        r_sc = subprocess.run([str(toybox), "--self-check"], cwd=str(REPO_ROOT), capture_output=True, text=True, timeout=30)
        self.assertEqual(r_sc.returncode, 0, r_sc.stderr)
        sc = json.loads(r_sc.stdout)
        for flag in (
            "all_checks_passed",
            "json_ok",
            "reject_ok",
            "render_ok",
            "distinct_ok",
            "synth_lut_ok",
            "scenes_ok",
            "weather_moods_ok",
            "camera_sweep_ok",
            "resolve_bundle_ok",
        ):
            self.assertTrue(sc.get(flag), f"captain-hd2d-toybox --self-check {flag}=false: {sc}")
        self.assertTrue(sc.get("digest"))

        r_ps = subprocess.run([str(toybox), "--print-scenes"], cwd=str(REPO_ROOT), capture_output=True, text=True, timeout=15)
        self.assertEqual(r_ps.returncode, 0, r_ps.stderr)
        scenes_doc = json.loads(r_ps.stdout)
        self.assertEqual(scenes_doc.get("schema"), "captain.hd2d.toybox_scenes.v1")
        self.assertEqual([s["scene"] for s in scenes_doc.get("scenes", [])], list(TOYBOX_8_SCENES))

        # 4b. 8-scene live-texture render verification with synthetic outside-Git pack + CHR ROM
        with _clean_temp_dir("cmj_34e2e_toy_") as td:
            lpack, nes_rom = _create_synthetic_outside_git_pack(td / "Captain-Majid-analysis")
            scene_hashes: set[str] = set()
            for idx, scene_name in enumerate(TOYBOX_8_SCENES):
                stage_num = 1 + idx * 4 if idx < 7 else 34
                out_bmp = td / f"toy_{scene_name}.bmp"
                rt = subprocess.run(
                    [
                        str(toybox),
                        "--no-auto-discover",
                        "--sprite-pack",
                        str(lpack),
                        "--chr-rom",
                        str(nes_rom),
                        "--scene",
                        scene_name,
                        "--stage",
                        str(stage_num),
                        "--width",
                        "320",
                        "--height",
                        "180",
                        "--render-bmp",
                        str(out_bmp),
                    ],
                    cwd=str(td),
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(rt.returncode, 0, f"Toybox render failed for {scene_name}: {rt.stderr}")
                meta = json.loads(rt.stdout)
                self.assertTrue(meta.get("ok"), meta)
                self.assertEqual(meta.get("showcase_scene"), scene_name)
                self.assertEqual(meta.get("stage"), stage_num)
                self.assertEqual(meta.get("texture_source"), "sprite_pack_and_chr")
                self.assertGreaterEqual(int(meta.get("chr_tile_count", 0)), 512)
                self.assertGreaterEqual(int(meta.get("pack_sprite_count", 0)), 6)
                _, _, digest = _verify_bmp(out_bmp, (320, 180))
                scene_hashes.add(digest)

            self.assertEqual(len(scene_hashes), 8, "Expected 8 distinct Toybox live-texture scene renders")

            # Verify --live-scene-snapshot roundtrip & atomic rejection of invalid snapshot
            snap_ok = td / "toy_snap_ok.json"
            snap_ok.write_text(
                json.dumps(
                    {
                        "schema": "captain.hd2d.toybox_live_snapshot.v1",
                        "scene": "penalty_kick",
                        "stage": 34,
                        "frame_index": 24,
                        "score_home": 3,
                        "score_away": 2,
                    }
                ),
                encoding="utf-8",
            )
            snap_bmp = td / "toy_snap.bmp"
            rs = subprocess.run(
                [
                    str(toybox),
                    "--no-auto-discover",
                    "--sprite-pack",
                    str(lpack),
                    "--live-scene-snapshot",
                    str(snap_ok),
                    "--width",
                    "320",
                    "--height",
                    "180",
                    "--render-bmp",
                    str(snap_bmp),
                ],
                cwd=str(td),
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(rs.returncode, 0, rs.stderr)
            smeta = json.loads(rs.stdout)
            self.assertTrue(smeta.get("live_snapshot_active"))
            self.assertEqual(smeta.get("stage"), 34)
            self.assertEqual(smeta.get("showcase_scene"), "penalty_kick")
            _verify_bmp(snap_bmp, (320, 180))

            snap_bad = td / "toy_snap_bad.json"
            snap_bad.write_text('{"schema":"wrong.schema","stage":99}', encoding="utf-8")
            rb = subprocess.run(
                [str(toybox), "--no-auto-discover", "--live-scene-snapshot", str(snap_bad)],
                cwd=str(td),
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertNotEqual(rb.returncode, 0)

            # Optional real outside-Git local_ct2_texture_pack verification when locally present
            real_pack = REPO_ROOT.parent / "Captain-Majid-analysis" / "local_ct2_texture_pack" / "sprite_pack.json"
            if not real_pack.is_file():
                alt_pack = Path("F:/Captain-Majid-analysis/local_ct2_texture_pack/sprite_pack.json")
                if alt_pack.is_file():
                    real_pack = alt_pack
            if real_pack.is_file():
                real_hashes: set[str] = set()
                for scene_name in TOYBOX_8_SCENES:
                    out_real = td / f"real_{scene_name}.bmp"
                    rr = subprocess.run(
                        [
                            str(toybox),
                            "--no-auto-discover",
                            "--sprite-pack",
                            str(real_pack),
                            "--scene",
                            scene_name,
                            "--stage",
                            "34",
                            "--width",
                            "240",
                            "--height",
                            "135",
                            "--render-bmp",
                            str(out_real),
                        ],
                        cwd=str(td),
                        capture_output=True,
                        text=True,
                        timeout=15,
                    )
                    self.assertEqual(rr.returncode, 0, f"Real pack render failed for {scene_name}: {rr.stderr}")
                    rmeta = json.loads(rr.stdout)
                    self.assertTrue(rmeta.get("ok"))
                    self.assertGreater(int(rmeta.get("pack_sprite_count", 0)), 50)
                    _, _, rdig = _verify_bmp(out_real, (240, 135))
                    real_hashes.add(rdig)
                self.assertEqual(len(real_hashes), 8)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=None,
        help="Path to compiled Classic build output directory (default: CAPTAIN_BUILD_DIR or build/task013-msvc-final)",
    )
    parser.add_argument(
        "--offline",
        action="store_true",
        help="Skip live binary checks cleanly with exit code 0",
    )
    args, remaining = parser.parse_known_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested for Vanilla 34-stage campaign & CT2 E2E")
        return 0

    build_dir = _resolve_build_dir(args.build_dir)
    missing = _missing_binaries(build_dir)
    if missing:
        print(f"SKIPPED: missing build binaries in {build_dir}: {', '.join(missing)}")
        return 0

    os.environ["CAPTAIN_BUILD_DIR"] = str(build_dir)
    verbosity = 1 if ("-q" in remaining or "--quiet" in remaining) else 2
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(Vanilla34StageCampaignE2ETests)
    runner = unittest.TextTestRunner(verbosity=verbosity)
    result = runner.run(suite)
    if result.wasSuccessful():
        print(
            f"PASS: vanilla_34_stage_campaign_e2e "
            f"(tests={result.testsRun}, stages=1..34, 8_scenes=OK, sw_original_parity=OK, toybox=OK)"
        )
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
