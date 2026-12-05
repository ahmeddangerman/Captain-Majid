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
OPTIONAL_RUNTIME_DLLS = ("SDL2.dll",)
ROOT_LAUNCHERS = (
    "Play Classic Match.cmd",
    "Review Classic Recording.cmd",
    "Open Creator Studio.cmd",
    "Open Scene Editor.cmd",
)
PORTABLE_README = """Captain Majid / Captain Tsubasa II — Portable Windows Build
============================================================

Quick Start:
- Play Classic Match:  double-click "Play Classic Match.cmd"
- Review Replay:       double-click "Review Classic Recording.cmd"
- Author Mods/Scenes:  double-click "Open Creator Studio.cmd"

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
"""


def package_windows_portable(source_root: str | Path,
                             build_dir: str | Path,
                             output_dir: str | Path,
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

        for dll in OPTIONAL_RUNTIME_DLLS:
            path = built / dll
            if path.is_file() and not validator.is_link(path):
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
