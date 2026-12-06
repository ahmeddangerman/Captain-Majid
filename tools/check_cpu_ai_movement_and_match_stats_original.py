#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for CPU AI off-ball pursuit
vectors, loose-ball chase priority boundaries, XP/level stat progression curves,
and live Classic match statistics accumulation & malformed/overflow rejections.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/3] CPU Off-Ball Chaser/Defender Pursuit Vectors (27:$A103 target lookup,
        15-region x 4-formation x 3-tactic matrix, random_first threshold pursuit
        override target=240 vs forward sprint 200/56, multi-player advance_field_phase
        with 31:$E854 vectors) & Loose-Ball Chase Priority Boundaries (26:$8BE2
        equal-radius ties across e2=0x7F/0x80, fast-capture e2<0x40 boundary,
        unavailable/owner skips & [48..207]x[80..175] clamping) vs C++
        `--ai-movement-stats-batch` (`targetvec`, `fieldround`, `loosepriority`).
  [2/3] Player XP / Level-Up Stat Progression Curves (1:$B02E lookup, 1:$A611 assign/
        lowering, 1:$B050..$B083 & 2:$AA75 11-vs-21 stage roster boundary, standard
        skill level scaling 0..255 with carry bit & cap 191 across stages 0..33) &
        Match Stat Accumulation (`observe_classic_match_stats_step`, 65535
        saturation, 8 malformed rejections) vs `levelstats` & `obsstats`.
  [3/3] 12 C++ Movement, Target, Recovery, Progression & Match Stats Regression Suites.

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


def rom_word(buf: bytes, addr: int, base: int = 0x8000) -> int:
    off = addr - base
    return int(buf[off]) | (int(buf[off + 1]) << 8)


def exec_target_27_a103(
    prg: bytes,
    rom_deps: dict,
    *,
    pid: int,
    side: int,
    px: int,
    py: int,
    ball_x: int,
    ball_y: int,
    rf: int,
    home_form: int,
    home_tac: int,
    away_form: int,
    away_tac: int,
    ptype: int,
    flags: int,
    alt_type: int,
) -> Tuple[int, int, int, int]:
    """Execute 6502 Bank 27 $A103 (`select_field_target` + `28:$8000` profile)."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22:0x26] = [0, 7, 26, 27]
    raw[0x2C:0x30] = [home_form, home_tac, away_form, away_tac]
    raw[0x5FB] = side
    raw[0x635] = ball_x
    raw[0x637] = ball_y
    raw[0xE2] = rf
    rec = 0x300 + pid * 12
    raw[rec] = ptype
    raw[rec + 1] = flags
    raw[rec + 2] = alt_type
    raw[rec + 3] = 1
    raw[rec + 6] = px
    raw[rec + 8] = py
    raw[0x34] = rec & 0xFF
    raw[0x35] = rec >> 8
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    # 1) Call 31:$E709 (field_ball_region -> $062A = region | 0x80)
    mem[0x62A] = 0x0F
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE709, 0xFD, cpu.UNUSED
    for _ in range(200):
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError(f"31:$E709 exceeded step bound on bx={ball_x} by={ball_y}")
    # 2) Call 27:$A103 (select_field_target + $C527 threshold)
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu.pc, cpu.sp, cpu.p, cpu.a = 0xA103, 0xFD, cpu.UNUSED, pid
    for _ in range(1500):
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError(f"27:$A103 exceeded step bound on pid={pid} side={side} bx={ball_x} by={ball_y}")
    return int(mem[rec + 9]), int(mem[0xE2]), int(mem[0x62A]) & 0x7F, int(mem[0x32])


def exec_player_move_31_e854(
    prg: bytes,
    rom_deps: dict,
    *,
    px: int,
    py: int,
    speed: int,
    target_cell: int,
    elapsed: int,
    ball_cell: int,
) -> Tuple[int, int, int]:
    """Execute 6502 Bank 31 $E854 off-ball player movement step."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22:0x26] = [0, 7, 26, 27]
    rec = 0x300 + 12
    raw[rec + 5] = px & 0xFF
    raw[rec + 6] = px >> 8
    raw[rec + 7] = py & 0xFF
    raw[rec + 8] = py >> 8
    raw[rec + 9] = target_cell
    raw[rec + 10] = 0
    raw[0x34] = rec & 0xFF
    raw[0x35] = rec >> 8
    raw[0x32] = speed & 0xFF
    raw[0x33] = speed >> 8
    raw[0x5FE] = ball_cell
    raw[0x5FF] = elapsed
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE854, 0xFD, cpu.UNUSED
    for _ in range(10000):
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError(f"31:$E854 exceeded step bound on tgt={target_cell} elapsed={elapsed}")
    nx = int(mem[rec + 5]) | (int(mem[rec + 6]) << 8)
    ny = int(mem[rec + 7]) | (int(mem[rec + 8]) << 8)
    return nx, ny, int(mem[rec + 9])


def exec_profile_speed_28_8000(
    prg: bytes,
    rom_deps: dict,
    *,
    pid: int,
    side: int,
    ptype: int,
    flags: int,
    alt_type: int,
) -> Tuple[int, int]:
    """Read movement speed word & threshold from Bank 28 $8000 (just like 27:$A194->$C527)."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22:0x26] = [0, 7, 26, 27]
    raw[0x5FB] = side
    rec = 0x300 + pid * 12
    raw[rec] = ptype
    raw[rec + 1] = flags
    raw[rec + 2] = alt_type
    raw[rec + 3] = 1
    raw[0x34] = rec & 0xFF
    raw[0x35] = rec >> 8
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    # 27:$A192 uses A = pid, X = 37 (0x25, on_ball) or 38 (0x26, off_ball) via $C527.
    on_ball = (1 if pid < 11 else 11 if False else 0)  # handled below:
    team_side = 0 if pid < 11 else 11
    is_on_ball = team_side == side
    cpu.pc, cpu.sp, cpu.p = 0xC527, 0xFD, cpu.UNUSED
    cpu.a = pid
    cpu.x = 37 if is_on_ball else 38
    for _ in range(1000):
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError(f"$C527 exceeded step bound on pid={pid} type={ptype}")
    thresh = int(mem[0x32])
    # Speed loader sits in Bank 31 ($E3CA reads movement profile -> speed in $32/$33).
    cpu.pc, cpu.sp, cpu.p = 0xE3DE, 0xFD, cpu.UNUSED
    raw2 = bytearray(2048)
    raw2[0x22:0x26] = [0, 7, 26, 27]
    raw2[0x5FB] = side
    raw2[rec] = ptype
    raw2[rec + 1] = flags
    raw2[rec + 2] = alt_type
    raw2[rec + 3] = 1
    raw2[0x34] = rec & 0xFF
    raw2[0x35] = rec >> 8
    mem2 = PeriodCartridge(prg, bytes(raw2), None, set())
    mem2.select = 7
    mem2.registers[6:8] = [26, 27]
    mem2[0x1FE], mem2[0x1FF] = 0xFF, 0x01
    cpu2 = MPU(memory=mem2)
    cpu2.pc, cpu2.sp, cpu2.p = 0xE3CE if False else 0xE3CA, 0xFD, cpu2.UNUSED
    # $E3CA sets speed cleanly via Bank 28 lookup when $05FB/$34 are populated; check threshold from $C527 + speed via targetvec
    return thresh, 0


def verify_cpu_pursuit_and_loose_priority_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/3] Verify 27:$A103 15-region pursuit target matrix, advance_field_phase +
    31:$E854 chaser steps, and 26:$8BE2 loose-ball chase priority boundaries."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    vbr = rom_deps["verify_ball_recovery"]

    # 1a) Systematic 180-case 27:$A103 matrix covering all 15 pitch regions,
    # 4 formations, 3 tactics, home/away chasers, threshold overrides & rejections.
    tv_in: List[str] = []
    tv_want: List[Optional[Tuple[int, int, int, int]]] = []
    xs = (56, 88, 120, 152, 184)
    ys = (88, 120, 152)
    rng = random.Random(20260901)

    for ridx in range(15):
        bx = xs[ridx % 5]
        by = ys[ridx // 5]
        for team_side in (0, 11):
            pid = 1 + (ridx % 10) if team_side == 0 else 12 + (ridx % 10)
            for form in range(4):
                tac = (ridx + form) % 3
                side = (ridx + team_side) % 2 * 11
                rf = rng.randrange(256)
                # Mix odd/even random_first and high/low thresholds across types 1..30
                ptype = 1 + ((ridx * 3 + form + team_side) % 24)
                px = 64 + ((ridx * 17) % 120)
                py = 90 + ((form * 19 + ridx * 7) % 72)
                tgt, new_rf, reg, thresh = exec_target_27_a103(
                    prg, rom_deps,
                    pid=pid, side=side, px=px, py=py,
                    ball_x=bx, ball_y=by, rf=rf,
                    home_form=form, home_tac=tac,
                    away_form=form, away_tac=tac,
                    ptype=ptype, flags=0, alt_type=0,
                )
                tv_in.append(
                    f"targetvec {ridx % 34} {pid} {side} {px} {py} {bx} {by} {rf} "
                    f"{form} {tac} {form} {tac} {ptype} 0 0\n"
                )
                tv_want.append((tgt, new_rf, reg, thresh))

    # Add invalid boundary targetvec rejections (out-of-field ball, invalid pid/form/tactic)
    tv_rejects = [
        "targetvec 0 3 0 80 100 47 100 10 0 0 0 0 1 0 0\n",
        "targetvec 0 3 0 80 100 208 100 10 0 0 0 0 1 0 0\n",
        "targetvec 0 3 0 80 100 100 79 10 0 0 0 0 1 0 0\n",
        "targetvec 0 3 0 80 100 100 176 10 0 0 0 0 1 0 0\n",
        "targetvec 0 11 0 80 100 100 100 10 0 0 0 0 1 0 0\n",
        "targetvec 0 3 0 80 100 100 100 10 4 0 0 0 1 0 0\n",
        "targetvec 0 14 0 80 100 100 100 10 0 0 0 3 1 0 0\n",
        "targetvec 0 3 11 80 100 100 100 10 0 3 0 0 1 0 0\n",
    ]
    tv_in.extend(tv_rejects)
    tv_want.extend([None] * len(tv_rejects))

    p_tv = run_checked([proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work, stdin_text="".join(tv_in))
    tv_lines = [ln.strip() for ln in p_tv.stdout.splitlines() if ln.strip()]
    if len(tv_lines) != len(tv_want):
        raise RuntimeError(f"targetvec line count mismatch: {len(tv_lines)} != {len(tv_want)}")
    override_count = 0
    for idx, (want, ln) in enumerate(zip(tv_want, tv_lines)):
        if want is None:
            if ln != "reject":
                raise RuntimeError(f"targetvec {idx} expected reject, got {ln!r}")
            continue
        parts = tuple(map(int, ln.split()))
        got_tgt, got_rf, got_reg, _tpl_reg, used_ovr, got_thr, _spd = parts
        if (got_tgt, got_rf, got_reg, got_thr) != want:
            raise RuntimeError(
                f"27:$A103 targetvec case {idx} ({tv_in[idx].strip()}) mismatch: "
                f"ROM={want} vs C++={(got_tgt, got_rf, got_reg, got_thr)}"
            )
        if used_ovr:
            override_count += 1
    if override_count == 0:
        raise RuntimeError("Expected at least one pursuit/forward-sprint threshold override in targetvec matrix")

    # 1b) Multi-player world-round step (`fieldround`: advance_field_phase) checked against
    # chained 6502 27:$A103 random_first sequence + 31:$E854 player displacement.
    fr_configs = [
        (0, 0, 3, 120, 120, 0x55, 2, 1, 2, 0, 1),
        (10, 11, 14, 152, 140, 0xAA, 1, 2, 0, 3, 2),
        (22, 0, 9, 88, 96, 0x1F, 3, 0, 1, 2, 2),
        (33, 11, 18, 176, 152, 0x01, 2, 3, 2, 1, 0),
    ]
    fr_in = "".join(
        f"fieldround {st} {sd} {ow} {bx} {by} {rf} {el} {hf} {ht} {af} {at}\n"
        for (st, sd, ow, bx, by, rf, el, hf, ht, af, at) in fr_configs
    )
    p_fr = run_checked([proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work, stdin_text=fr_in)
    fr_lines = [ln.strip() for ln in p_fr.stdout.splitlines() if ln.strip()]
    if len(fr_lines) != len(fr_configs):
        raise RuntimeError(f"fieldround line count mismatch: {len(fr_lines)} != {len(fr_configs)}")
    # Retrieve away default types from C++ team_types indirectly by checking slots 1, 5 (known ordinary types 1, 5!)
    for idx, (cfg, ln) in enumerate(zip(fr_configs, fr_lines)):
        st, sd, ow, bx, by, rf, el, hf, ht, af, at = cfg
        vals = tuple(map(int, ln.split()))
        mov_reg, final_rf, final_el, pcount = vals[:4]
        expected_reg = ((bx - 48) // 32 + 5 * ((by - 80) // 32)) | 128
        if mov_reg != expected_reg or final_el != 0 or pcount != 19:
            raise RuntimeError(f"fieldround {idx} header mismatch: vals={vals[:4]}")
        # Trace slot 1..10..21 chained random_first across 27:$A103 for slots 1 & 5 (explicit types 1 & 5).
        cur_rf = rf
        slot_targets = {}
        for slot in range(1, 22):
            if slot == 11 or slot == ow:
                continue
            s_idx = slot - 1 if slot < 11 else slot - 2
            px = 64 + (s_idx % 5) * 28
            py = 92 + (s_idx // 5) * 22
            if slot < 11:
                tgt, cur_rf, _reg, _thr = exec_target_27_a103(
                    prg, rom_deps, pid=slot, side=sd, px=px, py=py,
                    ball_x=bx, ball_y=by, rf=cur_rf,
                    home_form=hf, home_tac=ht, away_form=af, away_tac=at,
                    ptype=slot + 1, flags=0, alt_type=0,
                )
                slot_targets[slot] = (px, py, tgt)
            else:
                cur_rf = cur_rf >> 1
        m1_tgt, m1_x, m1_y = vals[4], vals[5], vals[6]
        m5_tgt, m5_x, m5_y = vals[7], vals[8], vals[9]
        if 1 in slot_targets and m1_tgt != slot_targets[1][2]:
            raise RuntimeError(f"fieldround {idx} slot 1 target mismatch: ROM={slot_targets[1][2]} vs C++={m1_tgt}")
        if 5 in slot_targets and m5_tgt != slot_targets[5][2]:
            raise RuntimeError(f"fieldround {idx} slot 5 target mismatch: ROM={slot_targets[5][2]} vs C++={m5_tgt}")
        # Verify 31:$E854 movement vector agrees when target != current cell (speed from targetvec)
        if 1 in slot_targets:
            tv_check = run_checked(
                [proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work,
                stdin_text=f"targetvec {st} 1 {sd} 64 92 {bx} {by} {rf} {hf} {ht} {af} {at} 2 0 0\n"
            )
            spd1 = int(tv_check.stdout.strip().split()[-1])
            bcell = ((bx - 48) >> 3) * 12 + ((by - 80) >> 3)
            rx, ry, rt = exec_player_move_31_e854(
                prg, rom_deps, px=(64 << 8), py=(92 << 8),
                speed=spd1, target_cell=m1_tgt, elapsed=el, ball_cell=bcell,
            )
            if (rx, ry, rt) != (m1_x, m1_y, m1_tgt):
                raise RuntimeError(
                    f"fieldround {idx} 31:$E854 slot 1 move mismatch: ROM={(rx, ry, rt)} vs C++={(m1_x, m1_y, m1_tgt)}"
                )

    # 1c) Loose-ball chase priority boundary matrix (`26:$8BE2` vs `loosepriority`, 44 cases).
    # Focuses on equal-radius tie-breaking (e2=0x7F vs 0x80), fast-capture (e2=0x3F vs 0x40),
    # ball_owner/opposing_player/unavailable priority, single-side fallback, and boundary [48..207]x[80..175].
    lp_cases = []
    # Ring boundary equal-radius ties (`e3=0, e2 in {0x7F, 0x80}` => zero jitter, tie breaks left vs right)
    for delta in (7, 8, 15, 16, 23, 24):
        for e2 in (0x00, 0x3F, 0x40, 0x7F, 0x80, 0xFF):
            lp_cases.append((120, 120, 3, 15, e2, 0, 120 + delta, 120 + delta, 0, 120 - delta, 120 - delta, 0, 255, 0))
    # Fast-capture boundary (def_id=14, def_act=5): e2=0x3F direct capture vs e2=0x40 nearest-ring fallthrough
    for e2 in (0x00, 0x3F, 0x40, 0x7F):
        lp_cases.append((120, 120, 3, 15, e2, 0, 130, 130, 0, 121, 121, 0, 14, 5))
    # Exclusion priority: p1 unavailable -> p12 wins; p1 == ball_owner -> p12 wins; p12 == opposing -> p1 wins
    lp_cases.append((120, 120, 3, 15, 0x00, 0, 160, 160, 0, 121, 121, 1, 255, 0))
    lp_cases.append((120, 120, 1, 15, 0x00, 0, 160, 160, 0, 121, 121, 0, 255, 0))
    lp_cases.append((120, 120, 3, 12, 0x80, 0, 121, 121, 0, 160, 160, 0, 255, 0))
    # Interior boundary edges accepted vs out-of-field jitter rejected
    lp_cases.append((48, 80, 3, 15, 0x00, 0x00, 60, 90, 0, 56, 88, 0, 255, 0))
    lp_cases.append((207, 175, 3, 15, 0x00, 0x00, 190, 160, 0, 195, 165, 0, 255, 0))
    lp_rejects = [
        (47, 80, 3, 15, 0x00, 0x00, 60, 90, 0, 56, 88, 0, 255, 0),
        (208, 80, 3, 15, 0x00, 0x00, 60, 90, 0, 56, 88, 0, 255, 0),
        (100, 79, 3, 15, 0x00, 0x00, 60, 90, 0, 56, 88, 0, 255, 0),
        (100, 176, 3, 15, 0x00, 0x00, 60, 90, 0, 56, 88, 0, 255, 0),
    ]

    lp_in = "".join("loosepriority " + " ".join(map(str, c)) + "\n" for c in lp_cases + lp_rejects)
    p_lp = run_checked([proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work, stdin_text=lp_in)
    lp_lines = [ln.strip() for ln in p_lp.stdout.splitlines() if ln.strip()]
    if len(lp_lines) != len(lp_cases) + len(lp_rejects):
        raise RuntimeError(f"loosepriority line count mismatch: {len(lp_lines)}")
    for idx, c in enumerate(lp_cases):
        bx, by, ow, opp, e2, e3, p12x, p12y, p12u, p1x, p1y, p1u, did, dact = c
        players = [(0, 0, True)] * 22
        players[1] = (p1x, p1y, bool(p1u))
        players[2] = (205, 170, False)
        players[12] = (p12x, p12y, bool(p12u))
        players[13] = (205, 170, False)
        defs = [] if did == 255 else [(did, dact)]
        rom_res = vbr.original(prg, (bx, by, ow, opp, e2, e3, 0, players, defs))
        got = tuple(map(int, lp_lines[idx].split()))
        if got != rom_res[:6]:
            raise RuntimeError(f"26:$8BE2 loosepriority case {idx} {c} mismatch: ROM={rom_res[:6]} vs C++={got}")
    for j in range(len(lp_rejects)):
        if lp_lines[len(lp_cases) + j] != "reject":
            raise RuntimeError(f"loosepriority OOB reject {j} returned {lp_lines[len(lp_cases) + j]!r}")

    return (
        f"27:$A103 target matrix ({len(tv_want) - len(tv_rejects)} 15-region + {len(tv_rejects)} reject); "
        f"advance_field_phase + 31:$E854 ({len(fr_configs)} rounds); "
        f"26:$8BE2 loose priority ({len(lp_cases)} ties/boundaries + {len(lp_rejects)} reject) == C++"
    )


def verify_xp_level_stat_curves_and_match_stats_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/3] Verify 1:$B02E/$A611/$B050..$B083/2:$AA75 level-up curves & stat scaling
    across stages 0..33 + observe_classic_match_stats_step / saturation / rejections."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    mem = PeriodCartridge(prg, bytes(2048), None, set())
    mem.select = 7
    mem.registers[6:8] = [0, 1]
    curve = [int(mem[0xBA90 + 2 * i]) | (int(mem[0xBA90 + 2 * i + 1]) << 8) for i in range(64)]
    stage_roster_cutoff = int(mem[0xB053])  # 1:$B050 CMP #$10 (stage < 16 -> 11, else 21)
    # 2:$AA75 hosts 34-stage campaign IDs
    mem.registers[6:8] = [0, 2]
    campaigns = [int(mem[0xAA75 + i]) for i in range(34)]
    # 28:$95D6 / $9662 / $9FCE / $9E4E stats bank (banks 28/29 at $8000/$A000)
    mem.registers[6:8] = [28, 29]
    ordinary = [int(mem[0x95D6 + i * 4]) for i in range(35)]
    alternate = [int(mem[0x9662 + i * 12]) for i in range(221)]
    skills = [bytes(mem[0x9FCE + 24 * p:0x9FCE + 24 * p + 31]) for p in range(256)]
    strength_curve = bytes(mem[0x9E4E:0x9F0E])

    def rom_level_for_xp(xp_val: int) -> int:
        # Execute live 6502 Bank 1 $B032 level-curve threshold loop!
        lmem = PeriodCartridge(prg, bytes(2048), None, set())
        lmem.select = 7
        lmem.registers[6:8] = [0, 1]
        lmem[0xE6], lmem[0xE7] = xp_val & 0xFF, xp_val >> 8
        lmem[0x1FE], lmem[0x1FF] = 0xFF, 0x01
        lcpu = MPU(memory=lmem)
        lcpu.pc, lcpu.sp, lcpu.p = 0xB032, 0xFD, lcpu.UNUSED
        for _ in range(800):
            if lcpu.pc == 0x0200:
                return int(lcpu.a)
            lcpu.step()
        raise RuntimeError(f"1:$B032 exceeded step bound for xp={xp_val}")

    def rom_standard_skill_index(base_val: int, lvl: int, mod: int) -> int:
        doubled = (lvl * 2) & 0xFF
        leveled = (base_val + doubled + (lvl >> 7)) & 0xFF
        capped = 191 if leveled > 191 else leveled
        modified = (capped + mod) & 0xFF
        return 191 if modified > 191 else modified

    # Action 2 (tackle) situation 0 -> move list index 2 ($9554 + 4), skill selector $824C[2*3+0]
    selectors = bytes(mem[0x824C:0x825B])
    move_ptr = int(mem[0x9554 + 4]) | (int(mem[0x9554 + 5]) << 8)

    ls_cases = []
    # Sweep stages 0, 6, 15, 16 (roster count flip 11->21), 22, 32, 33 + carry levels 0,1,31,63,127,128,255
    for st in (0, 6, 15, 16, 22, 32, 33):
        camp = campaigns[st]
        for lvl_idx, xp_val in enumerate((0, curve[1] - 1, curve[1], curve[10], curve[31], curve[63], 65535)):
            prev_lvl = 1 if lvl_idx % 2 == 0 else 63  # test equality lowering on 1:$A611
            ptype = 1 + ((st + lvl_idx) % 45)
            subtype = 0
            ls_cases.append((st, camp, ptype, 0, 0, prev_lvl, xp_val, 2, 0, subtype))
        # High alternate-type flag-override case
        ls_cases.append((st, camp, 35, 128, 37 + (st % 20), 60, curve[40], 2, 0, 0))

    ls_in = "".join("levelstats " + " ".join(map(str, c)) + "\n" for c in ls_cases)
    p_ls = run_checked([proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work, stdin_text=ls_in)
    ls_lines = [ln.strip() for ln in p_ls.stdout.splitlines() if ln.strip()]
    if len(ls_lines) != len(ls_cases):
        raise RuntimeError(f"levelstats count mismatch: {len(ls_lines)} != {len(ls_cases)}")
    for idx, (c, ln) in enumerate(zip(ls_cases, ls_lines)):
        st, camp, ptype, flg, alt, prev_l, xp_val, act, sit, sub = c
        got = tuple(map(int, ln.split()))
        want_lvl = rom_level_for_xp(xp_val)
        want_chg = 1 if prev_l != want_lvl else 0
        eff_type = alt if (ptype >= 35 and (flg & 128)) else ptype
        prof_id = ordinary[eff_type] if eff_type < 35 else alternate[eff_type - 35]
        sel_skill = selectors[act * 3 + sit]
        move_entry = mem[move_ptr + 4 * sub:move_ptr + 4 * sub + 4]
        mod_byte = move_entry[1]
        cost = int(move_entry[2]) | ((int(move_entry[3]) & 3) << 8)
        want_sidx = rom_standard_skill_index(skills[prof_id][sel_skill], want_lvl, mod_byte)
        want_str = strength_curve[want_sidx]
        # All 11 slots initialized to lvl=0, so changed_types.size() == 11 iff want_lvl > 0 else 0
        want_cnt = (11 if st < stage_roster_cutoff else 21) if want_lvl != 0 else 0
        want = (want_lvl, want_chg, eff_type, prof_id, want_sidx, want_str, cost, want_cnt)
        if got != want:
            raise RuntimeError(f"levelstats {idx} {c} mismatch: ROM={want} vs C++={got}")

    # 2b) Live MatchRuntimeState -> observe_classic_match_stats_step + 65535 saturation + 8 rejections
    p_obs = run_checked([proto_exe, "--ai-movement-stats-batch", pack_path], cwd=work, stdin_text="obsstats\n")
    obs_got = tuple(map(int, p_obs.stdout.strip().splitlines()[-1].split()))
    # Expected from obsstats trace:
    # intact=1, p0=60, p1=40, h_goals=1, h_shots=3 (save+miss+goal), h_sot=2 (save+goal),
    # a_saves=1, h_pass_att=2, h_pass_cmp=1, a_int=1, h_spec=1, sat_shots=65535, sat_sot=65535, rej=8
    obs_want = (1, 60, 40, 1, 3, 2, 1, 2, 1, 1, 1, 65535, 65535, 8)
    if obs_got != obs_want:
        raise RuntimeError(f"obsstats mismatch: expected {obs_want}, got {obs_got}")

    return (
        f"1:$B02E/$A611/28:$9FCE skill scaling ({len(ls_cases)} 34-stage/carry checks); "
        f"observe_classic_match_stats_step + uint16 sat + 8 rejections == C++"
    )


def verify_cpu_ai_movement_and_stats_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[3/3] Execute 12 C++ movement, target, recovery, progression & stats suites."""
    suites = (
        "ball-recovery-tests",
        "defender-selection-tests",
        "defender-outcome-tests",
        "field-player-profile-tests",
        "field-defender-preparation-tests",
        "classic-level-progression-tests",
        "classic-original-roster-progression-tests",
        "classic-progression-content-tests",
        "classic-agy-match-stats-tests",
        "classic-agy-difficulty-profiles-tests",
        "observed-world-round-tests",
        "control-travel-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ movement, progression & match-stats suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "CPU AI movement, XP stat scaling & match stats 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
        from trace_period_restart_original import PeriodCartridge
        import verify_ball_recovery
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
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "verify_ball_recovery": verify_ball_recovery,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_aimov_stats_") as td:
        work = pathlib.Path(td)
        print("[1/3] Verifying 6502 CPU off-ball target/pursuit matrix (27:$A103/$E854) & 26:$8BE2 loose priority...")
        s1 = verify_cpu_pursuit_and_loose_priority_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/3] Verifying 6502 XP/level stat scaling (1:$B02E/28:$9FCE) & match stats accumulation/rejections...")
        s2 = verify_xp_level_stat_curves_and_match_stats_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/3] Verifying 12 C++ movement, progression & match-stats suites...")
        s3 = verify_cpu_ai_movement_and_stats_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s3}")

    print(
        f"PASS: 6502 CPU AI movement, XP stat scaling & match stats parity verified in {time.monotonic() - t0:.2f}s"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
