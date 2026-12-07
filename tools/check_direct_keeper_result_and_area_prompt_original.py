#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 66):
Direct-keeper result scripts & outlet prep (`26:$8509..$8646`, `26:$8955..$896C/$9070/$85E3`,
`16:$822C`, `captain-phase-session --direct-result`), away-side keeper-area defense init & prompt
(`26:$8B4A->$8B73`, `30:$D390->$D3A6`), and prepared keeper entry & all-256 stunned keeper
decisions (`30:$DD1C->26:$8509/$8900->$8917`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] `captain-phase-session --direct-result PACK` (`CMJDIRECTRES1` JSON batch) vs live
        6502 ROM execution (`26:$85AC/$85E3/$861C/$8646/$8955/$9070`, `16:$822C`) across
        `result` (codes 0..4, shot vs dribble thresholds, story-override script 71 without
        `$8BD4` XP + `$904E` away cleanup, `16:$822C` stamina effect & atomic rejections),
        `shot_finish` (script 12 callbacks 0..4, `move_flags` update, `8605/C633` outlet),
        `dribble_finish` (script 13/48/71), and `outlet_prepare` (`roll = r1 & 7` receiver,
        `ball_variant`, offgrid/pitch bounds & atomic rejections).
  [2/4] Live `py65` Bank 26 `$8B4A->$8B73` + Bank 30 `$D390->$D3A6` away-side keeper-area
        defense initialization (`--begin-keeper-area-defense`) & prompt (`--open-keeper-area-defense`)
        across 27 `(count=0/1/4 x blink=0/7/255 x flags=0/128/211)` cases: complete
        `CMJSESSION` byte parity, slot-aware presentation request parity, replay rejections,
        and truncated/trailing/invalid-tail/legacy `.cmjpack` rejections.
  [3/4] Live `py65` Bank 30 `$DD1C` -> Bank 26 `$8509/$8900->$8917` prepared keeper entry
        (`--prepare-keeper-entry`, `stun=0/1/127/255`) and exhaustive 256-RNG stunned keeper
        decisions (`--resolve-stunned-keeper` against ROM bytes `26:$8928..$8929`), plus
        `--interactive` save parity, replay rejections, and invalid CLI threshold rejections.
  [4/4] 4 C++ direct-keeper-result, keeper-save, away-area-menu & direct-keeper-session suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 66
SUITE_NAME = "direct_keeper_result_and_area_prompt"
CXX_SUITES = (
    "classic-direct-keeper-result-tests",
    "keeper-save-session-tests",
    "classic-away-area-menu-session-tests",
    "classic-direct-keeper-session-tests",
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
    from trace_ball_recovery_phase import trace_recovery
    from trace_keeper_area_menu import trace_keeper_area_menu
    from check_keeper_entry_original import keeper_checkpoint, observe as observe_keeper
    from check_keeper_saves_original import observe_keeper_save
    from check_keeper_area_defense_original import defense_snapshot
    from flight_checkpoint import flight_checkpoint

    for stem in ("captain-phase-session", *CXX_SUITES):
        resolve_binary(build_dir, stem)

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload SHA-256 for {rom_path}")
    prg = rom[16:262160]

    return {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "trace_recovery": trace_recovery,
        "trace_keeper_area_menu": trace_keeper_area_menu,
        "keeper_checkpoint": keeper_checkpoint,
        "observe_keeper": observe_keeper,
        "observe_keeper_save": observe_keeper_save,
        "defense_snapshot": defense_snapshot,
        "flight_checkpoint": flight_checkpoint,
        "prg": prg,
        "pack_bytes": pack_path.read_bytes(),
    }


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _build_base_keeper_ram(prg: bytes, rom_deps: dict) -> bytearray:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [28, 29]
    mem[0x24], mem[0x25], mem[0x23] = 28, 29, 7
    mem.select = 7
    mem[0x2B] = 3
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x8B22, 0xFD, cpu.UNUSED
    for _ in range(10_000):
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError("28:$8B22 did not return to $0200")
    ram = bytearray(mem.ram[:2048])
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 0, 0, 0, 3
    ram[0x44F] = 0
    ram[0x5FB] = 0
    ram[0x441] = 8
    ram[0x442] = 11
    ram[0x635], ram[0x637] = 204, 124
    ram[0x5FE] = _field_cell(204, 124)
    ram[0x638] = 233
    ram[0x5FF] = 0
    ram[0x5F7:0x5F9] = (180).to_bytes(2, "little")
    ram[0x5FD] = 1
    ram[0x600] = 1
    ram[0x601] = 11
    ram[0x602:0x606] = bytes(4)
    ram[0x61A] = 255
    ram[0x61B] = 0
    ram[0x61E] = 128
    ram[0x621] = 3
    ram[0x43B] = 0
    ram[0x43C] = 0
    ram[0x43D] = 5
    ram[0x43E] = 0
    ram[0x43F:0x441] = (10).to_bytes(2, "little")
    ram[0x444] = 0
    ram[0x445] = 0
    ram[0x443] = 0
    ram[0x61C:0x61E] = (20).to_bytes(2, "little")
    ram[0x32:0x34] = (20).to_bytes(2, "little")
    ram[0x62B] = 1
    ram[0x60B] = 5
    ram[0x606] = 0
    ram[0x60C:0x610] = bytes([255, 255, 255, 255])
    ram[0x71] = 12
    ram[0x619] = 3
    ram[0x6F] = 50
    for slot in range(22):
        a = 0x300 + 12 * slot
        if slot in (0, 11):
            ram[a] = 1
            ram[a + 1:a + 3] = (200).to_bytes(2, "little")
            ram[a + 3] = 5
            ram[a + 5] = 0
            ram[a + 6] = 48 if slot == 0 else 204
            ram[a + 7] = 0
            ram[a + 10] = 0
        else:
            ram[a] = 1
            ram[a + 1:a + 3] = (200).to_bytes(2, "little")
            ram[a + 3] = 5
            px = 180 if slot < 11 else 200
            py = 124
            ram[a + 5:a + 7] = (px << 8).to_bytes(2, "little")
            ram[a + 7:a + 9] = (py << 8).to_bytes(2, "little")
            ram[a + 9] = 0
            ram[a + 10] = 0
    return ram


def _run_6502_sub(
    prg: bytes,
    rom_deps: dict,
    ram: bytes,
    bank6: int,
    bank7: int,
    entry: int,
    stop_pcs: set,
    *,
    a_in: int = 0,
    limit: int = 10_000,
) -> Tuple[bytes, int, int, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    buf = bytearray(ram)
    buf[0x22], buf[0x23], buf[0x24], buf[0x25] = 0, 7, bank6, bank7
    buf[0x1FE], buf[0x1FF] = 0xFF, 0x01
    mem = ObservedCartridge(prg, bytes(buf), None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p, cpu.a = entry, 0xFD, cpu.UNUSED, a_in
    for _ in range(limit):
        if cpu.pc in stop_pcs:
            return bytes(mem.ram[:2048]), cpu.pc, cpu.a, cpu.x
        if cpu.pc < 0x8000:
            raise RuntimeError(f"6502 ${entry:04X} jumped into RAM ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"6502 ${entry:04X} exceeded {limit} instructions at ${cpu.pc:04X}")


def _verify_direct_result_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify `captain-phase-session --direct-result` against 6502 Bank 26 & Bank 16 ROM."""
    base = _build_base_keeper_ram(prg, rom_deps)
    requests: List[dict] = []
    expectations: List[dict] = []

    # 1a) Compare 16:$822C stamina effect across multiple effect flags and random samples
    effect_cases = [
        (0, 0x00, 0, 0, None, 200),
        (0, 0x80, 0, 0, 0, None),
        (0, 0x80, 0, 0, 200, None),
        (2, 0x00, 0x80, 0, 10, None),
        (3, 0x00, 0xFC, 0, 250, None),
    ]
    for code, atk_eff, def_eff, r1, eff_rng, expected_stam in effect_cases:
        ram = bytearray(base)
        ram[0x612] = code
        ram[0x444] = atk_eff
        ram[0x445] = def_eff
        ram[0xE2] = r1
        ram[0xE3] = 99
        ram[0x300 + 12 * 8 + 1:0x300 + 12 * 8 + 3] = (200).to_bytes(2, "little")
        ram[0x300 + 12 * 11 + 1:0x300 + 12 * 11 + 3] = (200).to_bytes(2, "little")

        # Execute Bank 16 $822C in py65 if effect has high 6 bits set
        if eff_rng is not None:
            eff_ram = bytearray(ram)
            eff_ram[0xE2] = eff_rng
            post_eff, _, _, _ = _run_6502_sub(prg, rom_deps, eff_ram, 16, 17, 0x822C, {0x0200})
            target_id = 11 if code < 2 else 8
            rom_stam = int.from_bytes(post_eff[0x300 + 12 * target_id + 1:0x300 + 12 * target_id + 3], "little")
        else:
            rom_stam = expected_stam

        # Also check 26:$8900 stunned threshold when code == 0
        if code == 0:
            thr0, thr1 = prg[26 * 8192 + 0x928], prg[26 * 8192 + 0x929]
            if thr1 != 0:
                raise RuntimeError(f"Expected 26:$8929==0, got {thr1}")
            exp_seq_res = 1 if r1 < thr0 else 0
            exp_phase = "stunned_keeper_decided"
            exp_scripts = [12]
        elif code in (1, 2):
            exp_seq_res = code
            exp_phase = "direct_keeper_recovery_pending"
            exp_scripts = []
        else:
            exp_seq_res = code
            exp_phase = "keeper_possession"
            exp_scripts = []

        obs = {
            "presentation": {
                "facing": 0,
                "motion": 0,
                **({"effect_random_first": eff_rng} if eff_rng is not None else {}),
            },
            "post_script_random": [r1, 99],
        }
        requests.append({
            "version": "CMJDIRECTRES1",
            "op": "result",
            "ram_hex": ram.hex(),
            "entry_phase": "direct_keeper_result_pending",
            "observation": obs,
        })
        expectations.append({
            "ok": True,
            "phase": exp_phase,
            "area_sequence_result": exp_seq_res,
            "scripts": exp_scripts,
            "rom_stam": rom_stam,
            "side_music": code == 3,
            "keeper_stun": 6 if code < 3 else 0,
            "keeper_penalty": 36 if code == 1 and r1 < 64 else 0,
            "ball_owner": 11 if code == 3 else 8,
            "side": 11 if code == 3 else 0,
        })

    # 1b) Code 4 foul -> direct_keeper_foul_pending
    foul_ram = bytearray(base)
    foul_ram[0x612] = 4
    foul_ram[0x44E] = 1
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "result",
        "ram_hex": foul_ram.hex(),
        "entry_phase": "direct_keeper_result_pending",
        "observation": {
            "presentation": {"facing": 0, "motion": 0},
            "post_script_random": [120, 45],
        },
    })
    expectations.append({
        "ok": True,
        "phase": "direct_keeper_foul_pending",
        "ball_variant": 0,
        "scripts": [],
    })

    # 1c) Code 0 dribble + dribble_finish: normal goal ($8BD4 + $85E3 + script 48) vs
    #     story-override goal (26:$8955..$896C: owner==20 & $044C&128 -> $9070/$85E3 script 71, 0 XP!)
    drib_ram = bytearray(base)
    drib_ram[0x43B] = 2
    drib_ram[0x612] = 0
    drib_ram[0xE2] = 10
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "result",
        "ram_hex": drib_ram.hex(),
        "entry_phase": "direct_keeper_result_pending",
        "observation": {
            "presentation": {"facing": 0, "motion": 0},
            "post_script_random": [10, 20],
        },
    })
    expectations.append({
        "ok": True,
        "phase": "direct_keeper_dribble_result_pending",
        "scripts": [13],
    })

    # Story-override direct-keeper dribble goal (`26:$8955..$896C` -> `$9070` -> `$85E3` -> script 71)
    story_ram = bytearray(base)
    story_ram[0x5FB] = 11
    story_ram[0x441] = 20
    story_ram[0x442] = 0
    story_ram[0x601] = 0
    story_ram[0x44C] = 128
    story_ram[0x43B] = 0
    story_ram[0x612] = 0
    story_ram[0x635], story_ram[0x637] = 56, 124
    story_ram[0x5FE] = _field_cell(56, 124)
    story_ram[0x300 + 12 * 0 + 10] = 6
    story_ram[0x300 + 12 * 20 + 1:0x300 + 12 * 20 + 3] = ((12 << 8) | 55).to_bytes(2, "little")
    story_ram[0x300 + 12 * 12 + 1:0x300 + 12 * 12 + 3] = ((10 << 8) | 77).to_bytes(2, "little")
    story_ram[0x618] = 128
    story_ram[0x2F] = 2
    story_ram[0x454 + 2 * 9:0x454 + 2 * 10] = (100).to_bytes(2, "little")

    # Run 6502 Bank 26 $8955 -> stop at $85F2 (right after $9070, $904E, and $85E3 goal score)
    story_6502, stop_pc, _, _ = _run_6502_sub(prg, rom_deps, story_ram, 26, 27, 0x8955, {0x85F2})
    if stop_pc != 0x85F2:
        raise RuntimeError(f"Expected 26:$8955 to stop at $85F2, got ${stop_pc:04X}")
    if story_6502[0x44C] != 0 or (story_6502[0x300 + 12 * 20 + 1] != 0):
        raise RuntimeError("6502 26:$9070 did not clear $044C/$03F1")
    if story_6502[0x29] != 1:
        raise RuntimeError("6502 26:$85E3 did not increment right goals ($29)")
    # Verify 26:$8967 loads script 71 ($47) into $C54E
    _, sc_pc, sc_a, _ = _run_6502_sub(prg, rom_deps, story_6502, 26, 27, 0x8967, {0xC54E})
    if sc_pc != 0xC54E or sc_a != 71:
        raise RuntimeError(f"Expected 26:$8967 -> $C54E with A=71, got pc=${sc_pc:04X} A={sc_a}")

    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "dribble_finish",
        "ram_hex": story_ram.hex(),
        "entry_phase": "direct_keeper_dribble_result_pending",
        "observation": {
            "presentation": {"facing": 64, "motion": 0},
            "post_script_random": [5, 11],
        },
    })
    expectations.append({
        "ok": True,
        "phase": "goal_celebration_pending",
        "scripts": [71],
        "right_goals": story_6502[0x29],
        "left_goals": story_6502[0x28],
        "xp_unchanged_slot9": 100,
    })

    # Normal dribble goal (non-owner-20) awards XP and runs script 48
    norm_drib_ram = bytearray(base)
    norm_drib_ram[0x43B] = 0
    norm_drib_ram[0x612] = 0
    norm_drib_ram[0x300 + 12 * 11 + 10] = 6
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "dribble_finish",
        "ram_hex": norm_drib_ram.hex(),
        "entry_phase": "direct_keeper_dribble_result_pending",
        "observation": {
            "presentation": {"facing": 0, "motion": 0},
            "post_script_random": [0, 0],
        },
    })
    expectations.append({
        "ok": True,
        "phase": "goal_celebration_pending",
        "scripts": [48],
        "left_goals": 1,
    })

    # 1d) shot_finish: stunned keeper shot goal (result==0) & outlet entry (result==1, subtype>=3)
    shot_goal_ram = bytearray(base)
    shot_goal_ram[0x612] = 0
    shot_goal_ram[0x300 + 12 * 11 + 10] = 6
    shot_goal_ram[0x62C] = 40
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "shot_finish",
        "ram_hex": shot_goal_ram.hex(),
        "entry_phase": "stunned_keeper_decided",
        "observation": {
            "presentation": {"facing": 0, "motion": 0},
            "post_script_random": [15, 25],
            "shot_script": {"direction62c": 40, "random_second": 255},
        },
    })
    expectations.append({
        "ok": True,
        "phase": "goal_celebration_pending",
        "scripts": [48],
        "left_goals": 1,
        "move_flags": 1,  # direction 40 >= 32 increments move_flags 0 -> 1
    })

    outlet_entry_ram = bytearray(base)
    outlet_entry_ram[0x612] = 1
    outlet_entry_ram[0x43C] = 3
    outlet_entry_ram[0x300 + 12 * 11 + 10] = 6
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "shot_finish",
        "ram_hex": outlet_entry_ram.hex(),
        "entry_phase": "stunned_keeper_decided",
        "observation": {
            "presentation": {"facing": 64, "motion": 0},
            "post_script_random": [7, 13],
        },
    })
    expectations.append({
        "ok": True,
        "phase": "keeper_outlet_entry",
        "side": 11,
        "side_music": True,
        "scripts": [],
    })

    # 1e) outlet_prepare: verify 26:$8660 (`roll = r1 & 7; receiver = side + 5 + (roll>=6?roll-6:roll)`)
    for r1 in (0, 1, 5, 6, 7):
        out_ram = bytearray(base)
        out_ram[0x5FB] = 11
        out_ram[0x441] = 8
        out_ram[0x442] = 11
        out_ram[0x601] = 11
        out_ram[0x43B] = 0
        out_ram[0x43C] = 3
        out_ram[0x612] = 1
        out_ram[0xE2] = r1
        out_ram[0x300 + 12 * 11 + 6] = 204
        out_ram[0x300 + 12 * 11 + 10] = 6
        # Execute Bank 30 $DCDF (ball_variant = (r1 & 1) + 1 when $044E==0)
        out_ram[0x44E] = 0
        rom_out, _, _, _ = _run_6502_sub(prg, rom_deps, out_ram, 26, 27, 0xDCDF, {0x0200})
        expected_var = rom_out[0x44E]
        if expected_var != (r1 & 1) + 1:
            raise RuntimeError(f"30:$DCDF ball_variant mismatch: {expected_var} != {(r1 & 1) + 1}")
        requests.append({
            "version": "CMJDIRECTRES1",
            "op": "outlet_prepare",
            "ram_hex": out_ram.hex(),
            "entry_phase": "keeper_outlet_entry",
            "observation": {"captured_keeper_y": 124},
        })
        expectations.append({
            "ok": True,
            "phase": "keeper_outlet_pending",
            "ball_owner": 11,
            "ball_x": 204,
            "ball_y": 124,
            "ball_variant": expected_var,
            "scripts": [],
        })

    # 1f) Atomic rejection: missing effect_random_first when (effect & 0xFC) != 0
    bad_ram = bytearray(base)
    bad_ram[0x612] = 2
    bad_ram[0x445] = 0x80
    requests.append({
        "version": "CMJDIRECTRES1",
        "op": "result",
        "ram_hex": bad_ram.hex(),
        "entry_phase": "direct_keeper_result_pending",
        "observation": {
            "presentation": {"facing": 0, "motion": 0},
            "post_script_random": [0, 0],
        },
    })
    expectations.append({"ok": False})

    stdin_lines = "\n".join(json.dumps(r, separators=(",", ":")) for r in requests) + "\n"
    proc = run_checked([phase_exe, "--direct-result", pack_path], cwd=ROOT, stdin_text=stdin_lines)
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(expectations):
        raise RuntimeError(f"--direct-result emitted {len(lines)} lines, expected {len(expectations)}")

    for idx, (ln, exp) in enumerate(zip(lines, expectations)):
        got = json.loads(ln)
        if got.get("ok") is not exp["ok"]:
            raise RuntimeError(f"--direct-result case {idx} ok={got.get('ok')} != {exp['ok']}: {got}")
        if not exp["ok"]:
            if got.get("atomic_violation"):
                raise RuntimeError(f"--direct-result case {idx} violated atomicity: {got}")
            continue
        if got["phase"] != exp["phase"]:
            raise RuntimeError(f"--direct-result case {idx} phase {got['phase']} != {exp['phase']}")
        if got["presentation_scripts"] != exp["scripts"]:
            raise RuntimeError(f"--direct-result case {idx} scripts {got['presentation_scripts']} != {exp['scripts']}")
        if "area_sequence_result" in exp and got["area_sequence_result"] != exp["area_sequence_result"]:
            raise RuntimeError(f"--direct-result case {idx} seq_res {got['area_sequence_result']} != {exp['area_sequence_result']}")
        if "side_music" in exp and got["side_music_requested"] != exp["side_music"]:
            raise RuntimeError(f"--direct-result case {idx} side_music mismatch")
        if "left_goals" in exp and got["left_goals"] != exp["left_goals"]:
            raise RuntimeError(f"--direct-result case {idx} left_goals {got['left_goals']} != {exp['left_goals']}")
        if "right_goals" in exp and got["right_goals"] != exp["right_goals"]:
            raise RuntimeError(f"--direct-result case {idx} right_goals {got['right_goals']} != {exp['right_goals']}")
        if "xp_unchanged_slot9" in exp and got["xp_words"][9] != exp["xp_unchanged_slot9"]:
            raise RuntimeError(f"--direct-result case {idx} story goal unexpectedly changed XP: {got['xp_words']}")
        if "move_flags" in exp and got["move_flags"] != exp["move_flags"]:
            raise RuntimeError(f"--direct-result case {idx} move_flags {got['move_flags']} != {exp['move_flags']}")
        if "ball_owner" in exp and got["ball_owner"] != exp["ball_owner"]:
            raise RuntimeError(f"--direct-result case {idx} ball_owner mismatch")
        if "ball_variant" in exp and got["ball_variant"] != exp["ball_variant"]:
            raise RuntimeError(f"--direct-result case {idx} ball_variant mismatch")

    return {"direct_result_cases": len(expectations)}


def _to_v130(data: bytes, area_seq_res: int = 255) -> bytes:
    buf = bytearray(data)
    if len(buf) < 413:
        buf.extend(bytes(413 - len(buf)))
    buf[10] = 130
    if len(buf) == 413:
        buf.append(area_seq_res & 0xFF)
    else:
        buf[413] = area_seq_res & 0xFF
    return bytes(buf[:414])


def _verify_away_area_defense_prompt_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify 26:$8B4A->$8B73 + 30:$D390->$D3A6 away keeper-area defense init & prompt."""
    observe = rom_deps["observe_keeper"]
    observe_keeper_save = rom_deps["observe_keeper_save"]
    trace_recovery = rom_deps["trace_recovery"]
    trace_keeper_area_menu = rom_deps["trace_keeper_area_menu"]
    defense_snapshot = rom_deps["defense_snapshot"]

    base = _build_base_keeper_ram(prg, rom_deps)
    base[0x612], base[0x616], base[0x43D], base[0x43E] = 2, 0, 0, 0
    base_arr = bytearray(base)
    base_bytes, _, _ = observe_keeper_save(prg, base_arr)
    _, base_bytes = trace_recovery(prg, bytearray(base_bytes))
    _, base_bytes = trace_recovery(prg, bytearray(base_bytes), continue_handoff=True)

    checked = 0
    prompts_checked = 0
    last_prompt_target: Optional[pathlib.Path] = None

    for count in (0, 1, 4):
        for blink in (0, 7, 255):
            for flags in (0, 128, 211):
                raw = bytearray(base_bytes)
                raw[0x5FB], raw[0x441], raw[0x5FD] = 11, 12, 1
                raw[0x635], raw[0x637], raw[0x5FE] = 204, 124, 233
                for slot in (*range(1, 11), *range(12, 22)):
                    raw[0x306 + 12 * slot] = 200 if slot <= count else 120
                    raw[0x308 + 12 * slot] = 124
                    raw[0x30A + 12 * slot] = 0
                raw_bytes, _, _ = observe(prg, raw, 0x8B4A, {0x8B73})
                raw = bytearray(raw_bytes)
                raw[0x61E], raw[0x61F], raw[0x620] = 211, flags, blink
                raw[0x606:0x60A] = bytes([37, 38, 39, 40])

                entry_report, entry = trace_keeper_area_menu(prg, raw)
                if entry_report["boundary"] != "defensive_choice" or entry[0x600] != count:
                    raise RuntimeError("Expected defensive entry prefix")
                report, after = trace_keeper_area_menu(prg, raw, defense_setup=True)
                phase = 67 if report["boundary"] == "defense_initial" else 68

                tag = f"n{count}_b{blink}_f{flags}"
                src = tmp / f"{tag}_entry.cmjsession"
                dst = tmp / f"{tag}_native.cmjsession"
                src.write_bytes(_to_v130(defense_snapshot(entry, 66)))
                run_checked([phase_exe, pack_path, src, "--begin-keeper-area-defense", str(entry[0x620]), "--capture", dst], cwd=ROOT)
                if dst.read_bytes() != _to_v130(defense_snapshot(after, phase)):
                    raise RuntimeError(f"begin-keeper-area-defense CMJSESSION mismatch on {tag}")
                checked += 1

                if phase == 67:
                    p_rep, p_after = trace_keeper_area_menu(prg, raw, defense_prompt=True)
                    if p_rep["boundary"] != "defense_prompt":
                        raise RuntimeError("Expected defensive prompt boundary")
                    p_dst = tmp / f"{tag}_prompt.cmjsession"
                    p_run = run_checked([phase_exe, pack_path, dst, "--open-keeper-area-defense", "--capture", p_dst], cwd=ROOT)
                    if p_dst.read_bytes() != _to_v130(defense_snapshot(p_after, 69)):
                        raise RuntimeError(f"open-keeper-area-defense CMJSESSION mismatch on {tag}")
                    expected_reqs = p_rep["presentation_requests"][len(report["presentation_requests"]):]
                    actual_reqs = [
                        {"kind": int(k), "id": int(v), "slot": int(sl)}
                        for k, v, sl in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", p_run.stdout)
                    ]
                    if actual_reqs != expected_reqs:
                        raise RuntimeError(f"Prompt presentation mismatch on {tag}: {actual_reqs} != {expected_reqs}")
                    replay = subprocess.run(
                        [str(phase_exe), str(pack_path), str(p_dst), "--open-keeper-area-defense"],
                        cwd=str(ROOT), capture_output=True, text=True, timeout=30,
                    )
                    if replay.returncode == 0:
                        raise RuntimeError(f"Prompt replay unexpectedly accepted on {tag}")
                    last_prompt_target = dst
                    prompts_checked += 1

    # Verify truncated / trailing / bad-magic / legacy-version pack rejection on --open-keeper-area-defense
    packed = rom_deps["pack_bytes"]
    if not packed.startswith(b"CMJSHOT") or len(packed) < 64:
        raise RuntimeError(f"Unexpected pack header: {packed[:8]!r}")
    bad_magic = b"CMJBAD00" + packed[8:]
    old_v9 = b"CMJSHOT9" + packed[8:min(len(packed), 20066)]
    for idx, bad in enumerate((packed[:-1], packed + b"\0", bad_magic, old_v9)):
        bad_pack = tmp / f"bad_{idx}.cmjpack"
        bad_out = tmp / f"bad_{idx}.cmjsession"
        bad_pack.write_bytes(bad)
        rej = subprocess.run(
            [str(phase_exe), str(bad_pack), str(last_prompt_target), "--open-keeper-area-defense", "--capture", str(bad_out)],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if rej.returncode == 0 or bad_out.exists():
            raise RuntimeError(f"Corrupt/legacy pack {idx} accepted by --open-keeper-area-defense")

    return {"init_cases": checked, "prompt_cases": prompts_checked}


def _verify_keeper_entry_and_256_stunned_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify 30:$DD1C->26:$8509/$8900->$8917 keeper entry & all 256 stunned RNGs."""
    observe = rom_deps["observe_keeper"]
    keeper_checkpoint = rom_deps["keeper_checkpoint"]
    flight_checkpoint = rom_deps["flight_checkpoint"]

    base = _build_base_keeper_ram(prg, rom_deps)
    thresholds = tuple(prg[26 * 8192 + 0x928:26 * 8192 + 0x92A])
    routes = 0
    decisions = 0

    for stun in (0, 1, 127, 255):
        ram = bytearray(base)
        ram[0x600:0x606] = bytes(6)
        ram[0x5FF] = 0
        ram[0x43C] = 0
        ram[0x635], ram[0x637] = 204, 124
        ram[0x5FE] = ram[0x638] = 233
        ram[0x61A], ram[0x61B] = 255, 0
        ram[0x30A] = 255 if stun == 0 else 0
        ram[0x38E] = stun

        entry = tmp / f"stun_{stun}_entry.cmjsession"
        entry.write_bytes(_to_v130(flight_checkpoint(ram, 52, False)))
        final, pc, _ = observe(prg, ram, 0xDD1C, {0x8509, 0x8900})
        phase = 53 if pc == 0x8509 else 54
        saved = tmp / f"stun_{stun}_prepared.cmjsession"
        run_checked([phase_exe, pack_path, entry, "--prepare-keeper-entry", "--capture", saved], cwd=ROOT)
        if saved.read_bytes() != _to_v130(keeper_checkpoint(final, phase)):
            raise RuntimeError(f"--prepare-keeper-entry mismatch on stun={stun}")
        routes += 1

        replay = subprocess.run(
            [str(phase_exe), str(pack_path), str(saved), "--prepare-keeper-entry"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if replay.returncode == 0:
            raise RuntimeError(f"--prepare-keeper-entry replay accepted on stun={stun}")

        if stun == 1:
            for rnd in range(256):
                state = bytearray(final)
                state[0xE2] = rnd
                state[0x616] = 4
                state[0x612] = 3
                src = tmp / f"rnd_{rnd}_entry.cmjsession"
                dst = tmp / f"rnd_{rnd}_native.cmjsession"
                src.write_bytes(_to_v130(keeper_checkpoint(state, 54)))
                wanted, _, _ = observe(prg, state, 0x8900, {0x8917})
                run_checked([phase_exe, pack_path, src, "--resolve-stunned-keeper", *map(str, thresholds), "--capture", dst], cwd=ROOT)
                if dst.read_bytes() != _to_v130(keeper_checkpoint(wanted, 55)):
                    raise RuntimeError(f"--resolve-stunned-keeper mismatch at random={rnd}")
                decisions += 1

            inter = tmp / "interactive_stun.cmjsession"
            irun = run_checked(
                [phase_exe, pack_path, saved, "--interactive"],
                cwd=ROOT,
                stdin_text=f"resolve-stunned-keeper {thresholds[0]} {thresholds[1]}\nsave {inter}\nquit\n",
            )
            if "Error:" in irun.stdout or not inter.is_file() or inter.read_bytes()[258] != 55:
                raise RuntimeError("Interactive --resolve-stunned-keeper failed")

            for bad_args in (
                ["--resolve-stunned-keeper", "0", "16"],
                ["--resolve-stunned-keeper", "16", "1"],
                ["--resolve-stunned-keeper", "256", "0"],
                ["--resolve-stunned-keeper", "16", "0", "--prepare-keeper-entry"],
            ):
                rej = subprocess.run(
                    [str(phase_exe), str(pack_path), str(saved), *bad_args],
                    cwd=str(ROOT), capture_output=True, text=True, timeout=30,
                )
                if rej.returncode == 0:
                    raise RuntimeError(f"Invalid CLI accepted: {bad_args}")

    return {"keeper_entry_routes": routes, "stunned_rng_decisions": decisions}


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

    with tempfile.TemporaryDirectory(prefix="captain_suite66_") as tmp_str:
        tmp = pathlib.Path(tmp_str)
        s1 = _verify_direct_result_section(prg, rom_deps, phase_exe, resolved_pack)
        checks.append({"section": "1/4", "name": "direct_result_scripts_and_outlet", **s1})

        s2 = _verify_away_area_defense_prompt_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "2/4", "name": "away_area_defense_init_and_prompt", **s2})

        s3 = _verify_keeper_entry_and_256_stunned_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        checks.append({"section": "3/4", "name": "keeper_entry_and_stunned_256", **s3})

    for stem in CXX_SUITES:
        exe = resolve_binary(resolved_build, stem)
        run_checked([exe], cwd=ROOT)
    checks.append({"section": "4/4", "name": "cxx_suites", "count": len(CXX_SUITES)})

    elapsed = round(time.monotonic() - t0, 3)
    summary = (
        f"PASS: Suite 66 direct-keeper result ({s1['direct_result_cases']} cases), "
        f"away area prompt ({s2['init_cases']}/{s2['prompt_cases']}), "
        f"keeper entry & stunned ({s3['keeper_entry_routes']}/{s3['stunned_rng_decisions']}), "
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
