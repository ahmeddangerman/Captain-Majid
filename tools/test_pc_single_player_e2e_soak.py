#!/usr/bin/env python3
"""Standalone Single-Player PC End-to-End & Persistence Soak Suite.

Exercises BOTH `captain-classic-sdl` and `captain-match-window` live and headless
against isolated temporary `save_dir`s and `CAPTAIN_CONTENT_DIR` directories:
  1. Zero-CLI boot & `classic_user_config.json` persistence + CRC32 verification.
  2. Corrupt / truncated / CRC-mismatched `classic_user_config.json` atomic fallback.
  3. CLI flag precedence (`--lang`/`--language`, `--aspect`, `--shader`, `--difficulty`,
     `--no-audio`) over persisted preferences without mutating original match rules.
  4. Trilingual AR RTL / EN / JA render parity + byte-identical `--self-check-all`.
  5. Deterministic `--difficulty original` invariance under differing visual settings
     (persisted/CLI `shader`, `lang`) and recording/replay determinism.

Runnable both via:
  python -m unittest tools.test_pc_single_player_e2e_soak -v
  python tools/test_pc_single_player_e2e_soak.py --build-dir build/task013-msvc-final
"""

from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zlib
from typing import Any, Optional, Sequence

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402

def _resolve_build_dir(
    explicit_dir: Optional[Path] = None,
    env: Optional[dict[str, str]] = None,
) -> Path:
    """Resolve build dir from --build-dir or CAPTAIN_BUILD_DIR, anchoring relative paths cleanly."""
    if explicit_dir is not None:
        cand = explicit_dir
        if not cand.is_absolute():
            cwd_cand = (Path.cwd() / cand).resolve()
            repo_cand = (REPO_ROOT / cand).resolve()
            cand = cwd_cand if cwd_cand.exists() else repo_cand
        return cand.resolve()
    env_map = os.environ if env is None else env
    raw = env_map.get("CAPTAIN_BUILD_DIR", "").strip()
    if raw:
        p = Path(raw)
        if not p.is_absolute():
            p = REPO_ROOT / p
        return p.resolve()
    return (REPO_ROOT / "build" / "task013-msvc-final").resolve()


BUILD_DIR = _resolve_build_dir()

USER_CONFIG_FILENAME = "classic_user_config.json"
USER_CONFIG_SCHEMA = "captain.classic.user_config.v1"
LANGUAGES = ("ar", "en", "ja")


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


def _sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _sha256_file(path: Path) -> str:
    return _sha256_bytes(path.read_bytes())


def _verify_bmp(path: Path, expected_geom: Optional[tuple[int, int]] = None) -> str:
    w, h, nbytes = offline.verify_bmp(path)
    if expected_geom is not None and (w, h) != expected_geom:
        raise AssertionError(
            f"Unexpected BMP geometry {w}x{h} (expected {expected_geom[0]}x{expected_geom[1]}), "
            f"size={nbytes}: {path}"
        )
    return _sha256_file(path)


def _build_synthetic_first_match_pack() -> bytes:
    """Build a minimal valid zero-ROM CMJSHOTY pack supporting both --first-match and --resume."""
    buf = bytearray(b"CMJSHOTY")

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
        zeros(15)
        for _ in range(5):
            byte(0)
        zeros(192)

    zeros(32 + 35)
    vector(0)
    zeros(11)
    vector(1, 35)
    word(1)
    zeros(31)
    word(1)
    zeros(8)
    field_block()
    field_block()
    zeros(4)
    for _ in range(4):
        byte(0)
    zeros(192)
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
    zeros(128 + 8 + 105)
    word(0)
    word(1)
    zeros(4 + 15 + 4800)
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
    repeat(5, 1)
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
    return bytes(buf)


def _build_synthetic_pass_distance() -> bytes:
    return b"CMJPDST1" + bytes(range(1, 21))


def _build_synthetic_ball_velocity() -> str:
    return "CMJBALL1\n" + " ".join(["64"] * 64) + "\n"


def _compute_config_crc32(payload_obj: dict[str, Any]) -> str:
    ordered_keys = (
        "schema",
        "format_version",
        "language",
        "fullscreen",
        "window_scale",
        "aspect_mode",
        "master_volume",
        "bgm_volume",
        "sfx_volume",
        "muted",
        "shader_preset",
        "weather_physics_opt_in",
        "save_dir",
        "last_mod_pack",
        "first_run_completed",
    )
    canonical = {k: payload_obj[k] for k in ordered_keys}
    for opt_key in ("chr_rom_path", "texture_pack_path", "ct2_split_view_default"):
        if opt_key in payload_obj:
            canonical[opt_key] = payload_obj[opt_key]
    raw = json.dumps(canonical, separators=(",", ":"), ensure_ascii=False)
    return f"{zlib.crc32(raw.encode('utf-8')) & 0xFFFFFFFF:08x}"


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
    muted: bool = False,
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


def _validate_user_config_file(path: Path, expected_language: Optional[str] = None) -> dict[str, Any]:
    if not path.is_file():
        raise AssertionError(f"Expected persisted user config missing: {path}")
    raw = path.read_text(encoding="utf-8")
    if not raw.strip():
        raise AssertionError(f"Persisted user config is empty: {path}")
    data = json.loads(raw)
    if not isinstance(data, dict):
        raise AssertionError(f"Expected JSON object in {path}, got {type(data).__name__}")
    required_keys = (
        "schema",
        "format_version",
        "language",
        "fullscreen",
        "window_scale",
        "aspect_mode",
        "master_volume",
        "bgm_volume",
        "sfx_volume",
        "muted",
        "shader_preset",
        "weather_physics_opt_in",
        "save_dir",
        "last_mod_pack",
        "first_run_completed",
        "crc32",
    )
    for k in required_keys:
        if k not in data:
            raise AssertionError(f"Missing required key '{k}' in {path}: {data}")
    if data["schema"] != USER_CONFIG_SCHEMA:
        raise AssertionError(f"Unexpected schema '{data['schema']}' in {path}")
    if data["format_version"] != 1:
        raise AssertionError(f"Unexpected format_version '{data['format_version']}' in {path}")
    if data["language"] not in LANGUAGES:
        raise AssertionError(f"Unexpected language '{data['language']}' in {path}")
    if data["aspect_mode"] not in ("4:3", "16:9"):
        raise AssertionError(f"Unexpected aspect_mode '{data['aspect_mode']}' in {path}")
    if not isinstance(data["shader_preset"], str) or not data["shader_preset"]:
        raise AssertionError(f"Empty shader_preset in {path}")
    if not isinstance(data["save_dir"], str) or not data["save_dir"]:
        raise AssertionError(f"Empty save_dir in {path}")
    if not isinstance(data["crc32"], str) or len(data["crc32"]) != 8:
        raise AssertionError(f"Invalid crc32 '{data['crc32']}' in {path}")
    expected_crc = _compute_config_crc32(data)
    if data["crc32"].lower() != expected_crc:
        raise AssertionError(f"CRC32 mismatch in {path}: got {data['crc32']}, expected {expected_crc}")
    if expected_language is not None and data["language"] != expected_language:
        raise AssertionError(
            f"Expected language '{expected_language}' in {path}, got '{data['language']}'"
        )
    return data


def _reserve_loopback_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _isolated_host_env(
    temp_root: Path,
    *,
    build_dir: Path,
    sdl_dummy: bool = False,
    content_dir: Optional[Path] = None,
) -> dict[str, str]:
    env = dict(os.environ)
    app_dir = temp_root / "env_appdata"
    local_dir = temp_root / "env_localappdata"
    home_dir = temp_root / "env_home"
    xdg_cfg = temp_root / "env_xdg_cfg"
    xdg_data = temp_root / "env_xdg_data"
    for d in (app_dir, local_dir, home_dir, xdg_cfg, xdg_data):
        d.mkdir(parents=True, exist_ok=True)
    env["APPDATA"] = str(app_dir)
    env["LOCALAPPDATA"] = str(local_dir)
    env["USERPROFILE"] = str(home_dir)
    env["HOME"] = str(home_dir)
    env["XDG_CONFIG_HOME"] = str(xdg_cfg)
    env["XDG_DATA_HOME"] = str(xdg_data)
    if content_dir is not None:
        env["CAPTAIN_CONTENT_DIR"] = str(content_dir)
    else:
        env.pop("CAPTAIN_CONTENT_DIR", None)

    if sdl_dummy:
        env["SDL_VIDEODRIVER"] = "dummy"
        env["SDL_AUDIODRIVER"] = "dummy"
    else:
        env.pop("SDL_VIDEODRIVER", None)
        env.pop("SDL_AUDIODRIVER", None)

    # Ensure SDL2.dll is discoverable without leaking private paths.
    sdk_bin_candidates = (
        build_dir,
        REPO_ROOT / "build" / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
        build_dir.parent / "sdl-sdk" / "SDL2-2.30.11" / "x86_64-w64-mingw32" / "bin",
    )
    extra_bins = [str(p) for p in sdk_bin_candidates if (p / "SDL2.dll").is_file()]
    if extra_bins:
        cur_path = env.get("PATH", "")
        env["PATH"] = os.pathsep.join(extra_bins + ([cur_path] if cur_path else []))
    return env


def _find_windows_for_pid(pid: int) -> list[tuple[int, str, tuple[int, int]]]:
    if os.name != "nt":
        return []
    import ctypes.wintypes

    user32 = ctypes.windll.user32
    found: list[tuple[int, str, tuple[int, int]]] = []
    enum_proc_t = ctypes.WINFUNCTYPE(ctypes.wintypes.BOOL, ctypes.wintypes.HWND, ctypes.wintypes.LPARAM)

    def callback(hwnd: int, _lparam: int) -> bool:
        proc_id = ctypes.wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(proc_id))
        if proc_id.value == pid:
            buf = ctypes.create_unicode_buffer(512)
            user32.GetWindowTextW(hwnd, buf, 512)
            rect = ctypes.wintypes.RECT()
            user32.GetClientRect(hwnd, ctypes.byref(rect))
            found.append((int(hwnd), buf.value, (int(rect.right - rect.left), int(rect.bottom - rect.top))))
        return True

    user32.EnumWindows(enum_proc_t(callback), 0)
    return found


def _close_live_host_cleanly(
    cmd: Sequence[object],
    *,
    cwd: Path,
    env: dict[str, str],
    supervisory_port: Optional[int] = None,
    timeout_s: float = 10.0,
) -> dict[str, Any]:
    """Launch a live host window, optionally query supervisory RPC, and close cleanly via WM_CLOSE."""
    proc = subprocess.Popen(
        [str(x) for x in cmd],
        cwd=str(cwd),
        env=env,
        startupinfo=_win32_hidden_startupinfo(),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    ping: Optional[dict[str, Any]] = None
    telemetry: Optional[dict[str, Any]] = None
    locked_mutations_rejected = False
    windows: list[tuple[int, str, tuple[int, int]]] = []

    try:
        deadline = time.monotonic() + timeout_s
        if supervisory_port is not None:
            client = studio.LiveEngineSupervisorClient()
            connected = False
            last_err: Optional[Exception] = None
            try:
                while time.monotonic() < deadline:
                    if proc.poll() is not None:
                        out, err = proc.communicate(timeout=2)
                        raise RuntimeError(
                            f"Host exited before supervisory connect (rc={proc.returncode}): {err or out}"
                        )
                    try:
                        client.connect("127.0.0.1", supervisory_port, timeout=0.6)
                        connected = True
                        break
                    except Exception as exc:
                        last_err = exc
                        time.sleep(0.05)
                if not connected:
                    raise TimeoutError(
                        f"Timed out connecting to supervisory port {supervisory_port}: {last_err}"
                    )
                ping = client.ping()
                telemetry = client.get_telemetry()
                if ping.get("original_rules_locked"):
                    for fn in (
                        lambda: client.set_environment_lighting(ambient_r=0.5),
                        lambda: client.trigger_particle_burst(x=100.0, y=100.0, count=8),
                    ):
                        try:
                            fn()
                        except studio.SupervisoryRpcError as exc:
                            if not exc.is_original_locked_out:
                                raise
                        else:
                            raise AssertionError("Expected -32001 original-rules lockout")
                    locked_mutations_rejected = True
            finally:
                try:
                    client.disconnect()
                except Exception:
                    pass

        if os.name == "nt":
            import ctypes

            user32 = ctypes.windll.user32
            wm_close = 0x0010
            while time.monotonic() < deadline:
                if proc.poll() is not None:
                    break
                all_hwnds = _find_windows_for_pid(proc.pid)
                non_ime = [
                    w
                    for w in all_hwnds
                    if w[1]
                    and w[1] not in ("Default IME", "MSCTFIME UI", "Captain GL 3.3 Core Context")
                    and w[2][0] > 0
                    and w[2][1] > 0
                ]
                if non_ime:
                    # Allow the host's first frame / renderer initialization to settle before closing.
                    time.sleep(0.08)
                    windows = non_ime
                    for hwnd, _title, _geom in non_ime:
                        user32.PostMessageW(hwnd, wm_close, 0, 0)
                    break
                time.sleep(0.05)
            else:
                if proc.poll() is None:
                    raise TimeoutError(f"Host did not create a closable window within {timeout_s}s: {cmd}")
        else:
            time.sleep(0.2)
            proc.terminate()

        remaining = max(1.0, deadline - time.monotonic())
        stdout, stderr = proc.communicate(timeout=remaining)
        return {
            "returncode": proc.returncode,
            "stdout": stdout,
            "stderr": stderr,
            "windows": windows,
            "ping": ping,
            "telemetry": telemetry,
            "locked_mutations_rejected": locked_mutations_rejected,
        }
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.communicate(timeout=2)


def _run_checked(
    cmd: Sequence[object],
    *,
    cwd: Path,
    env: Optional[dict[str, str]] = None,
    timeout: int = 30,
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        [str(x) for x in cmd],
        cwd=str(cwd),
        env=env,
        startupinfo=_win32_hidden_startupinfo(),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise AssertionError(
            f"Command failed (exit {proc.returncode}): {' '.join(str(x) for x in cmd)}\n"
            f"STDOUT:\n{proc.stdout.strip()}\nSTDERR:\n{proc.stderr.strip()}"
        )
    return proc


def _resolve_binaries(build_dir: Path) -> tuple[dict[str, Path], list[str]]:
    required = {
        "sdl": build_dir / _exe_name("captain-classic-sdl"),
        "win32": build_dir / _exe_name("captain-match-window"),
        "runtime_tests": build_dir / _exe_name("match-runtime-tests"),
        "match_lab": build_dir / _exe_name("captain-match-lab"),
    }
    missing = [name for name, path in required.items() if not path.is_file()]
    return required, missing


class SinglePlayerPcE2ESoakTests(unittest.TestCase):
    tmp_dir: tempfile.TemporaryDirectory[str]
    work: Path
    pack_path: Path
    dist_path: Path
    vel_path: Path
    sess_path: Path
    save_path: Path
    mod_kit: Path
    bins: dict[str, Path]

    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp_dir = tempfile.TemporaryDirectory(prefix="captain_sp_pc_e2e_")
        cls.work = Path(cls.tmp_dir.name)
        cls.bins, missing = _resolve_binaries(BUILD_DIR)
        if missing:
            return

        cls.pack_path = cls.work / "fixture.cmjpack"
        cls.pack_path.write_bytes(_build_synthetic_first_match_pack())
        cls.dist_path = cls.work / "fixture.cmjpdist"
        cls.dist_path.write_bytes(_build_synthetic_pass_distance())
        cls.vel_path = cls.work / "fixture.cmjball"
        cls.vel_path.write_text(_build_synthetic_ball_velocity(), encoding="ascii")
        cls.sess_path = cls.work / "fixture.cmjsession"
        cls.save_path = cls.work / "fixture.cmjmatch"
        cls.mod_kit = REPO_ROOT / "examples" / "classic_mod_kit"

        _run_checked(
            [cls.bins["runtime_tests"], "--write-synthetic-pass-target", cls.sess_path],
            cwd=cls.work,
        )
        _run_checked(
            [cls.bins["match_lab"], cls.pack_path, cls.sess_path, "--demo", "1", "8", "--save", cls.save_path],
            cwd=cls.work,
        )

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp_dir.cleanup()

    def _require_ready(self) -> None:
        bins, missing = _resolve_binaries(BUILD_DIR)
        if missing:
            self.skipTest(
                f"SKIPPED: Host/fixture binaries absent in {BUILD_DIR}: {', '.join(missing)}"
            )
        if os.name != "nt":
            self.skipTest("SKIPPED: Win32 + Windows SDL2 host soak requires Windows")
        self.assertTrue(self.mod_kit.is_dir(), f"Missing starter mod kit: {self.mod_kit}")

    def test_01_zero_cli_boot_and_persistence(self) -> None:
        """Zero-CLI boot + explicit --save-dir persistence for both SDL2 and Win32 hosts."""
        self._require_ready()

        # A. True zero-CLI launch of captain-classic-sdl.exe via CAPTAIN_CONTENT_DIR
        z_root = self.work / "zero_cli"
        z_content = z_root / "content"
        z_saves = z_content / "saves"
        z_saves.mkdir(parents=True, exist_ok=True)
        (z_content / "zero.cmjpack").write_bytes(self.pack_path.read_bytes())
        (z_content / "zero.cmjpdist").write_bytes(self.dist_path.read_bytes())
        (z_content / "zero.cmjball").write_text(self.vel_path.read_text(encoding="ascii"), encoding="ascii")

        z_env = _isolated_host_env(z_root, build_dir=BUILD_DIR, sdl_dummy=False, content_dir=z_content)
        res_sdl_zero = _close_live_host_cleanly([self.bins["sdl"]], cwd=z_root, env=z_env)
        self.assertEqual(res_sdl_zero["returncode"], 0, f"SDL zero-CLI failed: {res_sdl_zero['stderr']}")
        z_cfg_path = z_saves / USER_CONFIG_FILENAME
        z_cfg = _validate_user_config_file(z_cfg_path, expected_language="en")
        self.assertEqual(z_cfg["shader_preset"], "crisp_pixel")
        self.assertFalse(z_cfg["weather_physics_opt_in"])

        # Re-launch zero-CLI a second time reading persisted config
        res_sdl_zero2 = _close_live_host_cleanly([self.bins["sdl"]], cwd=z_root, env=z_env)
        self.assertEqual(res_sdl_zero2["returncode"], 0, f"SDL zero-CLI reload failed: {res_sdl_zero2['stderr']}")
        _validate_user_config_file(z_cfg_path, expected_language="en")

        # True zero-CLI launch of captain-match-window.exe (PracticeSetup shell) exits cleanly
        res_win_zero = _close_live_host_cleanly([self.bins["win32"]], cwd=z_root, env=z_env)
        self.assertEqual(res_win_zero["returncode"], 0, f"Win32 zero-CLI failed: {res_win_zero['stderr']}")

        # True zero-CLI launch with pre-persisted Arabic RTL + 16:9 + scale=4 + audio volumes/mute
        z_ar_root = self.work / "zero_cli_ar_persisted"
        z_ar_content = z_ar_root / "content"
        z_ar_saves = z_ar_content / "saves"
        z_ar_saves.mkdir(parents=True, exist_ok=True)
        (z_ar_content / "zero.cmjpack").write_bytes(self.pack_path.read_bytes())
        (z_ar_content / "zero.cmjpdist").write_bytes(self.dist_path.read_bytes())
        (z_ar_content / "zero.cmjball").write_text(self.vel_path.read_text(encoding="ascii"), encoding="ascii")
        z_ar_cfg = z_ar_saves / USER_CONFIG_FILENAME
        z_ar_cfg.write_text(
            _make_signed_user_config_json(
                z_ar_saves,
                language="ar",
                fullscreen=False,
                window_scale=4,
                aspect_mode="16:9",
                master_volume=55,
                bgm_volume=40,
                sfx_volume=65,
                muted=True,
                shader_preset="crt_scanlines",
                weather_physics_opt_in=False,
                first_run_completed=True,
            ),
            encoding="utf-8",
        )
        z_ar_env = _isolated_host_env(z_ar_root, build_dir=BUILD_DIR, sdl_dummy=False, content_dir=z_ar_content)
        res_sdl_ar_zero = _close_live_host_cleanly([self.bins["sdl"]], cwd=z_ar_root, env=z_ar_env)
        self.assertEqual(res_sdl_ar_zero["returncode"], 0, f"SDL Arabic zero-CLI failed: {res_sdl_ar_zero['stderr']}")
        self.assertTrue(res_sdl_ar_zero["windows"], "SDL Arabic zero-CLI created no window")
        _hwnd, _title, (w_zero, h_zero) = res_sdl_ar_zero["windows"][0]
        self.assertEqual((w_zero, h_zero), (1280, 720))
        persisted_ar = _validate_user_config_file(z_ar_cfg, expected_language="ar")
        self.assertEqual(persisted_ar["window_scale"], 4)
        self.assertEqual(persisted_ar["aspect_mode"], "16:9")
        self.assertEqual(persisted_ar["bgm_volume"], 40)
        self.assertEqual(persisted_ar["sfx_volume"], 65)
        self.assertTrue(persisted_ar["muted"])

        # True zero-CLI minimal built-in fallback when CAPTAIN_CONTENT_DIR has no packs
        z_empty_root = self.work / "zero_cli_empty"
        z_empty_content = z_empty_root / "empty_content"
        z_empty_content.mkdir(parents=True, exist_ok=True)
        z_empty_env = _isolated_host_env(
            z_empty_root, build_dir=BUILD_DIR, sdl_dummy=False, content_dir=z_empty_content
        )
        res_win_empty = _close_live_host_cleanly([self.bins["win32"]], cwd=z_empty_root, env=z_empty_env)
        self.assertEqual(res_win_empty["returncode"], 0, f"Win32 empty zero-CLI failed: {res_win_empty['stderr']}")

        # B. Explicit --save-dir live boot + --render-check on BOTH hosts
        hosts = (
            ("sdl", self.bins["sdl"], (960, 720)),
            ("win32", self.bins["win32"], (1200, 760)),
        )
        for hname, exe, geom in hosts:
            with self.subTest(host=hname, mode="explicit_save_dir"):
                h_root = self.work / f"persist_{hname}"
                sdir = h_root / "saves"
                sdir.mkdir(parents=True, exist_ok=True)
                env_live = _isolated_host_env(h_root, build_dir=BUILD_DIR, sdl_dummy=False)
                res = _close_live_host_cleanly(
                    [exe, self.pack_path, "--resume", self.save_path, "--save-dir", sdir, "--no-audio"],
                    cwd=h_root,
                    env=env_live,
                )
                self.assertEqual(res["returncode"], 0, f"{hname} live save-dir failed: {res['stderr']}")
                cfg = _validate_user_config_file(sdir / USER_CONFIG_FILENAME, expected_language="en")
                self.assertTrue(len(cfg["save_dir"]) > 0)

                # Render-check against same temp --save-dir succeeds cleanly
                env_rc = _isolated_host_env(h_root, build_dir=BUILD_DIR, sdl_dummy=(hname == "sdl"))
                bmp = h_root / f"{hname}_persist_rc.bmp"
                _run_checked(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        "--no-audio",
                        "--render-check",
                        bmp,
                    ],
                    cwd=h_root,
                    env=env_rc,
                )
                _verify_bmp(bmp, geom)

    def test_02_corrupt_json_atomic_fallback(self) -> None:
        """Corrupt, empty, binary, and CRC-tampered classic_user_config.json safely fall back."""
        self._require_ready()

        # Build explicit CRC-tampered case cleanly
        valid_ar = _make_signed_user_config_json(
            self.work / "dummy", language="ar", aspect_mode="16:9", shader_preset="ntsc_warm", muted=True
        )
        tampered_obj = json.loads(valid_ar)
        tampered_obj["crc32"] = "00000000" if tampered_obj["crc32"] != "00000000" else "11111111"
        corrupt_cases: tuple[tuple[str, bytes], ...] = (
            ("truncated_json", b'{"schema":"captain.classic.user_config.v1","language":"ar"'),
            ("empty_file", b""),
            ("trailing_junk", (valid_ar.strip() + " trailing_garbage").encode("utf-8")),
            ("crc_tampered", (json.dumps(tampered_obj, separators=(",", ":")) + "\n").encode("utf-8")),
            ("invalid_utf8", b'{"schema":"captain.classic.user_config.v1",\xff\xfe\x00bad}'),
            ("out_of_range_scale", valid_ar.replace('"window_scale":3', '"window_scale":99').encode("utf-8")),
        )

        for hname, exe in (("sdl", self.bins["sdl"]), ("win32", self.bins["win32"])):
            for cname, bad_payload in corrupt_cases:
                with self.subTest(host=hname, case=cname):
                    c_root = self.work / f"corrupt_{hname}_{cname}"
                    sdir = c_root / "saves"
                    sdir.mkdir(parents=True, exist_ok=True)
                    cfg_path = sdir / USER_CONFIG_FILENAME
                    bak_path = sdir / f"{USER_CONFIG_FILENAME}.bak"
                    cfg_path.write_bytes(bad_payload)

                    env_live = _isolated_host_env(c_root, build_dir=BUILD_DIR, sdl_dummy=False)
                    res = _close_live_host_cleanly(
                        [exe, self.pack_path, "--resume", self.save_path, "--save-dir", sdir, "--no-audio"],
                        cwd=c_root,
                        env=env_live,
                    )
                    self.assertEqual(
                        res["returncode"],
                        0,
                        f"{hname} crashed/failed on corrupt config ({cname}): {res['stderr']}",
                    )
                    self.assertTrue(
                        bak_path.is_file(),
                        f"{hname} did not preserve corrupt backup .bak for ({cname})",
                    )
                    self.assertEqual(
                        bak_path.read_bytes(),
                        bad_payload,
                        f"{hname} .bak bytes did not match original corrupt payload ({cname})",
                    )
                    recovered = _validate_user_config_file(cfg_path, expected_language="en")
                    self.assertEqual(recovered["aspect_mode"], "4:3")
                    self.assertEqual(recovered["window_scale"], 3)
                    self.assertEqual(recovered["shader_preset"], "crisp_pixel")
                    self.assertFalse(recovered["weather_physics_opt_in"])
                    self.assertFalse(recovered["muted"])

                    # Headless --render-check with corrupt file also exits 0 safely
                    cfg_path.write_bytes(bad_payload)
                    env_rc = _isolated_host_env(c_root, build_dir=BUILD_DIR, sdl_dummy=(hname == "sdl"))
                    bmp = c_root / f"rc_{hname}_{cname}.bmp"
                    _run_checked(
                        [
                            exe,
                            self.pack_path,
                            "--resume",
                            self.save_path,
                            "--save-dir",
                            sdir,
                            "--no-audio",
                            "--render-check",
                            bmp,
                        ],
                        cwd=c_root,
                        env=env_rc,
                    )
                    _verify_bmp(bmp)

        # Verify --first-run-self-check JSON parity across SDL2 and Win32
        sdl_sc = _run_checked(
            [self.bins["sdl"], "--first-run-self-check"],
            cwd=self.work,
            env=_isolated_host_env(self.work / "fr_sc_sdl", build_dir=BUILD_DIR, sdl_dummy=True),
        )
        win_sc = _run_checked(
            [self.bins["win32"], "--first-run-self-check"],
            cwd=self.work,
            env=_isolated_host_env(self.work / "fr_sc_win", build_dir=BUILD_DIR, sdl_dummy=False),
        )
        self.assertEqual(sdl_sc.stdout, win_sc.stdout, "--first-run-self-check drifted between SDL2 and Win32")
        fr_payload = json.loads(sdl_sc.stdout)
        self.assertTrue(fr_payload.get("all_checks_passed"), fr_payload)
        self.assertTrue(fr_payload.get("corruption_and_crc_fallback_ok"), fr_payload)
        self.assertTrue(fr_payload.get("atomic_save_load_ok"), fr_payload)

    def test_03_cli_flag_precedence_and_rule_isolation(self) -> None:
        """Explicit CLI flags override persisted config without mutating original match rules."""
        self._require_ready()

        hosts = (
            ("sdl", self.bins["sdl"], "--lang", (960, 720), (1280, 720)),
            ("win32", self.bins["win32"], "--language", (1200, 900), (1360, 765)),
        )
        for hname, exe, lang_flag, geom_4_3, geom_16_9 in hosts:
            with self.subTest(host=hname):
                p_root = self.work / f"precedence_{hname}"
                sdir = p_root / "saves"
                sdir.mkdir(parents=True, exist_ok=True)
                cfg_path = sdir / USER_CONFIG_FILENAME
                env_live = _isolated_host_env(p_root, build_dir=BUILD_DIR, sdl_dummy=False)

                # 1. Seed persisted Arabic 16:9 crt_scanlines preferences and boot WITHOUT CLI overrides
                cfg_path.write_text(
                    _make_signed_user_config_json(
                        sdir,
                        language="ar",
                        aspect_mode="16:9",
                        shader_preset="crt_scanlines",
                        muted=False,
                        weather_physics_opt_in=False,
                        first_run_completed=True,
                    ),
                    encoding="utf-8",
                )
                port_base = _reserve_loopback_port()
                res_base = _close_live_host_cleanly(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        "--supervisory-port",
                        str(port_base),
                    ],
                    cwd=p_root,
                    env=env_live,
                    supervisory_port=port_base,
                )
                self.assertEqual(res_base["returncode"], 0, res_base["stderr"])
                self.assertTrue(res_base["ping"]["original_rules_locked"])
                self.assertTrue(res_base["locked_mutations_rejected"])
                self.assertTrue(res_base["windows"], f"{hname} created no window")
                _hwnd, base_title, (base_w, base_h) = res_base["windows"][0]
                if hname == "sdl":
                    self.assertEqual((base_w, base_h), (1280, 720))
                else:
                    self.assertIn("\u0627\u0644\u0643\u0627\u0628\u062a\u0646 \u0645\u0627\u062c\u062f", base_title)
                    self.assertGreater(base_w * 10 // max(1, base_h), 15)  # 16:9 wide aspect
                _validate_user_config_file(cfg_path, expected_language="ar")

                # 2. Re-seed ar/16:9/crt_scanlines/muted=True and launch WITH CLI overrides
                cfg_path.write_text(
                    _make_signed_user_config_json(
                        sdir,
                        language="ar",
                        aspect_mode="16:9",
                        shader_preset="crt_scanlines",
                        muted=True,
                        weather_physics_opt_in=False,
                        first_run_completed=True,
                    ),
                    encoding="utf-8",
                )
                port_ovr = _reserve_loopback_port()
                res_ovr = _close_live_host_cleanly(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        lang_flag,
                        "ja",
                        "--aspect",
                        "4:3",
                        "--shader",
                        "ntsc_warm",
                        "--difficulty",
                        "original",
                        "--no-audio",
                        "--supervisory-port",
                        str(port_ovr),
                    ],
                    cwd=p_root,
                    env=env_live,
                    supervisory_port=port_ovr,
                )
                self.assertEqual(res_ovr["returncode"], 0, res_ovr["stderr"])
                self.assertTrue(res_ovr["ping"]["original_rules_locked"])
                self.assertTrue(res_ovr["telemetry"]["original_rules_locked"])
                self.assertTrue(res_ovr["locked_mutations_rejected"])
                self.assertTrue(res_ovr["windows"], f"{hname} override created no window")
                _hwnd, ovr_title, (ovr_w, ovr_h) = res_ovr["windows"][0]
                if hname == "sdl":
                    self.assertEqual((ovr_w, ovr_h), (960, 720))
                else:
                    self.assertIn("\u30ad\u30e3\u30d7\u30c6\u30f3\u7ffcII", ovr_title)
                    self.assertLess(ovr_w * 10 // max(1, ovr_h), 15)  # 4:3 aspect
                persisted_ovr = _validate_user_config_file(cfg_path, expected_language="ja")
                self.assertEqual(persisted_ovr["shader_preset"], "crt_scanlines")

                # 3. Verify --render-check honors --aspect, --shader, --difficulty original, --no-audio, --lang ja
                env_rc = _isolated_host_env(p_root, build_dir=BUILD_DIR, sdl_dummy=(hname == "sdl"))
                bmp_4_3 = p_root / f"{hname}_ovr_4_3.bmp"
                bmp_16_9 = p_root / f"{hname}_ovr_16_9.bmp"
                bmp_crisp = p_root / f"{hname}_ovr_crisp.bmp"
                _run_checked(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        lang_flag,
                        "ja",
                        "--aspect",
                        "4:3",
                        "--shader",
                        "ntsc_warm",
                        "--difficulty",
                        "original",
                        "--no-audio",
                        "--render-check",
                        bmp_4_3,
                    ],
                    cwd=p_root,
                    env=env_rc,
                )
                _run_checked(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        lang_flag,
                        "ja",
                        "--aspect",
                        "16:9",
                        "--shader",
                        "ntsc_warm",
                        "--difficulty",
                        "original",
                        "--no-audio",
                        "--render-check",
                        bmp_16_9,
                    ],
                    cwd=p_root,
                    env=env_rc,
                )
                _run_checked(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--save-dir",
                        sdir,
                        lang_flag,
                        "ja",
                        "--aspect",
                        "4:3",
                        "--shader",
                        "crisp_pixel",
                        "--difficulty",
                        "original",
                        "--no-audio",
                        "--render-check",
                        bmp_crisp,
                    ],
                    cwd=p_root,
                    env=env_rc,
                )
                h_ntsc_43 = _verify_bmp(bmp_4_3, geom_4_3)
                _verify_bmp(bmp_16_9, geom_16_9)
                h_crisp_43 = _verify_bmp(bmp_crisp, geom_4_3)
                self.assertNotEqual(h_ntsc_43, h_crisp_43)

    def test_04_trilingual_ar_rtl_en_ja_parity(self) -> None:
        """Trilingual AR RTL / EN / JA render distinction + byte-identical --self-check-all parity."""
        self._require_ready()

        # 1. Byte-identical --self-check-all JSON across SDL2 and Win32
        sdl_env = _isolated_host_env(self.work / "sc_sdl", build_dir=BUILD_DIR, sdl_dummy=True)
        win_env = _isolated_host_env(self.work / "sc_win", build_dir=BUILD_DIR, sdl_dummy=False)
        sdl_all = _run_checked([self.bins["sdl"], "--self-check-all"], cwd=REPO_ROOT, env=sdl_env)
        win_all = _run_checked([self.bins["win32"], "--self-check-all"], cwd=REPO_ROOT, env=win_env)
        self.assertEqual(
            sdl_all.stdout,
            win_all.stdout,
            "SDL2 and Win32 --self-check-all JSON outputs were not byte-identical",
        )
        sdl_menu = _run_checked([self.bins["sdl"], "--sp-menu-self-check"], cwd=REPO_ROOT, env=sdl_env)
        win_menu = _run_checked([self.bins["win32"], "--sp-menu-self-check"], cwd=REPO_ROOT, env=win_env)
        self.assertEqual(
            sdl_menu.stdout,
            win_menu.stdout,
            "SDL2 and Win32 --sp-menu-self-check JSON outputs were not byte-identical",
        )
        menu_payload = json.loads(sdl_menu.stdout)
        self.assertTrue(menu_payload.get("all_checks_passed"), menu_payload)
        self.assertTrue(menu_payload.get("trilingual_cards_ok"), menu_payload)
        self.assertTrue(menu_payload.get("back_nav_contract_ok"), menu_payload)
        payload = json.loads(sdl_all.stdout)
        self.assertTrue(payload.get("all_checks_passed"), payload)
        self.assertTrue(payload.get("unified_digest"), payload)
        for key, passed in payload.get("checks_passed", {}).items():
            self.assertTrue(passed, f"--self-check-all subcheck '{key}' failed")
        self.assertEqual(payload["ui_layout"]["rtl_mirror_violation_count"], 0)
        self.assertGreater(payload["dub"]["ar_rtl_shaped_subtitles"], 0)
        self.assertEqual(payload["story"]["missing_ar_count"], 0)
        self.assertEqual(payload["story"]["missing_en_count"], 0)
        self.assertEqual(payload["story"]["missing_ja_count"], 0)

        # 2. Pairwise-distinct deterministic BMP renders across ar / en / ja on both hosts
        hosts = (
            ("sdl", self.bins["sdl"], "--lang", sdl_env, (960, 720)),
            ("win32", self.bins["win32"], "--language", win_env, (1200, 760)),
        )
        for hname, exe, lang_flag, env, geom in hosts:
            for mode_name, extra in (
                ("story_preview", ["--mod-pack", str(self.mod_kit), "--story-preview"]),
                ("frontend", ["--mod-pack", str(self.mod_kit), "--frontend"]),
            ):
                hashes: dict[str, str] = {}
                for lang in LANGUAGES:
                    with self.subTest(host=hname, mode=mode_name, lang=lang):
                        b1 = self.work / f"trilingual_{hname}_{mode_name}_{lang}_1.bmp"
                        b2 = self.work / f"trilingual_{hname}_{mode_name}_{lang}_2.bmp"
                        base = [
                            exe,
                            self.pack_path,
                            "--resume",
                            self.save_path,
                            *extra,
                            lang_flag,
                            lang,
                            "--no-audio",
                        ]
                        _run_checked([*base, "--render-check", b1], cwd=REPO_ROOT, env=env)
                        _run_checked([*base, "--render-check", b2], cwd=REPO_ROOT, env=env)
                        d1 = _verify_bmp(b1, geom)
                        d2 = _verify_bmp(b2, geom)
                        self.assertEqual(d1, d2, f"{hname} {mode_name} lang={lang} render non-deterministic")
                        hashes[lang] = d1
                self.assertEqual(
                    len(set(hashes.values())),
                    len(LANGUAGES),
                    f"{hname} {mode_name} AR/EN/JA renders collided: {hashes}",
                )

    def test_05_deterministic_original_difficulty_invariance(self) -> None:
        """Persisted/CLI visual settings (shader, lang) never perturb Classic Original sim or replay."""
        self._require_ready()

        # 1. Verify captain-match-lab simulation checkpoint determinism
        sim_a = self.work / "sim_a.cmjmatch"
        sim_b = self.work / "sim_b.cmjmatch"
        _run_checked([self.bins["match_lab"], self.pack_path, self.sess_path, "--demo", "3", "10", "--save", sim_a], cwd=self.work)
        _run_checked([self.bins["match_lab"], self.pack_path, self.sess_path, "--demo", "3", "10", "--save", sim_b], cwd=self.work)
        self.assertEqual(_sha256_file(sim_a), _sha256_file(sim_b), "Match lab demo simulation non-deterministic")

        # Run C++ recording/replay determinism suite if compiled
        rec_tests = BUILD_DIR / _exe_name("classic-recording-tests")
        if rec_tests.is_file():
            _run_checked([rec_tests], cwd=self.work)

        # 2. Live host recording + supervisory telemetry invariance across visual settings under --difficulty original
        hosts = (
            ("sdl", self.bins["sdl"], "--lang", (960, 720)),
            ("win32", self.bins["win32"], "--language", (1200, 760)),
        )
        visual_variants = (
            ("en_crisp", "en", "crisp_pixel"),
            ("ar_crt", "ar", "crt_scanlines"),
            ("ja_ntsc", "ja", "ntsc_warm"),
        )
        all_rec_hashes: list[tuple[str, str, str]] = []
        for hname, exe, lang_flag, geom in hosts:
            host_rec_hashes: dict[str, dict[str, str]] = {}
            last_rec_dir: Optional[Path] = None
            for vtag, lang, shader in visual_variants:
                with self.subTest(host=hname, variant=vtag):
                    v_root = self.work / f"orig_inv_{hname}_{vtag}"
                    sdir = v_root / "saves"
                    sdir.mkdir(parents=True, exist_ok=True)
                    (sdir / USER_CONFIG_FILENAME).write_text(
                        _make_signed_user_config_json(
                            sdir,
                            language=lang,
                            aspect_mode="4:3",
                            shader_preset=shader,
                            muted=True,
                            weather_physics_opt_in=False,
                            first_run_completed=True,
                        ),
                        encoding="utf-8",
                    )
                    rec_dir = v_root / "recording"
                    last_rec_dir = rec_dir
                    port = _reserve_loopback_port()
                    env_live = _isolated_host_env(v_root, build_dir=BUILD_DIR, sdl_dummy=False)
                    res = _close_live_host_cleanly(
                        [
                            exe,
                            self.pack_path,
                            "--resume",
                            self.save_path,
                            "--save-dir",
                            sdir,
                            "--difficulty",
                            "original",
                            lang_flag,
                            lang,
                            "--shader",
                            shader,
                            "--no-audio",
                            "--record",
                            rec_dir,
                            "--supervisory-port",
                            str(port),
                        ],
                        cwd=v_root,
                        env=env_live,
                        supervisory_port=port,
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])
                    self.assertTrue(res["ping"]["original_rules_locked"])
                    self.assertTrue(res["locked_mutations_rejected"])
                    diag = res["telemetry"]["rule_diagnostics"]
                    self.assertEqual(diag["total_rule_fires"], 0)
                    self.assertEqual(diag["shader_morph_triggers"], 0)
                    self.assertEqual(diag["ambient_rig_transitions"], 0)
                    self.assertEqual(diag["hd2d_camera_triggers"], 0)

                    self.assertEqual((rec_dir / "recording.rules").read_text(encoding="utf-8"), "CMJREPLAY1\n2\n")
                    host_rec_hashes[vtag] = {
                        "start": _sha256_file(rec_dir / "start.cmjmatch"),
                        "end": _sha256_file(rec_dir / "end.cmjmatch"),
                        "inputs": _sha256_file(rec_dir / "inputs.tsv"),
                    }
                    all_rec_hashes.append(
                        (
                            host_rec_hashes[vtag]["start"],
                            host_rec_hashes[vtag]["end"],
                            host_rec_hashes[vtag]["inputs"],
                        )
                    )

            # Visual settings must NOT alter recorded start/end simulation state or inputs
            self.assertEqual(len({tuple(sorted(v.items())) for v in host_rec_hashes.values()}), 1, host_rec_hashes)

            # 3. Replay recorded match via --watch and compare --difficulty original vs default render parity
            assert last_rec_dir is not None
            env_rc = _isolated_host_env(self.work / f"watch_{hname}", build_dir=BUILD_DIR, sdl_dummy=(hname == "sdl"))
            for lang in LANGUAGES:
                w1 = self.work / f"watch_{hname}_{lang}_1.bmp"
                w2 = self.work / f"watch_{hname}_{lang}_2.bmp"
                watch_cmd = [
                    exe,
                    self.pack_path,
                    "--watch",
                    last_rec_dir,
                    lang_flag,
                    lang,
                    "--no-audio",
                ]
                _run_checked([*watch_cmd, "--render-check", w1], cwd=self.work, env=env_rc)
                _run_checked([*watch_cmd, "--render-check", w2], cwd=self.work, env=env_rc)
                self.assertEqual(_verify_bmp(w1, geom), _verify_bmp(w2, geom))

                b_def = self.work / f"orig_def_{hname}_{lang}.bmp"
                b_org = self.work / f"orig_exp_{hname}_{lang}.bmp"
                _run_checked(
                    [exe, self.pack_path, "--resume", self.save_path, lang_flag, lang, "--no-audio", "--render-check", b_def],
                    cwd=self.work,
                    env=env_rc,
                )
                _run_checked(
                    [
                        exe,
                        self.pack_path,
                        "--resume",
                        self.save_path,
                        "--difficulty",
                        "original",
                        lang_flag,
                        lang,
                        "--no-audio",
                        "--render-check",
                        b_org,
                    ],
                    cwd=self.work,
                    env=env_rc,
                )
                self.assertEqual(
                    _verify_bmp(b_def, geom),
                    _verify_bmp(b_org, geom),
                    f"{hname} --difficulty original altered default render frame ({lang})",
                )

        # Cross-host SDL2 vs Win32 simulation invariance on identical resume checkpoint
        self.assertEqual(len(set(all_rec_hashes)), 1, f"Recording outputs diverged: {all_rec_hashes}")

    def test_06_captain_build_dir_and_language_switching_persistence(self) -> None:
        """CAPTAIN_BUILD_DIR resolution + sequential EN->AR->JA->EN persisted language switching."""
        # 1. Verify _resolve_build_dir handles unset, empty, relative, and absolute CAPTAIN_BUILD_DIR cleanly.
        default_dir = (REPO_ROOT / "build" / "task013-msvc-final").resolve()
        self.assertEqual(_resolve_build_dir(env={}), default_dir)
        self.assertEqual(_resolve_build_dir(env={"CAPTAIN_BUILD_DIR": "   "}), default_dir)
        self.assertEqual(
            _resolve_build_dir(env={"CAPTAIN_BUILD_DIR": "build/custom-candidate"}),
            (REPO_ROOT / "build" / "custom-candidate").resolve(),
        )
        self.assertEqual(_resolve_build_dir(env={"CAPTAIN_BUILD_DIR": str(BUILD_DIR)}), BUILD_DIR)

        self._require_ready()

        # 2. Sequential persisted language switching EN -> AR -> JA -> EN across live SDL2 & Win32 hosts
        expected_win32_titles = {
            "en": "Captain Majid",
            "ar": "\u0627\u0644\u0643\u0627\u0628\u062a\u0646 \u0645\u0627\u062c\u062f",
            "ja": "\u30ad\u30e3\u30d7\u30c6\u30f3\u7ffcII",
        }
        for hname, exe in (("sdl", self.bins["sdl"]), ("win32", self.bins["win32"])):
            l_root = self.work / f"lang_switch_{hname}"
            sdir = l_root / "saves"
            sdir.mkdir(parents=True, exist_ok=True)
            cfg_path = sdir / USER_CONFIG_FILENAME
            env_live = _isolated_host_env(l_root, build_dir=BUILD_DIR, sdl_dummy=False)
            seen_titles: dict[str, str] = {}
            for lang in ("en", "ar", "ja", "en"):
                with self.subTest(host=hname, lang=lang):
                    cfg_path.write_text(
                        _make_signed_user_config_json(
                            sdir,
                            language=lang,
                            window_scale=2,
                            aspect_mode="4:3",
                            master_volume=70,
                            bgm_volume=55,
                            sfx_volume=80,
                            muted=False,
                            shader_preset="crisp_pixel",
                            weather_physics_opt_in=False,
                            first_run_completed=True,
                        ),
                        encoding="utf-8",
                    )
                    res = _close_live_host_cleanly(
                        [exe, self.pack_path, "--resume", self.save_path, "--save-dir", sdir],
                        cwd=l_root,
                        env=env_live,
                    )
                    self.assertEqual(res["returncode"], 0, f"{hname} lang={lang} failed: {res['stderr']}")
                    self.assertTrue(res["windows"], f"{hname} lang={lang} created no window")
                    _hwnd, title, _geom = res["windows"][0]
                    seen_titles[lang] = title
                    if hname == "win32":
                        self.assertIn(expected_win32_titles[lang], title)
                    persisted = _validate_user_config_file(cfg_path, expected_language=lang)
                    self.assertEqual(persisted["window_scale"], 2)
                    self.assertEqual(persisted["bgm_volume"], 55)
            if hname == "win32":
                self.assertEqual(len(set(seen_titles.values())), 3, f"{hname} titles did not vary: {seen_titles}")


def main(argv: Optional[Sequence[str]] = None) -> int:
    global BUILD_DIR
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=None,
        help="Path to compiled Classic build directory (default: CAPTAIN_BUILD_DIR or build/task013-msvc-final)",
    )
    args, remaining = parser.parse_known_args(argv)
    BUILD_DIR = _resolve_build_dir(args.build_dir)
    os.environ["CAPTAIN_BUILD_DIR"] = str(BUILD_DIR)

    _bins, missing = _resolve_binaries(BUILD_DIR)
    if missing:
        print(f"SKIPPED: Host/fixture binaries absent in {BUILD_DIR}: {', '.join(missing)}")
        return 0

    started = time.monotonic()
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SinglePlayerPcE2ESoakTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    elapsed = time.monotonic() - started
    if result.wasSuccessful():
        print(
            f"ALL OK: pc_single_player_e2e_soak passed in {elapsed:.2f}s "
            f"(tests={result.testsRun}, skipped={len(result.skipped)}, build_dir={BUILD_DIR})"
        )
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
