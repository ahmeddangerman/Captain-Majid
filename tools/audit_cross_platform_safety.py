#!/usr/bin/env python3
"""Cross-Platform POSIX/Windows Safety, Include Hygiene, Repo Cleanliness & Build Sync Audit.

Stdlib-only audit scanning `engine/include/`, `engine/src/`, `engine/tests/`,
repo root hygiene, and `Makefile` vs `CMakeLists.txt`:
1. Preprocessor-aware Win32/MSVC guard audit: ensures every Win32 header/API,
   pragma, and MSVC-only CRT extension outside `if(WIN32)`-only files is strictly
   inside an active `_WIN32` / `_MSC_VER` preprocessor guard.
2. Include & asset path hygiene: checks all `#include` directives and non-Win32
   asset/relative path literals for Windows backslashes (`\\`).
3. Repo root & tree hygiene (GEMINI.md Rule 4): zero loose `.obj`, `.o`, `.pdb`,
   `.exe`, `.lib`, `.dll`, or private ROM/patch/pack/RAM dumps inside the checkout.
4. `CMakeLists.txt` vs `Makefile` sync: verifies all `captain_core` `.cpp` sources
   and Classic CLI lab targets in `CMakeLists.txt` are present in `Makefile`.
"""

from __future__ import annotations

import argparse
import os
import pathlib
import re
import sys
from typing import Dict, List, Optional, Sequence, Set, Tuple


WIN32_EXCLUSIVE_FILES = frozenset(
    {
        "engine/src/match_window_win32.cpp",
        "engine/src/practice_input_win32.hpp",
        "engine/tests/practice_win32_input_tests.cpp",
    }
)

WIN32_HEADERS_RE = re.compile(
    r"^\s*#\s*include\s*[<\"](windows\.h|winsock2\.h|ws2tcpip\.h|io\.h|direct\.h|"
    r"shlobj\.h|commdlg\.h|shellapi\.h|process\.h|tchar\.h|winuser\.h|wingdi\.h)[>\"]",
    re.IGNORECASE,
)
INCLUDE_BACKSLASH_RE = re.compile(r"^\s*#\s*include\s*[<\"][^>\"]*\\[^>\"]*[>\"]")
MSVC_PRAGMA_RE = re.compile(r"^\s*#\s*pragma\s+(comment|warning|intrinsic)\b")
WIN32_API_RE = re.compile(
    r"\b("
    r"CreateDirectoryW|CreateDirectoryA|MoveFileExW|MoveFileExA|GetModuleFileNameW|GetModuleFileNameA|"
    r"DrawTextW|CreateFontW|WideCharToMultiByte|MultiByteToWideChar|WSAStartup|WSACleanup|WSADATA|"
    r"closesocket|INVALID_SOCKET|GetTickCount64|__declspec|__forceinline|__try|__except|"
    r"strcpy_s|sprintf_s|fopen_s|localtime_s|gmtime_s|_mkdir|_stricmp"
    r")\b"
)
ASSET_BACKSLASH_LITERAL_RE = re.compile(
    r'"(?:[A-Za-z]:\\\\|\.\.?\\\\|(?:assets|examples|shaders|mods|saves|packs|docs|tools)\\\\)[^"]*"'
)

ROOT_BUILD_ARTIFACTS = frozenset({".obj", ".o", ".pdb", ".exe", ".ilk", ".exp", ".lib", ".a", ".dll"})
PRIVATE_FORBIDDEN_EXTS = frozenset(
    {".nes", ".ips", ".bps", ".ups", ".cmjpack", ".cmjpdist", ".cmjball", ".cmjpwd", ".ram", ".cmjstate", ".sav", ".srm", ".state"}
)
SKIP_TREE_DIRS = frozenset({".git", "build", ".venv", "__pycache__", ".pytest_cache"})


def _strip_comments_preserve_lines(source: str) -> List[str]:
    """Strip /* */ and // comments while keeping exact 1-based line indices."""
    out: List[str] = []
    i = 0
    n = len(source)
    in_block = False
    in_str = False
    str_quote = ""
    while i < n:
        ch = source[i]
        nxt = source[i + 1] if i + 1 < n else ""
        if in_block:
            if ch == "*" and nxt == "/":
                out.append("  ")
                in_block = False
                i += 2
            elif ch == "\n":
                out.append("\n")
                i += 1
            else:
                out.append(" ")
                i += 1
        elif in_str:
            out.append(ch)
            if ch == "\\" and nxt:
                out.append(nxt)
                i += 2
            elif ch == str_quote:
                in_str = False
                i += 1
            else:
                if ch == "\n":
                    in_str = False
                i += 1
        else:
            if ch == "/" and nxt == "*":
                out.append("  ")
                in_block = True
                i += 2
            elif ch == "/" and nxt == "/":
                while i < n and source[i] != "\n":
                    out.append(" ")
                    i += 1
            elif ch in ('"', "'"):
                in_str = True
                str_quote = ch
                out.append(ch)
                i += 1
            else:
                out.append(ch)
                i += 1
    return "".join(out).splitlines()


def _strip_string_literals(line: str) -> str:
    return re.sub(r'"(?:\\.|[^"\\])*"', '""', line)


def _cond_is_win32_positive(expr: str) -> bool:
    return bool(re.search(r"(?<![!A-Za-z0-9_])(?:defined\s*\(\s*(?:_WIN32|_MSC_VER)\s*\)|_WIN32\b|_MSC_VER\b)", expr))


def _cond_is_win32_negative(expr: str) -> bool:
    return bool(re.search(r"!\s*defined\s*\(\s*(?:_WIN32|_MSC_VER)\s*\)", expr))


def audit_cpp_cross_platform(repo_root: pathlib.Path) -> Tuple[int, List[str]]:
    errors: List[str] = []
    files_checked = 0

    scan_roots = (
        repo_root / "engine" / "include",
        repo_root / "engine" / "src",
        repo_root / "engine" / "tests",
    )
    cpp_files: List[pathlib.Path] = []
    for base in scan_roots:
        if base.is_dir():
            for path in sorted(base.rglob("*")):
                if path.is_file() and path.suffix.lower() in {".cpp", ".hpp", ".h"}:
                    cpp_files.append(path)

    for path in cpp_files:
        rel = path.relative_to(repo_root).as_posix()
        files_checked += 1
        raw_text = path.read_text(encoding="utf-8", errors="replace")
        lines = _strip_comments_preserve_lines(raw_text)
        win32_exclusive = rel in WIN32_EXCLUSIVE_FILES

        # Stack frames: [is_win32_active, negated_win32_in_if]
        pp_stack: List[List[bool]] = []
        idx = 0
        while idx < len(lines):
            lineno = idx + 1
            line = lines[idx]

            # Handle backslash-continued preprocessor lines without losing line index
            joined = line
            step = 1
            if line.lstrip().startswith("#"):
                while joined.rstrip().endswith("\\") and idx + step < len(lines):
                    joined = joined.rstrip()[:-1] + " " + lines[idx + step].strip()
                    step += 1

            stripped = joined.lstrip()
            if stripped.startswith("#"):
                if INCLUDE_BACKSLASH_RE.match(stripped):
                    errors.append(f"{rel}:{lineno}: backslash in #include directive ({stripped})")

                m_ifdef = re.match(r"#\s*ifdef\s+([A-Za-z0-9_]+)", stripped)
                m_ifndef = re.match(r"#\s*ifndef\s+([A-Za-z0-9_]+)", stripped)
                m_if = re.match(r"#\s*if\b(.*)$", stripped)
                m_elif = re.match(r"#\s*elif\b(.*)$", stripped)
                m_else = re.match(r"#\s*else\b", stripped)
                m_endif = re.match(r"#\s*endif\b", stripped)

                if m_ifdef:
                    macro = m_ifdef.group(1)
                    pp_stack.append([macro in ("_WIN32", "_MSC_VER"), False])
                elif m_ifndef:
                    macro = m_ifndef.group(1)
                    pp_stack.append([False, macro in ("_WIN32", "_MSC_VER")])
                elif m_elif:
                    expr = m_elif.group(1)
                    if pp_stack:
                        pp_stack[-1][0] = _cond_is_win32_positive(expr)
                        pp_stack[-1][1] = False
                elif m_if:
                    expr = m_if.group(1)
                    is_pos = _cond_is_win32_positive(expr) and not _cond_is_win32_negative(expr)
                    is_neg = _cond_is_win32_negative(expr)
                    pp_stack.append([is_pos, is_neg])
                elif m_else:
                    if pp_stack:
                        was_win32, was_neg = pp_stack[-1]
                        pp_stack[-1] = [was_neg and not was_win32, False]
                elif m_endif:
                    if pp_stack:
                        pp_stack.pop()

                in_win32 = win32_exclusive or any(frame[0] for frame in pp_stack)
                if not in_win32:
                    if WIN32_HEADERS_RE.match(stripped):
                        errors.append(f"{rel}:{lineno}: unguarded Win32 header include ({stripped})")
                    if MSVC_PRAGMA_RE.match(stripped):
                        errors.append(f"{rel}:{lineno}: unguarded MSVC #pragma ({stripped})")
                idx += step
                continue

            in_win32 = win32_exclusive or any(frame[0] for frame in pp_stack)
            if not in_win32:
                code_no_strings = _strip_string_literals(line)
                api_match = WIN32_API_RE.search(code_no_strings)
                if api_match:
                    errors.append(f"{rel}:{lineno}: unguarded Win32/MSVC symbol `{api_match.group(1)}`")
                if not rel.startswith("engine/tests/") and ASSET_BACKSLASH_LITERAL_RE.search(line):
                    errors.append(f"{rel}:{lineno}: Windows backslash path literal outside _WIN32 guard")

            idx += 1

    return files_checked, errors


def audit_repo_hygiene(repo_root: pathlib.Path) -> Tuple[int, List[str]]:
    errors: List[str] = []
    scanned = 0

    for entry in sorted(repo_root.iterdir()):
        if entry.is_file():
            scanned += 1
            ext = entry.suffix.lower()
            if ext in ROOT_BUILD_ARTIFACTS:
                errors.append(f"Repo root contains forbidden build artifact: {entry.name}")
            if ext in PRIVATE_FORBIDDEN_EXTS:
                errors.append(f"Repo root contains forbidden private ROM/dump file: {entry.name}")

    for dirpath, dirnames, filenames in os.walk(repo_root):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_TREE_DIRS)
        rel_dir = pathlib.Path(dirpath).relative_to(repo_root)
        for fname in sorted(filenames):
            scanned += 1
            p = pathlib.Path(dirpath) / fname
            if p.suffix.lower() in PRIVATE_FORBIDDEN_EXTS:
                rel = (rel_dir / fname).as_posix()
                errors.append(f"Checkout contains forbidden private/ROM/dump artifact: {rel}")

    return scanned, errors


def _cmake_captain_core_sources(cmake_text: str) -> Tuple[Set[str], Set[str]]:
    # Collect add_library(captain_core ...) and target_sources(captain_core PRIVATE ...)
    sources: Set[str] = set()
    for match in re.finditer(r"(?:add_library\s*\(\s*captain_core|target_sources\s*\(\s*captain_core\s+PRIVATE)\s+(.*?)\)", cmake_text, re.DOTALL):
        body = match.group(1)
        for token in re.findall(r"engine/src/[A-Za-z0-9_./-]+\.cpp", body):
            sources.add(token)

    m_mod = re.search(r"set\s*\(\s*CAPTAIN_TASK010_MODULES\s+(.*?)\)", cmake_text, re.DOTALL)
    if m_mod:
        for mod in m_mod.group(1).split():
            sources.add(f"engine/src/{mod}.cpp")

    cli_targets: Set[str] = set()
    for m_cli in re.finditer(r"add_executable\s*\(\s*(captain-[a-z-]+)\b", cmake_text):
        name = m_cli.group(1)
        if name in {"captain-match-lab", "captain-prototype", "captain-shot-lab", "captain-field-lab", "captain-phase-session"}:
            cli_targets.add(name)

    return sources, cli_targets


def _makefile_core_sources(make_text: str) -> Tuple[Set[str], Set[str]]:
    # Join Makefile line continuations first
    joined = re.sub(r"\\\r?\n", " ", make_text)
    sources: Set[str] = set()
    for line in joined.splitlines():
        if re.match(r"^\s*CORE_SOURCES\s*[+:]?=", line):
            for token in re.findall(r"engine/src/[A-Za-z0-9_./-]+\.cpp", line):
                sources.add(token)
        m_mod = re.match(r"^\s*CLASSIC_TASK010_MODULES\s*=\s*(.+)$", line)
        if m_mod:
            for mod in m_mod.group(1).split():
                sources.add(f"engine/src/{mod}.cpp")

    cli_targets: Set[str] = set()
    for m_all in re.finditer(r"build/(captain-[a-z-]+)\b", joined):
        name = m_all.group(1)
        if name in {"captain-match-lab", "captain-prototype", "captain-shot-lab", "captain-field-lab", "captain-phase-session"}:
            cli_targets.add(name)

    return sources, cli_targets


def audit_cmake_makefile_sync(repo_root: pathlib.Path) -> Tuple[int, List[str]]:
    errors: List[str] = []
    cmake_text = (repo_root / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
    make_text = (repo_root / "Makefile").read_text(encoding="utf-8", errors="replace")

    cmake_core, cmake_cli = _cmake_captain_core_sources(cmake_text)
    make_core, make_cli = _makefile_core_sources(make_text)

    missing_in_make = sorted(cmake_core - make_core)
    extra_in_make = sorted(make_core - cmake_core)
    missing_cli = sorted(cmake_cli - make_cli)

    for src in missing_in_make:
        errors.append(f"CMake captain_core source missing from Makefile CORE_SOURCES: {src}")
    for src in extra_in_make:
        errors.append(f"Makefile CORE_SOURCES source absent from CMakeLists.txt captain_core: {src}")
    for cli in missing_cli:
        errors.append(f"CMake Classic CLI target missing from Makefile: {cli}")

    return len(cmake_core), errors


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--repo-root",
        type=pathlib.Path,
        default=pathlib.Path(__file__).resolve().parent.parent,
        help="Repository root path",
    )
    args = parser.parse_args(argv)
    repo_root = args.repo_root.resolve()

    cpp_files, cpp_errors = audit_cpp_cross_platform(repo_root)
    tree_entries, hygiene_errors = audit_repo_hygiene(repo_root)
    core_count, sync_errors = audit_cmake_makefile_sync(repo_root)

    all_errors = cpp_errors + hygiene_errors + sync_errors
    print("=== Cross-Platform POSIX/Win32 Guard, Repo Hygiene & Build Sync Audit ===")
    print(f"C/C++ files audited (guards/paths): {cpp_files}")
    print(f"Repo entries scanned (hygiene)    : {tree_entries}")
    print(f"captain_core sources synced       : {core_count}")
    print(f"Total violations                  : {len(all_errors)}")
    for err in all_errors:
        print(f"  [ERROR] {err}")

    if all_errors:
        print("Result: FAIL")
        return 1
    print(
        f"PASS: cross_platform_safety (cpp_files={cpp_files}, "
        f"core_synced={core_count}, hygiene_entries={tree_entries}, violations=0)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
