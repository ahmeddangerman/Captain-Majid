#!/usr/bin/env python3
"""Suite 76: Stateful boundary restart session, corner/throw/foul flows & flight 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/boundary_restart_session.cpp
  - engine/src/boundary_restart_content.cpp
against controlled Japanese NES 6502 ROM executions:
  1. [1/4] begin_boundary_restart (`26:$8CA4/$8CEA`, `30:$CF4F`): out-of-play
     throw-in / goal-kick / corner classification, caller_mode side flip,
     and keeper stun/penalty clearing while preserving physical +5/+6/+8/+9.
  2. [2/4] Throw-in & corner chains (`26:$9201`, `28:$852E/$8571`, `30:$D852/$DFBD`):
     throw-in taker/snap/target-cursor movement & candidate scan, corner taker/
     route-4 menu/pass & shot setup, plus restart clock elapsed/extra-time deltas.
  3. [3/4] Goal-foul route-5 (`26:$94EC/$9529`), regional foul wall, and
     boundary restart flight (`31:$E73E->$E746` + quarter-wave velocity & cell arrival),
     plus atomic rejection on invalid/in-bounds requests.
  4. [4/4] C++ unit suites (`boundary-restart-session-tests`,
     `boundary-restart-content-tests`, `goal-foul-session-tests`,
     `foul-wall-session-tests`).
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
from typing import Any, Callable, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

SUITE_NUMBER = 76
SUITE_NAME = "boundary_restart_session_and_flight"
CPP_SUITES = (
    "boundary-restart-session-tests",
    "boundary-restart-content-tests",
    "goal-foul-session-tests",
    "foul-wall-session-tests",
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


def _run_6502(
    prg: bytes,
    deps: Dict[str, Any],
    ram: bytes,
    *,
    bank6: int,
    bank7: int,
    entry_pc: int,
    a_val: int = 0,
    x_val: int = 0,
    y_val: int = 0,
    stop_fn: Optional[Callable[[int, int, Any, Any], bool]] = None,
    max_steps: int = 30000,
    stub_pcs: Sequence[int] = (0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06),
) -> Tuple[bytes, int, int, int, int, int]:
    mem = deps["ObservedCartridge"](prg, ram, None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem[0x24], mem[0x25], mem[0x23] = bank6, bank7, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = deps["MPU"](memory=mem)
    cpu.a = a_val & 0xFF
    cpu.x = x_val & 0xFF
    cpu.y = y_val & 0xFF
    cpu.p = cpu.UNUSED
    cpu.sp = 0xFD
    cpu.pc = entry_pc
    stubs = set(stub_pcs)
    for _ in range(max_steps):
        pc = cpu.pc
        bank = mem.bank_at(pc)
        if pc == 0x0200 or (stop_fn is not None and stop_fn(bank, pc, cpu, mem)):
            return bytes(mem.ram[:2048]), cpu.a, cpu.x, cpu.y, pc, bank
        if pc in stubs:
            lo = mem[0x100 + ((cpu.sp + 1) & 0xFF)]
            hi = mem[0x100 + ((cpu.sp + 2) & 0xFF)]
            cpu.sp = (cpu.sp + 2) & 0xFF
            cpu.pc = ((hi << 8) | lo) + 1
            continue
        mem.instruction = (bank, pc)
        cpu.step()
        mem.instruction = None
    raise RuntimeError(f"6502 execution at ${entry_pc:04X} exceeded {max_steps} steps (stuck at {mem.bank_at(cpu.pc)}:${cpu.pc:04X})")


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--boundary-restart-session", str(pack_path)],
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


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + ((y - 80) // 8)


def _cell_xy(cell: int) -> Tuple[int, int]:
    return 52 + 8 * (cell // 12), 84 + 8 * (cell % 12)


def _read_rom_quarter_wave(prg: bytes) -> List[int]:
    off = 31 * 8192 + (0xFB4C - 0xE000)
    return [int.from_bytes(prg[off + 2 * i:off + 2 * i + 2], "little") for i in range(64)]


def _read_rom_pass_distance(prg: bytes) -> List[int]:
    off = 30 * 8192 + (0xDFBD - 0xC000)
    return list(prg[off:off + 20])


def _build_base_ram() -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, 3
    ram[0x28], ram[0x29], ram[0x629] = 1, 1, 199
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (150).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = 0  # side 0
    ram[0x5FD] = 2  # controlled_player
    ram[0x5FF] = 0
    ram[0x600:0x606] = bytes(6)
    ram[0x606:0x610] = bytes((0, 0, 0, 0, 0, 255, 255, 255, 255, 255))
    ram[0x612] = 0
    ram[0x614] = 9
    ram[0x615] = 0
    ram[0x616] = 0
    ram[0x617] = 0
    ram[0x618] = 0
    ram[0x61E:0x620] = bytes((0, 0))
    ram[0x620] = 0
    ram[0x621] = 0
    ram[0x622] = 0
    ram[0x62A] = 1
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x532] = 0
    ram[0x642:0x644] = (100).to_bytes(2, "little")
    ram[0x441] = 2
    ram[0x442] = 0
    ram[0x43B:0x441] = bytes((1, 0, 0, 0, 0, 0))
    ram[0x443:0x450] = bytes((0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0))
    ram[0x44E] = 1  # ball_variant
    ram[0x454:0x456] = (1000).to_bytes(2, "little")
    ram[0xE2] = 3
    ram[0xE3] = 5
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 33 if idx == 0 else 34
            ram[rec + 1:rec + 3] = (500).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = bytes((7, px))  # non-zero timer+5=7, keeper X+6=px
            ram[rec + 7:rec + 9] = bytes((99, 124))  # penalty+7=99, +8=124
            ram[rec + 9:rec + 11] = bytes((42, 6))  # +9=42 preserved, stun+10=6 cleared by CF4F
            continue
        ram[rec] = 1 if idx < 11 else 35
        ram[rec + 1:rec + 3] = (512).to_bytes(2, "little")
        ram[rec + 3] = 5
        # Spread players across distinct field cells cleanly
        col = (idx % 10) + 1
        px = 52 + 8 * col if idx < 11 else 100 + 8 * col
        py = 92 + 8 * ((idx * 3) % 8)
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((_field_cell(px, py), 1))
    ram[0x635], ram[0x637] = 100, 116
    ram[0x5FE] = _field_cell(100, 116)
    return ram


def _verify_begin_and_cf4f(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify begin_boundary_restart (26:$8CA4/$8CEA) & 30:$CF4F keeper clear."""
    base = _build_base_ram()

    # 1. Direct 6502 parity on 30:$CF4F for keeper 0 ($0300) and keeper 1 ($0384): clears +7 and +10 while preserving +5/+6/+8/+9!
    rom_cf, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(base), bank6=26, bank7=27, entry_pc=0xCF4F,
        stop_fn=lambda b, pc, m, c: pc == 0xCF71,
    )
    for idx, ptr in ((0, 0x0300), (1, 0x0384)):
        if (rom_cf[ptr + 5], rom_cf[ptr + 6], rom_cf[ptr + 7], rom_cf[ptr + 8], rom_cf[ptr + 9], rom_cf[ptr + 10]) != (
            base[ptr + 5], base[ptr + 6], 0, base[ptr + 8], base[ptr + 9], 0
        ):
            raise RuntimeError(f"30:$CF4F keeper {idx} mismatch: {list(rom_cf[ptr + 5:ptr + 11])}")

    # 2. Out-of-play dispatch 26:$8CA4/$8CEA across throw_in, goal_kick, corner and caller_mode bit 0 flip
    cases = [
        # (bx, by, init_side, caller_mode, exp_kind, exp_side, exp_jump_pc)
        (100, 60, 0, 0, "throw_in", 0, 0x911C),
        (100, 180, 0, 1, "throw_in", 11, 0x911C),
        (20, 116, 0, 0, "goal_kick", 0, 0x955E),
        (220, 116, 0, 1, "goal_kick", 11, 0x955E),
        (220, 116, 0, 0, "corner", 0, 0x92EE),
        (20, 116, 11, 0, "corner", 11, 0x92EE),
    ]
    reqs: List[Dict[str, Any]] = []
    rom_results: List[Tuple[int, int]] = []
    entry_opts = {
        "omit_area_contact": True,
        "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True,
        "clear_special_move_context": True,
    }
    for bx, by, side, cmode, _, _, exp_pc in cases:
        rb = bytearray(base)
        rb[0x5FB] = side
        rb[0x635], rb[0x637] = bx, by
        rb[0x5FE] = _field_cell(bx, by)
        rom_r, _, _, _, stop_pc, _ = _run_6502(
            prg, deps, bytes(rb), bank6=26, bank7=27, entry_pc=0x8CA4, a_val=cmode,
            stop_fn=lambda b, pc, m, c: b == 26 and pc in (0x911C, 0x92EE, 0x955E),
            stub_pcs=(0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06, 0xC55A),
        )
        if stop_pc != exp_pc:
            raise RuntimeError(f"26:$8CA4 jumped to ${stop_pc:04X}, expected ${exp_pc:04X}")
        rom_results.append((rom_r[0x5FB], stop_pc))
        reqs.append({
            "version": "CMJBRS1",
            "op": "begin",
            "ram_hex": bytes(rb).hex(),
            "entry_phase": 5,  # boundary_restart
            "ram_options": entry_opts,
            "observation": {"caller_mode": cmode},
        })

    outs = _run_batch(phase_exe, pack_path, reqs)
    for (bx, by, _, _, exp_kind, exp_side, _), (rom_side, _), res in zip(cases, rom_results, outs):
        if not res["ok"] or res["boundary"] != exp_kind or res["side"] != exp_side or res["side"] != rom_side:
            raise RuntimeError(f"begin_boundary_restart mismatch for ({bx},{by}): {res}")
        if not res["keeper_y_low_cleared"] or res["keeper0_stun"] != 0 or res["keeper1_stun"] != 0 or res["keeper0_penalty"] != 0 or res["keeper1_penalty"] != 0:
            raise RuntimeError(f"begin_boundary_restart did not clear stun/penalty: {res}")
        exp_script = {"corner": 36, "goal_kick": 39, "throw_in": 41}[exp_kind]
        if len(res["presentation"]) != 1 or res["presentation"][0]["kind"] != "script" or res["presentation"][0]["id"] != exp_script:
            raise RuntimeError(f"begin_boundary_restart script mismatch for {exp_kind}: {res['presentation']}")

    # 3. Atomic rejection on in-bounds ball coordinates
    in_bounds = bytearray(base)
    in_bounds[0x635], in_bounds[0x637] = 100, 116
    in_bounds[0x5FE] = _field_cell(100, 116)
    bad = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1",
        "op": "begin",
        "ram_hex": bytes(in_bounds).hex(),
        "entry_phase": 5,
        "ram_options": entry_opts,
        "observation": {"caller_mode": 0},
    }])[0]
    if bad["ok"] or "error" not in bad:
        raise RuntimeError(f"In-bounds ball was not rejected: {bad}")

    return {"begin_cases": len(cases), "cf4f_keepers": 2, "negative_rejections": 1}


def _verify_throw_in_and_corner_flows(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify throw-in taker/cursor/candidates (26:$9201) & corner shot/pass flows + clocks."""
    base = _build_base_ram()
    dist_tbl = _read_rom_pass_distance(prg)

    # 1. Direct 6502 parity on 26:$9201 move_boundary_throw_target across D-pad dirs on bottom throw-in (ball_y=180)
    move_cases = [
        # (init_cursor, init_raw626, init_depth627, held_btn, exp_cursor, exp_raw626, exp_depth627)
        (_field_cell(100, 172), 0, 0, 1, _field_cell(108, 172), 12, 0),  # Right (+12, raw626=+12)
        (_field_cell(100, 172), 0, 0, 2, _field_cell(92, 172), 244, 0),  # Left (-12, raw626=244)
        (_field_cell(100, 172), 0, 0, 8, _field_cell(100, 164), 0, 1),   # Up (depth 0->1, cursor-1)
    ]
    throw_opts = {
        "omit_area_contact": True,
        "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True,
        "clear_special_move_context": True,
    }
    for cur0, raw0, dep0, held, exp_cur, exp_raw, exp_dep in move_cases:
        rt = bytearray(base)
        rt[0x5FB] = 0
        rt[0x635], rt[0x637] = 100, 180
        rt[0x5FE] = 255
        rt[0x441] = 2
        rt[0x300 + 12 * 2 + 5:0x300 + 12 * 2 + 7] = (100 << 8).to_bytes(2, "little")
        rt[0x300 + 12 * 2 + 7:0x300 + 12 * 2 + 9] = (180 << 8).to_bytes(2, "little")
        rt[0x300 + 12 * 2 + 9] = 255
        rt[0x61E] = cur0
        rt[0x624] = cur0
        rt[0x626] = raw0
        rt[0x627] = dep0
        rt[0x62D] = 129  # clock.ball_mode
        rt[0x1C] = held
        # Run 26:$9201..$927F (cursor update, stop at $927D JSR $D852 scan_throw_candidates or RTS $928B)
        rom_t, _, _, _, stop_pc, _ = _run_6502(
            prg, deps, bytes(rt), bank6=26, bank7=27, entry_pc=0x9201,
            stop_fn=lambda b, pc, m, c: b == 26 and pc in (0x927D, 0x928B),
        )
        if rom_t[0x624] != exp_cur or rom_t[0x626] != exp_raw or rom_t[0x627] != exp_dep:
            raise RuntimeError(
                f"6502 26:$9201 mismatch held={held}: got cur={rom_t[0x624]} raw={rom_t[0x626]} dep={rom_t[0x627]}"
            )
        adv_t = _run_batch(phase_exe, pack_path, [{
            "version": "CMJBRS1",
            "op": "advance",
            "ram_hex": bytes(rt).hex(),
            "entry_phase": 543,  # restart_target_poll
            "ram_options": throw_opts,
            "boundary_restart": {
                "caller": "throw_in",
                "cursor624": cur0,
                "raw626": raw0,
                "depth627": dep0,
                "clear_area": True,
            },
            "observation": {"buttons": [held, 0]},
        }])[0]
        if not adv_t["ok"] or adv_t["boundary_restart"]["cursor624"] != rom_t[0x624] or adv_t["boundary_restart"]["raw626"] != rom_t[0x626] or adv_t["boundary_restart"]["depth627"] != rom_t[0x627]:
            raise RuntimeError(f"throw_in move parity failed: {adv_t}")

    # 2. Full home & away throw-in sequence through clock (+10 elapsed, +2 extra_time)
    rt_home = bytearray(base)
    rt_home[0x635], rt_home[0x637] = 102, 180
    rt_home[0x5FE] = 255
    s0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "ram_hex": bytes(rt_home).hex(), "entry_phase": 539,  # restart_position_ready
        "ram_options": throw_opts,
        "boundary_restart": {"caller": "throw_in", "cursor624": 4, "clear_area": True},
    }])[0]
    if not s0["ok"] or s0["phase"] != 553 or s0["ball_x"] != 100 or s0["ball_y"] != 180 or not (1 <= s0["ball_owner"] <= 10):
        raise RuntimeError(f"Home throw_in restart_position_ready failed: {s0}")
    s1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": s0["session_hex"],
        "observation": {"presentation": {"facing": 0, "motion": 0}},
    }])[0]
    if not s1["ok"] or s1["phase"] != 543:
        raise RuntimeError(f"Home throw_in target_opening failed: {s1}")
    # Confirm free target with A button (128) -> confirms free target into restart_attack_ready(544)
    s2 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": s1["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not s2["ok"] or s2["phase"] != 544:  # restart_attack_ready
        raise RuntimeError(f"Home throw_in confirm failed: {s2}")
    s3 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": s2["session_hex"],
        "observation": {"presentation": {"facing": 0, "motion": 0}},
    }])[0]
    if not s3["ok"] or s3["phase"] != 555:  # restart_clock_ready
        raise RuntimeError(f"Home throw_in pre-clock failed: {s3}")
    s4 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": s3["session_hex"],
        "observation": {"random_values": [3, 5]},
    }])[0]
    if not s4["ok"] or s4["phase"] != 546 or s4["clock_remaining"] != 140 or s4["clock_extra_time"] != 4:
        raise RuntimeError(f"Home throw_in clock advance failed: {s4}")

    # 3. Home corner pass -> restart_flight_setup(574) (with ROM 30:$DFBD distance table)
    rc_home = bytearray(base)
    rc_home[0x635], rc_home[0x637] = 212, 84
    rc_home[0x5FE] = 255
    c0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "ram_hex": bytes(rc_home).hex(), "entry_phase": 539,  # restart_position_ready
        "ram_options": throw_opts,
        "boundary_restart": {"caller": "corner", "cursor624": 4, "clear_area": True},
        "observation": {"random_values": [3, 5]},
    }])[0]
    if not c0["ok"] or c0["phase"] != 540 or not (1 <= c0["ball_owner"] <= 10):  # restart_taker_poll
        raise RuntimeError(f"Corner taker select failed: {c0}")
    c1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c0["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not c1["ok"] or c1["phase"] != 541:  # restart_formation_ready
        raise RuntimeError(f"Corner taker confirm failed: {c1}")
    c1b = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c1["session_hex"],
    }])[0]
    if not c1b["ok"] or c1b["phase"] != 542:  # restart_formation_confirm
        raise RuntimeError(f"Corner formation place failed: {c1b}")
    c2 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c1b["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not c2["ok"] or c2["phase"] != 571:  # restart_action_poll (route 4)
        raise RuntimeError(f"Corner formation confirm failed: {c2}")
    # Select pass action (Left=2 selects action 1, then A=128 confirms)
    c3 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c2["session_hex"],
        "observation": {"buttons": [0, 2]},
    }])[0]
    c4 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c3["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not c4["ok"] or c4["phase"] != 553:  # restart_target_opening
        raise RuntimeError(f"Corner pass action confirm failed: {c4}")
    c5 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c4["session_hex"],
        "observation": {"presentation": {"facing": 64, "motion": 0}},
    }])[0]
    c6 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c5["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not c6["ok"] or c6["phase"] != 572:  # restart_attack_prepare
        raise RuntimeError(f"Corner pass target confirm failed: {c6}")
    c6b = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c6["session_hex"],
        "observation": {"random_values": [3, 5]},
    }])[0]
    if not c6b["ok"] or c6b["phase"] != 555:  # restart_clock_ready
        raise RuntimeError(f"Corner pass prepare failed: {c6b}")
    c7 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c6b["session_hex"],
        "observation": {"random_values": [3, 5]},
    }])[0]
    if not c7["ok"] or c7["phase"] != 546:  # restart_delivery_ready
        raise RuntimeError(f"Corner clock advance failed: {c7}")
    c8 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c7["session_hex"],
    }])[0]
    if not c8["ok"] or c8["phase"] != 573:  # restart_delivery_presentation
        raise RuntimeError(f"Corner delivery script failed: {c8}")
    c9 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": c8["session_hex"],
        "distance_table": dist_tbl,
        "observation": {"presentation": {"facing": 64, "motion": 0}},
    }])[0]
    if not c9["ok"] or c9["phase"] != 574 or c9["shot_flight"] is None:  # restart_flight_setup
        raise RuntimeError(f"Corner pass flight setup failed: {c9}")

    return {"throw_cursor_moves": len(move_cases), "throw_chain_steps": 5, "corner_pass_steps": 10}


def _verify_goal_foul_wall_and_flight(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify goal-foul route-5, regional foul wall, & restart_flight (31:$E73E->$E746)."""
    base = _build_base_ram()
    qw = _read_rom_quarter_wave(prg)
    dist_tbl = _read_rom_pass_distance(prg)
    opts = {
        "omit_area_contact": True,
        "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True,
        "clear_special_move_context": True,
    }

    # 1. Goal-foul route-5 choice -> keeper_prepared -> compared (attack power, keeper defense, comparison result)
    rgf = bytearray(base)
    rgf[0x635], rgf[0x637] = 196, 124
    rgf[0x5FE] = _field_cell(196, 124)
    rgf[0x62B] = 2
    rgf[0x441] = 1
    gf0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "ram_hex": bytes(rgf).hex(), "entry_phase": 539,  # restart_position_ready
        "ram_options": opts,
        "boundary_restart": {"caller": "goal_foul", "cursor624": 4, "retained_distance62b": 2, "clear_area": True},
        "observation": {"retained_flight_distance": 2},
    }])[0]
    if not gf0["ok"] or gf0["phase"] != 540:  # restart_taker_poll
        raise RuntimeError(f"goal_foul position_ready failed: {gf0}")
    gf1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf0["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not gf1["ok"] or gf1["phase"] != 541:  # restart_formation_ready
        raise RuntimeError(f"goal_foul taker confirm failed: {gf1}")
    gf1b = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf1["session_hex"],
    }])[0]
    if not gf1b["ok"] or gf1b["phase"] != 577:  # restart_foul_formation_pending
        raise RuntimeError(f"goal_foul formation script failed: {gf1b}")
    gf1c = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf1b["session_hex"],
        "observation": {"presentation": {"facing": 64, "motion": 0}},
    }])[0]
    gf2 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf1c["session_hex"],
        "observation": {"buttons": [0, 128]},
    }])[0]
    if not gf2["ok"] or gf2["phase"] != 578 or gf2["menu_route"] != 5:  # restart_goal_foul_choice
        raise RuntimeError(f"goal_foul route5 menu open failed: {gf2}")
    # Select item via Right=1 + A confirm -> prepare attack & keeper
    gf3 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf2["session_hex"],
        "observation": {"buttons": [0, 1]},
    }])[0]
    gf4 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf3["session_hex"],
        "observation": {"buttons": [0, 128], "random_values": [7, 11]},
    }])[0]
    if not gf4["ok"] or gf4["phase"] != 580 or gf4["area_contact"] is None or gf4["power"] == 0:
        raise RuntimeError(f"goal_foul preparation failed: {gf4}")
    gf5 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "advance",
        "session_hex": gf4["session_hex"],
        "observation": {"random_values": [19, 23]},
    }])[0]
    if not gf5["ok"] or gf5["phase"] != 581 or gf5["area_contact"]["result"] == 255:
        raise RuntimeError(f"goal_foul compare failed: {gf5}")

    # 2. Boundary restart flight (31:$E73E->$E746 + quarter-wave velocity & cell arrival)
    rfl = bytearray(base)
    rfl[0x441] = 0  # goal_kick keeper owner == side(0)
    rfl[0x43B] = 1  # pass action
    rfl[0x300 + 6] = 24
    rfl[0x635], rfl[0x637] = 24, 124
    rfl[0x5FE] = 255
    rfl[0x300 + 12 * 3 + 5:0x300 + 12 * 3 + 7] = (116 << 8).to_bytes(2, "little")
    rfl[0x300 + 12 * 3 + 7:0x300 + 12 * 3 + 9] = (116 << 8).to_bytes(2, "little")
    rfl[0x300 + 12 * 3 + 9] = _field_cell(116, 116)
    dest_cell = _field_cell(116, 116)
    fl_opts = {
        **opts,
        "area_ai_target": [3, dest_cell, 0],
    }
    fl_begin = _run_batch(phase_exe, pack_path, [{
        "version": "CMJBRS1", "op": "begin_flight",
        "ram_hex": bytes(rfl).hex(), "entry_phase": 546,  # restart_delivery_ready
        "ram_options": fl_opts,
        "boundary_restart": {
            "caller": "goal_kick",
            "cursor624": 4,
            "recipient5fc": 3,
            "retained_distance62b": dist_tbl[6],
        },
        "observation": {
            "flight_pos": [0x10, 0x20, 0, 0],
            "retained_flight_distance": dist_tbl[6],
        },
        "quarter_wave": qw,
    }])[0]
    if not fl_begin["ok"] or fl_begin["phase"] != 547 or fl_begin["ball_trajectory"] is None:  # restart_flight_ready
        raise RuntimeError(f"begin_boundary_restart_flight failed: {fl_begin}")

    # Compare initial 6502 31:$E73E trajectory direction & velocity projection against fl_begin!
    r_rom = bytearray(rfl)
    r_rom[0x5FD] = 0
    r_rom[0x638] = dest_cell
    r_rom[0x639], r_rom[0x63A] = 0x10, 0x20
    rom_fl, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_rom), bank6=26, bank7=27, entry_pc=0xE73E,
        stop_fn=lambda b, pc, m, c: pc == 0xE773,
    )
    rom_dir = rom_fl[0x62C]
    rom_vx = int.from_bytes(bytes((rom_fl[0x639], rom_fl[0x63A])), "little")
    rom_vy = int.from_bytes(bytes((rom_fl[0x63B], rom_fl[0x63C])), "little")
    bt = fl_begin["ball_trajectory"]
    if bt["dir"] != rom_dir or bt["vx"] != rom_vx or bt["vy"] != rom_vy:
        raise RuntimeError(f"31:$E73E dir/vel mismatch: rom=({rom_dir},{rom_vx},{rom_vy}) cpp={bt}")

    cur_hex, cur_phase, steps = fl_begin["session_hex"], fl_begin["phase"], 0
    for _ in range(40):
        if cur_phase == 549:  # restart_flight_arrival
            break
        if cur_phase == 547:  # restart_flight_ready
            step = _run_batch(phase_exe, pack_path, [{"version": "CMJBRS1", "op": "advance_flight", "session_hex": cur_hex}])[0]
            steps += 1
        elif cur_phase == 548:  # restart_flight_callback
            step = _run_batch(phase_exe, pack_path, [{"version": "CMJBRS1", "op": "resolve_flight_cell", "session_hex": cur_hex}])[0]
        else:
            raise RuntimeError(f"Unexpected boundary flight phase {cur_phase}")
        if not step["ok"]:
            raise RuntimeError(f"Boundary flight step failed: {step}")
        cur_hex, cur_phase = step["session_hex"], step["phase"]
    else:
        raise RuntimeError("Boundary flight did not reach arrival within 40 steps")

    # Arrival -> restart_possession_pending(551)
    arr = _run_batch(phase_exe, pack_path, [{"version": "CMJBRS1", "op": "advance", "session_hex": cur_hex}])[0]
    if not arr["ok"] or arr["phase"] != 551 or arr["ball_owner"] != 3:
        raise RuntimeError(f"goal_kick arrival failed: {arr}")

    # Atomic rejection: advance_flight on arrival state
    bad_fl = _run_batch(phase_exe, pack_path, [{"version": "CMJBRS1", "op": "advance_flight", "session_hex": arr["session_hex"]}])[0]
    if bad_fl["ok"] or bad_fl.get("session_hex") != arr["session_hex"]:
        raise RuntimeError(f"advance_flight did not reject atomically: {bad_fl}")

    return {"goal_foul_result": gf5["area_contact"]["result"], "flight_steps": steps, "negative_rejections": 1}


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

    s1 = _verify_begin_and_cf4f(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_throw_in_and_corner_flows(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_goal_foul_wall_and_flight(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "begin_and_cf4f", **s1},
        {"section": "2/4", "name": "throw_in_and_corner_flows", **s2},
        {"section": "3/4", "name": "goal_foul_and_restart_flight", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} boundary begin/CF4F ({s1['begin_cases']}+{s1['cf4f_keepers']}), "
        f"throw/corner ({s2['throw_cursor_moves']}+{s2['throw_chain_steps']}+{s2['corner_pass_steps']}), "
        f"goal-foul/flight (res={s3['goal_foul_result']}, steps={s3['flight_steps']}), "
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
