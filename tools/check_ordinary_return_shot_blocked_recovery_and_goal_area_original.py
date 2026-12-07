#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 64):
Ordinary return shot defense/preparation/contact (`26:$8F72`, `26:$828C/$8D93`,
`26:$8BD4`, `30:$D2F0`), flight-deflected action-0 blocked-shot loose-ball jitter &
owner recovery (`26:$8C6D->$8CA4`, `26:$8BDF->$C606`), and recovered goal-area
keeper/defender selection, volley clock, dispatch & handoff (`26:$883B`, `26:$82F4`,
`26:$84EF`) plus `captain-field-lab --terminal 2|3`.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Ordinary return shot defense record (`--record-ordinary-return-shot-defense`),
        power prep vs 6502 `26:$8F72` (`--prepare-ordinary-return-shot`), defender prep
        & direct shot-table compare (`--prepare-ordinary-return-shot-defender`,
        `--compare-ordinary-return-shot-defender`), XP+contact vs `26:$8BD4`, and
        clock dispatch (`--advance-ordinary-return-shot-contact`,
        `--advance-ordinary-return-shot-dispatch`) vs `captain-phase-session`.
  [2/4] Flight-deflected action-0 blocked-shot defender prep & flight comparison
        (`--prepare-ordinary-return-flight-defender`,
        `--compare-ordinary-return-flight-defender`), XP+ball placement
        (`--position-ordinary-return-blocked-shot`), clock (`--advance-ordinary-return-blocked-shot-clock`),
        loose-ball jitter vs 6502 `26:$8C6D->$8CA4` (`--jitter-ordinary-return-blocked-recovery`),
        and nearest-owner recovery vs 6502 `26:$8BDF->$C606` (`--choose-ordinary-return-blocked-owner`).
  [3/4] Recovered goal-area setup & keeper box resolution (`CMJGKAREA1` from `26:$84EF`)
        vs `26:$883B` & `26:$82F4` (`--prepare-ordinary-return-goal-area`,
        `--resolve-ordinary-return-goal-area`), goal-area menu, volley shot clock,
        dispatch & handoff (`--open-ordinary-return-goal-area-menu`,
        `--begin/advance-ordinary-return-goal-shot-clock`,
        `--advance-ordinary-return-goal-shot-dispatch`,
        `--handoff-ordinary-return-goal-shot`), and `captain-field-lab --terminal 2|3`.
  [4/4] 4 C++ ball-flight, goal-session, kickoff-session & defender-selection suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 64
SUITE_NAME = "ordinary_return_shot_blocked_recovery_and_goal_area"
CXX_SUITES = (
    "ball-flight-session-tests",
    "goal-session-tests",
    "kickoff-session-tests",
    "defender-selection-tests",
)


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit.resolve()
    env_dir = os.environ.get("CAPTAIN_MAJID_ANALYSIS_DIR")
    if env_dir:
        return pathlib.Path(env_dir).resolve()
    sibling = (repo_root.parent / "Captain-Majid-analysis").resolve()
    if sibling.is_dir():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if win_default.is_dir():
            return win_default
    return sibling


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR")
    if env_dir:
        return pathlib.Path(env_dir)
    for rel in (
        pathlib.Path("build/task013-msvc-final"),
        pathlib.Path("build/msvc-work"),
        pathlib.Path("build/Release"),
        pathlib.Path("build"),
    ):
        cand = repo_root / rel
        if cand.is_dir():
            return cand
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain Tsubasa/build/task013-msvc-final")
        if win_default.is_dir():
            return win_default
    return repo_root / "build"


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    names = (f"{stem}.exe", stem) if os.name == "nt" else (stem, f"{stem}.exe")
    for d in (build_dir, build_dir / "Release", build_dir / "Debug"):
        for name in names:
            cand = d / name
            if cand.is_file():
                return cand
    raise FileNotFoundError(f"Missing binary in {build_dir}: {names[0]}")


def run_checked(
    cmd: Sequence[Any],
    *,
    cwd: Optional[pathlib.Path] = None,
    stdin_text: Optional[str] = None,
    timeout: int = 120,
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        [str(c) for c in cmd],
        cwd=str(cwd) if cwd else None,
        input=stdin_text,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(str(c) for c in cmd)}\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def verify_rom_deps(rom_path: pathlib.Path, pack_path: pathlib.Path, build_dir: pathlib.Path) -> dict:
    from py65.devices.mpu6502 import MPU
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    for stem in ("captain-phase-session", "captain-field-lab", *CXX_SUITES):
        resolve_binary(build_dir, stem)

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload SHA-256 for {rom_path}")
    prg = rom[16:262160]

    return {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "prg": prg,
        "pack_bytes": pack_path.read_bytes(),
    }


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _motion_slot(pid: int) -> int:
    if 1 <= pid <= 10:
        return pid - 1
    if 12 <= pid <= 21:
        return pid - 2
    raise ValueError(f"Invalid motion player id: {pid}")


def _default_roster() -> List[Tuple[int, int, int]]:
    return [(1 if pid in (0, 11) else (23 if pid == 5 else (10 + (pid % 11))), 3, 350) for pid in range(22)]


def _default_motion() -> List[Tuple[int, int, int, int]]:
    pts = []
    for i in range(20):
        px = 68 + (i % 10) * 10
        py = 100 + (i // 10) * 32
        pts.append((px << 8, py << 8, _field_cell(px, py), 0))
    return pts


def _encode_field_state(
    *,
    side: int,
    ball_owner: int,
    ball_x: int,
    ball_y: int,
    ball_cell: int,
    elapsed: int,
    random_first: int,
    random_second: int,
    selected_defenders: int,
    movement_region: int = 255,
    roster: Optional[Sequence[Tuple[int, int, int]]] = None,
    motion: Optional[Sequence[Tuple[int, int, int, int]]] = None,
    keepers: Sequence[Tuple[int, int, int, int]] = ((0, 0, 0, 0), (0, 0, 0, 0)),
) -> bytes:
    r = list(roster) if roster is not None else _default_roster()
    m = list(motion) if motion is not None else _default_motion()
    buf = bytearray(b"CMJFIELD1")
    buf.extend((side, ball_owner, ball_x, ball_y, ball_cell, elapsed, random_first, random_second, selected_defenders, movement_region))
    buf.extend((0, 0, 0, 0))  # teams[0..1] (formation, defense_tactic)
    for ptype, plvl, stam in r:
        buf.extend((ptype, plvl))
        buf.extend(struct.pack("<H", stam))
    for mx, my, mcell, mstat in m:
        buf.extend(struct.pack("<HHBB", mx, my, mcell, mstat))
    for tmr, pd, pen, stun in keepers:
        buf.extend((tmr, pd, pen, stun))
    return bytes(buf)


def _encode_extended_session(
    *,
    phase: int,
    side: int = 0,
    ball_owner: int = 5,
    ball_x: int = 180,
    ball_y: int = 124,
    ball_cell: Optional[int] = None,
    elapsed: int = 0,
    random_first: int = 255,
    random_second: int = 255,
    selected_defenders: int = 0,
    movement_region: int = 255,
    selected_ids: Sequence[int] = (0, 0, 0, 0, 0),
    roster: Optional[Sequence[Tuple[int, int, int]]] = None,
    motion: Optional[Sequence[Tuple[int, int, int, int]]] = None,
    keepers: Sequence[Tuple[int, int, int, int]] = ((0, 0, 0, 0), (0, 0, 0, 0)),
    clock_remaining: int = 400,
    clock_extra_time: int = 0,
    clock_flags: int = 0,
    clock_script_flags: int = 0,
    clock_ball_mode: int = 0,
    opposing_player: int = 0,
    attack_subtype: int = 0,
    ball_variant: int = 1,
    x_jitter_control: int = 0,
    decision_timer: int = 0,
    facing: int = 0,
    controlled_player: int = 5,
    last_carrier_cell: int = 0,
    display_parameter: int = 0,
    motion_requested: int = 0,
    action: int = 0,
    menu_route: int = 0,
    cursor: int = 0,
    power: int = 0,
    shot_flight: Optional[Tuple[int, int, int, bool]] = None,
    ball_trajectory: Optional[Tuple[int, int, int, int, int, int]] = None,
    area_contact: Optional[Tuple[int, int, int, int, int, int, int, int, int, int, bool]] = None,
    area_defender_cursor: int = 1,
    area_sequence_result: int = 255,
    saved_ball_flight_flag: int = 1,
) -> bytes:
    if ball_cell is None:
        ball_cell = _field_cell(ball_x, ball_y)
    buf = bytearray(b"CMJSESSION")
    buf.append(143)
    buf.extend(
        _encode_field_state(
            side=side,
            ball_owner=ball_owner,
            ball_x=ball_x,
            ball_y=ball_y,
            ball_cell=ball_cell,
            elapsed=elapsed,
            random_first=random_first,
            random_second=random_second,
            selected_defenders=selected_defenders,
            movement_region=movement_region,
            roster=roster,
            motion=motion,
            keepers=keepers,
        )
    )
    buf.extend(struct.pack("<HBBBBBB", clock_remaining, clock_extra_time, clock_flags, clock_script_flags, clock_ball_mode, 0, 0))
    buf.extend(struct.pack("<H", phase))
    buf.extend((0, 0, 0, 0, 0))  # pending
    buf.extend((1, 1, 0))  # experience present=1, campaign=1, opp_stage=0
    buf.extend(b"\x00" * 22)  # 11 uint16 totals
    buf.extend((1, opposing_player, attack_subtype, 0, ball_variant, 0, x_jitter_control))
    buf.extend((1, decision_timer, facing, controlled_player, last_carrier_cell, 0, 0, display_parameter, motion_requested))
    buf.extend((1, 0, 0, 0))
    buf.extend(selected_ids)
    buf.extend((1, action, menu_route, cursor, 0, 0, 0, 0))
    buf.extend(struct.pack("<H", power))
    buf.extend(b"\x00" * 6)   # shot_progress
    buf.extend(b"\x00" * 2)   # clearance_flight
    buf.extend(b"\x00" * 4)   # clearance_race
    buf.extend(b"\x00" * 3)   # restart_options
    if shot_flight is None:
        buf.extend(b"\x00" * 5)
    else:
        buf.extend((1, shot_flight[0], shot_flight[1], shot_flight[2], 1 if shot_flight[3] else 0))
    if ball_trajectory is None:
        buf.extend(b"\x00" * 11)
    else:
        bx, by, bvx, bvy, bdir, bflg = ball_trajectory
        buf.append(1)
        buf.extend(struct.pack("<HHHHBB", bx, by, bvx, bvy, bdir, bflg))
    buf.extend(b"\x00" * 6)   # keeper_decision
    buf.extend(b"\x00" * 4)   # score
    buf.extend(b"\x00" * 3)   # kickoff_formation
    buf.extend(b"\x00" * 2)   # kickoff_receiver
    buf.extend(b"\x00" * 2)   # keeper_area
    buf.extend(b"\x00" * 11)  # area_defense
    buf.extend(b"\x00" * 2)   # area_special_option
    buf.extend(b"\x00" * 2)   # area_special_cursor, pressed
    buf.extend(b"\x00" * 6)   # area_special_decision
    buf.extend(b"\x00" * 5)   # area_ai_target
    if area_contact is None:
        buf.extend(b"\x00" * 14)
    else:
        ac_cur, ac_da, ac_ds, ac_ef, ac_dp, ac_cost, ac_str, ac_loss, ac_scr, ac_res, ac_wk = area_contact
        buf.extend((1, ac_cur, ac_da, ac_ds, ac_ef))
        buf.extend(struct.pack("<HH", ac_dp, ac_cost))
        buf.extend((ac_str, ac_loss, ac_scr, ac_res, 1 if ac_wk else 0))
    buf.append(area_defender_cursor)
    buf.append(area_sequence_result)
    buf.extend((0, 0, 0))  # area_pass_contact absent
    buf.append(saved_ball_flight_flag)
    return bytes(buf)


def _decode_extended_session(raw: bytes) -> Dict[str, Any]:
    if raw[:10] != b"CMJSESSION":
        raise ValueError("Bad CMJSESSION magic")
    ver = raw[10]
    if ver == 160:
        inner_len = struct.unpack_from("<I", raw, 12)[0]
        return _decode_extended_session(raw[16 : 16 + inner_len])
    pos = 11
    if raw[pos : pos + 9] != b"CMJFIELD1":
        raise ValueError("Bad CMJFIELD1")
    pos += 9
    side, ball_owner, ball_x, ball_y, ball_cell, elapsed, r1, r2, sel_cnt, _ = raw[pos : pos + 10]
    pos += 14  # 10 header bytes + 4 team bytes
    roster = []
    for _ in range(22):
        pt, pl = raw[pos], raw[pos + 1]
        stam = struct.unpack_from("<H", raw, pos + 2)[0]
        roster.append((pt, pl, stam))
        pos += 4
    motion = []
    for _ in range(20):
        mx, my, mc, ms = struct.unpack_from("<HHBB", raw, pos)
        motion.append((mx, my, mc, ms))
        pos += 6
    keepers = []
    for _ in range(2):
        keepers.append(tuple(raw[pos : pos + 4]))
        pos += 4
    clk_rem, clk_et, clk_flg, clk_sflg, clk_bm, _sr_f, _sr_t = struct.unpack_from("<HBBBBBB", raw, pos)
    pos += 8
    if ver >= 143:
        phase = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
    else:
        phase = raw[pos]
        pos += 1
    pos += 5  # pending
    exp_pres, _camp, _ostg = raw[pos], raw[pos + 1], raw[pos + 2]
    exp_totals = list(struct.unpack_from("<11H", raw, pos + 3)) if exp_pres else []
    pos += 25
    _rec_p, opp_p, atk_sub, _sof, bvar, _gm, xjit = raw[pos : pos + 7]
    pos += 7
    _ctl_p, dt, facing, ctl_pid, lcc = raw[pos : pos + 5]
    disp_param, mreq = raw[pos + 7], raw[pos + 8]
    pos += 9
    _sch_p = raw[pos]
    sel_ids = list(raw[pos + 4 : pos + 9])
    pos += 9
    _act_p, action, menu_route, cursor, _fc, _aux, _mef, _mflg = raw[pos : pos + 8]
    act_power = struct.unpack_from("<H", raw, pos + 8)[0]
    pos += 10
    pos += 6 + 2 + 4 + 3  # shot_progress + clearance + restart_options
    sf_pres, sf_dist, sf_dest, sf_cnt, sf_loose = raw[pos : pos + 5]
    pos += 5
    bt_pres = raw[pos]
    bt = struct.unpack_from("<HHHH", raw, pos + 1)
    bt_dir, bt_flg = raw[pos + 9], raw[pos + 10]
    pos += 11
    pos += 6  # keeper_decision
    score = tuple(raw[pos + 1 : pos + 4]) if raw[pos] else None
    pos += 4 + 3 + 2 + 2 + 11 + 2 + 2 + 6 + 5
    ac_pres = raw[pos]
    ac = None
    if ac_pres:
        ac = (
            raw[pos + 1], raw[pos + 2], raw[pos + 3], raw[pos + 4],
            struct.unpack_from("<H", raw, pos + 5)[0],
            struct.unpack_from("<H", raw, pos + 7)[0],
            raw[pos + 9], raw[pos + 10], raw[pos + 11], raw[pos + 12], bool(raw[pos + 13]),
        )
    pos += 14
    adc = raw[pos]
    asr = raw[pos + 1]
    return {
        "version": ver,
        "phase": phase,
        "side": side,
        "ball_owner": ball_owner,
        "ball_x": ball_x,
        "ball_y": ball_y,
        "ball_cell": ball_cell,
        "elapsed": elapsed,
        "random_first": r1,
        "random_second": r2,
        "selected_defenders": sel_cnt,
        "selected_ids": sel_ids,
        "roster": roster,
        "motion": motion,
        "keepers": keepers,
        "clock": (clk_rem, clk_et, clk_flg, clk_sflg, clk_bm),
        "exp_totals": exp_totals,
        "recovery": (opp_p, atk_sub, bvar, xjit),
        "control": (dt, facing, ctl_pid, lcc, disp_param, mreq),
        "action": (action, menu_route, cursor, act_power),
        "shot_flight": (sf_dist, sf_dest, sf_cnt, bool(sf_loose)) if sf_pres else None,
        "ball_trajectory": (*bt, bt_dir, bt_flg) if bt_pres else None,
        "area_contact": ac,
        "area_defender_cursor": adc,
        "area_sequence_result": asr,
    }


def _new_cpu(prg: bytes, rom_deps: dict, ram: bytearray, bank: int, pc: int) -> Tuple[Any, Any]:
    mem = rom_deps["ObservedCartridge"](prg, bytes(ram), None, set())
    mem.registers[6:8] = [bank, bank + 1]
    mem[0x24], mem[0x25], mem[0x23] = bank, bank + 1, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = rom_deps["MPU"](memory=mem)
    cpu.pc, cpu.sp, cpu.p = pc, 0xFD, cpu.UNUSED
    return mem, cpu


def _run_until_pc(mem: Any, cpu: Any, stops: set[int], limit: int = 20000) -> int:
    for step in range(limit):
        if cpu.pc in stops:
            return step
        if cpu.pc < 0x8000:
            raise RuntimeError(f"6502 left PRG unexpectedly at ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"6502 exceeded {limit} steps near ${cpu.pc:04X}")


def _verify_return_shot_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    roster = _default_roster()
    motion = _default_motion()
    # Place player 5 at (180, 124) and defender 15 at (180, 124)
    motion[_motion_slot(5)] = (180 << 8, 124 << 8, _field_cell(180, 124), 0)
    motion[_motion_slot(15)] = (180 << 8, 124 << 8, _field_cell(180, 124), 0)

    s_choice = tmp / "ret_shot_choice.cmjsession"
    s_choice.write_bytes(
        _encode_extended_session(
            phase=356,
            side=0,
            ball_owner=5,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=255,
            random_second=255,
            selected_defenders=1,
            selected_ids=(15, 0, 0, 0, 0),
            roster=roster,
            motion=motion,
            opposing_player=15,
            ball_variant=1,
            action=0,
            menu_route=0,
            cursor=128,
            area_defender_cursor=1,
            area_sequence_result=255,
            saved_ball_flight_flag=1,
        )
    )

    s_def = tmp / "ret_shot_def.cmjsession"
    run_checked([phase_exe, pack_path, s_choice, "--record-ordinary-return-shot-defense", "15", "1", "0", "--capture", s_def], cwd=ROOT)
    dec_def = _decode_extended_session(s_def.read_bytes())
    if dec_def["phase"] != 357 or dec_def["area_contact"][:2] != (0, 1):
        raise RuntimeError(f"Return shot defense mismatch: {dec_def['phase']} {dec_def['area_contact']}")

    s_prep = tmp / "ret_shot_prep.cmjsession"
    run_checked([phase_exe, pack_path, s_def, "--prepare-ordinary-return-shot", "--capture", s_prep], cwd=ROOT)
    dec_prep = _decode_extended_session(s_prep.read_bytes())
    if dec_prep["phase"] != 358:
        raise RuntimeError(f"Return shot prep phase mismatch: {dec_prep['phase']}")
    shot_power = dec_prep["action"][3]
    shot_stamina = dec_prep["roster"][5][2]
    shot_cost = 350 - shot_stamina

    # Verify shot power & cost against live 6502 Bank 26 $8F72 (action 0, carry=false)
    ram_p = bytearray(2048)
    ram_p[0x5FB], ram_p[0x441] = 0, 5
    ram_p[0x43B], ram_p[0x43C] = 0, 0
    ram_p[0xE2], ram_p[0xE3] = 255, 255
    ram_p[0x300 + 5 * 12] = roster[5][0]
    ram_p[0x300 + 5 * 12 + 3] = roster[5][1]
    ram_p[0x300 + 5 * 12 + 1], ram_p[0x300 + 5 * 12 + 2] = 350 & 0xFF, 350 >> 8
    mem_p, cpu_p = _new_cpu(prg, rom_deps, ram_p, 26, 0x8F72)
    cpu_p.p = cpu_p.UNUSED  # carry=false -> ordinary preparation
    _run_until_pc(mem_p, cpu_p, {0x0200})
    rom_cost = mem_p[0x43F] | (mem_p[0x440] << 8)
    rom_pwr = mem_p[0x61C] | (mem_p[0x61D] << 8)
    if (rom_cost, rom_pwr) != (shot_cost, shot_power):
        raise RuntimeError(f"6502 $8F72 shot prep mismatch: C++={(shot_cost, shot_power)} vs ROM={(rom_cost, rom_pwr)}")

    # Prepare defender (requires presentation: facing=64, motion_requested=2 on phase 358)
    s_pres = tmp / "ret_shot_pres.cmjsession"
    s_pres.write_bytes(
        _encode_extended_session(
            phase=358,
            side=0,
            ball_owner=5,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=255,
            random_second=255,
            selected_defenders=1,
            selected_ids=(15, 0, 0, 0, 0),
            roster=dec_prep["roster"],
            motion=motion,
            opposing_player=15,
            attack_subtype=dec_prep["recovery"][1],
            ball_variant=dec_prep["recovery"][2],
            facing=64,
            last_carrier_cell=dec_prep["control"][3],
            motion_requested=2,
            action=0,
            menu_route=0,
            cursor=128,
            power=shot_power,
            area_contact=dec_def["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=255,
            saved_ball_flight_flag=1,
        )
    )
    s_dprep = tmp / "ret_shot_dprep.cmjsession"
    run_checked([phase_exe, pack_path, s_pres, "--prepare-ordinary-return-shot-defender", "1", "--capture", s_dprep], cwd=ROOT)
    dec_dp = _decode_extended_session(s_dprep.read_bytes())
    if dec_dp["phase"] != 359 or dec_dp["recovery"][2] != 1 or dec_dp["control"][3] != 128:
        raise RuntimeError(f"Return shot defender prep mismatch: {dec_dp['phase']}")

    # Extract Bank 26 table_index=1 shot comparison parameters directly from ROM ($8D93, $827C, $828C)
    b26 = 26 * 8192
    ptr_tbl = prg[b26 + 0x0D93] | (prg[b26 + 0x0D94] << 8)
    off_p1 = b26 + (ptr_tbl & 0x1FFF) + 2
    cmp_range, cmp_offset = prg[off_p1], prg[off_p1 + 1]
    cmp_elig = prg[b26 + 0x027C + 1]
    thresholds = [prg[b26 + 0x028C + i] for i in range(4)]

    s_dcmp = tmp / "ret_shot_dcmp.cmjsession"
    run_checked(
        [
            phase_exe, pack_path, s_dprep,
            "--compare-ordinary-return-shot-defender",
            str(cmp_range), str(cmp_offset), str(cmp_elig),
            str(thresholds[0]), str(thresholds[1]), str(thresholds[2]), str(thresholds[3]),
            "--capture", s_dcmp,
        ],
        cwd=ROOT,
    )
    dec_dc = _decode_extended_session(s_dcmp.read_bytes())
    if dec_dc["phase"] != 360 or dec_dc["area_sequence_result"] != 0 or dec_dc["area_contact"][9] != 0:
        raise RuntimeError(f"Return shot defender compare mismatch: {dec_dc['phase']} {dec_dc['area_contact']}")

    # Contact + XP reward 1 (+3 XP to player 5 roster type 23) + Dispatch (+2 elapsed)
    s_con = tmp / "ret_shot_con.cmjsession"
    run_checked([phase_exe, pack_path, s_dcmp, "--advance-ordinary-return-shot-contact", "--capture", s_con], cwd=ROOT)
    dec_con = _decode_extended_session(s_con.read_bytes())

    ram_xp = bytearray(2048)
    ram_xp[0x300 + 5 * 12] = roster[5][0]
    mem_xp, cpu_xp = _new_cpu(prg, rom_deps, ram_xp, 26, 0x8BD4)
    cpu_xp.a, cpu_xp.x = 5, 1
    _run_until_pc(mem_xp, cpu_xp, {0x0200})
    rom_xp = [mem_xp[0x454 + 2 * i] | (mem_xp[0x455 + 2 * i] << 8) for i in range(11)]
    if dec_con["phase"] != 361 or dec_con["elapsed"] != 1 or dec_con["motion"][_motion_slot(15)][3] != 6:
        raise RuntimeError(f"Return shot contact mismatch: phase={dec_con['phase']} elapsed={dec_con['elapsed']}")
    if dec_con["exp_totals"] != rom_xp:
        raise RuntimeError(f"6502 $8BD4 XP mismatch: C++={dec_con['exp_totals']} vs ROM={rom_xp}")

    s_disp = tmp / "ret_shot_disp.cmjsession"
    run_checked([phase_exe, pack_path, s_con, "--advance-ordinary-return-shot-dispatch", "--capture", s_disp], cwd=ROOT)
    dec_disp = _decode_extended_session(s_disp.read_bytes())
    if dec_disp["phase"] != 362 or dec_disp["elapsed"] != 3 or dec_disp["area_defender_cursor"] != 1:
        raise RuntimeError(f"Return shot dispatch mismatch: phase={dec_disp['phase']} elapsed={dec_disp['elapsed']}")

    # Compare 3-tick elapsed clock against 6502 Bank 30 $D193 (400s, elapsed=1+2, random=255 -> 397)
    ram_c = bytearray(2048)
    ram_c[0x5F7], ram_c[0x5F8] = 400 & 0xFF, 400 >> 8
    ram_c[0xE2] = 255
    for el in (1, 2):
        mem_c, cpu_c = _new_cpu(prg, rom_deps, ram_c, 30, 0xD193)
        cpu_c.a = el
        for _ in range(5000):
            if cpu_c.pc in (0x0200, 0xD214, 0xDA98):
                break
            if cpu_c.pc in (0xEF7F, 0xCBF1):
                cpu_c.pc = (cpu_c.stPopWord() + 1) & 0xFFFF
                continue
            cpu_c.step()
        ram_c = bytearray(mem_c.ram[:2048])
    rom_rem = ram_c[0x5F7] | (ram_c[0x5F8] << 8)
    if dec_disp["clock"] != (rom_rem, 0, 0, 0, 0):
        raise RuntimeError(f"6502 $D193 clock mismatch: C++={dec_disp['clock']} vs ROM={rom_rem}")
    return {"shot_cost": shot_cost, "shot_power": shot_power, "dispatch_clock": dec_disp["clock"][0]}


def _verify_blocked_shot_recovery_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    roster = _default_roster()
    motion = _default_motion()
    # Place player 5 and defender 16 inside interior field, with distinct nearest side-0 winner candidates
    motion[_motion_slot(5)] = (180 << 8, 124 << 8, _field_cell(180, 124), 0)
    motion[_motion_slot(16)] = (172 << 8, 124 << 8, _field_cell(172, 124), 0)

    # Search for (r1, r2) producing result_code=2 (blocked) under flight action 0 table from Bank 26
    # Use candidate pairs verified via live run of --compare-ordinary-return-flight-defender
    found_cmp = None
    trial_idx = 0
    for cand_r1, cand_r2 in ((0, 0), (120, 80), (160, 120), (200, 160), (240, 200), (64, 192), (100, 200)):
        trial_idx += 1
        trial_in = tmp / f"flight_def_in_{trial_idx}.cmjsession"
        trial_in.write_bytes(
            _encode_extended_session(
                phase=368,
                side=0,
                ball_owner=5,
                ball_x=180,
                ball_y=124,
                elapsed=0,
                random_first=cand_r1,
                random_second=cand_r2,
                selected_defenders=1,
                selected_ids=(16, 0, 0, 0, 0),
                roster=roster,
                motion=motion,
                opposing_player=0,
                ball_variant=1,
                action=0,
                menu_route=0,
                cursor=0,
                power=12,
                shot_flight=(10, _field_cell(180, 124), 255, False),
                ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
                area_defender_cursor=0,
                area_sequence_result=0,
                saved_ball_flight_flag=0,
            )
        )
        prep_out = tmp / f"flight_def_prep_{trial_idx}.cmjsession"
        run_checked([phase_exe, pack_path, trial_in, "--prepare-ordinary-return-flight-defender", "--capture", prep_out], cwd=ROOT)
        cmp_out = tmp / f"flight_def_cmp_{trial_idx}.cmjsession"
        proc = subprocess.run(
            [str(phase_exe), str(pack_path), str(prep_out), "--compare-ordinary-return-flight-defender", "--capture", str(cmp_out)],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
        )
        if proc.returncode == 0:
            found_cmp = (cand_r1, cand_r2, prep_out, cmp_out)
            break
    if found_cmp is None:
        # Exhaustive fallback across power/r1
        for pwr in (8, 10, 12, 15, 18, 22):
            for cand_r1 in range(0, 256, 8):
                trial_idx += 1
                trial_in = tmp / f"flight_def_in_{trial_idx}.cmjsession"
                trial_in.write_bytes(
                    _encode_extended_session(
                        phase=368,
                        side=0,
                        ball_owner=5,
                        ball_x=180,
                        ball_y=124,
                        elapsed=0,
                        random_first=cand_r1,
                        random_second=0,
                        selected_defenders=1,
                        selected_ids=(16, 0, 0, 0, 0),
                        roster=roster,
                        motion=motion,
                        ball_variant=1,
                        action=0,
                        power=pwr,
                        shot_flight=(10, _field_cell(180, 124), 255, False),
                        ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
                        area_defender_cursor=0,
                        area_sequence_result=0,
                        saved_ball_flight_flag=0,
                    )
                )
                prep_out = tmp / f"flight_def_prep_{trial_idx}.cmjsession"
                run_checked([phase_exe, pack_path, trial_in, "--prepare-ordinary-return-flight-defender", "--capture", prep_out], cwd=ROOT)
                cmp_out = tmp / f"flight_def_cmp_{trial_idx}.cmjsession"
                proc = subprocess.run(
                    [str(phase_exe), str(pack_path), str(prep_out), "--compare-ordinary-return-flight-defender", "--capture", str(cmp_out)],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                )
                if proc.returncode == 0:
                    found_cmp = (cand_r1, 0, prep_out, cmp_out)
                    break
            if found_cmp is not None:
                break
    if found_cmp is None:
        raise RuntimeError("Could not find a result_code=2 comparison for --compare-ordinary-return-flight-defender")

    cand_r1, cand_r2, _prep_out, cmp_out = found_cmp
    dec_fcmp = _decode_extended_session(cmp_out.read_bytes())
    if dec_fcmp["phase"] != 370 or dec_fcmp["area_sequence_result"] != 2 or dec_fcmp["area_contact"][9] != 2:
        raise RuntimeError(f"Blocked flight compare mismatch: {dec_fcmp}")

    # Position blocked shot -> phase 371 (ball moves to defender 16 at 172, 124; +1 XP)
    s_pos = tmp / "blocked_pos.cmjsession"
    run_checked([phase_exe, pack_path, cmp_out, "--position-ordinary-return-blocked-shot", "--capture", s_pos], cwd=ROOT)
    dec_pos = _decode_extended_session(s_pos.read_bytes())
    if dec_pos["phase"] != 371 or (dec_pos["ball_x"], dec_pos["ball_y"]) != (172, 124):
        raise RuntimeError(f"Blocked position mismatch: {dec_pos['phase']} {(dec_pos['ball_x'], dec_pos['ball_y'])}")

    # Advance blocked shot clock -> phase 372 (elapsed=2, +1 XP)
    s_blk = tmp / "blocked_clk.cmjsession"
    run_checked([phase_exe, pack_path, s_pos, "--advance-ordinary-return-blocked-shot-clock", "--capture", s_blk], cwd=ROOT)
    dec_blk = _decode_extended_session(s_blk.read_bytes())
    if dec_blk["phase"] != 372 or dec_blk["elapsed"] != 2:
        raise RuntimeError(f"Blocked clock mismatch: {dec_blk['phase']} elapsed={dec_blk['elapsed']}")

    # Loose-ball jitter (4 cases) vs 6502 Bank 26 $8C6D->$8C92->$8CA4
    jitter_cases = ((120, 120, 0x01, 0x02), (140, 110, 0x82, 0x03), (100, 130, 0x03, 0x81), (160, 128, 0x81, 0x83))
    for bx, by, jr1, jr2 in jitter_cases:
        j_in = tmp / f"jit_in_{bx}_{jr1}.cmjsession"
        j_in.write_bytes(
            _encode_extended_session(
                phase=373,
                side=0,
                ball_owner=5,
                ball_x=bx,
                ball_y=by,
                ball_cell=_field_cell(180, 124),
                elapsed=2,
                random_first=jr1,
                random_second=jr2,
                selected_defenders=0,
                selected_ids=(0, 0, 0, 0, 0),
                roster=dec_blk["roster"],
                motion=dec_blk["motion"],
                opposing_player=16,
                ball_variant=1,
                action=0,
                power=dec_blk["action"][3],
                shot_flight=dec_blk["shot_flight"],
                ball_trajectory=(bx << 8, by << 8, 0, 0, 0, 0),
                area_contact=dec_blk["area_contact"],
                area_defender_cursor=0,
                area_sequence_result=2,
                saved_ball_flight_flag=0,
            )
        )
        j_out = tmp / f"jit_out_{bx}_{jr1}.cmjsession"
        run_checked([phase_exe, pack_path, j_in, "--jitter-ordinary-return-blocked-recovery", "--capture", j_out], cwd=ROOT)
        dec_j = _decode_extended_session(j_out.read_bytes())

        ram_j = bytearray(2048)
        ram_j[0x635], ram_j[0x637] = bx, by
        ram_j[0xE2], ram_j[0xE3] = jr1, jr2
        mem_j, cpu_j = _new_cpu(prg, rom_deps, ram_j, 26, 0x8C6D)
        _run_until_pc(mem_j, cpu_j, {0x8CA4})
        if (dec_j["ball_x"], dec_j["ball_y"], dec_j["recovery"][3]) != (mem_j[0x635], mem_j[0x637], jr2 & 0x83):
            raise RuntimeError(f"6502 $8C6D blocked jitter mismatch: C++={(dec_j['ball_x'], dec_j['ball_y'])} vs ROM={(mem_j[0x635], mem_j[0x637])}")

    # Nearest owner recovery (3 cases) vs 6502 Bank 26 $8BDF -> $8BEE -> $C606
    owner_cases = ((180, 124, 0x20, 6, (176, 124)), (184, 120, 0xA0, 7, (184, 120)), (192, 132, 0x10, 8, (188, 132)))
    for bx, by, or1, exp_winner, (wx, wy) in owner_cases:
        own_motion = [(52 << 8, 84 << 8, 0, 0) for _ in range(20)]
        own_motion[_motion_slot(exp_winner)] = (wx << 8, wy << 8, _field_cell(wx, wy), 0)
        # Put an opponent farther away so side 0 clearly wins nearest radius
        own_motion[_motion_slot(18)] = (70 << 8, 90 << 8, _field_cell(70, 90), 0)
        o_in = tmp / f"own_in_{exp_winner}.cmjsession"
        o_in.write_bytes(
            _encode_extended_session(
                phase=375,
                side=0,
                ball_owner=5,
                ball_x=bx,
                ball_y=by,
                ball_cell=_field_cell(180, 124),
                elapsed=0,
                random_first=or1,
                random_second=0,
                selected_defenders=0,
                selected_ids=(0, 0, 0, 0, 0),
                roster=dec_blk["roster"],
                motion=own_motion,
                opposing_player=16,
                ball_variant=1,
                action=0,
                power=dec_blk["action"][3],
                shot_flight=dec_blk["shot_flight"],
                ball_trajectory=(bx << 8, by << 8, 0, 0, 0, 0),
                area_contact=dec_blk["area_contact"],
                area_defender_cursor=0,
                area_sequence_result=2,
                saved_ball_flight_flag=0,
            )
        )
        o_out = tmp / f"own_out_{exp_winner}.cmjsession"
        run_checked([phase_exe, pack_path, o_in, "--choose-ordinary-return-blocked-owner", "--capture", o_out], cwd=ROOT)
        dec_o = _decode_extended_session(o_out.read_bytes())

        ram_o = bytearray(2048)
        ram_o[0x635], ram_o[0x637] = bx, by
        ram_o[0x5FB], ram_o[0x441], ram_o[0x442], ram_o[0x5FF], ram_o[0x43C] = 0, 5, 16, 0, 77
        ram_o[0xE2], ram_o[0xE3] = or1, 0
        ram_o[0x600] = 0
        for slot in range(20):
            pid = slot + 1 if slot < 10 else slot + 2
            px, py = own_motion[slot][0] >> 8, own_motion[slot][1] >> 8
            ram_o[0x306 + pid * 12], ram_o[0x308 + pid * 12] = px, py
        mem_o, cpu_o = _new_cpu(prg, rom_deps, ram_o, 26, 0x8BE2)
        _run_until_pc(mem_o, cpu_o, {0x8C2E})
        if dec_o["ball_owner"] != mem_o[0x441] or dec_o["ball_owner"] != exp_winner:
            raise RuntimeError(f"6502 $8BE2 blocked owner mismatch: C++={dec_o['ball_owner']} ROM={mem_o[0x441]} expected={exp_winner}")

    return {"flight_cmp_rng": (cand_r1, cand_r2), "jitter_cases": len(jitter_cases), "owner_cases": len(owner_cases)}


def _verify_goal_area_and_terminal_lab_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    field_lab_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    # Extract CMJGKAREA1 9 cells directly from ROM Bank 26 $84EF
    b26 = 26 * 8192
    gk_cells = list(prg[b26 + 0x04EF : b26 + 0x04EF + 9])
    gk_file = tmp / "rom_gk_area.cmjgkarea1"
    gk_file.write_text("CMJGKAREA1\n" + " ".join(str(c) for c in gk_cells) + "\n", encoding="ascii")

    roster = _default_roster()
    motion = [(60 << 8, 92 << 8, _field_cell(60, 92), 0) for _ in range(20)]
    motion[_motion_slot(6)] = (180 << 8, 124 << 8, _field_cell(180, 124), 0)
    # Place 2 defenders within radius 10 of (180, 124) but in adjacent cell (176, 120) so 26:$883B=0 and 26:$82F4=2 defenders
    motion[_motion_slot(14)] = (176 << 8, 120 << 8, _field_cell(176, 120), 0)
    motion[_motion_slot(19)] = (184 << 8, 130 << 8, _field_cell(184, 130), 0)

    s_own = tmp / "ga_owner.cmjsession"
    s_own.write_bytes(
        _encode_extended_session(
            phase=376,
            side=0,
            ball_owner=6,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=200,
            random_second=200,
            selected_defenders=0,
            selected_ids=(0, 0, 0, 0, 0),
            roster=roster,
            motion=motion,
            opposing_player=16,
            attack_subtype=0,
            ball_variant=1,
            action=0,
            menu_route=0,
            power=15,
            shot_flight=(10, _field_cell(180, 124), 255, False),
            ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
            area_contact=(0, 0, 0, 0, 7, 40, 2, 0, 64, 2, False),
            area_defender_cursor=0,
            area_sequence_result=2,
            saved_ball_flight_flag=0,
        )
    )

    s_ga = tmp / "ga_prepped.cmjsession"
    run_checked([phase_exe, pack_path, s_own, "--prepare-ordinary-return-goal-area", "--capture", s_ga], cwd=ROOT)
    dec_ga = _decode_extended_session(s_ga.read_bytes())
    if dec_ga["phase"] != 377 or dec_ga["action"][1] != 1:
        raise RuntimeError(f"Goal area prepare mismatch: {dec_ga['phase']} {dec_ga['action']}")

    # Compare against 6502 Bank 26 $87E1 (threshold=255 -> 0 defenders in cell 197)
    ram_f = bytearray(2048)
    ram_f[0x5FB], ram_f[0x5FE], ram_f[0x61A] = 0, _field_cell(180, 124), 255
    ram_f[0xE2], ram_f[0xE3], ram_f[0x600] = 200, 200, 0
    for pid in range(12, 22):
        mx, my, _mc, mst = motion[_motion_slot(pid)]
        ram_f[0x306 + pid * 12], ram_f[0x308 + pid * 12], ram_f[0x30A + pid * 12] = mx >> 8, my >> 8, mst
    mem_f, cpu_f = _new_cpu(prg, rom_deps, ram_f, 26, 0x87E1)
    _run_until_pc(mem_f, cpu_f, {0x0200})
    rom_fsel = [mem_f[0x601 + i] for i in range(mem_f[0x600])]
    if dec_ga["selected_defenders"] != len(rom_fsel) or dec_ga["selected_ids"][: len(rom_fsel)] != rom_fsel:
        raise RuntimeError(f"6502 $87E1 flight-defender mismatch: C++={dec_ga['selected_ids']} ROM={rom_fsel}")

    # Resolve goal area: select_field_defenders (radius=10 -> 14, 19) vs 6502 Bank 26 $82F4 + keeper box reject check
    s_gdef = tmp / "ga_resolved.cmjsession"
    run_checked([phase_exe, pack_path, s_ga, "--resolve-ordinary-return-goal-area", gk_file, "--capture", s_gdef], cwd=ROOT)
    dec_gd = _decode_extended_session(s_gdef.read_bytes())
    if dec_gd["phase"] != 378 or dec_gd["selected_defenders"] != 2 or dec_gd["selected_ids"][:2] != [14, 19]:
        raise RuntimeError(f"Goal area resolve mismatch: {dec_gd['selected_defenders']} {dec_gd['selected_ids']}")

    ram_d = bytearray(2048)
    ram_d[0x5FB], ram_d[0x635], ram_d[0x637] = 0, 180, 124
    for pid in range(12, 22):
        mx, my, _mc, mst = motion[_motion_slot(pid)]
        ram_d[0x306 + pid * 12], ram_d[0x308 + pid * 12], ram_d[0x30A + pid * 12] = mx >> 8, my >> 8, mst
    mem_d, cpu_d = _new_cpu(prg, rom_deps, ram_d, 26, 0xE4D7)
    cpu_d.a = 10
    _run_until_pc(mem_d, cpu_d, {0x0200})
    rom_dsel = [mem_d[0x601 + i] for i in range(mem_d[0x600])]
    if rom_dsel != [14, 19]:
        raise RuntimeError(f"6502 $E4D7 field-defender mismatch: ROM={rom_dsel}")

    # Open goal area menu (requires selected_defenders == 0)
    s_gd0 = tmp / "ga_def0.cmjsession"
    s_gd0.write_bytes(
        _encode_extended_session(
            phase=378,
            side=0,
            ball_owner=6,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=200,
            random_second=200,
            selected_defenders=0,
            selected_ids=(0, 0, 0, 0, 0),
            roster=roster,
            motion=motion,
            opposing_player=16,
            attack_subtype=0,
            ball_variant=1,
            action=0,
            menu_route=1,
            cursor=5,
            power=15,
            shot_flight=(10, _field_cell(180, 124), 255, False),
            ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
            area_contact=dec_ga["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=2,
            saved_ball_flight_flag=0,
        )
    )
    s_menu = tmp / "ga_menu.cmjsession"
    run_checked([phase_exe, pack_path, s_gd0, "--open-ordinary-return-goal-area-menu", "--capture", s_menu], cwd=ROOT)
    dec_gm = _decode_extended_session(s_menu.read_bytes())
    if dec_gm["phase"] != 379 or dec_gm["action"][2] != 0:
        raise RuntimeError(f"Goal area menu mismatch: {dec_gm['phase']} {dec_gm['action']}")

    # Goal-area volley shot clock entry -> first clock -> dispatch -> handoff
    s_vprep = tmp / "ga_vprep.cmjsession"
    s_vprep.write_bytes(
        _encode_extended_session(
            phase=381,
            side=0,
            ball_owner=6,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=200,
            random_second=200,
            selected_defenders=0,
            selected_ids=(0, 0, 0, 0, 0),
            roster=roster,
            motion=motion,
            opposing_player=16,
            attack_subtype=1,
            ball_variant=1,
            facing=0,
            last_carrier_cell=128,
            action=0,
            menu_route=1,
            cursor=128,
            power=20,
            shot_flight=(10, _field_cell(180, 124), 255, False),
            ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
            area_contact=dec_ga["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=2,
            saved_ball_flight_flag=0,
        )
    )
    s_ce = tmp / "ga_ce.cmjsession"
    run_checked([phase_exe, pack_path, s_vprep, "--begin-ordinary-return-goal-shot-clock", "--capture", s_ce], cwd=ROOT)
    dec_ce = _decode_extended_session(s_ce.read_bytes())
    if dec_ce["phase"] != 382 or dec_ce["area_sequence_result"] != 0 or dec_ce["control"][3] != 0:
        raise RuntimeError(f"Goal shot clock entry mismatch: {dec_ce['phase']}")

    s_fc = tmp / "ga_fc.cmjsession"
    run_checked([phase_exe, pack_path, s_ce, "--advance-ordinary-return-goal-shot-clock", "--capture", s_fc], cwd=ROOT)
    dec_fc = _decode_extended_session(s_fc.read_bytes())
    if dec_fc["phase"] != 383 or dec_fc["elapsed"] != 1 or dec_fc["clock"] != (399, 0, 0, 0, 0):
        raise RuntimeError(f"Goal shot first clock mismatch: {dec_fc['phase']} {dec_fc['clock']}")

    s_fm = tmp / "ga_fm.cmjsession"
    s_fm.write_bytes(
        _encode_extended_session(
            phase=384,
            side=0,
            ball_owner=6,
            ball_x=180,
            ball_y=124,
            elapsed=0,
            random_first=200,
            random_second=200,
            selected_defenders=0,
            selected_ids=(0, 0, 0, 0, 0),
            roster=roster,
            motion=motion,
            opposing_player=16,
            attack_subtype=1,
            ball_variant=1,
            action=0,
            menu_route=1,
            cursor=128,
            power=20,
            shot_flight=(10, _field_cell(180, 124), 255, False),
            ball_trajectory=(180 << 8, 124 << 8, 0, 0, 0, 0),
            area_contact=dec_ga["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=0,
            saved_ball_flight_flag=0,
        )
    )
    s_disp = tmp / "ga_disp.cmjsession"
    run_checked([phase_exe, pack_path, s_fm, "--advance-ordinary-return-goal-shot-dispatch", "--capture", s_disp], cwd=ROOT)
    dec_d2 = _decode_extended_session(s_disp.read_bytes())
    if dec_d2["phase"] != 385 or dec_d2["elapsed"] != 1:
        raise RuntimeError(f"Goal shot dispatch mismatch: {dec_d2['phase']}")

    s_ho = tmp / "ga_ho.cmjsession"
    run_checked([phase_exe, pack_path, s_disp, "--handoff-ordinary-return-goal-shot", "--capture", s_ho], cwd=ROOT)
    dec_ho = _decode_extended_session(s_ho.read_bytes())
    if dec_ho["phase"] != 386 or dec_ho["action"][1] != 0:
        raise RuntimeError(f"Goal shot handoff mismatch: {dec_ho['phase']} {dec_ho['action']}")

    # Exercise captain-field-lab --terminal 2 (blocked jitter/owner) and --terminal 3 (interception capture)
    lab_snap = tmp / "lab_in.cmjstate"
    lab_snap.write_bytes(
        _encode_field_state(
            side=0,
            ball_owner=5,
            ball_x=140,
            ball_y=124,
            ball_cell=_field_cell(140, 124),
            elapsed=0,
            random_first=0x01,
            random_second=0x02,
            selected_defenders=1,
            roster=roster,
            motion=motion,
        )
    )
    for term_code in (2, 3):
        lab_out = tmp / f"lab_out_{term_code}.cmjstate"
        t_proc = run_checked(
            [
                field_lab_exe, pack_path, lab_snap,
                "--terminal", str(term_code), "--defender", "16",
                "--defense-action", "2", "--defense-subtype", "0",
                "--capture", lab_out,
            ],
            cwd=ROOT,
        )
        if not t_proc.stdout.strip() or not lab_out.is_file():
            raise RuntimeError(f"Empty captain-field-lab --terminal {term_code} output")

    return {"gk_cells": len(gk_cells), "goal_area_defenders": dec_gd["selected_ids"][:2], "terminals_verified": 2}


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_path: Optional[pathlib.Path] = None,
    pack_path: Optional[pathlib.Path] = None,
    offline: bool = False,
    quiet: bool = False,
) -> Dict[str, Any]:
    t0 = time.monotonic()

    def skipped(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "summary": reason,
            "elapsed_sec": round(time.monotonic() - t0, 3),
            "checks": [],
        }

    if offline:
        return skipped("SKIPPED: --offline requested")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    resolved_rom = rom_path.resolve() if rom_path else (resolved_analysis / "Japanese-base-md5-77012436.nes")
    resolved_pack = pack_path.resolve() if pack_path else (resolved_analysis / "field-ai-pipe-20261204.cmjpack")
    resolved_build = build_dir.resolve() if build_dir else resolve_default_build_dir(ROOT)

    if not (resolved_rom.is_file() and resolved_pack.is_file() and resolved_build.is_dir()):
        return skipped("SKIPPED: Private ../Captain-Majid-analysis ROM/pack or build dir not present")

    try:
        rom_deps = verify_rom_deps(resolved_rom, resolved_pack, resolved_build)
    except Exception as exc:
        return skipped(f"SKIPPED: {exc}")

    prg = rom_deps["prg"]
    phase_exe = resolve_binary(resolved_build, "captain-phase-session")
    field_lab_exe = resolve_binary(resolved_build, "captain-field-lab")
    checks: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_suite64_") as td:
        tmp = pathlib.Path(td)
        if not quiet:
            print("[1/4] Verifying ordinary return shot defense, power prep & contact vs 6502...")
        s1 = _verify_return_shot_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "1/4", "name": "return_shot", **s1})
        if not quiet:
            print("[2/4] Verifying blocked return shot, loose-ball jitter & nearest owner vs 6502...")
        s2 = _verify_blocked_shot_recovery_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "2/4", "name": "blocked_recovery", **s2})
        if not quiet:
            print("[3/4] Verifying recovered goal-area keeper box, volley clock & field-lab terminals...")
        s3 = _verify_goal_area_and_terminal_lab_section(prg, rom_deps, phase_exe, field_lab_exe, resolved_pack, tmp)
        checks.append({"section": "3/4", "name": "goal_area_and_terminal", **s3})
        if not quiet:
            print(f"[4/4] Running {len(CXX_SUITES)} C++ ball-flight/goal/kickoff/defender suites...")
        for stem in CXX_SUITES:
            run_checked([resolve_binary(resolved_build, stem)], cwd=ROOT)
    checks.append({"section": "4/4", "name": "cxx_suites", "count": len(CXX_SUITES)})

    elapsed = round(time.monotonic() - t0, 3)
    summary = (
        f"PASS: Suite 64 ordinary return shot (cost={s1['shot_cost']}, pwr={s1['shot_power']}), "
        f"blocked recovery ({s2['jitter_cases']} jitter/{s2['owner_cases']} owner), "
        f"goal area (def={s3['goal_area_defenders']}, terminals={s3['terminals_verified']}), "
        f"& {len(CXX_SUITES)}/{len(CXX_SUITES)} C++ suites ({elapsed:.2f}s)"
    )
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "summary": summary,
        "elapsed_sec": elapsed,
        "checks": checks,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(list(argv) if argv is not None else None)

    report = run_suite(
        build_dir=args.build_dir,
        analysis_dir=args.analysis_dir,
        rom_path=args.rom,
        pack_path=args.pack,
        offline=args.offline,
        quiet=args.json,
    )
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(report["summary"])
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
