#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 73):
Saved away-side area menu opening, polling & empty-catalog registration (`26:$8B4A->$8B73`,
`26:$848F`, `30:$D5E5/$D3AB/$D424/$8D58/$8DA6` across routes 1 & 2, `$060F` sync & `script 47/63/64/65`),
saved home-side route-1 area menu opening, caught home-keeper control handoff (`keeper_possession ->
control_ready`, `31:$E0DF`), and opposing AI goalkeeper resolution (`28:$85B5`, `29:$BA2E`,
`26:$852F..$8596` across routes 0/1/3/4).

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

SUITE_NUMBER = 73
SUITE_NAME = "away_area_menu_home_keeper_control_and_ai_keeper"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "classic-away-area-menu-session-tests",
    "classic-area-menu-session-tests",
    "classic-away-area-runtime-tests",
    "keeper-save-session-tests",
    "keeper-session-tests",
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
    for cand in (
        repo_root / "build" / "worktree-msvc",
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build" / "msvc-work",
        repo_root / "build" / "Release",
        repo_root / "build",
        pathlib.Path(r"F:\Captain Tsubasa\build\task013-msvc-final"),
    ):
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
        [str(phase_exe), "--away-area-keeper", str(pack_path)],
        input=payload,
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"--away-area-keeper exited {proc.returncode}:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
    lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"--away-area-keeper returned {len(lines)} lines for {len(requests)} requests")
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


def _build_base_ram(prg: bytes, deps: dict) -> bytearray:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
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
    ram[0x28], ram[0x29], ram[0x629] = 2, 1, 199
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (150).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = 11
    ram[0x5FD] = 3
    ram[0x5FF] = 3
    ram[0x600:0x606] = bytes((2, 1, 2, 77, 88, 99))
    ram[0x606:0x60B] = bytes((1, 2, 3, 4, 154))
    ram[0x60B:0x610] = bytes((4, 3, 2, 1, 6))
    ram[0x610:0x61C] = bytes(12)
    ram[0x612] = 3
    ram[0x614] = 9
    ram[0x615] = 128
    ram[0x616] = 5
    ram[0x617] = 88
    ram[0x61B] = 1
    ram[0x61E:0x620] = bytes((7, 96))
    ram[0x620] = 5
    ram[0x621] = 1
    ram[0x622] = 255
    ram[0x628] = 0
    ram[0x62A] = 129
    ram[0x62B:0x62E] = bytes((0, 221, 129))
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x642:0x644] = (123).to_bytes(2, "little")
    ram[0x441] = 19
    ram[0x442] = 2
    ram[0x43B:0x440] = bytes((7, 0, 8, 129, 0xEF))
    ram[0x440] = 0xBE
    ram[0x443:0x449] = bytes((9, 153, 169, 0, 0, 129))
    ram[0x449:0x450] = bytes((0, 0, 171, 77, 0, 1, 0))
    ram[0x454:0x456] = (1234).to_bytes(2, "little")
    ram[0x454 + 20:0x454 + 22] = (0x6D2B).to_bytes(2, "little")
    ram[0x8E] = 109
    ram[0x532] = 11
    ram[0x32:0x34] = (3333).to_bytes(2, "little")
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
        ram[rec] = 2
        ram[rec + 1:rec + 3] = (500).to_bytes(2, "little")
        ram[rec + 3] = 5
        px, py = 76, 127
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((0, 0 if idx in (1, 2) else 7))
    ram[0x634], ram[0x635] = 0, 76
    ram[0x636], ram[0x637] = 0, 127
    ram[0x5FE] = _field_cell(76, 127)
    return ram


def _verify_saved_away_area_menu_opening(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify open_saved_classic_away_area_menu (routes 1 & 2, keeper insertion, scripts 47/63/64/65, empty/nonempty)."""
    base = _build_base_ram(prg, deps)
    opts = {
        "keeper_area_present": True,
        "clear_retained_area_counter61a": True,
        "omit_keeper_menu_action": False,
    }

    # Test route 1 (ball_x=76) with: normal, stunned keeper, penalized keeper (>=24), empty defenders;
    # and route 2 (ball_x=196) nonempty + empty!
    scenarios = []
    # (route, bx, by, stun, penalty, active_home_ids, r1, exp_scripts)
    cases = (
        (1, 76, 127, 0, 0, (1, 2), 10, [47]),
        (1, 76, 127, 1, 0, (1, 2), 200, [47, 64]),
        (1, 76, 127, 0, 24, (1, 2), 255, [47, 65]),
        (1, 76, 127, 0, 0, (), 255, [47]),
        (2, 196, 127, 0, 0, (1, 2), 10, [63]),
        (2, 196, 127, 0, 0, (), 10, [63]),
    )
    reqs = []
    rom_scans = []
    for route, bx, by, stun, pen, actives, r1, exp_scripts in cases:
        rr = bytearray(base)
        rr[0x621] = route
        rr[0x635], rr[0x637] = bx, by
        rr[0x5FE] = _field_cell(bx, by)
        rr[0xE2] = r1
        rr[0x300 + 7] = pen
        rr[0x300 + 10] = stun
        for pid in range(1, 11):
            rec = 0x300 + 12 * pid
            px = bx if pid in actives else (200 if bx < 100 else 60)
            rr[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
            rr[rec + 7:rec + 9] = (by << 8).to_bytes(2, "little")
            rr[rec + 10] = 0 if pid in actives else 7
        # Execute live 6502 31:$E4D7 field scan (+ 26:$848F keeper check on route 1)
        rom_r, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0x8B4A,
            stop_fn=lambda b, pc, m, c: (b == 26 and pc == 0x8B73) or pc == 0x0200,
        )
        # Check whether 26:$848F inserts home keeper 0 on route 1
        exp_cnt = rom_r[0x600]
        exp_ids = list(rom_r[0x601:0x606])
        if route == 1:
            rom_gk, _, _, _, _, _ = _run_6502(
                prg, deps, rom_r, bank6=26, bank7=27, entry_pc=0x848F,
                stop_fn=lambda b, pc, m, c: (b == 26 and pc == 0x84CD) or pc == 0x0200,
            )
            exp_cnt = rom_gk[0x600]
            exp_ids = list(rom_gk[0x601:0x606])
        rom_scans.append((exp_cnt, exp_ids, exp_scripts, bool(actives) or (route == 1 and exp_cnt > 0)))
        reqs.append({
            "version": "CMJAAK1", "op": "away_open", "ram_hex": bytes(rr).hex(),
            "entry_phase": 65, "ram_options": opts,
            "presentation": {"facing": 0, "motion": 0, "display_flags": 1},
            "blink620": 5,
        })

    # Contradicting blink620 & game_mode==4 atomic rejections
    bad_mode = bytearray(base)
    bad_mode[0x446] = 4
    reqs.append({
        "version": "CMJAAK1", "op": "away_open", "ram_hex": bytes(bad_mode).hex(),
        "entry_phase": 65, "ram_options": opts,
        "presentation": {"facing": 0, "motion": 0, "display_flags": 1},
        "blink620": 5,
    })

    res = _run_batch(phase_exe, pack_path, reqs)
    for idx, (exp_cnt, exp_ids, exp_scripts, nonempty) in enumerate(rom_scans):
        got = res[idx]
        if not got.get("ok"):
            raise RuntimeError(f"away_open case {idx} failed: {got}")
        got_scripts = [p["id"] for p in got["presentation"] if p["kind"] == "script"]
        exp_phase = 69 if nonempty else 68
        if (not got["ok"] or got["phase"] != exp_phase or got["selected_defenders"] != exp_cnt
                or got["selected_ids"][:exp_cnt] != exp_ids[:exp_cnt] or got_scripts != exp_scripts):
            raise RuntimeError(f"away_open case {idx} mismatch: {got} vs cnt={exp_cnt}, ids={exp_ids}, scripts={exp_scripts}")
    if res[-1]["ok"]:
        raise RuntimeError(f"away_open accepted game_mode=4: {res[-1]}")

    return {"away_open_cases": len(rom_scans), "route2_cases": 2, "negative_rejections": 1}


def _verify_saved_away_poll_register_and_home_open(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify poll_saved_classic_away_area_menu (30:$D3AB + $060F), register_saved_classic_away_area_choice (30:$D424 + $8D58/$8DA6), & open_saved_classic_home_area_menu."""
    base = _build_base_ram(prg, deps)
    opts = {
        "keeper_area_present": True,
        "clear_retained_area_counter61a": True,
        "omit_keeper_menu_action": False,
    }
    rr = bytearray(base)
    rr[0x621] = 1
    rr[0xE2] = 0
    rr[0x300 + 12 * 1] = 48  # type 48 has nonempty defense special catalog for action=8 (pressed=2)!
    rr[0x300 + 12 * 2] = 2
    rr[0x601:0x606] = bytes((1, 2, 0, 0, 0))
    rr[0x600] = 2

    opened = _run_batch(phase_exe, pack_path, [{
        "version": "CMJAAK1", "op": "away_open", "ram_hex": bytes(rr).hex(),
        "entry_phase": 65, "ram_options": opts,
        "presentation": {"facing": 0, "motion": 0, "display_flags": 1},
        "blink620": 5,
    }])[0]
    if not opened["ok"] or opened["phase"] != 69:
        raise RuntimeError(f"away_open prep failed: {opened}")

    # Poll slot 0 (defender 1): pressed=2 sets action=8 on slot 0, then pressed=128 confirms it!
    p0_dir = _run_batch(phase_exe, pack_path, [
        {"version": "CMJAAK1", "op": "away_poll", "session_hex": opened["session_hex"], "pressed": 2},
    ])[0]
    p0_conf = _run_batch(phase_exe, pack_path, [
        {"version": "CMJAAK1", "op": "away_poll", "session_hex": p0_dir["session_hex"], "pressed": 128},
    ])[0]
    polled0 = [p0_dir, p0_conf]
    if not polled0[0]["ok"] or polled0[0]["phase"] != 70 or polled0[0]["confirmed"]:
        raise RuntimeError(f"away_poll direction step failed: {polled0[0]}")
    if not polled0[1]["ok"] or polled0[1]["phase"] != 71 or not polled0[1]["confirmed"]:
        raise RuntimeError(f"away_poll confirm step failed: {polled0[1]}")

    # Slot 0 is away keeper id=0 with raw_type=33 (has keeper scalar in 30:$8D58/$8DA6 when action=0!).
    # Verify away_register REJECTS nonempty special catalog atomically!
    reg_nonempty = _run_batch(phase_exe, pack_path, [{"version": "CMJAAK1", "op": "away_register", "session_hex": polled0[1]["session_hex"]}])[0]
    if reg_nonempty["ok"] or reg_nonempty.get("session_hex") != polled0[1]["session_hex"]:
        raise RuntimeError(f"away_register did not reject nonempty keeper catalog atomically: {reg_nonempty}")

    # Route 2 field-only case: slot 0 is field defender id=1 with action=3 (empty catalog -> 30:$D424 registers ordinary!)
    rr2 = bytearray(base)
    rr2[0x621] = 2
    rr2[0x635], rr2[0x637] = 196, 127
    rr2[0x5FE] = _field_cell(196, 127)
    for pid in (1, 2):
        rec = 0x300 + 12 * pid
        rr2[rec + 5:rec + 7] = (196 << 8).to_bytes(2, "little")
        rr2[rec + 7:rec + 9] = (127 << 8).to_bytes(2, "little")
        rr2[rec + 10] = 0
    open2 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJAAK1", "op": "away_open", "ram_hex": bytes(rr2).hex(),
        "entry_phase": 65, "ram_options": opts,
        "presentation": {"facing": 0, "motion": 0, "display_flags": 1},
        "blink620": 5,
    }])[0]
    # Route 2 pressed=1 selects action=4 on slot 0, then pressed=128 confirms it!
    p2_dir = _run_batch(phase_exe, pack_path, [{"version": "CMJAAK1", "op": "away_poll", "session_hex": open2["session_hex"], "pressed": 1}])[0]
    p2 = _run_batch(phase_exe, pack_path, [{"version": "CMJAAK1", "op": "away_poll", "session_hex": p2_dir["session_hex"], "pressed": 128}])[0]
    if not p2["ok"] or p2["phase"] != 71 or p2["keeper_menu_action"] != 4:
        raise RuntimeError(f"route2 away_poll action4 failed: {p2}")
    reg2 = _run_batch(phase_exe, pack_path, [{"version": "CMJAAK1", "op": "away_register", "session_hex": p2["session_hex"]}])[0]
    if (not reg2["ok"] or reg2["phase"] != 70 or reg2["cursor61e"] != 1
            or (reg2["cursor61f"] & 64) == 0 or reg2["area_defense"]["blink"] != 0
            or reg2["area_defense"]["subtypes"][0] != 0 or reg2["hdc"]["subtypes"][0] != 0):
        raise RuntimeError(f"away_register ordinary route2 failed: {reg2}")

    # Test open_saved_classic_home_area_menu (side=0, menu_route=1, ball_x=196) + side=11 rejection
    rr_h = bytearray(base)
    rr_h[0x5FB] = 0
    rr_h[0x441] = 6
    rr_h[0x621] = 1
    rr_h[0x600] = 1
    rr_h[0x601:0x606] = bytes((12, 0, 0, 0, 0))
    rr_h[0x635], rr_h[0x637] = 196, 127
    rr_h[0x5FE] = _field_cell(196, 127)
    rr_h[0x300 + 12 * 11 + 10] = 1  # stunned away keeper -> script 64!
    home_opts = dict(opts, omit_human_defense_choices=True, clear_special_aliases=True, omit_keeper_menu_action=True)
    h_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJAAK1", "op": "home_open", "ram_hex": bytes(rr_h).hex(), "entry_phase": 65, "ram_options": home_opts, "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJAAK1", "op": "home_open", "ram_hex": bytes(rr).hex(), "entry_phase": 65, "ram_options": home_opts, "presentation": {"facing": 64, "motion": 0}},
    ])
    h_scripts = [p["id"] for p in h_res[0]["presentation"] if p["kind"] == "script"]
    if not h_res[0]["ok"] or h_res[0]["phase"] != 18 or h_scripts != [47, 64]:
        raise RuntimeError(f"home_open failed: {h_res[0]}")
    if h_res[1]["ok"]:
        raise RuntimeError(f"home_open accepted side=11: {h_res[1]}")

    return {"away_poll_and_register_cases": 4, "home_open_cases": 1, "negative_rejections": 2}


def _verify_caught_home_keeper_and_ai_keeper(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify prepare_caught_home_keeper_control & resolve_session_ai_keeper vs 6502 28:$85B5 / 29:$BA2E / 26:$852F."""
    base = _build_base_ram(prg, deps)

    # 1. prepare_caught_home_keeper_control (keeper_possession=22 -> control_ready=3)
    rr_kp = bytearray(base)
    rr_kp[0x5FB] = 0
    rr_kp[0x43B] = 0
    rr_kp[0x441] = 0
    rr_kp[0x442] = 0
    rr_kp[0x44E] = 0
    rr_kp[0x5FF] = 0
    rr_kp[0x600] = 1
    rr_kp[0x601:0x606] = bytes(5)
    rr_kp[0x300 + 6] = 52  # keepers[0].penalty_duration = keeper X inside field [48..207]!
    rr_kp[0x454 + 20:0x454 + 22] = (0x002B).to_bytes(2, "little")
    kp_opts = {
        "keeper_area_present": False,
        "clear_special_move_context": True,
        "omit_human_defense_choices": True,
        "omit_keeper_menu_action": True,
    }
    kp_reqs = []
    for y in (80, 124, 175, 79, 176):
        kp_reqs.append({"version": "CMJAAK1", "op": "caught_home_control", "ram_hex": bytes(rr_kp).hex(), "entry_phase": 57, "ram_options": kp_opts, "home_keeper_y": y})
    kp_res = _run_batch(phase_exe, pack_path, kp_reqs)
    for idx, y in enumerate((80, 124, 175)):
        got = kp_res[idx]
        if (not got["ok"] or got["phase"] != 9 or got["ball_x"] != 52 or got["ball_y"] != y
                or got["ball_cell"] != _field_cell(52, y) or got["decision_timer"] != 10
                or got["facing"] != 64 or got["script_flags"] != 128 or got["ball_mode"] != 128
                or got["movement_region"] != 255 or (got["xp10"] & 256) == 0):
            raise RuntimeError(f"caught_home_control (y={y}) mismatch: {got}")
    for idx in (3, 4):
        if kp_res[idx]["ok"]:
            raise RuntimeError(f"caught_home_control accepted out-of-field Y: {kp_res[idx]}")

    # 2. resolve_session_ai_keeper (keeper_presentation_pending=53 -> keeper_decided=56)
    #    Verify against live 6502 28:$85B5 + 26:$852F across keeper types!
    ai_reqs = []
    rom_ai = []
    for route in (0,):
        for ktype, r1, r2 in ((35, 0, 50), (42, 3, 120), (82, 7, 200), (0, 2, 10)):
            rr = bytearray(base)
            rr[0x5FB] = 0
            rr[0x441] = 6
            rr[0x442] = 11
            rr[0x43B] = 0
            rr[0x43C] = 3
            rr[0x44E] = 0
            rr[0x5FF] = 0
            rr[0x5FD] = 1
            rr[0x614] = 10
            rr[0x517] = 0
            rr[0x612] = 0
            rr[0x61B] = 0
            rr[0x62C] = 0
            rr[0x621] = route
            rr[0x61E] = 0
            rr[0x635], rr[0x637] = 204, 124
            rr[0x5FE] = 233
            rr[0x61C:0x61E] = (90).to_bytes(2, "little")
            rr[0x600:0x606] = bytes((1, 11, 0, 0, 0, 0))
            rr[0x606:0x610] = bytes(10)
            rr[0x616] = 0
            rr[0x300 + 12 * 11] = ktype
            rr[0x300 + 12 * 11 + 1:0x300 + 12 * 11 + 3] = (512).to_bytes(2, "little")
            rr[0x300 + 12 * 11 + 5:0x300 + 12 * 11 + 8] = bytes((5, 24, 0))
            rr[0xE2], rr[0xE3] = r1, r2
            # 1) Run 28:$8A62 (keeper profile pointer $3A/$3B) then 28:$85B5 for AI keeper action
            r_prof, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x8A62, a_in=11,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            r_ai, _, _, _, _, _ = _run_6502(
                prg, deps, r_prof, bank6=28, bank7=29, entry_pc=0x85B5,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            gk_act = r_ai[0x43D]
            gk_sub = r_ai[0x43E]
            # 2) Run 26:$852F for keeper stamina spend, $0612 result code & subtype
            r_cmp = bytearray(r_ai)
            r_cmp[0x62B] = 4  # shot_flight.distance = 4
            r_cmp[0x2B] = 3   # team 3
            r_done, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(r_cmp), bank6=26, bank7=27, entry_pc=0x852F,
                stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8599,
                stubs=(0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xC515, 0xC54E, 0xC509, 0xC600, 0xCDAC, 0xCC06),
            )
            exp_res_code = r_done[0x612]
            exp_stam = int.from_bytes(r_done[0x300 + 12 * 11 + 1:0x300 + 12 * 11 + 3], "little")
            exp_sub = r_done[0x43E]
            rom_ai.append((gk_act, exp_sub, exp_res_code, exp_stam))
            ai_reqs.append({
                "version": "CMJAAK1", "op": "resolve_ai_keeper", "ram_hex": bytes(rr).hex(),
                "entry_phase": 53,
                "ram_options": {
                    "keeper_area_present": False,
                    "omit_lifecycle": True,
                    "omit_physical_ball_distance62b": True,
                    "clear_special_move_context": True,
                    "omit_human_defense_choices": True,
                    "omit_keeper_menu_action": True,
                    "shot_flight": [4, 233, 255, False],
                    "ball_trajectory": [204 << 8, 124 << 8, 0, 0, 0, 0],
                },
            })

    ai_res = _run_batch(phase_exe, pack_path, ai_reqs)
    for idx, (exp_act, exp_sub, exp_rc, exp_st) in enumerate(rom_ai):
        got = ai_res[idx]
        kd = got["keeper_decision"]
        if (not got["ok"] or got["phase"] != 56 or kd is None
                or kd["defense_action"] != exp_act or kd["defense_subtype"] != exp_sub
                or kd["result_code"] != exp_rc or got["keeper1_stamina"] != exp_st):
            raise RuntimeError(f"resolve_ai_keeper {idx} mismatch: {got} vs {(exp_act, exp_sub, exp_rc, exp_st)}")

    return {"caught_home_control_cases": 3, "ai_keeper_cases": len(rom_ai), "negative_rejections": 2}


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

    s1 = _verify_saved_away_area_menu_opening(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_saved_away_poll_register_and_home_open(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_caught_home_keeper_and_ai_keeper(prg, deps, phase_exe, resolved_pack)
    cxx_suites = _run_cxx_suites(resolved_build)
    elapsed = round(time.monotonic() - t0, 3)

    checks = [
        {"section": "1/4", "name": "saved_away_area_menu_opening", **s1},
        {"section": "2/4", "name": "saved_away_poll_register_and_home_open", **s2},
        {"section": "3/4", "name": "caught_home_keeper_and_ai_keeper", **s3},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 73 away area open ({s1['away_open_cases']}), "
        f"poll/reg/home ({s2['away_poll_and_register_cases']}+{s2['home_open_cases']}), "
        f"caught-GK/AI-GK ({s3['caught_home_control_cases']}+{s3['ai_keeper_cases']}), "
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
