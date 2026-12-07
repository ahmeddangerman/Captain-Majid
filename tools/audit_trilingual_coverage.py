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
import bisect
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import unicodedata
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


def _visible_display_columns(text: str) -> int:
    """Count visible glyphs/columns while ignoring Unicode combining marks and Cf bidi controls."""
    return sum(
        1 for ch in str(text)
        if unicodedata.category(ch) != "Cf" and not unicodedata.combining(ch)
    )


def _offset_to_line_builder(cleaned: str):
    line_starts = [0]
    for ln in cleaned.splitlines(keepends=True):
        line_starts.append(line_starts[-1] + len(ln))

    def offset_to_line(pos: int) -> int:
        return bisect.bisect_right(line_starts, pos)

    return offset_to_line


def _scan_balanced(src: str, open_pos: int, open_ch: str = "(", close_ch: str = ")") -> int:
    """Return index just after matching close_ch starting inside open_ch at open_pos."""
    pos = open_pos
    depth = 1
    in_str = False
    n = len(src)
    while pos < n and depth > 0:
        c = src[pos]
        if in_str:
            if c == "\\" and pos + 1 < n:
                pos += 2
                continue
            if c == '"':
                in_str = False
        else:
            if c == '"':
                in_str = True
            elif c == open_ch:
                depth += 1
            elif c == close_ch:
                depth -= 1
        pos += 1
    return pos


def extract_cpp_calls(src: str, fn_names: Sequence[str]) -> List[Tuple[int, str, List[str], Tuple[int, int]]]:
    """Return (line, fn_name, top_level_args, (start, end)) for C++ function calls."""
    cleaned = "\n".join(line for _, line in strip_cpp_comments(src))
    offset_to_line = _offset_to_line_builder(cleaned)
    pattern = re.compile(r"\b(" + "|".join(re.escape(name) for name in fn_names) + r")\s*\(")
    results: List[Tuple[int, str, List[str], Tuple[int, int]]] = []
    for m in pattern.finditer(cleaned):
        end_pos = _scan_balanced(cleaned, m.end(), "(", ")")
        body = cleaned[m.end() : end_pos - 1]
        args = split_top_level_args(body)
        results.append((offset_to_line(m.start()), m.group(1), args, (m.start(), end_pos)))
    return results


def extract_trilingual_calls(src: str) -> List[Tuple[int, str, str, str, str]]:
    """Find (line, fn_name, en, ar, ja) tuples from C++ trilingual helper calls."""
    entries: List[Tuple[int, str, str, str, str]] = []
    for line_no, fn_name, args, _ in extract_cpp_calls(src, sorted(TRILINGUAL_FN_NAMES)):
        # pick/pick_wide/extras_pick/classic_pick take (lang, en, ar, ja); text takes (en, ar, ja)
        offset = 0 if fn_name == "text" else 1
        if len(args) != offset + 3:
            continue
        en = extract_cpp_string_arg(args[offset])
        ar = extract_cpp_string_arg(args[offset + 1])
        ja = extract_cpp_string_arg(args[offset + 2])
        if en is not None and ar is not None and ja is not None:
            entries.append((line_no, fn_name, en, ar, ja))
    return entries


def find_trilingual_spans(cleaned: str) -> List[Tuple[int, int]]:
    """Return character spans covered by trilingual helper calls or AR+JA peer language branches."""
    spans: List[Tuple[int, int]] = []
    fn_re = re.compile(r"\b(pick|pick_wide|extras_pick|classic_pick|text)\s*\(")
    for m in fn_re.finditer(cleaned):
        spans.append((m.start(), _scan_balanced(cleaned, m.end(), "(", ")")))

    # Capture brace-delimited scopes (functions / switch blocks / if-else chains) where both
    # ClassicLanguage::arabic and ClassicLanguage::japanese peer branches handle the same message.
    switch_re = re.compile(r"\bswitch\s*\([^)]*\)\s*\{")
    for m in switch_re.finditer(cleaned):
        end_pos = _scan_balanced(cleaned, m.end(), "{", "}")
        block = cleaned[m.start() : end_pos]
        if "ClassicLanguage::arabic" in block and "ClassicLanguage::japanese" in block:
            spans.append((m.start(), end_pos))

    if_lang_re = re.compile(
        r"\bif\s*\([^)]*ClassicLanguage::(arabic|japanese|english)\b[^)]*\)"
    )
    for m in if_lang_re.finditer(cleaned):
        # Scan up to the end of the chained else-if / else blocks.
        pos = m.end()
        n = len(cleaned)
        chain_end = pos
        while pos < n:
            while pos < n and cleaned[pos] in " \t\r\n":
                pos += 1
            if pos < n and cleaned[pos] == "{":
                pos = _scan_balanced(cleaned, pos + 1, "{", "}")
            else:
                semi = cleaned.find(";", pos)
                pos = (semi + 1) if semi != -1 else n
            chain_end = pos
            look = pos
            while look < n and cleaned[look] in " \t\r\n":
                look += 1
            if cleaned.startswith("else", look):
                after_else = look + 4
                while after_else < n and cleaned[after_else] in " \t\r\n":
                    after_else += 1
                if cleaned.startswith("if", after_else):
                    paren = cleaned.find("(", after_else + 2)
                    if paren != -1:
                        pos = _scan_balanced(cleaned, paren + 1, "(", ")")
                        continue
                pos = after_else
                continue
            break
        block = cleaned[m.start() : chain_end]
        if "ClassicLanguage::arabic" in block and "ClassicLanguage::japanese" in block:
            spans.append((m.start(), chain_end))

    # Inline ternary chains checking ClassicLanguage::arabic and ClassicLanguage::japanese
    for m in re.finditer(r"ClassicLanguage::arabic\b", cleaned):
        window_start = max(0, m.start() - 120)
        window_end = min(len(cleaned), m.end() + 260)
        snippet = cleaned[window_start:window_end]
        if "ClassicLanguage::japanese" in snippet:
            stmt_end = cleaned.find(";", m.end())
            if stmt_end != -1 and stmt_end - m.start() < 400:
                spans.append((window_start, stmt_end + 1))

    return spans


_NON_UI_WIDE_EXACT = {
    "Segoe UI",
    "Yu Gothic UI",
    "Meiryo",
    "wbx",
    "CaptainMajidMatchWindow",
    "Captain Majid development window",
    "receive-first",
    "receive-second",
    "halftime",
    "full-time",
    "latest",
    "GK",
    "Enter",
    "Shift",
    "Tab",
    "Bksp",
    "Space",
    " / Enter",
    " / Bksp",
    "English",
    "user32.dll",
    "xinput1_4.dll",
    "xinput9_1_0.dll",
    "winmm.dll",
    "CMJPWD01",
}

_SHORTHAND_TOKENS = {"Lv", "Lv.", "St", "Sp", "[GK]", "vs"}


def find_unlocalized_ui_literals(rel_path: str, src: str) -> List[Tuple[int, str, str, str]]:
    """Return (line, priority_tag, literal_text, reason) for genuine English-only UI wide literals."""
    cleaned = "\n".join(line for _, line in strip_cpp_comments(src))
    lines = cleaned.splitlines()
    offset_to_line = _offset_to_line_builder(cleaned)
    spans = find_trilingual_spans(cleaned)

    def in_trilingual_span(pos: int) -> bool:
        return any(s <= pos < e for s, e in spans)

    findings: List[Tuple[int, str, str, str]] = []
    seen_line_val: Set[Tuple[int, str]] = set()
    lit_re = re.compile(r'L"((?:[^"\\]|\\.)*)"')
    for m in lit_re.finditer(cleaned):
        if in_trilingual_span(m.start()):
            continue
        val = unescape_cpp_literal(m.group(1), True)
        if not re.search(r"[A-Za-z]{2,}", val):
            continue
        stripped = val.strip()
        if stripped in _NON_UI_WIDE_EXACT or val in _NON_UI_WIDE_EXACT:
            continue
        if stripped.startswith("--") or stripped.endswith(".dll"):
            continue
        line_no = offset_to_line(m.start())
        # Exclude Practice-mode prototype region in match_window_win32.cpp
        if rel_path.endswith("match_window_win32.cpp") and 2343 <= line_no <= 2780:
            continue
        ctx = lines[line_no - 1].strip() if 1 <= line_no <= len(lines) else ""
        # Skip Practice-mode prototypes, debug HUD lines, and CLI option parsers
        if any(
            tok in ctx
            for tok in (
                "practice_",
                "render_practice",
                "Practice",
                "DBG |",
                "dbg+=",
                "dbg=",
                "const std::wstring dbg",
                'L"DBG |',
                "option==L\"",
                "mode==L\"",
                "stage==L\"",
                "value==L\"",
                "if(option==",
            )
        ):
            continue
        if any(tok in val for tok in ("DBG |", "Seq=", "Clk=", "Ball=(", "Own=", "Stg=", "Shd=", "Diff=", "Mod=")):
            continue
        if line_no >= 2 and "const std::wstring dbg" in "\n".join(lines[max(0, line_no - 6) : line_no]):
            continue
        key = (line_no, val)
        if key in seen_line_val:
            continue
        seen_line_val.add(key)
        tok_core = stripped.lstrip("· ").strip()
        if stripped in ("L&1", "S32"):
            findings.append((line_no, "P2 - Mixed-Script Token", val, "technical password-register label without localized caption"))
        elif tok_core in _SHORTHAND_TOKENS:
            findings.append((line_no, "P2 - Mixed-Script Token", val, "English shorthand token shared into AR/JA strings"))
        else:
            findings.append((line_no, "P1 - Untranslated UI", val, "English-only UI literal with no AR/JA peer"))
    return findings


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


def audit_sidebar_clipping_risks(
    repo_root: pathlib.Path, advisories: List[str]
) -> Dict[str, int]:
    """Detect Win32 (285px) and SDL (308px) sidebar single-line clipping risks."""
    win_rel = "engine/src/match_window_win32.cpp"
    sdl_rel = "engine/src/classic_window_sdl.cpp"
    loc_rel = "engine/src/classic_localization.cpp"
    win_src = (repo_root / win_rel).read_text(encoding="utf-8")
    sdl_src = (repo_root / sdl_rel).read_text(encoding="utf-8")
    loc_src = (repo_root / loc_rel).read_text(encoding="utf-8")

    # 1. Win32 single-line sidebar label() calls (x near panel_x, w <= 290, no DT_WORDBREAK, fit_text != true)
    win32_unfit_sites: List[int] = []
    for line_no, _, args, _ in extract_cpp_calls(win_src, ["label"]):
        # Restrict strictly to Classic sidebar functions/blocks (tactics panel, stamina card, main sidebar)
        in_sidebar_region = (1201 <= line_no <= 1325) or (1892 <= line_no <= 1914) or (2017 <= line_no <= 2185)
        if not in_sidebar_region or len(args) < 7:
            continue
        x_arg = args[2].strip()
        w_arg = args[4].strip()
        flags_arg = args[9] if len(args) >= 10 else ""
        fit_arg = args[10].strip() if len(args) >= 11 else "false"
        if "panel_x" not in x_arg:
            continue
        if not (w_arg.isdigit() and int(w_arg) <= 290):
            continue
        has_wrap = "DT_WORDBREAK" in flags_arg or "wrapped" in flags_arg
        has_fit = fit_arg == "true"
        if not has_wrap and not has_fit:
            text_arg = args[1]
            if any(k in text_arg for k in ("classic_formation_code_label", 'L"Formation"', 'L"Lv"', 'L"GK"')):
                continue
            win32_unfit_sites.append(line_no)

    if win32_unfit_sites:
        lines_preview = ", ".join(str(ln) for ln in win32_unfit_sites)
        advisories.append(
            f"[P2 - Sidebar Clipping] {win_rel}: {len(win32_unfit_sites)} Classic sidebar label() calls "
            f"(w<=290px) omit DT_WORDBREAK and fit_text=true (lines {lines_preview}); "
            "long AR/EN/JA strings will clip horizontally instead of auto-shrinking to 10px"
        )

    # 2. Sidebar-scoped trilingual strings exceeding 285px Win32 (~28 cols) / 308px SDL (~36 cols)
    # Exclude SDL draw_label calls that explicitly pass wrap=true (last arg == "true").
    sdl_wrapped_lines: Set[int] = set()
    for line_no, _, args, (s_pos, e_pos) in extract_cpp_calls(sdl_src, ["draw_label"]):
        if len(args) >= 13 and args[12].strip() == "true":
            sdl_wrapped_lines.add(line_no)
            # Also cover multi-line pick_wide inside the draw_label call
            for inner_line in range(line_no, line_no + 6):
                sdl_wrapped_lines.add(inner_line)

    sidebar_long_hits: List[Tuple[str, int, str, int, str]] = []
    for line_no, fn_name, en, ar, ja in extract_trilingual_calls(sdl_src):
        if line_no < 955 or line_no > 1840 or line_no in sdl_wrapped_lines:
            continue
        for lang_code, val in (("en", en), ("ar", ar), ("ja", ja)):
            if "\n" in val:
                continue
            cols = _visible_display_columns(val)
            if cols > 28:
                sidebar_long_hits.append((sdl_rel, line_no, lang_code, cols, val))

    for line_no, fn_name, en, ar, ja in extract_trilingual_calls(win_src):
        if line_no < 1200 or line_no > 2185 or (1459 <= line_no <= 1914):
            continue
        for lang_code, val in (("en", en), ("ar", ar), ("ja", ja)):
            if "\n" in val:
                continue
            cols = _visible_display_columns(val)
            if cols > 28:
                sidebar_long_hits.append((win_rel, line_no, lang_code, cols, val))

    for line_no, fn_name, en, ar, ja in extract_trilingual_calls(loc_src):
        if line_no < 114 or line_no > 478:
            continue
        for lang_code, val in (("en", en), ("ar", ar), ("ja", ja)):
            if "\n" in val:
                continue
            cols = _visible_display_columns(val)
            if cols > 26:
                sidebar_long_hits.append((loc_rel, line_no, lang_code, cols, val))

    for rel, ln, lang_code, cols, val in sorted(sidebar_long_hits, key=lambda item: -item[3]):
        risk = "308px SDL + 285px Win32" if cols > 34 else "285px Win32"
        advisories.append(
            f"[P2 - Sidebar Clipping] {rel}:{ln} [{lang_code}] ({cols} cols, risk={risk}): {val!r}"
        )

    return {
        "win32_unfit_sidebar_sites": len(win32_unfit_sites),
        "sidebar_long_strings": len(sidebar_long_hits),
    }


def audit_rtl_mirroring(
    repo_root: pathlib.Path, advisories: List[str]
) -> Dict[str, bool]:
    """Structurally inspect SDL2 & Win32 renderers for missing or inverted RTL mirroring."""
    sdl_rel = "engine/src/classic_window_sdl.cpp"
    win_rel = "engine/src/match_window_win32.cpp"
    loc_rel = "engine/src/classic_localization.cpp"
    sdl_src = (repo_root / sdl_rel).read_text(encoding="utf-8")
    win_src = (repo_root / win_rel).read_text(encoding="utf-8")
    loc_src = (repo_root / loc_rel).read_text(encoding="utf-8")

    # 1. SDL draw_label(..., rtl, centered, wrap) -> arg[10] is rtl!
    for line_no, _, args, _ in extract_cpp_calls(sdl_src, ["draw_label"]):
        if line_no < 1610 or len(args) < 13:
            continue
        rtl_arg = args[10].strip()
        text_arg = args[1].strip()
        if rtl_arg.startswith("!"):
            advisories.append(
                f"[P1 - RTL Bug] {sdl_rel}:{line_no}: draw_label({text_arg}) passes inverted RTL flag {rtl_arg!r} "
                "(clears DT_RTLREADING/ARABIC_CHARSET on Arabic and enables them on EN/JA)"
            )

    # 2. SDL Instant Replay badge: check if pitch.x+pitch.w-162 is fixed and rtl=false
    for line_no, _, args, _ in extract_cpp_calls(sdl_src, ["draw_label"]):
        if len(args) >= 13 and args[1].strip() == "rbadge":
            x_arg = args[3].strip()
            rtl_arg = args[10].strip()
            if "rtl" not in x_arg or rtl_arg == "false":
                advisories.append(
                    f"[P2 - RTL Mirroring] {sdl_rel}:{line_no}: INSTANT REPLAY badge is pinned top-right "
                    f"(x={x_arg}, rtl={rtl_arg}) instead of mirroring to top-left when rtl=true"
                )

    # 3. SDL Replay pass outcome toast: fixed x=26 / left accent bar without rtl mirroring
    sdl_lines = sdl_src.splitlines()
    for idx, line in enumerate(sdl_lines, 1):
        if "fill(renderer,26,675,390,29,gold)" in line:
            advisories.append(
                f"[P2 - RTL Mirroring] {sdl_rel}:{idx}: pass outcome toast is fixed at x=26 with left accent bar "
                "instead of mirroring position/accent bar when rtl=true"
            )

    # 4. SDL Header Score sanity check (must use classic_score_text and pass rtl)
    sdl_score_ok = False
    for line_no, _, args, _ in extract_cpp_calls(sdl_src, ["draw_label"]):
        if len(args) >= 11 and args[1].strip() == "score" and args[10].strip() == "rtl":
            sdl_score_ok = "classic_score_text(" in sdl_src
            break
    if not sdl_score_ok:
        advisories.append(
            f"[P1 - RTL Bug] {sdl_rel}: header score does not pass classic_score_text() with rtl=rtl"
        )

    # 5. Win32 Special Move menu cursor: check for hardcoded L">  " instead of classic_menu_item_text
    for line_no, _, args, _ in extract_cpp_calls(win_src, ["label"]):
        if 1150 <= line_no < 2343 and len(args) >= 2:
            if 'L">  "' in args[1] and "classic_menu_item_text" not in args[1]:
                advisories.append(
                    f"[P1 - RTL Bug] {win_rel}:{line_no}: hardcoded LTR cursor L\">  \" in special-move menu "
                    "instead of classic_menu_item_text(..., language)"
                )

    # 6. Win32 Stamina card (render_classic_stamina_card): bar_x and stam label mirroring
    win_lines = win_src.splitlines()
    for idx, line in enumerate(win_lines, 1):
        if "void render_classic_stamina_card(" in line:
            fn_body = "\n".join(win_lines[idx - 1 : idx + 28])
            if "const int bar_x=panel_x+8" in fn_body and "panel_x+186" in fn_body:
                advisories.append(
                    f"[P2 - RTL Mirroring] {win_rel}:{idx + 14}: stamina card bar_x (panel_x+8) and Guts label "
                    "(panel_x+186) do not swap horizontally under rtl=true (diverges from SDL stamina card)"
                )
            break

    # 7. Win32 Instant Replay badge: fixed pitch_left+pitch_w-188 without rtl mirroring
    for idx, line in enumerate(win_lines, 1):
        if 'classic_pick(language,L"INSTANT REPLAY"' in line:
            snippet = "\n".join(win_lines[idx - 1 : idx + 5])
            if "rtl ?" not in snippet and "pitch_left+pitch_w-188" in snippet:
                advisories.append(
                    f"[P2 - RTL Mirroring] {win_rel}:{idx + 1}: INSTANT REPLAY badge is pinned top-right "
                    "(pitch_left+pitch_w-188) without mirroring to pitch_left+12 when rtl=true"
                )
            break

    # 8. Win32 HUD clock alignment when mirrored to x=40 under rtl=true
    for line_no, _, args, _ in extract_cpp_calls(win_src, ["label"]):
        if 1955 <= line_no <= 1980 and "classic_hud_clock_text" in args[1]:
            flags_arg = args[9] if len(args) >= 10 else ""
            if "DT_RIGHT" in flags_arg and "DT_LEFT" not in flags_arg:
                advisories.append(
                    f"[P2 - RTL Mirroring] {win_rel}:{line_no}: HUD clock mirrors box to x=40 in RTL but keeps "
                    "DT_RIGHT unconditionally instead of (rtl ? DT_LEFT : DT_RIGHT)"
                )

    # 9. classic_localization.cpp hardcoded LTR cursor check
    for idx, line in enumerate(loc_src.splitlines(), 1):
        if 'L"> "' in line and "classic_menu_item_text" not in line:
            advisories.append(
                f"[P1 - RTL Bug] {loc_rel}:{idx}: hardcoded LTR cursor L\"> \" "
                "instead of classic_menu_item_text(..., language)"
            )

    return {
        "win32_uses_classic_ltr_num": "classic_ltr_num(" in win_src,
        "sdl_uses_classic_rtl_layout": "classic_rtl_layout" in loc_src and "DT_RTLREADING" in sdl_src,
    }


def audit_sdl_and_win32_hosts(
    repo_root: pathlib.Path,
    seen_texts: Set[str],
    errors: List[str],
    advisories: List[str],
) -> Dict[str, object]:
    sdl_draw_hpp = repo_root / "engine/src/sdl_placeholder_draw.hpp"
    sdl_cpp_path = repo_root / "engine/src/classic_window_sdl.cpp"

    posix_glyphs = extract_posix_5x7_glyphs(sdl_draw_hpp)
    sdl_src = sdl_cpp_path.read_text(encoding="utf-8")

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
            f"[P3 - POSIX/GDI Font] engine/src/classic_window_sdl.cpp (#else POSIX fallback): uses 5x7 ASCII bitmap font "
            f"(sdl_placeholder_draw.hpp, {len(posix_glyphs)} chars) and drops wtext; "
            f"{len(non_ascii_codepoints)} non-ASCII Unicode codepoints (AR/JA/symbols) have no POSIX glyph rendering"
        )
    if unsupported_ascii_punct:
        advisories.append(
            f"[P3 - POSIX/GDI Font] engine/src/sdl_placeholder_draw.hpp: missing ASCII glyphs for {sorted(unsupported_ascii_punct)!r}"
        )

    # 2. Check Windows GDI font-linking / charset note in classic_window_sdl.cpp
    if 'L"Segoe UI"' in sdl_src and (
        'L"Yu Gothic UI"' not in sdl_src or 'L"Meiryo"' not in sdl_src or 'SHIFTJIS_CHARSET' not in sdl_src
    ):
        advisories.append(
            "[P3 - POSIX/GDI Font] engine/src/classic_window_sdl.cpp: Windows GDI CreateFontW hardcodes L\"Segoe UI\" "
            "(Segoe UI covers Latin+Arabic natively; Japanese relies on Windows GDI font-linking to Yu Gothic/Meiryo)"
        )

    # 3. Token/span-aware scan for genuinely untranslated English-only UI literals across host sources
    for rel in (
        "engine/src/classic_window_sdl.cpp",
        "engine/src/match_window_win32.cpp",
        "engine/src/classic_host_offline_extras.hpp",
    ):
        src = (repo_root / rel).read_text(encoding="utf-8")
        for line_no, prio_tag, val, reason in find_unlocalized_ui_literals(rel, src):
            advisories.append(f"[{prio_tag}] {rel}:{line_no}: {val!r} ({reason})")

    # 4. Structural RTL mirroring audit (SDL2 + Win32 + localization)
    rtl_metrics = audit_rtl_mirroring(repo_root, advisories)

    # 5. Sidebar clipping risk audit (285px Win32 / 308px SDL)
    clip_metrics = audit_sidebar_clipping_risks(repo_root, advisories)

    return {
        "posix_glyph_count": len(posix_glyphs),
        "non_ascii_codepoint_count": len(non_ascii_codepoints),
        "win32_uses_classic_ltr_num": rtl_metrics["win32_uses_classic_ltr_num"],
        "sdl_uses_classic_rtl_layout": rtl_metrics["sdl_uses_classic_rtl_layout"],
        "win32_unfit_sidebar_sites": clip_metrics["win32_unfit_sidebar_sites"],
        "sidebar_long_strings": clip_metrics["sidebar_long_strings"],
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
    print(f"Win32 un-fit sidebar calls     : {host_metrics['win32_unfit_sidebar_sites']}")
    print(f"Sidebar long-string risks      : {host_metrics['sidebar_long_strings']}")
    for k, v in sorted(live_info.items()):
        print(f"Live check ({k}): {v}")

    print(f"\nHard errors: {len(errors)}")
    for err in errors:
        print(f"  [ERROR] {err}")

    priority_order = {"P1": 0, "P2": 1, "P3": 2}
    def _prio_key(adv: str) -> Tuple[int, str]:
        m = re.match(r"^\[(P[123])\b", adv)
        return (priority_order.get(m.group(1), 9) if m else 9, adv)

    sorted_advisories = sorted(advisories, key=_prio_key)
    print(f"\nActionable UI / Glyph / RTL Advisories: {len(sorted_advisories)}")
    for adv in sorted_advisories:
        print(f"  [ADVISORY] {adv}")

    failed = bool(errors) or (args.strict and bool(sorted_advisories))
    print(f"\nResult: {'FAIL' if failed else 'PASS (with advisories)' if advisories else 'PASS'}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
