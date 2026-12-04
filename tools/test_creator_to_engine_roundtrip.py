#!/usr/bin/env python3
"""End-to-end Creator Studio -> Mod Validator -> Classic Engine smoke roundtrip.

Zero-ROM verification script (pure stdlib + in-repo tools modules):
1. Programmatically constructs a trilingual (EN / AR RTL / JA) StudioProject
   containing custom characters, branching story scenes, event triggers,
   ruleset modifiers, shader preset, and a Classic ScriptPack (`scripts.json`).
2. Exports a host-ready `--mod-pack` bundle via `export_classic_mod_pack(...)`
   into a temporary directory.
3. Validates the exported bundle via `tools/classic_mod_validator.py`
   (`valid == True`, `errors == []`).
4. Launches both `captain-classic-sdl.exe --mod-pack <dir>` (`--lang ar|en|ja`,
   `SDL_VIDEODRIVER=dummy`) and `captain-match-window.exe --mod-pack <dir>`
   (`--language ar|en|ja`) against a synthetic zero-ROM save, asserting exit 0,
   valid 32bpp BMP renders, and pairwise-distinct EN/AR/JA outputs.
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
import zlib

sys.dont_write_bytecode = True

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = REPO_ROOT / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import classic_creator_studio as studio  # noqa: E402
import classic_mod_validator as validator  # noqa: E402

LANGUAGES = ("ar", "en", "ja")


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def _synthetic_shot_pack() -> bytes:
    """Minimal valid CMJSHOT1 pack matching verify_all_offline.synthetic_pack()."""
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


def _verify_bmp(path: pathlib.Path) -> tuple[int, int, int, str]:
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise AssertionError(f"Invalid BMP signature in {path} ({len(data)} bytes)")
    file_size = struct.unpack_from("<I", data, 2)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    height = abs(height)
    if width <= 0 or height <= 0 or bpp not in (24, 32):
        raise AssertionError(f"Unexpected BMP geometry {width}x{height}@{bpp}bpp in {path}")
    if len(data) < 10000 or len(data) < file_size:
        raise AssertionError(f"Truncated or tiny BMP ({len(data)} / header={file_size}) in {path}")
    digest = hashlib.sha256(data).hexdigest()
    return width, height, len(data), digest


def _write_synthetic_assets(asset_root: pathlib.Path) -> None:
    def chunk(kind: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload))

    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(b"\x00\x20\x90\xe0\xff"))
        + chunk(b"IEND", b"")
    )
    assets_dir = asset_root / "assets"
    assets_dir.mkdir(parents=True, exist_ok=True)
    (assets_dir / "hero.png").write_bytes(png)
    (assets_dir / "run.png").write_bytes(png)
    (assets_dir / "theme.ogg").write_bytes(b"OggSsynthetic_theme")
    (assets_dir / "hit.wav").write_bytes(b"RIFFsyntheticWAVE")

    # Ruleset modifiers layer (ClassicLogicRuleset JSON)
    rules_payload = {
        "schema_version": 1,
        "preset": "custom",
        "halftime_recovery_percent": 115,
        "carrier_speed_scale_permille": 1050,
        "dribble_stamina_cost_normal": 3,
    }
    (asset_root / "rules.json").write_text(
        json.dumps(rules_payload, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    # Event triggers layer (ClassicHostStoryController trigger graph)
    triggers_payload = {
        "schema_version": 1,
        "graph_id": "qa_roundtrip_triggers",
        "rules": [
            {
                "rule_id": "qa_kickoff_briefing",
                "priority": 100,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "kickoff"},
                "then": [{"kind": "play_cutscene", "scene_id": "opening_briefing", "pause_clock": True}],
            },
            {
                "rule_id": "qa_halftime_tactics",
                "priority": 90,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "halftime"},
                "then": [{"kind": "play_cutscene", "scene_id": "halftime_tactics", "pause_clock": True}],
            },
        ],
    }
    (asset_root / "triggers.json").write_text(
        json.dumps(triggers_payload, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )

    # Shader preset layer (ClassicShaderPreset JSON)
    shader_payload = {
        "id": "crt_scanlines",
        "name": "qa_roundtrip_crt",
        "scanline_strength": 0.25,
        "mask_strength": 0.0,
        "warmth": 0.08,
    }
    (asset_root / "shader_preset.json").write_text(
        json.dumps(shader_payload, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )


def build_roundtrip_project() -> studio.StudioProject:
    manifest = studio.ModManifest.from_dict(
        {
            "schema_version": 1,
            "pack_id": "qa.creator.roundtrip",
            "version": "1.0.0",
            "title": {
                "en": "QA Creator Roundtrip Pack",
                "ar": "حزمة اختبار استوديو المبدع",
                "ja": "クリエイター往復テスト",
            },
            "description": {
                "en": "End-to-end Creator Studio to Classic engine smoke pack.",
                "ar": "حزمة تحقق شاملة من الاستوديو إلى المحرك الكلاسيكي.",
                "ja": "スタジオからクラシックエンジンへの往復検証パック。",
            },
            "author": "QA Soak",
            "license": "MIT",
            "target_engine_api": "1.0.0",
            "layers": {
                "rules": "rules.json",
                "events": "triggers.json",
                "shader": "shader_preset.json",
            },
        }
    )

    scene_opening = studio.SceneDocument.from_dict(
        {
            "format_version": 1,
            "id": "opening_briefing",
            "duration_ticks": 60,
            "fps": 60,
            "layers": [
                {
                    "id": "hero",
                    "kind": "character_sprite",
                    "asset_path": "assets/hero.png",
                    "keyframes": [
                        {
                            "tick": 0,
                            "x": 0,
                            "y": 0,
                            "scale_bp": 10000,
                            "opacity_bp": 10000,
                            "flip_x": False,
                            "flip_y": False,
                            "frame_index": 0,
                            "easing": "linear",
                        },
                        {
                            "tick": 20,
                            "x": 16,
                            "y": 4,
                            "scale_bp": 10000,
                            "opacity_bp": 10000,
                            "flip_x": False,
                            "flip_y": False,
                            "frame_index": 1,
                            "easing": "step",
                        },
                    ],
                }
            ],
            "camera_track": [
                {
                    "tick": 0,
                    "pan_x": 0,
                    "pan_y": 0,
                    "zoom_bp": 10000,
                    "shake_amplitude": 0,
                    "flash_alpha": 0,
                    "easing": "step",
                }
            ],
            "audio_cues": [
                {"id": "bgm_kickoff", "tick": 0, "bgm_cue": "assets/theme.ogg", "sfx_cue": ""},
                {"id": "sfx_whistle", "tick": 4, "bgm_cue": "", "sfx_cue": "assets/hit.wav"},
            ],
            "dialogue_cues": [
                {
                    "id": "kickoff_line_1",
                    "start_tick": 2,
                    "end_tick": 28,
                    "speaker": {"en": "Majid Kamel", "ar": "ماجد كامل", "ja": "大空翼"},
                    "text": {
                        "en": "Roundtrip kickoff! Choose wing play or center drive.",
                        "ar": "انطلاقة الاختبار! اختر اللعب على الجناح أو الاختراق من العمق.",
                        "ja": "キックオフ！サイド攻撃か中央突破を選ぼう。",
                    },
                    "choices": [
                        {
                            "id": "choice_wing",
                            "label": {"en": "Wing One-Two", "ar": "تمريرة الجناح", "ja": "サイドのワンツー"},
                            "target_id": "branch_wing",
                        },
                        {
                            "id": "choice_center",
                            "label": {"en": "Center Drive", "ar": "اختراق العمق", "ja": "中央突破"},
                            "target_id": "branch_center",
                        },
                    ],
                },
                {
                    "id": "kickoff_line_2",
                    "start_tick": 30,
                    "end_tick": 58,
                    "speaker": {"en": "Yassin", "ar": "ياسين", "ja": "岬太郎"},
                    "text": {
                        "en": "Custom roster, rules, shaders, and scripts are active!",
                        "ar": "التشكيلة المخصصة والقواعد والمظللات والبرمجيات نشطة الآن!",
                        "ja": "カスタム選手・ルール・シェーダー・スクリプトが有効です！",
                    },
                    "choices": [],
                },
            ],
            "markers": [
                {"id": "branch_wing", "tick": 30},
                {"id": "branch_center", "tick": 45},
            ],
        }
    )

    scene_halftime = studio.SceneDocument.from_dict(
        {
            "format_version": 1,
            "id": "halftime_tactics",
            "duration_ticks": 30,
            "fps": 60,
            "layers": [],
            "camera_track": [],
            "audio_cues": [],
            "dialogue_cues": [
                {
                    "id": "halftime_line_1",
                    "start_tick": 0,
                    "end_tick": 29,
                    "speaker": {"en": "Mazen", "ar": "مازن", "ja": "三杉淳"},
                    "text": {
                        "en": "Halftime recovery bonus stands ready.",
                        "ar": "مكافأة استعادة اللياقة بين الشوطين جاهزة.",
                        "ja": "ハーフタイムの回復ボーナスが準備完了です。",
                    },
                    "choices": [],
                }
            ],
            "markers": [],
        }
    )

    characters = studio.CharacterCatalog.from_dict(
        {
            "version": 1,
            "characters": [
                {
                    "id": 1,
                    "names": {"en": "Majid QA", "ar": "ماجد الاختبار", "ja": "翼テスト"},
                    "kit_palette": {"jersey": 4279724031, "socks": 4294967295},
                    "field_clips": {
                        "run": {"frames": ["assets/hero.png", "assets/run.png"], "frame_ticks": 2, "loop": True}
                    },
                    "portraits": {"determined": "assets/hero.png"},
                    "cinema_layers": {"face": "assets/hero.png"},
                    "special_moves": {"7": {"visual": "assets/hero.png", "sfx": "assets/hit.wav"}},
                },
                {
                    "id": 32,
                    "names": {"en": "Mazen QA", "ar": "مازن الاختبار", "ja": "三杉テスト"},
                    "kit_palette": {"jersey": 4288682751, "socks": 4294967295},
                    "field_clips": {
                        "run": {"frames": ["assets/run.png", "assets/hero.png"], "frame_ticks": 2, "loop": True}
                    },
                    "portraits": {"neutral": "assets/hero.png"},
                    "cinema_layers": {"face": "assets/hero.png"},
                    "special_moves": {"12": {"visual": "assets/hero.png", "sfx": "assets/hit.wav"}},
                },
            ],
        }
    )

    scripts = studio.ScriptPack.from_dict(
        {
            "version": 1,
            "variables": [dict(v) for v in studio.CLASSIC_HOST_SCRIPT_VARIABLES],
            "scripts": [
                {
                    "id": "qa_kickoff_hook",
                    "hook": "on_kickoff",
                    "enabled": True,
                    "source": (
                        "if (match_period == 1) { "
                        "banner_code = 42; "
                        "banner_triggered = true; "
                        "}"
                    ),
                },
                {
                    "id": "qa_halftime_hook",
                    "hook": "on_halftime",
                    "enabled": True,
                    "source": (
                        "if (difficulty_id != 0) { "
                        "halftime_recovery_bonus_bps = 1200bp; "
                        "stamina_drain_scale_bps = 9000bp; "
                        "banner_code = 77; "
                        "banner_triggered = true; "
                        "}"
                    ),
                },
            ],
        }
    )

    return studio.StudioProject(
        manifest=manifest,
        scenes=[scene_opening, scene_halftime],
        characters=characters,
        scripts=scripts,
    )


def _run_checked(cmd: list[str], *, cwd: pathlib.Path, env: dict[str, str] | None = None, timeout: int = 30) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        cmd,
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
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"STDOUT:\n{proc.stdout.strip()}\nSTDERR:\n{proc.stderr.strip()}"
        )
    return proc


def run_roundtrip(build_dir: pathlib.Path, *, verbose: bool = False) -> dict[str, object]:
    t0 = time.perf_counter()

    runtime_tests = build_dir / _exe_name("match-runtime-tests")
    match_lab = build_dir / _exe_name("captain-match-lab")
    sdl_host = build_dir / _exe_name("captain-classic-sdl")
    win32_host = build_dir / _exe_name("captain-match-window")
    for req in (runtime_tests, match_lab, sdl_host, win32_host):
        if not req.is_file():
            raise FileNotFoundError(f"Missing build artifact: {req}")

    with tempfile.TemporaryDirectory(prefix="cmj-creator-roundtrip-") as tmp:
        root = pathlib.Path(tmp)
        asset_root = root / "studio_assets"
        asset_root.mkdir(parents=True, exist_ok=True)
        _write_synthetic_assets(asset_root)

        project = build_roundtrip_project()
        export_dir = root / "exported_mod_pack"
        t_export0 = time.perf_counter()
        studio.export_classic_mod_pack(project, export_dir, asset_root)
        export_s = time.perf_counter() - t_export0

        expected_files = (
            "manifest.json",
            "story_pack.json",
            "roster_override.json",
            "scripts.json",
            "rules.json",
            "triggers.json",
            "shader_preset.json",
        )
        for rel in expected_files:
            if not (export_dir / rel).is_file():
                raise AssertionError(f"Exported mod pack missing expected file: {rel}")

        exported_manifest = json.loads((export_dir / "manifest.json").read_text(encoding="utf-8"))
        for layer_key in ("dialogue", "roster", "rules", "events", "shader"):
            if layer_key not in exported_manifest.get("layers", {}):
                raise AssertionError(f"Exported manifest.json missing layer key: {layer_key}")

        exported_story = json.loads((export_dir / "story_pack.json").read_text(encoding="utf-8"))
        if len(exported_story.get("scenes", [])) != 2:
            raise AssertionError(f"Expected 2 exported scenes, got {len(exported_story.get('scenes', []))}")
        first_lines = exported_story["scenes"][0].get("lines", [])
        has_exported_choices = any(bool(line.get("choices")) for line in first_lines)

        t_val0 = time.perf_counter()
        inproc_report = validator.validate_pack(export_dir)
        if not inproc_report.get("valid") or inproc_report.get("errors"):
            raise AssertionError(f"In-process classic_mod_validator failed: {inproc_report}")
        cli_val = _run_checked(
            [sys.executable, str(TOOLS_DIR / "classic_mod_validator.py"), str(export_dir)],
            cwd=REPO_ROOT,
        )
        cli_report = json.loads(cli_val.stdout)
        if not cli_report.get("valid") or cli_report.get("errors"):
            raise AssertionError(f"CLI classic_mod_validator failed: {cli_report}")
        validate_s = time.perf_counter() - t_val0

        # Prepare zero-ROM synthetic match pack + save
        scratch = root / "runtime_scratch"
        scratch.mkdir()
        pack_path = scratch / "roundtrip.cmjpack"
        pack_path.write_bytes(_synthetic_shot_pack())
        sess_path = scratch / "roundtrip.cmjsession"
        save_path = scratch / "roundtrip.cmjmatch"
        _run_checked([str(runtime_tests), "--write-synthetic-pass-target", str(sess_path)], cwd=scratch)
        _run_checked([str(match_lab), str(pack_path), str(sess_path), "--demo", "1", "5", "--save", str(save_path)], cwd=scratch)

        sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
        sdl_renders: dict[str, dict[str, object]] = {}
        win32_renders: dict[str, dict[str, object]] = {}

        t_hosts0 = time.perf_counter()
        for lang in LANGUAGES:
            sdl_bmp = scratch / f"sdl_{lang}.bmp"
            _run_checked(
                [
                    str(sdl_host),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(export_dir),
                    "--story-preview",
                    "--lang",
                    lang,
                    "--no-audio",
                    "--render-check",
                    str(sdl_bmp),
                ],
                cwd=build_dir,
                env=sdl_env,
                timeout=30,
            )
            w, h, nbytes, digest = _verify_bmp(sdl_bmp)
            sdl_renders[lang] = {"w": w, "h": h, "bytes": nbytes, "sha256": digest}

            win_bmp = scratch / f"win32_{lang}.bmp"
            _run_checked(
                [
                    str(win32_host),
                    str(pack_path),
                    "--resume",
                    str(save_path),
                    "--mod-pack",
                    str(export_dir),
                    "--story-preview",
                    "--language",
                    lang,
                    "--no-audio",
                    "--render-check",
                    str(win_bmp),
                ],
                cwd=build_dir,
                timeout=30,
            )
            ww, wh, wnbytes, wdigest = _verify_bmp(win_bmp)
            win32_renders[lang] = {"w": ww, "h": wh, "bytes": wnbytes, "sha256": wdigest}
        hosts_s = time.perf_counter() - t_hosts0

        sdl_hashes = {info["sha256"] for info in sdl_renders.values()}
        win32_hashes = {info["sha256"] for info in win32_renders.values()}
        if len(sdl_hashes) != len(LANGUAGES):
            raise AssertionError(f"SDL renders were not pairwise distinct across {LANGUAGES}: {sdl_renders}")
        if len(win32_hashes) != len(LANGUAGES):
            raise AssertionError(f"Win32 renders were not pairwise distinct across {LANGUAGES}: {win32_renders}")

    total_s = time.perf_counter() - t0
    summary = {
        "valid": True,
        "validator_files": len(cli_report["files"]),
        "validator_sha256": cli_report["sha256"],
        "exported_story_choices_present": has_exported_choices,
        "sdl_renders": sdl_renders,
        "win32_renders": win32_renders,
        "timings_s": {
            "export": round(export_s, 3),
            "validate": round(validate_s, 3),
            "hosts": round(hosts_s, 3),
            "total": round(total_s, 3),
        },
    }
    if verbose:
        print(json.dumps(summary, ensure_ascii=False, indent=2))
    return summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Creator Studio -> Validator -> Classic Engine smoke roundtrip")
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=REPO_ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic engine binaries (default: build/task013-msvc-final)",
    )
    parser.add_argument("--verbose", action="store_true", help="Print full JSON details")
    args = parser.parse_args(argv)

    summary = run_roundtrip(args.build_dir.resolve(), verbose=args.verbose)
    timings = summary["timings_s"]
    sdl_ar = summary["sdl_renders"]["ar"]
    win_ar = summary["win32_renders"]["ar"]
    print(
        "PASS: creator_to_engine_roundtrip "
        f"(files={summary['validator_files']}, "
        f"validator_sha256={summary['validator_sha256'][:12]}, "
        f"story_choices_exported={summary['exported_story_choices_present']}, "
        f"SDL[ar,en,ja]={sdl_ar['w']}x{sdl_ar['h']} distinct=3/3, "
        f"Win32[ar,en,ja]={win_ar['w']}x{win_ar['h']} distinct=3/3, "
        f"export={timings['export']}s, validate={timings['validate']}s, "
        f"hosts={timings['hosts']}s, total={timings['total']}s)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
