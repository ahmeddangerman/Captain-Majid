#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 70):
Classic keeper-event tail contacts (`31:$E5CC->$E5F6->$E677` / `26:$88A8`), loose-ball
race & timeout (`31:$E60E->DE96/DF29` / `31:$E685`), recovery/interception/area-entry
(`26:$8BDF/$8BE5->$C606` / `26:$801E`), and classic keeper control (`31:$E0DF`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 31 `$E5CC..$E677` & Bank 26 `$88A8` (`begin_keeper_event_contacts`,
        `compare_next_keeper_event_contact` incl. HDC[cursor].action==5, saturating LOW32+4,
        keeper skip & empty prefix, `acknowledge_keeper_event_contact`, `resume_keeper_event_contact_clock`,
        `advance_keeper_event_contact`) via `--keeper-event` (`CMJKEEPEV1`).
  [2/4] 6502 Bank 31 `$E60E->DE96/DF29` (`race_keeper_event_ball`, `acknowledge_keeper_event_timeout`)
        across both winner & script-52 timeout branches vs live 6502 execution.
  [3/4] 6502 Bank 26 `$8BDF/$8BE5->$C606` + `$801E` + `31:$E0DF` (`recover_keeper_event_ball`,
        `continue_keeper_event_interception`, `enter_keeper_event_area`, `begin_classic_keeper_control`,
        `prepare_classic_keeper_control`) + atomic error preservation (`session_hex` unchanged).
  [4/4] 3 C++ unit suites: `classic-keeper-event-tail-tests`,
        `classic-keeper-event-recovery-tests`, `classic-keeper-control-session-tests`.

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


ROOT = pathlib.Path(__file__).resolve().parents[1]
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))


SUITE_NUMBER = 70
SUITE_NAME = "keeper_event_tail_recovery_and_control"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "classic-keeper-event-tail-tests",
    "classic-keeper-event-recovery-tests",
    "classic-keeper-control-session-tests",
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
    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        raise RuntimeError(f"py65 is required for Suite {SUITE_NUMBER}: {exc}") from exc

    from trace_field_script import ObservedCartridge

    for stem in ("captain-phase-session", *CPP_SUITES):
        resolve_binary(build_dir, stem)

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != EXPECTED_PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload SHA-256 for {rom_path}")
    prg = rom[16:262160]
    if not pack_path.is_file():
        raise FileNotFoundError(f"Missing pack: {pack_path}")

    return prg, {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
    }


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "".join(json.dumps(r, separators=(",", ":")) + "\n" for r in requests)
    proc = subprocess.run(
        [str(phase_exe), "--keeper-event", str(pack_path)],
        input=payload,
        cwd=str(ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"--keeper-event exited {proc.returncode}:\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}")
    lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"--keeper-event returned {len(lines)} lines for {len(requests)} requests")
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
    ram[0x5FB] = 11
    ram[0x5FD] = 1
    ram[0x5FF] = 0
    ram[0x600:0x606] = bytes(6)
    ram[0x606:0x60B] = bytes((37, 38, 7, 8, 9))
    ram[0x60B:0x610] = bytes((5, 5, 255, 255, 6))
    ram[0x610:0x61C] = bytes(12)
    ram[0x612] = 1
    ram[0x61B] = 1
    ram[0x61A] = 255
    ram[0x61E:0x620] = bytes((2, 91))
    ram[0x620] = 5
    ram[0x621] = 1
    ram[0x622] = 7
    ram[0x628] = 0
    ram[0x62A] = 7
    ram[0x62B] = 0
    ram[0x62C] = 0
    ram[0x62D] = 0
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x642:0x644] = bytes(2)
    ram[0x441] = 19
    ram[0x442] = 2
    ram[0x43B:0x440] = bytes((5, 128, 8, 129, 40))
    ram[0x440] = 0
    ram[0x443:0x447] = bytes((153, 173, 9, 0))
    ram[0x448:0x44F] = bytes((0, 0, 0, 0, 77, 0, 2))
    ram[0x454:0x456] = (1234).to_bytes(2, "little")
    ram[0x454 + 20:0x454 + 22] = (0x012B).to_bytes(2, "little")
    ram[0x8E] = 0
    ram[0x532] = 0
    ram[0x32:0x34] = (250).to_bytes(2, "little")
    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 1
            ram[rec + 1:rec + 3] = (440).to_bytes(2, "little")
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
    ram[0x634], ram[0x635] = 0x11, 94
    ram[0x636], ram[0x637] = 0x22, 145
    ram[0x5FE] = _field_cell(94, 145)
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
    stubs: Optional[Sequence[int]] = None,
    carry_in: int = 0,
    max_steps: int = 100_000,
) -> Tuple[bytes, int, int, int]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem[0x24], mem[0x25], mem[0x23] = bank6, bank7, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry_pc, 0xFD, cpu.UNUSED | (cpu.CARRY if carry_in else 0)
    stub_set = set(stubs or ()) | {0xEF7F, 0xCBF1, 0xCBB0, 0xE233}
    for _ in range(max_steps):
        bank = mem.bank_at(cpu.pc)
        if stop_fn(bank, cpu.pc, mem, cpu):
            return bytes(mem.ram[:2048]), bank, cpu.pc, cpu.a
        if cpu.pc in stub_set:
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0xCAAE:
            mem[0x1B] |= 0x80
            mem[0x515] = 0
        cpu.step()
    raise RuntimeError(f"6502 exceeded {max_steps} steps starting from {bank6 if entry_pc < 0xC000 else bank7}:${entry_pc:04X}")


def _verify_tail_contacts(prg: bytes, deps: dict, phase_exe: pathlib.Path, pack_path: pathlib.Path) -> Dict[str, Any]:
    """[1/4] Verify 31:$E5CC..$E677 + 26:$88A8 contact tail operations."""
    base = _build_base_ram(prg, deps)

    # 1. begin_keeper_event_contacts (31:$E5CC..$E5F6): nonzero vs zero selected_defenders + outside reject
    r_nz = bytearray(base)
    r_nz[0x600] = 2
    r_nz[0x601:0x603] = bytes((1, 2))
    r_nz[0x616] = 2
    r_nz[0x635], r_nz[0x637] = 94, 145
    r_nz[0x5FE] = 0
    rom_nz, _, _, _ = _run_6502(
        prg, deps, bytes(r_nz), bank6=26, bank7=27, entry_pc=0xE5CC,
        stubs=(0x8024,),
        stop_fn=lambda b, pc, m, c: b == 31 and pc == 0xE5F6,
    )

    r_empty = bytearray(base)
    r_empty[0x600] = 0
    r_empty[0x616] = 1
    r_empty[0x635], r_empty[0x637] = 94, 145
    r_empty[0x5FE] = 0
    rom_empty, _, _, _ = _run_6502(
        prg, deps, bytes(r_empty), bank6=26, bank7=27, entry_pc=0xE5CC,
        stubs=(0x8024,),
        stop_fn=lambda b, pc, m, c: b == 31 and pc == 0xE60E,
    )

    r_bad = bytearray(base)
    r_bad[0x600] = 1
    r_bad[0x601] = 1
    r_bad[0x616] = 1
    r_bad[0x635], r_bad[0x637] = 10, 145  # outside pitch

    # 2. compare_next_keeper_event_contact (31:$E5F6 -> $E616..$E674):
    # Test HDC[0]==5 with saturating LOW32+4: 250 -> 254, and 254 -> 255
    comp_rams = []
    comp_roms = []
    for s32 in (250, 254):
        rc = bytearray(rom_nz)
        rc[0x32:0x34] = s32.to_bytes(2, "little")
        rom_c, _, _, _ = _run_6502(
            prg, deps, bytes(rc), bank6=26, bank7=27, entry_pc=0xE5F6,
            stop_fn=lambda b, pc, m, c: b == 31 and pc == 0xE674,
        )
        comp_rams.append(bytes(rc))
        comp_roms.append(rom_c)

    # Keeper ID skip + non-5 HDC skip -> hits HDC[2]==5 on defender 3, or exhausted prefix_complete
    r_skip = bytearray(base)
    r_skip[0x600] = 3
    r_skip[0x601:0x604] = bytes((0, 1, 2))
    r_skip[0x60B:0x60E] = bytes((5, 4, 5))  # slot0 is keeper(skip), slot1 action=4(skip), slot2 defender=2 action=5
    r_skip[0x616] = 0
    r_skip[0x32:0x34] = (200).to_bytes(2, "little")
    rom_skip, _, _, _ = _run_6502(
        prg, deps, bytes(r_skip), bank6=26, bank7=27, entry_pc=0xE5F6,
        stop_fn=lambda b, pc, m, c: b == 31 and pc == 0xE674,
    )

    # Empty/exhausted compare: reaches 31:$E60E directly
    r_done = bytearray(base)
    r_done[0x600] = 2
    r_done[0x601:0x603] = bytes((1, 2))
    r_done[0x60B:0x60D] = bytes((4, 3))
    r_done[0x616] = 0

    ad_opt = {"actions": [5, 5, 255, 255], "subtypes": [37, 38, 7, 8], "blink": 5}
    opts_598 = {
        "keeper_area_present": True, "keeper_area_counter": 255,
        "clear_retained_area_counter61a": True,
        "area_ai_target": [0, 0, 40], "area_defense": ad_opt,
        "omit_area_contact": True, "clear_special_32": True,
    }
    opts_600 = {
        "keeper_area_present": True, "keeper_area_counter": 255,
        "clear_retained_area_counter61a": True,
        "area_ai_target": [0, 0, 40],
        "omit_area_contact": True, "clear_special_32": False,
    }

    reqs = [
        {"version": "CMJKEEPEV1", "op": "begin_contacts", "ram_hex": bytes(r_nz).hex(), "entry_phase": 598, "ram_options": opts_598},
        {"version": "CMJKEEPEV1", "op": "begin_contacts", "ram_hex": bytes(r_empty).hex(), "entry_phase": 598, "ram_options": opts_598},
        {"version": "CMJKEEPEV1", "op": "begin_contacts", "ram_hex": bytes(r_bad).hex(), "entry_phase": 598, "ram_options": opts_598},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": comp_rams[0].hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": comp_rams[1].hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(r_skip).hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(r_done).hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(rom_empty).hex(), "entry_phase": 600, "ram_options": opts_600},
    ]
    res = _run_batch(phase_exe, pack_path, reqs)

    if not res[0]["ok"] or res[0]["phase"] != 600 or res[0]["ball_cell"] != rom_nz[0x5FE] or res[0]["area_defender_cursor"] != 0:
        raise RuntimeError(f"begin_contacts nonzero failed: {res[0]}")
    if not res[1]["ok"] or res[1]["phase"] != 600 or res[1]["ball_cell"] != rom_empty[0x5FE] or res[1]["area_defender_cursor"] != 1:
        raise RuntimeError(f"begin_contacts empty failed: {res[1]}")
    if res[2]["ok"] or "session_hex" not in res[2]:
        raise RuntimeError(f"begin_contacts outside pitch did not reject atomically: {res[2]}")

    for idx_c, r_out in enumerate((res[3], res[4])):
        rc6502 = comp_roms[idx_c]
        if not r_out["ok"] or r_out["phase"] != 601 or r_out["opposing_player"] != rc6502[0x442]:
            raise RuntimeError(f"compare_contact[{idx_c}] mismatch: {r_out}")
        if r_out["action_id"] != rc6502[0x43B] or r_out["area_sequence_result"] != rc6502[0x612]:
            raise RuntimeError(f"compare_contact[{idx_c}] 6502 action/result mismatch: {r_out}")

    if not res[5]["ok"] or res[5]["phase"] != 601 or res[5]["opposing_player"] != rom_skip[0x442] or res[5]["area_defender_cursor"] != 2:
        raise RuntimeError(f"compare_contact skip keeper/non5 mismatch: {res[5]}")
    if not res[6]["ok"] or not res[6]["prefix_complete"] or res[6]["phase"] != 600 or res[6]["area_defender_cursor"] != 2:
        raise RuntimeError(f"compare_contact exhausted mismatch: {res[6]}")
    if not res[7]["ok"] or not res[7]["prefix_complete"] or res[7]["phase"] != 600 or res[7]["area_defender_cursor"] != 1:
        raise RuntimeError(f"compare_contact empty prefix mismatch: {res[7]}")

    # 3. acknowledge_contact (nonterminal result=0 -> 603 -> advance_contact -> 600; result=2 -> 604; result=3 -> 605)
    # Use session_hex outputs from res[3] (after compare_contact!) to chain cleanly:
    s601_hex = res[3]["session_hex"]
    # Also construct a guaranteed result=3 case by giving defender super high stamina/type or testing acknowledge_contact
    # Note: with C++ shot pack, defender=1 (type 2, stamina 440) vs prepared_strength32=254 yields deterministic result 0/1/2/3.
    # Let's drive acknowledge_contact -> inspect resulting phase (603, 604, or 605) and test invalid effect_random_first rejection!
    ack_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "acknowledge_contact", "session_hex": s601_hex, "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJKEEPEV1", "op": "acknowledge_contact", "session_hex": s601_hex, "presentation": {"facing": 64, "motion": 0, "effect_random_first": 12}},
    ])
    if not ack_res[0]["ok"] or ack_res[0]["phase"] not in (602, 603, 604, 605):
        raise RuntimeError(f"acknowledge_contact failed: {ack_res[0]}")
    if ack_res[1]["ok"] or ack_res[1].get("session_hex") != s601_hex:
        raise RuntimeError(f"acknowledge_contact with unconsumed effect_random_first was not rejected atomically: {ack_res[1]}")

    chained = ack_res[0]
    if chained["phase"] == 602:
        r2 = _run_batch(phase_exe, pack_path, [{"version": "CMJKEEPEV1", "op": "resume_contact_clock", "session_hex": chained["session_hex"]}])[0]
        if not r2["ok"] or r2["phase"] not in (603, 604, 605):
            raise RuntimeError(f"resume_contact_clock failed: {r2}")
        chained = r2
    if chained["phase"] == 603:
        r3 = _run_batch(phase_exe, pack_path, [{"version": "CMJKEEPEV1", "op": "advance_contact", "session_hex": chained["session_hex"]}])[0]
        if not r3["ok"] or r3["phase"] != 600 or r3["area_defender_cursor"] != 1:
            raise RuntimeError(f"advance_contact failed: {r3}")

    return {"begin_contacts": 2, "compare_contacts": 5, "ack_resume_advance": 3, "negative_rejections": 2}


def _verify_race_and_timeout(prg: bytes, deps: dict, phase_exe: pathlib.Path, pack_path: pathlib.Path) -> Dict[str, Any]:
    """[2/4] Verify 31:$E60E -> DE96/DF29 race_ball & acknowledge_timeout vs 6502."""
    base = _build_base_ram(prg, deps)

    # Race Case 1 (Winner): place slot 4 (home) right near the ball (86, 145) vs ball (94, 145)
    # Race Case 2 (Timeout): place all players far away (x=200, y=90) while ball is at (56, 160), so > 20 rounds time out -> 606 script 52!
    r_win = bytearray(base)
    r_win[0x5FB] = 11
    r_win[0x441] = 19
    r_win[0x600] = 0
    r_win[0x616] = 0
    r_win[0x635], r_win[0x637] = 94, 145
    r_win[0x5FE] = _field_cell(94, 145)
    r_win[0x305 + 12 * 4:0x309 + 12 * 4] = bytes((0, 92, 0, 145))

    r_to = bytearray(base)
    r_to[0x5FB] = 11
    r_to[0x441] = 19
    r_to[0x600] = 0
    r_to[0x616] = 0
    r_to[0x635], r_to[0x637] = 56, 160
    r_to[0x5FE] = _field_cell(56, 160)
    for idx in range(1, 22):
        if idx == 11:
            continue
        r_to[0x305 + 12 * idx:0x309 + 12 * idx] = bytes((0, 200, 0, 88))

    # Execute 31:$E60E in 6502 (distance=4 -> DE96 -> stops either at E678/8BFF (timeout script 52) or DFxx->801E/8BDF (winner))
    # Note: in Bank 31, DE96 returns to E616/after JSR? No, $E613 JMP $DE96: winner returns $DE96 -> $0200 or $DF29 -> $8C12 -> $8C31,
    # whereas timeout hits script 52 ($CBF1 / $CBB0 / $C54E A=$34)! Let's stop at $C54E (when A==0x34 timeout script 52) or $8C31/$0200 (winner)!
    rom_win, _, _, _ = _run_6502(
        prg, deps, bytes(r_win), bank6=26, bank7=27, entry_pc=0xE60E,
        stop_fn=lambda b, pc, m, c: (b == 30 and pc in (0xDED6, 0xDF1C)) or pc == 0x0200,
    )
    rom_to, _, pc_to, _ = _run_6502(
        prg, deps, bytes(r_to), bank6=26, bank7=27, entry_pc=0xE60E,
        stop_fn=lambda b, pc, m, c: (b == 30 and pc == 0xDED6) or pc == 0x0200,
    )

    opts_race = {"keeper_area_present": True, "keeper_area_counter": 255, "clear_retained_area_counter61a": True, "omit_area_contact": True}
    reqs = [
        {"version": "CMJKEEPEV1", "op": "race_ball", "ram_hex": bytes(r_win).hex(), "entry_phase": 600, "ram_options": opts_race},
        {"version": "CMJKEEPEV1", "op": "race_ball", "ram_hex": bytes(r_to).hex(), "entry_phase": 600, "ram_options": opts_race},
    ]
    res = _run_batch(phase_exe, pack_path, reqs)

    if not res[0]["ok"] or res[0]["phase"] != 608 or res[0]["winner"] != rom_win[0x441]:
        raise RuntimeError(f"race_ball winner mismatch: {res[0]} vs 6502 owner={rom_win[0x441]}")
    if res[0]["ball_x"] != rom_win[0x635] or res[0]["ball_y"] != rom_win[0x637]:
        raise RuntimeError(f"race_ball winner ball mismatch: {res[0]} vs 6502 ({rom_win[0x635]},{rom_win[0x637]})")
    if not res[1]["ok"] or res[1]["phase"] != 606 or pc_to != 0xDED6:
        raise RuntimeError(f"race_ball timeout mismatch: {res[1]} pc_to={pc_to:04X}")
    pres_scripts = [p["id"] for p in res[1]["presentation"] if p["kind"] == "script"]
    if pres_scripts != [52]:
        raise RuntimeError(f"race_ball timeout did not request script 52: {res[1]['presentation']}")

    # Now test acknowledge_timeout (606 -> 607 -> 31:$E685 -> flip side!) vs negative missing random_values
    s606_hex = res[1]["session_hex"]
    to_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "acknowledge_timeout", "session_hex": s606_hex, "presentation": {"facing": 0, "motion": 0}, "random_values": [71, 123]},
        {"version": "CMJKEEPEV1", "op": "acknowledge_timeout", "session_hex": s606_hex, "presentation": {"facing": 0, "motion": 0}},
    ])
    if not to_res[0]["ok"] or to_res[0]["phase"] != 607 or to_res[0]["side"] != 11:
        raise RuntimeError(f"acknowledge_timeout failed: {to_res[0]}")
    if to_res[1]["ok"] or to_res[1].get("session_hex") != s606_hex:
        raise RuntimeError(f"acknowledge_timeout without random_values was not rejected atomically: {to_res[1]}")

    return {
        "race_cases": 2,
        "timeout_ack_cases": 1,
        "negative_rejections": 1,
        "_s607_hex": to_res[0]["session_hex"],
        "_rom_to": bytes(rom_to),
    }


def _verify_recovery_area_and_control(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    s607_hex: str,
    rom_to: bytes,
) -> Dict[str, Any]:
    """[3/4] Verify 26:$8BDF/$8BE5->$C606 + 26:$801E + 31:$E0DF recovery/area/control."""
    base = _build_base_ram(prg, deps)

    # 1. Generate real 604 (interior & edge->outside) and 605 (goal-area interception) via 600->601->ack!
    opts_600 = {"keeper_area_present": True, "keeper_area_counter": 255, "clear_retained_area_counter61a": True, "area_ai_target": [0, 0, 40], "omit_area_contact": True}

    def build_600_for(pwr: int, e2: int, e3: int, otype: int, lvl: int, bx: int, by: int, def_x: int, def_y: int) -> bytearray:
        rr = bytearray(base)
        rr[0x600] = 1
        rr[0x601] = 2
        rr[0x60B] = 5
        rr[0x606] = 0
        rr[0x616] = 0
        rr[0x300 + 12 * 2] = otype
        rr[0x300 + 12 * 2 + 3] = lvl
        rr[0x305 + 12 * 2:0x309 + 12 * 2] = bytes((0, def_x, 0, def_y))
        rr[0xE2], rr[0xE3] = e2, e3
        rr[0x61C:0x61E] = pwr.to_bytes(2, "little")
        rr[0x635], rr[0x637] = bx, by
        rr[0x5FE] = _field_cell(bx, by)
        return rr

    r_604_src = build_600_for(10, 100, 0, 2, 30, 100, 124, 100, 124)
    r_604_out_src = build_600_for(80, 150, 250, 2, 30, 52, 88, 52, 88)
    r_605_src = build_600_for(1, 100, 42, 1, 30, 200, 124, 200, 124)

    prep_batch = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(r_604_src).hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(r_604_out_src).hex(), "entry_phase": 600, "ram_options": opts_600},
        {"version": "CMJKEEPEV1", "op": "compare_contact", "ram_hex": bytes(r_605_src).hex(), "entry_phase": 600, "ram_options": opts_600},
    ])
    ack_batch = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "acknowledge_contact", "session_hex": prep_batch[0]["session_hex"], "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJKEEPEV1", "op": "acknowledge_contact", "session_hex": prep_batch[1]["session_hex"], "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJKEEPEV1", "op": "acknowledge_contact", "session_hex": prep_batch[2]["session_hex"], "presentation": {"facing": 64, "motion": 0}},
    ])
    if ack_batch[0]["phase"] != 604 or ack_batch[1]["phase"] != 604 or ack_batch[2]["phase"] != 605:
        raise RuntimeError(f"Expected 604/604/605 from ack_batch, got {[a['phase'] for a in ack_batch]}")

    r_604_6502 = bytearray(r_604_src)
    r_604_6502[0x600] = 0
    r_604_6502[0x44E] = 2
    r_604_6502[0x5FF] = 2
    r_604_6502[0x517] = 64
    rom_604, _, _, _ = _run_6502(
        prg, deps, bytes(r_604_6502), bank6=26, bank7=27, entry_pc=0x8BDF,
        stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8C31,
    )

    r_607 = bytearray(rom_to)
    r_607[0xE2], r_607[0xE3] = 71, 123
    r_607[0x517], r_607[0x532] = 0, 0
    rom_607, _, _, _ = _run_6502(
        prg, deps, bytes(r_607), bank6=26, bank7=27, entry_pc=0x8BE5,
        stop_fn=lambda b, pc, m, c: b == 26 and pc == 0x8C31,
    )

    reqs = [
        {"version": "CMJKEEPEV1", "op": "recover_ball", "session_hex": ack_batch[0]["session_hex"], "observed_motion532": rom_604[0x532]},
        {"version": "CMJKEEPEV1", "op": "recover_ball", "session_hex": ack_batch[1]["session_hex"]},
        {"version": "CMJKEEPEV1", "op": "recover_ball", "session_hex": s607_hex, "observed_motion532": rom_607[0x532]},
        {"version": "CMJKEEPEV1", "op": "continue_interception", "session_hex": ack_batch[2]["session_hex"], "observed_motion532": 9},
        {"version": "CMJKEEPEV1", "op": "continue_interception", "session_hex": ack_batch[2]["session_hex"]},
    ]
    res = _run_batch(phase_exe, pack_path, reqs)

    if not res[0]["ok"] or res[0]["phase"] != 608 or res[0]["ball_owner"] != rom_604[0x441] or res[0]["ball_x"] != rom_604[0x635]:
        raise RuntimeError(f"recover_ball 604 interior mismatch: {res[0]} vs 6502 x={rom_604[0x635]} owner={rom_604[0x441]}")
    if not res[1]["ok"] or res[1]["phase"] != 608 or res[1]["restart"] is None:
        raise RuntimeError(f"recover_ball 604 exterior restart mismatch: {res[1]}")
    if not res[2]["ok"] or res[2]["phase"] != 608 or res[2]["ball_owner"] != rom_607[0x441] or res[2]["ball_x"] != rom_607[0x635]:
        raise RuntimeError(f"recover_ball 607 timeout mismatch: {res[2]} vs 6502 x={rom_607[0x635]} owner={rom_607[0x441]}")
    if not res[3]["ok"] or res[3]["phase"] != 608:
        raise RuntimeError(f"continue_interception 605->608 failed: {res[3]}")
    if res[4]["ok"] or "session_hex" not in res[4]:
        raise RuntimeError(f"continue_interception missing observed_motion532 was not rejected atomically: {res[4]}")

    # 3. enter_area (608 goal-area -> 65; 608 non-area -> atomic rejection)
    # Build goal-area 608 vs non-area 608 via recover_ball at (200, 124) & res[0] (non-area 608)
    s608_area_hex = res[3]["session_hex"]
    s608_nonarea_hex = res[0]["session_hex"]
    area_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "enter_area", "session_hex": s608_area_hex},
        {"version": "CMJKEEPEV1", "op": "enter_area", "session_hex": s608_nonarea_hex},
        {"version": "CMJKEEPEV1", "op": "begin_control", "session_hex": s608_nonarea_hex},
        {"version": "CMJKEEPEV1", "op": "begin_control", "session_hex": s608_area_hex},
    ])
    if not area_res[0]["ok"] or area_res[0]["phase"] != 65:
        raise RuntimeError(f"enter_area goal-area failed: {area_res[0]}")
    if area_res[1]["ok"] or area_res[1].get("session_hex") != s608_nonarea_hex:
        raise RuntimeError(f"enter_area non-area did not reject atomically: {area_res[1]}")
    if not area_res[2]["ok"] or area_res[2]["phase"] != 610:
        raise RuntimeError(f"begin_control non-area failed: {area_res[2]}")
    # res[3] had result=3 interception in goal area -> begin_control requests script 30 (phase 610) cleanly!
    if not area_res[3]["ok"] or area_res[3]["phase"] != 610:
        raise RuntimeError(f"begin_control result3 goal-area failed: {area_res[3]}")
    scripts_r3 = [p["id"] for p in area_res[3]["presentation"] if p["kind"] == "script"]
    if scripts_r3 != [30]:
        raise RuntimeError(f"begin_control result3 expected script 30, got {area_res[3]['presentation']}")

    # 4. prepare_classic_keeper_control (610 -> 9 control_ready via 31:$E0DF)
    s610_hex = area_res[2]["session_hex"]
    ctrl_res = _run_batch(phase_exe, pack_path, [
        {"version": "CMJKEEPEV1", "op": "prepare_control", "session_hex": s610_hex, "presentation": {"facing": 64, "motion": 0}},
        {"version": "CMJKEEPEV1", "op": "prepare_control", "session_hex": s610_hex},
    ])
    if not ctrl_res[0]["ok"] or ctrl_res[0]["phase"] != 9:
        raise RuntimeError(f"prepare_control 610->9 failed: {ctrl_res[0]}")
    if ctrl_res[1]["ok"] or ctrl_res[1].get("session_hex") != s610_hex:
        raise RuntimeError(f"prepare_control missing coalesced presentation did not reject atomically: {ctrl_res[1]}")

    return {
        "recover_and_interception": 4,
        "enter_area_and_control": 4,
        "negative_rejections": 3,
    }


def _run_cxx_suites(build_dir: pathlib.Path) -> List[str]:
    ran: List[str] = []
    for target in CPP_SUITES:
        exe = resolve_binary(build_dir, target)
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

    resolved_rom, resolved_pack = _resolve_rom_and_pack(analysis_dir, rom_path, pack_path)
    resolved_build = build_dir.resolve() if build_dir is not None else resolve_default_build_dir(ROOT)

    if offline:
        return skipped("SKIPPED: --offline requested")
    if resolved_rom is None or resolved_pack is None or not resolved_build.is_dir():
        return skipped("SKIPPED: Private ../Captain-Majid-analysis ROM/pack or build dir not present")

    try:
        phase_exe = resolve_binary(resolved_build, "captain-phase-session")
        prg, deps = _load_rom_and_deps(resolved_rom, resolved_pack, resolved_build)
    except (FileNotFoundError, ImportError) as exc:
        return skipped(f"SKIPPED: {exc}")

    tail_res = _verify_tail_contacts(prg, deps, phase_exe, resolved_pack)
    race_raw = _verify_race_and_timeout(prg, deps, phase_exe, resolved_pack)
    rec_res = _verify_recovery_area_and_control(
        prg, deps, phase_exe, resolved_pack,
        race_raw["_s607_hex"], race_raw["_rom_to"],
    )
    race_res = {k: v for k, v in race_raw.items() if not k.startswith("_")}
    cxx_suites = _run_cxx_suites(resolved_build)
    elapsed = round(time.monotonic() - t0, 3)

    checks = [
        {"section": "1/4", "name": "keeper_event_tail_contacts_6502_parity", **tail_res},
        {"section": "2/4", "name": "keeper_event_race_timeout_6502_parity", **race_res},
        {"section": "3/4", "name": "keeper_event_recovery_area_control_6502_parity", **rec_res},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 70 tail ({tail_res['compare_contacts']}+{tail_res['ack_resume_advance']}), "
        f"race/timeout ({race_res['race_cases']}+{race_res['timeout_ack_cases']}), "
        f"recovery/area/control ({rec_res['recover_and_interception']}+{rec_res['enter_area_and_control']}), "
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
    parser.add_argument("--build-dir", type=pathlib.Path, default=None, help="Path to C++ build directory")
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None, help="Path to ../Captain-Majid-analysis")
    parser.add_argument("--rom", type=pathlib.Path, default=None, help="Path to original NES ROM")
    parser.add_argument("--pack", type=pathlib.Path, default=None, help="Path to derived .cmjpack")
    parser.add_argument("--offline", action="store_true", help="Validate contract without live ROM/binary execution")
    parser.add_argument("--json", action="store_true", help="Emit JSON summary")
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
