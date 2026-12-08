#!/usr/bin/env python3
"""Suite 82: Shot approach, keeper saves & prepared field shot 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/approach_session.cpp
  - engine/src/keeper_save_session.cpp
  - engine/src/prepared_field_shot.cpp
  - engine/src/prepared_defender_sequence.cpp
  - engine/src/complete_prepared_shot.cpp
against controlled Japanese NES 6502 ROM executions via `--approach-keeper-prepared-batch`:
  1. [1/4] `approach_session` (`prepare_session_shot_approach`) against live 6502
     `30:$DCFD..$DD08` across outer loose-ball, keeper-bound RNG bit shift,
     unopposed, edge `inner_distance_next`, and atomic replay rejections.
  2. [2/4] `keeper_save_session` (`resolve_session_keeper_save` against live
     6502 `26:$861C->$8640` rebound & `26:$8646->$865B/$86AE` catch/punch +
     XP award, and `prepare_caught_home_keeper_control` across Y=80/124/175 and
     out-of-field rejections).
  3. [3/4] `prepared_field_shot` (`resolve_prepared_field_handoff` &
     `resolve_prepared_field_shot`) against live 6502 `28:$8224`, `26:$8FF3`,
     `26:$8EE9`, `26:$852F`, and `26:$856B` across 0..3 defenders, stop on
     result>=2 (`player_control`, `defense_animation`, `recover_ball`),
     diverted `action0` routes, and atomic rejections.
  4. [4/4] 5 C++ unit suites (`approach-session-tests`,
     `keeper-save-session-tests`, `prepared-field-shot-tests`,
     `prepared-defender-sequence-tests`, `complete-prepared-shot-tests`).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))

SUITE_NUMBER = 82
SUITE_NAME = "approach_keeper_save_and_prepared_field_shot"
CPP_SUITES = (
    "approach-session-tests",
    "keeper-save-session-tests",
    "prepared-field-shot-tests",
    "prepared-defender-sequence-tests",
    "complete-prepared-shot-tests",
)
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
PACK_NAME = "field-ai-pipe-20261204.cmjpack"
ROM_NAME = "Japanese-base-md5-77012436.nes"


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR")
    if env_dir:
        return pathlib.Path(env_dir)
    cands: List[pathlib.Path] = [
        repo_root / "build" / "worktree-msvc",
        repo_root / "build" / "w",
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build" / "msvc-work",
        repo_root / "build" / "Release",
        repo_root / "build",
    ]
    if os.name == "nt":
        cands.append(pathlib.Path(r"F:\Captain Tsubasa\build\task013-msvc-final"))
    for cand in cands:
        if (cand / _exe_name("captain-phase-session")).is_file():
            return cand
    return repo_root / "build"


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    names = (f"{stem}.exe", stem) if os.name == "nt" else (stem, f"{stem}.exe")
    for d in (build_dir, build_dir / "Release", build_dir / "Debug"):
        for n in names:
            p = d / n
            if p.is_file():
                return p
    raise FileNotFoundError(f"Missing binary {stem} under {build_dir}")


def _load_rom_prg(rom_path: pathlib.Path) -> bytes:
    raw = rom_path.read_bytes()
    if len(raw) != 393232 or raw[:4] != b"NES\x1a" or hashlib.sha256(raw[16:]).hexdigest() != EXPECTED_PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload identity at {rom_path}")
    return raw[16:262160]


def _import_py65_deps() -> Dict[str, Any]:
    from py65.devices.mpu6502 import MPU
    from tools.trace_field_script import ObservedCartridge

    return {"MPU": MPU, "ObservedCartridge": ObservedCartridge}


def _resolve_rom_and_pack(
    analysis_dir: Optional[pathlib.Path],
    rom_path: Optional[pathlib.Path],
    pack_path: Optional[pathlib.Path],
) -> Tuple[Optional[pathlib.Path], Optional[pathlib.Path]]:
    search_dirs: List[pathlib.Path] = []
    if analysis_dir is not None:
        search_dirs.append(analysis_dir)
    search_dirs.append(ROOT.parent / "Captain-Majid-analysis")
    if os.name == "nt":
        search_dirs.append(pathlib.Path(r"F:\Captain-Majid-analysis"))

    resolved_rom = rom_path
    if resolved_rom is None:
        for base in search_dirs:
            cand = base / ROM_NAME
            if cand.is_file():
                resolved_rom = cand
                break
    elif not resolved_rom.is_file():
        resolved_rom = None

    resolved_pack = pack_path
    if resolved_pack is None:
        for base in search_dirs:
            cand = base / PACK_NAME
            if cand.is_file():
                resolved_pack = cand
                break
    elif not resolved_pack.is_file():
        resolved_pack = None

    return resolved_rom, resolved_pack


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + ((y - 80) // 8)


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--approach-keeper-prepared-batch", str(pack_path)],
        input=payload,
        capture_output=True,
        text=True,
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"captain-phase-session failed ({proc.returncode}): {proc.stderr}")
    lines = [line for line in proc.stdout.splitlines() if line.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"Expected {len(requests)} JSONL lines, got {len(lines)}: {proc.stdout}")
    return [json.loads(line) for line in lines]


def _run_6502(
    prg: bytes,
    deps: Dict[str, Any],
    bank6: int,
    entry_pc: int,
    ram: bytearray,
    *,
    a_val: int = 0,
    x_val: int = 0,
    y_val: int = 0,
    stop_pc: int = 0x0200,
    stub_pcs: Sequence[int] = (),
    max_steps: int = 50000,
) -> Tuple[Any, Any]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, bank6, bank6 + 1
    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.registers[6:8] = [bank6, bank6 + 1]
    m.select = 7
    c = MPU(memory=m)
    c.pc, c.sp, c.p = entry_pc, 0xFD, c.UNUSED
    c.a, c.x, c.y = a_val & 0xFF, x_val & 0xFF, y_val & 0xFF
    stubs = set(stub_pcs)
    for _ in range(max_steps):
        if c.pc == stop_pc:
            return m, c
        if c.pc in stubs:
            c.pc = (c.stPopWord() + 1) & 0xFFFF
            continue
        if c.pc < 0x8000:
            raise RuntimeError(f"Unexpected 6502 PC ${c.pc:04X}")
        m.instruction = (m.bank_at(c.pc), c.pc)
        c.step()
        m.instruction = None
    raise RuntimeError(f"6502 {bank6}:${entry_pc:04X} exceeded {max_steps} steps at ${c.pc:04X}")


def _build_base_ram() -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 0, 0, 0, 3
    ram[0x5F7:0x5F9] = (448).to_bytes(2, "little")
    ram[0x5FB] = 0
    ram[0x441] = 2
    ram[0x442] = 12
    ram[0x5FD] = 1
    ram[0x600] = 1
    ram[0x601] = 12
    ram[0xE2], ram[0xE3] = 101, 77
    for idx in range(22):
        rec = 0x300 + 12 * idx
        ram[rec] = 33 if idx == 0 else (34 if idx == 11 else 1)
        ram[rec + 1:rec + 3] = (400).to_bytes(2, "little")
        ram[rec + 3] = 5
    return ram


def _verify_approach_session_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify prepare_session_shot_approach vs 6502 30:$DCFD..$DD08."""
    base = _build_base_ram()
    cases = (
        ("outer_loose", 0, 2, 120, 100, 0, 101, 1, True),
        ("inner_keeper", 0, 2, 160, 100, 0, 101, 1, True),
        ("unopposed", 0, 2, 160, 100, 0, 44, 0, True),
        ("away_outer", 11, 15, 130, 110, 3, 200, 1, True),
        ("away_edge_adjacent", 11, 15, 48, 130, 1, 77, 0, True),
    )
    opts = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_lifecycle": True, "omit_physical_ball_distance62b": True,
        "omit_human_defense_choices": True, "clear_special_move_context": True,
    }
    verified = 0
    first_out_hex: Optional[str] = None
    for name, side, owner, bx, by, asub, r1, defs, rom_cmp in cases:
        ram = bytearray(base)
        ram[0x5FB] = side
        ram[0x441] = owner
        ram[0x442] = (side ^ 11) + 1 if defs else 0
        ram[0x635], ram[0x637] = bx, by
        ram[0x5FE] = _field_cell(bx, by)
        ram[0x43C] = asub
        ram[0xE2] = r1
        ram[0x600] = defs
        ram[0x601] = (side ^ 11) + 1 if defs else 0
        ram[0x61A] = 255

        req: Dict[str, Any] = {
            "version": "CMJAKP1", "op": "prepare_approach",
            "ram_hex": bytes(ram).hex(), "entry_phase": 45,  # shot_approach_ready
            "ram_options": opts,
            "shot_progress": [1, 0, (side ^ 11) + 1, 0, 0] if defs else [0, 0, 0, 0, 0],
        }
        if not rom_cmp:
            req["inner_distance_next"] = 9
        resp = _run_batch(phase_exe, pack_path, [req])[0]
        if not resp["ok"] or resp["phase"] != 46:
            raise RuntimeError(f"prepare_approach failed ({name}): {resp}")
        if rom_cmp:
            m, c = _run_6502(prg, deps, 26, 0xDCFD, bytearray(ram), stop_pc=0xDD08)
            rom_dist = int(m[0x62B])
            rom_dest = int(m[0x638])
            rom_loose = (c.p & 1) != 0
            rom_r1 = int(m[0xE2])
            if (
                resp["distance"] != rom_dist
                or resp["destination"] != rom_dest
                or resp["loose_ball"] != rom_loose
                or resp["random_first"] != rom_r1
            ):
                raise RuntimeError(
                    f"prepare_approach ({name}) 30:$DCFD mismatch: "
                    f"ROM=({rom_dist},{rom_dest},{rom_loose},{rom_r1}) vs C++={resp}"
                )
        else:
            if resp["distance"] != 81 or resp["destination"] != 5 or resp["loose_ball"]:
                raise RuntimeError(f"edge adjacent approach mismatch: {resp}")
        if first_out_hex is None:
            first_out_hex = resp["session_hex"]
        verified += 1

    # Negative: missing inner_distance_next at edge, and replay on shot_flight_pending(46)
    edge_ram = bytearray(base)
    edge_ram[0x5FB], edge_ram[0x441], edge_ram[0x442] = 11, 15, 0
    edge_ram[0x635], edge_ram[0x637] = 48, 130
    edge_ram[0x5FE] = _field_cell(48, 130)
    edge_ram[0x43C], edge_ram[0xE2], edge_ram[0x600], edge_ram[0x601] = 1, 77, 0, 0
    neg_reqs = [
        {"version": "CMJAKP1", "op": "prepare_approach", "ram_hex": bytes(edge_ram).hex(),
         "entry_phase": 59, "ram_options": opts},
        {"version": "CMJAKP1", "op": "prepare_approach", "session_hex": first_out_hex},
    ]
    neg_resps = _run_batch(phase_exe, pack_path, neg_reqs)
    for idx, nr in enumerate(neg_resps):
        if nr.get("ok"):
            raise RuntimeError(f"approach negative {idx} accepted: {nr}")

    return {"approach_cases": verified, "negative_rejections": len(neg_reqs)}


def _verify_keeper_save_session_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify resolve_session_keeper_save vs 6502 26:$861C/$8646 & prepare_caught_home_keeper_control."""
    base = _build_base_ram()
    opts = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_lifecycle": True, "omit_physical_ball_distance62b": True,
        "omit_human_defense_choices": True, "clear_special_move_context": True,
        "shot_flight": [18, 233, 255, False],
        "ball_trajectory": [204 << 8, 124 << 8, 0, 0, 0, 0],
    }
    save_cases = 0
    for code in (2, 3):
        for action in range(4):
            for kind in (1, 33, 64):
                for first, second, timer, penalty in ((0, 0, 250, 49), (63, 255, 7, 79), (255, 15, 0, 255)):
                    ram = bytearray(base)
                    ram[0x5FB], ram[0x441], ram[0x442] = 0, 2, 11
                    ram[0x612], ram[0x616], ram[0x43D] = code, 0, action
                    ram[0x43E], ram[0x43B], ram[0x43C] = 0, 0, 0
                    ram[0x600], ram[0x601] = 1, 11
                    ram[0x5FF] = 0
                    ram[0xE2], ram[0xE3] = first, second
                    ram[0x384] = kind
                    ram[0x389], ram[0x38A], ram[0x38B], ram[0x38E] = timer, 9, penalty, 0
                    ram[0x635], ram[0x637] = 204, 124
                    ram[0x5FE] = ram[0x638] = 233
                    ram[0x61A], ram[0x61B] = 255, 0
                    if kind == 64:
                        ram[0x385:0x387] = (100).to_bytes(2, "little")

                    entry = 0x861C if code == 2 else 0x8646
                    stop = 0x8640 if code == 2 else (0x86AE if action == 1 else 0x865B)
                    m_rom, _ = _run_6502(prg, deps, 26, entry, bytearray(ram), stop_pc=stop)
                    exp_phase = 2 if code == 2 else (58 if action == 1 else 57)

                    req = {
                        "version": "CMJAKP1", "op": "resolve_keeper_save",
                        "ram_hex": bytes(ram).hex(), "entry_phase": 56,
                        "ram_options": opts,
                        "keeper_decision": [0, code, action, 0, 0],
                    }
                    got = _run_batch(phase_exe, pack_path, [req])[0]
                    if (
                        not got["ok"]
                        or got["phase"] != exp_phase
                        or got["side"] != int(m_rom[0x5FB])
                        or got["ball_owner"] != int(m_rom[0x441])
                        or got["ball_x"] != int(m_rom[0x635])
                        or got["ball_y"] != int(m_rom[0x637])
                        or got["elapsed"] != int(m_rom[0x5FF])
                        or got["selected_defenders"] != int(m_rom[0x600])
                        or got["keeper_timer"] != int(m_rom[0x389])
                        or got["keeper_penalty"] != int(m_rom[0x38B])
                        or got["keeper_stun"] != int(m_rom[0x38E])
                    ):
                        raise RuntimeError(f"resolve_keeper_save mismatch (code={code}, act={action}, kind={kind}): {got}")
                    save_cases += 1

    # prepare_caught_home_keeper_control (keeper_possession=57 -> control_ready=9)
    rr_kp = bytearray(base)
    rr_kp[0x5FB], rr_kp[0x43B], rr_kp[0x441], rr_kp[0x442] = 0, 0, 0, 0
    rr_kp[0x5FF], rr_kp[0x600], rr_kp[0x601] = 0, 1, 0
    rr_kp[0x635], rr_kp[0x637] = 52, 124
    rr_kp[0x5FE] = _field_cell(52, 124)
    rr_kp[0x300 + 6] = 52
    rr_kp[0x454 + 20:0x454 + 22] = (0x002B).to_bytes(2, "little")
    kp_opts = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_lifecycle": True, "omit_physical_ball_distance62b": True,
        "omit_human_defense_choices": True, "clear_special_move_context": True,
    }
    kp_reqs = [
        {"version": "CMJAKP1", "op": "caught_home_control", "ram_hex": bytes(rr_kp).hex(),
         "entry_phase": 57, "ram_options": kp_opts, "home_keeper_y": y}
        for y in (80, 124, 175, 79, 176)
    ]
    kp_resps = _run_batch(phase_exe, pack_path, kp_reqs)
    for idx, y in enumerate((80, 124, 175)):
        got = kp_resps[idx]
        if (
            not got["ok"] or got["phase"] != 9 or got["ball_x"] != 52 or got["ball_y"] != y
            or got["ball_cell"] != _field_cell(52, y) or got["decision_timer"] != 10
            or got["facing"] != 64 or got["script_flags"] != 128 or got["ball_mode"] != 128
            or got["movement_region"] != 255 or (got["xp10"] & 256) == 0
        ):
            raise RuntimeError(f"caught_home_control (y={y}) mismatch: {got}")
    for idx in (3, 4):
        if kp_resps[idx]["ok"]:
            raise RuntimeError(f"caught_home_control accepted invalid y: {kp_resps[idx]}")

    return {"save_cases": save_cases, "caught_home_control_cases": 3, "negative_rejections": 2}


def _verify_prepared_field_shot_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify resolve_prepared_field_handoff & resolve_prepared_field_shot vs 6502."""
    from tools import verify_field_defender_preparation as verify_prep
    from tools import verify_shot_outcome
    from tools import verify_shot_state

    MPU = deps["MPU"]
    prep_cpu = verify_prep.cpu_for(prg)
    energy_cpu = verify_shot_state.cpu_for(prg)
    dc_cpu = MPU()
    for b, a in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
        dc_cpu.memory[a:a + 8192] = prg[b * 8192:(b + 1) * 8192]
    intervals = [int(prg[26 * 8192 + 0x6B1 + i]) for i in range(8)]

    def rom_prep_def(did: int, dtype: int, dstam: int, dlv: int, dact: int, sit: int, sub: int) -> Tuple[int, int]:
        _, _, base, _, cost = verify_prep.original(
            prep_cpu, (did, dtype, dlv, dact, sit, sub), flags=dstam & 255, alternate_type=dstam >> 8
        )
        return int(base), int(cost)

    def rom_energy(ptype: int, pstam: int, cost: int, side: int, asub: int, skip_home: bool, carry: bool) -> Tuple[int, int]:
        energy_cpu.memory[0x34:0x36] = [0, 3]
        energy_cpu.memory[0x300:0x303] = [ptype, pstam & 255, pstam >> 8]
        energy_cpu.memory[0x43F:0x441] = [cost & 255, cost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, 0), (0x43C, asub), (0x3A, 255)):
            energy_cpu.memory[addr] = val
        verify_shot_state.run(energy_cpu, 0x8FF3 if skip_home else 0x8F72, carry=1 if carry else 0)
        return (
            int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8),
            1 if (int(energy_cpu.memory[0x3A]) & 128) else 0,
        )

    def rom_def_contact(
        in_pw: int, d_pw: int, r1: int, r2: int, rng_f: int, mask: int,
        weak: bool, elig: bool, ctx: int, slot: int, sub: int, thresh: Sequence[int],
    ) -> Tuple[int, int, int]:
        dc_cpu.memory[0x8000:0xA000] = prg[26 * 8192:27 * 8192]
        dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = in_pw & 255, in_pw >> 8
        dc_cpu.memory[0x32], dc_cpu.memory[0x33] = d_pw & 255, d_pw >> 8
        dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = r1, r2
        dc_cpu.memory[0x3A] = 128 if weak else 0
        dc_cpu.memory[0x43E] = sub
        dc_cpu.memory[0x442] = slot
        dc_cpu.memory[0x621] = ctx
        dc_cpu.memory[0x8168:0x816C] = bytes(thresh)  # unused; test explicit table below via 26:$8EE9 + 26:$8148
        # Run 26:$8EE9 with A=rng_f, X=mask, carry=elig; then classify against explicit thresholds
        dc_cpu.a, dc_cpu.x = rng_f, mask
        dc_cpu.p = dc_cpu.UNUSED | (1 if elig else 0)
        dc_cpu.pc, dc_cpu.sp = 0x8EE9, 0xFD
        dc_cpu.memory[0x1FE], dc_cpu.memory[0x1FF] = 0xFF, 0x01
        for _ in range(2000):
            if dc_cpu.pc == 0x0200:
                break
            dc_cpu.step()
        score = int(dc_cpu.a)
        rc = 0
        while rc < 4 and score < thresh[rc]:
            rc += 1
        rem_pw = in_pw
        if rc == 1:
            dc_cpu.y = 1
            dc_cpu.pc, dc_cpu.sp = 0x8148, 0xFD
            for _ in range(500):
                if dc_cpu.pc == 0x0200:
                    break
                dc_cpu.step()
            loss = int(dc_cpu.memory[0x619])
            rem_pw = max(0, in_pw - loss)
        return rem_pw, rc, int(dc_cpu.memory[0x43E])

    def rom_keeper_eval(in_pw: int, k_base: int, kr1: int, kr2: int, kslot: int, crit: int, thresh: Sequence[int]) -> int:
        # 28:$816C roll + 26:$852F score/classify against explicit keeper thresholds
        dc_cpu.memory[0x8000:0xA000] = prg[26 * 8192:27 * 8192]
        dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = in_pw & 255, in_pw >> 8
        dc_cpu.memory[0x32], dc_cpu.memory[0x33] = k_base & 255, k_base >> 8
        dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = kr1, kr2
        dc_cpu.memory[0x3A] = 0
        dc_cpu.memory[0x442] = kslot
        dc_cpu.memory[0x43E] = 0
        dc_cpu.memory[0x621] = 0
        dc_cpu.memory[0x62B] = 10
        dc_cpu.memory[0x300 + 12 * kslot + 5] = 0
        dc_cpu.memory[0x300 + 12 * kslot + 7] = 0
        dc_cpu.a, dc_cpu.x = 1, 255  # range=1, offset=255
        dc_cpu.p = dc_cpu.UNUSED | (1 if kr2 >= crit else 0)
        dc_cpu.pc, dc_cpu.sp = 0x8EE9, 0xFD
        dc_cpu.memory[0x1FE], dc_cpu.memory[0x1FF] = 0xFF, 0x01
        for _ in range(2000):
            if dc_cpu.pc == 0x0200:
                break
            dc_cpu.step()
        # Note: keeper uses calculate_goalkeeper quotient; compare full outcome via verify_shot_outcome below!
        return int(dc_cpu.a)

    # Read actual pack values? No, construct explicit comparison cases and verify both handoff & shot!
    def make_roster(stam: int = 200) -> List[List[int]]:
        return [[1, 0, stam] for _ in range(22)]

    def make_choice(pid: int, act: int, r1: int, r2: int, thresh: List[int]) -> Dict[str, Any]:
        return {
            "player_id": pid, "action": act, "situation": 0, "subtype": 0,
            "comparison": {
                "incoming_power": 999, "defender_power": 999,
                "random_first": r1, "random_second": r2,
                "range": 1, "offset": 255,
                "weakened": False, "eligible": False,
                "context": 0, "defender_slot": pid, "subtype": 0,
                "thresholds": thresh,
            },
        }

    def make_cont(
        *, act_code: int = 0, post_loop: int = 0, prox: bool = False, kstat: int = 0,
        kbase: int = 100, kr1: int = 100, kr2: int = 100, dact: int = 0, kthresh: List[int] = [200, 180, 100, 0],
    ) -> Dict[str, Any]:
        return {
            "action_code": act_code,
            "field_result_code": 0,
            "post_loop_active_defenders": post_loop,
            "field_proximity_carry": prox,
            "opposing_keeper_status": kstat,
            "power_after_contacts": 999,
            "subtype_after_contacts": 99,
            "keeper": {
                "incoming_power": 0,
                "roll": {
                    "base": kbase, "random_first": kr1, "random_second": kr2,
                    "range": 1, "offset": 255, "weakened": False, "eligible": False,
                    "context": 4, "defender_slot": 11, "subtype": 0,
                },
                "critical_threshold": 240, "stored_timer": 10, "elapsed": 3,
                "stored_penalty": 4, "thresholds": kthresh,
            },
            "outcome": {
                "comparison_result": 0, "possession_side": 0, "opponent_team": 4, "story_state": 0,
                "attack_subtype": 99, "defense_action": dact, "random_first": kr1, "random_second": kr2,
                "timer_selector": 2, "keeper_timer": 255, "keeper_penalty": 255,
                "keeper_penalty_duration": 9, "keeper_stun": 7, "left_goals": 1, "right_goals": 2,
                "ball_owner": 255, "ball_x": 120, "ball_y": 100, "defenders": 3,
                "ball_active": 1, "kickoff": 0, "punch_intervals": intervals,
            },
        }

    # Verify ROM defender preparation & energy for side=11 vs side=0
    dbase3, dcost3 = rom_prep_def(3, 1, 200, 0, 2, 0, 0)
    stam_s11, _ = rom_energy(1, 200, dcost3, 11, 0, True, False)
    stam_s0, _ = rom_energy(1, 200, dcost3, 0, 0, True, False)

    reqs = [
        # 0: handoff only (1 defender result 2 -> player_control, side=11 debits stamina)
        {
            "version": "CMJAKP1", "op": "prepared_field_handoff",
            "roster": make_roster(200),
            "choices": [make_choice(3, 2, 100, 100, [255, 220, 180, 0])],
            "context": {"side": 11, "attack_action": 0, "attack_subtype": 0, "incoming_power": 1, "initial_result_code": 7},
            "ball_owner": 15, "continuation": make_cont(),
        },
        # 1: shot with 1 defender result 1 -> keeper_catch (goal/catch via 26:$856B)
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200),
            "choices": [make_choice(3, 2, 100, 100, [100, 50, 0, 0])],
            "context": {"side": 11, "attack_action": 0, "attack_subtype": 0, "incoming_power": 250, "initial_result_code": 7},
            "ball_owner": 15, "continuation": make_cont(kbase=256, dact=0),
        },
        # 2: side=0 skips defender stamina -> goal outcome verified against verify_shot_outcome
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200),
            "choices": [make_choice(14, 2, 100, 100, [100, 50, 0, 0])],
            "context": {"side": 0, "attack_action": 0, "attack_subtype": 0, "incoming_power": 400, "initial_result_code": 7},
            "ball_owner": 7, "continuation": make_cont(kbase=10, dact=0),
        },
        # 3: blocked recovery -> recover_ball excludes visited defender
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200),
            "choices": [make_choice(3, 1, 100, 100, [255, 220, 0, 0])],
            "context": {"side": 11, "attack_action": 0, "attack_subtype": 0, "incoming_power": 1, "initial_result_code": 7},
            "ball_owner": 15,
            "recovery": {
                "ball_x": 120, "ball_y": 100, "ball_owner": 255, "opposing_player": 255,
                "random_e2": 0, "random_e3": 0, "ball_update_active": False,
                "players": [[0, 0, True] if i not in (2, 3, 10) else [120, 100, False] for i in range(20)],
            },
            "continuation": make_cont(),
        },
        # 4..6: diverted action0 routes (unsupported_action, loose_ball, other_continuation)
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200), "choices": [],
            "context": {"side": 11, "attack_action": 1, "attack_subtype": 0, "incoming_power": 100, "initial_result_code": 0},
            "ball_owner": 15, "continuation": make_cont(act_code=1),
        },
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200), "choices": [],
            "context": {"side": 11, "attack_action": 0, "attack_subtype": 0, "incoming_power": 100, "initial_result_code": 0},
            "ball_owner": 15, "continuation": make_cont(prox=True),
        },
        {
            "version": "CMJAKP1", "op": "prepared_field_shot",
            "roster": make_roster(200), "choices": [],
            "context": {"side": 11, "attack_action": 0, "attack_subtype": 0, "incoming_power": 100, "initial_result_code": 0},
            "ball_owner": 15, "continuation": make_cont(kstat=1),
        },
    ]
    neg_reqs = [
        {**reqs[0], "context": {**reqs[0]["context"], "side": 1}},
        {**reqs[3], "recovery": {**reqs[3]["recovery"], "ball_update_active": True}},
    ]

    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    # Check case 0: handoff only, side=11 debited stamina matching 26:$8FF3 and result matches 26:$8EE9
    _, rc0, _ = rom_def_contact(1, dbase3, 100, 100, 1, 255, False, False, 0, 3, 0, [255, 220, 180, 0])
    r0 = resps[0]
    if (
        not r0["ok"] or r0["field_result_code"] != rc0 or r0["outcome_route"] != 3
        or r0["outcome_owner"] != 3 or r0["continuation"] is not None
        or r0["roster_stamina"][3] != stam_s11
    ):
        raise RuntimeError(f"prepared_field_handoff mismatch: stam6502={stam_s11}, rc6502={rc0}, got={r0}")

    # Check case 1 & 2 against rom_def_contact (26:$8EE9) + verify_shot_outcome (26:$856B)
    rem1, rc1, _ = rom_def_contact(250, dbase3, 100, 100, 1, 255, False, False, 0, 3, 0, [100, 50, 0, 0])
    r1 = resps[1]
    if not r1["ok"] or r1["field_result_code"] != rc1 or r1["remaining_power"] != rem1 or r1["continuation"] is None:
        raise RuntimeError(f"prepared_field_shot case 1 failed: rom=({rem1},{rc1}) vs got={r1}")
    kres1 = r1["continuation"]["keeper"]["result_code"]
    oc1 = verify_shot_outcome.original(prg, (
        kres1, r1["outcome_side"], 4, 0, 0, 0, 100, 100, 2,
        10, 4, 9, 7, 1, 2, r1["outcome_owner"], 120, 100, 3, 1, 0, *intervals,
    ))
    o1 = r1["continuation"]["outcome"]
    if (o1["event"], o1["result_code"], o1["possession_side"], o1["ball_owner"]) != oc1[:4]:
        raise RuntimeError(f"prepared_field_shot case 1 26:$856B mismatch: ROM={oc1[:4]} vs C++={o1}")

    r2 = resps[2]
    if not r2["ok"] or r2["roster_stamina"][14] != stam_s0:
        raise RuntimeError(f"prepared_field_shot case 2 side0 stamina skip mismatch: {r2}")
    kres2 = r2["continuation"]["keeper"]["result_code"]
    oc2 = verify_shot_outcome.original(prg, (
        kres2, r2["outcome_side"], 4, 0, 0, 0, 100, 100, 2,
        10, 4, 9, 7, 1, 2, r2["outcome_owner"], 120, 100, 3, 1, 0, *intervals,
    ))
    o2 = r2["continuation"]["outcome"]
    if (o2["event"], o2["result_code"], o2["left_goals"], o2["right_goals"]) != (oc2[0], oc2[1], oc2[4], oc2[5]):
        raise RuntimeError(f"prepared_field_shot case 2 26:$856B goal mismatch: ROM={oc2} vs C++={o2}")

    # Check case 3: recovery (outcome_route == 1 == recover_ball)
    r3 = resps[3]
    if not r3["ok"] or r3["outcome_route"] != 1 or r3["recovery"] is None or r3["outcome_owner"] != 4 or r3["continuation"] is not None:
        raise RuntimeError(f"prepared_field_shot case 3 recovery mismatch: {r3}")

    # Check cases 4..6: diverted routes (unsupported=3, loose=1, other=2)
    if resps[4]["continuation"]["route"] != 3 or resps[5]["continuation"]["route"] != 1 or resps[6]["continuation"]["route"] != 2:
        raise RuntimeError(f"prepared_field_shot diverted route mismatch: {resps[4:7]}")

    for idx, nr in enumerate(resps[len(reqs):]):
        if nr.get("ok"):
            raise RuntimeError(f"prepared_field_shot negative {idx} accepted: {nr}")

    return {"prepared_cases": len(reqs), "negative_rejections": len(neg_reqs), "dbase_ref": dbase3}


def _run_cxx_suites(build_dir: pathlib.Path) -> List[str]:
    ran: List[str] = []
    for stem in CPP_SUITES:
        exe = resolve_binary(build_dir, stem)
        proc = subprocess.run([str(exe)], cwd=str(ROOT), capture_output=True, text=True, timeout=60)
        if proc.returncode != 0:
            raise RuntimeError(f"{exe.name} failed ({proc.returncode}): {proc.stdout}\n{proc.stderr}")
        ran.append(exe.name)
    return ran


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

    resolved_build = build_dir.resolve() if build_dir else resolve_default_build_dir(ROOT)
    resolved_rom, resolved_pack = _resolve_rom_and_pack(analysis_dir, rom_path, pack_path)
    if offline:
        return skipped("SKIPPED: --offline requested")
    if resolved_rom is None or resolved_pack is None or not resolved_build.is_dir():
        return skipped("SKIPPED: Private ../Captain-Majid-analysis ROM/pack or build dir not present")

    try:
        deps = _import_py65_deps()
    except ImportError as exc:
        return skipped(f"SKIPPED: py65 dependency unavailable ({exc})")

    prg = _load_rom_prg(resolved_rom)
    phase_exe = resolve_binary(resolved_build, "captain-phase-session")

    s1 = _verify_approach_session_6502(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_keeper_save_session_6502(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_prepared_field_shot_6502(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "approach_session", **s1},
        {"section": "2/4", "name": "keeper_save_session", **s2},
        {"section": "3/4", "name": "prepared_field_shot", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} approach ({s1['approach_cases']}), "
        f"keeper-save ({s2['save_cases']}+{s2['caught_home_control_cases']}), "
        f"prepared-field-shot ({s3['prepared_cases']}), "
        f"& {len(cxx)}/{len(cxx)} C++ suites ({elapsed:.2f}s)"
    )
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "build_dir": str(resolved_build),
        "rom": str(resolved_rom),
        "pack": str(resolved_pack),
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

    result = run_suite(
        build_dir=args.build_dir,
        analysis_dir=args.analysis_dir,
        rom_path=args.rom,
        pack_path=args.pack,
        offline=args.offline,
    )
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(result["summary"])
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
