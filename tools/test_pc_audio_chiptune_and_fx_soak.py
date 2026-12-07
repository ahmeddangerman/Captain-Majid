#!/usr/bin/env python3
"""Vanilla + Rebirth Engine Audio, Weather Ambience & Choreography Dual-Host Verification Suite.

Exercises BOTH `captain-classic-sdl` and `captain-match-window` (plus compiled C++ audio,
chiptune, choreography, timeline, mixer, shader, trigger, and weather unit binaries when present
in `--build-dir`) strictly inside isolated temporary sandboxes (zero writes in repository root):
  1. Byte-identical dual-host self-check JSON parity across SDL2 & Win32 for:
     `--chiptune-self-check`, `--audio-director-self-check`, `--anim-timeline-self-check`,
     `--weather-self-check`, `--dub-self-check`, `--self-check-all`, `--audio-pack-self-check`
     (default & `examples/classic_mod_kit/audio_pack`), and `--story-self-check` (default,
     `examples/classic_mod_kit`, and `examples/rebirth_showcase_kit`).
  2. Compiled C++ audio/chiptune/choreography/timeline/mixer/weather unit binaries when present in
     `--build-dir`.
  3. Deterministic dual-host `--render-check` verification across `examples/classic_mod_kit` and
     `examples/rebirth_showcase_kit` with `--renderer sw|gl` and `--weather-physics`, including
     weather report, boss-moment, duel cut-in, `--preview-cutin-beat`, and trilingual
     AR(RTL)/EN/JA story previews.
  4. `--difficulty original --renderer sw` lockout parity (`original_rules_locked == True`,
     `-32001` supervisory mutation rejection, zero rule diagnostics triggers, and deterministic
     BMP digests) contrasted against unlocked Rebirth mode (`--difficulty story`).
  5. Deterministic headless rendering across weather modes (`clear`, `rain`/`stadium_rain`,
     `snow`/`stadium_snow`, `fog`/`fog_derby`) and languages (`ar`, `en`, `ja`) on both SDL2
     and Win32 while keeping `--difficulty original` byte-identical.
  6. Live audio/chiptune + supervisory weather/showcase FX telemetry parity across SDL2 & Win32
     without `--no-audio` (using `SDL_AUDIODRIVER=dummy` on SDL2) and across languages/modes.
  7. Clean Windows temporary directory cleanup (zero file lock leaks) and `CAPTAIN_BUILD_DIR` +
     relative `--build-dir` resolution.

Runnable both via:
  python -m unittest tools.test_pc_audio_chiptune_and_fx_soak -v
  python tools/test_pc_audio_chiptune_and_fx_soak.py --build-dir build/task013-msvc-final
"""

from __future__ import annotations

import argparse
from contextlib import contextmanager
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Any, Callable, Iterator, Mapping, Optional, Sequence
import unittest

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import test_pc_single_player_e2e_soak as e2e  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402


STANDALONE_SELF_CHECK_FLAGS = (
    "--chiptune-self-check",
    "--audio-director-self-check",
    "--anim-timeline-self-check",
    "--weather-self-check",
)

EXTENDED_PARITY_SELF_CHECK_FLAGS = (
    "--dub-self-check",
    "--self-check-all",
)

WEATHER_MODE_PAIRS: tuple[tuple[str, str], ...] = (
    ("clear", "clear"),
    ("rain", "stadium_rain"),
    ("snow", "stadium_snow"),
    ("fog", "fog_derby"),
)

LANGUAGES: tuple[str, ...] = ("ar", "en", "ja")

CUTIN_BEAT_MODES: tuple[str, ...] = (
    "shot_windup",
    "keeper_duel",
    "special_shot",
    "goal_celebration",
)

CORE_CPP_TEST_STEM_GROUPS: tuple[tuple[str, ...], ...] = (
    ("classic-audio-director-tests", "classic-match-audio-director-tests"),
    ("classic-chiptune-sequencer-tests",),
    ("classic-cinematic-choreography-tests",),
    ("classic-sprite-animation-timeline-tests",),
)

COMPANION_CPP_TEST_STEM_GROUPS: tuple[tuple[str, ...], ...] = (
    ("classic-chiptune-host-bridge-tests",),
    ("classic-choreo-host-bridge-tests",),
    ("classic-host-audio-chiptune-tests",),
    ("classic-match-weather-cycle-tests",),
    ("classic-agy-audio-mixer-tests",),
    ("classic-agy-shader-presets-tests",),
    ("classic-agy-event-triggers-tests",),
    ("classic-host-sp-runtime-tests",),
)


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _git_common_repo_root() -> Optional[Path]:
    """Return the main repository root when running from a linked git worktree."""
    try:
        proc = subprocess.run(
            ["git", "rev-parse", "--git-common-dir"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=5,
        )
    except Exception:
        return None
    if proc.returncode != 0:
        return None
    raw = proc.stdout.strip()
    if not raw:
        return None
    common = Path(raw)
    if not common.is_absolute():
        common = (REPO_ROOT / common).resolve()
    else:
        common = common.resolve()
    return common.parent if common.name == ".git" else None


def _resolve_build_dir(
    raw_path: Optional[Path] = None,
    env: Optional[Mapping[str, str]] = None,
) -> Path:
    """Resolve explicit or default build directory, supporting linked git worktrees."""
    env_map = os.environ if env is None else env
    if raw_path is None:
        env_dir = env_map.get("CAPTAIN_BUILD_DIR", "").strip()
        candidate = Path(env_dir) if env_dir else (Path("build") / "task013-msvc-final")
    else:
        candidate = raw_path

    if candidate.is_absolute():
        return candidate.resolve()

    for base in (Path.cwd(), REPO_ROOT):
        probe = (base / candidate).resolve()
        if probe.is_dir():
            return probe

    common_root = _git_common_repo_root()
    if common_root is not None:
        probe = (common_root / candidate).resolve()
        if probe.is_dir():
            return probe

    return (REPO_ROOT / candidate).resolve()


def _cleanup_dir_strict(path: Path) -> None:
    """Remove a directory tree and assert zero Windows file-lock leaks."""
    last_err: BaseException | None = None
    for attempt in range(20):
        try:
            if path.exists():
                shutil.rmtree(path)
            last_err = None
            break
        except (PermissionError, OSError) as exc:
            last_err = exc
            time.sleep(0.05 * (attempt + 1))
    if last_err is not None:
        raise AssertionError(f"Temp directory cleanup leaked lock on {path}: {last_err}") from last_err
    if path.exists():
        raise AssertionError(f"Temp directory still exists after cleanup: {path}")


@contextmanager
def _clean_temp_dir(prefix: str = "captain_audio_fx_soak_") -> Iterator[Path]:
    """Create an isolated temporary directory and enforce zero file-lock leaks on exit."""
    td = Path(tempfile.mkdtemp(prefix=prefix))
    try:
        yield td
    finally:
        _cleanup_dir_strict(td)


def _resolve_host_binaries(build_dir: Path) -> tuple[dict[str, Path], list[str]]:
    """Locate required SDL2 and Win32 host executables in build_dir."""
    required = {
        "sdl": build_dir / _exe_name("captain-classic-sdl"),
        "win32": build_dir / _exe_name("captain-match-window"),
    }
    if not build_dir.is_dir():
        return required, list(required.keys())
    missing = [name for name, path in required.items() if not path.is_file()]
    return required, missing


def _find_first_binary(build_dir: Path, stems: Sequence[str]) -> Optional[Path]:
    """Return the first existing executable matching any candidate stem."""
    for stem in stems:
        cand = build_dir / _exe_name(stem)
        if cand.is_file():
            return cand
    return None


def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _verify_bmp_digest(path: Path, expected_geom: Optional[tuple[int, int]] = None) -> str:
    w, h, nbytes = offline.verify_bmp(path)
    if expected_geom is not None and (w, h) != expected_geom:
        raise AssertionError(
            f"Unexpected BMP geometry {w}x{h} (expected {expected_geom[0]}x{expected_geom[1]}), "
            f"size={nbytes}: {path}"
        )
    return _sha256_file(path)


def _run_checked(
    cmd: Sequence[object],
    *,
    cwd: Path,
    env: Optional[dict[str, str]] = None,
    timeout: int = 30,
) -> subprocess.CompletedProcess[str]:
    return e2e._run_checked(cmd, cwd=cwd, env=env, timeout=timeout)


def _close_process_cleanly(proc: subprocess.Popen[str], timeout_s: float = 10.0) -> tuple[str, str]:
    """Request clean window exit on Win32/SDL2 hosts and fall back to terminate on timeout."""
    deadline = time.monotonic() + timeout_s
    if os.name == "nt":
        user32 = ctypes.windll.user32
        wm_close = 0x0010
        posted = False
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                break
            all_hwnds = e2e._find_windows_for_pid(proc.pid)
            non_ime = [
                w
                for w in all_hwnds
                if w[1]
                and w[1] not in ("Default IME", "MSCTFIME UI", "Captain GL 3.3 Core Context")
                and w[2][0] > 0
                and w[2][1] > 0
            ]
            if non_ime:
                if not posted:
                    time.sleep(0.06)
                    for hwnd, _title, _geom in non_ime:
                        user32.PostMessageW(hwnd, wm_close, 0, 0)
                    posted = True
            time.sleep(0.04)
        if proc.poll() is None:
            proc.terminate()
    else:
        time.sleep(0.15)
        proc.terminate()

    remaining = max(1.0, deadline - time.monotonic())
    try:
        return proc.communicate(timeout=remaining)
    except subprocess.TimeoutExpired:
        proc.kill()
        return proc.communicate(timeout=2.0)


def _run_live_supervisory_session(
    cmd: Sequence[object],
    *,
    cwd: Path,
    env: dict[str, str],
    supervisory_port: int,
    callback: Callable[[studio.LiveEngineSupervisorClient, dict[str, Any]], None],
    timeout_s: float = 12.0,
) -> dict[str, Any]:
    """Launch a live host, run supervisory RPC assertions via callback, and close cleanly."""
    proc = subprocess.Popen(
        [str(x) for x in cmd],
        cwd=str(cwd),
        env=env,
        startupinfo=e2e._win32_hidden_startupinfo(),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    ping: dict[str, Any] = {}
    client = studio.LiveEngineSupervisorClient()
    connected = False
    try:
        deadline = time.monotonic() + timeout_s
        last_err: Optional[Exception] = None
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
        callback(client, ping)
    finally:
        if connected:
            try:
                client.disconnect()
            except Exception:
                pass
        stdout, stderr = _close_process_cleanly(proc, timeout_s=timeout_s)
    return {
        "returncode": proc.returncode,
        "stdout": stdout,
        "stderr": stderr,
        "ping": ping,
    }


def _validate_self_check_payload(flag: str, payload: dict[str, Any]) -> None:
    """Validate structural invariants on each host self-check JSON payload."""
    if flag != "--audio-pack-self-check" and not payload.get("all_checks_passed", False):
        raise AssertionError(f"{flag} reported all_checks_passed=false: {payload}")

    if flag == "--chiptune-self-check":
        if payload.get("schema") != "captain.classic.chiptune_self_check.v1":
            raise AssertionError(f"Unexpected chiptune schema: {payload.get('schema')}")
        expected_eq = (
            ("stage_count", 34),
            ("stage_theme_valid_count", 34),
            ("theme_count", 12),
            ("themes_rendered_nonzero", 12),
            ("sfx_cue_count", 16),
            ("sfx_cues_nonzero", 16),
            ("stinger_count", 6),
            ("stingers_nonzero", 6),
            ("event_count", 21),
            ("events_with_output", 21),
        )
        for key, expected in expected_eq:
            if payload.get(key) != expected:
                raise AssertionError(f"--chiptune-self-check {key}={payload.get(key)} != {expected}")
        for bkey in (
            "peak_limit_valid",
            "deterministic_pcm_match",
            "stage_mapping_ok",
            "ducking_ok",
            "slow_mo_ok",
            "pause_scrub_ok",
            "custom_pack_mask_ok",
            "custom_pack_fallback_ok",
            "live_default_active_ok",
            "no_audio_silence_ok",
        ):
            if not payload.get(bkey, False):
                raise AssertionError(f"--chiptune-self-check {bkey} was false")
        if int(payload.get("peak_pcm_abs", 0)) <= 0:
            raise AssertionError(f"--chiptune-self-check peak_pcm_abs <= 0: {payload}")
        if int(payload.get("custom_pack_track_mask", 0)) <= 0:
            raise AssertionError(f"--chiptune-self-check custom_pack_track_mask <= 0: {payload}")
        for dkey in (
            "stage_bgm_digest",
            "sfx_digest",
            "stinger_digest",
            "event_digest",
            "ducking_digest",
            "custom_pack_digest",
            "pcm_digest",
        ):
            if not payload.get(dkey):
                raise AssertionError(f"--chiptune-self-check missing {dkey}")

    elif flag == "--audio-director-self-check":
        if payload.get("schema") != "captain.classic.audio_director_self_check.v1":
            raise AssertionError(f"Unexpected audio-director schema: {payload.get('schema')}")
        if int(payload.get("events_checked", 0)) < 13 or int(payload.get("weather_cues_checked", 0)) < 5:
            raise AssertionError(f"Unexpected audio-director counts: {payload}")
        for bkey in ("events_ok", "weather_ok", "ducking_ok", "cooldown_ok", "hotplug_ok", "json_mod_ok"):
            if not payload.get(bkey, False):
                raise AssertionError(f"--audio-director-self-check {bkey} was false")
        if not payload.get("digest"):
            raise AssertionError("--audio-director-self-check missing digest")

    elif flag == "--anim-timeline-self-check":
        if payload.get("schema") != "captain.classic.anim_timeline_self_check.v1":
            raise AssertionError(f"Unexpected anim-timeline schema: {payload.get('schema')}")
        for bkey in ("roundtrip_ok", "bounds_reject_ok", "interp_q12_ok", "hitstop_flip_spin_ok", "cutin_beats_ok"):
            if not payload.get(bkey, False):
                raise AssertionError(f"--anim-timeline-self-check {bkey} was false")
        if int(payload.get("sheets", 0)) < 1 or int(payload.get("clips", 0)) < 2 or int(payload.get("timelines", 0)) < 1:
            raise AssertionError(f"Unexpected anim-timeline counts: {payload}")
        if not payload.get("digest"):
            raise AssertionError("--anim-timeline-self-check missing digest")

    elif flag == "--weather-self-check":
        if payload.get("schema") != "captain.classic.weather_cycle_self_check.v1":
            raise AssertionError(f"Unexpected weather schema: {payload.get('schema')}")
        if payload.get("stages_checked") != 34 or payload.get("languages_checked") != 3:
            raise AssertionError(f"Unexpected weather counts: {payload}")
        for bkey in (
            "stages_ok",
            "trilingual_ok",
            "day_night_ok",
            "classic_original_identity_verified",
            "wet_physics_bounds_verified",
            "external_mod_json_verified",
        ):
            if not payload.get(bkey, False):
                raise AssertionError(f"--weather-self-check {bkey} was false")
        cards = payload.get("sample_stage4_cards", {})
        if set(cards.keys()) != {"en", "ar", "ja"}:
            raise AssertionError(f"--weather-self-check missing trilingual stage4 cards: {cards}")
        if not cards.get("ar", {}).get("right_to_left", False):
            raise AssertionError("--weather-self-check AR card must have right_to_left=true")
        if cards.get("en", {}).get("right_to_left", True) or cards.get("ja", {}).get("right_to_left", True):
            raise AssertionError("--weather-self-check EN/JA cards must have right_to_left=false")
        if len({cards[k].get("header_title", "") for k in ("en", "ar", "ja")}) != 3:
            raise AssertionError(f"--weather-self-check stage4 card titles collided: {cards}")
        night_phys = payload.get("sample_stage34_night", {}).get("physics", {})
        if (
            night_phys.get("active", True) is not False
            or night_phys.get("ball_friction_q12") != 4096
            or night_phys.get("pass_drag_q12") != 4096
            or night_phys.get("stamina_drain_q12") != 4096
            or night_phys.get("keeper_slip_penalty") != 0
        ):
            raise AssertionError(f"--weather-self-check stage34 clear night must keep Q12 identity physics: {night_phys}")
        if not payload.get("digest"):
            raise AssertionError("--weather-self-check missing digest")

    elif flag == "--dub-self-check":
        if payload.get("schema") != "captain.classic.dub_self_check.v1":
            raise AssertionError(f"Unexpected dub schema: {payload.get('schema')}")
        if int(payload.get("ar_rtl_shaped_subtitles", 0)) <= 0:
            raise AssertionError(f"--dub-self-check ar_rtl_shaped_subtitles <= 0: {payload}")
        if int(payload.get("missing_subtitle_count", -1)) != 0:
            raise AssertionError(f"--dub-self-check missing_subtitle_count != 0: {payload}")
        if not payload.get("dub_digest"):
            raise AssertionError("--dub-self-check missing dub_digest")

    elif flag == "--self-check-all":
        if payload.get("schema") != "captain.classic.all_self_checks.v1":
            raise AssertionError(f"Unexpected self-check-all schema: {payload.get('schema')}")
        cp = payload.get("checks_passed", {})
        for key in ("audio_pack", "mod_pack", "story", "dub", "audio_director", "anim_timeline"):
            if not cp.get(key, False):
                raise AssertionError(f"--self-check-all checks_passed[{key}] was false")
        if not payload.get("unified_digest"):
            raise AssertionError("--self-check-all missing unified_digest")

    elif flag == "--audio-pack-self-check":
        if int(payload.get("total_cue_count", 0)) < 26:
            raise AssertionError(f"--audio-pack-self-check unexpected cue count: {payload}")
        if int(payload.get("unresolved_cue_count", -1)) != 0:
            raise AssertionError(f"--audio-pack-self-check unresolved cues != 0: {payload}")
        if not payload.get("peak_limit_valid", False) or not payload.get("deterministic_pcm_match", False):
            raise AssertionError(f"--audio-pack-self-check invalid PCM invariants: {payload}")
        if not payload.get("pcm_digest"):
            raise AssertionError("--audio-pack-self-check missing pcm_digest")

    elif flag == "--story-self-check":
        if not payload.get("script_valid", False):
            raise AssertionError(f"--story-self-check script_valid=false: {payload}")
        if payload.get("stage_count") != 34 or payload.get("covered_stage_count") != 34:
            raise AssertionError(f"--story-self-check stage coverage mismatch: {payload}")
        for zero_key in ("invalid_expression_count", "missing_en_count", "missing_ar_count", "missing_ja_count"):
            if payload.get(zero_key) != 0:
                raise AssertionError(f"--story-self-check {zero_key} != 0: {payload}")
        if not payload.get("story_digest"):
            raise AssertionError("--story-self-check missing story_digest")


class VanillaAudioChiptuneAndFxSoakTests(unittest.TestCase):
    """Dual-host verification for audio, chiptune, weather ambience, choreography, and lockouts."""

    work: Path
    build_dir: Path
    bins: dict[str, Path]
    missing_bins: list[str]
    pack_path: Path
    dist_path: Path
    vel_path: Path
    classic_mod_kit: Path
    classic_audio_pack: Path
    rebirth_kit: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.work = Path(tempfile.mkdtemp(prefix="captain_audio_fx_soak_"))
        cls.build_dir = _resolve_build_dir(None)
        cls.bins, cls.missing_bins = _resolve_host_binaries(cls.build_dir)

        cls.pack_path = cls.work / "syn.cmjpack"
        cls.pack_path.write_bytes(e2e._build_synthetic_first_match_pack())
        cls.dist_path = cls.work / "syn.cmjpdist"
        cls.dist_path.write_bytes(e2e._build_synthetic_pass_distance())
        cls.vel_path = cls.work / "syn.cmjball"
        cls.vel_path.write_text(e2e._build_synthetic_ball_velocity(), encoding="utf-8")

        cls.classic_mod_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        cls.classic_audio_pack = cls.classic_mod_kit / "audio_pack"
        cls.rebirth_kit = REPO_ROOT / "examples" / "rebirth_showcase_kit"

    @classmethod
    def tearDownClass(cls) -> None:
        _cleanup_dir_strict(cls.work)

    def _require_hosts(self) -> None:
        if self.missing_bins:
            self.skipTest(f"Host binaries absent in {self.build_dir}: {', '.join(self.missing_bins)}")

    def _host_specs(
        self,
        *,
        sdl_dummy: bool = True,
        sdl_audio_dummy: Optional[bool] = None,
    ) -> tuple[tuple[str, Path, str, dict[str, str]], ...]:
        env_root = self.work / ("env_dummy" if sdl_dummy else "env_live")
        sdl_env = e2e._isolated_host_env(env_root / "sdl", build_dir=self.build_dir, sdl_dummy=sdl_dummy)
        if sdl_audio_dummy is True:
            sdl_env["SDL_AUDIODRIVER"] = "dummy"
        elif sdl_audio_dummy is False:
            sdl_env.pop("SDL_AUDIODRIVER", None)
        return (
            (
                "sdl",
                self.bins["sdl"],
                "--lang",
                sdl_env,
            ),
            (
                "win32",
                self.bins["win32"],
                "--language",
                e2e._isolated_host_env(env_root / "win32", build_dir=self.build_dir, sdl_dummy=False),
            ),
        )

    def _first_match_prefix(self, exe: Path) -> list[object]:
        return [
            exe,
            self.pack_path,
            "--first-match",
            "--distance",
            self.dist_path,
            "--velocity",
            self.vel_path,
            "--seed",
            "3",
        ]

    def test_01_dual_host_self_checks_byte_identical_parity(self) -> None:
        """SDL2 and Win32 hosts produce byte-identical JSON for audio, timeline, weather & story checks."""
        self._require_hosts()
        hosts = self._host_specs(sdl_dummy=True)
        sdl_exe, sdl_env = hosts[0][1], hosts[0][3]
        win_exe, win_env = hosts[1][1], hosts[1][3]

        standalone_payloads: dict[str, dict[str, Any]] = {}
        for flag in (*STANDALONE_SELF_CHECK_FLAGS, *EXTENDED_PARITY_SELF_CHECK_FLAGS):
            with self.subTest(mode="standalone", flag=flag):
                p_sdl = _run_checked([sdl_exe, flag], cwd=REPO_ROOT, env=sdl_env)
                p_win = _run_checked([win_exe, flag], cwd=REPO_ROOT, env=win_env)
                self.assertEqual(
                    p_sdl.stdout,
                    p_win.stdout,
                    f"SDL2 and Win32 {flag} stdout diverged",
                )
                payload = json.loads(p_sdl.stdout)
                _validate_self_check_payload(flag, payload)
                standalone_payloads[flag] = payload

        # Ensure composite --self-check-all embeds the exact audio_director & anim_timeline digests.
        all_payload = standalone_payloads["--self-check-all"]
        self.assertEqual(
            all_payload["audio_director"]["digest"],
            standalone_payloads["--audio-director-self-check"]["digest"],
        )
        self.assertEqual(
            all_payload["anim_timeline"]["digest"],
            standalone_payloads["--anim-timeline-self-check"]["digest"],
        )

        # Verify --first-match invocation preserves identical self-check JSON across hosts.
        for flag in STANDALONE_SELF_CHECK_FLAGS:
            with self.subTest(mode="first_match", flag=flag):
                p_sdl = _run_checked([*self._first_match_prefix(sdl_exe), flag], cwd=REPO_ROOT, env=sdl_env)
                p_win = _run_checked([*self._first_match_prefix(win_exe), flag], cwd=REPO_ROOT, env=win_env)
                self.assertEqual(
                    p_sdl.stdout,
                    p_win.stdout,
                    f"SDL2 and Win32 --first-match {flag} stdout diverged",
                )
                self.assertEqual(json.loads(p_sdl.stdout), standalone_payloads[flag])

        # Verify default vs custom WAV --audio-pack-self-check parity across SDL2 & Win32.
        audio_pack_digests: dict[str, str] = {}
        for tag, extra in (
            ("default", []),
            ("classic_audio_pack", ["--audio-pack", str(self.classic_audio_pack)]),
        ):
            with self.subTest(flag="--audio-pack-self-check", variant=tag):
                p_sdl = _run_checked(
                    [*self._first_match_prefix(sdl_exe), "--audio-pack-self-check", *extra],
                    cwd=REPO_ROOT,
                    env=sdl_env,
                )
                p_win = _run_checked(
                    [*self._first_match_prefix(win_exe), "--audio-pack-self-check", *extra],
                    cwd=REPO_ROOT,
                    env=win_env,
                )
                self.assertEqual(
                    p_sdl.stdout,
                    p_win.stdout,
                    f"SDL2 and Win32 --audio-pack-self-check ({tag}) stdout diverged",
                )
                payload = json.loads(p_sdl.stdout)
                _validate_self_check_payload("--audio-pack-self-check", payload)
                if tag == "classic_audio_pack":
                    self.assertEqual(payload.get("custom_wav_cue_count"), 2, payload)
                else:
                    self.assertEqual(payload.get("custom_wav_cue_count"), 0, payload)
                audio_pack_digests[tag] = str(payload["pcm_digest"])
        self.assertNotEqual(
            audio_pack_digests["default"],
            audio_pack_digests["classic_audio_pack"],
            f"Audio pack digests collided: {audio_pack_digests}",
        )

        story_digests: dict[str, str] = {}
        story_variants = (
            ("default", []),
            ("classic_mod_kit", ["--mod-pack", str(self.classic_mod_kit)]),
            ("rebirth_showcase_kit", ["--mod-pack", str(self.rebirth_kit)]),
        )
        for tag, extra in story_variants:
            with self.subTest(flag="--story-self-check", variant=tag):
                p_sdl = _run_checked(
                    [*self._first_match_prefix(sdl_exe), "--story-self-check", *extra],
                    cwd=REPO_ROOT,
                    env=sdl_env,
                )
                p_win = _run_checked(
                    [*self._first_match_prefix(win_exe), "--story-self-check", *extra],
                    cwd=REPO_ROOT,
                    env=win_env,
                )
                self.assertEqual(
                    p_sdl.stdout,
                    p_win.stdout,
                    f"SDL2 and Win32 --story-self-check ({tag}) stdout diverged",
                )
                payload = json.loads(p_sdl.stdout)
                _validate_self_check_payload("--story-self-check", payload)
                story_digests[tag] = str(payload["story_digest"])

        self.assertEqual(
            len(set(story_digests.values())),
            len(story_variants),
            f"Story digests collided across default/mod-kit variants: {story_digests}",
        )

    def test_02_cpp_audio_chiptune_choreo_and_timeline_unit_suites(self) -> None:
        """Exercise compiled C++ audio director, chiptune, choreography, mixer & weather suites."""
        if not self.build_dir.is_dir():
            self.skipTest(f"Build directory absent: {self.build_dir}")

        ran_core = 0
        for stem_group in CORE_CPP_TEST_STEM_GROUPS:
            exe = _find_first_binary(self.build_dir, stem_group)
            if exe is None:
                continue
            ran_core += 1
            with self.subTest(binary=exe.name):
                proc = _run_checked([exe], cwd=self.work, timeout=60)
                combined = proc.stdout + "\n" + proc.stderr
                self.assertIn("PASS", combined.upper(), f"Unexpected output from {exe.name}:\n{combined}")
                if "allocs=" in proc.stdout:
                    self.assertIn("allocs=0", proc.stdout, f"Non-zero hot-loop allocations in {exe.name}")

        if ran_core == 0:
            self.skipTest(f"No C++ audio/chiptune/choreography/timeline binaries present in {self.build_dir}")

        for stem_group in COMPANION_CPP_TEST_STEM_GROUPS:
            exe = _find_first_binary(self.build_dir, stem_group)
            if exe is None:
                continue
            with self.subTest(companion_binary=exe.name):
                proc = _run_checked([exe], cwd=self.work, timeout=60)
                combined = proc.stdout + "\n" + proc.stderr
                if "failures=" in combined:
                    self.assertIn("failures=0", combined, f"Non-zero failures in {exe.name}:\n{combined}")
                else:
                    self.assertIn("PASS", combined.upper(), f"Unexpected output from {exe.name}:\n{combined}")
                if "allocs=" in proc.stdout:
                    self.assertIn("allocs=0", proc.stdout, f"Non-zero hot-loop allocations in {exe.name}")

    def test_03_dual_host_mod_packs_renderers_and_weather_physics_determinism(self) -> None:
        """Both mod kits + --renderer sw|gl + cut-in beats + --weather-physics render deterministically."""
        self._require_hosts()
        self.assertTrue(self.classic_mod_kit.is_dir(), f"Missing {self.classic_mod_kit}")
        self.assertTrue(self.rebirth_kit.is_dir(), f"Missing {self.rebirth_kit}")

        kits = (
            ("classic_mod_kit", self.classic_mod_kit),
            ("rebirth_showcase_kit", self.rebirth_kit),
        )
        modes = (
            ("weather_report_s4", ["--difficulty", "story", "--weather-physics", "--preview-weather-report", "--frontend-stage", "4"]),
            ("boss_moment_fx", ["--difficulty", "story", "--weather-physics", "--preview-boss-moment"]),
            ("duel_cutin_fx", ["--difficulty", "story", "--weather-physics", "--preview-duel-cutin"]),
            ("story_preview", ["--difficulty", "story", "--weather-physics", "--story-preview"]),
        )

        for hname, exe, lang_flag, env in self._host_specs(sdl_dummy=True):
            kit_mode_hashes: dict[tuple[str, str, str, str], str] = {}
            for kit_name, kit_dir in kits:
                for renderer_mode in ("sw", "gl"):
                    for mode_name, mode_flags in modes:
                        for lang in ("ar", "en"):
                            with self.subTest(
                                host=hname,
                                mod_pack=kit_name,
                                renderer=renderer_mode,
                                mode=mode_name,
                                lang=lang,
                            ):
                                sdir = self.work / f"render_save_{hname}_{kit_name}_{renderer_mode}_{mode_name}_{lang}"
                                sdir.mkdir(parents=True, exist_ok=True)
                                b1 = self.work / f"rnd_{hname}_{kit_name}_{renderer_mode}_{mode_name}_{lang}_1.bmp"
                                b2 = self.work / f"rnd_{hname}_{kit_name}_{renderer_mode}_{mode_name}_{lang}_2.bmp"
                                base = [
                                    *self._first_match_prefix(exe),
                                    "--save-dir",
                                    sdir,
                                    "--mod-pack",
                                    kit_dir,
                                    "--renderer",
                                    renderer_mode,
                                    lang_flag,
                                    lang,
                                    "--no-audio",
                                    *mode_flags,
                                ]
                                _run_checked([*base, "--render-check", b1], cwd=REPO_ROOT, env=env)
                                _run_checked([*base, "--render-check", b2], cwd=REPO_ROOT, env=env)
                                d1 = _verify_bmp_digest(b1)
                                d2 = _verify_bmp_digest(b2)
                                self.assertEqual(
                                    d1,
                                    d2,
                                    f"{hname} {kit_name} --renderer {renderer_mode} {mode_name} {lang} non-deterministic",
                                )
                                kit_mode_hashes[(kit_name, renderer_mode, mode_name, lang)] = d1

                    # Verify AR(RTL) and EN renders are visually distinct for each kit + renderer + mode.
                    for mode_name, _ in modes:
                        with self.subTest(
                            host=hname,
                            mod_pack=kit_name,
                            renderer=renderer_mode,
                            mode=mode_name,
                            check="ar_distinct_from_en",
                        ):
                            self.assertNotEqual(
                                kit_mode_hashes[(kit_name, renderer_mode, mode_name, "ar")],
                                kit_mode_hashes[(kit_name, renderer_mode, mode_name, "en")],
                                f"{hname} {kit_name} {renderer_mode} {mode_name} AR/EN renders collided",
                            )

            # Verify classic_mod_kit and rebirth_showcase_kit produce distinct rendered frames.
            for renderer_mode in ("sw", "gl"):
                for lang in ("ar", "en"):
                    with self.subTest(
                        host=hname,
                        renderer=renderer_mode,
                        lang=lang,
                        check="classic_distinct_from_rebirth_story_preview",
                    ):
                        self.assertNotEqual(
                            kit_mode_hashes[("classic_mod_kit", renderer_mode, "story_preview", lang)],
                            kit_mode_hashes[("rebirth_showcase_kit", renderer_mode, "story_preview", lang)],
                        )

            # Verify cut-in animation beats render deterministically and distinctly on both hosts.
            cutin_hashes: dict[str, str] = {}
            for beat in CUTIN_BEAT_MODES:
                with self.subTest(host=hname, cutin_beat=beat):
                    b1 = self.work / f"cutin_{hname}_{beat}_1.bmp"
                    b2 = self.work / f"cutin_{hname}_{beat}_2.bmp"
                    base = [
                        *self._first_match_prefix(exe),
                        "--mod-pack",
                        self.rebirth_kit,
                        "--difficulty",
                        "story",
                        "--renderer",
                        "sw",
                        "--preview-cutin-beat",
                        beat,
                        lang_flag,
                        "ar",
                        "--no-audio",
                    ]
                    _run_checked([*base, "--render-check", b1], cwd=REPO_ROOT, env=env)
                    _run_checked([*base, "--render-check", b2], cwd=REPO_ROOT, env=env)
                    d1 = _verify_bmp_digest(b1)
                    d2 = _verify_bmp_digest(b2)
                    self.assertEqual(d1, d2, f"{hname} --preview-cutin-beat {beat} drifted")
                    cutin_hashes[beat] = d1
            self.assertEqual(
                len(set(cutin_hashes.values())),
                len(CUTIN_BEAT_MODES),
                f"{hname} cut-in animation beats collided: {cutin_hashes}",
            )

    def test_04_original_difficulty_sw_lockout_and_deterministic_parity(self) -> None:
        """`--difficulty original --renderer sw` stays 100% locked and deterministic across SDL2 & Win32."""
        self._require_hosts()

        # 1. Render determinism and default parity for --difficulty original --renderer sw
        for hname, exe, lang_flag, env in self._host_specs(sdl_dummy=True):
            for lang in LANGUAGES:
                with self.subTest(host=hname, check="vanilla_original_sw_render_parity", lang=lang):
                    b_def = self.work / f"orig_def_{hname}_{lang}.bmp"
                    b_sw1 = self.work / f"orig_sw_{hname}_{lang}_1.bmp"
                    b_sw2 = self.work / f"orig_sw_{hname}_{lang}_2.bmp"
                    _run_checked(
                        [*self._first_match_prefix(exe), lang_flag, lang, "--no-audio", "--render-check", b_def],
                        cwd=REPO_ROOT,
                        env=env,
                    )
                    sw_cmd = [
                        *self._first_match_prefix(exe),
                        "--difficulty",
                        "original",
                        "--renderer",
                        "sw",
                        lang_flag,
                        lang,
                        "--no-audio",
                    ]
                    _run_checked([*sw_cmd, "--render-check", b_sw1], cwd=REPO_ROOT, env=env)
                    _run_checked([*sw_cmd, "--render-check", b_sw2], cwd=REPO_ROOT, env=env)
                    d_def = _verify_bmp_digest(b_def)
                    d_sw1 = _verify_bmp_digest(b_sw1)
                    d_sw2 = _verify_bmp_digest(b_sw2)
                    self.assertEqual(d_sw1, d_sw2, f"{hname} --difficulty original --renderer sw ({lang}) drifted")
                    self.assertEqual(d_sw1, d_def, f"{hname} --difficulty original --renderer sw ({lang}) altered default frame")

            # Confirm Rebirth boss-moment FX stay locked out under --difficulty original --renderer sw
            with self.subTest(host=hname, check="original_sw_locks_out_rebirth_boss_moment"):
                b_locked = self.work / f"rebirth_locked_{hname}.bmp"
                b_story = self.work / f"rebirth_story_{hname}.bmp"
                _run_checked(
                    [
                        *self._first_match_prefix(exe),
                        "--mod-pack",
                        self.rebirth_kit,
                        "--difficulty",
                        "original",
                        "--renderer",
                        "sw",
                        "--preview-boss-moment",
                        "--no-audio",
                        "--render-check",
                        b_locked,
                    ],
                    cwd=REPO_ROOT,
                    env=env,
                )
                _run_checked(
                    [
                        *self._first_match_prefix(exe),
                        "--mod-pack",
                        self.rebirth_kit,
                        "--difficulty",
                        "story",
                        "--renderer",
                        "sw",
                        "--preview-boss-moment",
                        "--no-audio",
                        "--render-check",
                        b_story,
                    ],
                    cwd=REPO_ROOT,
                    env=env,
                )
                self.assertNotEqual(
                    _verify_bmp_digest(b_locked),
                    _verify_bmp_digest(b_story),
                    f"{hname} --difficulty original --renderer sw failed to suppress Rebirth boss-moment FX",
                )

        # 2. Live supervisory bridge lockout & unlocked contrast on BOTH hosts
        live_hosts = self._host_specs(sdl_dummy=False)
        for hname, exe, _lang_flag, env_live in live_hosts:
            locked_cases = (
                ("vanilla_original_sw", ["--difficulty", "original", "--renderer", "sw"]),
                (
                    "classic_mod_original_sw",
                    ["--mod-pack", str(self.classic_mod_kit), "--difficulty", "original", "--renderer", "sw"],
                ),
                (
                    "rebirth_mod_original_sw",
                    ["--mod-pack", str(self.rebirth_kit), "--difficulty", "original", "--renderer", "sw"],
                ),
            )
            for tag, extra_flags in locked_cases:
                with self.subTest(host=hname, live_case=tag):
                    sdir = self.work / f"live_save_{hname}_{tag}"
                    sdir.mkdir(parents=True, exist_ok=True)
                    port = e2e._reserve_loopback_port()
                    res = e2e._close_live_host_cleanly(
                        [
                            *self._first_match_prefix(exe),
                            "--save-dir",
                            sdir,
                            "--no-audio",
                            "--supervisory-port",
                            str(port),
                            *extra_flags,
                        ],
                        cwd=self.work,
                        env=env_live,
                        supervisory_port=port,
                        timeout_s=10.0,
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])
                    self.assertTrue(res["ping"]["original_rules_locked"], res["ping"])
                    self.assertTrue(res["telemetry"]["original_rules_locked"], res["telemetry"])
                    self.assertTrue(res["locked_mutations_rejected"])
                    diag = res["telemetry"]["rule_diagnostics"]
                    self.assertEqual(diag["total_rule_fires"], 0, diag)
                    self.assertEqual(diag["shader_morph_triggers"], 0, diag)
                    self.assertEqual(diag["ambient_rig_transitions"], 0, diag)
                    self.assertEqual(diag["hd2d_camera_triggers"], 0, diag)

            # Contrast: Rebirth showcase + --difficulty story + --weather-physics unlocks supervisory FX
            unlocked_renderers = ("sw", "gl") if hname == "win32" else ("sw",)
            for renderer_mode in unlocked_renderers:
                with self.subTest(host=hname, live_case=f"rebirth_story_{renderer_mode}_unlocked"):
                    sdir = self.work / f"live_save_{hname}_rebirth_story_{renderer_mode}"
                    sdir.mkdir(parents=True, exist_ok=True)
                    port = e2e._reserve_loopback_port()
                    res = e2e._close_live_host_cleanly(
                        [
                            *self._first_match_prefix(exe),
                            "--save-dir",
                            sdir,
                            "--mod-pack",
                            self.rebirth_kit,
                            "--difficulty",
                            "story",
                            "--renderer",
                            renderer_mode,
                            "--weather-physics",
                            "--no-audio",
                            "--supervisory-port",
                            str(port),
                        ],
                        cwd=self.work,
                        env=env_live,
                        supervisory_port=port,
                        timeout_s=10.0,
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])
                    self.assertFalse(res["ping"]["original_rules_locked"], res["ping"])
                    self.assertFalse(res["telemetry"]["original_rules_locked"], res["telemetry"])

    def test_05_weather_modes_and_trilingual_render_parity_with_original_lockout(self) -> None:
        """All 4 weather modes (clear/rain/snow/fog) x ar/en/ja render deterministically; original stays byte-identical."""
        self._require_hosts()

        for hname, exe, lang_flag, env in self._host_specs(sdl_dummy=True):
            # 1. Baseline --difficulty original --renderer sw renders per language
            orig_baseline: dict[str, str] = {}
            for lang in LANGUAGES:
                b_base = self.work / f"w_orig_base_{hname}_{lang}.bmp"
                _run_checked(
                    [
                        *self._first_match_prefix(exe),
                        "--difficulty",
                        "original",
                        "--renderer",
                        "sw",
                        lang_flag,
                        lang,
                        "--no-audio",
                        "--render-check",
                        b_base,
                    ],
                    cwd=REPO_ROOT,
                    env=env,
                )
                orig_baseline[lang] = _verify_bmp_digest(b_base)

            # 2. Story + --weather-physics across weather modes (clear, rain, snow, fog) x (ar, en, ja)
            story_sw_hashes: dict[tuple[str, str], str] = {}
            for weather_label, weather_cli in WEATHER_MODE_PAIRS:
                for lang in LANGUAGES:
                    with self.subTest(
                        host=hname,
                        mode="story_sw",
                        weather=weather_label,
                        lang=lang,
                    ):
                        b1 = self.work / f"w_story_sw_{hname}_{weather_label}_{lang}_1.bmp"
                        b2 = self.work / f"w_story_sw_{hname}_{weather_label}_{lang}_2.bmp"
                        cmd = [
                            *self._first_match_prefix(exe),
                            "--mod-pack",
                            self.rebirth_kit,
                            "--difficulty",
                            "story",
                            "--renderer",
                            "sw",
                            "--weather-physics",
                            "--preview-weather",
                            weather_cli,
                            lang_flag,
                            lang,
                            "--no-audio",
                        ]
                        _run_checked([*cmd, "--render-check", b1], cwd=REPO_ROOT, env=env)
                        _run_checked([*cmd, "--render-check", b2], cwd=REPO_ROOT, env=env)
                        d1 = _verify_bmp_digest(b1)
                        d2 = _verify_bmp_digest(b2)
                        self.assertEqual(
                            d1,
                            d2,
                            f"{hname} story sw weather={weather_label} lang={lang} drifted",
                        )
                        story_sw_hashes[(weather_label, lang)] = d1

                    # Original difficulty must remain 100% byte-identical even with --weather-physics & --preview-weather.
                    with self.subTest(
                        host=hname,
                        mode="original_sw_invariance",
                        weather=weather_label,
                        lang=lang,
                    ):
                        b_orig = self.work / f"w_orig_{hname}_{weather_label}_{lang}.bmp"
                        _run_checked(
                            [
                                *self._first_match_prefix(exe),
                                "--difficulty",
                                "original",
                                "--renderer",
                                "sw",
                                "--weather-physics",
                                "--preview-weather",
                                weather_cli,
                                lang_flag,
                                lang,
                                "--no-audio",
                                "--render-check",
                                b_orig,
                            ],
                            cwd=REPO_ROOT,
                            env=env,
                        )
                        self.assertEqual(
                            _verify_bmp_digest(b_orig),
                            orig_baseline[lang],
                            f"{hname} original sw altered by --weather-physics --preview-weather {weather_cli} ({lang})",
                        )

            for lang in LANGUAGES:
                per_lang = {story_sw_hashes[(wl, lang)] for wl, _wc in WEATHER_MODE_PAIRS}
                self.assertEqual(
                    len(per_lang),
                    len(WEATHER_MODE_PAIRS),
                    f"{hname} story sw weather modes collided for lang={lang}: {story_sw_hashes}",
                )
            for weather_label, _wc in WEATHER_MODE_PAIRS:
                per_weather = {story_sw_hashes[(weather_label, lang)] for lang in LANGUAGES}
                self.assertEqual(
                    len(per_weather),
                    len(LANGUAGES),
                    f"{hname} story sw languages collided for weather={weather_label}: {story_sw_hashes}",
                )

            # 3. Verify --renderer gl determinism & distinctness across all 4 weather modes
            gl_hashes: dict[str, str] = {}
            for weather_label, weather_cli in WEATHER_MODE_PAIRS:
                with self.subTest(host=hname, mode="story_gl", weather=weather_label):
                    b1 = self.work / f"w_story_gl_{hname}_{weather_label}_1.bmp"
                    b2 = self.work / f"w_story_gl_{hname}_{weather_label}_2.bmp"
                    cmd = [
                        *self._first_match_prefix(exe),
                        "--mod-pack",
                        self.rebirth_kit,
                        "--difficulty",
                        "story",
                        "--renderer",
                        "gl",
                        "--weather-physics",
                        "--preview-weather",
                        weather_cli,
                        lang_flag,
                        "ar",
                        "--no-audio",
                    ]
                    _run_checked([*cmd, "--render-check", b1], cwd=REPO_ROOT, env=env)
                    _run_checked([*cmd, "--render-check", b2], cwd=REPO_ROOT, env=env)
                    d1 = _verify_bmp_digest(b1)
                    d2 = _verify_bmp_digest(b2)
                    self.assertEqual(d1, d2, f"{hname} story gl weather={weather_label} drifted")
                    gl_hashes[weather_label] = d1
            self.assertEqual(
                len(set(gl_hashes.values())),
                len(WEATHER_MODE_PAIRS),
                f"{hname} story gl weather modes collided: {gl_hashes}",
            )

    def test_06_live_audio_chiptune_weather_and_showcase_fx_telemetry_parity(self) -> None:
        """Live audio/chiptune + weather/FX telemetry matches across SDL2 & Win32 while original locks."""
        self._require_hosts()

        # 1. Live unlocked Rebirth mode (NO --no-audio) across weather modes & trilingual configs
        cross_host_digests: dict[str, dict[tuple[str, str], str]] = {}
        for hname, exe, lang_flag, env_live in self._host_specs(sdl_dummy=False, sdl_audio_dummy=True):
            host_digests: dict[tuple[str, str], str] = {}
            for lang in LANGUAGES:
                with self.subTest(host=hname, mode="live_story_audio_fx", lang=lang):
                    sdir = self.work / f"live_audio_fx_{hname}_{lang}"
                    sdir.mkdir(parents=True, exist_ok=True)
                    cfg_path = sdir / e2e.USER_CONFIG_FILENAME
                    cfg_path.write_text(
                        e2e._make_signed_user_config_json(
                            sdir,
                            language=lang,
                            window_scale=2,
                            aspect_mode="4:3",
                            master_volume=5,
                            bgm_volume=5,
                            sfx_volume=5,
                            muted=False,
                            shader_preset="crisp_pixel",
                            weather_physics_opt_in=True,
                            first_run_completed=True,
                        ),
                        encoding="utf-8",
                    )
                    port = e2e._reserve_loopback_port()

                    def _exercise_live_fx(
                        client: studio.LiveEngineSupervisorClient,
                        ping: dict[str, Any],
                        *,
                        _hname: str = hname,
                        _lang: str = lang,
                    ) -> None:
                        self.assertFalse(ping["original_rules_locked"], ping)
                        weather_digests: dict[str, str] = {}
                        for weather_label, weather_cli in WEATHER_MODE_PAIRS:
                            if weather_label == "rain":
                                client.trigger_weather(weather_cli, intensity=0.85)
                            else:
                                client.set_weather(weather_cli, intensity=0.85)
                            time.sleep(0.12)
                            tel = client.get_telemetry()
                            fx_scene = client.export_fx_scene_json()
                            self.assertFalse(tel["original_rules_locked"], tel)
                            self.assertTrue(tel["render_layers"]["weather"], tel)
                            if weather_label != "clear":
                                self.assertGreater(
                                    int(tel["ecs"]["particles"]),
                                    0,
                                    f"{_hname} {_lang} {weather_label} spawned 0 particles",
                                )
                            digest = str(tel["arena_telemetry"]["fx_scene_digest"])
                            self.assertTrue(digest)
                            self.assertEqual(digest, str(fx_scene["fx_scene_digest"]))
                            self.assertTrue(fx_scene.get("json"), fx_scene)
                            weather_digests[weather_label] = digest
                            host_digests[(_lang, weather_label)] = digest

                        self.assertEqual(
                            len(set(weather_digests.values())),
                            len(WEATHER_MODE_PAIRS),
                            f"{_hname} {_lang} live weather FX digests collided: {weather_digests}",
                        )

                        # Trigger showcase boss moment + emitter + HD-2D camera and verify telemetry updates.
                        client.trigger_boss_moment(archetype="overdrive_aura")
                        client.trigger_emitter("gold_spark_burst", x=128.0, y=96.0, intensity=1.0)
                        client.set_hd2d_camera(pitch_tilt_deg=14.0, dof_focal_distance=120.0, dof_strength=0.45)
                        time.sleep(0.10)
                        tel_fx = client.get_telemetry()
                        self.assertGreaterEqual(int(tel_fx["ecs"]["boss_auras"]), 1, tel_fx)
                        self.assertNotEqual(
                            str(tel_fx["arena_telemetry"]["fx_scene_digest"]),
                            weather_digests["clear"],
                        )
                        client.reset_fx_scene()

                    res = _run_live_supervisory_session(
                        [
                            *self._first_match_prefix(exe),
                            "--save-dir",
                            sdir,
                            "--mod-pack",
                            self.rebirth_kit,
                            "--audio-pack",
                            self.classic_audio_pack,
                            "--difficulty",
                            "story",
                            "--renderer",
                            "sw",
                            "--weather-physics",
                            lang_flag,
                            lang,
                            "--supervisory-port",
                            str(port),
                        ],
                        cwd=self.work,
                        env=env_live,
                        supervisory_port=port,
                        callback=_exercise_live_fx,
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])
                    persisted = e2e._validate_user_config_file(cfg_path, expected_language=lang)
                    self.assertFalse(persisted["muted"])
                    self.assertTrue(persisted["weather_physics_opt_in"])
                    self.assertEqual(persisted["master_volume"], 5)
            cross_host_digests[hname] = host_digests

        # Cross-host SDL2 vs Win32 FX scene digest parity across all weather modes & languages.
        for lang in LANGUAGES:
            for weather_label, _wc in WEATHER_MODE_PAIRS:
                with self.subTest(check="cross_host_live_fx_digest_parity", lang=lang, weather=weather_label):
                    self.assertEqual(
                        cross_host_digests["sdl"][(lang, weather_label)],
                        cross_host_digests["win32"][(lang, weather_label)],
                        f"SDL2 vs Win32 FX scene digest diverged for lang={lang}, weather={weather_label}",
                    )

        # 2. Live --difficulty original --renderer sw stays locked out across weather & languages
        for hname, exe, lang_flag, env_live in self._host_specs(sdl_dummy=False, sdl_audio_dummy=True):
            for lang in LANGUAGES:
                with self.subTest(host=hname, mode="live_original_locked_with_audio", lang=lang):
                    sdir = self.work / f"live_orig_audio_{hname}_{lang}"
                    sdir.mkdir(parents=True, exist_ok=True)
                    port = e2e._reserve_loopback_port()

                    def _verify_original_locked(
                        client: studio.LiveEngineSupervisorClient,
                        ping: dict[str, Any],
                    ) -> None:
                        self.assertTrue(ping["original_rules_locked"], ping)
                        tel = client.get_telemetry()
                        self.assertTrue(tel["original_rules_locked"], tel)
                        self.assertEqual(float(tel["weather_blend_pct"]), 0.0, tel)
                        arena = tel["arena_telemetry"]
                        self.assertEqual(arena["peak_particles"], 0, arena)
                        self.assertEqual(arena["peak_lights"], 0, arena)
                        self.assertEqual(arena["peak_shockwaves"], 0, arena)
                        diag = tel["rule_diagnostics"]
                        for k in (
                            "total_rule_fires",
                            "shader_morph_triggers",
                            "ambient_rig_transitions",
                            "hd2d_camera_triggers",
                        ):
                            self.assertEqual(diag[k], 0, diag)

                        for rpc_call in (
                            lambda: client.set_weather("stadium_rain", intensity=1.0),
                            lambda: client.trigger_weather("fog_derby", intensity=1.0),
                            lambda: client.trigger_boss_moment(archetype="overdrive_aura"),
                            lambda: client.trigger_emitter("gold_spark_burst", x=128.0, y=96.0, intensity=1.0),
                            lambda: client.set_hd2d_camera(pitch_tilt_deg=15.0),
                            lambda: client.set_environment_lighting(ambient_r=0.5),
                            lambda: client.trigger_particle_burst(x=100.0, y=100.0, count=8),
                        ):
                            try:
                                rpc_call()
                            except studio.SupervisoryRpcError as exc:
                                self.assertTrue(exc.is_original_locked_out, str(exc))
                            else:
                                self.fail("Expected -32001 original-rules lockout")

                    res = _run_live_supervisory_session(
                        [
                            *self._first_match_prefix(exe),
                            "--save-dir",
                            sdir,
                            "--mod-pack",
                            self.rebirth_kit,
                            "--audio-pack",
                            self.classic_audio_pack,
                            "--difficulty",
                            "original",
                            "--renderer",
                            "sw",
                            "--weather-physics",
                            "--preview-weather",
                            "stadium_rain",
                            lang_flag,
                            lang,
                            "--supervisory-port",
                            str(port),
                        ],
                        cwd=self.work,
                        env=env_live,
                        supervisory_port=port,
                        callback=_verify_original_locked,
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])

    def test_07_windows_temp_cleanup_and_build_dir_resolution(self) -> None:
        """Verify CAPTAIN_BUILD_DIR + relative --build-dir resolution and zero temp file-lock leaks."""
        # 1. CAPTAIN_BUILD_DIR & relative --build-dir resolution
        common_root = _git_common_repo_root()
        expected_default = (REPO_ROOT / "build" / "task013-msvc-final").resolve()
        if not expected_default.is_dir() and common_root is not None:
            common_cand = (common_root / "build" / "task013-msvc-final").resolve()
            if common_cand.is_dir():
                expected_default = common_cand

        self.assertEqual(_resolve_build_dir(None, env={}), expected_default)
        self.assertEqual(_resolve_build_dir(None, env={"CAPTAIN_BUILD_DIR": "   "}), expected_default)
        self.assertEqual(
            _resolve_build_dir(None, env={"CAPTAIN_BUILD_DIR": "build/custom-nonexistent-candidate"}),
            (REPO_ROOT / "build" / "custom-nonexistent-candidate").resolve(),
        )
        self.assertEqual(
            _resolve_build_dir(None, env={"CAPTAIN_BUILD_DIR": str(self.build_dir)}),
            self.build_dir,
        )
        self.assertEqual(
            _resolve_build_dir(Path("build/task013-msvc-final"), env={}),
            expected_default,
        )
        self.assertEqual(
            _resolve_build_dir(Path(r"build\task013-msvc-final"), env={}),
            expected_default,
        )

        self._require_hosts()

        # 2. Clean Windows temporary directory cleanup after live SDL2 & Win32 audio/FX runs
        leaked_path: Optional[Path] = None
        with _clean_temp_dir("captain_audio_fx_lock_") as temp_root:
            leaked_path = temp_root
            pack_tmp = temp_root / "syn.cmjpack"
            pack_tmp.write_bytes(e2e._build_synthetic_first_match_pack())
            dist_tmp = temp_root / "syn.cmjpdist"
            dist_tmp.write_bytes(e2e._build_synthetic_pass_distance())
            vel_tmp = temp_root / "syn.cmjball"
            vel_tmp.write_text(e2e._build_synthetic_ball_velocity(), encoding="utf-8")

            for hname, exe, lang_flag in (
                ("sdl", self.bins["sdl"], "--lang"),
                ("win32", self.bins["win32"], "--language"),
            ):
                with self.subTest(host=hname, check="temp_dir_lock_free_after_live_exit"):
                    sdir = temp_root / f"save_{hname}"
                    sdir.mkdir(parents=True, exist_ok=True)
                    env_live = e2e._isolated_host_env(temp_root / f"env_{hname}", build_dir=self.build_dir, sdl_dummy=False)
                    if hname == "sdl":
                        env_live["SDL_AUDIODRIVER"] = "dummy"
                    port = e2e._reserve_loopback_port()
                    bmp_path = temp_root / f"render_{hname}.bmp"
                    _run_checked(
                        [
                            exe,
                            pack_tmp,
                            "--first-match",
                            "--distance",
                            dist_tmp,
                            "--velocity",
                            vel_tmp,
                            "--mod-pack",
                            self.rebirth_kit,
                            "--difficulty",
                            "story",
                            "--renderer",
                            "sw",
                            "--weather-physics",
                            "--preview-weather",
                            "stadium_rain",
                            lang_flag,
                            "ar",
                            "--no-audio",
                            "--render-check",
                            bmp_path,
                        ],
                        cwd=temp_root,
                        env=env_live,
                    )
                    _verify_bmp_digest(bmp_path)
                    res = _run_live_supervisory_session(
                        [
                            exe,
                            pack_tmp,
                            "--first-match",
                            "--distance",
                            dist_tmp,
                            "--velocity",
                            vel_tmp,
                            "--save-dir",
                            sdir,
                            "--mod-pack",
                            self.rebirth_kit,
                            "--audio-pack",
                            self.classic_audio_pack,
                            "--difficulty",
                            "story",
                            "--renderer",
                            "sw",
                            "--weather-physics",
                            lang_flag,
                            "ar",
                            "--supervisory-port",
                            str(port),
                        ],
                        cwd=temp_root,
                        env=env_live,
                        supervisory_port=port,
                        callback=lambda c, _p: c.set_weather("fog_derby", intensity=0.8),
                    )
                    self.assertEqual(res["returncode"], 0, res["stderr"])

        assert leaked_path is not None
        self.assertFalse(leaked_path.exists(), f"Temp directory was not cleanly removed: {leaked_path}")


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=None,
        help="Path to compiled Classic build directory (default: CAPTAIN_BUILD_DIR or build/task013-msvc-final)",
    )
    parser.add_argument(
        "--offline",
        action="store_true",
        help="Skip live host and compiled binary checks cleanly with exit code 0",
    )
    args, _remaining = parser.parse_known_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested for Vanilla/Rebirth audio, chiptune & FX dual-host soak")
        return 0

    build_dir = _resolve_build_dir(args.build_dir)
    _bins, missing = _resolve_host_binaries(build_dir)
    if missing:
        print(f"SKIPPED: Host binaries absent in {build_dir}: {', '.join(missing)}")
        return 0

    os.environ["CAPTAIN_BUILD_DIR"] = str(build_dir)
    started = time.monotonic()
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(VanillaAudioChiptuneAndFxSoakTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    elapsed = time.monotonic() - started
    if result.wasSuccessful():
        print(
            f"ALL OK: pc_audio_chiptune_and_fx_soak passed in {elapsed:.2f}s "
            f"(tests={result.testsRun}, skipped={len(result.skipped)}, build_dir={build_dir})"
        )
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
