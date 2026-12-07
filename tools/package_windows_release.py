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

from tools import classic_mod_validator as validator

REQUIRED_BINARIES = ("captain-match-window.exe", "captain-classic-sdl.exe")
OPTIONAL_BINARIES = ("captain-online-relay.exe",)
OPTIONAL_RUNTIME_DLLS = ("SDL2.dll",)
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
GENERATED_LAUNCHERS = tuple(name for name, _ in SDL_LAUNCHERS) + (RELAY_LAUNCHER,)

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


def render_generated_launchers(include_relay: bool) -> dict[str, str]:
    """Return {launcher file name: text} for the self-contained generated launchers (LF newlines, ASCII)."""
    launchers = {name: _SDL_LAUNCHER_TEMPLATE.format(lang=lang) for name, lang in SDL_LAUNCHERS}
    if include_relay:
        launchers[RELAY_LAUNCHER] = _RELAY_LAUNCHER_TEXT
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
- Online relay (if present):    double-click "Start Online Relay (2P-4P).cmd"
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
Pass --supervisory-port 47820 to connect Creator Studio's Live Engine Supervisor dock.
Private content packs (.cmjpack/.cmjpdist/.cmjball) remain external to this archive.
Integrity: SHA256SUMS lists the SHA-256 of every file in this folder.
"""


def package_windows_portable(source_root: str | Path,
                             build_dir: str | Path,
                             output_dir: str | Path,
                             *,
                             dry_run: bool = False) -> dict:
    # Generated launchers are rendered into a private temp dir so they are audited and hashed exactly
    # like every other staged file (SHA256SUMS), and nothing is ever written to the repo root.
    gen_dir = Path(tempfile.mkdtemp(prefix="captain-portable-gen-"))
    try:
        return _package_windows_portable(source_root, build_dir, output_dir, gen_dir, dry_run=dry_run)
    finally:
        shutil.rmtree(gen_dir, ignore_errors=True)


def _package_windows_portable(source_root: str | Path,
                              build_dir: str | Path,
                              output_dir: str | Path,
                              gen_dir: Path,
                              *,
                              dry_run: bool = False) -> dict:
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
    for kit_sub in ("classic_mod_kit", "rebirth_showcase_kit"):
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

        for cmd_name, text in render_generated_launchers("captain-online-relay.exe" in sources).items():
            gen_path = gen_dir / cmd_name
            gen_path.write_bytes(text.replace("\n", "\r\n").encode("ascii"))
            entry, _ = validator.audit_file(gen_path, cmd_name, errors)
            if entry:
                entries.append(entry)
                sources[cmd_name] = gen_path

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

        showcase_dir = source / "examples" / "rebirth_showcase_kit"
        if showcase_dir.is_dir() and not validator.is_link(showcase_dir):
            sfiles = validator.walk_files(showcase_dir, errors)
            for rel, path in sorted(sfiles.items()):
                dest_rel = "examples/rebirth_showcase_kit/" + rel
                entry, _ = validator.audit_file(path, dest_rel, errors)
                if entry:
                    entries.append(entry)
                    sources[dest_rel] = path

        for doc_rel in ("docs/PLAYABLE_DEMO.md", "docs/ENGINE_FOUNDATION_AND_MODDING.md"):
            doc_path = source / doc_rel
            if doc_path.is_file() and not validator.is_link(doc_path):
                entry, _ = validator.audit_file(doc_path, doc_rel, errors)
                if entry:
                    entries.append(entry)
                    sources[doc_rel] = doc_path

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
