#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 72):
Home-area shot/pass/action4/action5 AI defense choice (`28:$85B5`, `28:$868E/$B8AE`),
F3 presentation stamina effect, attack preparation & prefix defender/contact clock loop
(`26:$8298->$829D`, `26:$8F72`, `26:$8EE9`, `30:$D214/$DA98`), prefix elapsed clock
(`26:$908E/$90DD/$9109`), attack continuation (`shot_approach_ready`, `stunned_keeper_pending`,
`ordinary_pass_flight_target`, `area_action4_*`, `keeper_event_*`), pass flight (`30:$DE5E`),
deflection clearance/race (`30:$C630`, `31:$E685`), and loose-ball recovery (`26:$8BDF/$8BE5`).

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

SUITE_NUMBER = 72
SUITE_NAME = "home_area_shot_prefix_clock_and_deflection"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "home-area-shot-session-tests",
    "classic-home-area-runtime-tests",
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
        [str(phase_exe), "--home-area-shot", str(pack_path)],
        input=payload,
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"--home-area-shot exited {proc.returncode}:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
    lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"--home-area-shot returned {len(lines)} lines for {len(requests)} requests")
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
    stubs: Sequence[int] = (0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xC515, 0xC54E, 0xC54B, 0xC509, 0xC600),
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
    ram[0x5F7:0x5F9] = (137).to_bytes(2, "little")
    ram[0x5F9] = 10
    ram[0x5FB] = 0
    ram[0x5FD] = 1
    ram[0x5FF] = 0
    ram[0x600:0x606] = bytes((2, 11, 12, 0, 0, 0))
    ram[0x606:0x60B] = bytes((0, 0, 0, 0, 0))
    ram[0x60B:0x610] = bytes((3, 3, 255, 255, 255))
    ram[0x610:0x61C] = bytes(12)
    ram[0x614] = 1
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
    ram[0x43B:0x440] = bytes((0, 0, 0, 0, 0))
    ram[0x440] = 0
    ram[0x443:0x449] = bytes((0, 0, 0, 0, 0, 0))
    ram[0x449:0x450] = bytes((0, 0, 0, 0, 0, 2, 0))
    ram[0x454:0x456] = (1234).to_bytes(2, "little")
    ram[0x454 + 20:0x454 + 22] = (0x012B).to_bytes(2, "little")
    ram[0x8E] = 0
    ram[0x532] = 0
    ram[0x32:0x34] = (0).to_bytes(2, "little")
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 35 if idx == 0 else 82
            ram[rec + 1:rec + 3] = (512).to_bytes(2, "little")
            ram[rec + 3] = 5
            px = 24 if idx == 0 else 232
            ram[rec + 5:rec + 7] = bytes((0, px))
            ram[rec + 7:rec + 9] = bytes((0, 124))
            ram[rec + 9:rec + 11] = bytes(2)
            continue
        ram[rec] = 2 if idx < 11 else 5
        ram[rec + 1:rec + 3] = (600).to_bytes(2, "little")
        ram[rec + 3] = 5
        px = 188 if idx < 11 else 196
        py = 124
        ram[rec + 5:rec + 7] = ((px << 8) | 17).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = ((py << 8) | 211).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes(2)
    ram[0x634], ram[0x635] = 0x11, 196
    ram[0x636], ram[0x637] = 0x22, 124
    ram[0x5FE] = _field_cell(196, 124)
    return ram


def _read_rom_quarter_wave(prg: bytes, deps: dict) -> List[int]:
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [30, 31]
    return [int(mem[0xCE4A + 2 * i]) | (int(mem[0xCE4A + 2 * i + 1]) << 8) for i in range(64)]


def _verify_home_area_defense_choice_and_effect(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify choose_home_area_shot_defense_choice (28:$85B5 & 28:$868E/$B8AE) & F3 stamina effect."""
    base = _build_base_ram(prg, deps)
    opts = {"keeper_area_present": True, "clear_special_aliases": True}

    # 1. F3 presentation effect across boundary & randomized cases
    effect_reqs: List[Dict[str, Any]] = []
    effect_expected: List[Tuple[int, bool]] = []
    for eff in (0, 4, 128, 132, 160, 200, 252):
        for r1 in (0, 1, 32, 63, 64, 127, 128, 255):
            for stam in (0, 32, 64, 500):
                rng = (eff & 252) >> 1
                mapped = (r1 % rng + rng) if rng else 0
                hit = mapped >= 128
                out_stam = max(0, stam - 64) if hit else stam
                effect_reqs.append({"version": "CMJHAS1", "op": "apply_effect", "stamina": stam, "effect": eff, "random_first": r1})
                effect_expected.append((out_stam, hit))
    eff_res = _run_batch(phase_exe, pack_path, effect_reqs)
    for idx, (exp_s, exp_h) in enumerate(effect_expected):
        got = eff_res[idx]
        if not got["ok"] or got["stamina"] != exp_s or got["hit"] != exp_h:
            raise RuntimeError(f"apply_effect mismatch at {idx}: {got} vs ({exp_s}, {exp_h})")

    # 2. Keeper choice (id=11, 28:$85B5 with $0621=1) and field choice (id=12..21, 28:$868E/$B8AE)
    choice_reqs: List[Dict[str, Any]] = []
    rom_choices: List[Tuple[int, int]] = []
    for ktype in (35, 42, 82, 0):
        for r1 in (0, 1, 2, 3, 4, 5, 6, 7):
            rr = bytearray(base)
            rr[0x300 + 12 * 11] = ktype
            rr[0xE2] = r1
            rom_init, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x8A62, a_in=11,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            rom_r, _, _, _, _, _ = _run_6502(
                prg, deps, rom_init, bank6=28, bank7=29, entry_pc=0x85B5,
                stop_fn=lambda b, pc, m, c: pc == 0x0200,
            )
            act = rom_r[0x43D]
            sub = rom_r[0x43E]
            rom_choices.append((act, sub))
            choice_reqs.append({"version": "CMJHAS1", "op": "choose_defense", "defender": 11, "ram_hex": bytes(rr).hex(), "entry_phase": 78, "ram_options": opts})

    for ftype, bx, by in ((1, 196, 124), (2, 180, 116), (4, 188, 132)):
        for r1 in (0, 1, 2, 3, 5, 7):
            rr = bytearray(base)
            rr[0x300 + 12 * 12] = ftype
            rr[0x635], rr[0x637] = bx, by
            rr[0x5FE] = _field_cell(bx, by)
            rr[0xE2] = r1
            rom_r, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x863F, a_in=12,
                stop_fn=lambda b, pc, m, c: b == 28 and pc == 0x86AC,
            )
            cand = rom_r[0x43D]
            if cand == 0:
                exp_act, exp_sub = 5, 0
            elif cand == 1:
                exp_act, exp_sub = 3, 0
            elif cand == 3:
                exp_act, exp_sub = 3, 1
            elif cand == 2:
                exp_act = 2
                # Query 28:$800C for field defense action 2 special option
                rom_sp, _, _, _, _, _ = _run_6502(
                    prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x800C, a_in=12, x_in=2,
                    stop_fn=lambda b, pc, m, c: pc == 0x0200,
                )
                cnt = rom_sp[0x430]
                exp_sub = rom_sp[0x431] if cnt > 0 else 0
            else:
                raise RuntimeError(f"Unexpected 28:$868E cand={cand}")
            rom_choices.append((exp_act, exp_sub))
            choice_reqs.append({"version": "CMJHAS1", "op": "choose_defense", "defender": 12, "ram_hex": bytes(rr).hex(), "entry_phase": 78, "ram_options": opts})

    # Atomic out-of-range defender rejection
    choice_reqs.append({"version": "CMJHAS1", "op": "choose_defense", "defender": 10, "ram_hex": bytes(base).hex(), "entry_phase": 78, "ram_options": opts})

    ch_res = _run_batch(phase_exe, pack_path, choice_reqs)
    for idx, (exp_a, exp_s) in enumerate(rom_choices):
        got = ch_res[idx]
        if not got["ok"] or got["action"] != exp_a or got["raw_subtype"] != exp_s:
            raise RuntimeError(f"choose_defense mismatch at {idx}: {got} vs ({exp_a}, {exp_s})")
    if ch_res[-1]["ok"]:
        raise RuntimeError(f"choose_defense accepted defender=10: {ch_res[-1]}")

    return {"apply_effect_cases": len(effect_reqs), "ai_defense_choice_cases": len(rom_choices), "negative_rejections": 1}


def _verify_home_area_prefix_contact_and_clock(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify prepare_attack (26:$829D->$8F72), prefix script/wait loop, compare_defender, contact clock & F3 ack."""
    base = _build_base_ram(prg, deps)
    base[0x618] = 1
    opts = {"keeper_area_present": True, "clear_special_aliases": True}

    # Verify prepare_attack for action=0 (shot) and action=1 (pass) vs 6502 26:$8F72
    prep_reqs = []
    rom_preps = []
    for act, r1, r2 in ((0, 20, 31), (1, 88, 17)):
        rr = bytearray(base)
        rr[0x43B] = act
        rr[0xE2], rr[0xE3] = r1, r2
        rr[0x600:0x603] = bytes((2, 11, 12))
        rr[0x60B:0x60D] = bytes((3, 3))
        r_mv, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(rr), bank6=28, bank7=29, entry_pc=0x819D, a_in=6,
            stop_fn=lambda b, pc, m, c: pc == 0x0200,
        )
        r_en, _, _, _, _, _ = _run_6502(
            prg, deps, r_mv, bank6=26, bank7=27, entry_pc=0x829D,
            stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x82A0,
        )
        r_pw, _, _, _, _, _ = _run_6502(
            prg, deps, r_en, bank6=26, bank7=27, entry_pc=0x8EE9, a_in=act,
            stop_fn=lambda b, pc, m, c: pc == 0x0200,
        )
        rom_preps.append((
            int.from_bytes(r_en[0x300 + 12 * 6 + 1:0x300 + 12 * 6 + 3], "little"),
            int.from_bytes(r_pw[0x61C:0x61E], "little"),
            int.from_bytes(r_mv[0x43F:0x441], "little"),
            int.from_bytes(r_mv[0x32:0x34], "little"),
        ))
        req_opts = dict(opts)
        if act == 1:
            req_opts["area_ai_target"] = [7, _field_cell(160, 124), 0]
        prep_reqs.append({"version": "CMJHAS1", "op": "prepare_attack", "ram_hex": bytes(rr).hex(), "entry_phase": 78, "ram_options": req_opts})

    prep_res = _run_batch(phase_exe, pack_path, prep_reqs)
    for idx, (exp_stam, exp_pow, exp_cost, exp_base) in enumerate(rom_preps):
        got = prep_res[idx]
        if (not got["ok"] or got["phase"] != 79 or got["stamina_owner"] != exp_stam
                or got["power"] != exp_pow or got["move_cost43f"] != exp_cost or got["prepared_strength32"] != exp_base):
            raise RuntimeError(f"prepare_attack {idx} mismatch: {got} vs {(exp_stam, exp_pow, exp_cost, exp_base)}")

    # Double-prepare rejection preserves state atomically
    double_prep = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_attack", "session_hex": prep_res[0]["session_hex"]}])[0]
    if double_prep["ok"] or double_prep.get("session_hex") != prep_res[0]["session_hex"]:
        raise RuntimeError(f"prepare_attack allowed double prepare: {double_prep}")

    # Prefix begin -> ack -> compare_defender -> contact clock (normal & added time) -> ack_contact (2x F3) -> advance_defender
    rr_loop = bytearray(base)
    rr_loop[0x43B] = 0
    rr_loop[0x5F7:0x5F9] = (1).to_bytes(2, "little")  # force added_time on 1st contact!
    rr_loop[0x5F9] = 10
    rr_loop[0x600:0x603] = bytes((2, 11, 12))
    rr_loop[0x60B:0x60D] = bytes((3, 6))  # keeper action=3, field defender 12 skips (action=6)
    rr_loop[0xE2], rr_loop[0xE3] = 200, 150  # high r1/r2 so action=3 loses or draws

    p0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_attack", "ram_hex": bytes(rr_loop).hex(), "entry_phase": 78, "ram_options": opts}])[0]
    b0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "begin_prefix", "session_hex": p0["session_hex"]}])[0]
    # Defender 12 has action=6, so script 2 emitted only for keeper 11!
    exp_pres = [("script", 1, 0), ("script", 2, 11), ("wait_frames", 20, 0), ("script", 4, 0), ("wait_frames", 1, 0)]
    got_pres = [(p["kind"], p["id"], p["slot"]) for p in b0["presentation"]]
    if not b0["ok"] or b0["phase"] != 80 or got_pres != exp_pres:
        raise RuntimeError(f"begin_prefix presentation mismatch: {b0['presentation']} vs {exp_pres}")

    a0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_prefix", "session_hex": b0["session_hex"], "presentation": {"facing": 64, "motion": 2}}])[0]
    if not a0["ok"] or a0["phase"] != 81 or a0["opposing_player"] != 12 or a0["area_defender_cursor"] != 0:
        raise RuntimeError(f"ack_prefix failed: {a0}")

    c0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "compare_defender", "session_hex": a0["session_hex"]}])[0]
    if not c0["ok"] or c0["phase"] != 82 or c0["opposing_player"] != 11 or c0["area_contact_result"] is None:
        raise RuntimeError(f"compare_defender 0 failed: {c0}")

    # Verify contact clock hitting added_time -> resume_contact_clock
    cc0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_contact_clock", "session_hex": c0["session_hex"]}])[0]
    if not cc0["ok"] or cc0["phase"] != 84 or cc0["clock"] != "added_time_presentation":
        raise RuntimeError(f"advance_contact_clock added_time mismatch: {cc0}")
    rc0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "resume_contact_clock", "session_hex": cc0["session_hex"]}])[0]
    if not rc0["ok"] or rc0["phase"] != 83 or rc0["clock"] != "ready":
        raise RuntimeError(f"resume_contact_clock mismatch: {rc0}")

    ac0 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJHAS1", "op": "ack_contact", "session_hex": rc0["session_hex"],
        "presentation": {"facing": 64, "motion": 1, "result_effect_random_first": [10, 200]},
    }])[0]
    if not ac0["ok"] or ac0["phase"] != 86:
        raise RuntimeError(f"ack_contact mismatch: {ac0}")

    adv0 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_defender", "session_hex": ac0["session_hex"]}])[0]
    expected_lcc = 1 if c0["area_contact_result"] < 3 else 0
    if c0["area_contact_result"] < 2:
        if not adv0["ok"] or adv0["phase"] != 87 or adv0["last_carrier_cell"] != expected_lcc or adv0["area_defender_cursor"] != 1:
            raise RuntimeError(f"advance_defender 0 mismatch: {adv0}")
        # Second defender skips (action=6) -> keeper_area_prefix_done (phase 88)
        c1 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "compare_defender", "session_hex": adv0["session_hex"]}])[0]
        if not c1["ok"] or c1["phase"] != 88 or c1["area_defender_cursor"] != 2:
            raise RuntimeError(f"compare_defender skip (action=6) mismatch: {c1}")
    else:
        if not adv0["ok"] or adv0["phase"] != 89:
            raise RuntimeError(f"advance_defender terminal mismatch: {adv0}")

    return {"prepare_attack_cases": len(rom_preps), "prefix_loop_steps": 8, "negative_rejections": 1}


def _verify_home_area_prefix_clock_dispatch_and_deflection(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify prefix clock (26:$908E/$9109), dispatch, attack clock continuations, pass flight, deflection race & recovery."""
    base = _build_base_ram(prg, deps)
    opts = {"keeper_area_present": True, "clear_special_aliases": True}
    qw = _read_rom_quarter_wave(prg, deps)

    # 1. Verify prefix_clock against ROM 26:$908E table for nonempty (count=1) and empty pass (26:$9109)
    rom_26 = deps["ObservedCartridge"](prg, bytes(2048), None, set())
    rom_26.registers[6:8] = [26, 27]
    prefix_table = [int(rom_26[0x908E + i]) for i in range(7)]
    empty_pass_elapsed = int(rom_26[0x9109 + 1])

    clock_cases = []
    for act, count, exp_dt in ((0, 1, prefix_table[0]), (4, 1, prefix_table[4]), (1, 0, empty_pass_elapsed)):
        rr = bytearray(base)
        rr[0x43B] = act
        rr[0x5F7:0x5F9] = (137).to_bytes(2, "little")
        rr[0x600] = count
        if count == 0:
            rr[0x601:0x606] = bytes(5)
            rr[0x60B:0x610] = bytes((255, 255, 255, 255, 255))
        else:
            rr[0x601] = 12
            rr[0x60B] = 6
        rr[0x616] = count
        req_opts = dict(opts)
        if act == 1:
            req_opts["area_ai_target"] = [7, _field_cell(160, 124), 0]
        res = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_prefix_clock", "ram_hex": bytes(rr).hex(), "entry_phase": 88, "ram_options": req_opts}])[0]
        if not res["ok"] or res["phase"] != 90 or res["clock_remaining"] != (137 - exp_dt) or res["elapsed"] != exp_dt:
            raise RuntimeError(f"advance_prefix_clock (act={act}, count={count}) mismatch: {res} vs dt={exp_dt}")
        clock_cases.append(res)

    # 2. Dispatch -> ack_attack -> attack_clock continuations:
    #    (a) action=0 -> shot_approach_ready (phase 45)
    d_shot = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": clock_cases[0]["session_hex"]}])[0]
    if not d_shot["ok"] or d_shot["phase"] != 93:
        raise RuntimeError(f"dispatch shot failed: {d_shot}")
    ack_shot = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_attack", "session_hex": d_shot["session_hex"], "presentation": {"facing": 64, "motion": 0}}])[0]
    if not ack_shot["ok"] or ack_shot["phase"] != 45 or ack_shot["menu_route"] != 0:
        raise RuntimeError(f"ack_attack shot_approach_ready failed: {ack_shot}")

    #    (b) action=4 -> area_action4_control_pending (when no action=5 field defenders)
    d_a4 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": clock_cases[1]["session_hex"]}])[0]
    ack_a4 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_attack", "session_hex": d_a4["session_hex"], "presentation": {"facing": 64, "motion": 0}}])[0]
    if not ack_a4["ok"] or ack_a4["phase"] != 103:
        raise RuntimeError(f"ack_attack action4 control failed: {ack_a4}")

    #    (c) action=1 -> ordinary_pass_flight_target -> begin_pass_flight (30:$DE5E)
    d_pass = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": clock_cases[2]["session_hex"]}])[0]
    ack_pass = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_attack", "session_hex": d_pass["session_hex"], "presentation": {"facing": 64, "motion": 0}, "unopposed_defense_action": 6}])[0]
    if not ack_pass["ok"] or ack_pass["phase"] != 344:
        raise RuntimeError(f"ack_attack pass failed: {ack_pass}")
    flt_pass = _run_batch(phase_exe, pack_path, [{
        "version": "CMJHAS1", "op": "begin_pass_flight", "session_hex": ack_pass["session_hex"],
        "flight_pos": [0x11, 0x22, 0, 0], "distance": 4, "quarter_wave": qw,
    }])[0]
    if not flt_pass["ok"] or flt_pass["phase"] != 345 or flt_pass["shot_flight_dist"] != 4:
        raise RuntimeError(f"begin_pass_flight failed: {flt_pass}")

    #    (d) action=5 -> keeper_event_pending (r1 < 224) & keeper_event_projection_pending (r1 >= 224)
    for r1, exp_p in ((50, 597), (240, 599)):
        rr5 = bytearray(base)
        rr5[0x43B] = 5
        rr5[0xE2] = r1
        rr5[0x600] = 0
        rr5[0x601:0x606] = bytes(5)
        rr5[0x60B:0x610] = bytes((255, 255, 255, 255, 255))
        pc5 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_prefix_clock", "ram_hex": bytes(rr5).hex(), "entry_phase": 88, "ram_options": opts}])[0]
        d5 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": pc5["session_hex"]}])[0]
        ak5 = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_attack", "session_hex": d5["session_hex"], "presentation": {"facing": 64, "motion": 0}, "unopposed_defense_action": 6}])[0]
        if not ak5["ok"] or ak5["phase"] != exp_p:
            raise RuntimeError(f"ack_attack action5 (r1={r1}) mismatch: {ak5} vs phase={exp_p}")

    # 3. Terminal code=3 (field non-intercept -> selected_defense_animation) -> prepare_deflection -> resolve_deflection_race -> recover_ball
    def reach_terminal(def_action: int) -> str:
        rr_t = bytearray(base)
        rr_t[0x618] = 1
        rr_t[0x43B] = 0
        rr_t[0x600:0x602] = bytes((1, 12))
        rr_t[0x60B] = def_action
        rr_t[0x300 + 12 * 6 + 1:0x300 + 12 * 6 + 3] = (10).to_bytes(2, "little")
        rr_t[0x300 + 12 * 12] = 28
        rr_t[0x300 + 12 * 12 + 1:0x300 + 12 * 12 + 3] = (600).to_bytes(2, "little")
        rr_t[0xE2], rr_t[0xE3] = 50, 250
        p = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_attack", "ram_hex": bytes(rr_t).hex(), "entry_phase": 78, "ram_options": opts}])[0]
        b = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "begin_prefix", "session_hex": p["session_hex"]}])[0]
        a = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_prefix", "session_hex": b["session_hex"], "presentation": {"facing": 64, "motion": 2}}])[0]
        c = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "compare_defender", "session_hex": a["session_hex"]}])[0]
        if not c["ok"] or c["area_contact_result"] != 3:
            raise RuntimeError(f"Expected terminal code=3 for def_action={def_action}, got {c}")
        cc = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_contact_clock", "session_hex": c["session_hex"]}])[0]
        ac = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_contact", "session_hex": cc["session_hex"], "presentation": {"facing": 64, "motion": 1, "result_effect_random_first": [10, 200]}}])[0]
        adv = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "advance_defender", "session_hex": ac["session_hex"]}])[0]
        if not adv["ok"] or adv["phase"] != 89:
            raise RuntimeError(f"Expected phase 89 for def_action={def_action}, got {adv}")
        return adv["session_hex"]

    term_def_hex = reach_terminal(0)
    td = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": term_def_hex}])[0]
    if not td["ok"] or td["phase"] != 29:
        raise RuntimeError(f"terminal code=3 dispatch failed: {td}")
    pd = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_deflection", "session_hex": td["session_hex"]}])[0]
    if not pd["ok"] or pd["phase"] != 33:
        raise RuntimeError(f"prepare_deflection failed: {pd}")
    rd = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "resolve_deflection_race", "session_hex": pd["session_hex"]}])[0]
    if not rd["ok"] or rd["phase"] not in (556, 35):
        raise RuntimeError(f"resolve_deflection_race failed: {rd}")
    if rd["phase"] == 35:
        rd = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "ack_deflection_timeout", "session_hex": rd["session_hex"], "presentation": {"facing": 64, "motion": 0}}])[0]
        if not rd["ok"] or rd["phase"] != 36:
            raise RuntimeError(f"ack_deflection_timeout failed: {rd}")
        rec = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "recover_ball", "session_hex": rd["session_hex"]}])[0]
        if not rec["ok"] or rec["phase"] not in (556, 5):
            raise RuntimeError(f"recover_ball from clearance_recovery_ready failed: {rec}")

    # 4. Terminal code=3 (intercept defense_action=2 -> player_control) -> prepare_control -> control_ready
    term_int_hex = reach_terminal(2)
    ti = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "dispatch", "session_hex": term_int_hex}])[0]
    if not ti["ok"] or ti["phase"] != 1:
        raise RuntimeError(f"terminal intercept dispatch failed: {ti}")
    pc = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_control", "session_hex": ti["session_hex"]}])[0]
    if not pc["ok"] or pc["phase"] != 9:
        raise RuntimeError(f"prepare_control failed: {pc}")

    # 5. Atomic rejection on invalid phase transition
    bad_ctrl = _run_batch(phase_exe, pack_path, [{"version": "CMJHAS1", "op": "prepare_control", "session_hex": pc["session_hex"]}])[0]
    if bad_ctrl["ok"] or bad_ctrl.get("session_hex") != pc["session_hex"]:
        raise RuntimeError(f"prepare_control did not reject atomically: {bad_ctrl}")

    return {
        "prefix_clock_cases": len(clock_cases),
        "continuation_branches": 5,
        "deflection_and_control_chains": 2,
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

    s1 = _verify_home_area_defense_choice_and_effect(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_home_area_prefix_contact_and_clock(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_home_area_prefix_clock_dispatch_and_deflection(prg, deps, phase_exe, resolved_pack)
    cxx_suites = _run_cxx_suites(resolved_build)
    elapsed = round(time.monotonic() - t0, 3)

    checks = [
        {"section": "1/4", "name": "home_area_defense_choice_and_effect", **s1},
        {"section": "2/4", "name": "home_area_prefix_contact_and_clock", **s2},
        {"section": "3/4", "name": "home_area_prefix_clock_dispatch_and_deflection", **s3},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 72 home-area defense/effect ({s1['ai_defense_choice_cases']}+{s1['apply_effect_cases']}), "
        f"prefix/contact ({s2['prepare_attack_cases']}+{s2['prefix_loop_steps']}), "
        f"clock/dispatch/deflection ({s3['prefix_clock_cases']}+{s3['continuation_branches']}+{s3['deflection_and_control_chains']}), "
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
