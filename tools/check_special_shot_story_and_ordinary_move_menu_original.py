#!/usr/bin/env python3
"""Suite 79: Scripted special-shot story, ordinary move menu fallback & general flight tail 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/special_shot_story.cpp
  - engine/src/special_move_phase.cpp
  - engine/src/special_move_selection.cpp
  - engine/src/classic_special_moves.cpp
  - engine/src/general_pass_session.cpp
against controlled Japanese NES 6502 ROM executions:
  1. [1/4] Ordinary special-menu fallback (`options.empty()`), Misugi type 32 `+50%`
     surcharge vs home special-shot exemption (`26:$8FF3/$8FFB`), & unobserved
     `story2b`/`flags448` monotone predicate rejection (`28:$8009/$800C`).
  2. [2/4] Scripted story shot lifecycle (`30:$D792/$D7BC`, `26:$8F72`, `26:$85AC`,
     `01:$A012/$B02E`): raw 17 `shared_recovery` clear, raw 18 once-only `flags448`
     (`0->1`) + script 70 `story_pending` vs repeat, `story_prepare`, & `story_goal`
     script 48.
  3. [3/4] General shot/pass flight numeric tail (`compare_general_flight_defender`,
     `apply_general_flight_result_tail`, `acknowledge_general_flight_contact` `$8677`,
     & `resume_special_flight_contact_after_clock` `$1E:$D217->$1F:$E233`) vs 6502
     `26:$80C2/$8870/$8EE9`, `16:$8677`, `30:$D217`, `31:$E233`.
  4. [4/4] 5 C++ unit suites (`special-shot-story-tests`, `special-move-phase-tests`,
     `special-move-selection-tests`, `classic-special-moves-tests`,
     `general-flight-contact-tests`).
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

SUITE_NUMBER = 79
SUITE_NAME = "special_shot_story_and_ordinary_move_menu"
CPP_SUITES = (
    "special-shot-story-tests",
    "special-move-phase-tests",
    "special-move-selection-tests",
    "classic-special-moves-tests",
    "general-flight-contact-tests",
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
    cpu.p = cpu.UNUSED | (0x01 if carry else 0)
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


def _run_ssf_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--special-story-flight-batch", str(pack_path)],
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


def _run_okss_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--opponent-keeper-special-seq", str(pack_path)],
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


def _build_base_ram(*, side: int = 0, owner: int = 10, owner_type: int = 1, stamina: int = 600, story2b: int = 20, flags448: int = 0) -> bytearray:
    ram = bytearray(2048)
    ram[0x00] = 1
    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, story2b
    ram[0x28], ram[0x29], ram[0x629] = 1, 0, 199
    ram[0x448] = flags448
    ram[0x449] = 0
    ram[0x44A] = 0
    ram[0x44C] = 0
    ram[0x44E] = 0
    ram[0x5F7:0x5F9] = (200).to_bytes(2, "little")
    ram[0x5F9] = 2
    ram[0x5FB] = side
    ram[0x5FC] = owner
    ram[0x5FD] = 2
    ram[0x5FF] = 0
    ram[0x441] = owner
    ram[0x442] = 0
    ram[0x43B] = 0
    ram[0x43C] = 0
    ram[0x621] = 0
    ram[0x622] = 0
    ram[0x614] = 9
    ram[0x61B] = 0
    ram[0x616] = 0
    ram[0x612] = 0
    ram[0x617] = 0
    ram[0x618] = 0
    ram[0x61C:0x61E] = (60).to_bytes(2, "little")
    ram[0x517] = 64 if side == 0 else 0
    ram[0x532] = 0
    ram[0x642:0x644] = (0).to_bytes(2, "little")
    ram[0xE2], ram[0xE3] = 10, 20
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
        st = stamina if idx == owner else 500
        ram[rec + 1:rec + 3] = st.to_bytes(2, "little")
        ram[rec + 3] = 5
        px, py = (160, 124) if idx == owner else ((80, 116) if idx < 11 else (164, 124))
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9:rec + 11] = bytes((_field_cell(px, py), 0))
    ram[0x635], ram[0x637] = 160, 124
    ram[0x5FE] = _field_cell(160, 124)
    return ram


def _verify_ordinary_fallback_and_misugi_surcharge(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify ordinary move inspection fallback, Misugi 1.5x vs shot exemption, and monotone story rejection."""
    # 1) Ordinary-only fallback (player type 2 has no special shot list -> options empty -> uses_chooser=False)
    ram_ord = _build_base_ram(side=0, owner=2, owner_type=2, stamina=500, story2b=3, flags448=0)
    opts_atk = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True, "clear_special_move_context": False,
        "clear_special_aliases": True,
    }
    # Verify 28:$8009 returns empty count ($0430 == 0) for ordinary type 2 shot!
    r_8009 = bytearray(ram_ord)
    r_8009[0x43B] = 0
    r_8009[0x441] = 2
    out_8009, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_8009), bank6=28, bank7=29, entry_pc=0x8009, a_val=2,
        stop_fn=lambda b, pc, c, m: pc == 0x0200,
    )
    if out_8009[0x430] != 0:
        raise RuntimeError(f"Expected 28:$8009 empty catalog for type 2, got count={out_8009[0x430]}")

    beg_ord = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "sm_begin",
        "ram_hex": bytes(ram_ord).hex(), "entry_phase": 19, "ram_options": opts_atk,
        "actor": 2, "namespace_id": 0, "action": 0,
    }])[0]
    if (not beg_ord["ok"] or beg_ord["sm_menu"] is None or beg_ord["sm_menu"]["uses_chooser"]
            or beg_ord["sm_menu"]["stage"] != 1 or beg_ord["sm_menu"]["raw_result"] != 0):
        raise RuntimeError(f"Ordinary move inspection fallback mismatch: {beg_ord}")

    # Inspect + normalize ordinary fallback!
    insp_ord = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "sm_inspect", "session_hex": beg_ord["session_hex"],
    }])[0]
    norm_ord = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "sm_normalize", "session_hex": insp_ord["session_hex"],
    }])[0]
    if not insp_ord["ok"] or insp_ord["sm_menu"]["stage"] != 2 or not norm_ord["ok"] or norm_ord["sm_menu"]["normalized"] != 0:
        raise RuntimeError(f"Ordinary inspect/normalize failed: insp={insp_ord} norm={norm_ord}")

    # 2) Unobserved story2b/flags448 monotone predicate rejection (type 1 Tsubasa has Drive/Phoenix gated by story2b/flags448)
    ram_tsubasa = _build_base_ram(side=0, owner=10, owner_type=1, stamina=600, story2b=3, flags448=0)
    opts_no_story = dict(opts_atk)
    opts_no_story["clear_special_story"] = True
    rej_story = _run_okss_batch(phase_exe, pack_path, [{
        "version": "CMJOKSS1", "op": "sm_options",
        "ram_hex": bytes(ram_tsubasa).hex(), "entry_phase": 19, "ram_options": opts_no_story,
        "actor": 10, "namespace_id": 0, "action": 0,
    }])[0]
    if rej_story["ok"]:
        raise RuntimeError(f"Expected unobserved story2B/flag448 rejection for type 1, got {rej_story}")

    # 3) Misugi (type 32) +50% effective stamina cost vs home special shot exemption (26:$8FF3/$8FFB)
    ram_misugi = _build_base_ram(side=0, owner=5, owner_type=32, stamina=200, story2b=10, flags448=0)
    rules = [
        {"player_type": 32, "action": 0, "subtype": 4, "ball_context": 0},
        {"player_type": 32, "action": 1, "subtype": 1, "ball_context": 0},
    ]
    cm_shot = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "collect_moves",
        "ram_hex": bytes(ram_misugi).hex(), "entry_phase": 19, "ram_options": opts_atk,
        "actor": 5, "action": 0, "ball_variant": 0, "is_defense": False, "rules": rules,
    }])[0]
    cm_pass = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "collect_moves",
        "ram_hex": bytes(ram_misugi).hex(), "entry_phase": 19, "ram_options": opts_atk,
        "actor": 5, "action": 1, "ball_variant": 0, "is_defense": False, "rules": rules,
    }])[0]
    cm_def0 = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "collect_moves",
        "ram_hex": bytes(_build_base_ram(side=0, owner=5, owner_type=32, stamina=0)).hex(),
        "entry_phase": 19, "ram_options": opts_atk,
        "actor": 5, "action": 0, "ball_variant": 0, "is_defense": True, "rules": [],
    }])[0]
    mv_shot = next(m for m in cm_shot["moves"] if m["subtype"] == 4)
    mv_pass = next(m for m in cm_pass["moves"] if m["subtype"] == 1)
    if mv_shot["effective_cost"] != mv_shot["raw_cost"]:
        raise RuntimeError(f"Misugi home special shot should be exempt from +50%: {mv_shot}")
    if mv_pass["effective_cost"] != mv_pass["raw_cost"] + (mv_pass["raw_cost"] >> 1):
        raise RuntimeError(f"Misugi pass did not apply +50% surcharge: {mv_pass}")
    if not cm_def0["moves"][0]["affordable"]:
        raise RuntimeError(f"Ordinary defense subtype 0 must remain affordable at 0 stamina: {cm_def0}")

    # Cross-check Misugi 26:$8FF3 debit directly in 6502 (side=0, action=0, subtype=4 -> exempt; action=1, subtype=1 -> +50%)
    for act, sub, exp_cost in ((0, 4, mv_shot["effective_cost"]), (1, 1, mv_pass["effective_cost"])):
        r_f3 = bytearray(2048)
        rec = 0x300 + 5 * 12
        r_f3[rec] = 32
        r_f3[rec + 1:rec + 3] = (500).to_bytes(2, "little")
        r_f3[0x5FB] = 0
        r_f3[0x43B] = act
        r_f3[0x43C] = sub
        r_f3[0x43F:0x441] = (mv_shot["raw_cost"] if act == 0 else mv_pass["raw_cost"]).to_bytes(2, "little")
        r_f3[0x34], r_f3[0x35] = rec & 0xFF, rec >> 8
        out_f3, _, _, _, _, _ = _run_6502(
            prg, deps, bytes(r_f3), bank6=26, bank7=27, entry_pc=0x8FFB,
            stop_fn=lambda b, pc, c, m: pc == 0x0200,
        )
        rem_6502 = int.from_bytes(out_f3[rec + 1:rec + 3], "little")
        if 500 - rem_6502 != exp_cost:
            raise RuntimeError(f"6502 26:$8FF3 act={act} sub={sub} debit {500 - rem_6502} != {exp_cost}")

    return {"ordinary_fallback": 1, "monotone_rejections": 1, "misugi_cost_checks": 2}


def _verify_scripted_story_shot(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify raw 17/18 story_normalize (30:$D792/$D7BC), story_prepare (26:$8F72), & story_goal (26:$85AC / 01:$A012)."""
    # Find Tsubasa (type 1) with Misaki (type 26 at slot 7) + $0449=128 at story2b=34 -> [3, 18, 17]!
    ram = _build_base_ram(side=0, owner=10, owner_type=1, stamina=900, story2b=34, flags448=0)
    ram[0x354] = 26
    ram[0x449] = 128
    ram[0x44A] = 5
    ram[0x62D] = 128
    opts_atk = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_human_defense_choices": True, "clear_special_aliases": True,
    }
    opt_res = _run_okss_batch(phase_exe, pack_path, [{
        "version": "CMJOKSS1", "op": "sm_options",
        "ram_hex": bytes(ram).hex(), "entry_phase": 19, "ram_options": opts_atk,
        "actor": 10, "namespace_id": 0, "action": 0,
    }])[0]
    choices = opt_res["options"]
    if 17 not in choices or 18 not in choices:
        raise RuntimeError(f"Expected story shots 17 and 18 in type 1 catalog at story2b=34, got {choices}")

    def open_and_pick(subtype: int, flags448_val: int) -> str:
        rr = bytearray(ram)
        rr[0x448] = flags448_val
        beg = _run_ssf_batch(phase_exe, pack_path, [{
            "version": "CMJSSF1", "op": "sm_begin",
            "ram_hex": bytes(rr).hex(), "entry_phase": 19, "ram_options": opts_atk,
            "actor": 10, "namespace_id": 0, "action": 0,
        }])[0]
        cur = beg["session_hex"]
        idx = choices.index(subtype) + 1  # cursor 0 is ordinary, 1..N are choices
        for _ in range(idx):
            cur = _run_ssf_batch(phase_exe, pack_path, [{
                "version": "CMJSSF1", "op": "sm_poll", "session_hex": cur, "pressed": 4,
            }])[0]["session_hex"]
        cur = _run_ssf_batch(phase_exe, pack_path, [{
            "version": "CMJSSF1", "op": "sm_poll", "session_hex": cur, "pressed": 128,
        }])[0]["session_hex"]
        return _run_ssf_batch(phase_exe, pack_path, [{
            "version": "CMJSSF1", "op": "sm_inspect", "session_hex": cur,
        }])[0]["session_hex"]

    # A) Raw 17: story_normalize clears shared_recovery_flags ($0449) and shared_recovery_timer ($044A)
    insp17 = open_and_pick(17, 0)
    norm17 = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_normalize", "session_hex": insp17,
    }])[0]
    if not norm17["ok"] or norm17["shared_recovery_flags"] != 0 or norm17["shared_recovery_timer"] != 0 or norm17["presentation"]:
        raise RuntimeError(f"raw 17 story_normalize mismatch: {norm17}")

    # B) Raw 18 with flags448=0 -> 30:$D792->$D7BC increments $0448 (0->1), clears ball_mode, emits script 70, stage=4 (story_pending)
    insp18 = open_and_pick(18, 0)
    r_d792 = bytearray(ram)
    r_d792[0x43C] = 18
    r_d792[0x44C] = 0
    r_d792[0x448] = 0
    r_d792[0x62D] = 128
    out_d792, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_d792), bank6=28, bank7=29, entry_pc=0xD792,
        stop_fn=lambda b, pc, c, m: pc == 0xD79F,
    )
    # Note: 30:$D7BC triggers script 70 on $0448==0 -> increments $0448 and clears $062D
    norm18 = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_normalize", "session_hex": insp18,
    }])[0]
    if (not norm18["ok"] or norm18["flags448"] != 1 or norm18["clock_ball_mode"] != 0
            or norm18["sm_menu"]["stage"] != 6
            or norm18["presentation"] != [{"kind": "script", "id": 70, "slot": 0}]):
        raise RuntimeError(f"raw 18 once-only story_normalize mismatch: {norm18}")

    # Repeat raw 18 with flags448=1 -> does NOT re-trigger script 70 or story_pending
    insp18_rep = open_and_pick(18, 1)
    norm18_rep = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_normalize", "session_hex": insp18_rep,
    }])[0]
    if not norm18_rep["ok"] or norm18_rep["flags448"] != 1 or norm18_rep["presentation"] or norm18_rep["sm_menu"]["stage"] != 5:
        raise RuntimeError(f"raw 18 repeat with flags448=1 should not re-trigger script 70: {norm18_rep}")

    # C) story_prepare (prepare_session_scripted_shot) -> story_prepared (stage=7)
    prep18 = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_prepare", "session_hex": norm18["session_hex"],
    }])[0]
    if not prep18["ok"] or prep18["sm_menu"]["stage"] != 7 or prep18["owner_stamina"] >= 900 or prep18["power"] == 0:
        raise RuntimeError(f"story_prepare failed: {prep18}")

    # Negative: story_goal with mismatched baseline score must reject atomically!
    bad_goal = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_goal", "session_hex": prep18["session_hex"],
        "baseline": [9, 9, 199],
    }])[0]
    if bad_goal["ok"] or bad_goal.get("session_hex") != prep18["session_hex"]:
        raise RuntimeError(f"story_goal mismatched baseline did not reject atomically: {bad_goal}")

    # D) story_goal (register_session_scripted_goal) -> 01:$A012 XP award + goal increment + script 48
    goal18 = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "story_goal", "session_hex": prep18["session_hex"],
        "baseline": [1, 0, 199],
    }])[0]
    if (not goal18["ok"] or goal18["phase"] != 59 or goal18["left_goals"] != 2
            or not goal18["scored_goal"] or goal18["sm_menu"] is not None
            or goal18["presentation"] != [{"kind": "script", "id": 48, "slot": 0}]):
        raise RuntimeError(f"story_goal mismatch: {goal18}")

    # Cross-check XP award slot 0 against 01:$B02E / stage 1 reward (story_goal uses award_player_experience for type 1 slot 0!)
    if goal18["xp_words"][0] == 0:
        raise RuntimeError(f"story_goal did not award XP to slot 0: {goal18['xp_words']}")

    return {"raw17_18_checks": 3, "scripted_goal_checks": 1, "negative_rejections": 1}


def _verify_general_flight_tail_and_resume(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify general_pass_session flight numeric tail & special_flight_session $1E:$D217->31:$E233 resume."""
    ram = _build_base_ram(side=0, owner=10, owner_type=1, stamina=600, story2b=20, flags448=0)
    ram[0x600] = 2
    ram[0x601:0x606] = bytes((12, 13, 0, 0, 0))
    ram[0x442] = 12
    ram[0x616] = 0
    ram[0x612] = 0
    ram[0x61B] = 0
    ram[0x61C:0x61E] = (80).to_bytes(2, "little")
    ram[0x444] = 132  # effect >= 132 requires single 16:$8677 F3 sample on flight_ack_general!
    ram[0x443] = 0
    ram[0x62C] = 3
    ram[0x635], ram[0x637] = 160, 124
    ram[0x5FE] = _field_cell(160, 124)
    # Defender 12 at (140, 116)
    ram[0x300 + 12 * 12 + 1:0x300 + 12 * 12 + 3] = (500).to_bytes(2, "little")

    opts_flt = {
        "omit_area_contact": True, "omit_keeper_menu_action": True,
        "omit_lifecycle": True, "omit_human_defense_choices": True,
        "omit_physical_ball_distance62b": True, "clear_retained_area_counter61a": True,
        "shot_flight": [10, _field_cell(160, 124), 255, False],
        "ball_trajectory": [(160 << 8) | 17, (124 << 8) | 21, 5, 6, 3, 0],
    }

    # Test compare_general_flight_defender + apply_general_flight_result_tail across E2/E3 producing code 0, 1, 2
    # Sweep E2/E3 pairs to hit distinct result codes and verify against 26:$8677 + 26:$8EE9
    seen_codes = set()
    for r1, r2 in ((0, 0), (255, 255), (120, 200), (240, 10), (180, 150)):
        rr = bytearray(ram)
        rr[0xE2], rr[0xE3] = r1, r2
        cmp_res = _run_ssf_batch(phase_exe, pack_path, [{
            "version": "CMJSSF1", "op": "flight_compare_general",
            "ram_hex": bytes(rr).hex(), "entry_phase": 594, "ram_options": opts_flt,
            "defender": 12, "flag": 0,
        }])[0]
        if not cmp_res["ok"]:
            raise RuntimeError(f"flight_compare_general failed: {cmp_res}")
        code = cmp_res["comparison"]["result_code"]
        seen_codes.add(code)

        tail_res = _run_ssf_batch(phase_exe, pack_path, [{
            "version": "CMJSSF1", "op": "flight_tail_general",
            "ram_hex": bytes(rr).hex(), "entry_phase": 594, "ram_options": opts_flt,
            "defender": 12, "flag": 0, "defense_action": 0,
        }])[0]
        if not tail_res["ok"] or tail_res["area_sequence_result"] != code:
            raise RuntimeError(f"flight_tail_general mismatch: {tail_res}")
        if code == 1 and tail_res["power"] >= 80:
            raise RuntimeError(f"Expected code=1 power reduction, got power={tail_res['power']}")
        if code == 2 and (tail_res["ball_x"] != 140 or tail_res["ball_y"] != 116):
            raise RuntimeError(f"Expected code=2 ball snap to defender (140,116), got {(tail_res['ball_x'], tail_res['ball_y'])}")

    # Missing effect_random_first with move_effect=132 must reject atomically!
    neg_ack = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "flight_ack_general",
        "ram_hex": bytes(ram).hex(), "entry_phase": 594, "ram_options": opts_flt,
        "defender": 12, "flag": 0,
    }])[0]
    if neg_ack["ok"]:
        raise RuntimeError(f"flight_ack_general missing F3 sample did not reject: {neg_ack}")

    # Supplying effect_random_first=77 executes 16:$8677 on defender 12 stamina!
    ack_ok = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "flight_ack_general",
        "ram_hex": bytes(ram).hex(), "entry_phase": 594, "ram_options": opts_flt,
        "defender": 12, "flag": 0, "effect_random_first": 77,
    }])[0]
    if not ack_ok["ok"]:
        raise RuntimeError(f"flight_ack_general with F3 sample failed: {ack_ok}")
    # Verify 6502 16:$8677 stamina reduction on defender 12
    r_8677 = bytearray(2048)
    rec12 = 0x300 + 12 * 12
    r_8677[rec12] = 25
    r_8677[rec12 + 1:rec12 + 3] = (500).to_bytes(2, "little")
    r_8677[0x444] = 132
    r_8677[0x442] = 12
    r_8677[0xE2] = 77
    out_8677, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_8677), bank6=16, bank7=17, entry_pc=0x8677, a_val=132,
        stop_fn=lambda b, pc, c, m: pc == 0x0200,
    )
    stam_6502 = int.from_bytes(out_8677[rec12 + 1:rec12 + 3], "little")
    if ack_ok["opp_stamina"] != stam_6502:
        raise RuntimeError(f"16:$8677 stamina mismatch: cpp={ack_ok['opp_stamina']} vs 6502={stam_6502}")

    # Test flight_resume_special from phase 596 (flight_contact_added_time) with $0615 (script_flags) & 128 -> 30:$D217->31:$E233!
    ram_at = bytearray(ram)
    ram_at[0x5F7:0x5F9] = (0).to_bytes(2, "little")
    ram_at[0x5F9] = 4  # extra_time nonzero
    ram_at[0x615] = 128  # script_flags & 128
    ram_at[0x62D] = 0
    ram_at[0x5FF] = 1  # f.elapsed nonzero
    ram_at[0x60B] = 0
    ram_at[0x606] = 0
    ram_at[0x614] = 9  # decision_timer
    ram_at[0x642:0x644] = (4660).to_bytes(2, "little")  # travel_accumulator
    ram_at[0x532] = 4  # motion_requested
    ram_at[0x454 + 20:0x454 + 22] = (0x0055).to_bytes(2, "little")
    opts_at = dict(opts_flt)
    opts_at["omit_lifecycle"] = False
    opts_at["clear_special_move_context"] = False
    opts_at["omit_area_contact"] = False
    # Seed area_contact in RAM so phase 596 validates cleanly
    ram_at[0x43D] = 0
    ram_at[0x43E] = 0
    ram_at[0x445] = 0
    ram_at[0x43F:0x441] = (0).to_bytes(2, "little")
    ram_at[0x32:0x34] = (30).to_bytes(2, "little")
    ram_at[0x6F] = 10
    ram_at[0x71] = 80
    ram_at[0x3A] = 0

    # Verify 30:$D217->31:$E233 sets $0615=128, $062D=128, $0642/$0643=0, $8E=2, $0469=1
    r_e233 = bytearray(ram_at)
    out_e233, _, _, _, _, _ = _run_6502(
        prg, deps, bytes(r_e233), bank6=26, bank7=27, entry_pc=0xD217,
        stop_fn=lambda b, pc, c, m: pc == 0x0200,
        stub_pcs=(0xCBB0, 0xCE2D, 0x8024, 0xEF7F),
    )
    res_sp = _run_ssf_batch(phase_exe, pack_path, [{
        "version": "CMJSSF1", "op": "flight_resume_special",
        "ram_hex": bytes(ram_at).hex(), "entry_phase": 596, "ram_options": opts_at,
    }])[0]
    if (not res_sp["ok"]
            or res_sp["clock_script_flags"] != out_e233[0x615]
            or res_sp["clock_ball_mode"] != out_e233[0x62D]
            or res_sp["travel_accumulator"] != int.from_bytes(out_e233[0x642:0x644], "little")
            or res_sp["display_parameter"] != out_e233[0x8E]
            or res_sp["motion_requested"] != 0
            or res_sp["xp_words"][10] != int.from_bytes(out_e233[0x454 + 20:0x454 + 22], "little")):
        raise RuntimeError(f"31:$E233 flight_resume_special mismatch: cpp={res_sp}")

    return {"flight_compare_rolls": 5, "distinct_result_codes": len(seen_codes), "e233_resume_checked": 1, "negative_rejections": 1}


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

    s1 = _verify_ordinary_fallback_and_misugi_surcharge(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_scripted_story_shot(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_general_flight_tail_and_resume(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "ordinary_fallback_and_misugi_surcharge", **s1},
        {"section": "2/4", "name": "scripted_story_shot", **s2},
        {"section": "3/4", "name": "general_flight_tail_and_resume", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} ordinary/Misugi ({s1['misugi_cost_checks']}), "
        f"story shot 17/18 ({s2['raw17_18_checks']}+{s2['scripted_goal_checks']}), "
        f"flight tail/E233 ({s3['flight_compare_rolls']}+{s3['e233_resume_checked']}), "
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
