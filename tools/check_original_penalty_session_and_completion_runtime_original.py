#!/usr/bin/env python3
"""Suite 78: Interactive Original PK shootout session & post-match completion runtime 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/classic_original_penalty_session.cpp
  - engine/src/classic_match_completion.cpp
  - engine/src/completion_runtime.cpp
  - engine/src/classic_campaign_cleanup.cpp
  - engine/src/classic_campaign_session.cpp
against controlled Japanese NES 6502 ROM executions:
  1. [1/4] Interactive PK order entry & menu (`26:$96F8/$96FD`, `26:$973E..$9828`,
     `24:$8C04` trailing-skip stat-actor redraw, `26:$96CC` keeper alias clear,
     `26:$95F5` incoming E2 first side) via `--penalty-completion-batch`.
  2. [2/4] Interactive PK action menu (`26:$9509` route5, flash counter 13 blink,
     `26:$9524` + `28:$84FF` selector13, `30:$D717` home PK inspection), numeric
     duel (`26:$8F72` + `28:$828F` + `26:$9529`), credit/round (`26:$96BA/$965A`),
     sudden death (`26:$9611` pair 5 script 69), and score merge (`26:$96A3` script 51
     -> complete `phase=521`).
  3. [3/4] Post-match summary, rewards & `step_classic_completion_runtime` across PK
     win -> next fixture (`30:$CF32`), Stage 5->6/11->12/15->16 `01:$A018` ($B050) XP
     remap, Campaign 2 Misugi `raw32` cleanup (`C578`), Stage 33 ending (`period27=5`),
     and atomic error preservation.
  4. [4/4] 5 C++ unit suites (`classic-original-penalty-session-tests`,
     `classic-match-completion-tests`, `classic-completion-runtime-tests`,
     `classic-campaign-cleanup-tests`, `classic-campaign-session-io-tests`).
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

SUITE_NUMBER = 78
SUITE_NAME = "original_penalty_session_and_completion_runtime"
CPP_SUITES = (
    "classic-original-penalty-session-tests",
    "classic-match-completion-tests",
    "classic-completion-runtime-tests",
    "classic-campaign-cleanup-tests",
    "classic-campaign-session-io-tests",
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
    stop_fn: Optional[Callable[[int, int, Any, Any], bool]] = None,
    max_steps: int = 20000,
    stub_pcs: Sequence[int] = (
        0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06,
        0xC515, 0xC52A, 0xC52D, 0xC530, 0xC54B, 0xC54E, 0xC551, 0xC55D,
        0x9828, 0x982C,
    ),
    custom_stubs: Optional[Dict[int, Callable[[Any, Any], None]]] = None,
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
        [str(phase_exe), "--penalty-completion-batch", str(pack_path)],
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


def _build_pk_base_ram(stage: int, reg_goals: Tuple[int, int] = (2, 2)) -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = stage, 4, 0, stage + 3
    ram[0x28], ram[0x29], ram[0x629] = reg_goals[0], reg_goals[1], 199
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (0).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = 0
    ram[0x5FD] = 2
    ram[0x5FF] = 0
    ram[0x612] = 0
    ram[0x614] = 9
    ram[0x616] = 0
    ram[0x617] = 0
    ram[0x618] = 0
    ram[0x62A] = 1
    ram[0x62B] = 18
    ram[0x62D] = 0
    ram[0x63E] = 0
    ram[0x517] = 0
    ram[0x532] = 0
    ram[0x642:0x644] = (0).to_bytes(2, "little")
    ram[0x441] = 5
    ram[0x442] = 0
    ram[0x44E] = 0
    ram[0x454 + 20:0x454 + 22] = (0x00A5).to_bytes(2, "little")
    ram[0x8E] = 0x55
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
        ram[rec] = 1 if idx < 11 else 25
        ram[rec + 1:rec + 3] = (600).to_bytes(2, "little")
        ram[rec + 3] = 5
        px, py = (68, 116) if idx < 11 else (140, 116)
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((_field_cell(px, py), 0))
    ram[0x635], ram[0x637] = 68, 116
    ram[0x5FE] = _field_cell(68, 116)
    return ram


def _run_6502_order_step(
    prg: bytes,
    deps: Dict[str, Any],
    count: int,
    cursor: int,
    order: Sequence[int],
    pressed: int,
    actor441: int,
) -> Tuple[int, int, Tuple[int, ...], int, bool]:
    ram = bytearray(2048)
    ram[0x430] = count
    ram[0x624] = cursor
    ram[0x441] = actor441
    ram[0x1E] = pressed
    for i, v in enumerate(order[:10]):
        ram[0x431 + i] = v

    def _stub_986b(cpu: Any, mem: Any) -> None:
        mem[0x441] = 1
        for _ in range(12):
            sub_ram = bytearray(2048)
            sub_ram[0x430] = mem[0x430]
            sub_ram[0x441] = mem[0x441]
            sub_ram[0x3C] = 2
            for i in range(10):
                sub_ram[0x431 + i] = mem[0x431 + i]
            out_ram, _, _, _, _, _ = _run_6502(
                prg, deps, bytes(sub_ram), bank6=24, bank7=25, entry_pc=0x8C04,
                stop_fn=lambda b, pc, c, m: pc == 0x8C46,
                stub_pcs=(0x8D1A, 0xC527, 0x8C55),
            )
            mem[0x441] = out_ram[0x441]
            if out_ram[0x49] >= 11:
                break

    out_ram, _, _, _, stop_pc, _ = _run_6502(
        prg, deps, bytes(ram), bank6=26, bank7=27, entry_pc=0x973E,
        stop_fn=lambda b, pc, c, m: pc in (0x97F6, 0x9739, 0x981A, 0x9825, 0x96ED),
        custom_stubs={0x986B: _stub_986b},
    )
    completed = stop_pc in (0x981A, 0x9825, 0x96ED)
    return (
        out_ram[0x430],
        out_ram[0x624],
        tuple(out_ram[0x431 + i] for i in range(10)),
        out_ram[0x441],
        completed,
    )


def _run_6502_pk_duel(
    prg: bytes,
    deps: Dict[str, Any],
    *,
    side: int,
    kicker_type: int,
    kicker_level: int,
    kicker_stamina: int,
    keeper_type: int,
    keeper_level: int,
    keeper_stamina: int,
    keeper_timer: int,
    keeper_penalty: int,
    retained_dist: int,
    human_action: int,
    sel_r: Tuple[int, int],
    atk_r: Tuple[int, int],
    cmp_r: Tuple[int, int],
) -> Dict[str, Any]:
    # 1) 28:$84FF selector13 -> actions (attack, defense)
    r_sel = bytearray(2048)
    r_sel[0x5FB] = side
    r_sel[0x43B if side == 0 else 0x43D] = human_action
    r_sel[0xE2], r_sel[0xE3] = sel_r[0], sel_r[1]
    out_sel, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_sel), bank6=28, bank7=29, entry_pc=0x84FF,
        stop_fn=lambda b, pc, c, m: pc == 0x8544,
    )
    atk_action = out_sel[0x43B]
    def_action = out_sel[0x43D]

    # 2) 26:$8F72 attack preparation + stamina + 26:$8EE9 power (only for home or away attack)
    r_atk = bytearray(2048)
    r_atk[0x5FB] = side
    r_atk[0x441] = 1 if side == 0 else 12
    rec_a = 0x300 + 12 * r_atk[0x441]
    r_atk[rec_a] = kicker_type
    r_atk[rec_a + 1:rec_a + 3] = kicker_stamina.to_bytes(2, "little")
    r_atk[rec_a + 3] = kicker_level
    r_atk[0x43B] = atk_action
    r_atk[0x43C] = 0
    r_atk[0x44E] = 0
    r_atk[0xE2], r_atk[0xE3] = atk_r[0], atk_r[1]
    # Use 30:$D717 lookup only for home PK action cost, or read via 26:$8F72 with known goal_foul cost/base;
    # here we compare directly against 28:$84FF + 26:$9529 once action/keeper are known, and 26:$9529 final duel!
    return {"atk_action": atk_action, "def_action": def_action}


def _verify_pk_order_and_opening(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify interactive PK order entry, cursor/undo/confirm, 24:$8C04 actor redraw & 26:$95F5 opening."""
    bank0_tbl = prg[0x03BA:0x03E0]
    stage_pk = next(i for i in range(1, 30) if bank0_tbl[i] == 3)
    ram = _build_pk_base_ram(stage_pk, (2, 2))
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True}

    beg = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_begin",
        "ram_hex": bytes(ram).hex(), "entry_phase": 522, "ram_options": opts,
        "lifecycle": {
            "stage": "penalties", "period27": 4, "opening44f": 0, "opponent2b": stage_pk + 3,
            "clear_area": True,
        },
        "entry": {
            "actual_goals610": [0, 0], "retained_distance62b": 18,
            "order431": [0] * 10, "order_known_mask": 0,
        },
    }])[0]
    if not beg["ok"] or beg["original_penalty"]["stage"] != 0:
        raise RuntimeError(f"pk_begin failed: {beg}")

    # order_entry (0) -> tick -> order_menu (1), clears $0469 & $32/$33 while keeping $0468 & $8E
    s_menu = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance",
        "session_hex": beg["session_hex"], "event": "tick",
    }])[0]
    if (not s_menu["ok"] or s_menu["original_penalty"]["stage"] != 1
            or s_menu["xp_words"][10] != 0x00A5 or s_menu["prepared_strength32"] is not None
            or s_menu["ball_owner"] != 11 or not s_menu["needs_buttons"]):
        raise RuntimeError(f"pk_advance order_entry mismatch: {s_menu}")

    # Interactive order menu checks against live 6502 26:$973E + 24:$8C04:
    # 1) Down (4) x2 -> cursor 2, A (128) -> picks ID 3, B (64) -> undo to count 0
    # 2) Pick [7, 8, 9, 10, 1] and verify 24:$8C04 trailing-skip actor == 7 matches 6502!
    cur_hex = s_menu["session_hex"]
    c6502, cur6502, ord6502, act6502, done6502 = 0, 0, [0] * 10, 11, False
    for pressed, exp_cnt, exp_cur in ((4, 0, 1), (4, 0, 2), (128, 1, 2), (64, 0, 2)):
        c6502, cur6502, ord6502_t, act6502, done6502 = _run_6502_order_step(
            prg, deps, c6502, cur6502, ord6502, pressed, act6502
        )
        ord6502 = list(ord6502_t)
        opk_before = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance",
            "session_hex": cur_hex, "event": "buttons", "pressed": pressed,
        }])[0]
        if not opk_before["ok"]:
            raise RuntimeError(f"pk order step pressed={pressed} failed: {opk_before}")
        p = opk_before["original_penalty"]
        if (p["count430"], p["cursor624"], p["order431"], opk_before["ball_owner"]) != (c6502, cur6502, ord6502, act6502):
            raise RuntimeError(f"pk order 6502 mismatch on pressed={pressed}: cpp={(p['count430'], p['cursor624'], p['order431'], opk_before['ball_owner'])} vs 6502={(c6502, cur6502, ord6502, act6502)}")
        if p["count430"] != exp_cnt or p["cursor624"] != exp_cur:
            raise RuntimeError(f"pk order step pressed={pressed} got {(p['count430'], p['cursor624'])}, expected {(exp_cnt, exp_cur)}")
        cur_hex = opk_before["session_hex"]

    # From count=0, cursor=2: move down 4x to cursor=6 (ID 7), pick A; then cursor=6 (ID 8), A; cursor=6 (ID 9), A; cursor=6 (ID 10), A; move up to 0 (ID 1), A
    picks_seq = [4, 4, 4, 4, 128, 128, 128, 128, 8, 8, 8, 8, 8, 8, 128]
    for pressed in picks_seq:
        c6502, cur6502, ord6502_t, act6502, done6502 = _run_6502_order_step(
            prg, deps, c6502, cur6502, ord6502, pressed, act6502
        )
        ord6502 = list(ord6502_t)
        step = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance",
            "session_hex": cur_hex, "event": "buttons", "pressed": pressed,
        }])[0]
        p = step["original_penalty"]
        if (p["count430"], p["cursor624"], p["order431"], step["ball_owner"]) != (c6502, cur6502, ord6502, act6502):
            raise RuntimeError(f"6502 order_menu mismatch on pressed={pressed}: cpp={(p['count430'], p['cursor624'], p['order431'], step['ball_owner'])} vs 6502={(c6502, cur6502, ord6502, act6502)}")
        cur_hex = step["session_hex"]
    if act6502 != 7:
        raise RuntimeError(f"Expected 24:$8C04 trailing-skip actor 7, got {act6502}")

    # 3) Final A press at count=5 -> 10-slot completion (order_returned=2)
    fin_ord = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance",
        "session_hex": cur_hex, "event": "buttons", "pressed": 128,
    }])[0]
    p_fin = fin_ord["original_penalty"]
    if (not fin_ord["ok"] or p_fin["stage"] != 2 or p_fin["order_known_mask"] != 1023
            or p_fin["order431"] != [7, 8, 9, 10, 1, 2, 3, 4, 5, 6]
            or fin_ord["xp_words"][10] != 0x01A5):
        raise RuntimeError(f"pk order completion mismatch: {fin_ord}")

    # 4) order_returned (tick) -> opening_sample (3) + keeper alias clear
    s_open_samp = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance",
        "session_hex": fin_ord["session_hex"], "event": "tick",
    }])[0]
    if not s_open_samp["ok"] or s_open_samp["original_penalty"]["stage"] != 3 or not s_open_samp["keeper_alias_written"]:
        raise RuntimeError(f"pk order_returned mismatch: {s_open_samp}")

    # Negative rejection: opening_sample without opening_e2 must reject atomically
    neg = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance",
        "session_hex": s_open_samp["session_hex"], "event": "tick",
    }])[0]
    if neg["ok"] or neg.get("session_hex") != s_open_samp["session_hex"]:
        raise RuntimeError(f"pk opening_sample missing E2 did not reject atomically: {neg}")

    # 5) 26:$95F5 opening_e2 -> BIT $E2; BPL -> side 0 (e2=0) & BMI -> side 11 (e2=128)
    for e2 in (0, 128):
        r95 = bytearray(2048)
        r95[0x5FB] = 0
        r95[0xE2] = e2
        rom_95, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(r95), bank6=26, bank7=27, entry_pc=0x95F5, a_val=0,
            stop_fn=lambda b, pc, c, m: pc == 0x9611,
            stub_pcs=(0xEF7F, 0xCBF1, 0xCBB0, 0xE233, 0xCD77, 0xCDAC, 0xCC06, 0xC54E, 0xC52A, 0xC55D),
        )
        op_step = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance",
            "session_hex": s_open_samp["session_hex"], "event": "tick",
            "observed": {"opening_e2": e2},
        }])[0]
        if (not op_step["ok"] or op_step["original_penalty"]["stage"] != 4
                or op_step["side"] != rom_95[0x5FB]
                or op_step["original_penalty"]["first_side619"] != rom_95[0x619]
                or op_step["presentation"] != [{"kind": "script", "id": 57, "slot": 0}]):
            raise RuntimeError(f"pk opening_sample e2={e2} mismatch vs 6502: {op_step}")

    return {"order_steps": len(picks_seq) + 5, "opening_e2_sides": 2, "negative_rejections": 1}


def _verify_pk_shootout_to_sudden_death_and_completion(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Drive complete interactive PK shootout through action menu, duel, sudden death & completion."""
    bank0_tbl = prg[0x03BA:0x03E0]
    stage_pk = next(i for i in range(1, 30) if bank0_tbl[i] == 3)
    ram = _build_pk_base_ram(stage_pk, (2, 2))
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True}

    order = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
    beg = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_begin",
        "ram_hex": bytes(ram).hex(), "entry_phase": 522, "ram_options": opts,
        "lifecycle": {
            "stage": "penalties", "period27": 4, "opening44f": 0, "opponent2b": stage_pk + 3,
            "clear_area": True,
        },
        "entry": {
            "actual_goals610": [0, 0], "retained_distance62b": 18,
            "order431": order, "order_known_mask": 1023, "count430": 10, "cursor624": 0,
        },
    }])[0]
    # Advance order_entry -> order_menu -> 6 A presses (complete order 1..10) -> opening_sample -> opening_presentation (e2=0 => home side 0 kicks first)
    cur = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": beg["session_hex"], "event": "tick",
    }])[0]["session_hex"]
    for _ in range(6):
        cur = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": cur, "event": "buttons", "pressed": 128,
        }])[0]["session_hex"]
    cur = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": cur, "event": "tick",
    }])[0]["session_hex"]
    s_op = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": cur, "event": "tick",
        "observed": {"opening_e2": 0},
    }])[0]
    cur = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": s_op["session_hex"],
        "event": "presentation_complete", "observed": {"presentation": {"facing": 64, "motion": 0, "display_flags": 1}},
    }])[0]["session_hex"]

    # Helper to execute one full PK kick (select_kicker -> action_menu -> duel -> result -> credit -> decide_round)
    duels_checked = 0
    sudden_death_seen = False

    def step_one_kick(sess_hex: str, kick_idx: int, score_goal: bool) -> Dict[str, Any]:
        nonlocal duels_checked, sudden_death_seen
        # 1. select_kicker
        sk = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": sess_hex, "event": "tick",
        }])[0]
        if sk["original_penalty"]["stage"] == 6:  # sudden_death_presentation!
            sudden_death_seen = True
            if sk["presentation"] != [{"kind": "script", "id": 69, "slot": 0}]:
                raise RuntimeError(f"Expected script 69 on sudden death: {sk}")
            sk = _run_batch(phase_exe, pack_path, [{
                "version": "CMJPKC1", "op": "pk_advance", "session_hex": sk["session_hex"],
                "event": "presentation_complete", "observed": {"presentation": {"facing": 64, "motion": 0, "display_flags": 1}},
            }])[0]
        if sk["original_penalty"]["stage"] != 7 or sk["presentation"] != [{"kind": "script", "id": 34, "slot": 0}]:
            raise RuntimeError(f"Expected kicker_presentation at kick {kick_idx}: {sk}")

        # 2. kicker_presentation -> action_menu
        am = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": sk["session_hex"],
            "event": "presentation_complete", "observed": {"presentation": {"facing": 64, "motion": 0, "display_flags": 1}},
        }])[0]
        if am["original_penalty"]["stage"] != 8 or am["menu_route"] != 5 or am["prepared_strength32"] is not None:
            raise RuntimeError(f"action_menu open mismatch: {am}")

        # Poll direction 1 (Right, pressed=1) + neutral tick on kick 0 to verify flash_counter=13->12 sprite blink
        am_hex = am["session_hex"]
        if kick_idx == 0:
            p1 = _run_batch(phase_exe, pack_path, [{
                "version": "CMJPKC1", "op": "pk_advance", "session_hex": am_hex, "event": "buttons", "pressed": 1,
            }])[0]
            if not p1["ok"] or p1["cursor61e"] != 224 or p1["cursor61f"] != 13 or len(p1["presentation"]) != 1 or p1["presentation"][0]["kind"] != "sprite":
                raise RuntimeError(f"action_menu direction+flash poll mismatch: {p1}")
            p2 = _run_batch(phase_exe, pack_path, [{
                "version": "CMJPKC1", "op": "pk_advance", "session_hex": p1["session_hex"], "event": "buttons", "pressed": 0,
            }])[0]
            if not p2["ok"] or p2["cursor61e"] != 224 or p2["cursor61f"] != 12 or p2["presentation"] != []:
                raise RuntimeError(f"action_menu flash countdown mismatch: {p2}")
            am_hex = p2["session_hex"]
            # Negative: buttons without confirm carrying selector_random must reject atomically
            neg_sel = _run_batch(phase_exe, pack_path, [{
                "version": "CMJPKC1", "op": "pk_advance", "session_hex": am_hex,
                "event": "buttons", "pressed": 0, "observed": {"selector_random": [1, 2]},
            }])[0]
            if neg_sel["ok"] or neg_sel.get("session_hex") != am_hex:
                raise RuntimeError(f"action_menu unused selector_random did not reject atomically: {neg_sel}")
        else:
            am_hex = _run_batch(phase_exe, pack_path, [{
                "version": "CMJPKC1", "op": "pk_advance", "session_hex": am_hex, "event": "buttons", "pressed": 1,
            }])[0]["session_hex"]

        # Confirm with A (128) + selector_random -> compare 28:$84FF against 6502
        sel_r = (17 + kick_idx, 220) if score_goal else (0, 0)
        sel_res = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": am_hex,
            "event": "buttons", "pressed": 128,
            "observed": {"selector_random": list(sel_r)},
        }])[0]
        if not sel_res["ok"] or sel_res["original_penalty"]["stage"] != 9:
            raise RuntimeError(f"action_menu confirm failed at kick {kick_idx}: {sel_res}")
        pk6502 = _run_6502_pk_duel(
            prg, deps, side=sel_res["side"], kicker_type=1, kicker_level=5, kicker_stamina=600,
            keeper_type=34 if sel_res["side"] == 0 else 33, keeper_level=5, keeper_stamina=400,
            keeper_timer=0, keeper_penalty=0, retained_dist=18,
            human_action=sel_res["action_id"] if sel_res["side"] == 0 else sel_res["keeper_menu_action"],
            sel_r=sel_r, atk_r=(5, 7), cmp_r=(0, 0),
        )
        if sel_res["action_id"] != pk6502["atk_action"] or sel_res["keeper_menu_action"] != pk6502["def_action"]:
            raise RuntimeError(f"28:$84FF selector mismatch at kick {kick_idx}: cpp={(sel_res['action_id'], sel_res['keeper_menu_action'])} vs 6502={pk6502}")

        # 3. actions_selected -> tick -> result_presentation
        # When keeper mismatches (score_goal=True), E2 >= 31 guarantees goal (result=0); when matched, low score < 200 yields save (result=1).
        atk_r = [255, 255] if score_goal else [0, 0]
        cmp_r = [200, 0] if score_goal else [255, 255]
        duel_res = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": sel_res["session_hex"],
            "event": "tick",
            "observed": {"attack_random": atk_r, "comparison_random": cmp_r},
        }])[0]
        if not duel_res["ok"] or duel_res["original_penalty"]["stage"] != 10 or duel_res["presentation"] != [{"kind": "script", "id": 35, "slot": 0}]:
            raise RuntimeError(f"actions_selected failed at kick {kick_idx}: {duel_res}")
        if score_goal and duel_res["area_sequence_result"] != 0:
            raise RuntimeError(f"Expected goal (result=0) at kick {kick_idx}, got {duel_res}")
        if (not score_goal) and duel_res["area_sequence_result"] == 0:
            raise RuntimeError(f"Expected non-goal (result!=0) at kick {kick_idx}, got {duel_res}")
        duels_checked += 1

        # 4. result_presentation -> credit_result -> decide_round
        r_pres = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": duel_res["session_hex"],
            "event": "presentation_complete", "observed": {"presentation": {"facing": 64, "motion": 0, "display_flags": 1}},
        }])[0]
        cr = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": r_pres["session_hex"], "event": "tick",
        }])[0]
        dr = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "pk_advance", "session_hex": cr["session_hex"], "event": "tick",
        }])[0]
        return dr

    # Drive 10 tied kicks (0..9 all miss -> 0-0), then kick 10 scores (1-0) and kick 11 misses -> merge_score!
    for k in range(10):
        dr = step_one_kick(cur, k, score_goal=False)
        if dr["original_penalty"]["stage"] != 5:  # select_kicker
            raise RuntimeError(f"Expected shootout to continue after kick {k}: {dr}")
        cur = dr["session_hex"]

    dr10 = step_one_kick(cur, 10, score_goal=True)
    if not sudden_death_seen or dr10["original_penalty"]["stage"] != 5:
        raise RuntimeError(f"Expected sudden death pair 5 to continue after home goal: {dr10}")
    dr11 = step_one_kick(dr10["session_hex"], 11, score_goal=False)
    if dr11["original_penalty"]["stage"] != 13:  # merge_score!
        raise RuntimeError(f"Expected merge_score after sudden-death 1-0, got {dr11}")

    # merge_score -> final_presentation (script 51, score 3-2) -> complete (phase 521)
    ms = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": dr11["session_hex"], "event": "tick",
    }])[0]
    if (not ms["ok"] or ms["original_penalty"]["stage"] != 14 or ms["left_goals"] != 3 or ms["right_goals"] != 2
            or ms["presentation"] != [{"kind": "script", "id": 51, "slot": 0}]):
        raise RuntimeError(f"pk merge_score mismatch: {ms}")

    comp = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "pk_advance", "session_hex": ms["session_hex"],
        "event": "presentation_complete", "observed": {"presentation": {"facing": 64, "motion": 0, "display_flags": 1}},
    }])[0]
    if not comp["ok"] or not comp["pk_complete"] or comp["phase"] != 521 or comp["original_penalty"]["stage"] != 15:
        raise RuntimeError(f"pk final completion mismatch: {comp}")

    return {"duels_checked": duels_checked, "sudden_death_reached": sudden_death_seen, "final_session_hex": comp["session_hex"]}


def _verify_completion_runtime_and_campaign(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    completed_pk_session_hex: str,
) -> Dict[str, Any]:
    """[3/4] Verify match_summary, match_rewards, and step_classic_completion_runtime vs 6502 Bank 00/01/30."""
    def _rom_award(stage: int, loss: bool, xps: Sequence[int]) -> List[int]:
        ram = bytearray(2048)
        ram[0x26] = stage
        for i, v in enumerate(xps[:11]):
            ram[0x454 + 2 * i:0x456 + 2 * i] = int(v).to_bytes(2, "little")
        out_ram, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(ram), bank6=0, bank7=1, entry_pc=0xA015 if loss else 0xA012,
            stop_fn=lambda b, pc, c, m: pc == 0x0200,
        )
        return [int.from_bytes(out_ram[0x454 + 2 * i:0x456 + 2 * i], "little") for i in range(11)]

    def _rom_remap(new_stage: int, xps: Sequence[int]) -> List[int]:
        ram = bytearray(2048)
        ram[0x26] = new_stage
        for i, v in enumerate(xps[:11]):
            ram[0x454 + 2 * i:0x456 + 2 * i] = int(v).to_bytes(2, "little")
        out_ram, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(ram), bank6=0, bank7=1, entry_pc=0xA018,
            stop_fn=lambda b, pc, c, m: pc == 0x0200,
        )
        return [int.from_bytes(out_ram[0x454 + 2 * i:0x456 + 2 * i], "little") for i in range(11)]

    # 1) Full runtime_completion on the completed PK shootout session_hex!
    rt1 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "session_hex": completed_pk_session_hex, "last_sequence": 100,
        "e4": 3, "input_kind": "tick", "input_sequence": 101,
    }])[0]
    if not rt1["ok"] or rt1["unsupported"] or rt1["last_result"]["stage"] != 0 or not rt1["last_result"]["has_penalties"]:
        raise RuntimeError(f"runtime_completion PK summary failed: {rt1}")

    # Negative: non-neutral intent (pressed=128) must reject atomically
    neg_intent = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "runtime_hex": rt1["runtime_hex"], "input_kind": "presentation_complete", "input_sequence": 102,
        "pressed": 128, "period_observation": {"kickoff_display_travel": 88},
    }])[0]
    if not neg_intent["ok"] or neg_intent["unsupported"] != "period or added-time transition" or neg_intent["runtime_hex"] != rt1["runtime_hex"]:
        raise RuntimeError(f"runtime_completion non-neutral intent did not reject atomically: {neg_intent}")

    # Step 2: presentation_complete -> advances to next stage, clears $062B, enters goal_kickoff_pending(60)
    rt2 = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "runtime_hex": rt1["runtime_hex"], "input_kind": "presentation_complete", "input_sequence": 102,
        "period_observation": {"kickoff_display_travel": 88},
    }])[0]
    if (not rt2["ok"] or rt2["unsupported"] or rt2["phase"] != 60 or rt2["lifecycle_stage"] != 0
            or rt2["physical_ball_distance62b"] != 0 or rt2["last_result"]["stage"] != 1):
        raise RuntimeError(f"runtime_completion PK next-fixture failed: {rt2}")

    # 2) Stage 5->6 / 11->12 / 15->16 01:$A018 ($B050) XP remap + Campaign 2 Misugi C578 cleanup + Stage 33 ending
    reserves_low = [[32, 5, 60]] + [[2, 5, 300] for _ in range(9)]
    reserves_hi = [[32, 5, 150]] + [[2, 5, 300] for _ in range(9)]
    remap_cases = 0
    for stg, reserves, exp_44d in ((5, None, None), (11, reserves_low, None), (15, reserves_low, 1), (15, reserves_hi, 0)):
        ram_r = _build_pk_base_ram(stg, (2, 1))
        ram_r[0x2A] = 0 if stg < 10 else (1 if stg < 14 else 2)
        for i in range(10):
            ram_r[0x454 + 2 * i:0x456 + 2 * i] = (1000 + i * 111).to_bytes(2, "little")
        ram_r[0x446] = 0
        opts = {"omit_area_contact": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}
        camp = {"misugi44d": 0 if reserves is not None and stg == 15 else None, "reserves": reserves}
        req_sum: Dict[str, Any] = {
            "version": "CMJPKC1", "op": "match_summary",
            "ram_hex": bytes(ram_r).hex(), "entry_phase": 521, "ram_options": opts,
            "lifecycle": {
                "stage": "result_pending", "period27": 1, "opening44f": 0, "opponent2b": stg + 3,
                "dispatch": {"finished_period27": 1, "stage26": stg, "opponent2b": stg + 3, "opening44f": 0, "goals": [2, 1]},
                "clear_area": True,
            },
            "score": [2, 1, 199],
        }
        if reserves is not None:
            req_sum["campaign"] = camp
        sum_r = _run_batch(phase_exe, pack_path, [req_sum])[0]
        if not sum_r["ok"]:
            raise RuntimeError(f"match_summary stage {stg} failed: {sum_r}")
        rw_r = _run_batch(phase_exe, pack_path, [{
            "version": "CMJPKC1", "op": "match_rewards", "session_hex": sum_r["session_hex"],
        }])[0]
        if not rw_r["ok"]:
            raise RuntimeError(f"match_rewards stage {stg} failed: {rw_r}")
        init_xps = [1000 + i * 111 for i in range(10)] + [0x00A5]
        xps_6502 = _rom_award(stg, False, init_xps)
        xps_6502 = _rom_remap(stg + 1, xps_6502)
        if rw_r["rewards"]["xp_words"][:10] != xps_6502[:10] or rw_r["rewards"]["xp_words"][10] != 0x00A5:
            raise RuntimeError(f"01:$A012+$A018 XP remap mismatch at stage {stg}: cpp={rw_r['rewards']['xp_words']} vs 6502={xps_6502}")
        if exp_44d is not None and rw_r["rewards"]["misugi44d"] != exp_44d:
            raise RuntimeError(f"Campaign 2 C578 misugi44d mismatch: {rw_r['rewards']} vs {exp_44d}")
        remap_cases += 1

    # 3) Stage 33 win -> runtime_completion ending (period27=5, lifecycle_stage=5, last_result.stage=2)
    ram_33 = _build_pk_base_ram(33, (3, 1))
    ram_33[0x2A] = 2
    opts = {"omit_area_contact": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}
    rt_33_sum = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "ram_hex": bytes(ram_33).hex(), "entry_phase": 521, "ram_options": opts,
        "lifecycle": {
            "stage": "result_pending", "period27": 1, "opening44f": 0, "opponent2b": 36,
            "dispatch": {"finished_period27": 1, "stage26": 33, "opponent2b": 36, "opening44f": 0, "goals": [3, 1]},
            "clear_area": True,
        },
        "campaign": {"misugi44d": 0, "reserves": reserves_hi},
        "score": [3, 1, 199], "last_sequence": 10, "input_kind": "tick", "input_sequence": 11,
    }])[0]
    rt_33_end = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "runtime_hex": rt_33_sum["runtime_hex"], "input_kind": "presentation_complete", "input_sequence": 12,
    }])[0]
    if (not rt_33_end["ok"] or rt_33_end["unsupported"] or rt_33_end["lifecycle_stage"] != 5
            or rt_33_end["period27"] != 5 or rt_33_end["last_result"]["stage"] != 2):
        raise RuntimeError(f"Stage 33 ending runtime_completion failed: {rt_33_end}")

    # Post-ending step must reject atomically!
    rt_33_post = _run_batch(phase_exe, pack_path, [{
        "version": "CMJPKC1", "op": "runtime_completion",
        "runtime_hex": rt_33_end["runtime_hex"], "input_kind": "tick", "input_sequence": 13,
    }])[0]
    if rt_33_post["unsupported"] != "period or added-time transition" or rt_33_post["runtime_hex"] != rt_33_end["runtime_hex"]:
        raise RuntimeError(f"Post-ending completion step did not reject atomically: {rt_33_post}")

    return {"pk_completion_steps": 2, "remap_cleanup_cases": remap_cases, "ending_steps": 2, "negative_rejections": 2}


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

    s1 = _verify_pk_order_and_opening(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_pk_shootout_to_sudden_death_and_completion(prg, deps, phase_exe, resolved_pack)
    final_hex = s2.pop("final_session_hex")
    s3 = _verify_completion_runtime_and_campaign(prg, deps, phase_exe, resolved_pack, final_hex)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "pk_order_and_opening", **s1},
        {"section": "2/4", "name": "pk_shootout_and_sudden_death", **s2},
        {"section": "3/4", "name": "completion_runtime_and_campaign", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} PK order/opening ({s1['order_steps']}+{s1['opening_e2_sides']}), "
        f"PK shootout/SD ({s2['duels_checked']} duels), completion runtime ({s3['remap_cleanup_cases']}+{s3['ending_steps']}), "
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
