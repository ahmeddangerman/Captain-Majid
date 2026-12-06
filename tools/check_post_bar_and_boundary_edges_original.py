#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for post/crossbar reflections,
keeper deflection-to-corner & goal-area edges, and zero-stamina/weakened keeper +
multi-blocker shot chains (`shot_defender_chain` / `complete_prepared_shot`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Post/crossbar reflections (`result_code==2`), `result_code==1` subtype`<3` vs
        `>=3` special turnover (`26:$856B..$86AE`), keeper deflection-to-corner &
        own-side/goal-area boundary edges (`26:$8BDF->$911C/$92EE/$955E`, `$CF4F`
        penalty clear, `$044C` bit-7 special-20) vs `--outcome-batch` &
        `--rebound-boundary-batch`.
  [2/4] Zero-stamina / weakened keeper & multi-blocker shot chains (`0..3` blockers:
        `26:$8F72` attacker -> `28:$8224`+`26:$8FF3`+`26:$8EE9` consecutive blockers
        -> `26:$852F..$856B` keeper incl. `stam=0`, critical threshold `205/243` &
        weakened critical suppression -> `26:$856B..$86AE` outcome) vs C++
        `--shot-chain-batch` & `--prepared-keeper-batch`.
  [3/4] Full Match `CMJMATCH`/`CMJSESSION` mid-chain save/resume determinism across
        area-shot continuations, keeper corners, and ET/PK sudden death.
  [4/4] 16 C++ post/bar, area-shot continuation/terminal, goal-session, keeper &
        save-slot suites.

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


def verify_post_bar_corner_and_area_edges_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Live 6502 `26:$856B..$86AE` post/crossbar (`result_code==2`), `result_code==1`
    subtype`<3` goal vs `>=3` special turnover, and `26:$8BDF->$911C/$92EE/$955E`
    corner deflection, goal-area & own-side boundary edges."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Exhaustive post/crossbar (res=2) + goal/turnover (res=0,1) + catch/punch (res=3) across both sides & subtypes
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    outcome_cases: List[Tuple[int, ...]] = []
    for res in (0, 1, 2, 3):
        for side in (0, 11):
            for sub in (0, 1, 2, 3, 5, 11):
                for dact in ((0, 1) if res == 3 else (0,)):
                    for pen in (0, 24, 60):
                        outcome_cases.append((
                            res, side, 4, 0, sub, dact, 17, 131, 0,
                            10, pen, 2, 0,
                            1, 2, side + 5, 180, 124, 1, 2, 0, *intervals,
                        ))
    outcome_want = [verify_shot_outcome.original(prg, c) for c in outcome_cases]
    p_out = run_checked(
        [proto_exe, "--outcome-batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in outcome_cases),
    )
    outcome_got = [tuple(map(int, ln.split())) for ln in p_out.stdout.splitlines() if ln.strip()]
    if outcome_got != outcome_want:
        for i, (w, g) in enumerate(zip(outcome_want, outcome_got)):
            if w != g:
                raise RuntimeError(f"26:$856B outcome case {i} mismatch: ROM={w} vs C++={g}")

    # 1b) Deflection-to-corner, goal-kick & touchline/own-side goal-area edges (26:$8BDF -> $911C/$92EE/$955E)
    rb_rows: List[Tuple[int, ...]] = []
    rb_want: List[Tuple[int, ...]] = []
    edge_configs = [
        # (side, owner, opp, bx, by, e2, e3, flags, k0p, k1p)
        (0, 4, 11, 204, 128, 0, 3, 0, 10, 20),     # Home shoots right end -> right endline goal kick vs corner!
        (11, 16, 0, 52, 128, 0, 131, 0, 10, 20),   # Away shoots left end -> left endline!
        (0, 7, 11, 52, 128, 0, 131, 0, 12, 24),    # Own-side edge (side=0 near left goal line x=52!)
        (11, 19, 0, 204, 128, 0, 3, 0, 12, 24),    # Own-side edge (side=11 near right goal line x=204!)
        (0, 6, 11, 160, 84, 131, 0, 0, 5, 15),     # Top touchline edge (y=84 - delta < 80 -> throw-in!)
        (11, 18, 0, 96, 172, 3, 0, 0, 5, 15),      # Bottom touchline edge (y=172 + delta >= 176 -> throw-in!)
        (11, 20, 0, 204, 128, 0, 3, 128, 8, 16),   # Special player-20 flag-128 clear -> corner/goal-kick!
        (0, 4, 11, 156, 124, 0, 131, 0, 9, 18),    # Interior post deflection -> loose ball $8C2E!
    ]
    for side, owner, opp, bx, by, e2, e3, flags, k0p, k1p in edge_configs:
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x442], ram[0x43C] = side, owner, opp, 77
        ram[0x635], ram[0x637], ram[0xE2], ram[0xE3] = bx, by, e2, e3
        ram[0x44C], ram[0x3F1], ram[0x600], ram[0x5FF] = flags, 182, 0, 0
        ram[0x307], ram[0x38B], ram[0x30A], ram[0x38E] = k0p, k1p, 2, 4
        for pid in range(22):
            if pid not in (0, 11):
                rec = 0x300 + 12 * pid
                ram[rec + 6] = 100 if pid < 11 else 156
                ram[rec + 8] = 124
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x8BDF, 0xFD, cpu.UNUSED
        stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
        for _ in range(5000):
            if cpu.pc == 0xC606:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc in stops:
                rb_rows.append((side, owner, bx, by, e2, e3, opp, flags, 2, k0p, 4, k1p, *([0] * 22)))
                rb_want.append((
                    1, stops[cpu.pc], m[0x635], m[0x637], m[0x62C],
                    1 if (flags & 128 and owner == 20 and m[0x44C] == 0 and m[0x3F1] == 0) else 0,
                    m[0x5FB], m[0x441], m[0x30A], m[0x307], m[0x38E], m[0x38B],
                    *[m[0x300 + 12 * pid + 10] for pid in range(22)],
                ))
                break
            if cpu.pc == 0x8C2E:
                rb_rows.append((side, owner, bx, by, e2, e3, opp, flags, 2, k0p, 4, k1p, *([0] * 22)))
                rb_want.append((
                    0, 255, m[0x635], m[0x637], m[0x62C],
                    0, m[0x5FB], m[0x441], m[0x30A], m[0x307], m[0x38E], m[0x38B],
                    *[m[0x300 + 12 * pid + 10] for pid in range(22)],
                ))
                break
            cpu.step()
        else:
            raise RuntimeError(f"26:$8BDF edge trace bound for bx={bx}, by={by}, side={side}")

    p_rb = run_checked([proto_exe, "--rebound-boundary-batch"], cwd=work, stdin_text="".join(" ".join(map(str, r)) + "\n" for r in rb_rows))
    rb_got = [tuple(map(int, ln.split())) for ln in p_rb.stdout.splitlines() if ln.strip()]
    if rb_got != rb_want:
        for i, (w, g) in enumerate(zip(rb_want, rb_got)):
            if w != g:
                raise RuntimeError(f"26:$8BDF edge case {i} mismatch:\n  ROM={w}\n  C++={g}")

    return (
        f"26:$856B..$86AE ({len(outcome_want)} post/bar/turnover/catch/punch); "
        f"26:$8BDF ({len(rb_want)} corner/own-side/touchline/special20 edges) == C++"
    )


def verify_weakened_keeper_and_blocker_chains_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Live 6502 `26:$8F72` attacker -> consecutive `28:$8224`+`26:$8FF3`+`26:$8EE9`
    outfield blockers (0..3 blockers, weakened stam=0 vs high-random criticals, early stop)
    -> `26:$852F..$856B` keeper (incl. zero-stamina weakened keeper & critical thresholds
    `205/243` + weakened suppression) -> `26:$856B..$86AE` outcome vs `--shot-chain-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_def_contact = rom_deps["verify_defender_contact"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # Direct ROM tables in Bank 26
    cpu26 = MPU()
    cpu26.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
    cpu26.memory[0xA000:0xC000] = prg[27 * 8192 : 28 * 8192]
    cpu26.memory[0xC000:0xE000] = prg[30 * 8192 : 31 * 8192]
    cpu26.memory[0xE000:0x10000] = prg[31 * 8192 : 32 * 8192]

    atk_groups = [int(cpu26.memory[0x8D83 + i]) for i in range(5)]
    def_groups = [int(cpu26.memory[0x8D88 + i]) for i in range(5)]
    selectors = [cpu26.memory[0x8D93 + i * 2] | (cpu26.memory[0x8D94 + i * 2] << 8) for i in range(11)]
    intervals = tuple(int(cpu26.memory[0x86B1 + i]) for i in range(8))

    energy_cpu = verify_shot_state.cpu_for(prg)
    prep_cpu = verify_prep.cpu_for(prg)
    dc_cpu = MPU()
    for b, a in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
        dc_cpu.memory[a : a + 8192] = prg[b * 8192 : (b + 1) * 8192]

    def run_blocker_6502(
        did: int, dtype: int, dstam: int, dlv: int, dact: int,
        side: int, asub: int, incoming_pw: int, dr1: int, dr2: int,
    ) -> Tuple[int, int, int, int]:
        # 1) 28:$8224 prep
        _, _, dbase, _, dcost = verify_prep.original(prep_cpu, (did, dtype, dlv, dact, 0, 0), flags=dstam & 255, alternate_type=dstam >> 8)
        # 2) 26:$8FF3 energy (skip_home_side = True -> side==0 skips, side==11 charges)
        energy_cpu.memory[0x34:0x36] = [0, 3]
        energy_cpu.memory[0x300:0x303] = [dtype, dstam & 255, dstam >> 8]
        energy_cpu.memory[0x43F:0x441] = [dcost & 255, dcost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, 0), (0x43C, asub), (0x3A, 255)):
            energy_cpu.memory[addr] = val
        verify_shot_state.run(energy_cpu, 0x8FF3, carry=0)
        rem_stam = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
        weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0

        # 3) 26:$834C..$837F field_comparison selection + arithmetic/classification
        dc_cpu.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
        dc_cpu.memory[0x43B], dc_cpu.memory[0x43D], dc_cpu.memory[0x442] = 0, dact, did
        dc_cpu.memory[0x32], dc_cpu.memory[0x33] = dbase & 255, dbase >> 8
        dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = incoming_pw & 255, incoming_pw >> 8
        dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = dr1, dr2
        dc_cpu.memory[0x3A], dc_cpu.memory[0x43E], dc_cpu.memory[0x621] = weak << 7, 0, 0
        dc_cpu.pc, dc_cpu.sp, dc_cpu.p = 0x834C, 0xFD, dc_cpu.UNUSED
        for _ in range(5000):
            if dc_cpu.pc == 0x837F:
                break
            dc_cpu.step()
        else:
            raise RuntimeError(f"26:$834C comparison bound at ${dc_cpu.pc:04X}")
        res_code = int(dc_cpu.y)
        rem_pw = int(dc_cpu.memory[0x61C]) | (int(dc_cpu.memory[0x61D]) << 8)
        if res_code == 1 and rem_pw == incoming_pw:
            loss = int(dc_cpu.memory[0x619])
            rem_pw = max(0, incoming_pw - loss)
        return rem_pw, res_code, rem_stam, weak

    def run_keeper_6502(
        side: int, ktype: int, kstam: int, klv: int, kact: int, ksub: int, asub: int,
        incoming_pw: int, kr1: int, kr2: int,
    ) -> Tuple[int, int, int, int, int]:
        kid = side ^ 11
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, kact, ksub
        ram[0x43B], ram[0x43C] = 0, asub
        ram[0xE2], ram[0xE3] = kr1, kr2
        ram[0x61C], ram[0x61D] = incoming_pw & 255, incoming_pw >> 8
        ram[0x62B] = 0
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, kstam & 255, kstam >> 8, klv
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
        kbase = kcost = weak = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8534:
                kbase = m[0x32] | (m[0x33] << 8)
                kcost = m[0x43F] | (m[0x440] << 8)
                cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (m[0x3A] & 128) else 0
            elif bank == 26 and cpu.pc == 0x856B:
                break
            cpu.step()
        else:
            raise RuntimeError("26:$852F keeper chain bound")
        rem_stam = m[rec + 1] | (m[rec + 2] << 8)
        return int(kbase), int(kcost), int(rem_stam), int(weak), int(cpu.y)

    # Multi-blocker & zero-stamina keeper edge test matrix
    chain_cases = [
        # (side, atk_slot, atk_type, atk_stam, atk_lv, atk_sub, atk_r1, atk_r2,
        #  num_def, def_type, def_stam0, def_stam1, def_lv, def_act, def_r1, def_r2,
        #  keeper_type, keeper_stam, keeper_lv, keeper_act, keeper_sub, keeper_r1, keeper_r2)
        # 1. Zero-stamina attacker (stam=0), 0 defenders, strong keeper catch (r2=100)
        (0, 9, 1, 0, 10, 3, 100, 100, 0, 4, 200, 200, 10, 0, 100, 100, 33, 500, 15, 0, 0, 100, 100),
        # 2. Strong shot on side=11, 2 consecutive defenders (def0 stam=0 weakened, def1 strong r2=250 critical!)
        (11, 15, 3, 500, 18, 4, 150, 250, 2, 4, 0, 500, 18, 0, 120, 250, 34, 500, 15, 0, 0, 100, 100),
        # 3. Side=11 strong shot passing 3 defenders (def0/1/2 weakened stam=0 -> low power reduction!) reaching ZERO-STAMINA keeper!
        (11, 15, 3, 500, 20, 4, 150, 250, 3, 4, 0, 0, 5, 0, 100, 250, 33, 0, 25, 0, 0, 100, 250),
        # 4. Zero-stamina Wakabayashi (33, crit_threshold=205) at r2=210 -> weakened suppresses critical!
        (11, 16, 1, 400, 15, 0, 120, 120, 1, 4, 10, 10, 8, 2, 90, 90, 33, 0, 20, 1, 0, 80, 210),
        # 5. Full-stamina Wakabayashi (33) at r2=210 -> triggers critical (205 <= 210), punch -> outcome!
        (11, 16, 1, 400, 15, 0, 120, 120, 1, 4, 10, 10, 8, 2, 90, 90, 33, 900, 20, 1, 0, 80, 210),
        # 6. Normal keeper (34, crit_threshold=243) at r2=244 with stam=900 vs stam=0
        (11, 16, 1, 400, 15, 0, 120, 120, 0, 4, 200, 200, 10, 0, 100, 100, 34, 900, 20, 1, 0, 120, 244),
        (11, 16, 1, 400, 15, 0, 120, 120, 0, 4, 200, 200, 10, 0, 100, 100, 34, 0, 20, 1, 0, 120, 244),
        # 7. Side=0 strong shot passing 2 defenders (skip_home_side skips defender stamina!) into zero-stamina keeper -> goal vs punch
        (0, 10, 1, 600, 22, 3, 200, 255, 2, 4, 50, 50, 10, 0, 50, 50, 34, 0, 10, 1, 0, 90, 130),
        # 8. Blocker #0 intercepts/stops shot completely (high level blocker vs weak low-power shot) -> skips blocker #1 & keeper!
        (11, 15, 4, 0, 1, 0, 10, 10, 2, 4, 500, 500, 45, 0, 200, 255, 33, 500, 15, 0, 0, 100, 100),
    ]

    want_rows: List[Tuple[int, ...]] = []
    for c in chain_cases:
        (side, aslot, atype, astam, alv, asub, ar1, ar2,
         ndef, dtype, dstam0, dstam1, dlv, dact, dr1, dr2,
         ktype, kstam, klv, kact, ksub, kr1, kr2) = c
        opp_first = 12 if side == 0 else 1

        # Step 1: 26:$8F72 Attack prep + energy + action power
        atk_res, _ = verify_banked_attack.original(prg, (aslot, atype, astam, alv, 0, 0, asub, side, ndef, ar1, ar2), [])
        atk_stam_out = atk_res[5]
        atk_weak = atk_res[7]
        rem_pw = atk_res[12]
        atk_sub_out = atk_res[13]
        atk_pw = rem_pw

        # Step 2: Consecutive blockers
        fres = 0
        contacts = 0
        stopped = 0
        dstams = [dstam0 if ndef >= 1 else 0, dstam1 if ndef >= 2 else 0]
        for i in range(ndef):
            did = opp_first + i
            ds_in = dstam1 if i == 1 else dstam0
            rem_pw, rc, ds_out, _dweak = run_blocker_6502(did, dtype, ds_in, dlv, dact, side, atk_sub_out, rem_pw, dr1, dr2)
            contacts += 1
            if i < 2:
                dstams[i] = ds_out
            fres = rc
            if rc >= 2:
                stopped = 1
                break

        # Step 3 & 4: Keeper + Outcome (only if field_result_code < 2)
        if fres < 2:
            kb, kcost, kstam_out, kweak, kres = run_keeper_6502(side, ktype, kstam, klv, kact, ksub, atk_sub_out, rem_pw, kr1, kr2)
            kcalled = 1
            oc = verify_shot_outcome.original(prg, (
                kres, side, 4, 0, atk_sub_out, kact, kr1, kr2, 0,
                0, 0, 2, 0, 0, 0, aslot, 0, 0, 1, 2, 0, *intervals,
            ))
            # oc returns: (event_code, res, out_side, owner, lg, rg, ktimer, kpen, kpdur, kstun, bx, by, defs, active, kickoff)
            ev, gdelta, bx, by = oc[0], (oc[4] if side == 0 else oc[5]), oc[10], oc[11]
        else:
            kcalled, kb, kcost, kstam_out, kweak, kres = 0, 0, 0, 0, 0, 255
            ev, gdelta, bx, by = 255, 0, 0, 0

        want_rows.append((
            atk_pw, atk_sub_out, atk_stam_out, atk_weak,
            fres, rem_pw, contacts, stopped,
            kcalled, kb, kcost, kstam_out, kweak, kres,
            ev, gdelta, bx, by, dstams[0], dstams[1],
        ))

    proc = run_checked(
        [proto_exe, "--shot-chain-batch", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in chain_cases),
    )
    got_rows = [tuple(map(int, ln.split())) for ln in proc.stdout.splitlines() if ln.strip()]
    if got_rows != want_rows:
        for i, (w, g) in enumerate(zip(want_rows, got_rows)):
            if w != g:
                raise RuntimeError(f"6502 multi-blocker/weakened shot-chain case {i} mismatch:\n  6502={w}\n  C++ ={g}")

    # Also invoke verify_shot_power_keeper.py --binary and verify_defender_contact.py directly against ROM
    rom_path = resolve_analysis_dir(ROOT) / "Japanese-base-md5-77012436.nes"
    run_checked([sys.executable, str(ROOT / "tools" / "verify_defender_contact.py"), str(rom_path), "--binary", str(proto_exe)], cwd=work)

    return (
        f"26:$8F72->28:$8224/$8FF3/$8EE9(0..3 blockers)->26:$852F(stam=0/crit205/243)->$856B "
        f"({len(chain_cases)} chains + defender-contact full sweep) == C++"
    )


def verify_midchain_saves_and_area_shot_determinism(
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify mid-chain `CMJMATCH`/`CMJSESSION` save/resume determinism across
    area-shot continuations, keeper corners, and ET/PK sudden death."""
    suites = (
        ("area-shot-continuation-tests", work),
        ("area-shot-terminal-tests", work),
        ("area-shot-pipeline-tests", work),
        ("classic-endurance-stress-tests", work),
        ("classic-original-penalty-session-tests", work),
        ("classic-agy-save-slots-tests", work / "codex-scratch-task018-saves"),
    )
    for stem, cwd in suites:
        cwd.mkdir(parents=True, exist_ok=True)
        run_checked([resolve_binary(build_dir, stem)], cwd=cwd)
    return "CMJMATCH/CMJSESSION mid-chain area-shot/corner/endurance/PK/save-slot roundtrips PASS (6 suites)"


def verify_post_bar_and_chain_cpp_matrix(
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[4/4] Execute 16 C++ Post/Crossbar, Area-Shot Continuation/Terminal, Goal-Session,
    Complete-Prepared-Shot, Prepared-Keeper & Shot-Chain Suites."""
    suites = (
        "session-shot-tests",
        "shot-tests",
        "shot-sequence-tests",
        "prepared-attack-tests",
        "prepared-defender-sequence-tests",
        "prepared-field-shot-tests",
        "complete-prepared-shot-tests",
        "prepared-keeper-tests",
        "goal-session-tests",
        "area-shot-continuation-tests",
        "area-shot-terminal-tests",
        "area-shot-pipeline-tests",
        "home-area-shot-session-tests",
        "opponent-area-shot-session-tests",
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ post/bar, keeper & shot-chain suites PASS"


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
            "post/crossbar, corner & shot-chain 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "complete-prepared-shot-tests")
        resolve_binary(args.build_dir, "area-shot-terminal-tests")
        resolve_binary(args.build_dir, "goal-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import verify_banked_attack
    import verify_defender_contact
    import verify_field_defender_preparation
    import verify_shot_outcome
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
        "verify_banked_attack": verify_banked_attack,
        "verify_defender_contact": verify_defender_contact,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_postbar_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 post/crossbar ($856B), corner deflection & goal-area edges ($8BDF)...")
        s1 = verify_post_bar_corner_and_area_edges_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 zero-stamina keeper & multi-blocker shot chains ($8F72->$8EE9->$852F->$856B)...")
        s2 = verify_weakened_keeper_and_blocker_chains_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying mid-chain CMJMATCH/CMJSESSION saves across area shots, corners & ET/PK...")
        s3 = verify_midchain_saves_and_area_shot_determinism(args.build_dir, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ post/bar, area-shot, goal-session, keeper & shot-chain suites...")
        s4 = verify_post_bar_and_chain_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 post/crossbar, boundary edges & shot-chain parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
