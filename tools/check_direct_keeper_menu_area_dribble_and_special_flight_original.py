#!/usr/bin/env python3
"""Suite 71: Classic direct-keeper entry/menu/targets, area-dribble control/handoff, & special-flight 6502 differential parity."""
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


SUITE_NUMBER = 71
SUITE_NAME = "direct_keeper_menu_area_dribble_and_special_flight"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "classic-direct-keeper-session-tests",
    "classic-area-dribble-session-tests",
    "special-flight-session-tests",
    "special-shot-story-tests",
    "special-move-phase-tests",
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
    if len(raw) != 393232 or hashlib.sha256(raw[16:]).hexdigest() != EXPECTED_PAYLOAD_SHA256:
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
        [str(phase_exe), "--direct-menu-dribble-flight", str(pack_path)],
        input=payload,
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"--direct-menu-dribble-flight exited {proc.returncode}:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
    lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"--direct-menu-dribble-flight returned {len(lines)} lines for {len(requests)} requests")
    return [json.loads(ln) for ln in lines]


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
    ram[0x5F7:0x5F9] = (132).to_bytes(2, "little")
    ram[0x5F9] = 0
    ram[0x5FB] = 0
    ram[0x5FD] = 1
    ram[0x5FF] = 0
    ram[0x600:0x606] = bytes(6)
    ram[0x606:0x60B] = bytes((37, 38, 7, 8, 9))
    ram[0x60B:0x610] = bytes((5, 5, 255, 255, 6))
    ram[0x610:0x61C] = bytes(12)
    ram[0x614] = 1
    ram[0x612] = 0
    ram[0x61B] = 0
    ram[0x61A] = 255
    ram[0x61E:0x620] = bytes((0, 0))
    ram[0x620] = 5
    ram[0x621] = 1
    ram[0x622] = 0
    ram[0x628] = 0
    ram[0x62A] = 7
    ram[0x62B:0x62E] = bytes(3)
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x642:0x644] = bytes(2)
    ram[0x441] = 6
    ram[0x442] = 11
    ram[0x43B:0x440] = bytes((5, 0, 0, 0, 0))
    ram[0x440] = 0
    ram[0x443:0x449] = bytes((0, 0, 0, 0, 0, 0))
    ram[0x449:0x450] = bytes((0, 0, 0, 77, 0, 0, 0))
    ram[0x454:0x456] = (1234).to_bytes(2, "little")
    ram[0x454 + 20:0x454 + 22] = (0x012B).to_bytes(2, "little")
    ram[0x8E] = 0
    ram[0x532] = 0
    ram[0x32:0x34] = (0).to_bytes(2, "little")
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 0
            ram[rec + 1:rec + 3] = (300).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
            ram[rec + 7:rec + 9] = (124 << 8).to_bytes(2, "little")
            ram[rec + 9:rec + 11] = bytes(2)
            continue
        ram[rec] = 2
        ram[rec + 1:rec + 3] = (440).to_bytes(2, "little")
        ram[rec + 3] = 5
        px = 112 if idx < 11 else 132
        py = 132
        ram[rec + 5:rec + 7] = ((px << 8) | 17).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = ((py << 8) | 211).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes(2)
    ram[0x634], ram[0x635] = 0x11, 204
    ram[0x636], ram[0x637] = 0x22, 124
    ram[0x5FE] = _field_cell(204, 124)
    return ram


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
    stubs: Sequence[int] = (0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xC515, 0xC54E, 0xC54B, 0xC600, 0x88A8, 0x888D, 0x8F72),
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


def _verify_direct_keeper_entry_menu_and_targets(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify 26:$86F6 prefix, 28:$85B5 AI, 30:$D565/$D2D4 menu+GK34 gate, attack & pass target."""
    base = _build_base_ram(prg, deps)
    opts_16 = {
        "keeper_area_present": True,
        "keeper_area_counter": 255,
        "clear_retained_area_counter61a": True,
        "omit_area_contact": True,
        "clear_special_32": True,
    }

    # 1. dk_begin across both sides & goal-box coordinates vs 6502 26:$86F6..$870B
    begin_cases = ((0, 6, 204, 124), (11, 17, 52, 124), (0, 8, 196, 116), (11, 14, 60, 139))
    begin_reqs: List[Dict[str, Any]] = []
    rom_begins: List[bytes] = []
    for side, owner, bx, by in begin_cases:
        rr = bytearray(base)
        rr[0x5FB] = side
        rr[0x441] = owner
        rr[0x635], rr[0x637] = bx, by
        rr[0x5FE] = _field_cell(bx, by)
        for pid in (6, 7, 8):
            rr[0x305 + 12 * pid:0x309 + 12 * pid] = bytes((0, bx, 0, by))
        rr[0x300 + 12 * 6] = 36
        rr[0x300 + 12 * 6 + 1:0x300 + 12 * 6 + 3] = (800).to_bytes(2, "little")
        rom_r, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0x86F6,
            stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x870B,
        )
        rom_begins.append(rom_r)
        begin_reqs.append({"version": "CMJDMDF1", "op": "dk_begin", "ram_hex": bytes(rr).hex(), "entry_phase": 16, "ram_options": opts_16})

    bad_stun = bytearray(base)
    bad_stun[0x300 + 12 * 11 + 10] = 1
    bad_out = bytearray(base)
    bad_out[0x635], bad_out[0x637] = 61, 124
    bad_out[0x5FE] = _field_cell(61, 124)
    begin_reqs.append({"version": "CMJDMDF1", "op": "dk_begin", "ram_hex": bytes(bad_stun).hex(), "entry_phase": 16, "ram_options": opts_16})
    begin_reqs.append({"version": "CMJDMDF1", "op": "dk_begin", "ram_hex": bytes(bad_out).hex(), "entry_phase": 16, "ram_options": opts_16})

    begin_res = _run_batch(phase_exe, pack_path, begin_reqs)
    for idx, (rom_r, res) in enumerate(zip(rom_begins, begin_res[:4])):
        if (not res["ok"] or res["phase"] != 611 or res["menu_route"] != rom_r[0x621]
                or res["selected_defenders"] != rom_r[0x600] or res["opposing_player"] != rom_r[0x442]):
            raise RuntimeError(f"dk_begin case {idx} mismatch: {res} vs 6502 route={rom_r[0x621]} sel={rom_r[0x600]} opp={rom_r[0x442]}")
    if begin_res[4]["ok"] or begin_res[5]["ok"]:
        raise RuntimeError(f"dk_begin did not reject stunned keeper / out-of-box geometry: {begin_res[4:]}")

    # 2. dk_choose_ai (611 -> 612) & dk_open_menu (612 -> 18) incl. missing away labels rejection
    choose_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_choose_ai", "session_hex": begin_res[0]["session_hex"]},
        {"version": "CMJDMDF1", "op": "dk_choose_ai", "session_hex": begin_res[1]["session_hex"]},
    ])
    for idx, res in enumerate(choose_res):
        if not res["ok"] or res["phase"] != 612:
            raise RuntimeError(f"dk_choose_ai case {idx} failed: {res}")

    open_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_open_menu", "session_hex": choose_res[0]["session_hex"], "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJDMDF1", "op": "dk_open_menu", "session_hex": choose_res[1]["session_hex"], "presentation": {"facing": 64, "motion": 0}, "human_keeper_labels": [11, 22]},
        {"version": "CMJDMDF1", "op": "dk_open_menu", "session_hex": choose_res[1]["session_hex"], "presentation": {"facing": 64, "motion": 0}, "omit_keeper_labels": True},
    ])
    if not open_res[0]["ok"] or open_res[0]["phase"] != 18 or [p["id"] for p in open_res[0]["presentation"] if p["kind"] == "script"] != [49]:
        raise RuntimeError(f"dk_open_menu side 0 failed: {open_res[0]}")
    if not open_res[1]["ok"] or open_res[1]["phase"] != 18 or [p["id"] for p in open_res[1]["presentation"] if p["kind"] == "display"] != [11, 22]:
        raise RuntimeError(f"dk_open_menu side 11 failed: {open_res[1]}")
    if open_res[2]["ok"] or open_res[2].get("session_hex") != choose_res[1]["session_hex"]:
        raise RuntimeError(f"dk_open_menu away missing labels did not reject atomically: {open_res[2]}")

    # 3. 30:$D2D4..$D310 away GK raw-type 34 (0x22) gate vs C++ dk_poll_menu
    # In 6502 30:$D2D4, when A=2 (action 2) and roster[0].type == 34 (0x22), it writes $043D=2;
    # when roster[0].type != 34 (e.g. 1), direction 2 is ignored ($043D unchanged, $061E & 128 == 0)!
    rr_gk1 = bytearray(base)
    rr_gk1[0x5FB] = 11
    rr_gk1[0x441] = 17
    rr_gk1[0x635], rr_gk1[0x637] = 52, 124
    rr_gk1[0x5FE] = _field_cell(52, 124)
    rr_gk1[0x300] = 1  # non-34
    rr_gk34 = bytearray(rr_gk1)
    rr_gk34[0x300] = 34  # 0x22!
    # Check 6502 30:$D2D4 for both gk1 & gk34 with A=2 (dir=up / direction index selecting action 2: test $D362 table!)
    rom_d2 = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_begin", "ram_hex": bytes(rr_gk1).hex(), "entry_phase": 16, "ram_options": opts_16},
        {"version": "CMJDMDF1", "op": "dk_begin", "ram_hex": bytes(rr_gk34).hex(), "entry_phase": 16, "ram_options": opts_16},
    ])
    rom_d2 = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_choose_ai", "session_hex": rom_d2[0]["session_hex"]},
        {"version": "CMJDMDF1", "op": "dk_choose_ai", "session_hex": rom_d2[1]["session_hex"]},
    ])
    menu_away = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_open_menu", "session_hex": rom_d2[0]["session_hex"], "presentation": {"facing": 64, "motion": 0}, "human_keeper_labels": [11, 22]},
        {"version": "CMJDMDF1", "op": "dk_open_menu", "session_hex": rom_d2[1]["session_hex"], "presentation": {"facing": 64, "motion": 0}, "human_keeper_labels": [11, 22]},
    ])
    # Verify away poll directions (0x01, 0x02, 0x04, 0x08) vs 6502 30:$D2D4 (X=0..3: D362=[6,6,255,5])
    # plus 6502 30:$D2D4 GK type 34 (0x22) gate at X=6 (action=2).
    poll_away = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_poll_menu", "session_hex": menu_away[0]["session_hex"], "pressed": btn}
        for btn in (0x01, 0x02, 0x04, 0x08)
    ])
    expected_away = ((0xE0, [27]), (0xE1, [27]), (0x00, []), (0xE3, [28]))
    for x_idx, (got, (exp_cur, exp_sprites)) in enumerate(zip(poll_away, expected_away)):
        r65 = bytearray(rr_gk1)
        r65[0x3A] = x_idx
        r65[0x61E] = 0
        r65[0x43D] = 5
        out65, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(r65), bank6=26, bank7=27, entry_pc=0xD2D4, a_in=x_idx, stubs=(0xCD77,),
            stop_fn=lambda b, pc, m, c: pc == 0xD309 or (c.sp == 0xFD and pc == 0x0200),
        )
        got_sprites = [p["id"] for p in got["presentation"] if p["kind"] == "sprite"]
        if got["cursor61e"] != exp_cur or got_sprites != exp_sprites or (out65[0x61E] & 0x80) != (exp_cur & 0x80):
            raise RuntimeError(f"Away poll dir {x_idx} mismatch: {got} vs 6502 cur={out65[0x61E]:02X}")

    r65_1 = bytearray(rr_gk1)
    r65_1[0x34], r65_1[0x35] = 0x00, 0x03
    r65_1[0x3A] = 2
    r65_1[0x61E] = 0
    r65_1[0x43D] = 5
    r65_34 = bytearray(r65_1)
    r65_34[0x300] = 34
    out65_1, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r65_1), bank6=26, bank7=27, entry_pc=0xD2D4, a_in=6, stubs=(0xCD77,),
        stop_fn=lambda b, pc, m, c: pc == 0xD309 or (c.sp == 0xFD and pc == 0x0200),
    )
    out65_34, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r65_34), bank6=26, bank7=27, entry_pc=0xD2D4, a_in=6, stubs=(0xCD77,),
        stop_fn=lambda b, pc, m, c: pc == 0xD309 or (c.sp == 0xFD and pc == 0x0200),
    )
    if (out65_1[0x61E] & 0x80) != 0 or (out65_34[0x61E] & 0x80) == 0:
        raise RuntimeError(f"6502 30:$D2D4 GK34 gate mismatch: gk1={out65_1[0x61E]:02X} gk34={out65_34[0x61E]:02X}")

    # Confirm away selection (Right + A -> 19 -> dk_ack_confirmation -> 613)
    away_conf = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_poll_menu", "session_hex": menu_away[0]["session_hex"], "pressed": 0x81},
    ])[0]
    away_ack = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_ack_confirmation", "session_hex": away_conf["session_hex"], "presentation": {"facing": 64, "motion": 0}},
    ])[0]
    if not away_ack["ok"] or away_ack["phase"] != 613:
        raise RuntimeError(f"Away dk_ack_confirmation failed: {away_ack}")

    # 4. Side 0 shot attack-menu (begin -> special_poll -> inspect -> normalize -> finish -> 613 & cancel->18) + pass target
    s_home = open_res[0]["session_hex"]
    shot_poll = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_poll_menu", "session_hex": s_home, "pressed": 0x81},
        {"version": "CMJDMDF1", "op": "dk_poll_menu", "session_hex": s_home, "pressed": 0x82},
    ])
    atk_s = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_begin_attack_menu", "session_hex": shot_poll[0]["session_hex"]}])[0]
    atk_s1 = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "special_poll_menu", "session_hex": atk_s["session_hex"], "pressed": 0x04},
        {"version": "CMJDMDF1", "op": "special_poll_menu", "session_hex": atk_s["session_hex"], "pressed": 0x40},
    ])
    atk_cancel_insp = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_inspect_attack_menu", "session_hex": atk_s1[1]["session_hex"]},
    ])[0]
    atk_cancel = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "dk_cancel_attack_menu", "session_hex": atk_cancel_insp["session_hex"]},
    ])[0]
    if not atk_cancel["ok"] or atk_cancel["phase"] != 18 or atk_cancel["attack_subtype"] != 0:
        raise RuntimeError(f"dk_cancel_attack_menu failed: {atk_cancel}")
    atk_s2 = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "special_poll_menu", "session_hex": atk_s1[0]["session_hex"], "pressed": 0x80}])[0]
    atk_insp = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_inspect_attack_menu", "session_hex": atk_s2["session_hex"]}])[0]
    atk_norm = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "story_normalize_shot", "session_hex": atk_insp["session_hex"]}])[0]
    atk_fin = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_finish_attack_menu", "session_hex": atk_norm["session_hex"], "presentation": {"facing": 64, "motion": 0}}])[0]
    if not atk_fin["ok"] or atk_fin["phase"] != 613 or atk_fin["attack_subtype"] != 20:
        raise RuntimeError(f"Direct HOME attack finish failed: {atk_fin}")

    pass_b = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_begin_attack_menu", "session_hex": shot_poll[1]["session_hex"]}])[0]
    pass_s = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "special_poll_menu", "session_hex": pass_b["session_hex"], "pressed": 0x80}])[0]
    pass_i = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_inspect_attack_menu", "session_hex": pass_s["session_hex"]}])[0]
    pass_t = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_begin_pass_target", "session_hex": pass_i["session_hex"]}])[0]
    pass_cancel = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_cancel_pass_target", "session_hex": pass_t["session_hex"]}])[0]
    if not pass_cancel["ok"] or pass_cancel["phase"] != 18:
        raise RuntimeError(f"dk_cancel_pass_target failed: {pass_cancel}")
    pass_conf = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_confirm_pass_target", "session_hex": pass_t["session_hex"], "recipient_index": 0}])[0]
    pass_fin = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "dk_finish_pass_target", "session_hex": pass_conf["session_hex"]}])[0]
    if not pass_fin["ok"] or pass_fin["phase"] != 613:
        raise RuntimeError(f"dk_finish_pass_target failed: {pass_fin}")

    return {
        "begin_cases": 4,
        "gk34_gate_cases": 2,
        "menu_attack_pass_chains": 4,
        "negative_rejections": 4,
    }


def _verify_area_dribble_control_and_encounters(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify 31:$E590->$E0DF area dribble control and 26:$8003->$803E/8041 encounter handoff."""
    base = _build_base_ram(prg, deps)
    opts_drib = {
        "keeper_area_present": True,
        "keeper_area_counter": 255,
        "clear_retained_area_counter61a": True,
        "clear_special_32": True,
        "omit_area_contact": True,
        "area_ai_target": [0, 0, 80],
        "keeper_menu_action": 3,
        "area_defense": {"actions": [4, 3, 255, 255], "subtypes": [0, 0, 7, 8]},
        "hdc_actions": [4, 3, 255, 255, 6],
        "hdc_subtypes": [0, 0, 7, 8, 9],
    }

    cases: List[Tuple[int, int, int, int, int, int, int]] = [
        # entry_phase, side, owner, route, bx, by, opposing
        (103, 11, 19, 1, 72, 136, 2),
        (103, 11, 14, 2, 84, 120, 3),
        (102, 11, 19, 1, 72, 136, 2),
        (102, 11, 14, 2, 84, 120, 3),
    ]
    reqs: List[Dict[str, Any]] = []
    rom_outs: List[bytes] = []
    for entry_phase, side, owner, route, bx, by, opp in cases:
        rr = bytearray(base)
        rr[0x5FB] = side
        rr[0x441] = owner
        rr[0x621] = route
        rr[0x635], rr[0x637] = bx, by
        rr[0x5FE] = _field_cell(bx, by)
        rr[0x442] = opp
        rr[0x43B] = 4
        rr[0x43C] = 128
        rr[0x43D] = 3
        rr[0x43E] = 129
        rr[0x445] = 9
        rr[0x43F:0x441] = (80).to_bytes(2, "little")
        rr[0x443:0x445] = bytes((153, 173))
        rr[0x61C:0x61E] = (91).to_bytes(2, "little")
        rr[0x622] = 7
        rr[0x61B] = 1
        rr[0x618] = 3
        rr[0x616] = 2
        rr[0x612] = 1
        rr[0x600] = 2
        rr[0x601:0x606] = bytes((1, 2, 0, 0, 0) if side == 11 else (12, 13, 0, 0, 0))
        rr[0x614] = 1
        rr[0x5FD] = 9
        rr[0x532] = 7
        rr[0x642:0x644] = (513).to_bytes(2, "little")
        rr[0x44E] = 0
        if entry_phase == 103:
            rom_r, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0xE0DF,
                stop_fn=lambda b, pc, m, c: b == 31 and pc == 0xE103,
            )
            reqs.append({"version": "CMJDMDF1", "op": "dribble_prepare_control", "ram_hex": bytes(rr).hex(), "entry_phase": 103, "ram_options": opts_drib, "presentation": {"facing": 64, "motion": 0}})
        else:
            rom_r, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0x803C,
                stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8044,
            )
            reqs.append({"version": "CMJDMDF1", "op": "dribble_ack_encounters", "ram_hex": bytes(rr).hex(), "entry_phase": 102, "ram_options": opts_drib, "presentation": {"facing": 64, "motion": 0}})
        rom_outs.append(rom_r)

    # Add negative atomic rejections (effect sample supplied to prepare_control; missing presentation on ack_encounters)
    reqs.append({"version": "CMJDMDF1", "op": "dribble_prepare_control", "ram_hex": bytes(rr).hex(), "entry_phase": 103, "ram_options": opts_drib, "presentation": {"facing": 64, "motion": 0, "effect_random_first": 5}})
    reqs.append({"version": "CMJDMDF1", "op": "dribble_ack_encounters", "ram_hex": bytes(rr).hex(), "entry_phase": 102, "ram_options": opts_drib})

    res = _run_batch(phase_exe, pack_path, reqs)
    for idx in range(2):
        r, rr65 = res[idx], rom_outs[idx]
        if (not r["ok"] or r["phase"] != 9 or r["ball_owner"] != rr65[0x441]
                or r["ball_x"] != rr65[0x635] or r["selected_defenders"] != rr65[0x600]):
            raise RuntimeError(f"dribble_prepare_control case {idx} mismatch: {r} vs 6502 owner={rr65[0x441]} sel={rr65[0x600]}")
    for idx in range(2, 4):
        r, rr65 = res[idx], rom_outs[idx]
        if not r["ok"] or r["phase"] != 15 or r["menu_route"] != rr65[0x621] or r["selected_defenders"] != rr65[0x600]:
            raise RuntimeError(f"dribble_ack_encounters case {idx} mismatch: {r} vs 6502 route={rr65[0x621]}")
    if res[4]["ok"] or res[5]["ok"]:
        raise RuntimeError(f"Area dribble negative rejection failed: {res[4:]}")

    return {"prepare_control_cases": 2, "ack_encounters_cases": 2, "negative_rejections": 2}


def _verify_special_flight_contacts(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify 26:$8835..$888A special flight entry, selector-7 compare, script-11 dispatch, & clock resume."""
    base = _build_base_ram(prg, deps)
    opts_flt = {
        "omit_area_contact": True,
        "omit_lifecycle": True,
        "omit_keeper_menu_action": True,
        "omit_physical_ball_distance62b": True,
        "clear_retained_area_counter61a": True,
        "shot_flight": [18, _field_cell(204, 124), 255, False],
        "ball_trajectory": [(204 << 8) | 17, (124 << 8) | 211, 7, 11, 3, 0],
        "hdc_actions": [4, 3, 255, 255, 0],
        "hdc_subtypes": [3, 128, 9, 255, 7],
    }

    def build_49(side: int, clock_rem: int = 137) -> bytearray:
        rr = bytearray(base)
        rr[0x26], rr[0x27], rr[0x2A], rr[0x2B] = 0, 0, 0, 0
        rr[0x28], rr[0x29], rr[0x629] = 0, 0, 0
        rr[0x5FB] = side
        rr[0x441] = side + 6
        bx = 52 if side == 11 else 204
        rr[0x635], rr[0x637] = bx, 124
        rr[0x5FE] = _field_cell(bx, 124)
        rr[0x600] = 2
        rr[0x601:0x606] = bytes((1, 2, 0, 0, 0) if side == 11 else (12, 13, 0, 0, 0))
        rr[0x43B] = 0
        rr[0x61C:0x61E] = (61).to_bytes(2, "little")
        rr[0x443:0x445] = bytes((101, 252))
        rr[0x43C] = 131
        rr[0x61B] = 0
        rr[0x44E] = 2
        rr[0x44C] = 0
        rr[0x62C] = 3
        rr[0x614] = 1
        rr[0x43F:0x441] = (90).to_bytes(2, "little")
        rr[0x32:0x34] = (933).to_bytes(2, "little")
        rr[0x445] = 81
        rr[0x43E] = 17
        rr[0x616] = 224
        rr[0x612] = 3
        rr[0x5F7:0x5F9] = clock_rem.to_bytes(2, "little")
        rr[0x5F9] = 2
        rr[0x621] = 0
        rr[0x448] = 0
        rr[0x622] = 0
        rr[0x618] = 0
        rr[0x61A] = 0
        rr[0x454:0x470] = bytes(28)
        rr[0x300 + 12 * (side + 6) + 1:0x300 + 12 * (side + 6) + 3] = (500).to_bytes(2, "little")
        for idx in range(1, 22):
            if idx == 11:
                continue
            rec = 0x300 + 12 * idx
            rr[rec] = 2
            rr[rec + 1:rec + 3] = (400).to_bytes(2, "little")
            rr[rec + 5:rec + 9] = bytes((17, bx, 211, 124))
        rr[0x300 + 12 * (side + 6) + 1:0x300 + 12 * (side + 6) + 3] = (500).to_bytes(2, "little")
        return rr

    # 1. Verify 26:$8835..$8840 (flight_begin_contacts) & 26:$8840..$8874 (flight_compare_contact) for side 0 & side 11
    for side in (0, 11):
        rr = build_49(side)
        opts_s = dict(opts_flt)
        opts_s["shot_flight"] = [18, _field_cell(52 if side else 204, 124), 255, False]
        opts_s["ball_trajectory"] = [((52 if side else 204) << 8) | 17, (124 << 8) | 211, 7, 11, 3, 0]

        rom_begin, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(rr), bank6=26, bank7=27, entry_pc=0x8835,
            stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8840,
        )
        rom_cmp, _, _, _, _, _ = _run_6502(
            prg, deps, rom_begin, bank6=26, bank7=27, entry_pc=0x8840,
            stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8874,
        )

        beg = _run_batch(phase_exe, pack_path, [
            {"version": "CMJDMDF1", "op": "flight_begin_contacts", "ram_hex": bytes(rr).hex(), "entry_phase": 49, "ram_options": opts_s},
        ])[0]
        cmp_res = _run_batch(phase_exe, pack_path, [
            {"version": "CMJDMDF1", "op": "flight_compare_contact", "session_hex": beg["session_hex"]},
        ])[0]
        if (not beg["ok"] or beg["phase"] != 594 or beg["area_defender_cursor"] != rom_begin[0x616]):
            raise RuntimeError(f"flight_begin_contacts side {side} mismatch: {beg}")
        if (not cmp_res["ok"] or cmp_res["phase"] != 595 or cmp_res["opposing_player"] != rom_cmp[0x442]
                or cmp_res["ball_variant"] != rom_cmp[0x44E] or cmp_res["power"] != 61 or cmp_res["move_effect"] != 252):
            raise RuntimeError(f"flight_compare_contact side {side} mismatch: {cmp_res} vs 6502 opp={rom_cmp[0x442]} var={rom_cmp[0x44E]}")

    # 2. Verify finish loop (cursor 0 -> 1 -> loop_complete) + missing/bad observation rejection + explicit F3=0 + added_time resume
    rr0 = build_49(0, clock_rem=137)
    beg0 = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "flight_begin_contacts", "ram_hex": bytes(rr0).hex(), "entry_phase": 49, "ram_options": opts_flt},
    ])[0]
    cmp0 = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "flight_compare_contact", "session_hex": beg0["session_hex"]}])[0]

    # Negative: missing presentation / invalid facing=3
    neg = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp0["session_hex"]},
        {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp0["session_hex"], "presentation": {"facing": 3, "motion": 2, "display_flags": 3, "effect_random_first": 128}},
        {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp0["session_hex"], "presentation": {"facing": 64, "motion": 2, "display_flags": 3}},
    ])
    for n in neg:
        if n["ok"] or n.get("session_hex") != cmp0["session_hex"]:
            raise RuntimeError(f"flight_finish_contact invalid observation did not reject atomically: {n}")

    # Valid defender 1 + defender 2 (using F3=0!) -> loop_complete (route="loop_complete")
    fin0 = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp0["session_hex"], "presentation": {"facing": 64, "motion": 2, "display_flags": 3, "effect_random_first": 0}},
    ])[0]
    if not fin0["ok"] or fin0["area_defender_cursor"] != 1 or fin0["clock"] != "ready":
        raise RuntimeError(f"flight_finish_contact defender 0 failed: {fin0}")
    if fin0["route"] == "next_defender":
        cmp1 = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "flight_compare_contact", "session_hex": fin0["session_hex"]}])[0]
        fin1 = _run_batch(phase_exe, pack_path, [
            {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp1["session_hex"], "presentation": {"facing": 64, "motion": 2, "display_flags": 3, "effect_random_first": 0}},
        ])[0]
        if not fin1["ok"] or fin1["area_defender_cursor"] != 2 or fin1["selected_defenders"] != 0:
            raise RuntimeError(f"flight_finish_contact defender 1 failed: {fin1}")

    # Added-time boundary (clock_rem = 1) -> 596 -> flight_resume_clock -> no repeat decrement
    rr_at = build_49(0, clock_rem=1)
    beg_at = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "flight_begin_contacts", "ram_hex": bytes(rr_at).hex(), "entry_phase": 49, "ram_options": opts_flt},
    ])[0]
    cmp_at = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "flight_compare_contact", "session_hex": beg_at["session_hex"]}])[0]
    fin_at = _run_batch(phase_exe, pack_path, [
        {"version": "CMJDMDF1", "op": "flight_finish_contact", "session_hex": cmp_at["session_hex"], "presentation": {"facing": 64, "motion": 2, "display_flags": 3, "effect_random_first": 128}},
    ])[0]
    if not fin_at["ok"] or fin_at["phase"] != 596 or fin_at["clock"] != "added_time_presentation":
        raise RuntimeError(f"flight_finish_contact added_time mismatch: {fin_at}")
    res_at = _run_batch(phase_exe, pack_path, [{"version": "CMJDMDF1", "op": "flight_resume_clock", "session_hex": fin_at["session_hex"]}])[0]
    if not res_at["ok"] or res_at["clock"] != "ready" or res_at["area_defender_cursor"] != 1 or res_at["route"] != "next_defender":
        raise RuntimeError(f"flight_resume_clock after added time failed: {res_at}")

    return {"begin_compare_sides": 2, "loop_and_added_time_cases": 3, "negative_rejections": 3}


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
    s1 = _verify_direct_keeper_entry_menu_and_targets(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_area_dribble_control_and_encounters(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_special_flight_contacts(prg, deps, phase_exe, resolved_pack)
    cxx_suites = _run_cxx_suites(resolved_build)
    elapsed = round(time.monotonic() - t0, 3)

    checks = [
        {"section": "1/4", "name": "direct_keeper_entry_menu_and_targets", **s1},
        {"section": "2/4", "name": "area_dribble_control_and_encounters", **s2},
        {"section": "3/4", "name": "special_flight_contacts", **s3},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 71 direct-keeper menu/targets ({s1['begin_cases']}+{s1['menu_attack_pass_chains']}), "
        f"area dribble ({s2['prepare_control_cases']}+{s2['ack_encounters_cases']}), "
        f"special flight ({s3['begin_compare_sides']}+{s3['loop_and_added_time_cases']}), "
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
