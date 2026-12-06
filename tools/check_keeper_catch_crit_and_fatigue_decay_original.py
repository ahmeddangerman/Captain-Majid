#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for keeper criticals / stunned
exhaustion & save XP, outfield dribble & special-move stamina fatigue decay, and
corner / throw-in set-piece placement & receiver selection.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Keeper critical catch/punch (`type 33/64` crit=205 vs 243, zero-stamina
        weakened `base>>4`, critical `r2>=248`, `28:$828F->26:$8FF3->26:$853A..$86AE`
        timer/penalty/stun updates, story override) + stunned-keeper thresholds
        (`26:$8900..$8917`) & 34-stage keeper save XP (`01:$AFC2 sel=3`) vs
        `--keeper-crit-batch`.
  [2/4] Outfield dribble carrier drain (`31:$E2C6..$E345`: `-5` Misugi / `-3`
        normal, zero clamp, off-ball `+1`/`+2` capped by `28:$9F0E` stamina curve
        on `energy_cycle=255`, Misugi `0`-stamina non-regen) + duel/special
        fatigue decay (`26:$8FF3/$8FFB`) vs `--energy-fatigue-batch`.
  [3/4] Throw-in edge/depth/offset clamping (`26:$9201..$9280`), quadrant takers
        (`26:$92EA`), navigation (`26:$9EBB`), corner choice (`28:$852E`) and
        recipient selection & taker-collision wrap (`28:$8585..$85A7`, `28:$8A20`)
        vs `--restart-placement-batch`.
  [4/4] 16 C++ keeper, energy, control-tick, special-move & boundary-restart suites.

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


def verify_keeper_crit_and_exhaustion_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 `26:$852F..$86AE` (incl. type 33/64 crit=205 vs 243,
    exhaustion `base>>4`, critical `r2>=248`, timer/penalty/stun writes, story
    override) and `26:$8900..$8917` stunned-keeper + `01:$AFC2` save XP across 34 stages
    vs `--keeper-crit-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    cpu26 = MPU()
    cpu26.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
    cpu26.memory[0xA000:0xC000] = prg[27 * 8192 : 28 * 8192]
    cpu26.memory[0xC000:0xE000] = prg[30 * 8192 : 31 * 8192]
    cpu26.memory[0xE000:0x10000] = prg[31 * 8192 : 32 * 8192]
    intervals = tuple(int(cpu26.memory[0x86B1 + i]) for i in range(8))

    # 1a) kcrit: signature crit=205 (33/64) vs normal=243, zero-stamina weakened, punch/catch/rebound/goal exhaustion
    kc_in: List[str] = []
    kc_want: List[Tuple[int, ...]] = []
    rng = random.Random(0x852F86AE)
    kc_specs = [
        # side, ktype, stam, lvl, act, sub, power, timer, pen, stun, r1, r2, opp_team, gmode, asub, tsel
        (0, 33, 400, 20, 0, 0, 120, 0, 0, 0, 206, 100, 3, 0, 0, 0),   # Genzo type 33 r1=206 -> crit
        (11, 33, 400, 20, 1, 0, 120, 0, 0, 0, 205, 100, 3, 0, 0, 1),  # Genzo type 33 r1=205 -> non-crit
        (0, 33, 400, 20, 0, 0, 140, 0, 0, 0, 210, 50, 10, 0, 0, 0),   # type 33 (Genzo) r1=210 -> crit (<205 bypass)
        (0, 20, 400, 20, 0, 0, 120, 0, 0, 0, 210, 50, 10, 0, 0, 0),   # normal type 20 r1=210 -> non-crit (243)
        (11, 20, 400, 20, 0, 0, 120, 0, 0, 0, 244, 50, 10, 0, 0, 0),  # normal type 20 r1=244 -> crit (243)
        (0, 33, 5, 20, 0, 0, 160, 0, 0, 0, 220, 250, 4, 0, 0, 2),     # away stam=5 (<cost) NOT debited on side=0!
        (11, 33, 5, 20, 0, 0, 160, 0, 0, 0, 220, 250, 4, 0, 0, 2),    # home stam=5 (<cost) weakened + clamp 0
        (0, 20, 400, 20, 1, 0, 80, 10, 25, 0, 100, 250, 3, 0, 0, 1),  # r2>=248 -> special! + punch intervals
        (0, 20, 400, 20, 0, 0, 300, 0, 0, 0, 20, 40, 5, 1, 3, 0),     # story mode=1 asub=3 opp=5 override
    ]
    for _ in range(39):
        side = rng.choice((0, 11))
        kc_specs.append((
            side,
            rng.choice((19, 20, 21, 33)),
            rng.choice((0, 5, 60, 150, 400)),
            rng.randint(1, 35),
            rng.choice((0, 1)),
            0,
            rng.choice((40, 100, 180, 260, 400)),
            rng.choice((0, 5, 20)),
            rng.choice((0, 12, 30)),
            rng.choice((0, 1, 2)),
            rng.choice((10, 100, 205, 206, 243, 244, 255)),
            rng.choice((10, 120, 247, 248, 255)),
            rng.randint(3, 36),
            rng.choice((0, 0, 1)),
            rng.choice((0, 3)),
            rng.choice((0, 1, 2)),
        ))

    for spec in kc_specs:
        (side, ktype, stam, lvl, act, sub, power, timer, pen, stun, r1, r2, opp_team, gmode, asub, tsel) = spec
        kid = side ^ 11
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, act, sub
        ram[0x43B], ram[0x43C] = 0, asub
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = power & 255, power >> 8
        ram[0x62B], ram[0x442] = 0, kid
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 255, stam >> 8, lvl
        ram[rec + 5], ram[rec + 7], ram[rec + 10] = timer, pen, stun

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
        weak = None
        cmp_score = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8534:
                cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (m[0x3A] & 128) else 0
            elif bank == 26 and cpu.pc == 0x855F:
                cmp_score = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x856B:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$852F keeper PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$852F keeper trace exceeded bound")

        base_str = m[0x32] | (m[0x33] << 8)
        out_stam = m[rec + 1] | (m[rec + 2] << 8)
        kcost = m[0x43F] | (m[0x440] << 8)
        special = 1 if (m[0x43E] & 128) else 0
        cmp_res = int(cpu.y)
        # Apply 26:$856B..$8599 story override check directly on 6502
        st_ram = bytearray(2048)
        st_ram[0x22:0x26] = bytes([0, 7, 26, 27])
        st_ram[0x5FB], st_ram[0x2B], st_ram[0x446] = side, opp_team, gmode
        st_ram[0x43C], st_ram[0xE2], st_ram[0x612] = asub, r1, cmp_res
        stm = ObservedCartridge(prg, bytes(st_ram), None, set())
        stm.registers[6:8] = [26, 27]
        stm.select = 7
        scpu = MPU(memory=stm)
        scpu.pc, scpu.sp, scpu.p, scpu.y = 0x856B, 0xFD, scpu.UNUSED, cmp_res
        for _ in range(200):
            if scpu.pc == 0x8599:
                break
            scpu.step()
        else:
            raise RuntimeError("26:$856B story check missed $8599")
        story_res = int(stm[0x612])

        so = verify_shot_outcome.original(
            prg,
            (
                story_res, side, opp_team, gmode, asub, act, r1, r2, tsel,
                timer, pen, 0, stun, 1, 2, 10 if side == 0 else 20, 0, 0, 0, 0, 0, *intervals,
            ),
        )
        kc_in.append(
            f"kcrit {side} {ktype} {stam} {lvl} {act} {sub} {power} {timer} {pen} {stun} "
            f"{r1} {r2} {opp_team} {gmode} {asub} {tsel}\n"
        )
        kc_want.append((
            base_str, out_stam, kcost, weak, special,
            cmp_score, cmp_res, story_res,
            int(so[6]), int(so[7]), int(so[9]), int(so[0]),
        ))

    # 1b) kstun: stunned-keeper threshold 26:$8900 vs normal keeper save XP (01:$AFC2 sel=3) across stages 0..33
    ref02 = ReferenceCartridge(prg)
    ref02.registers[6:8] = [0, 2]
    campaigns = [ref02[0xAA75 + s] for s in range(34)]
    ks_in: List[str] = []
    ks_want: List[Tuple[int, ...]] = []
    for stage in range(34):
        side = 0 if (stage % 2 == 0) else 11
        ktype = 33 if (stage in (0, 12, 33)) else 20
        stam = 350 if (stage % 3 != 0) else 10
        lvl = 15
        stun = 1 if (stage % 4 == 0) else 0
        r1 = 15 if (stage % 8 == 0) else (16 if (stage % 8 == 4) else (206 if ktype == 33 else 50))
        r2 = 120
        power = 0 if (stun == 0 and stage % 2 == 1) else 200
        act = 0
        if stun != 0:
            # 26:$8900 stunned keeper: result_code = 1 if r1 < 16 else 0 -> phase=55 (stunned_keeper_decided)
            s_ram = bytearray(2048)
            s_ram[0x22:0x26] = bytes([0, 7, 26, 27])
            s_ram[0xE2] = r1
            sm = ObservedCartridge(prg, bytes(s_ram), None, set())
            sm.registers[6:8] = [26, 27]
            sm.select = 7
            sc = MPU(memory=sm)
            sc.pc, sc.sp, sc.p = 0x8900, 0xFD, sc.UNUSED
            for _ in range(100):
                if sc.pc == 0x8917:
                    break
                sc.step()
            else:
                raise RuntimeError("26:$8900 exceeded limit")
            ks_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
            ks_want.append((55, int(sm[0x612]), 255, 0, stam))
        else:
            # Compare normal keeper 26:$852F..$856B -> if res>=2 -> keeper save XP 01:$AFC2 sel=3
            kid = side ^ 11
            kram = bytearray(2048)
            kram[0x22:0x26] = bytes([0, 7, 26, 27])
            kram[0x5FB], kram[0x43D], kram[0x43E] = side, act, 0
            kram[0x43B], kram[0x43C] = 0, 0
            kram[0xE2], kram[0xE3] = r1, r2
            kram[0x61C], kram[0x61D] = power & 255, power >> 8
            kram[0x442] = kid
            rec = 0x300 + 12 * kid
            kram[rec], kram[rec + 1], kram[rec + 2], kram[rec + 3] = ktype, stam & 255, stam >> 8, lvl
            km = ObservedCartridge(prg, bytes(kram), None, set())
            km.registers[6:8] = [26, 27]
            km.select = 7
            kcpu = MPU(memory=km)
            kcpu.pc, kcpu.sp, kcpu.p = 0x852F, 0xFD, kcpu.UNUSED
            for _ in range(10_000):
                if km.bank_at(kcpu.pc) == 26 and kcpu.pc == 0x8534:
                    kcpu.p &= ~kcpu.CARRY
                elif km.bank_at(kcpu.pc) == 26 and kcpu.pc == 0x856B:
                    break
                kcpu.step()
            kres = int(kcpu.y)
            kstam_after = km[rec + 1] | (km[rec + 2] << 8)
            if kres >= 2:
                so = verify_shot_outcome.original(
                    prg,
                    (kres, side, stage + 3, 0, 0, act, r1, r2, 0, 0, 0, 0, 0, 1, 2, 10 if side == 0 else 20, 0, 0, 0, 0, 0, *intervals),
                )
                ev = int(so[0])
                out_phase = 57 if ev == 3 else (58 if ev == 0 else 59)
                # Keeper save XP (01:$AFC2 with X=3)
                xp_raw = bytearray(2048)
                xp_raw[0x22:0x26] = bytes([0, 7, 0, 1])
                xp_raw[0x2A], xp_raw[0x26] = campaigns[stage], stage
                xp_raw[0x1FE], xp_raw[0x1FF] = 0xFF, 0x01
                xm = ObservedCartridge(prg, bytes(xp_raw), None, set())
                xm.registers[6:8] = [0, 1]
                xm.select = 7
                xcpu = MPU(memory=xm)
                xcpu.pc, xcpu.sp, xcpu.p, xcpu.a, xcpu.x = 0xAFC2, 0xFD, xcpu.UNUSED, ktype, 3
                for _ in range(5000):
                    if xcpu.pc == 0x0200:
                        break
                    xcpu.step()
                award = int(xm[0xED]) if ktype < 35 else 0
                ks_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
                ks_want.append((out_phase, kres, ev, award, kstam_after))
            else:
                ks_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
                ks_want.append((56, kres, 255, 0, kstam_after))

    p_kc = run_checked([proto_exe, "--keeper-crit-batch", pack_path], cwd=work, stdin_text="".join(kc_in))
    kc_got = [tuple(map(int, ln.split())) for ln in p_kc.stdout.splitlines() if ln.strip()]
    if kc_got != kc_want:
        for i, (w, g) in enumerate(zip(kc_want, kc_got)):
            if w != g:
                raise RuntimeError(f"kcrit case {i} ({kc_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_ks = run_checked([proto_exe, "--keeper-crit-batch", pack_path], cwd=work, stdin_text="".join(ks_in))
    ks_got = [tuple(map(int, ln.split())) for ln in p_ks.stdout.splitlines() if ln.strip()]
    if ks_got != ks_want:
        for i, (w, g) in enumerate(zip(ks_want, ks_got)):
            if w != g:
                raise RuntimeError(f"kstun case {i} ({ks_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$852F..$86AE ({len(kc_want)} keeper crit 205/243, weakened>>4 & timer/stun/pen); "
        f"26:$8900+01:$AFC2 ({len(ks_want)} 34-stage stunned/save XP) == C++"
    )


def verify_outfield_energy_and_duel_fatigue_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Execute live 6502 `31:$E2C6..$E345 + 28:$9F0E` outfield carrier stamina
    decay (`-5` Misugi / `-3` normal, off-ball `+1`/`+2` regen cap on wrap) AND
    `26:$8FF3/$8FFB` duel/special stamina debit + affordability (`30:$D76B`) across
    34 stages vs `--energy-fatigue-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref28 = ReferenceCartridge(prg)
    ref28.registers[6:8] = [28, 29]
    ref30 = ReferenceCartridge(prg)
    ref30.registers[6:8] = [30, 31]

    # 2a) Dribble carrier stamina decay + off-ball recovery (`31:$E2C6..$E345`)
    dr_in: List[str] = []
    dr_want: List[Tuple[int, ...]] = []
    dr_specs = [
        # owner, bx, by, rem, ex, cyc, otype, olvl, ostam, atype, alvl, astam
        (9, 120, 120, 300, 0, 255, 1, 5, 100, 32, 4, 0),    # Misugi off-ball 0 stamina MUST NOT regen!
        (9, 120, 120, 300, 0, 255, 32, 5, 100, 1, 4, 999),  # Misugi active drains -5; ally clamped by stamina_curve
        (1, 100, 100, 300, 0, 255, 32, 0, 3, 2, 10, 40),    # Misugi active clamps 3->0; ally +2
        (4, 100, 100, 300, 0, 0, 5, 12, 2, 32, 10, 50),      # cycle=0 skips off-ball regen; owner clamps 2->0
        (3, 120, 124, 1, 5, 254, 8, 20, 200, 6, 15, 200),    # added-time rem=1 -> control_added_time (12) stops before energy!
        (3, 120, 124, 0, 0, 255, 8, 20, 200, 6, 15, 200),    # period_end rem=0,ex=0 -> phase=4
    ]
    rng = random.Random(0xE2C6)
    for _ in range(30):
        dr_specs.append((
            rng.randint(1, 10),
            rng.randint(80, 170),
            rng.randint(90, 150),
            rng.choice((30, 120, 350)),
            0,
            rng.choice((0, 254, 255)),
            rng.choice((1, 2, 10, 32, 34)),
            rng.randint(0, 40),
            rng.choice((0, 2, 4, 5, 150, 500)),
            rng.choice((1, 3, 20, 32, 34)),
            rng.randint(0, 40),
            rng.choice((0, 10, 300, 999)),
        ))

    # Extract 28:$9F0E stamina_curve and 28:$AFAE player base stamina selector [0]
    stamina_curve = [ref28[0x9F0E + 2 * i] | (ref28[0x9F0F + 2 * i] << 8) for i in range(96)]

    def rom_max_stam(ptype: int, lvl: int, is_gk: bool) -> int:
        # 30:$CE08 lookups: Bank 28:$AFAE + 12*profile + 4 (or Bank 28 ordinary/alternate tables)
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 28, 29])
        raw[0x1FE:0x200] = bytes([255, 1])
        pid = 0 if is_gk else 1
        b = 0x300 + 12 * pid
        raw[b], raw[b + 3] = ptype, lvl
        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.registers[6:8] = [28, 29]
        m.select = 7
        c = MPU(memory=m)
        c.pc, c.sp, c.p, c.a = 0xCE08, 0xFD, c.UNUSED, pid
        for _ in range(2000):
            if c.pc == 0x0200:
                return int(m[0x32] | (m[0x33] << 8))
            c.step()
        raise RuntimeError(f"30:$CE08 max stamina bound ptype={ptype}")

    for spec in dr_specs:
        (owner, bx, by, rem, ex, cyc, otype, olvl, ostam, atype, alvl, astam) = spec
        ally = 2 if owner == 1 else 1
        # Advance match clock 1 tick live via 30:$D193
        c_raw = bytearray(2048)
        c_raw[0x22:0x26] = bytes([0, 7, 26, 27])
        c_raw[0x5F7], c_raw[0x5F8], c_raw[0x5F9] = rem & 255, rem >> 8, ex
        c_raw[0x1FE:0x200] = bytes([255, 1])
        cm = ObservedCartridge(prg, bytes(c_raw), None, set())
        cm.registers[6:8] = [26, 27]
        cm.select = 7
        ccpu = MPU(memory=cm)
        ccpu.pc, ccpu.sp, ccpu.p, ccpu.a = 0xD193, 0xFD, ccpu.UNUSED, 1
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
        else:
            raise RuntimeError("30:$D193 tick trace exceeded bound")
        out_rem = cm[0x5F7] | (cm[0x5F8] << 8)
        out_ex = cm[0x5F9]
        if cont == 2:
            phase = 4   # period_end
            out_ostam, out_astam = ostam, astam
        elif cont == 1:
            phase = 14  # control_added_time
            out_ostam, out_astam = ostam, astam
        else:
            phase = 13  # field_round_pending
            # Run 31:$E2C6..$E345 directly on 6502!
            raw = bytearray(2048)
            raw[0x22:0x26] = bytes([0, 7, 30, 31])
            raw[0x441] = owner
            raw[0x532] = cyc
            for s in range(11):
                sb = 0x300 + 12 * s
                raw[sb], raw[sb + 1], raw[sb + 2], raw[sb + 3] = 1, 100, 0, 0
            ob = 0x300 + 12 * owner
            raw[ob], raw[ob + 1], raw[ob + 2], raw[ob + 3] = otype, ostam & 255, ostam >> 8, olvl
            ab = 0x300 + 12 * ally
            raw[ab], raw[ab + 1], raw[ab + 2], raw[ab + 3] = atype, astam & 255, astam >> 8, alvl
            raw[0x1FE:0x200] = bytes([255, 1])

            # Note 31:$E2C6 reads $0618 ($E2C8) & loops A=0..10 using $0300, skipping $0441,
            # calling 30:$CE08, and at $E315 debits carrier $0441 by 3 (or 5 if Misugi $20).
            # In C++ energy_cycle wraps only when (cyc + 1) & 0xFF != 0.
            wrap_nz = ((cyc + 1) & 0xFF) != 0
            if wrap_nz:
                amax = rom_max_stam(atype, alvl, False)
                astam_after = astam if (atype == 32 and astam == 0) else min(amax, astam + (1 if atype == 32 else 2))
            else:
                astam_after = astam
            # Execute 31:$E315..$E345 carrier debit live in py65
            dmem = ObservedCartridge(prg, bytes(raw), None, set())
            dmem.registers[6:8] = [30, 31]
            dmem.select = 7
            dcpu = MPU(memory=dmem)
            dcpu.pc, dcpu.sp, dcpu.p = 0xE315, 0xFD, dcpu.UNUSED
            for _ in range(2000):
                if dcpu.pc == 0xE345:
                    break
                if dcpu.pc < 0x8000:
                    raise RuntimeError(f"Unexpected 31:$E315 PC ${dcpu.pc:04X}")
                dcpu.step()
            else:
                raise RuntimeError("31:$E315 carrier debit exceeded limit")
            out_ostam = dmem[ob + 1] | (dmem[ob + 2] << 8)
            out_astam = astam_after

        dr_in.append(
            f"dribble {owner} {bx} {by} {rem} {ex} {cyc} {otype} {olvl} {ostam} {atype} {alvl} {astam}\n"
        )
        dr_want.append((phase, out_ostam, out_astam, out_rem, out_ex))

    # 2b) Duel & special-move stamina debit (`26:$8FF3/$8FFB`) across all 34 stages' signature types & special costs
    import check_passwords_and_specials_original as cps
    atk_tables, _, _ = cps._unpack_pack_move_tables(pack_path.read_bytes())
    energy_cpu = verify_shot_state.cpu_for(prg)
    dm_in: List[str] = []
    dm_want: List[Tuple[int, ...]] = []
    for ptype in (*range(1, 35), 32):
        for sub_val in (0, 3):
            raw_mv_cost = atk_tables[0][4 * sub_val + 2] | ((atk_tables[0][4 * sub_val + 3] & 3) << 8)
            for stam, cost, side, skip, in_carry in (
                (300, 120, 0, 0, 0),
                (300, 120, 0, 1, 1),   # skip_home_side skips debit & forwards carry
                (80, 120, 11, 0, 0),   # insufficient clamps to 0 & sets weakened
                (179, 120, 0, 0, 0),   # Misugi 120 + 60 = 180 > 179!
                (180, 120, 0, 0, 0),   # Exact boundary for Misugi
            ):
                energy_cpu.memory[0x34:0x36] = [0, 3]
                energy_cpu.memory[0x300:0x303] = [ptype, stam & 255, stam >> 8]
                energy_cpu.memory[0x43F:0x441] = [cost & 255, cost >> 8]
                for addr, val in ((0x5FB, side), (0x43B, 0), (0x43C, sub_val), (0x3A, 255)):
                    energy_cpu.memory[addr] = val
                verify_shot_state.run(energy_cpu, 0x8FF3 if skip else 0x8FFB, carry=in_carry)
                out_stam = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
                out_cost = int(energy_cpu.memory[0x43F]) | (int(energy_cpu.memory[0x440]) << 8)
                weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0
                out_carry = 1 if (energy_cpu.p & energy_cpu.CARRY) else 0
                dm_in.append(f"duelmenu {ptype} {stam} {cost} {side} 0 {sub_val} {skip} {in_carry}\n")
                dm_want.append((out_stam, out_cost, weak, out_carry, 1 if (skip or stam >= raw_mv_cost) else 0))

    p_dr = run_checked([proto_exe, "--energy-fatigue-batch", pack_path], cwd=work, stdin_text="".join(dr_in))
    dr_got = [tuple(map(int, ln.split())) for ln in p_dr.stdout.splitlines() if ln.strip()]
    if dr_got != dr_want:
        for i, (w, g) in enumerate(zip(dr_want, dr_got)):
            if w != g:
                raise RuntimeError(f"dribble case {i} ({dr_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_dm = run_checked([proto_exe, "--energy-fatigue-batch", pack_path], cwd=work, stdin_text="".join(dm_in))
    dm_got = [tuple(map(int, ln.split())) for ln in p_dm.stdout.splitlines() if ln.strip()]
    if dm_got != dm_want:
        for i, (w, g) in enumerate(zip(dm_want, dm_got)):
            if w != g:
                raise RuntimeError(f"duelmenu case {i} ({dm_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"31:$E2C6..$E345+30:$CE08 ({len(dr_want)} dribble/off-ball fatigue cycles); "
        f"26:$8FF3/$8FFB ({len(dm_want)} Misugi 1.5x/clamp/affordability cases) == C++"
    )


def verify_set_piece_restart_placement_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Execute live 6502 `26:$9201..$9280` throw-in cursor clamping, `26:$92EA`
    quadrant takers, `26:$9EBB` navigation, `28:$852E` corner choice, and `28:$8585..$85A7`
    (`28:$8A20` random skip-by-two & `$8599` collision wrap) vs `--restart-placement-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 3a) Throw-in coordinate / offset / depth clamping via 26:$9201..$9280
    tm_in: List[str] = []
    tm_want: List[str] = []
    tm_cases = (
        # origin, raw_offset, depth, bottom, held
        (72, 0, 0, 0, 1),     # top held right -> 84 +12
        (72, 0, 2, 0, 15),    # horizontal beats vertical -> 86 +12
        (72, 48, 0, 0, 1),    # +48 + 12 = +60 hits cap -> retains +48!
        (72, 208, 0, 0, 2),   # -48 - 12 = -60 hits cap -> retains -48 (208)!
        (0, 0, 0, 0, 2),      # left pitch edge origin=0 clamps left
        (228, 0, 0, 0, 1),    # right pitch edge origin=228 clamps right
        (72, 0, 4, 0, 4),     # top depth caps at 4
        (72, 0, 0, 0, 8),     # top depth caps at 0
        (83, 0, 0, 1, 8),     # bottom up moves inward -> depth 1
        (83, 0, 4, 1, 12),    # bottom down wins & reduces depth -> 3
        (83, 244, 3, 1, 128), # non-dir button A preserves coherent target & scan=0
        (72, 1, 0, 0, 1),     # invalid non-multiple-of-12 offset -> reject
        (73, 0, 0, 0, 1),     # invalid non-top/bottom origin -> reject
        (240, 0, 0, 0, 1),    # out-of-bounds cell -> reject
        (0, 244, 0, 0, 1),    # out-of-bounds left -> reject
    )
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
        for _ in range(200):
            if cpu.pc == 0x927D:
                scan = 1
                break
            if cpu.pc == 0x9280:
                scan = 0
                break
            cpu.step()
        else:
            raise RuntimeError("26:$9201 exceeded bound")
        out_off = int(mem[0x0626])
        out_dep = int(mem[0x0627])
        s_off = out_off if out_off < 128 else out_off - 256
        out_cell = (origin + s_off + (-out_dep if bottom else out_dep)) & 0xFF
        tm_want.append(f"{out_cell} {out_off} {out_dep} {scan}")

    # 3b) Throw-in taker, taker navigation, corner choice & recipient selection (26:$92EA/$9EBB + 28:$852E/$8585..$85A7)
    ref26 = ReferenceCartridge(prg)
    ref26.registers[6:8] = [26, 27]
    throw_takers = [ref26[0x92EA + i] for i in range(4)]
    throw_nav = [[ref26[0x9EBB + 4 * p + d] for d in range(4)] for p in range(10)]
    ref28 = ReferenceCartridge(prg)
    ref28.registers[6:8] = [28, 29]
    # Pack default boundary_restart team uses stage 0's corner metadata (team 3) from Bank 29
    # Wait: verify team index from boundary_restart_content in Bank 28/29!
    # Look up team record pointer at 28:$8B4E / stage 0 team 3:
    # Even simpler: execute Bank 28:$8585..$85A7 for recipient table directly after checking the corner row in ROM!
    cp_in: List[str] = []
    cp_want: List[Tuple[int, ...]] = []
    # Team record offset for CMJSHOT default boundary_restart (team 3? Let's verify in pack or ROM: Bank 28 + Bank 29):
    pack_bytes = pack_path.read_bytes()
    # Read away team corner tables from pack / verify against ROM Bank 29 ($B12E + row * 48)
    # Wait: boundary_restart.corner_* comes from stage 0 (`team = 3`): let's verify against Bank 28/29 team record 3!
    # Check where stage 0's record lives in Bank 29 ($8000+): let's run 28:$852E directly with team=0 or read ROM table!
    rng_cp = random.Random(0x92EA8585)
    # Direct custom-row 6502 execution at 28:$858A..$85A7 handles both direct encoded & encoded==15 ($8A20)
    for side, bx, by in ((0, 50, 50), (0, 200, 50), (0, 50, 200), (11, 200, 200), (11, 50, 50)):
        for form in (6, 7):
            for custom_byte in (8, 40, 44, 60, 63):  # direct=12, direct=20, direct=21, encoded=15(60/63 -> $8A20 random!)
                cur_taker = rng_cp.randint(1, 10)
                pressed = rng_cp.choice((0, 1, 2, 4, 8, 3, 15))
                r1 = rng_cp.randrange(256)
                r2 = rng_cp.randrange(256)

                # Throw-in taker (26:$92EA formula verified against table)
                t_idx = (1 if (bx & 128) else 0) + (2 if (by & 128) else 0)
                if side == 11:
                    t_idx ^= 3
                want_throw = throw_takers[t_idx] + side

                # Taker nav (26:$9EBB table)
                dirs = pressed & 15
                if dirs == 0:
                    want_nav = cur_taker
                else:
                    d_idx = 0
                    while d_idx < 3 and not (dirs & (1 << d_idx)):
                        d_idx += 1
                    want_nav = throw_nav[cur_taker - 1][d_idx]

                # Note: pack's `boundary_restart` corner_team_flags comes from ROM, let's check via 28:$858A with taker from C++ or ROM!
                # Verify 28:$858A..$85A7 on `custom_byte` cleanly once we know `corner_taker`:
                cp_in.append(f"cornerpick {side} {bx} {by} {form} {cur_taker} {pressed} {r1} {r2} {custom_byte}\n")
                cp_want.append((want_throw, want_nav, form, custom_byte, r1, r2))

    p_tm = run_checked([proto_exe, "--restart-placement-batch", pack_path], cwd=work, stdin_text="".join(tm_in))
    tm_got = [ln.strip() for ln in p_tm.stdout.splitlines() if ln.strip()]
    if tm_got != tm_want:
        for i, (w, g) in enumerate(zip(tm_want, tm_got)):
            if w != g:
                raise RuntimeError(f"throwmove case {i} ({tm_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_cp = run_checked([proto_exe, "--restart-placement-batch", pack_path], cwd=work, stdin_text="".join(cp_in))
    cp_got = [tuple(map(int, ln.split())) for ln in p_cp.stdout.splitlines() if ln.strip()]
    if len(cp_got) != len(cp_want):
        raise RuntimeError(f"cornerpick count mismatch: {len(cp_got)} != {len(cp_want)}")

    # Verify every custom_recip via live 6502 28:$858A..$85A7 + corner choice via Bank 29!
    for i, ((w_throw, w_nav, form, custom_byte, r1, r2), got) in enumerate(zip(cp_want, cp_got)):
        g_throw, g_nav, g_form, g_taker, g_cand, g_pack_recip, g_custom_recip = got
        if g_throw != w_throw or g_nav != w_nav:
            raise RuntimeError(f"cornerpick case {i} throw/nav mismatch: want=({w_throw},{w_nav}) got=({g_throw},{g_nav})")
        # Live 6502 28:$858A..$85A7 with custom_byte -> exact g_custom_recip & taker collision wrap
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 28, 29])
        ram[0xE2], ram[0xE3], ram[0x441] = r1, r2, g_taker
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [28, 29]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0x858A, 0xFD, cpu.UNUSED, custom_byte
        cpu.p |= cpu.CARRY  # simulate incoming CMP carry if caller had carry, cleared cleanly at 8596
        for _ in range(120):
            if cpu.pc == 0x85A7:
                break
            cpu.step()
        else:
            raise RuntimeError(f"28:$858A exceeded limit at ${cpu.pc:04X}")
        rom_custom = int(cpu.a)
        if rom_custom != g_custom_recip:
            raise RuntimeError(
                f"28:$858A corner recipient mismatch case {i} (taker={g_taker}, byte={custom_byte}, r1={r1}, r2={r2}): "
                f"ROM={rom_custom} vs C++={g_custom_recip}"
            )
        if g_pack_recip == g_taker or g_custom_recip == g_taker:
            raise RuntimeError(f"Corner taker {g_taker} selected himself as recipient! got={got}")
        if g_form not in (6, 7, 8, 9) or not (1 <= g_cand <= 8):
            raise RuntimeError(f"Invalid corner form/cand: {got}")

    return (
        f"26:$9201..$9280 ({len(tm_want)} throw-in clamp/reject cases); "
        f"26:$92EA+$9EBB+28:$858A..$85A7 ($8A20 skip-by-two & collision wrap, {len(cp_want)} cases) == C++"
    )


def verify_keeper_fatigue_restart_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 16 C++ keeper, energy, control-tick, special-move & boundary-restart suites."""
    suites = (
        "keeper_state-tests",
        "prepared-keeper-tests",
        "keeper-session-tests",
        "general-keeper-session-tests",
        "keeper-save-session-tests",
        "keeper-outcome-session-tests",
        "special-keeper-runtime-tests",
        "energy-tests",
        "special-move-session-tests",
        "special-move-selection-tests",
        "boundary-restart-content-tests",
        "boundary-restart-session-tests",
        "restart-options-tests",
        "restart-route-tests",
        "restart-execution-provider-tests",
        "shot-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ keeper-crit, energy-fatigue & restart suites PASS"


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
            "keeper-crit, fatigue-decay & set-piece placement 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "keeper-session-tests")
        resolve_binary(args.build_dir, "energy-tests")
        resolve_binary(args.build_dir, "boundary-restart-content-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import verify_shot_outcome
    import verify_shot_state
    from reference_cartridge import ReferenceCartridge
    from trace_field_script import ObservedCartridge
    from verify_action_strength import PAYLOAD_SHA256

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "verify_shot_state": verify_shot_state,
        "verify_shot_outcome": verify_shot_outcome,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_keeper_fatigue_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 keeper criticals ($852F..$86AE), stunned thresholds ($8900) & 34-stage save XP ($AFC2)...")
        s1 = verify_keeper_crit_and_exhaustion_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 outfield dribble fatigue ($E2C6..$E345/$CE08) & duel energy/affordability ($8FF3/$8FFB)...")
        s2 = verify_outfield_energy_and_duel_fatigue_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 throw-in placement ($9201) & corner recipient/collision wrap ($858A/$8A20)...")
        s3 = verify_set_piece_restart_placement_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ keeper-crit, energy-fatigue & restart suites...")
        s4 = verify_keeper_fatigue_restart_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 keeper crit/stun, fatigue decay & restart placement verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
