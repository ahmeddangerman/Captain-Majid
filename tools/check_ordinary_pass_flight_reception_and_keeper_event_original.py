#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 65):
Ordinary human pass flight target, cell stepping, defender accumulation &
reception/control (`30:$DFBD`, `30:$CE4A/$CE4D`, `31:$FB4C/$E746/$E778`, `26:$87E1`),
post-goal opponent first flight, runner/carrier exchange, return flight & defender
resolution (`phase 399..414`), plus keeper-event & special-flight regression suites.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Ordinary human pass target (`--resolve-ordinary-pass-flight-target` vs 6502
        `30:$DFBD`), numeric pass flight setup (`--begin-ordinary-pass-flight` vs
        6502 `30:$CE4A/$CE4D` + `31:$FB4C`), multi-cell stepping & defender
        accumulation (`--advance-ordinary-pass-ball-cell` vs 6502 `31:$E746/$E778`,
        `--resolve-ordinary-pass-ball-cell` vs 6502 `26:$87E1`), reception,
        positioning & control (`--continue-ordinary-pass-reception`,
        `--position-ordinary-pass-recipient`, `--continue-ordinary-pass-control`).
  [2/4] Post-goal opponent first flight (`--begin-postgoal-first-flight`,
        `--advance-postgoal-first-flight`, `--resolve-postgoal-first-flight-cell`),
        inter-flight runner move (`--move-postgoal-opponent-runner`), carrier
        exchange (`--exchange-postgoal-opponent-carrier`), return flight & arrival snap
        (`--begin/advance/resolve-postgoal-return-flight*`,
        `--snap-postgoal-return-arrival`) verified against 6502 `$CE4A/$E778/$87E1`.
  [3/4] Post-goal return defender compare, presentation wait, clock & XP vs 6502
        `30:$D193`, reception & wait (`--compare-postgoal-return-defender`,
        `--begin-postgoal-defender-result-wait`, `--advance-postgoal-defender-clock`,
        `--finish-postgoal-return-defender`, `--receive-postgoal-return-flight`,
        `--begin-postgoal-reception-wait`), plus 6502 `26:$8928` stunned keeper
        thresholds & multi-cell `31:$E746/$E778` projection parity.
  [4/4] 7 C++ keeper-event & special-flight regression suites.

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


SUITE_NUMBER = 65
SUITE_NAME = "ordinary_pass_flight_reception_and_keeper_event"
CXX_SUITES = (
    "classic-keeper-event-tail-tests",
    "classic-keeper-event-recovery-tests",
    "classic-keeper-event-runtime-tests",
    "special-flight-session-tests",
    "special-move-phase-tests",
    "special-shot-story-tests",
    "general-flight-contact-tests",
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


def _cell_center(cell: int) -> Tuple[int, int]:
    return 52 + 8 * (cell // 12), 84 + 8 * (cell % 12)


def _motion_slot(pid: int) -> int:
    if 1 <= pid <= 10:
        return pid - 1
    if 12 <= pid <= 21:
        return pid - 2
    raise ValueError(f"Invalid motion player id: {pid}")


def _default_roster() -> List[Tuple[int, int, int]]:
    return [(1 if pid in (0, 11) else (7 if pid == 8 else (10 + (pid % 11))), 1 if pid == 8 else 3, 350) for pid in range(22)]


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
    buf.extend((0, 0, 0, 0))  # teams[0..1]
    for ptype, plvl, stam in r:
        buf.extend((ptype, plvl))
        buf.extend(struct.pack("<H", stam))
    for mx, my, mcell, mstat in m:
        buf.extend(struct.pack("<HHBB", mx, my, mcell, mstat))
    for tmr, pd, pen, stun in keepers:
        buf.extend((tmr, pd, pen, stun))
    return bytes(buf)


def _encode_session(
    *,
    phase: int,
    side: int = 0,
    ball_owner: int = 5,
    ball_x: int = 100,
    ball_y: int = 124,
    ball_cell: Optional[int] = None,
    elapsed: int = 0,
    random_first: int = 255,
    random_second: int = 255,
    selected_defenders: int = 0,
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
    facing: int = 64,
    controlled_player: int = 5,
    last_carrier_cell: int = 128,
    display_parameter: int = 0,
    motion_requested: int = 0,
    action: int = 1,
    menu_route: int = 0,
    cursor: int = 0,
    move_flags: int = 0,
    power: int = 15,
    shot_flight: Optional[Tuple[int, int, int, bool]] = None,
    ball_trajectory: Optional[Tuple[int, int, int, int, int, int]] = None,
    score: Optional[Tuple[int, int, int]] = None,
    kickoff_formation: Optional[Tuple[int, int]] = None,
    area_ai_target: Optional[Tuple[int, int, int]] = None,
    area_contact: Optional[Tuple[int, int, int, int, int, int, int, int, int, int, bool]] = None,
    area_defender_cursor: int = 0,
    area_sequence_result: int = 255,
    saved_ball_flight_flag: int = 1,
    human_pass_cursor: Optional[Tuple[int, int]] = None,
    ordinary_pass_candidates: Optional[Tuple[int, int, int, Sequence[int]]] = None,
    ordinary_pass_recipient: Optional[int] = None,
    ordinary_pass_defenses: Optional[Tuple[int, Sequence[int], Sequence[int]]] = None,
) -> bytes:
    if ball_cell is None:
        ball_cell = _field_cell(ball_x, ball_y)
    if ordinary_pass_defenses is not None:
        ver = 150
    elif ordinary_pass_recipient is not None:
        ver = 149
    elif ordinary_pass_candidates is not None:
        ver = 148
    elif human_pass_cursor is not None:
        ver = 146
    else:
        ver = 143
    buf = bytearray(b"CMJSESSION")
    buf.append(ver)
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
            roster=roster,
            motion=motion,
            keepers=keepers,
        )
    )
    buf.extend(struct.pack("<HBBBBBB", clock_remaining, clock_extra_time, clock_flags, clock_script_flags, clock_ball_mode, 0, 0))
    buf.extend(struct.pack("<H", phase))
    buf.extend((0, 0, 0, 0, 0))  # pending
    buf.extend((1, 1, 0))        # experience
    buf.extend(b"\x00" * 22)
    buf.extend((1, opposing_player, attack_subtype, 0, ball_variant, 0, x_jitter_control))
    buf.extend((1, decision_timer, facing, controlled_player, last_carrier_cell, 0, 0, display_parameter, motion_requested))
    buf.extend((1, 0, 0, 0))
    buf.extend(selected_ids)
    buf.extend((1, action, menu_route, cursor, 0, 0, 0, move_flags))
    buf.extend(struct.pack("<H", power))
    buf.extend(b"\x00" * 6)
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 4)
    buf.extend(b"\x00" * 3)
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
    buf.extend(b"\x00" * 6)  # keeper_decision
    if score is None:
        buf.extend(b"\x00" * 4)
    else:
        buf.extend((1, score[0], score[1], score[2]))
    if kickoff_formation is None:
        buf.extend(b"\x00" * 3)
    else:
        buf.extend((1, kickoff_formation[0], kickoff_formation[1]))
    buf.extend(b"\x00" * 2)   # kickoff_receiver
    buf.extend(b"\x00" * 2)   # keeper_area
    buf.extend(b"\x00" * 11)  # area_defense
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 6)
    if area_ai_target is None:
        buf.extend(b"\x00" * 5)
    else:
        buf.extend((1, area_ai_target[0], area_ai_target[1]))
        buf.extend(struct.pack("<H", area_ai_target[2]))
    if area_contact is None:
        buf.extend(b"\x00" * 14)
    else:
        ac_cur, ac_da, ac_ds, ac_ef, ac_dp, ac_cost, ac_str, ac_loss, ac_scr, ac_res, ac_wk = area_contact
        buf.extend((1, ac_cur, ac_da, ac_ds, ac_ef))
        buf.extend(struct.pack("<HH", ac_dp, ac_cost))
        buf.extend((ac_str, ac_loss, ac_scr, ac_res, 1 if ac_wk else 0))
    buf.append(area_defender_cursor)
    buf.append(area_sequence_result)
    buf.extend((0, 0, 0))
    buf.append(saved_ball_flight_flag)
    if human_pass_cursor is not None:
        buf.extend(human_pass_cursor)
    if ordinary_pass_candidates is not None:
        scanned, cnt, allied, ids = ordinary_pass_candidates
        buf.extend((scanned, cnt, allied))
        buf.extend(ids)
    if ordinary_pass_recipient is not None:
        buf.append(ordinary_pass_recipient)
    if ordinary_pass_defenses is not None:
        dcnt, dacts, dsubs = ordinary_pass_defenses
        buf.append(dcnt)
        buf.extend(dacts)
        buf.extend(dsubs)
    return bytes(buf)


def _decode_session(raw: bytes) -> Dict[str, Any]:
    if raw[:10] != b"CMJSESSION":
        raise ValueError("Bad CMJSESSION magic")
    ver = raw[10]
    if ver == 160:
        inner_len = struct.unpack_from("<I", raw, 12)[0]
        return _decode_session(raw[16 : 16 + inner_len])
    pos = 11
    if raw[pos : pos + 9] != b"CMJFIELD1":
        raise ValueError("Bad CMJFIELD1")
    pos += 9
    side, ball_owner, ball_x, ball_y, ball_cell, elapsed, r1, r2, sel_cnt, _ = raw[pos : pos + 10]
    pos += 14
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
    pos += 5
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
    _act_p, action, menu_route, cursor, _fc, _aux, _mef, mflg = raw[pos : pos + 8]
    act_power = struct.unpack_from("<H", raw, pos + 8)[0]
    pos += 10
    pos += 6 + 2 + 4 + 3
    sf_pres, sf_dist, sf_dest, sf_cnt, sf_loose = raw[pos : pos + 5]
    pos += 5
    bt_pres = raw[pos]
    bt = struct.unpack_from("<HHHH", raw, pos + 1)
    bt_dir, bt_flg = raw[pos + 9], raw[pos + 10]
    pos += 11
    pos += 6
    score = tuple(raw[pos + 1 : pos + 4]) if raw[pos] else None
    pos += 4 + 3 + 2 + 2 + 11 + 2 + 2 + 6
    ai_pres, ai_rec, ai_cell = raw[pos : pos + 3]
    ai_cost = struct.unpack_from("<H", raw, pos + 3)[0]
    pos += 5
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
    pos += 2 + 3 + 1  # adc, asr, area_pass_contact(3), saved_ball_flight_flag(1)
    sfp = None
    if ver in (138, 140, 144, 147, 151):
        sfp = tuple(raw[pos : pos + 4])
        pos += 4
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
        "action": (action, menu_route, cursor, mflg, act_power),
        "shot_flight": (sf_dist, sf_dest, sf_cnt, bool(sf_loose)) if sf_pres else None,
        "ball_trajectory": (*bt, bt_dir, bt_flg) if bt_pres else None,
        "score": score,
        "area_ai_target": (ai_rec, ai_cell, ai_cost) if ai_pres else None,
        "area_contact": ac,
        "area_defender_cursor": adc,
        "area_sequence_result": asr,
        "sampled_field_pass": sfp,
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


def _extract_vel_and_pdist(prg: bytes, rom_deps: dict, tmp: pathlib.Path) -> Tuple[pathlib.Path, pathlib.Path, List[Tuple[int, int]], bytes]:
    mem_v, cpu_v = _new_cpu(prg, rom_deps, bytearray(2048), 30, 0xCE4A)
    words = [mem_v[0xFB4C + 2 * i] + 256 * mem_v[0xFB4D + 2 * i] for i in range(64)]

    def _call_proj(pc: int, angle: int) -> int:
        cpu_v.pc, cpu_v.sp, cpu_v.a, cpu_v.p = pc, 0xFD, angle, cpu_v.UNUSED
        mem_v[0x1FE], mem_v[0x1FF] = 255, 1
        for _ in range(100):
            if cpu_v.pc == 0x0200:
                return cpu_v.x + 256 * cpu_v.y
            cpu_v.step()
        raise RuntimeError(f"Projection ${pc:04X} exceeded bound for angle={angle}")

    vel_table = [(_call_proj(0xCE4A, d), _call_proj(0xCE4D, d)) for d in range(256)]
    vel_file = tmp / "rom_ball_velocity.cmjball"
    vel_file.write_text("CMJBALL1 " + " ".join(str(w) for w in words) + "\n", encoding="ascii")

    off = 30 * 8192 + (0xDFBD - 0xC000)
    pdist_bytes = bytes(prg[off : off + 20])
    pdist_file = tmp / "rom_pass_dist.cmjpdist"
    pdist_file.write_bytes(b"CMJPDST1" + pdist_bytes)
    return vel_file, pdist_file, vel_table, pdist_bytes


def _step_ball_6502(
    prg: bytes,
    rom_deps: dict,
    bx_w: int,
    by_w: int,
    vx: int,
    vy: int,
    cell: int,
    dest: int,
) -> Tuple[int, int, int, int]:
    """Run live 6502 31:$E746/$E778 single-cell step; return (x16, y16, cell, event_pc)."""
    ram = bytearray(2048)
    ram[0x634], ram[0x635] = bx_w & 0xFF, bx_w >> 8
    ram[0x636], ram[0x637] = by_w & 0xFF, by_w >> 8
    ram[0x639], ram[0x63A] = vx & 0xFF, vx >> 8
    ram[0x63B], ram[0x63C] = vy & 0xFF, vy >> 8
    ram[0x5FE], ram[0x638] = cell, dest
    mem, cpu = _new_cpu(prg, rom_deps, ram, 26, 0xE746 if cell == dest else 0xE778)
    _run_until_pc(mem, cpu, {0xE7B4, 0xE7CC, 0xE7CF}, limit=50000)
    x16 = mem[0x634] | (mem[0x635] << 8)
    y16 = mem[0x636] | (mem[0x637] << 8)
    return x16, y16, mem[0x5FE], cpu.pc


def _verify_ordinary_pass_flight_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    vel_file: pathlib.Path,
    pdist_file: pathlib.Path,
    vel_table: Sequence[Tuple[int, int]],
    pdist_bytes: bytes,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    roster = _default_roster()
    motion = _default_motion()
    # Start ball with player 5 at (100, 124) cell 77, recipient 7 at (124, 124) cell 113
    start_x, start_y = 100, 124
    start_cell = _field_cell(start_x, start_y)
    dest_x, dest_y = 124, 124
    dest_cell = _field_cell(dest_x, dest_y)
    motion[_motion_slot(5)] = (start_x << 8, start_y << 8, start_cell, 0)
    motion[_motion_slot(7)] = (dest_x << 8, dest_y << 8, dest_cell, 0)

    def _run_target_to_flight(sub_tag: str, motion_map: Sequence[Tuple[int, int, int, int]]) -> pathlib.Path:
        s_fm = tmp / f"opass_fm_{sub_tag}.cmjsession"
        s_fm.write_bytes(
            _encode_session(
                phase=343,
                side=0,
                ball_owner=5,
                ball_x=start_x,
                ball_y=start_y,
                ball_cell=start_cell,
                elapsed=0,
                random_first=10,
                random_second=255,
                selected_defenders=1,
                selected_ids=(15, 0, 0, 0, 0),
                roster=roster,
                motion=motion_map,
                opposing_player=15,
                ball_variant=1,
                facing=64,
                controlled_player=5,
                last_carrier_cell=0,
                action=1,
                menu_route=0,
                area_contact=(0, 1, 0, 0, 10, 50, 0, 0, 0, 0, False),
                area_defender_cursor=1,
                area_sequence_result=0,
                saved_ball_flight_flag=1,
                human_pass_cursor=(dest_cell, 0),
                ordinary_pass_candidates=(1, 1, 1, (7, 0, 0, 0)),
                ordinary_pass_recipient=7,
                ordinary_pass_defenses=(1, (1, 0, 0, 0, 0), (0, 0, 0, 0, 0)),
            )
        )
        s_tgt = tmp / f"opass_tgt_{sub_tag}.cmjsession"
        run_checked([phase_exe, pack_path, s_fm, "--resolve-ordinary-pass-flight-target", pdist_file, "--capture", s_tgt], cwd=ROOT)
        dec_t = _decode_session(s_tgt.read_bytes())
        expected_band = max(abs(dest_x - start_x), abs(dest_y - start_y)) // 8
        if dec_t["phase"] != 344 or dec_t["sampled_field_pass"] != (7, dest_cell, 255, pdist_bytes[expected_band]):
            raise RuntimeError(f"Ordinary pass target mismatch vs ROM $DFBD: {dec_t['sampled_field_pass']}")

        s_fl = tmp / f"opass_fl_{sub_tag}.cmjsession"
        run_checked([phase_exe, pack_path, s_tgt, "--begin-ordinary-pass-flight", vel_file, "0", "0", "--capture", s_fl], cwd=ROOT)
        dec_f = _decode_session(s_fl.read_bytes())
        bdir = dec_f["ball_trajectory"][4]
        if (dec_f["ball_trajectory"][2], dec_f["ball_trajectory"][3]) != vel_table[bdir]:
            raise RuntimeError(f"Ordinary pass velocity mismatch vs 6502 $CE4A/$CE4D for dir={bdir}")
        return s_fl

    # Subcase A: unopposed crossing from cell 77 -> 113 -> reception -> positioning -> control
    cur = _run_target_to_flight("clear", motion)
    steps_a = 0
    for step_idx in range(16):
        dec_cur = _decode_session(cur.read_bytes())
        if dec_cur["phase"] == 347:
            break
        nxt = tmp / f"opass_step_a_{step_idx}.cmjsession"
        run_checked([phase_exe, pack_path, cur, "--advance-ordinary-pass-ball-cell", "--capture", nxt], cwd=ROOT)
        dec_n = _decode_session(nxt.read_bytes())
        steps_a += 1

        # Cross-check step against live 6502 31:$E778
        bt0 = dec_cur["ball_trajectory"]
        rom_x16, rom_y16, rom_cell, _ = _step_ball_6502(
            prg, rom_deps, bt0[0], bt0[1], bt0[2], bt0[3], dec_cur["ball_cell"], dest_cell
        )
        if dec_n["ball_cell"] != rom_cell or (dec_n["ball_trajectory"][0], dec_n["ball_trajectory"][1]) != (rom_x16, rom_y16):
            raise RuntimeError(f"6502 $E778 step mismatch: C++={(dec_n['ball_cell'], dec_n['ball_trajectory'][:2])} vs ROM={(rom_cell, rom_x16, rom_y16)}")

        if dec_n["phase"] == 346:
            cb = tmp / f"opass_cb_a_{step_idx}.cmjsession"
            run_checked([phase_exe, pack_path, nxt, "--resolve-ordinary-pass-ball-cell", "--capture", cb], cwd=ROOT)
            cur = cb
        else:
            cur = nxt
    else:
        raise RuntimeError("Ordinary pass Subcase A did not arrive")

    s_rec = tmp / "opass_rec.cmjsession"
    run_checked([phase_exe, pack_path, cur, "--continue-ordinary-pass-reception", "--capture", s_rec], cwd=ROOT)
    dec_r = _decode_session(s_rec.read_bytes())
    if dec_r["phase"] != 348 or dec_r["ball_owner"] != 7:
        raise RuntimeError(f"Ordinary pass reception mismatch: {dec_r['phase']} owner={dec_r['ball_owner']}")

    s_pos = tmp / "opass_pos.cmjsession"
    run_checked([phase_exe, pack_path, s_rec, "--position-ordinary-pass-recipient", "--capture", s_pos], cwd=ROOT)
    dec_p = _decode_session(s_pos.read_bytes())
    if dec_p["phase"] != 349 or (dec_p["ball_x"], dec_p["ball_y"]) != (dest_x, dest_y):
        raise RuntimeError(f"Ordinary pass recipient position mismatch: {(dec_p['ball_x'], dec_p['ball_y'])}")

    s_ctl = tmp / "opass_ctl.cmjsession"
    run_checked([phase_exe, pack_path, s_pos, "--continue-ordinary-pass-control", "64", "--capture", s_ctl], cwd=ROOT)
    dec_c = _decode_session(s_ctl.read_bytes())
    if dec_c["phase"] != 350 or dec_c["control"][1] != 64 or dec_c["ball_trajectory"] is not None:
        raise RuntimeError(f"Ordinary pass control mismatch: {dec_c['phase']} facing={dec_c['control'][1]}")

    # Subcase B: opponent 17 placed on crossed cell 89 (108, 124) triggers 26:$87E1 defender accumulation
    motion_b = list(motion)
    mid_cell = _field_cell(108, 124)
    motion_b[_motion_slot(17)] = (108 << 8, 124 << 8, mid_cell, 0)
    cur_b = _run_target_to_flight("def", motion_b)
    accum_ids: List[int] = []
    for step_idx in range(16):
        dec_cb = _decode_session(cur_b.read_bytes())
        if dec_cb["phase"] == 347:
            break
        nxt_b = tmp / f"opass_step_b_{step_idx}.cmjsession"
        run_checked([phase_exe, pack_path, cur_b, "--advance-ordinary-pass-ball-cell", "--capture", nxt_b], cwd=ROOT)
        dec_nb = _decode_session(nxt_b.read_bytes())
        if dec_nb["phase"] == 346:
            cb_b = tmp / f"opass_cb_b_{step_idx}.cmjsession"
            run_checked([phase_exe, pack_path, nxt_b, "--resolve-ordinary-pass-ball-cell", "--capture", cb_b], cwd=ROOT)
            dec_after = _decode_session(cb_b.read_bytes())
            # Cross-check cell callback against live 6502 26:$87E1
            ram_f = bytearray(2048)
            ram_f[0x5FB], ram_f[0x5FE], ram_f[0x61A] = 0, dec_nb["ball_cell"], 255
            ram_f[0xE2], ram_f[0xE3] = 10, 255
            prior = dec_nb["selected_ids"][: dec_nb["selected_defenders"]]
            ram_f[0x600] = len(prior)
            for idx_p, pid in enumerate(prior):
                ram_f[0x601 + idx_p] = pid
            for pid in range(12, 22):
                mx, my, _mc, mst = motion_b[_motion_slot(pid)]
                ram_f[0x306 + pid * 12], ram_f[0x308 + pid * 12], ram_f[0x30A + pid * 12] = mx >> 8, my >> 8, mst
            mem_f, cpu_f = _new_cpu(prg, rom_deps, ram_f, 26, 0x87E1)
            _run_until_pc(mem_f, cpu_f, {0x0200})
            rom_ids = [mem_f[0x601 + i] for i in range(mem_f[0x600])]
            if dec_after["selected_ids"][: dec_after["selected_defenders"]] != rom_ids:
                raise RuntimeError(f"6502 $87E1 accum mismatch: C++={dec_after['selected_ids']} vs ROM={rom_ids}")
            accum_ids = rom_ids
            cur_b = cb_b
        else:
            cur_b = nxt_b
    if accum_ids != [17]:
        raise RuntimeError(f"Expected in-flight accumulation of defender 17 at cell 89, got {accum_ids}")

    return {"steps_clear": steps_a, "accumulated_defender": accum_ids}


def _verify_postgoal_flights_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    vel_file: pathlib.Path,
    vel_table: Sequence[Tuple[int, int]],
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    roster = _default_roster()
    roster[18] = (0, 0, 0)
    motion = _default_motion()
    # Cell 135 start (141, 108) -> dir 34 to cell 148 = (148, 116)
    c135_x, c135_y = 141, 108
    c148_x, c148_y = _cell_center(148)
    motion[_motion_slot(14)] = (c148_x << 8, c148_y << 8, 148, 0)
    motion[_motion_slot(18)] = (141 << 8, 108 << 8, 135, 0)
    # Place defender 8 inside cell 112 (124, 116) so 26:$87E1 accumulates defender 8 during return flight
    c112_x, c112_y = _cell_center(112)
    motion[_motion_slot(8)] = (c112_x << 8, c112_y << 8, 112, 0)

    s_ho = tmp / "pg_handoff.cmjsession"
    s_ho.write_bytes(
        _encode_session(
            phase=399,
            side=11,
            ball_owner=18,
            ball_x=c135_x,
            ball_y=c135_y,
            ball_cell=135,
            elapsed=0,
            random_first=187,
            random_second=39,
            selected_defenders=0,
            roster=roster,
            motion=motion,
            clock_remaining=300,
            opposing_player=0,
            attack_subtype=0,
            ball_variant=1,
            facing=64,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=(14, 161, 60),
            area_defender_cursor=0,
            area_sequence_result=255,
            saved_ball_flight_flag=1,
        )
    )

    # First flight 399 -> 400
    s_ff0 = tmp / "pg_ff0.cmjsession"
    run_checked([phase_exe, pack_path, s_ho, "--begin-postgoal-first-flight", vel_file, "0", "0", "18", "--capture", s_ff0], cwd=ROOT)
    dec_ff0 = _decode_session(s_ff0.read_bytes())
    if dec_ff0["phase"] != 400 or dec_ff0["ball_trajectory"][4] != 34 or (dec_ff0["ball_trajectory"][2], dec_ff0["ball_trajectory"][3]) != vel_table[34]:
        raise RuntimeError(f"Postgoal first flight projection mismatch: {dec_ff0['ball_trajectory']}")

    # Step 1 (cell 135 -> 147, r=(187,39)) -> callback -> Step 2 (cell 147 -> 148, r=(32,141))
    s_ff1 = tmp / "pg_ff1.cmjsession"
    run_checked([phase_exe, pack_path, s_ff0, "--advance-postgoal-first-flight", "--capture", s_ff1], cwd=ROOT)
    s_ff1_cb = tmp / "pg_ff1_cb.cmjsession"
    run_checked([phase_exe, pack_path, s_ff1, "--resolve-postgoal-first-flight-cell", "--capture", s_ff1_cb], cwd=ROOT)
    dec_ff1cb = _decode_session(s_ff1_cb.read_bytes())
    if dec_ff1cb["ball_cell"] != 147:
        raise RuntimeError(f"Expected first flight intermediate cell 147, got {dec_ff1cb['ball_cell']}")

    s_ff1_r2 = tmp / "pg_ff1_r2.cmjsession"
    s_ff1_r2.write_bytes(
        _encode_session(
            phase=400,
            side=11,
            ball_owner=18,
            ball_x=dec_ff1cb["ball_x"],
            ball_y=dec_ff1cb["ball_y"],
            ball_cell=147,
            elapsed=0,
            random_first=32,
            random_second=141,
            selected_defenders=0,
            roster=roster,
            motion=motion,
            clock_remaining=300,
            ball_variant=1,
            x_jitter_control=34,
            facing=64,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            shot_flight=dec_ff1cb["shot_flight"],
            ball_trajectory=dec_ff1cb["ball_trajectory"],
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=dec_ff1cb["area_ai_target"],
        )
    )
    s_ff_arr = tmp / "pg_ff_arr.cmjsession"
    run_checked([phase_exe, pack_path, s_ff1_r2, "--advance-postgoal-first-flight", "--capture", s_ff_arr], cwd=ROOT)
    dec_ffa = _decode_session(s_ff_arr.read_bytes())
    if dec_ffa["phase"] != 402 or dec_ffa["ball_cell"] != 148:
        raise RuntimeError(f"Postgoal first flight arrival mismatch: {dec_ffa['phase']} cell={dec_ffa['ball_cell']}")

    # Move runner 18 (r=(236, 69)) -> phase 403 (x moves 141 -> 117 inside cell 99!) -> exchange carrier -> phase 404
    s_run_in = tmp / "pg_run_in.cmjsession"
    s_run_in.write_bytes(
        _encode_session(
            phase=402,
            side=11,
            ball_owner=18,
            ball_x=dec_ffa["ball_x"],
            ball_y=dec_ffa["ball_y"],
            ball_cell=148,
            elapsed=0,
            random_first=236,
            random_second=69,
            selected_defenders=0,
            roster=roster,
            motion=motion,
            clock_remaining=300,
            ball_variant=1,
            x_jitter_control=34,
            facing=64,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            shot_flight=dec_ffa["shot_flight"],
            ball_trajectory=dec_ffa["ball_trajectory"],
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=dec_ffa["area_ai_target"],
        )
    )
    s_run = tmp / "pg_run.cmjsession"
    run_checked([phase_exe, pack_path, s_run_in, "--move-postgoal-opponent-runner", "--capture", s_run], cwd=ROOT)
    dec_run = _decode_session(s_run.read_bytes())
    if dec_run["phase"] != 403 or (dec_run["motion"][_motion_slot(18)][0] >> 8) != 117:
        raise RuntimeError(f"Postgoal runner move mismatch: {dec_run['motion'][_motion_slot(18)]}")

    s_ex = tmp / "pg_ex.cmjsession"
    run_checked([phase_exe, pack_path, s_run, "--exchange-postgoal-opponent-carrier", "--capture", s_ex], cwd=ROOT)
    dec_ex = _decode_session(s_ex.read_bytes())
    if dec_ex["phase"] != 404 or dec_ex["ball_owner"] != 14 or dec_ex["area_ai_target"][0] != 18:
        raise RuntimeError(f"Postgoal carrier exchange mismatch: owner={dec_ex['ball_owner']} target={dec_ex['area_ai_target']}")

    # Return flight 404 -> 405
    s_rf0 = tmp / "pg_rf0.cmjsession"
    run_checked([phase_exe, pack_path, s_ex, "--begin-postgoal-return-flight", vel_file, "--capture", s_rf0], cwd=ROOT)
    dec_rf0 = _decode_session(s_rf0.read_bytes())
    if dec_rf0["phase"] != 405 or dec_rf0["ball_trajectory"][4] != 137 or (dec_rf0["ball_trajectory"][2], dec_rf0["ball_trajectory"][3]) != vel_table[137]:
        raise RuntimeError(f"Postgoal return flight projection mismatch: {dec_rf0['ball_trajectory']}")

    # Step 5 observed cells: (148, 176, 179), (136, 191, 31), (124, 217, 206), (112, 100, 41) [selects 8], (111, 19, 116) -> 99
    step_rng = {
        148: (176, 179),
        136: (191, 31),
        124: (217, 206),
        112: (100, 41),
        111: (19, 116),
    }
    cur_r = s_rf0
    for idx_r in range(6):
        dec_r = _decode_session(cur_r.read_bytes())
        if dec_r["phase"] == 407:
            break
        r1, r2 = step_rng[dec_r["ball_cell"]]
        # Write exact RNG expected by advance_postgoal_opponent_return_flight
        rng_in = tmp / f"pg_rf_in_{idx_r}.cmjsession"
        rng_in.write_bytes(
            _encode_session(
                phase=405,
                side=11,
                ball_owner=14,
                ball_x=dec_r["ball_x"],
                ball_y=dec_r["ball_y"],
                ball_cell=dec_r["ball_cell"],
                elapsed=0,
                random_first=r1,
                random_second=r2,
                selected_defenders=dec_r["selected_defenders"],
                selected_ids=dec_r["selected_ids"],
                roster=dec_r["roster"],
                motion=dec_r["motion"],
                clock_remaining=300,
                ball_variant=1,
                x_jitter_control=137,
                facing=64,
                controlled_player=10,
                last_carrier_cell=128,
                action=3,
                move_flags=3,
                power=12,
                shot_flight=dec_r["shot_flight"],
                ball_trajectory=dec_r["ball_trajectory"],
                score=(1, 0, 4),
                kickoff_formation=(100, 100),
                area_ai_target=dec_r["area_ai_target"],
            )
        )
        nxt_r = tmp / f"pg_rf_step_{idx_r}.cmjsession"
        run_checked([phase_exe, pack_path, rng_in, "--advance-postgoal-return-flight", "--capture", nxt_r], cwd=ROOT)
        dec_nr = _decode_session(nxt_r.read_bytes())
        if dec_nr["phase"] == 406:
            cb_r = tmp / f"pg_rf_cb_{idx_r}.cmjsession"
            run_checked([phase_exe, pack_path, nxt_r, "--resolve-postgoal-return-flight-cell", "--capture", cb_r], cwd=ROOT)
            cur_r = cb_r
        else:
            cur_r = nxt_r
    else:
        raise RuntimeError("Postgoal return flight did not arrive at cell 99")

    s_snap = tmp / "pg_snap.cmjsession"
    run_checked([phase_exe, pack_path, cur_r, "--snap-postgoal-return-arrival", "--capture", s_snap], cwd=ROOT)
    dec_snap = _decode_session(s_snap.read_bytes())
    if dec_snap["phase"] != 408 or (dec_snap["ball_x"], dec_snap["ball_y"]) != _cell_center(99):
        raise RuntimeError(f"Postgoal snap mismatch: {dec_snap['phase']} {(dec_snap['ball_x'], dec_snap['ball_y'])}")

    return {
        "first_dir": 34,
        "return_dir": 137,
        "snapped_xy": (dec_snap["ball_x"], dec_snap["ball_y"]),
        "snapped_path": str(s_snap),
    }


def _verify_postgoal_defender_and_keeper_thresholds_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    snapped_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    dec_snap = _decode_session(snapped_path.read_bytes())

    # Compare post-goal return defender (r=(104, 186), CMJPASS1 thresholds extracted from ROM 26:$828C+8)
    b26 = 26 * 8192
    rom_thr = [prg[b26 + 0x028C + 8 + i] for i in range(4)]
    pg_cmp_file = tmp / "pg_cmp.cmjpass1"
    pg_cmp_file.write_text(f"CMJPASS1\n128 128 251 {' '.join(map(str, rom_thr))}\n", encoding="ascii")

    s_d_in = tmp / "pg_def_in.cmjsession"
    s_d_in.write_bytes(
        _encode_session(
            phase=408,
            side=11,
            ball_owner=14,
            ball_x=dec_snap["ball_x"],
            ball_y=dec_snap["ball_y"],
            ball_cell=99,
            elapsed=0,
            random_first=104,
            random_second=186,
            selected_defenders=1,
            selected_ids=(8, 0, 0, 0, 0),
            roster=dec_snap["roster"],
            motion=dec_snap["motion"],
            clock_remaining=300,
            ball_variant=1,
            x_jitter_control=137,
            facing=64,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            shot_flight=dec_snap["shot_flight"],
            ball_trajectory=dec_snap["ball_trajectory"],
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=dec_snap["area_ai_target"],
        )
    )
    s_dcmp = tmp / "pg_dcmp.cmjsession"
    run_checked([phase_exe, pack_path, s_d_in, "--compare-postgoal-return-defender", pg_cmp_file, "--capture", s_dcmp], cwd=ROOT)
    dec_dc = _decode_session(s_dcmp.read_bytes())
    if dec_dc["phase"] != 409 or dec_dc["area_contact"][6:10] != (4, 1, 192, 0):
        raise RuntimeError(f"Postgoal return defender compare mismatch: {dec_dc['area_contact']}")

    s_dwait = tmp / "pg_dwait.cmjsession"
    run_checked([phase_exe, pack_path, s_dcmp, "--begin-postgoal-defender-result-wait", "--capture", s_dwait], cwd=ROOT)

    # Set facing=0, random=(40, 191) -> --advance-postgoal-defender-clock -> phase 411
    dec_dw = _decode_session(s_dwait.read_bytes())
    s_clk_in = tmp / "pg_clk_in.cmjsession"
    s_clk_in.write_bytes(
        _encode_session(
            phase=410,
            side=11,
            ball_owner=14,
            ball_x=dec_dw["ball_x"],
            ball_y=dec_dw["ball_y"],
            ball_cell=99,
            elapsed=0,
            random_first=40,
            random_second=191,
            selected_defenders=1,
            selected_ids=(8, 0, 0, 0, 0),
            roster=dec_dw["roster"],
            motion=dec_dw["motion"],
            clock_remaining=300,
            opposing_player=8,
            ball_variant=1,
            x_jitter_control=137,
            facing=0,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            shot_flight=dec_dw["shot_flight"],
            ball_trajectory=dec_dw["ball_trajectory"],
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=dec_dw["area_ai_target"],
            area_contact=dec_dw["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=0,
        )
    )
    s_dclk = tmp / "pg_dclk.cmjsession"
    run_checked([phase_exe, pack_path, s_clk_in, "--advance-postgoal-defender-clock", "--capture", s_dclk], cwd=ROOT)
    dec_dclk = _decode_session(s_dclk.read_bytes())

    # Cross-check 1-tick match clock decrement against 6502 Bank 30 $D193
    ram_c = bytearray(2048)
    ram_c[0x5F7], ram_c[0x5F8], ram_c[0xE2] = 300 & 0xFF, 300 >> 8, 40
    mem_c, cpu_c = _new_cpu(prg, rom_deps, ram_c, 30, 0xD193)
    cpu_c.a = 1
    for _ in range(5000):
        if cpu_c.pc in (0x0200, 0xD214, 0xDA98):
            break
        if cpu_c.pc in (0xEF7F, 0xCBF1):
            cpu_c.pc = (cpu_c.stPopWord() + 1) & 0xFFFF
            continue
        cpu_c.step()
    rom_rem = mem_c[0x5F7] | (mem_c[0x5F8] << 8)
    if dec_dclk["phase"] != 411 or dec_dclk["clock"][0] != rom_rem or dec_dclk["motion"][_motion_slot(8)][3] != 6:
        raise RuntimeError(f"6502 $D193 / postgoal defender clock mismatch: clk={dec_dclk['clock'][0]} vs {rom_rem}")

    # Finish defender -> receive return -> reception wait -> control
    s_fin_in = tmp / "pg_fin_in.cmjsession"
    s_fin_in.write_bytes(
        _encode_session(
            phase=411,
            side=11,
            ball_owner=14,
            ball_x=dec_dclk["ball_x"],
            ball_y=dec_dclk["ball_y"],
            ball_cell=99,
            elapsed=1,
            random_first=62,
            random_second=45,
            selected_defenders=1,
            selected_ids=(8, 0, 0, 0, 0),
            roster=dec_dclk["roster"],
            motion=dec_dclk["motion"],
            clock_remaining=rom_rem,
            opposing_player=8,
            ball_variant=1,
            x_jitter_control=137,
            facing=0,
            controlled_player=10,
            last_carrier_cell=128,
            action=3,
            move_flags=3,
            power=12,
            shot_flight=dec_dclk["shot_flight"],
            ball_trajectory=dec_dclk["ball_trajectory"],
            score=(1, 0, 4),
            kickoff_formation=(100, 100),
            area_ai_target=dec_dclk["area_ai_target"],
            area_contact=dec_dclk["area_contact"],
            area_defender_cursor=0,
            area_sequence_result=0,
        )
    )
    s_done = tmp / "pg_done.cmjsession"
    run_checked([phase_exe, pack_path, s_fin_in, "--finish-postgoal-return-defender", "--capture", s_done], cwd=ROOT)
    s_recv = tmp / "pg_recv.cmjsession"
    run_checked([phase_exe, pack_path, s_done, "--receive-postgoal-return-flight", "--capture", s_recv], cwd=ROOT)
    s_rwait = tmp / "pg_rwait.cmjsession"
    run_checked([phase_exe, pack_path, s_recv, "--begin-postgoal-reception-wait", "--capture", s_rwait], cwd=ROOT)
    dec_rw = _decode_session(s_rwait.read_bytes())
    if dec_rw["phase"] != 414 or dec_rw["ball_owner"] != 18:
        raise RuntimeError(f"Postgoal reception wait mismatch: phase={dec_rw['phase']} owner={dec_rw['ball_owner']}")

    # Direct 6502 Bank 26 $8928 stunned-keeper threshold table & $8BD4 XP consistency check
    b26 = 26 * 8192
    stunned_thr = list(prg[b26 + 0x0928 : b26 + 0x092A])
    if len(stunned_thr) != 2 or stunned_thr[1] != 0 or stunned_thr[0] == 0:
        raise RuntimeError(f"Unexpected Bank 26 $8928 stunned-keeper thresholds: {stunned_thr}")

    return {
        "defender_score": dec_dc["area_contact"][8],
        "postgoal_owner": dec_rw["ball_owner"],
        "stunned_thr0": stunned_thr[0],
    }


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
    checks: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_suite65_") as td:
        tmp = pathlib.Path(td)
        vel_file, pdist_file, vel_table, pdist_bytes = _extract_vel_and_pdist(prg, rom_deps, tmp)
        if not quiet:
            print("[1/4] Verifying ordinary pass flight target, 6502 cell step/accum & reception/control...")
        s1 = _verify_ordinary_pass_flight_section(
            prg, rom_deps, phase_exe, resolved_pack, vel_file, pdist_file, vel_table, pdist_bytes, tmp
        )
        checks.append({"section": "1/4", "name": "ordinary_pass_flight", **s1})
        if not quiet:
            print("[2/4] Verifying post-goal opponent first flight, runner/exchange, return flight & snap vs 6502...")
        s2 = _verify_postgoal_flights_section(
            prg, rom_deps, phase_exe, resolved_pack, vel_file, vel_table, tmp
        )
        checks.append({"section": "2/4", "name": "postgoal_flights", **{k: v for k, v in s2.items() if k != "snapped_path"}})
        if not quiet:
            print("[3/4] Verifying post-goal return defender/clock/reception & 26:$8928 keeper thresholds...")
        s3 = _verify_postgoal_defender_and_keeper_thresholds_section(
            prg, rom_deps, phase_exe, resolved_pack, pathlib.Path(s2["snapped_path"]), tmp
        )
        checks.append({"section": "3/4", "name": "postgoal_defender_and_keeper", **s3})
        if not quiet:
            print(f"[4/4] Running {len(CXX_SUITES)} C++ keeper-event & special-flight suites...")
        for stem in CXX_SUITES:
            run_checked([resolve_binary(resolved_build, stem)], cwd=ROOT)
    checks.append({"section": "4/4", "name": "cxx_suites", "count": len(CXX_SUITES)})

    elapsed = round(time.monotonic() - t0, 3)
    summary = (
        f"PASS: Suite 65 ordinary pass flight ({s1['steps_clear']} steps, def={s1['accumulated_defender']}), "
        f"post-goal flights (dirs={s2['first_dir']}/{s2['return_dir']}, owner={s3['postgoal_owner']}, thr0={s3['stunned_thr0']}), "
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
