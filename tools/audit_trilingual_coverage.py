#!/usr/bin/env python3
"""Trilingual AR(RTL) / EN / JA String, Mod-Kit, RTL, and SDL/Win32 Glyph Audit (stdlib only).

Audits:
  1. C++ trilingual string tables (pick / pick_wide / extras_pick / classic_pick / text /
     LocalizedDifficultyText) for completeness, valid UTF-8, absence of U+FFFD/mojibake,
     and Arabic/Japanese script coverage.
  2. examples/classic_mod_kit/*.json (plus optional examples/sample-creator-project/*.json)
     for trilingual completeness, UTF-8 integrity, and classic_localization_studio QA rules.
  3. SDL & Win32 host UI sources for untranslated English-only UI literals, POSIX 5x7
     placeholder glyph coverage gaps (sdl_placeholder_draw.hpp), Windows GDI font/width
     clipping risks, and RTL / LTR-number preservation consistency.
  4. Optional live verification against built classic-localization-tests, captain-classic-sdl,
     and captain-match-window binaries in --build-dir (default: build/task013-msvc-final).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
from typing import Dict, List, Optional, Sequence, Set, Tuple


ARABIC_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF\uFB50-\uFDFF\uFE70-\uFEFF]")
JAPANESE_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF\uFF00-\uFFEF]")
SCORE_BARE_RE = re.compile(r"(?<!\d)\d+[ \t]*[-:\u2013\u2212][ \t]*\d+(?!\d)")

TRILINGUAL_CPP_FILES = (
    "engine/src/classic_localization.cpp",
    "engine/src/classic_host_offline_extras.hpp",
    "engine/src/classic_host_story.hpp",
    "engine/src/classic_agy_frontend_shell.cpp",
    "engine/src/classic_agy_difficulty_profiles.cpp",
    "engine/src/classic_window_sdl.cpp",
    "engine/src/match_window_win32.cpp",
)

TRILINGUAL_FN_NAMES = {"pick", "pick_wide", "extras_pick", "classic_pick", "text"}


def unescape_cpp_literal(raw: str, is_wide: bool) -> str:
    """Decode a C++ string literal body (after prefix/quotes) into Python str."""
    out_chars: List[str] = []
    byte_buf = bytearray()

    def flush_bytes() -> None:
        if byte_buf:
            out_chars.append(byte_buf.decode("utf-8", errors="strict"))
            byte_buf.clear()

    i = 0
    n = len(raw)
    while i < n:
        ch = raw[i]
        if ch != "\\":
            flush_bytes()
            out_chars.append(ch)
            i += 1
            continue
        i += 1
        if i >= n:
            break
        esc = raw[i]
        i += 1
        if esc == "n":
            flush_bytes()
            out_chars.append("\n")
        elif esc == "r":
            flush_bytes()
            out_chars.append("\r")
        elif esc == "t":
            flush_bytes()
            out_chars.append("\t")
        elif esc in ("\\", '"', "'", "?"):
            flush_bytes()
            out_chars.append(esc)
        elif esc == "u" and i + 4 <= n:
            flush_bytes()
            cp = int(raw[i : i + 4], 16)
            out_chars.append(chr(cp))
            i += 4
        elif esc == "U" and i + 8 <= n:
            flush_bytes()
            cp = int(raw[i : i + 8], 16)
            out_chars.append(chr(cp))
            i += 8
        elif esc == "x":
            hex_digits = ""
            while i < n and raw[i] in "0123456789abcdefABCDEF" and (not is_wide or len(hex_digits) < 4):
                if not is_wide and len(hex_digits) == 2:
                    break
                hex_digits += raw[i]
                i += 1
            val = int(hex_digits or "0", 16)
            if is_wide:
                flush_bytes()
                out_chars.append(chr(val))
            else:
                byte_buf.append(val)
        else:
            flush_bytes()
            out_chars.append(esc)
    flush_bytes()
    return "".join(out_chars)


def strip_cpp_comments(src: str) -> List[Tuple[int, str]]:
    """Return source lines with // and /* */ comments replaced by spaces (preserving line numbers)."""
    result: List[str] = []
    i = 0
    n = len(src)
    in_block = False
    in_line = False
    in_str = False
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if in_line:
            if c == "\n":
                in_line = False
                result.append("\n")
            else:
                result.append(" ")
            i += 1
        elif in_block:
            if c == "*" and nxt == "/":
                in_block = False
                result.append("  ")
                i += 2
            else:
                result.append("\n" if c == "\n" else " ")
                i += 1
        elif in_str:
            result.append(c)
            if c == "\\" and i + 1 < n:
                result.append(nxt)
                i += 2
                continue
            if c == '"':
                in_str = False
            i += 1
        else:
            if c == "/" and nxt == "/":
                in_line = True
                result.append("  ")
                i += 2
            elif c == "/" and nxt == "*":
                in_block = True
                result.append("  ")
                i += 2
            elif c == '"':
                in_str = True
                result.append(c)
                i += 1
            else:
                result.append(c)
                i += 1
    return list(enumerate("".join(result).splitlines(), 1))


def split_top_level_args(arg_str: str) -> List[str]:
    args: List[str] = []
    cur: List[str] = []
    depth = 0
    in_str = False
    i = 0
    while i < len(arg_str):
        c = arg_str[i]
        if in_str:
            cur.append(c)
            if c == "\\" and i + 1 < len(arg_str):
                cur.append(arg_str[i + 1])
                i += 2
                continue
            if c == '"':
                in_str = False
        else:
            if c == '"':
                in_str = True
                cur.append(c)
            elif c in "([":
                depth += 1
                cur.append(c)
            elif c in ")]":
                depth -= 1
                cur.append(c)
            elif c == "," and depth == 0:
                args.append("".join(cur).strip())
                cur = []
                i += 1
                continue
            else:
                cur.append(c)
        i += 1
    if cur:
        args.append("".join(cur).strip())
    return args


def extract_cpp_string_arg(expr: str) -> Optional[str]:
    """If expr is one or more concatenated C++ string literals, return decoded str; else None."""
    i = 0
    n = len(expr)
    parts: List[str] = []
    saw_literal = False
    while i < n:
        while i < n and expr[i] in " \t\r\n":
            i += 1
        if i >= n:
            break
        is_wide = False
        if expr.startswith("u8\"", i):
            i += 2
        elif expr.startswith("L\"", i):
            is_wide = True
            i += 1
        elif expr[i] == '"':
            pass
        else:
            return None
        if expr[i] != '"':
            return None
        saw_literal = True
        i += 1
        buf: List[str] = []
        while i < n and expr[i] != '"':
            if expr[i] == "\\" and i + 1 < n:
                buf.append(expr[i])
                buf.append(expr[i + 1])
                i += 2
            else:
                buf.append(expr[i])
                i += 1
        if i >= n or expr[i] != '"':
            return None
        i += 1
        parts.append(unescape_cpp_literal("".join(buf), is_wide))
    return "".join(parts) if saw_literal else None


def extract_trilingual_calls(src: str) -> List[Tuple[int, str, str, str, str]]:
    """Find (line, fn_name, en, ar, ja) tuples from C++ trilingual helper calls."""
    cleaned_lines = strip_cpp_comments(src)
    cleaned = "\n".join(line for _, line in cleaned_lines)
    # Build byte-offset -> line-number map
    line_starts = [0]
    for ln in cleaned.splitlines(keepends=True):
        line_starts.append(line_starts[-1] + len(ln))

    def offset_to_line(pos: int) -> int:
        lo, hi = 0, len(line_starts) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if line_starts[mid] <= pos:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1

    entries: List[Tuple[int, str, str, str, str]] = []
    fn_re = re.compile(r"\b(pick|pick_wide|extras_pick|classic_pick|text)\s*\(")
    for m in fn_re.finditer(cleaned):
        fn_name = m.group(1)
        pos = m.end()
        depth = 1
        in_str = False
        while pos < len(cleaned) and depth > 0:
            c = cleaned[pos]
            if in_str:
                if c == "\\" and pos + 1 < len(cleaned):
                    pos += 2
                    continue
                if c == '"':
                    in_str = False
            else:
                if c == '"':
                    in_str = True
                elif c == "(":
                    depth += 1
                elif c == ")":
                    depth -= 1
            pos += 1
        body = cleaned[m.end() : pos - 1]
        args = split_top_level_args(body)
        # pick/pick_wide/extras_pick/classic_pick take (lang, en, ar, ja); text takes (en, ar, ja)
        offset = 0 if fn_name == "text" else 1
        if len(args) != offset + 3:
            continue
        en = extract_cpp_string_arg(args[offset])
        ar = extract_cpp_string_arg(args[offset + 1])
        ja = extract_cpp_string_arg(args[offset + 2])
        if en is not None and ar is not None and ja is not None:
            entries.append((offset_to_line(m.start()), fn_name, en, ar, ja))
    return entries


TECHNICAL_ASCII_TOKENS = {"4:3", "16:9", "1x", "2x", "4x", "Lv ", "(PK "}


def check_string_validity(
    value: str,
    lang: str,
    location: str,
    errors: List[str],
    advisories: List[str],
) -> None:
    if not value.strip():
        errors.append(f"{location} [{lang}]: empty or whitespace-only string")
        return
    if "\ufffd" in value:
        errors.append(f"{location} [{lang}]: contains U+FFFD replacement character")
    try:
        value.encode("utf-8", errors="strict")
    except UnicodeEncodeError as exc:
        errors.append(f"{location} [{lang}]: invalid Unicode scalar: {exc}")
        return
    if value.strip() in {t.strip() for t in TECHNICAL_ASCII_TOKENS}:
        return
    if lang == "ar" and not ARABIC_RE.search(value):
        advisories.append(f"{location} [ar]: contains no Arabic script characters ({value!r})")
    if lang == "ja" and not JAPANESE_RE.search(value):
        advisories.append(f"{location} [ja]: contains no Hiragana/Katakana/Kanji characters ({value!r})")


def audit_cpp_trilingual_tables(
    repo_root: pathlib.Path, errors: List[str], advisories: List[str]
) -> Tuple[int, Set[str]]:
    total_tuples = 0
    seen_texts: Set[str] = set()
    for rel in TRILINGUAL_CPP_FILES:
        path = repo_root / rel
        if not path.is_file():
            errors.append(f"Missing C++ source file: {rel}")
            continue
        raw_bytes = path.read_bytes()
        try:
            text = raw_bytes.decode("utf-8", errors="strict")
        except UnicodeDecodeError as exc:
            errors.append(f"{rel}: file is not valid UTF-8: {exc}")
            continue
        if "\ufffd" in text:
            errors.append(f"{rel}: contains U+FFFD replacement character in source")

        calls = extract_trilingual_calls(text)
        for line_no, fn_name, en, ar, ja in calls:
            total_tuples += 1
            loc = f"{rel}:{line_no} ({fn_name})"
            check_string_validity(en, "en", loc, errors, advisories)
            check_string_validity(ar, "ar", loc, errors, advisories)
            check_string_validity(ja, "ja", loc, errors, advisories)
            seen_texts.update((en, ar, ja))

    # Also check ClassicStoryScript default scenes in classic_host_story.hpp
    story_hpp = (repo_root / "engine/src/classic_host_story.hpp").read_text(encoding="utf-8")
    for m in re.finditer(
        r'\.(speaker|body)\s*=\s*\{\s*("(?:[^"\\]|\\.)*")\s*,\s*("(?:[^"\\]|\\.)*")\s*,\s*("(?:[^"\\]|\\.)*")\s*\}',
        story_hpp,
        re.S,
    ):
        field = m.group(1)
        en = unescape_cpp_literal(m.group(2)[1:-1], False)
        ar = unescape_cpp_literal(m.group(3)[1:-1], False)
        ja = unescape_cpp_literal(m.group(4)[1:-1], False)
        total_tuples += 1
        loc = f"engine/src/classic_host_story.hpp ({field})"
        check_string_validity(en, "en", loc, errors, advisories)
        check_string_validity(ar, "ar", loc, errors, advisories)
        check_string_validity(ja, "ja", loc, errors, advisories)
        seen_texts.update((en, ar, ja))

    # Also check LocalizedDifficultyText table in classic_agy_difficulty_profiles.cpp
    diff_cpp = (repo_root / "engine/src/classic_agy_difficulty_profiles.cpp").read_text(encoding="utf-8")
    for m in re.finditer(
        r'\{\s*\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*false\s*\}\s*,\s*\{\s*u8"([^"]+)"\s*,\s*u8"([^"]+)"\s*,\s*true\s*\}\s*,\s*\{\s*u8"([^"]+)"\s*,\s*u8"([^"]+)"\s*,\s*false\s*\}\s*\}',
        diff_cpp,
    ):
        for idx, (en, ar, ja) in enumerate(((m.group(1), m.group(3), m.group(5)), (m.group(2), m.group(4), m.group(6)))):
            total_tuples += 1
            loc = f"engine/src/classic_agy_difficulty_profiles.cpp (profile_row.{idx})"
            check_string_validity(en, "en", loc, errors, advisories)
            check_string_validity(ar, "ar", loc, errors, advisories)
            check_string_validity(ja, "ja", loc, errors, advisories)
            seen_texts.update((en, ar, ja))

    return total_tuples, seen_texts


def audit_mod_kit_json(
    repo_root: pathlib.Path, errors: List[str], advisories: List[str]
) -> Tuple[int, Set[str]]:
    kit_dir = repo_root / "examples" / "classic_mod_kit"
    if not kit_dir.is_dir():
        errors.append("Missing examples/classic_mod_kit directory")
        return 0, set()

    trilingual_count = 0
    seen_texts: Set[str] = set()

    def walk(node: object, path_label: str) -> None:
        nonlocal trilingual_count
        if isinstance(node, dict):
            if {"en", "ar", "ja"}.intersection(node):
                trilingual_count += 1
                for lang in ("en", "ar", "ja"):
                    if lang not in node or not isinstance(node[lang], str):
                        errors.append(f"{path_label}: missing or non-string {lang!r} key")
                    else:
                        check_string_validity(node[lang], lang, path_label, errors, advisories)
                        seen_texts.add(node[lang])
                ar_val = node.get("ar")
                if isinstance(ar_val, str) and SCORE_BARE_RE.search(ar_val):
                    if not any(bidi in ar_val for bidi in ("\u2066", "\u202a", "\u200e")):
                        advisories.append(f"{path_label} [ar]: bare score pattern without LTR isolation")
            for k, v in sorted(node.items()):
                walk(v, f"{path_label}/{k}")
        elif isinstance(node, list):
            for idx, item in enumerate(node):
                walk(item, f"{path_label}[{idx}]")

    for json_file in sorted(kit_dir.rglob("*.json")):
        rel = json_file.relative_to(repo_root).as_posix()
        try:
            text = json_file.read_bytes().decode("utf-8", errors="strict")
            data = json.loads(text)
        except Exception as exc:
            errors.append(f"{rel}: JSON/UTF-8 parse error: {exc}")
            continue
        if "\ufffd" in text:
            errors.append(f"{rel}: contains U+FFFD replacement character")
        walk(data, rel)

    # Also invoke tools/classic_localization_studio.py lint on examples/classic_mod_kit/story_pack.json
    studio_py = repo_root / "tools" / "classic_localization_studio.py"
    story_json = kit_dir / "story_pack.json"
    if studio_py.is_file() and story_json.is_file():
        proc = subprocess.run(
            [sys.executable, str(studio_py), "lint", str(story_json)],
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=20,
        )
        if proc.returncode != 0:
            errors.append(f"classic_localization_studio lint failed on {story_json}: {proc.stderr.strip() or proc.stdout.strip()}")

    return trilingual_count, seen_texts


def extract_posix_5x7_glyphs(sdl_draw_hpp: pathlib.Path) -> Set[str]:
    text = sdl_draw_hpp.read_text(encoding="utf-8")
    supported = set("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz ")
    for m in re.finditer(r"case '(\\.|[^'])':", text):
        tok = m.group(1)
        if tok == r"\'":
            supported.add("'")
        elif tok == r"\\":
            supported.add("\\")
        elif tok.startswith(r"\x"):
            supported.add(chr(int(tok[2:], 16)))
        else:
            supported.add(tok)
    return supported


def audit_sdl_and_win32_hosts(
    repo_root: pathlib.Path,
    seen_texts: Set[str],
    errors: List[str],
    advisories: List[str],
) -> Dict[str, object]:
    sdl_draw_hpp = repo_root / "engine/src/sdl_placeholder_draw.hpp"
    sdl_cpp_path = repo_root / "engine/src/classic_window_sdl.cpp"
    win32_cpp_path = repo_root / "engine/src/match_window_win32.cpp"
    loc_cpp_path = repo_root / "engine/src/classic_localization.cpp"

    posix_glyphs = extract_posix_5x7_glyphs(sdl_draw_hpp)
    sdl_src = sdl_cpp_path.read_text(encoding="utf-8")
    win32_src = win32_cpp_path.read_text(encoding="utf-8")
    loc_src = loc_cpp_path.read_text(encoding="utf-8")

    # 1. Inspect non-ASCII codepoints used across all trilingual strings vs POSIX 5x7 fallback
    non_ascii_codepoints: Set[str] = set()
    unsupported_ascii_punct: Set[str] = set()
    for s in seen_texts:
        for ch in s:
            if ord(ch) > 127:
                non_ascii_codepoints.add(ch)
            elif ch not in posix_glyphs and ch not in ("\n", "\r", "\t"):
                unsupported_ascii_punct.add(ch)

    if non_ascii_codepoints:
        advisories.append(
            f"engine/src/classic_window_sdl.cpp:1304-1308 (#else POSIX fallback): uses 5x7 ASCII bitmap font "
            f"(sdl_placeholder_draw.hpp, {len(posix_glyphs)} chars) and drops wtext; "
            f"{len(non_ascii_codepoints)} non-ASCII Unicode codepoints (AR/JA/symbols) have no POSIX glyph rendering"
        )
    if unsupported_ascii_punct:
        advisories.append(
            f"engine/src/sdl_placeholder_draw.hpp: missing ASCII glyphs for {sorted(unsupported_ascii_punct)!r}"
        )

    # 2. Check Windows GDI font-linking / charset note in classic_window_sdl.cpp
    if 'L"Segoe UI"' in sdl_src:
        advisories.append(
            "engine/src/classic_window_sdl.cpp:1191-1192: Windows GDI CreateFontW hardcodes L\"Segoe UI\" "
            "(Segoe UI covers Latin+Arabic natively; Japanese relies on Windows GDI font-linking to Yu Gothic/Meiryo)"
        )

    # 3. Check specific untranslated English-only literals in classic_window_sdl.cpp
    sdl_unlocalized_checks = (
        ('L"P: Close"', "password display close hint"),
        ('L"Z:Type Enter:Check"', "password entry key hint"),
        ('L"Up/Dn:Form L/R:Def"', "tactics formation hint"),
        ('L"Tab:Next Enter:Done"', "tactics done hint"),
        ('L"A: (Pick slot 1..10)"', "tactics swap prompt"),
        ('L"Z:Select/Swap Tab:Next X:Back"', "tactics swap key hint"),
        ('L"Z:Sub X/Bksp:Back Tab:Next"', "tactics sub key hint"),
        ('L"Older recording"', "legacy recorded rules subtitle"),
        ('L"Defender announcement placeholder"', "hardcoded English instead of classic_banner_text(defender_placeholder)"),
        ('L"Shot presentation placeholder"', "hardcoded English instead of classic_banner_text(shot_placeholder)"),
        ('L"T tactics   P password   F2 language"', "interval controls hint"),
        ('L"F5 save checkpoint"', "hardcoded English instead of chrome.checkpoint_hint"),
    )
    sdl_lines = sdl_src.splitlines()
    for needle, desc in sdl_unlocalized_checks:
        for idx, line in enumerate(sdl_lines, 1):
            if needle in line:
                advisories.append(f"engine/src/classic_window_sdl.cpp:{idx}: English-only UI string {needle} ({desc})")

    # 4. Check add_panel_line(panel, row) calls without explicit ASCII fallback on POSIX
    for idx, line in enumerate(sdl_lines, 1):
        if "add_panel_line(panel,row)" in line:
            advisories.append(
                f"engine/src/classic_window_sdl.cpp:{idx}: add_panel_line(panel,row) omits ASCII fallback; "
                "ascii_text(wide) replaces non-ASCII AR/JA chars with '?' on POSIX"
            )

    # 5. Check RTL alignment & LTR number preservation consistency
    loc_lines = loc_src.splitlines()
    for idx, line in enumerate(loc_lines, 1):
        if 'L"> "' in line and "classic_menu_item_text" not in line:
            advisories.append(
                f"engine/src/classic_localization.cpp:{idx}: hardcoded LTR cursor L\"> \" in classic_lifecycle_text "
                "instead of classic_menu_item_text(..., language)"
            )

    if "classic_score_text" not in sdl_src.splitlines()[1336:1345]:
        advisories.append(
            "engine/src/classic_window_sdl.cpp:1337-1341: header score uses raw left_goals:right_goals with rtl=false "
            "instead of classic_score_text() (diverges from Win32 match_window_win32.cpp:1614 RTL score order)"
        )
    if "!rtl,false,false" in sdl_lines[1456]:
        advisories.append(
            "engine/src/classic_window_sdl.cpp:1457: stamina label passes !rtl as draw_label rtl flag "
            "(applies DT_RTLREADING to EN/JA stamina and clears DT_RTLREADING on Arabic)"
        )

    # Check Win32 & SDL clipping risk on single-line narrow sidebar (308px in SDL, 285px in Win32)
    long_ar_ja = [s for s in seen_texts if "\n" not in s and len(s) > 42]
    if long_ar_ja:
        advisories.append(
            f"Single-line label width advisory: {len(long_ar_ja)} single-line trilingual strings exceed 42 chars "
            "(ensure wrap=true or min font shrink fits 308px SDL / 285px Win32 sidebars)"
        )

    # Check untranslated save-slot errors in classic_host_offline_extras.hpp
    extras_lines = (repo_root / "engine/src/classic_host_offline_extras.hpp").read_text(encoding="utf-8").splitlines()
    for needle in (
        'return L"Invalid slot";',
        'return L"Failed writing save slot";',
        'return L"Failed opening match save file";',
        'return L"Cannot open slot match save";',
    ):
        for idx, line in enumerate(extras_lines, 1):
            if needle in line:
                advisories.append(f"engine/src/classic_host_offline_extras.hpp:{idx}: English-only error string ({needle})")

    return {
        "posix_glyph_count": len(posix_glyphs),
        "non_ascii_codepoint_count": len(non_ascii_codepoints),
        "win32_uses_classic_ltr_num": "classic_ltr_num(" in win32_src,
        "sdl_uses_classic_rtl_layout": "classic_rtl_layout" in loc_src and "DT_RTLREADING" in sdl_src,
    }


def run_live_host_render_audit(
    repo_root: pathlib.Path, build_dir: pathlib.Path, errors: List[str]
) -> Dict[str, str]:
    info: Dict[str, str] = {}
    loc_tests = build_dir / ("classic-localization-tests.exe" if os.name == "nt" else "classic-localization-tests")
    if loc_tests.is_file():
        proc = subprocess.run([str(loc_tests)], capture_output=True, text=True, timeout=20)
        if proc.returncode != 0:
            errors.append(f"classic-localization-tests failed: {proc.stderr or proc.stdout}")
        else:
            info["classic_localization_tests"] = proc.stdout.strip()

    sdl_exe = build_dir / ("captain-classic-sdl.exe" if os.name == "nt" else "captain-classic-sdl")
    win_exe = build_dir / ("captain-match-window.exe" if os.name == "nt" else "captain-match-window")
    lab_exe = build_dir / ("captain-match-lab.exe" if os.name == "nt" else "captain-match-lab")
    rt_exe = build_dir / ("match-runtime-tests.exe" if os.name == "nt" else "match-runtime-tests")
    mod_kit = repo_root / "examples" / "classic_mod_kit"

    if not (sdl_exe.is_file() and lab_exe.is_file() and rt_exe.is_file()):
        info["live_render"] = "SKIPPED (binaries not present)"
        return info

    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    syn_pack = b"".join(
        (
            b"CMJSHOT1", bytes(32), bytes(35), empty_vector, bytes(11), empty_vector,
            one_profile, bytes(31), one_profile, bytes(8),
            field_actions, field_actions, keeper_actions,
            bytes(10), one_profile, bytes(1), one_profile, bytes(2),
            bytes(4), bytes(2), bytes(4), bytes(8),
        )
    )

    with tempfile.TemporaryDirectory(prefix="captain_i18n_audit_") as tmp:
        w = pathlib.Path(tmp)
        pack = w / "syn.cmjpack"
        pack.write_bytes(syn_pack)
        sess = w / "pt.cmjsession"
        save = w / "save.cmjmatch"
        subprocess.run([str(rt_exe), "--write-synthetic-pass-target", str(sess)], check=True, timeout=15)
        subprocess.run([str(lab_exe), str(pack), str(sess), "--demo", "1", "5", "--save", str(save)], check=True, capture_output=True, timeout=15)

        sdl_frames: Dict[str, bytes] = {}
        sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
        for lang in ("en", "ar", "ja"):
            out = w / f"sdl_{lang}.bmp"
            proc = subprocess.run(
                [
                    str(sdl_exe), str(pack), "--resume", str(save),
                    "--mod-pack", str(mod_kit), "--story-preview",
                    "--lang", lang, "--no-audio", "--render-check", str(out),
                ],
                env=sdl_env, capture_output=True, text=True, timeout=20,
            )
            if proc.returncode != 0 or not out.is_file():
                errors.append(f"captain-classic-sdl render failed for lang={lang}: {proc.stderr}")
            else:
                sdl_frames[lang] = out.read_bytes()
        if len(sdl_frames) == 3:
            if sdl_frames["en"] == sdl_frames["ar"] or sdl_frames["en"] == sdl_frames["ja"] or sdl_frames["ar"] == sdl_frames["ja"]:
                errors.append("captain-classic-sdl EN/AR/JA rendered frames are not distinct")
            else:
                info["sdl_render_distinct"] = f"EN/AR/JA distinct 960x720 BMPs ({len(sdl_frames['ar'])} bytes)"

        if win_exe.is_file():
            win_frames: Dict[str, bytes] = {}
            for lang in ("en", "ar", "ja"):
                out = w / f"win_{lang}.bmp"
                proc = subprocess.run(
                    [
                        str(win_exe), str(pack), "--resume", str(save),
                        "--mod-pack", str(mod_kit), "--story-preview",
                        "--language", lang, "--no-audio", "--render-check", str(out),
                    ],
                    capture_output=True, text=True, timeout=20,
                )
                if proc.returncode != 0 or not out.is_file():
                    errors.append(f"captain-match-window render failed for language={lang}: {proc.stderr}")
                else:
                    win_frames[lang] = out.read_bytes()
            if len(win_frames) == 3:
                if win_frames["en"] == win_frames["ar"] or win_frames["en"] == win_frames["ja"] or win_frames["ar"] == win_frames["ja"]:
                    errors.append("captain-match-window EN/AR/JA rendered frames are not distinct")
                else:
                    info["win32_render_distinct"] = f"EN/AR/JA distinct 1200x760 BMPs ({len(win_frames['ar'])} bytes)"

    return info


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Optional compiled build directory for live localization/render verification",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Treat host-UI/POSIX-glyph advisories as non-zero failures",
    )
    args = parser.parse_args(argv)

    errors: List[str] = []
    advisories: List[str] = []

    cpp_count, cpp_texts = audit_cpp_trilingual_tables(repo_root, errors, advisories)
    mod_count, mod_texts = audit_mod_kit_json(repo_root, errors, advisories)
    all_texts = cpp_texts | mod_texts
    host_metrics = audit_sdl_and_win32_hosts(repo_root, all_texts, errors, advisories)
    live_info = run_live_host_render_audit(repo_root, args.build_dir.resolve(), errors)

    print("=== Trilingual AR(RTL) / EN / JA & Glyph Coverage Audit ===")
    print(f"C++ trilingual tuples verified : {cpp_count}")
    print(f"Mod-kit trilingual bundles     : {mod_count}")
    print(f"Unique localized strings       : {len(all_texts)}")
    print(f"POSIX 5x7 ASCII glyph set      : {host_metrics['posix_glyph_count']} chars")
    print(f"Non-ASCII Unicode codepoints   : {host_metrics['non_ascii_codepoint_count']} codepoints")
    print(f"Win32 classic_ltr_num present  : {host_metrics['win32_uses_classic_ltr_num']}")
    print(f"SDL/Loc RTL DT_RTLREADING      : {host_metrics['sdl_uses_classic_rtl_layout']}")
    for k, v in sorted(live_info.items()):
        print(f"Live check ({k}): {v}")

    print(f"\nHard errors: {len(errors)}")
    for err in errors:
        print(f"  [ERROR] {err}")

    print(f"\nActionable UI / Glyph / RTL Advisories: {len(advisories)}")
    for adv in advisories:
        print(f"  [ADVISORY] {adv}")

    failed = bool(errors) or (args.strict and bool(advisories))
    print(f"\nResult: {'FAIL' if failed else 'PASS (with advisories)' if advisories else 'PASS'}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
