"""Assemble a portable zero-ROM Windows release folder from a verified MSVC build."""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import sys
import tempfile
import time
from typing import Sequence

from tools import classic_mod_validator as validator

REQUIRED_BINARIES = ("captain-match-window.exe", "captain-classic-sdl.exe")
OPTIONAL_BINARIES = ("captain-online-relay.exe", "captain-hd2d-toybox.exe")
OPTIONAL_RUNTIME_DLLS = ("SDL2.dll",)
OPTIONAL_TOYBOX_TOOLS = (
    "tools/hd2d_lookdev_toybox.py",
    "tools/classic_mod_validator.py",
)
PORTABLE_DOCS = (
    "docs/PLAYABLE_DEMO.md",
    "docs/ENGINE_FOUNDATION_AND_MODDING.md",
    "docs/HD2D_TOYBOX_GUIDE.md",
)
# Repo-relative fallback location of the portable MinGW SDL2 runtime (never a link/reparse point).
SDL2_FALLBACK_REL = "build/sdl-sdk/SDL2-2.30.11/x86_64-w64-mingw32/bin"
ROOT_LAUNCHERS = (
    "Play Classic Match.cmd",
    "Review Classic Recording.cmd",
    "Open Creator Studio.cmd",
    "Open Scene Editor.cmd",
)
SDL_LAUNCHERS = (
    ("Play Classic SDL (Arabic).cmd", "ar"),
    ("Play Classic SDL (English).cmd", "en"),
    ("Play Classic SDL (Japanese).cmd", "ja"),
)
RELAY_LAUNCHER = "Start Online Relay (2P-4P).cmd"
ASIAN_CUP_MOD_PACK = "examples/asia-cup-story-pack"
ASIAN_CUP_LAUNCHER = "Play Asian Cup Mod (Arabic).cmd"
TOYBOX_LAUNCHER = "Open HD-2D Look-Dev Toybox.cmd"
GENERATED_LAUNCHERS = tuple(name for name, _ in SDL_LAUNCHERS) + (
    RELAY_LAUNCHER,
    ASIAN_CUP_LAUNCHER,
    TOYBOX_LAUNCHER,
)

_SDL_LAUNCHER_TEMPLATE = """@echo off
setlocal
rem Portable one-click launcher: Captain Tsubasa II Classic (SDL2 host), language "{lang}".
rem This SDL host takes --lang en|ar|ja; the Win32 host spells it differently (see README_PORTABLE.txt).
rem SDL2.dll sits next to the EXE, so no PATH edits are needed.
set "game=%~dp0captain-classic-sdl.exe"
if not defined CAPTAIN_CONTENT_DIR set "CAPTAIN_CONTENT_DIR=%~dp0..\\Captain-Majid-analysis"
set "content=%CAPTAIN_CONTENT_DIR%"
set "pack=%content%\\field-ai-pipe-20261204.cmjpack"
set "distance=%content%\\pass-distance-20261109.cmjpdist"
set "velocity=%content%\\shot-velocity-20261111.cmjball"

for %%F in ("%game%" "%pack%" "%distance%" "%velocity%") do (
    if not exist "%%~fF" (
        echo Missing file: "%%~fF"
        echo Private content packs are NOT shipped in this folder. Set CAPTAIN_CONTENT_DIR to your own
        echo content folder, or place it at ..\\Captain-Majid-analysis next to this folder.
        pause
        exit /b 1
    )
)
set "saves=%content%\\classic-saves"
if not exist "%saves%\\" mkdir "%saves%"
if not exist "%saves%\\" (
    echo Could not open the save folder: "%saves%"
    pause
    exit /b 1
)
cd /d "%~dp0"
"%game%" "%pack%" --first-match --distance "%distance%" --velocity "%velocity%" --aspect 4:3 --lang {lang} --save-dir "%saves%" %*
if errorlevel 1 (
    echo captain-classic-sdl.exe exited with code %errorlevel%.
    pause
)
exit /b %errorlevel%
"""

_RELAY_LAUNCHER_TEXT = """@echo off
setlocal
rem Portable one-click launcher: captain-online-relay.exe (UDP room broker for invited / random 2P-4P matches).
rem Usage: double-click, or pass a UDP port as the first argument (default 27020).
rem The relay binds 127.0.0.1 only: it serves clients on this computer, or friends reaching you through your
rem own tunnel / port-forward. Press Ctrl+C to stop it.
set "relay=%~dp0captain-online-relay.exe"
if not exist "%relay%" (
    echo Missing file: "%relay%"
    pause
    exit /b 1
)
set "relayport=%~1"
if not defined relayport set "relayport=27020"
cd /d "%~dp0"
echo Starting captain-online-relay on 127.0.0.1:%relayport% ... press Ctrl+C to stop.
"%relay%" --port %relayport% --status-interval-ms 5000
if errorlevel 1 (
    echo captain-online-relay.exe exited with code %errorlevel%. Code 2 is a usage error and code 3 is a bind failure.
    pause
)
exit /b %errorlevel%
"""


_MOD_SDL_LAUNCHER_TEMPLATE = """@echo off
setlocal
rem Portable one-click launcher: Captain Tsubasa II Classic (SDL2 host), mod "{mod_posix}", language "{lang}".
rem SDL2.dll sits next to the EXE, so no PATH edits are needed.
set "game=%~dp0captain-classic-sdl.exe"
set "modpack=%~dp0{mod_win}"
if not defined CAPTAIN_CONTENT_DIR set "CAPTAIN_CONTENT_DIR=%~dp0..\\Captain-Majid-analysis"
set "content=%CAPTAIN_CONTENT_DIR%"
set "pack=%content%\\field-ai-pipe-20261204.cmjpack"
set "distance=%content%\\pass-distance-20261109.cmjpdist"
set "velocity=%content%\\shot-velocity-20261111.cmjball"

for %%F in ("%game%" "%pack%" "%distance%" "%velocity%") do (
    if not exist "%%~fF" (
        echo Missing file: "%%~fF"
        echo Private content packs are NOT shipped in this folder. Set CAPTAIN_CONTENT_DIR to your own
        echo content folder, or place it at ..\\Captain-Majid-analysis next to this folder.
        pause
        exit /b 1
    )
)
if not exist "%modpack%\\manifest.json" (
    echo Missing mod pack manifest: "%modpack%\\manifest.json"
    pause
    exit /b 1
)
set "saves=%content%\\classic-saves"
if not exist "%saves%\\" mkdir "%saves%"
if not exist "%saves%\\" (
    echo Could not open the save folder: "%saves%"
    pause
    exit /b 1
)
cd /d "%~dp0"
"%game%" "%pack%" --first-match --distance "%distance%" --velocity "%velocity%" --aspect 4:3 --lang {lang} --mod-pack "%modpack%" --difficulty {difficulty} --story-preview --save-dir "%saves%" %*
if errorlevel 1 (
    echo captain-classic-sdl.exe exited with code %errorlevel%.
    pause
)
exit /b %errorlevel%
"""


_TOYBOX_LAUNCHER_TEXT = """@echo off
setlocal
rem Portable one-click launcher: Captain Tsubasa II HD-2D Look-Dev Toybox (Phase 0 sandbox).
rem Tries bundled/local rebirth-editor-python, .venv, py -3, or python on PATH with PySide6.
rem Falls back to captain-hd2d-toybox.exe --self-check when Python + PySide6 is not available.
set "PYTHONDONTWRITEBYTECODE=1"
set "toybox_exe=%~dp0captain-hd2d-toybox.exe"
set "toybox_py=%~dp0tools\\hd2d_lookdev_toybox.py"
cd /d "%~dp0"

if not exist "%toybox_py%" goto fallback

for %%P in (
    "%~dp0rebirth-editor-python\\Scripts\\python.exe"
    "%~dp0build\\rebirth-editor-python\\Scripts\\python.exe"
    "%~dp0..\\build\\rebirth-editor-python\\Scripts\\python.exe"
    "%~dp0.venv\\Scripts\\python.exe"
    "%~dp0..\\.venv\\Scripts\\python.exe"
) do (
    if exist "%%~fP" (
        "%%~fP" -B -c "from PySide6 import QtWidgets" >nul 2>nul
        if not errorlevel 1 (
            set "toybox_py_exe=%%~fP"
            goto run_py_exe
        )
    )
)

where py >nul 2>nul
if errorlevel 1 goto try_python
py -3 -B -c "from PySide6 import QtWidgets" >nul 2>nul
if errorlevel 1 goto try_python
py -3 -B "%toybox_py%" --build-dir "%~dp0." %*
set "rc=%errorlevel%"
if not "%rc%"=="0" (
    echo hd2d_lookdev_toybox.py exited with code %rc%.
    pause
)
exit /b %rc%

:try_python
where python >nul 2>nul
if errorlevel 1 goto fallback
python -B -c "from PySide6 import QtWidgets" >nul 2>nul
if errorlevel 1 goto fallback
python -B "%toybox_py%" --build-dir "%~dp0." %*
set "rc=%errorlevel%"
if not "%rc%"=="0" (
    echo hd2d_lookdev_toybox.py exited with code %rc%.
    pause
)
exit /b %rc%

:run_py_exe
"%toybox_py_exe%" -B "%toybox_py%" --build-dir "%~dp0." %*
set "rc=%errorlevel%"
if not "%rc%"=="0" (
    echo hd2d_lookdev_toybox.py exited with code %rc%.
    pause
)
exit /b %rc%

:fallback
echo Python 3 with PySide6 is not installed in this environment.
echo To launch the interactive HD-2D Look-Dev Toybox UI, install PySide6 (e.g. py -3 -m pip install PySide6)
echo or run from a checkout with build\\rebirth-editor-python.
if not exist "%toybox_exe%" goto missing_exe
echo Running offline native fallback: "%toybox_exe%" --self-check
"%toybox_exe%" --self-check
set "rc=%errorlevel%"
if not "%rc%"=="0" echo captain-hd2d-toybox.exe --self-check failed with code %rc%.
pause
exit /b %rc%

:missing_exe
echo Missing fallback binary: "%toybox_exe%"
pause
exit /b 1
"""


def render_mod_pack_launcher(mod_rel_posix: str, *, lang: str = "ar", difficulty: str = "story") -> str:
    """Return a self-contained .cmd launcher targeting a bundled zero-ROM mod pack."""
    if lang not in ("ar", "en", "ja"):
        raise ValueError(f"Unsupported launcher language: {lang!r}")
    if validator.unsafe_path(mod_rel_posix):
        raise ValueError(f"Unsafe mod pack relative path: {mod_rel_posix!r}")
    if not difficulty or not difficulty.replace("_", "").isalnum():
        raise ValueError(f"Invalid difficulty token: {difficulty!r}")
    mod_posix = mod_rel_posix.strip("/")
    return _MOD_SDL_LAUNCHER_TEMPLATE.format(
        mod_posix=mod_posix,
        mod_win=mod_posix.replace("/", "\\"),
        lang=lang,
        difficulty=difficulty,
    )


def render_generated_launchers(
    include_relay: bool,
    *,
    include_asian_cup: bool = False,
    include_toybox: bool = False,
    mod_shortcuts: Sequence[tuple[str, str, str, str]] = (),
) -> dict[str, str]:
    """Return {launcher file name: text} for the self-contained generated launchers (LF newlines, ASCII)."""
    launchers = {name: _SDL_LAUNCHER_TEMPLATE.format(lang=lang) for name, lang in SDL_LAUNCHERS}
    if include_relay:
        launchers[RELAY_LAUNCHER] = _RELAY_LAUNCHER_TEXT
    if include_toybox:
        launchers[TOYBOX_LAUNCHER] = _TOYBOX_LAUNCHER_TEXT
    shortcuts = list(mod_shortcuts)
    if include_asian_cup:
        shortcuts.append((ASIAN_CUP_LAUNCHER, ASIAN_CUP_MOD_PACK, "ar", "story"))
    for cmd_name, mod_rel, lang, difficulty in shortcuts:
        if not cmd_name.endswith(".cmd") or "/" in cmd_name or "\\" in cmd_name or ":" in cmd_name:
            raise ValueError(f"Invalid generated launcher filename: {cmd_name!r}")
        launchers[cmd_name] = render_mod_pack_launcher(mod_rel, lang=lang, difficulty=difficulty)
    return launchers


def locate_runtime_dll(source: Path, built: Path, name: str) -> Path | None:
    """Find a runtime DLL in the build dir, else in the repo's portable SDL2 SDK; never follow links."""
    candidates = [built / name]
    if name == "SDL2.dll":
        candidates.append(source / Path(SDL2_FALLBACK_REL) / name)
    for path in candidates:
        if path.is_file() and not validator.is_link(path) and not validator.has_link_component(path.parent):
            return path
    return None


PORTABLE_README = """Captain Majid / Captain Tsubasa II - Portable Windows Build
============================================================

Quick Start (one-click launchers, SDL2 host - SDL2.dll is bundled next to the EXE):
- Play Classic SDL (Arabic):    double-click "Play Classic SDL (Arabic).cmd"    (--lang ar --first-match)
- Play Classic SDL (English):   double-click "Play Classic SDL (English).cmd"   (--lang en --first-match)
- Play Classic SDL (Japanese):  double-click "Play Classic SDL (Japanese).cmd"  (--lang ja --first-match)
- Play Asian Cup Mod (Arabic):  double-click "Play Asian Cup Mod (Arabic).cmd"  (if examples\asia-cup-story-pack was bundled)
- Online relay (if present):    double-click "Start Online Relay (2P-4P).cmd"
- HD-2D Look-Dev Toybox:        double-click "Open HD-2D Look-Dev Toybox.cmd"   (camera/DoF/Resolve LUT sandbox)
- Review Replay:                double-click "Review Classic Recording.cmd"
- Author Mods/Scenes:           double-click "Open Creator Studio.cmd"
- Win32 host:                   "Play Classic Match.cmd"

Private content is NOT included. The SDL launchers look for field-ai-pipe-20261204.cmjpack,
pass-distance-20261109.cmjpdist and shot-velocity-20261111.cmjball in a content folder: set the
CAPTAIN_CONTENT_DIR environment variable, or place the folder at ..\\Captain-Majid-analysis next to
this one. Saves are written to <content>\\classic-saves, never into this folder. The root-level
"Play Classic Match.cmd", "Review Classic Recording.cmd" and the two editor launchers are copied
from the source checkout and expect that checkout's build layout.

Language flag: captain-classic-sdl.exe takes --lang en|ar|ja; captain-match-window.exe (Win32)
takes --language (same values). Extra arguments given to an SDL launcher are appended to the command
(repeating an option is rejected by the host).

Audio: the 4-channel NES chiptune bridge (pulse x2, triangle, noise) is ON by default. Pass --no-audio
to disable it; press M in a match to mute / unmute.

Online relay: captain-online-relay.exe is a UDP room broker (invited rooms, random matchmaking, up to 16
rooms). "Start Online Relay (2P-4P).cmd" runs it on UDP port 27020 (or the port you pass as the first
argument), bound to 127.0.0.1 only; use your own tunnel or port-forward for remote friends. It prints a
status line every 5 seconds; Ctrl+C stops it. Run captain-online-relay.exe --smoke-self-check for an offline
check. The SDL launchers do not join online rooms yet. The relay launcher and EXE are included only when
captain-online-relay.exe existed in the build folder at packaging time.

In-Match Controls:
- Arrows       Move / Select Option
- Z / Enter    Confirm / Advance Story
- X / Backsp   Action Menu / Back out (Tactics)
- Space        Pause / Resume
- M            Mute / Unmute Audio
- F2           Cycle Language (English / Arabic RTL / Japanese)
- F3           Toggle Debug Inspector Bar
- F4           Toggle Dialogue Auto-Next
- Tab          Cycle Dialogue Speed (1x / 2x / MAX)
- F5 / F9      Quick-Save / Quick-Load Slot (requires --save-dir PATH)
- F6           Cycle Retro Shader Preset (Crisp / CRT / Aperture / NTSC / LCD)
- F7           Trigger / Skip Story Preview
- F8           Toggle Instant Highlight Rewind Replay

Mod Packs & Rebirth Showcase:
Pass --mod-pack examples\\classic_mod_kit to try the included zero-ROM starter kit.
Pass --mod-pack examples\\rebirth_showcase_kit --difficulty story --renderer gl (or sw) to preview Rebirth Boss-Moment FX.
Pass --mod-pack examples\\asia-cup-story-pack --difficulty story --story-preview to play the Asian Cup Story Expansion (when bundled, "Play Asian Cup Mod (Arabic).cmd" launches it directly in Arabic RTL).
Pass --supervisory-port 47820 to connect Creator Studio's Live Engine Supervisor dock.
Private content packs (.cmjpack/.cmjpdist/.cmjball) remain external to this archive.
Integrity: SHA256SUMS lists the SHA-256 of every file in this folder.
"""


def package_windows_portable(source_root: str | Path,
                             build_dir: str | Path,
                             output_dir: str | Path,
                             *,
                             dry_run: bool = False,
                             mod_shortcuts: Sequence[tuple[str, str, str, str]] = ()) -> dict:
    # Generated launchers are rendered into a private temp dir so they are audited and hashed exactly
    # like every other staged file (SHA256SUMS), and nothing is ever written to the repo root.
    gen_dir = Path(tempfile.mkdtemp(prefix="captain-portable-gen-"))
    try:
        return _package_windows_portable(
            source_root, build_dir, output_dir, gen_dir, dry_run=dry_run, mod_shortcuts=mod_shortcuts
        )
    finally:
        shutil.rmtree(gen_dir, ignore_errors=True)


def _package_windows_portable(source_root: str | Path,
                              build_dir: str | Path,
                              output_dir: str | Path,
                              gen_dir: Path,
                              *,
                              dry_run: bool = False,
                              mod_shortcuts: Sequence[tuple[str, str, str, str]] = ()) -> dict:
    source = Path(os.path.abspath(source_root))
    built = Path(os.path.abspath(build_dir))
    output = Path(os.path.abspath(output_dir))

    errors: list[dict] = []
    entries: list[dict] = []
    sources: dict[str, Path] = {}

    for label, path in (("source", source), ("build", built)):
        if not path.is_dir():
            validator.issue(errors, "missing_input", label, f"Required directory missing: {path}")
        elif validator.has_link_component(path):
            validator.issue(errors, "link", label, f"Links disallowed in path: {path}")

    if os.path.lexists(output):
        validator.issue(errors, "output", ".", "Output folder already exists; choose a new folder")
    if validator.has_link_component(output.parent):
        validator.issue(errors, "link", ".", "Output parent traverses a link/reparse point")

    # Refuse any private/forbidden artifacts at build root or inside the starter mod kit.
    if built.is_dir():
        for item in built.iterdir():
            if item.is_file():
                fname = item.name
                if validator.forbidden_extension(fname) and not fname.lower().endswith((".exe", ".dll", ".lib", ".pdb")):
                    validator.issue(errors, "forbidden_file", fname, f"Forbidden private/binary file in build folder: {fname}")
    for kit_sub in ("classic_mod_kit", "rebirth_showcase_kit", "asia-cup-story-pack"):
        kit_root = source / "examples" / kit_sub
        if kit_root.is_dir():
            for root_dir, _, filenames in os.walk(kit_root):
                for fname in filenames:
                    rel_check = os.path.relpath(Path(root_dir) / fname, kit_root).replace("\\", "/")
                    if validator.forbidden_extension(fname) or validator.private_path(rel_check):
                        validator.issue(errors, "forbidden_file", rel_check, f"Forbidden private/binary file in {kit_sub}: {rel_check}")

    if not errors:
        for exe in REQUIRED_BINARIES:
            path = built / exe
            if not path.is_file() or validator.is_link(path):
                validator.issue(errors, "missing_binary", exe, f"Required binary missing: {path}")
            else:
                entry, _ = validator.audit_file(path, exe, errors, native="windows")
                if entry:
                    entries.append(entry)
                    sources[exe] = path

        for exe in OPTIONAL_BINARIES:
            path = built / exe
            if path.is_file() and not validator.is_link(path):
                entry, _ = validator.audit_file(path, exe, errors, native="windows")
                if entry:
                    entries.append(entry)
                    sources[exe] = path

        for dll in OPTIONAL_RUNTIME_DLLS:
            path = locate_runtime_dll(source, built, dll)
            if path is not None:
                entry, _ = validator.audit_file(path, dll, errors, native="windows")
                if entry:
                    entries.append(entry)
                    sources[dll] = path

        for cmd_name in ROOT_LAUNCHERS:
            path = source / cmd_name
            if path.is_file() and not validator.is_link(path):
                entry, _ = validator.audit_file(path, cmd_name, errors)
                if entry:
                    entries.append(entry)
                    sources[cmd_name] = path

        kit_dir = source / "examples" / "classic_mod_kit"
        if not kit_dir.is_dir():
            validator.issue(errors, "missing_input", "examples/classic_mod_kit", "Starter mod kit missing")
        else:
            files = validator.walk_files(kit_dir, errors)
            for rel, path in sorted(files.items()):
                dest_rel = "examples/classic_mod_kit/" + rel
                entry, _ = validator.audit_file(path, dest_rel, errors)
                if entry:
                    entries.append(entry)
                    sources[dest_rel] = path

        for optional_kit in ("rebirth_showcase_kit", "asia-cup-story-pack"):
            opt_dir = source / "examples" / optional_kit
            if opt_dir.is_dir() and not validator.is_link(opt_dir):
                sfiles = validator.walk_files(opt_dir, errors)
                for rel, path in sorted(sfiles.items()):
                    dest_rel = f"examples/{optional_kit}/{rel}"
                    entry, _ = validator.audit_file(path, dest_rel, errors)
                    if entry:
                        entries.append(entry)
                        sources[dest_rel] = path

        for tool_rel in OPTIONAL_TOYBOX_TOOLS:
            if tool_rel in sources:
                continue
            tool_path = source / tool_rel
            if tool_path.is_file() and not validator.is_link(tool_path):
                entry, _ = validator.audit_file(tool_path, tool_rel, errors)
                if entry:
                    entries.append(entry)
                    sources[tool_rel] = tool_path

        for doc_rel in PORTABLE_DOCS:
            if doc_rel in sources:
                continue
            doc_path = source / doc_rel
            if doc_path.is_file() and not validator.is_link(doc_path):
                entry, _ = validator.audit_file(doc_path, doc_rel, errors)
                if entry:
                    entries.append(entry)
                    sources[doc_rel] = doc_path

        has_asian_cup = f"{ASIAN_CUP_MOD_PACK}/manifest.json" in sources
        has_toybox = ("captain-hd2d-toybox.exe" in sources) or ("tools/hd2d_lookdev_toybox.py" in sources)
        generated_map = render_generated_launchers(
            "captain-online-relay.exe" in sources,
            include_asian_cup=has_asian_cup,
            include_toybox=has_toybox,
            mod_shortcuts=mod_shortcuts,
        )
        for cmd_name, text in generated_map.items():
            gen_path = gen_dir / cmd_name
            gen_path.write_bytes(text.replace("\n", "\r\n").encode("ascii"))
            entry, _ = validator.audit_file(gen_path, cmd_name, errors)
            if entry:
                entries.append(entry)
                sources[cmd_name] = gen_path

    report = validator.final_report(entries, errors, platform="windows", dry_run=dry_run)
    if errors or dry_run:
        return report

    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=".win-portable-", dir=output.parent))
    try:
        for entry in entries:
            dest = staging / entry["path"]
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(sources[entry["path"]], dest)
            if hashlib.sha256(dest.read_bytes()).hexdigest() != entry["sha256"]:
                raise ValueError(f"Checksum mismatch copying {entry['path']}")
        (staging / "README_PORTABLE.txt").write_text(PORTABLE_README, encoding="utf-8")
        (staging / "SHA256SUMS").write_text(validator.checksum_lines(entries), encoding="utf-8")
        if os.path.lexists(output):
            raise ValueError("Output folder appeared unexpectedly")
        # Windows Defender / Search Indexer can briefly hold a handle on newly copied EXEs.
        for attempt in range(8):
            try:
                staging.rename(output)
                break
            except PermissionError:
                if attempt == 7:
                    raise
                time.sleep(0.1)
    finally:
        if staging.exists():
            shutil.rmtree(staging, ignore_errors=True)
    return report


def _check_ascii_crlf_launcher(path: Path, rel: str, errors: list[dict]) -> str:
    try:
        raw = path.read_bytes()
    except OSError:
        validator.issue(errors, "read", rel, "Cannot read launcher")
        return ""
    try:
        text = raw.decode("ascii")
    except UnicodeDecodeError:
        validator.issue(errors, "launcher_ascii", rel, "Generated launcher must be strict ASCII")
        return ""
    if "\r\n" not in text or "\n" in text.replace("\r\n", ""):
        validator.issue(errors, "launcher_eol", rel, "Generated launcher must use Windows CRLF line endings")
    return text


def validate_staged_bundle(staged_dir: str | Path) -> dict:
    """Audit a staged portable Windows release directory for privacy, manifests, launchers, and mod packs."""
    staged = Path(os.path.abspath(staged_dir))
    errors: list[dict] = []
    entries: list[dict] = []

    if not staged.is_dir():
        validator.issue(errors, "missing_input", ".", f"Staged folder missing: {staged}")
        return validator.final_report(entries, errors, platform="windows")
    if validator.has_link_component(staged):
        validator.issue(errors, "link", ".", f"Links disallowed in staged path: {staged}")
        return validator.final_report(entries, errors, platform="windows")

    files = validator.walk_files(staged, errors)
    allowed_native = set(REQUIRED_BINARIES) | set(OPTIONAL_BINARIES) | set(OPTIONAL_RUNTIME_DLLS)
    hashed_map: dict[str, str] = {}

    for rel, path in sorted(files.items()):
        if rel in allowed_native:
            entry, _ = validator.audit_file(path, rel, errors, native="windows")
        elif rel.lower().endswith((".exe", ".dll")):
            validator.issue(errors, "unexpected_native", rel, f"Unexpected native binary in staged bundle: {rel}")
            entry = None
        else:
            entry, _ = validator.audit_file(path, rel, errors)
        if entry:
            entries.append(entry)
            if rel not in ("SHA256SUMS", "README_PORTABLE.txt"):
                hashed_map[rel] = entry["sha256"]

    for req_exe in REQUIRED_BINARIES:
        if req_exe not in files:
            validator.issue(errors, "missing_binary", req_exe, f"Required staged binary missing: {req_exe}")
    if "README_PORTABLE.txt" not in files:
        validator.issue(errors, "missing_file", "README_PORTABLE.txt", "README_PORTABLE.txt missing")

    if "SHA256SUMS" not in files:
        validator.issue(errors, "missing_file", "SHA256SUMS", "SHA256SUMS missing")
    else:
        try:
            sums_lines = [ln for ln in files["SHA256SUMS"].read_text(encoding="utf-8").splitlines() if ln.strip()]
        except (OSError, UnicodeDecodeError):
            validator.issue(errors, "sha256sums", "SHA256SUMS", "Cannot read SHA256SUMS as UTF-8")
            sums_lines = []
        recorded: dict[str, str] = {}
        for ln in sums_lines:
            if "  " not in ln:
                validator.issue(errors, "sha256sums", "SHA256SUMS", f"Malformed SHA256SUMS line: {ln}")
                continue
            digest, rel = ln.split("  ", 1)
            recorded[rel] = digest
        for rel in sorted(hashed_map):
            if rel not in recorded:
                validator.issue(errors, "sha256sums", rel, f"File missing from SHA256SUMS: {rel}")
            elif recorded[rel] != hashed_map[rel]:
                validator.issue(errors, "sha256sums", rel, f"SHA-256 mismatch for {rel}")
        for rel in sorted(set(recorded) - set(hashed_map)):
            validator.issue(errors, "sha256sums", rel, f"Stale SHA256SUMS entry without file: {rel}")

    for lname, lang in SDL_LAUNCHERS:
        if lname not in files:
            validator.issue(errors, "missing_launcher", lname, f"Missing SDL launcher: {lname}")
        else:
            ltext = _check_ascii_crlf_launcher(files[lname], lname, errors)
            if ltext and (f"--lang {lang} " not in ltext or "--first-match" not in ltext or "captain-classic-sdl.exe" not in ltext):
                validator.issue(errors, "launcher_content", lname, f"Unexpected SDL launcher content in {lname}")

    if "captain-online-relay.exe" in files:
        if RELAY_LAUNCHER not in files:
            validator.issue(errors, "missing_launcher", RELAY_LAUNCHER, f"Missing relay launcher: {RELAY_LAUNCHER}")
        else:
            rtext = _check_ascii_crlf_launcher(files[RELAY_LAUNCHER], RELAY_LAUNCHER, errors)
            if rtext and "captain-online-relay.exe" not in rtext:
                validator.issue(errors, "launcher_content", RELAY_LAUNCHER, "Relay launcher missing executable reference")

    if f"{ASIAN_CUP_MOD_PACK}/manifest.json" in files:
        if ASIAN_CUP_LAUNCHER not in files:
            validator.issue(errors, "missing_launcher", ASIAN_CUP_LAUNCHER, f"Missing mod launcher: {ASIAN_CUP_LAUNCHER}")
        else:
            atext = _check_ascii_crlf_launcher(files[ASIAN_CUP_LAUNCHER], ASIAN_CUP_LAUNCHER, errors)
            if atext and ("--mod-pack" not in atext or "--lang ar " not in atext):
                validator.issue(errors, "launcher_content", ASIAN_CUP_LAUNCHER, "Asian Cup launcher missing required flags")

    if ("captain-hd2d-toybox.exe" in files) or ("tools/hd2d_lookdev_toybox.py" in files):
        if TOYBOX_LAUNCHER not in files:
            validator.issue(errors, "missing_launcher", TOYBOX_LAUNCHER, f"Missing Toybox launcher: {TOYBOX_LAUNCHER}")
        else:
            ttext = _check_ascii_crlf_launcher(files[TOYBOX_LAUNCHER], TOYBOX_LAUNCHER, errors)
            if ttext and ('--build-dir "%~dp0' not in ttext or "captain-hd2d-toybox.exe" not in ttext or "--self-check" not in ttext):
                validator.issue(errors, "launcher_content", TOYBOX_LAUNCHER, "Toybox launcher missing build-dir or self-check fallback")

    for kit_sub in ("classic_mod_kit", "rebirth_showcase_kit", "asia-cup-story-pack"):
        kit_dir = staged / "examples" / kit_sub
        if kit_dir.is_dir():
            kit_rep = validator.validate_pack(kit_dir)
            for err in kit_rep.get("errors", []):
                validator.issue(errors, err["code"], f"examples/{kit_sub}/{err['path']}", err["message"])

    return validator.final_report(entries, errors, platform="windows")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    report = package_windows_portable(args.source_root, args.build_dir, args.output_dir, dry_run=args.dry_run)
    print(f"valid={report['valid']} files={len(report['files'])} errors={len(report['errors'])}")
    if not report["valid"]:
        for err in report["errors"]:
            print(f"ERROR [{err['code']}] {err['path']}: {err['message']}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
