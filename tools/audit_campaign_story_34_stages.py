#!/usr/bin/env python3
"""Audit the 34-stage Vanilla Classic trilingual campaign story & interlude catalog."""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
from typing import Any


ROOT = pathlib.Path(__file__).resolve().parents[1]
CATALOG_HPP = ROOT / "engine" / "include" / "captain" / "classic_campaign_story_catalog.hpp"
CATALOG_CPP = ROOT / "engine" / "src" / "classic_campaign_story_catalog.cpp"
CATALOG_TESTS_CPP = ROOT / "engine" / "tests" / "classic_campaign_story_catalog_tests.cpp"

VALID_EXPRESSIONS = frozenset(
    {"neutral", "determined", "shocked", "shouting", "smiling", "exhausted"}
)
VALID_BGM_THEMES = frozenset(
    {
        "title_theme",
        "password_menu",
        "sao_paulo_match",
        "japan_youth_match",
        "world_youth_match",
        "brazil_final_match",
        "rival_duel_tension",
        "special_shot_climax",
        "halftime_tactics",
        "victory_fanfare",
        "defeat_reflect",
        "penalty_shootout",
    }
)
VALID_SFX_CUES = frozenset(
    {
        "cursor",
        "confirm",
        "cancel",
        "whistle_short",
        "whistle_long",
        "dribble",
        "pass",
        "tackle_clash",
        "special_charge",
        "shot_launch",
        "keeper_catch",
        "keeper_dive",
        "goal_roar",
        "post_clang",
        "trophy_fanfare",
        "menu_error",
    }
)
MIN_DWELL_FRAMES = 90
MAX_DWELL_FRAMES = 360
REQUIRED_BEAT_SLOTS = frozenset(
    {
        ("pre_match", "any"),
        ("halftime", "leading"),
        ("halftime", "tied"),
        ("halftime", "trailing"),
        ("rival_showdown", "any"),
        ("post_match", "victory"),
        ("post_match", "narrow_win"),
        ("post_match", "defeat_retry"),
    }
)

EXPECTED_MILESTONE_STAGES = (1, 6, 7, 15, 16, 25, 33, 34)
MAX_BEAT_DISPLAY_COLUMNS = 132
MAX_SPECIAL_CUE_DISPLAY_COLUMNS = 72
MAX_TITLE_DISPLAY_COLUMNS = 64

SPEAKER_ID_RE = re.compile(r"^[a-z0-9_]+$")
ARABIC_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF\uFB50-\uFDFF\uFE70-\uFEFF]")
JAPANESE_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF\uFF66-\uFF9F]")

VSDEVCMD_CANDIDATES = (
    pathlib.Path(
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat"
    ),
)


def expected_arc_for_stage(stage: int) -> str:
    if 1 <= stage <= 6:
        return "sao_paulo"
    if 7 <= stage <= 15:
        return "japan_youth"
    return "world_youth"


def is_cjk_wide(cp: int) -> bool:
    return (
        0x3000 <= cp <= 0x30FF
        or 0x31F0 <= cp <= 0x31FF
        or 0x3400 <= cp <= 0x4DBF
        or 0x4E00 <= cp <= 0x9FFF
        or 0xF900 <= cp <= 0xFAFF
        or 0xFF01 <= cp <= 0xFF60
    )


def measure_display_columns(text: str) -> int:
    cols = 0
    for ch in text:
        if unicodedata.category(ch) == "Cf" or unicodedata.combining(ch):
            continue
        cols += 2 if is_cjk_wide(ord(ch)) else 1
    return cols


def check_audio_and_dwell(entry: dict[str, Any], location: str, errors: list[str]) -> None:
    bgm = entry.get("bgm_theme")
    if bgm not in VALID_BGM_THEMES:
        errors.append(f"{location}: invalid bgm_theme {bgm!r}")
    sfx = entry.get("sfx_cue")
    if sfx not in VALID_SFX_CUES:
        errors.append(f"{location}: invalid sfx_cue {sfx!r}")
    dwell = entry.get("dwell_frames")
    if not isinstance(dwell, int) or isinstance(dwell, bool) or not (
        MIN_DWELL_FRAMES <= dwell <= MAX_DWELL_FRAMES
    ):
        errors.append(
            f"{location}: dwell_frames {dwell!r} outside {MIN_DWELL_FRAMES}..{MAX_DWELL_FRAMES}"
        )


def validate_arabic_isolation(text: str, location: str, errors: list[str]) -> None:
    depth = 0
    for idx, ch in enumerate(text):
        cp = ord(ch)
        if cp in (0x2066, 0x2067, 0x2068):
            depth += 1
        elif cp == 0x2069:
            depth -= 1
            if depth < 0:
                errors.append(f"{location} [ar]: unbalanced PDI (U+2069) at index {idx}")
                return
        elif ("0" <= ch <= "9" or "A" <= ch <= "Z" or "a" <= ch <= "z") and depth <= 0:
            errors.append(
                f"{location} [ar]: un-isolated ASCII/digit {ch!r} at index {idx}; "
                "wrap with U+2066..U+2069"
            )
            return
    if depth != 0:
        errors.append(f"{location} [ar]: unclosed directional isolate (U+2066..U+2069)")


def check_trilingual_obj(
    obj: Any, location: str, max_columns: int, errors: list[str]
) -> None:
    if not isinstance(obj, dict):
        errors.append(f"{location}: expected trilingual object, got {type(obj).__name__}")
        return
    for lang in ("en", "ar", "ja"):
        val = obj.get(lang)
        if not isinstance(val, str) or not val.strip():
            errors.append(f"{location} [{lang}]: empty or missing text")
            continue
        if "\ufffd" in val:
            errors.append(f"{location} [{lang}]: contains U+FFFD replacement character")
        cols = measure_display_columns(val)
        if cols > max_columns:
            errors.append(
                f"{location} [{lang}]: display columns {cols} exceed UI box budget {max_columns}"
            )
        if lang == "ar":
            if not ARABIC_RE.search(val):
                errors.append(f"{location} [ar]: missing genuine Arabic Unicode script")
            validate_arabic_isolation(val, location, errors)
        elif lang == "ja":
            if not JAPANESE_RE.search(val):
                errors.append(f"{location} [ja]: missing genuine Japanese Kana/Kanji script")


def find_prebuilt_executable() -> pathlib.Path | None:
    latest_src_mtime = max(
        p.stat().st_mtime for p in (CATALOG_HPP, CATALOG_CPP, CATALOG_TESTS_CPP) if p.is_file()
    )
    candidates: list[pathlib.Path] = []
    temp_dir = pathlib.Path(tempfile.gettempdir())
    for name in ("story-catalog-tests.exe", "story-catalog-tests"):
        candidates.append(temp_dir / name)
    build_dir = ROOT / "build"
    if build_dir.is_dir():
        for pattern in (
            "classic-campaign-story-catalog-tests.exe",
            "classic-campaign-story-catalog-tests",
        ):
            candidates.extend(build_dir.rglob(pattern))

    for cand in candidates:
        if cand.is_file() and cand.stat().st_mtime >= latest_src_mtime:
            return cand
    return None


def run_export_from_exe(
    exe: pathlib.Path, verify_tests: bool = True
) -> tuple[str, str, list[tuple[int, int, str]]]:
    if verify_tests:
        subprocess.run(
            [str(exe)],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=True,
        )
    proc1 = subprocess.run(
        [str(exe), "--export-json"],
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=True,
    )
    proc2 = subprocess.run(
        [str(exe), "--export-json"],
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=True,
    )
    templates: list[tuple[int, int, str]] = []
    for s_start, s_end in ((1, 6), (7, 15), (16, 34)):
        t_proc = subprocess.run(
            [str(exe), "--export-template", str(s_start), str(s_end)],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=True,
        )
        templates.append((s_start, s_end, t_proc.stdout.strip()))
    return proc1.stdout.strip(), proc2.stdout.strip(), templates


def compile_and_export_in_temp() -> tuple[str, str, list[tuple[int, int, str]]]:
    with tempfile.TemporaryDirectory(prefix="story-catalog-audit-") as tmp_str:
        tmp = pathlib.Path(tmp_str)
        exe_name = "story-catalog-tests.exe" if os.name == "nt" else "story-catalog-tests"
        exe_path = tmp / exe_name

        if os.name == "nt":
            if shutil.which("cl.exe"):
                cmd = [
                    "cl.exe",
                    "/nologo",
                    "/std:c++17",
                    "/W4",
                    "/WX",
                    "/permissive-",
                    "/utf-8",
                    "/EHsc",
                    "/O2",
                    "/MD",
                    f"/I{ROOT / 'engine' / 'include'}",
                    f"/Fo{tmp}\\",
                    f"/Fe:{exe_path}",
                    str(CATALOG_CPP),
                    str(CATALOG_TESTS_CPP),
                ]
                subprocess.run(cmd, cwd=str(ROOT), check=True, capture_output=True, text=True)
            else:
                vsdev = next((p for p in VSDEVCMD_CANDIDATES if p.is_file()), None)
                if vsdev is None:
                    raise RuntimeError("Neither cl.exe in PATH nor VsDevCmd.bat was found")
                bat_path = tmp / "build_story_catalog.bat"
                bat_path.write_text(
                    "@echo off\r\n"
                    f'call "{vsdev}" -arch=amd64 -host_arch=amd64 >nul\r\n'
                    "if errorlevel 1 exit /b 1\r\n"
                    f'cl.exe /nologo /std:c++17 /W4 /WX /permissive- /utf-8 /EHsc /O2 /MD '
                    f'/I"{ROOT / "engine" / "include"}" /Fo"{tmp}\\\\" /Fe:"{exe_path}" '
                    f'"{CATALOG_CPP}" "{CATALOG_TESTS_CPP}"\r\n',
                    encoding="utf-8",
                )
                proc = subprocess.run(
                    ["cmd.exe", "/d", "/c", str(bat_path)],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                )
                if proc.returncode != 0:
                    raise RuntimeError(
                        f"MSVC compile failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}"
                    )
        else:
            cxx = shutil.which("g++") or shutil.which("clang++") or shutil.which("c++")
            if not cxx:
                raise RuntimeError("No C++17 compiler (g++/clang++/c++) found in PATH")
            subprocess.run(
                [
                    cxx,
                    "-std=c++17",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-O2",
                    f"-I{ROOT / 'engine' / 'include'}",
                    str(CATALOG_CPP),
                    str(CATALOG_TESTS_CPP),
                    "-o",
                    str(exe_path),
                ],
                cwd=str(ROOT),
                check=True,
                capture_output=True,
                text=True,
            )

        return run_export_from_exe(exe_path)


def audit_catalog_json(
    raw_json: str, second_json: str | None = None
) -> tuple[int, int, int, int, list[str]]:
    errors: list[str] = []
    if second_json is not None and raw_json != second_json:
        errors.append("Non-deterministic JSON export across consecutive runs")

    try:
        data = json.loads(raw_json)
    except json.JSONDecodeError as exc:
        return 0, 0, 0, 0, [f"Invalid JSON output: {exc}"]

    if not isinstance(data, dict):
        return 0, 0, 0, 0, ["Root JSON value must be an object"]

    if data.get("schema_version") != 4:
        errors.append(f"schema_version expected 4, got {data.get('schema_version')!r}")
    if data.get("total_stages") != 34:
        errors.append(f"total_stages expected 34, got {data.get('total_stages')!r}")

    stages = data.get("stages")
    if not isinstance(stages, list):
        return 0, 0, 0, 0, errors + ["Missing or non-list 'stages' field"]

    if len(stages) != 34:
        errors.append(f"Expected 34 stages, got {len(stages)}")

    seen_stages: set[int] = set()
    seen_beat_ids: set[str] = set()
    seen_cue_ids: set[str] = set()
    seen_expressions: set[str] = set()
    total_beats = 0
    total_cues = 0

    for idx, st in enumerate(stages):
        loc = f"stages[{idx}]"
        if not isinstance(st, dict):
            errors.append(f"{loc}: stage entry must be an object")
            continue

        stage_num = st.get("stage")
        if not isinstance(stage_num, int) or not (1 <= stage_num <= 34):
            errors.append(f"{loc}: invalid stage number {stage_num!r}")
            continue
        if stage_num in seen_stages:
            errors.append(f"{loc}: duplicate stage number {stage_num}")
        seen_stages.add(stage_num)

        expected_arc = expected_arc_for_stage(stage_num)
        if st.get("arc") != expected_arc:
            errors.append(
                f"stage {stage_num}: expected arc {expected_arc!r}, got {st.get('arc')!r}"
            )
        if st.get("opponent_team_id") != stage_num + 2:
            errors.append(
                f"stage {stage_num}: expected opponent_team_id {stage_num + 2}, "
                f"got {st.get('opponent_team_id')!r}"
            )
        ace = st.get("rival_ace_id")
        if not isinstance(ace, str) or not SPEAKER_ID_RE.match(ace):
            errors.append(f"stage {stage_num}: invalid rival_ace_id {ace!r}")

        check_trilingual_obj(
            st.get("arc_title"), f"stage {stage_num} arc_title", MAX_TITLE_DISPLAY_COLUMNS, errors
        )
        check_trilingual_obj(
            st.get("stage_title"),
            f"stage {stage_num} stage_title",
            MAX_TITLE_DISPLAY_COLUMNS,
            errors,
        )
        check_trilingual_obj(
            st.get("opponent_name"),
            f"stage {stage_num} opponent_name",
            MAX_TITLE_DISPLAY_COLUMNS,
            errors,
        )
        check_trilingual_obj(
            st.get("halftime_tactical_hint"),
            f"stage {stage_num} halftime_tactical_hint",
            MAX_BEAT_DISPLAY_COLUMNS,
            errors,
        )
        check_trilingual_obj(
            st.get("next_stage_teaser"),
            f"stage {stage_num} next_stage_teaser",
            MAX_BEAT_DISPLAY_COLUMNS,
            errors,
        )

        cue = st.get("rival_special_cue")
        if not isinstance(cue, dict):
            errors.append(f"stage {stage_num}: missing rival_special_cue object")
        else:
            total_cues += 1
            c_loc = f"stage {stage_num} rival_special_cue"
            cue_id = cue.get("cue_id")
            if not isinstance(cue_id, str) or not SPEAKER_ID_RE.match(cue_id):
                errors.append(f"{c_loc}: invalid cue_id {cue_id!r}")
            elif cue_id in seen_cue_ids:
                errors.append(f"{c_loc}: duplicate cue_id {cue_id!r}")
            else:
                seen_cue_ids.add(cue_id)

            move_key = cue.get("trigger_move_key")
            if not isinstance(move_key, str) or not SPEAKER_ID_RE.match(move_key):
                errors.append(f"{c_loc}: invalid trigger_move_key {move_key!r}")

            c_speaker = cue.get("speaker_id")
            if not isinstance(c_speaker, str) or not SPEAKER_ID_RE.match(c_speaker):
                errors.append(f"{c_loc}: invalid speaker_id {c_speaker!r}")

            c_expr = cue.get("portrait_expression")
            if c_expr not in VALID_EXPRESSIONS:
                errors.append(f"{c_loc}: invalid portrait_expression {c_expr!r}")
            else:
                seen_expressions.add(c_expr)

            check_trilingual_obj(
                cue.get("speaker_name"),
                f"{c_loc} speaker_name",
                MAX_TITLE_DISPLAY_COLUMNS,
                errors,
            )
            check_trilingual_obj(
                cue.get("caption"),
                f"{c_loc} caption",
                MAX_SPECIAL_CUE_DISPLAY_COLUMNS,
                errors,
            )

        beats = st.get("beats")
        if not isinstance(beats, list) or not beats:
            errors.append(f"stage {stage_num}: empty or missing beats list")
            continue

        stage_slots: set[tuple[str, str]] = set()
        for b_idx, beat in enumerate(beats):
            total_beats += 1
            b_loc = f"stage {stage_num} beat[{b_idx}]"
            if not isinstance(beat, dict):
                errors.append(f"{b_loc}: beat must be an object")
                continue

            beat_id = beat.get("beat_id")
            if not isinstance(beat_id, str) or not beat_id.strip():
                errors.append(f"{b_loc}: missing beat_id")
            elif beat_id in seen_beat_ids:
                errors.append(f"{b_loc}: duplicate beat_id {beat_id!r}")
            else:
                seen_beat_ids.add(beat_id)

            kind = beat.get("kind")
            cond = beat.get("score_condition")
            slot = (kind, cond)
            if slot not in REQUIRED_BEAT_SLOTS:
                errors.append(f"{b_loc}: invalid kind/score_condition pair {slot!r}")
            elif slot in stage_slots:
                errors.append(f"{b_loc}: duplicate kind/score_condition pair {slot!r}")
            else:
                stage_slots.add(slot)

            speaker_id = beat.get("speaker_id")
            if not isinstance(speaker_id, str) or not SPEAKER_ID_RE.match(speaker_id):
                errors.append(f"{b_loc}: invalid speaker_id {speaker_id!r}")

            expr = beat.get("portrait_expression")
            if expr not in VALID_EXPRESSIONS:
                errors.append(f"{b_loc}: invalid portrait_expression {expr!r}")
            else:
                seen_expressions.add(expr)

            check_audio_and_dwell(beat, b_loc, errors)
            check_trilingual_obj(
                beat.get("speaker_name"),
                f"{b_loc} speaker_name",
                MAX_TITLE_DISPLAY_COLUMNS,
                errors,
            )
            check_trilingual_obj(
                beat.get("text"),
                f"{b_loc} text",
                MAX_BEAT_DISPLAY_COLUMNS,
                errors,
            )

        missing_slots = sorted(REQUIRED_BEAT_SLOTS - stage_slots)
        if missing_slots:
            errors.append(f"stage {stage_num}: missing required beat slot(s): {missing_slots}")

    missing_stages = [s for s in range(1, 35) if s not in seen_stages]
    if missing_stages:
        errors.append(f"Missing stages: {missing_stages}")

    missing_exprs = sorted(VALID_EXPRESSIONS - seen_expressions)
    if missing_exprs:
        errors.append(f"Unused portrait_expression(s): {missing_exprs}")

    milestones = data.get("milestone_scenes")
    seen_milestone_stages: list[int] = []
    seen_scene_ids: set[str] = set()
    total_milestones = 0
    if not isinstance(milestones, list):
        errors.append("Missing or non-list 'milestone_scenes' field")
    else:
        for m_idx, sc in enumerate(milestones):
            total_milestones += 1
            m_loc = f"milestone_scenes[{m_idx}]"
            if not isinstance(sc, dict):
                errors.append(f"{m_loc}: scene must be an object")
                continue
            sc_id = sc.get("scene_id")
            if not isinstance(sc_id, str) or not SPEAKER_ID_RE.match(sc_id):
                errors.append(f"{m_loc}: invalid scene_id {sc_id!r}")
            elif sc_id in seen_scene_ids:
                errors.append(f"{m_loc}: duplicate scene_id {sc_id!r}")
            else:
                seen_scene_ids.add(sc_id)

            m_stage = sc.get("stage")
            if not isinstance(m_stage, int) or m_stage not in EXPECTED_MILESTONE_STAGES:
                errors.append(f"{m_loc}: unexpected milestone stage {m_stage!r}")
            else:
                seen_milestone_stages.append(m_stage)
                if sc.get("arc") != expected_arc_for_stage(m_stage):
                    errors.append(f"{m_loc}: milestone stage {m_stage} arc mismatch")

            check_trilingual_obj(
                sc.get("scene_title"), f"{m_loc} scene_title", MAX_TITLE_DISPLAY_COLUMNS, errors
            )

            pages = sc.get("pages")
            if not isinstance(pages, list) or not (2 <= len(pages) <= 4):
                errors.append(f"{m_loc}: expected 2..4 pages")
                continue
            prev_texts: tuple[str, str, str] | None = None
            for p_idx, pg in enumerate(pages):
                p_loc = f"{m_loc}.pages[{p_idx}]"
                if not isinstance(pg, dict):
                    errors.append(f"{p_loc}: page must be an object")
                    continue
                p_spk = pg.get("speaker_id")
                if not isinstance(p_spk, str) or not SPEAKER_ID_RE.match(p_spk):
                    errors.append(f"{p_loc}: invalid speaker_id {p_spk!r}")
                p_expr = pg.get("portrait_expression")
                if p_expr not in VALID_EXPRESSIONS:
                    errors.append(f"{p_loc}: invalid portrait_expression {p_expr!r}")
                check_audio_and_dwell(pg, p_loc, errors)
                check_trilingual_obj(
                    pg.get("speaker_name"),
                    f"{p_loc} speaker_name",
                    MAX_TITLE_DISPLAY_COLUMNS,
                    errors,
                )
                check_trilingual_obj(
                    pg.get("text"), f"{p_loc} text", MAX_BEAT_DISPLAY_COLUMNS, errors
                )
                txt = pg.get("text")
                if isinstance(txt, dict):
                    cur_texts = (
                        str(txt.get("en", "")),
                        str(txt.get("ar", "")),
                        str(txt.get("ja", "")),
                    )
                    if prev_texts is not None and (
                        cur_texts[0] == prev_texts[0]
                        or cur_texts[1] == prev_texts[1]
                        or cur_texts[2] == prev_texts[2]
                    ):
                        errors.append(f"{p_loc}: duplicate consecutive page dialogue text")
                    prev_texts = cur_texts

        if tuple(seen_milestone_stages) != EXPECTED_MILESTONE_STAGES:
            errors.append(
                f"Milestone stages expected {EXPECTED_MILESTONE_STAGES}, got {tuple(seen_milestone_stages)}"
            )

    return len(seen_stages), total_beats, total_cues, total_milestones, errors


def audit_template_exports(templates: list[tuple[int, int, str]], errors: list[str]) -> int:
    covered_stages: set[int] = set()
    total_entries = 0
    for s_start, s_end, raw_tpl in templates:
        loc = f"template[{s_start}..{s_end}]"
        try:
            tdata = json.loads(raw_tpl)
        except json.JSONDecodeError as exc:
            errors.append(f"{loc}: invalid JSON: {exc}")
            continue
        if tdata.get("stage_start") != s_start or tdata.get("stage_end") != s_end:
            errors.append(f"{loc}: mismatched stage bounds in header")
        overrides = tdata.get("overrides")
        expected_count = (s_end - s_start + 1) * 8
        if not isinstance(overrides, list) or len(overrides) != expected_count:
            errors.append(f"{loc}: expected {expected_count} override entries")
            continue
        for idx, ov in enumerate(overrides):
            total_entries += 1
            o_loc = f"{loc}.overrides[{idx}]"
            if not isinstance(ov, dict):
                errors.append(f"{o_loc}: must be object")
                continue
            stg = ov.get("stage")
            if not isinstance(stg, int) or not (s_start <= stg <= s_end):
                errors.append(f"{o_loc}: stage {stg!r} outside {s_start}..{s_end}")
            else:
                covered_stages.add(stg)
            check_audio_and_dwell(ov, o_loc, errors)
            check_trilingual_obj(ov.get("text"), f"{o_loc}.text", MAX_BEAT_DISPLAY_COLUMNS, errors)
    if templates and len(covered_stages) != 34:
        errors.append(f"Template slices covered {len(covered_stages)}/34 stages")
    return total_entries


VALID_CHOICE_ACTIONS = frozenset(
    {"none", "next_stage", "review_tactics", "view_campaign_password", "retry_match"}
)
VALID_FLOW_PHASES = frozenset(
    {
        "idle",
        "milestone_intro",
        "pre_match",
        "in_play",
        "halftime",
        "rival_showdown",
        "post_match",
        "completed",
        "arc_ending",
    }
)


def audit_story_flow_state_json(raw_json: str) -> list[str]:
    """Validate deterministic JSON output produced by export_story_flow_state_json()."""
    errors: list[str] = []
    try:
        data = json.loads(raw_json)
    except json.JSONDecodeError as exc:
        return [f"story_flow_state: Invalid JSON: {exc}"]
    if not isinstance(data, dict):
        return ["story_flow_state: Root JSON value must be an object"]

    phase = data.get("phase")
    if phase not in VALID_FLOW_PHASES:
        errors.append(f"story_flow_state: invalid phase {phase!r}")

    stage = data.get("stage")
    active = data.get("active")
    if phase == "idle":
        if stage != 0:
            errors.append(f"story_flow_state: idle phase expects stage 0, got {stage!r}")
    else:
        if not isinstance(stage, int) or not (1 <= stage <= 34):
            errors.append(f"story_flow_state: invalid stage {stage!r}")
        elif data.get("arc") != expected_arc_for_stage(stage):
            errors.append(
                f"story_flow_state: stage {stage} arc {data.get('arc')!r} mismatch"
            )
        arc_title = data.get("arc_title")
        if not isinstance(arc_title, str) or not arc_title.strip():
            errors.append("story_flow_state: missing non-empty arc_title")

    if active is True:
        speaker_id = data.get("speaker_id")
        if not isinstance(speaker_id, str) or not SPEAKER_ID_RE.match(speaker_id):
            errors.append(f"story_flow_state: invalid speaker_id {speaker_id!r}")
        expr = data.get("portrait_expression")
        if expr not in VALID_EXPRESSIONS:
            errors.append(f"story_flow_state: invalid portrait_expression {expr!r}")
        if data.get("bgm_theme") not in VALID_BGM_THEMES:
            errors.append(f"story_flow_state: invalid bgm_theme {data.get('bgm_theme')!r}")
        if data.get("sfx_cue") not in VALID_SFX_CUES:
            errors.append(f"story_flow_state: invalid sfx_cue {data.get('sfx_cue')!r}")
        dwell = data.get("dwell_frames")
        if not isinstance(dwell, int) or not (MIN_DWELL_FRAMES <= dwell <= MAX_DWELL_FRAMES):
            errors.append(f"story_flow_state: invalid dwell_frames {dwell!r}")
        text = data.get("text")
        if not isinstance(text, str) or not text.strip():
            errors.append("story_flow_state: active view missing localized text")

    choices = data.get("choices")
    if not isinstance(choices, list):
        errors.append("story_flow_state: choices must be an array")
    else:
        for idx, ch in enumerate(choices):
            c_loc = f"story_flow_state.choices[{idx}]"
            if not isinstance(ch, dict):
                errors.append(f"{c_loc}: choice entry must be an object")
                continue
            action = ch.get("action")
            if action not in VALID_CHOICE_ACTIONS or action == "none":
                errors.append(f"{c_loc}: invalid choice action {action!r}")
            check_trilingual_obj(
                {
                    "en": ch.get("label_en"),
                    "ar": ch.get("label_ar"),
                    "ja": ch.get("label_ja"),
                },
                f"{c_loc}.labels",
                MAX_TITLE_DISPLAY_COLUMNS,
                errors,
            )
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=pathlib.Path, help="Audit an existing exported JSON file")
    parser.add_argument(
        "--exe", type=pathlib.Path, help="Story catalog executable supporting --export-json"
    )
    args = parser.parse_args()

    templates: list[tuple[int, int, str]] = []
    if args.json:
        raw_json = args.json.read_text(encoding="utf-8")
        second_json = None
    elif args.exe:
        raw_json, second_json, templates = run_export_from_exe(args.exe)
    else:
        prebuilt = find_prebuilt_executable()
        if prebuilt is not None:
            raw_json, second_json, templates = run_export_from_exe(prebuilt)
        else:
            raw_json, second_json, templates = compile_and_export_in_temp()

    stages_ok, total_beats, total_cues, total_milestones, errors = audit_catalog_json(
        raw_json, second_json
    )
    tpl_entries = audit_template_exports(templates, errors)
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        print(
            f"FAIL: {stages_ok}/34 stages, {total_beats} beats, {total_cues} cues, "
            f"{total_milestones} milestones, {len(errors)} error(s)",
            file=sys.stderr,
        )
        return 1

    print(
        f"PASS: {stages_ok}/34 stages, {total_beats} conditional beats (8/stage), "
        f"{total_cues} rival special cues, {total_milestones} milestone scenes, "
        f"{tpl_entries} template overrides, 6/6 expressions, audio/dwell + RTL isolates "
        "+ UI box budgets verified, 0 errors"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
