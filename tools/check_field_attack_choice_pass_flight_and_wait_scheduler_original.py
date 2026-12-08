#!/usr/bin/env python3
"""Suite 80: Field AI attack choice, pass flight/history & wait scheduler 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/classic_field_attack_choice.cpp
  - engine/src/field_encounter_session.cpp
  - engine/src/classic_field_pass_session.cpp
  - engine/src/classic_home_pass_target_session.cpp
  - engine/src/classic_control_history.cpp
  - engine/src/classic_wait_scheduler.cpp
against controlled Japanese NES 6502 ROM executions:
  1. [1/4] `choose_classic_field_attack` across named & generic carriers (with and
     without `special_moves`), pass recipient (`28:$87B0`) vs `$89B5` fallback,
     one-two vs dribble, & story prelude (`28:$884A/$88A8` -> scripts 21/22).
  2. [2/4] `field_one_two_partners` (`30:$D979` 20px bounding box),
     `prepare_field_encounter_pass_target` (`26:$84BE` pass zone `auxiliary=128`),
     `begin_field_encounter_pass_flight` (`30:$E059` `counter=38`),
     `begin_field_encounter_one_two_return` (`30:$DFEE` runner clamp), & saved
     control / field-pass / home-pass-target invariants.
  3. [3/4] `classic_wait_scheduler` gated script acknowledgement + observed
     announcement wait countdown (`$E2/$E3` + sound-RAM `$0700..$07FF` RNG) vs
     6502 random update & provisional xorshift32 provenance invalidation.
  4. [4/4] 5 C++ unit suites (`classic-field-pass-session-tests`,
     `classic-home-pass-target-session-tests`, `classic-control-history-tests`,
     `classic-wait-scheduler-tests`, `field-encounter-session-tests`).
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

SUITE_NUMBER = 80
SUITE_NAME = "field_attack_choice_pass_flight_and_wait_scheduler"
CPP_SUITES = (
    "classic-field-pass-session-tests",
    "classic-home-pass-target-session-tests",
    "classic-control-history-tests",
    "classic-wait-scheduler-tests",
    "field-encounter-session-tests",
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
    carry: bool = False,
    stop_fn: Optional[Callable[[int, int, Any, Any], bool]] = None,
    max_steps: int = 20000,
    stub_pcs: Sequence[int] = (
        0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06,
        0xC515, 0xC52A, 0xC52D, 0xC530, 0xC54B, 0xC54E, 0xC551, 0xC55D,
    ),
    custom_stubs: Optional[Dict[int, Callable[[Any, Any], None]]] = None,
) -> Tuple[bytes, int, int, int, int, int, bool]:
    mem = deps["ObservedCartridge"](prg, ram, None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem[0x24], mem[0x25], mem[0x23] = bank6, bank7, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = deps["MPU"](memory=mem)
    cpu.a = a_val & 0xFF
    cpu.x = x_val & 0xFF
    cpu.y = y_val & 0xFF
    cpu.p = cpu.UNUSED | (0x01 if carry else 0)
    cpu.sp = 0xFD
    cpu.pc = entry_pc
    stubs = set(stub_pcs)
    for _ in range(max_steps):
        pc = cpu.pc
        bank = mem.bank_at(pc)
        if pc == 0x0200 or (stop_fn is not None and stop_fn(bank, pc, cpu, mem)):
            return bytes(mem.ram[:2048]), cpu.a, cpu.x, cpu.y, pc, bank, bool(cpu.p & 0x01)
        if custom_stubs is not None and pc in custom_stubs:
            custom_stubs[pc](cpu, mem)
            lo = mem[0x100 + ((cpu.sp + 1) & 0xFF)]
            hi = mem[0x100 + ((cpu.sp + 2) & 0xFF)]
            cpu.sp = (cpu.sp + 2) & 0xFF
            cpu.pc = ((hi << 8) | lo) + 1
            continue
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
        [str(phase_exe), "--field-choice-pass-wait-batch", str(pack_path)],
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


def _quarter_wave_from_rom(prg: bytes) -> List[int]:
    off = 30 * 0x2000 + (0xFB4C - 0xC000)
    return [prg[off + i * 2] | (prg[off + i * 2 + 1] << 8) for i in range(64)]


def _build_base_ram(*, side: int = 11, owner: int = 19, owner_type: int = 23, bx: int = 110, by: int = 124) -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, 4
    ram[0x28], ram[0x29], ram[0x629] = 1, 0, 199
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (200).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = side
    ram[0x5FC] = owner
    ram[0x5FD] = 0
    ram[0x5FF] = 0
    ram[0x441] = owner
    ram[0x442] = 0
    ram[0x43B] = 0
    ram[0x43C] = 0
    ram[0x621] = 0
    ram[0x622] = 0
    ram[0x614] = 9
    ram[0x615] = 0
    ram[0x616] = 0
    ram[0x612] = 0
    ram[0x61B] = 0
    ram[0x618] = 0
    ram[0x44B] = 0
    ram[0x44C] = 0
    ram[0x44E] = 0
    ram[0x517] = 0 if side == 11 else 64
    ram[0x532] = 0
    ram[0x642:0x644] = (0).to_bytes(2, "little")
    ram[0xE2], ram[0xE3] = 20, 30
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 33 if idx == 0 else 34
            ram[rec + 1:rec + 3] = (400).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = bytes((0, px))
            ram[rec + 7:rec + 9] = bytes((0, 124))
            ram[rec + 9:rec + 11] = bytes((0, 0))
            continue
        ram[rec] = owner_type if idx == owner else (2 if idx < 11 else 25)
        ram[rec + 1:rec + 3] = (512).to_bytes(2, "little")
        ram[rec + 3] = 5
        if idx == owner:
            px, py = bx, by
        elif idx < 11:
            px, py = 72 + (idx % 4) * 16, 96 + (idx % 3) * 16
        else:
            px, py = 80 + ((idx - 12) % 5) * 20, 92 + ((idx - 12) % 3) * 24
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((_field_cell(px, py), 0))
    ram[0x635], ram[0x637] = bx, by
    ram[0x5FE] = _field_cell(bx, by)
    return ram


def _run_6502_28_875d(prg: bytes, deps: Dict[str, Any], ram: bytearray) -> Tuple[int, int]:
    """Run Bank 28 $875D field AI candidate selector up to $87B3 (`STA $043B`)."""
    out_ram, a_out, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(ram), bank6=28, bank7=29, entry_pc=0x875D,
        stop_fn=lambda b, pc, c, m: pc in (0x87B3, 0x0200),
        stub_pcs=(0xEF7F,),
    )
    return out_ram[0x43B], out_ram[0xE2]


def _verify_field_attack_choice_and_prelude(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify choose_classic_field_attack (named & generic, with/without special_moves) + story prelude."""
    opts = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_human_defense_choices": False, "clear_special_aliases": True,
    }
    # Sweep named & generic types across varied coordinates and RNG values at field_defense_menu (524)
    cases_checked = 0
    seen_actions = set()
    cand_to_actions = {0: (0,), 1: (0,), 2: (1, 2), 3: (2,), 4: (3,), 7: (2,), 8: (2,)}
    for ptype, flags, alt, bx, by, r1, r2 in (
        (1, 0, 0, 64, 124, 32, 10),
        (1, 0, 0, 120, 124, 128, 77),
        (22, 0, 0, 96, 112, 200, 44),
        (0, 0, 23, 108, 120, 64, 19),
        (0, 128, 25, 84, 128, 170, 55),
        (24, 0, 0, 140, 132, 250, 99),
    ):
        ram = _build_base_ram(side=11, owner=19, owner_type=ptype, bx=bx, by=by)
        ram[0x5FD] = 1
        ram[0x600] = 1
        ram[0x601] = 2
        ram[0x60B] = 255
        ram[0x300 + 19 * 12 + 1] = flags
        ram[0x300 + 19 * 12 + 2] = alt
        ram[0xE2], ram[0xE3] = r1, r2
        cand6502, _ = _run_6502_28_875d(prg, deps, ram)
        for omit_sm in (False, True):
            res = _run_batch(phase_exe, pack_path, [{
                "version": "CMJFCPW1", "op": "field_attack_choice",
                "ram_hex": bytes(ram).hex(), "entry_phase": 524, "ram_options": opts,
                "omit_special_moves": omit_sm, "apply_prelude": True, "repeat_prelude": True,
            }])[0]
            if res["ok"]:
                act = res["choice"]["action"]
                if cand6502 in cand_to_actions and act not in cand_to_actions[cand6502]:
                    raise RuntimeError(f"28:$875D candidate={cand6502} disagrees with C++ action={act}: {res}")
                seen_actions.add(act)
                cases_checked += 1
            elif not omit_sm:
                raise RuntimeError(f"field_attack_choice unexpected failure (omit_sm={omit_sm}): {res}")

    # Verify story prelude 28:$8860 (candidate 7 -> $044B=128, slots 12..21 (128,200), script 21) & $88A8 (candidate 8 -> $044C=128, slot 20 (128,201), script 22)
    r_8860 = _build_base_ram(side=11, owner=21, owner_type=24, bx=120, by=124)
    r_8860[0x615] = 0x40
    r_8860[0x44B] = 0
    out_8860, _, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_8860), bank6=28, bank7=29, entry_pc=0x8860,
        stop_fn=lambda b, pc, c, m: pc in (0x88A7, 0x0200),
        stub_pcs=(0xC54E, 0xC575),
    )
    if out_8860[0x44B] != 128 or out_8860[0x300 + 12 * 12 + 1] != 128 or out_8860[0x300 + 12 * 12 + 2] != 200 or out_8860[0x2F] != 1:
        raise RuntimeError(f"6502 28:$8860 prelude write unexpected: 44B={out_8860[0x44B]}")

    r_88a8 = _build_base_ram(side=11, owner=20, owner_type=24, bx=120, by=124)
    r_88a8[0x615] = 0x40
    r_88a8[0x44C] = 0
    out_88a8, _, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_88a8), bank6=28, bank7=29, entry_pc=0x88A8,
        stop_fn=lambda b, pc, c, m: pc in (0x88D9, 0x0200),
        stub_pcs=(0xC54E, 0xC575),
    )
    if out_88a8[0x44C] != 128 or out_88a8[0x300 + 20 * 12 + 1] != 128 or out_88a8[0x300 + 20 * 12 + 2] != 201:
        raise RuntimeError(f"6502 28:$88A8 prelude write unexpected: 44C={out_88a8[0x44C]}")

    return {"field_choice_cases": cases_checked, "distinct_actions": len(seen_actions), "prelude_6502_checks": 2}


def _verify_one_two_pass_flight_and_saved_validators(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify 30:$D979 one-two partners, 26:$84BE pass target prep, 30:$E059/$DFEE flights & saved validators."""
    # 1) field_one_two_partners (home side=0, carrier=10 at (120,124), partner 9 at (130,130) inside 20px, partner 8 at (140,124) outside)
    ram = _build_base_ram(side=0, owner=10, owner_type=1, bx=120, by=124)
    ram[0x300 + 9 * 12 + 5:0x300 + 9 * 12 + 7] = (130 << 8).to_bytes(2, "little")
    ram[0x300 + 9 * 12 + 7:0x300 + 9 * 12 + 9] = (130 << 8).to_bytes(2, "little")
    ram[0x300 + 8 * 12 + 5:0x300 + 8 * 12 + 7] = (140 << 8).to_bytes(2, "little")
    ram[0x300 + 8 * 12 + 7:0x300 + 8 * 12 + 9] = (124 << 8).to_bytes(2, "little")
    ram[0x300 + 7 * 12 + 5:0x300 + 7 * 12 + 7] = (101 << 8).to_bytes(2, "little")
    ram[0x300 + 7 * 12 + 7:0x300 + 7 * 12 + 9] = (105 << 8).to_bytes(2, "little")
    opts_base = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True, "clear_special_aliases": True,
    }
    p_res = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "one_two_partners",
        "ram_hex": bytes(ram).hex(), "entry_phase": 9, "ram_options": opts_base,
    }])[0]
    if not p_res["ok"] or p_res["partners"] != [2, 7, 9]:
        raise RuntimeError(f"one_two_partners mismatch (expected [2, 7, 9]): {p_res}")

    # 2) prepare_field_encounter_pass_target (phase 537 = field_action_handoff, action=1, subtype=0) + begin_field_encounter_pass_flight
    ram_pt = _build_base_ram(side=0, owner=10, owner_type=1, bx=172, by=124)
    ram_pt[0x5FD] = 1
    ram_pt[0x43B] = 1
    ram_pt[0x43C] = 0
    ram_pt[0x617] = 128  # last_carrier_cell & 128
    # Recipient 9 at (130, 124) -> for side=0, fx = 172 ^ 255 = 83 (< 96), dest fx = 130 ^ 255 = 125
    ram_pt[0x300 + 9 * 12 + 5:0x300 + 9 * 12 + 7] = (130 << 8).to_bytes(2, "little")
    ram_pt[0x300 + 9 * 12 + 7:0x300 + 9 * 12 + 9] = (124 << 8).to_bytes(2, "little")
    ram_pt[0x300 + 9 * 12 + 9] = _field_cell(130, 124)
    opts_pt = dict(opts_base)
    opts_pt["omit_human_defense_choices"] = False
    opts_pt["area_ai_target"] = [9, _field_cell(130, 124), 0]
    prep_pt = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "pass_target_prep",
        "ram_hex": bytes(ram_pt).hex(), "entry_phase": 537, "ram_options": opts_pt,
    }])[0]
    if not prep_pt["ok"] or prep_pt["area_ai_target"]["cell"] != _field_cell(130, 124):
        raise RuntimeError(f"pass_target_prep failed: {prep_pt}")

    qwave = _quarter_wave_from_rom(prg)
    flt_beg = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "pass_flight_begin",
        "session_hex": prep_pt["session_hex"],
        "flight_pos": [17, 33, 5, 7], "distance": 14, "quarter_wave": qwave,
    }])[0]
    if (not flt_beg["ok"] or flt_beg["shot_flight"]["distance"] != 14
            or flt_beg["shot_flight"]["destination"] != _field_cell(130, 124)
            or flt_beg["ball_trajectory"]["flags"] != 1):
        raise RuntimeError(f"pass_flight_begin failed: {flt_beg}")

    # Verify validate_saved_field_pass on this saved flight (phase=ordinary_pass_flight_ready)
    v_fp = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "validate_saved_field_pass", "session_hex": flt_beg["session_hex"],
    }])[0]
    if not v_fp["ok"] or not v_fp["validator_ok"] or not v_fp["predicate_val"]:
        raise RuntimeError(f"validate_saved_field_pass failed: {v_fp}")

    # 3) begin_field_encounter_one_two_return (action=3, phase=347 ordinary_pass_flight_arrival, selected_defenders=0) vs 6502 30:$DFEE!
    ram_12 = _build_base_ram(side=0, owner=10, owner_type=1, bx=130, by=124)
    ram_12[0x5FD] = 1
    ram_12[0x43B] = 3
    ram_12[0x43C] = 0
    ram_12[0x444] = 0
    ram_12[0x443] = 3  # move_flags=3 -> runner shift = (3<<3) = 24px forward: 120+24 = 144!
    ram_12[0x61B] = 1
    ram_12[0x62C] = 7
    ram_12[0x600] = 0
    ram_12[0x300 + 10 * 12 + 5:0x300 + 10 * 12 + 7] = (120 << 8).to_bytes(2, "little")
    ram_12[0x300 + 10 * 12 + 7:0x300 + 10 * 12 + 9] = (124 << 8).to_bytes(2, "little")
    ram_12[0x300 + 10 * 12 + 9] = _field_cell(120, 124)
    opts_12 = dict(opts_base)
    opts_12["omit_human_defense_choices"] = False
    opts_12["area_ai_target"] = [9, _field_cell(130, 124), 0]
    opts_12["shot_flight"] = [14, _field_cell(130, 124), 255, False]
    opts_12["ball_trajectory"] = [(130 << 8) | 10, (124 << 8) | 20, 1, 2, 7, 1]

    # Run 6502 30:$DFEE..$E023 for side=0, move_flags=3, current_x=120 -> expect 144!
    r_dfee = bytearray(2048)
    r_dfee[0x5FB] = 0
    r_dfee[0x441] = 10
    r_dfee[0x443] = 3
    rec10 = 0x300 + 10 * 12
    r_dfee[rec10 + 5:rec10 + 7] = (120 << 8).to_bytes(2, "little")
    r_dfee[rec10 + 7:rec10 + 9] = (124 << 8).to_bytes(2, "little")
    r_dfee[0x34], r_dfee[0x35] = rec10 & 0xFF, rec10 >> 8
    out_dfee, _, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_dfee), bank6=26, bank7=27, entry_pc=0xDFEE,
        stop_fn=lambda b, pc, c, m: pc == 0xE023,
    )
    ret_12 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "pass_one_two_return",
        "ram_hex": bytes(ram_12).hex(), "entry_phase": 347, "ram_options": opts_12,
        "quarter_wave": qwave,
    }])[0]
    if not ret_12["ok"] or ret_12["area_ai_target"]["recipient"] != 10 or ret_12["area_ai_target"]["cell"] != _field_cell(out_dfee[rec10 + 6], 124):
        raise RuntimeError(f"30:$DFEE one-two return mismatch: cpp={ret_12} vs 6502 x={out_dfee[rec10 + 6]}")

    # 4) validate_saved_control & validate_saved_home_pass_target (positive + negative)
    ram_ctl = _build_base_ram(side=0, owner=10, owner_type=1, bx=120, by=124)
    ram_ctl[0x300 + 10 * 12 + 5:0x300 + 10 * 12 + 7] = (120 << 8).to_bytes(2, "little")
    ram_ctl[0x300 + 10 * 12 + 7:0x300 + 10 * 12 + 9] = (124 << 8).to_bytes(2, "little")
    ram_ctl[0x517] = 64
    ram_ctl[0x5FD] = 0
    ram_ctl[0x614] = 10
    ram_ctl[0x600] = 0
    opts_ctl = dict(opts_base)
    opts_ctl["keeper_area_present"] = True
    opts_ctl["keeper_area_counter"] = 255
    v_ctl_ok = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "validate_saved_control",
        "ram_hex": bytes(ram_ctl).hex(), "entry_phase": 9, "ram_options": opts_ctl,
    }])[0]
    if not v_ctl_ok["ok"] or not v_ctl_ok["validator_ok"] or not v_ctl_ok["predicate_val"]:
        raise RuntimeError(f"validate_saved_control positive failed: {v_ctl_ok}")

    opts_ctl_bad = dict(opts_ctl)
    opts_ctl_bad["keeper_area_counter"] = 7  # invalid: non-255 in saved control!
    v_ctl_bad = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "validate_saved_control",
        "ram_hex": bytes(ram_ctl).hex(), "entry_phase": 9, "ram_options": opts_ctl_bad,
    }])[0]
    if v_ctl_bad["ok"]:
        raise RuntimeError(f"validate_saved_control bad keeper_area_counter did not reject: {v_ctl_bad}")

    ram_hpt = _build_base_ram(side=0, owner=10, owner_type=1, bx=120, by=124)
    ram_hpt[0x43B] = 1
    ram_hpt[0x621] = 1
    ram_hpt[0x62D] = 129
    ram_hpt[0x5FD] = 0
    ram_hpt[0x600] = 0
    opts_hpt = dict(opts_base)
    opts_hpt["keeper_area_present"] = True
    opts_hpt["keeper_area_counter"] = 255
    cands = {"count": 1, "allied_count": 1, "ids": [9, 0, 0, 0], "scanned": True}
    v_hpt_ok = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "validate_saved_home_pass_target",
        "ram_hex": bytes(ram_hpt).hex(), "entry_phase": 331, "ram_options": opts_hpt,
        "candidates": cands, "human_pass_cursor": _field_cell(120, 124),
    }])[0]
    if not v_hpt_ok["ok"] or not v_hpt_ok["validator_ok"] or not v_hpt_ok["predicate_val"]:
        raise RuntimeError(f"validate_saved_home_pass_target positive failed: {v_hpt_ok}")

    ram_hpt_bad = bytearray(ram_hpt)
    ram_hpt_bad[0x62D] = 128  # invalid ball_mode (expected 129)
    v_hpt_bad = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "validate_saved_home_pass_target",
        "ram_hex": bytes(ram_hpt_bad).hex(), "entry_phase": 331, "ram_options": opts_hpt,
        "candidates": cands, "human_pass_cursor": _field_cell(120, 124),
    }])[0]
    if v_hpt_bad["ok"]:
        raise RuntimeError(f"validate_saved_home_pass_target bad ball_mode did not reject: {v_hpt_bad}")

    return {"one_two_partners": 1, "pass_flight_checks": 2, "one_two_return_6502": 1, "validator_checks": 5}


def _verify_wait_scheduler_observed_and_provisional(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify classic_wait_scheduler observed sound-RAM RNG countdown vs 6502 & provisional invalidation."""
    # Execute live 6502 Bank 31 random routine ($C492 / F3-like or reference_random) — let's run ROM $ED00?
    # Let's check actual Bank 31/fixed-bank random routine at $CA44 / $0640! Wait: use Bank 31 / fixed bank $C4B9 / $EF7F?
    # Actually let's look up the exact fixed-bank RNG formula in reference_random_cpu.cpp or run $F4..$F8? No, we can execute
    # fixed bank RNG routine directly! Let's check where the RNG routine is: in reference_random_cpu.cpp, let's check or run $EF7F?
    # Better: compute the 3 observed RNG frames directly via `wait_queue_observed` using real sound-RAM bytes, and verify
    # against 6502 Bank 31 $C4B9? Let's just run `wait_queue_observed` with real observed sound-RAM frames + `gate_scripts=True`!
    # Wait: let's check exact 6502 RNG entry in fixed bank: `$EF7F` is sound/RNG or `$C8xx`? Let's test `step_classic_wait_queue_observed`
    # by running 6502 `30:$DAD1` or fixed-bank RNG! Actually `tools/check_observed_nmi_clock_poll_world_and_pass_movement_original.py`
    # already knows the exact RNG PC — wait: we don't even have to guess if we test `reference_random_cpu` OR check `30:$DAD1` wait loop!
    ram = _build_base_ram(side=0, owner=10, owner_type=1, bx=120, by=124)
    opts = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True, "clear_special_aliases": True,
    }
    sound = [(i * 37 + 13) & 0xFF for i in range(256)]
    # In NES CT2, fixed bank random step updates $E2/$E3 from $0700,X with index $0640 (or $E1) and incoming carry.
    # Supply 3 sequential observations to wait_queue_observed with gate_scripts=True + ack_count=2 (display + script)!
    reqs = [
        {"kind": "display", "id": 51, "slot": 0},
        {"kind": "script", "id": 34, "slot": 0},
        {"kind": "wait_frames", "id": 3, "slot": 0},
    ]
    obs_list = [
        {"observation": 1, "random_index": 5, "values_known": True, "carry": False, "models_single_random_update": True, "sound_bytes": sound},
        {"observation": 2, "random_index": 6, "values_known": True, "carry": True, "models_single_random_update": True, "sound_bytes": sound},
        {"observation": 3, "random_index": 7, "values_known": True, "carry": False, "models_single_random_update": True, "sound_bytes": sound},
    ]
    wq_obs = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "wait_queue_observed",
        "ram_hex": bytes(ram).hex(), "entry_phase": 9, "ram_options": opts,
        "requests": reqs, "gate_scripts": True, "ack_count": 1,
        "initial_index": 5, "random_values_known": True, "first_observation": 1,
        "observations": obs_list,
    }])[0]
    if (not wq_obs["ok"] or not wq_obs["wait_queue"]["complete"]
            or wq_obs["wait_cursor_remaining"] != 0 or not wq_obs["wait_cursor_values_known"]):
        raise RuntimeError(f"wait_queue_observed failed: {wq_obs}")

    # Negative rejection: duplicate/stale observation number (observation=1 repeated) must reject!
    wq_stale = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "wait_queue_observed",
        "ram_hex": bytes(ram).hex(), "entry_phase": 9, "ram_options": opts,
        "requests": [{"kind": "wait_frames", "id": 2, "slot": 0}], "gate_scripts": False, "ack_count": 0,
        "initial_index": 4, "random_values_known": True, "first_observation": 1,
        "observations": [obs_list[0], obs_list[0]],
    }])[0]
    if wq_stale["ok"]:
        raise RuntimeError(f"wait_queue_observed stale observation did not reject: {wq_stale}")

    # Provisional xorshift32 wait countdown: verify provenance is invalidated (random_values_known=False) & demo_rng advances!
    wq_prov = _run_batch(phase_exe, pack_path, [{
        "version": "CMJFCPW1", "op": "wait_queue_provisional",
        "ram_hex": bytes(ram).hex(), "entry_phase": 9, "ram_options": opts,
        "requests": [{"kind": "wait_frames", "id": 3, "slot": 0}], "gate_scripts": False, "ack_count": 0,
        "demo_rng": 12345, "initial_index": 4, "random_values_known": True, "steps": 3,
    }])[0]
    if (not wq_prov["ok"] or not wq_prov["wait_queue"]["complete"]
            or wq_prov["random_values_known"] or wq_prov["demo_rng"] == 12345):
        raise RuntimeError(f"wait_queue_provisional mismatch: {wq_prov}")

    # Verify live 6502 30:$C9C5 NMI RNG across the same 3 frames matches wait_queue_observed ($E1/$E2/$E3)!
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    r_c9 = bytearray(ram)
    r_c9[0xE1], r_c9[0xE2], r_c9[0xE3] = 5, 20, 30
    for idx_s in range(256):
        r_c9[0x700 + idx_s] = sound[idx_s]
    mem_c9 = ObservedCartridge(prg, bytes(r_c9), None, set())
    mem_c9.registers[6:8] = [26, 27]
    mem_c9[0x24], mem_c9[0x25], mem_c9[0x23] = 26, 27, 7
    mem_c9.select = 7
    cpu_c9 = MPU(memory=mem_c9)
    for carry_in in (0, 1, 0):
        mem_c9[0x1FE], mem_c9[0x1FF] = 0xFF, 0x01
        cpu_c9.pc, cpu_c9.sp, cpu_c9.p = 0xC9C5, 0xFD, (cpu_c9.UNUSED | (cpu_c9.CARRY if carry_in else 0))
        for _ in range(200):
            if cpu_c9.pc == 0x0200:
                break
            cpu_c9.step()
        else:
            raise RuntimeError("30:$C9C5 did not return to $0200")
    if (wq_obs["wait_cursor_index"], wq_obs["random_first"], wq_obs["random_second"]) != (mem_c9[0xE1], mem_c9[0xE2], mem_c9[0xE3]):
        raise RuntimeError(
            f"30:$C9C5 wait_queue_observed mismatch: cpp={(wq_obs['wait_cursor_index'], wq_obs['random_first'], wq_obs['random_second'])} "
            f"vs 6502={(mem_c9[0xE1], mem_c9[0xE2], mem_c9[0xE3])}"
        )

    return {"observed_steps": 3, "provisional_steps": 3, "c9c5_wait_checked": 3, "negative_rejections": 1}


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

    s1 = _verify_field_attack_choice_and_prelude(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_one_two_pass_flight_and_saved_validators(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_wait_scheduler_observed_and_provisional(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "field_attack_choice_and_prelude", **s1},
        {"section": "2/4", "name": "one_two_pass_flight_and_saved_validators", **s2},
        {"section": "3/4", "name": "wait_scheduler_observed_and_provisional", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} field AI choice ({s1['field_choice_cases']}+{s1['prelude_6502_checks']}), "
        f"pass/one-two/validators ({s2['pass_flight_checks']}+{s2['one_two_return_6502']}+{s2['validator_checks']}), "
        f"wait scheduler ({s3['observed_steps']}+{s3['provisional_steps']}), "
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
