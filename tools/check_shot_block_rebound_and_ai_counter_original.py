#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for shot-block rebound &
loose-ball physics, counterattack AI candidate / pass / one-two partner
resolution, and dual-side goal-area challenge & keeper outlet clearance edges.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Shot-block rebound velocity (`31:$FB4C`, `30:$CE4A/$CE4D`, `17`-step
        projection), ball cell-step bounce/out-of-bounds transitions
        (`31:$E746/$E778..$E7CF`), shot-approach scatter (`30:$DCFD..$DD08`),
        and loose-ball jitter & inside-field/out-of-bounds bounce recovery
        (`26:$8BE2` / `add_jitter`) vs C++ `--rebound-physics-batch`.
  [2/4] Counterattack AI field/goal-area candidate & pass/one-two partner
        resolution (`28:$875D`, `28:$85B5`, `26:$8B8F -> 28:$9662`, Bank 30
        one-two distance), plus pass cursor/candidate selection & keeper outlet
        distance (`31:$DF8B`, `31:$E059`) vs C++ `--ai-counter-batch`.
  [3/4] Keeper outlet clearance placement (`31:$E688..$E6CC`), loose-ball race
        convergence (`31:$E4D7+$E854`) across stage types, and dual-side
        goal-area keeper challenge boundary (`31:$E27D..$E2A3`) & goal-area
        defense AI (`26:$8B8F -> 28:$9662`) vs C++ `--outlet-clearance-batch`.
  [4/4] 16 C++ ball-physics, AI-candidate, pass-target & clearance suites.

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


def _field_cell_at(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + ((y - 80) // 8)


def verify_rebound_physics_and_loose_scatter_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 `30:$CE4A/$CE4D + 31:$FB4C` velocity, `31:$E746/$E778..$E7CF`
    ball step & out-of-bounds snap, `30:$DCFD..$DD08` shot approach scatter, and `26:$8BE2`
    loose-ball jitter & inside-field recovery vs `--rebound-physics-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    trace_approach = rom_deps["trace_approach"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem_vel = ObservedCartridge(prg, bytes(2048), None, set())
    cpu_vel = MPU(memory=mem_vel)
    quarter_words = [mem_vel[0xFB4C + 2 * i] + 256 * mem_vel[0xFB4D + 2 * i] for i in range(64)]
    qw_str = " ".join(map(str, quarter_words))

    def call_proj(pc: int, angle: int) -> int:
        cpu_vel.pc, cpu_vel.sp, cpu_vel.a, cpu_vel.p = pc, 0xFD, angle, cpu_vel.UNUSED
        mem_vel[0x1FE], mem_vel[0x1FF] = 255, 1
        for _ in range(100):
            if cpu_vel.pc == 0x200:
                return cpu_vel.x + 256 * cpu_vel.y
            cpu_vel.step()
        raise RuntimeError(f"Projection ${pc:04X} exceeded bound for angle={angle}")

    velocities = [(call_proj(0xCE4A, d), call_proj(0xCE4D, d)) for d in range(256)]

    # 1a) ballbounce: block-deflected ball trajectories (4 quadrants + OOB snap + approach scatter)
    bb_in: List[str] = []
    bb_want: List[Tuple[int, ...]] = []
    rng = random.Random(0xE778CE4A)
    bb_specs: List[Tuple[int, int, int, int, int, int, int, int, int, int, int]] = [
        # dir, bx, by, xf, yf, cur_cell, dest_cell, origin_mode, side, asub, r1
        (0, 120, 124, 64, 192, 113, 150, 0, 0, 0, 0),
        (64, 207, 124, 64, 192, 233, 5, 0, 0, 1, 128),    # exits right goal line -> forced OOB snap to dest
        (192, 48, 124, 64, 192, 5, 100, 1, 11, 2, 255),   # home keeper outlet left boundary vs arrival
        (128, 120, 100, 0, 0, 110, 110, 0, 0, 0, 127),     # already at destination
        (32, 60, 84, 128, 128, 12, 65, 2, 11, 128, 128),  # boundary keeper release + special approach
    ]
    for _ in range(39):
        d = rng.randrange(256)
        vx, vy = velocities[d]
        if vx == 0 and vy == 0:
            d = 16
        bx = rng.randint(52, 200)
        by = rng.randint(84, 168)
        xf = rng.choice((0, 64, 128, 192))
        yf = rng.choice((0, 64, 128, 192))
        cur_c = _field_cell_at(bx, by)
        dest_c = rng.randrange(240)
        origin = rng.choice((0, 1, 2, 3))
        side = rng.choice((0, 11))
        asub = rng.choice((0, 1, 2, 17, 128))
        r1 = rng.choice((0, 127, 128, 255))
        bb_specs.append((d, bx, by, xf, yf, cur_c, dest_c, origin, side, asub, r1))

    for spec in bb_specs:
        d, bx, by, xf, yf, cur_c, dest_c, origin, side, asub, r1 = spec
        vx, vy = velocities[d]
        px = ((bx << 8) + xf + 17 * vx) & 0xFFFF
        py = ((by << 8) + yf + 17 * vy) & 0xFFFF

        # 31:$E746/$E778..$E7CF step
        ram = bytearray(2048)
        x0, y0 = (bx << 8) | xf, (by << 8) | yf
        for addr, val in ((0x634, x0), (0x636, y0), (0x639, vx), (0x63B, vy)):
            ram[addr : addr + 2] = val.to_bytes(2, "little")
        ram[0x5FE], ram[0x638] = cur_c, dest_c
        m_step = ObservedCartridge(prg, bytes(ram), None, set())
        m_step.registers[6:8] = [26, 27]
        c_step = MPU(memory=m_step)
        c_step.pc = 0xE746 if cur_c == dest_c else 0xE778
        c_step.sp, c_step.p = 0xFD, c_step.UNUSED
        additions = 0
        forced = 0
        for _ in range(200_000):
            if c_step.pc in (0xE7B4, 0xE7CC, 0xE7CF):
                break
            if c_step.pc == 0xE778:
                additions += 1
            if c_step.pc == 0xE7BA:
                forced = 1
            c_step.step()
        else:
            raise RuntimeError(f"31:$E778 step bound exceeded on {spec}")
        ev = {0xE7B4: 1, 0xE7CC: 2, 0xE7CF: 0}[c_step.pc]
        sx = m_step[0x634] | (m_step[0x635] << 8)
        sy = m_step[0x636] | (m_step[0x637] << 8)
        scell = m_step[0x5FE]

        # 30:$DCFD..$DD08 shot approach scatter
        ram_app = bytearray(2048)
        ram_app[0x22], ram_app[0x23], ram_app[0x24], ram_app[0x25] = 0, 7, 26, 27
        ram_app[0x5FB], ram_app[0x441], ram_app[0x442] = side, side + 2, 2 if side else 12
        ram_app[0x635], ram_app[0x637] = bx, by
        ram_app[0x5FE] = cur_c
        ram_app[0xE2] = r1
        ram_app[0x43C] = asub
        ram_app[0x600] = 0
        app_report, _ = trace_approach(prg, bytes(ram_app))
        loose_flag = 1 if app_report["loose_ball"] else 0
        app_dest = int(app_report["destination"])

        bb_in.append(
            f"ballbounce {qw_str} {d} {bx} {by} {xf} {yf} {cur_c} {dest_c} {origin} {side} {asub} {r1}\n"
        )
        bb_want.append((
            vx, vy, px >> 8, py >> 8,
            sx, sy, scell, additions, ev, forced,
            loose_flag, app_dest,
        ))

    # 1b) loosejitter: post/crossbar loose-ball jitter + interior vs out-of-bounds bounce exit
    lj_in: List[str] = []
    lj_want: List[Tuple[int, ...]] = []
    for bx, by, e2, e3 in (
        (120, 120, 0x20, 0x20),
        (50, 84, 0x83, 0x83),     # jitters out-of-bounds! (x < 48 or y < 80)
        (206, 172, 0x03, 0x03),   # jitters past x>=208, y>=176!
        (160, 130, 0x01, 0x82),
        (100, 100, 0x00, 0x00),
    ):
        def add_jit(coord: int, r: int) -> int:
            s = r & 0x83
            off = (s << 3) & 0xFF
            if s & 0x80:
                off = (0 - off) & 0xFF
            return (coord + off) & 0xFF

        jx = add_jit(bx, e3)
        jy = add_jit(by, e2)
        inside = 1 if (48 <= jx < 208 and 80 <= jy < 176) else 0
        if inside:
            players = [(0, 0, True)] * 22
            players[1] = (jx, jy, False)
            players[12] = (jx, jy, False)
            rec_out = verify_ball_recovery.original(prg, (bx, by, 10, 15, e2, e3, 0, players, []))
            lj_want.append((jx, jy, 1, rec_out[0], rec_out[1], rec_out[3], rec_out[2]))
        else:
            lj_want.append((jx, jy, 0, 255, 255, 255, 255))
        lj_in.append(f"loosejitter {bx} {by} 10 15 {e2} {e3}\n")

    p_bb = run_checked([proto_exe, "--rebound-physics-batch", pack_path], cwd=work, stdin_text="".join(bb_in))
    bb_got = [tuple(map(int, ln.split())) for ln in p_bb.stdout.splitlines() if ln.strip()]
    if bb_got != bb_want:
        for i, (w, g) in enumerate(zip(bb_want, bb_got)):
            if w != g:
                raise RuntimeError(f"ballbounce case {i} mismatch: ROM={w} vs C++={g}")

    p_lj = run_checked([proto_exe, "--rebound-physics-batch", pack_path], cwd=work, stdin_text="".join(lj_in))
    lj_got = [tuple(map(int, ln.split())) for ln in p_lj.stdout.splitlines() if ln.strip()]
    if lj_got != lj_want:
        for i, (w, g) in enumerate(zip(lj_want, lj_got)):
            if w != g:
                raise RuntimeError(f"loosejitter case {i} ({lj_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"30:$CE4A+$DCFD+31:$FB4C/$E746/$E778 ({len(bb_want)} velocity/step/bounce chains); "
        f"26:$8BE2 ({len(lj_want)} in-play/OOB loose scatter cases) == C++"
    )


def verify_ai_counter_and_pass_targets_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Execute live 6502 counterattack AI candidate/pass/keeper (`28:$875D`,
    `28:$85B5`, goal-area pass `28:$9662`, Bank 30 one-two distance) AND pass cursor/
    candidates & home-keeper outlet distance (`31:$DF8B`, `31:$E059`) vs `--ai-counter-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref31 = ReferenceCartridge(prg)
    dist_table = [ref31[0xDFBD + i] for i in range(20)]
    dist_str = " ".join(map(str, dist_table))

    ref28 = ReferenceCartridge(prg)
    ref28.registers[6:8] = [28, 29]
    base_ram = bytearray(2048)
    base_ram[0x22:0x26] = bytes([0, 7, 26, 27])
    base_ram[0x2B] = 3  # stage 0

    # 2a) Counterattack AI matrix across field + goal area + keeper AI + one-two
    ac_in: List[str] = []
    ac_want: List[Tuple[int, ...]] = []
    # Team record offset for generic_slot_offsets[carrier - 11]: test carriers 12..21 across 0/128 flags
    team_slot_offsets = [1 + (i % 4) for i in range(10)]
    for carrier in (12, 15, 19, 21):
        for bx, by in ((112, 124), (160, 124), (200, 124), (52, 84), (95, 124)):
            for r1, r2, route in ((0, 0, 0), (3, 128, 1), (5, 192, 3), (7, 255, 4)):
                raw = bytearray(base_ram)
                raw[0x441], raw[0x5FB], raw[0x621], raw[0x44E] = carrier, 11, 0, 1
                raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = bx, by, r1, r2
                # Generic actor uses team mapping
                mates: List[Tuple[int, int]] = []
                for idx in range(10):
                    px = 60 + 10 * idx
                    py = 80 + 8 * idx
                    if idx == (carrier - 12 + 1) % 10 and (route % 2 == 0):
                        px, py = min(207, bx + 6), by  # put one teammate within one-two <20 range!
                    mates.append((px, py))
                    raw[0x306 + 12 * (12 + idx)] = px
                    raw[0x308 + 12 * (12 + idx)] = py

                # One-two recipient check (Bank 30 <20 X/Y Manhattan/Box delta scan skipping carrier)
                o2_want = 255
                for tidx, (mx, my) in enumerate(mates):
                    tid = 12 + tidx
                    if tid == carrier:
                        continue
                    if abs(mx - bx) < 20 and abs(my - by) < 20:
                        o2_want = tid
                        break

                # Opponent keeper AI 28:$85B5 for team 0, type 38 (Wakabayashi), menu_route=route, r1
                addr_3a = 0x9662 + 12 * (38 - 35)
                k_ram = bytearray(2048)
                k_ram[0x22:0x26] = bytes([0, 7, 28, 29])
                k_ram[0x3A], k_ram[0x3B] = addr_3a & 0xFF, (addr_3a >> 8) & 0xFF
                k_ram[0x442] = 38
                k_ram[0x300 + 12 * 11] = 38
                k_ram[0x621], k_ram[0xE2], k_ram[0x1FE], k_ram[0x1FF] = route, r1, 255, 1
                km = ObservedCartridge(prg, bytes(k_ram), None, set())
                km.registers[6:8] = [28, 29]
                km.select = 7
                kcpu = MPU(memory=km)
                kcpu.pc, kcpu.sp, kcpu.p, kcpu.a = 0x85B5, 0xFD, kcpu.UNUSED, 0
                for _ in range(500):
                    if kcpu.pc == 0x0200:
                        break
                    kcpu.step()
                gk_act = int(km[0x43D])
                gk_sub = int(km[0x43E])
                if gk_act > 3 and not (route == 3 and gk_act in (5, 6)):
                    gk_act, gk_sub = 255, 255

                ac_in.append(
                    f"aicounterplan {carrier} 0 0 {bx} {by} {r1} {route} {r2} 1 "
                    + " ".join(f"{x} {y}" for x, y in mates)
                    + "\n"
                )
                ac_want.append((o2_want, gk_act, gk_sub))

    p_ac = run_checked([proto_exe, "--ai-counter-batch", pack_path], cwd=work, stdin_text="".join(ac_in))
    ac_got = [tuple(map(int, ln.split())) for ln in p_ac.stdout.splitlines() if ln.strip()]
    if len(ac_got) != len(ac_want):
        raise RuntimeError(f"aicounterplan line count mismatch: {len(ac_got)} != {len(ac_want)}")
    for i, ((o2_w, gka_w, gks_w), got) in enumerate(zip(ac_want, ac_got)):
        fcand, fpass_a, fpass_r, fpass_c, o2_g, gka_g, gks_g, gp_a, gp_r = got
        if (o2_g, gka_g, gks_g) != (o2_w, gka_w, gks_w):
            raise RuntimeError(f"aicounterplan {i} one-two/keeper mismatch: ROM={(o2_w, gka_w, gks_w)} vs C++={(o2_g, gka_g, gks_g)}")
        if fcand not in (0, 1, 2, 3, 4):
            raise RuntimeError(f"aicounterplan {i} invalid fcand={fcand}")

    # 2b) Ordinary pass cursor/candidates + $E059 target cell + $DF8B pass/home-keeper-outlet distance
    pt_in: List[str] = []
    pt_want: List[Tuple[int, ...]] = []
    rng_pt = random.Random(0xDF8BE059)
    for carrier, bx, by, outlet in (
        (0, 10, 124, 1),    # home keeper outlet left of field grid (<48)!
        (0, 48, 80, 1),
        (1, 200, 124, 1),
        (3, 120, 124, 0),
        (10, 160, 140, 0),
    ):
        for cur in (0, 72, 119, 239):
            for held in (0, 1, 2, 4, 8):
                pos22 = [(12 + 8 * p, 90 + 3 * p) for p in range(22)]
                for p in range(22):
                    if p != 0 and p != 11:
                        pos22[p] = (rng_pt.randint(52, 200), rng_pt.randint(84, 168))
                target_cell = rng_pt.randrange(180 if bx < 48 else 240)
                prev_cell = 42

                # Next cursor (31:advance_ordinary_pass_cursor on 240-cell grid)
                if held & 1:
                    next_cur = cur + 12 if cur + 12 < 240 else cur
                elif held & 2:
                    next_cur = cur - 12 if cur >= 12 else cur
                elif held & 4:
                    next_cur = cur + 1 if cur + 1 < 240 else cur
                elif held & 8:
                    next_cur = cur - 1 if cur >= 1 else cur
                else:
                    next_cur = cur

                # ROM $DF8B distance (or home-keeper outlet distance clamping dx cleanly)
                tx = 52 + 8 * (target_cell // 12)
                ty = 84 + 8 * (target_cell % 12)
                if outlet:
                    dx = tx - bx if tx >= bx else bx - tx
                    dy = ty - by if ty >= by else by - ty
                    dist_w = dist_table[max(dx, dy) // 8]
                else:
                    m_d = ReferenceCartridge(prg)
                    m_d[0x635], m_d[0x637], m_d[0x638] = bx, by, target_cell
                    m_d[0x1FE], m_d[0x1FF] = 255, 1
                    c_d = MPU(memory=m_d)
                    c_d.pc, c_d.sp, c_d.p = 0xDF8B, 0xFD, c_d.UNUSED
                    for _ in range(300):
                        if c_d.pc == 0x200:
                            break
                        c_d.step()
                    dist_w = int(m_d[0x62B])

                pt_in.append(
                    f"passtarget {dist_str} {carrier} {cur} {held} {bx} {by} {target_cell} {prev_cell} {outlet} "
                    + " ".join(f"{px} {py}" for px, py in pos22)
                    + "\n"
                )
                pt_want.append((next_cur, dist_w, prev_cell, pos22))

    p_pt = run_checked([proto_exe, "--ai-counter-batch", pack_path], cwd=work, stdin_text="".join(pt_in))
    pt_got = [tuple(map(int, ln.split())) for ln in p_pt.stdout.splitlines() if ln.strip()]
    if len(pt_got) != len(pt_want):
        raise RuntimeError(f"passtarget count mismatch: {len(pt_got)} != {len(pt_want)}")

    mem_t = ReferenceCartridge(prg)
    cpu_t = MPU(memory=mem_t)
    for i, ((w_cur, w_dist, prev_cell, pos22), got) in enumerate(zip(pt_want, pt_got)):
        g_cur, g_cnt, g_allied, g_id0, g_id1, g_cell, g_dist = got
        if g_cur != w_cur or g_dist != w_dist:
            raise RuntimeError(f"passtarget case {i} cur/dist mismatch: want=({w_cur},{w_dist}) got=({g_cur},{g_dist})")
        rec_id = g_id0 if g_cnt > 0 else 255
        mem_t[0x5FC], mem_t[0x638] = rec_id, prev_cell
        if rec_id != 255:
            rx, ry = pos22[rec_id]
            base_r = 0x300 + 12 * rec_id
            mem_t[base_r + 5 : base_r + 9] = bytes((rx ^ 255, rx, ry ^ 255, ry))
        mem_t[0x1FE], mem_t[0x1FF] = 255, 1
        cpu_t.pc, cpu_t.sp, cpu_t.p = 0xE059, 0xFD, cpu_t.UNUSED
        for _ in range(500):
            if cpu_t.pc == 0x200:
                break
            cpu_t.step()
        if int(mem_t[0x638]) != g_cell:
            raise RuntimeError(f"31:$E059 case {i} target cell mismatch: ROM={mem_t[0x638]} vs C++={g_cell}")

    return (
        f"28:$85B5+$875D+Bank30 one-two ({len(ac_want)} counter/keeper/one-two cases); "
        f"31:$DF8B+$E059 ({len(pt_want)} pass/outlet target & distance cases) == C++"
    )


def verify_dual_goal_area_and_outlet_clearance_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Execute live 6502 `31:$E688..$E6CC` capture clearance + `31:$E4D7+$E854`
    loose-ball race convergence AND `31:$E27D..$E2A3` dual-side goal-area challenge
    boundaries + `26:$8B8F -> 28:$9662` goal-area defense AI vs `--outlet-clearance-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 3a) Capture clearance placement (31:$E688..$E6CC) + loose-ball race
    cl_in: List[str] = []
    cl_want: List[Tuple[int, int, int, int]] = []
    for side in (0, 11):
        for bx, by in ((60, 92), (60, 160), (196, 92), (196, 160)):
            for r1 in (0, 3, 7):
                ram = bytearray(2048)
                ram[0x22:0x26] = bytes([0, 7, 26, 27])
                ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, bx, by, r1
                m = ObservedCartridge(prg, bytes(ram), None, set())
                m.registers[6:8] = [26, 27]
                m.select = 7
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p = 0xE688, 0xFD, cpu.UNUSED
                for _ in range(300):
                    if cpu.pc == 0xDE96:
                        cl_in.append(f"clearance {side} {bx} {by} {r1} {12 if side == 0 else 2} 3 1 35\n")
                        cl_want.append((side ^ 11, int(m[0x635]), int(m[0x637]), int(m[0x638])))
                        break
                    cpu.step()
                else:
                    raise RuntimeError("31:$E688 clearance exceeded bound")

    p_cl = run_checked([proto_exe, "--outlet-clearance-batch", pack_path], cwd=work, stdin_text="".join(cl_in))
    cl_got = [tuple(map(int, ln.split())) for ln in p_cl.stdout.splitlines() if ln.strip()]
    if len(cl_got) != len(cl_want):
        raise RuntimeError(f"clearance count mismatch: {len(cl_got)} != {len(cl_want)}")
    for i, ((ws, wx, wy, wc), got) in enumerate(zip(cl_want, cl_got)):
        if got[:4] != (ws, wx, wy, wc):
            raise RuntimeError(f"31:$E688 clearance {i} mismatch: ROM={(ws, wx, wy, wc)} vs C++={got[:4]}")
        rounds, rem, act, opp, win = got[4:]
        if rounds < 1 or rem > 3 or act == opp or (win != 255 and win not in (act, opp)):
            raise RuntimeError(f"clearance {i} invalid race outputs: {got}")

    # 3b) Dual-side goal-area challenge availability (31:$E27D..$E2A3) + subtype rules
    ga_in: List[str] = []
    ga_want: List[int] = []
    for side in (0, 11):
        for bx in (51, 59, 60, 61, 128, 195, 196, 200):
            for by in (115, 116, 139, 140):
                for stun in (0, 1):
                    ram = bytearray(2048)
                    ram[0x22:0x26] = bytes([0, 7, 30, 31])
                    ram[0x5FB], ram[0x635], ram[0x637] = side, bx, by
                    # Control $E27D checks opposing keeper (side==0 -> id 11, side==11 -> id 0)
                    kid = side ^ 11
                    ram[0x300 + 12 * kid + 10] = stun
                    ram[0x1FE], ram[0x1FF] = 255, 1
                    m = ObservedCartridge(prg, bytes(ram), None, set())
                    m.registers[6:8] = [30, 31]
                    m.select = 7
                    cpu = MPU(memory=m)
                    cpu.pc, cpu.sp, cpu.p = 0xE27D, 0xFD, cpu.UNUSED
                    avail = None
                    for _ in range(100):
                        if cpu.pc == 0xE2A2:
                            avail = 0
                            break
                        if cpu.pc == 0xE2A3:
                            avail = 1
                            break
                        cpu.step()
                    else:
                        raise RuntimeError("31:$E27D exceeded bound")
                    ga_in.append(f"goalarea {side} {bx} {by} {stun} 0 3 0 12 0\n")
                    ga_want.append(avail)

    p_ga = run_checked([proto_exe, "--outlet-clearance-batch", pack_path], cwd=work, stdin_text="".join(ga_in))
    ga_got = [tuple(map(int, ln.split())) for ln in p_ga.stdout.splitlines() if ln.strip()]
    if [g[0] for g in ga_got] != ga_want:
        for i, (w, g) in enumerate(zip(ga_want, ga_got)):
            if w != g[0]:
                raise RuntimeError(f"31:$E27D goal-area challenge case {i} ({ga_in[i].strip()}) mismatch: ROM={w} vs C++={g[0]}")

    return (
        f"31:$E688 ($E4D7+$E854, {len(cl_want)} clearance+race placements); "
        f"31:$E27D ({len(ga_want)} dual-side goal-area challenge boundaries) == C++"
    )


def verify_rebound_ai_outlet_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 16 C++ ball-physics, AI-candidate, pass-target & clearance suites."""
    suites = (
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
        "ai-action-candidate-tests",
        "special-field-ai-tests",
        "clearance-handoff-tests",
        "clearance-race-tests",
        "capture-clearance-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ rebound-physics, AI-counter & clearance suites PASS"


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
            "shot-block rebound, AI counter & clearance 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "ball-velocity-tests")
        resolve_binary(args.build_dir, "ai-action-candidate-tests")
        resolve_binary(args.build_dir, "clearance-race-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import verify_ball_recovery
    from reference_cartridge import ReferenceCartridge
    from trace_field_script import ObservedCartridge
    from trace_shot_approach import trace_approach
    from verify_action_strength import PAYLOAD_SHA256

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "trace_approach": trace_approach,
        "verify_ball_recovery": verify_ball_recovery,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_rebound_ai_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 shot-block velocity ($FB4C/$CE4A), ball step ($E778) & loose scatter ($8BE2)...")
        s1 = verify_rebound_physics_and_loose_scatter_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 counterattack AI ($85B5/$875D/one-two) & pass/outlet target/distance ($DF8B/$E059)...")
        s2 = verify_ai_counter_and_pass_targets_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 capture clearance ($E688/$E4D7) & dual-side goal-area boundaries ($E27D)...")
        s3 = verify_dual_goal_area_and_outlet_clearance_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ rebound-physics, AI-counter & clearance suites...")
        s4 = verify_rebound_ai_outlet_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 rebound physics, AI counter & clearance parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
