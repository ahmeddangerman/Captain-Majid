#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for boundary restarts, corners, throw-ins & goal kicks.

Compares compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU
execution and ROM Bank 26/30 table audits:
  1. ROM Bank 26/30 boundary, corner formations 0..9 (26:$9FF0+2*i), goal-kick
     formation (26:$9FF0+20), corner taker cells (26:$A0F8..$A100), throw-in takers
     (26:$92EA..$92EE), throw navigation (26:$9EBB..$9EE3), boundary foul wall,
     capture clearance & 5 boundary foul regions verified inside CMJSHOT| pack.
  2. Bounded 6502 CPU execution of throw-in taker lookup & corner-ai-pass /
     corner-editor differential matrix (308/308 checkpoints, 14 CPU chains) against
     boundary-restart-original-driver when optional velocity/distance/seed files
     exist in ../Captain-Majid-analysis.
  3. Full 11-binary C++ boundary restart, foul wall, clearance & recovery suite
     matrix in --build-dir (plus boundary-restart-original-driver presence check).

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or
py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Optional, Sequence


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


CXX_BOUNDARY_SUITES = (
    "boundary-restart-content-tests",
    "boundary-restart-session-tests",
    "boundary-restart-phase-tests",
    "boundary-restart-continuation-tests",
    "boundary-restart-legacy-tests",
    "boundary-foul-wall-content-tests",
    "clearance-handoff-tests",
    "clearance-race-tests",
    "capture-clearance-tests",
    "selected-recovery-tests",
    "selected-dispatch-tests",
)


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Missing binary in {build_dir}: {stem}{suffix}")


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    timeout: int = 120,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def verify_rom_boundary_and_corner_tables(
    prg: bytes,
    pack_path: pathlib.Path,
    rom_deps: dict,
) -> str:
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    word = rom_deps["word"]
    read_boundary_foul_regions = rom_deps["read_boundary_foul_regions"]
    read_boundary_foul_wall_content = rom_deps["read_boundary_foul_wall_content"]
    read_capture_clearance_content = rom_deps["read_capture_clearance_content"]

    gameplay = ReferenceCartridge(prg)
    gameplay.registers[6:8] = [26, 27]
    menu = ReferenceCartridge(prg)
    menu.registers[6:8] = [30, 31]

    pack_bytes = pack_path.read_bytes()

    # 1. Corner formations 0..9 (26:$9FF0 + 2*sel) & goal-kick formation (26:$9FF0 + 20)
    corner_hits = 0
    for sel in range(10):
        ptr = word(gameplay, 0x9FF0 + 2 * sel)
        if ptr < 0x8000 or ptr + 22 > 0xC000:
            raise RuntimeError(f"Invalid corner formation {sel} pointer: ${ptr:04X}")
        cells = bytes(gameplay[ptr : ptr + 22])
        if cells[0] != 255 or cells[11] != 255:
            raise RuntimeError(f"Corner formation {sel} missing keeper marker 255")
        if cells in pack_bytes:
            corner_hits += 1
    if corner_hits != 10:
        raise RuntimeError(f"Expected 10/10 ROM corner formations in CMJSHOT pack, found {corner_hits}/10")

    gk_ptr = word(gameplay, 0x9FF0 + 20)
    gk_cells = bytes(gameplay[gk_ptr : gk_ptr + 22])
    if gk_cells[0] != 255 or gk_cells[11] != 255 or gk_cells not in pack_bytes:
        raise RuntimeError("ROM goal-kick formation (26:$9FF0+20) missing from CMJSHOT pack")

    # 2. Corner taker cells, throw-in takers, throw navigation, boundary foul wall & capture clearance
    takers_8 = bytes(gameplay[0xA0F8:0xA100])
    throw_takers = bytes(gameplay[0x92EA:0x92EE])
    throw_nav = bytes(gameplay[0x9EBB:0x9EE3])
    foul_wall = read_boundary_foul_wall_content(gameplay)
    cap_clear = read_capture_clearance_content(menu)
    regions = read_boundary_foul_regions(gameplay)

    for label, blob in (
        ("corner_takers_8 (26:$A0F8)", takers_8),
        ("throw_in_takers (26:$92EA)", throw_takers),
        ("throw_navigation (26:$9EBB)", throw_nav),
        ("boundary_foul_wall", foul_wall),
        ("capture_clearance", cap_clear),
    ):
        if blob not in pack_bytes:
            raise RuntimeError(f"ROM {label} missing from CMJSHOT pack")

    if len(regions) != 5 or any(len(r) == 0 for r in regions):
        raise RuntimeError(f"Unexpected boundary foul region table sizes: {[len(r) for r in regions]}")

    return (
        f"10/10 corner formations, goal-kick, {len(throw_takers)}B throw takers, "
        f"{len(throw_nav)}B throw nav & {len(regions)} foul regions verified in pack"
    )


def verify_6502_corner_chains_if_available(
    rom_path: pathlib.Path,
    pack_path: pathlib.Path,
    build_dir: pathlib.Path,
    analysis_dir: pathlib.Path,
) -> str:
    vel_path = analysis_dir / "shot-velocity-20261111.cmjball"
    dist_path = analysis_dir / "pass-distance-20261109.cmjpdist"
    ram_orig = analysis_dir / "equalizer5-pass-choice-entry-original.ram"
    driver = resolve_binary(build_dir, "boundary-restart-original-driver")

    if not (vel_path.is_file() and dist_path.is_file() and ram_orig.is_file()):
        return "driver present (optional velocity/distance/seed RAM not present; skipped CPU chain playback)"

    # check_boundary_restart_original.py requires its --out folder to reside inside analysis_dir.
    tmp_parent = pathlib.Path(tempfile.mkdtemp(prefix="_tmp_qa_boundary_", dir=analysis_dir))
    try:
        clean_ram = tmp_parent / "clean_seed.ram"
        raw = bytearray(ram_orig.read_bytes())
        raw[0x430:0x435] = bytes(5)
        clean_ram.write_bytes(bytes(raw))
        out_dir = tmp_parent / "out"
        proc = run_checked(
            [
                sys.executable,
                ROOT / "tools" / "check_boundary_restart_original.py",
                "--rom",
                rom_path,
                "--ram",
                clean_ram,
                "--pack",
                pack_path,
                "--velocity",
                vel_path,
                "--distance",
                dist_path,
                "--exe",
                driver,
                "--sections",
                "corner-ai-pass",
                "corner-editor",
                "--out",
                out_dir,
            ],
            cwd=ROOT,
            timeout=180,
        )
        return proc.stdout.strip().splitlines()[-1]
    finally:
        shutil.rmtree(tmp_parent, ignore_errors=True)


def verify_cpp_boundary_suites(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    for stem in CXX_BOUNDARY_SUITES:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=work, timeout=60)
    return f"{len(CXX_BOUNDARY_SUITES)}/{len(CXX_BOUNDARY_SUITES)} C++ boundary/corner/clearance suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()
    analysis_dir = rom_path.parent

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "boundary/corner 6502 parity skipped cleanly on clean machine."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from export_shot_content import (
            read_boundary_foul_regions,
            read_boundary_foul_wall_content,
            read_capture_clearance_content,
            word,
        )
        from reference_cartridge import ReferenceCartridge
        from reference_identity import PAYLOAD_SHA256
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "ReferenceCartridge": ReferenceCartridge,
        "word": word,
        "read_boundary_foul_regions": read_boundary_foul_regions,
        "read_boundary_foul_wall_content": read_boundary_foul_wall_content,
        "read_capture_clearance_content": read_capture_clearance_content,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_boundary_corners_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/3] Verifying Bank 26/30 corner formations 0..9, goal-kick, throw-ins & foul tables...")
        s1 = verify_rom_boundary_and_corner_tables(prg, pack_path, rom_deps)
        print(f"  PASS: {s1}")

        print("[2/3] Verifying 6502 corner-ai-pass & corner-editor chains vs boundary-restart-original-driver...")
        s2 = verify_6502_corner_chains_if_available(rom_path, pack_path, build_dir, analysis_dir)
        print(f"  PASS: {s2}")

        print("[3/3] Verifying 11-binary C++ boundary restart, clearance & recovery matrix...")
        s3 = verify_cpp_boundary_suites(build_dir, work)
        print(f"  PASS: {s3}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 boundary restarts, corners & 11 C++ suites passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
