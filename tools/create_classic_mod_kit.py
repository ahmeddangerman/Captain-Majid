#!/usr/bin/env python3
"""Deterministic, zero-ROM Classic/Rebirth mod pack scaffolder (stdlib only).

Usage:
    python -B tools/create_classic_mod_kit.py --output-dir /tmp/my_mod --pack-id my.classic.mod --verify

Generates a self-contained, zero-ROM mod pack directory that passes both
``tools/classic_mod_validator.py`` and ``tools/audit_mod_kit_readiness.py``:
  - ``manifest.json`` (pack_id profile)
  - ``story_pack.json`` (trilingual EN/AR(RTL)/JA scene graph using verified engine kCueIds)
  - ``triggers.json`` (kickoff / goal event cutscene triggers)
  - ``roster_override.json`` (trilingual player name override starter)
  - ``localization.json`` (trilingual EN/AR(RTL)/JA starter UI & chant bundle)
  - ``dub_lines.csv`` (UTF-8 trilingual dub review table)
  - ``rules.json`` (``original`` for classic, ``story`` for rebirth)
  - ``shader_preset.json`` (CRT scanlines for classic, aperture grille + bloom manifest for rebirth)
  - Optional ``hd2d_look_bundle.json`` + ``grade_template.cdl`` (via ``resolve_hd2d_look_bridge.py``;
    enabled by default for ``rebirth`` or when ``--hd2d-preset`` is passed)
  - Optional ``audio_pack/audio_pack.json`` + deterministic PCM WAV cues (``--include-starter-audio``)
  - ``README.md``

Refuses symlinks/reparse points, private/forbidden trees (e.g. ``Captain-Majid-analysis``,
``.git``, ``.venv``, ``private``), protected repository directories, and non-empty targets
unless ``--force`` is supplied. Emits zero ROM or ``.cmj*`` files.
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import math
import os
from pathlib import Path
import re
import struct
import sys
import tempfile
from typing import Any, Dict, List, Mapping, Optional, Sequence, Tuple
import wave

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

try:
    from tools import audit_mod_kit_readiness as readiness_audit
    from tools import classic_mod_validator as validator
    from tools import resolve_hd2d_look_bridge as look_bridge
except ImportError:  # pragma: no cover - direct script execution fallback
    if str(TOOLS_DIR) not in sys.path:
        sys.path.insert(0, str(TOOLS_DIR))
    import audit_mod_kit_readiness as readiness_audit  # type: ignore[no-redef]
    import classic_mod_validator as validator  # type: ignore[no-redef]
    import resolve_hd2d_look_bridge as look_bridge  # type: ignore[no-redef]


PROFILES = ("classic", "rebirth")
VALID_HD2D_PRESETS = look_bridge.LOOK_BUNDLE_PRESET_ORDER
DEFAULT_REBIRTH_HD2D_PRESET = "tsubasa_hd2d_night_floodlight"

# Verified subset of engine/src/classic_agy_audio_mixer.cpp kCueIds (26 cues).
VERIFIED_AUDIO_CUE_IDS = frozenset({
    "title_theme",
    "pre_match_briefing",
    "home_possession_bgm",
    "away_possession_bgm",
    "penalty_area_tension_bgm",
    "special_duel_bgm",
    "halftime_tactics_bgm",
    "victory_result_bgm",
    "defeat_result_bgm",
    "penalty_shootout_bgm",
    "menu_cursor",
    "menu_confirm",
    "menu_cancel",
    "referee_whistle_short",
    "referee_whistle_long",
    "ball_kick_pass",
    "ball_kick_shot",
    "special_shot_charge",
    "special_shot_roar",
    "tackle_impact",
    "player_blow_away",
    "keeper_catch",
    "keeper_punch",
    "goal_post_clang",
    "crowd_goal_cheer",
    "text_typewriter_blip",
})

PROTECTED_REPO_SUBTREES = (
    REPO_ROOT,
    REPO_ROOT / "engine",
    REPO_ROOT / "tools",
    REPO_ROOT / "docs",
    REPO_ROOT / "examples",
    REPO_ROOT / "build",
)

BIDI_OVERRIDES = ("\u202D", "\u202E")
ISOLATE_OPENERS = ("\u2066", "\u2067", "\u2068")
ISOLATE_CLOSER = "\u2069"

DEFAULT_TITLES: Dict[str, Dict[str, str]] = {
    "classic": {
        "en": "Classic Custom Starter Mod",
        "ar": "حزمة بداية مخصصة للطور الكلاسيكي",
        "ja": "クラシックカスタム入門モッド",
    },
    "rebirth": {
        "en": "Rebirth Custom Showcase Mod",
        "ar": "حزمة استعراض مخصصة لطور ريبيرث",
        "ja": "リバースカスタム演出モッド",
    },
}

DEFAULT_DESCRIPTIONS: Dict[str, Dict[str, str]] = {
    "classic": {
        "en": "Zero-ROM Classic starter mod pack with trilingual dialogue, event triggers, player names, and CRT preset.",
        "ar": "حزمة بداية كلاسيكية خالية من الروم مع حوار ثلاثي اللغات وأحداث وأسماء لاعبين ومظهر CRT.",
        "ja": "ROM不要のクラシック入門モッド。3言語ストーリー・トリガー・選手名・CRT設定を含みます。",
    },
    "rebirth": {
        "en": "Zero-ROM Rebirth starter mod pack with trilingual dialogue, stadium shader presets, and HD-2D look bundle.",
        "ar": "حزمة بداية ريبيرث خالية من الروم مع حوار ثلاثي اللغات ومظللات الملعب وحزمة مظهر HD-2D.",
        "ja": "ROM不要のリバース入門モッド。3言語ストーリー・照明シェーダー・HD-2Dルックバンドルを収録。",
    },
}


class ScaffoldError(ValueError):
    """Raised when scaffolder inputs or destination paths are invalid or unsafe."""


def _is_within(path: Path, parent: Path) -> bool:
    p = os.path.normcase(os.path.abspath(path))
    q = os.path.normcase(os.path.abspath(parent))
    return p == q or p.startswith(q.rstrip("\\/") + os.sep)


def validate_pack_id(pack_id: str) -> str:
    if not isinstance(pack_id, str) or not pack_id:
        raise ScaffoldError("Invalid --pack-id: must be a non-empty string")
    if pack_id in (".", "..") or not validator.IDENTIFIER.fullmatch(pack_id):
        raise ScaffoldError(
            f"Invalid --pack-id {pack_id!r}: must match {validator.IDENTIFIER.pattern}"
        )
    if validator.RESERVED.fullmatch(pack_id) or validator.forbidden_extension(pack_id):
        raise ScaffoldError(f"Invalid --pack-id {pack_id!r}: reserved name or forbidden suffix")
    return pack_id


def validate_hd2d_preset(preset: Optional[str]) -> Optional[str]:
    if preset is None:
        return None
    if preset not in VALID_HD2D_PRESETS:
        raise ScaffoldError(
            f"Unknown --hd2d-preset {preset!r}; expected one of: {', '.join(VALID_HD2D_PRESETS)}"
        )
    return preset


def _validate_title_text(value: str, lang: str) -> str:
    if not isinstance(value, str):
        raise ScaffoldError(f"--title-{lang} must be a string")
    cleaned = value.strip()
    if not cleaned:
        raise ScaffoldError(f"--title-{lang} must not be empty or whitespace-only")
    if "\ufffd" in cleaned or "\x00" in cleaned:
        raise ScaffoldError(f"--title-{lang} contains invalid Unicode or NUL characters")
    try:
        cleaned.encode("utf-8", errors="strict")
    except UnicodeError as exc:
        raise ScaffoldError(f"--title-{lang} is not valid UTF-8: {exc}") from exc
    for ch in BIDI_OVERRIDES:
        if ch in cleaned:
            raise ScaffoldError(f"--title-{lang} must not contain bidi override U+{ord(ch):04X}")
    opened = sum(cleaned.count(o) for o in ISOLATE_OPENERS)
    closed = cleaned.count(ISOLATE_CLOSER)
    if opened != closed:
        raise ScaffoldError(f"--title-{lang} has unbalanced bidi isolates")
    return cleaned


def _safe_identifier(pack_id: str, suffix: str = "") -> str:
    raw = re.sub(r"[^A-Za-z0-9_]+", "_", pack_id).strip("_") or "custom_mod"
    ident = f"{raw}{suffix}"
    return ident[:64]


def _check_no_private_or_forbidden_tree(target: Path) -> None:
    abs_path = Path(os.path.abspath(target))
    if not abs_path.name or abs_path == abs_path.parent:
        raise ScaffoldError(f"Refusing filesystem root as output directory: {abs_path}")

    for part in abs_path.parts:
        low = part.lower()
        if (
            low in validator.PRIVATE_NAMES
            or low.startswith(".env")
            or low.startswith("credentials.")
            or low.startswith("secrets.")
        ):
            raise ScaffoldError(f"Refusing to scaffold inside private/forbidden directory component {part!r}: {abs_path}")

    if validator.forbidden_extension(abs_path.name) or validator.RESERVED.fullmatch(abs_path.name):
        raise ScaffoldError(f"Refusing unsafe or forbidden output folder name: {abs_path.name!r}")

    if _is_within(abs_path, REPO_ROOT / ".git"):
        raise ScaffoldError(f"Refusing to scaffold inside .git: {abs_path}")
    for protected in PROTECTED_REPO_SUBTREES[1:]:
        if _is_within(abs_path, protected):
            raise ScaffoldError(f"Refusing to scaffold inside protected repository directory: {abs_path}")
    if os.path.normcase(os.path.abspath(abs_path)) == os.path.normcase(os.path.abspath(REPO_ROOT)):
        raise ScaffoldError(f"Refusing repository root as output directory: {abs_path}")


def _check_no_links_on_path_or_children(target: Path) -> None:
    # Inspect target and all existing ancestor directories for symlinks/reparse points.
    for ancestor in (target, *target.parents):
        if os.path.lexists(ancestor) and validator.is_link(ancestor):
            raise ScaffoldError(f"Refusing symbolic link or reparse point in output path: {ancestor}")

    if os.path.lexists(target):
        if not target.is_dir():
            raise ScaffoldError(f"Output path exists and is not a directory: {target}")
        for dirpath, dirnames, filenames in os.walk(target, followlinks=False):
            dp = Path(dirpath)
            for name in (*dirnames, *filenames):
                child = dp / name
                if validator.is_link(child):
                    raise ScaffoldError(f"Refusing symbolic link or reparse point inside existing output: {child}")


def _validate_output_dir(output_dir: Path, *, force: bool) -> Path:
    if not isinstance(output_dir, (str, Path)) or not str(output_dir).strip():
        raise ScaffoldError("--output-dir must be a non-empty path")
    target = Path(os.path.abspath(output_dir))
    _check_no_private_or_forbidden_tree(target)
    _check_no_links_on_path_or_children(target)

    if os.path.lexists(target):
        if not target.is_dir():
            raise ScaffoldError(f"Output path exists and is not a directory: {target}")
        existing = list(target.iterdir())
        if existing and not force:
            raise ScaffoldError(
                f"Output directory is non-empty ({len(existing)} item(s)); pass --force to overwrite: {target}"
            )
    else:
        # Parent may exist or be created; ensure no existing ancestor is a non-directory or link.
        parent = target.parent
        while parent != parent.parent and not os.path.lexists(parent):
            parent = parent.parent
        if os.path.lexists(parent) and not parent.is_dir():
            raise ScaffoldError(f"Output parent path is not a directory: {parent}")

    return target


def _json_bytes(obj: Any) -> bytes:
    return (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode("utf-8")


def _synthesize_tone_wav_bytes(*, freq_hz: float, duration_ms: int, amplitude: float, sample_rate: int = 22050) -> bytes:
    """Create a deterministic 16-bit mono PCM RIFF/WAVE tone with soft attack/decay."""
    nframes = max(1, (sample_rate * duration_ms) // 1000)
    fade_frames = max(1, min(nframes // 4, sample_rate // 100))
    samples: List[int] = []
    for i in range(nframes):
        env = 1.0
        if i < fade_frames:
            env = (i + 1) / float(fade_frames)
        elif i >= nframes - fade_frames:
            env = max(0.0, (nframes - i) / float(fade_frames))
        val = int(round(32767.0 * amplitude * env * math.sin(2.0 * math.pi * freq_hz * (i / float(sample_rate)))))
        samples.append(max(-32767, min(32767, val)))

    buf = io.BytesIO()
    with wave.open(buf, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(struct.pack(f"<{len(samples)}h", *samples))
    return buf.getvalue()


def _build_dub_lines_csv(pack_id: str, profile: str) -> bytes:
    buf = io.StringIO()
    writer = csv.writer(buf, lineterminator="\n")
    writer.writerow(["line_id", "scene_id", "speaker_id", "cue_id", "en", "ar", "ja", "dub_notes"])
    if profile == "classic":
        writer.writerow([
            "starter_01",
            "starter_kickoff",
            "tsubasa",
            "home_possession_bgm",
            "Kickoff! Move the ball cleanly down the wing.",
            "ضربة البداية! حرك الكرة بسلاسة على الجناح.",
            "キックオフ！サイドから正確に攻め上がろう。",
            f"Starter kickoff line for {pack_id}",
        ])
        writer.writerow([
            "starter_02",
            "starter_victory",
            "misaki",
            "victory_result_bgm",
            "Great teamwork! Keep focus until the final whistle.",
            "عمل جماعي رائع! حافظ على التركيز حتى صافرة النهاية.",
            "素晴らしい連携だ！終了の笛まで集中しよう。",
            "Starter victory line",
        ])
    else:
        writer.writerow([
            "rebirth_01",
            "starter_kickoff",
            "tsubasa",
            "home_possession_bgm",
            "The stadium lights are set! Charge up the special shot.",
            "أضواء الملعب جاهزة! اشحن التسديدة الخاصة الآن.",
            "スタジアムの照明が点灯！必殺シュートを狙え。",
            f"Rebirth kickoff line for {pack_id}",
        ])
        writer.writerow([
            "rebirth_02",
            "starter_victory",
            "wakabayashi",
            "victory_result_bgm",
            "A decisive finish under the floodlights!",
            "حسم رائع تحت الأضواء الكاشفة!",
            "ナイター照明の下での見事なフィニッシュだ！",
            "Rebirth victory line",
        ])
    return buf.getvalue().encode("utf-8")


def _build_readme(pack_id: str, title: Mapping[str, str], profile: str, hd2d_preset: Optional[str],
                  include_starter_audio: bool) -> bytes:
    lines = [
        f"# {title['en']} (`{pack_id}`)",
        "",
        f"Zero-ROM **{profile}** starter mod pack scaffolded by `tools/create_classic_mod_kit.py`.",
        "",
        "## Included Files",
        "",
        "- `manifest.json`: Mod manifest declaring layers (`dialogue`, `events`, `roster`, `shader`, `rules`"
        + (", `audio`" if include_starter_audio else "") + ").",
        "- `story_pack.json`: Trilingual (EN / AR RTL / JA) starter scenes using verified engine cue IDs (`home_possession_bgm`, `victory_result_bgm`).",
        "- `triggers.json`: Kickoff and goal event triggers.",
        "- `roster_override.json`: Trilingual player name override starter.",
        "- `localization.json`: Trilingual UI/chant text bundle.",
        "- `dub_lines.csv`: UTF-8 trilingual dub review table.",
        "- `rules.json`: Ruleset preset (`" + ("original" if profile == "classic" else "story") + "`).",
        "- `shader_preset.json`: Starter shader preset configuration.",
    ]
    if hd2d_preset is not None:
        lines.extend([
            f"- `hd2d_look_bundle.json`: Engine-validated HD-2D look bundle preset (`{hd2d_preset}`).",
            "- `grade_template.cdl`: Companion ASC CDL color grade exported via `tools/resolve_hd2d_look_bridge.py`.",
        ])
    if include_starter_audio:
        lines.extend([
            "- `audio_pack/audio_pack.json`: Starter audio override manifest using valid `kCueIds`.",
            "- `audio_pack/starter_blip.wav`, `audio_pack/starter_whistle.wav`: Deterministic 16-bit mono PCM WAV cues.",
        ])
    lines.extend([
        "",
        "## Validate Before Sharing",
        "",
        "```powershell",
        ".\\.venv\\Scripts\\python.exe -B tools\\classic_mod_validator.py <pack-dir>",
        ".\\.venv\\Scripts\\python.exe -B tools\\audit_mod_kit_readiness.py --mod-dir <pack-dir>",
        "```",
        "",
    ])
    return "\n".join(lines).encode("utf-8")


def build_mod_kit_files(
    *,
    pack_id: str,
    title_en: Optional[str] = None,
    title_ar: Optional[str] = None,
    title_ja: Optional[str] = None,
    profile: str = "classic",
    hd2d_preset: Optional[str] = None,
    include_starter_audio: bool = False,
) -> Tuple[Dict[str, bytes], Dict[str, Any]]:
    """Build deterministic ``{relative_posix_path: bytes}`` for a Classic or Rebirth mod kit."""
    if profile not in PROFILES:
        raise ScaffoldError(f"Unknown --profile {profile!r}; expected one of: {', '.join(PROFILES)}")
    clean_pack_id = validate_pack_id(pack_id)

    effective_hd2d = hd2d_preset
    if effective_hd2d is None and profile == "rebirth":
        effective_hd2d = DEFAULT_REBIRTH_HD2D_PRESET
    effective_hd2d = validate_hd2d_preset(effective_hd2d)

    defaults = DEFAULT_TITLES[profile]
    title = {
        "en": _validate_title_text(defaults["en"] if title_en is None else title_en, "en"),
        "ar": _validate_title_text(defaults["ar"] if title_ar is None else title_ar, "ar"),
        "ja": _validate_title_text(defaults["ja"] if title_ja is None else title_ja, "ja"),
    }
    description = dict(DEFAULT_DESCRIPTIONS[profile])

    layers: Dict[str, str] = {
        "dialogue": "story_pack.json",
        "events": "triggers.json",
        "roster": "roster_override.json",
        "shader": "shader_preset.json",
        "rules": "rules.json",
    }
    if include_starter_audio:
        layers["audio"] = "audio_pack/audio_pack.json"

    manifest = {
        "schema_version": 1,
        "pack_id": clean_pack_id,
        "version": "1.0.0",
        "title": title,
        "description": description,
        "author": "Captain Majid Mod Author",
        "license": "MIT",
        "target_engine_api": "1.0.0",
        "layers": layers,
    }

    kickoff_cue = "home_possession_bgm"
    victory_cue = "victory_result_bgm"
    assert kickoff_cue in VERIFIED_AUDIO_CUE_IDS and victory_cue in VERIFIED_AUDIO_CUE_IDS

    if profile == "classic":
        kickoff_body = {
            "en": "Kickoff! Pass cleanly down the wing or drive through the center.",
            "ar": "ضربة البداية! مرر الكرة على الجناح أو انطلق من العمق.",
            "ja": "キックオフ！サイドへ展開するか中央突破を狙おう。",
        }
        victory_speaker = {"en": "Taro Misaki", "ar": "تارو ميساكي", "ja": "岬太郎"}
        victory_body = {
            "en": "Great teamwork! Hold our shape until the final whistle.",
            "ar": "عمل جماعي رائع! حافظ على التوازن حتى صافرة النهاية.",
            "ja": "素晴らしい連携だ！終了の笛まで集中を切らさないぞ。",
        }
        victory_portrait = "misaki"
    else:
        kickoff_body = {
            "en": "The stadium lights blaze! Unleash your signature strike!",
            "ar": "أضواء الملعب تتألق! أطلق تسديدتك الخاصة الآن!",
            "ja": "スタジアムの照明が輝く！必殺シュートを解き放て！",
        }
        victory_speaker = {"en": "Genzo Wakabayashi", "ar": "غينزو واكاباياشي", "ja": "若林源三"}
        victory_body = {
            "en": "Every big moment responds to your custom lighting and grade.",
            "ar": "كل لحظة حاسمة تستجيب لإضاءتك وتدرج الألوان المخصص.",
            "ja": "すべての名場面がカスタム照明とカラーグレーディングに連動する。",
        }
        victory_portrait = "wakabayashi"

    story_pack = {
        "format_version": 1,
        "script_id": _safe_identifier(clean_pack_id, "_story"),
        "entry_scene_id": "starter_kickoff",
        "scenes": [
            {
                "scene_id": "starter_kickoff",
                "background_key": "pitch_kickoff" if profile == "classic" else "stadium_night_floodlights",
                "default_bgm_cue": kickoff_cue,
                "provenance": "custom_script",
                "skippable": True,
                "lines": [
                    {
                        "left_portrait": {"portrait_id": "tsubasa", "expression": "determined", "mirror_horizontal": False},
                        "right_portrait": {"portrait_id": victory_portrait, "expression": "focused", "mirror_horizontal": True},
                        "active_slot": "left",
                        "speaker": {"en": "Tsubasa Ozora", "ar": "تسوباسا أوزورا", "ja": "大空翼"},
                        "body": kickoff_body,
                        "choices": [
                            {
                                "choice_id": "advance_play",
                                "label": {"en": "Attack Together", "ar": "هجوم جماعي", "ja": "連携攻撃"},
                                "next_scene_id": "starter_victory",
                            },
                            {
                                "choice_id": "play_on",
                                "label": {"en": "Keep Playing", "ar": "متابعة اللعب", "ja": "試合を続ける"},
                                "next_scene_id": "",
                            },
                        ],
                    }
                ],
            },
            {
                "scene_id": "starter_victory",
                "background_key": "locker_room" if profile == "classic" else "stadium_floodlight_surge",
                "default_bgm_cue": victory_cue,
                "provenance": "custom_script",
                "skippable": True,
                "lines": [
                    {
                        "left_portrait": {"portrait_id": victory_portrait, "expression": "smiling", "mirror_horizontal": False},
                        "active_slot": "left",
                        "speaker": victory_speaker,
                        "body": victory_body,
                    }
                ],
            },
        ],
    }

    triggers = {
        "schema_version": 1,
        "graph_id": _safe_identifier(clean_pack_id, "_triggers"),
        "rules": [
            {
                "rule_id": "starter_kickoff_cutscene",
                "priority": 100,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "kickoff"},
                "then": [{"kind": "play_cutscene", "scene_id": "starter_kickoff", "pause_clock": True}],
            },
            {
                "rule_id": "starter_goal_cutscene",
                "priority": 90,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "goal_scored"},
                "then": [{"kind": "play_cutscene", "scene_id": "starter_victory", "pause_clock": True}],
            },
        ],
    }

    roster_override = {
        "schema_version": 1,
        "mod_id": _safe_identifier(clean_pack_id, "_roster"),
        "version": "1.0.0",
        "title": title,
        "author": "Captain Majid Mod Author",
        "target_mode": "classic_override" if profile == "classic" else "rebirth_mod",
        "players": [
            {
                "actor_id": 10,
                "display_name": {"en": "Tsubasa Ozora", "ar": "تسوباسا أوزورا", "ja": "大空翼"},
                "base_guts": 130 if profile == "classic" else 140,
            }
        ],
    }

    localization = {
        "schema_version": 1,
        "pack_id": clean_pack_id,
        "title": title,
        "strings": {
            "hud_banner": {
                "en": "Custom Mod Active",
                "ar": "التعديل المخصص مفعل",
                "ja": "カスタムモッド有効",
            },
            "halftime_call": {
                "en": "Adjust formation for the second half!",
                "ar": "اضبط التشكيلة للشوط الثاني!",
                "ja": "後半に向けてフォーメーションを調整しよう！",
            },
            "victory_chant": {
                "en": "Victory belongs to the team!",
                "ar": "الفوز للفريق بأكمله!",
                "ja": "勝利はチーム全員のものだ！",
            },
        },
    }

    rules = {
        "schema_version": 1,
        "preset": "original" if profile == "classic" else "story",
    }

    if profile == "classic":
        shader_preset: Dict[str, Any] = {
            "id": "crt_scanlines",
            "name": "starter_crt",
            "scanline_strength": 0.25,
            "mask_strength": 0.0,
            "warmth": 0.06,
        }
    else:
        shader_preset = {
            "format_version": 1,
            "active_preset": "rebirth_spotlight_crt",
            "presets": [
                {
                    "id": "crt_aperture_grille",
                    "name": "rebirth_spotlight_crt",
                    "scanline_strength": 0.20,
                    "mask_strength": 0.14,
                    "bloom_strength": 0.30,
                    "saturation": 1.12,
                    "warmth": 0.04,
                    "vignette_strength": 0.18,
                },
                {
                    "id": "crisp_pixel",
                    "name": "rebirth_crisp",
                    "scanline_strength": 0.0,
                    "mask_strength": 0.0,
                    "bloom_strength": 0.0,
                    "saturation": 1.0,
                    "warmth": 0.0,
                    "vignette_strength": 0.0,
                },
            ],
        }

    files: Dict[str, bytes] = {
        "manifest.json": _json_bytes(manifest),
        "story_pack.json": _json_bytes(story_pack),
        "triggers.json": _json_bytes(triggers),
        "roster_override.json": _json_bytes(roster_override),
        "localization.json": _json_bytes(localization),
        "dub_lines.csv": _build_dub_lines_csv(clean_pack_id, profile),
        "rules.json": _json_bytes(rules),
        "shader_preset.json": _json_bytes(shader_preset),
        "README.md": _build_readme(clean_pack_id, title, profile, effective_hd2d, include_starter_audio),
    }

    if effective_hd2d is not None:
        bundle_obj = look_bridge.preset_bundle(effective_hd2d)
        files["hd2d_look_bundle.json"] = _json_bytes({"hd2d_look_bundle": bundle_obj})
        cdl_outputs = look_bridge.resolve_outputs_for_bundle({"name": effective_hd2d}, ["cdl"])
        files["grade_template.cdl"] = cdl_outputs[".cdl"].encode("utf-8")

    if include_starter_audio:
        blip_cue = "text_typewriter_blip"
        whistle_cue = "referee_whistle_short"
        assert blip_cue in VERIFIED_AUDIO_CUE_IDS and whistle_cue in VERIFIED_AUDIO_CUE_IDS
        audio_manifest = {
            "format_version": 1,
            "pack_name": f"{title['en']} Audio",
            "track_overrides": {
                blip_cue: {"path": "starter_blip.wav"},
                whistle_cue: {"path": "starter_whistle.wav"},
            },
        }
        files["audio_pack/audio_pack.json"] = _json_bytes(audio_manifest)
        files["audio_pack/starter_blip.wav"] = _synthesize_tone_wav_bytes(
            freq_hz=880.0, duration_ms=50, amplitude=0.20
        )
        files["audio_pack/starter_whistle.wav"] = _synthesize_tone_wav_bytes(
            freq_hz=2400.0, duration_ms=120, amplitude=0.25
        )

    for rel in files:
        if validator.unsafe_path(rel) or validator.forbidden_extension(rel) or validator.private_path(rel):
            raise ScaffoldError(f"Internal error: generated unsafe/forbidden file path {rel!r}")

    meta = {
        "pack_id": clean_pack_id,
        "profile": profile,
        "hd2d_preset": effective_hd2d,
        "include_starter_audio": include_starter_audio,
        "title": title,
    }
    return files, meta


def _write_files_safely(target: Path, files: Mapping[str, bytes]) -> None:
    target.mkdir(parents=True, exist_ok=True)
    # Re-verify target directory after creation in case of concurrent link substitution.
    _check_no_links_on_path_or_children(target)

    staged: List[Tuple[str, Path]] = []
    try:
        for rel in sorted(files):
            dest = target / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            if validator.is_link(dest.parent):
                raise ScaffoldError(f"Refusing symlink/reparse point directory: {dest.parent}")
            if os.path.lexists(dest) and validator.is_link(dest):
                raise ScaffoldError(f"Refusing to overwrite symlink/reparse point: {dest}")
            fd, tmp = tempfile.mkstemp(prefix=".ct2mod-", suffix=".tmp", dir=str(dest.parent))
            with os.fdopen(fd, "wb") as handle:
                handle.write(files[rel])
            staged.append((tmp, dest))
        for tmp, dest in staged:
            os.replace(tmp, dest)
    except BaseException:
        for tmp, _dest in staged:
            try:
                os.unlink(tmp)
            except OSError:
                pass
        raise


def create_mod_kit(
    *,
    output_dir: Path | str,
    pack_id: Optional[str] = None,
    title_en: Optional[str] = None,
    title_ar: Optional[str] = None,
    title_ja: Optional[str] = None,
    profile: str = "classic",
    hd2d_preset: Optional[str] = None,
    include_starter_audio: bool = False,
    force: bool = False,
    verify: bool = False,
) -> Dict[str, Any]:
    """Scaffold a zero-ROM Classic/Rebirth mod kit and optionally verify it."""
    if profile not in PROFILES:
        raise ScaffoldError(f"Unknown --profile {profile!r}; expected one of: {', '.join(PROFILES)}")
    target = _validate_output_dir(Path(output_dir), force=force)
    eff_pack_id = pack_id if pack_id is not None else f"custom.{profile}.starter"
    files, meta = build_mod_kit_files(
        pack_id=eff_pack_id,
        title_en=title_en,
        title_ar=title_ar,
        title_ja=title_ja,
        profile=profile,
        hd2d_preset=hd2d_preset,
        include_starter_audio=include_starter_audio,
    )
    _write_files_safely(target, files)

    result: Dict[str, Any] = {
        "output_dir": target.as_posix(),
        "pack_id": meta["pack_id"],
        "profile": meta["profile"],
        "hd2d_preset": meta["hd2d_preset"],
        "include_starter_audio": meta["include_starter_audio"],
        "files": sorted(files.keys()),
        "verified": False,
        "ready": None,
    }

    if verify:
        val_report = validator.validate_pack(target)
        aud_report = readiness_audit.audit_mod_kit(target, run_release_gate=True)
        is_ready = bool(
            val_report.get("valid")
            and not val_report.get("errors")
            and aud_report.get("ready")
            and aud_report.get("summary", {}).get("fail", 1) == 0
        )
        result["verified"] = True
        result["ready"] = is_ready
        result["validator"] = {
            "valid": val_report.get("valid"),
            "sha256": val_report.get("sha256"),
            "errors": val_report.get("errors", []),
        }
        result["readiness"] = {
            "ready": aud_report.get("ready"),
            "summary": aud_report.get("summary"),
        }
        if not is_ready:
            result["readiness"]["checks"] = aud_report.get("checks", [])

    return result


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Deterministic, zero-ROM Classic/Rebirth mod pack scaffolder.",
    )
    parser.add_argument("--output-dir", type=Path, required=True, help="Destination mod pack directory.")
    parser.add_argument(
        "--pack-id",
        default=None,
        help="Portable pack identifier (default: custom.<profile>.starter).",
    )
    parser.add_argument("--title-en", default=None, help="English pack title override.")
    parser.add_argument("--title-ar", default=None, help="Arabic (logical RTL) pack title override.")
    parser.add_argument("--title-ja", default=None, help="Japanese pack title override.")
    parser.add_argument(
        "--profile",
        choices=PROFILES,
        default="classic",
        help="Starter profile: classic (2D flat default) or rebirth (HD-2D look + bloom shader).",
    )
    parser.add_argument(
        "--hd2d-preset",
        default=None,
        help=(
            "Optional HD-2D look bundle preset from resolve_hd2d_look_bridge.py "
            f"({', '.join(VALID_HD2D_PRESETS)}; rebirth defaults to {DEFAULT_REBIRTH_HD2D_PRESET})."
        ),
    )
    parser.add_argument(
        "--include-starter-audio",
        action="store_true",
        help="Generate audio_pack/audio_pack.json and deterministic starter WAV cues.",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Allow scaffolding into an existing non-empty directory (never follows symlinks/reparse points).",
    )
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Run classic_mod_validator and audit_mod_kit_readiness on the created pack and fail if not READY.",
    )
    parser.add_argument("--json", action="store_true", help="Print deterministic JSON summary to stdout.")
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        result = create_mod_kit(
            output_dir=args.output_dir,
            pack_id=args.pack_id,
            title_en=args.title_en,
            title_ar=args.title_ar,
            title_ja=args.title_ja,
            profile=args.profile,
            hd2d_preset=args.hd2d_preset,
            include_starter_audio=args.include_starter_audio,
            force=args.force,
            verify=args.verify,
        )
    except (ScaffoldError, OSError, look_bridge.LookBundleError) as exc:
        if args.json:
            sys.stdout.write(json.dumps({"ok": False, "error": str(exc)}, ensure_ascii=True, indent=2) + "\n")
        else:
            print(f"error: {exc}", file=sys.stderr)
        return 2

    if args.json:
        sys.stdout.write(json.dumps(result, ensure_ascii=False, indent=2) + "\n")
    else:
        print(f"Scaffolded {result['profile']} mod kit: {result['output_dir']} ({len(result['files'])} files)")
        if result["verified"]:
            s = result["readiness"]["summary"]
            verdict = "READY" if result["ready"] else "NOT READY"
            print(
                f"Verify {verdict}: validator_errors={len(result['validator']['errors'])}, "
                f"pass={s['pass']} warn={s['warn']} fail={s['fail']} skip={s['skip']}"
            )

    if args.verify and not result["ready"]:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
