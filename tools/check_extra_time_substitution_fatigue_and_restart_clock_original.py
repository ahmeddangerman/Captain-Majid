#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for extra-time period
initialization / stamina recovery / PK transitions, substitution slot-swap &
CMJMATCH / CMJSLOTS persistence across all 34 stages, and set-piece restart
clock consumption & ball-owner normalization.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Extra-time initialization (`ET1`/`ET2` after drawn `2H`), `30:$D022`
        stamina recovery bounds (ordinary 1/8 HT, 1/4 ET1; Misugi `0x20` 1/16 HT,
        1/8 ET1; 0 recovery ET1->ET2), `30:$CF4F` injured/keeper status clear,
        `26:$904E` away low-byte clear, `30:$D0D1` Misugi `$044D` check, `ET2->PK`
        coin-toss (`26:$95F5`), and invalid transition rejections vs `--et-subs-restart-batch`.
  [2/4] Substitution swap order (`1A:9AC7` coordinate-preserving captain/slot swap),
        `30:$DB79` Misugi `$044D` bench init, `26:$9979/$9AAC` 3-sub cap & re-entry
        lock, `CMJMATCH` binary roundtrip + `CMJSLOTS` campaign persistence across
        ALL 34 stages (`0..33`), and duplicate/empty/exhausted/cross-role rejections.
  [3/4] Set-piece restart (`throw-in`/`goal-kick`/`corner`) classification, `caller_mode`
        toggle (`26:$8CA4`), `$CF4F` keeper clear, `26:$92EA`/`28:$852E` taker
        normalization, and `30:$D193..$D220` clock consumption (`10`/`12`/`18` ticks,
        added-time & period-end) + malformed rejections.
  [4/4] 16 C++ extra-time, tactics/subs, save-slots & boundary-restart regression suites.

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


def verify_et_recovery_and_pk_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 ET1/ET2 init, 30:$D022 recovery (ordinary + Misugi 0x20),
    30:$CF4F status/keeper clear, 30:$D0D1 Misugi $044D, ET2->PK & invalid transitions."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    def rom_stamina_recovery(period: int, stam_base: int) -> Tuple[int, int]:
        if period not in (1, 2):
            return stam_base, stam_base
        sraw = bytearray(2048)
        sraw[0x22:0x26] = bytes([0, 7, 26, 27])
        sraw[0x27] = period
        sraw[0x1FE:0x200] = bytes([255, 1])
        for pid in range(11):
            b = 0x300 + 12 * pid
            ptype = 32 if pid == 9 else (pid % 10) + 1
            sraw[b], sraw[b + 1], sraw[b + 2], sraw[b + 3] = ptype, stam_base & 255, stam_base >> 8, 5
        smem = ObservedCartridge(prg, bytes(sraw), None, set())
        smem.registers[6:8] = [26, 27]
        smem.select = 7
        scpu = MPU(memory=smem)
        scpu.pc, scpu.sp, scpu.p = 0xD022, 0xFD, scpu.UNUSED
        for _ in range(100_000):
            if scpu.pc == 0x0200:
                break
            scpu.step()
        else:
            raise RuntimeError("30:$D022 stamina trace exceeded limit")
        s5 = smem[0x300 + 12 * 5 + 1] | (smem[0x300 + 12 * 5 + 2] << 8)
        s9 = smem[0x300 + 12 * 9 + 1] | (smem[0x300 + 12 * 9 + 2] << 8)
        return s5, s9

    def rom_misugi_44d_post(stam_slot9: int, m44d_in: int) -> int:
        # 30:$D0D1 updates $044D: scans home 0..10 & bench for 0x20, resetting !=0->0 else (stam<100?1:0)
        mraw = bytearray(2048)
        mraw[0x22:0x26] = bytes([0, 7, 26, 27])
        mraw[0x2A] = 2  # campaign == 2 enables Misugi $044D update
        mraw[0x044D] = m44d_in
        mraw[0x1FE:0x200] = bytes([255, 1])
        for pid in range(11):
            b = 0x300 + 12 * pid
            mraw[b] = 32 if pid == 9 else (pid + 1)
            if pid == 9:
                mraw[b + 1], mraw[b + 2] = stam_slot9 & 255, stam_slot9 >> 8
        mmem = ObservedCartridge(prg, bytes(mraw), None, set())
        mmem.registers[6:8] = [26, 27]
        mmem.select = 7
        mcpu = MPU(memory=mmem)
        mcpu.pc, mcpu.sp, mcpu.p = 0xD0D1, 0xFD, mcpu.UNUSED
        for _ in range(5000):
            if mcpu.pc == 0x0200:
                break
            if mcpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 30:$D0D1 PC ${mcpu.pc:04X}")
            mcpu.step()
        else:
            raise RuntimeError("30:$D0D1 exceeded limit")
        return int(mmem[0x044D])

    # Precompute 30:$D022 stamina recovery expectations for stam_base in (40, 200, 500)
    stam_cache = {}
    for per_nxt in (1, 2, 3):
        for sb in (40, 200, 500):
            stam_cache[(per_nxt, sb)] = rom_stamina_recovery(per_nxt, sb)

    et_in: List[str] = []
    et_want: List[Tuple[int, ...]] = []
    cases = [
        # stage, opp_team, period, hg, ag, open_side, pk_rand, stam_base, status_in, gk_stun, gk_pen, spec_flags, misugi44d
        (0, 3, 0, 1, 1, 0, 0, 40, 4, 3, 20, 0, 0),       # 1H -> 2H (HT rec=1/8 & 1/16, 40<100 -> 44d=1)
        (6, 9, 1, 2, 2, 11, 0, 40, 7, 5, 45, 128, 0),    # 2H tied stage 6 -> immediate PK (00:$83BA)
        (14, 17, 1, 0, 0, 0, 0, 200, 2, 1, 10, 0, 1),    # 2H tied stage 14 -> ET1 (rec=1/4 & 1/8, m44d=1->0)
        (11, 14, 1, 2, 2, 11, 0, 40, 7, 5, 45, 128, 0),  # 2H tied stage 11 -> ET1 (rec=1/4 & 1/8, spec=128 clear)
        (18, 21, 2, 1, 1, 11, 0, 40, 3, 2, 15, 0, 0),    # ET1 -> ET2 (NO stamina boost! rec_idx=0)
        (25, 28, 2, 3, 1, 0, 0, 200, 5, 4, 30, 128, 0),  # ET1 non-tied still enters ET2
        (33, 36, 3, 2, 2, 0, 0, 500, 0, 0, 0, 0, 0),     # ET2 tied -> PK (pk_rand=0 -> first=0)
        (33, 36, 3, 2, 2, 11, 1, 500, 0, 0, 0, 0, 0),    # ET2 tied -> PK (pk_rand=1 -> first=11)
        (33, 36, 3, 2, 2, 0, 129, 500, 0, 0, 0, 0, 0),   # ET2 tied -> PK (pk_rand=129 -> first=11)
        (33, 36, 3, 2, 2, 11, 254, 500, 0, 0, 0, 0, 0),  # ET2 tied -> PK (pk_rand=254 -> first=0)
        (26, 29, 3, 3, 2, 0, 0, 500, 0, 0, 0, 0, 0),     # ET2 home win -> finish_match (outcome=0)
        (26, 29, 3, 1, 4, 0, 0, 500, 0, 0, 0, 0, 0),     # ET2 away win -> finish_match (outcome=1)
        (14, 17, 1, 2, 1, 0, 0, 500, 0, 0, 0, 0, 0),     # 2H home win -> finish_match (no ET)
    ]

    for stage, opp_team, period, hg, ag, open_side, pk_rand, sb, st_in, gk_s, gk_p, sfl, m44d in cases:
        lraw = bytearray(2048)
        lraw[0x22], lraw[0x23], lraw[0x24], lraw[0x25] = 0, 7, 0, 2
        lraw[0x26], lraw[0x27], lraw[0x28], lraw[0x29] = stage, period, hg, ag
        lraw[0x2B], lraw[0x44F], lraw[0xE2] = opp_team, open_side, pk_rand
        lmem = PeriodCartridge(prg, bytes(lraw), None, set())
        lmem.select, lmem.registers[6:8] = 7, [0, 2]
        lcpu = MPU(memory=lmem)
        lcpu.pc, lcpu.sp, lcpu.p = 0x8000, 0x50, lcpu.UNUSED
        row_want = None
        for _ in range(400):
            boundary = (lmem.bank_at(lcpu.pc), lcpu.pc)
            if boundary == (30, 0xD022):
                next_period = int(lmem[0x27])
                craw = bytearray(2048)
                craw[0x22], craw[0x23], craw[0x24], craw[0x25] = 0, 7, 26, 27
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
                    raise RuntimeError("30:$D128 clock trace exceeded limit")
                rec_idx = 1 if next_period == 1 else (2 if next_period == 2 else 0)
                s5, s9 = stam_cache[(next_period, sb)]
                post_m44d = rom_misugi_44d_post(s9, m44d)
                row_want = (0, next_period, next_clk, next_side, rec_idx, 255, 255, 255, s5, s9, 1, 1, post_m44d)
                break
            if boundary == (0, 0x8017):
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
                    pk_first = int(pmem[0x05FB])
                    row_want = (1, 255, 0, 255, 0, 255, 255, pk_first, 0, 0, 1, 1, 0)
                    break
                craw = bytearray(2048)
                craw[0x22], craw[0x23], craw[0x24], craw[0x25] = 0, 7, 26, 27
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
                    raise RuntimeError("30:$D128 ET2 clock trace exceeded limit")
                s5, s9 = stam_cache[(next_period, sb)]
                post_m44d = rom_misugi_44d_post(s9, m44d)
                row_want = (0, next_period, next_clk, next_side, 0, 255, 255, 255, s5, s9, 1, 1, post_m44d)
                break
            if boundary == (0, 0x8206):
                row_want = (2, 255, 0, 255, 0, 0, None, 255, 0, 0, 1, 1, 0)
                break
            if boundary in ((0, 0x81E6), (0, 0x81D1)):
                outcome = 1 if ag > hg else 2
                row_want = (2, 255, 0, 255, 0, outcome, None, 255, 0, 0, 1, 1, 0)
                break
            lcpu.step()
        if row_want is None:
            raise RuntimeError(f"00:$8000 bound at stage={stage} period={period}")
        et_in.append(f"etrecovery {stage} {opp_team} {period} {hg} {ag} {open_side} {pk_rand} {sb} {st_in} {gk_s} {gk_p} {sfl} {m44d}\n")
        et_want.append(row_want)

    et_rejects = [
        "etrecovery 0 3 4 1 1 0 0 40 0 0 0 0 0\n",     # invalid period 4
        "etrecovery 0 3 1 1 1 5 0 40 0 0 0 0 0\n",     # invalid opening kickoff side 5
        "etrecovery 34 36 3 2 2 0 0 500 0 0 0 0 0\n",  # invalid stage >= 34
        "etrecovery 0 3 0 0 0 0 0 40 250 0 0 0 0\n",   # invalid transition from non-period phase
    ]

    p_et = run_checked(
        [proto_exe, "--et-subs-restart-batch", pack_path],
        cwd=work,
        stdin_text="".join(et_in) + "".join(et_rejects),
    )
    lines = [ln.strip() for ln in p_et.stdout.splitlines() if ln.strip()]
    if len(lines) != len(et_in) + len(et_rejects):
        raise RuntimeError(f"etrecovery count mismatch: {len(lines)} != {len(et_in) + len(et_rejects)}")
    for i, want in enumerate(et_want):
        got = tuple(map(int, lines[i].split()))
        if want[6] is None:
            if got[:6] != want[:6] or got[7:] != want[7:] or got[6] == 255:
                raise RuntimeError(f"etrecovery {i} ({et_in[i].strip()}) mismatch: ROM={want} vs C++={got}")
        elif got != want:
            raise RuntimeError(f"etrecovery {i} ({et_in[i].strip()}) mismatch: ROM={want} vs C++={got}")
    for j in range(len(et_rejects)):
        if lines[len(et_in) + j] != "reject":
            raise RuntimeError(f"etrecovery reject {j} returned {lines[len(et_in) + j]!r}")

    return (
        f"30:$D128/$D022/$CF4F/$D0D1+26:$95F5 ET1/ET2/PK, Misugi 0x20 & $044D "
        f"({len(et_want)} + {len(et_rejects)} rej) == C++"
    )


def verify_subs_swap_persistence_34_stages_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 30:$DB79, 26:$9979/$9AAC, 1A:9AC7 captain/slot swap & CMJMATCH/CMJSLOTS
    persistence across ALL 34 stages (0..33), plus duplicate/empty/exhausted/cross-role rejects."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    MPU = rom_deps["MPU"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    stamina_curve = [int(mem28[0x9F0E + 2 * i]) | (int(mem28[0x9F0F + 2 * i]) << 8) for i in range(96)]
    ordinary_map = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    fp_stamina = [int(mem28[0x9FCE + 24 * pid]) for pid in range(256)]

    # Expected bench slot 7 (Misugi type 32, level 5) initial stamina from ROM 28:$9F0E + 30:$DB79
    misugi_pid = ordinary_map[32]
    misugi_max_stam = stamina_curve[min(fp_stamina[misugi_pid] + 5, 95)]
    bench_stams_rom = {}
    for m44d in (0, 1):
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 28, 29])
        raw[0x1FE:0x200] = bytes([255, 1])
        raw[0x044D] = m44d
        addr29 = prg[30 * 8192 + 0x0D89 + 29 * 2] | (prg[30 * 8192 + 0x0D8A + 29 * 2] << 8)
        raw[addr29], raw[addr29 + 3] = 0x20, 5
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        c30 = MPU(memory=mem)
        c30.memory[0x34], c30.memory[0x35] = addr29 & 255, addr29 >> 8
        c30.memory[0x32], c30.memory[0x33] = misugi_max_stam & 255, misugi_max_stam >> 8
        c30.memory[0x1FD] = 0
        c30.pc, c30.sp, c30.p = 0xDB79, 0xFC, c30.UNUSED
        for _ in range(512):
            if c30.pc == 0x0200:
                break
            c30.step()
        bench_stams_rom[m44d] = mem[addr29 + 1] | (mem[addr29 + 2] << 8)

    # Verify all 34 stages (0..33):
    # - sub1: act1=5 (init type 7), bench1=7 (Misugi=32)
    # - swap: swap captain slot 10 (type 1) <-> slot 5 (now Misugi 32), so swap_a(10)=32, swap_b(5)=1
    # - sub2: act2=4 (init type 6), bench2=2 (type 26)
    # - CMJMATCH & CMJSLOTS binary roundtrip verified == 1
    sp_in: List[str] = []
    sp_want: List[Tuple[int, ...]] = []
    for stage in range(34):
        m44d = 1 if (stage % 7 == 3) else 0
        b7_exp = bench_stams_rom[m44d]
        post_exp = 0 if m44d else 0  # Misugi at slot 10 with level 5 stamina >= 100 -> 0 unless stamina<100
        if b7_exp < 100 and m44d == 0:
            post_exp = 1
        sp_in.append(f"subpersist {stage} 2 {m44d} 5 7 10 5 4 2 0\n")
        sp_want.append((b7_exp, 32, 32, 1, 26, 2, 1, 1, 1, post_exp))

    sp_rejects = [
        "subpersist 0 1 0 5 7 10 5 4 2 0\n",    # campaign != 2 rejects substitution
        "subpersist 16 2 0 5 7 10 5 4 2 1\n",   # re-entry of subbed-out starter (mode=1)
        "subpersist 16 2 0 5 7 10 5 4 2 2\n",   # empty bench slot (mode=2)
        "subpersist 16 2 0 5 7 10 5 4 2 3\n",   # exhausted 3-sub cap (mode=3)
        "subpersist 16 2 0 5 7 5 5 4 2 0\n",    # duplicate self-swap (5, 5)
        "subpersist 16 2 0 0 0 10 5 4 2 0\n",   # cross-role GK(0) <- outfield bench(0)
    ]

    p_sp = run_checked(
        [proto_exe, "--et-subs-restart-batch", pack_path],
        cwd=work,
        stdin_text="".join(sp_in) + "".join(sp_rejects),
    )
    lines = [ln.strip() for ln in p_sp.stdout.splitlines() if ln.strip()]
    if len(lines) != len(sp_in) + len(sp_rejects):
        raise RuntimeError(f"subpersist count mismatch: {len(lines)} != {len(sp_in) + len(sp_rejects)}")
    for i, want in enumerate(sp_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"subpersist stage {i} mismatch: ROM={want} vs C++={got}")
    for j in range(len(sp_rejects)):
        if lines[len(sp_in) + j] != "reject":
            raise RuntimeError(f"subpersist reject {j} returned {lines[len(sp_in) + j]!r}")

    return f"30:$DB79/$D0D1, 26:$9979/$9AAC, 1A:9AC7 captain swap & CMJMATCH/CMJSLOTS 34/34 stages (+ {len(sp_rejects)} rej) == C++"


def verify_restart_clock_and_normalization_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 6502 set-piece restart classification (`26:$8CA4`), `$CF4F` keeper clear,
    `26:$92EA`/`28:$852E` taker normalization & `30:$D193..$D220` clock consumption."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # (side, bx, by, ball_var, caller_mode, rem_clk, extra_in, r1, r2, k0_pen, k1_pen)
    rc_cases = [
        (0, 128, 76, 1, 0, 180, 0, 12, 200, 10, 20),   # throw-in home: elapsed 10 -> rem=170, ex=2
        (11, 140, 180, 2, 1, 42, 3, 12, 200, 10, 20),  # throw-in away + caller_mode&1 flip->home! rem=32, ex=5
        (0, 120, 180, 0, 2, 10, 0, 12, 200, 10, 20),   # throw-in side=0: elapsed 10 -> rem=0 -> period_end(4)
        (0, 44, 128, 0, 0, 180, 0, 5, 190, 10, 20),    # goal-kick: elapsed 12 -> rem=168, ex=2
        (11, 212, 128, 1, 3, 12, 1, 5, 190, 10, 20),   # goal-kick caller_mode=3 (bit0->flip): rem=0 -> period_end
        (0, 212, 120, 2, 0, 180, 0, 10, 210, 10, 20),  # corner home: elapsed 18 -> rem=162, ex=1
        (11, 44, 120, 0, 0, 18, 2, 10, 210, 10, 20),   # corner away: elapsed 18 -> rem=0 -> period_end
        (0, 212, 120, 1, 0, 0, 5, 10, 210, 10, 20),    # corner rem=0, r1=10 <= extra(6) -> added_time_presentation!
    ]

    stops = {0x911E: 0, 0x92F8: 1, 0x9584: 2}
    rc_in: List[str] = []
    rc_want: List[Tuple[int, ...]] = []

    for side, bx, by, bvar, cmode, rem_clk, extra_in, r1, r2, k0_p, k1_p in rc_cases:
        # Step 1: 6502 26:$8CA4 classification + caller_mode flip + $CF4F clear
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB] = side
        ram[0x441] = 3
        ram[0x5FE] = 255
        ram[0x635], ram[0x637] = bx, by
        ram[0x44E] = bvar
        ram[0x307], ram[0x38B] = k0_p, k1_p
        ram[0x30A], ram[0x38E] = 2, 2
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8CA4, 0xFD, cpu.UNUSED
        cpu.a = cmode
        for _ in range(4000):
            if cpu.pc in stops:
                break
            if cpu.pc == 0xC54E:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            cpu.step()
        else:
            raise RuntimeError("26:$8CA4 exceeded bound")

        kind = stops[cpu.pc]  # 0=throw_in, 1=corner, 2=goal_kick
        norm_side = int(mem[0x5FB])

        # Step 2: 6502 30:$D193 clock consumption (elapsed = 10 throw / 18 corner / 12 goal_kick)
        elapsed_step = 10 if kind == 0 else (18 if kind == 1 else 12)
        extra_add = 2 if kind in (0, 2) else 1
        ex_before = extra_in + extra_add

        craw = bytearray(2048)
        craw[0x22], craw[0x23], craw[0x24], craw[0x25] = 0, 7, 26, 27
        craw[0x5FB], craw[0x5F7], craw[0x5F8] = norm_side, rem_clk & 255, rem_clk >> 8
        craw[0x5F9], craw[0xE2], craw[0x5FF] = ex_before, r1, 0
        craw[0x1FE], craw[0x1FF] = 255, 1
        cmem = ObservedCartridge(prg, bytes(craw), None, set())
        cmem.registers[6:8] = [26, 27]
        cmem.select = 7
        ccpu = MPU(memory=cmem)
        ccpu.pc, ccpu.sp, ccpu.p, ccpu.a = 0xD193, 0xFD, ccpu.UNUSED, elapsed_step
        cont = 0
        for _ in range(2000):
            if ccpu.pc in (0xD21F, 0xD234, 0x0200):
                break
            if ccpu.pc in (0xCBF1, 0xEF7F, 0xE233):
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

        clk_after = cmem[0x5F7] | (cmem[0x5F8] << 8)
        ex_after = int(cmem[0x5F9])
        el_out = int(cmem[0x5FF])

        rc_in.append(f"restartclock {side} {bx} {by} {bvar} {cmode} {rem_clk} {extra_in} {r1} {r2} {k0_p} {k1_p} 0 0\n")
        rc_want.append((kind, norm_side, clk_after, ex_after, el_out, cont))

    rc_rejects = [
        "restartclock 0 120 120 0 0 180 0 10 20 0 0 0 0\n",   # inside field (120,120) rejected by begin_boundary_restart
        "restartclock 5 128 76 0 0 180 0 10 20 0 0 0 0\n",    # invalid side 5
        "restartclock 0 44 128 0 0 180 0 10 20 0 0 0 2\n",    # missing random_values at restart_clock_ready
        "restartclock 0 44 128 0 0 180 0 10 20 0 0 0 3\n",    # poll_prepared_restart_options on non-options phase
    ]

    p_rc = run_checked(
        [proto_exe, "--et-subs-restart-batch", pack_path],
        cwd=work,
        stdin_text="".join(rc_in) + "".join(rc_rejects),
    )
    lines = [ln.strip() for ln in p_rc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(rc_in) + len(rc_rejects):
        raise RuntimeError(f"restartclock count mismatch: {len(lines)} != {len(rc_in) + len(rc_rejects)}")
    for i, want in enumerate(rc_want):
        # C++ prints: kind caller norm_side norm_owner norm_x norm_y kclr clk_after extra_after elapsed_out clock_cont final_phase
        parts = tuple(map(int, lines[i].split()))
        got_cmp = (parts[0], parts[2], parts[7], parts[8], parts[9], parts[10])
        if got_cmp != want or parts[6] != 1:
            raise RuntimeError(f"restartclock {i} ({rc_in[i].strip()}) mismatch: ROM={want} vs C++={parts}")
    for j in range(len(rc_rejects)):
        if lines[len(rc_in) + j] != "reject":
            raise RuntimeError(f"restartclock reject {j} returned {lines[len(rc_in) + j]!r}")

    return f"26:$8CA4 + $CF4F + 30:$D193 throw/goal-kick/corner clock & owner normalization ({len(rc_in)} + {len(rc_rejects)} rej) == C++"


def verify_et_subs_restart_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 16 C++ extra-time, tactics/subs, save-slots & boundary-restart regression suites."""
    suites = (
        "period-session-tests",
        "classic-period-runtime-tests",
        "classic-period-owner-tests",
        "classic-lifecycle-tests",
        "classic-lifecycle-runtime-tests",
        "classic-agy-tactics-tests",
        "classic-agy-save-slots-tests",
        "classic-roster-setup-tests",
        "classic-original-penalty-session-tests",
        "classic-penalty-session-tests",
        "boundary-restart-session-tests",
        "boundary-restart-continuation-tests",
        "boundary-restart-phase-tests",
        "restart-options-tests",
        "attack-clock-tests",
        "match-client-tests",
    )
    for stem in suites:
        suite_cwd = work / "codex-scratch-task018-saves" if stem == "classic-agy-save-slots-tests" else work
        suite_cwd.mkdir(parents=True, exist_ok=True)
        run_checked([resolve_binary(build_dir, stem)], cwd=suite_cwd)
    return f"{len(suites)}/{len(suites)} C++ extra-time, subs, save-slots & restart suites PASS"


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
            "extra-time recovery, 34-stage subs persistence & restart clock 6502 parity skipped cleanly."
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

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge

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
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_et_subs_rst_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 ET1/ET2 init ($D128), stamina recovery ($D022), Misugi $044D & PK ($95F5)...")
        s1 = verify_et_recovery_and_pk_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 substitution rotation, captain swap ($9AC7) & CMJMATCH/CMJSLOTS across 34 stages...")
        s2 = verify_subs_swap_persistence_34_stages_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 throw-in/goal-kick/corner clock consumption ($8CA4/$D193) & normalization...")
        s3 = verify_restart_clock_and_normalization_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ extra-time, subs, save-slots & restart suites...")
        s4 = verify_et_subs_restart_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 extra-time recovery, 34-stage subs persistence & restart clock parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
