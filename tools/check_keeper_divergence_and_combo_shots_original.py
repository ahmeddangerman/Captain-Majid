#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for cross-stage goalkeeper
dive/catch/punch/deflection thresholds, post-stun keeper recovery, shot
velocity/distance decay curves, and multi-player combination special partner
eligibility, stamina cost & B-cancellation fallback rules.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/3] Cross-stage keeper preparation & critical/weakened/timer/penalty thresholds
        (`26:$852F..$856B`, `26:$873A`, `30:$D193/$D235/$D263` multi-cycle stun &
        penalty-duration underflow decay) + malformed keeper rejections vs C++
        `--keeper-combo-batch` (`keeperstage`, `keeperdirect`, `keeperstun`).
  [2/3] Shot approach/distance decay & action-strength reduction (`30:$DCFD` +
        `28:$82A0` power roll & loss decay) + multi-player combo special partner
        (`home_pair` / `home_type` / `mode_equal` / `flag449` / aerial `ball_variant`),
        stamina affordability (`30:$D76B` / `raw=0` exemptions), shot normalization
        (`30:$D792`), and B-button cancellation (`30:$D77A`, `raw=128`, 0 debit) vs
        `shotdecay` & `combomenu`.
  [3/3] 14 C++ Keeper, Shot-Approach, Ball-Velocity & Special-Move Regression Suites.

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


def verify_keeper_cross_stage_and_stun_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/3] Execute 6502 26:$852F..$856B across all 34 stages' keeper profiles,
    26:$873A direct-keeper ratio/state challenges, and multi-cycle 30:$D235/$D263
    post-stun keeper recovery + malformed keeper rejections."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # Read ROM goalkeeper profile tables in Bank 28/29 ($8000/$A000) to cross-check effective_type/profile_id.
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    ord_gk = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    alt_gk = [int(mem28[0x9662 + 12 * i]) for i in range(221)]

    # 1a) keeperstage: sweep all 34 stages (0..33), catch vs punch, crit thresholds (33/64 vs normal),
    # zero/low stamina weakened, timer & penalty, plus 5 malformed rejection checks.
    ks_specs: List[Tuple[int, ...]] = []
    keeper_types = (19, 20, 21, 33, 64, 38, 45, 58)
    for st in range(34):
        side = 0 if (st % 2 == 0) else 11
        kid = side ^ 11
        ktype = keeper_types[st % len(keeper_types)]
        kstam = 300 if (st % 5 != 0) else (5 if (st % 2 == 0) else 0)
        klvl = 1 + ((st * 3) % 35)
        act = st % 2  # 0=catch, 1=punch
        power = (40, 140, 260, 420)[st % 4]
        timer = (0, 7, 12)[st % 3]
        pen = (0, 25, 79, 120)[(st // 2) % 4]
        r1 = (10, 205, 206, 243, 244)[st % 5]
        r2 = 248 if (st % 6 == 0) else 100
        ks_specs.append((st, side, kid, ktype, kstam, klvl, act, 0, power, timer, 0, pen, r1, r2))

    # Add explicit boundary edge checks (Genzo 33 r1=205 vs 206, Hernandez/Muller/alternate)
    ks_specs.extend([
        (0, 0, 11, 33, 300, 20, 0, 0, 180, 0, 0, 0, 205, 100),
        (0, 0, 11, 33, 300, 20, 0, 0, 180, 0, 0, 0, 206, 100),
        (33, 11, 0, 64, 300, 30, 1, 0, 220, 10, 0, 25, 206, 250),
        (33, 11, 0, 64, 0, 30, 0, 0, 220, 0, 0, 0, 10, 100),
    ])

    ks_in: List[str] = []
    ks_want: List[Optional[Tuple[int, ...]]] = []
    for sp in ks_specs:
        st, side, kid, ktype, kstam, klvl, act, sub, power, timer, el, pen, r1, r2 = sp
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, act, sub
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = power & 255, power >> 8
        ram[0x62B], ram[0x442] = el, kid
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, kstam & 255, kstam >> 8, klvl
        ram[rec + 5], ram[rec + 7] = timer, pen
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
        weak = None
        cmp_score = None
        ratio_byte = None
        adj_byte = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8534:
                cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (m[0x3A] & 128) else 0
            elif bank == 26 and cpu.pc == 0x8F4C:
                ratio_byte = int(m[0x3A])
            elif bank == 26 and cpu.pc == 0x8F4F:
                adj_byte = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x855F:
                cmp_score = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x856B:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$852F keeper PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$852F exceeded bound")
        eff_type = ktype
        prof_id = ord_gk[eff_type] if eff_type < 35 else alt_gk[eff_type - 35]
        # $05FE/#... check base_strength via 28:$828F read stored at $0443/$32 before variation,
        # or extract directly from Bank 28 GK base table ($9FCE + 24*prof + (skill-23)):
        ks_in.append("keeperstage " + " ".join(map(str, sp)) + "\n")
        ks_want.append((
            eff_type,
            prof_id,
            weak,
            ratio_byte,
            adj_byte,
            cmp_score,
            int(cpu.y),
            int(m[0x43E]),
            1 if (m[0x43E] & 128) else 0,
        ))

    ks_rejects = [
        "keeperstage 0 0 1 20 400 10 0 0 100 0 0 0 50 50\n",     # non-keeper slot 1
        "keeperstage 0 5 11 20 400 10 0 0 100 0 0 0 50 50\n",    # bad side 5
        "keeperstage 0 0 11 20 400 10 4 0 100 0 0 0 50 50\n",    # unsupported action 4
        "keeperstage 0 0 11 20 400 10 0 250 100 0 0 0 50 50\n",  # missing move subtype 250
        "keeperstage 0 11 0 0 400 10 0 0 100 0 0 0 50 50\n",     # generic type 0 on home keeper slot 0
    ]
    ks_in.extend(ks_rejects)
    ks_want.extend([None] * len(ks_rejects))

    p_ks = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text="".join(ks_in))
    ks_lines = [ln.strip() for ln in p_ks.stdout.splitlines() if ln.strip()]
    if len(ks_lines) != len(ks_want):
        raise RuntimeError(f"keeperstage count mismatch: {len(ks_lines)} != {len(ks_want)}")
    for idx, (want, ln) in enumerate(zip(ks_want, ks_lines)):
        if want is None:
            if ln != "reject":
                raise RuntimeError(f"keeperstage {idx} expected reject, got {ln!r}")
            continue
        parts = tuple(map(int, ln.split()))
        # (eff_type, prof_id, base_str, weak, ratio, adj, score, result_code, subtype, special)
        got = (parts[0], parts[1], parts[3], parts[4], parts[5], parts[6], parts[7], parts[8], parts[9])
        if got != want:
            raise RuntimeError(f"26:$852F keeperstage {idx} ({ks_in[idx].strip()}) mismatch: ROM={want} vs C++={got}")

    # 1b) keeperdirect: 26:$873A direct-keeper ratio (*64 / strength + (state>>2)) + 3 rejects
    kd_specs = [
        (0, 0, 11, 20, 300, 10, 5, 0, 180, 0, 0, 100, 100),
        (0, 0, 11, 20, 300, 10, 6, 0, 260, 12, 40, 206, 150),
        (10, 11, 0, 33, 300, 25, 5, 0, 320, 20, 80, 205, 120),
        (22, 0, 11, 33, 300, 25, 6, 0, 320, 20, 80, 206, 120),
        (33, 11, 0, 64, 300, 30, 5, 0, 400, 7, 79, 240, 200),
        (33, 11, 0, 64, 300, 30, 6, 0, 400, 7, 79, 250, 250),
    ]
    kd_rejects = [
        "keeperdirect 0 0 1 20 400 10 5 0 180 0 0 100 100\n",
        "keeperdirect 0 0 11 20 400 10 4 0 180 0 0 100 100\n",
        "keeperdirect 0 0 11 20 400 10 5 1 180 0 0 100 100\n",
    ]
    kd_in = "".join("keeperdirect " + " ".join(map(str, s)) + "\n" for s in kd_specs) + "".join(kd_rejects)
    p_kd = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text=kd_in)
    kd_lines = [ln.strip() for ln in p_kd.stdout.splitlines() if ln.strip()]
    if len(kd_lines) != len(kd_specs) + len(kd_rejects):
        raise RuntimeError(f"keeperdirect count mismatch: {len(kd_lines)}")
    for idx, sp in enumerate(kd_specs):
        st, side, kid, ktype, stam, lvl, act, sub, power, timer, pen, r1, r2 = sp
        base_str, _cost, _ratio, adj, sc, rc = tuple(map(int, kd_lines[idx].split()))
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, act, sub
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = power & 255, power >> 8
        ram[0x62B], ram[0x442] = 0, kid
        ram[0x32], ram[0x33], ram[0x3A] = base_str & 255, base_str >> 8, 0
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 255, stam >> 8, lvl
        ram[rec + 5], ram[rec + 7] = timer, pen
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x873A, 0xFD, cpu.UNUSED
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        score_d = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8762:
                score_d = int(cpu.a)
            if cpu.pc == 0x0200 or (bank == 26 and cpu.pc == 0x8771):
                break
            cpu.step()
        else:
            raise RuntimeError("26:$873A exceeded bound")
        adj_q = (255 if (timer + pen) > 255 else (timer + pen)) >> 2
        w_tup = (int(score_d if score_d is not None else 0), adj_q, int(cpu.y))
        if (sc, adj, rc) != w_tup:
            raise RuntimeError(
                f"26:$873A keeperdirect {idx} mismatch: ROM={w_tup} vs C++={(sc, adj, rc)}"
            )
    for j in range(len(kd_rejects)):
        if kd_lines[len(kd_specs) + j] != "reject":
            raise RuntimeError(f"keeperdirect reject {j} returned {kd_lines[len(kd_specs) + j]!r}")

    # 1c) keeperstun: multi-cycle 30:$D235+$D263 post-stun countdown & penalty-duration underflow decay
    stun_cases = [
        (0, 0, 0, 0, 0, 0, 0, 0, 1, 1),
        (3, 79, 4, 2, 127, 4, 128, 3, 1, 4),
        (1, 50, 2, 0, 50, 2, 128, 2, 2, 2),
        (5, 79, 4, 1, 25, 1, 128, 5, 3, 3),
        (0, 25, 1, 0, 26, 0, 0, 0, 2, 1),
        (2, 127, 4, 4, 79, 3, 128, 1, 1, 5),
        (0, 10, 0, 0, 100, 2, 128, 4, 4, 2),
        (129, 40, 3, 129, 40, 3, 128, 130, 1, 1),
    ]
    stun_in = "".join("keeperstun " + " ".join(map(str, c)) + "\n" for c in stun_cases)
    stun_want: List[Tuple[int, ...]] = []
    for k0_s, k0_p, k0_d, k1_s, k1_p, k1_d, sh_f, sh_t, el, cyc in stun_cases:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x30A], ram[0x307], ram[0x306] = k0_s, k0_p, k0_d
        ram[0x38E], ram[0x38B], ram[0x38A] = k1_s, k1_p, k1_d
        ram[0x449], ram[0x44A] = sh_f, sh_t
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        for _ in range(cyc):
            m[0x1FE], m[0x1FF] = 0xFF, 0x01
            cpu.pc, cpu.sp, cpu.p, cpu.a = 0xD235, 0xFD, cpu.UNUSED, el
            for _step in range(1000):
                if cpu.pc == 0x0200:
                    break
                cpu.step()
            else:
                raise RuntimeError("30:$D235 exceeded bound")
        stun_want.append((
            int(m[0x30A]), int(m[0x307]), int(m[0x306]),
            int(m[0x38E]), int(m[0x38B]), int(m[0x38A]),
            int(m[0x449]), int(m[0x44A]),
        ))

    p_st = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text=stun_in)
    st_got = [tuple(map(int, ln.split())) for ln in p_st.stdout.splitlines() if ln.strip()]
    if st_got != stun_want:
        for i, (w, g) in enumerate(zip(stun_want, st_got)):
            if w != g:
                raise RuntimeError(f"30:$D235 keeperstun {i} mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$852F cross-stage ({len(ks_specs)} + {len(ks_rejects)} reject); "
        f"26:$873A direct ({len(kd_specs)} + {len(kd_rejects)} reject); "
        f"30:$D235 multi-cycle stun recovery ({len(stun_cases)}) == C++"
    )


def verify_shot_decay_and_combo_menu_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/3] Verify 30:$DCFD shot-distance decay curves + 28:$82A0 strength/loss decay
    and 28:$8009/$800C combo special partner rules + 30:$D717/$D746/$D76B/$D77A/$D792
    affordability, normalization & B-cancellation."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    MPU = rom_deps["MPU"]
    trace_approach = rom_deps["trace_approach"]
    orig_special = rom_deps["observe_special_moves_original"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    def rom_action_power_26_8f9a(base_pw: int, r1: int, r2: int, subtype: int, weak: int) -> Tuple[int, int]:
        m = ObservedCartridge(prg, bytes(2048), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        m[0x32], m[0x33] = base_pw & 255, base_pw >> 8
        m[0xE2], m[0xE3] = r1, r2
        m[0x3A], m[0x43C] = weak << 7, subtype
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        c = MPU(memory=m)
        c.pc, c.sp, c.p = 0x8F9A, 0xFD, c.UNUSED
        for _ in range(3000):
            if c.pc == 0x0200:
                return int(m[0x61C]) | (int(m[0x61D]) << 8), int(m[0x43C])
            c.step()
        raise RuntimeError("26:$8F9A exceeded bound")

    def rom_reduce_strength_26_819f(pwr_val: int, loss: int) -> int:
        m = ObservedCartridge(prg, bytes(2048), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        m[0x619] = loss
        m[0x61C], m[0x61D] = pwr_val & 255, pwr_val >> 8
        c = MPU(memory=m)
        c.pc, c.sp, c.p = 0x819F, 0xFD, c.UNUSED
        for _ in range(64):
            if c.pc == 0x81B8:
                return int(m[0x61C]) | (int(m[0x61D]) << 8)
            c.step()
        raise RuntimeError("26:$819F exceeded bound")

    # 2a) shotdecay: outer/inner shot approach zones + direction_x 127/128 loose cutoff + power/loss decay
    sd_specs = []
    for side in (0, 11):
        for bx, by in ((52, 84), (104, 120), (127, 120), (128, 120), (159, 140), (160, 84), (180, 124), (200, 168)):
            for asub, weak, loss in ((0, 0, 0), (0, 1, 35), (3, 0, 80), (17, 1, 255)):
                rf = 101 if ((bx + asub) % 2) else 100
                p1 = 5 if weak == 0 else 200
                p2 = 180
                sd_specs.append((bx, by, side, asub, rf, 240, p1, p2, weak, loss))

    sd_rejects = [
        "shotdecay 100 120 1 0 10 200 10 20 0 0\n",    # bad side 1
        "shotdecay 47 120 0 0 10 200 10 20 0 0\n",     # outer x < 48
        "shotdecay 216 120 0 0 10 200 10 20 0 0\n",    # inner x >= 216 (index > inner_distance.size())
        "shotdecay 216 127 11 0 10 200 10 20 0 0\n",   # side=11 wraps x to 40 -> outer_index 31 >= 14
    ]

    sd_in = "".join("shotdecay " + " ".join(map(str, s)) + "\n" for s in sd_specs) + "".join(sd_rejects)
    sd_want: List[Tuple[int, ...]] = []
    for bx, by, side, asub, rf, base_pw, p1, p2, weak, loss in sd_specs:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x441], ram[0x442] = side, side + 2, 2 if side else 12
        ram[0x635], ram[0x637] = bx, by
        ram[0x5FE] = ((bx - 48) >> 3) * 12 + ((by - 80) >> 3)
        ram[0xE2], ram[0x43C], ram[0x600] = rf, asub, 0
        report, final = trace_approach(prg, bytes(ram))
        dest = report["destination"]
        tx = (dest // 12) * 8 + 52
        ty = (dest % 12) * 8 + 84
        pwr_val, pwr_sub = rom_action_power_26_8f9a(base_pw, p1, p2, asub, weak)
        dec_pwr = rom_reduce_strength_26_819f(pwr_val, loss)
        sd_want.append((
            report["distance"],
            dest,
            tx,
            ty,
            final[0xE2],
            1 if report["loose_ball"] else 0,
            pwr_val,
            dec_pwr,
            pwr_sub,
        ))

    p_sd = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text=sd_in)
    sd_lines = [ln.strip() for ln in p_sd.stdout.splitlines() if ln.strip()]
    if len(sd_lines) != len(sd_specs) + len(sd_rejects):
        raise RuntimeError(f"shotdecay count mismatch: {len(sd_lines)}")
    for idx, (w, ln) in enumerate(zip(sd_want, sd_lines[:len(sd_specs)])):
        got = tuple(map(int, ln.split()))
        if got != w:
            raise RuntimeError(f"30:$DCFD shotdecay {idx} ({sd_in.splitlines()[idx]}) mismatch: ROM={w} vs C++={got}")
    for j in range(len(sd_rejects)):
        if sd_lines[len(sd_specs) + j] != "reject":
            raise RuntimeError(f"shotdecay reject {j} returned {sd_lines[len(sd_specs) + j]!r}")

    # 2b) combomenu: partner combo eligibility, stamina affordability ($D76B), normalization ($D792),
    # B-button cancel ($D77A -> raw=128, 0 debit), plus malformed namespace/action rejections.
    tables = orig_special.decode_tables(prg, bytes(2048), 4000)
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    atk_ptrs = [int(mem28[0x9460 + 2 * i]) | (int(mem28[0x9460 + 2 * i + 1]) << 8) for i in range(6)]
    def_ptrs = [int(mem28[0x9554 + 2 * i]) | (int(mem28[0x9554 + 2 * i + 1]) << 8) for i in range(5)]

    def move_cost_from_rom(ptrs: List[int], act: int, raw_sub: int) -> int:
        base_addr = ptrs[act] + 4 * raw_sub
        lo, hi_fl = int(mem28[base_addr + 2]), int(mem28[base_addr + 3])
        return lo | ((hi_fl & 3) << 8)

    # Identify real partner-dependent player types directly from decoded ROM tables:
    partner_types = [t for t in tables if any(r["predicate"] in ("home-type", "home28-and-type", "flag449-type") for r in t["rules"])]
    if not partner_types:
        raise RuntimeError("No partner/twin special types found in decoded ROM tables")

    cm_specs: List[Tuple[Tuple[int, ...], Tuple[int, ...]]] = []
    # For first 6 predicated players, execute 6502 28:$8009/$800C for real options, then test:
    # (a) partner present + cursor down + A confirm affordable, (b) partner present + A denied (cost-1),
    # (c) B-button cancel (press=64 -> stage=2, raw=128, 0 debit), (d) partner missing fallback,
    # (e) ordinary non-shot/non-one-two exempt at stamina=0.
    base_raw = bytes(2048)
    for t in partner_types[:6]:
        raw_t = t["type"]
        rule = next(r for r in t["rules"] if r["predicate"] in ("home-type", "home28-and-type", "flag449-type"))
        partner_req = rule["argument"]
        slot = rule["slot"]
        ns = 0 if slot < 4 else 1
        act = slot if slot < 4 else (slot - 4)
        ptrs = atk_ptrs if ns == 0 else def_ptrs
        bvar = rule["variant"] if (ns == 0 and act == 0 and rule["variant"] in (1, 2)) else 0
        f449 = 2 if rule["predicate"] == "flag449-type" else 0
        partner_pairs = ((1, partner_req, 0), (2, 28, 0)) if rule["predicate"] == "home28-and-type" else ((1, partner_req, 0),)

        def run_6502_sel(partners_arg: Tuple[Tuple[int, int, int], ...]) -> Tuple[List[int], List[int]]:
            raw_mem = orig_special.raw_fixture(
                base_raw,
                0,
                raw_t,
                bvar,
                mode=0,
                route=0,
                story=0,
                flag448=0,
                flag449=f449,
                partners=partners_arg,
            )
            tr = orig_special.Trace(prg, raw_mem, 4000)
            tr.call(0x8009 if ns == 0 else 0x800C, a=1, x=act)
            home10 = [raw_mem[0x300 + 12 * ident] for ident in range(1, 11)]
            return tr.selected(), home10

        opts_with, home_with = run_6502_sel(partner_pairs)
        opts_no, home_without = run_6502_sel(())

        if opts_with:
            chosen_sub = opts_with[1 % len(opts_with)]
            cost = move_cost_from_rom(ptrs, act, chosen_sub)
            # (a) cursor step down (+4) + A confirm (128) => press = 132, affordable stamina = cost
            norm_exp = bvar if chosen_sub < 3 else chosen_sub
            exp_stage = 5 if (ns == 0 and act == 0) else 2  # normalized=5 vs inspected=2
            exp_norm = norm_exp if (ns == 0 and act == 0) else 255
            cm_specs.append((
                (5, ns, act, raw_t, bvar, 0, 0, 0, 0, f449, cost, 132, *home_with),
                (len(opts_with), exp_stage, chosen_sub, chosen_sub, cost, 1, exp_norm),
            ))
            # (b) denied when stamina = cost - 1 (for special or ordinary shot/one-two when cost > 0)
            ordinary_exempt = (chosen_sub == 0) and (ns != 0 or act not in (0, 3))
            if cost > 0 and not ordinary_exempt:
                cm_specs.append((
                    (5, ns, act, raw_t, bvar, 0, 0, 0, 0, f449, cost - 1, 132, *home_with),
                    (len(opts_with), 3, chosen_sub, chosen_sub, cost, 0, 255),
                ))
            # (c) B-button cancel (press=64) -> canceled=4, raw=128, sel=255, cost=0, aff=0, norm=255
            cm_specs.append((
                (5, ns, act, raw_t, bvar, 0, 0, 0, 0, f449, 0, 64, *home_with),
                (len(opts_with), 4, 128, 255, 0, 0, 255),
            ))
        # (d) partner missing -> fewer/0 options (ordinary fallback raw=0 if ns==0 and empty)
        if not opts_no and ns == 0:
            c0 = move_cost_from_rom(atk_ptrs, act, 0)
            st0 = 5 if act == 0 else 2
            norm0 = bvar if act == 0 else 255
            cm_specs.append((
                (5, 0, act, raw_t, bvar, 0, 0, 0, 0, f449, c0, 0, *home_without),
                (0, st0, 0, 0, c0, 1, norm0),
            ))
        # (e) non-shot/non-one-two action=2 (dribble) ordinary exempt even at stamina=0
        c_drib = move_cost_from_rom(atk_ptrs, 2, 0)
        drib_t = next(tbl["type"] for tbl in tables if not any(r["slot"] == 2 for r in tbl["rules"]))
        cm_specs.append((
            (5, 0, 2, drib_t, 0, 0, 0, 0, 0, 0, 0, 0, *home_without),
            (0, 2, 0, 0, c_drib, 1, 255),
        ))

    cm_rejects = [
        "combomenu 5 0 4 1 0 0 0 0 0 0 100 0 1 2 3 4 5 6 7 8 9 10\n",  # unsupported field attack action >= 4
        "combomenu 5 1 3 1 0 0 0 0 0 0 100 0 1 2 3 4 5 6 7 8 9 10\n",  # unsupported field defense action >= 3
        "combomenu 5 2 0 1 0 0 0 0 0 0 100 0 1 2 3 4 5 6 7 8 9 10\n",  # field shot list passed to keeper namespace
    ]
    cm_in = "".join("combomenu " + " ".join(map(str, sp)) + "\n" for sp, _ in cm_specs) + "".join(cm_rejects)
    p_cm = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text=cm_in)
    cm_lines = [ln.strip() for ln in p_cm.stdout.splitlines() if ln.strip()]
    if len(cm_lines) != len(cm_specs) + len(cm_rejects):
        raise RuntimeError(f"combomenu count mismatch: {len(cm_lines)} != {len(cm_specs) + len(cm_rejects)}")
    for idx, ((sp, want), ln) in enumerate(zip(cm_specs, cm_lines)):
        got = tuple(map(int, ln.split()))
        if got != want:
            raise RuntimeError(f"combomenu {idx} (type={sp[3]} act={sp[2]} press={sp[11]}) mismatch: ROM={want} vs C++={got}")
    for j in range(len(cm_rejects)):
        if cm_lines[len(cm_specs) + j] != "reject":
            raise RuntimeError(f"combomenu reject {j} returned {cm_lines[len(cm_specs) + j]!r}")

    return (
        f"30:$DCFD/28:$82A0 shot decay ({len(sd_specs)} + {len(sd_rejects)} reject); "
        f"28:$8009/$800C+30:$D76B/$D77A/$D792 combo/cost/cancel ({len(cm_specs)} + {len(cm_rejects)} reject) == C++"
    )


def verify_keeper_and_combo_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[3/3] Execute 14 C++ keeper, shot-decay, ball-velocity & special-combo suites."""
    suites = (
        "prepared-keeper-tests",
        "keeper_state-tests",
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
        "classic-direct-keeper-session-tests",
        "classic-direct-keeper-result-tests",
        "approach-session-tests",
        "shot-sequence-tests",
        "shot-tests",
        "ball-velocity-tests",
        "ball-step-tests",
        "special-move-selection-tests",
        "special-move-session-tests",
        "special-move-phase-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ keeper, shot-decay & combo-special suites PASS"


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
            "keeper dive/recovery edges & combo-shot decay 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    import observe_special_moves_original
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_shot_approach import trace_approach

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "observe_special_moves_original": observe_special_moves_original,
        "trace_approach": trace_approach,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_keeper_combo_") as td:
        work = pathlib.Path(td)
        print("[1/3] Verifying 6502 cross-stage keeper thresholds (26:$852F/$873A) & post-stun decay (30:$D235)...")
        s1 = verify_keeper_cross_stage_and_stun_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/3] Verifying 6502 shot-distance decay (30:$DCFD) & combo partner/cost/cancel (28:$8009/30:$D76B)...")
        s2 = verify_shot_decay_and_combo_menu_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/3] Verifying 14 C++ keeper, shot-decay & combo-special suites...")
        s3 = verify_keeper_and_combo_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s3}")

    print(
        f"PASS: 6502 keeper dive/recovery edges & combo-shot decay parity verified in {time.monotonic() - t0:.2f}s"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
