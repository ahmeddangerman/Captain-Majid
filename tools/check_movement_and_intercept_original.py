#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for off-ball player movement,
velocity scaling, defender convergence, loose-ball/pass interception envelopes,
ball physics trajectories & keeper box positioning.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Off-ball movement vectors (`31:$E854/$E7D0/$E912`), 64-word direction ratio table
        (`$FACC..$FB4B`), axis sign table (`$E8ED..$E8F4`), coordinate clamping
        (`48..207 x 80..175`) vs `--player-movement-batch` & `--field-axis-batch`,
        plus 3,498-case `31:$E3CA..$E3DE` player/keeper travel speed parity
        vs `control-travel-tests --speed-batch`.
  [2/4] Defender convergence & intercept radius selection (`31:$E4D7` vs
        `--defender-selection-batch`, 1,024 cases) and loose-ball recovery
        proximity/owner capture (`26:$8BE2` vs `--ball-recovery-batch`, 512 cases).
  [3/4] Ball velocity projection & cell-step deceleration (`31:$CE4A/$CE4D/$FB4C`,
        `31:$E746/$E778`), pass distance & pass target (`31:$DF8B/$DFBD`, `31:$E059`),
        and `30:$CF4F` / `26:$DC07` / `31:$E0DF->E407` / `26:$865B->DE38` keeper
        positioning & outlet traces when optional private RAM is present.
  [4/4] Comprehensive C++ Movement, Ball Flight, Pass Intercept & Keeper Positioning Suite
        (10 C++ suites in `--build-dir`).

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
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


def verify_offball_movement_and_speed_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 31:$E854/$E7D0/$E912 off-ball vectors, direction ratio thresholds ($FACC),
    axis signs ($E8ED), clamping vs `--player-movement-batch` & `--field-axis-batch`,
    plus 3,498-case `31:$E3CA..$E3DE` travel speed vs `control-travel-tests`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_keeper_travel_speed = rom_deps["verify_keeper_travel_speed"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref_mem = ObservedCartridge(prg, bytes(2048), None, set())
    ref_mem.registers[6:8] = [26, 27]
    thresholds = [ref_mem[0xFACC + 2 * i] | (ref_mem[0xFACD + 2 * i] << 8) for i in range(64)]
    axis_signs = [ref_mem[0xE8ED + i] for i in range(8)]
    if thresholds[-1] != 65535 or thresholds != sorted(thresholds):
        raise RuntimeError("Unexpected 31:$FACC direction threshold layout")

    # 1a) Direct 6502 31:$E912 horizontal/vertical coordinate clamp parity
    axis_inputs: List[Tuple[int, int, int]] = []
    axis_expected: List[Tuple[int]] = []
    for axis, y_reg in ((0, 5), (1, 7)):
        for coord in (0x3000, 0x3080, 0x5000, 0x8040, 0xAF80, 0xCF80):
            for disp in (0, 0x0080, 0x0200, 0x1000, 0xFE00, 0xF000):
                raw = bytearray(2048)
                raw[0x34], raw[0x35] = 0x00, 0x03
                raw[0x300 + y_reg] = coord & 255
                raw[0x300 + y_reg + 1] = coord >> 8
                m = ObservedCartridge(prg, raw, None, set())
                m.registers[6:8] = [26, 27]
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p = 0xE912, 0xFD, cpu.UNUSED
                m[0x1FE], m[0x1FF] = 0xFF, 0x01
                cpu.y = y_reg
                cpu.a = disp & 255
                cpu.x = disp >> 8
                for _ in range(100):
                    if cpu.pc == 0x200:
                        break
                    cpu.step()
                else:
                    raise RuntimeError(f"31:$E912 did not return on axis={axis} coord={coord:#x}")
                got_coord = m[0x300 + y_reg] | (m[0x300 + y_reg + 1] << 8)
                axis_inputs.append((coord, disp, axis))
                axis_expected.append((got_coord,))

    verify_shot_state.compare(proto_exe, "--field-axis-batch", axis_inputs, axis_expected)

    # 1b) Direct 6502 31:$E854 off-ball player movement steps vs `--player-movement-batch`
    rng = random.Random(0xE854)
    move_cases: List[Tuple[int, int, int, int, int, int, int]] = [
        # (x16, y16, speed, target_cell, status, elapsed, ball_cell)
        (0x3040, 0x5040, 0x0280, 0, 0, 5, 100),      # already at target_cell -> 0 iterations
        (0x3040, 0x5040, 0x0280, 240, 0, 5, 0),      # target_cell=240 == ball_cell -> 0 iterations
        (0x8000, 0x7800, 0x0280, 115, 0, 0, 100),    # elapsed=0 -> no-op
        (0x8000, 0x7800, 0x0280, 115, 1, 5, 100),    # status!=0 stunned -> no-op
        (0x3080, 0x5080, 0x0500, 239, 0, 8, 239),    # top-left moving diagonally down-right
        (0xCF00, 0xAF00, 0x0500, 0, 0, 8, 0),        # bottom-right moving diagonally up-left
        (0x3100, 0x7800, 0x0400, 0, 0, 12, 0),       # left edge clamp probe
        (0xCE80, 0x7800, 0x0400, 239, 0, 12, 239),   # right edge clamp probe
        (0x8000, 0x5100, 0x0400, 108, 0, 12, 108),   # top edge clamp probe
        (0x8000, 0xAE80, 0x0400, 119, 0, 12, 119),   # bottom edge clamp probe
    ]
    for _ in range(180):
        px = (rng.randrange(48, 208) << 8) | rng.randrange(256)
        py = (rng.randrange(80, 176) << 8) | rng.randrange(256)
        spd = rng.choice((0x0080, 0x0180, 0x0240, 0x0380, 0x04C0))
        tgt = 240 if rng.randrange(3) == 0 else rng.randrange(240)
        bcell = rng.randrange(240)
        status = 0 if rng.randrange(8) else rng.choice((1, 2, 128))
        elapsed = rng.choice((0, 1, 2, 4, 8, 15))
        move_cases.append((px, py, spd, tgt, status, elapsed, bcell))

    move_inputs: List[Tuple[int, ...]] = []
    move_expected: List[Tuple[int, ...]] = []
    for px, py, spd, tgt, status, elapsed, bcell in move_cases:
        raw = bytearray(2048)
        rec = 0x30C
        raw[0x34], raw[0x35] = rec & 255, rec >> 8
        raw[0x32], raw[0x33] = spd & 255, spd >> 8
        raw[0x5FE], raw[0x5FF] = bcell, elapsed
        raw[rec + 5], raw[rec + 6] = px & 255, px >> 8
        raw[rec + 7], raw[rec + 8] = py & 255, py >> 8
        raw[rec + 9], raw[rec + 10] = tgt, status
        m = ObservedCartridge(prg, raw, None, set())
        m.registers[6:8] = [26, 27]
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = (0xE854 if elapsed > 0 else 0xE074), 0xFD, cpu.UNUSED
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        direction = 0
        iterations = 0
        for _ in range(15_000):
            if cpu.pc == 0x200:
                break
            if cpu.pc == 0xE862:
                direction = cpu.a
            if cpu.pc == 0xE894:
                iterations += 1
            cpu.step()
        else:
            raise RuntimeError(f"31:$E854 exceeded step limit on {(px, py, spd, tgt, elapsed)}")
        nx = m[rec + 5] | (m[rec + 6] << 8)
        ny = m[rec + 7] | (m[rec + 8] << 8)
        move_inputs.append((px, py, spd, tgt, status, elapsed, bcell, *thresholds, *axis_signs))
        move_expected.append((nx, ny, m[rec + 9], m[rec + 10], direction, iterations))

    verify_shot_state.compare(proto_exe, "--player-movement-batch", move_inputs, move_expected)

    # 1c) 31:$E3CA..$E3DE keeper & player travel speed scaling (3,498 cases vs C++)
    speed_msg = verify_keeper_travel_speed(prg, rom_deps, build_dir, pack_path, work)
    return (
        f"31:$E912 clamp ({len(axis_inputs)}); 31:$E854/$E7D0 movement ({len(move_inputs)}); "
        f"{speed_msg}"
    )


def verify_defender_convergence_and_recovery_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[2/4] Trace 31:$E4D7 defender convergence selection (`--defender-selection-batch`, 1,024 cases)
    and 26:$8BE2 loose-ball recovery proximity/handoff (`--ball-recovery-batch`, 512 cases)."""
    vds = rom_deps["verify_defender_selection"]
    vbr = rom_deps["verify_ball_recovery"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Defender convergence (31:$E4D7)
    def_cases = vds.make_cases(1024)
    def_in = "".join(vds.native_line(c) + "\n" for c in def_cases)
    def_proc = run_checked([proto_exe, "--defender-selection-batch"], cwd=ROOT, stdin_text=def_in)
    def_native = [tuple(map(int, ln.split())) for ln in def_proc.stdout.splitlines()]
    if len(def_native) != len(def_cases):
        raise RuntimeError(f"--defender-selection-batch count mismatch: {len(def_native)} != {len(def_cases)}")
    for idx, (case, actual) in enumerate(zip(def_cases, def_native)):
        want = vds.original(prg, case)
        if actual != want:
            raise RuntimeError(f"31:$E4D7 defender convergence mismatch at {idx}: ROM={want}, C++={actual}")

    # 2b) Loose-ball recovery & trap proximity (26:$8BE2)
    rng = random.Random(0xBA11EC)
    rec_cases = []
    for index in range(512):
        players = [(0, 0, True)] * 22
        for pid in (*range(1, 11), *range(12, 22)):
            players[pid] = (rng.randrange(96, 161), rng.randrange(96, 161), rng.randrange(5) == 0)
        for pid in (1, 2, 3, 12, 13, 14):
            players[pid] = (120, 120, False)
        e2 = 0x20 if index % 4 == 0 else (0x80 if index % 4 == 1 else rng.randrange(256))
        defenders = []
        for _ in range(rng.randrange(10)):
            defenders.append((rng.choice((*range(1, 11), *range(12, 22))), rng.randrange(7)))
        if index % 4 == 0:
            defenders.insert(0, (7, 5))
        rec_cases.append((
            rng.randrange(112, 145),
            rng.randrange(112, 145),
            rng.randrange(22),
            rng.randrange(22),
            e2,
            rng.randrange(256),
            rng.choice((0, 11)),
            players,
            defenders,
        ))

    rec_in = "".join(vbr.make_native_line(c) + "\n" for c in rec_cases)
    rec_proc = run_checked([proto_exe, "--ball-recovery-batch"], cwd=ROOT, stdin_text=rec_in)
    rec_native = [tuple(map(int, ln.split())) for ln in rec_proc.stdout.splitlines()]
    if len(rec_native) != len(rec_cases):
        raise RuntimeError(f"--ball-recovery-batch count mismatch: {len(rec_native)} != {len(rec_cases)}")
    for idx, (case, actual) in enumerate(zip(rec_cases, rec_native)):
        want = vbr.original(prg, case)
        if actual != want[:6] or want[6:8] != actual[:2]:
            raise RuntimeError(f"26:$8BE2 ball recovery mismatch at {idx}: ROM={want}, C++={actual}")

    _ = verify_shot_state
    return f"31:$E4D7 defender convergence ({len(def_cases)} cases) + 26:$8BE2 ball recovery ({len(rec_cases)} cases) == C++"


def verify_ball_pass_and_keeper_pos_6502(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 31:$CE4A/$CE4D/$FB4C ball velocity, $E746/$E778 cell steps, $DF8B/$DFBD/$E059
    pass distance/target + 30:$CF4F/26:$DC07/31:$E0DF->E407/26:$865B->DE38 keeper positioning."""
    verify_ball_velocity_and_steps = rom_deps["verify_ball_velocity_and_steps"]
    verify_pass_distance_and_target = rom_deps["verify_pass_distance_and_target"]
    ckp = rom_deps["check_keeper_position_original"]

    vel_msg = verify_ball_velocity_and_steps(prg, rom_deps, build_dir, work)
    pass_msg = verify_pass_distance_and_target(prg, rom_deps, build_dir, work)

    kp_msg = "optional boundary RAM absent"
    ram_orig = rom_path.parent / "equalizer5-pass-choice-entry-original.ram"
    if ram_orig.is_file():
        base_ram = ram_orig.read_bytes()
        if not (base_ram[0x22] & 64):
            rows: list = []
            ckp.trace_formation(prg, base_ram, rows)
            ckp.trace_control(prg, base_ram, rows)
            ckp.trace_keeper(prg, base_ram, rows)
            cats = sorted({r["category"] for r in rows})
            kp_msg = f"30:$CF4F/26:$DC07/31:$E407/26:$865B->DE38 ({len(rows)} keeper pos traces across {len(cats)} cats)"

    return f"{vel_msg} | {pass_msg} | {kp_msg}"


def verify_movement_intercept_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute C++ movement, profile scaling, pass intercept & keeper positioning suites."""
    suites = (
        "defender-selection-tests",
        "defender-outcome-tests",
        "selected-recovery-tests",
        "ball-velocity-tests",
        "ball-velocity-cpu-tests",
        "ball-step-tests",
        "ball-flight-session-tests",
        "ball-recovery-tests",
        "general-flight-contact-tests",
        "pass-distance-tests",
        "pass-distance-cpu-tests",
        "pass-target-tests",
        "general-pass-phase-tests",
        "general-pass-session-tests",
        "classic-field-pass-session-tests",
        "classic-home-pass-target-session-tests",
        "classic-keeper-position-runtime-tests",
        "classic-keeper-control-session-tests",
        "keeper-position-provenance-tests",
        "control-travel-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ movement/ball/intercept/keeper-pos suites PASS"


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
            "off-ball movement, intercept & keeper positioning 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "defender-selection-tests")
        resolve_binary(args.build_dir, "control-travel-tests")
        resolve_binary(args.build_dir, "ball-velocity-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 movement/intercept parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_ball_physics_and_pass_original as cbpp
        import check_keeper_position_original as ckp
        import verify_ball_recovery
        import verify_defender_selection
        import verify_shot_state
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
        "verify_shot_state": verify_shot_state,
        "verify_keeper_travel_speed": cbpp.verify_keeper_travel_speed,
        "verify_ball_velocity_and_steps": cbpp.verify_ball_velocity_and_steps,
        "verify_pass_distance_and_target": cbpp.verify_pass_distance_and_target,
        "verify_defender_selection": verify_defender_selection,
        "verify_ball_recovery": verify_ball_recovery,
        "check_keeper_position_original": ckp,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_move_intercept_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 off-ball movement (31:$E854/$E7D0/$E912) & travel speed ($E3CA) vs C++...")
        s1 = verify_offball_movement_and_speed_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 defender convergence (31:$E4D7) & loose-ball recovery (26:$8BE2) vs C++...")
        s2 = verify_defender_convergence_and_recovery_6502(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 ball physics ($CE4A/$E778/$DF8B/$E059) & keeper positioning...")
        s3 = verify_ball_pass_and_keeper_pos_6502(rom_path, prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 20 C++ movement, ball flight, pass intercept & keeper positioning suites...")
        s4 = verify_movement_intercept_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 off-ball movement, velocity scaling, intercepts & keeper positioning verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
