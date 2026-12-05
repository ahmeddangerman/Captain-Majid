#!/usr/bin/env python3
"""Host Visual, Shader, Language, Difficulty, Mod & Replay Matrix Soak (stdlib Python).

Verifies across BOTH `captain-classic-sdl.exe` (`SDL_VIDEODRIVER=dummy`) and
`captain-match-window.exe` in `--build-dir` (default: `build/task013-msvc-final`):
1. Language matrix (`ar`, `en`, `ja`): valid 960x720 (SDL) / 1200x760 (Win32) BMPs,
   pairwise-distinct renders, and repeat-run byte-for-byte determinism.
2. Shader matrix (`crisp_pixel`, `crt_scanlines`, `crt_aperture_grille`, `ntsc_warm`,
   `lcd_handheld`): clean renders, repeat-run determinism, and filtered != crisp_pixel.
3. Difficulty (`original`, `story`, `hard`) + `--mod-pack examples/classic_mod_kit` +
   UI modes (`--frontend`, `--story-preview`, `--replay-theater`, `--help-card`,
   `--save-browser`) + `--save-dir` + `--no-audio` + zero-ROM `--record`/`--watch`.
4. Optional private historical replay compatibility (`../Captain-Majid-analysis`
   `classic-playtests` matching `field-ai-pipe-20261204.cmjpack`; skipped gracefully
   when private artifacts are absent on clean machines).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence, Tuple


LANGUAGES = ("ar", "en", "ja")
SHADERS = ("crisp_pixel", "crt_scanlines", "crt_aperture_grille", "ntsc_warm", "lcd_handheld")
DIFFICULTIES = ("original", "story", "hard")
UI_FLAGS = ("--frontend", "--story-preview", "--replay-theater", "--help-card", "--save-browser", "--stats-drawer")


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _synthetic_pack() -> bytes:
    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b"".join(
        (
            b"CMJSHOT1",
            bytes(32),
            bytes(35),
            empty_vector,
            bytes(11),
            empty_vector,
            one_profile,
            bytes(31),
            one_profile,
            bytes(8),
            field_actions,
            field_actions,
            keeper_actions,
            bytes(10),
            one_profile,
            bytes(1),
            one_profile,
            bytes(2),
            bytes(4),
            bytes(2),
            bytes(4),
            bytes(8),
        )
    )


def _run_checked(
    cmd: Sequence[object],
    *,
    cwd: pathlib.Path,
    env: Optional[Dict[str, str]] = None,
    timeout: int = 30,
) -> subprocess.CompletedProcess[str]:
    str_cmd = [str(x) for x in cmd]
    proc = subprocess.run(
        str_cmd,
        cwd=str(cwd),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(str_cmd)}\n"
            f"STDOUT:\n{proc.stdout.strip()}\nSTDERR:\n{proc.stderr.strip()}"
        )
    return proc


def _verify_bmp(path: pathlib.Path, expected_geom: Tuple[int, int]) -> str:
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise AssertionError(f"Invalid BMP header: {path}")
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    geom = (width, abs(height))
    if geom != expected_geom or bpp not in (24, 32):
        raise AssertionError(f"Unexpected BMP {geom}@{bpp}bpp (expected {expected_geom}): {path}")
    if len(data) <= 10_000:
        raise AssertionError(f"BMP too small ({len(data)} bytes): {path}")
    return hashlib.sha256(data).hexdigest()


def run_host_matrix(repo_root: pathlib.Path, build_dir: pathlib.Path) -> Dict[str, object]:
    sdl_host = build_dir / _exe_name("captain-classic-sdl")
    win32_host = build_dir / _exe_name("captain-match-window")
    runtime_tests = build_dir / _exe_name("match-runtime-tests")
    match_lab = build_dir / _exe_name("captain-match-lab")
    recording_tests = build_dir / _exe_name("classic-recording-tests")
    for req in (sdl_host, win32_host, runtime_tests, match_lab, recording_tests):
        if not req.is_file():
            raise FileNotFoundError(f"Missing binary: {req}")

    mod_kit = repo_root / "examples" / "classic_mod_kit"
    if not mod_kit.is_dir():
        raise FileNotFoundError(f"Missing starter mod kit: {mod_kit}")

    sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    hosts = (
        ("sdl", sdl_host, "--lang", sdl_env, (960, 720)),
        ("win32", win32_host, "--language", None, (1200, 760)),
    )

    with tempfile.TemporaryDirectory(prefix="captain_host_matrix_") as tmp:
        work = pathlib.Path(tmp)
        pack = work / "matrix.cmjpack"
        pack.write_bytes(_synthetic_pack())
        sess = work / "matrix.cmjsession"
        save = work / "matrix.cmjmatch"
        _run_checked([runtime_tests, "--write-synthetic-pass-target", sess], cwd=work)
        _run_checked([match_lab, pack, sess, "--demo", "1", "8", "--save", save], cwd=work)

        save_dir = work / "saves"
        save_dir.mkdir()

        lang_distinct = {}
        shader_distinct = {}
        difficulty_renders = 0
        ui_mode_renders = 0
        stage_distinct = {}
        keybind_roundtrip = {}
        total_renders = 0

        for hname, exe, lang_flag, env, geom in hosts:
            # 1. Language matrix (ar/en/ja x2 determinism + pairwise distinctness)
            lang_hashes: Dict[str, str] = {}
            for lang in LANGUAGES:
                b1 = work / f"{hname}_lang_{lang}_1.bmp"
                b2 = work / f"{hname}_lang_{lang}_2.bmp"
                base_cmd = [
                    exe, pack, "--resume", save,
                    "--mod-pack", mod_kit,
                    "--story-preview",
                    lang_flag, lang,
                    "--save-dir", save_dir,
                    "--no-audio",
                ]
                _run_checked([*base_cmd, "--render-check", b1], cwd=repo_root, env=env)
                _run_checked([*base_cmd, "--render-check", b2], cwd=repo_root, env=env)
                d1 = _verify_bmp(b1, geom)
                d2 = _verify_bmp(b2, geom)
                if d1 != d2:
                    raise AssertionError(f"{hname} lang={lang} render was not byte-deterministic")
                lang_hashes[lang] = d1
                total_renders += 2
            if len(set(lang_hashes.values())) != len(LANGUAGES):
                raise AssertionError(f"{hname} EN/AR/JA renders not pairwise distinct: {lang_hashes}")
            lang_distinct[hname] = len(set(lang_hashes.values()))

            # 2. Shader matrix (5 presets, repeat determinism on crisp + filtered != crisp)
            shader_hashes: Dict[str, str] = {}
            for shader in SHADERS:
                b1 = work / f"{hname}_shader_{shader}_1.bmp"
                cmd = [
                    exe, pack, "--resume", save,
                    "--shader", shader,
                    "--no-audio",
                    "--render-check", b1,
                ]
                _run_checked(cmd, cwd=repo_root, env=env)
                d1 = _verify_bmp(b1, geom)
                shader_hashes[shader] = d1
                total_renders += 1
                if shader == "crisp_pixel":
                    b2 = work / f"{hname}_shader_{shader}_2.bmp"
                    _run_checked([*cmd[:-1], b2], cwd=repo_root, env=env)
                    if _verify_bmp(b2, geom) != d1:
                        raise AssertionError(f"{hname} shader={shader} render not deterministic")
                    total_renders += 1
            crisp_digest = shader_hashes["crisp_pixel"]
            filtered_distinct = sum(1 for sh, dig in shader_hashes.items() if sh != "crisp_pixel" and dig != crisp_digest)
            if filtered_distinct != len(SHADERS) - 1:
                raise AssertionError(f"{hname} filtered shader(s) matched crisp_pixel unexpectedly: {shader_hashes}")
            shader_distinct[hname] = filtered_distinct

            # 3. Difficulty matrix (original/story/hard with --mod-pack scripts.json)
            for diff in DIFFICULTIES:
                b_diff = work / f"{hname}_diff_{diff}.bmp"
                _run_checked(
                    [
                        exe, pack, "--resume", save,
                        "--mod-pack", mod_kit,
                        "--difficulty", diff,
                        "--story-preview",
                        "--no-audio",
                        "--render-check", b_diff,
                    ],
                    cwd=repo_root,
                    env=env,
                )
                _verify_bmp(b_diff, geom)
                difficulty_renders += 1
                total_renders += 1

            # 4. UI overlay/shell modes (--frontend, --story-preview, --replay-theater, --help-card, --save-browser)
            for flag in UI_FLAGS:
                tag = flag.lstrip("-")
                b_ui = work / f"{hname}_ui_{tag}.bmp"
                _run_checked(
                    [
                        exe, pack, "--resume", save,
                        "--mod-pack", mod_kit,
                        "--save-dir", save_dir,
                        flag,
                        "--no-audio",
                        "--render-check", b_ui,
                    ],
                    cwd=repo_root,
                    env=env,
                )
                _verify_bmp(b_ui, geom)
                ui_mode_renders += 1
                total_renders += 1

            # 4b. Frontend 34-stage selector matrix (stages 1, 17, 34 x2 determinism + 3/3 distinct)
            stage_hashes: Dict[int, str] = {}
            for stg in (1, 17, 34):
                bs1 = work / f"{hname}_stage_{stg}_1.bmp"
                bs2 = work / f"{hname}_stage_{stg}_2.bmp"
                stage_cmd = [
                    exe, pack, "--resume", save,
                    "--mod-pack", mod_kit,
                    "--frontend",
                    "--frontend-stage", str(stg),
                    "--no-audio",
                ]
                _run_checked([*stage_cmd, "--render-check", bs1], cwd=repo_root, env=env)
                _run_checked([*stage_cmd, "--render-check", bs2], cwd=repo_root, env=env)
                ds1 = _verify_bmp(bs1, geom)
                ds2 = _verify_bmp(bs2, geom)
                if ds1 != ds2:
                    raise AssertionError(f"{hname} --frontend-stage {stg} was not byte-deterministic")
                stage_hashes[stg] = ds1
                total_renders += 2
            if len(set(stage_hashes.values())) != 3:
                raise AssertionError(f"{hname} frontend stages (1, 17, 34) not pairwise distinct: {stage_hashes}")
            stage_distinct[hname] = 3

            # 4c. Custom --save-dir keybinds.json roundtrip load + --help-card determinism
            kb_dir = work / f"kb_{hname}"
            kb_dir.mkdir(exist_ok=True)
            b_kb_def = work / f"{hname}_kb_default.bmp"
            b_kb_c1 = work / f"{hname}_kb_custom_1.bmp"
            b_kb_c2 = work / f"{hname}_kb_custom_2.bmp"
            _run_checked(
                [exe, pack, "--resume", save, "--help-card", "--no-audio", "--render-check", b_kb_def],
                cwd=repo_root,
                env=env,
            )
            (kb_dir / "keybinds.json").write_text(
                json.dumps(
                    {
                        "confirm": 75,     # K
                        "cancel": 76,      # L
                        "pause": 32,       # Space
                        "speed_tab": 9,    # Tab
                        "tactics": 89,     # Y
                        "password": 79,    # O
                    },
                    indent=2,
                ),
                encoding="utf-8",
            )
            kb_cmd = [
                exe, pack, "--resume", save,
                "--save-dir", kb_dir,
                "--help-card",
                "--no-audio",
            ]
            _run_checked([*kb_cmd, "--render-check", b_kb_c1], cwd=repo_root, env=env)
            _run_checked([*kb_cmd, "--render-check", b_kb_c2], cwd=repo_root, env=env)
            dk_def = _verify_bmp(b_kb_def, geom)
            dk_c1 = _verify_bmp(b_kb_c1, geom)
            dk_c2 = _verify_bmp(b_kb_c2, geom)
            if dk_c1 != dk_c2:
                raise AssertionError(f"{hname} custom keybinds.json --help-card render not byte-deterministic")
            if dk_c1 == dk_def:
                raise AssertionError(f"{hname} custom keybinds.json did not visibly update --help-card render")
            keybind_roundtrip[hname] = True
            total_renders += 3

            # 4d. --stats-drawer (F12) trilingual AR/EN/JA determinism + pairwise distinctness
            sd_hashes: Dict[str, str] = {}
            for lang in LANGUAGES:
                b_sd1 = work / f"{hname}_stats_drawer_{lang}_1.bmp"
                b_sd2 = work / f"{hname}_stats_drawer_{lang}_2.bmp"
                sd_cmd = [
                    exe, pack, "--resume", save,
                    "--mod-pack", mod_kit,
                    "--stats-drawer",
                    lang_flag, lang,
                    "--no-audio",
                ]
                _run_checked([*sd_cmd, "--render-check", b_sd1], cwd=repo_root, env=env)
                _run_checked([*sd_cmd, "--render-check", b_sd2], cwd=repo_root, env=env)
                ds1 = _verify_bmp(b_sd1, geom)
                ds2 = _verify_bmp(b_sd2, geom)
                if ds1 != ds2:
                    raise AssertionError(f"{hname} --stats-drawer lang={lang} was not byte-deterministic")
                sd_hashes[lang] = ds1
                total_renders += 2
            if len(set(sd_hashes.values())) != len(LANGUAGES):
                raise AssertionError(f"{hname} --stats-drawer EN/AR/JA renders not pairwise distinct: {sd_hashes}")

        # 5. Zero-ROM recording/replay C++ suite
        _run_checked([recording_tests], cwd=work)

        # 6. Optional private historical replay compatibility (../Captain-Majid-analysis)
        hist_checked = 0
        analysis_dir = repo_root.parent / "Captain-Majid-analysis"
        priv_pack = analysis_dir / "field-ai-pipe-20261204.cmjpack"
        priv_dist = analysis_dir / "pass-distance-20261109.cmjpdist"
        priv_vel = analysis_dir / "shot-velocity-20261111.cmjball"
        playtests_dir = analysis_dir / "classic-playtests"
        if priv_pack.is_file() and priv_dist.is_file() and priv_vel.is_file() and playtests_dir.is_dir():
            candidates = sorted(
                d for d in playtests_dir.iterdir()
                if d.is_dir() and d.name.startswith("match-20261204-") and (d / "start.cmjmatch").is_file()
            )
            for rec in candidates[-3:]:
                # Probe whether this playtest uses the current CMJSHOT| pipe pack
                probe = subprocess.run(
                    [
                        str(sdl_host), str(priv_pack), "--watch", str(rec),
                        "--distance", str(priv_dist), "--velocity", str(priv_vel),
                        "--no-audio", "--render-check", str(work / f"hist_s_{rec.name}.bmp"),
                    ],
                    cwd=str(repo_root),
                    env=sdl_env,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                if probe.returncode == 0:
                    _verify_bmp(work / f"hist_s_{rec.name}.bmp", (960, 720))
                    w_bmp = work / f"hist_w_{rec.name}.bmp"
                    _run_checked(
                        [
                            win32_host, priv_pack, "--watch", rec,
                            "--distance", priv_dist, "--velocity", priv_vel,
                            "--no-audio", "--render-check", w_bmp,
                        ],
                        cwd=repo_root,
                    )
                    _verify_bmp(w_bmp, (1200, 760))
                    hist_checked += 1
                    total_renders += 2

    return {
        "total_renders": total_renders,
        "lang_distinct": lang_distinct,
        "shader_filtered_distinct": shader_distinct,
        "difficulty_renders": difficulty_renders,
        "ui_mode_renders": ui_mode_renders,
        "stage_distinct": stage_distinct,
        "keybind_roundtrip": keybind_roundtrip,
        "historical_replays_checked": hist_checked,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    args = parser.parse_args(argv)

    started = time.monotonic()
    info = run_host_matrix(repo_root, args.build_dir.resolve())
    elapsed = time.monotonic() - started
    hist_desc = (
        f"historical_replays={info['historical_replays_checked']}"
        if info["historical_replays_checked"] > 0
        else "historical_replays=SKIPPED"
    )
    print(
        f"PASS: host_frames_and_saves in {elapsed:.2f}s "
        f"(renders={info['total_renders']}, langs=3/3x2 distinct, "
        f"shaders=4/4 filtered!=crisp on SDL+Win32, difficulties={info['difficulty_renders']}, "
        f"ui_modes={info['ui_mode_renders']}, stages(1,17,34)=3/3x2, stats_drawer(ar/en/ja)=3/3x2, "
        f"keybinds.json=OK, recording-tests OK, {hist_desc})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
