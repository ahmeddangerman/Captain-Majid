#!/usr/bin/env python3
"""Suite 81: Goal-foul duel, foul-wall attenuation & scored-goal restart 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/goal_foul_session.cpp
  - engine/src/foul_wall_session.cpp
  - engine/src/goal_session.cpp
  - engine/src/goal_foul_content.cpp
  - engine/src/boundary_restart_content.cpp
against controlled Japanese NES 6502 ROM executions via `--goal-foul-wall-batch`:
  1. [1/4] `goal_foul_session` (`choose_goal_foul_actions` `28:$84FF`,
     `prepare_goal_foul_attack` `26:$8F72`, `prepare_goal_foul_keeper` `28:$828F`
     zero energy debit, and `compare_goal_foul` `26:$9529` score/critical/result0..2)
     + atomic out-of-range rejections.
  2. [2/4] `foul_wall_session` (`select_foul_wall_defender` `first & 3` with `3->0`
     alias, `prepare_foul_wall` `26:$8AB0/$8148` temporary `+2/+3` levels + byte
     wrap, and `compare_foul_wall` `26:$8B1D` owning A10 thresholds, style=0..255
     bypass, weakened carry) + atomic rejections.
  3. [3/4] `goal_session` (`prepare_session_scored_goal` `26:$85AC->$85F0` across
     normal, stunned, goal_foul + away `special_flags & 128` clear, score wrap;
     and `continue_prepared_goal_restart` `26:$85BF->$85DD` side flip, keeper
     clear, `restart_options` handoff) + atomic baseline/ball_mode rejections.
  4. [4/4] 5 C++ unit suites (`goal-foul-session-tests`, `foul-wall-session-tests`,
     `goal-session-tests`, `goal-foul-content-tests`,
     `boundary-foul-wall-content-tests`).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import random
import subprocess
import sys
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

SUITE_NUMBER = 81
SUITE_NAME = "goal_foul_wall_and_scored_goal"
CPP_SUITES = (
    "goal-foul-session-tests",
    "foul-wall-session-tests",
    "goal-session-tests",
    "goal-foul-content-tests",
    "boundary-foul-wall-content-tests",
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


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--goal-foul-wall-batch", str(pack_path)],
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


def _run_6502_call(
    prg: bytes,
    deps: Dict[str, Any],
    bank6: int,
    pc_start: int,
    ram: bytearray,
    *,
    a_in: int = 0,
    stop_pc: int = 0x0200,
    max_steps: int = 15000,
) -> Tuple[Any, Dict[str, Any]]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, bank6, bank6 + 1
    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.registers[6:8] = [bank6, bank6 + 1]
    m.select = 7
    c = MPU(memory=m)
    c.pc, c.sp, c.p, c.a = pc_start, 0xFD, c.UNUSED, a_in & 0xFF
    metrics: Dict[str, Any] = {}
    for _ in range(max_steps):
        if c.pc == stop_pc:
            return m, metrics
        bank = m.bank_at(c.pc)
        if bank == 28:
            if c.pc in (0x8050, 0x8062):
                metrics["eff"] = c.a
            elif c.pc == 0x80AD:
                metrics["prof"] = c.a
            elif c.pc == 0x81C2:
                metrics["asel"] = c.x
            elif c.pc == 0x829F:
                metrics["ksel"] = c.x
            elif c.pc == 0x8284:
                metrics["idx"] = c.a
        elif bank == 26:
            if c.pc == 0x8F7A:
                metrics["base"] = int(m[0x32]) | (int(m[0x33]) << 8)
                metrics["eff_move"] = int(m[0x444])
                metrics["cost"] = int(m[0x43F]) | (int(m[0x440]) << 8)
                metrics["mflags"] = int(m[0x443])
            elif c.pc == 0x8F9A:
                owner = int(m[0x441])
                metrics["estam"] = int(m[0x301 + 12 * owner]) | (int(m[0x302 + 12 * owner]) << 8)
                metrics["ecost"] = int(m[0x43F]) | (int(m[0x440]) << 8)
                metrics["weak"] = (int(m[0x3A]) & 128) != 0
                metrics["carry"] = (c.p & 1) != 0
            elif c.pc == 0x9536:
                metrics["score"] = int(c.a)
            elif c.pc == 0x8AF0:
                metrics["wall_atk_pw"] = int(m[0x61C]) | (int(m[0x61D]) << 8)
                metrics["wall_def_base_prep"] = int(m[0x32]) | (int(m[0x33]) << 8)
            elif c.pc == 0x8148:
                metrics["wall_def_base_cmp"] = int(m[0x32]) | (int(m[0x33]) << 8)
        if c.pc < 0x8000:
            raise RuntimeError(f"Unexpected 6502 PC ${c.pc:04X} (bank {bank})")
        m.instruction = (bank, c.pc)
        c.step()
        m.instruction = None
    raise RuntimeError(f"6502 call {bank6}:${pc_start:04X} exceeded {max_steps} steps at ${c.pc:04X}")


def _verify_goal_foul_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify goal_foul_session vs 6502 28:$84FF, 26:$8F72, 28:$828F, 26:$9529."""
    rng = random.Random(0x819529)
    reqs: List[Dict[str, Any]] = []
    wants: List[Dict[str, Any]] = []

    # 1a) choose_goal_foul_actions (28:$84FF)
    for side in (0, 11):
        for human in (7, 8, 9):
            for r1, r2 in (
                (0, 0), (1, 0), (79, 0), (80, 0), (100, 0), (179, 0), (180, 0),
                (199, 0), (200, 0), (255, 1), (255, 255), (0, 248), (64, 128), (30, 0), (31, 0),
            ):
                ram = bytearray(2048)
                ram[0x5FB], ram[0xE2], ram[0xE3], ram[0x43B], ram[0x43D] = side, r1, r2, human, human
                m, _ = _run_6502_call(prg, deps, 28, 0x84FF, ram)
                reqs.append({
                    "version": "CMJGFW1", "op": "choose_goal_foul",
                    "side": side, "human_action": human, "first": r1, "second": r2,
                })
                wants.append({"ok": True, "attack": int(m[0x43B]), "defense": int(m[0x43D])})

    # 1b) prepare_goal_foul_attack (26:$8F72)
    atk_profiles = ((1, 0, 0), (7, 127, 1), (23, 144, 1), (32, 0, 1), (34, 255, 1), (35, 128, 35), (64, 128, 64))
    for side in (0, 11):
        ident = 2 if side == 0 else 19
        rec = 0x300 + 12 * ident
        for typ, fl, alt in atk_profiles:
            for lv in (0, 15, 63, 128, 255):
                for act in (7, 8, 9):
                    r1, r2 = rng.randrange(256), rng.randrange(256)
                    ram = bytearray(2048)
                    ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = typ, fl, alt, lv
                    ram[0x5FB], ram[0x441], ram[0x43B], ram[0xE2], ram[0xE3] = side, ident, act, r1, r2
                    m, p = _run_6502_call(prg, deps, 26, 0x8F72, ram)
                    reqs.append({
                        "version": "CMJGFW1", "op": "prepare_goal_foul_attack",
                        "player_id": ident, "player_type": typ, "stamina": fl | (alt << 8),
                        "level": lv, "side": side, "action": act, "first": r1, "second": r2,
                    })
                    wants.append({
                        "ok": True,
                        "effective_type": p["eff"], "profile_id": p["prof"],
                        "skill_selector": p["asel"], "skill_index": p["idx"],
                        "base_strength": p["base"], "move_effect": p["eff_move"],
                        "stamina_cost": p["cost"], "energy_stamina": p["estam"],
                        "energy_cost": p["ecost"], "weakened": p["weak"],
                        "carry": p["carry"] if side == 0 else False,
                        "move_flags": p["mflags"],
                        "power": int(m[0x61C]) | (int(m[0x61D]) << 8),
                        "subtype": int(m[0x43C]),
                    })

    # 1c) prepare_goal_foul_keeper (28:$828F)
    gk_profiles = ((1, 0, 0), (7, 127, 1), (23, 144, 1), (35, 128, 35), (64, 128, 64))
    for side in (0, 11):
        ident = side ^ 11
        rec = 0x300 + 12 * ident
        for typ, fl, alt in gk_profiles:
            for lv in (0, 15, 63, 128, 255):
                for act in (7, 8, 9):
                    ram = bytearray(2048)
                    ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = typ, fl, alt, lv
                    ram[0x5FB], ram[0x43D] = side, act
                    m, p = _run_6502_call(prg, deps, 28, 0x828F, ram)
                    if (int(m[rec + 1]) | (int(m[rec + 2]) << 8)) != (fl | (alt << 8)):
                        raise RuntimeError("28:$828F goal-foul keeper debited stamina")
                    reqs.append({
                        "version": "CMJGFW1", "op": "prepare_goal_foul_keeper",
                        "player_id": ident, "player_type": typ, "stamina": fl | (alt << 8),
                        "level": lv, "side": side, "action": act,
                    })
                    wants.append({
                        "ok": True,
                        "skill_selector": p["ksel"], "skill_index": p["idx"],
                        "base_strength": int(m[0x32]) | (int(m[0x33]) << 8),
                        "move_effect": int(m[0x445]),
                        "stamina_cost": int(m[0x43F]) | (int(m[0x440]) << 8),
                    })

    # 1d) compare_goal_foul (26:$9529)
    cmp_count = 0
    for power in (0, 11, 128, 341, 342, 1024, 65535):
        for keeper in (1, 32, 128, 255):
            for side in (0, 11):
                for atk_act in (7, 8, 9):
                    for def_act in (7, 8, 9):
                        r1, r2 = (
                            (30, 248) if (atk_act + def_act) % 3 == 0
                            else (31, 0) if (atk_act + def_act) % 3 == 1
                            else (0, 248)
                        )
                        timer, pen, dist = ((37, 5, 9), (10, 7, 20), (255, 255, 0))[(power + keeper) % 3]
                        ram = bytearray(2048)
                        ram[0x5FB], ram[0x43B], ram[0x43D], ram[0xE2], ram[0xE3] = side, atk_act, def_act, r1, r2
                        ram[0x621], ram[0x62B], ram[0x612] = 5, dist, 254
                        rec = 0x300 + 12 * (side ^ 11)
                        ram[rec + 5], ram[rec + 7] = timer, pen
                        ram[0x32], ram[0x33] = keeper & 0xFF, keeper >> 8
                        ram[0x61C], ram[0x61D] = power & 0xFF, power >> 8
                        m, p = _run_6502_call(prg, deps, 26, 0x9529, ram)
                        reqs.append({
                            "version": "CMJGFW1", "op": "compare_goal_foul",
                            "attack_power": power, "keeper_power": keeper, "side": side,
                            "attack_action": atk_act, "defense_action": def_act,
                            "first": r1, "second": r2,
                            "keeper_timer": timer, "keeper_penalty": pen, "retained_distance": dist,
                        })
                        wants.append({
                            "ok": True,
                            "keeper_power": int(m[0x32]) | (int(m[0x33]) << 8),
                            "strength": int(m[0x71]),
                            "subtype": int(m[0x43E]),
                            "score": p["score"],
                            "result": int(m[0x612]),
                            "critical": (int(m[0x43E]) & 128) != 0,
                        })
                        cmp_count += 1

    # 1e) Rejections
    neg_reqs = [
        {"version": "CMJGFW1", "op": "choose_goal_foul", "side": 1, "human_action": 7, "first": 0, "second": 0},
        {"version": "CMJGFW1", "op": "choose_goal_foul", "side": 0, "human_action": 6, "first": 0, "second": 0},
        {"version": "CMJGFW1", "op": "compare_goal_foul", "attack_power": 1, "keeper_power": 256,
         "side": 0, "attack_action": 7, "defense_action": 7, "first": 0, "second": 0,
         "keeper_timer": 0, "keeper_penalty": 0, "retained_distance": 0},
    ]

    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    for idx, (want, got) in enumerate(zip(wants, resps[:len(wants)])):
        if got != want:
            raise RuntimeError(f"goal_foul case {idx} ({reqs[idx]}) mismatch: ROM={want} vs C++={got}")
    for idx, got in enumerate(resps[len(wants):]):
        if got.get("ok"):
            raise RuntimeError(f"goal_foul negative case {idx} unexpectedly succeeded: {got}")

    return {
        "choose_cases": 90,
        "attack_cases": 210,
        "keeper_cases": 150,
        "compare_cases": cmp_count,
        "negative_rejections": len(neg_reqs),
    }


def _verify_foul_wall_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify foul_wall_session vs 6502 26:$8AB0..$8B1D (+2/+3 levels, thresholds, style)."""
    rng = random.Random(0x818AB0)
    reqs: List[Dict[str, Any]] = []
    wants: List[Dict[str, Any]] = []

    # 2a) select_foul_wall_defender across side=(0,11) and first=0..15 (including 3->0 alias)
    for side in (0, 11):
        for r1 in range(16):
            slot = 0 if (r1 & 3) == 3 else (r1 & 3)
            wall_id = (side ^ 11) + 3 + slot
            reqs.append({"version": "CMJGFW1", "op": "select_foul_wall", "side": side, "first": r1})
            wants.append({"ok": True, "defender": wall_id})

    # 2b) prepare_foul_wall & compare_foul_wall against 6502 26:$8AB0..$8B1D
    cases: List[Tuple[int, int, int, int, int, int, int, int, int, int, int]] = [
        (0, 9, 9, 400, 10, 5, 200, 8, 0, 180, 0),
        (0, 9, 9, 400, 10, 5, 200, 8, 1, 180, 0),
        (0, 9, 9, 400, 10, 5, 200, 8, 2, 180, 0),
        (0, 9, 9, 400, 10, 5, 200, 8, 3, 180, 0),
        (11, 15, 2, 300, 10, 6, 250, 8, 0, 180, 0),
        (11, 15, 2, 300, 10, 6, 250, 8, 3, 180, 0),
        (0, 4, 2, 20, 254, 5, 200, 253, 5, 240, 0),
        (0, 10, 1, 400, 12, 5, 200, 10, 249, 250, 1),
        (11, 18, 4, 300, 20, 7, 400, 20, 0, 248, 0),
    ]
    for _ in range(35):
        side = rng.choice((0, 11))
        aid = rng.randint(1, 10) if side == 0 else rng.randint(12, 21)
        cases.append((
            side, aid, rng.randint(1, 30), rng.choice((10, 79, 80, 300, 600)), rng.randint(0, 31),
            rng.randint(1, 30), rng.choice((50, 200, 400)), rng.randint(0, 31),
            rng.randrange(256), rng.randrange(256), rng.choice((0, 0, 0, 2)),
        ))

    wall_pairs: List[Tuple[Dict[str, Any], int, int, int, int, int, int, int]] = []
    for side, aid, atype, astam, alv, wtype, wstam, wlv, r1, r2, style in cases:
        slot = 0 if (r1 & 3) == 3 else (r1 & 3)
        wall_id = (side ^ 11) + 3 + slot
        ram = bytearray(2048)
        ram[0x5FB], ram[0x441], ram[0x612] = side, aid, style
        ram[0xE2], ram[0xE3] = r1, r2
        ba, bw = 0x300 + 12 * aid, 0x300 + 12 * wall_id
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 255, astam >> 8, alv
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 255, wstam >> 8, wlv
        m, p = _run_6502_call(prg, deps, 26, 0x8AB0, ram, stop_pc=0x8B1D)
        atk_pw = p["wall_atk_pw"]
        def_base_prep = p["wall_def_base_prep"]
        def_base_cmp = p["wall_def_base_cmp"]
        atk_stam_after = int(m[ba + 1]) | (int(m[ba + 2]) << 8)
        atk_weak = (int(m[0x3A]) & 128) != 0
        res_code = 0 if style != 0 else int(m[0x612])
        cmp_loss = int(m[0x619])
        diff16 = (atk_pw + 65536 - cmp_loss) & 0xFFFF
        rem_pw = 0 if (diff16 & 0x8000) else diff16

        reqs.append({
            "version": "CMJGFW1", "op": "prepare_foul_wall",
            "actor": [aid, atype, astam, alv],
            "wall": [wall_id, wtype, wstam, wlv],
            "side": side, "first": r1, "second": r2,
        })
        wants.append({
            "ok": True,
            "attack_power": atk_pw,
            "attack_stamina": atk_stam_after,
            "weakened": atk_weak,
            "defense_base_strength": def_base_prep,
        })
        wall_pairs.append((
            {
                "version": "CMJGFW1", "op": "compare_foul_wall",
                "attack_power": atk_pw, "defender_power": def_base_prep,
                "side": side, "first": r1, "second": r2,
                "style": style, "weakened": atk_weak,
            },
            atk_pw, def_base_cmp, cmp_loss, res_code,
            int(m[0x71]), int(m[0x43E]), (int(m[0x43E]) & 128) != 0,
        ))

    for cmp_req, atk_pw, def_base, cmp_loss, res_code, cstr, csub, cspec in wall_pairs:
        reqs.append(cmp_req)
        wants.append({
            "ok": True,
            "defender_power": def_base,
            "strength": cstr,
            "loss": cmp_loss,
            "result_code": res_code,
            "incoming_power": atk_pw,
            "subtype": csub,
            "special": cspec,
        })

    neg_reqs = [
        {"version": "CMJGFW1", "op": "select_foul_wall", "side": 1, "first": 0},
        {"version": "CMJGFW1", "op": "prepare_foul_wall",
         "actor": [2, 1, 200, 4], "wall": [15, 1, 200, 4], "side": 0, "first": 0, "second": 0},
        {"version": "CMJGFW1", "op": "compare_foul_wall",
         "attack_power": 1, "defender_power": 256, "side": 0, "first": 0, "second": 0,
         "style": 0, "weakened": False},
    ]

    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    for idx, (want, got) in enumerate(zip(wants, resps[:len(wants)])):
        for k, v in want.items():
            if got.get(k) != v:
                raise RuntimeError(f"foul_wall case {idx} key {k} mismatch: ROM={v} vs C++={got.get(k)} ({got})")
    for idx, got in enumerate(resps[len(wants):]):
        if got.get("ok"):
            raise RuntimeError(f"foul_wall negative case {idx} unexpectedly succeeded: {got}")

    return {
        "selector_cases": 32,
        "wall_duels": len(cases),
        "negative_rejections": len(neg_reqs),
    }


def _build_base_goal_ram() -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 0, 0, 0, 3
    ram[0x28], ram[0x29], ram[0x629] = 0, 0, 0
    ram[0x5F7:0x5F9] = (448).to_bytes(2, "little")
    ram[0x5FB] = 0
    ram[0x441] = 2
    ram[0x442] = 11
    ram[0x5FD] = 1
    ram[0x635], ram[0x637] = 204, 124
    ram[0x5FE] = 233
    ram[0x600] = 1
    ram[0x601] = 11
    ram[0x61A], ram[0x61B] = 255, 0
    ram[0x62B] = 18
    for idx in range(22):
        rec = 0x300 + 12 * idx
        ram[rec] = 33 if idx == 0 else (34 if idx == 11 else 1)
        ram[rec + 1:rec + 3] = (400).to_bytes(2, "little")
        ram[rec + 3] = 5
    return ram


def _verify_goal_session_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify goal_session (`prepare_session_scored_goal`, `continue_prepared_goal_restart`)
    against 6502 `26:$85AC->$85F0`, `26:$85BF->$85DD`, and away goal-foul `44B` clear."""
    base = _build_base_goal_ram()
    goal_cases = 0
    restart_cases = 0

    # 3a) Normal + stunned keeper_decided -> goal_celebration_pending -> goal_kickoff_pending
    for stunned in (0, 1):
        for code, subtype in ((0, 0), (0, 3), (1, 0), (1, 128)):
            for left, right, ko in ((0, 0, 0), (255, 4, 2)):
                ram = bytearray(base)
                ram[0x612], ram[0x43C], ram[0x600] = code, subtype, 0 if stunned else 1
                ram[0x601] = 0 if stunned else 11
                ram[0x38E] = stunned
                ram[0x389], ram[0x38A], ram[0x38B] = 42, 9, 50
                ram[0x28], ram[0x29], ram[0x629] = left, right, ko
                ram[0x634:0x638] = ((204 << 8) | 0).to_bytes(2, "little") + ((124 << 8) | 0).to_bytes(2, "little")

                # Execute 6502 26:$85AC->$85F0 (scored goal XP + score byte)
                ram_sg = bytearray(ram)
                ram_sg[0x22], ram_sg[0x23], ram_sg[0x24], ram_sg[0x25] = 0, 7, 26, 27
                m_sg, _ = _run_6502_call(prg, deps, 26, 0x85AC, ram_sg, stop_pc=0x85F0)
                rom_left = int(m_sg[0x28])
                rom_right = int(m_sg[0x29])
                rom_xp0 = int(m_sg[0x454]) | (int(m_sg[0x455]) << 8)

                sg_req = {
                    "version": "CMJGFW1", "op": "prepare_scored_goal",
                    "ram_hex": bytes(ram).hex(),
                    "entry_phase": 55 if stunned else 56,
                    "ram_options": {
                        "omit_area_contact": True, "omit_keeper_menu_action": True,
                        "omit_lifecycle": True, "omit_physical_ball_distance62b": True,
                        "omit_human_defense_choices": True,
                        "clear_special_move_context": True,
                        "shot_flight": [18, 233, 255, False],
                        "ball_trajectory": [204 << 8, 124 << 8, 256, 0, 0, 0],
                    },
                    "keeper_decision": [0, code, 0, 0, 0],
                    "score": [left, right, ko],
                    "baseline": [left, right, ko],
                }
                sg_resp = _run_batch(phase_exe, pack_path, [sg_req])[0]
                if (
                    not sg_resp["ok"]
                    or sg_resp["phase"] != 59
                    or sg_resp["left_goals"] != rom_left
                    or sg_resp["right_goals"] != rom_right
                    or sg_resp["xp0"] != rom_xp0
                ):
                    raise RuntimeError(
                        f"prepare_scored_goal mismatch (stun={stunned}, code={code}, left={left}): "
                        f"ROM=({rom_left},{rom_right},{rom_xp0}) vs C++={sg_resp}"
                    )
                goal_cases += 1

                # Execute 6502 26:$85BF->$85DD (post-goal restart cleanup)
                ram_pg = bytearray(m_sg.ram[:2048])
                ram_pg[0x63E] = 0
                m_pg, _ = _run_6502_call(prg, deps, 26, 0x85BF, ram_pg, stop_pc=0x85DD)
                pg_req = {
                    "version": "CMJGFW1", "op": "continue_goal_restart",
                    "session_hex": sg_resp["session_hex"],
                }
                pg_resp = _run_batch(phase_exe, pack_path, [pg_req])[0]
                if (
                    not pg_resp["ok"]
                    or pg_resp["phase"] != 60
                    or pg_resp["side"] != int(m_pg[0x5FB])
                    or pg_resp["kickoff"] != int(m_pg[0x629])
                    or pg_resp["keeper_timer"] != int(m_pg[0x389])
                    or pg_resp["keeper_stun"] != int(m_pg[0x38E])
                    or pg_resp["shot_flight_present"]
                ):
                    raise RuntimeError(f"continue_goal_restart mismatch: C++={pg_resp}")
                restart_cases += 1

    # 3b) Away goal_foul scored goal clears special_flags(44B) & away defense tactic & away stamina low bytes
    ram_gf = bytearray(base)
    ram_gf[0x5FB] = 11
    ram_gf[0x441] = 15
    ram_gf[0x44B] = 128
    ram_gf[0x2F] = 2
    ram_gf[0x621] = 5
    ram_gf[0x43B] = 7
    ram_gf[0x43D] = 8
    ram_gf[0x43E] = 0
    ram_gf[0x612] = 0
    ram_gf[0x616] = 1
    ram_gf[0x635], ram_gf[0x637] = 60, 124
    ram_gf[0x5FE] = 17
    for i in range(12, 22):
        ram_gf[0x300 + 12 * i + 1] = 0x77
        ram_gf[0x300 + 12 * i + 2] = 0x02
    ram_gf[0x28], ram_gf[0x29], ram_gf[0x629] = 1, 2, 0
    gf_sg_req = {
        "version": "CMJGFW1", "op": "prepare_scored_goal",
        "ram_hex": bytes(ram_gf).hex(),
        "entry_phase": 582,  # restart_foul_result_ready
        "ram_options": {
            "omit_area_contact": False, "omit_keeper_menu_action": False,
            "omit_human_defense_choices": True,
            "clear_special_move_context": True,
        },
        "boundary_restart": {"caller": "goal_foul", "foul_formation": 5, "cursor624": 4, "retained_distance62b": 2},
        "area_sequence_result": 0,
        "score": [1, 2, 0],
        "baseline": [1, 2, 0],
    }
    gf_sg = _run_batch(phase_exe, pack_path, [gf_sg_req])[0]
    if (
        not gf_sg["ok"]
        or gf_sg["phase"] != 59
        or gf_sg["right_goals"] != 3
        or gf_sg["special_flags"] != 0
        or gf_sg["away_tactic"] != 0
        or any(v != 0 for v in gf_sg["away_stamina_lows"])
        or not gf_sg["scored_goal"]
    ):
        raise RuntimeError(f"away goal_foul prepare_scored_goal failed: {gf_sg}")
    goal_cases += 1

    # 3c) goal_foul restart_options_done(42) -> goal_kickoff_pending(60) (cursor624 retained from restart_options)
    ram_gfr = bytearray(ram_gf)
    ram_gfr[0x63E] = 0
    gf_pg_req = {
        "version": "CMJGFW1", "op": "continue_goal_restart",
        "ram_hex": bytes(ram_gfr).hex(),
        "entry_phase": 42,  # restart_options_done
        "ram_options": {
            "omit_area_contact": False, "omit_keeper_menu_action": False,
            "omit_human_defense_choices": True,
            "clear_special_move_context": True,
        },
        "boundary_restart": {"caller": "goal_foul", "foul_formation": 5, "cursor624": 4, "retained_distance62b": 2, "scored_goal": True},
        "restart_options": {"goal_area": True, "cursor": 4},
        "area_sequence_result": 0,
        "area_defender_cursor": 1,
        "score": [1, 3, 0],
    }
    gf_pg = _run_batch(phase_exe, pack_path, [gf_pg_req])[0]
    if (
        not gf_pg["ok"]
        or gf_pg["phase"] != 60
        or gf_pg["side"] != 0
        or gf_pg["kickoff"] != 4
        or gf_pg["cursor624"] != 4
    ):
        raise RuntimeError(f"goal_foul continue_goal_restart failed: {gf_pg}")
    restart_cases += 1

    # 3d) Atomic rejections: baseline mismatch & ball_mode != 0
    bad_base = {
        **gf_sg_req,
        "baseline": [9, 2, 0],
    }
    bad_mode = {
        "version": "CMJGFW1", "op": "continue_goal_restart",
        "ram_hex": bytes(base).hex(),
        "entry_phase": 59,
        "ram_options": {
            "omit_area_contact": True, "omit_keeper_menu_action": True,
            "omit_lifecycle": True, "omit_physical_ball_distance62b": True,
            "omit_human_defense_choices": True,
            "clear_special_move_context": True,
            "shot_flight": [18, 233, 255, False],
            "ball_trajectory": [204 << 8, 124 << 8, 256, 0, 0, 0],
        },
        "ball_mode": 1,
    }
    neg_resps = _run_batch(phase_exe, pack_path, [bad_base, bad_mode])
    for idx, nr in enumerate(neg_resps):
        if nr.get("ok"):
            raise RuntimeError(f"goal_session negative case {idx} accepted: {nr}")

    return {
        "goal_cases": goal_cases,
        "restart_cases": restart_cases,
        "negative_rejections": len(neg_resps),
    }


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

    s1 = _verify_goal_foul_6502(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_foul_wall_6502(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_goal_session_6502(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "goal_foul_session", **s1},
        {"section": "2/4", "name": "foul_wall_session", **s2},
        {"section": "3/4", "name": "goal_session", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} goal-foul ({s1['choose_cases']}+{s1['attack_cases']}+{s1['keeper_cases']}+{s1['compare_cases']}), "
        f"foul-wall ({s2['selector_cases']}+{s2['wall_duels']}), scored-goal/restart ({s3['goal_cases']}+{s3['restart_cases']}), "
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
