#!/usr/bin/env python3
"""Suite 77: Classic period transitions, interval reset, kickoff receiver & PK launch 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/period_session.cpp
  - engine/src/period_runtime.cpp
  - engine/src/classic_penalty_launch.cpp
  - engine/src/classic_lifecycle.cpp
against controlled Japanese NES 6502 ROM executions:
  1. [1/4] Period end display & bank-00 dispatcher (`30:$DA98->$DAA0`, `00:$8000->
     $8166/$818B/$81B5/$81D4/$81E6/$8206`): clock/ball_mode/script_flags zeroing,
     display 51, halftime stamina recovery, FT win/loss/ET, ET2 PK vs draw.
  2. [2/4] Interval reset (`30:$C400/$D022`), kickoff receiver roll (`30:$DAE9->$DB1E`
     + `$DC82` across `e2 & 7` rolls), & saved PK launch (`26:$95E1->30:$CF1F`) preserving
     persistent roster/reserves while resetting scratch/special/keeper stun bytes.
  3. [3/4] Full `step_classic_period_runtime` + `step_classic_kickoff_runtime` lifecycle
     (`period_end(4) -> observed_period_display(504) -> observed_period_dispatch(505) ->
     observed_interval_stamina(506) -> observed_interval_restart(507) ->
     goal_kickoff_pending(60) -> ... -> control_ready(9)`) + atomic runtime rejection.
  4. [4/4] C++ unit suites (`period-session-tests`, `classic-period-owner-tests`,
     `classic-penalty-launch-tests`, `classic-lifecycle-tests`,
     `classic-result-routes-tests`).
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

SUITE_NUMBER = 77
SUITE_NAME = "period_interval_reset_and_penalty_launch"
CPP_SUITES = (
    "period-session-tests",
    "classic-period-owner-tests",
    "classic-penalty-launch-tests",
    "classic-lifecycle-tests",
    "classic-result-routes-tests",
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
    stub_pcs: Sequence[int] = (
        0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06,
        0xC4B9, 0x8285, 0x82B5, 0x8464, 0xA012, 0xA015, 0x99F0, 0xC56C, 0xC578,
    ),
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
        [str(phase_exe), "--period-pk-launch", str(pack_path)],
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


def _build_base_ram() -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, 3
    ram[0x28], ram[0x29], ram[0x629] = 1, 1, 199
    ram[0x44F] = 0  # opening kickoff side = 0
    ram[0x5F7:0x5F9] = (0).to_bytes(2, "little")  # clock remaining = 0
    ram[0x5F9] = 2
    ram[0x5FB] = 0  # side 0
    ram[0x5FD] = 2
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
    ram[0x62D] = 0
    ram[0x63E] = 0
    ram[0x517] = 0  # facing = 0
    ram[0x532] = 0  # motion_requested = 0
    ram[0x642:0x644] = (0).to_bytes(2, "little")
    ram[0x441] = 2
    ram[0x442] = 0
    ram[0x43B:0x441] = bytes((0, 0, 0, 0, 0, 0))
    ram[0x443:0x450] = bytes((0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0))
    ram[0x44E] = 0
    ram[0x454:0x456] = (1000).to_bytes(2, "little")
    ram[0x8E] = 0
    ram[0xE2] = 3
    ram[0xE3] = 5
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 33 if idx == 0 else 34
            ram[rec + 1:rec + 3] = (200).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = bytes((0, px))
            ram[rec + 7:rec + 9] = bytes((0, 124))
            ram[rec + 9:rec + 11] = bytes((0, 0))
            continue
        ram[rec] = 1 if idx < 11 else 25
        ram[rec + 1:rec + 3] = (220).to_bytes(2, "little")
        ram[rec + 3] = 5
        px, py = (68, 116) if idx < 11 else (140, 116)
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((_field_cell(px, py), 0))
    ram[0x635], ram[0x637] = 68, 116
    ram[0x5FE] = _field_cell(68, 116)
    return ram


def _verify_period_dispatch(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify 30:$DA98 display clear & 00:$8000->$8166/$818B/$81B5/$81D4/$81E6/$8206 dispatch."""
    base = _build_base_ram()
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}

    # 1. Direct 6502 30:$DA98 -> clears $062D & $0615 and calls $CBB0 with A=$33 (51)
    r_da = bytearray(base)
    r_da[0x62D] = 129
    r_da[0x615] = 64
    rom_da, a_da, _, _, stop_da, _ = _run_6502(
        prg, deps, bytes(r_da), bank6=26, bank7=27, entry_pc=0xDA98,
        stop_fn=lambda b, pc, m, c: pc == 0xCBB0,
    )
    if rom_da[0x62D] != 0 or rom_da[0x615] != 0 or a_da != 51:
        raise RuntimeError(f"30:$DA98 mismatch: 62d={rom_da[0x62D]} 615={rom_da[0x615]} a={a_da}")

    # Native period_end(4) tick -> observed_period_display(504) with display 51 & clock_ball_mode/script_flags==0
    d0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "period_transition", "event": "tick",
        "ram_hex": bytes(r_da).hex(), "entry_phase": 4, "ram_options": opts,
        "lifecycle": {"stage": "timed_match", "period27": 0, "opening44f": 0, "opponent2b": 3, "clear_area": True},
        "transition": {"finished_period": 0, "stage": 1, "opponent_team": 3, "opening_kickoff_side": 0},
    }])[0]
    if not d0["ok"] or d0["phase"] != 504 or d0["clock_ball_mode"] != 0 or d0["clock_script_flags"] != 0:
        raise RuntimeError(f"period_end tick failed: {d0}")
    if len(d0["presentation"]) != 1 or d0["presentation"][0]["kind"] != "display" or d0["presentation"][0]["id"] != 51:
        raise RuntimeError(f"period_end display mismatch: {d0['presentation']}")

    # 2. Controlled bank-00 00:$8000 dispatch across period27=0,1,2,3 & stage/score outcomes!
    bank0_tbl_83ba = prg[0x03BA:0x03E0]
    stage_et = next(i for i in range(1, 30) if bank0_tbl_83ba[i] >= 2)
    stage_pk = next(i for i in range(1, 30) if bank0_tbl_83ba[i] == 3)

    dispatch_cases = [
        # (period27, stage26, left, right, exp_action, exp_phase, exp_stop_pc)
        (0, 1, 1, 1, 0, 506, 0x8017),          # HT -> start_next_period -> observed_interval_stamina(506)
        (1, 1, 2, 1, 2, 521, 0x8206),          # FT win -> finish_match -> match_result_pending(521)
        (1, 1, 0, 2, 2, 521, 0x81E6),          # FT loss -> finish_match -> match_result_pending(521)
        (1, stage_et, 1, 1, 0, 506, 0x8017),   # FT tie with ET -> period2 (506)
        (2, stage_et, 1, 1, 0, 506, 0x8017),   # ET1 -> ET2 (506)
        (3, stage_pk, 2, 2, 1, 522, 0x8017),   # ET2 tie -> start_penalty_shootout (522), $27=4
    ]
    for per, stg, lg, rg, exp_act, exp_phase, exp_pc in dispatch_cases:
        rd = bytearray(base)
        rd[0x26], rd[0x27], rd[0x28], rd[0x29] = stg, per, lg, rg
        rom_00, _, _, _, stop_pc, _ = _run_6502(
            prg, deps, bytes(rd), bank6=0, bank7=1, entry_pc=0x8000,
            stop_fn=lambda b, pc, m, c: pc in (0x8017, 0x81E6, 0x8206, 0x80FD),
        )
        if stop_pc != exp_pc:
            raise RuntimeError(f"00:$8000 ({per},{stg},{lg},{rg}) stopped at ${stop_pc:04X}, expected ${exp_pc:04X}")

        adv = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPPL1", "op": "period_transition", "event": "presentation_complete",
            "ram_hex": bytes(rd).hex(), "entry_phase": 505,  # observed_period_dispatch
            "ram_options": opts,
            "lifecycle": {"stage": "timed_match", "period27": per, "opening44f": 0, "opponent2b": 3, "clear_area": True},
            "transition": {"finished_period": per, "stage": stg, "opponent_team": 3, "opening_kickoff_side": 0},
        }])[0]
        if not adv["ok"] or adv["phase"] != exp_phase or adv["resolution"]["action"] != exp_act:
            raise RuntimeError(f"period_transition ({per},{stg},{lg},{rg}) failed: {adv}")
        if exp_phase == 522 and adv["period27"] != 4:
            raise RuntimeError(f"PK transition did not set period27=4: {adv}")

    # Atomic invalid rejection: period_end tick with non-zero clock
    r_bad = bytearray(r_da)
    r_bad[0x5F7] = 10
    bad = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "period_transition", "event": "tick",
        "ram_hex": bytes(r_bad).hex(), "entry_phase": 4, "ram_options": opts,
        "lifecycle": {"stage": "timed_match", "period27": 0, "opening44f": 0, "opponent2b": 3, "clear_area": True},
        "transition": {"finished_period": 0, "stage": 1, "opponent_team": 3, "opening_kickoff_side": 0},
    }])[0]
    if bad["ok"]:
        raise RuntimeError(f"Non-zero clock period_end tick was not rejected: {bad}")

    return {"da98_checked": 1, "dispatch_cases": len(dispatch_cases), "negative_rejections": 1}


def _verify_interval_kickoff_and_pk_launch(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify interval reset, kickoff receiver (`30:$DAE9->$DB1E`) & saved PK launch (`26:$95E1`)."""
    base = _build_base_ram()
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}
    bank0_tbl_83ba = prg[0x03BA:0x03E0]
    stage_pk = next(i for i in range(1, 30) if bank0_tbl_83ba[i] == 3)

    # 1. Interval stamina(506) -> interval_restart(507) -> goal_kickoff_pending(60)
    rd_ht = bytearray(base)
    rd_ht[0x26], rd_ht[0x27], rd_ht[0x28], rd_ht[0x29] = 1, 0, 1, 1
    p_st = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "period_transition", "event": "presentation_complete",
        "ram_hex": bytes(rd_ht).hex(), "entry_phase": 505, "ram_options": opts,
        "lifecycle": {"stage": "timed_match", "period27": 0, "opening44f": 0, "opponent2b": 3, "clear_area": True},
        "transition": {"finished_period": 0, "stage": 1, "opponent_team": 3, "opening_kickoff_side": 0},
    }])[0]
    if not p_st["ok"] or p_st["phase"] != 506 or p_st["resolution"]["recovery_idx"] == 0:
        raise RuntimeError(f"HT stamina step failed: {p_st}")
    if p_st["stamina_slots"][1] <= base[0x30C + 1]:
        raise RuntimeError(f"HT did not recover field player stamina: {p_st['stamina_slots'][1]} vs {base[0x30C + 1]}")

    p_rst = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "period_transition", "event": "presentation_complete",
        "session_hex": p_st["session_hex"],
        "transition": {"finished_period": 0, "stage": 1, "opponent_team": 3, "opening_kickoff_side": 0},
    }])[0]
    if not p_rst["ok"] or p_rst["phase"] != 507 or p_rst["clock_remaining"] != p_st["resolution"]["next_clock"] or p_rst["kickoff"] != 1:
        raise RuntimeError(f"Interval reset failed: {p_rst}")

    p_ko = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "period_transition", "event": "presentation_complete",
        "session_hex": p_rst["session_hex"],
        "transition": {"finished_period": 0, "stage": 1, "opponent_team": 3, "opening_kickoff_side": 0, "kickoff_display_travel": 77},
    }])[0]
    if not p_ko["ok"] or p_ko["phase"] != 60 or p_ko["travel_accumulator"] != 77 or p_ko["side"] != 11:
        raise RuntimeError(f"Interval kickoff setup failed: {p_ko}")

    # 2. Direct 6502 parity on 30:$DAE9->$DB1E kickoff receiver (`$DC82,X`) across E2 rolls 0..4!
    dc82 = list(prg[30 * 8192 + (0xDC82 - 0xC000):30 * 8192 + (0xDC87 - 0xC000)])
    # Advance p_ko -> kickoff_formation_placed(61) via runtime_kickoff
    rk0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "runtime_kickoff",
        "session_hex": p_ko["session_hex"], "last_sequence": 0,
        "input_kind": "tick", "input_sequence": 1,
    }])[0]
    if not rk0["ok"] or rk0["phase"] != 61 or not rk0["home_keeper_y_tracked"]:
        raise RuntimeError(f"runtime_kickoff goal_kickoff_pending failed: {rk0}")

    for e2 in (0, 1, 2, 3, 4):
        r_ko = bytearray(base)
        r_ko[0x5FB] = 11  # away kickoff side (next_kickoff_side = opening44f ^ 11)
        r_ko[0x629] = 4   # skip loop wait at $DAD1
        r_ko[0xE2] = e2
        rom_ko, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(r_ko), bank6=26, bank7=27, entry_pc=0xDAE9,
            stop_fn=lambda b, pc, m, c: pc == 0xE0DF,
            stub_pcs=(0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06, 0xDC07, 0xE6EC),
        )
        exp_rec = dc82[e2] + 11
        if rom_ko[0x5FC] != exp_rec or rom_ko[0x441] != exp_rec or rom_ko[0x5FD] != 1:
            raise RuntimeError(f"6502 30:$DAE9 e2={e2} mismatch: rec={rom_ko[0x5FC]} owner={rom_ko[0x441]}")
        rk1 = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPPL1", "op": "runtime_kickoff",
            "runtime_hex": rk0["runtime_hex"],
            "input_kind": "tick", "input_sequence": 2,
            "kickoff_random_e2": e2,
        }])[0]
        if not rk1["ok"] or rk1["phase"] != 62 or rk1["ball_owner"] != 19:
            raise RuntimeError(f"runtime_kickoff passer mismatch for e2={e2}: {rk1}")
        rk2 = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPPL1", "op": "runtime_kickoff",
            "runtime_hex": rk1["runtime_hex"],
            "input_kind": "tick", "input_sequence": 3,
        }])[0]
        rk3 = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPPL1", "op": "runtime_kickoff",
            "runtime_hex": rk2["runtime_hex"],
            "input_kind": "presentation_complete", "input_sequence": 4,
            "presentation": {"facing": 64, "motion": 0, "display_flags": 1},
        }])[0]
        if not rk3["ok"] or rk3["phase"] != 64 or rk3["ball_owner"] != rom_ko[0x441]:
            raise RuntimeError(f"runtime_kickoff receiver mismatch for e2={e2}: rom={rom_ko[0x441]} cpp={rk3}")

    # 3. Saved PK launch (26:$95E1 -> 30:$CF1F): clears $0616, keeper stun/penalty, totals[10] low byte, & sets original_penalty
    r_pk = bytearray(base)
    r_pk[0x26] = stage_pk
    r_pk[0x27] = 4
    r_pk[0x28], r_pk[0x29] = 2, 2
    r_pk[0x616] = 4
    r_pk[0x300 + 7], r_pk[0x300 + 10] = 25, 6
    r_pk[0x384 + 7], r_pk[0x384 + 10] = 35, 7
    r_pk[0x454 + 20:0x454 + 22] = (0x00A5).to_bytes(2, "little")
    rom_pk, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_pk), bank6=26, bank7=27, entry_pc=0x95E1,
        stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x9611,
        stub_pcs=(0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06, 0x96CC, 0xC52A, 0xC55D, 0xC54E),
    )
    if rom_pk[0x616] != 0 or rom_pk[0x307] != 0 or rom_pk[0x30A] != 0 or rom_pk[0x38B] != 0 or rom_pk[0x38E] != 0:
        raise RuntimeError(f"6502 26:$95E1 did not clear 0616/keepers: 616={rom_pk[0x616]}")

    pk_out = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "pk_launch",
        "ram_hex": bytes(r_pk).hex(), "entry_phase": 522,  # penalty_shootout_pending
        "ram_options": opts,
        "lifecycle": {
            "stage": "penalties", "period27": 4, "opening44f": 0, "opponent2b": 3,
            "dispatch": {"finished_period27": 3, "stage26": stage_pk, "opponent2b": 3, "opening44f": 0, "goals": [2, 2]},
            "clear_area": True,
        },
        "presentation": {"facing": 64, "motion": 0, "display_flags": 1},
    }])[0]
    if not pk_out["ok"] or pk_out["phase"] != 522 or pk_out["original_penalty"] is None:
        raise RuntimeError(f"pk_launch failed: {pk_out}")
    opk = pk_out["original_penalty"]
    if opk["goals610"] != [0, 0] or opk["reg_goals"] != [2, 2] or pk_out["xp_words"][10] != 0x0100:
        raise RuntimeError(f"pk_launch penalty/xp mismatch: opk={opk} xp10={pk_out['xp_words'][10]}")
    if pk_out["prepared_strength32"] is not None:
        raise RuntimeError(f"pk_launch retained prepared_strength32: {pk_out}")

    return {"interval_steps": 3, "kickoff_receiver_rolls": 5, "pk_launch_checked": 1}


def _verify_runtime_period_to_control(
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify end-to-end step_classic_period_runtime + step_classic_kickoff_runtime to control_ready(9)."""
    base = _build_base_ram()
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}
    base[0x26], base[0x27], base[0x28], base[0x29] = 1, 0, 1, 0
    base[0x62D] = 129
    base[0x615] = 64

    # 1. period_end(4) tick -> observed_period_display(504)
    rt = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "runtime_period",
        "ram_hex": bytes(base).hex(), "entry_phase": 4, "ram_options": opts,
        "lifecycle": {"stage": "timed_match", "period27": 0, "opening44f": 0, "opponent2b": 3, "clear_area": True},
        "last_sequence": 0, "input_kind": "tick", "input_sequence": 1,
    }])[0]
    if not rt["ok"] or rt["unsupported"] or rt["phase"] != 504 or rt["last_sequence"] != 1:
        raise RuntimeError(f"runtime_period tick failed: {rt}")

    # Atomic rejection: sending tick instead of presentation_complete at 504 must return unsupported='presentation' and preserve runtime_hex/last_sequence!
    bad = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPPL1", "op": "runtime_period",
        "runtime_hex": rt["runtime_hex"], "input_kind": "tick", "input_sequence": 2,
    }])[0]
    if not bad["ok"] or bad["unsupported"] != "presentation completion" or bad["last_sequence"] != 1 or bad["runtime_hex"] != rt["runtime_hex"]:
        raise RuntimeError(f"runtime_period did not reject wrong input atomically: {bad}")

    # 2. presentation_complete: 504 -> 505 -> 506 -> 507 -> 60
    steps = [
        ("presentation_complete", 2, None, 505),
        ("presentation_complete", 3, None, 506),
        ("presentation_complete", 4, None, 507),
        ("presentation_complete", 5, {"kickoff_display_travel": 55}, 60),
    ]
    cur_hex = rt["runtime_hex"]
    for kind, seq, p_obs, exp_ph in steps:
        req: Dict[str, Any] = {
            "version": "CMJPPL1", "op": "runtime_period",
            "runtime_hex": cur_hex, "input_kind": kind, "input_sequence": seq,
        }
        if p_obs is not None:
            req["period_observation"] = p_obs
        step = _run_batch(phase_exe, pack_path, [req])[0]
        if not step["ok"] or step["unsupported"] or step["phase"] != exp_ph or step["last_sequence"] != seq:
            raise RuntimeError(f"runtime_period seq={seq} failed (expected phase {exp_ph}): {step}")
        cur_hex = step["runtime_hex"]

    # 3. Kickoff runtime: 60 -> 61 -> 62 -> 63 -> 64 -> control_ready(9)
    ko_steps = [
        ("tick", 6, None, None, 61),
        ("tick", 7, 2, None, 62),
        ("tick", 8, None, None, 63),
        ("presentation_complete", 9, None, {"facing": 64, "motion": 0, "display_flags": 1}, 64),
        ("tick", 10, None, {"facing": 64, "motion": 0}, 9),
    ]
    for kind, seq, e2, pres, exp_ph in ko_steps:
        req = {
            "version": "CMJPPL1", "op": "runtime_kickoff",
            "runtime_hex": cur_hex, "input_kind": kind, "input_sequence": seq,
        }
        if e2 is not None:
            req["kickoff_random_e2"] = e2
        if pres is not None:
            req["presentation"] = pres
        step = _run_batch(phase_exe, pack_path, [req])[0]
        if not step["ok"] or step["unsupported"] or step["phase"] != exp_ph or step["last_sequence"] != seq:
            raise RuntimeError(f"runtime_kickoff seq={seq} failed (expected phase {exp_ph}): {step}")
        cur_hex = step["runtime_hex"]

    return {"runtime_period_steps": 5, "runtime_kickoff_steps": 5, "final_phase": 9, "negative_rejections": 1}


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

    s1 = _verify_period_dispatch(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_interval_kickoff_and_pk_launch(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_runtime_period_to_control(phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "period_dispatch", **s1},
        {"section": "2/4", "name": "interval_kickoff_and_pk_launch", **s2},
        {"section": "3/4", "name": "runtime_period_to_control", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} period dispatch ({s1['da98_checked']}+{s1['dispatch_cases']}), "
        f"interval/kickoff/PK ({s2['interval_steps']}+{s2['kickoff_receiver_rolls']}+{s2['pk_launch_checked']}), "
        f"runtime period->kickoff->control ({s3['runtime_period_steps']}+{s3['runtime_kickoff_steps']}->phase {s3['final_phase']}), "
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
