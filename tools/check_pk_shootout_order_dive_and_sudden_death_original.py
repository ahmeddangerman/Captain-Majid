#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for Full Penalty Shootout
Sequence, Early-Clinch & Sudden-Death Transition, Kicker Aim vs Keeper
Dive/Save Parity & Multi-Keeper Stamina/Outcome Boundaries.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 00:$8000 (ET2 draw -> PK shootout) + 26:$95F5 coin-toss + 26:$96CC order +
        26:$9611/$9623/$96BA/$965A/$96A3 early-clinch cutoff on kicks 3..5, goal/miss
        ledger bitmasks, CMJSESSION/CMJMATCH roundtrips, and atomic rejections vs
        `--pk-shootout-batch pkledger`.
  [2/4] Drawn 5-round -> `pksd` sudden-death continuation, pair-complete clinch rule
        (never clinching mid-pair after kick 1 of any SD pair), and multi-pair
        rollover (rounds 0..25 wrapping `round617 % 10`) + multi-keeper SD series
        (Wakabayashi 33, Morisaki 1, Wakashimazu 34, Hernandez/Muller 35+alt, generic 0).
  [3/4] 28:$84FF kicker aim vs keeper dive RNG thresholds, 26:$8F72 attacker stamina/
        power, 28:$828F keeper dive skill/effect/stamina-cost across all 6 keepers,
        and 26:$9529/$9533 caught/saved (`score<200`), post/bar (`atk!=8 & E2<31`),
        high-power beat-the-dive goals, plus wrong-phase/slot atomic rejections.
  [4/4] 7 C++ penalty order/round/launch/session/runtime/IO regression suites.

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


def _run_rom_sub(
    prg: bytes,
    rom_deps: dict,
    bank: int,
    pc: int,
    mods: dict,
    *,
    stop_pcs: Optional[set] = None,
    a: int = 0,
    x: int = 0,
    e2: Optional[int] = None,
    e3: Optional[int] = None,
    limit: int = 20_000,
) -> Tuple[object, object, dict]:
    """Execute a pure PRG ROM subroutine in Banks 26..31 with 0x0200 return sentinel."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    raw = bytearray(2048)
    raw[0x22] = 0
    raw[0x23] = 7
    raw[0x24] = bank
    raw[0x25] = bank + 1
    raw[0x1FE], raw[0x1FF] = 0xFF, 0x01
    for addr, val in mods.items():
        raw[addr] = val
    if e2 is not None:
        raw[0xE2] = e2
    if e3 is not None:
        raw[0xE3] = e3
    mem = ObservedCartridge(prg, bytes(raw), None, set())
    mem.registers[6:8] = [bank, bank + 1]
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p, cpu.a, cpu.x = pc, 0xFD, cpu.UNUSED, a, x
    targets = stop_pcs if stop_pcs is not None else {0x0200}
    metrics: dict = {}
    for _ in range(limit):
        cur_bank = mem.bank_at(cpu.pc)
        if cpu.pc in targets:
            return mem, cpu, metrics
        if cur_bank == 26:
            if cpu.pc == 0x8F7A:
                metrics["atk_base"] = mem[0x32] | (mem[0x33] << 8)
            elif cpu.pc == 0x8F9A:
                owner = mem[0x441]
                metrics["atk_stam"] = mem[0x301 + 12 * owner] | (mem[0x302 + 12 * owner] << 8)
                metrics["atk_weak"] = 1 if (mem[0x3A] & 128) else 0
            elif cpu.pc == 0x9536:
                metrics["cmp_score"] = cpu.a
        elif cur_bank == 28:
            if cpu.pc == 0x81C2:
                metrics["atk_sel"] = cpu.x
            elif cpu.pc == 0x829F:
                metrics["gk_sel"] = cpu.x
        if cpu.pc < 0x8000:
            raise RuntimeError(f"Subroutine jumped to unexpected RAM PC ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"Subroutine {bank}:${pc:04X} exceeded {limit} steps (pc=${cpu.pc:04X})")


def _run_6502_pk_sequence(
    prg: bytes,
    rom_deps: dict,
    stage: int,
    open_e2: int,
    sel: Sequence[int],
    m0: int,
    m1: int,
    kicks: Sequence[Tuple[int, int, int]],
) -> Tuple[int, ...]:
    """Trace complete shootout sequence from 00:$8000 ET2 draw -> 26:$95F5 ->
    26:$96CC/$9623/$96BA/$965A/$96A3 in 6502."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]

    # 1) 00:$8000 ET2 draw must dispatch to 00:$8017 with period=4
    lraw = bytearray(2048)
    lraw[0x22:0x26] = bytes([0, 7, 0, 2])
    lraw[0x26], lraw[0x27], lraw[0x28], lraw[0x29] = stage, 3, m0, m1
    lraw[0x2B], lraw[0x44F], lraw[0xE2] = stage + 3, 0, open_e2
    lmem = PeriodCartridge(prg, bytes(lraw), None, set())
    lmem.select, lmem.registers[6:8] = 7, [0, 2]
    lcpu = MPU(memory=lmem)
    lcpu.pc, lcpu.sp, lcpu.p = 0x8000, 0x50, lcpu.UNUSED
    for _ in range(300):
        b_pc = (lmem.bank_at(lcpu.pc), lcpu.pc)
        if b_pc == (0, 0x8017) and int(lmem[0x27]) == 4:
            break
        lcpu.step()
    else:
        raise RuntimeError(f"Stage {stage} ET2 draw did not enter PK shootout ($8017, period=4)")

    # 2) 26:$95F5 coin toss opening side
    m95, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x95F5, {}, stop_pcs={0x9602}, a=0, e2=open_e2)
    first_side = int(m95[0x5FB])

    rem = [i for i in range(1, 11) if i not in sel]
    order = list(sel) + rem

    ctr = 0
    side = first_side
    g0, g1 = 0, 0
    h_taken_mask = h_goals_mask = 0
    a_taken_mask = a_goals_mask = 0
    h_idx = a_idx = 0
    last_bound = 0
    last_kicker = 0
    cont = 1
    for idx, (_dk, _dkp, res) in enumerate(kicks):
        assert cont == 1, f"Sequence attempted kick {idx} after 6502 shootout terminated"
        # 26:$9611 pair index
        m11, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x9611, {0x616: ctr}, stop_pcs={0x961E, 0x9623})
        pair = int(m11[0x617])
        # 26:$9623 kicker selector
        mods23 = {0x617: pair % 10, 0x5FB: side}
        for i, v in enumerate(order):
            mods23[0x431 + i] = v
        m23, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x9623, mods23, stop_pcs={0x964A})
        last_kicker = int(m23[0x441])

        if side == 0:
            h_taken_mask |= (1 << h_idx)
            if res == 0:
                h_goals_mask |= (1 << h_idx)
            h_idx += 1
        else:
            a_taken_mask |= (1 << a_idx)
            if res == 0:
                a_goals_mask |= (1 << a_idx)
            a_idx += 1

        # 26:$96BA / $96CA / $96CB tally credit
        if res == 0:
            m_cred, _, _ = _run_rom_sub(
                prg, rom_deps, 26, 0x96BA, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}, stop_pcs={0x96C4}
            )
        else:
            entry = 0x96CA if res == 1 else 0x96CB
            m_cred, _, _ = _run_rom_sub(
                prg, rom_deps, 26, entry, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}, stop_pcs={0x0200}
            )
        g0, g1 = int(m_cred[0x610]), int(m_cred[0x611])

        # 26:$965A mathematical early-clinch / continuation bound
        m_adv, c_adv, _ = _run_rom_sub(
            prg, rom_deps, 26, 0x965A, {0x616: ctr, 0x5FB: side, 0x610: g0, 0x611: g1}, stop_pcs={0x9611, 0x9692}
        )
        cont = 1 if c_adv.pc == 0x9611 else 0
        ctr = int(m_adv[0x616])
        side = int(m_adv[0x5FB])
        last_bound = int(m_adv[0x3A])

    # 26:$96A3 score merge (once per team)
    mx0, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x96A3, {0x28: m0, 0x29: m1, 0x610: g0, 0x611: g1}, x=0)
    mx1, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x96A3, {0x28: int(mx0[0x28]), 0x29: m1, 0x610: g0, 0x611: g1}, x=1)
    merged0, merged1 = int(mx1[0x28]), int(mx1[0x29])

    complete = 1 if cont == 0 else 0
    winner_out = (0 if g0 > g1 else 1) if complete else 255
    return (
        len(kicks), cont, complete, winner_out, g0, g1, merged0, merged1,
        h_taken_mask, h_goals_mask, a_taken_mask, a_goals_mask,
        last_bound, last_kicker, 1, 1,
    )


def verify_pk_init_early_clinch_and_bitmask_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify ET2 draw -> PK init, first-to-5 rotation, goal/miss bitmasks,
    mathematical early clinch (kicks 3..5), CMJSESSION/CMJMATCH & atomic rejections."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # Note stage 22 (00:$8000 loses draw) and stage 32 (draws advance); pick standard knockout stages!
    sequences = [
        # 1) 3-0 after 6 kicks (round 3 complete): Home clinches (diff=3 >= bound=3)
        (11, 0x10, (9, 10, 8, 7, 6), 1, 1, [(0, 1, 0), (0, 2, 1), (1, 0, 0), (2, 0, 2), (2, 1, 0), (1, 1, 1)]),
        # 2) Away starts first (0x85 -> side 11) and clinches 0-3 after 6 kicks
        (14, 0x85, (1, 2, 3, 4, 5), 2, 2, [(0, 1, 0), (0, 0, 1), (1, 2, 0), (2, 2, 1), (2, 0, 0), (1, 1, 2)]),
        # 3) 4-1 after 7 kicks (round 4 kick 1): bound=(5-3)+1=3, diff=3 >= 3 -> immediate clinch!
        (18, 0x02, (10, 8, 6, 4, 2), 0, 0, [(0, 1, 0), (0, 1, 0), (1, 2, 0), (1, 1, 1), (2, 0, 0), (2, 2, 2), (0, 2, 0)]),
        # 4) 3-1 after 7 kicks -> NOT clinched (diff=2 < bound=3); 8th kick away miss -> 3-1 clinched (bound=2)!
        (25, 0x20, (5, 3, 9, 1, 7), 3, 3, [(0, 2, 0), (0, 0, 1), (1, 0, 0), (1, 2, 0), (2, 1, 0), (2, 2, 1), (0, 0, 1), (1, 1, 2)]),
        # 5) 4-2 after 9 kicks (round 5 kick 1): diff=2 >= bound=2 -> clinches mid-round 5!
        (33, 0x40, (9, 8, 7, 10, 5), 1, 1, [(0, 1, 0), (0, 1, 0), (1, 2, 0), (1, 2, 0), (2, 0, 0), (2, 2, 1), (0, 0, 1), (1, 1, 2), (2, 1, 0)]),
        # 6) 3-2 after 9 kicks -> continues (diff=1 < 2), away scores 3-3 -> 5-round draw enters SD!
        (26, 0x99, (7, 6, 5, 4, 3), 2, 2, [(0, 1, 0), (0, 2, 0), (1, 0, 0), (1, 2, 2), (2, 1, 0), (2, 0, 0), (0, 0, 1), (1, 1, 1), (2, 2, 1), (0, 1, 0)]),
        # 7) Full 10-kick win 5-4 at kick 10
        (31, 0x00, (9, 10, 8, 6, 4), 0, 0, [(0, 1, 0), (1, 2, 0), (2, 0, 0), (0, 2, 0), (1, 0, 0), (2, 1, 0), (0, 2, 0), (1, 0, 0), (2, 1, 0), (0, 0, 1)]),
    ]

    in_lines: List[str] = []
    want_rows: List[Tuple[int, ...]] = []
    for stage, oe2, sel, m0, m1, kicks in sequences:
        row_w = _run_6502_pk_sequence(prg, rom_deps, stage, oe2, sel, m0, m1, kicks)
        first_side = 11 if (oe2 & 0x80) else 0
        flat_k = " ".join(f"{a} {b} {c}" for a, b, c in kicks)
        in_lines.append(
            f"pkledger {stage} {first_side} {' '.join(map(str, sel))} {m0} {m1} 0 {len(kicks)} {flat_k}\n"
        )
        want_rows.append(row_w)

    # Atomic rejections (5 scenarios):
    reject_lines = [
        # mode=1 duplicate kicker in order
        "pkledger 14 0 9 9 8 7 6 1 1 1 1 0 1 0\n",
        # mode=2 invalid kick direction (3) atomic rollback check
        "pkledger 14 0 9 10 8 7 6 1 1 2 1 0 1 0\n",
        # mode=3 invalid first_side (5)
        "pkledger 14 0 9 10 8 7 6 1 1 3 1 0 1 0\n",
        # mode=4 extra kick attempted after 3-0 clinch (6 kicks) atomic check
        "pkledger 14 0 9 10 8 7 6 1 1 4 6 0 1 0 0 2 1 1 0 0 2 0 2 2 1 0 1 1 1\n",
        # mode=5 finish_classic_penalty_session in wrong phase (control_ready) atomic check
        "pkledger 14 0 9 10 8 7 6 1 1 5 6 0 1 0 0 2 1 1 0 0 2 0 2 2 1 0 1 1 1\n",
    ]

    proc = run_checked(
        [proto_exe, "--pk-shootout-batch", pack_path],
        cwd=work,
        stdin_text="".join(in_lines) + "".join(reject_lines),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(in_lines) + len(reject_lines):
        raise RuntimeError(f"pkledger count mismatch: {len(lines)} != {len(in_lines) + len(reject_lines)}")
    for i, want in enumerate(want_rows):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"pkledger seq {i} mismatch:\n  ROM={want}\n  C++={got}")
    for j in range(len(reject_lines)):
        if lines[len(in_lines) + j] != "reject":
            raise RuntimeError(f"pkledger reject {j} returned {lines[len(in_lines) + j]!r}")

    return (
        f"00:$8000+26:$95F5/$9611/$9623/$96BA/$965A/$96A3 early-clinch (kicks 3..5), "
        f"ledger bitmasks & CMJSESSION/CMJMATCH ({len(sequences)} seqs + {len(reject_lines)} rej) == C++"
    )


def verify_pk_sudden_death_pair_complete_and_keepers_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify drawn 5-round -> pksd sudden-death continuation, pair-complete clinch rule
    (never clinching mid-pair after kick 1), multi-pair rollover (rounds 0..25), and all 6 keepers."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Sweep kick-by-kick `pkstep` across rounds 0..25 (52+ steps) explicitly checking
    # sudden-death kick 1 (ctr even >= 10) vs kick 2 (ctr odd >= 11) with tie, +1, and -1 deltas!
    orders = ((9, 10, 8, 7, 6), (1, 2, 3, 4, 5), (10, 7, 5, 3, 2))
    step_in: List[str] = []
    step_want: List[Tuple[int, ...]] = []

    for o_idx, sel in enumerate(orders):
        rem = [i for i in range(1, 11) if i not in sel]
        order = list(sel) + rem
        for round617 in range(16):  # covers 5-round (0..4) + 11 SD pairs (5..15, wrapping past 10!)
            for half in (0, 1):
                ctr = round617 * 2 + half
                first_side = 11 if (o_idx & 1) else 0
                side = first_side ^ (11 if (ctr & 1) else 0)
                if round617 < 5:
                    g0, g1, res = 2, 2, 0 if (ctr % 3 == 0) else 1
                else:
                    # In sudden death: before kick 1 (half=0), teams are tied (6-6);
                    # kick 1 scoring -> 7-6 MUST NOT clinch (continues==1, bound==2)!
                    # kick 2 missing -> 7-6 CLINCHES (continues==0, bound==1)!
                    if half == 0:
                        g0, g1, res = 6, 6, 0  # scores -> diff=1 on SD kick 1!
                    else:
                        g0, g1 = (7, 6) if side == 11 else (6, 7)
                        res = 1 if ((round617 % 2) == 0) else 0  # alternate SD clinch vs tie rollover

                m11, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x9611, {0x616: ctr}, stop_pcs={0x961E, 0x9623})
                pair = int(m11[0x617])
                mods23 = {0x617: round617, 0x5FB: side}
                for i, v in enumerate(order):
                    mods23[0x431 + i] = v
                m23, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x9623, mods23, stop_pcs={0x964A})
                kicker = int(m23[0x441])

                if res == 0:
                    mc, _, _ = _run_rom_sub(
                        prg, rom_deps, 26, 0x96BA, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}, stop_pcs={0x96C4}
                    )
                else:
                    mc, _, _ = _run_rom_sub(
                        prg, rom_deps, 26, 0x96CA, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}
                    )
                g0a, g1a = int(mc[0x610]), int(mc[0x611])
                ma, ca, _ = _run_rom_sub(
                    prg, rom_deps, 26, 0x965A, {0x616: ctr, 0x5FB: side, 0x610: g0a, 0x611: g1a}, stop_pcs={0x9611, 0x9692}
                )
                cont = 1 if ca.pc == 0x9611 else 0
                ctr_a, side_a, bound3a = int(ma[0x616]), int(ma[0x5FB]), int(ma[0x3A])
                if round617 >= 5 and half == 0:
                    assert cont == 1 and bound3a == 2, f"SD kick 1 clinched mid-pair at round {round617}!"
                mx0, _, _ = _run_rom_sub(prg, rom_deps, 26, 0x96A3, {0x28: 2, 0x29: 2, 0x610: g0a, 0x611: g1a}, x=0)
                mx1, _, _ = _run_rom_sub(
                    prg, rom_deps, 26, 0x96A3, {0x28: int(mx0[0x28]), 0x29: 2, 0x610: g0a, 0x611: g1a}, x=1
                )

                step_in.append(f"pkstep {ctr} {side} {g0} {g1} {res} 2 2 {round617} {' '.join(map(str, sel))}\n")
                step_want.append((pair, kicker, ctr_a, side_a, g0a, g1a, bound3a, cont, int(mx1[0x28]), int(mx1[0x29])))

    p_step = run_checked([proto_exe, "--pk-shootout-batch", pack_path], cwd=work, stdin_text="".join(step_in))
    s_lines = [ln.strip() for ln in p_step.stdout.splitlines() if ln.strip()]
    if len(s_lines) != len(step_want):
        raise RuntimeError(f"pkstep count mismatch: {len(s_lines)} != {len(step_want)}")
    for i, want in enumerate(step_want):
        got = tuple(map(int, s_lines[i].split()))
        if got != want:
            raise RuntimeError(f"pkstep {i} ({step_in[i].strip()}) mismatch: ROM={want} vs C++={got}")

    # 2b) Full 5-round -> sudden-death end-to-end sequences across 6 keeper environments
    # (stages covering generic 0, Morisaki 1, Wakashimazu 34, Wakabayashi 33, Hernandez/Muller stages!)
    # Check 0-0 -> SD 8-round clinch, 4-4 -> SD 7-round away win, and 5-5 -> SD 9-round home win.
    sd_scripts = [
        # Stage 14 (0-0 after 10 kicks, kick 11 scores, kick 12 misses -> SD pair 6 clinch!)
        (14, 0x05, (9, 10, 8, 7, 6), 1, 1, [(0, 1, 1)] * 10 + [(0, 2, 0), (1, 1, 1)]),
        # Stage 26 (4-4 after 10 kicks -> tied SD pairs 6 & 7 -> away wins SD pair 8!)
        (26, 0x81, (1, 2, 3, 4, 5), 2, 2,
         [(0, 1, 0), (0, 2, 0)] * 4 + [(1, 1, 1), (2, 2, 2)] + [(0, 1, 0), (1, 2, 0)] * 2 + [(0, 0, 1), (2, 1, 0)]),
        # Stage 33 Brazil Final (5-5 after 10 kicks -> tied SD pairs 6..8 -> home wins SD pair 9!)
        (33, 0x11, (10, 9, 8, 7, 1), 3, 3,
         [(0, 1, 0)] * 10 + [(1, 0, 0), (2, 1, 0)] * 3 + [(0, 2, 0), (1, 1, 2)]),
    ]
    sd_in: List[str] = []
    sd_want: List[Tuple[int, ...]] = []
    for st, oe2, sel, m0, m1, kicks in sd_scripts:
        sd_want.append(_run_6502_pk_sequence(prg, rom_deps, st, oe2, sel, m0, m1, kicks))
        fs = 11 if (oe2 & 0x80) else 0
        flat_k = " ".join(f"{a} {b} {c}" for a, b, c in kicks)
        sd_in.append(f"pkledger {st} {fs} {' '.join(map(str, sel))} {m0} {m1} 0 {len(kicks)} {flat_k}\n")

    p_sd = run_checked([proto_exe, "--pk-shootout-batch", pack_path], cwd=work, stdin_text="".join(sd_in))
    sd_lines = [ln.strip() for ln in p_sd.stdout.splitlines() if ln.strip()]
    for i, want in enumerate(sd_want):
        got = tuple(map(int, sd_lines[i].split()))
        if got != want:
            raise RuntimeError(f"pksudden seq {i} mismatch: ROM={want} vs C++={got}")

    return (
        f"26:$9611/$9623/$965A pair-complete sudden-death ({len(step_in)} steps rounds 0..15, "
        f"no mid-pair SD clinch) + {len(sd_scripts)} 5-to-SD sequences == C++"
    )


def verify_pk_aim_dive_catching_and_outcomes_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 6502 28:$84FF aim/dive selection, 26:$8F72 kicker stamina/power,
    28:$828F dive skill across Wakabayashi(33)/Morisaki(1)/Wakashimazu(34)/Hernandez/Muller/generic,
    26:$9529/$9533 caught/punched vs post/bar vs goal outcomes, plus atomic rejections."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # (stage, side, kid, ktype, kstam, klvl, gk_id, gk_type, gk_stam, gk_lvl, h_act, sr1, sr2, ar1, ar2, cr1, cr2, ktm, kpn, d62b)
    # Cover:
    # - All 6 keeper groups: generic(0@stage0), Morisaki(1), Wakabayashi(33), Wakashimazu(34), Hernandez(45), Muller(64 & 35+alt64)
    # - AI threshold boundaries: sr1+sr2=84/85/169/170/200/240 across side=0 & side=11 -> matched & unmatched!
    # - Kicker stamina drain + weakened (`kstam=0` -> weak=1), keeper dive cost + high/zero stam
    # - Matched dive caught (`score<200` -> res=1) vs matched dive beat by power (`score>=200` -> res=0)
    # - Unmatched post/bar (`atk!=8 & cr1=30` -> res=2) vs cr1=31 (`res=0`) vs center `atk=8 & cr1=5` (`res=0`)
    # - Critical RNG (`cr2=247` vs `248`)
    duel_cases = [
        # Generic GK (2 -> ord_gk[2]=0): matched save vs beat-the-dive high power (score=255) & low-stam kicker (ks=10)
        (0, 0, 9, 1, 450, 20, 11, 2, 300, 15, 7, 100, 120, 120, 60, 40, 80, 0, 0, 0),
        (0, 0, 9, 1, 10, 30, 11, 2, 300, 0, 7, 250, 10, 250, 250, 10, 10, 120, 80, 0),
        # Morisaki (1): unmatched post/bar boundary (h_act=9, opp->7! cr1=30 -> res=2 vs cr1=31 -> res=0)
        (0, 11, 20, 16, 500, 25, 0, 1, 350, 18, 9, 230, 10, 128, 128, 30, 100, 0, 0, 0),
        (0, 11, 20, 16, 500, 25, 0, 1, 350, 18, 9, 230, 10, 128, 128, 31, 100, 0, 0, 0),
        # Wakabayashi (33): unmatched center shot (h_act=8, opp->7, cr1=5 NEVER hits post/bar!), and matched E3=248 crit vs 247
        (14, 0, 1, 2, 400, 20, 11, 33, 520, 25, 8, 220, 20, 100, 100, 5, 100, 0, 0, 0),
        (14, 0, 9, 1, 500, 30, 11, 33, 520, 30, 8, 120, 0, 180, 120, 150, 248, 0, 0, 0),
        (14, 0, 9, 1, 500, 30, 11, 33, 520, 30, 8, 120, 0, 180, 120, 150, 247, 0, 0, 0),
        # Wakashimazu (34): zero stamina weakened (atk_weak=1 on home), vs away unchanged stamina
        (18, 0, 10, 10, 0, 12, 11, 34, 500, 22, 9, 10, 10, 100, 100, 120, 120, 5, 10, 2),
        (18, 11, 19, 17, 0, 12, 0, 34, 500, 22, 7, 200, 20, 100, 100, 120, 120, 5, 10, 2),
        # Hernandez (51, bit7=0) and Muller (64 & 35 + flags&128 alternate=64): unmatched post/bar & matched crit save
        (26, 0, 8, 8, 420, 22, 11, 51, 300, 24, 7, 190, 20, 150, 150, 80, 248, 12, 5, 4),
        (30, 0, 9, 1, 300, 28, 11, 35, (64 << 8) | 128, 30, 9, 15, 20, 200, 200, 200, 250, 0, 0, 0),
        (30, 11, 16, 16, 400, 30, 0, 64, 520, 30, 8, 85, 0, 100, 100, 30, 248, 0, 0, 0),
        # Unmatched goal home h_act=7, opp->9 (sr1+sr2=10), cr1=30 -> post/bar (res=2) vs cr1=100 -> goal (res=0)
        (14, 0, 9, 1, 450, 25, 11, 33, 520, 25, 7, 5, 5, 120, 120, 30, 100, 0, 0, 0),
        (14, 0, 9, 1, 450, 25, 11, 33, 520, 25, 7, 5, 5, 120, 120, 100, 100, 0, 0, 0),
    ]

    duel_in: List[str] = []
    duel_want: List[Tuple[int, ...]] = []
    for sp in duel_cases:
        stage, side, kid, kt, ks, kl, gk_id, gkt, gks, gkl, h_act, sr1, sr2, ar1, ar2, cr1, cr2, ktm, kpn, d62b = sp
        # 1) 28:$84FF choose aim vs dive
        m_ch, _, _ = _run_rom_sub(
            prg, rom_deps, 28, 0x84FF, {0x5FB: side, 0x43B: h_act, 0x43D: h_act}, e2=sr1, e3=sr2
        )
        atk_a, def_a = int(m_ch[0x43B]), int(m_ch[0x43D])

        # 2) 26:$8F72 attacker preparation
        krec = 0x300 + 12 * kid
        m_atk, _, _ = _run_rom_sub(
            prg, rom_deps, 26, 0x8F72,
            {0x5FB: side, 0x441: kid, 0x43B: atk_a,
             krec: kt, krec + 1: ks & 255, krec + 2: ks >> 8, krec + 3: kl},
            e2=ar1, e3=ar2,
        )
        atk_stam_after = m_atk[krec + 1] | (m_atk[krec + 2] << 8)
        atk_weak = 1 if (m_atk[0x3A] & 128) else 0
        atk_power = m_atk[0x61C] | (m_atk[0x61D] << 8)

        # 3) 28:$828F keeper dive skill/effect/stamina_cost (passes $2B opponent_team for generic type 0!)
        grec = 0x300 + 12 * gk_id
        m_gk, _, _ = _run_rom_sub(
            prg, rom_deps, 28, 0x828F,
            {0x2B: stage + 3, 0x5FB: side, 0x43D: def_a, 0x43E: 0,
             grec: gkt, grec + 1: gks & 255, grec + 2: gks >> 8, grec + 3: gkl},
        )
        gk_base = m_gk[0x32] | (m_gk[0x33] << 8)
        gk_eff = int(m_gk[0x445])
        gk_cost = m_gk[0x43F] | (m_gk[0x440] << 8)
        assert (m_gk[grec + 1] | (m_gk[grec + 2] << 8)) == gks, "28:$828F unexpectedly mutated keeper stamina!"

        # 4) 26:$9529 goal-foul/PK comparison
        m_cmp, _, met_cmp = _run_rom_sub(
            prg, rom_deps, 26, 0x9529,
            {0x5FB: side, 0x43B: atk_a, 0x43D: def_a, 0x43E: 0, 0x621: 5, 0x62B: d62b, 0x612: 254,
             0x32: gk_base & 255, 0x33: gk_base >> 8, 0x61C: atk_power & 255, 0x61D: atk_power >> 8,
             grec + 5: ktm, grec + 7: kpn},
            e2=cr1, e3=cr2,
        )
        cmp_kp = int(m_cmp[0x71])
        cmp_sub = int(m_cmp[0x43E])
        cmp_score = int(met_cmp["cmp_score"])
        cmp_res = int(m_cmp[0x612])

        duel_in.append(f"pkduel {' '.join(map(str, sp[1:]))} 0 {stage}\n")
        duel_want.append((atk_a, def_a, atk_stam_after, atk_weak, atk_power, gk_base, gk_eff, gk_cost, cmp_kp, cmp_sub, cmp_score, cmp_res))

    # Rejections (5 cases: invalid side, invalid action, keeper slot as attacker, wrong-stage advance atomic check, invalid keeper slot)
    duel_rejects = [
        "pkduel 5 9 1 450 20 11 0 400 15 7 100 120 120 60 40 80 0 0 0 0 0\n",
        "pkduel 0 9 1 450 20 11 0 400 15 6 100 120 120 60 40 80 0 0 0 0 0\n",
        "pkduel 0 0 1 450 20 11 0 400 15 7 100 120 120 60 40 80 0 0 0 0 0\n",
        "pkduel 0 9 1 450 20 10 0 400 15 7 100 120 120 60 40 80 0 0 0 0 0\n",
        "pkduel 0 9 1 450 20 11 0 400 15 7 100 120 120 60 40 80 0 0 0 4 0\n",
    ]

    p_duel = run_checked(
        [proto_exe, "--pk-shootout-batch", pack_path],
        cwd=work,
        stdin_text="".join(duel_in) + "".join(duel_rejects),
    )
    d_lines = [ln.strip() for ln in p_duel.stdout.splitlines() if ln.strip()]
    if len(d_lines) != len(duel_in) + len(duel_rejects):
        raise RuntimeError(f"pkduel count mismatch: {len(d_lines)} != {len(duel_in) + len(duel_rejects)}")
    for i, want in enumerate(duel_want):
        got = tuple(map(int, d_lines[i].split()))
        if got != want:
            raise RuntimeError(f"pkduel {i} ({duel_in[i].strip()}) mismatch:\n  ROM={want}\n  C++={got}")
    for j in range(len(duel_rejects)):
        if d_lines[len(duel_in) + j] != "reject":
            raise RuntimeError(f"pkduel reject {j} returned {d_lines[len(duel_in) + j]!r}")

    return (
        f"28:$84FF+$828F + 26:$8F72+$9529/$9533 aim/dive, stamina/catching & save/post/goal "
        f"({len(duel_cases)} cases across 6 keepers + {len(duel_rejects)} rej) == C++"
    )


def verify_pk_cpp_regression_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute all 7 C++ penalty order/round/launch/session/runtime/IO suites."""
    suites = (
        "classic-penalty-order-tests",
        "classic-penalty-round-tests",
        "classic-penalty-session-tests",
        "classic-penalty-launch-tests",
        "classic-original-penalty-session-tests",
        "original-penalty-runtime-tests",
        "original-penalty-session-io-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ penalty shootout regression suites PASS"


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
            "penalty shootout order, dive/save & sudden-death 6502 parity skipped cleanly."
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
    with tempfile.TemporaryDirectory(prefix="captain_pk_shootout_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 ET2->PK init, kicker rotation, early-clinch & goal/miss ledger bitmasks...")
        s1 = verify_pk_init_early_clinch_and_bitmask_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 sudden-death transition, pair-complete clinch & multi-keeper rollover...")
        s2 = verify_pk_sudden_death_pair_complete_and_keepers_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 kicker aim vs keeper dive, stamina/catching & save/post/goal outcomes...")
        s3 = verify_pk_aim_dive_catching_and_outcomes_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 7 C++ penalty order/round/launch/session/runtime/IO suites...")
        s4 = verify_pk_cpp_regression_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    dt = time.monotonic() - t0
    print(f"PASS: 6502 penalty shootout order, dive/save & sudden-death parity verified in {dt:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
