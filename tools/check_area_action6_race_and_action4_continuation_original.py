#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 61):
Area Action 6 destination mirror, loose-ball race & timeout recovery
(`31:$E688->$E6CF`, `30:$DE96->$DF0D/$DED4`, `26:$8BE5`, `31:$E0DF`), and
Area Action 4 defender filtering, field/control handoff & keeper stamina/contact
(`31:$E54C->$E58F`, `26:$8003/$803C`, `26:$86F6`, `26:$873A->$8EE9`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 31 `$E688->$E6CF` + Bank 30 `$DE96->$DF0D/$DED4` + Bank 31 `$E0DF`
        area action6 destination mirror (`--continue-area-action6`), loose-ball race
        (`--area-action6-race-file`), and winner control setup
        (`--continue-area-action6-winner`, `--prepare-area-action6-control`) across
        all 4 coordinate quadrants, E2[0..7], side 0/11 & XP reward vs `captain-phase-session`.
  [2/4] 6502 Bank 26 `$8BE5` timeout recovery without jitter (`--recover-area-action6`,
        `--continue-area-action6-recovery`, `--prepare-area-action6-control`) across
        direct action-5 capture, 5-defender selection & nearest-player tiebreaks +
        goal-area rejection & `--interactive` parity vs `captain-phase-session`.
  [3/4] 6502 Bank 31 `$E54C` + Bank 26 `$803C/$86F6/$8F72/$873A->$8EE9` area action4
        continuation (`--continue-area-action4`, `--begin-area-action4-encounters`,
        `--continue-area-action4-control`, `--prepare-area-action4-control`,
        `--begin-area-action4-keeper`, `--ack-area-action4-keeper`,
        `--prepare-area-action4-keeper`, `--spend-area-action4-keeper-stamina`,
        `--compare-area-action4-keeper`) across empty/keeper-only/filtered queues
        and keeper stamina/weakened/contact boundaries vs `captain-phase-session`.
  [4/4] 6 C++ keeper-save, clearance-race, clearance-handoff, capture-clearance,
        loose-arrival & defender-selection regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 61
SUITE_NAME = "area_action6_race_and_action4_continuation"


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
    return repo_root / "build"


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    names = (f"{stem}.exe", stem) if os.name == "nt" else (stem, f"{stem}.exe")
    search_dirs = [build_dir, build_dir / "Release", build_dir / "Debug"]
    for d in search_dirs:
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
    from trace_field_loop import trace_loop

    for stem in (
        "captain-phase-session",
        "keeper-save-session-tests",
        "clearance-race-tests",
        "clearance-handoff-tests",
        "capture-clearance-tests",
        "loose-arrival-tests",
        "defender-selection-tests",
    ):
        resolve_binary(build_dir, stem)

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload SHA-256 for {rom_path}")
    prg = rom[16:262160]

    return {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "trace_loop": trace_loop,
        "prg": prg,
        "pack_bytes": pack_path.read_bytes(),
    }


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _wrap_v158(inner: bytes, *, distance: Optional[int] = None) -> bytes:
    ctx = bytes((1, 7, 1, 0, 3))
    out = bytearray(b"CMJSESSION")
    out.append(158)
    out.extend(len(ctx).to_bytes(4, "little"))
    out.extend(ctx)
    out.extend(len(inner).to_bytes(4, "little"))
    out.extend(inner)
    if distance is not None:
        outer = bytearray(b"CMJSESSION")
        outer.append(162)
        outer.append(distance)
        outer.extend(len(out).to_bytes(4, "little"))
        outer.extend(out)
        return bytes(outer)
    return bytes(out)


def _unwrap_session(data: bytes) -> bytes:
    cur = data
    while len(cur) > 16 and cur[:10] == b"CMJSESSION":
        ver = cur[10]
        if ver == 162:
            ln = int.from_bytes(cur[12:16], "little")
            cur = cur[16 : 16 + ln]
        elif ver in (158, 159):
            ctx_len = int.from_bytes(cur[11:15], "little")
            base_off = 15 + ctx_len
            ln = int.from_bytes(cur[base_off : base_off + 4], "little")
            cur = cur[base_off + 4 : base_off + 4 + ln]
        elif ver == 160:
            ln = int.from_bytes(cur[12:16], "little")
            cur = cur[16 : 16 + ln]
        else:
            break
    return cur


def _field_motion_slot(pid: int) -> int:
    if 1 <= pid <= 10:
        return pid - 1
    if 12 <= pid <= 21:
        return pid - 2
    raise ValueError(f"No motion slot for player {pid}")


def _encode_base_field_session(
    *,
    phase: int,
    side: int,
    ball_owner: int,
    ball_x: int,
    ball_y: int,
    action: int,
    menu_route: int,
    ball_variant: int,
    random_first: int,
    random_second: int,
    selected_ids: Sequence[int] = (),
    defense_actions: Sequence[int] = (),
    defense_subtypes: Sequence[int] = (),
    area_sequence_result: int = 0,
    clock_remaining: int = 380,
    ball_mode: int = 0,
    exp_totals: Sequence[int] = (),
    keeper_area: bool = True,
    five_defenders_fifth_action: Optional[int] = None,
    version_override: Optional[int] = None,
) -> Tuple[bytearray, bytearray]:
    """Build synchronized (CMJSESSION v130-v150, 2048-byte NES RAM)."""
    ram = bytearray(2048)
    buf = bytearray(414)
    ver = 142 if five_defenders_fifth_action is not None else (version_override if version_override is not None else 131)
    buf[0:10] = b"CMJSESSION"
    buf[10] = ver
    buf[11:20] = b"CMJFIELD1"

    cell = _field_cell(ball_x, ball_y)
    if cell == 255:
        raise ValueError(f"Non-interior coordinates ({ball_x}, {ball_y})")
    sel = list(selected_ids)
    n_sel = len(sel)

    buf[20] = side
    buf[21] = ball_owner
    buf[22] = ball_x
    buf[23] = ball_y
    buf[24] = cell
    buf[25] = 0
    buf[26] = random_first
    buf[27] = random_second
    buf[28] = n_sel
    buf[29] = 255

    ram[0x5FB] = side
    ram[0x441] = ball_owner
    ram[0x635] = ball_x
    ram[0x637] = ball_y
    ram[0x638] = cell
    ram[0x5FE] = cell
    ram[0x5FF] = 0
    ram[0xE2] = random_first
    ram[0xE3] = random_second
    ram[0x600] = n_sel

    # Teams: formation 0, tactic 0
    buf[30:34] = bytes([0, 0, 0, 0])
    # Roster: 22 players x 4 bytes (type, level, stamina LE16)
    for pid in range(22):
        off = 34 + 4 * pid
        ptype = 1 if pid in (0, 11) else (10 + (pid % 11))
        stamina = 350
        buf[off] = ptype
        buf[off + 1] = 3
        struct.pack_into("<H", buf, off + 2, stamina)
        r_off = 0x300 + 12 * pid
        ram[r_off] = ptype
        ram[r_off + 2] = 3
        ram[r_off + 3] = stamina & 0xFF
        ram[r_off + 4] = stamina >> 8

    # Motion: 20 field slots x 6 bytes
    for m_idx in range(20):
        pid = m_idx + 1 if m_idx < 10 else m_idx + 2
        px = 88 + (m_idx % 5) * 20
        py = 92 + (m_idx // 5) * 16
        if pid == ball_owner:
            px, py = ball_x, ball_y
        off = 122 + 6 * m_idx
        struct.pack_into("<HH", buf, off, (px << 8) | 0x10, (py << 8) | 0x20)
        buf[off + 4] = 0
        buf[off + 5] = 0
        r_off = 0x300 + 12 * pid
        struct.pack_into("<HH", ram, r_off + 5, (px << 8) | 0x10, (py << 8) | 0x20)
        ram[r_off + 9] = 0
        ram[r_off + 10] = 0

    # Keepers: 2 x 4 bytes
    buf[242:250] = bytes(8)

    # Clock: 250..257
    struct.pack_into("<H", buf, 250, clock_remaining)
    buf[252] = 0
    buf[253] = 0
    buf[254] = 0
    buf[255] = ball_mode
    buf[256:258] = bytes(2)
    struct.pack_into("<H", ram, 0x5F7, clock_remaining)

    # Phase + pending
    buf[258] = phase
    buf[259:264] = bytes(5)

    # Experience: 264..289
    buf[264] = 1
    buf[265] = 0
    buf[266] = 0
    totals = list(exp_totals) + [0] * max(0, 11 - len(exp_totals))
    for i in range(11):
        struct.pack_into("<H", buf, 267 + 2 * i, totals[i])

    # Recovery: 289..296 (present, opposing_player, attack_subtype, special_owner_flags, ball_variant, game_mode, x_jitter_control)
    opp = sel[0] if sel else 0
    buf[289] = 1
    buf[290] = opp
    buf[291] = 0
    buf[292] = 0
    buf[293] = ball_variant
    buf[294] = 0
    buf[295] = 0
    ram[0x442] = opp
    ram[0x44E] = ball_variant

    # Control: 296..305 (present, decision_timer, facing, controlled_player, last_carrier_cell, travel_lo, travel_hi, display_param, motion_req)
    ctrl_p = 4
    facing = 64 if side == 0 else 0
    buf[296] = 1
    buf[297] = 10
    buf[298] = facing
    buf[299] = ctrl_p
    buf[300] = 0
    buf[301:305] = bytes(4)

    # Scheduling: 305..314 (present, field_cycle, energy_cycle, special_flags, selected_ids[5])
    buf[305] = 1
    buf[306:309] = bytes(3)
    for i in range(5):
        val = sel[i] if i < n_sel else 0
        buf[309 + i] = val
        ram[0x601 + i] = val

    # Action: 314..324
    buf[314] = 1  # present
    buf[315] = action
    buf[316] = menu_route
    buf[317] = n_sel  # cursor == selected_defenders after poll
    buf[318] = 0
    buf[319] = 0
    buf[320:324] = bytes(4)
    ram[0x43B] = action
    ram[0x621] = menu_route

    # Keeper area: 370..372
    if keeper_area:
        buf[370] = 1
        buf[371] = 255
        ram[0x61A] = 255

    # Area defense: 372..383
    d_acts = list(defense_actions) + [255] * max(0, 4 - len(defense_actions))
    d_subs = list(defense_subtypes) + [0] * max(0, 4 - len(defense_subtypes))
    if n_sel > 0:
        buf[372] = 1
        for i in range(4):
            buf[373 + i] = d_acts[i]
            buf[377 + i] = d_subs[i]
            ram[0x60B + i] = d_acts[i]
        buf[381] = 0
        buf[382] = 0

    # Area AI target: 393..398
    buf[393] = 1
    buf[394] = 0  # recipient
    buf[395] = cell if (action == 6 and menu_route == 2) else 0
    struct.pack_into("<H", buf, 396, 0)

    # Area defender cursor + sequence result: 412..413
    buf[412] = n_sel
    buf[413] = area_sequence_result
    ram[0x612] = area_sequence_result

    # Version 132..134 trailing fields (area_pass_contact[3] + saved_ball_flight_flag[1])
    if ver >= 132 and five_defenders_fifth_action is None:
        buf.extend(bytes(4))
    # Version 142 trailing fields (area_pass_contact[3], saved_ball_flight_flag[1], human_defense_choices[10])
    if five_defenders_fifth_action is not None:
        buf.extend(bytes(4))  # area_pass_contact(3) + saved_ball_flight_flag(1)
        for i in range(4):
            buf.append(d_acts[i])
        buf.append(five_defenders_fifth_action)
        for i in range(4):
            buf.append(d_subs[i])
        buf.append(0)
        ram[0x60F] = five_defenders_fifth_action

    return buf, ram


def _run_31_e688_and_de96(
    prg: bytes,
    base_ram: bytes,
    deps: dict,
    *,
    side: int,
    ball_x: int,
    ball_y: int,
    r1: int,
    r2: int,
    positions: Sequence[Tuple[int, int]],
) -> Tuple[Tuple[int, int, int, int], Dict[str, Any]]:
    """Run 6502 31:$E688->$E6CF mirror setup, then 30:$DE96->$DF0D/$DED4 race."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]

    ram = bytearray(base_ram)
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x5FB] = side
    ram[0x635] = ball_x
    ram[0x637] = ball_y
    ram[0xE2] = r1
    ram[0xE3] = r2
    ram[0x191] = 0x85
    ram[0x192] = 0xEB
    for idx, pid in enumerate((*range(1, 11), *range(12, 22))):
        px, py = positions[idx]
        at = 0x300 + 12 * pid
        ram[at + 6] = px
        ram[at + 8] = py
        ram[at + 10] = 0

    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.registers[6:8] = [26, 27]
    m.select = 7
    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p = 0xE688, 0x50, cpu.UNUSED

    dest_tuple: Optional[Tuple[int, int, int, int]] = None
    race_info: Optional[Dict[str, Any]] = None
    for _ in range(50000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f"31:$E688/30:$DE96 jumped outside PRG: ${cpu.pc:04X}")
        bank = m.bank_at(cpu.pc)
        if bank == 30 and cpu.pc == 0xDE96 and dest_tuple is None:
            dest_tuple = (m[0x635], m[0x637], m[0x638], m[0x62B])
        elif bank == 30 and cpu.pc == 0xDF0D:
            race_info = {
                "outcome": "winner",
                "winner": m[0x441],
                "side": m[0x5FB],
                "remaining": m[0x430],
                "active_cand": m[0x431],
                "opposing_cand": m[0x432],
                "ball_x": m[0x635],
                "ball_y": m[0x637],
                "owner_x": m[0x300 + 12 * m[0x441] + 6],
                "owner_y": m[0x300 + 12 * m[0x441] + 8],
            }
            break
        elif bank == 30 and cpu.pc == 0xDED4:
            race_info = {
                "outcome": "timeout",
                "winner": None,
                "side": m[0x5FB],
                "remaining": m[0x430],
                "active_cand": m[0x431],
                "opposing_cand": m[0x432],
                "ball_x": m[0x635],
                "ball_y": m[0x637],
                "ram": bytes(m.ram),
            }
            break
        cpu.step()
    if dest_tuple is None or race_info is None:
        raise RuntimeError("31:$E688->$DE96 trace exceeded instruction bound")
    return dest_tuple, race_info


def _run_26_8be5_recovery(
    prg: bytes,
    ram_bytes: bytes,
    deps: dict,
) -> Dict[str, Any]:
    """Run 6502 Bank 26 `$8BE5` (timeout recovery without jitter) to 26:$8C31 / 30:$C60F."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]

    ram = bytearray(ram_bytes)
    ram[:0x1A] = bytes(0x1A)
    for addr, val in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
        (5, 1), (6, 0x50), (7, 26), (8, 27),
        (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        ram[addr] = val
    ram[0x23] = ram[0x22] | 7
    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.registers[6:8] = [26, 27]
    m.select = m[0x23]
    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p = 0x8BE5, 0x50, cpu.UNUSED

    for _ in range(200000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f"26:$8BE5 jumped outside PRG: ${cpu.pc:04X}")
        bank = m.bank_at(cpu.pc)
        if cpu.pc == 0xCAAE:
            m[0x1B] |= 128
            m[0x515] = 0
            m[0x1C], m[0x1E] = 129, 129
            if m[0x498]:
                m[0x498] -= 1
        if (bank == 26 and cpu.pc == 0x8C31) or (bank == 30 and cpu.pc == 0xC60F):
            owner = m[0x441]
            return {
                "owner": owner,
                "side": m[0x5FB],
                "ball_x": m[0x635],
                "ball_y": m[0x637],
                "owner_x": m[0x300 + 12 * owner + 6],
                "owner_y": m[0x300 + 12 * owner + 8],
                "attack_subtype": m[0x43C],
            }
        cpu.step()
    raise RuntimeError("26:$8BE5 trace exceeded bound before 26:$8C31 / 30:$C60F")


def verify_action6_destination_race_and_winner_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    # Extract 16-byte CMJAREA6 table from ROM fixed bank 31:$E6CF
    area6_off = len(prg) - 8192 + (0xE6CF - 0xE000)
    area6_bytes = prg[area6_off : area6_off + 16]
    area6_file = work / "area6.cmjarea6"
    area6_file.write_text("CMJAREA6 " + " ".join(str(b) for b in area6_bytes) + "\n", encoding="ascii")

    # Extract 256-entry CMJRACE table from Bank 29:$AFAE (+8/+10 fields)
    race_rows: List[str] = []
    for prof in range(256):
        off = 29 * 8192 + (0xAFAE - 0xA000) + 12 * prof + 8
        f_spd, s_spd = struct.unpack_from("<HH", prg, off)
        race_rows.append(f"{f_spd} {s_spd}")
    race_file = work / "race.cmjrace"
    race_file.write_text("\n".join(race_rows) + "\n", encoding="ascii")

    cases = 0
    outcomes_seen: set[str] = set()
    quadrants_seen: set[Tuple[int, int]] = set()

    # Sweep all 4 MSB quadrants, E2[0..7], side 0 & side 11, and empty vs nonempty defenders
    configs = [
        # (side, owner, bx, by, r1, sel_ids, def_acts, close_to_dest_winner_mode)
        (0, 4, 68, 108, 0, [], [], "close_all"),
        (0, 4, 68, 148, 1, [14, 17], [2, 4], "far_timeout"),
        (11, 16, 188, 108, 2, [3, 9], [4, 6], "close_all"),
        (11, 16, 188, 148, 3, [3, 8], [2, 5], "far_timeout"),
        (11, 18, 196, 112, 4, [], [], "close_all"),
        (0, 3, 60, 140, 5, [13, 18, 20], [5, 2, 4], "close_all"),
        (11, 14, 180, 116, 6, [2, 5, 9], [4, 2, 6], "far_timeout"),
        (0, 9, 64, 132, 7, [12, 16], [6, 4], "close_all"),
    ]

    for idx, (side, owner, bx, by, r1, sel_ids, def_acts, mode) in enumerate(configs):
        quad = (1 if bx >= 128 else 0, 1 if by >= 128 else 0)
        quadrants_seen.add(quad)

        sess, ram = _encode_base_field_session(
            phase=93,
            side=side,
            ball_owner=owner,
            ball_x=bx,
            ball_y=by,
            action=6,
            menu_route=2,
            ball_variant=1,
            random_first=r1,
            random_second=(0x85 + idx * 17) & 0xFF,
            selected_ids=sel_ids,
            defense_actions=def_acts,
            area_sequence_result=1 if sel_ids else 0,
        )

        # Position players either close to mirrored target (so race wins cleanly)
        # or far enough that race times out across 4 steps
        positions: List[Tuple[int, int]] = []
        target_x_est = area6_bytes[2 * (r1 & 7)] ^ (0xFF if bx >= 128 else 0)
        target_y_est = area6_bytes[2 * (r1 & 7) + 1] ^ (0xFF if by >= 128 else 0)
        for pid in (*range(1, 11), *range(12, 22)):
            m_idx = _field_motion_slot(pid)
            if mode == "close_all":
                # Keep one active player at mirrored destination so race finishes in 1 round
                if pid == (4 if side == 0 else 14):
                    px, py = max(52, min(200, target_x_est)), max(84, min(170, target_y_est))
                else:
                    px, py = 128, 128
            else:
                px, py = 200 if target_x_est < 128 else 56, 168 if target_y_est < 128 else 88
            struct.pack_into("<HH", sess, 122 + 6 * m_idx, (px << 8) | 0x10, (py << 8) | 0x20)
            positions.append((px, py))

        dest_6502, race_6502 = _run_31_e688_and_de96(
            prg,
            bytes(ram),
            deps,
            side=side,
            ball_x=bx,
            ball_y=by,
            r1=r1,
            r2=ram[0xE3],
            positions=positions,
        )

        p93 = work / f"a6_{idx}_93.cmjsession"
        p104 = work / f"a6_{idx}_104.cmjsession"
        p_race = work / f"a6_{idx}_race.cmjsession"
        p93.write_bytes(sess)

        facing_in = 0 if side == 11 else 64
        run_checked(
            [ps_exe, pack_path, p93, "--continue-area-action6", area6_file, str(facing_in), "2", "--capture", p104],
            cwd=ROOT,
        )
        b104 = p104.read_bytes()
        got_dest = (b104[22], b104[23], b104[24], 4)
        if b104[258] != 104 or got_dest != dest_6502 or b104[395] != dest_6502[2] or b104[370] != 0:
            raise RuntimeError(
                f"Action6 dest mismatch idx={idx}: phase={b104[258]} got={got_dest} vs 6502={dest_6502}"
            )
        # XP reward tier +1 iff selected_defenders != 0
        before_xp = struct.unpack_from("<H", sess, 267)[0]
        after_xp = struct.unpack_from("<H", b104, 267)[0]
        if bool(sel_ids) != (after_xp > before_xp):
            raise RuntimeError(
                f"Action6 XP mismatch idx={idx}: sel={len(sel_ids)} xp={before_xp}->{after_xp}"
            )

        run_checked([ps_exe, pack_path, p104, "--area-action6-race-file", race_file, "--capture", p_race], cwd=ROOT)
        b_race = p_race.read_bytes()
        outcomes_seen.add(race_6502["outcome"])

        if race_6502["outcome"] == "winner":
            if (
                b_race[258] != 106
                or b_race[21] != race_6502["winner"]
                or b_race[20] != race_6502["side"]
                or b_race[333] != race_6502["remaining"]
                or b_race[334] != race_6502["active_cand"]
                or b_race[335] != race_6502["opposing_cand"]
            ):
                raise RuntimeError(
                    f"Action6 winner mismatch idx={idx}: phase={b_race[258]} "
                    f"cpp={(b_race[21], b_race[20], b_race[333], b_race[334], b_race[335])} "
                    f"vs 6502={(race_6502['winner'], race_6502['side'], race_6502['remaining'], race_6502['active_cand'], race_6502['opposing_cand'])}"
                )
            in_goal_area = 96 <= b_race[23] < 160 and (b_race[22] < 80 or b_race[22] >= 176)
            p108 = work / f"a6_{idx}_108.cmjsession"
            p_ctrl = work / f"a6_{idx}_ctrl.cmjsession"
            if in_goal_area:
                fail = subprocess.run(
                    [ps_exe, pack_path, p_race, "--continue-area-action6-winner", "0", "0", "--capture", p108],
                    cwd=ROOT,
                    capture_output=True,
                    text=True,
                )
                if fail.returncode == 0:
                    raise RuntimeError("Action6 winner accepted goal-area coordinates without keeper handoff")
            else:
                run_checked(
                    [ps_exe, pack_path, p_race, "--continue-area-action6-winner", "0", "0", "--capture", p108],
                    cwd=ROOT,
                )
                if p108.read_bytes()[258] != 108:
                    raise RuntimeError(f"Action6 winner ack did not enter phase 108 ({p108.read_bytes()[258]})")
                run_checked(
                    [ps_exe, pack_path, p108, "--prepare-area-action6-control", "--capture", p_ctrl],
                    cwd=ROOT,
                )
                bc = p_ctrl.read_bytes()
                if bc[258] != 113 or bc[297] != 10 or bc[28] != 0:
                    raise RuntimeError(f"Action6 winner control setup invalid: phase={bc[258]} timer={bc[297]}")
        else:
            if (
                b_race[258] != 107
                or b_race[333] != 0
                or b_race[334] != race_6502["active_cand"]
                or b_race[335] != race_6502["opposing_cand"]
            ):
                raise RuntimeError(f"Action6 timeout mismatch idx={idx}: phase={b_race[258]} rem={b_race[333]}")
        cases += 1

    # Reject wrong action at phase 93
    bad_sess, _ = _encode_base_field_session(
        phase=93, side=0, ball_owner=4, ball_x=68, ball_y=108, action=4, menu_route=2, ball_variant=1,
        random_first=0, random_second=0, selected_ids=[], defense_actions=[], area_sequence_result=0,
    )
    p_bad = work / "a6_bad.cmjsession"
    p_bad.write_bytes(bad_sess)
    bad_proc = subprocess.run(
        [ps_exe, pack_path, p_bad, "--continue-area-action6", area6_file, "64", "0"],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    if bad_proc.returncode == 0:
        raise RuntimeError("continue-area-action6 unexpectedly accepted action=4")

    if len(quadrants_seen) != 4 or outcomes_seen != {"winner", "timeout"}:
        raise RuntimeError(f"Incomplete action6 coverage: quads={quadrants_seen}, outcomes={outcomes_seen}")

    return (
        f"31:$E688->$E6CF + 30:$DE96->$DF0D/$DED4 area action6 dest/race "
        f"({cases} cases, quads=4/4, outcomes={sorted(outcomes_seen)})",
        cases,
    )


def verify_action6_timeout_recovery_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    cases = 0
    interactive_ok = False
    direct_capture_seen = False
    nearest_tie_seen = False

    # Construct phase-109 (area_action6_race_timeout) sessions directly across:
    # - empty defenders
    # - 2..4 defenders without capture vs with action=5 direct capture (r1 < 64)
    # - 5 defenders with human_defense_choices action=5 at slot 4
    # - nearest equal-distance tiebreaks for r1 bit7=0 (0x00) vs bit7=1 (0x80)
    scenarios = [
        # (tag, side, owner, dest_x, dest_y, r1, r2, sel_ids, def_acts, fifth_act, owner_pos_map)
        ("t_empty", 0, 4, 156, 128, 0x80, 0x10, [], [], None, {6: (152, 128), 16: (152, 128)}),
        ("t_tie_home_r7", 0, 4, 156, 128, 0x00, 0x10, [14, 17], [2, 4], None, {6: (152, 128), 16: (152, 128)}),
        ("t_tie_away_r7", 0, 4, 156, 128, 0x80, 0x10, [14, 17], [2, 4], None, {6: (152, 128), 16: (152, 128)}),
        ("t_direct_slot1", 0, 4, 148, 120, 0x20, 0x44, [14, 17, 19], [2, 5, 4], None, {3: (100, 100), 17: (140, 112)}),
        ("t_direct_5th", 0, 4, 148, 136, 0x18, 0x22, [13, 15, 17, 19, 21], [2, 4, 6, 2], 5, {5: (100, 100), 21: (140, 128)}),
        ("t_side11_nearest", 11, 16, 100, 120, 0x90, 0x33, [3, 7], [2, 6], None, {3: (104, 120), 14: (180, 160)}),
    ]

    for idx, (tag, side, owner, bx, by, r1, r2, sel_ids, def_acts, fifth, pos_map) in enumerate(scenarios):
        sess, ram = _encode_base_field_session(
            phase=107,
            side=side,
            ball_owner=owner,
            ball_x=bx,
            ball_y=by,
            action=6,
            menu_route=2,
            ball_variant=1,
            random_first=r1,
            random_second=r2,
            selected_ids=sel_ids,
            defense_actions=def_acts,
            area_sequence_result=1 if sel_ids else 0,
            keeper_area=False,
            five_defenders_fifth_action=fifth,
        )
        # Phase 107 requires elapsed=1, clearance_flight (330..332) & clearance_race (332..336)
        sess[25] = 1
        ram[0x5FF] = 1
        sess[330:332] = bytes([1, 4])
        sess[332:336] = bytes([1, 0, 4 if side == 0 else 14, 14 if side == 0 else 4])
        ram[0x62B] = 4

        # Place players cleanly far except specified pos_map
        for m_idx in range(20):
            pid = m_idx + 1 if m_idx < 10 else m_idx + 2
            px, py = pos_map.get(pid, (52, 84) if bx > 128 else (200, 170))
            struct.pack_into("<HH", sess, 122 + 6 * m_idx, (px << 8) | 0x10, (py << 8) | 0x20)
            r_off = 0x300 + 12 * pid
            struct.pack_into("<HH", ram, r_off + 5, (px << 8) | 0x10, (py << 8) | 0x20)

        exp_6502 = _run_26_8be5_recovery(prg, bytes(ram), deps)
        p109 = work / f"{tag}_109.cmjsession"
        p107 = work / f"{tag}_107.cmjsession"
        p110 = work / f"{tag}_110.cmjsession"
        p_ctrl = work / f"{tag}_ctrl.cmjsession"
        p109.write_bytes(_wrap_v158(bytes(sess), distance=4) if fifth is not None else sess)

        run_checked([ps_exe, pack_path, p109, "--recover-area-action6", "--capture", p107], cwd=ROOT)
        b107 = _unwrap_session(p107.read_bytes())
        m_slot = _field_motion_slot(b107[21])
        cpp_ox = b107[122 + 6 * m_slot + 1]
        cpp_oy = b107[122 + 6 * m_slot + 3]

        if (
            b107[258] != 109
            or b107[21] != exp_6502["owner"]
            or b107[20] != exp_6502["side"]
            or b107[22] != exp_6502["ball_x"]
            or b107[23] != exp_6502["ball_y"]
            or cpp_ox != exp_6502["owner_x"]
            or cpp_oy != exp_6502["owner_y"]
            or b107[291] != exp_6502["attack_subtype"]
        ):
            raise RuntimeError(
                f"26:$8BE5 mismatch on {tag}: cpp={(b107[258], b107[21], b107[20], b107[22], b107[23], cpp_ox, cpp_oy, b107[291])} "
                f"vs 6502={exp_6502}"
            )

        if "direct" in tag:
            direct_capture_seen = True
        if "tie" in tag:
            nearest_tie_seen = True

        run_checked([ps_exe, pack_path, p107, "--continue-area-action6-recovery", "64", "0", "--capture", p110], cwd=ROOT)
        if _unwrap_session(p110.read_bytes())[258] != 110:
            raise RuntimeError(f"Expected phase 110 after recovery ack on {tag}, got {_unwrap_session(p110.read_bytes())[258]}")
        run_checked([ps_exe, pack_path, p110, "--prepare-area-action6-control", "--capture", p_ctrl], cwd=ROOT)
        bc = _unwrap_session(p_ctrl.read_bytes())
        if bc[258] != 113 or bc[297] != 10 or bc[28] != 0:
            raise RuntimeError(f"Action6 recovery control setup failed on {tag}: phase={bc[258]}")

        if not interactive_ok and tag == "t_tie_home_r7":
            p_inter = work / f"{tag}_inter.cmjsession"
            cmds = [
                "recover-area-action6",
                "continue-area-action6-recovery 64 0",
                "prepare-area-action6-control",
                f"save {p_inter}",
                "quit",
                "",
            ]
            inter_run = run_checked([ps_exe, pack_path, p109, "--interactive"], cwd=ROOT, stdin_text="\n".join(cmds))
            if "Error:" in inter_run.stdout or p_inter.read_bytes() != bc:
                raise RuntimeError("Interactive action6 timeout recovery chain mismatch")
            interactive_ok = True

        cases += 1

    if not direct_capture_seen or not nearest_tie_seen or not interactive_ok:
        raise RuntimeError(
            f"Incomplete action6 recovery coverage: direct={direct_capture_seen}, tie={nearest_tie_seen}, inter={interactive_ok}"
        )

    return (
        f"26:$8BE5 area action6 timeout recovery "
        f"({cases} chains, direct_capture=True, tiebreaks=True, interactive=True)",
        cases,
    )


def verify_action4_continuation_and_keeper_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    cases = 0
    routes_seen: set[int] = set()

    # 3a) Bank 31 `$E54C` Area Action 4 defender filter (`action == 5` field-only) & no-encounter vs encounter branch
    for idx, (sel_ids, def_acts, variant) in enumerate(
        [
            ([3], [6], 1),  # single non-5 defender -> control route (phase 103), retains prefix
            ([3, 7], [2, 6], 2),  # multiple non-5 defenders -> control route (phase 103), retains prefix
            ([1, 5, 8], [6, 4, 2], 1),  # 3 non-5 actions -> control route (phase 103)
            ([3, 5, 8], [2, 5, 4], 1),  # keeps [5] -> encounter route (phase 102)
            ([2, 4, 6, 9], [5, 2, 6, 5], 2),  # filters 4 defenders -> keeps [2, 9] -> encounter route (phase 102)
        ]
    ):
        sess, ram = _encode_base_field_session(
            phase=93,
            side=11,
            ball_owner=14,
            ball_x=64,
            ball_y=124,
            action=4,
            menu_route=1,
            ball_variant=variant,
            random_first=10 + idx,
            random_second=20 + idx,
            selected_ids=sel_ids,
            defense_actions=def_acts,
            area_sequence_result=1 if sel_ids else 0,
        )

        # Trace 6502 31:$E54C -> either 31:$E0DF (no encounters) or 26:$803C (encounters)
        ram[:0x1A] = bytes(0x1A)
        for addr, val in (
            (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
            (5, 1), (6, 0x50), (7, 26), (8, 27),
            (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
        ):
            ram[addr] = val
        ram[0x23] = ram[0x22] | 7
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = m[0x23]
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0xE54C, 0x50, cpu.UNUSED
        stop_branch: Optional[int] = None
        for _ in range(150000):
            if cpu.pc < 0x8000:
                raise RuntimeError(f"31:$E54C jumped outside PRG: ${cpu.pc:04X}")
            if cpu.pc == 0xCAAE:
                m[0x1B] |= 128
                m[0x515] = 0
                m[0x1C], m[0x1E] = 129, 129
                if m[0x498]:
                    m[0x498] -= 1
            bank = m.bank_at(cpu.pc)
            if bank == 31 and cpu.pc == 0xE0DF:
                stop_branch = 103
                break
            if bank == 26 and cpu.pc == 0x803C:
                stop_branch = 102
                break
            cpu.step()
        if stop_branch is None:
            raise RuntimeError(f"31:$E54C trace did not reach expected stop for case {idx}")

        exp_count = m[0x600]
        exp_ids = [m[0x601 + k] for k in range(exp_count)]

        p93 = work / f"a4_{idx}_93.cmjsession"
        p_cont = work / f"a4_{idx}_cont.cmjsession"
        p93.write_bytes(sess)

        run_checked([ps_exe, pack_path, p93, "--continue-area-action4", "0", "1", "--capture", p_cont], cwd=ROOT)
        bc = p_cont.read_bytes()
        routes_seen.add(bc[258])
        got_ids = list(bc[309 : 309 + exp_count])
        if bc[258] != stop_branch or bc[28] != exp_count or got_ids != exp_ids or bc[293] != 0 or bc[370] != 0:
            raise RuntimeError(
                f"31:$E54C mismatch case {idx}: cpp=(phase={bc[258]}, n={bc[28]}, ids={got_ids}, var={bc[293]}) "
                f"vs 6502=(phase={stop_branch}, n={exp_count}, ids={exp_ids})"
            )

        # XP reward +1 iff initial selected_defenders != 0
        before_xp = struct.unpack_from("<H", sess, 267)[0]
        after_xp = struct.unpack_from("<H", bc, 267)[0]
        if bool(sel_ids) != (after_xp > before_xp):
            raise RuntimeError(f"Action4 XP mismatch case {idx}: sel={len(sel_ids)} xp={before_xp}->{after_xp}")

        p_next = work / f"a4_{idx}_next.cmjsession"
        if stop_branch == 103:
            p_ready = work / f"a4_{idx}_ready.cmjsession"
            run_checked([ps_exe, pack_path, p_cont, "--continue-area-action4-control", "--capture", p_next], cwd=ROOT)
            if p_next.read_bytes()[258] != 161:
                raise RuntimeError(f"Action4 control entry phase expected 161, got {p_next.read_bytes()[258]}")
            run_checked([ps_exe, pack_path, p_next, "--prepare-area-action4-control", "--capture", p_ready], cwd=ROOT)
            br = p_ready.read_bytes()
            if br[258] != 162 or br[297] != 10 or br[28] != 0:
                raise RuntimeError(f"Action4 control ready invalid: phase={br[258]} timer={br[297]}")
        else:
            run_checked([ps_exe, pack_path, p_cont, "--begin-area-action4-encounters", "--capture", p_next], cwd=ROOT)
            bn = p_next.read_bytes()
            if bn[258] != 160 or bn[316] != 0 or bn[293] != 0:
                raise RuntimeError(f"Action4 field entry invalid: phase={bn[258]} route={bn[316]}")
        cases += 1

    # 3b) Bank 26 `$86F6 / $8F72 / $834C` Action 4 keeper handoff chain (phase 166 -> 169 -> 170 -> 171 -> 172 -> 173)
    keeper_checked = 0
    for k_idx, (stamina0, r1, r2) in enumerate(
        [
            (51, 127, 128),
            (50, 255, 255),
            (49, 127, 128),
            (0, 255, 255),
        ]
    ):
        sess, ram = _encode_base_field_session(
            phase=166,
            side=11,
            ball_owner=12,
            ball_x=64,
            ball_y=124,
            action=4,
            menu_route=0,
            ball_variant=0,
            random_first=r1,
            random_second=r2,
            selected_ids=[],
            defense_actions=[5],
            area_sequence_result=1,
            keeper_area=False,
            version_override=134,
        )
        sess[25] = 1  # elapsed = 1
        sess[372] = 1
        sess[373:377] = bytes([5, 255, 255, 255])
        struct.pack_into("<H", sess, 34 + 2, stamina0)  # keeper 0 stamina
        sess[34] = 1  # keeper 0 type = 1
        ram[0x300] = 1
        ram[0x303] = stamina0 & 0xFF
        ram[0x304] = stamina0 >> 8
        ram[0x635], ram[0x637] = 64, 124

        p166 = work / f"a4k_{k_idx}_166.cmjsession"
        p169 = work / f"a4k_{k_idx}_169.cmjsession"
        p170 = work / f"a4k_{k_idx}_170.cmjsession"
        p171 = work / f"a4k_{k_idx}_171.cmjsession"
        p172 = work / f"a4k_{k_idx}_172.cmjsession"
        p173 = work / f"a4k_{k_idx}_173.cmjsession"
        p166.write_bytes(sess)

        run_checked([ps_exe, pack_path, p166, "--begin-area-action4-keeper", "--capture", p169], cwd=ROOT)
        run_checked([ps_exe, pack_path, p169, "--ack-area-action4-keeper", "64", "2", "--capture", p170], cwd=ROOT)
        run_checked([ps_exe, pack_path, p170, "--prepare-area-action4-keeper", "50", "0", "8", "0", "--capture", p171], cwd=ROOT)
        run_checked([ps_exe, pack_path, p171, "--spend-area-action4-keeper-stamina", "--capture", p172], cwd=ROOT)
        b172 = p172.read_bytes()
        stamina_after = struct.unpack_from("<H", b172, 34 + 2)[0]
        weakened_cpp = b172[411]
        exp_weakened = 1 if stamina0 < 50 else 0
        exp_stamina = (stamina0 - 50) if stamina0 >= 50 else 0
        if b172[258] != 172 or stamina_after != exp_stamina or weakened_cpp != exp_weakened:
            raise RuntimeError(
                f"Action4 keeper stamina mismatch k={k_idx}: got=({stamina_after}, w={weakened_cpp}) vs ({exp_stamina}, w={exp_weakened})"
            )

        run_checked([ps_exe, pack_path, p172, "--compare-area-action4-keeper", "22", "0", "128", "0", "--capture", p173], cwd=ROOT)
        b173 = p173.read_bytes()
        if b173[258] != 173:
            raise RuntimeError(f"Action4 keeper compare expected phase 173, got {b173[258]}")

        # Compare C++ keeper comparison result & score against 6502 `26:$873B -> $8EE9 -> $87DD`
        k_ram = bytearray(ram)
        k_ram[0x22], k_ram[0x23], k_ram[0x24], k_ram[0x25] = 0, 7, 26, 27
        k_ram[0x191], k_ram[0x192] = 0x85, 0xEB
        k_ram[0x43B] = 0  # attack = 0
        k_ram[0x43C] = 128  # attack_subtype = 128 (aerial)
        k_ram[0x43D] = 6  # keeper action 6 (`$043D - 5 = 1`)
        k_ram[0x43E] = 0
        k_ram[0x61C], k_ram[0x61D] = 22, 0
        k_ram[0x32], k_ram[0x33] = 8, 0
        k_ram[0x3A] = 128 if weakened_cpp else 0
        k_ram[0x621] = 3  # game_mode = 3
        k_ram[0x442] = 0  # keeper 0
        km = ObservedCartridge(prg, bytes(k_ram), None, set())
        km.registers[6:8] = [26, 27]
        km.select = 7
        k_cpu = MPU(memory=km)
        k_cpu.pc, k_cpu.sp, k_cpu.p = 0x873A, 0xFD, k_cpu.UNUSED | k_cpu.CARRY
        for _ in range(15000):
            if k_cpu.pc < 0x8000:
                raise RuntimeError(f"26:$873A keeper compare outside PRG: ${k_cpu.pc:04X}")
            if km.bank_at(k_cpu.pc) == 26 and k_cpu.pc == 0x876E:
                break
            k_cpu.step()
        else:
            raise RuntimeError("26:$873A keeper compare exceeded bound")

        cpp_strength = b173[407]
        cpp_score = b173[409]
        cpp_res = b173[410]
        if (cpp_strength, cpp_score, cpp_res) != (km[0x71], k_cpu.a, k_cpu.y):
            raise RuntimeError(
                f"26:$873A keeper compare mismatch k={k_idx}: cpp={(cpp_strength, cpp_score, cpp_res)} "
                f"vs 6502={(km[0x71], k_cpu.a, k_cpu.y)}"
            )
        keeper_checked += 1

    if routes_seen != {102, 103}:
        raise RuntimeError(f"Incomplete action4 continuation routes: {routes_seen}")

    return (
        f"31:$E54C + 26:$86F6/$8F72/$873A->$8EE9 area action4 continuation & keeper "
        f"({cases} filter/route chains, {keeper_checked} keeper stamina/compare chains)",
        cases + keeper_checked,
    )


def verify_action6_action4_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "keeper-save-session-tests",
        "clearance-race-tests",
        "clearance-handoff-tests",
        "capture-clearance-tests",
        "loose-arrival-tests",
        "defender-selection-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ area action6, clearance-race & action4 regression suites passed", len(binaries)


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_arg: Optional[pathlib.Path] = None,
    pack_arg: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    def skipped_report(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "elapsed_sec": 0.0,
            "checks": [],
            "summary": reason,
        }

    if offline:
        return skipped_report("SKIPPED: --offline requested; area action6 race & action4 continuation parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Required private analysis input missing ({rom_path} / {pack_path}); skipping cleanly."
        )

    try:
        deps = verify_rom_deps(rom_path, pack_path, resolved_build)
    except (ImportError, FileNotFoundError) as exc:
        return skipped_report(f"SKIPPED: Required ROM/build/py65 dependency missing ({exc}); skipping cleanly.")

    t0 = time.perf_counter()
    prg = deps["prg"]
    checks: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_suite61_") as tmp:
        work = pathlib.Path(tmp)

        print("[1/4] Verifying 6502 area action6 destination mirror, race & winner control (31:$E688->$E6CF, 30:$DE96)...")
        s1, c1 = verify_action6_destination_race_and_winner_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s1}")
        checks.append({"id": "action6_dest_race_winner", "summary": s1, "cases": c1})

        print("[2/4] Verifying 6502 area action6 timeout recovery without jitter (26:$8BE5)...")
        s2, c2 = verify_action6_timeout_recovery_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s2}")
        checks.append({"id": "action6_timeout_recovery", "summary": s2, "cases": c2})

        print("[3/4] Verifying 6502 area action4 continuation, 5-defender filter & keeper handoff (31:$E54C, 26:$86F6/$873A)...")
        s3, c3 = verify_action4_continuation_and_keeper_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s3}")
        checks.append({"id": "action4_continuation_keeper", "summary": s3, "cases": c3})

        print("[4/4] Verifying 6 C++ area action6, clearance-race & action4 regression suites...")
        s4, c4 = verify_action6_action4_cpp_matrix(resolved_build)
        print(f"  PASS: {s4}")
        checks.append({"id": "cpp_regression_matrix", "summary": s4, "cases": c4})

    elapsed = round(time.perf_counter() - t0, 2)
    summary = f"PASS: 6502 area action6 race/recovery & action4 continuation parity verified in {elapsed:.2f}s"
    print(summary)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "passed",
        "ok": True,
        "skipped": False,
        "elapsed_sec": elapsed,
        "checks": checks,
        "summary": summary,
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
        rom_arg=args.rom,
        pack_arg=args.pack,
        offline=args.offline,
    )
    if args.json:
        print(json.dumps(report, indent=2))
    elif report.get("skipped"):
        print(report["summary"])
    return 0 if report.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
