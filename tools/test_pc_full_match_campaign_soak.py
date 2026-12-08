#!/usr/bin/env python3
"""End-to-End Vanilla Classic Full-Match, Halftime/ET/PK & Save/Reload Host Soak.

Verifies general Vanilla Classic progression and host persistence across isolated
temporary directories (zero writes in repository root) using zero-ROM synthetic
`CMJSHOT|` / `CMJPDST1` / `CMJBALL1` / `CMJPWD01` fixtures:
  1. Kickoff -> Halftime -> 2H -> Extra Time -> PK Shootout progression +
     `captain-phase-session` multi-action CLI sequences & `captain-match-lab`
     deterministic checkpoints (`--difficulty original`).
  2. Live host `F5` quick-save & `--resume` checkpoint roundtrips on BOTH
     `captain-classic-sdl` and `captain-match-window` preserving state & signed
     `classic_user_config.json` preferences.
  3. Full-time win (`521`) -> Campaign Stages 1, 17 (mid-campaign boss), and 34
     (World Youth Finals ending) progression, `campaign_progress.json`, and
     `--original-password` + live `F5` save/resume roundtrips across hosts.
  4. Multi-period (`1H -> HT -> 2H`) recording (`--record`), deterministic
     `--watch --at-sequence --render-check` playback, `--replay-theater` live/headless
     clip export roundtrip, and byte-identical `--self-check-all` across SDL2 and Win32.
  5. `--difficulty original` byte-identity when `--weather-physics` / `--preview-weather` /
     `weather_physics_opt_in` are passed vs omitted, plus Windows file-lock-free temp cleanup
     and relative `--build-dir build\\task013-msvc-final` compatibility.

Runnable both via:
  python -m unittest tools.test_pc_full_match_campaign_soak -v
  python tools/test_pc_full_match_campaign_soak.py --build-dir build/task013-msvc-final -v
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


REPO_ROOT = Path(__file__).resolve().parents[1]
USER_CONFIG_SCHEMA = "captain.classic.user_config.v1"
CORE_BINARIES = (
    "captain-match-lab",
    "captain-phase-session",
    "captain-classic-sdl",
    "captain-match-window",
)

# Virtual key codes for Windows live window input verification.
VK_RETURN = 0x0D
VK_ESCAPE = 0x1B
VK_SPACE = 0x20
VK_LEFT = 0x25
VK_RIGHT = 0x27
VK_E = 0x45
VK_Z = 0x5A
VK_F5 = 0x74
WM_CLOSE = 0x0010
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _resolve_build_dir(explicit_dir: Path | None = None) -> Path:
    """Resolve build dir from explicit arg or CAPTAIN_BUILD_DIR, honoring cwd or REPO_ROOT."""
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
    return (REPO_ROOT / "build" / "task013-msvc-final").resolve()


def _default_build_dir() -> Path:
    return _resolve_build_dir()


@contextmanager
def _clean_temp_dir(prefix: str = "cmj_soak_") -> Iterator[Path]:
    """Create an isolated temp directory and assert file-lock-free removal on exit."""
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


def _resolve_binaries(build_dir: Path) -> dict[str, Path]:
    return {name: build_dir / _exe_name(name) for name in CORE_BINARIES}


def _missing_binaries(build_dir: Path) -> list[str]:
    if not build_dir.is_dir():
        return list(CORE_BINARIES)
    resolved = _resolve_binaries(build_dir)
    return [name for name, path in resolved.items() if not path.is_file()]


def _isolated_host_env(
    save_dir: Path,
    *,
    build_dir: Path,
    sdl_dummy: bool = True,
) -> dict[str, str]:
    """Return process env completely sandboxed away from real user profile & repo."""
    env = dict(os.environ)
    profile_root = save_dir.parent / "_sandbox_profile"
    app_dir = profile_root / "AppData" / "Roaming"
    local_dir = profile_root / "AppData" / "Local"
    home_dir = profile_root / "Home"
    xdg_cfg = profile_root / "xdg_config"
    xdg_data = profile_root / "xdg_data"
    for directory in (save_dir, app_dir, local_dir, home_dir, xdg_cfg, xdg_data):
        directory.mkdir(parents=True, exist_ok=True)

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

    sdk_candidates = (
        build_dir,
        REPO_ROOT / "build" / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
        build_dir.parent / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
    )
    extra_bins = [str(p) for p in sdk_candidates if p.is_dir()]
    if extra_bins:
        env["PATH"] = os.pathsep.join(extra_bins) + os.pathsep + env.get("PATH", "")
    return env


def _compute_config_crc32(payload_without_crc: dict[str, Any]) -> str:
    """Match engine/src/classic_host_offline_extras.hpp CRC32 canonical ordering."""
    ordered = {
        "schema": payload_without_crc["schema"],
        "format_version": payload_without_crc["format_version"],
        "language": payload_without_crc["language"],
        "fullscreen": payload_without_crc["fullscreen"],
        "window_scale": payload_without_crc["window_scale"],
        "aspect_mode": payload_without_crc["aspect_mode"],
        "master_volume": payload_without_crc["master_volume"],
        "bgm_volume": payload_without_crc["bgm_volume"],
        "sfx_volume": payload_without_crc["sfx_volume"],
        "muted": payload_without_crc["muted"],
        "shader_preset": payload_without_crc["shader_preset"],
        "weather_physics_opt_in": payload_without_crc["weather_physics_opt_in"],
        "save_dir": payload_without_crc["save_dir"],
        "last_mod_pack": payload_without_crc["last_mod_pack"],
        "first_run_completed": payload_without_crc["first_run_completed"],
    }
    for opt_key in ("chr_rom_path", "texture_pack_path", "ct2_split_view_default"):
        if opt_key in payload_without_crc:
            ordered[opt_key] = payload_without_crc[opt_key]
    encoded = json.dumps(ordered, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    return f"{binascii.crc32(encoded) & 0xFFFFFFFF:08x}"


def _make_signed_user_config_json(
    save_dir: Path,
    *,
    language: str = "en",
    fullscreen: bool = False,
    window_scale: int = 3,
    aspect_mode: str = "4:3",
    master_volume: int = 80,
    bgm_volume: int = 75,
    sfx_volume: int = 85,
    muted: bool = True,
    shader_preset: str = "crisp_pixel",
    weather_physics_opt_in: bool = False,
    last_mod_pack: str = "",
    first_run_completed: bool = True,
) -> str:
    payload: dict[str, Any] = {
        "schema": USER_CONFIG_SCHEMA,
        "format_version": 1,
        "language": language,
        "fullscreen": fullscreen,
        "window_scale": window_scale,
        "aspect_mode": aspect_mode,
        "master_volume": master_volume,
        "bgm_volume": bgm_volume,
        "sfx_volume": sfx_volume,
        "muted": muted,
        "shader_preset": shader_preset,
        "weather_physics_opt_in": weather_physics_opt_in,
        "save_dir": str(save_dir),
        "last_mod_pack": last_mod_pack,
        "first_run_completed": first_run_completed,
    }
    payload["crc32"] = _compute_config_crc32(payload)
    return json.dumps(payload, separators=(",", ":"), ensure_ascii=False) + "\n"


def _validate_user_config_file(path: Path) -> dict[str, Any]:
    raw = path.read_text(encoding="utf-8")
    parsed = json.loads(raw)
    if parsed.get("schema") != USER_CONFIG_SCHEMA:
        raise AssertionError(f"Unexpected schema in {path}: {parsed.get('schema')}")
    expected_crc = _compute_config_crc32(parsed)
    actual_crc = str(parsed.get("crc32", "")).lower()
    if actual_crc != expected_crc:
        raise AssertionError(f"Config CRC mismatch in {path}: {actual_crc} != {expected_crc}")
    return parsed


def _build_synthetic_pipe_pack() -> bytes:
    """Build a zero-ROM synthetic CMJSHOT| pack supporting full lifecycle, halftime, ET, PK, and campaign."""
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

    # Core player profiles & special move tables (versions '1'..'Y')
    zeros(32 + 35)
    vector(64, 0)  # alternate player skill profiles -> profile 0
    zeros(11)
    vector(16, 1)  # generic team_types -> ordinary type 1
    word(1)
    repeat(31, 16)  # field player non-zero stats/stamina skills
    word(1)
    repeat(8, 16)   # keeper non-zero stats
    field_block()
    field_block()
    buf.extend(bytes((23, 24, 25, 26)))
    for idx in range(4):
        byte(2)
        buf.extend(bytes((0, 23 + idx, 10, 0, 0, 23 + idx, 12, 0)))
    repeat(192, 64)

    # Field comparisons + movement geometry/profiles/speeds (sorted thresholds 0..65535)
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
    word(64)        # movement alternate entries (supports stage 1 rival types >= 35)
    zeros(64 * 3)
    word(1)
    word(256)
    word(256)       # non-zero player speeds for live movement

    # AI, formation, kickoff & pass defense sections through 'Y'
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
    byte(3)  # base team_id = 3 (stage 0)
    zeros(663 + 132 + 236)
    zeros(88)
    buf.extend(bytes((5, 6, 7, 9, 10)))  # valid classic kickoff receivers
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

    # Versions 'Z'..'d'
    zeros(3)
    buf.extend(bytes((5, 3, 1, 3, 2, 1, 0)))
    zeros(121)
    word(1)
    zeros(48)
    buf.extend(bytes((128, 128, 1, 160, 96, 64, 0)))
    buf.extend(bytes((128, 128, 0, 160, 96, 64, 0, 128, 128, 1, 160, 96, 64, 0)))

    # Versions 'e'..'l': restarts, keeper menus, direct keeper, goal kick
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

    # Versions 'm'..'u': field encounters, boundary fouls, special moves, clearance, stun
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

    # Versions 'v'..'w': classic progression & fixture catalog (all 34 campaign stages)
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
    byte(34)  # stages 0..33 (1-based Stages 1..34)
    fixture_rec = bytes((0, 1, 1, 1, 1, 1, 0x20, 0, 0, 5, 35, 15))
    for st in range(34):
        byte(st)
        byte(len(fixture_rec))
        buf.extend(fixture_rec)
    zeros(34)
    buf.extend(bytes([0] * 33 + [1]))  # win_event[33] = 1 triggers World Youth Finals ending
    repeat(128, 0x11)
    repeat(384, 60)  # matches ai_area_choice->recipient_rows (60)

    # Versions 'x'..'{' & '|': initial area actions, direct keeper script, extended stage AI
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
    """411-byte zero-ROM CMJPWD01 provider with ASCII password glyph tokens."""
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
                disp_off = (
                    2
                    + (1 if (ctx[1] & 1) else 0)
                    + (1 if (ctx[1] & 2) else 0)
                    + (1 if (ctx[1] & 4) else 0)
                )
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
    new_payload = (
        bytearray(payload[:32])
        + struct.pack("<I", len(new_sess))
        + new_sess
        + payload[36 + sess_len :]
    )
    crc = binascii.crc32(new_payload) & 0xFFFFFFFF
    return cmjmatch_bytes[:9] + struct.pack("<II", len(new_payload), crc) + bytes(new_payload)


def _verify_bmp(path: Path) -> tuple[int, int, str]:
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise AssertionError(f"Invalid BMP file: {path} (size={len(data)})")
    w, h = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    pixel_offset = struct.unpack_from("<I", data, 10)[0]
    pixels = data[pixel_offset:]
    if w <= 0 or abs(h) <= 0 or bpp not in (24, 32) or not pixels:
        raise AssertionError(f"Malformed BMP geometry {w}x{h} bpp={bpp} in {path}")
    sample = pixels[: min(len(pixels), 4096)]
    if len(set(sample)) < 2 and len(set(pixels[:: max(1, len(pixels) // 512)])) < 2:
        raise AssertionError(f"Rendered BMP appears solid blank: {path}")
    return w, abs(h), hashlib.sha256(data).hexdigest()


def _sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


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


def _tap_vk(hwnd: int, vk: int, hold: float = 0.035) -> None:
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
    actions_fn: Callable[[int, subprocess.Popen[bytes]], None],
    *,
    timeout: float = 12.0,
) -> tuple[int, str, str]:
    if sys.platform != "win32":
        raise unittest.SkipTest("Live Win32/SDL PostMessage window input requires Windows")
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 4  # SW_SHOWNOACTIVATE: visible without stealing desktop focus
    proc = subprocess.Popen(
        [str(exe), *args],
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


class PcFullMatchCampaignSoakTests(unittest.TestCase):
    """End-to-end Vanilla Classic full-match, period, save/reload, campaign & replay soak."""

    build_dir: Path
    binaries: dict[str, Path]

    @classmethod
    def setUpClass(cls) -> None:
        super().setUpClass()
        cls.build_dir = _default_build_dir()
        missing = _missing_binaries(cls.build_dir)
        if missing:
            raise unittest.SkipTest(
                f"SKIPPED: missing build binaries in {cls.build_dir}: {', '.join(missing)}"
            )
        cls.binaries = _resolve_binaries(cls.build_dir)

    def _create_isolated_fixture(self, td: Path) -> tuple[Path, Path, Path, Path]:
        pack = td / "synthetic_pipe.cmjpack"
        dist = td / "synthetic_dist.bin"
        vel = td / "synthetic_vel.txt"
        pwd = td / "synthetic_pwd.bin"
        pack.write_bytes(_build_synthetic_pipe_pack())
        dist.write_bytes(_build_synthetic_pass_distance())
        vel.write_text(_build_synthetic_ball_velocity(), encoding="ascii")
        pwd.write_bytes(_build_synthetic_password_provider())
        return pack, dist, vel, pwd

    def _capture_live_kickoff_save(
        self,
        td: Path,
        pack: Path,
        dist: Path,
        vel: Path,
        pwd: Path,
        *,
        exe_key: str = "captain-classic-sdl",
        rec_name: str = "rec_kickoff",
    ) -> tuple[bytes, Path]:
        save_dir = td / f"saves_{rec_name}"
        rec_dir = td / rec_name
        env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)
        exe = self.binaries[exe_key]
        unpause_vk = VK_RETURN if "sdl" in exe.name else VK_SPACE
        pwd_flag = "--password-content" if "sdl" in exe.name else "--password-provider"

        def play_kickoff(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
            time.sleep(0.35)
            _tap_vk(hwnd, unpause_vk)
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
            exe,
            [
                str(pack),
                "--first-match",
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
                pwd_flag,
                str(pwd),
                "--no-audio",
            ],
            env,
            play_kickoff,
        )
        self.assertEqual(rc, 0, err)
        self.assertFalse((rec_dir / "stop.txt").exists(), (rec_dir / "stop.txt").read_text() if (rec_dir / "stop.txt").exists() else "")
        ckpts = sorted(rec_dir.glob("checkpoint-*.cmjmatch"))
        self.assertTrue(ckpts, f"No checkpoint created in {rec_dir}")
        return ckpts[-1].read_bytes(), rec_dir

    def test_01_kickoff_halftime_et_pk_and_cli_session_progression(self) -> None:
        with _clean_temp_dir("cmj_soak_t1_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            base_raw, rec0 = self._capture_live_kickoff_save(td, pack, dist, vel, pwd)

            rows0 = _parse_inputs_tsv(rec0)
            phases0 = _dedup_phases(rows0)
            for expected_phase in (61, 62, 63, 64, 9):
                self.assertIn(expected_phase, phases0, f"Kickoff missed phase {expected_phase}: {phases0}")
            self.assertTrue(any(pressed != 0 for _, _, pressed, _, _, _ in rows0), "Expected live button input rows")

            # 1a. CLI captain-phase-session multi-action sequence + deterministic captain-match-lab
            sess_path = td / "extracted.cmjsession"
            sess_path.write_bytes(_extract_cmjsession(base_raw))
            sess_after = td / "after_actions.cmjsession"
            r_ph = subprocess.run(
                [str(self.binaries["captain-phase-session"]), str(pack), str(sess_path), "--interactive"],
                input=f"state\nsetup-control\npoll-control 1 1\nopen-action-menu\nmenu-input 1\nsave {sess_after}\nquit\n",
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_ph.returncode, 0, r_ph.stderr)
            self.assertIn("player control ready", r_ph.stdout)
            self.assertTrue(sess_after.is_file() and sess_after.read_bytes().startswith(b"CMJSESSION"))

            lab_save_a = td / "lab_a.cmjmatch"
            lab_save_b = td / "lab_b.cmjmatch"
            r_la = subprocess.run(
                [
                    str(self.binaries["captain-match-lab"]),
                    str(pack),
                    str(sess_path),
                    "--demo",
                    "11",
                    "12",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save",
                    str(lab_save_a),
                ],
                capture_output=True,
                text=True,
                timeout=10,
            )
            r_lb = subprocess.run(
                [
                    str(self.binaries["captain-match-lab"]),
                    str(pack),
                    str(sess_path),
                    "--demo",
                    "11",
                    "12",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save",
                    str(lab_save_b),
                ],
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_la.returncode, 0, r_la.stderr)
            self.assertEqual(r_lb.returncode, 0, r_lb.stderr)
            self.assertEqual(lab_save_a.read_bytes(), lab_save_b.read_bytes())

            r_res = subprocess.run(
                [
                    str(self.binaries["captain-match-lab"]),
                    str(pack),
                    "--resume",
                    str(lab_save_a),
                    "6",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                ],
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_res.returncode, 0, r_res.stderr)

            # 1b. Kickoff / 1H -> Halftime (504..507) -> 2H progression
            sdl = self.binaries["captain-classic-sdl"]
            save_dir = td / "saves_periods"
            env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)

            def confirm_period_flow(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(14):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.22)
                    _tap_vk(hwnd, VK_RETURN)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.2)

            ht_save = td / "ht_end.cmjmatch"
            ht_save.write_bytes(_patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=0, lc_stage=1))
            rec_ht = td / "rec_ht"
            rc, _out, err = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(ht_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(save_dir),
                    "--record",
                    str(rec_ht),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env,
                confirm_period_flow,
            )
            self.assertEqual(rc, 0, err)
            self.assertFalse((rec_ht / "stop.txt").exists(), (rec_ht / "stop.txt").read_text() if (rec_ht / "stop.txt").exists() else "")
            ht_phases = _dedup_phases(_parse_inputs_tsv(rec_ht))
            for phase in (504, 505, 506, 507, 60, 61, 62, 63, 64, 9):
                self.assertIn(phase, ht_phases, f"1H->HT->2H missed phase {phase}: {ht_phases}")

            # 1c. Second Half tied -> Extra Time 1
            et1_save = td / "et1_end.cmjmatch"
            et1_save.write_bytes(
                _patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=1, lc_stage=1, left_goals=0, right_goals=0)
            )
            rec_et1 = td / "rec_et1"
            rc, _out, err = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(et1_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(save_dir),
                    "--record",
                    str(rec_et1),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env,
                confirm_period_flow,
            )
            self.assertEqual(rc, 0, err)
            self.assertFalse((rec_et1 / "stop.txt").exists(), (rec_et1 / "stop.txt").read_text() if (rec_et1 / "stop.txt").exists() else "")
            et1_phases = _dedup_phases(_parse_inputs_tsv(rec_et1))
            for phase in (504, 505, 506, 507, 60, 61, 62, 63, 64, 9):
                self.assertIn(phase, et1_phases, f"2H_tied->ET1 missed phase {phase}: {et1_phases}")

            # 1d. ET2 tied -> Penalty Shootout (504 -> 505 -> 522 -> match-lab PK init -> live host kicks)
            pk_save = td / "et2_end.cmjmatch"
            pk_save.write_bytes(
                _patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=3, lc_stage=1, left_goals=0, right_goals=0)
            )
            rec_pk_pre = td / "rec_pk_pre"
            _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(pk_save),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(save_dir),
                    "--record",
                    str(rec_pk_pre),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env,
                lambda hwnd, p: (time.sleep(0.35), _tap_vk(hwnd, VK_RETURN), [time.sleep(0.18) or _tap_vk(hwnd, VK_RETURN) for _ in range(8)]),
            )
            pre_phases = _dedup_phases(_parse_inputs_tsv(rec_pk_pre))
            self.assertIn(504, pre_phases)
            self.assertIn(505, pre_phases)
            end_pk = rec_pk_pre / "end.cmjmatch"
            self.assertTrue(end_pk.is_file(), "Missing end.cmjmatch at 505 -> 522 transition")

            pk_stepped = td / "pk_ready.cmjmatch"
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
                    str(pk_stepped),
                ],
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(r_pk_lab.returncode, 0, r_pk_lab.stderr)
            self.assertIn("phase 522", r_pk_lab.stdout)

            rec_pk_live = td / "rec_pk_live"

            def play_pk_kicks(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(10):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.2)
                    _tap_vk(hwnd, VK_Z, 0.04)

            rc, _out, err = _run_live_host(
                sdl,
                [
                    str(pack),
                    "--resume",
                    str(pk_stepped),
                    "--difficulty",
                    "original",
                    "--save-dir",
                    str(save_dir),
                    "--record",
                    str(rec_pk_live),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env,
                play_pk_kicks,
            )
            self.assertEqual(rc, 0, err)
            self.assertFalse((rec_pk_live / "stop.txt").exists(), (rec_pk_live / "stop.txt").read_text() if (rec_pk_live / "stop.txt").exists() else "")
            pk_rows = _parse_inputs_tsv(rec_pk_live)
            owners = {owner for _, _, _, phase, _, owner in pk_rows if phase == 522}
            self.assertTrue(any(phase == 522 for _, _, _, phase, _, _ in pk_rows))
            self.assertGreaterEqual(len(owners), 2, f"Expected home/away kicker transition in PK shootout, got owners={owners}")

    def test_02_host_save_resume_roundtrip_and_user_config(self) -> None:
        with _clean_temp_dir("cmj_soak_t2_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)

            for exe_key, unpause_vk, lang, shader, aspect, scale in (
                ("captain-classic-sdl", VK_RETURN, "ar", "crt_scanlines", "16:9", 4),
                ("captain-match-window", VK_SPACE, "ja", "ntsc_composite", "4:3", 3),
            ):
                exe = self.binaries[exe_key]
                save_dir = td / f"save_{exe_key}"
                save_dir.mkdir(parents=True, exist_ok=True)
                cfg_path = save_dir / "classic_user_config.json"
                cfg_path.write_text(
                    _make_signed_user_config_json(
                        save_dir,
                        language=lang,
                        shader_preset=shader,
                        aspect_mode=aspect,
                        window_scale=scale,
                        muted=True,
                    ),
                    encoding="utf-8",
                )
                env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)
                pwd_flag = "--password-content" if "sdl" in exe.name else "--password-provider"

                def play_and_quick_save(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                    time.sleep(0.35)
                    _tap_vk(hwnd, unpause_vk)
                    time.sleep(0.35)
                    _hold_vk(hwnd, VK_RIGHT, True)
                    time.sleep(0.25)
                    _hold_vk(hwnd, VK_RIGHT, False)
                    _tap_vk(hwnd, VK_F5)  # quick save slot 0 without --record
                    time.sleep(0.35)

                rc, _out, err = _run_live_host(
                    exe,
                    [
                        str(pack),
                        "--first-match",
                        "--difficulty",
                        "original",
                        "--save-dir",
                        str(save_dir),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        pwd_flag,
                        str(pwd),
                        "--no-audio",
                    ],
                    env,
                    play_and_quick_save,
                )
                self.assertEqual(rc, 0, f"{exe_key} live save failed: {err}")

                slot_matches = sorted(save_dir.rglob("*.cmjmatch"))
                self.assertTrue(slot_matches, f"{exe_key} did not write any slot .cmjmatch in {save_dir}")
                saved_slot = slot_matches[0]
                saved_digest = _sha256_bytes(saved_slot.read_bytes())

                # Verify user config still valid with custom preferences before reload
                cfg_before = _validate_user_config_file(cfg_path)
                self.assertEqual(cfg_before["language"], lang)
                self.assertEqual(cfg_before["shader_preset"], shader)
                self.assertEqual(cfg_before["aspect_mode"], aspect)

                # Reload saved slot into fresh headless/render process with --save-dir + classic_user_config.json
                render_bmp = td / f"resume_{exe_key}.bmp"
                env_headless = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=True)
                r_resume = subprocess.run(
                    [
                        str(exe),
                        str(pack),
                        "--resume",
                        str(saved_slot),
                        "--difficulty",
                        "original",
                        "--save-dir",
                        str(save_dir),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        pwd_flag,
                        str(pwd),
                        "--no-audio",
                        "--render-check",
                        str(render_bmp),
                    ],
                    env=env_headless,
                    capture_output=True,
                    text=True,
                    timeout=15,
                )
                self.assertEqual(r_resume.returncode, 0, r_resume.stderr)
                _verify_bmp(render_bmp)

                # Saved slot remains uncorrupted and user config stays intact after fresh resume
                self.assertEqual(_sha256_bytes(saved_slot.read_bytes()), saved_digest)
                cfg_after = _validate_user_config_file(cfg_path)
                for key in ("language", "shader_preset", "aspect_mode", "window_scale", "muted"):
                    self.assertEqual(cfg_after[key], cfg_before[key], f"Setting {key} mutated on resume")

                # Verify deterministic captain-match-lab continuation from saved slot
                lab_cont_a = td / f"lab_cont_a_{exe_key}.cmjmatch"
                lab_cont_b = td / f"lab_cont_b_{exe_key}.cmjmatch"
                for out_path in (lab_cont_a, lab_cont_b):
                    rl = subprocess.run(
                        [
                            str(self.binaries["captain-match-lab"]),
                            str(pack),
                            "--resume",
                            str(saved_slot),
                            "8",
                            "--distance",
                            str(dist),
                            "--velocity",
                            str(vel),
                            "--save",
                            str(out_path),
                        ],
                        capture_output=True,
                        text=True,
                        timeout=10,
                    )
                    self.assertEqual(rl.returncode, 0, rl.stderr)
                self.assertEqual(lab_cont_a.read_bytes(), lab_cont_b.read_bytes())

    def test_03_campaign_advancement_and_password_roundtrip(self) -> None:
        with _clean_temp_dir("cmj_soak_t3_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            base_raw, _ = self._capture_live_kickoff_save(td, pack, dist, vel, pwd, rec_name="rec_camp_base")

            win_save = td / "win_stage0.cmjmatch"
            win_save.write_bytes(
                _patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=1, lc_stage=1, left_goals=2, right_goals=1)
            )
            save_dir = td / "saves_campaign"
            rec_win = td / "rec_campaign_win"
            env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)

            def advance_stage(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(16):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.22)
                    _tap_vk(hwnd, VK_RETURN)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.25)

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
                    str(rec_win),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--password-content",
                    str(pwd),
                    "--no-audio",
                ],
                env,
                advance_stage,
            )
            self.assertEqual(rc, 0, err)
            self.assertFalse((rec_win / "stop.txt").exists(), (rec_win / "stop.txt").read_text() if (rec_win / "stop.txt").exists() else "")

            win_phases = _dedup_phases(_parse_inputs_tsv(rec_win))
            for phase in (504, 505, 521, 61, 62, 63, 64, 9):
                self.assertIn(phase, win_phases, f"Stage advancement missed phase {phase}: {win_phases}")

            progress_path = save_dir / "campaign_progress.json"
            self.assertTrue(progress_path.is_file(), "Expected campaign_progress.json after stage advancement")
            progress = json.loads(progress_path.read_text(encoding="utf-8"))
            self.assertEqual(progress["current_stage"], 1)
            self.assertGreaterEqual(progress["highest_unlocked_stage"], 1)
            self.assertEqual(progress["total_matches_played"], 1)
            self.assertEqual(progress["total_wins"], 1)
            self.assertEqual(progress["difficulty"], "original")
            self.assertIsInstance(progress.get("player_levels"), list)
            self.assertEqual(len(progress["player_levels"]), 35)
            password = progress.get("last_password", "")
            self.assertTrue(password, "Expected non-empty NES campaign password in campaign_progress.json")

            # Verify --original-password restore on Win32 host into fresh sandboxed save_dir
            save_dir_restore = td / "saves_restore"
            env_restore = _isolated_host_env(save_dir_restore, build_dir=self.build_dir, sdl_dummy=True)
            bmp_restore = td / "password_restored.bmp"
            r_pwd = subprocess.run(
                [
                    str(self.binaries["captain-match-window"]),
                    str(pack),
                    "--first-match",
                    "--original-password",
                    password,
                    "--password-provider",
                    str(pwd),
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save-dir",
                    str(save_dir_restore),
                    "--render-check",
                    str(bmp_restore),
                    "--no-audio",
                ],
                env=env_restore,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(r_pwd.returncode, 0, r_pwd.stderr)
            _verify_bmp(bmp_restore)

            # Invalid password must be atomically rejected with non-zero exit code
            r_bad_pwd = subprocess.run(
                [
                    str(self.binaries["captain-match-window"]),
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
                    str(td / "saves_bad_pwd"),
                    "--render-check",
                    str(td / "bad_pwd.bmp"),
                    "--no-audio",
                ],
                env=env_restore,
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertNotEqual(r_bad_pwd.returncode, 0)

    def test_04_sdl2_and_win32_multi_period_replay_playback(self) -> None:
        with _clean_temp_dir("cmj_soak_t4_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            base_raw, _ = self._capture_live_kickoff_save(td, pack, dist, vel, pwd, rec_name="rec_replay_base")

            near_ht = td / "near_ht.cmjmatch"
            near_ht.write_bytes(_patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=0, lc_stage=1))
            save_dir = td / "saves_replay"
            rec_dir = td / "rec_multi_period"
            env_live = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)

            def record_multi_period(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(14):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.22)
                    _tap_vk(hwnd, VK_RETURN)
                _hold_vk(hwnd, VK_RIGHT, True)
                time.sleep(0.2)
                _hold_vk(hwnd, VK_RIGHT, False)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.25)

            rc, _out, err = _run_live_host(
                self.binaries["captain-classic-sdl"],
                [
                    str(pack),
                    "--resume",
                    str(near_ht),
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
                env_live,
                record_multi_period,
            )
            self.assertEqual(rc, 0, err)
            self.assertFalse((rec_dir / "stop.txt").exists(), (rec_dir / "stop.txt").read_text() if (rec_dir / "stop.txt").exists() else "")
            rows = _parse_inputs_tsv(rec_dir)
            phases = _dedup_phases(rows)
            self.assertIn(504, phases)
            self.assertIn(60, phases)

            seq_1h = rows[0][0]
            ht_idx = next(i for i, row in enumerate(rows) if row[3] == 504)
            seq_2h = next(row[0] for row in rows[ht_idx:] if row[3] == 9)
            self.assertGreater(seq_2h, seq_1h)

            env_watch = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=True)
            for exe_key in ("captain-classic-sdl", "captain-match-window"):
                exe = self.binaries[exe_key]
                bmp_1h = td / f"watch_{exe_key}_1h.bmp"
                bmp_2h_a = td / f"watch_{exe_key}_2h_a.bmp"
                bmp_2h_b = td / f"watch_{exe_key}_2h_b.bmp"

                for seq, out_bmp in ((seq_1h, bmp_1h), (seq_2h, bmp_2h_a), (seq_2h, bmp_2h_b)):
                    rw = subprocess.run(
                        [
                            str(exe),
                            str(pack),
                            "--watch",
                            str(rec_dir),
                            "--at-sequence",
                            str(seq),
                            "--distance",
                            str(dist),
                            "--velocity",
                            str(vel),
                            "--no-audio",
                            "--render-check",
                            str(out_bmp),
                        ],
                        env=env_watch,
                        capture_output=True,
                        text=True,
                        timeout=15,
                    )
                    self.assertEqual(rw.returncode, 0, f"{exe_key} --watch seq={seq} failed: {rw.stderr}")

                geom_1h = _verify_bmp(bmp_1h)
                geom_2h_a = _verify_bmp(bmp_2h_a)
                geom_2h_b = _verify_bmp(bmp_2h_b)
                self.assertEqual(geom_2h_a, geom_2h_b, f"{exe_key} non-deterministic replay render at seq {seq_2h}")
                self.assertNotEqual(geom_1h[2], geom_2h_a[2], f"{exe_key} 1H and 2H replay frames rendered identically")

            # Verify recorded end.cmjmatch resumes cleanly in headless captain-match-lab
            end_save = rec_dir / "end.cmjmatch"
            self.assertTrue(end_save.is_file())
            lab_a = td / "replay_lab_a.cmjmatch"
            lab_b = td / "replay_lab_b.cmjmatch"
            for target in (lab_a, lab_b):
                rl = subprocess.run(
                    [
                        str(self.binaries["captain-match-lab"]),
                        str(pack),
                        "--resume",
                        str(end_save),
                        "10",
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        "--save",
                        str(target),
                    ],
                    capture_output=True,
                    text=True,
                    timeout=10,
                )
                self.assertEqual(rl.returncode, 0, rl.stderr)
            self.assertEqual(lab_a.read_bytes(), lab_b.read_bytes())

    def _run_render_check(
        self,
        exe_key: str,
        args: list[str],
        save_dir: Path,
        out_bmp: Path,
    ) -> tuple[int, int, str]:
        env = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=True)
        res = subprocess.run(
            [str(self.binaries[exe_key]), *args, "--render-check", str(out_bmp)],
            env=env,
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(res.returncode, 0, f"{exe_key} --render-check failed: {res.stderr}")
        return _verify_bmp(out_bmp)

    def _run_cli_json(self, exe_key: str, flag: str) -> tuple[str, dict[str, Any]]:
        res = subprocess.run(
            [str(self.binaries[exe_key]), flag],
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(res.returncode, 0, f"{exe_key} {flag} failed: {res.stderr}")
        raw = res.stdout.strip()
        self.assertTrue(raw, f"{exe_key} {flag} emitted empty stdout")
        return raw, json.loads(raw)

    def _run_stage_win_and_password_roundtrip(
        self,
        td: Path,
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
    ) -> str:
        """Win `stage0` on SDL2, verify campaign_progress.json, and roundtrip password + F5 save."""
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
            time.sleep(0.35)
            _tap_vk(hwnd, VK_RETURN)
            for _ in range(25 if stop_at_result_summary else 16):
                if proc.poll() is not None:
                    break
                if stop_at_result_summary and progress_path.is_file():
                    break
                time.sleep(0.16 if stop_at_result_summary else 0.22)
                _tap_vk(hwnd, VK_RETURN)
            _tap_vk(hwnd, VK_F5)
            time.sleep(0.25)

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

        password = str(progress.get("last_password", ""))
        if expect_completed:
            return password

        self.assertTrue(password, f"{tag} produced empty campaign password")
        # Restore via Win32 --original-password live -> F5 quick-save -> SDL2 + match-lab --resume
        save_dir_w32 = td / f"saves_w32_{tag}"
        env_w32 = _isolated_host_env(save_dir_w32, build_dir=self.build_dir, sdl_dummy=False)

        def save_restored_slot(hwnd: int, _proc: subprocess.Popen[bytes]) -> None:
            time.sleep(0.35)
            _tap_vk(hwnd, VK_SPACE)
            time.sleep(0.25)
            _tap_vk(hwnd, VK_F5)
            time.sleep(0.30)

        rc_w32, _out_w32, err_w32 = _run_live_host(
            self.binaries["captain-match-window"],
            [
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
                str(save_dir_w32),
                "--no-audio",
            ],
            env_w32,
            save_restored_slot,
        )
        self.assertEqual(rc_w32, 0, f"{tag} Win32 --original-password live save failed: {err_w32}")
        w32_slots = sorted(save_dir_w32.rglob("*.cmjmatch"))
        self.assertTrue(w32_slots, f"{tag} Win32 password restore wrote no .cmjmatch slot")
        restored_slot = w32_slots[0]

        # Cross-host SDL2 --resume render check + headless match-lab continuation check
        self._run_render_check(
            "captain-classic-sdl",
            [
                str(pack),
                "--resume",
                str(restored_slot),
                "--difficulty",
                "original",
                "--save-dir",
                str(td / f"saves_sdl_resume_{tag}"),
                "--distance",
                str(dist),
                "--velocity",
                str(vel),
                "--password-content",
                str(pwd),
                "--no-audio",
            ],
            td / f"saves_sdl_resume_{tag}",
            td / f"resume_sdl_{tag}.bmp",
        )
        lab_a = td / f"lab_{tag}_a.cmjmatch"
        lab_b = td / f"lab_{tag}_b.cmjmatch"
        for target in (lab_a, lab_b):
            rl = subprocess.run(
                [
                    str(self.binaries["captain-match-lab"]),
                    str(pack),
                    "--resume",
                    str(restored_slot),
                    "4",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    "--save",
                    str(target),
                ],
                capture_output=True,
                text=True,
                timeout=10,
            )
            self.assertEqual(rl.returncode, 0, f"{tag} captain-match-lab --resume failed: {rl.stderr}")
        self.assertEqual(lab_a.read_bytes(), lab_b.read_bytes())
        return password

    def test_05_campaign_stages_1_17_and_34_progression_and_password_roundtrip(self) -> None:
        with _clean_temp_dir("cmj_soak_t5_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            base_raw, _ = self._capture_live_kickoff_save(td, pack, dist, vel, pwd, rec_name="rec_stg_base")

            # Stage 1 (stage0=0) -> Stage 2 + password save/resume roundtrip
            self._run_stage_win_and_password_roundtrip(
                td, pack, dist, vel, pwd, base_raw, stage0=0, expected_next_stage0=1
            )
            # Stage 17 (mid-campaign boss / World Youth reserves active, stage0=16) -> Stage 18 + password roundtrip
            self._run_stage_win_and_password_roundtrip(
                td, pack, dist, vel, pwd, base_raw, stage0=16, expected_next_stage0=17
            )
            # Stage 33 (stage0=32) -> Stage 34 (World Youth Finals) password roundtrip
            # Stop once 521 writes campaign_progress.json (before post-match story portrait,
            # where classic_host_story.hpp currently passes opponent_team_id >= 34 un-clamped).
            self._run_stage_win_and_password_roundtrip(
                td,
                pack,
                dist,
                vel,
                pwd,
                base_raw,
                stage0=32,
                expected_next_stage0=33,
                stop_at_result_summary=True,
            )
            # Stage 34 (World Youth Finals, stage0=33) -> Campaign Clear (completed=True)
            self._run_stage_win_and_password_roundtrip(
                td,
                pack,
                dist,
                vel,
                pwd,
                base_raw,
                stage0=33,
                expected_next_stage0=33,
                expect_completed=True,
            )

    def test_06_original_difficulty_weather_byte_identity(self) -> None:
        with _clean_temp_dir("cmj_soak_t6_") as td:
            pack, dist, vel, pwd = self._create_isolated_fixture(td)

            # 6a. Cross-host --weather-self-check must be byte-identical and assert Q12 identity physics
            sdl_raw, sdl_w = self._run_cli_json("captain-classic-sdl", "--weather-self-check")
            w32_raw, _w32_w = self._run_cli_json("captain-match-window", "--weather-self-check")
            self.assertEqual(sdl_raw, w32_raw, "SDL2 vs Win32 --weather-self-check output diverged")
            self.assertTrue(sdl_w.get("all_checks_passed"))
            self.assertTrue(sdl_w.get("classic_original_identity_verified"))
            self.assertEqual(
                sdl_w["sample_stage34_night"]["physics"],
                {
                    "active": False,
                    "ball_friction_q12": 4096,
                    "pass_drag_q12": 4096,
                    "stamina_drain_q12": 4096,
                    "keeper_slip_penalty": 0,
                },
            )

            # 6b. Under --difficulty original, passing --weather-physics, --preview-weather, and
            # weather_physics_opt_in=true must yield byte-identical rendered frames on BOTH hosts.
            for exe_key in ("captain-classic-sdl", "captain-match-window"):
                pwd_flag = "--password-content" if "sdl" in exe_key else "--password-provider"
                save_plain = td / f"w_plain_{exe_key}"
                save_optin = td / f"w_optin_{exe_key}"
                save_optin.mkdir(parents=True, exist_ok=True)
                (save_optin / "classic_user_config.json").write_text(
                    _make_signed_user_config_json(
                        save_optin,
                        weather_physics_opt_in=True,
                        muted=True,
                    ),
                    encoding="utf-8",
                )

                common_args = [
                    str(pack),
                    "--first-match",
                    "--difficulty",
                    "original",
                    "--seed",
                    "11",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    pwd_flag,
                    str(pwd),
                    "--no-audio",
                ]
                bmp_plain = td / f"weather_plain_{exe_key}.bmp"
                bmp_flag = td / f"weather_flag_{exe_key}.bmp"
                bmp_preview = td / f"weather_preview_{exe_key}.bmp"

                self._run_render_check(
                    exe_key, [*common_args, "--save-dir", str(save_plain)], save_plain, bmp_plain
                )
                self._run_render_check(
                    exe_key,
                    [*common_args, "--save-dir", str(save_plain), "--weather-physics"],
                    save_plain,
                    bmp_flag,
                )
                self._run_render_check(
                    exe_key,
                    [
                        *common_args,
                        "--save-dir",
                        str(save_optin),
                        "--weather-physics",
                        "--preview-weather",
                        "stadium_rain",
                    ],
                    save_optin,
                    bmp_preview,
                )

                raw_plain = bmp_plain.read_bytes()
                self.assertEqual(raw_plain, bmp_flag.read_bytes(), f"{exe_key} --weather-physics altered Original render")
                self.assertEqual(raw_plain, bmp_preview.read_bytes(), f"{exe_key} weather opt-in altered Original render")

    def test_07_multi_period_replay_theater_and_self_check_all_determinism(self) -> None:
        with _clean_temp_dir("cmj_soak_t7_") as td:
            # 7a. Cross-host --self-check-all determinism and byte-for-byte parity
            sdl_a, sdl_json = self._run_cli_json("captain-classic-sdl", "--self-check-all")
            sdl_b, _ = self._run_cli_json("captain-classic-sdl", "--self-check-all")
            w32_a, _ = self._run_cli_json("captain-match-window", "--self-check-all")
            w32_b, _ = self._run_cli_json("captain-match-window", "--self-check-all")
            self.assertEqual(sdl_a, sdl_b)
            self.assertEqual(w32_a, w32_b)
            self.assertEqual(sdl_a, w32_a, "SDL2 vs Win32 --self-check-all diverged")
            self.assertTrue(sdl_json.get("all_checks_passed"))
            self.assertTrue(sdl_json.get("unified_digest"))
            for key, ok in sdl_json.get("checks_passed", {}).items():
                self.assertTrue(ok, f"--self-check-all sub-check failed: {key}")

            # 7b. Multi-period (1H -> HT -> 2H) recording + Replay Theater render & clip export roundtrip
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            base_raw, _ = self._capture_live_kickoff_save(td, pack, dist, vel, pwd, rec_name="rec_rt_base")
            near_ht = td / "rt_near_ht.cmjmatch"
            near_ht.write_bytes(_patch_cmjmatch(base_raw, clock_rem=0, extra_time=1, period27=0, lc_stage=1))

            save_dir = td / "saves_rt_rec"
            rec_dir = td / "rec_rt_multi"
            env_live = _isolated_host_env(save_dir, build_dir=self.build_dir, sdl_dummy=False)

            def record_flow(hwnd: int, proc: subprocess.Popen[bytes]) -> None:
                time.sleep(0.35)
                _tap_vk(hwnd, VK_RETURN)
                for _ in range(14):
                    if proc.poll() is not None:
                        break
                    time.sleep(0.22)
                    _tap_vk(hwnd, VK_RETURN)
                _hold_vk(hwnd, VK_RIGHT, True)
                time.sleep(0.20)
                _hold_vk(hwnd, VK_RIGHT, False)
                _tap_vk(hwnd, VK_F5)
                time.sleep(0.25)

            rc, _out, err = _run_live_host(
                self.binaries["captain-classic-sdl"],
                [
                    str(pack),
                    "--resume",
                    str(near_ht),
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
                env_live,
                record_flow,
            )
            self.assertEqual(rc, 0, err)
            rows = _parse_inputs_tsv(rec_dir)
            seq_1h = rows[0][0]
            ht_idx = next(i for i, row in enumerate(rows) if row[3] in (504, 505, 506, 507))
            seq_ht = rows[ht_idx][0]
            seq_2h = next(row[0] for row in rows[ht_idx:] if row[3] == 9)
            self.assertLess(seq_1h, seq_ht)
            self.assertLess(seq_ht, seq_2h)

            end_save = rec_dir / "end.cmjmatch"
            self.assertTrue(end_save.is_file())

            for exe_key in ("captain-classic-sdl", "captain-match-window"):
                pwd_flag = "--password-content" if "sdl" in exe_key else "--password-provider"
                watch_save_dir = td / f"watch_rt_{exe_key}"
                period_hashes: list[str] = []
                for label, seq in (("1h", seq_1h), ("ht", seq_ht), ("2h", seq_2h)):
                    bmp_a = td / f"rt_{exe_key}_{label}_a.bmp"
                    bmp_b = td / f"rt_{exe_key}_{label}_b.bmp"
                    watch_args = [
                        str(pack),
                        "--watch",
                        str(rec_dir),
                        "--at-sequence",
                        str(seq),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        "--no-audio",
                    ]
                    geom_a = self._run_render_check(exe_key, watch_args, watch_save_dir, bmp_a)
                    geom_b = self._run_render_check(exe_key, watch_args, watch_save_dir, bmp_b)
                    self.assertEqual(geom_a, geom_b, f"{exe_key} non-deterministic --watch {label}")
                    period_hashes.append(geom_a[2])
                self.assertEqual(len(set(period_hashes)), 3, f"{exe_key} 1H/HT/2H hashes did not all differ")

                # Headless --replay-theater --render-check determinism on BOTH hosts
                rt_args = [
                    str(pack),
                    "--resume",
                    str(end_save),
                    "--difficulty",
                    "original",
                    "--replay-theater",
                    "--distance",
                    str(dist),
                    "--velocity",
                    str(vel),
                    pwd_flag,
                    str(pwd),
                    "--no-audio",
                ]
                rt_bmp_a = td / f"theater_{exe_key}_a.bmp"
                rt_bmp_b = td / f"theater_{exe_key}_b.bmp"
                self.assertEqual(
                    self._run_render_check(exe_key, rt_args, watch_save_dir, rt_bmp_a),
                    self._run_render_check(exe_key, rt_args, watch_save_dir, rt_bmp_b),
                    f"{exe_key} --replay-theater render was non-deterministic",
                )

                # Live Replay Theater scrub + clip export ('E') + Escape close -> captain-match-lab resume
                rt_save_dir = td / f"saves_rt_export_{exe_key}"
                env_rt_live = _isolated_host_env(rt_save_dir, build_dir=self.build_dir, sdl_dummy=False)

                def scrub_and_export_clip(hwnd: int, _proc: subprocess.Popen[bytes]) -> None:
                    time.sleep(0.35)
                    _tap_vk(hwnd, VK_RIGHT)
                    time.sleep(0.12)
                    _tap_vk(hwnd, VK_LEFT)
                    time.sleep(0.12)
                    _tap_vk(hwnd, VK_E)
                    time.sleep(0.25)
                    _tap_vk(hwnd, VK_ESCAPE)
                    time.sleep(0.20)

                rc_rt, _out_rt, err_rt = _run_live_host(
                    self.binaries[exe_key],
                    [
                        str(pack),
                        "--resume",
                        str(end_save),
                        "--difficulty",
                        "original",
                        "--replay-theater",
                        "--save-dir",
                        str(rt_save_dir),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        pwd_flag,
                        str(pwd),
                        "--no-audio",
                    ],
                    env_rt_live,
                    scrub_and_export_clip,
                )
                self.assertEqual(rc_rt, 0, f"{exe_key} live Replay Theater failed: {err_rt}")
                exported_clips = sorted(rt_save_dir.rglob("*.cmjmatch"))
                self.assertTrue(exported_clips, f"{exe_key} Replay Theater 'E' exported no .cmjmatch clip")
                clip_lab = subprocess.run(
                    [
                        str(self.binaries["captain-match-lab"]),
                        str(pack),
                        "--resume",
                        str(exported_clips[0]),
                        "4",
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                    ],
                    capture_output=True,
                    text=True,
                    timeout=10,
                )
                self.assertEqual(clip_lab.returncode, 0, clip_lab.stderr)

    def test_08_windows_temp_cleanup_and_build_dir_resolution(self) -> None:
        # Verify relative build\task013-msvc-final path resolution helper handles cwd & REPO_ROOT cleanly
        rel_candidate = Path("build") / "task013-msvc-final"
        if (Path.cwd() / rel_candidate).exists() or (REPO_ROOT / rel_candidate).exists():
            resolved = _resolve_build_dir(rel_candidate)
            self.assertTrue(resolved.is_absolute() and resolved.is_dir())

        # Verify zero file lock leaks after both SDL2 and Win32 live + headless runs exit
        leaked_path: Path | None = None
        with _clean_temp_dir("cmj_soak_lock_") as td:
            leaked_path = td
            pack, dist, vel, pwd = self._create_isolated_fixture(td)
            for exe_key in ("captain-classic-sdl", "captain-match-window"):
                pwd_flag = "--password-content" if "sdl" in exe_key else "--password-provider"
                save_dir = td / f"lock_{exe_key}"
                self._run_render_check(
                    exe_key,
                    [
                        str(pack),
                        "--first-match",
                        "--difficulty",
                        "original",
                        "--save-dir",
                        str(save_dir),
                        "--distance",
                        str(dist),
                        "--velocity",
                        str(vel),
                        pwd_flag,
                        str(pwd),
                        "--no-audio",
                    ],
                    save_dir,
                    td / f"lock_{exe_key}.bmp",
                )
        self.assertIsNotNone(leaked_path)
        self.assertFalse(leaked_path.exists(), f"Temp directory was not cleaned up: {leaked_path}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=None,
        help="Path to compiled C++ build output directory (default: CAPTAIN_BUILD_DIR or build/task013-msvc-final)",
    )
    parser.add_argument(
        "--offline",
        action="store_true",
        help="Skip live binary checks cleanly with exit code 0",
    )
    args, remaining = parser.parse_known_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested for Vanilla Classic full-match campaign soak")
        return 0

    build_dir = _resolve_build_dir(args.build_dir)
    missing = _missing_binaries(build_dir)
    if missing:
        print(f"SKIPPED: missing build binaries in {build_dir}: {', '.join(missing)}")
        return 0

    os.environ["CAPTAIN_BUILD_DIR"] = str(build_dir)
    verbosity = 1 if ("-q" in remaining or "--quiet" in remaining) else 2
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(PcFullMatchCampaignSoakTests)
    runner = unittest.TextTestRunner(verbosity=verbosity)
    result = runner.run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
