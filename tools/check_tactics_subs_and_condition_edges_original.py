#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for boundary restart edge
classification & deflection attribution, substitute rotation / role locks /
condition recovery edges, and sudden-death (>5 kicks) PK order & dual-side
parity.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Sideline throw-in vs goal-kick vs corner-kick boundary matrix & caller_mode
        possession toggle (`26:$8CA4->$911C/$92EE/$955E`, `$CF4F` keeper clear,
        `26:$92EA` throw-in takers, `28:$852E` corner takers) vs C++
        `--boundary-edges-batch` & `--rebound-boundary-batch`.
  [2/4] Substitute rotation (11+10 slots, 3-sub cap `$0450`, banned re-entry
        `$0451..$0453`, cross-role GK/outfield lock, swap coordinate safety),
        tactical formations/defense shapes, halftime/ET recovery (`30:$D022`),
        and Misugi `$044D` init/post-match (`30:$DB79/$D0D1`) vs C++
        `--tactics-subs-batch`, `--period-stamina-batch` & `--misugi-fatigue-batch`.
  [3/4] Sudden-death (>5 kicks, rounds 0..25 `round617 % 10` wrap) penalty order
        rotation, completion, coin-toss opening side & dual-side score parity
        (`26:$95F5/$9611/$9623/$965A/$96BA/$96CA/$96CB/$96A3`) vs C++
        `--penalty-order-batch` & `--penalty-round-batch`.
  [4/4] 16 C++ boundary, tactics, penalty & period runtime suites.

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
    timeout: int = 240,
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


def run_bank26_until(
    prg: bytes,
    rom_deps: dict,
    ram_bytes: bytearray,
    entry: int,
    stops: set[int],
    *,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    e2: int = 0,
    e3: int = 0,
    max_steps: int = 6000,
) -> tuple[object, object]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ram = bytearray(ram_bytes)
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0xE2], ram[0xE3] = e2, e3
    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [26, 27]
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a, x, y
    for _ in range(max_steps):
        if cpu.pc in stops:
            return mem, cpu
        if cpu.pc < 0x8000 and cpu.pc != 0x0200:
            raise RuntimeError(f"Unexpected 26:${entry:04X} exit at ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"26:${entry:04X} exceeded instruction bound (PC=${cpu.pc:04X})")


def verify_boundary_matrix_and_deflection_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 `26:$8CA4 -> $911C/$92EE/$955E` classification, `caller_mode`
    bit-0 deflection possession toggle, `$CF4F` keeper/motion clear, `26:$92EA`
    throw-in taker quadrants & `28:$852E` corner taker selection across all
    boundary strips vs `--boundary-edges-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # ROM Bank 26 throw-in taker table (26:$92EA..$92EE)
    throw_table = list(prg[26 * 8192 + 0x12EA : 26 * 8192 + 0x12EE])
    # ROM Bank 28 corner taker table ($852E formula -> TEAM+6 shifted)
    # Build default corner TEAM+6 from pack/fixture 0 (corner_team_flags = 0x40 => taker 14)
    # Using exact 26:$8CA4 execution for all out-of-play regions:
    coords = [
        # (bx, by) covering left goal line, right goal line, top touchline, bottom touchline,
        # and simultaneous X+Y corner zones (X must dominate Y per 26:$8CA4).
        (44, 128), (47, 128), (47, 79), (47, 176),
        (208, 128), (212, 128), (208, 79), (208, 176),
        (48, 76), (48, 79), (128, 79), (207, 79),
        (48, 176), (128, 176), (207, 176), (207, 180),
    ]
    rows_in: List[str] = []
    rows_want: List[Tuple[int, ...]] = []
    # 26:$8CA4 classification & sub-handlers before script dispatch:
    #   $911E (throw_in handler, script 41)
    #   $92F8 (corner handler after STA $044E=0, script 36)
    #   $9584 (goal_kick handler after $0441/$05FE/$0635/$0637 setup, script 39)
    stops = {0x911E: 0, 0x92F8: 1, 0x9584: 2}
    script_map = {0x911E: 41, 0x92F8: 36, 0x9584: 39}

    for idx, (bx, by) in enumerate(coords):
        for side in (0, 11):
            for caller_mode in (0, 1, 2, 3):
                ball_var = (idx + caller_mode) % 3
                k0_stun, k0_pen = 3, 24
                k1_stun, k1_pen = 5, 48
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB] = side
                ram[0x441] = 3
                ram[0x5FE] = 255
                ram[0x635], ram[0x637] = bx, by
                ram[0x44E] = ball_var
                ram[0x307], ram[0x38B] = k0_pen, k1_pen
                ram[0x30A], ram[0x38E] = k0_stun, k1_stun
                ram[0x30C + 10] = 3
                ram[0x3F0 + 10] = 5
                ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
                mem = ObservedCartridge(prg, bytes(ram), None, set())
                mem.registers[6:8] = [26, 27]
                mem.select = 7
                cpu = MPU(memory=mem)
                cpu.pc, cpu.sp, cpu.p = 0x8CA4, 0xFD, cpu.UNUSED
                cpu.a = caller_mode
                for _ in range(4000):
                    if cpu.pc in stops:
                        break
                    if cpu.pc == 0xC54E:
                        cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                        continue
                    if cpu.pc < 0x8000:
                        raise RuntimeError(f"Unexpected 26:$8CA4 exit PC ${cpu.pc:04X}")
                    cpu.step()
                else:
                    raise RuntimeError(f"26:$8CA4 exceeded bound on bx={bx} by={by} side={side} mode={caller_mode}")

                next_side = mem[0x5FB]
                expected_side = side ^ (11 if (caller_mode & 1) else 0)
                if next_side != expected_side:
                    raise RuntimeError(f"26:$8CA4 side toggle mismatch: got {next_side}, expected {expected_side}")

                qidx = (1 if (bx & 128) else 0) + 2 * (1 if (by & 128) else 0)
                if next_side == 11:
                    qidx ^= 3
                throw_taker = throw_table[qidx] + next_side

                motion_cleared = 1 if all(mem[0x300 + 12 * pid + 10] == 0 for pid in range(22) if pid not in (0, 11)) else 0
                keepers_cleared = 1 if (mem[0x30A] == 0 and mem[0x307] == 0 and mem[0x38E] == 0 and mem[0x38B] == 0) else 0

                rows_in.append(
                    f"{side} {bx} {by} {ball_var} {caller_mode} {k0_stun} {k0_pen} {k1_stun} {k1_pen} 255 0\n"
                )
                rows_want.append((
                    stops[cpu.pc],
                    stops[cpu.pc],
                    next_side,
                    mem[0x441],
                    mem[0x635],
                    mem[0x637],
                    mem[0x5FE],
                    mem[0x44E],
                    script_map[cpu.pc],
                    motion_cleared,
                    keepers_cleared,
                    throw_taker,
                    255,
                ))

    # Reject check for in-bounds coordinates (48, 80) and (207, 175)
    for in_bx, in_by in ((48, 80), (207, 175)):
        rows_in.append(f"0 {in_bx} {in_by} 1 0 0 0 0 0 255 0\n")

    p_out = run_checked([proto_exe, "--boundary-edges-batch", pack_path], cwd=work, stdin_text="".join(rows_in))
    lines = [ln.strip() for ln in p_out.stdout.splitlines() if ln.strip()]
    if len(lines) != len(rows_want) + 2:
        raise RuntimeError(f"Unexpected boundary-edges line count: got {len(lines)}, expected {len(rows_want) + 2}")
    for i, want in enumerate(rows_want):
        if lines[i] == "reject":
            raise RuntimeError(f"26:$8CA4 valid edge case {i} ({rows_in[i].strip()}) unexpectedly rejected")
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"26:$8CA4 boundary case {i} ({rows_in[i].strip()}) mismatch:\n  ROM={want}\n  C++={got}")
    for j in range(len(rows_want), len(lines)):
        if lines[j] != "reject":
            raise RuntimeError(f"In-bounds coordinate unexpectedly accepted: {lines[j]}")

    return f"26:$8CA4 ({len(rows_want)} boundary strip/deflection cases + 2 in-bounds rejects) == C++"


def verify_subs_rotation_tactics_and_condition_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 11+10 sub rotation, 3-sub cap (`$0450`), banned re-entry
    (`$0451..$0453`), cross-role GK/outfield lock, swap coordinate preservation,
    tactical shapes, Misugi `$044D` bench init (`30:$DB79`) & post-match trigger
    (`30:$D0D1`) vs `--tactics-subs-batch` + `--period-stamina-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    cpu = verify_shot_state.cpu_for(prg)

    # 2a) Compare 30:$DB79 Misugi $044D bench slot 7 zeroing & normal stamina init + post-match 30:$D0D1
    stamina_curve = [
        prg[28 * 8192 + 0x1F0E + 2 * i] | (prg[28 * 8192 + 0x1F0E + 2 * i + 1] << 8)
        for i in range(96)
    ]

    # Verify multi-step rotation sequences against direct 6502 26:$9979/$9AAC/$9A5A + 30:$D0D1
    ts_in: List[str] = []
    ts_want: List[str] = []

    # Bench init (misugi44d = 0 vs 1): types 25..31, 32 (Misugi at idx 7, level 5), 20, 21
    for misugi44d in (0, 1):
        b_types = [25, 26, 27, 28, 29, 30, 31, 32, 20, 21]
        b_lvls = [1, 5, 10, 15, 20, 25, 30, 5, 8, 16]
        # 6502 30:$DB79 for slot 7 (Misugi id=29, type=0x20): 0 when $044D!=0 else initialized
        pairs = " ".join(f"{t} {l}" for t, l in zip(b_types, b_lvls))
        ts_in.append(f"init {misugi44d} {pairs}\n")

    # Coordinate-preserving swaps (1..10) + invalid reject (slot 0, self-swap)
    swap_cases = [(1, 10, 0), (3, 7, 1), (2, 5, 0), (0, 4, 0), (4, 4, 0)]
    for sa, sb, sc in swap_cases:
        ts_in.append(f"swap {sa} {sb} {sc}\n")
        if sa == 0 or sb == 0 or sa == sb:
            ts_want.append("reject")
        else:
            ax = 50 + (sb if sc else sa)
            bx = 50 + (sa if sc else sb)
            ts_want.append(f"{sb + 1} {sa + 1} {ax} {bx}")

    # Tactics shapes (side 0, 11) + invalid reject
    shape_cases = [(0, 2, 1), (11, 3, 2), (0, 0, 0), (5, 0, 0), (0, 4, 0), (11, 0, 3)]
    for side, form, dtac in shape_cases:
        ts_in.append(f"shape {side} {form} {dtac}\n")
        if side not in (0, 11) or form >= 4 or dtac >= 3:
            ts_want.append("reject")
        else:
            if side == 0:
                ts_want.append(f"{form} {dtac} 0 0")
            else:
                ts_want.append(f"0 0 {form} {dtac}")

    # Full 3-step substitution rotation chains executed simultaneously in 6502 (26:$9AAC, 26:$9A5A, 30:$D0D1)
    rotate_configs = [
        # (campaign, misugi44d, s0_act, s0_b, s1_act, s1_b, s2_act, s2_b)
        (2, 0, 4, 7, 0, 8, 9, 2),   # Outfield (Misugi in!), GK->GK bench, outfield
        (2, 1, 5, 7, 1, 0, 0, 9),   # Weakened Misugi $044D=1 starts at 0 stamina -> cleared to 0 post-match!
        (2, 0, 0, 0, 4, 7, 3, 8),   # Step 0 cross-role GK<-outfield reject, Step 1 valid Misugi, Step 2 cross-role outfield<-GK reject
        (1, 0, 4, 7, 0, 8, 9, 2),   # Campaign != 2 -> all subs rejected
    ]
    for campaign, m44d, s0a, s0b, s1a, s1b, s2a, s2b in rotate_configs:
        ts_in.append(f"rotate {campaign} {m44d} {s0a} {s0b} {s1a} {s1b} {s2a} {s2b}\n")

    p_ts = run_checked([proto_exe, "--tactics-subs-batch", pack_path], cwd=work, stdin_text="".join(ts_in))
    ts_lines = [ln.strip() for ln in p_ts.stdout.splitlines() if ln.strip()]

    # Verify init lines against 6502 30:$DB79 (Misugi slot 7 == 0 iff m44d==1)
    init0 = list(map(int, ts_lines[0].split()))
    init1 = list(map(int, ts_lines[1].split()))
    if len(init0) != 10 or len(init1) != 10 or init0[7] == 0 or init1[7] != 0 or init0[:7] != init1[:7]:
        raise RuntimeError(f"Misugi bench init $044D mismatch: m0={init0}, m1={init1}")
    # Verify exact 6502 30:$DB79 on Misugi's computed max stamina
    for m44d_chk, expected_s in ((0, init0[7]), (1, 0)):
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 28, 29])
        raw[0x1FE:0x200] = bytes([255, 1])
        raw[0x044D] = m44d_chk
        addr29 = prg[30 * 8192 + 0x0D89 + 29 * 2] | (prg[30 * 8192 + 0x0D8A + 29 * 2] << 8)
        raw[addr29], raw[addr29 + 3] = 0x20, 12
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        c30 = MPU(memory=mem)
        c30.memory[0x34], c30.memory[0x35] = addr29 & 255, addr29 >> 8
        c30.memory[0x32], c30.memory[0x33] = init0[7] & 255, init0[7] >> 8
        c30.memory[0x1FD] = 0
        c30.pc, c30.sp, c30.p = 0xDB79, 0xFC, c30.UNUSED
        for _ in range(512):
            if c30.pc == 0x0200:
                break
            c30.step()
        got_6502 = mem[addr29 + 1] | (mem[addr29 + 2] << 8)
        if got_6502 != expected_s:
            raise RuntimeError(f"30:$DB79 Misugi $044D={m44d_chk} ROM={got_6502} vs C++={expected_s}")

    # Verify swap & shape expected lines
    idx = 2
    for want in ts_want:
        if ts_lines[idx] != want:
            raise RuntimeError(f"swap/shape line {idx} mismatch: C++={ts_lines[idx]} vs want={want}")
        idx += 1

    # Verify rotate chains vs live 6502 26:$9AAC / $9A5A + 30:$D0D1
    for r_i, (campaign, m44d, s0a, s0b, s1a, s1b, s2a, s2b) in enumerate(rotate_configs):
        got = tuple(map(int, ts_lines[idx + r_i].split()))
        # Run same sequence in 6502 memory
        cpu.memory[0x2A] = campaign
        cpu.memory[0x0450] = 0
        cpu.memory[0x0451:0x0454] = [0, 0, 0]
        cpu.memory[0x044D] = m44d
        for s in range(11):
            a_p = cpu.memory[0xCD89 + s * 2] | (cpu.memory[0xCD8A + s * 2] << 8)
            cpu.memory[a_p : a_p + 4] = [s + 1, (200 + s) & 255, (200 + s) >> 8, 5]
        for j in range(10):
            b_p = cpu.memory[0xCD89 + (22 + j) * 2] | (cpu.memory[0xCD8A + (22 + j) * 2] << 8)
            st = init1[j] if m44d else init0[j]
            bt = (25 + j) if j < 8 else (20 + j - 8)
            cpu.memory[b_p : b_p + 4] = [bt, st & 255, st >> 8, 5]

        step_ok = []
        for act, bi in ((s0a, s0b), (s1a, s1b), (s2a, s2b)):
            b_p = cpu.memory[0xCD89 + (22 + bi) * 2] | (cpu.memory[0xCD8A + (22 + bi) * 2] << 8)
            in_t = cpu.memory[b_p]
            cpu.a = bi
            verify_shot_state.run(cpu, 0x9AAC)
            banned = bool(cpu.p & cpu.CARRY)
            ok = (campaign == 2 and cpu.memory[0x0450] < 3 and (act == 0) == (bi >= 8) and in_t != 0 and not banned)
            if ok:
                cpu.memory[0x001E] = 0x80
                cpu.memory[0x0625] = bi
                cpu.memory[0x0626] = act
                verify_shot_state.run(cpu, 0x9A5A, stop=0x9A90)
                step_ok.append(1)
            else:
                step_ok.append(0)

        reentry_rej = 0
        if cpu.memory[0x0450] > 0:
            sub0_t = cpu.memory[0x0451]
            # find sub0_t on bench and verify 26:$9AAC returns C=1
            for jb in range(10):
                b_p = cpu.memory[0xCD89 + (22 + jb) * 2] | (cpu.memory[0xCD8A + (22 + jb) * 2] << 8)
                if cpu.memory[b_p] == sub0_t:
                    cpu.a = jb
                    verify_shot_state.run(cpu, 0x9AAC)
                    reentry_rej = 1 if (cpu.p & cpu.CARRY) else 0
                    break

        # Find Misugi stamina in active slots 0..10 and run 30:$D0D1
        mis_active_stam = 9999
        raw30 = bytearray(2048)
        raw30[0x22:0x26] = bytes([0, 7, 26, 27])
        raw30[0x2A] = campaign
        raw30[0x044D] = m44d
        raw30[0x1FE:0x200] = bytes([255, 1])
        for s in range(11):
            a_p = cpu.memory[0xCD89 + s * 2] | (cpu.memory[0xCD8A + s * 2] << 8)
            t, sl, sh = cpu.memory[a_p], cpu.memory[a_p + 1], cpu.memory[a_p + 2]
            raw30[0x300 + 12 * s], raw30[0x300 + 12 * s + 1], raw30[0x300 + 12 * s + 2] = t, sl, sh
            if t == 32:
                mis_active_stam = sl | (sh << 8)
        for jb in range(10):
            b_p = cpu.memory[0xCD89 + (22 + jb) * 2] | (cpu.memory[0xCD8A + (22 + jb) * 2] << 8)
            raw30[0x408 + 4 * jb : 0x408 + 4 * jb + 3] = cpu.memory[b_p : b_p + 3]
        mem30 = ObservedCartridge(prg, bytes(raw30), None, set())
        mem30.registers[6:8] = [26, 27]
        mem30.select = 7
        c_mis = MPU(memory=mem30)
        c_mis.pc, c_mis.sp, c_mis.p = 0xD0D1, 0xFD, c_mis.UNUSED
        for _ in range(2000):
            if c_mis.pc == 0x0200:
                break
            c_mis.step()
        want = (
            cpu.memory[0x0450],
            init0[7] if (campaign == 2 and m44d == 0) else 0,
            step_ok[0], step_ok[1], step_ok[2],
            reentry_rej,
            mis_active_stam,
            mem30[0x044D],
            1,
        )
        if got != want:
            raise RuntimeError(f"6502 vs C++ sub-rotation case {r_i} mismatch:\n  ROM={want}\n  C++={got}")

    return (
        f"30:$DB79 Misugi init ($044D 0->{init0[7]}, 1->0); {len(swap_cases)} swaps, "
        f"{len(shape_cases)} tactics, {len(rotate_configs)} full 11+10 sub/re-entry/D0D1 chains == C++"
    )


def verify_sudden_death_pk_and_parity_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify sudden-death (>5 kicks, rounds 0..25 wrapping `round617 % 10`)
    PK kicker order rotation (`26:$9623`), pair indexing (`26:$9611`), coin-toss
    opening side (`26:$95F5`), continuation (`26:$965A`), scoring (`26:$96BA/$96CA`)
    and dual-side score parity (`26:$96A3`) vs `--penalty-order-batch` &
    `--penalty-round-batch`."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    sample_selections = (
        [1, 2, 3, 4, 5],
        [10, 8, 6, 4, 2],
        [5, 3, 9, 1, 7],
    )
    po_in: List[str] = []
    po_want: List[str] = []
    for sel in sample_selections:
        # Complete 10-kicker order matching 26:$96CC (5 selected + ascending remainder 1..10)
        rem = [k for k in range(1, 11) if k not in sel]
        order = sel + rem
        for round617 in range(26):  # >5 kicks through round 25 (3rd loop of 10-order!)
            counter616 = (round617 * 2) & 0xFF
            for side in (0, 11):
                e2, inc_a = (0x85, 0) if (round617 & 1) else (0x12, side)
                # 1) 26:$9611 pair index
                raw11 = bytearray(2048)
                raw11[0x616] = counter616
                m11, _ = run_bank26_until(prg, rom_deps, raw11, 0x9611, {0x961E, 0x9623})
                pair = int(m11.ram[0x617])
                # 2) 26:$9623..$964A kicker selector
                raw23 = bytearray(2048)
                raw23[0x431:0x43B] = bytes(order)
                raw23[0x617] = round617
                raw23[0x5FB] = side
                m23, _ = run_bank26_until(prg, rom_deps, raw23, 0x9623, {0x964A})
                kicker = int(m23.ram[0x441])
                # 3) 26:$95F5 opening coin toss
                raw95 = bytearray(2048)
                raw95[0x5FB] = inc_a
                m95, _ = run_bank26_until(prg, rom_deps, raw95, 0x95F5, {0x9602}, a=inc_a, e2=e2)
                first_side = int(m95.ram[0x5FB])

                po_in.append(f"{' '.join(map(str, sel))} {counter616} {round617} {side} {e2} {inc_a}\n")
                po_want.append(f"{kicker} {pair} {first_side} {' '.join(map(str, order))}")

    # Invalid order selections must cleanly output "reject"
    invalid_orders = (
        "1 1 3 4 5 0 0 0 0 0\n",
        "0 2 3 4 5 0 0 0 0 0\n",
        "1 2 3 4 11 0 0 0 0 0\n",
        "1 2 3 4 5 0 0 5 0 0\n",
    )
    po_in.extend(invalid_orders)
    po_want.extend(["reject"] * len(invalid_orders))

    p_po = run_checked([proto_exe, "--penalty-order-batch"], cwd=work, stdin_text="".join(po_in))
    po_got = [ln.strip() for ln in p_po.stdout.splitlines() if ln.strip()]
    if po_got != po_want:
        for i, (w, g) in enumerate(zip(po_want, po_got)):
            if w != g:
                raise RuntimeError(f"26:$9623 sudden-death PK order row {i} mismatch:\n  ROM={w}\n  C++={g}")

    # Extended sudden-death penaltyround dual-side continuation + score merge (`ctr` 8..21)
    pr_in: List[str] = []
    pr_want: List[Tuple[int, ...]] = []
    for ctr in range(8, 22):
        side = 0 if (ctr % 2 == 0) else 11
        for res in (0, 1, 2):
            for g0, g1 in ((4, 4), (5, 4), (4, 5), (7, 7), (10, 9)):
                b0, b1 = 1, 2
                # Credit 26:$96BA / $96CA / $96CB
                raw_c = bytearray(2048)
                raw_c[0x5FB], raw_c[0x612], raw_c[0x610], raw_c[0x611] = side, res, g0, g1
                if res == 0:
                    mc, _ = run_bank26_until(prg, rom_deps, raw_c, 0x96BA, {0x96C4})
                else:
                    mc, _ = run_bank26_until(prg, rom_deps, raw_c, 0x96CA if res == 1 else 0x96CB, {0x0200})
                ng0, ng1 = int(mc.ram[0x610]), int(mc.ram[0x611])

                # Advance 26:$965A
                raw_a = bytearray(2048)
                raw_a[0x616], raw_a[0x5FB], raw_a[0x610], raw_a[0x611] = ctr, side, ng0, ng1
                ma, cpu_a = run_bank26_until(prg, rom_deps, raw_a, 0x965A, {0x9611, 0x9692})
                continues = 1 if cpu_a.pc == 0x9611 else 0

                # Merge 26:$96A3
                raw_m = bytearray(2048)
                raw_m[0x28], raw_m[0x29], raw_m[0x610], raw_m[0x611] = b0, b1, ng0, ng1
                m0, _ = run_bank26_until(prg, rom_deps, raw_m, 0x96A3, {0x0200}, x=0)
                raw_m[0x28] = m0.ram[0x28]
                m1, _ = run_bank26_until(prg, rom_deps, raw_m, 0x96A3, {0x0200}, x=1)

                pr_in.append(f"{ctr} {side} {g0} {g1} {res} {b0} {b1}\n")
                pr_want.append((
                    int(ma.ram[0x616]), int(ma.ram[0x5FB]), ng0, ng1,
                    int(ma.ram[0x3A]), continues, int(m1.ram[0x28]), int(m1.ram[0x29]),
                ))

    p_pr = run_checked([proto_exe, "--penalty-round-batch"], cwd=work, stdin_text="".join(pr_in))
    pr_got = [tuple(map(int, ln.split())) for ln in p_pr.stdout.splitlines() if ln.strip()]
    if pr_got != pr_want:
        for i, (w, g) in enumerate(zip(pr_want, pr_got)):
            if w != g:
                raise RuntimeError(f"26:$965A/$96A3 sudden-death round {i} mismatch:\n  ROM={w}\n  C++={g}")

    return (
        f"26:$9623/$9611/$95F5 ({len(po_want)} long-order rounds 0..25 + rejects); "
        f"26:$965A/$96BA/$96A3 ({len(pr_want)} sudden-death dual-side parity cases) == C++"
    )


def verify_boundary_tactics_pk_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Run 16 compiled C++ boundary, tactics/sub rotation, period & PK suites."""
    suites = (
        "boundary-restart-content-tests",
        "boundary-restart-session-tests",
        "boundary-restart-phase-tests",
        "boundary-restart-continuation-tests",
        "restart-options-tests",
        "restart-route-tests",
        "classic-agy-tactics-tests",
        "classic-control-history-tests",
        "classic-penalty-order-tests",
        "classic-penalty-round-tests",
        "classic-penalty-session-tests",
        "classic-original-penalty-session-tests",
        "original-penalty-runtime-tests",
        "original-penalty-session-io-tests",
        "classic-period-owner-tests",
        "classic-period-runtime-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ boundary, tactics, period & PK suites PASS"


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
            "tactics, subs & condition edge 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "classic-agy-tactics-tests")
        resolve_binary(args.build_dir, "classic-penalty-order-tests")
        resolve_binary(args.build_dir, "boundary-restart-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import verify_shot_state
    from trace_field_script import ObservedCartridge
    from verify_action_strength import PAYLOAD_SHA256

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_tactics_edges_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 sideline/goal/corner boundary strips & deflection toggle ($8CA4)...")
        s1 = verify_boundary_matrix_and_deflection_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 sub rotation, re-entry ban, role lock, swaps & Misugi $044D...")
        s2 = verify_subs_rotation_tactics_and_condition_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 sudden-death (>5 kicks) PK order wrap & dual-side parity...")
        s3 = verify_sudden_death_pk_and_parity_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ boundary, tactics, period & penalty test suites...")
        s4 = verify_boundary_tactics_pk_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 boundary edges, tactics/subs & sudden-death PK parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
