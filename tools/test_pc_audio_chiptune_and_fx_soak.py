#!/usr/bin/env python3
"""Vanilla + Rebirth Engine Audio, Weather Ambience & Choreography Dual-Host Verification Suite.

Exercises BOTH `captain-classic-sdl` and `captain-match-window` (plus compiled C++ audio,
chiptune, choreography, timeline, and weather unit binaries when present in `--build-dir`)
strictly inside isolated temporary sandboxes (zero writes in repository root):
  1. Byte-identical dual-host self-check JSON parity across SDL2 & Win32 for:
     `--chiptune-self-check`, `--audio-director-self-check`, `--anim-timeline-self-check`,
     `--weather-self-check`, and `--story-self-check` (default, `examples/classic_mod_kit`,
     and `examples/rebirth_showcase_kit`).
  2. Compiled C++ audio/chiptune/choreography/timeline/weather unit binaries when present in
     `--build-dir`.
  3. Deterministic dual-host `--render-check` verification across `examples/classic_mod_kit` and
     `examples/rebirth_showcase_kit` with `--renderer sw|gl` and `--weather-physics`, including
     weather report, boss-moment, duel cut-in, and trilingual AR(RTL)/EN/JA story previews.
  4. `--difficulty original --renderer sw` lockout parity (`original_rules_locked == True`,
     `-32001` supervisory mutation rejection, zero rule diagnostics triggers, and deterministic
     BMP digests) contrasted against unlocked Rebirth mode (`--difficulty story`).

Runnable both via:
  python -m unittest tools.test_pc_audio_chiptune_and_fx_soak -v
  python tools/test_pc_audio_chiptune_and_fx_soak.py --build-dir build/task013-msvc-final
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from typing import Any, Optional, Sequence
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


def _resolve_build_dir(raw_path: Optional[Path] = None) -> Path:
    """Resolve explicit or default build directory, supporting linked git worktrees."""
    if raw_path is None:
        env_dir = os.environ.get("CAPTAIN_BUILD_DIR", "").strip()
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


def _validate_self_check_payload(flag: str, payload: dict[str, Any]) -> None:
    """Validate structural invariants on each host self-check JSON payload."""
    if not payload.get("all_checks_passed", False):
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
            "no_audio_silence_ok",
        ):
            if not payload.get(bkey, False):
                raise AssertionError(f"--chiptune-self-check {bkey} was false")
        if not payload.get("pcm_digest"):
            raise AssertionError("--chiptune-self-check missing pcm_digest")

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
        if not cards.get("ar", {}).get("right_to_left", False):
            raise AssertionError("--weather-self-check AR card must have right_to_left=true")
        night_phys = payload.get("sample_stage34_night", {}).get("physics", {})
        if night_phys.get("active", True) is not False:
            raise AssertionError("--weather-self-check stage34 clear night must keep wet physics inactive")
        if not payload.get("digest"):
            raise AssertionError("--weather-self-check missing digest")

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

    tmp_dir: tempfile.TemporaryDirectory[str]
    work: Path
    build_dir: Path
    bins: dict[str, Path]
    missing_bins: list[str]
    pack_path: Path
    dist_path: Path
    vel_path: Path
    classic_mod_kit: Path
    rebirth_kit: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.tmp_dir = tempfile.TemporaryDirectory(prefix="captain_audio_fx_soak_")
        cls.work = Path(cls.tmp_dir.name)
        cls.build_dir = _resolve_build_dir(None)
        cls.bins, cls.missing_bins = _resolve_host_binaries(cls.build_dir)

        cls.pack_path = cls.work / "syn.cmjpack"
        cls.pack_path.write_bytes(e2e._build_synthetic_first_match_pack())
        cls.dist_path = cls.work / "syn.cmjpdist"
        cls.dist_path.write_bytes(e2e._build_synthetic_pass_distance())
        cls.vel_path = cls.work / "syn.cmjball"
        cls.vel_path.write_text(e2e._build_synthetic_ball_velocity(), encoding="utf-8")

        cls.classic_mod_kit = REPO_ROOT / "examples" / "classic_mod_kit"
        cls.rebirth_kit = REPO_ROOT / "examples" / "rebirth_showcase_kit"

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp_dir.cleanup()

    def _require_hosts(self) -> None:
        if self.missing_bins:
            self.skipTest(f"Host binaries absent in {self.build_dir}: {', '.join(self.missing_bins)}")

    def _host_specs(self, *, sdl_dummy: bool = True) -> tuple[tuple[str, Path, str, dict[str, str]], ...]:
        env_root = self.work / ("env_dummy" if sdl_dummy else "env_live")
        return (
            (
                "sdl",
                self.bins["sdl"],
                "--lang",
                e2e._isolated_host_env(env_root / "sdl", build_dir=self.build_dir, sdl_dummy=sdl_dummy),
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

        for flag in STANDALONE_SELF_CHECK_FLAGS:
            with self.subTest(flag=flag):
                p_sdl = _run_checked([sdl_exe, flag], cwd=REPO_ROOT, env=sdl_env)
                p_win = _run_checked([win_exe, flag], cwd=REPO_ROOT, env=win_env)
                self.assertEqual(
                    p_sdl.stdout,
                    p_win.stdout,
                    f"SDL2 and Win32 {flag} stdout diverged",
                )
                payload = json.loads(p_sdl.stdout)
                _validate_self_check_payload(flag, payload)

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
        """Exercise compiled C++ audio director, chiptune, choreography & timeline suites in sandbox."""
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
                self.assertIn("PASS", combined.upper(), f"Unexpected output from {exe.name}:\n{combined}")

    def test_03_dual_host_mod_packs_renderers_and_weather_physics_determinism(self) -> None:
        """Both mod kits + --renderer sw|gl + --weather-physics render deterministically on SDL2 & Win32."""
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

    def test_04_original_difficulty_sw_lockout_and_deterministic_parity(self) -> None:
        """`--difficulty original --renderer sw` stays 100% locked and deterministic across SDL2 & Win32."""
        self._require_hosts()

        # 1. Render determinism and default parity for --difficulty original --renderer sw
        for hname, exe, lang_flag, env in self._host_specs(sdl_dummy=True):
            for lang in ("en", "ar", "ja"):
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
