#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 39):
Extra-time / PK fatigue, stamina recovery & overtime clock transitions.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Extra-time & PK fatigue / weakened decay:
        - `26:$8FF3/$8FFB` 1.5x Misugi (0x20) vs standard stamina surcharge, zero
          clamp, weakened `$3A` propagation & skip-home-side carry vs `--energy-fatigue-batch`
        - `28:$84FF` / `26:$8F72` / `28:$828F` / `26:$9529` PK shootout duel fatigue
          (low/exhausted ET->PK stamina `0..300`, multi-keeper profiles, weakened
          `base>>4` thresholds, aim-vs-dive RNG) vs `--pk-shootout-batch pkduel`
  [2/4] Period stamina recovery & extra-time period transitions:
        - Full 22-slot `30:$D022` stamina recovery across `period = 0..3` (`1`=HT->2H
          `1/8` & Misugi `1/16`, `2`=2H->ET1 `1/4` & Misugi `1/8`, `0`/`3`=ET2 0
          recovery, away slots `11..21` unchanged, `28:$9F0E` max cap) vs
          `--period-stamina-batch`
        - `00:$8000` / `30:$CF4F` / `30:$D0D1` / `26:$95F5` `2H->ET1->ET2->PK`
          transitions & Misugi `$044D` checks vs `--et-subs-restart-batch etrecovery`
  [3/4] Overtime clock transitions, stoppage / added time & keeper recovery:
        - `30:$D128` 90-tick ET1/ET2 vs 180/210-tick regulation half clocks vs
          `--added-time-batch periodend`
        - `30:$D193..$D299` overtime clock countdown (`remaining` 90..0, `<30` warning
          cue `$CBF1 #$32`, `+12` added time `$CBB0 #$43`, `$DA98` period_end,
          `26:$9110` stoppage flags) & `30:$D235+$D263` keeper stun/penalty decay
          vs `--match-clock-batch` and `--keeper-recovery-batch`
  [4/4] 8 C++ energy, period, overtime clock, penalty & lifecycle regression suites.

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


def verify_et_pk_fatigue_and_duel_drain_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 26:$8FF3/$8FFB Misugi 1.5x & zero-clamp fatigue plus
    28:$84FF / 26:$8F72 / 28:$828F / 26:$9529 PK duel stamina & weakened edges."""
    verify_shot_state = rom_deps["verify_shot_state"]
    pk_mod = rom_deps["pk_mod"]
    cps = rom_deps["cps"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    atk_tables, _, _ = cps._unpack_pack_move_tables(pack_path.read_bytes())
    energy_cpu = verify_shot_state.cpu_for(prg)

    # 1a) 26:$8FF3/$8FFB duel energy fatigue across Misugi (0x20) vs normal/boss types
    dm_in: List[str] = []
    dm_want: List[Tuple[int, ...]] = []
    for ptype in (1, 10, 17, 20, 32, 33, 34):
        for act in (0, 1, 2, 3):
            for sub_val in (0, 1, 3):
                if sub_val >= len(atk_tables[act]) // 4:
                    continue
                raw_cost = atk_tables[act][4 * sub_val + 2] | ((atk_tables[act][4 * sub_val + 3] & 3) << 8)
                for stam, cost, side, skip, in_carry in (
                    (0, raw_cost, 0, 0, 0),
                    (max(0, raw_cost - 1), raw_cost, 0, 0, 0),
                    (raw_cost, raw_cost, 0, 0, 0),
                    (179, 120, 0, 0, 0),   # Misugi 1.5x surcharge (180 > 179)
                    (180, 120, 0, 0, 0),   # Misugi exact boundary
                    (250, 120, 0, 1, 1),   # skip_home_side forwards carry
                    (60, 120, 11, 0, 0),   # away weakened clamp
                ):
                    energy_cpu.memory[0x34:0x36] = [0, 3]
                    energy_cpu.memory[0x300:0x303] = [ptype, stam & 255, stam >> 8]
                    energy_cpu.memory[0x43F:0x441] = [cost & 255, cost >> 8]
                    for addr, val in ((0x5FB, side), (0x43B, act), (0x43C, sub_val), (0x3A, 255)):
                        energy_cpu.memory[addr] = val
                    verify_shot_state.run(energy_cpu, 0x8FF3 if skip else 0x8FFB, carry=in_carry)
                    out_stam = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
                    out_cost = int(energy_cpu.memory[0x43F]) | (int(energy_cpu.memory[0x440]) << 8)
                    weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0
                    carry_out = int(energy_cpu.p & 1)
                    aff = 1 if (skip or stam >= raw_cost) else 0
                    dm_in.append(f"duelmenu {ptype} {stam} {cost} {side} {act} {sub_val} {skip} {in_carry}\n")
                    dm_want.append((out_stam, out_cost, weak, carry_out, aff))

    p_dm = run_checked([proto_exe, "--energy-fatigue-batch", pack_path], cwd=work, stdin_text="".join(dm_in))
    dm_got = [tuple(map(int, ln.split())) for ln in p_dm.stdout.splitlines() if ln.strip()]
    if dm_got != dm_want:
        for i, (w, g) in enumerate(zip(dm_want, dm_got)):
            if w != g:
                raise RuntimeError(f"duelmenu {i} ({dm_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 1b) PK shootout fatigue & weakened keeper/kicker parity (`28:$84FF` -> `26:$8F72` -> `28:$828F` -> `26:$9529`)
    # Exercises exhausted ET->PK staminas (0, 1, 20, 80, 300) across multiple stages & keepers
    pk_cases = [
        # stage, side, kid, kt, ks, kl, gk_id, gkt, gks, gkl, h_act, sr1, sr2, ar1, ar2, cr1, cr2, ktm, kpn, d62b
        (0, 0, 9, 1, 0, 12, 11, 20, 0, 8, 7, 10, 40, 30, 80, 120, 140, 0, 0, 0),
        (6, 11, 20, 2, 25, 18, 0, 33, 15, 18, 9, 230, 10, 50, 100, 199, 250, 0, 0, 0),
        (14, 0, 9, 32, 90, 20, 11, 34, 80, 22, 8, 120, 0, 70, 160, 205, 100, 4, 25, 2),
        (24, 11, 19, 10, 300, 26, 0, 38, 300, 25, 7, 200, 20, 110, 190, 220, 249, 0, 50, 1),
        (33, 0, 1, 1, 1, 30, 11, 64, 1, 30, 9, 15, 20, 15, 210, 244, 248, 8, 79, 0),
        (33, 11, 16, 32, 400, 32, 0, 33, 400, 30, 8, 85, 0, 20, 140, 10, 50, 0, 0, 0),
    ]
    pk_in: List[str] = []
    pk_want: List[Tuple[int, ...]] = []
    for sp in pk_cases:
        (stage, side, kid, kt, ks, kl, gk_id, gkt, gks, gkl, h_act,
         sr1, sr2, ar1, ar2, cr1, cr2, ktm, kpn, d62b) = sp
        m_act, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 28, 0x84FF,
            {0x5FB: side, 0x43B: h_act, 0x43D: h_act},
            e2=sr1, e3=sr2,
        )
        atk_act = int(m_act[0x43B])
        def_act = int(m_act[0x43D])
        krec = 0x300 + 12 * kid
        m_a, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 26, 0x8F72,
            {0x5FB: side, 0x441: kid, 0x43B: atk_act,
             krec: kt, krec + 1: ks & 255, krec + 2: ks >> 8, krec + 3: kl},
            e2=ar1, e3=ar2,
        )
        apow = int(m_a[0x61C]) | (int(m_a[0x61D]) << 8)
        astam_out = int(m_a[krec + 1]) | (int(m_a[krec + 2]) << 8)
        aweak = 1 if (int(m_a[0x3A]) & 128) else 0
        grec = 0x300 + 12 * gk_id
        m_k, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 28, 0x828F,
            {0x2B: stage + 3, 0x5FB: side, 0x43D: def_act, 0x43E: 0,
             grec: gkt, grec + 1: gks & 255, grec + 2: gks >> 8, grec + 3: gkl},
        )
        kbase = int(m_k[0x32]) | (int(m_k[0x33]) << 8)
        keff = int(m_k[0x445])
        kcost = int(m_k[0x43F]) | (int(m_k[0x440]) << 8)
        m_c, _, met_c = pk_mod._run_rom_sub(
            prg, rom_deps, 26, 0x9529,
            {0x5FB: side, 0x43B: atk_act, 0x43D: def_act, 0x43E: 0, 0x621: 5, 0x62B: d62b, 0x612: 254,
             0x32: kbase & 255, 0x33: kbase >> 8, 0x61C: apow & 255, 0x61D: apow >> 8,
             grec + 5: ktm, grec + 7: kpn},
            e2=cr1, e3=cr2,
        )
        pk_in.append(f"pkduel {' '.join(map(str, sp[1:]))} 0 {stage}\n")
        pk_want.append((
            atk_act, def_act, astam_out, aweak, apow, kbase, keff, kcost,
            int(m_c[0x71]), int(m_c[0x43E]), int(met_c["cmp_score"]), int(m_c[0x612]),
        ))

    p_pk = run_checked([proto_exe, "--pk-shootout-batch", pack_path], cwd=work, stdin_text="".join(pk_in))
    pk_got = [tuple(map(int, ln.split())) for ln in p_pk.stdout.splitlines() if ln.strip()]
    if pk_got != pk_want:
        for i, (w, g) in enumerate(zip(pk_want, pk_got)):
            if w != g:
                raise RuntimeError(f"pkduel {i} mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$8FF3/$8FFB ({len(dm_want)} duel fatigue); "
        f"28:$84FF/26:$8F72/$9529 ({len(pk_want)} PK low-stamina/keeper edges) == C++"
    )


def verify_period_stamina_recovery_and_et_transitions_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify full 22-slot 30:$D022 period stamina recovery (periods 0..3) and
    00:$8000 / 30:$CF4F / 30:$D0D1 / 26:$95F5 2H->ET1->ET2->PK transitions."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    rng = random.Random(0xD022E701)
    ps_in: List[str] = []
    ps_want: List[Tuple[int, ...]] = []

    for period in (0, 1, 2, 3):
        for case_idx in range(12):
            ram = bytearray(2048)
            ram[0x22:0x26] = bytes([0, 7, 26, 27])
            ram[0x27] = period
            ram[0x1FE:0x200] = bytes([255, 1])
            roster_fields: List[int] = []
            for slot in range(22):
                if slot == 9 and case_idx % 2 == 0:
                    ptype = 32  # Misugi 0x20
                elif slot in (0, 11):
                    ptype = (20, 33, 34)[(case_idx + slot) % 3]
                else:
                    ptype = 1 + ((slot * 3 + case_idx) % 34)
                lvl = (case_idx * 5 + slot * 2) % 45
                stam = 0 if (case_idx == 0) else (1200 if case_idx == 1 else rng.randrange(900))
                b = 0x300 + 12 * slot
                ram[b], ram[b + 1], ram[b + 2], ram[b + 3] = ptype, stam & 255, stam >> 8, lvl
                roster_fields.extend((ptype, lvl, stam))

            mem = ObservedCartridge(prg, bytes(ram), None, set())
            mem.registers[6:8] = [26, 27]
            mem.select = 7
            cpu = MPU(memory=mem)
            cpu.pc, cpu.sp, cpu.p = 0xD022, 0xFD, cpu.UNUSED
            for _ in range(100_000):
                if cpu.pc == 0x0200:
                    break
                if cpu.pc < 0x8000:
                    raise RuntimeError(f"30:$D022 left PRG at ${cpu.pc:04X}")
                cpu.step()
            else:
                raise RuntimeError("30:$D022 exceeded bound")

            after22 = tuple(mem[0x301 + 12 * s] | (mem[0x302 + 12 * s] << 8) for s in range(22))
            ps_in.append(f"{period} " + " ".join(map(str, roster_fields)) + "\n")
            ps_want.append(after22)

    p_ps = run_checked([proto_exe, "--period-stamina-batch", pack_path], cwd=work, stdin_text="".join(ps_in))
    ps_got = [tuple(map(int, ln.split())) for ln in p_ps.stdout.splitlines() if ln.strip()]
    if ps_got != ps_want:
        for i, (w, g) in enumerate(zip(ps_want, ps_got)):
            if w != g:
                raise RuntimeError(f"periodstamina {i} mismatch:\n  ROM={w}\n  C++={g}")

    # 2b) ET1 -> ET2 -> PK transitions & Misugi $044D / $CF4F reset via --et-subs-restart-batch etrecovery
    def rom_stamina_slot5_9(period_val: int, sb: int) -> Tuple[int, int]:
        if period_val not in (1, 2):
            return sb, sb
        sraw = bytearray(2048)
        sraw[0x22:0x26] = bytes([0, 7, 26, 27])
        sraw[0x27] = period_val
        sraw[0x1FE:0x200] = bytes([255, 1])
        for pid in range(11):
            b = 0x300 + 12 * pid
            ptype = 32 if pid == 9 else (1 if pid == 10 else pid + 2)
            sraw[b], sraw[b + 1], sraw[b + 2], sraw[b + 3] = ptype, sb & 255, sb >> 8, 5
        smem = ObservedCartridge(prg, bytes(sraw), None, set())
        smem.registers[6:8] = [26, 27]
        smem.select = 7
        scpu = MPU(memory=smem)
        scpu.pc, scpu.sp, scpu.p = 0xD022, 0xFD, scpu.UNUSED
        for _ in range(100_000):
            if scpu.pc == 0x0200:
                break
            scpu.step()
        return (
            smem[0x301 + 12 * 5] | (smem[0x302 + 12 * 5] << 8),
            smem[0x301 + 12 * 9] | (smem[0x302 + 12 * 9] << 8),
        )

    def rom_misugi_44d(stam9: int, m44d_in: int) -> int:
        mraw = bytearray(2048)
        mraw[0x22:0x26] = bytes([0, 7, 26, 27])
        mraw[0x2A] = 2
        mraw[0x044D] = m44d_in
        mraw[0x1FE:0x200] = bytes([255, 1])
        for pid in range(11):
            b = 0x300 + 12 * pid
            mraw[b] = 32 if pid == 9 else (pid + 1)
            if pid == 9:
                mraw[b + 1], mraw[b + 2] = stam9 & 255, stam9 >> 8
        mmem = ObservedCartridge(prg, bytes(mraw), None, set())
        mmem.registers[6:8] = [26, 27]
        mmem.select = 7
        mcpu = MPU(memory=mmem)
        mcpu.pc, mcpu.sp, mcpu.p = 0xD0D1, 0xFD, mcpu.UNUSED
        for _ in range(5000):
            if mcpu.pc == 0x0200:
                break
            mcpu.step()
        return int(mmem[0x044D])

    et_specs = [
        # stage, opp_team, period, hg, ag, open_side, pk_rand, stam_base, status_in, gk_s, gk_p, sfl, m44d
        (0, 3, 1, 1, 1, 0, 0, 50, 4, 2, 15, 0, 0),       # Stage 1 tied 2H -> ET1 (90 ticks, 1/4 & 1/8)
        (8, 11, 1, 2, 2, 11, 128, 50, 3, 1, 10, 0, 0),   # Stage 9 tied 2H -> immediate PK
        (13, 16, 1, 0, 0, 0, 0, 120, 6, 4, 30, 128, 1),  # Stage 14 tied 2H -> ET1, m44d 1->0
        (22, 25, 1, 1, 1, 0, 0, 200, 0, 0, 0, 0, 0),     # Stage 23 draw rule -> finish_match
        (28, 31, 2, 2, 2, 11, 0, 40, 5, 3, 20, 128, 0),  # Stage 29 ET1 -> ET2 (0 recovery! 90 ticks)
        (32, 35, 3, 1, 1, 0, 0, 300, 0, 0, 0, 0, 0),     # Stage 33 ET2 draw -> advance_after_draw
        (33, 36, 3, 3, 3, 11, 129, 300, 0, 0, 0, 0, 0),  # Stage 34 Final ET2 draw -> PK (first=11)
        (33, 36, 3, 3, 3, 0, 0, 300, 0, 0, 0, 0, 0),     # Stage 34 Final ET2 draw -> PK (first=0)
    ]
    et_in: List[str] = []
    et_want: List[Tuple[int, ...]] = []
    for stage, opp_team, period, hg, ag, open_side, pk_rand, sb, st_in, gk_s, gk_p, sfl, m44d in et_specs:
        lraw = bytearray(2048)
        lraw[0x22:0x26] = bytes([0, 7, 0, 2])
        lraw[0x26], lraw[0x27], lraw[0x28], lraw[0x29] = stage, period, hg, ag
        lraw[0x2B], lraw[0x44F], lraw[0xE2] = opp_team, open_side, pk_rand
        lmem = PeriodCartridge(prg, bytes(lraw), None, set())
        lmem.select, lmem.registers[6:8] = 7, [0, 2]
        lcpu = MPU(memory=lmem)
        lcpu.pc, lcpu.sp, lcpu.p = 0x8000, 0x50, lcpu.UNUSED
        row = None
        for _ in range(400):
            bpc = (lmem.bank_at(lcpu.pc), lcpu.pc)
            if bpc in ((30, 0xD022), (0, 0x8017)):
                next_period = int(lmem[0x27])
                if next_period == 4:
                    praw = bytearray(2048)
                    praw[0x22:0x26] = bytes([0, 7, 26, 27])
                    praw[0xE2] = pk_rand
                    pmem = ObservedCartridge(prg, bytes(praw), None, set())
                    pmem.select, pmem.registers[6:8] = 7, [26, 27]
                    pcpu = MPU(memory=pmem)
                    pcpu.pc, pcpu.sp, pcpu.p, pcpu.a = 0x95F5, 0xFD, pcpu.UNUSED, 0
                    while pcpu.pc != 0x9602:
                        pcpu.step()
                    row = (1, 255, 0, 255, 0, 255, 255, int(pmem[0x05FB]), 0, 0, 1, 1, 0)
                    break
                craw = bytearray(2048)
                craw[0x22:0x26] = bytes([0, 7, 26, 27])
                craw[0x27], craw[0x2B], craw[0x44F] = next_period, opp_team, open_side
                cmem = PeriodCartridge(prg, bytes(craw), None, set())
                cmem.select, cmem.registers[6:8] = 7, [26, 27]
                ccpu = MPU(memory=cmem)
                ccpu.pc, ccpu.sp, ccpu.p = 0xD128, 0x50, ccpu.UNUSED
                for _ in range(10_000):
                    if (cmem.bank_at(ccpu.pc), ccpu.pc) == (30, 0xDAC7):
                        next_clk = cmem[0x5F7] | (cmem[0x5F8] << 8)
                        next_side = int(cmem[0x5FB])
                        break
                    ccpu.step()
                else:
                    raise RuntimeError("30:$D128 clock trace bound")
                rec_idx = 1 if next_period == 1 else (2 if next_period == 2 else 0)
                s5, s9 = rom_stamina_slot5_9(rec_idx, sb)
                post_m44d = rom_misugi_44d(s9, m44d)
                row = (0, next_period, next_clk, next_side, rec_idx, 255, 255, 255, s5, s9, 1, 1, post_m44d)
                break
            if bpc == (0, 0x8206):
                row = (2, 255, 0, 255, 0, 0, None, 255, 0, 0, 1, 1, 0)
                break
            if bpc in ((0, 0x81E6), (0, 0x81D1)):
                outc = 1 if ag > hg else 2
                row = (2, 255, 0, 255, 0, outc, None, 255, 0, 0, 1, 1, 0)
                break
            lcpu.step()
        if row is None:
            raise RuntimeError(f"00:$8000 bound on stage={stage} period={period}")
        et_in.append(f"etrecovery {stage} {opp_team} {period} {hg} {ag} {open_side} {pk_rand} {sb} {st_in} {gk_s} {gk_p} {sfl} {m44d}\n")
        et_want.append(row)

    p_et = run_checked([proto_exe, "--et-subs-restart-batch", pack_path], cwd=work, stdin_text="".join(et_in))
    et_got = [tuple(map(int, ln.split())) for ln in p_et.stdout.splitlines() if ln.strip()]
    if len(et_got) != len(et_want):
        raise RuntimeError(f"etrecovery count mismatch: {len(et_got)} != {len(et_want)}")
    for i, (w, g) in enumerate(zip(et_want, et_got)):
        if w[6] is None:
            if g[:6] != w[:6] or g[7:] != w[7:] or g[6] == 255:
                raise RuntimeError(f"etrecovery {i} mismatch: ROM={w} vs C++={g}")
        elif g != w:
            raise RuntimeError(f"etrecovery {i} mismatch: ROM={w} vs C++={g}")

    return (
        f"30:$D022 full 22-slot recovery ({len(ps_want)} cases); "
        f"00:$8000/30:$CF4F/26:$95F5 ET1/ET2/PK transitions ({len(et_want)} cases) == C++"
    )


def verify_overtime_clock_and_keeper_recovery_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 30:$D128 overtime 90-tick clock budgets, 30:$D193 warning (<30) /
    added-time (+12) / overflow period_end transitions, and 30:$D235+$D263 recovery."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 3a) Overtime & regulation period clocks (`30:$D128` via `--added-time-batch periodend`)
    pe_specs = [
        (0, 1, 1, 0, 3, 0, 0),    # 1H -> 2H (180)
        (0, 1, 1, 14, 17, 11, 0), # 1H -> 2H stage 14 (210)
        (1, 2, 2, 14, 17, 0, 0),  # 2H tied -> ET1 (90)
        (2, 0, 0, 14, 17, 11, 0), # ET1 -> ET2 (90)
        (2, 3, 1, 28, 31, 0, 0),  # ET1 non-tied -> ET2 (90)
        (3, 2, 2, 33, 36, 0, 128),# ET2 tied -> PK
    ]
    pe_in = "".join(f"periodend {' '.join(map(str, s))}\n" for s in pe_specs)
    p_pe = run_checked([proto_exe, "--added-time-batch", pack_path], cwd=work, stdin_text=pe_in)
    pe_got = [tuple(map(int, ln.split())) for ln in p_pe.stdout.splitlines() if ln.strip()]
    for idx, (per, hg, ag, stage, opp, oside, pk_r) in enumerate(pe_specs):
        lraw = bytearray(2048)
        lraw[0x22:0x26] = bytes([0, 7, 0, 2])
        lraw[0x26], lraw[0x27], lraw[0x28], lraw[0x29] = stage, per, hg, ag
        lraw[0x2B], lraw[0x44F], lraw[0xE2] = opp, oside, pk_r
        lmem = PeriodCartridge(prg, bytes(lraw), None, set())
        lmem.select, lmem.registers[6:8] = 7, [0, 2]
        lcpu = MPU(memory=lmem)
        lcpu.pc, lcpu.sp, lcpu.p = 0x8000, 0x50, lcpu.UNUSED
        want_act = want_nxt = want_clk = None
        for _ in range(400):
            bpc = (lmem.bank_at(lcpu.pc), lcpu.pc)
            if bpc in ((30, 0xD022), (0, 0x8017)):
                nxt_p = int(lmem[0x27])
                if nxt_p == 4:
                    want_act, want_nxt, want_clk = 1, 255, 0
                    break
                craw = bytearray(2048)
                craw[0x22:0x26] = bytes([0, 7, 26, 27])
                craw[0x27], craw[0x2B], craw[0x44F] = nxt_p, opp, oside
                cmem = PeriodCartridge(prg, bytes(craw), None, set())
                cmem.select, cmem.registers[6:8] = 7, [26, 27]
                ccpu = MPU(memory=cmem)
                ccpu.pc, ccpu.sp, ccpu.p = 0xD128, 0x50, ccpu.UNUSED
                for _ in range(10_000):
                    if (cmem.bank_at(ccpu.pc), ccpu.pc) == (30, 0xDAC7):
                        want_act = 0
                        want_nxt = nxt_p
                        want_clk = cmem[0x5F7] | (cmem[0x5F8] << 8)
                        break
                    ccpu.step()
                break
            lcpu.step()
        g = pe_got[idx]
        if (g[0], g[1], g[2]) != (want_act, want_nxt, want_clk):
            raise RuntimeError(f"periodend {idx} mismatch: ROM={(want_act, want_nxt, want_clk)} vs C++={g[:3]}")

    # 3b) Overtime clock transitions (90 -> 30 warning -> 0 +12 added time -> period_end) + keeper stun decay
    clk_cases = [
        # rem, ex, flags, sflags, bmode, elapsed, r1
        (90, 0, 0, 0, 0, 1, 50),     # ET1/ET2 opening tick 90 -> 89
        (31, 0, 0, 0, 0, 1, 50),     # Warning cue edge 31 -> 30 (<31?)
        (30, 0, 0, 0, 0, 1, 50),     # Warning cue 30 -> 29 ($CBF1 #$32)
        (18, 4, 0, 0, 0, 18, 120),   # Corner 18 ticks drains remaining to 0 -> added_time (+12)
        (10, 0, 0, 0, 0, 10, 200),   # Throw-in 10 ticks, ex=0 -> period_end ($DA98)
        (1, 5, 128, 192, 128, 1, 0), # Stoppage 1 -> 0, flags=128, r1=0 -> added_time (+12)
        (0, 6, 128, 128, 1, 12, 10), # Added time drain 6 -> 0 (r1=10 > 0) -> period_end ($DA98)
        (0, 12, 0, 64, 5, 1, 5),     # Added time continue: 12 -> 11, r1=5 <= 12 -> cont=1
    ]
    clk_in: List[str] = []
    clk_want: List[Tuple[int, ...]] = []
    rec_in: List[str] = []
    rec_want: List[Tuple[int, ...]] = []
    for idx, (rem, ex, fl, sf, bm, el, r1) in enumerate(clk_cases):
        k0_s, k0_p, k0_d = (3, 79, 4) if idx % 2 == 0 else (1, 26, 1)
        k1_s, k1_p, k1_d = (0, 10, 0) if idx % 2 == 0 else (2, 50, 3)
        sh_f, sh_t = (128, 4) if idx % 2 == 0 else (0, 0)

        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5F7:0x5F9] = rem.to_bytes(2, "little")
        ram[0x5F9], ram[0x63E], ram[0x615], ram[0x62D], ram[0xE2] = ex, fl, sf, bm, r1
        ram[0x449], ram[0x44A] = sh_f, sh_t
        ram[0x30A], ram[0x307], ram[0x306] = k0_s, k0_p, k0_d
        ram[0x38E], ram[0x38B], ram[0x38A] = k1_s, k1_p, k1_d
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0xD193, 0xFD, cpu.UNUSED, el
        req_disp = req_warn = cont = 0
        for _ in range(5000):
            if cpu.pc == 0x0200:
                break
            if cpu.pc == 0xEF7F:
                req_disp = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xCBF1:
                if cpu.a == 0x32:
                    req_warn = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xCBB0:
                if cpu.a == 0x43:
                    cont = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xE233:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xDA98:
                cont = 2
                break
            cpu.step()

        clk_in.append(f"{rem} {ex} {fl} {sf} {bm} {el} {r1}\n")
        clk_want.append((
            m[0x5F7] | (m[0x5F8] << 8), m[0x5F9], m[0x63E], m[0x615], m[0x62D],
            cont, req_disp, req_warn,
        ))
        rec_in.append(f"{k0_s} {k0_p} {k0_d} {k1_s} {k1_p} {k1_d} {sh_f} {sh_t} {el}\n")
        rec_want.append((m[0x30A], m[0x307], m[0x306], m[0x38E], m[0x38B], m[0x38A], m[0x449], m[0x44A]))

    p_clk = run_checked([proto_exe, "--match-clock-batch"], cwd=work, stdin_text="".join(clk_in))
    clk_got = [tuple(map(int, ln.split())) for ln in p_clk.stdout.splitlines() if ln.strip()]
    if clk_got != clk_want:
        for i, (w, g) in enumerate(zip(clk_want, clk_got)):
            if w != g:
                raise RuntimeError(f"clockstep {i} ({clk_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_rec = run_checked([proto_exe, "--keeper-recovery-batch"], cwd=work, stdin_text="".join(rec_in))
    rec_got = [tuple(map(int, ln.split())) for ln in p_rec.stdout.splitlines() if ln.strip()]
    if rec_got != rec_want:
        for i, (w, g) in enumerate(zip(rec_want, rec_got)):
            if w != g:
                raise RuntimeError(f"keeperrecovery {i} ({rec_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"30:$D128 overtime 90-tick clocks ({len(pe_specs)}); "
        f"30:$D193/$D235/$D263 overtime clock/warning/added-time/recovery ({len(clk_want)}) == C++"
    )


def verify_et_pk_fatigue_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Run 8 compiled C++ energy, period, clock, penalty & lifecycle suites."""
    suites = (
        "energy-tests",
        "period-session-tests",
        "classic-period-runtime-tests",
        "attack-clock-tests",
        "classic-original-penalty-session-tests",
        "original-penalty-runtime-tests",
        "keeper-outcome-session-tests",
        "classic-lifecycle-runtime-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ ET/PK fatigue, period & overtime clock suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    args = parser.parse_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested; ET/PK fatigue & overtime clock 6502 parity skipped cleanly.")
        return 0

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()
    build_dir = args.build_dir if args.build_dir is not None else resolve_default_build_dir(ROOT)
    if not build_dir.is_absolute():
        build_dir = (ROOT / build_dir).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); ET/PK fatigue & overtime clock skipped cleanly.")
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        resolve_binary(build_dir, "captain-prototype")
        resolve_binary(build_dir, "period-session-tests")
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
    from trace_period_restart_original import PeriodCartridge
    import check_passwords_and_specials_original as cps
    import check_pk_shootout_order_dive_and_sudden_death_original as pk_mod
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
        "PeriodCartridge": PeriodCartridge,
        "cps": cps,
        "pk_mod": pk_mod,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_et_pk_fatigue_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 ET/PK duel fatigue (26:$8FF3/$8FFB, Misugi 1.5x) & PK duel thresholds...")
        s1 = verify_et_pk_fatigue_and_duel_drain_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 full 22-slot 30:$D022 period stamina recovery & ET1/ET2/PK transitions...")
        s2 = verify_period_stamina_recovery_and_et_transitions_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 overtime 90-tick clock budgets, added-time, warning cue & keeper recovery...")
        s3 = verify_overtime_clock_and_keeper_recovery_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 8 C++ ET/PK fatigue, period & overtime clock suites...")
        s4 = verify_et_pk_fatigue_cpp_matrix(build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 ET/PK fatigue & overtime clock parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
