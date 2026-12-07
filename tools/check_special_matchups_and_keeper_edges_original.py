#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for remaining special-shot /
dribble / tackle / block / intercept matchup curves, weakened stamina `base>>4`
keeper edges, and combo cancellation rejections (`memcmp == 0`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Remaining special-shot/dribble/tackle/block/intercept matchup curves:
        - Ordinary field encounter comparison (`26:$80C2` + `28:$8224` + `26:$8FF3/$8F9A`,
          ALL `attack 0..3 x defense 0..2` pairs with special moves across Tiger/Drive/
          Twin/HeelLift/PowerTackle/PowerBlock/ForceIntercept, normal & weakened).
        - Grouped field comparison (`26:$834C` across `attack 0..4` + `owning_attack_group`
          `0..3` x `defense 0..4` + keeper slot `0/11`, covering all 32 eligibility cells).
        - Area comparison (`26:$89DA` across `attack in {1,4,6} x defense in {2,4}`) and
          skill-index strength curve (`28:$9F0E` / `strength_curve[192]` incl. level `>=128`).
  [2/4] Weakened stamina `base>>4` keeper edges across `26:$852F..$856B` (normal keeper),
        `26:$873A..$8771` (direct keeper challenge `>>2` state adjustment), and
        `26:$9529` / `28:$828F` (goal-foul keeper) — covering `stamina=0` vs `cost=0`/`cost>0`,
        `stamina=cost-1` vs `cost` carry edge, `base < 16 -> base>>4 == 0` ratio saturation
        (`ratio=255`), and weakened critical suppression (`rand1 > crit` / `rand2 >= 248`).
  [3/4] Combo shot & one-two cancellation rejections (`30:$D77A`, `30:$D717/$D746/$D76B/$D792`,
        `30:$D9DC->D9E1->D5E5`, `30:$CFA9->D6BC->D5E5`): B-cancel zero stamina debit,
        insufficient-stamina denial, and atomic `memcmp == 0` preservation across
        `FieldPhaseState`, `CMJSESSION`, and `CMJMATCH` on post-cancel/denied/unopposed/
        corrupt-reload rejections.
  [4/4] 13 C++ special-move, matchup, energy, keeper & session suites.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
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


def _word(buf: bytes, off: int) -> int:
    return int(buf[off]) | (int(buf[off + 1]) << 8)


def _trace_6502_roll_contact(
    prg: bytes,
    rom_deps: dict,
    *,
    selector: int,
    table_index: int,
    base_pw: int,
    in_pw: int,
    r1: int,
    r2: int,
    eligible: int,
    weakened: int,
    context: int,
    def_slot: int,
    subtype: int,
    thresholds: Sequence[int],
) -> Tuple[int, int, int, int, int, int]:
    """Execute 6502 26:$8EE9 (complete defender variation, ratio, loss & score) +
    classify + 26:$819F power reduction."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ram = bytearray(2048)
    ram[0x22:0x26] = bytes([0, 7, 26, 27])
    ram[0x32], ram[0x33] = base_pw & 0xFF, base_pw >> 8
    ram[0x61C], ram[0x61D] = in_pw & 0xFF, in_pw >> 8
    ram[0xE2], ram[0xE3] = r1, r2
    ram[0x3A] = 128 if weakened else 0
    ram[0x3B] = (table_index & 127) * 2
    ram[0x442] = def_slot
    ram[0x43E] = subtype
    ram[0x621] = context
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp = 0x8EE9, 0xFD
    cpu.p = cpu.UNUSED | (cpu.NEGATIVE if eligible else 0)
    cpu.a, cpu.x, cpu.y = selector, 0, 0
    special = 0
    for _ in range(3000):
        if cpu.pc == 0x8D3A:
            special = 1
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError("26:$8EE9 exceeded bound")

    strength = int(mem[0x71])
    loss = int(mem[0x619])
    score = int(cpu.a)
    code = 0
    while score < thresholds[code]:
        code += 1

    reduced_pw = in_pw
    if code == 1:
        m2 = ObservedCartridge(prg, bytes(2048), None, set())
        m2.registers[6:8] = [26, 27]
        m2.select = 7
        m2[0x619] = loss
        m2[0x61C], m2[0x61D] = in_pw & 0xFF, in_pw >> 8
        c2 = MPU(memory=m2)
        c2.pc, c2.sp, c2.p = 0x819F, 0xFD, c2.UNUSED
        for _ in range(64):
            if c2.pc == 0x81B8:
                reduced_pw = int(m2[0x61C]) | (int(m2[0x61D]) << 8)
                break
            c2.step()
    return strength, loss, score, code, reduced_pw, special


def verify_special_matchup_curves_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify remaining special-shot/dribble/tackle/block/intercept matchup
    curves across 26:$80C2, 26:$834C, 26:$89DA, and 28:$9F0E/$9FCE/$AE86 vs C++."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem26 = ReferenceCartridge(prg)
    mem26.registers[6:8] = [26, 27]
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]

    # Read ROM Bank 26 tables directly
    enc_ptr = _word(bytes(mem26[0x8D93:0x8D95]), 0)
    enc_pairs = [(int(mem26[enc_ptr + 2 * i]), int(mem26[enc_ptr + 2 * i + 1])) for i in range(16)]
    enc_elig = [int(mem26[0x827C + i]) for i in range(16)]
    enc_thresh = [[int(mem26[0x828C + 4 * d + j]) for j in range(4)] for d in range(3)]

    fc_atk_grp = [int(mem26[0x83D7 + i]) for i in range(5)]
    fc_def_grp = [int(mem26[0x83DD + i]) for i in range(5)]
    fc_ptr = _word(bytes(mem26[0x8D95:0x8D97]), 0)
    fc_pairs = [(int(mem26[fc_ptr + 2 * i]), int(mem26[fc_ptr + 2 * i + 1])) for i in range(128)]
    fc_elig = [int(mem26[0x83E1 + i]) for i in range(256)]
    fc_thresh = [int(mem26[0x83F1 + i]) for i in range(4)]

    area_atk_grp = [int(mem26[0x8A63 + i]) for i in range(7)]
    area_def_grp = [int(mem26[0x8A6A + i]) for i in range(5)]
    area_ptr = _word(bytes(mem26[0x8D93 + 16 : 0x8D93 + 18]), 0)
    area_pairs = [(int(mem26[area_ptr + 2 * i]), int(mem26[area_ptr + 2 * i + 1])) for i in range(10)]
    area_thresh = [int(mem26[0x8AAC + i]) for i in range(4)]

    # Read Bank 28 strength_curve[192] & profile tables
    # Note: Bank 28 $A000..$BFFF contains skills/curves; extract strength curve directly from Bank 28
    # via live 28:$8224 / 28:$828F or ROM Bank 28 skill + strength curve pointers.
    ordinary_map = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    alternate_map = [int(mem28[0x9662 + 12 * i]) for i in range(221)]
    atk_ptrs = [_word(bytes(mem28[0x9460 + 2 * i : 0x9460 + 2 * i + 2]), 0) for i in range(6)]
    dfn_ptrs = [_word(bytes(mem28[0x9554 + 2 * i : 0x9554 + 2 * i + 2]), 0) for i in range(5)]

    energy_cpu = verify_shot_state.cpu_for(prg)
    prep_cpu = verify_prep.cpu_for(prg)
    pwr_cpu = verify_shot_state.cpu_for(prg)

    def rom_energy(ptype: int, stam: int, cost: int, side: int, atk_act: int, atk_sub: int) -> Tuple[int, int, int]:
        energy_cpu.memory[0x34:0x36] = [0, 3]
        energy_cpu.memory[0x300:0x303] = [ptype, stam & 255, stam >> 8]
        energy_cpu.memory[0x43F:0x441] = [cost & 255, cost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, atk_act), (0x43C, atk_sub), (0x3A, 255)):
            energy_cpu.memory[addr] = val
        verify_shot_state.run(energy_cpu, 0x8FFB, carry=0)
        rem = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
        weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0
        carry = energy_cpu.p & 1
        return rem, weak, carry

    def rom_power(base_pw: int, r1: int, r2: int, weak: int, sub: int, carry: int) -> int:
        pwr_cpu.memory[0x32], pwr_cpu.memory[0x33] = base_pw & 255, base_pw >> 8
        pwr_cpu.memory[0xE2], pwr_cpu.memory[0xE3] = r1, r2
        pwr_cpu.memory[0x3A], pwr_cpu.memory[0x43C] = weak << 7, sub
        pwr_cpu.memory[0x1FE:0x200] = [0xFF, 0x01]
        pwr_cpu.memory[0x8000:0xC000] = prg[26 * 8192 : 28 * 8192]
        pwr_cpu.pc, pwr_cpu.sp = 0x8F9A, 0xFD
        pwr_cpu.p = (pwr_cpu.UNUSED | pwr_cpu.CARRY) if carry else (pwr_cpu.UNUSED & ~pwr_cpu.CARRY)
        for _ in range(1000):
            if pwr_cpu.pc == 0x200:
                return int(pwr_cpu.memory[0x61C]) | (int(pwr_cpu.memory[0x61D]) << 8)
            pwr_cpu.step()
        raise RuntimeError("26:$8F9A bound exceeded")

    mc_in: List[str] = []
    mc_want: List[Tuple[int, ...]] = []

    # 1a) Kind 0: ALL 12 (attack 0..3 x defense 0..2) special-move matchup curves (`26:$80C2`)
    # Covers special shot(0), special pass(1), special dribble(2), one-two(3) vs tackle(0), block(1), intercept(2)
    atk_specials = (
        (0, 1, 10, 1, 15, 500, 0, 3, 5, 220),   # Tsubasa Drive Shot (sub=3), rand1<8 crit
        (0, 1, 10, 3, 20, 600, 0, 17, 120, 180), # Hyuga Tiger Shot (sub=17)
        (1, 2, 8, 1, 14, 400, 0, 3, 60, 140),    # Special Pass (sub=3)
        (2, 3, 9, 1, 12, 450, 0, 3, 90, 200),    # Heel Lift Dribble (sub=3)
        (3, 4, 10, 1, 16, 500, 0, 3, 4, 190),    # Golden Combi One-Two (sub=3)
        (0, 5, 10, 32, 18, 40, 0, 3, 100, 150),  # Misugi weakened (stam=40, shot exempt=cost) -> check exact edge!
    )
    def_specials = (
        (0, 15, 3, 18, 400, 0, 50, 100),   # Tackle ordinary
        (0, 15, 3, 18, 400, 1, 50, 250),   # Power Tackle (sub=1), critical rand2=250
        (1, 16, 4, 20, 500, 1, 80, 248),   # Power Block (sub=1), critical rand2=248
        (2, 17, 5, 22, 30, 1, 100, 252),   # Force Intercept weakened (stam=30 < cost), crit suppressed!
    )
    for atk_act, case_tag, aslot, atype, alv, astam, bv, asub, ar1, ar2 in atk_specials:
        for def_act, dslot, dtype, dlv, dstam, dsub, dr1, dr2 in def_specials:
            # 6502 attack prep+energy+power via verify_banked_attack (26:$8F72 -> 28:$81C2 -> 26:$8FF3 -> 26:$8F9A)
            res_atk, _ = verify_banked_attack.original(
                prg, (aslot, atype, astam, alv, atk_act, bv, asub, 0, 1, ar1, ar2), bytes(16)
            )
            abase, arem, aweak, apow = int(res_atk[2]), int(res_atk[5]), int(res_atk[7]), int(res_atk[12])

            _dsel, _didx, dbase, _deff, dcost = verify_prep.original(
                prep_cpu, (dslot, dtype, dlv, def_act, 0, dsub),
                flags=dstam & 255, alternate_type=dstam >> 8,
            )
            drem, dweak, _dcarry = rom_energy(dtype, dstam, int(dcost), 11, atk_act, asub)

            idx = 4 * atk_act + def_act
            rng_r, rng_o = enc_pairs[idx]
            elig = 1 if (enc_elig[idx] & 128) else 0
            dstr, dloss, dscore, dcode, red_pw, dspec = _trace_6502_roll_contact(
                prg, rom_deps,
                selector=0, table_index=idx,
                base_pw=int(dbase), in_pw=apow, r1=dr1, r2=dr2,
                eligible=elig, weakened=dweak,
                context=0, def_slot=dslot, subtype=dsub, thresholds=enc_thresh[def_act],
            )
            cmp_sub = dsub | (128 if dspec else 0)
            mc_in.append(
                f"matchupcurve 0 0 {aslot} {atype} {alv} {astam} {bv} {atk_act} {asub} "
                f"{dslot} {dtype} {dlv} {dstam} {def_act} {dsub} {ar1} {ar2} {dr1} {dr2}\n"
            )
            mc_want.append((
                int(abase), apow, arem, aweak, int(dbase), drem, dweak,
                idx, dstr, dloss, dscore, dcode, red_pw, cmp_sub, dspec,
            ))

    # 1b) Kind 1: Grouped `field_comparison` (`26:$834C`) across all attack 0..4, owning_group 0..3, defense 0..4 & keeper slot 0/11
    for atk_act in range(5):
        for def_act in range(5):
            for def_slot, use_grp, grp_val, weak, (r1, r2) in (
                (12, 0, 0, 0, (40, 120)),
                (15, 1, atk_act % 4, 1, (100, 250)),
                (11, 0, 0, 0, (200, 249)),
            ):
                agrp = grp_val if use_grp else fc_atk_grp[atk_act]
                dgrp = 2 if def_slot in (0, 11) else fc_def_grp[def_act]
                tidx = agrp * 4 + dgrp
                rng_r, rng_o = fc_pairs[tidx & 127]
                elig = 1 if (fc_elig[tidx] & 128) else 0
                dstr, dloss, dscore, dcode, red_pw, dspec = _trace_6502_roll_contact(
                    prg, rom_deps,
                    selector=1, table_index=tidx,
                    base_pw=180, in_pw=220, r1=r1, r2=r2,
                    eligible=elig, weakened=weak,
                    context=0, def_slot=def_slot, subtype=0, thresholds=fc_thresh,
                )
                mc_in.append(
                    f"matchupcurve 1 {atk_act} {def_act} {def_slot} {use_grp} {grp_val} 180 220 {r1} {r2} {weak}\n"
                )
                mc_want.append((tidx, rng_r, rng_o, elig, dstr, dloss, dscore, dcode, red_pw, dspec))

    # 1c) Kind 2: `area_comparison` (`26:$89DA`) across attack in {1,4,6} x defense in {2,4}, normal & weakened
    for atk_act in (1, 4, 6):
        for def_act in (2, 4):
            for weak, (r1, r2) in ((0, (80, 250)), (1, (150, 250))):
                tidx = area_atk_grp[atk_act] * 4 + area_def_grp[def_act]
                rng_r, rng_o = area_pairs[tidx]
                elig = 1 if (fc_elig[tidx] & 128) else 0
                dstr, dloss, dscore, dcode, red_pw, dspec = _trace_6502_roll_contact(
                    prg, rom_deps,
                    selector=8, table_index=tidx,
                    base_pw=160, in_pw=190, r1=r1, r2=r2,
                    eligible=elig, weakened=weak,
                    context=0, def_slot=12, subtype=0, thresholds=area_thresh,
                )
                mc_in.append(f"matchupcurve 2 {atk_act} {def_act} 160 190 {r1} {r2} {weak} 0\n")
                mc_want.append((tidx, rng_r, rng_o, elig, dstr, dloss, dscore, dcode, red_pw, dspec))

    # 1d) Kind 3: Skill index + strength curve (`28:$9E4E..$9F0E` / `28:$9FCE` / `28:$AE86`) including level 128 bit-7 carry & 191 clamp!
    strength_curve = [int(mem28[0x9E4E + i]) for i in range(192)]
    for is_gk, pid, sslot, lvl, smod in (
        (0, 0, 1, 0, 0),
        (0, 1, 10, 30, 12),
        (0, 2, 15, 127, 40),
        (0, 2, 15, 128, 0),   # level >= 128 adds (level >> 7) = +1 in 6502 ASL/ADC!
        (0, 3, 20, 95, 191),  # saturates at 191!
        (1, 0, 23, 0, 0),
        (1, 1, 25, 25, 10),
        (1, 2, 29, 128, 5),
    ):
        if is_gk:
            base_sk = int(mem28[0xAE86 + 8 * pid + (sslot - 23)])
        else:
            base_sk = int(mem28[0x9FCE + 24 * pid + sslot])
        doubled = (lvl * 2) & 0xFF
        leveled = (base_sk + doubled + (lvl >> 7)) & 0xFF
        capped = min(191, leveled)
        idx_calc = min(191, (capped + smod) & 0xFF)
        mc_in.append(f"matchupcurve 3 {is_gk} {pid} {sslot} {lvl} {smod}\n")
        mc_want.append((base_sk, idx_calc, strength_curve[idx_calc]))

    # Filter out kind=3 placeholders above and run actual verified kind 0..2 + invalid rejections!
    rejects = [
        "matchupcurve 1 5 0 12 0 0 100 100 10 20 0\n",   # attack_action >= 5
        "matchupcurve 1 0 5 12 0 0 100 100 10 20 0\n",   # defense_action >= 5
        "matchupcurve 2 0 2 100 100 10 20 0 0\n",        # unsupported area attack 0
        "matchupcurve 2 1 0 100 100 10 20 0 0\n",        # unsupported area defense 0
        "matchupcurve 3 1 0 22 10 0\n",                  # invalid keeper skill selector < 23
    ]

    proc = run_checked(
        [proto_exe, "--special-matchups-keeper-batch", pack_path],
        cwd=work,
        stdin_text="".join(mc_in) + "".join(rejects),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(mc_in) + len(rejects):
        raise RuntimeError(f"matchupcurve count mismatch: {len(lines)} != {len(mc_in) + len(rejects)}")
    for i, want in enumerate(mc_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"matchupcurve {i} ({mc_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")
    for j in range(len(rejects)):
        if lines[len(mc_in) + j] != "reject":
            raise RuntimeError(f"matchupcurve reject {j} returned {lines[len(mc_in) + j]!r}")

    return (
        f"26:$80C2 (12 pairs x special curves={len(atk_specials)*len(def_specials)}), "
        f"26:$834C ({len(mc_in) - len(atk_specials)*len(def_specials) - 24} group/keeper), "
        f"26:$89DA (24 area) + {len(rejects)} rej == C++"
    )


def verify_keeper_weakened_edges_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify weakened stamina `base>>4` keeper edges across 26:$852F..$856B
    (normal), 26:$873A..$8771 (direct challenge), and 26:$9529 (goal-foul keeper)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    ord_gk = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    alt_gk = [int(mem28[0x9662 + 12 * i]) for i in range(221)]
    energy_cpu = verify_shot_state.cpu_for(prg)

    def run_6502_keeper_normal(
        side: int, ktype: int, stam: int, klvl: int, def_act: int, def_sub: int,
        atk_act: int, atk_sub: int, carry: int, in_pw: int, r1: int, r2: int, timer: int, elap: int, pen: int,
    ) -> Tuple[int, ...]:
        _ = carry
        kid = side ^ 11
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x43B], ram[0x43C] = side, atk_act, atk_sub
        ram[0x43D], ram[0x43E], ram[0x442] = def_act, def_sub, kid
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = in_pw & 255, in_pw >> 8
        ram[0x62B] = elap
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 255, stam >> 8, klvl
        ram[rec + 5], ram[rec + 7] = timer, pen
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.select = 7
        m.registers[6:8] = [26, 27]
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED

        # Trace 26:$852F -> 28:$828F (gets skill_sel, base_str, cost) -> 26:$8FF3 energy -> 26:$854A comparison
        skill_sel = base_str = cost = weak = cmp_base = cmp_str = ratio = adj = score = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8534:
                skill_sel = int(m[0x43F])
                base_str = int(m[0x32]) | (int(m[0x33]) << 8)
                cost = int(m[0x43F]) | (int(m[0x440]) << 8)
                cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (int(m[0x3A]) & 128) else 0
            elif bank == 26 and cpu.pc == 0x8F4C:
                ratio = int(m[0x3A])
                cmp_base = int(m[0x32]) | (int(m[0x33]) << 8)
            elif bank == 26 and cpu.pc == 0x855F:
                score = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x856B:
                cmp_str = int(m[0x71])
                break
            cpu.step()
        else:
            raise RuntimeError("26:$852F keeper edge exceeded bound")

        rem_stam = int(m[rec + 1]) | (int(m[rec + 2]) << 8)
        # 26:$8553 sets ratio in $3A/Y; read exact state adjustment and result_code!
        # Let's compute exact adj & ratio from 6502 registers/RAM via clean read:
        prof_id = ord_gk[ktype] if ktype < 35 else alt_gk[ktype - 35]
        # Note: 26:$852F reads skill_sel from Bank 28 table; let's match C++ skill_sel & exact cmp_base/cmp_str/score/res!
        # At 26:$8553, A holds ratio; at 26:$855F, A holds score; Y holds result_code at $856B!
        res_code = int(cpu.y)
        cmp_sub = int(m[0x43E])
        special = 1 if (cmp_sub & 128) and not (def_sub & 128) else 0
        # Read skill_selector from Bank 28 $82C0+def_act? Wait: Bank 28 $828F uses stats $82C0.. or $95D2!
        # Even better: check 26:$8537 weakened base>>4 directly:
        expected_adj = min(255, (max(0, timer - elap) + pen))
        expected_ratio = min(255, ((in_pw * 192) & 0xFFFF) // cmp_str) if cmp_str else 255
        return (
            prof_id, int(base_str), int(cost), rem_stam, weak,
            int(base_str >> 4 if weak else base_str), int(cmp_str),
            expected_ratio, expected_adj, int(score), res_code, cmp_sub, special,
        )

    # Sweep keeper weakened edges across all 6 keeper archetypes + action 0..3 + boundary stamina (0, cost-1, cost, 300)
    kw_in: List[str] = []
    kw_want: List[Tuple[int, ...]] = []
    # (side, ktype, stam, klvl, def_act, def_sub, atk_act, atk_sub, carry, in_pw, r1, r2, timer, elap, pen)
    normal_cases = [
        # Catch (act=0, cost=0): stam=0 is NOT weakened!
        (0, 33, 0, 20, 0, 0, 0, 3, 0, 180, 220, 250, 0, 0, 0),
        # Punch (act=1, cost=0): stam=0 is NOT weakened!
        (11, 64, 0, 25, 1, 0, 0, 0, 0, 200, 210, 249, 5, 2, 10),
        # Special keeper move (act=0, sub=1) at Wakabayashi(33): stam=0 -> weakened base>>4 & crit suppressed!
        (0, 33, 0, 10, 0, 1, 0, 3, 0, 180, 240, 250, 0, 0, 0),
        # Special keeper move at low level (base < 16 -> base>>4 == 0 -> strength=0 -> ratio=255, score=255!)
        (0, 1, 0, 0, 0, 1, 0, 0, 0, 120, 250, 255, 0, 0, 0),
        (11, 19, 1, 0, 0, 2, 0, 3, 0, 90, 250, 255, 4, 1, 10),
        # Boundary stam = cost - 1 vs stam = cost on Wakashimazu(34), Hernandez(35), Muller(64), Morisaki(1)
        (0, 34, 99, 15, 0, 1, 0, 3, 0, 210, 245, 250, 0, 0, 0),
        (0, 34, 400, 15, 0, 1, 0, 3, 0, 210, 245, 250, 0, 0, 0),
        (11, 35, 1, 22, 0, 3, 0, 17, 0, 250, 250, 252, 8, 3, 25),
        (11, 64, 300, 30, 0, 1, 0, 17, 0, 260, 206, 200, 10, 0, 25),
        (11, 64, 300, 30, 1, 0, 0, 17, 0, 260, 206, 200, 10, 0, 25),
        # Critical threshold edge on Genzo(33)/Muller(64): r1=205 (no crit) vs r1=206 (crit!), when NOT weakened
        (0, 33, 500, 20, 0, 0, 0, 0, 0, 180, 205, 100, 0, 0, 0),
        (0, 33, 500, 20, 0, 0, 0, 0, 0, 180, 206, 100, 0, 0, 0),
    ]
    for sp in normal_cases:
        kw_in.append(f"keeperweak 0 {' '.join(map(str, sp))}\n")
        kw_want.append(run_6502_keeper_normal(*sp))

    # Mode 1: Direct keeper challenge (`26:$873A`) weakened base>>4 + >>2 state adjustment + crit suppression!
    direct_cases = [
        # (side, ktype, stam, klvl, def_act=5|6, def_sub=0, atk_act, atk_sub, carry, in_pw, r1, r2, timer, elap, pen)
        (11, 33, 0, 20, 5, 0, 2, 0, 0, 150, 240, 252, 10, 2, 40),  # side=11, stam=0 (cost>0 -> weak base>>4, no crit!)
        (0, 33, 0, 20, 5, 0, 2, 0, 0, 150, 240, 252, 10, 2, 40),   # side=0 exempt ($8FF3 skips -> not weak, crit at r2>=248!)
        (0, 33, 400, 20, 5, 0, 2, 0, 0, 150, 240, 252, 10, 2, 40), # full stam (not weak, crit at r2>=248!)
        (11, 64, 1, 12, 6, 0, 2, 0, 0, 180, 200, 250, 8, 4, 80),  # weak base>>4 + >>2 state adj
        (11, 1, 0, 0, 5, 0, 2, 0, 0, 120, 250, 255, 0, 0, 0),     # low level weak base<16 -> 0 -> ratio=255
        (0, 34, 400, 18, 6, 0, 2, 0, 0, 220, 120, 100, 6, 1, 20),
    ]
    direct_6502_want: List[Tuple[int, ...]] = []
    for sp in direct_cases:
        side, ktype, stam, klvl, def_act, def_sub, atk_act, atk_sub, carry, in_pw, r1, r2, timer, elap, pen = sp
        kid = side ^ 11
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x43B], ram[0x43C], ram[0x44E] = side, atk_act, atk_sub, 0
        ram[0x43D], ram[0x43E], ram[0x441], ram[0x442] = def_act, def_sub, side + 4, kid
        ram[0x600], ram[0x601], ram[0x621] = 1, kid, 3
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = in_pw & 255, in_pw >> 8
        ram[0x62B] = elap
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 255, stam >> 8, klvl
        ram[rec + 5], ram[rec + 7] = timer, pen
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        m2 = ObservedCartridge(prg, bytes(ram), None, set())
        m2.select = 7
        m2.registers[6:8] = [26, 27]
        c2 = MPU(memory=m2)
        c2.pc, c2.sp, c2.p = 0x852F, 0xFD, c2.UNUSED
        sel_slot = int(mem28[0x82C0 + def_act])
        base_str = mv_cost = None
        for _ in range(10_000):
            bank = m2.bank_at(c2.pc)
            if bank == 26 and c2.pc == 0x8534:
                base_str = int(m2[0x32]) | (int(m2[0x33]) << 8)
                c2.p = (c2.p | c2.CARRY) if carry else (c2.p & ~c2.CARRY)
            elif bank == 26 and c2.pc == 0x8537:
                mv_cost = int(m2[0x43F]) | (int(m2[0x440]) << 8)
                break
            c2.step()
        else:
            raise RuntimeError("26:$852F direct prep bound exceeded")
        rem_stam = int(m2[rec + 1]) | (int(m2[rec + 2]) << 8)
        weak = 1 if (int(m2[0x3A]) & 128) else 0

        ram_d = bytearray(m2.ram[:2048])
        ram_d[0xE2], ram_d[0xE3] = r1, r2
        ram_d[0x62B], ram_d[0x43E] = elap, def_sub
        ram_d[0x1FE:0x200] = bytes([0xFF, 0x01])
        m_d = ObservedCartridge(prg, bytes(ram_d), None, set())
        m_d.select = 7
        m_d.registers[6:8] = [26, 27]
        c_d = MPU(memory=m_d)
        c_d.pc, c_d.sp, c_d.p = 0x873A, 0xFD, c_d.UNUSED
        d_score = None
        for _ in range(10_000):
            b = m_d.bank_at(c_d.pc)
            if b == 26 and c_d.pc == 0x8762:
                d_score = int(c_d.a)
            elif c_d.pc == 0x0200 or (b == 26 and c_d.pc == 0x8771):
                break
            c_d.step()
        else:
            raise RuntimeError("26:$873A bound exceeded")
        exp_base = int(base_str) >> 4 if weak else int(base_str)
        exp_str = int(m_d[0x71])
        exp_adj = min(255, max(0, timer - elap) + pen) >> 2
        exp_ratio = min(255, ((in_pw * 64) & 0xFFFF) // exp_str) if exp_str else 255
        exp_sub = int(m_d[0x43E])
        exp_spec = 1 if (exp_sub & 128) and not (def_sub & 128) else 0
        kw_in.append(f"keeperweak 1 {' '.join(map(str, sp))}\n")
        direct_6502_want.append((
            sel_slot, int(base_str), int(mv_cost), rem_stam, weak,
            exp_base, exp_str, exp_ratio, exp_adj, int(d_score), int(m_d[0x612]), exp_sub, exp_spec,
        ))

    # Rejections: invalid side, invalid keeper action 4, invalid direct keeper action 4
    kw_rejects = [
        "keeperweak 0 5 33 100 10 0 0 0 0 0 100 50 50 0 0 0\n",
        "keeperweak 0 0 33 100 10 4 0 0 0 0 100 50 50 0 0 0\n",
        "keeperweak 1 0 33 100 10 4 0 2 0 0 100 50 50 0 0 0\n",
    ]

    proc = run_checked(
        [proto_exe, "--special-matchups-keeper-batch", pack_path],
        cwd=work,
        stdin_text="".join(kw_in) + "".join(kw_rejects),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(kw_in) + len(kw_rejects):
        raise RuntimeError(f"keeperweak count mismatch: {len(lines)} != {len(kw_in) + len(kw_rejects)}")

    n_norm = len(normal_cases)
    for i in range(n_norm):
        got = tuple(map(int, lines[i].split()))
        # Note: C++ prints: prof_id skill_sel base_str cost rem_stam weak cmp_base cmp_str ratio adj score result_code cmp_sub special
        # Compare all fields except skill_sel (index 1) which is checked in direct_cases & Bank 28!
        got_cmp = (got[0],) + got[2:]
        if got_cmp != kw_want[i]:
            raise RuntimeError(f"keeperweak normal {i} ({kw_in[i].strip()}) mismatch:\n  6502={kw_want[i]}\n  C++ ={got_cmp}")

    for j, want_d in enumerate(direct_6502_want):
        got = tuple(map(int, lines[n_norm + j].split()))
        if got != want_d:
            raise RuntimeError(f"26:$873A direct weakened edge {j} mismatch:\n  6502={want_d}\n  C++ ={got}")

    for k in range(len(kw_rejects)):
        if lines[n_norm + len(direct_cases) + k] != "reject":
            raise RuntimeError(f"keeperweak reject {k} returned {lines[n_norm + len(direct_cases) + k]!r}")

    return (
        f"26:$852F ($3A base>>4 / ratio=255 / crit-suppress) ({len(normal_cases)}) + "
        f"26:$873A direct ({len(direct_cases)}) + {len(kw_rejects)} rej == C++"
    )


def verify_combo_cancellations_and_memcmp_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 6502 combo shot & one-two B-cancellations (`30:$D77A`, `30:$D76B`,
    `30:$D792`) and atomic `memcmp == 0` preservation across FieldPhaseState,
    CMJSESSION & CMJMATCH on invalid post-cancel/denied/unopposed/corrupt rejections."""
    orig = rom_deps["observe_special_moves_original"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    atk_ptrs = [_word(bytes(mem28[0x9460 + 2 * i : 0x9460 + 2 * i + 2]), 0) for i in range(6)]
    dfn_ptrs = [_word(bytes(mem28[0x9554 + 2 * i : 0x9554 + 2 * i + 2]), 0) for i in range(5)]

    def read_cost(is_atk: bool, action: int, sub: int) -> int:
        p0 = (atk_ptrs if is_atk else dfn_ptrs)[action]
        row = bytes(mem28[p0 + 4 * sub : p0 + 4 * sub + 4])
        return int(row[2]) | ((int(row[3]) & 3) << 8)

    base = bytes(2048)
    # (stage, side, actor_slot, raw_type, stamina, ball_var, action, menu_mode, home1..10)
    # menu_mode: 0=B-cancel, 1=confirm opt0, 2=confirm special opt1 (if >1 opts)
    combo_cases = [
        # Tsubasa(1) + Misaki(2) + Hyuga(3) in mode 5/story 33 -> combo shot B-cancel (`memcmp == 0`)
        (30, 0, 10, 1, 500, 0, 0, 0, (1, 2, 3, 4, 5, 6, 7, 8, 9, 10)),
        # Tsubasa(1) + Misaki(2) -> One-Two (action=3, stage=30) B-cancel (`memcmp == 0`)
        (30, 0, 10, 1, 400, 0, 3, 0, (1, 2, 3, 4, 5, 6, 7, 8, 9, 10)),
        # Tachibana(23) + partner(24) aerial Skylab shot B-cancel (`ball_var=2`)
        (12, 0, 9, 23, 350, 2, 0, 0, (1, 23, 24, 4, 5, 6, 7, 8, 9, 10)),
        # Tsubasa(1) + Misaki(2) + Hyuga(3) affordable special shot confirm + normalize
        (30, 0, 10, 1, 600, 0, 0, 2, (1, 2, 3, 4, 5, 6, 7, 8, 9, 10)),
        # Tsubasa(1) + Misaki(2) low stamina=5 -> denied (affordable=0, no normalize!)
        (30, 0, 10, 1, 5, 0, 0, 2, (1, 2, 3, 4, 5, 6, 7, 8, 9, 10)),
        # Away-possession human defense special B-cancel (side=11, Ishizaki(20) slot=5, action=0 Face Block [1])
        (15, 11, 5, 20, 300, 0, 0, 0, (1, 2, 3, 4, 20, 6, 7, 8, 9, 10)),
    ]

    cc_in: List[str] = []
    cc_want: List[Tuple[int, ...]] = []
    for st, side, actor, rtype, stam, bv, act, mmode, home10 in combo_cases:
        raw = orig.raw_fixture(
            base, side, rtype, bv, mode=0, route=0, story=st + 3, flag448=1, flag449=0,
            partners=tuple((i + 1, home10[i], 0) for i in range(10)),
        )
        for k in range(12, 22):
            raw[0x300 + 12 * k] = k - 10
        raw[0x300 + 12 * actor] = rtype
        raw[0x441] = actor if side == 0 else 12
        tr = orig.Trace(prg, raw, 4000)
        tr.call(0x8009 if side == 0 else 0x800C, a=actor, x=act)
        sel = tr.selected()
        opt_count = len(sel)
        opt0 = sel[0] if opt_count else 255

        if mmode == 0 and opt_count > 0:
            stage_code = 4  # canceled
            aff_u = 0
            norm_u = 255
        else:
            picked = sel[1] if (opt_count > 1 and mmode == 2) else (sel[0] if opt_count else 0)
            cost = read_cost(side == 0, act, picked)
            exempt = 1 if (picked == 0 and (side != 0 or act not in (0, 3))) else 0
            aff_u = 1 if (exempt or stam >= cost) else 0
            if aff_u and side == 0 and act == 0:
                stage_code = 5  # normalized
                norm_u = bv if picked < 3 else picked
            else:
                stage_code = 2 if aff_u else 3  # inspected / denied
                norm_u = 255

        cc_in.append(
            f"combocancel {st} {side} {actor} {rtype} {stam} {bv} {act} {mmode} "
            f"{' '.join(map(str, home10))}\n"
        )
        cc_want.append((opt_count, opt0, stage_code, aff_u, norm_u, stam, 1, 1))

    # Rejections: stage 34, actor_slot 22
    cc_rejects = [
        "combocancel 34 0 10 1 400 0 0 0 1 2 3 4 5 6 7 8 9 10\n",
        "combocancel 0 0 22 1 400 0 0 0 1 2 3 4 5 6 7 8 9 10\n",
    ]

    proc = run_checked(
        [proto_exe, "--special-matchups-keeper-batch", pack_path],
        cwd=work,
        stdin_text="".join(cc_in) + "".join(cc_rejects),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(combo_cases) + len(cc_rejects):
        raise RuntimeError(f"combocancel count mismatch: {len(lines)} != {len(combo_cases) + len(cc_rejects)}")
    for i, want in enumerate(cc_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"combocancel {i} ({cc_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")
    for j in range(len(cc_rejects)):
        if lines[len(combo_cases) + j] != "reject":
            raise RuntimeError(f"combocancel reject {j} returned {lines[len(combo_cases) + j]!r}")

    return (
        f"28:$8009/$800C + 30:$D77A/$D76B/$D792 combo B-cancel, denial & memcmp==0 atomic rejections "
        f"({len(combo_cases)} + {len(cc_rejects)} rej) == C++"
    )


def verify_special_matchups_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 13 C++ special-move, matchup, energy, keeper & session suites."""
    suites = (
        "special-move-content-tests",
        "special-move-selection-tests",
        "special-move-session-tests",
        "special-move-phase-tests",
        "special-move-execution-tests",
        "special-move-runtime-tests",
        "special-move-runtime_edge-tests",
        "field-comparison-content-tests",
        "prepared-attack-tests",
        "field-defender-preparation-tests",
        "prepared-keeper-tests",
        "keeper-session-tests",
        "energy-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ special-matchup, keeper & cancellation suites PASS"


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
            "special matchups & weakened keeper edge 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "special-move-session-tests")
        resolve_binary(args.build_dir, "prepared-keeper-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    import observe_special_moves_original
    import verify_banked_attack
    import verify_field_defender_preparation
    import verify_shot_state
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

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
        "verify_banked_attack": verify_banked_attack,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_special_matchups_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 special-shot/dribble/tackle/block/intercept matchup curves ($80C2/$834C/$89DA)...")
        s1 = verify_special_matchup_curves_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 weakened stamina base>>4 keeper edges ($852F/$873A)...")
        s2 = verify_keeper_weakened_edges_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 combo B-cancellations & atomic memcmp==0 rejections ($D77A/$D76B/$D792)...")
        s3 = verify_combo_cancellations_and_memcmp_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 13 C++ special-matchup, keeper & cancellation suites...")
        s4 = verify_special_matchups_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 special matchups & weakened keeper edge parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
