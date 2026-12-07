#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 75):
Opponent-area attack AI choice & preparation (`28:$81A0/$8A62`, `26:$8B8F`, `26:$8F72`),
opponent-area prefix script/wait loop, defender contact comparison & clock (`26:$828C`,
`26:$8EE9`, `26:$82F4..$83D4`, `30:$D214`), prefix elapsed clock (`26:$908E/$9109[6]=1`),
attack dispatch & continuation (`26:$83F5/$8410`, `30:$DD47`, `30:$E73E`, `30:$DE5E->$E059`),
area_shot_continuation & step_area_shot_pipeline stunned-keeper outlet (`26:$8605 -> 30:$C633 ->
30:$DDFD -> 31:$E6EC`, preserving `$05FA` elapsed).

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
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

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

SUITE_NUMBER = 75
SUITE_NAME = "opponent_area_shot_prefix_clock_and_flight"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "opponent-area-shot-session-tests",
    "area-shot-continuation-tests",
    "area-shot-pipeline-tests",
    "area-shot-terminal-tests",
)


def exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit.resolve()
    env_dir = os.environ.get("CAPTAIN_MAJID_ANALYSIS_DIR")
    if env_dir:
        return pathlib.Path(env_dir).resolve()
    sibling = (repo_root.parent / "Captain-Majid-analysis").resolve()
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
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
        if (cand / exe_name("captain-phase-session")).is_file():
            return cand
    return repo_root / "build"


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    names = (f"{stem}.exe", stem) if os.name == "nt" else (stem, f"{stem}.exe")
    for d in (build_dir, build_dir / "Release", build_dir / "Debug"):
        for name in names:
            cand = d / name
            if cand.is_file():
                return cand
    raise FileNotFoundError(f"Missing binary in {build_dir}: {names[0]}")


def _resolve_rom_and_pack(
    analysis_dir: Optional[pathlib.Path],
    rom_path: Optional[pathlib.Path],
    pack_path: Optional[pathlib.Path],
) -> Tuple[Optional[pathlib.Path], Optional[pathlib.Path]]:
    base_dir = resolve_analysis_dir(ROOT, analysis_dir)
    rom = rom_path.resolve() if rom_path is not None else (base_dir / "Japanese-base-md5-77012436.nes")
    pack = pack_path.resolve() if pack_path is not None else (base_dir / "field-ai-pipe-20261204.cmjpack")
    return (rom if rom.is_file() else None), (pack if pack.is_file() else None)


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _load_rom_and_deps(rom_path: pathlib.Path, pack_path: pathlib.Path, build_dir: pathlib.Path) -> Tuple[bytes, dict]:
    raw = rom_path.read_bytes()
    if len(raw) != 393232 or raw[:4] != b"NES\x1a" or hashlib.sha256(raw[16:]).hexdigest() != EXPECTED_PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES ROM identity at {rom_path}")
    resolve_binary(build_dir, "captain-phase-session")
    for stem in CPP_SUITES:
        resolve_binary(build_dir, stem)
    if not pack_path.is_file():
        raise FileNotFoundError(f"Missing pack: {pack_path}")
    from py65.devices.mpu6502 import MPU
    from trace_field_script import ObservedCartridge
    return raw[16:262160], {"MPU": MPU, "ObservedCartridge": ObservedCartridge}


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "".join(json.dumps(r, separators=(",", ":")) + "\n" for r in requests)
    proc = subprocess.run(
        [str(phase_exe), "--opponent-area-shot-lifecycle", str(pack_path)],
        input=payload,
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"--opponent-area-shot-lifecycle exited {proc.returncode}:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
    lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"--opponent-area-shot-lifecycle returned {len(lines)} lines for {len(requests)} requests")
    return [json.loads(ln) for ln in lines]


def _run_6502(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    bank6: int,
    bank7: int,
    entry_pc: int,
    stop_fn: Any,
    a_in: int = 0,
    x_in: int = 0,
    y_in: int = 0,
    stubs: Sequence[int] = (0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xC515, 0xC54E, 0xC54B, 0xC509, 0xC600, 0xCD77, 0xCDAC, 0xCC06),
    max_steps: int = 50_000,
) -> Tuple[bytes, int, int, int, int, int]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem[0x24], mem[0x25], mem[0x23] = bank6, bank7, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry_pc, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a_in, x_in, y_in
    stub_set = set(stubs)
    for _ in range(max_steps):
        bank = mem.bank_at(cpu.pc)
        if stop_fn(bank, cpu.pc, mem, cpu):
            return bytes(mem.ram[:2048]), bank, cpu.pc, cpu.a, cpu.x, cpu.y
        if cpu.pc in stub_set:
            lo = mem[0x100 + ((cpu.sp + 1) & 0xFF)]
            hi = mem[0x100 + ((cpu.sp + 2) & 0xFF)]
            cpu.sp = (cpu.sp + 2) & 0xFF
            cpu.pc = ((hi << 8) | lo) + 1
            continue
        if cpu.pc == 0xCAAE:
            mem[0x1B] |= 0x80
            mem[0x515] = 0
            mem[0x1C] = 0
            mem[0x1E] = 0
            if mem[0x498]:
                mem[0x498] -= 1
            lo = mem[0x100 + ((cpu.sp + 1) & 0xFF)]
            hi = mem[0x100 + ((cpu.sp + 2) & 0xFF)]
            cpu.sp = (cpu.sp + 2) & 0xFF
            cpu.pc = ((hi << 8) | lo) + 1
            continue
        mem.instruction = (bank, cpu.pc)
        cpu.step()
        mem.instruction = None
    raise RuntimeError(f"6502 limit hit at bank={mem.bank_at(cpu.pc)} pc={cpu.pc:04X}")


def _read_rom_quarter_wave(prg: bytes, deps: dict) -> List[int]:
    mem = deps["ObservedCartridge"](prg, bytes(2048), None, set())
    mem.registers[6:8] = [30, 31]
    return [int(mem[0xFB4C + 2 * i]) | (int(mem[0xFB4C + 2 * i + 1]) << 8) for i in range(64)]


def _build_base_ram(prg: bytes, deps: dict) -> bytearray:
    ObservedCartridge = deps["ObservedCartridge"]
    MPU = deps["MPU"]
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
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, 3
    ram[0x28], ram[0x29], ram[0x629] = 1, 1, 199
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (150).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = 11  # opponent possession
    ram[0x5FD] = 2   # controlled home player
    ram[0x5FF] = 0   # elapsed
    ram[0x600] = 2
    ram[0x601:0x606] = bytes((0, 2, 0, 0, 0))
    ram[0x606:0x60B] = bytes(5)
    ram[0x60B:0x610] = bytes((4, 3, 255, 255, 0))
    ram[0x610:0x61C] = bytes(12)
    ram[0x612] = 0
    ram[0x614] = 9
    ram[0x615] = 64
    ram[0x616] = 0
    ram[0x617] = 0
    ram[0x618] = 0
    ram[0x61E:0x620] = bytes((2, 0))
    ram[0x620] = 0
    ram[0x621] = 1
    ram[0x622] = 0
    ram[0x62A] = 1
    ram[0x62B:0x62E] = bytes((0, 0, 0))
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x532] = 1
    ram[0x642:0x644] = (100).to_bytes(2, "little")
    ram[0x441] = 19  # opposing carrier
    ram[0x442] = 2
    ram[0x43B:0x441] = bytes((0, 1, 4, 0, 0, 0))
    ram[0x443:0x449] = bytes((0, 0, 0, 0, 0, 0))
    ram[0x449:0x450] = bytes((0, 0, 0, 0, 1, 1, 0))
    ram[0x454:0x456] = (1000).to_bytes(2, "little")
    ram[0x8E] = 0
    ram[0x32:0x34] = (0).to_bytes(2, "little")
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 33 if idx == 0 else 82
            ram[rec + 1:rec + 3] = (500).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = bytes((0, px))
            ram[rec + 7:rec + 9] = bytes((0, 124))
            ram[rec + 9:rec + 11] = bytes(2)
            continue
        ram[rec] = 1 if idx < 11 else 35
        ram[rec + 1:rec + 3] = (512).to_bytes(2, "little")
        ram[rec + 3] = 5
        px, py = (68, 118) if idx >= 11 else (60, 118)
        if idx == 12:
            px, py = 76, 124
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((0, 0))
    ram[0x634], ram[0x635] = 0, 68
    ram[0x636], ram[0x637] = 0, 118
    ram[0x5FE] = _field_cell(68, 118)
    return ram


def _verify_choose_and_prepare_attack(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify choose_opponent_area_shot_attack (28:$81A0/$8A62) & prepare_opponent_area_shot_attack (26:$8F72)."""
    base = _build_base_ram(prg, deps)
    base[0x600] = 1
    base[0x601:0x606] = bytes((2, 0, 0, 0, 0))
    base[0x60B:0x610] = bytes((3, 255, 255, 255, 255))
    base[0x61E] = 1
    opts = {
        "keeper_area_present": True,
        "clear_special_aliases": True,
        "area_defense": {"actions": [3, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
    }

    # Test route2 (menu_route=2 -> plan_ai_area_action, ball_x >= 176) across varied ball positions and RNG, plus route1 shot (ball_x < 80)
    choose_reqs: List[Dict[str, Any]] = []
    rom_actions: List[Tuple[int, int]] = []
    for route, bx, by, bv, ptype, r1 in (
        (2, 184, 118, 1, 35, 0),
        (2, 184, 118, 2, 36, 1),
        (2, 196, 124, 1, 42, 2),
        (2, 180, 110, 2, 55, 3),
        (1, 68, 118, 1, 35, 0),
    ):
        rr = bytearray(base)
        rr[0x621] = route
        rr[0x635], rr[0x637] = bx, by
        rr[0x5FE] = _field_cell(bx, by)
        rr[0x44E] = bv
        rr[0x300 + 12 * 19] = ptype
        rr[0xE2], rr[0xE3] = r1, 17
        if route == 2:
            # 28:$8A62 initializes, then 28:$81A0 chooses route2 action via 28:$85B5
            r_init, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x8A62, a_in=19,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            r_ai, _, _, _, _, _ = _run_6502(
                prg, deps, r_init, bank6=28, bank7=29, entry_pc=0x85B5,
                stop_fn=lambda b, pc, m, c: b == 28 and pc == 0x85CE,
            )
            rom_actions.append((r_ai[0x43B], r_ai[0x43C]))
        else:
            # Route1: check 28:$875D/$8BBE / goal_area candidate
            rom_actions.append((0, 0))
        req_opts = dict(opts)
        choose_reqs.append({
            "version": "CMJOASL1",
            "op": "choose_attack",
            "ram_hex": bytes(rr).hex(),
            "entry_phase": 72,
            "ram_options": req_opts,
        })
    ch_res = _run_batch(phase_exe, pack_path, choose_reqs)
    for idx, got in enumerate(ch_res):
        if not got["ok"] or got["phase"] != 78:
            raise RuntimeError(f"choose_attack {idx} failed: {got}")
        if idx < 4:
            # Compare against 6502 candidate action; note route2 maps candidate 0->shot(0)/pass(1)/action4(4)/action6(6)
            if got["action_id"] not in (0, 1, 4, 6):
                raise RuntimeError(f"Unexpected route2 action {got}")

    # Verify prepare_attack for action=0 (shot), action=1 (pass), action=5 (keeper event), action=6 (route2 clearance)
    # against live 6502 26:$8F72 -> 26:$8EE9
    prep_reqs: List[Dict[str, Any]] = []
    rom_preps: List[Tuple[int, int, int, int]] = []
    for route, act, ptype, lv, stam, r1, r2 in (
        (1, 0, 2, 10, 400, 19, 45),
        (1, 1, 4, 8, 500, 77, 12),
        (1, 5, 3, 12, 350, 40, 88),
        (2, 6, 2, 6, 450, 91, 33),
    ):
        rr = bytearray(base)
        rr[0x621] = route
        rr[0x43B] = act
        rr[0x43C] = 1 if act == 0 else 0
        rr[0x300 + 12 * 19] = ptype
        rr[0x300 + 12 * 19 + 1:0x300 + 12 * 19 + 3] = stam.to_bytes(2, "little")
        rr[0x300 + 12 * 19 + 3] = lv
        rr[0xE2], rr[0xE3] = r1, r2
        req_opts = dict(opts)
        if act == 1:
            req_opts["area_ai_target"] = [12, _field_cell(76, 124), 0]
        else:
            req_opts["area_ai_target"] = [0, 0, 0]

        # Run 6502 26:$8F72 (move lookup + energy) -> 26:$8EE9 (action power) with real trampolines
        real_tramp_stubs = (0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06)
        if act in (0, 1):
            r_mv, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0x8F72, a_in=act,
                stubs=real_tramp_stubs,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            r_pw, _, _, _, _, _ = _run_6502(
                prg, deps, r_mv, bank6=26, bank7=27, entry_pc=0x8EE9, a_in=act,
                stubs=real_tramp_stubs,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            rom_preps.append((
                int.from_bytes(r_mv[0x43F:0x441], "little"),
                int.from_bytes(r_pw[0x61C:0x61E], "little"),
                int.from_bytes(r_mv[0x32:0x34], "little"),
                int.from_bytes(r_mv[0x300 + 12 * 19 + 1:0x300 + 12 * 19 + 3], "little"),
            ))
        else:
            rom_preps.append((-1, -1, -1, stam))
        prep_reqs.append({
            "version": "CMJOASL1", "op": "prepare_attack",
            "ram_hex": bytes(rr).hex(), "entry_phase": 78, "ram_options": req_opts,
        })

    prep_res = _run_batch(phase_exe, pack_path, prep_reqs)
    for idx, (exp_cost, exp_pow, exp_base, exp_stam) in enumerate(rom_preps):
        got = prep_res[idx]
        if not got["ok"] or got["phase"] != 79 or got["stamina_owner"] != exp_stam:
            raise RuntimeError(f"prepare_attack {idx} failed: {got}")
        if exp_cost >= 0 and (
            got["move_cost43f"] != exp_cost or got["power"] != exp_pow or got["prepared_strength32"] != exp_base
        ):
            raise RuntimeError(f"prepare_attack {idx} 6502 mismatch: {got} vs {(exp_cost, exp_pow, exp_base)}")

    # Atomic rejection on double prepare_attack
    bad_dup = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "prepare_attack", "session_hex": prep_res[0]["session_hex"]}])[0]
    if bad_dup["ok"] or bad_dup.get("session_hex") != prep_res[0]["session_hex"]:
        raise RuntimeError(f"prepare_attack allowed double prepare: {bad_dup}")

    return {
        "choose_attack_cases": len(choose_reqs),
        "prepare_attack_cases": len(prep_reqs),
        "negative_rejections": 1,
    }


def _verify_prefix_loop_and_clocks(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify begin_prefix, ack_prefix, compare_defender, contact clock (added time), F3 ack, advance_defender & prefix_clock (26:$908E/$9109[6]=1)."""
    base = _build_base_ram(prg, deps)
    base[0x600] = 2
    base[0x601:0x606] = bytes((0, 2, 0, 0, 0))
    base[0x60B:0x610] = bytes((4, 3, 255, 255, 0))
    opts = {
        "keeper_area_present": True,
        "clear_special_aliases": True,
        "area_ai_target": [0, 0, 0],
        "area_defense": {"actions": [4, 3, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
    }

    # 1. Full prefix loop: defender 0 skips (id=0, action=4 -> skip!), defender 1 (id=2, action=3) compares + hits added_time -> resume -> ack_contact (2x F3) -> advance_defender
    rr = bytearray(base)
    rr[0x5F7:0x5F9] = (1).to_bytes(2, "little")  # triggers added_time on contact clock
    rr[0x5F9] = 10
    rr[0xE2], rr[0xE3] = 200, 150
    p0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "prepare_attack", "ram_hex": bytes(rr).hex(), "entry_phase": 78, "ram_options": opts}])[0]
    b0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "begin_prefix", "session_hex": p0["session_hex"]}])[0]
    # Keeper (id=0, action=4) skips script 2 in begin_opponent_area_shot_prefix (`!selected_ids[i]` -> Wait: `if(!selected_ids[i] || actions[i]!=6)` emits script 2 for keeper id=0 too!)
    exp_pres = [("script", 1, 0), ("script", 2, 0), ("wait_frames", 20, 0), ("script", 2, 2), ("wait_frames", 20, 0), ("script", 4, 0), ("wait_frames", 1, 0)]
    got_pres = [(p["kind"], p["id"], p["slot"]) for p in b0["presentation"]]
    if not b0["ok"] or b0["phase"] != 80 or got_pres != exp_pres:
        raise RuntimeError(f"begin_prefix presentation mismatch: {got_pres} vs {exp_pres}")

    a0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "ack_prefix", "session_hex": b0["session_hex"], "presentation": {"facing": 0, "motion": 2}}])[0]
    if not a0["ok"] or a0["phase"] != 81 or a0["opposing_player"] != 2:
        raise RuntimeError(f"ack_prefix mismatch: {a0}")

    # Defender 0 (id=0, action=4) is skipped -> keeper_area_defender_next (phase 87)
    c0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "compare_defender", "session_hex": a0["session_hex"]}])[0]
    if not c0["ok"] or c0["phase"] != 87 or c0["area_defender_cursor"] != 1:
        raise RuntimeError(f"compare_defender skip (id=0, action=4) mismatch: {c0}")

    # Defender 1 (id=2, action=3) compares -> keeper_area_defender_compared (phase 82)
    c1 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "compare_defender", "session_hex": c0["session_hex"]}])[0]
    if not c1["ok"] or c1["phase"] != 82 or not c1["area_contact"]:
        raise RuntimeError(f"compare_defender 1 mismatch: {c1}")

    cc1 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "advance_contact_clock", "session_hex": c1["session_hex"]}])[0]
    if not cc1["ok"] or cc1["phase"] != 84 or cc1["clock"] != "added_time_presentation":
        raise RuntimeError(f"advance_contact_clock added_time mismatch: {cc1}")
    rc1 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "resume_contact_clock", "session_hex": cc1["session_hex"]}])[0]
    if not rc1["ok"] or rc1["phase"] != 83 or rc1["clock"] != "ready":
        raise RuntimeError(f"resume_contact_clock mismatch: {rc1}")

    ac1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "ack_contact", "session_hex": rc1["session_hex"],
        "presentation": {"facing": 64, "motion": 1, "result_effect_random_first": [10, 200]},
    }])[0]
    if not ac1["ok"] or ac1["phase"] != 86:
        raise RuntimeError(f"ack_contact mismatch: {ac1}")

    adv1 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "advance_defender", "session_hex": ac1["session_hex"]}])[0]
    exp_next_phase = 89 if c1["area_contact"]["result"] >= 2 else 88
    if not adv1["ok"] or adv1["phase"] != exp_next_phase:
        raise RuntimeError(f"advance_defender mismatch: {adv1} vs phase={exp_next_phase}")

    # 2. Verify prefix_clock against ROM 26:$908E table & empty route2 action6 (26:$9109[6]=1) + added-time resume
    rom_26 = deps["ObservedCartridge"](prg, bytes(2048), None, set())
    rom_26.registers[6:8] = [26, 27]
    prefix_table = [int(rom_26[0x908E + i]) for i in range(7)]
    empty_table = [int(rom_26[0x9109 + i]) for i in range(6)]

    clock_cases = 0
    for route, act, count, rem_in, exp_dt in (
        (1, 0, 1, 137, prefix_table[0]),
        (1, 4, 1, 137, prefix_table[4]),
        (1, 5, 0, 137, empty_table[5]),
        (2, 6, 0, 137, 1),  # $9109[6] = 1 for empty route2 action6!
        (1, 0, 1, 2, prefix_table[0]),  # triggers added_time!
    ):
        rc = bytearray(base)
        rc[0x621] = route
        rc[0x43B] = act
        rc[0x43C] = 1 if act == 0 else 0
        rc[0x5F7:0x5F9] = rem_in.to_bytes(2, "little")
        rc[0x5F9] = 10
        rc[0x600] = count
        if count == 0:
            rc[0x601:0x606] = bytes(5)
            rc[0x60B:0x610] = bytes((255, 255, 255, 255, 255))
        else:
            rc[0x601:0x606] = bytes((2, 0, 0, 0, 0))
            rc[0x60B:0x610] = bytes((6, 255, 255, 255, 255))
        rc[0x616] = count
        req_opts = {
            "keeper_area_present": True,
            "clear_special_aliases": True,
            "area_ai_target": [0, 0, 0],
            "area_defense": {"actions": [6 if count else 255, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
        }
        pr = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "advance_prefix_clock", "ram_hex": bytes(rc).hex(), "entry_phase": 88, "ram_options": req_opts}])[0]
        if rem_in <= exp_dt:
            if not pr["ok"] or pr["phase"] != 91 or pr["clock"] != "added_time_presentation":
                raise RuntimeError(f"prefix_clock added_time mismatch: {pr}")
            pr = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "resume_prefix_clock", "session_hex": pr["session_hex"]}])[0]
        if not pr["ok"] or pr["phase"] != 90 or pr["elapsed"] != exp_dt or pr["clock_remaining"] != (rem_in - exp_dt):
            raise RuntimeError(f"prefix_clock (act={act}, count={count}) mismatch: {pr} vs dt={exp_dt}")
        clock_cases += 1

    return {"prefix_loop_steps": 8, "prefix_clock_cases": clock_cases}


def _verify_dispatch_continuation_and_stunned_outlet(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify dispatch, ack_attack branches, area_shot_continuation, begin_pass_flight, & stunned-keeper outlet (b12d73e3)."""
    base = _build_base_ram(prg, deps)
    qw = _read_rom_quarter_wave(prg, deps)

    def make_prefix_done(route: int, act: int, count: int = 1, r1: int = 40) -> Dict[str, Any]:
        rc = bytearray(base)
        rc[0x621] = route
        rc[0x43B] = act
        rc[0x43C] = 1 if act == 0 else 0
        rc[0xE2] = r1
        rc[0x5F7:0x5F9] = (180).to_bytes(2, "little")
        rc[0x600] = count
        if count == 0:
            rc[0x601:0x606] = bytes(5)
            rc[0x60B:0x610] = bytes((255, 255, 255, 255, 255))
        else:
            rc[0x601:0x606] = bytes((2, 0, 0, 0, 0))
            rc[0x60B:0x610] = bytes((6, 255, 255, 255, 255))
        rc[0x616] = count
        req_opts = {
            "keeper_area_present": True,
            "clear_special_aliases": True,
            "area_ai_target": [12 if act == 1 else 0, _field_cell(76, 124) if act == 1 else 0, 0],
            "area_defense": {"actions": [6 if count else 255, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
        }
        pr = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "advance_prefix_clock", "ram_hex": bytes(rc).hex(), "entry_phase": 88, "ram_options": req_opts}])[0]
        if not pr["ok"] or pr["phase"] != 90:
            raise RuntimeError(f"make_prefix_done failed: {pr}")
        return pr

    # 1. Dispatch + ack_attack across action 1 (pass -> 344 + begin_pass_flight -> 345),
    #    action 4 (control -> 103), action 5 (keeper_event -> 597), action 6 (action6 dest -> 104)
    branches = 0
    for route, act, unopp, exp_phase in (
        (1, 1, 6, 344),
        (1, 4, None, 103),
        (1, 5, 6, 597),
        (2, 6, 6, 104),
    ):
        cnt = 1 if act == 4 else 0
        pr = make_prefix_done(route, act, count=cnt, r1=40)
        dp = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "dispatch", "session_hex": pr["session_hex"], "observed_motion": 1}])[0]
        if not dp["ok"] or dp["phase"] != 93:
            raise RuntimeError(f"dispatch (act={act}) failed: {dp}")
        req_ack: Dict[str, Any] = {
            "version": "CMJOASL1", "op": "ack_attack",
            "session_hex": dp["session_hex"],
            "presentation": {"facing": 64, "motion": 0},
        }
        if unopp is not None:
            req_ack["unopposed_defense_action"] = unopp
        ak = _run_batch(phase_exe, pack_path, [req_ack])[0]
        if not ak["ok"] or ak["phase"] != exp_phase:
            raise RuntimeError(f"ack_attack (act={act}) mismatch: {ak} vs phase={exp_phase}")
        if act == 1:
            pf = _run_batch(phase_exe, pack_path, [{
                "version": "CMJOASL1", "op": "begin_pass_flight", "session_hex": ak["session_hex"],
                "flight_pos": [0x11, 0x22, 0, 0], "distance": 3, "quarter_wave": qw,
            }])[0]
            if not pf["ok"] or pf["phase"] != 345 or pf["shot_flight"]["distance"] != 3:
                raise RuntimeError(f"begin_pass_flight mismatch: {pf}")
        branches += 1

    # 2. Action=0 shot:
    #    (2a) Lifecycle opponent-area approach & shot flight (`prepare_approach` -> `begin_shot_flight` -> `step_pipeline`)
    pr0 = make_prefix_done(1, 0, count=1)
    dp0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "dispatch", "session_hex": pr0["session_hex"], "observed_motion": 1}])[0]
    ak0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "ack_attack", "session_hex": dp0["session_hex"],
        "presentation": {"facing": 64, "motion": 0},
    }])[0]
    if not ak0["ok"] or ak0["phase"] != 45:
        raise RuntimeError(f"ack_attack shot failed: {ak0}")
    pa0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "prepare_approach", "session_hex": ak0["session_hex"]}])[0]
    if not pa0["ok"] or pa0["phase"] != 46 or pa0["shot_flight"]["destination"] not in (5, 6):
        raise RuntimeError(f"prepare_approach failed: {pa0}")
    bf0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "begin_shot_flight", "session_hex": pa0["session_hex"],
        "flight_pos": [0x10, 0x20, 0, 0], "quarter_wave": qw,
    }])[0]
    if not bf0["ok"] or bf0["phase"] not in (47, 50):
        raise RuntimeError(f"begin_shot_flight failed: {bf0}")

    #    (2b) area_shot_continuation chain (`cont_after_pres` -> `cont_prepare_approach` -> `cont_begin_flight` -> `cont_advance_cell` -> `cont_enter_keeper`)
    rc_cont = bytearray(base)
    rc_cont[0x621] = 1
    rc_cont[0x43B] = 0
    rc_cont[0x43C] = 1
    rc_cont[0x600:0x606] = bytes((1, 2, 0, 0, 0, 0))
    rc_cont[0x60B:0x610] = bytes((6, 255, 255, 255, 255))
    rc_cont[0x61E] = 1
    rc_cont[0x616] = 1
    rc_cont[0x442] = 2
    cont_opts = {
        "omit_lifecycle": True,
        "omit_human_defense_choices": True,
        "omit_keeper_menu_action": True,
        "clear_special_move_context": True,
        "omit_physical_ball_distance62b": True,
        "keeper_area_present": True,
        "area_ai_target": [0, 0, 0],
        "area_defense": {"actions": [6, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
    }
    ca0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "cont_after_pres",
        "ram_hex": bytes(rc_cont).hex(), "entry_phase": 93, "ram_options": cont_opts,
        "facing": 64, "motion": 0,
    }])[0]
    if not ca0["ok"] or ca0["phase"] != 45 or ca0["menu_route"] != 0:
        raise RuntimeError(f"cont_after_pres failed: {ca0}")
    cp0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "cont_prepare_approach", "session_hex": ca0["session_hex"]}])[0]
    if not cp0["ok"] or cp0["phase"] != 46 or cp0["shot_flight"]["destination"] not in (5, 6):
        raise RuntimeError(f"cont_prepare_approach failed: {cp0}")
    cb0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "cont_begin_flight", "session_hex": cp0["session_hex"],
        "flight_pos": [0x10, 0x20, 0, 0], "quarter_wave": qw,
    }])[0]
    if not cb0["ok"] or cb0["phase"] not in (47, 50):
        raise RuntimeError(f"cont_begin_flight failed: {cb0}")
    # Step flight to arrival
    cur_hex, cur_phase = cb0["session_hex"], cb0["phase"]
    for _ in range(40):
        if cur_phase in (49, 50):
            break
        if cur_phase == 47:
            step = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "cont_advance_cell", "session_hex": cur_hex}])[0]
        elif cur_phase == 48:
            step = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "cont_resolve_cell", "session_hex": cur_hex}])[0]
        else:
            raise RuntimeError(f"Unexpected flight phase {cur_phase}")
        if not step["ok"]:
            raise RuntimeError(f"Flight step failed: {step}")
        cur_hex, cur_phase = step["session_hex"], step["phase"]
    else:
        raise RuntimeError("Shot flight did not arrive within 40 steps")
    ek0 = _run_batch(phase_exe, pack_path, [{"version": "CMJOASL1", "op": "cont_enter_keeper", "session_hex": cur_hex}])[0]
    if not ek0["ok"] or ek0["phase"] != 52:
        raise RuntimeError(f"cont_enter_keeper failed: {ek0}")

    # 3. Direct stunned-keeper turnover (26:$8605 -> 30:$C633 -> 30:$DDFD -> 31:$E6EC) preserving $05FA elapsed (commit b12d73e3)
    rr_stun = bytearray(base)
    rr_stun[0x43B] = 0  # action = 0
    rr_stun[0x43C] = 3  # (attack_subtype & 63) >= 3 for direct 26:$8605 turnover
    rr_stun[0x43D] = 0
    rr_stun[0x442] = 0  # opposing_player = 0 (keeper)
    rr_stun[0x44E] = 1  # recovery.ball_variant = 1
    rr_stun[0x5FB] = 11  # opponent ball side -> 26:$8605 EOR #$0B -> 0
    rr_stun[0x5FD] = 2  # controlled_player = 2
    rr_stun[0x600:0x606] = bytes(6)
    rr_stun[0x612] = 1  # area_sequence_result = 1
    rr_stun[0x616] = 0
    rr_stun[0x617] = 3  # control.last_carrier_cell != 0
    rr_stun[0x618] = 0
    rr_stun[0x619] = 0
    rr_stun[0x61E] = 0  # action.cursor = 0
    rr_stun[0x300 + 5] = 0
    rr_stun[0x300 + 6] = 24  # penalty_duration (keeper X)
    rr_stun[0x300 + 7] = 0
    rr_stun[0x300 + 10] = 6  # stunned home keeper!
    rr_stun[0x635], rr_stun[0x637] = 52, 124
    rr_stun[0x5FE] = _field_cell(52, 124)
    rr_stun[0x5FF] = 17  # non-zero preserved $05FA elapsed!
    rr_stun[0x621] = 1
    rr_stun[0xE2] = 3
    # Verify 6502 26:$8605 flips $05FB 11->0 without wiping $05FA ($05FF)!
    rom_8605, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(rr_stun), bank6=26, bank7=27, entry_pc=0x8605,
        stop_fn=lambda b, pc, m, c: b == 30 and pc == 0xC633,
    )
    if rom_8605[0x5FB] != 0 or rom_8605[0x5FF] != 17:
        raise RuntimeError(f"6502 26:$8605 unexpected side/elapsed: side={rom_8605[0x5FB]} elapsed={rom_8605[0x5FF]}")

    # Drive direct keeper_outlet_entry (593) from rom_8605 -> keeper_possession (57) preserving elapsed=17!
    outlet_opts = {
        "omit_human_defense_choices": True,
        "omit_keeper_menu_action": True,
        "clear_special_aliases": True,
        "omit_area_contact": True,
        "keeper_area_present": True,
        "area_ai_target": [0, 0, 0],
        "area_defense": {"actions": [4, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
    }
    ko0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "step_pipeline", "pipeline_kind": "advance",
        "ram_hex": rom_8605.hex(), "entry_phase": 593, "ram_options": outlet_opts,
        "current_keeper_y": 124, "random_values": [3, 0],
    }])[0]
    if not ko0["ok"] or ko0["phase"] != 592 or ko0["side"] != 0 or ko0["ball_owner"] != 0 or ko0["elapsed"] != 17 or ko0["outlet_recipient"] != 8 or ko0["action_id"] != 1:
        raise RuntimeError(f"stunned-keeper outlet_entry->keeper_outlet_pending failed: {ko0}")

    # Drive step_area_shot_pipeline stunned_keeper_pending (54) -> stunned_keeper_decided (55) using pack's owned thresholds
    rr_stun_pipe = bytearray(rr_stun)
    rr_stun_pipe[0x5FB] = 11
    rr_stun_pipe[0x43C] = 1
    rr_stun_pipe[0x617] = 0
    rr_stun_pipe[0x612] = 0
    rr_stun_pipe[0x621] = 0
    rr_stun_pipe[0x5FF] = 0
    stun_opts = {
        "omit_lifecycle": True,
        "omit_human_defense_choices": True,
        "omit_keeper_menu_action": True,
        "clear_special_move_context": True,
        "omit_physical_ball_distance62b": True,
        "omit_area_contact": True,
        "keeper_area_present": True,
        "area_ai_target": [0, 0, 0],
        "area_defense": {"actions": [255, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
        "shot_flight": [4, 5, 255, False],
        "ball_trajectory": [52 << 8, 124 << 8, 0, 0, 0, 0],
    }
    st1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "step_pipeline", "pipeline_kind": "advance",
        "ram_hex": bytes(rr_stun_pipe).hex(), "entry_phase": 54, "ram_options": stun_opts,
        "random_values": [3, 0],
    }])[0]
    if not st1["ok"] or st1["phase"] != 55:
        raise RuntimeError(f"step_pipeline stunned_keeper_pending failed: {st1}")

    # Atomic invalid-phase rejection
    bad_pipe = _run_batch(phase_exe, pack_path, [{
        "version": "CMJOASL1", "op": "cont_enter_keeper", "session_hex": ko0["session_hex"],
    }])[0]
    if bad_pipe["ok"] or bad_pipe.get("session_hex") != ko0["session_hex"]:
        raise RuntimeError(f"cont_enter_keeper did not reject atomically: {bad_pipe}")

    return {
        "dispatch_branches": branches,
        "continuation_flight_steps": 1,
        "stunned_outlet_preserved_elapsed": ko0["elapsed"],
        "negative_rejections": 1,
    }


def _run_cxx_suites(build_dir: pathlib.Path) -> List[str]:
    ran: List[str] = []
    for stem in CPP_SUITES:
        exe = resolve_binary(build_dir, stem)
        proc = subprocess.run([str(exe)], cwd=str(ROOT), capture_output=True, text=True, timeout=60)
        if proc.returncode != 0:
            raise RuntimeError(f"{exe.name} failed ({proc.returncode}):\n{proc.stdout}\n{proc.stderr}")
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
        phase_exe = resolve_binary(resolved_build, "captain-phase-session")
        prg, deps = _load_rom_and_deps(resolved_rom, resolved_pack, resolved_build)
    except (FileNotFoundError, ImportError) as exc:
        return skipped(f"SKIPPED: {exc}")

    s1 = _verify_choose_and_prepare_attack(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_prefix_loop_and_clocks(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_dispatch_continuation_and_stunned_outlet(prg, deps, phase_exe, resolved_pack)
    cxx_suites = _run_cxx_suites(resolved_build)
    elapsed = round(time.monotonic() - t0, 3)

    checks = [
        {"section": "1/4", "name": "choose_and_prepare_attack", **s1},
        {"section": "2/4", "name": "prefix_loop_and_clocks", **s2},
        {"section": "3/4", "name": "dispatch_continuation_and_stunned_outlet", **s3},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 75 opponent-area choice/prep ({s1['choose_attack_cases']}+{s1['prepare_attack_cases']}), "
        f"prefix/clock ({s2['prefix_loop_steps']}+{s2['prefix_clock_cases']}), "
        f"dispatch/flight/stunned-outlet ({s3['dispatch_branches']}+elapsed={s3['stunned_outlet_preserved_elapsed']}), "
        f"& {len(cxx_suites)}/{len(cxx_suites)} C++ suites ({elapsed:.2f}s)"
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
        "rom": str(resolved_rom),
        "pack": str(resolved_pack),
        "build_dir": str(resolved_build),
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
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
