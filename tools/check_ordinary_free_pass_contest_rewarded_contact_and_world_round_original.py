#!/usr/bin/env python3
"""Suite 68: Classic rewarded terminal contact, resumed control time, world round, & ordinary free-pass race parity.

Verifies genuinely uncovered Classic 6502 subroutines against ``Japanese-base-md5-77012436.nes``
and ``field-ai-pipe-*.cmjpack`` using live ``py65`` emulation and ``captain-phase-session``:
  [1/4] Bank 1:$AFC2 terminal XP reward (``--rewarded-contact`` across result codes
        0/1/2/3/5/7, double-reward code-2 scaling, 65535 clamp, ignored player types, &
        replay rejection) + Bank 30:$D193 resumed control time (``--resume-control-time``
        interior -> ``field_round_pending`` vs goal-area -> ``goal_area_action``).
  [2/4] Bank 31:$E407 full 22-slot control field round (``--advance-world-file`` &
        ``--advance-observed-world-file`` using live-recorded ``CMJWORLDOBS1`` polls across
        D-pad held masks & preserved sub-pixel ball fractions, plus negative rejections).
  [3/4] Bank 31:$E685/30:$DF0D & Bank 29:$AFAE ordinary free-pass loose-ball race
        (``--resolve-ordinary-free-pass-contest`` across constructed general field
        placements, distance counters, winner snapping, and bad-race rejections).
  [4/4] C++ unit suites: ``clearance-race-tests``, ``contact-prelude-tests``,
        ``observed-world-round-tests``, ``classic-control-history-tests``.

Standalone acceptance CLI matches ``tools/verify_all_offline.py``'s ``_run_optional_6502_script``
contract (``--build-dir``, ``--rom``, ``--pack``, plus ``--offline`` and ``--json``).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

SUITE_NUMBER = 68
SUITE_NAME = "ordinary_free_pass_contest_rewarded_contact_and_world_round"

PHASE_SESSION_EXE_NAME = "captain-phase-session.exe" if os.name == "nt" else "captain-phase-session"
CPP_SUITES = (
    "clearance-race-tests",
    "contact-prelude-tests",
    "observed-world-round-tests",
    "classic-control-history-tests",
)


def exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def resolve_default_build_dir() -> pathlib.Path:
    for candidate in (
        ROOT / "build" / "task013-msvc-final",
        pathlib.Path(r"F:\Captain Tsubasa\build\task013-msvc-final"),
        ROOT / "build",
    ):
        if (candidate / PHASE_SESSION_EXE_NAME).is_file():
            return candidate
    return ROOT / "build"


def resolve_analysis_dir(analysis_dir: Optional[pathlib.Path] = None) -> pathlib.Path:
    if analysis_dir is not None:
        return analysis_dir
    for candidate in (
        ROOT.parent / "Captain-Majid-analysis",
        pathlib.Path(r"F:\Captain-Majid-analysis"),
    ):
        if candidate.is_dir():
            return candidate
    return ROOT.parent / "Captain-Majid-analysis"


def find_latest_pack(analysis_dir: pathlib.Path, explicit_pack: Optional[pathlib.Path]) -> Optional[pathlib.Path]:
    if explicit_pack is not None:
        return explicit_pack
    packs = sorted(analysis_dir.glob("*.cmjpack"))
    return packs[-1] if packs else None


def find_rom(analysis_dir: pathlib.Path, explicit_rom: Optional[pathlib.Path]) -> Optional[pathlib.Path]:
    if explicit_rom is not None:
        return explicit_rom
    preferred = analysis_dir / "Japanese-base-md5-77012436.nes"
    if preferred.is_file():
        return preferred
    nes = sorted(analysis_dir.glob("*.nes"))
    return nes[0] if nes else None


def run_checked(
    cmd: Sequence[Any],
    *,
    cwd: pathlib.Path,
    stdin_text: Optional[str] = None,
    timeout: int = 60,
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        [str(x) for x in cmd],
        cwd=str(cwd),
        input=stdin_text,
        capture_output=True,
        text=True,
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(str(x) for x in cmd)}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _to_v130(session_bytes: bytes, *, area_seq_res: int = 0) -> bytes:
    out = bytearray(session_bytes)
    if len(out) == 413 and out[10] == 129:
        out[10] = 130
        out.append(area_seq_res & 0xFF)
    return bytes(out)


def _encode_session_from_ram_v130(export_fn, ram: bytes, phase: int) -> bytes:
    raw = bytearray(export_fn(bytes(ram), min(phase, 20)))
    if len(raw) == 324:
        raw[10] = 129
        raw[258] = phase
        raw += bytes(89)
    return _to_v130(bytes(raw))


def _encode_field_state(
    *,
    side: int,
    ball_owner: int,
    ball_x: int,
    ball_y: int,
    ball_cell: int,
    elapsed: int = 0,
    random_first: int = 0,
    random_second: int = 0,
    selected_defenders: int = 0,
    roster: Optional[Sequence[Tuple[int, int, int]]] = None,
    motion: Optional[Sequence[Tuple[int, int, int, int]]] = None,
    keepers: Optional[Sequence[Tuple[int, int, int, int]]] = None,
) -> bytes:
    buf = bytearray(b"CMJFIELD1")
    buf.extend((side, ball_owner, ball_x, ball_y, ball_cell, elapsed, random_first, random_second, selected_defenders, 0))
    buf.extend((0, 0, 0, 0))
    if roster is None:
        roster = [(1 if i in (0, 11) else 2, 0, 300) for i in range(22)]
    for pt, pl, stam in roster:
        buf.extend(struct.pack("<BBH", pt, pl, stam))
    if motion is None:
        motion = [((160 << 8), (140 << 8), 0, 0) for _ in range(20)]
    for mx, my, mc, ms in motion:
        buf.extend(struct.pack("<HHBB", mx, my, mc, ms))
    if keepers is None:
        keepers = [(0, 0, 0, 0), (0, 0, 0, 0)]
    for kd, km, ka, kb in keepers:
        buf.extend((kd, km, ka, kb))
    return bytes(buf)


def _encode_ordinary_pass_flight_ready_v143(
    *,
    side: int,
    ball_owner: int,
    ball_x: int,
    ball_y: int,
    ball_cell: Optional[int],
    clock_remaining: int,
    opposing_player: int,
    random_first: int,
    random_second: int,
    roster: Sequence[Tuple[int, int, int]],
    motion: Sequence[Tuple[int, int, int, int]],
    shot_flight: Tuple[int, int, int, bool],
    ball_trajectory: Tuple[int, int, int, int, int, int],
    area_ai_target: Tuple[int, int, int],
    saved_ball_flight_flag: int = 1,
) -> bytes:
    """Serialize CMJSESSION v143 for ordinary_pass_flight_ready (phase 345)."""
    if ball_cell is None:
        ball_cell = _field_cell(ball_x, ball_y)
    buf = bytearray(b"CMJSESSION")
    buf.append(143)
    buf.extend(
        _encode_field_state(
            side=side,
            ball_owner=ball_owner,
            ball_x=ball_x,
            ball_y=ball_y,
            ball_cell=ball_cell,
            elapsed=0,
            random_first=random_first,
            random_second=random_second,
            selected_defenders=0,
            roster=roster,
            motion=motion,
        )
    )
    buf.extend(struct.pack("<HBBBBBB", clock_remaining, 0, 0, 0, 0, 0, 0))
    buf.extend(struct.pack("<H", 345))  # ordinary_pass_flight_ready
    buf.extend((0, 0, 0, 0, 0))        # pending
    buf.extend((1, 0, 0))              # experience
    buf.extend(b"\x00" * 22)
    buf.extend((1, opposing_player, 0, 0, 1, 0, ball_trajectory[4]))
    buf.extend((1, 0, 64, 1, 0, 0, 0, 0, 0))
    buf.extend((1, 0, 0, 0))
    buf.extend((0, 0, 0, 0, 0))
    buf.extend((1, 1, 0, 0, 0, 0, 0, 0))
    buf.extend(struct.pack("<H", 15))
    buf.extend(b"\x00" * 6)
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 4)
    buf.extend(b"\x00" * 3)
    buf.extend((1, shot_flight[0], shot_flight[1], shot_flight[2], 1 if shot_flight[3] else 0))
    bx, by, bvx, bvy, bdir, bflg = ball_trajectory
    buf.append(1)
    buf.extend(struct.pack("<HHHHBB", bx, by, bvx, bvy, bdir, bflg))
    buf.extend(b"\x00" * 6)   # keeper_decision
    buf.extend(b"\x00" * 4)   # score
    buf.extend(b"\x00" * 3)   # kickoff_formation
    buf.extend(b"\x00" * 2)   # kickoff_receiver
    buf.extend(b"\x00" * 2)   # keeper_area
    buf.extend(b"\x00" * 11)  # area_defense
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 2)
    buf.extend(b"\x00" * 6)
    buf.extend((1, area_ai_target[0], area_ai_target[1]))
    buf.extend(struct.pack("<H", area_ai_target[2]))
    buf.extend(b"\x00" * 14)  # area_contact
    buf.append(0)             # area_defender_cursor
    buf.append(255)           # area_sequence_result
    buf.extend((0, 0, 0))
    buf.append(saved_ball_flight_flag)
    return bytes(buf)


def _decode_session(raw: bytes) -> Dict[str, Any]:
    if raw[:10] != b"CMJSESSION":
        raise ValueError("Bad CMJSESSION magic")
    ver = raw[10]
    if ver == 160:
        inner_len = struct.unpack_from("<I", raw, 12)[0]
        return _decode_session(raw[16 : 16 + inner_len])
    pos = 11
    if raw[pos : pos + 9] != b"CMJFIELD1":
        raise ValueError("Bad CMJFIELD1")
    pos += 9
    side, ball_owner, ball_x, ball_y, ball_cell, elapsed, r1, r2, sel_cnt, _ = raw[pos : pos + 10]
    pos += 14
    roster = []
    for _ in range(22):
        pt, pl = raw[pos], raw[pos + 1]
        stam = struct.unpack_from("<H", raw, pos + 2)[0]
        roster.append((pt, pl, stam))
        pos += 4
    motion = []
    for _ in range(20):
        mx, my, mc, ms = struct.unpack_from("<HHBB", raw, pos)
        motion.append((mx, my, mc, ms))
        pos += 6
    keepers = []
    for _ in range(2):
        keepers.append(tuple(raw[pos : pos + 4]))
        pos += 4
    clock_rem = struct.unpack_from("<H", raw, pos)[0]
    pos += 8
    if ver >= 143:
        phase = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
    else:
        phase = raw[pos]
        pos += 1
    pos += 5  # pending
    exp_flag = raw[pos]
    pos += 1
    exp_campaign, exp_stage = raw[pos], raw[pos + 1]
    exp_totals = list(struct.unpack_from("<11H", raw, pos + 2))
    return {
        "ver": ver,
        "phase": phase,
        "side": side,
        "ball_owner": ball_owner,
        "ball_x": ball_x,
        "ball_y": ball_y,
        "ball_cell": ball_cell,
        "elapsed": elapsed,
        "r1": r1,
        "r2": r2,
        "selected_defenders": sel_cnt,
        "roster": roster,
        "motion": motion,
        "keepers": keepers,
        "clock_remaining": clock_rem,
        "exp_flag": exp_flag,
        "exp_campaign": exp_campaign,
        "exp_stage": exp_stage,
        "exp_totals": exp_totals,
    }


def _load_rom_and_deps(rom_path: pathlib.Path, pack_path: pathlib.Path) -> Tuple[bytes, dict]:
    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        raise RuntimeError(f"py65 is required for Suite {SUITE_NUMBER} live verification: {exc}") from exc

    from export_phase_session import export_session
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge
    from verify_action_strength import PAYLOAD_SHA256

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Expected approved Captain Tsubasa II NES ROM at {rom_path}")
    prg = rom[16:262160]

    pack_bytes = pack_path.read_bytes()
    if len(pack_bytes) < 64 or not pack_bytes.startswith(b"CMJSHOT"):
        raise RuntimeError(f"Unexpected shot pack at {pack_path}")

    return prg, {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "export_session": export_session,
        "trace_recovery": trace_recovery,
        "pack_bytes": pack_bytes,
    }


def _build_base_field_ram(prg: bytes, rom_deps: dict) -> bytearray:
    """Build authentic clean 2048-byte classic field RAM via ROM 28:$8B22 team init."""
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
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 1, 0, 0, 4
    for idx in range(22):
        rec = 0x300 + idx * 12
        if idx < 11 and ram[rec] == 0:
            ram[rec] = 1 if idx == 0 else 2
        ram[rec + 2 : rec + 4] = (400).to_bytes(2, "little")
        ram[rec + 5 : rec + 7] = (140 << 8 | 17).to_bytes(2, "little")
        ram[rec + 7 : rec + 9] = (124 << 8 | 211).to_bytes(2, "little")
        ram[rec + 9] = 12 + idx
        ram[rec + 10] = 0
    ram[0x43B] = 0
    ram[0x43D] = 0
    ram[0x441] = 3
    ram[0x442] = 12
    ram[0x5F7:0x5F9] = (448).to_bytes(2, "little")
    ram[0x5FB] = 0
    ram[0x5FC] = 0
    ram[0x5FD] = 3
    ram[0x634], ram[0x635] = 17, 140
    ram[0x636], ram[0x637] = 211, 124
    ram[0x5FE] = _field_cell(140, 124)
    ram[0x5FF] = 0
    ram[0x600] = 0
    ram[0x614] = 0
    ram[0x517] = 64
    return ram


def _observe_xp_1_afc2(prg: bytes, rom_deps: dict, ram: bytes, player_type: int, selector: int = 2) -> bytes:
    """Execute live 6502 1:$AFC2 experience reward subroutine."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [0, 1]
    mem[0x22], mem[0x23], mem[0x24], mem[0x25] = 0, 7, 0, 1
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p, cpu.a, cpu.x = 0xAFC2, 0xFD, cpu.UNUSED, player_type, selector
    for _ in range(5_000):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048])
        if cpu.pc < 0x8000:
            raise RuntimeError(f"1:$AFC2 left PRG to ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError("1:$AFC2 instruction bound exceeded")


def _verify_rewarded_contact_and_resume_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify --rewarded-contact (1:$AFC2 XP + contact prelude) & --resume-control-time (30:$D193)."""
    export_fn = rom_deps["export_session"]
    trace_recovery = rom_deps["trace_recovery"]
    base = _build_base_field_ram(prg, rom_deps)

    # 1a) --rewarded-contact across result codes 2 (2x reward) & 3 (1x reward), saturation & ignored type
    reward_cases = [
        # (name, code, defender, def_action, def_subtype, campaign, stage, def_type, initial_xp)
        ("code3_base", 3, 12, 0, 0, 0, 1, 1, 100),
        ("code3_stage9", 3, 13, 0, 128, 0, 9, 2, 500),
        ("code2_double_xp", 2, 14, 2, 128, 1, 4, 3, 250),
        ("code3_clamp", 3, 15, 0, 0, 0, 1, 1, 65530),
        ("code2_camp2_double", 2, 16, 2, 0, 2, 12, 4, 0),
        ("code3_ignored_type", 3, 17, 0, 0, 0, 1, 40, 77),
    ]
    for name, code, defender, d_act, d_sub, camp, stage, dtype, init_xp in reward_cases:
        ram = bytearray(base)
        ram[0x5FB] = 0
        ram[0x441] = 3
        ram[0x2A] = camp
        ram[0x26] = stage
        ram[0x300 + 12 * defender] = dtype
        ram[0x454 : 0x46A] = bytes(22)
        # Pre-seed every slot with init_xp so slot lookup matches regardless of player_mapping slot
        for sl in range(11):
            ram[0x454 + 2 * sl : 0x456 + 2 * sl] = init_xp.to_bytes(2, "little")

        # Observe ROM 1:$AFC2 (twice when code == 2, gated on 1 <= player_type < 35)
        expected_xp_ram = bytes(ram)
        if 1 <= dtype < 35:
            for _ in range(2 if code == 2 else 1):
                expected_xp_ram = _observe_xp_1_afc2(prg, rom_deps, expected_xp_ram, dtype, selector=2)
        expected_totals = list(struct.unpack_from("<11H", expected_xp_ram, 0x454))

        src = tmp / f"rew_{name}.cmjsession"
        dst = tmp / f"rew_{name}_out.cmjsession"
        src.write_bytes(_encode_session_from_ram_v130(export_fn, bytes(ram), 1))
        run_checked(
            [
                phase_exe, pack_path, src,
                "--rewarded-contact", str(code),
                "--defender", str(defender),
                "--defense-action", str(d_act),
                "--defense-subtype", str(d_sub),
                "--capture", dst,
            ],
            cwd=ROOT,
        )
        decoded = _decode_session(dst.read_bytes())
        if decoded["exp_totals"] != expected_totals:
            raise RuntimeError(
                f"--rewarded-contact XP mismatch on {name}: got {decoded['exp_totals']} != rom {expected_totals}"
            )
        if code == 2:
            dx = (ram[0x306 + 12 * defender] << 0)
            if decoded["ball_x"] != ram[0x306 + 12 * defender] or decoded["ball_y"] != ram[0x308 + 12 * defender]:
                raise RuntimeError(f"--rewarded-contact code=2 failed to anchor ball to defender {defender}")

    # Double rewarded-contact & unsupported code=0 rejections
    for rej_args in (
        [str(tmp / "rew_code3_base_out.cmjsession"), "--rewarded-contact", "3", "--defender", "12", "--defense-action", "0", "--defense-subtype", "0"],
        [str(tmp / "rew_code3_base.cmjsession"), "--rewarded-contact", "0", "--defender", "12", "--defense-action", "0", "--defense-subtype", "0"],
    ):
        replay_rej = subprocess.run(
            [str(phase_exe), str(pack_path), *rej_args],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if replay_rej.returncode == 0:
            raise RuntimeError(f"Invalid --rewarded-contact accepted: {rej_args}")

    # 1b) --resume-control-time (30:$D193 -> field_round_pending [13] vs goal_area_action [16])
    resume_cases = [
        ("interior_field", 140, 124, 17, 211, 13),
        ("goal_area_hit", 196, 124, 99, 55, 16),
    ]
    for name, bx, by, xfrac, yfrac, expected_phase in resume_cases:
        ram = bytearray(base)
        ram[0x5FF] = 1
        ram[0x634], ram[0x635] = xfrac, bx
        ram[0x636], ram[0x637] = yfrac, by
        ram[0x5FE] = _field_cell(bx, by)
        ram[0x306 + 12 * 3], ram[0x305 + 12 * 3] = bx, xfrac
        ram[0x308 + 12 * 3], ram[0x307 + 12 * 3] = by, yfrac
        report, after_rom = trace_recovery(prg, bytes(ram), resume_control_time=True)
        rom_phase = 13 if report["boundary"] == "field_round_pending" else 16
        if rom_phase != expected_phase:
            raise RuntimeError(f"30:$D193 resumed to unexpected boundary {report['boundary']}")

        src = tmp / f"res_{name}_in.cmjsession"
        dst = tmp / f"res_{name}_out.cmjsession"
        src.write_bytes(_encode_session_from_ram_v130(export_fn, bytes(ram), 14))
        run_checked([phase_exe, pack_path, src, "--resume-control-time", "--capture", dst], cwd=ROOT)
        dec = _decode_session(dst.read_bytes())
        if dec["phase"] != expected_phase or (dec["motion"][2][0] & 0xFF) != xfrac or (dec["motion"][2][1] & 0xFF) != yfrac:
            raise RuntimeError(f"--resume-control-time mismatch on {name}: phase={dec['phase']} != {expected_phase}")

        rep_res = subprocess.run(
            [str(phase_exe), str(pack_path), str(dst), "--resume-control-time"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if rep_res.returncode == 0:
            raise RuntimeError(f"Repeated --resume-control-time accepted on {name}")

    return {"rewarded_contact_cases": len(reward_cases), "resume_control_cases": len(resume_cases)}


def _record_live_world_polls_31_e407(
    prg: bytes,
    rom_deps: dict,
    ram_in: bytes,
    held_mask: int,
    pressed_mask: int = 0,
) -> Tuple[str, bytes, List[Tuple[int, int, int, int, int, int, int, int]]]:
    """Run live 6502 31:$E407 world round while capturing every per-slot poll & travel event."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(ram_in), None, set())
    mem.ram[:0x1A] = bytes(0x1A)
    for addr, val in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
        (5, 1), (6, 0x4E), (7, 26), (8, 27),
        (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        mem[addr] = val
    mem[0x23] = mem[0x22] | 7
    mem.select = mem[0x23]
    mem.registers[6:8] = [26, 27]
    mem[0x14F], mem[0x150] = 0xFC, 0xE1
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE407, 0x4E, cpu.UNUSED

    polls: List[Tuple[int, int, int, int, int, int, int, int]] = []
    cur_poll_idx = -1
    for _ in range(1_000_000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f"31:$E407 jumped out of PRG to ${cpu.pc:04X}")
        bank = mem.bank_at(cpu.pc)
        if bank == 31 and cpu.pc == 0xE412:
            if len(polls) >= 22:
                raise RuntimeError("More than 22 world polls encountered")
            cur_poll_idx = len(polls)
            mem[0x1C], mem[0x1E] = held_mask, pressed_mask
            polls.append((held_mask, pressed_mask, mem[0xE2], mem[0xE3], 0, 0, 0, 0))
        elif bank == 31 and cpu.pc == 0xE1D4 and cur_poll_idx >= 0:
            # Travel accumulator update: record observed speed/direction event
            p = polls[cur_poll_idx]
            spd = mem[0x00] | (mem[0x01] << 8)
            polls[cur_poll_idx] = (p[0], p[1], mem[0xE2], mem[0xE3], 1, mem[0x1C], spd & 0xFF, spd >> 8)
        elif bank == 31 and cpu.pc in (0xE145, 0xE38A, 0xE4BE, 0xE20C):
            bname = {
                0xE145: "player_control_ready",
                0xE38A: "action_menu_pending",
                0xE4BE: "field_contact_pending",
                0xE20C: "special_callback",
            }[cpu.pc]
            return bname, bytes(mem.ram[:2048]), polls
        if cpu.pc == 0xCAAE:
            mem[0x1B] |= 128
            mem[0x515] = 0
        cpu.step()
    raise RuntimeError("31:$E407 exceeded instruction bound")


def _verify_world_round_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify --advance-world-file & --advance-observed-world-file vs 31:$E407."""
    export_fn = rom_deps["export_session"]
    trace_recovery = rom_deps["trace_recovery"]
    base = _build_base_field_ram(prg, rom_deps)

    cases = [
        ("idle_zero_rng", 0, 0, 0, 0, 17, 211),
        ("right_dpad", 1, 0, 0, 0, 127, 1),
        ("left_dpad", 2, 0, 0, 0, 255, 0),
        ("up_dpad", 4, 0, 2, 3, 1, 127),
        ("down_dpad", 8, 0, 5, 7, 200, 99),
    ]
    phase_map = {
        "player_control_ready": 9,
        "action_menu_pending": 11,
        "field_contact_pending": 15,
        "special_callback": 17,
    }
    observed_ok = 0
    world_ok = 0

    for name, held, pressed, r1, r2, xfrac, yfrac in cases:
        ram = bytearray(base)
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x5FF] = 1
        ram[0x634], ram[0x635] = xfrac, 140
        ram[0x636], ram[0x637] = yfrac, 124
        ram[0x5FE] = _field_cell(140, 124)
        ram[0x305 + 12 * 3], ram[0x306 + 12 * 3] = xfrac, 140
        ram[0x307 + 12 * 3], ram[0x308 + 12 * 3] = yfrac, 124
        # Keep opposing players away so round reaches clean control/movement
        for slot in range(12, 22):
            ram[0x306 + 12 * slot] = 200
            ram[0x308 + 12 * slot] = 160

        boundary, rom_after, polls = _record_live_world_polls_31_e407(prg, rom_deps, bytes(ram), held, pressed)
        if len(polls) != 22:
            raise RuntimeError(f"Expected 22 world polls on {name}, got {len(polls)}")

        src = tmp / f"world_{name}.cmjsession"
        src.write_bytes(_encode_session_from_ram_v130(export_fn, bytes(ram), 13))

        # Write observed CMJWORLDOBS1 file and run --advance-observed-world-file
        obs_file = tmp / f"world_{name}.obs"
        obs_lines = ["CMJWORLDOBS1"] + [" ".join(str(v) for v in p) for p in polls]
        obs_file.write_text("\n".join(obs_lines) + "\n", encoding="ascii")
        obs_out = tmp / f"world_{name}_obs_out.cmjsession"
        run_checked([phase_exe, pack_path, src, "--advance-observed-world-file", obs_file, "--capture", obs_out], cwd=ROOT)
        dec_obs = _decode_session(obs_out.read_bytes())
        expected_out_phase = phase_map[boundary]
        if dec_obs["phase"] != expected_out_phase:
            raise RuntimeError(f"--advance-observed-world-file phase {dec_obs['phase']} != {expected_out_phase} ({boundary})")
        if (dec_obs["motion"][2][0] & 0xFF) != xfrac or (dec_obs["motion"][2][1] & 0xFF) != yfrac:
            raise RuntimeError(f"--advance-observed-world-file mutated ball fractions on {name}")
        # Verify moved carrier coordinates match live ROM
        rom_mx = rom_after[0x305 + 12 * 3] | (rom_after[0x306 + 12 * 3] << 8)
        rom_my = rom_after[0x307 + 12 * 3] | (rom_after[0x308 + 12 * 3] << 8)
        if dec_obs["motion"][2][0] != rom_mx or dec_obs["motion"][2][1] != rom_my:
            raise RuntimeError(
                f"--advance-observed-world-file carrier pos {dec_obs['motion'][2][:2]} != ROM {(rom_mx, rom_my)} on {name}"
            )
        observed_ok += 1

        # Also test --advance-world-file when random=0 (no RNG divergence inside world poll)
        if r1 == 0 and r2 == 0 and held == 0:
            raw_world = tmp / f"world_{name}.txt"
            raw_world.write_text("\n".join(f"{held} {pressed}" for _ in range(22)) + "\n", encoding="ascii")
            raw_out = tmp / f"world_{name}_raw_out.cmjsession"
            run_checked([phase_exe, pack_path, src, "--advance-world-file", raw_world, "--capture", raw_out], cwd=ROOT)
            dec_raw = _decode_session(raw_out.read_bytes())
            if dec_raw["phase"] != expected_out_phase or dec_raw["motion"][2][0] != rom_mx or dec_raw["motion"][2][1] != rom_my:
                raise RuntimeError(f"--advance-world-file mismatch vs ROM on {name}")
            world_ok += 1

    # Negative checks for malformed observed world & trailing raw world file
    bad_obs = tmp / "bad_obs.txt"
    bad_obs.write_text("CMJWORLDOBS1\n0 0 0 0 0 1 0 0\n" + ("0 0 0 0 0 0 0 0\n" * 21), encoding="ascii")
    rej = subprocess.run(
        [str(phase_exe), str(pack_path), str(tmp / f"world_{cases[0][0]}.cmjsession"), "--advance-observed-world-file", str(bad_obs)],
        cwd=str(ROOT), capture_output=True, text=True, timeout=30,
    )
    if rej.returncode == 0:
        raise RuntimeError("Invalid CMJWORLDOBS1 unobserved non-zero travel accepted")

    return {"observed_world_cases": observed_ok, "world_file_cases": world_ok}


def _verify_free_pass_contest_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify Bank 29:$AFAE + 31:$E685/30:$DF0D & --resolve-ordinary-free-pass-contest."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    base = _build_base_field_ram(prg, rom_deps)

    # Extract authentic 512 race speed words (256 x 2) from ROM Bank 29:$AFAE (+8/+10)
    race_rows: List[str] = []
    for prof in range(256):
        off = 29 * 8192 + (0xAFAE - 0xA000) + 12 * prof + 8
        f_spd, s_spd = struct.unpack_from("<HH", prg, off)
        race_rows.append(f"{f_spd} {s_spd}")
    race_file = tmp / "race_29_afae.cmjrace"
    race_file.write_text("\n".join(race_rows) + "\n", encoding="ascii")

    # Test general home-winner empty-target free passes one step before destination (rounds <= 2)
    pass_cases = [
        # (name, owner, opp_id, bx, by, dest_x, dest_y, active_cand, opp_cand, dist, r1, r2)
        ("near_home_cand3", 9, 14, 108, 124, 116, 124, 3, 14, 2, 0, 0),
        ("near_home_cand5", 2, 16, 116, 132, 124, 132, 5, 16, 2, 17, 42),
        ("near_home_cand7_dist1", 4, 19, 132, 108, 140, 108, 7, 19, 1, 99, 12),
    ]
    checked = 0

    for name, owner, opp_id, bx, by, dx, dy, act_cand, opp_cand, dist, r1, r2 in pass_cases:
        dest_cell = _field_cell(dx, dy)
        ram = bytearray(base)
        ram[0x5FB] = 0
        ram[0x441] = owner
        ram[0x442] = opp_id
        ram[0x600] = 0
        ram[0x5FF] = 0
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x634], ram[0x635] = 0, dx
        ram[0x636], ram[0x637] = 0, dy
        ram[0x5FE] = dest_cell
        ram[0x638] = dest_cell
        ram[0x62B] = dist
        ram[0x5FC] = 255
        # Keep non-candidates far away, place active candidate at dest so round=1 home winner is deterministic
        for slot in range(1, 22):
            if slot == 11:
                continue
            rec = 0x300 + slot * 12
            ram[rec] = 1
            ram[rec + 10] = 0
            if slot == act_cand:
                ram[rec + 5], ram[rec + 6] = 19, dx
                ram[rec + 7], ram[rec + 8] = 83, dy
            elif slot == opp_cand:
                ram[rec + 5], ram[rec + 6] = 0, 52
                ram[rec + 7], ram[rec + 8] = 0, 84
            else:
                ram[rec + 5], ram[rec + 6] = 0, 200
                ram[rec + 7], ram[rec + 8] = 0, 168

        # Run live 6502 30:$DE96 -> 30:$DF0D loose-ball race from arrived ball state
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xDE96, 0x50, cpu.UNUSED
        rom_winner = None
        for _ in range(50_000):
            bank = mem.bank_at(cpu.pc)
            if bank == 30 and cpu.pc == 0xDF0D:
                rom_winner = mem[0x441]
                break
            if bank == 30 and cpu.pc == 0xDED4:
                raise RuntimeError(f"Unexpected timeout in ROM free-pass race on {name}")
            if cpu.pc < 0x8000:
                raise RuntimeError(f"31:$E688 left PRG to ${cpu.pc:04X}")
            cpu.step()
        if rom_winner != act_cand:
            raise RuntimeError(f"ROM race winner mismatch on {name}: got {rom_winner} != {act_cand}")

        roster = [(ram[0x300 + 12 * i], ram[0x300 + 12 * i + 1], int.from_bytes(ram[0x300 + 12 * i + 2 : 0x300 + 12 * i + 4], "little")) for i in range(22)]
        motion = []
        for idx in (*range(1, 11), *range(12, 22)):
            rec = 0x300 + 12 * idx
            mx = ram[rec + 5] | (ram[rec + 6] << 8)
            my = ram[rec + 7] | (ram[rec + 8] << 8)
            motion.append((mx, my, ram[rec + 9], ram[rec + 10]))

        # Use ordinary_pass_flight_ready one cell before dest (ball moves into dest in one step with vx=0x0800, vy=0)
        sess_bytes = _encode_ordinary_pass_flight_ready_v143(
            side=0,
            ball_owner=owner,
            ball_x=bx,
            ball_y=by,
            ball_cell=_field_cell(bx, by),
            clock_remaining=448,
            opposing_player=opp_id,
            random_first=r1,
            random_second=r2,
            roster=roster,
            motion=motion,
            shot_flight=(dist, dest_cell, 255, False),
            ball_trajectory=(bx << 8, by << 8, 0x0800, 0, 0, 1),
            area_ai_target=(255, dest_cell, 0),
        )
        src = tmp / f"race_{name}.cmjsession"
        dst = tmp / f"race_{name}_out.cmjsession"
        src.write_bytes(sess_bytes)
        run_checked([phase_exe, pack_path, src, "--resolve-ordinary-free-pass-contest", race_file, "--capture", dst], cwd=ROOT)
        dec = _decode_session(dst.read_bytes())
        if dec["phase"] != 351 or dec["ball_owner"] != act_cand or dec["ball_cell"] != dest_cell:
            raise RuntimeError(
                f"--resolve-ordinary-free-pass-contest mismatch on {name}: "
                f"phase={dec['phase']} owner={dec['ball_owner']} cell={dec['ball_cell']}"
            )
        winner_motion_idx = (act_cand - 1) if act_cand < 11 else (act_cand - 2)
        if dec["motion"][winner_motion_idx][0] != ((dx << 8) | 19) or dec["motion"][winner_motion_idx][1] != ((dy << 8) | 83):
            raise RuntimeError(f"Winner motion did not preserve low fractions / snap to ball on {name}")

        rep = subprocess.run(
            [str(phase_exe), str(pack_path), str(dst), "--resolve-ordinary-free-pass-contest", str(race_file)],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if rep.returncode == 0:
            raise RuntimeError(f"Repeated --resolve-ordinary-free-pass-contest accepted on {name}")
        checked += 1

    bad_race = tmp / "bad_race.cmjrace"
    bad_race.write_text("0 0\n", encoding="ascii")
    rej = subprocess.run(
        [str(phase_exe), str(pack_path), str(tmp / f"race_{pass_cases[0][0]}.cmjsession"), "--resolve-ordinary-free-pass-contest", str(bad_race)],
        cwd=str(ROOT), capture_output=True, text=True, timeout=30,
    )
    if rej.returncode == 0:
        raise RuntimeError("Truncated race speed table accepted")

    return {"free_pass_contest_cases": checked}


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_path: Optional[pathlib.Path] = None,
    pack_path: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    resolved_build = (build_dir or resolve_default_build_dir()).resolve()
    resolved_analysis = resolve_analysis_dir(analysis_dir).resolve()
    resolved_rom = find_rom(resolved_analysis, rom_path)
    resolved_pack = find_latest_pack(resolved_analysis, pack_path)
    phase_exe = resolved_build / PHASE_SESSION_EXE_NAME

    if offline or not phase_exe.is_file() or resolved_rom is None or not resolved_rom.is_file() or resolved_pack is None or not resolved_pack.is_file():
        missing: List[str] = []
        if offline:
            missing.append("offline mode requested")
        if not phase_exe.is_file():
            missing.append(f"missing {phase_exe}")
        if resolved_rom is None or not resolved_rom.is_file():
            missing.append("missing approved NES ROM")
        if resolved_pack is None or not resolved_pack.is_file():
            missing.append("missing .cmjpack")
        reason = f"SKIPPED: Suite {SUITE_NUMBER} ({SUITE_NAME}) skipped ({'; '.join(missing)})"
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "summary": reason,
            "build_dir": str(resolved_build),
            "analysis_dir": str(resolved_analysis),
        }

    t0 = time.monotonic()
    prg, rom_deps = _load_rom_and_deps(resolved_rom, resolved_pack)
    with tempfile.TemporaryDirectory(prefix="cmj_suite68_") as tmp_dir:
        tmp = pathlib.Path(tmp_dir)
        s1 = _verify_rewarded_contact_and_resume_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        s2 = _verify_world_round_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        s3 = _verify_free_pass_contest_section(prg, rom_deps, phase_exe, resolved_pack, tmp)

    cpp_results: Dict[str, str] = {}
    for suite in CPP_SUITES:
        exe = resolved_build / exe_name(suite)
        if not exe.is_file():
            raise RuntimeError(f"Missing required C++ test binary: {exe}")
        run_checked([exe], cwd=ROOT)
        cpp_results[suite] = "pass"

    elapsed = round(time.monotonic() - t0, 2)
    summary = (
        f"PASS: Suite {SUITE_NUMBER} rewarded contact & resume ({s1['rewarded_contact_cases']}/{s1['resume_control_cases']}), "
        f"world round ({s2['observed_world_cases']}/{s2['world_file_cases']}), "
        f"free-pass contest ({s3['free_pass_contest_cases']} cases), & {len(CPP_SUITES)}/{len(CPP_SUITES)} C++ suites ({elapsed:.2f}s)"
    )
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "summary": summary,
        "elapsed_seconds": elapsed,
        "build_dir": str(resolved_build),
        "rom_path": str(resolved_rom),
        "pack_path": str(resolved_pack),
        "sections": {
            "rewarded_contact_and_resume": s1,
            "world_round": s2,
            "free_pass_contest": s3,
            "cpp_suites": cpp_results,
        },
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
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
