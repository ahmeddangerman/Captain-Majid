#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 40):
Set-piece restarts — corner, throw-in, goal-kick, free-kick — ball/owner/clock
state parity vs original 6502 traces.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Boundary restarts (`26:$8BE2/$8C6D/$8CA4/$911C/$92EA/$92EE/$955E`,
        `30:$C539`, `30:$CF4F`, `30:$D193`):
        - Throw-in, corner, and goal-kick classification, `caller_mode & 1`
          possession flip, quantized spot coordinates & cells, taker/owner
          normalization, keeper stun/penalty clear, and `10`/`18`/`12` clock ticks
          vs `--et-subs-restart-batch restartclock` and `--oob-replay-batch oobspot`
          (including in-bounds atomic rejections).
  [2/4] Corner / throw-in targets, taker navigation & 34-stage formations:
        - `26:$9201..$9280` throw-in cursor/offset/depth clamping & rejections,
          `26:$92EA` quadrant takers, `26:$9EBB` navigation, `28:$852E/$858A/$8A20`
          corner recipient & collision wrap vs `--restart-placement-batch`
        - `26:$9E0D..$9E56` (`26:$9FF0`, `26:$A0F8..$A101`) 10x22 set-piece
          corner/free-kick/extended-corner restart formations vs `--restart-formation-batch`
  [3/4] Free-kick foul regions, foul wall, field interruption & stoppage clocks:
        - `26:$9381..$9422` (`26:$9FB9`) boundary foul region grid across both sides
          vs `--foul-region-batch`
        - `26:$8AB0..$8B45` foul wall defender (`first & 3`, `3->0` alias), `+2/+3`
          level boosts, weakened attenuation & style bypass vs `--foul-wall-batch`
        - `26:$8E33->$8E6A (+30:$CF4F)` field foul interruption & `26:$93CE/$9459/$94F1
          -> 26:$9110 -> 30:$D193` free-kick/foul-wall/PK stoppage clock (+4/+4/+5)
          vs `--field-interruption-batch` and `--match-clock-batch`
  [4/4] 10 C++ boundary-restart, foul-wall, restart-route & interruption suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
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


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    candidates = [
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build",
    ]
    if os.name == "nt":
        candidates.append(pathlib.Path("F:/Captain Tsubasa/build/task013-msvc-final"))
    for cand in candidates:
        if cand.is_dir():
            return cand
    return candidates[0]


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


def verify_boundary_restarts_possession_and_clock_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 boundary restart classification, caller_mode flip,
    spot quantization, ball/owner normalization, keeper clear & 10/18/12 clock ticks."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    oob_mod = rom_deps["oob_mod"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    m26_tbl = prg[26 * 0x2000 : 27 * 0x2000]
    ti_tbl = [m26_tbl[0x92EA - 0x8000 + i] for i in range(4)]
    stops = {0x911E: 0, 0x92F8: 1, 0x9584: 2}

    # 1a) End-to-end restartclock across throw-in, corner, goal-kick, possession flip, added_time & period_end
    rc_cases = [
        (0, 100, 76, 0, 0, 180, 0, 12, 200, 10, 20),   # top throw-in home: -10 -> 170, +2 ex
        (11, 148, 180, 1, 1, 90, 2, 12, 200, 10, 20),  # bottom throw-in away + flip->home: -10 -> 80, +2 ex
        (0, 164, 180, 2, 2, 10, 0, 12, 200, 10, 20),   # bottom throw-in home: -10 -> 0 -> period_end
        (0, 44, 128, 0, 0, 180, 0, 7, 190, 10, 20),    # goal-kick home: -12 -> 168, +2 ex
        (11, 212, 128, 1, 3, 12, 1, 7, 190, 10, 20),   # goal-kick flip 11->0: -12 -> 0 -> period_end
        (0, 212, 120, 2, 0, 90, 0, 10, 210, 10, 20),   # corner home (ET 90): -18 -> 72, +1 ex
        (11, 44, 120, 0, 0, 18, 2, 10, 210, 10, 20),   # corner away: -18 -> 0 -> period_end
        (0, 212, 120, 1, 0, 0, 5, 10, 210, 10, 20),    # corner added_time_presentation!
    ]
    rc_in: List[str] = []
    rc_want: List[Tuple[int, ...]] = []
    for side, bx, by, bvar, cmode, rem_clk, extra_in, r1, r2, k0_p, k1_p in rc_cases:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x441], ram[0x5FE] = side, 3, 255
        ram[0x635], ram[0x637], ram[0x44E] = bx, by, bvar
        ram[0x307], ram[0x38B], ram[0x30A], ram[0x38E] = k0_p, k1_p, 2, 2
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0x8CA4, 0xFD, cpu.UNUSED, cmode
        for _ in range(4000):
            if cpu.pc in stops:
                break
            if cpu.pc == 0xC54E:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            cpu.step()
        else:
            raise RuntimeError("26:$8CA4 exceeded bound")

        kind = stops[cpu.pc]
        norm_side = int(mem[0x5FB])
        el_step = 10 if kind == 0 else (18 if kind == 1 else 12)
        ex_before = extra_in + (2 if kind in (0, 2) else 1)

        c_ram = bytearray(2048)
        c_ram[0x22:0x26] = bytes([0, 7, 26, 27])
        c_ram[0x5F7:0x5F9] = rem_clk.to_bytes(2, "little")
        c_ram[0x5F9], c_ram[0xE2] = ex_before, r1
        c_ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        cmem = ObservedCartridge(prg, bytes(c_ram), None, set())
        cmem.registers[6:8] = [26, 27]
        cmem.select = 7
        ccpu = MPU(memory=cmem)
        ccpu.pc, ccpu.sp, ccpu.p, ccpu.a = 0xD193, 0xFD, ccpu.UNUSED, el_step
        cont = 0
        for _ in range(5000):
            if ccpu.pc == 0x0200:
                break
            if ccpu.pc in (0xEF7F, 0xCBF1, 0xE233):
                ccpu.pc = (ccpu.stPopWord() + 1) & 0xFFFF
                continue
            if ccpu.pc == 0xCBB0:
                if ccpu.a == 0x43:
                    cont = 1
                ccpu.pc = (ccpu.stPopWord() + 1) & 0xFFFF
                continue
            if ccpu.pc == 0xDA98:
                cont = 2
                break
            ccpu.step()
        out_rem = cmem[0x5F7] | (cmem[0x5F8] << 8)
        out_ex = int(cmem[0x5F9])
        if kind == 0:
            qbx = (bx & 0xF8) + 4
            qby = 180 if (by & 128) else 76
            idx = (1 if (qbx & 128) else 0) + (2 if (qby & 128) else 0)
            if norm_side == 11:
                idx ^= 3
            exp_owner = ti_tbl[idx] + norm_side
        elif kind == 2:
            exp_owner = norm_side
            qbx, qby = (52 if norm_side == 0 else 204), 124
        else:
            exp_owner = None
            qbx, qby = (204 if norm_side == 0 else 52), (172 if (by & 128) else 84)

        rc_in.append(f"restartclock {side} {bx} {by} {bvar} {cmode} {rem_clk} {extra_in} {r1} {r2} {k0_p} {k1_p} 0 0\n")
        rc_want.append((kind, norm_side, exp_owner, qbx, qby, 1, out_rem, out_ex, el_step, cont))

    rc_rejects = [
        "restartclock 0 120 120 0 0 180 0 10 20 0 0 0 0\n",
        "restartclock 5 128 76 0 0 180 0 10 20 0 0 0 0\n",
        "restartclock 0 44 128 0 0 180 0 10 20 0 0 0 2\n",
        "restartclock 0 44 128 0 0 180 0 10 20 0 0 0 3\n",
    ]
    p_rc = run_checked([proto_exe, "--et-subs-restart-batch", pack_path], cwd=work, stdin_text="".join(rc_in) + "".join(rc_rejects))
    rc_all = [ln.strip() for ln in p_rc.stdout.splitlines() if ln.strip()]
    if len(rc_all) != len(rc_want) + len(rc_rejects):
        raise RuntimeError(f"restartclock count mismatch: {len(rc_all)} != {len(rc_want) + len(rc_rejects)}")
    rc_got = [tuple(map(int, ln.split())) for ln in rc_all[:len(rc_want)]]
    for i, (w, g) in enumerate(zip(rc_want, rc_got)):
        # g = (kind, caller_id, norm_side, norm_owner, norm_x, norm_y, kclr, rem, ex, el, cont, phase)
        if g[0] != w[0] or g[2] != w[1] or g[6:11] != w[5:10]:
            raise RuntimeError(f"restartclock {i} mismatch: ROM={w} vs C++={g}")
        if w[0] == 0 and (g[3], g[4], g[5]) != (w[2], w[3], w[4]):
            raise RuntimeError(f"restartclock {i} throw owner/coords mismatch: ROM={w[2:5]} vs C++={g[3:6]}")
        if w[0] == 2 and (g[3], g[5]) != (w[2], w[4]):
            raise RuntimeError(f"restartclock {i} goal-kick owner/y mismatch: ROM={(w[2], w[4])} vs C++={(g[3], g[5])}")
    for j in range(len(rc_rejects)):
        if rc_all[len(rc_want) + j] != "reject":
            raise RuntimeError(f"restartclock reject {j} returned {rc_all[len(rc_want) + j]!r}")

    # 1b) OOB spot quantization + in-bounds rejections via --oob-replay-batch oobspot
    oob_cases = [
        (0, 0, 53, 72, 0, 0, 12, 20),
        (6, 11, 160, 200, 1, 1, 33, 44),
        (14, 11, 47, 128, 1, 1, 45, 55),
        (18, 11, 208, 120, 0, 0, 7, 40),
        (30, 0, 212, 60, 0, 0, 3, 60),
        (33, 11, 240, 190, 1, 1, 6, 70),
    ]
    oob_in: List[str] = []
    oob_want: List[Tuple[int, ...]] = []
    for stage, side, bx, by, cmode, bvar, e2, e3 in oob_cases:
        kind, norm_side, _, _ = oob_mod._trace_26_8ca4(prg, rom_deps, side, bx, by, cmode)
        oob_in.append(f"oobspot {stage} {side} {bx} {by} {cmode} {bvar} {e2} {e3}\n")
        if kind == 0:
            qbx = (bx & 0xF8) + 4
            qby = 180 if (by & 128) else 76
            idx = (1 if (qbx & 128) else 0) + (2 if (qby & 128) else 0)
            if norm_side == 11:
                idx ^= 3
            taker = ti_tbl[idx] + norm_side
            adj_y = (qby + (248 if (qby & 128) else 8)) & 255
            c_ram = bytearray(2048)
            c_ram[0x1FE:0x200] = bytes([255, 1])
            cmem = ObservedCartridge(prg, bytes(c_ram), None, set())
            cmem.registers[6:8] = [26, 27]
            cmem.select = 7
            ccpu = MPU(memory=cmem)
            ccpu.pc, ccpu.sp, ccpu.p, ccpu.x, ccpu.y = 0xC539, 0xFD, ccpu.UNUSED, qbx, adj_y
            for _ in range(200):
                if ccpu.pc == 0x0200:
                    break
                ccpu.step()
            oob_want.append((0, 0, norm_side, bx, by, 100, qbx, qby, taker, int(ccpu.a), 255))
        elif kind == 2:
            g_cell = 5 if norm_side == 0 else 233
            g_x = 52 + 8 * (g_cell // 12)
            g_y = 84 + 8 * (g_cell % 12)
            rec = norm_side + 1 + ((e2 & 15) % 10)
            oob_want.append((2, 2, norm_side, g_x, g_y, g_cell, 52 if norm_side == 0 else 204, 124, norm_side, 0, rec))
        else:
            oob_want.append((1, 1, norm_side, bx, by, 100))

    oob_rej = [
        "oobspot 0 0 48 80 0 0 0 0\n",
        "oobspot 33 11 207 175 0 0 0 0\n",
    ]
    p_oob = run_checked([proto_exe, "--oob-replay-batch", pack_path], cwd=work, stdin_text="".join(oob_in) + "".join(oob_rej))
    oob_lines = [ln.strip() for ln in p_oob.stdout.splitlines() if ln.strip()]
    if len(oob_lines) != len(oob_in) + len(oob_rej):
        raise RuntimeError("oobspot count mismatch")
    for i, w in enumerate(oob_want):
        g = tuple(map(int, oob_lines[i].split()))
        if w[0] == 1:
            if g[:6] != w or not (6 <= g[9] <= 9):
                raise RuntimeError(f"oobspot corner {i} mismatch: {g}")
        elif g != w:
            raise RuntimeError(f"oobspot {i} mismatch: ROM={w} vs C++={g}")
    for j in range(len(oob_rej)):
        if oob_lines[len(oob_in) + j] != "reject":
            raise RuntimeError(f"oobspot reject {j} returned {oob_lines[len(oob_in) + j]!r}")

    return (
        f"26:$8CA4/30:$D193 restartclock ({len(rc_want)} corner/throw/goal-kick cycles); "
        f"26:$8BE2/$911C/30:$C539 oobspot ({len(oob_want)} + {len(oob_rej)} rej) == C++"
    )


def verify_targets_nav_and_restart_formations_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 26:$9201 throw-in clamping, 26:$92EA/$9EBB/28:$858A corner
    navigation/recipients, and 26:$9E0D/$9FF0/$A0F8 10x22 restart formations."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Throw-in clamping & rejections (`26:$9201..$9280`) + corner navigation (`26:$9EBB`, `28:$858A`)
    tm_cases = (
        (72, 0, 0, 0, 1),
        (72, 48, 0, 0, 1),
        (72, 208, 0, 0, 2),
        (83, 0, 0, 1, 8),
        (83, 0, 4, 1, 12),
        (83, 244, 3, 1, 128),
        (72, 1, 0, 0, 1),   # reject
        (73, 0, 0, 0, 1),   # reject
    )
    tm_in: List[str] = []
    tm_want: List[str] = []
    for origin, raw_off, depth, bottom, held in tm_cases:
        tm_in.append(f"throwmove {origin} {raw_off} {depth} {bottom} {held}\n")
        off_s = raw_off if raw_off < 128 else raw_off - 256
        inside = origin + off_s
        if origin >= 240 or origin % 12 != (11 if bottom else 0) or off_s <= -60 or off_s >= 60 or off_s % 12 != 0 or depth > 4 or inside < 0 or inside >= 240:
            tm_want.append("reject")
            continue
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x1C], ram[0x61E], ram[0x626], ram[0x627] = held, origin, raw_off, depth
        ram[0x637] = 0x80 if bottom else 0x00
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x9201, 0xFD, cpu.UNUSED
        scan = 0
        for _ in range(200):
            if cpu.pc == 0x927D:
                scan = 1
                break
            if cpu.pc == 0x9280:
                scan = 0
                break
            cpu.step()
        out_off, out_dep = int(mem[0x0626]), int(mem[0x0627])
        s_off = out_off if out_off < 128 else out_off - 256
        out_cell = (origin + s_off + (-out_dep if bottom else out_dep)) & 0xFF
        tm_want.append(f"{out_cell} {out_off} {out_dep} {scan}")

    p_tm = run_checked([proto_exe, "--restart-placement-batch", pack_path], cwd=work, stdin_text="".join(tm_in))
    tm_got = [ln.strip() for ln in p_tm.stdout.splitlines() if ln.strip()]
    if tm_got != tm_want:
        raise RuntimeError(f"throwmove mismatch: ROM={tm_want} vs C++={tm_got}")

    ref26 = ReferenceCartridge(prg)
    ref26.registers[6:8] = [26, 27]
    throw_takers = [ref26[0x92EA + i] for i in range(4)]
    throw_nav = [[ref26[0x9EBB + 4 * p + d] for d in range(4)] for p in range(10)]
    cp_in: List[str] = []
    cp_meta: List[Tuple[int, int, int, int, int]] = []
    rng_cp = random.Random(0x9EBB858A)
    for side, bx, by in ((0, 60, 60), (0, 190, 200), (11, 60, 200), (11, 190, 60)):
        for form in (6, 7):
            for custom_byte in (8, 40, 60, 63):
                cur_taker = rng_cp.randint(1, 10)
                pressed = rng_cp.choice((0, 1, 2, 4, 8))
                r1, r2 = rng_cp.randrange(256), rng_cp.randrange(256)
                t_idx = (1 if (bx & 128) else 0) + (2 if (by & 128) else 0)
                if side == 11:
                    t_idx ^= 3
                want_throw = throw_takers[t_idx] + side
                dirs = pressed & 15
                if dirs == 0:
                    want_nav = cur_taker
                else:
                    d_idx = 0
                    while d_idx < 3 and not (dirs & (1 << d_idx)):
                        d_idx += 1
                    want_nav = throw_nav[cur_taker - 1][d_idx]
                cp_in.append(f"cornerpick {side} {bx} {by} {form} {cur_taker} {pressed} {r1} {r2} {custom_byte}\n")
                cp_meta.append((want_throw, want_nav, custom_byte, r1, r2))

    p_cp = run_checked([proto_exe, "--restart-placement-batch", pack_path], cwd=work, stdin_text="".join(cp_in))
    cp_got = [tuple(map(int, ln.split())) for ln in p_cp.stdout.splitlines() if ln.strip()]
    for i, ((w_throw, w_nav, cbyte, r1, r2), got) in enumerate(zip(cp_meta, cp_got)):
        g_throw, g_nav, _g_form, g_taker, _g_cand, g_pack_recip, g_custom_recip = got
        if (g_throw, g_nav) != (w_throw, w_nav):
            raise RuntimeError(f"cornerpick {i} throw/nav mismatch: want={(w_throw, w_nav)} got={(g_throw, g_nav)}")
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 28, 29])
        ram[0xE2], ram[0xE3], ram[0x441] = r1, r2, g_taker
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [28, 29]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0x858A, 0xFD, cpu.UNUSED | cpu.CARRY, cbyte
        for _ in range(120):
            if cpu.pc == 0x85A7:
                break
            cpu.step()
        if int(cpu.a) != g_custom_recip or g_pack_recip == g_taker:
            raise RuntimeError(f"28:$858A cornerpick {i} recipient mismatch: ROM={int(cpu.a)} vs C++={got}")

    # 2b) Set-piece restart formations 0..9 (26:$9E0D..$9E56, corner & free-kick formations)
    cells_10x22: List[int] = []
    for sel in range(10):
        ptr = int(ref26[0x9FF0 + 2 * sel]) | (int(ref26[0x9FF1 + 2 * sel]) << 8)
        cells_10x22.extend(int(ref26[ptr + s]) for s in range(22))
    takers_10 = [int(ref26[0xA0F8 + sel]) for sel in range(10)]

    rng_f = random.Random(0x9E0D40)
    rf_in: List[Tuple[int, ...]] = []
    rf_want: List[Tuple[int, ...]] = []
    for sel in range(10):
        for side, taker in ((0, 1 + (sel % 10)), (11, 12 + (sel % 10))):
            ram = bytearray(2048)
            ram[0x22:0x26] = bytes([0, 7, 26, 27])
            ram[0x5FB], ram[0x441] = side, taker
            positions: List[int] = []
            for slot in range(22):
                px, py = rng_f.randrange(65536), rng_f.randrange(65536)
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
            vals: List[int] = []
            for slot in range(22):
                base = 0x300 + slot * 12
                vals.extend((m[base + 5] | (m[base + 6] << 8), m[base + 7] | (m[base + 8] << 8)))
            rf_in.append((side, taker, sel, *cells_10x22, *takers_10, *positions))
            rf_want.append(tuple(vals))

    verify_shot_state.compare(proto_exe, "--restart-formation-batch", rf_in, rf_want)

    return (
        f"26:$9201/$92EA/$9EBB/28:$858A ({len(tm_want)} throwmove + {len(cp_meta)} cornerpick); "
        f"26:$9E0D 10x22 corner/free-kick formations ({len(rf_in)} cases) == C++"
    )


def verify_free_kick_regions_foul_wall_and_stoppage_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 26:$9381 free-kick regions, 26:$8AB0 foul wall attenuation,
    26:$8E33->$CF4F field interruption & 26:$93CE/$9459/$94F1 -> $9110 -> 30:$D193 stoppage."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 3a) Boundary foul region classification (26:$9381..$9422)
    fr_in: List[str] = []
    fr_want: List[int] = []
    for side in (0, 11):
        for bx in (48, 120, 160, 176, 192, 204):
            for by in (84, 108, 124, 148, 168):
                ram = bytearray(2048)
                ram[0x22:0x26] = bytes([0, 7, 26, 27])
                ram[0x5FB], ram[0x635], ram[0x637] = side, bx, by
                mem = ObservedCartridge(prg, bytes(ram), None, set())
                mem.registers[6:8] = [26, 27]
                mem.select = 7
                cpu = MPU(memory=mem)
                cpu.pc, cpu.sp, cpu.p = 0x9381, 0xFD, cpu.UNUSED
                region = 255
                for _ in range(1000):
                    if cpu.pc == 0x9395:
                        region = 255
                        break
                    if cpu.pc == 0x9424:
                        region = int(mem[0x612])
                        break
                    cpu.step()
                fr_in.append(f"{side} {bx} {by}\n")
                fr_want.append(region)

    p_fr = run_checked([proto_exe, "--foul-region-batch", pack_path], cwd=work, stdin_text="".join(fr_in))
    fr_got = [int(ln.strip()) for ln in p_fr.stdout.splitlines() if ln.strip()]
    if fr_got != fr_want:
        raise RuntimeError(f"foulregion mismatch: ROM={fr_want} vs C++={fr_got}")

    # 3b) Foul wall defender selection & attenuation (`26:$8AB0..$8B45` via `--foul-wall-batch`)
    fw_specs = [
        (0, 9, 9, 400, 10, 5, 200, 8, 0, 180, 0),
        (0, 9, 9, 400, 10, 5, 200, 8, 3, 180, 0),    # r1&3==3 -> slot 0 alias
        (11, 15, 2, 300, 10, 6, 250, 8, 1, 180, 0),
        (11, 15, 2, 300, 10, 6, 250, 8, 3, 180, 0),
        (0, 4, 2, 20, 254, 5, 200, 253, 5, 240, 0),   # uint8 level wrap + weakened
        (0, 10, 1, 400, 12, 5, 200, 10, 249, 250, 1),# style=1 bypass
    ]
    fw_in: List[str] = []
    fw_want: List[Tuple[int, ...]] = []
    for side, aid, atype, astam, alv, wtype, wstam, wlv, r1, r2, style in fw_specs:
        slot = 0 if (r1 & 3) == 3 else (r1 & 3)
        wall_id = (side ^ 11) + 3 + slot
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x441], ram[0x612] = side, aid, style
        ram[0xE2], ram[0xE3] = r1, r2
        ba, bw = 0x300 + 12 * aid, 0x300 + 12 * wall_id
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 255, astam >> 8, alv
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 255, wstam >> 8, wlv
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8AB0, 0xFD, cpu.UNUSED
        atk_pw = def_base = None
        for _ in range(10_000):
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x8148:
                atk_pw = int(mem[0x61C]) | (int(mem[0x61D]) << 8)
                def_base = int(mem[0x32]) | (int(mem[0x33]) << 8)
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x8B1D:
                break
            cpu.step()
        atk_stam_after = int(mem[ba + 1]) | (int(mem[ba + 2]) << 8)
        res_code = 0 if style != 0 else int(mem[0x612])
        cmp_score = int(mem[0x614]) if res_code == 0 else 0  # compare via --foul-wall-batch fields
        fw_in.append(f"{side} {aid} {atype} {astam} {alv} {wtype} {wstam} {wlv} {r1} {r2} {style}\n")
        fw_want.append((wall_id, atk_stam_after, atk_pw, def_base, res_code))

    p_fw = run_checked([proto_exe, "--foul-wall-batch", pack_path], cwd=work, stdin_text="".join(fw_in))
    fw_got = [tuple(map(int, ln.split())) for ln in p_fw.stdout.splitlines() if ln.strip()]
    for i, (w, g) in enumerate(zip(fw_want, fw_got)):
        # g = (wall_id, atk_stam, atk_pw, atk_sub, def_pw, strength, score, result_code, special)
        if (g[0], g[1], g[2], g[4], g[7]) != w:
            raise RuntimeError(f"foulwall {i} mismatch: ROM={w} vs C++={g}")

    # 3c) Free-kick (`$93CE`), foul-wall (`$9459`), and PK (`$94F1`) stoppage -> `26:$9110` -> `30:$D193`
    m_st = ObservedCartridge(prg, bytes(2048), None, set())
    m_st.registers[6:8] = [26, 27]
    m_st.select = 7
    m_st[0x22:0x26] = bytes([0, 7, 26, 27])
    cpu_st = MPU(memory=m_st)
    clk_in: List[str] = []
    clk_want: List[Tuple[int, ...]] = []
    for pc_call, init_rem, init_ex, r1 in ((0x93CE, 100, 3, 20), (0x9459, 45, 0, 20), (0x94F1, 180, 10, 20)):
        m_st[0x5F9], m_st[0x5FF] = init_ex, 0
        cpu_st.pc, cpu_st.sp, cpu_st.p = pc_call, 0xFD, cpu_st.UNUSED
        for _ in range(40):
            if cpu_st.pc == 0xC603:
                ex_after = int(m_st[0x5F9])
                el_after = int(cpu_st.a)
                break
            cpu_st.step()
        else:
            raise RuntimeError(f"26:${pc_call:04X}->$9110 bound")
        c_ram = bytearray(2048)
        c_ram[0x22:0x26] = bytes([0, 7, 26, 27])
        c_ram[0x5F7:0x5F9] = init_rem.to_bytes(2, "little")
        c_ram[0x5F9], c_ram[0xE2] = ex_after, r1
        c_ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        cm = ObservedCartridge(prg, bytes(c_ram), None, set())
        cm.registers[6:8] = [26, 27]
        cm.select = 7
        ccpu = MPU(memory=cm)
        ccpu.pc, ccpu.sp, ccpu.p, ccpu.a = 0xD193, 0xFD, ccpu.UNUSED, el_after
        cont = 0
        for _ in range(5000):
            if ccpu.pc == 0x0200:
                break
            if ccpu.pc in (0xEF7F, 0xCBF1, 0xE233):
                ccpu.pc = (ccpu.stPopWord() + 1) & 0xFFFF
                continue
            if ccpu.pc == 0xCBB0:
                if ccpu.a == 0x43:
                    cont = 1
                ccpu.pc = (ccpu.stPopWord() + 1) & 0xFFFF
                continue
            if ccpu.pc == 0xDA98:
                cont = 2
                break
            ccpu.step()
        clk_in.append(f"{init_rem} {ex_after} 0 0 0 {el_after} {r1}\n")
        clk_want.append((cm[0x5F7] | (cm[0x5F8] << 8), int(cm[0x5F9]), cont))

    p_clk = run_checked([proto_exe, "--match-clock-batch"], cwd=work, stdin_text="".join(clk_in))
    clk_got = [tuple(map(int, ln.split())) for ln in p_clk.stdout.splitlines() if ln.strip()]
    for i, (w, g) in enumerate(zip(clk_want, clk_got)):
        if (g[0], g[1], g[5]) != w:
            raise RuntimeError(f"stoppage clock {i} mismatch: ROM={w} vs C++={g}")

    # 3d) Field foul interruption & $CF4F reset (`26:$8E33->$8E6A`)
    fi_in: List[str] = []
    fi_want: List[Tuple[int, ...]] = []
    for res_code, sel_def, def_id, def_act, side, bx, by, r1 in (
        (0, 1, 12, 2, 0, 0xA0, 0x70, 15),
        (0, 1, 12, 2, 0, 0xB5, 0x78, 16),
        (0, 0, 11, 0, 0, 0xB5, 0x78, 16),
        (0, 1, 1, 2, 11, 0x4B, 0x80, 15),
        (1, 1, 12, 2, 0, 0xA0, 0x70, 15),
    ):
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x612], ram[0x600], ram[0x442], ram[0x43D] = res_code, sel_def, def_id, def_act
        ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, bx, by, r1
        init_status = [(i * 3 + 1) & 7 for i in range(22)]
        init_kpen = [25, 79]
        ram[0x307], ram[0x38B] = init_kpen
        for pid in range(22):
            ram[0x300 + 12 * pid + 10] = init_status[pid]
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8E33, 0xFD, cpu.UNUSED
        triggered = 0
        for _ in range(2000):
            if cpu.pc == 0x8E6A:
                triggered = 1
            if cpu.pc == 0x8E6D:
                final_code = int(mem[0x612])
                has_restart = 1 if final_code == 4 else 0
                goal_area = (0x60 <= by < 0xA0) and (bx < 0x50 or bx >= 0xB0)
                area_side = 0 if bx < 0x50 else 11
                restart_route = (1 if (goal_area and area_side != side) else 0) if has_restart else 255
                restart_sit = 0 if has_restart else 255
                out_stat = [int(mem[0x300 + 12 * pid + 10]) for pid in range(22)]
                fi_in.append(" ".join(map(str, (res_code, sel_def, def_id, def_act, side, bx, by, r1, *init_status, *init_kpen))) + "\n")
                fi_want.append((final_code, triggered, has_restart, restart_route, restart_sit, *out_stat, int(mem[0x307]), int(mem[0x38B])))
                break
            cpu.step()

    p_fi = run_checked([proto_exe, "--field-interruption-batch"], cwd=work, stdin_text="".join(fi_in))
    fi_got = [tuple(map(int, ln.split())) for ln in p_fi.stdout.splitlines() if ln.strip()]
    if fi_got != fi_want:
        raise RuntimeError(f"fieldinterruption mismatch: ROM={fi_want} vs C++={fi_got}")

    return (
        f"26:$9381 foulregion ({len(fr_want)}); 26:$8AB0 foulwall ({len(fw_want)}); "
        f"26:$9110/$93CE/$9459/$94F1 stoppage ({len(clk_want)}); 26:$8E33 interruption ({len(fi_want)}) == C++"
    )


def verify_set_piece_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Run 10 compiled C++ boundary-restart, foul-wall & interruption suites."""
    suites = (
        "boundary-restart-content-tests",
        "boundary-restart-session-tests",
        "boundary-restart-phase-tests",
        "boundary-restart-continuation-tests",
        "boundary-restart-legacy-tests",
        "boundary-foul-wall-content-tests",
        "foul-wall-session-tests",
        "restart-options-tests",
        "restart-route-tests",
        "field-interruption-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ set-piece restart, foul-wall & interruption suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    args = parser.parse_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested; set-piece restarts & possession 6502 parity skipped cleanly.")
        return 0

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()
    build_dir = args.build_dir if args.build_dir is not None else resolve_default_build_dir(ROOT)
    if not build_dir.is_absolute():
        build_dir = (ROOT / build_dir).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); set-piece restarts skipped cleanly.")
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        resolve_binary(build_dir, "captain-prototype")
        resolve_binary(build_dir, "boundary-restart-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    import check_throwin_corner_goalkick_and_replay_parity_original as oob_mod
    import verify_shot_state

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "oob_mod": oob_mod,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_set_piece_restarts_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 boundary restarts, possession flips & clock ticks (corner/throw-in/goal-kick)...")
        s1 = verify_boundary_restarts_possession_and_clock_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 throw-in clamps, corner takers/recipients & 10x22 restart formations...")
        s2 = verify_targets_nav_and_restart_formations_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 free-kick regions, foul wall attenuation, interruption & stoppage clocks...")
        s3 = verify_free_kick_regions_foul_wall_and_stoppage_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 10 C++ set-piece restart, foul-wall & interruption suites...")
        s4 = verify_set_piece_cpp_matrix(build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 set-piece restarts & possession parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
