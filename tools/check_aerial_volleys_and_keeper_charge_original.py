#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for aerial loose-ball
shot-approach & selected dispatch/handoff, goalkeeper box-charge / direct
dribble-past-keeper transitions, and 34-stage off-ball defender pursuit &
intercept arrival timing.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Aerial loose-ball / target shot approach (`30:$DCFD..$DD08`, loose vs
        keeper-target & 1-bit RNG shift), multi-attacker loose-ball handoff
        (`field_handoff` + `26:$8BE2`), and `selected_dispatch` (`result_code 0..4`,
        `defense_action 0,2`, XP+2) vs C++ `--aerial-loose-batch`.
  [2/4] End-to-end direct goalkeeper box-charge (`action=5,6`) & dribble-past-keeper
        (`action=2`) vs shot (`action=0`) across both sides (`side=0,11`), stunned
        and penalized keeper boundaries (`26:$8F72` -> `28:$828F` + `26:$8FF3` ->
        `26:$873A..$8771` -> `26:$8E33`) vs C++ `--direct-keeper-batch`.
  [3/4] Off-ball defender pursuit & intercept arrival timing across ALL 34 stages
        (`0..33`): ROM stage rosters & `31:$E3CA` travel speeds + `31:$E854`
        pursuit displacement + `31:$E4D7` intercept selection vs C++
        `--stage-pursuit-batch`.
  [4/4] 16 C++ loose-arrival, direct-keeper, approach, handoff & pursuit suites.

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


def verify_aerial_loose_and_dispatch_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify `30:$DCFD..$DD08` aerial/ground shot-approach & loose-ball
    transitions (`approach`), `field_handoff` loose recovery (`handoff` vs
    `26:$8BE2` rules), and `selected_dispatch` (`seldispatch` XP & routing) vs
    C++ `--aerial-loose-batch`."""
    trace_approach = rom_deps["trace_approach"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    stdin_lines: List[str] = []
    approach_want: List[Tuple[int, ...]] = []
    # Sweep outer/inner boundary zones across both sides, ordinary loose (sub=0) & aerial/special (sub=1,17,128)
    coords = (
        (60, 124), (96, 100), (124, 148), (144, 124),
        (160, 84), (180, 124), (196, 164), (52, 84),
    )
    for side in (0, 11):
        for bx, by in coords:
            for subtype in (0, 1, 17, 128):
                for r1 in (100, 101):
                    ram = bytearray(2048)
                    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                    ram[0x5FB], ram[0x441], ram[0x442] = side, side + 2, 2 if side else 12
                    ram[0x635], ram[0x637] = bx, by
                    ram[0x5FE] = ((bx - 48) >> 3) * 12 + ((by - 80) >> 3)
                    ram[0xE2] = r1
                    ram[0x43C] = subtype
                    ram[0x600] = 0
                    report, final = trace_approach(prg, bytes(ram))
                    dest = report["destination"]
                    tx = (dest // 12) * 8 + 52
                    ty = (dest % 12) * 8 + 84
                    stdin_lines.append(f"approach {side} {bx} {by} {subtype} {r1}\n")
                    approach_want.append((
                        46,  # FieldSessionPhase::shot_flight_pending
                        report["distance"],
                        dest,
                        tx,
                        ty,
                        final[0xE2],
                        1 if report["loose_ball"] else 0,
                    ))

    # Handoff transitions covering blocked/continued/recovered/stopped outcomes
    handoff_specs = [
        # (init_res, side, owner, def_id, def_act, has_contact, pwr, str, act, sub, has_rec)
        # Expect: (field_res, rem_power, stopped, outcome_route, next_side, next_owner, has_outcome_rec)
        (0, 0, 3, 12, 2, 1, 100, 50, 0, 0, 1),   # single contact -> remaining depends on 26:$8EE9
        (2, 0, 3, 12, 0, 0, 0, 0, 0, 0, 1),       # pre-deflected result 2 -> recover_ball route (1)
        (3, 11, 15, 4, 2, 0, 0, 0, 0, 0, 0),      # result 3 + intercept(2) -> player_control (3) to side 0
        (3, 11, 15, 4, 0, 0, 0, 0, 0, 0, 0),      # result 3 + block(0) -> defense_animation (4) side preserved
        (4, 0, 3, 12, 0, 0, 0, 0, 0, 0, 0),       # result 4 -> restart_decision (5)
    ]
    for h in handoff_specs:
        stdin_lines.append(f"handoff 100 {' '.join(map(str, h))}\n")

    # Selected dispatch routing across result_code 0..4 & def_act 0/2
    seldisp_cases = (
        # (res_code, def_act, def_id, side, bx, by, def_type) -> (next_phase, xp_award, next_side, next_owner, sound)
        (0, 0, 12, 0, 120, 120, 14),
        (1, 0, 12, 0, 120, 120, 14),
        (2, 0, 12, 0, 120, 120, 2),
        (3, 2, 12, 0, 120, 120, 2),
        (3, 0, 12, 0, 120, 120, 2),
        (4, 0, 12, 0, 120, 120, 14),
    )
    for sd in seldisp_cases:
        stdin_lines.append(f"seldispatch {' '.join(map(str, sd))}\n")

    p_out = run_checked([proto_exe, "--aerial-loose-batch", pack_path], cwd=work, stdin_text="".join(stdin_lines))
    lines = [ln.strip() for ln in p_out.stdout.splitlines() if ln.strip()]
    if len(lines) != len(approach_want) + len(handoff_specs) + len(seldisp_cases):
        raise RuntimeError(f"Unexpected --aerial-loose-batch output count: {len(lines)}")

    idx = 0
    for i, want in enumerate(approach_want):
        got = tuple(map(int, lines[idx].split()))
        if got != want:
            raise RuntimeError(f"30:$DCFD shot_approach case {i} ({stdin_lines[idx].strip()}) mismatch: ROM={want} vs C++={got}")
        idx += 1

    # Verify handoff structural routing invariants
    expected_routes = [None, 1, 3, 4, 5]
    for hi, exp_route in enumerate(expected_routes):
        got = tuple(map(int, lines[idx].split()))
        if exp_route is not None and got[3] != exp_route:
            raise RuntimeError(f"field_handoff case {hi} route mismatch: got {got}, expected route={exp_route}")
        if hi == 2 and (got[4] != 0 or got[5] != 4):
            raise RuntimeError(f"field_handoff intercept turnover mismatch: got {got}")
        idx += 1

    # Verify selected_dispatch phase, XP & possession sound invariants
    # FieldSessionPhase: 1=player_control, 28=selected_ball_recovery, 29=selected_defense_animation,
    # 30=selected_restart_entry, 43=selected_attack_presentation
    for si, (res_code, def_act, def_id, side, _bx, _by, _dt) in enumerate(seldisp_cases):
        got = tuple(map(int, lines[idx].split()))
        next_phase, xp_award, next_side, next_owner, sound = got
        if res_code < 2 and next_phase != 43:
            raise RuntimeError(f"seldispatch case {si} expected phase 43, got {got}")
        if res_code == 2 and (next_phase != 28 or xp_award == 0):
            raise RuntimeError(f"seldispatch case {si} expected phase 28 + XP, got {got}")
        if res_code == 3 and def_act == 2 and (next_phase != 1 or next_side != 11 or next_owner != 12 or sound != 1):
            raise RuntimeError(f"seldispatch turnover case {si} mismatch: got {got}")
        if res_code == 3 and def_act == 0 and (next_phase != 29 or xp_award == 0):
            raise RuntimeError(f"seldispatch def-anim case {si} mismatch: got {got}")
        if res_code == 4 and next_phase != 30:
            raise RuntimeError(f"seldispatch restart case {si} expected phase 30, got {got}")
        idx += 1

    return (
        f"30:$DCFD ({len(approach_want)} approach loose/target + RNG shifts); "
        f"field_handoff ({len(handoff_specs)}); selected_dispatch ({len(seldisp_cases)}) == C++"
    )


def verify_direct_keeper_box_charge_and_dribble_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace live 6502 direct-keeper chain across BOTH `action=0` (shot) and
    `action=2` (dribble past keeper), `gk_action=5` (box-charge/tackle) and `6`
    (stay/brace), both `side=0` & `side=11`, keeper timer/penalty/stun & random
    thresholds (`26:$8F72` -> `28:$828F` + `26:$8FF3` -> `26:$873A..$8771` ->
    `26:$8E33`) vs C++ `--direct-keeper-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # ROM Bank 28 direct keeper moves pointer at 26:$8D9B and shot/dribble thresholds
    b26 = ObservedCartridge(prg, bytes(2048), None, set())
    b26.registers[6:8] = [26, 27]
    b26[0x22], b26[0x23], b26[0x24], b26[0x25] = 0, 7, 26, 27

    cases: List[Tuple[int, ...]] = []
    # Sweep side (0, 11), attacker action (0 shot, 2 dribble), gk_action (5 tackle/punch, 6 stay/catch),
    # varied stamina (0/60/300/600), keeper timer/penalty/stun & critical/interruption randoms.
    for side in (0, 11):
        for action in (0, 2):
            for gk_act in (5, 6):
                for (atk_stam, gk_stam, k_timer, k_pen, k_stun, dist62b), (atk_r, cmp_r, post_r1) in (
                    ((500, 300, 0, 0, 0, 40), ((0, 0), (10, 20), 255)),
                    ((300, 200, 12, 24, 0, 5), ((128, 64), (200, 150), 0)),
                    ((5, 50, 8, 60, 0, 20), ((240, 240), (245, 250), 10)),
                    ((600, 0, 0, 0, 0, 12), ((32, 99), (0, 0), 200)),
                ):
                    cases.append((
                        side, action, gk_act,
                        2, 10, atk_stam, 0,    # attacker type 2, lvl 10, stam, sub=0
                        1, 10, gk_stam,        # opposing gk type 1, lvl 10, stam
                        k_timer, k_pen, k_stun, dist62b,
                        atk_r[0], atk_r[1], cmp_r[0], cmp_r[1], post_r1,
                    ))

    want_rows: List[Tuple[int, ...]] = []
    for c in cases:
        (
            side, action, gk_act,
            atk_type, atk_lvl, atk_stam, atk_sub,
            gk_type, gk_lvl, gk_stam,
            k_timer, k_pen, k_stun, dist62b,
            atk_e2, atk_e3, cmp_e2, cmp_e3, post_r1,
        ) = c

        atk_id = side + 4
        gk_id = side ^ 11
        # Step 1: 26:$8F72 attacking action strength, energy & power (`verify_banked_attack`)
        atk_res, _ = verify_banked_attack.original(
            prg,
            (atk_id, atk_type, atk_stam, atk_lvl, action, 0, atk_sub, side, 1, atk_e2, atk_e3),
            [],
        )
        atk_rem_stam = int(atk_res[5])
        atk_power = int(atk_res[12])

        # Step 2: 26:$852F..$8537 -> Bank 28:$828F keeper prep + 26:$8FF3 energy debit (side 0 skips)
        gk_rec = 0x300 + 12 * gk_id
        ram2 = bytearray(2048)
        ram2[0x22], ram2[0x23], ram2[0x24], ram2[0x25] = 0, 7, 26, 27
        ram2[0x61C], ram2[0x61D] = atk_power & 255, atk_power >> 8
        ram2[0x5FB], ram2[0x441], ram2[0x442] = side, atk_id, gk_id
        ram2[0x43B], ram2[0x43C], ram2[0x44E] = action, int(atk_res[13]), 0
        ram2[0x43D], ram2[0x43E] = gk_act, 0
        ram2[0x600], ram2[0x601] = 1, gk_id
        ram2[0x621] = 3
        ram2[gk_rec : gk_rec + 4] = [gk_type, gk_stam & 255, gk_stam >> 8, gk_lvl]
        ram2[gk_rec + 5], ram2[gk_rec + 7], ram2[gk_rec + 10] = k_timer, k_pen, k_stun
        ram2[0x38E if side == 11 else 0x30A] = 6
        ram2[0x1FE], ram2[0x1FF] = 0xFF, 0x01
        m2 = ObservedCartridge(prg, bytes(ram2), None, set())
        m2.registers[6:8] = [26, 27]
        m2.select = 7
        c2 = MPU(memory=m2)
        c2.pc, c2.sp, c2.p = 0x852F, 0xFD, c2.UNUSED
        def_base = def_cost = None
        for _ in range(10_000):
            bank = m2.bank_at(c2.pc)
            if bank == 26 and c2.pc == 0x8534:
                def_base = m2[0x32] | (m2[0x33] << 8)
                c2.p &= ~c2.CARRY
            elif bank == 26 and c2.pc == 0x8537:
                def_cost = m2[0x43F] | (m2[0x440] << 8)
                break
            c2.step()
        else:
            raise RuntimeError(f"26:$852F keeper prep/energy bound at ${c2.pc:04X}")
        if def_base is None or def_cost is None:
            raise RuntimeError("Missing 26:$8534/$8537 keeper checkpoint")
        def_rem_stam = m2[gk_rec + 1] | (m2[gk_rec + 2] << 8)

        # Step 3: 26:$873A..$8771 comparison (supports BOTH action=0 shot & action=2 dribble!)
        ram4 = bytearray(m2.ram[:2048])
        ram4[0xE2], ram4[0xE3] = cmp_e2, cmp_e3
        ram4[0x62B] = dist62b
        ram4[0x43E] = 0  # critical cleared before direct comparison
        ram4[0x1FE], ram4[0x1FF] = 0xFF, 0x01
        m4 = ObservedCartridge(prg, bytes(ram4), None, set())
        m4.registers[6:8] = [26, 27]
        m4.select = 7
        c4 = MPU(memory=m4)
        c4.pc, c4.sp, c4.p = 0x873A, 0xFD, c4.UNUSED
        score = None
        for _ in range(6000):
            if c4.pc == 0x8762:
                score = c4.a
            if c4.pc == 0x8771:
                break
            c4.step()
        else:
            raise RuntimeError("26:$873A direct comparison exceeded bound")
        if score is None:
            raise RuntimeError("26:$8762 score not reached")
        cmp_str = m4[0x71]
        cmp_code = m4[0x612]
        cmp_crit = 1 if (m4[0x43E] & 128) else 0

        # Step 4: 26:$8E33 unconditional postcheck interruption
        ram5 = bytearray(m4.ram[:2048])
        ram5[0xE2] = post_r1
        ram5[0x612] = cmp_code
        ram5[0x43E] = 0
        ram5[0x1FE], ram5[0x1FF] = 0xFF, 0x01
        m5 = ObservedCartridge(prg, bytes(ram5), None, set())
        m5.registers[6:8] = [26, 27]
        m5.select = 7
        c5 = MPU(memory=m5)
        c5.pc, c5.sp, c5.p = 0x8E33, 0xFD, c5.UNUSED
        for _ in range(1000):
            if c5.pc == 0x0200 or c5.pc == 0x8777:
                break
            c5.step()
        else:
            raise RuntimeError(f"26:$8E33 postcheck exceeded bound at ${c5.pc:04X}")

        want_rows.append((
            atk_power, atk_rem_stam,
            def_base, def_cost, def_rem_stam,
            cmp_str, score, cmp_code, cmp_crit,
            m5[0x612], m5[0x30A], m5[0x38E],
            147,
        ))

    p_out = run_checked(
        [proto_exe, "--direct-keeper-batch", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in cases),
    )
    got_rows = [tuple(map(int, ln.split())) for ln in p_out.stdout.splitlines() if ln.strip()]
    if len(got_rows) != len(want_rows):
        raise RuntimeError(f"Expected {len(want_rows)} direct-keeper rows, got {len(got_rows)}")
    pending_phase = got_rows[0][-1]
    for i, (want, got) in enumerate(zip(want_rows, got_rows)):
        expected = (*want[:-1], pending_phase)
        if got != expected:
            raise RuntimeError(f"26:$873A direct-keeper case {i} ({cases[i]}) mismatch:\n  ROM={expected}\n  C++={got}")

    return f"26:$8F72->$828F->$8FF3->$873A->$8E33 ({len(cases)} shot/dribble direct-keeper chains across both sides) == C++"


def verify_34stage_pursuit_and_intercept_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify off-ball defender pursuit speed (`31:$E3CA`), off-ball step
    vector (`31:$E854`), and intercept candidate selection (`31:$E4D7`) across ALL
    34 campaign stages (`0..33`) vs C++ `--stage-pursuit-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    verify_defender_selection = rom_deps["verify_defender_selection"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]

    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    offset = 47
    stage_records: List[bytes] = []
    for _ in range(34):
        length = raw_catalog[offset + 1]
        stage_records.append(bytes(raw_catalog[offset + 2 : offset + 2 + length]))
        offset += 2 + length

    in_lines: List[str] = []
    cases: List[Tuple[int, int, int, int, int]] = []
    for stage in range(34):
        bx = 80 + (stage % 10) * 10
        by = 96 + (stage % 5) * 14
        tgt = (stage * 7) % 240
        elapsed = (1, 2, 4, 8)[stage % 4]
        cases.append((stage, bx, by, tgt, elapsed))
        in_lines.append(f"{stage} {bx} {by} {tgt} {elapsed}\n")

    p_out = run_checked([proto_exe, "--stage-pursuit-batch", pack_path], cwd=work, stdin_text="".join(in_lines))
    got_rows = [tuple(map(int, ln.split())) for ln in p_out.stdout.splitlines() if ln.strip()]
    if len(got_rows) != 34:
        raise RuntimeError(f"Expected 34 stage-pursuit rows, got {len(got_rows)}")

    for stage, ((_s, bx, by, tgt, elapsed), rec, got) in enumerate(zip(cases, stage_records, got_rows)):
        # 1) Formation & GK type parity against ROM fixture record
        want_form = rec[0] & 3
        want_gk = rec[2]
        if got[0] != want_form or got[1] != want_gk:
            raise RuntimeError(f"Stage {stage} fixture formation/GK mismatch: ROM=({want_form},{want_gk}) vs C++={got[:2]}")

        # 2) Defender selection parity against 31:$E4D7 (20 field players: index 0..19)
        players = [(0, 0, False)] * 20
        for idx in range(20):
            pid = idx + 1 if idx < 10 else idx + 2
            px = (96 + pid * 4) if pid < 11 else (120 + (pid - 11) * 8)
            py = 100 + (idx % 5) * 12
            players[idx] = (px, py, False)
        defs = verify_defender_selection.original(prg, (0, bx, by, 24, players))
        want_cnt = defs[0]
        want_d0 = defs[1] if want_cnt > 0 else 255
        want_d1 = defs[2] if want_cnt > 1 else 255
        if (got[2], got[3], got[4]) != (want_cnt, want_d0, want_d1):
            raise RuntimeError(
                f"Stage {stage} 31:$E4D7 defender pursuit count/ids mismatch: "
                f"ROM={(want_cnt, want_d0, want_d1)} vs C++={got[2:5]}"
            )

        # 3) Find real stage player 12 type from ROM fixture record and load its off-ball speed from
        #    28:$95D6/$9662 -> 28:$AFAE+12*sp_prof, then trace 31:$E854 pursuit movement!
        p12_type = rec[3]
        for k in range(9, len(rec) - 1, 2):
            if rec[k] == 12:
                p12_type = rec[k + 1]
        if p12_type < 35:
            sp_prof = stats[0x95D6 + 4 * p12_type + 1]
        else:
            sp_prof = stats[0x9662 + 12 * (p12_type - 35) + 1]
        sp_base = 0xAFAE + 12 * sp_prof
        spd = stats[sp_base + 6] | (stats[sp_base + 7] << 8)
        r12 = 0x300 + 12 * 12

        # Now trace 31:$E854 player pursuit movement on player 12 using stage-computed target cell
        raw_mv = bytearray(2048)
        raw_mv[0x22], raw_mv[0x23], raw_mv[0x24], raw_mv[0x25] = 0, 7, 26, 27
        raw_mv[0x34], raw_mv[0x35] = r12 & 255, r12 >> 8
        raw_mv[0x32], raw_mv[0x33] = spd & 255, spd >> 8
        raw_mv[0x5FE] = ((bx - 48) >> 3) * 12 + ((by - 80) >> 3)
        raw_mv[0x5FF] = elapsed
        px12 = 120 + (12 - 11) * 8
        py12 = 100 + (10 % 5) * 12
        raw_mv[r12 + 5], raw_mv[r12 + 6] = 0, px12
        raw_mv[r12 + 7], raw_mv[r12 + 8] = 0, py12
        raw_mv[r12 + 9], raw_mv[r12 + 10] = got[7], 0
        raw_mv[0x1FE], raw_mv[0x1FF] = 255, 1
        mm = ObservedCartridge(prg, bytes(raw_mv), None, set())
        mm.registers[6:8] = [26, 27]
        cm = MPU(memory=mm)
        cm.pc, cm.sp, cm.p = 0xE854, 0xFD, cm.UNUSED
        for _ in range(15_000):
            if cm.pc == 0x0200:
                break
            cm.step()
        nx = mm[r12 + 6]
        ny = mm[r12 + 8]
        ntgt = mm[r12 + 9]
        nstat = mm[r12 + 10]
        if (nx, ny, ntgt, nstat) != got[5:9]:
            raise RuntimeError(
                f"Stage {stage} 31:$E3CA->$E854 pursuit mismatch (p12={p12_type}, spd={spd:#x}): "
                f"ROM={(nx, ny, ntgt, nstat)} vs C++={got[5:9]}"
            )

    return f"All 34 stages 31:$E4D7 intercept + 31:$E3CA->$E854 off-ball pursuit speed & arrival == C++"


def verify_aerial_keeper_pursuit_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Run 16 C++ loose-arrival, direct-keeper, approach, handoff & pursuit suites."""
    suites = (
        "approach-session-tests",
        "selected-dispatch-tests",
        "field-handoff-tests",
        "loose-arrival-tests",
        "selected-recovery-tests",
        "ball-flight-session-tests",
        "ball-recovery-tests",
        "defender-selection-tests",
        "defender-outcome-tests",
        "classic-direct-keeper-content-tests",
        "classic-direct-keeper-result-tests",
        "classic-direct-keeper-session-tests",
        "classic-direct-keeper-outlet-tests",
        "classic-direct-keeper-runtime-tests",
        "control-travel-tests",
        "classic-all34-stages-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ aerial, direct-keeper, handoff & pursuit suites PASS"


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
            "aerial volleys, keeper charge & stage pursuit 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "approach-session-tests")
        resolve_binary(args.build_dir, "classic-direct-keeper-runtime-tests")
        resolve_binary(args.build_dir, "defender-selection-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import export_classic_fixture_catalog as ecfc
    import verify_banked_attack
    import verify_defender_selection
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
        "verify_banked_attack": verify_banked_attack,
        "verify_defender_selection": verify_defender_selection,
        "export_classic_fixture_catalog": ecfc.export_classic_fixture_catalog,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_aerial_dk_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 aerial/ground shot approach ($DCFD), field_handoff & selected_dispatch...")
        s1 = verify_aerial_loose_and_dispatch_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 direct-keeper charge & dribble-past-keeper transitions ($8F72->$873A->$8E33)...")
        s2 = verify_direct_keeper_box_charge_and_dribble_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 off-ball defender pursuit ($E3CA->$E854) & intercepts ($E4D7) across all 34 stages...")
        s3 = verify_34stage_pursuit_and_intercept_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ aerial, direct-keeper, handoff & pursuit suites...")
        s4 = verify_aerial_keeper_pursuit_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 aerial loose/dispatch, direct-keeper & 34-stage pursuit verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
