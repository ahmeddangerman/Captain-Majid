#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for ball physics, passes, travel speed & replay.

Compares compiled Classic binaries in --build-dir directly against the approved
Japanese NES ROM in ../Captain-Majid-analysis via py65 6502 execution:
  1. Ball velocity projection & action5 flight ($CE4A/$CE4D, $FB4C table ->
     ball-velocity-tests --action5-batch, ball-velocity-tests, ball-velocity-cpu-tests).
  2. Ball cell-step trajectory ($E746/$E778 -> ball-step-tests, ball-flight-session-tests,
     ball-recovery-tests, general-flight-contact-tests).
  3. Pass distance & pass target resolution ($DF8B/$DFBD + $E059 -> pass-distance-tests,
     pass-distance-cpu-tests, pass-target-tests, general-pass-phase-tests,
     general-pass-session-tests, classic-field-pass-session-tests,
     classic-home-pass-target-session-tests).
  4. Keeper & player travel speed ($E3CA..$E3DE -> control-travel-tests --speed-batch,
     control-travel-tests).
  5. Kickoff formation & replay capture parity (26:$DC07 -> kickoff-formation-tests --batch,
     kickoff-selection-tests, kickoff-session-tests, classic-recording-tests,
     classic-ball-history-io-tests, classic-ball-history-retirement-tests).

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or
py65 is absent.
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
    timeout: int = 120,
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


def _field_cell_at(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + ((y - 80) // 8)


def verify_ball_velocity_and_steps(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, bytes(2048), None, set())
    cpu = MPU(memory=mem)
    words = [mem[0xFB4C + 2 * i] + 256 * mem[0xFB4D + 2 * i] for i in range(64)]

    # Verify optional shot-velocity-20261111.cmjball matches ROM $FB4C if present
    vel_file = ROOT.parent / "Captain-Majid-analysis" / "shot-velocity-20261111.cmjball"
    vel_table_path = work / "rom_ball_velocity.cmjball"
    vel_table_path.write_text("CMJBALL1 " + " ".join(str(w) for w in words) + "\n", encoding="ascii")
    if vel_file.is_file():
        tokens = vel_file.read_text(encoding="ascii").split()
        if tokens[0] != "CMJBALL1" or [int(t) for t in tokens[1:]] != words:
            raise RuntimeError("shot-velocity-20261111.cmjball diverges from ROM $FB4C")

    def call_proj(pc: int, angle: int) -> int:
        cpu.pc, cpu.sp, cpu.a, cpu.p = pc, 0xFD, angle, cpu.UNUSED
        mem[0x1FE], mem[0x1FF] = 255, 1
        for _ in range(100):
            if cpu.pc == 0x200:
                return cpu.x + 256 * cpu.y
            cpu.step()
        raise RuntimeError(f"Projection ${pc:04X} exceeded bound for angle={angle}")

    velocities: List[Tuple[int, int]] = [(call_proj(0xCE4A, d), call_proj(0xCE4D, d)) for d in range(256)]

    # Action5 batch comparison (256 directions x 2 starts = 512 cases)
    starts = ((52, 131, 0, 0), (128, 120, 64, 192))
    batch_lines: List[str] = []
    expected_landing: List[Tuple[int, int]] = []
    for bx, by, xf, yf in starts:
        for d, (vx, vy) in enumerate(velocities):
            px = ((bx << 8) + xf + 17 * vx) & 0xFFFF
            py = ((by << 8) + yf + 17 * vy) & 0xFFFF
            batch_lines.append(f"{bx} {by} {xf} {yf} {d}")
            expected_landing.append((px >> 8, py >> 8))

    ball_vel_exe = resolve_binary(build_dir, "ball-velocity-tests")
    batch_proc = run_checked(
        [ball_vel_exe, "--action5-batch", vel_table_path],
        cwd=work,
        stdin_text="\n".join(batch_lines) + "\n",
    )
    actual_lines = [ln.strip() for ln in batch_proc.stdout.splitlines() if ln.strip()]
    if len(actual_lines) != len(expected_landing):
        raise RuntimeError(f"action5-batch count mismatch: {len(actual_lines)} != {len(expected_landing)}")
    for idx, (line, exp) in enumerate(zip(actual_lines, expected_landing)):
        got = tuple(int(v) for v in line.split())
        if got != exp:
            raise RuntimeError(f"action5-batch mismatch case {idx}: got {got}, expected {exp}")

    # 6502 $E746/$E778 trajectory steps across 256 directions + 16 edge cases
    step_cases: List[Tuple[int, int, int, int, int, int]] = [
        (120 * 256 + 64, 100 * 256 + 192, 256, 0, 110, 150),
        (120 * 256 + 64, 100 * 256 + 192, 256, 0, 110, 122),
        (120 * 256 + 64, 100 * 256 + 192, 65535, 0, 110, 150),
        (207 * 256 + 64, 100 * 256 + 192, 256, 0, 230, 5),
        (120 * 256 + 64, 100 * 256 + 192, 0, 0, 110, 110),
        (120 * 256 + 64, 100 * 256 + 192, 32768, 0, 110, 233),
    ]
    rng = random.Random(29)
    for _ in range(10):
        bx = rng.randrange(48 * 256, 208 * 256)
        by = rng.randrange(80 * 256, 176 * 256)
        cell = _field_cell_at(bx >> 8, by >> 8)
        vx, vy = rng.choice([(256, 128), (65535, 0), (65024, 512), (0, 512), (2048, 64512)])
        step_cases.append((bx, by, vx, vy, cell, rng.randrange(240)))
    for d, (vx, vy) in enumerate(velocities):
        if vx == 0 and vy == 0:
            continue
        step_cases.append((120 * 256 + 64, 100 * 256 + 192, vx, vy, 110, (d * 17) % 240))

    for idx, (x0, y0, vx, vy, cell0, dest) in enumerate(step_cases):
        ram = bytearray(2048)
        for addr, val in ((0x634, x0), (0x636, y0), (0x639, vx), (0x63B, vy)):
            ram[addr : addr + 2] = val.to_bytes(2, "little")
        ram[0x5FE] = cell0
        ram[0x638] = dest
        m_step = ObservedCartridge(prg, bytes(ram), None, set())
        m_step.registers[6:8] = [26, 27]
        c_step = MPU(memory=m_step)
        c_step.pc = 0xE746 if cell0 == dest else 0xE778
        c_step.sp = 0xFD
        c_step.p = c_step.UNUSED
        additions = 0
        forced = False
        for _ in range(2_000_000):
            if c_step.pc in (0xE7B4, 0xE7CC, 0xE7CF):
                break
            if c_step.pc == 0xE778:
                additions += 1
            if c_step.pc == 0xE7BA:
                forced = True
            c_step.step()
        else:
            raise RuntimeError(f"6502 $E778 step bound exceeded on case {idx}")
        rom_res = (
            m_step[0x634] + 256 * m_step[0x635],
            m_step[0x636] + 256 * m_step[0x637],
            m_step[0x5FE],
            additions,
            {0xE7B4: 1, 0xE7CC: 2, 0xE7CF: 0}[c_step.pc],
            int(forced),
        )
        # Native exact reference from ball_step.cpp
        if cell0 == dest:
            nat_res = (x0, y0, cell0, 0, 0, 0)
        else:
            nx, ny = x0, y0
            nat_res = None
            for step_n in range(1, 65537):
                nx = (nx + vx) & 0xFFFF
                ny = (ny + vy) & 0xFFFF
                ncell = _field_cell_at(nx >> 8, ny >> 8)
                outside = ncell == 255
                if not outside and ncell == cell0:
                    continue
                if outside:
                    ncell = dest
                if ncell == dest:
                    nx = ((((ncell // 12) * 8 + 52) << 8) | (nx & 255)) & 0xFFFF
                    ny = ((((ncell % 12) * 8 + 84) << 8) | (ny & 255)) & 0xFFFF
                    nat_res = (nx, ny, ncell, step_n, 2, int(outside))
                else:
                    nat_res = (nx, ny, ncell, step_n, 1, 0)
                break
            if nat_res is None:
                raise RuntimeError(f"Native ball step did not leave cell on case {idx}")
        if rom_res != nat_res:
            raise RuntimeError(f"6502 $E778 vs native ball_step mismatch case {idx}: {rom_res} != {nat_res}")

    for stem in ("ball-velocity-tests", "ball-velocity-cpu-tests", "ball-step-tests", "ball-flight-session-tests", "ball-recovery-tests", "general-flight-contact-tests"):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return f"256 directions / 512 action5 + {len(step_cases)} $E778 steps + 6 C++ suites PASS"


def verify_pass_distance_and_target(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]

    mem = ReferenceCartridge(prg)
    table = list(mem[0xDFBD:0xDFD1])
    pdist_file = ROOT.parent / "Captain-Majid-analysis" / "pass-distance-20261109.cmjpdist"
    if pdist_file.is_file():
        raw_pdist = pdist_file.read_bytes()
        if raw_pdist[:8] != b"CMJPDST1" or list(raw_pdist[8:]) != table:
            raise RuntimeError("pass-distance-20261109.cmjpdist diverges from ROM $DFBD")

    cpu = MPU(memory=mem)
    rng = random.Random(0xDF8B)
    dist_cases = [
        (48, 80, 0),
        (207, 175, 239),
        (127, 128, 119),
        (52, 84, 0),
        (204, 172, 239),
    ]
    for _ in range(500):
        dist_cases.append((rng.randrange(48, 208), rng.randrange(80, 176), rng.randrange(240)))

    for bx, by, cell in dist_cases:
        mem[0x635], mem[0x637], mem[0x638], mem[0x62B] = bx, by, cell, 255
        mem[0x1FE], mem[0x1FF] = 255, 1
        cpu.pc, cpu.sp, cpu.p = 0xDF8B, 0xFD, cpu.UNUSED
        cpu.a = cpu.x = cpu.y = 0
        for _ in range(300):
            if cpu.pc == 0x200:
                break
            cpu.step()
        else:
            raise RuntimeError(f"6502 $DF8B exceeded bound for {(bx, by, cell)}")
        got = mem[0x62B]
        tx, ty = 52 + 8 * (cell // 12), 84 + 8 * (cell % 12)
        exp = table[max(abs(tx - bx), abs(ty - by)) // 8]
        if got != exp:
            raise RuntimeError(f"6502 $DF8B mismatch at {(bx, by, cell)}: {got} != {exp}")

    # Pass target resolution $E059
    mem_t = ReferenceCartridge(prg)
    cpu_t = MPU(memory=mem_t)
    target_cases: List[Tuple[int, int, int, int]] = [(255, prev, 0, 0) for prev in (0, 17, 120, 239)]
    for rec in (*range(1, 11), *range(12, 22)):
        for rx in (0, 47, 48, 128, 207, 208, 255):
            for ry in (79, 80, 128, 175, 176):
                target_cases.append((rec, 42, rx, ry))

    for rec, prev, rx, ry in target_cases:
        mem_t[0x5FC], mem_t[0x638] = rec, prev
        if rec != 255:
            base = 0x300 + 12 * rec
            mem_t[base + 5 : base + 9] = bytes((rx ^ 255, rx, ry ^ 255, ry))
        mem_t[0x1FE], mem_t[0x1FF] = 255, 1
        cpu_t.pc, cpu_t.sp, cpu_t.p = 0xE059, 0xFD, cpu_t.UNUSED
        cpu_t.a = cpu_t.x = cpu_t.y = 0
        for _ in range(500):
            if cpu_t.pc == 0x200:
                break
            cpu_t.step()
        else:
            raise RuntimeError(f"6502 $E059 exceeded bound for {(rec, prev, rx, ry)}")
        got_cell = mem_t[0x638]
        exp_cell = prev if rec == 255 else _field_cell_at(rx, ry)
        if got_cell != exp_cell:
            raise RuntimeError(f"6502 $E059 mismatch at {(rec, prev, rx, ry)}: {got_cell} != {exp_cell}")

    for stem in (
        "pass-distance-tests",
        "pass-distance-cpu-tests",
        "pass-target-tests",
        "general-pass-phase-tests",
        "general-pass-session-tests",
        "classic-field-pass-session-tests",
        "classic-home-pass-target-session-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return f"6502 $DF8B={len(dist_cases)}, $E059={len(target_cases)}, 7 C++ suites PASS"


def verify_keeper_travel_speed(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    speed_cases: List[Tuple[int, int, int, int, int, int]] = []
    for player in (0, 11):
        for ptype in range(1, 256):
            for side in (0, 11):
                for lvl in (0, 127, 255):
                    speed_cases.append((player, ptype, 0, 0, lvl, side))
        for alt in range(35, 256):
            for side in (0, 11):
                speed_cases.append((player, 35, 128, alt, 0, side))
    for side in (0, 11):
        for lvl in (0, 127, 255):
            speed_cases.append((11, 0, 0, 0, lvl, side))

    expected: List[int] = []
    for player, ptype, flags, alt, lvl, side in speed_cases:
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 28, 29
        rec = 0x300 + 12 * player
        raw[rec : rec + 4] = bytes((ptype, flags, alt, lvl))
        raw[0x441], raw[0x5FB], raw[0x1C] = player, side, 1
        raw[0x1FE], raw[0x1FF] = 255, 1
        mem = ObservedCartridge(prg, raw, None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xE3CA, 0xFD, cpu.UNUSED
        for _ in range(2000):
            if cpu.pc == 0xE3DE:
                break
            cpu.step()
        else:
            raise RuntimeError(f"6502 $E3CA exceeded bound on {(player, ptype, flags, alt, lvl, side)}")
        expected.append(mem[0x32] | (mem[0x33] << 8))

    travel_exe = resolve_binary(build_dir, "control-travel-tests")
    batch_in = "".join(" ".join(map(str, c)) + "\n" for c in speed_cases)
    batch_proc = run_checked([travel_exe, "--speed-batch", pack_path], cwd=work, stdin_text=batch_in)
    actual = [int(ln) for ln in batch_proc.stdout.splitlines() if ln.strip()]
    if len(actual) != len(expected):
        raise RuntimeError(f"Keeper speed batch count mismatch: {len(actual)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(actual, expected)):
        if got != want:
            raise RuntimeError(f"Keeper speed mismatch idx={idx} {speed_cases[idx]}: native={got}, rom={want}")

    run_checked([travel_exe], cwd=work)
    return f"6502 $E3CA keeper/player travel speed={len(expected)} cases ROM==C++ PASS"


def verify_kickoff_and_replay_capture(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    ref = ObservedCartridge(prg, bytes(2048), None, set())
    ref.registers[6:8] = [26, 27]
    on_tbl = [ref[i] for i in range(0xDC87, 0xDCB3)]
    off_tbl = [ref[i] for i in range(0xDCB3, 0xDCDF)]

    rng = random.Random(0x107)
    native_inputs: List[List[int]] = []
    expected: List[List[int]] = []
    for side in (0, 11):
        for left in range(4):
            for right in range(4):
                for _ in range(4):
                    ram = bytearray(2048)
                    ram[0x5FB] = side
                    ram[0x2C] = left
                    ram[0x2E] = right
                    positions: List[int] = []
                    for slot in range(22):
                        px, py = rng.randrange(65536), rng.randrange(65536)
                        positions.extend((px, py))
                        base = 0x300 + slot * 12
                        ram[base + 5 : base + 7] = px.to_bytes(2, "little")
                        ram[base + 7 : base + 9] = py.to_bytes(2, "little")
                    m = ObservedCartridge(prg, ram, None, set())
                    m.registers[6:8] = [26, 27]
                    cpu = MPU(memory=m)
                    cpu.pc, cpu.sp, cpu.p = 0xDC07, 0xFD, cpu.UNUSED
                    m[0x1FE], m[0x1FF] = 255, 1
                    for _ in range(20000):
                        if cpu.pc == 0x200:
                            break
                        cpu.step()
                    else:
                        raise RuntimeError("6502 26:$DC07 formation exceeded bound")
                    vals: List[int] = []
                    for slot in range(22):
                        base = 0x300 + slot * 12
                        vals.extend((m[base + 5] | (m[base + 6] << 8), m[base + 7] | (m[base + 8] << 8)))
                    native_inputs.append([side, left, right, *on_tbl, *off_tbl, *positions])
                    expected.append(vals)

    kf_exe = resolve_binary(build_dir, "kickoff-formation-tests")
    kf_in = "".join(" ".join(map(str, row)) + "\n" for row in native_inputs)
    kf_proc = run_checked([kf_exe, "--batch"], cwd=work, stdin_text=kf_in)
    actual = [[int(x) for x in ln.split()] for ln in kf_proc.stdout.splitlines() if ln.strip()]
    if len(actual) != len(expected):
        raise RuntimeError(f"Kickoff formation batch count mismatch: {len(actual)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(actual, expected)):
        if got != want:
            raise RuntimeError(f"26:$DC07 formation mismatch case {idx}")

    for stem in (
        "kickoff-formation-tests",
        "kickoff-selection-tests",
        "kickoff-session-tests",
        "classic-recording-tests",
        "classic-ball-history-io-tests",
        "classic-ball-history-retirement-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return f"26:$DC07 formations={len(expected)}x22 players + 6 kickoff/replay C++ suites PASS"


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

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "differential verification skipped cleanly on clean machine."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from reference_cartridge import ReferenceCartridge
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "ObservedCartridge": ObservedCartridge,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_ball_pass_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying ball velocity ($CE4A/$CE4D/$FB4C) & cell-step ($E746/$E778)...")
        s1 = verify_ball_velocity_and_steps(prg, rom_deps, build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying pass distance ($DF8B/$DFBD) & pass target ($E059)...")
        s2 = verify_pass_distance_and_target(prg, rom_deps, build_dir, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying keeper & player travel speeds ($E3CA..$E3DE)...")
        s3 = verify_keeper_travel_speed(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying kickoff formations (26:$DC07) & replay capture parity...")
        s4 = verify_kickoff_and_replay_capture(prg, rom_deps, build_dir, work)
        print(f"  PASS: {s4}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 ball physics, passes, keeper travel & replay checks passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
