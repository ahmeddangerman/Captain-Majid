#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for kickoff opening/goal-conceded
selection & formations (`26:$DAF5/$DB4B/$DC07`), set-piece corner/free-kick/goal-kick
restart formation placement (`26:$9E0D/$9FF0/$A0F8..$A101`), boundary/throw/foul/corner
tables & 6502 CPU chains.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import random
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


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
    stdin_text: Optional[str] = None,
    timeout: int = 180,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        input=stdin_text,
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


def verify_kickoff_selection_and_formation_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 26:$DAF5 kickoff receiver selection (512 cases), 26:$DB4B kickoff
    side selection (65,536 team x random cases), and 26:$DC07 kickoff formation
    placement (128 x 22-player cases) against compiled C++ binaries."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    sel_exe = resolve_binary(build_dir, "kickoff-selection-tests")
    form_exe = resolve_binary(build_dir, "kickoff-formation-tests")

    m = ObservedCartridge(prg, bytes(2048), None, set())
    m.registers[6:8] = [26, 27]
    m.select = 7
    cpu = MPU(memory=m)

    # 1a) Receiver selection (26:$DAF5..$DB0B: 2 sides x 256 random bytes = 512 cases)
    rec_in: List[str] = []
    rec_want: List[int] = []
    for side in (0, 11):
        for rnd in range(256):
            m[0x5FB], m[0xE2] = side, rnd
            cpu.pc, cpu.p = 0xDAF5, cpu.UNUSED
            for _ in range(50):
                if cpu.pc == 0xDB0B:
                    break
                cpu.step()
            else:
                raise RuntimeError("26:$DAF5 receiver selection exceeded step limit")
            rec_in.append(f"{side} {rnd}\n")
            rec_want.append(m[0x5FC])
    p_rec = run_checked([sel_exe, "--batch"], cwd=work, stdin_text="".join(rec_in))
    if [int(x) for x in p_rec.stdout.splitlines()] != rec_want:
        raise RuntimeError("26:$DAF5 kickoff receiver mismatch vs C++")

    # 1b) Opening side selection (26:$DB4B..$DB61: 256 teams x 256 randoms = 65,536 cases)
    side_in: List[str] = []
    side_want: List[int] = []
    for team in range(256):
        for rnd in range(256):
            m[0x2B], m[0xE2] = team, rnd
            cpu.pc, cpu.p = 0xDB4B, cpu.UNUSED
            for _ in range(25):
                if cpu.pc == 0xDB61:
                    break
                cpu.step()
            else:
                raise RuntimeError("26:$DB4B kickoff side selection exceeded step limit")
            if m[0x44F] != m[0x5FB]:
                raise RuntimeError("26:$DB4B $044F != $05FB")
            side_in.append(f"{team} {rnd}\n")
            side_want.append(m[0x5FB])
    p_side = run_checked([sel_exe, "--side-batch"], cwd=work, stdin_text="".join(side_in))
    if [int(x) for x in p_side.stdout.splitlines()] != side_want:
        raise RuntimeError("26:$DB4B kickoff side mismatch vs C++")

    # 1c) Kickoff formation placement (26:$DC07: 2 sides x 4 left x 4 right x 4 samples = 128 x 22)
    on_tbl = [m[i] for i in range(0xDC87, 0xDCB3)]
    off_tbl = [m[i] for i in range(0xDCB3, 0xDCDF)]
    rng = random.Random(0x107)
    form_in: List[str] = []
    form_want: List[List[int]] = []
    for side in (0, 11):
        for left in range(4):
            for right in range(4):
                for _ in range(4):
                    ram = bytearray(2048)
                    ram[0x5FB], ram[0x2C], ram[0x2E] = side, left, right
                    positions: List[int] = []
                    for slot in range(22):
                        px, py = rng.randrange(65536), rng.randrange(65536)
                        positions.extend((px, py))
                        base = 0x300 + slot * 12
                        ram[base + 5 : base + 7] = px.to_bytes(2, "little")
                        ram[base + 7 : base + 9] = py.to_bytes(2, "little")
                    m_f = ObservedCartridge(prg, bytes(ram), None, set())
                    m_f.registers[6:8] = [26, 27]
                    m_f.select = 7
                    cpu_f = MPU(memory=m_f)
                    cpu_f.pc, cpu_f.sp, cpu_f.p = 0xDC07, 0xFD, cpu_f.UNUSED
                    m_f[0x1FE], m_f[0x1FF] = 255, 1
                    for _ in range(20_000):
                        if cpu_f.pc == 0x200:
                            break
                        cpu_f.step()
                    else:
                        raise RuntimeError("26:$DC07 kickoff formation exceeded step limit")
                    vals: List[int] = []
                    for slot in range(22):
                        base = 0x300 + slot * 12
                        vals.extend((m_f[base + 5] | (m_f[base + 6] << 8), m_f[base + 7] | (m_f[base + 8] << 8)))
                    form_in.append(" ".join(map(str, [side, left, right, *on_tbl, *off_tbl, *positions])) + "\n")
                    form_want.append(vals)
    p_form = run_checked([form_exe, "--batch"], cwd=work, stdin_text="".join(form_in))
    form_got = [[int(x) for x in ln.split()] for ln in p_form.stdout.splitlines() if ln.strip()]
    if form_got != form_want:
        raise RuntimeError("26:$DC07 kickoff formation mismatch vs C++")

    return (
        f"26:$DAF5 ({len(rec_want)} recv); 26:$DB4B ({len(side_want)} side); "
        f"26:$DC07 ({len(form_want)}x22 formation) == C++"
    )


def verify_set_piece_restart_formations_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[2/4] Execute live 6502 26:$9E0D..$9E56 corner/free-kick/extended-corner restart
    formation loader (26:$9FF0 + 26:$A0F8..$A101, 10 rows x 22 slots) directly against
    C++ `place_restart_formation` (`--restart-formation-batch`)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref_mem = ObservedCartridge(prg, bytes(2048), None, set())
    ref_mem.registers[6:8] = [26, 27]
    ref_mem.select = 7

    cells_10x22: List[int] = []
    for sel in range(10):
        ptr = ref_mem[0x9FF0 + 2 * sel] | (ref_mem[0x9FF1 + 2 * sel] << 8)
        cells_10x22.extend(ref_mem[ptr + s] for s in range(22))
    takers_10 = [ref_mem[0xA0F8 + sel] for sel in range(10)]

    rng = random.Random(0x9E0D)
    inputs: List[Tuple[int, ...]] = []
    expected: List[Tuple[int, ...]] = []
    for sel in range(10):
        for side in (0, 11):
            takers = (1, 7, 10) if side == 0 else (12, 17, 21)
            for taker in takers:
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB], ram[0x441] = side, taker
                positions: List[int] = []
                for slot in range(22):
                    px, py = rng.randrange(65536), rng.randrange(65536)
                    positions.extend((px, py))
                    base = 0x300 + slot * 12
                    ram[base + 5 : base + 7] = px.to_bytes(2, "little")
                    ram[base + 7 : base + 9] = py.to_bytes(2, "little")
                m = ObservedCartridge(prg, bytes(ram), None, set())
                m.registers[6:8] = [26, 27]
                m.select = 7
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p, cpu.a = 0x9E0D, 0xFD, cpu.UNUSED, sel
                m[0x1FE], m[0x1FF] = 255, 1
                for _ in range(10_000):
                    if cpu.pc == 0x9E56:
                        break
                    cpu.step()
                else:
                    raise RuntimeError(f"26:$9E0D exceeded step limit on sel={sel} side={side} taker={taker}")
                vals: List[int] = []
                for slot in range(22):
                    base = 0x300 + slot * 12
                    vals.extend((m[base + 5] | (m[base + 6] << 8), m[base + 7] | (m[base + 8] << 8)))
                inputs.append((side, taker, sel, *cells_10x22, *takers_10, *positions))
                expected.append(tuple(vals))

    verify_shot_state.compare(proto_exe, "--restart-formation-batch", inputs, expected)
    return f"26:$9E0D/$9FF0/$A0F8 set-piece restart formations 0..9 ({len(inputs)}x22 positions) == C++"


def verify_boundary_corners_and_chains(
    rom_path: pathlib.Path,
    prg: bytes,
    pack_path: pathlib.Path,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[3/4] Audit Bank 26/30 corner formations, goal-kick, throw-in takers, throw navigation,
    foul wall & 6502 corner/throw/foul CPU chains via check_boundary_and_corners_original."""
    cbac = rom_deps["check_boundary_and_corners_original"]
    t_msg = cbac.verify_rom_boundary_and_corner_tables(prg, pack_path, rom_deps)
    c_msg = cbac.verify_6502_corner_chains_if_available(rom_path, pack_path, build_dir, rom_path.parent)
    return f"{t_msg} | {c_msg}"


def verify_restarts_and_formations_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute C++ kickoff, restart options, boundary restart, foul wall & clearance suites."""
    suites = (
        "kickoff-selection-tests",
        "kickoff-formation-tests",
        "kickoff-session-tests",
        "restart-options-tests",
        "restart-route-tests",
        "restart-execution-provider-tests",
        "classic-restart-area-handoff-tests",
        "classic-scored-restart-runtime-tests",
        "boundary-restart-content-tests",
        "boundary-restart-session-tests",
        "boundary-restart-phase-tests",
        "boundary-restart-continuation-tests",
        "boundary-restart-legacy-tests",
        "boundary-foul-wall-content-tests",
        "clearance-handoff-tests",
        "clearance-race-tests",
        "capture-clearance-tests",
        "selected-dispatch-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ kickoff/restart/set-piece/clearance suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = args.rom if args.rom is not None else (analysis_dir / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack if args.pack is not None else (analysis_dir / "field-ai-pipe-20261204.cmjpack")

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "kickoff & set-piece restart 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "kickoff-selection-tests")
        resolve_binary(args.build_dir, "kickoff-formation-tests")
        resolve_binary(args.build_dir, "boundary-restart-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 restarts/formations parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_boundary_and_corners_original as cbac
        import verify_shot_state
        from export_shot_content import (
            read_boundary_foul_regions,
            read_boundary_foul_wall_content,
            read_capture_clearance_content,
            word,
        )
        from reference_cartridge import ReferenceCartridge
        from trace_field_script import ObservedCartridge
        from verify_action_strength import PAYLOAD_SHA256
    except Exception as exc:
        print(f"SKIPPED: py65/ROM research imports unavailable ({exc}); skipping cleanly.")
        return 0

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "word": word,
        "read_boundary_foul_regions": read_boundary_foul_regions,
        "read_boundary_foul_wall_content": read_boundary_foul_wall_content,
        "read_capture_clearance_content": read_capture_clearance_content,
        "check_boundary_and_corners_original": cbac,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_restarts_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 kickoff receiver ($DAF5), side ($DB4B) & formation ($DC07) vs C++...")
        s1 = verify_kickoff_selection_and_formation_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 set-piece restart formations ($9E0D/$9FF0/$A0F8) vs C++...")
        s2 = verify_set_piece_restart_formations_6502(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 corner, throw-in, goal-kick & foul tables + CPU chains...")
        s3 = verify_boundary_corners_and_chains(rom_path, prg, pack_path, rom_deps, args.build_dir)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 18 C++ kickoff, restart, boundary & clearance suites...")
        s4 = verify_restarts_and_formations_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 kickoffs, set-piece restarts & formations verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
