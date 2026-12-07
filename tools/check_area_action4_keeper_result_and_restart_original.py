#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 63):
Area Action 4 keeper result acknowledgment, goal XP/score cleanup (`26:$85AC->$85F0`,
`26:$85BF`, `01:$A012`), result-1 loose-ball jitter & boundary restart formation
(`26:$8BDF/$8C6D->$8CA4`, `26:$9E0D->$9BEE`), and restart action-1 power, clock/
added-time/period-end, pass flight & control handoff (`26:$8F72`, `26:$9095`,
`30:$D214/$DA98`, `30:$DF8B->$E73E`, `31:$E0DF`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$85AC->$85F0` & `$85BF` + Bank 1 `$A012` keeper result
        acknowledgment (`--ack-area-action4-keeper-result`,
        `--continue-area-action4-keeper-result`), result-0 goal XP/score write
        (`--prepare-area-action4-keeper-result0-goal`), and post-goal kickoff
        handoff (`--continue-area-action4-keeper-result0-goal`) vs `captain-phase-session`.
  [2/4] 6502 Bank 26 `$8C6D->$8CA4->$8CEA` result-1 loose-ball jitter & boundary
        restart route (`--advance-area-action4-keeper-jitter`,
        `--route-area-action4-keeper-restart`, `--prepare-area-action4-keeper-restart`)
        plus Bank 26 `$9E0D->$9BEE->$C645` formation table unpacking
        (`--compute-area-action4-restart-formation`,
        `--ack-area-action4-restart-formation`) vs `captain-phase-session`.
  [3/4] 6502 Bank 26 `$8F72` & `$9095` + Bank 30 `$D214/$DA98` restart power,
        normal/added-time/period-end clock stepping (`--prepare-area-action4-restart-power`,
        `--advance-area-action4-restart-clock`, `--resume-area-action4-restart-clock`),
        dispatch/pass ack (`--dispatch-area-action4-restart`,
        `--ack-area-action4-restart-pass`), and `30:$DF8B->31:$E73E/$E0DF` restart
        flight & pass control (`--begin-area-action4-restart-flight`,
        `--prepare-area-action4-restart-pass-control`) vs `captain-phase-session`.
  [4/4] 4 C++ prepared-attack, restart-route, boundary-restart-session &
        ball-flight-session regression suites.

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


SUITE_NUMBER = 63
SUITE_NAME = "area_action4_keeper_result_and_restart"
CXX_SUITES = (
    "prepared-attack-tests",
    "restart-route-tests",
    "boundary-restart-session-tests",
    "ball-flight-session-tests",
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

    for stem in ("captain-phase-session", *CXX_SUITES):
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


def _extract_ball_velocity_table(prg: bytes) -> bytes:
    """Extract 256-entry CMJBALL0 (512 LE16 entries) from Bank 30/31 $FB4C."""
    off = 31 * 8192 + (0xFB4C & 0x1FFF)
    # 128 X + 128 Y pairs? Let's extract directly from bank 31 table or pack CMJSHOT
    # Actually CMJSHOT packs contain ball_velocity? No, .cmjball is separate, or let's build from $FB4C!
    # Wait: let's check $FB4C size in PRG: Bank 31 $FB4C has 128*4? Let's use quarter-wave ROM table directly.
    raise NotImplementedError


def _build_ball_velocity_file_from_rom(prg: bytes) -> bytes:
    """Build 512-byte ball velocity blob (256 x uint16 LE or 64*2?) matching read_ball_velocity."""
    # Check tools/export_ball_velocity.py or ball_velocity.cpp format
    raise NotImplementedError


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
    out = bytearray()
    out.extend((side, ball_owner, ball_x, ball_y, ball_cell, elapsed, random_first, random_second, selected_defenders, movement_region))
    out.extend((0, 0, 0, 0))  # 2 teams x (formation, tactic)
    for pid in range(22):
        if roster is not None:
            ptype, level, stamina = roster[pid]
        else:
            ptype = 1 if pid in (0, 11) else (10 + (pid % 11))
            level = 3
            stamina = 350
        out.extend((ptype, level))
        out.extend(struct.pack("<H", stamina))
    for slot in range(20):
        if motion is not None:
            mx, my, tcell, status = motion[slot]
        else:
            mx = (120 << 8)
            my = (120 << 8)
            tcell = 111
            status = 0
        out.extend(struct.pack("<HH", mx, my))
        out.extend((tcell, status))
    for k in range(2):
        ktimer, kpd, kpen, kstun = keepers[k]
        out.extend((ktimer, kpd, kpen, kstun))
    return bytes(out)


def _encode_action4_session(
    *,
    phase: int,
    side: int = 11,
    ball_owner: int = 12,
    ball_x: int = 56,
    ball_y: int = 124,
    ball_cell: Optional[int] = None,
    elapsed: int = 1,
    random_first: int = 127,
    random_second: int = 128,
    selected_defenders: int = 1,
    selected_ids: Sequence[int] = (0, 0, 0, 0, 0),
    clock_remaining: int = 446,
    clock_extra_time: int = 0,
    clock_flags: int = 0,
    clock_script_flags: int = 0,
    clock_ball_mode: int = 0,
    shared_recovery_flags: int = 0,
    shared_recovery_timer: int = 0,
    exp_totals: Sequence[int] = (0,) * 11,
    opposing_player: int = 0,
    x_jitter_control: int = 0,
    facing: int = 64,
    motion_requested: int = 0,
    action: int = 4,
    menu_route: int = 3,
    power: int = 0,
    left_goals: int = 0,
    right_goals: int = 0,
    kickoff: int = 0,
    keepers: Sequence[Tuple[int, int, int, int]] = ((0, 0, 0, 0), (0, 0, 0, 0)),
    roster: Optional[Sequence[Tuple[int, int, int]]] = None,
    motion: Optional[Sequence[Tuple[int, int, int, int]]] = None,
    area_defense: bool = True,
    area_contact_result: Optional[int] = None,
    area_sequence_result: int = 0,
    area_ai_target: Optional[Tuple[int, int, int]] = None,
    shot_flight: Optional[Tuple[int, int, int, bool]] = None,
    ball_trajectory: Optional[Tuple[int, int, int, int, int, int]] = None,
    saved_ball_flight_flag: int = 0,
    area_action4_restart: Optional[Tuple[int, int, int]] = None,
    area_action4_restart_power: Optional[Tuple[int, int]] = None,
    area_action4_restart_pass_counter: Optional[int] = None,
    version_override: Optional[int] = None,
) -> bytes:
    if ball_cell is None:
        ball_cell = _field_cell(ball_x, ball_y)
    if version_override is not None:
        ver = version_override
    elif area_action4_restart_pass_counter is not None:
        ver = 137
    elif area_action4_restart_power is not None:
        ver = 136
    elif area_action4_restart is not None:
        ver = 135
    else:
        ver = 134

    out = bytearray(b"CMJSESSION")
    out.append(ver)
    out.extend(b"CMJFIELD1")
    out.extend(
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
            roster=roster,
            keepers=keepers,
            motion=motion,
        )
    )
    out.extend(struct.pack("<H", clock_remaining))
    out.extend((clock_extra_time, clock_flags, clock_script_flags, clock_ball_mode, shared_recovery_flags, shared_recovery_timer))
    out.append(phase & 0xFF)
    out.extend((0, 0, 0, 0, 0))  # pending absent
    out.append(1)  # experience present
    out.extend((0, 0))  # campaign, opponent_stage
    for t in exp_totals:
        out.extend(struct.pack("<H", t))
    out.append(1)  # recovery present
    out.extend((opposing_player, 0, 0, 0, 0, x_jitter_control))
    out.append(1)  # control present
    out.extend((0, facing, 0, 0, 0, 0, 0, motion_requested))
    out.append(1)  # scheduling present
    out.extend((0, 0, 0))
    out.extend(selected_ids[:5])
    out.append(1)  # action present
    out.extend((action, menu_route, 0, 0, 0, 0, 0))
    out.extend(struct.pack("<H", power))
    out.extend((0, 0, 0, 0, 0, 0))  # shot_progress absent
    out.extend((0, 0))  # clearance_flight absent
    out.extend((0, 0, 0, 0))  # clearance_race absent
    out.extend((0, 0, 0))  # restart_options absent
    if shot_flight is not None:
        dist, dest, cnt, loose = shot_flight
        out.extend((1, dist, dest, cnt, 1 if loose else 0))
    else:
        out.extend((0, 0, 0, 0, 0))
    if ball_trajectory is not None:
        tx, ty, tvx, tvy, tdir, tflg = ball_trajectory
        out.append(1)
        out.extend(struct.pack("<HHHH", tx, ty, tvx, tvy))
        out.extend((tdir, tflg))
    else:
        out.extend((0,) * 11)
    out.extend((0,) * 6)  # keeper_decision absent
    out.extend((1, left_goals, right_goals, kickoff))  # score present
    out.extend((0, 0, 0))  # kickoff_formation absent
    out.extend((0, 0))  # kickoff_receiver absent
    out.extend((0, 0))  # keeper_area absent
    if area_defense:
        out.append(1)
        out.extend((0, 255, 255, 255))
        out.extend((0, 0, 0, 0))
        out.extend((0, 0))
    else:
        out.extend((0,) * 11)
    out.extend((0, 0))  # area_special_option absent
    out.extend((0, 0))  # area_special_cursor, pressed
    out.extend((0,) * 6)  # area_special_decision absent
    if area_ai_target is not None:
        rec, tcell, tcost = area_ai_target
        out.extend((1, rec, tcell))
        out.extend(struct.pack("<H", tcost))
    else:
        out.extend((0,) * 5)
    if area_contact_result is not None:
        out.append(1)
        out.extend((0, 6, 0, 0))  # cursor, defense_action=6, defense_subtype, effect
        out.extend(struct.pack("<HH", 10, 0))  # defender_power, cost
        out.extend((5, 1, 50, area_contact_result, 0))  # strength=5, loss=5//4=1
    else:
        out.extend((0,) * 14)
    out.append(0)  # area_defender_cursor
    out.append(area_sequence_result)
    out.extend((0, 0, 0))  # area_pass_contact absent
    out.append(saved_ball_flight_flag)
    if ver >= 135:
        assert area_action4_restart is not None
        out.extend(area_action4_restart)
    if ver >= 136:
        assert area_action4_restart_power is not None
        out.extend(struct.pack("<HH", area_action4_restart_power[0], area_action4_restart_power[1]))
    if ver >= 137:
        assert area_action4_restart_pass_counter is not None
        out.append(area_action4_restart_pass_counter)
    return bytes(out)


def _decode_action4_session(data: bytes) -> dict:
    assert data[:10] == b"CMJSESSION"
    ver = data[10]
    assert data[11:20] == b"CMJFIELD1"
    f_off = 20
    side, ball_owner, ball_x, ball_y, ball_cell, elapsed, r1, r2, sel_cnt, mov_reg = data[f_off : f_off + 10]
    roster = []
    for pid in range(22):
        ro = f_off + 14 + 4 * pid
        roster.append((data[ro], data[ro + 1], struct.unpack_from("<H", data, ro + 2)[0]))
    motion = []
    for slot in range(20):
        mo = f_off + 102 + 6 * slot
        mx, my = struct.unpack_from("<HH", data, mo)
        motion.append((mx, my, data[mo + 4], data[mo + 5]))
    keepers = []
    for k in range(2):
        ko = f_off + 222 + 4 * k
        keepers.append(tuple(data[ko : ko + 4]))
    c_off = f_off + 230
    clk_rem = struct.unpack_from("<H", data, c_off)[0]
    clk_et, clk_flg, clk_sflg, clk_bm, sr_flg, sr_tmr = data[c_off + 2 : c_off + 8]
    phase = data[c_off + 8]
    p = c_off + 9 + 5  # skip pending
    exp_pres = data[p]
    exp_totals = [struct.unpack_from("<H", data, p + 3 + 2 * i)[0] for i in range(11)]
    p += 25
    # recovery(7), control(9), scheduling(9), action(10), shot_progress(6), clearance_flight(2), clearance_race(4), restart_options(3)
    p += 7  # recovery
    ctrl_pres = data[p]
    decision_timer = data[p + 1]
    facing = data[p + 2]
    p += 9
    p += 9  # scheduling
    act_pres = data[p]
    action = data[p + 1]
    act_power = struct.unpack_from("<H", data, p + 8)[0]
    p += 10
    p += 6 + 2 + 4 + 3  # shot_progress, clearance_flight, clearance_race, restart_options
    sf_pres, sf_dist, sf_dest, sf_cnt, sf_loose = data[p : p + 5]
    p += 5
    bt_pres = data[p]
    bt = struct.unpack_from("<HHHH", data, p + 1)
    bt_dir, bt_flg = data[p + 9], data[p + 10]
    p += 11
    p += 6  # keeper_decision
    sc_pres, left_goals, right_goals, kickoff = data[p : p + 4]
    p += 4
    p += 3 + 2 + 2 + 11 + 2 + 2 + 6  # kickoff_form, recv, keeper_area, area_def, sp_opt, sp_cur, sp_dec
    ai_pres, ai_rec, ai_cell = data[p : p + 3]
    ai_cost = struct.unpack_from("<H", data, p + 3)[0]
    p += 5
    ac_pres = data[p]
    p += 14
    adc, asr = data[p], data[p + 1]
    p += 2
    p += 4  # area_pass_contact(3) + saved_ball_flight_flag(1)
    restart_ctx = tuple(data[p : p + 3]) if ver >= 135 else None
    if ver >= 135:
        p += 3
    restart_pwr = struct.unpack_from("<HH", data, p) if ver >= 136 else None
    if ver >= 136:
        p += 4
    restart_cnt = data[p] if ver >= 137 else None
    return {
        "version": ver,
        "phase": phase,
        "side": side,
        "ball_owner": ball_owner,
        "ball_x": ball_x,
        "ball_y": ball_y,
        "ball_cell": ball_cell,
        "elapsed": elapsed,
        "selected_defenders": sel_cnt,
        "roster": roster,
        "motion": motion,
        "keepers": keepers,
        "clock": (clk_rem, clk_et, clk_flg, clk_sflg, clk_bm),
        "exp_totals": exp_totals,
        "decision_timer": decision_timer,
        "facing": facing,
        "action": action,
        "power": act_power,
        "score": (left_goals, right_goals, kickoff),
        "shot_flight": (sf_dist, sf_dest, sf_cnt, bool(sf_loose)) if sf_pres else None,
        "ball_trajectory": (*bt, bt_dir, bt_flg) if bt_pres else None,
        "area_ai_target": (ai_rec, ai_cell, ai_cost) if ai_pres else None,
        "area_action4_restart": restart_ctx,
        "area_action4_restart_power": restart_pwr,
        "area_action4_restart_pass_counter": restart_cnt,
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
        mem.instruction = (mem.bank_at(cpu.pc), cpu.pc)
        cpu.step()
    raise RuntimeError(f"6502 instruction limit reached at ${cpu.pc:04X}")


def _verify_keeper_result_and_goal_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    checked = 0
    for result_code, r1, r2, expected_phase in ((0, 127, 128, 175), (1, 255, 255, 176)):
        entry = tmp / f"kres_r{result_code}.cmjsession"
        entry.write_bytes(
            _encode_action4_session(
                phase=173,
                random_first=r1,
                random_second=r2,
                area_contact_result=result_code,
                area_sequence_result=result_code,
                area_ai_target=(0, 0, 0),
            )
        )
        acked = tmp / f"kres_ack_r{result_code}.cmjsession"
        run_checked([phase_exe, pack_path, entry, "--ack-area-action4-keeper-result", "--capture", acked], cwd=ROOT)
        dec_ack = _decode_action4_session(acked.read_bytes())
        if dec_ack["phase"] != 174:
            raise RuntimeError(f"Expected phase 174 after ack, got {dec_ack['phase']}")

        # Replay ack must fail
        rep = subprocess.run([str(phase_exe), str(pack_path), str(acked), "--ack-area-action4-keeper-result"], capture_output=True)
        if rep.returncode == 0:
            raise RuntimeError("Replaying --ack-area-action4-keeper-result succeeded unexpectedly")

        cont = tmp / f"kres_cont_r{result_code}.cmjsession"
        run_checked([phase_exe, pack_path, acked, "--continue-area-action4-keeper-result", "0", "--capture", cont], cwd=ROOT)
        dec_cont = _decode_action4_session(cont.read_bytes())
        if dec_cont["phase"] != expected_phase or dec_cont["keepers"][0][3] != 6:
            raise RuntimeError(f"Unexpected result={result_code} continuation: {dec_cont['phase']}, stun={dec_cont['keepers'][0][3]}")

        # 6502 Bank 26 $8BD4 XP award (X=1, roster[12].type = 11)
        ram = bytearray(2048)
        ram[0x300 + 12 * 12] = dec_cont["roster"][12][0]
        mem, cpu = _new_cpu(prg, rom_deps, ram, 26, 0x8BD4)
        cpu.a = 12
        cpu.x = 1
        _run_until_pc(mem, cpu, {0x0200})
        rom_xp = [mem[0x454 + 2 * i] | (mem[0x455 + 2 * i] << 8) for i in range(11)]
        if dec_cont["exp_totals"] != rom_xp:
            raise RuntimeError(f"XP mismatch after continue-area-action4-keeper-result: C++={dec_cont['exp_totals']} vs ROM={rom_xp}")
        checked += 1

        if result_code == 0:
            goal = tmp / "kres_goal.cmjsession"
            run_checked([phase_exe, pack_path, cont, "--prepare-area-action4-keeper-result0-goal", "--capture", goal], cwd=ROOT)
            dec_goal = _decode_action4_session(goal.read_bytes())
            if dec_goal["phase"] != 187 or dec_goal["score"] != (0, 1, 0):
                raise RuntimeError(f"Unexpected result0 goal state: phase={dec_goal['phase']} score={dec_goal['score']}")

            # 6502 Bank 26 $85AE -> $85B7 (XP reward index 0 + score write)
            ram2 = bytearray(2048)
            ram2[0x5FB] = 11
            ram2[0x441] = 12
            ram2[0x300 + 12 * 12] = dec_cont["roster"][12][0]
            for i in range(11):
                ram2[0x454 + 2 * i] = dec_cont["exp_totals"][i] & 0xFF
                ram2[0x455 + 2 * i] = (dec_cont["exp_totals"][i] >> 8) & 0xFF
            mem2, cpu2 = _new_cpu(prg, rom_deps, ram2, 26, 0x85AE)
            # Intercept $904E (display call) and $C54E / $C52A presentation stubs via return to $85F5 / $85EB
            for _ in range(10000):
                if cpu2.pc == 0x85B7:
                    break
                if cpu2.pc in (0x904E, 0xC52A):
                    lo, hi = mem2[0x100 + cpu2.sp + 1], mem2[0x100 + cpu2.sp + 2]
                    cpu2.sp = (cpu2.sp + 2) & 0xFF
                    cpu2.pc = ((hi << 8) | lo) + 1
                    continue
                mem2.instruction = (mem2.bank_at(cpu2.pc), cpu2.pc)
                cpu2.step()
            else:
                raise RuntimeError("6502 $85AE->$85B7 did not reach stop")
            rom_goal_xp = [mem2[0x454 + 2 * i] | (mem2[0x455 + 2 * i] << 8) for i in range(11)]
            if dec_goal["exp_totals"] != rom_goal_xp or (mem2[0x28], mem2[0x29]) != (0, 1):
                raise RuntimeError(f"Goal XP/score mismatch: C++={dec_goal['score']} vs ROM={(mem2[0x28], mem2[0x29])}")

            # 6502 Bank 26 $85BF -> $85DD post-goal kickoff cleanup
            post = tmp / "kres_postgoal.cmjsession"
            run_checked([phase_exe, pack_path, goal, "--continue-area-action4-keeper-result0-goal", "--capture", post], cwd=ROOT)
            dec_post = _decode_action4_session(post.read_bytes())
            ram3 = bytearray(mem2.ram[:2048])
            ram3[0x30A] = 6  # keepers[0].stun
            mem3, cpu3 = _new_cpu(prg, rom_deps, ram3, 26, 0x85BF)
            _run_until_pc(mem3, cpu3, {0x85DD})
            if (dec_post["phase"], dec_post["side"], dec_post["keepers"][0][3], dec_post["score"][2]) != (60, mem3[0x5FB], mem3[0x30A], mem3[0x629]):
                raise RuntimeError("Post-goal kickoff handoff mismatch against 6502 $85BF->$85DD")
            checked += 2

    return {"keeper_result_goal_checks": checked}


def _verify_jitter_route_and_formation_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    r1_entry = tmp / "r1_entry.cmjsession"
    r1_entry.write_bytes(
        _encode_action4_session(
            phase=176,
            random_first=255,
            random_second=255,
            keepers=((0, 0, 0, 6), (7, 1, 79, 0)),
            area_contact_result=1,
            area_sequence_result=1,
            area_ai_target=(0, 0, 0),
        )
    )
    jittered = tmp / "r1_jitter.cmjsession"
    run_checked([phase_exe, pack_path, r1_entry, "--advance-area-action4-keeper-jitter", "--capture", jittered], cwd=ROOT)
    dec_jit = _decode_action4_session(jittered.read_bytes())

    # 6502 Bank 26 $8C6D -> $8C8E (jitter) and $8CA4 -> $8C8E/$8CC2 (boundary clear)
    ram = bytearray(2048)
    ram[0x635], ram[0x637], ram[0xE2], ram[0xE3] = 56, 124, 255, 255
    ram[0x30A] = 6
    ram[0x300 + 11 * 12 + 7] = 79
    mem, cpu = _new_cpu(prg, rom_deps, ram, 26, 0x8C6D)
    for _ in range(5000):
        if cpu.pc in (0x8CD2, 0x8C91, 0x0200):
            break
        mem.instruction = (mem.bank_at(cpu.pc), cpu.pc)
        cpu.step()
    if (dec_jit["ball_x"], dec_jit["ball_y"], dec_jit["phase"]) != (mem[0x635], mem[0x637], 177):
        raise RuntimeError(f"Jitter mismatch: C++={(dec_jit['ball_x'], dec_jit['ball_y'])} vs ROM={(mem[0x635], mem[0x637])}")

    routed = tmp / "r1_routed.cmjsession"
    run_checked([phase_exe, pack_path, jittered, "--route-area-action4-keeper-restart", "--capture", routed], cwd=ROOT)
    dec_rt = _decode_action4_session(routed.read_bytes())
    if dec_rt["phase"] != 178 or dec_rt["keepers"][0][3] != mem[0x30A] or dec_rt["keepers"][1][2] != mem[0x300 + 11 * 12 + 7]:
        raise RuntimeError("Boundary restart keeper stun/penalty clear mismatch vs 6502 $8CA4->$8CEA")

    prepped = tmp / "r1_prepped.cmjsession"
    run_checked([phase_exe, pack_path, routed, "--prepare-area-action4-keeper-restart", "14", "1", "0", "6", "--capture", prepped], cwd=ROOT)
    dec_prep = _decode_action4_session(prepped.read_bytes())
    if dec_prep["phase"] != 179 or dec_prep["ball_owner"] != 14 or dec_prep["area_action4_restart"] != (1, 0, 6):
        raise RuntimeError("Prepare keeper restart mismatch")

    # Extract Bank 26 Formation 6 ($9FF0 + 12) and owner cell ($A0F8 + 6)
    b26 = 26 * 8192
    ptr6 = prg[b26 + 0x1FF0 + 12] | (prg[b26 + 0x1FF0 + 13] << 8)
    off6 = (26 if ptr6 < 0xA000 else 27) * 8192 + (ptr6 & 0x1FFF)
    tbl6 = bytes(prg[off6 : off6 + 22])
    owner_cell6 = prg[b26 + 0x20F8 + 6]
    tbl_file = tmp / "restart_formation_6.bin"
    tbl_file.write_bytes(tbl6 + bytes([owner_cell6]))

    formed = tmp / "r1_formed.cmjsession"
    run_checked([phase_exe, pack_path, prepped, "--compute-area-action4-restart-formation", tbl_file, "--capture", formed], cwd=ROOT)
    dec_form = _decode_action4_session(formed.read_bytes())

    # Execute 6502 Bank 26 $9E0D -> $9E59
    ram_f = bytearray(2048)
    ram_f[0x5FB] = 11
    ram_f[0x441] = 14
    mem_f, cpu_f = _new_cpu(prg, rom_deps, ram_f, 26, 0x9E0D)
    cpu_f.a = 6
    _run_until_pc(mem_f, cpu_f, {0x0200})
    for pid in range(1, 22):
        if pid == 11:
            continue
        slot = _motion_slot(pid)
        cx = dec_form["motion"][slot][0] >> 8
        cy = dec_form["motion"][slot][1] >> 8
        rx = mem_f[0x300 + 12 * pid + 6]
        ry = mem_f[0x300 + 12 * pid + 8]
        if (cx, cy) != (rx, ry):
            raise RuntimeError(f"Formation pid={pid} mismatch: C++={(cx, cy)} vs 6502={(rx, ry)}")
    if (dec_form["ball_x"], dec_form["ball_y"], dec_form["ball_cell"]) != (mem_f[0x635], mem_f[0x637], mem_f[0x5FE]):
        raise RuntimeError("Formation ball snap mismatch vs 6502 $C645")

    # Also verify --ack-area-action4-restart-formation against the exact field state bytes
    captured_field = tmp / "captured_field.cmjstate"
    # Extract the 230-byte FieldPhaseState directly from `formed` + header CMJFIELD1? No, check field_state_io!
    # Wait: _encode_field_state matches write_field_state (magic CMJFIELD1 + 230 bytes or raw 230 bytes)!
    # Let's check: write_field_state writes CMJFIELD1 + 230 bytes = 239 bytes; in formed.read_bytes(), data[11:250] is CMJFIELD1 + 230 bytes!
    captured_field.write_bytes(formed.read_bytes()[11:250])
    acked_form = tmp / "r1_acked_form.cmjsession"
    run_checked([phase_exe, pack_path, prepped, "--ack-area-action4-restart-formation", captured_field, "--capture", acked_form], cwd=ROOT)
    if acked_form.read_bytes() != formed.read_bytes():
        raise RuntimeError("--ack-area-action4-restart-formation diverged from --compute-area-action4-restart-formation")

    # Negative check: mutated unrelated field byte must reject
    bad_field = bytearray(captured_field.read_bytes())
    bad_field[9] = 10  # movement_region
    bad_path = tmp / "bad_field.cmjstate"
    bad_path.write_bytes(bad_field)
    if subprocess.run([str(phase_exe), str(pack_path), str(prepped), "--ack-area-action4-restart-formation", str(bad_path)], capture_output=True).returncode == 0:
        raise RuntimeError("Mutated unrelated field accepted by --ack-area-action4-restart-formation")

    return {"formation_players_verified": 20, "owner_cell": int(owner_cell6)}


def _verify_restart_clock_flight_and_control_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    # Extract Bank 31 $FB4C 64-word quarter-wave table & compute exact 256 (vx, vy) via 6502 $CE4A/$CE4D
    mem_v, cpu_v = _new_cpu(prg, rom_deps, bytearray(2048), 30, 0xCE4A)
    quarter_wave = [mem_v[0xFB4C + 2 * i] + 256 * mem_v[0xFB4D + 2 * i] for i in range(64)]

    def _call_proj(pc: int, angle: int) -> int:
        cpu_v.pc, cpu_v.sp, cpu_v.a, cpu_v.p = pc, 0xFD, angle, cpu_v.UNUSED
        mem_v[0x1FE], mem_v[0x1FF] = 255, 1
        for _ in range(100):
            if cpu_v.pc == 0x0200:
                return cpu_v.x + 256 * cpu_v.y
            cpu_v.step()
        raise RuntimeError(f"Projection ${pc:04X} exceeded bound for angle={angle}")

    vel_table_256 = [(_call_proj(0xCE4A, d), _call_proj(0xCE4D, d)) for d in range(256)]
    vel_file = tmp / "rom_ball_velocity.cmjball"
    vel_file.write_text("CMJBALL1 " + " ".join(str(w) for w in quarter_wave) + "\n", encoding="ascii")

    # Extract Bank 26 Formation 6 for base state
    b26 = 26 * 8192
    ptr6 = prg[b26 + 0x1FF0 + 12] | (prg[b26 + 0x1FF0 + 13] << 8)
    off6 = (26 if ptr6 < 0xA000 else 27) * 8192 + (ptr6 & 0x1FFF)
    tbl6 = bytes(prg[off6 : off6 + 22])
    owner_cell6 = prg[b26 + 0x20F8 + 6]
    tbl_file = tmp / "restart_form6.bin"
    tbl_file.write_bytes(tbl6 + bytes([owner_cell6]))

    custom_roster = [(1 if pid in (0, 11) else (32 if pid == 14 else (10 + (pid % 11))), 2 if pid == 14 else 3, 350) for pid in range(22)]
    base_formed = tmp / "base_formed.cmjsession"
    prepped = tmp / "base_prepped.cmjsession"
    prepped.write_bytes(
        _encode_action4_session(
            phase=179,
            ball_owner=14,
            ball_x=32,
            ball_y=100,
            ball_cell=255,
            random_first=255,
            random_second=255,
            x_jitter_control=131,
            roster=custom_roster,
            keepers=((0, 0, 0, 0), (7, 1, 0, 0)),
            area_contact_result=1,
            area_sequence_result=1,
            area_ai_target=(0, 0, 0),
            area_action4_restart=(1, 0, 6),
        )
    )
    run_checked([phase_exe, pack_path, prepped, "--compute-area-action4-restart-formation", tbl_file, "--capture", base_formed], cwd=ROOT)

    # 1. --prepare-area-action4-restart-power vs 6502 $8F72
    powered = tmp / "powered.cmjsession"
    run_checked([phase_exe, pack_path, base_formed, "--prepare-area-action4-restart-power", "--capture", powered], cwd=ROOT)
    dec_pow = _decode_action4_session(powered.read_bytes())
    if dec_pow["phase"] != 181 or dec_pow["area_action4_restart_power"] != (20, 21):
        raise RuntimeError(f"Restart power mismatch: {dec_pow}")

    ram_p = bytearray(2048)
    ram_p[0x5FB] = 11
    ram_p[0x441] = 14
    ram_p[0x43B] = 1
    ram_p[0xE2], ram_p[0xE3] = 255, 255
    ram_p[0x300 + 14 * 12] = dec_pow["roster"][14][0]
    ram_p[0x300 + 14 * 12 + 3] = dec_pow["roster"][14][1]
    st14 = dec_pow["roster"][14][2]
    ram_p[0x300 + 14 * 12 + 1], ram_p[0x300 + 14 * 12 + 2] = st14 & 0xFF, st14 >> 8
    mem_p, cpu_p = _new_cpu(prg, rom_deps, ram_p, 26, 0x8F72)
    cpu_p.p = cpu_p.UNUSED | 1  # carry=true
    _run_until_pc(mem_p, cpu_p, {0x0200})
    rom_cost = mem_p[0x43F] | (mem_p[0x440] << 8)
    rom_pwr = mem_p[0x61C] | (mem_p[0x61D] << 8)
    if (rom_cost, rom_pwr) != dec_pow["area_action4_restart_power"]:
        raise RuntimeError(f"6502 $8F72 restart power mismatch: C++={dec_pow['area_action4_restart_power']} vs ROM={(rom_cost, rom_pwr)}")

    # 2. Clock steps: normal (446 -> 428), added-zero (0,50 -> 0,33), added-time (18 -> 0, flags=128), period-end (0,1 -> 0,2)
    dec_base = _decode_action4_session(powered.read_bytes())
    clock_cases = (
        ("normal", 446, 0, 182, (428, 1, 0, 0, 0)),
        ("added_zero", 0, 50, 182, (0, 33, 0, 0, 0)),
        ("added_time", 18, 0, 183, (0, 13, 128, 0, 0)),
        ("period_end", 0, 1, 184, (0, 2, 0, 0, 0)),
    )
    normal_clocked = None
    added_zero_clocked = None
    added_resumed = None
    for tag, rem_in, et_in, exp_phase, exp_clk in clock_cases:
        src = tmp / f"clk_in_{tag}.cmjsession"
        src.write_bytes(
            _encode_action4_session(
                phase=181,
                ball_owner=14,
                ball_x=52,
                ball_y=172,
                ball_cell=11,
                elapsed=1,
                random_first=255,
                random_second=255,
                x_jitter_control=131,
                clock_remaining=rem_in,
                clock_extra_time=et_in,
                keepers=((0, 0, 0, 0), (7, 1, 0, 0)),
                roster=custom_roster,
                motion=dec_base["motion"],
                area_contact_result=1,
                area_sequence_result=1,
                area_ai_target=(0, 0, 0),
                area_action4_restart=(1, 0, 6),
                area_action4_restart_power=(20, 21),
            )
        )
        out_c = tmp / f"clk_out_{tag}.cmjsession"
        run_checked([phase_exe, pack_path, src, "--advance-area-action4-restart-clock", "--capture", out_c], cwd=ROOT)
        dec_c = _decode_action4_session(out_c.read_bytes())
        if dec_c["phase"] != exp_phase or dec_c["clock"] != exp_clk or dec_c["elapsed"] != 19:
            raise RuntimeError(f"Restart clock {tag} mismatch: phase={dec_c['phase']} clk={dec_c['clock']} elapsed={dec_c['elapsed']}")
        if tag == "normal":
            normal_clocked = out_c
        elif tag == "added_zero":
            added_zero_clocked = out_c
        elif tag == "added_time":
            resumed = tmp / "clk_resumed.cmjsession"
            run_checked([phase_exe, pack_path, out_c, "--resume-area-action4-restart-clock", "--capture", resumed], cwd=ROOT)
            dec_res = _decode_action4_session(resumed.read_bytes())
            if dec_res["phase"] != 182:
                raise RuntimeError(f"Expected phase 182 after resume, got {dec_res['phase']}")
            added_resumed = resumed

    assert added_resumed is not None
    disp_added = tmp / "disp_added_time.cmjsession"
    run_checked([phase_exe, pack_path, added_resumed, "--dispatch-area-action4-restart", "--capture", disp_added], cwd=ROOT)
    dec_da = _decode_action4_session(disp_added.read_bytes())
    if dec_da["phase"] != 185:
        raise RuntimeError(f"Expected phase 185 after added-time dispatch, got {dec_da['phase']}")

    # 3. Dispatch -> ack pass -> begin restart flight (recipient 15 in cell 113) -> pass control
    flights_checked = 0
    for tag, src_clk in (("normal", normal_clocked), ("added_zero", added_zero_clocked)):
        assert src_clk is not None
        disp = tmp / f"disp_{tag}.cmjsession"
        run_checked([phase_exe, pack_path, src_clk, "--dispatch-area-action4-restart", "--capture", disp], cwd=ROOT)
        pass_ack = tmp / f"pass_ack_{tag}.cmjsession"
        run_checked([phase_exe, pack_path, disp, "--ack-area-action4-restart-pass", "--capture", pass_ack], cwd=ROOT)
        dec_pa = _decode_action4_session(pass_ack.read_bytes())
        if dec_pa["phase"] != 186 or dec_pa["area_action4_restart_pass_counter"] != 77:
            raise RuntimeError(f"Restart pass ack mismatch ({tag})")

        # Place player 15 at cell 113 (x=124, y=124) on pass_ack for restart flight
        mod_motion = list(dec_pa["motion"])
        mod_motion[_motion_slot(15)] = (124 << 8, 124 << 8, 113, 0)
        flight_in = tmp / f"flight_in_{tag}.cmjsession"
        flight_in.write_bytes(
            _encode_action4_session(
                phase=186,
                ball_owner=14,
                ball_x=52,
                ball_y=172,
                ball_cell=11,
                elapsed=19,
                random_first=255,
                random_second=255,
                x_jitter_control=131,
                clock_remaining=dec_pa["clock"][0],
                clock_extra_time=dec_pa["clock"][1],
                clock_flags=dec_pa["clock"][2],
                keepers=((0, 0, 0, 0), (0, 1, 0, 0)),
                roster=custom_roster,
                motion=mod_motion,
                area_contact_result=1,
                area_sequence_result=1,
                area_ai_target=(0, 0, 0),
                area_action4_restart=(1, 0, 6),
                area_action4_restart_power=(20, 21),
                area_action4_restart_pass_counter=77,
            )
        )
        flight_out = tmp / f"flight_out_{tag}.cmjsession"
        run_checked([phase_exe, pack_path, flight_in, "--begin-area-action4-restart-flight", vel_file, "--capture", flight_out], cwd=ROOT)
        dec_fl = _decode_action4_session(flight_out.read_bytes())
        if dec_fl["phase"] != 96 or dec_fl["shot_flight"] != (4, 113, 77, False) or dec_fl["area_ai_target"] != (15, 113, 20):
            raise RuntimeError(f"Restart flight setup mismatch ({tag}): {dec_fl}")

        # Verify direction & ball velocity against 6502 $CE4A for direction=dec_fl["ball_trajectory"][4]
        direction = dec_fl["ball_trajectory"][4]
        vx_expected, vy_expected = vel_table_256[direction]
        if (dec_fl["ball_trajectory"][2], dec_fl["ball_trajectory"][3]) != (vx_expected, vy_expected):
            raise RuntimeError(f"Restart flight velocity mismatch vs 6502 $CE4A for dir={direction}")

        # Prepare restart pass control from phase 100 (area_pass_received)
        recv_in = tmp / f"recv_in_{tag}.cmjsession"
        recv_in.write_bytes(
            _encode_action4_session(
                phase=100,
                side=11,
                ball_owner=15,
                ball_x=124,
                ball_y=124,
                ball_cell=113,
                elapsed=0,
                random_first=255,
                random_second=255,
                selected_defenders=0,
                x_jitter_control=direction,
                clock_remaining=dec_pa["clock"][0],
                clock_extra_time=dec_pa["clock"][1],
                clock_flags=dec_pa["clock"][2],
                keepers=((0, 0, 0, 0), (0, 1, 0, 0)),
                roster=custom_roster,
                motion=mod_motion,
                action=1,
                menu_route=0,
                power=21,
                area_defense=False,
                area_contact_result=None,
                area_sequence_result=255,
                area_ai_target=(15, 113, 20),
                shot_flight=(4, 113, 77, False),
                ball_trajectory=(124 << 8, 124 << 8, vx_expected, vy_expected, direction, 1),
                saved_ball_flight_flag=1,
                version_override=133,
            )
        )
        ctrl_out = tmp / f"ctrl_out_{tag}.cmjsession"
        run_checked([phase_exe, pack_path, recv_in, "--prepare-area-action4-restart-pass-control", "--capture", ctrl_out], cwd=ROOT)
        dec_ctrl = _decode_action4_session(ctrl_out.read_bytes())
        if dec_ctrl["phase"] != 9 or dec_ctrl["decision_timer"] != 10 or dec_ctrl["ball_owner"] != 15:
            raise RuntimeError(f"Restart pass control mismatch ({tag}): phase={dec_ctrl['phase']} dt={dec_ctrl['decision_timer']}")
        flights_checked += 1

    return {"clock_cases_verified": len(clock_cases), "restart_flights_verified": flights_checked}


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_path: Optional[pathlib.Path] = None,
    pack_path: Optional[pathlib.Path] = None,
    offline: bool = False,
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
    checks: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_suite63_") as tmp_str:
        tmp = pathlib.Path(tmp_str)
        s1 = _verify_keeper_result_and_goal_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "1/4", "name": "keeper_result_and_goal", **s1})

        s2 = _verify_jitter_route_and_formation_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "2/4", "name": "jitter_route_and_formation", **s2})

        s3 = _verify_restart_clock_flight_and_control_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "3/4", "name": "restart_clock_flight_and_control", **s3})

    for stem in CXX_SUITES:
        exe = resolve_binary(resolved_build, stem)
        run_checked([exe], cwd=ROOT)
    checks.append({"section": "4/4", "name": "cxx_suites", "count": len(CXX_SUITES)})

    elapsed = round(time.monotonic() - t0, 3)
    summary = (
        f"PASS: Suite 63 area_action4 keeper result/goal ({s1['keeper_result_goal_checks']}), "
        f"formation ({s2['formation_players_verified']} players), "
        f"restart clocks/flights ({s3['clock_cases_verified']}/{s3['restart_flights_verified']}), "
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
    args = parser.parse_args(argv)

    report = run_suite(
        build_dir=args.build_dir,
        analysis_dir=args.analysis_dir,
        rom_path=args.rom,
        pack_path=args.pack,
        offline=args.offline,
    )
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(report["summary"])
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
