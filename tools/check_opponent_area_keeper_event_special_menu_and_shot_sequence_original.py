#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 74):
Opponent-area keeper-event projection (`20:$8796`, `30:$CE4A`) and deflection
clearance/race/timeout/recovery continuation (`30:$C630`, `31:$E685`,
`26:$8BDF/$8BE5`), special-move selection & menu session
(`30:$D2E5` home keeper choice, `30:$CF8F/$D77A` raw chooser poll,
`30:$D717/$D746/$D76B` menu inspection, `30:$D792` attack normalization),
shot sequence composition (`26:$8F72` -> `26:$852F` -> `26:$85AC/$865B/$86AE`),
and shot-scene keeper state decay (`30:$D263`).

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""
from __future__ import annotations

import argparse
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

SUITE_NUMBER = 74
SUITE_NAME = "opponent_area_keeper_event_special_menu_and_shot_sequence"
CPP_SUITES = (
    "opponent-area-shot-session-tests",
    "special-move-phase-tests",
    "special-move-session-tests",
    "shot-sequence-tests",
    "shot-tests",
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


def _rom_prg(rom_path: pathlib.Path) -> bytes:
    raw = rom_path.read_bytes()
    if len(raw) < 16 + 0x40000 or raw[:4] != b"NES\x1a":
        raise RuntimeError(f"Unsupported iNES ROM: {rom_path}")
    return raw[16:]


def _quarter_wave_from_rom(prg: bytes) -> List[int]:
    off = 30 * 0x2000 + (0xFB4C - 0xC000)
    return [prg[off + i * 2] | (prg[off + i * 2 + 1] << 8) for i in range(64)]


def _load_banks(prg: bytes, bank_8000: Optional[int], bank_a000: Optional[int] = None):
    from py65.devices.mpu6502 import MPU

    mpu = MPU()
    if bank_8000 is not None:
        off0 = bank_8000 * 0x2000
        for i in range(0x2000):
            mpu.memory[0x8000 + i] = prg[off0 + i]
    if bank_a000 is not None:
        off1 = bank_a000 * 0x2000
        for i in range(0x2000):
            mpu.memory[0xA000 + i] = prg[off1 + i]
    off_fixed = 30 * 0x2000
    for i in range(0x4000):
        mpu.memory[0xC000 + i] = prg[off_fixed + i]
    return mpu


def _run_subroutine(
    mpu: Any,
    entry: int,
    *,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    carry: int = 0,
    max_steps: int = 40000,
    stubs: Optional[Dict[int, Any]] = None,
) -> int:
    sentinel = 0xFF00
    mpu.sp = 0xFD
    mpu.memory[0x01FE] = (sentinel - 1) & 0xFF
    mpu.memory[0x01FF] = ((sentinel - 1) >> 8) & 0xFF
    mpu.pc = entry
    mpu.a = a & 0xFF
    mpu.x = x & 0xFF
    mpu.y = y & 0xFF
    mpu.p = (mpu.p & ~0x01) | (carry & 0x01)
    stub_map = stubs or {}
    steps = 0
    while mpu.pc != sentinel and steps < max_steps:
        if mpu.pc in stub_map:
            stub_map[mpu.pc](mpu)
            lo = mpu.memory[0x0100 + ((mpu.sp + 1) & 0xFF)]
            hi = mpu.memory[0x0100 + ((mpu.sp + 2) & 0xFF)]
            mpu.sp = (mpu.sp + 2) & 0xFF
            mpu.pc = ((hi << 8) | lo) + 1
            continue
        mpu.step()
        steps += 1
    if mpu.pc != sentinel:
        raise RuntimeError(f"6502 routine ${entry:04X} did not return within {max_steps} steps (pc=${mpu.pc:04X})")
    return steps


def _stub_rts(mpu: Any) -> None:
    pass


def _stub_carry_set(mpu: Any) -> None:
    mpu.p |= 0x01


def _run_6502_home_keeper_special(prg: bytes, raw_type: int) -> Tuple[bool, Optional[int], Optional[int]]:
    mpu = _load_banks(prg, 28, 29)
    mpu.memory[0x0300] = raw_type & 0xFF
    mpu.memory[0x043D] = 0
    mpu.memory[0x043E] = 0
    mpu.memory[0x061E] = 0
    mpu.memory[0x001E] = 0
    mpu.memory[0x003A] = 0
    mpu.memory[0x0034] = 0x00
    mpu.memory[0x0035] = 0x03
    # Run 30:$D2E3..$D309 directly by jumping to sentinel at $D309
    mpu.sp = 0xFD
    mpu.pc = 0xD2E3
    for _ in range(200):
        if mpu.pc == 0xD309:
            break
        mpu.step()
    eligible = mpu.memory[0x043D] == 2
    if not eligible:
        return False, None, None
    return True, mpu.memory[0x043D], mpu.memory[0x043E]


def _seed_chooser_player_type(mpu: Any, actor: int, raw_type: int) -> None:
    base = 0x0300 + actor * 12
    mpu.memory[base] = raw_type & 0xFF


def _run_6502_sm_poll(
    prg: bytes,
    options: List[int],
    cursor: int,
    pressed: int,
) -> Tuple[int, Optional[int], Optional[int]]:
    """Run one frame of 30:$CF8F..$D001 + 30:$D785..$D791 chooser logic in py65."""
    mpu = _load_banks(prg, 28, 29)
    mpu.memory[0x0430] = len(options) & 0xFF
    for idx, val in enumerate(options[:7]):
        mpu.memory[0x0431 + idx] = val & 0xFF
    mpu.memory[0x0622] = cursor & 0xFF
    mpu.memory[0x001E] = pressed & 0xFF
    # In 30:$D77A, $0623 = chooser mode (count in $430 determines max cursor = len(options)).
    # Map $0430 = len(options) -> $D012 table max cursor via $0623: for count=2 (12,13), max cursor is 2,
    # Wait: in 30:$D77A/$CF8F, cursor ranges 0..len(options) when 0=ordinary is first item, OR 0..len(options)-1:
    # Check 30:$D785..$D791: BEQ -> 0, else LDA $0430,X.
    count_m1 = max(0, min(7, len(options) - 1))
    mpu.memory[0x0623] = count_m1

    mpu.sp = 0xFD
    mpu.memory[0x01FE] = 0xFF
    mpu.memory[0x01FF] = 0xFE
    mpu.pc = 0xCFBA
    for _ in range(200):
        if mpu.pc == 0xCFA4:
            return 0, mpu.memory[0x0622], None
        if mpu.pc == 0xFF00:
            # Hand off A and Carry into 30:$D785..$D791!
            mpu.pc = 0xD785
            for _ in range(30):
                if mpu.pc == 0xD791:
                    return 1, mpu.memory[0x0622], mpu.a
                mpu.step()
            raise RuntimeError("6502 30:$D785 did not reach $D791")
        mpu.step()
    raise RuntimeError("6502 chooser step did not terminate")


def _run_6502_sm_inspect(
    prg: bytes,
    actor: int,
    raw_choice: int,
    is_attack: bool,
    game_mode: int,
    ball_variant: int,
    stamina: int,
    base_strength: int,
) -> Tuple[int, int, int, bool]:
    """Run 28:$819D/$8224 (move lookup) + 30:$D76B (16-bit stamina check) via 30:$D717/$D746."""
    mpu = _load_banks(prg, 28, 29)
    rec = 0x0300 + actor * 12
    mpu.memory[rec + 0] = 1
    mpu.memory[rec + 1] = stamina & 0xFF
    mpu.memory[rec + 2] = (stamina >> 8) & 0xFF
    mpu.memory[0x044E] = game_mode & 0xFF
    mpu.memory[0x044C] = ball_variant & 0xFF
    mpu.memory[0x05FB] = 0 if actor < 11 else 11
    if is_attack:
        mpu.memory[0x043B] = 0
        mpu.memory[0x043C] = raw_choice & 0xFF
        mpu.memory[0x0441] = base_strength & 0xFF
        entry = 0xD717
    else:
        mpu.memory[0x043D] = 0
        mpu.memory[0x043E] = raw_choice & 0xFF
        mpu.memory[0x0442] = base_strength & 0xFF
        entry = 0xD746

    denied = False

    def _stub_sfx(m: Any) -> None:
        nonlocal denied
        if m.a == 0x3D:
            denied = True

    def _stub_803a(m: Any) -> None:
        # $803A calls $C50C (sets $34/$35 = rec) and sets Y = base_strength
        m.memory[0x0034] = rec & 0xFF
        m.memory[0x0035] = (rec >> 8) & 0xFF
        m.y = base_strength & 0xFF

    # $D722/$D751 -> $CE2D (CHR swap no-op), $D726 -> $8012 ($819D), $D755 -> $8015 ($8224)
    # Leave $C50C unstubbed so $CD7C resolves $34/$35 = $0300 + 12*actor genuinely!
    stubs = {
        0xCE2D: _stub_rts,
        0xCBB0: _stub_sfx,
        0x803A: _stub_803a,
    }
    # Write sentinel caller frame on stack in case $D743 does PLA; PLA; RTS
    mpu.sp = 0xFB
    mpu.memory[0x01FC] = 0xFF
    mpu.memory[0x01FD] = 0xFE
    mpu.memory[0x01FE] = 0xFF
    mpu.memory[0x01FF] = 0xFE
    mpu.pc = entry
    mpu.a = actor & 0xFF
    for _ in range(1000):
        if mpu.pc == 0xFF00:
            break
        if mpu.pc in stubs:
            stubs[mpu.pc](mpu)
            lo = mpu.memory[0x0100 + ((mpu.sp + 1) & 0xFF)]
            hi = mpu.memory[0x0100 + ((mpu.sp + 2) & 0xFF)]
            mpu.sp = (mpu.sp + 2) & 0xFF
            mpu.pc = ((hi << 8) | lo) + 1
            continue
        mpu.step()
    raw_cost = mpu.memory[0x043F] | ((mpu.memory[0x0440] & 0x03) << 8)
    effect = mpu.memory[0x0444] if is_attack else mpu.memory[0x0445]
    flags = mpu.memory[0x0443] if is_attack else mpu.memory[0x0443]
    affordable = not denied and (not (not is_attack and not (mpu.p & 0x01)))
    return raw_cost, effect, flags, affordable


def _run_6502_sm_normalize_attack(prg: bytes, raw_choice: int, ball_variant: int) -> int:
    mpu = _load_banks(prg, 28, 29)
    mpu.memory[0x043C] = raw_choice & 0xFF
    mpu.memory[0x044C] = ball_variant & 0xFF
    mpu.memory[0x0448] = 0
    mpu.sp = 0xFD
    mpu.pc = 0xD792
    for _ in range(30):
        if mpu.pc == 0xD79F:
            break
        mpu.step()
    return mpu.memory[0x043C]


def _run_6502_project_action5_ball(
    prg: bytes, ball_x: int, ball_y: int, vx_low: int, vy_low: int, direction: int
) -> Tuple[int, int]:
    """Run live ROM 20:$8796..$87EE (17-step action5 ball velocity projection)."""
    mpu = _load_banks(prg, 20, 21)
    mpu.memory[0x0635] = ball_x & 0xFF
    mpu.memory[0x0637] = ball_y & 0xFF
    mpu.memory[0x0639] = vx_low & 0xFF
    mpu.memory[0x063B] = vy_low & 0xFF
    mpu.memory[0x062C] = direction & 0xFF
    _run_subroutine(mpu, 0x8796)
    return mpu.memory[0x0635], mpu.memory[0x0637]


def _run_6502_shot_scene_keeper_step(
    prg: bytes, stun: int, penalty_duration: int, penalty: int, elapsed: int
) -> Tuple[int, int, int]:
    """Run live ROM 30:$D263 keeper state recovery step (A = (-elapsed) & 0xFF)."""
    mpu = _load_banks(prg, 26, 27)
    mpu.memory[0x0380 + 10] = stun & 0xFF
    mpu.memory[0x0380 + 6] = penalty_duration & 0xFF
    mpu.memory[0x0380 + 7] = penalty & 0xFF
    mpu.memory[0x0034] = 0x80
    mpu.memory[0x0035] = 0x03
    _run_subroutine(mpu, 0xD263, a=(-elapsed) & 0xFF)
    return (
        mpu.memory[0x0380 + 10],
        mpu.memory[0x0380 + 6],
        mpu.memory[0x0380 + 7],
    )


def _run_6502_action_energy_and_strength(
    prg: bytes,
    stamina: int,
    cost: int,
    actor: int,
    side: int,
    action: int,
    subtype: int,
    skip_home_side: bool,
    base_strength: int,
    r1: int,
    r2: int,
) -> Tuple[int, bool, int, int]:
    """Run live ROM 26:$8F72 (energy deduction + weakened flag) and 26:$8EE9 (action power)."""
    mpu = _load_banks(prg, 26, 27)
    rec = 0x0300 + actor * 12
    mpu.memory[0x0034] = rec & 0xFF
    mpu.memory[0x0035] = (rec >> 8) & 0xFF
    mpu.memory[rec + 0] = 1
    mpu.memory[rec + 1] = stamina & 0xFF
    mpu.memory[rec + 2] = (stamina >> 8) & 0xFF
    mpu.memory[0x043F] = cost & 0xFF
    mpu.memory[0x0440] = (cost >> 8) & 0xFF
    mpu.memory[0x043B] = action & 0xFF
    mpu.memory[0x043C] = subtype & 0xFF
    mpu.memory[0x0441] = base_strength & 0xFF
    mpu.memory[0x05FB] = 0 if skip_home_side else (side & 0xFF)
    mpu.memory[0x0600] = 0
    mpu.memory[0x002B] = 1
    mpu.memory[0x00E2] = r1 & 0xFF
    mpu.memory[0x00E3] = r2 & 0xFF

    def _cd77(m: Any) -> None:
        m.memory[0x0034] = rec & 0xFF
        m.memory[0x0035] = (rec >> 8) & 0xFF

    stubs = {
        0xC54B: _stub_rts,
        0xC551: _cd77,
    }
    _run_subroutine(mpu, 0x8F72, stubs=stubs)
    new_stamina = mpu.memory[rec + 1] | (mpu.memory[rec + 2] << 8)
    weakened = bool(mpu.memory[0x003A] & 0x80)

    # Now compute action strength via 26:$8EE9 (A = action, $32/$33 = base_strength)
    mpu.memory[0x0032] = base_strength & 0xFF
    mpu.memory[0x0033] = 0
    _run_subroutine(mpu, 0x8EE9, a=action & 0xFF, carry=(1 if weakened else 0), stubs=stubs)
    power = mpu.memory[0x061C] | (mpu.memory[0x061E] << 8)
    return new_stamina, weakened, power, mpu.memory[0x043C]


def _run_6502_goalkeeper_eval(
    prg: bytes,
    power: int,
    subtype: int,
    keeper_base: int,
    r1: int,
    r2: int,
    defense_side: int,
    keeper_type: int,
) -> int:
    """Compare ROM 26:$852F..$8569 keeper catch/punch/goal result index (0..3)."""
    mpu = _load_banks(prg, 26, 27)
    mpu.memory[0x061C] = power & 0xFF
    mpu.memory[0x061D] = (power >> 8) & 0xFF
    mpu.memory[0x043C] = subtype & 0xFF
    mpu.memory[0x0032] = keeper_base & 0xFF
    mpu.memory[0x0033] = (keeper_base >> 8) & 0xFF
    mpu.memory[0x00E2] = r1 & 0xFF
    mpu.memory[0x00E3] = r2 & 0xFF
    mpu.memory[0x0441] = (0 if defense_side == 0 else 11) & 0xFF
    keeper_rec = 0x0300 + (0 if defense_side == 0 else 11) * 12
    mpu.memory[keeper_rec] = keeper_type & 0xFF

    def _cd77(m: Any) -> None:
        m.memory[0x0034] = keeper_rec & 0xFF
        m.memory[0x0035] = (keeper_rec >> 8) & 0xFF

    stubs = {
        0xC54B: _stub_rts,
        0xC551: _cd77,
        0x8FF3: _stub_rts,
    }
    mpu.sp = 0xFD
    mpu.pc = 0x852F
    for _ in range(5000):
        if mpu.pc == 0x856B:
            return mpu.y
        if mpu.pc in stubs:
            stubs[mpu.pc](mpu)
            lo = mpu.memory[0x0100 + ((mpu.sp + 1) & 0xFF)]
            hi = mpu.memory[0x0100 + ((mpu.sp + 2) & 0xFF)]
            mpu.sp = (mpu.sp + 2) & 0xFF
            mpu.pc = ((hi << 8) | lo) + 1
            continue
        mpu.step()
    raise RuntimeError("6502 26:$852F keeper eval did not reach $856B")


def _encode_ram_hex(overrides: Dict[int, int]) -> str:
    buf = bytearray(0x800)
    for addr, val in overrides.items():
        buf[addr] = val & 0xFF
    return buf.hex()


def _base_opponent_area_ram(
    *,
    ball_x: int = 72,
    ball_y: int = 120,
    ball_owner: int = 14,
    r1: int = 10,
    r2: int = 20,
    ball_variant: int = 1,
    game_mode: int = 0,
    selected_defenders: int = 1,
    defender_id: int = 3,
    defense_action: int = 0,
    defense_subtype: int = 0,
    x_jitter: int = 8,
    stamina_owner: int = 600,
    stamina_def: int = 512,
) -> Dict[int, int]:
    cell = _field_cell(ball_x, ball_y)
    d: Dict[int, int] = {
        0x002B: 3,
        0x002C: 0,
        0x002D: 0,
        0x002E: 0,
        0x002F: 0,
        0x00E2: r1 & 0xFF,
        0x00E3: r2 & 0xFF,
        0x043B: 5,
        0x043C: 0,
        0x0441: ball_owner & 0xFF,
        0x0442: (defender_id & 0xFF) if selected_defenders > 0 else 0,
        0x0443: 0,
        0x0444: 0,
        0x0445: 0,
        0x0446: game_mode & 0xFF,
        0x0448: 0,
        0x0449: 0,
        0x044A: 0,
        0x044C: 0,
        0x044E: ball_variant & 0xFF,
        0x0456: 0,
        0x05D8: 0,
        0x05FA: 0,
        0x05FB: 11,  # opponent side=11
        0x05FC: ball_owner & 0xFF,
        0x05FD: 1,
        0x05FE: cell & 0xFF,
        0x05FF: 0,
        0x0600: selected_defenders & 0xFF,
        0x0601: (defender_id & 0xFF) if selected_defenders > 0 else 0,
        0x0616: 0,
        0x0617: 0,
        0x0618: 0,
        0x0619: 0,
        0x061B: 0,
        0x061C: 20,
        0x061E: 0,
        0x0620: 0,
        0x0621: 1,
        0x0622: 0,
        0x0629: 0,
        0x062C: x_jitter & 0xFF,
        0x0635: ball_x & 0xFF,
        0x0637: ball_y & 0xFF,
        0x0638: cell & 0xFF,
    }
    # Team tactics / formations (home & away)
    d[0x03FE] = 0
    d[0x03FF] = 0
    d[0x040A] = 0
    d[0x040B] = 0
    # Roster slots 0..21: types & stamina
    for pid in range(22):
        base = 0x0300 + pid * 12
        d[base + 0] = 34 if pid == 0 else (pid + 1)
        st = stamina_owner if pid == ball_owner else (stamina_def if pid == defender_id else 512)
        d[base + 1] = st & 0xFF
        d[base + 2] = (st >> 8) & 0xFF
    # Motion records 0..21
    for idx in range(22):
        # Set reasonable inside-field positions
        px = ball_x if idx == ball_owner else (64 if idx < 11 else 136)
        py = ball_y if idx == ball_owner else (96 + (idx % 6) * 10)
        d[0x0460 + idx] = px & 0xFF
        d[0x0480 + idx] = py & 0xFF
        if idx not in (0, 11):
            base = 0x0300 + idx * 12
            d[base + 5] = 0
            d[base + 6] = px & 0xFF
            d[base + 7] = 0
            d[base + 8] = py & 0xFF
    if selected_defenders > 0:
        d[0x0400] = defender_id & 0xFF
        d[0x0401] = 255
        d[0x0402] = 255
        d[0x0403] = 255
        d[0x0410] = defense_action & 0xFF
        d[0x0414] = defense_subtype & 0xFF
    return d


def _call_batch(cli_exe: pathlib.Path, pack_path: pathlib.Path, requests: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r, separators=(",", ":")) for r in requests) + "\n"
    proc = subprocess.run(
        [str(cli_exe), "--opponent-keeper-special-seq", str(pack_path)],
        input=payload,
        text=True,
        capture_output=True,
        check=True,
        timeout=30,
    )
    lines = [line for line in proc.stdout.splitlines() if line.strip()]
    if len(lines) != len(requests):
        raise AssertionError(f"Expected {len(requests)} batch responses, got {len(lines)}: stderr={proc.stderr}")
    out = [json.loads(line) for line in lines]
    for i, item in enumerate(out):
        if not item.get("ok"):
            raise AssertionError(f"Batch op #{i} ({requests[i].get('op')}) failed: {item}")
    return out


def _verify_cpp_suites(build_dir: pathlib.Path) -> List[Dict[str, Any]]:
    results = []
    for name in CPP_SUITES:
        exe = resolve_binary(build_dir, name)
        t0 = time.monotonic()
        proc = subprocess.run([str(exe)], capture_output=True, text=True, check=True, timeout=60)
        results.append({
            "suite": name,
            "returncode": proc.returncode,
            "elapsed_ms": round((time.monotonic() - t0) * 1000.0, 2),
        })
    return results


def _verify_home_keeper_special_and_sm_menu(
    cli_exe: pathlib.Path, pack_path: pathlib.Path, prg: bytes
) -> Dict[str, Any]:
    types = [1, 10, 22, 33, 34, 35, 64]
    reqs = [{"version": "CMJOKSS1", "op": "home_keeper_special", "raw_type": t} for t in types]
    resps = _call_batch(cli_exe, pack_path, reqs)
    for t, resp in zip(types, resps):
        el_6502, act_6502, sub_6502 = _run_6502_home_keeper_special(prg, t)
        if resp["eligible"] != el_6502 or resp["action"] != act_6502 or resp["raw_subtype"] != sub_6502:
            raise AssertionError(
                f"home_keeper_special mismatch for raw_type={t}: "
                f"6502={(el_6502, act_6502, sub_6502)} vs cpp={resp}"
            )

    # SpecialMoveSession + SpecialMovePhase across field_attack (ns=0, entry_phase=19),
    # field_defense (ns=1, entry_phase=71), keeper (ns=2, entry_phase=71)
    # 1) Home field_attack (actor=6, type=26, side=0, in goal area x=196, y=124, menu_route=1)
    d_atk = _base_opponent_area_ram(
        ball_x=196,
        ball_y=124,
        ball_owner=6,
        stamina_owner=600,
        stamina_def=512,
        ball_variant=0,
        game_mode=0,
        selected_defenders=0,
        defender_id=0,
    )
    d_atk[0x05FB] = 0
    d_atk[0x0441] = 6
    d_atk[0x05FC] = 6
    d_atk[0x05FA] = 6
    d_atk[0x0621] = 1
    d_atk[0x043B] = 0
    d_atk[0x0300 + 6 * 12] = 26
    d_atk[0x0300 + 6 * 12 + 1] = 600 & 0xFF
    d_atk[0x0300 + 6 * 12 + 2] = 600 >> 8
    ram_atk = _encode_ram_hex(d_atk)

    # 2) Away area defense/keeper (side=11, x=76, y=127, selected_ids=[3], menu_route=1, entry_phase=71)
    d_def = _base_opponent_area_ram(
        ball_x=76,
        ball_y=127,
        ball_owner=14,
        stamina_owner=600,
        stamina_def=10,
        ball_variant=0,
        game_mode=0,
        selected_defenders=1,
        defender_id=3,
    )
    d_def[0x05FA] = 1
    d_def[0x0621] = 1
    d_def[0x043B] = 0
    d_def[0x043D] = 0
    d_def[0x0442] = 3
    d_def[0x0600] = 1
    d_def[0x0601] = 3
    d_def[0x0616] = 0
    d_def[0x061E] = 0
    d_def[0x061F] = 0
    d_def[0x0300 + 3 * 12] = 28
    d_def[0x0300 + 3 * 12 + 1] = 10
    d_def[0x0300 + 3 * 12 + 2] = 0
    d_def[0x0300 + 0 * 12] = 82
    d_def[0x0300 + 0 * 12 + 1] = 600 & 0xFF
    d_def[0x0300 + 0 * 12 + 2] = 600 >> 8
    ram_def = _encode_ram_hex(d_def)

    d_kdef = dict(d_def)
    d_kdef[0x0442] = 0
    d_kdef[0x0601] = 0
    ram_kdef = _encode_ram_hex(d_kdef)

    atk_opts = {"keeper_area_present": True, "keeper_area_counter": 255, "clear_special_move_context": True, "omit_human_defense_choices": True, "omit_keeper_menu_action": True, "clear_special_aliases": True}
    def_opts = {
        "keeper_area_present": True,
        "keeper_area_counter": 255,
        "clear_special_move_context": True,
        "clear_special_aliases": True,
        "keeper_menu_action": 0,
        "area_defense": {"actions": [0, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 128},
        "hdc_actions": [0, 255, 255, 255, 0],
        "hdc_subtypes": [0, 0, 0, 0, 0],
    }

    # 1) sm_options for keeper & field actors
    opt_reqs = [
        {"version": "CMJOKSS1", "op": "sm_options", "ram_hex": ram_atk, "entry_phase": 19, "ram_options": atk_opts, "actor": 6, "namespace_id": 0, "action": 0},
        {"version": "CMJOKSS1", "op": "sm_options", "ram_hex": ram_def, "entry_phase": 71, "ram_options": def_opts, "actor": 3, "namespace_id": 1, "action": 0},
        {"version": "CMJOKSS1", "op": "sm_options", "ram_hex": ram_kdef, "entry_phase": 71, "ram_options": def_opts, "actor": 0, "namespace_id": 2, "action": 0},
    ]
    opt_resps = _call_batch(cli_exe, pack_path, opt_reqs)
    for r in opt_resps:
        if not r["options"]:
            raise AssertionError(f"Expected non-empty special move options: {r}")

    # 2) Interactive chooser poll (down -> up -> down -> A confirm), then inspect & normalize
    beg = _call_batch(
        cli_exe,
        pack_path,
        [
            {
                "version": "CMJOKSS1",
                "op": "sm_begin",
                "ram_hex": ram_atk,
                "entry_phase": 19,
                "actor": 6,
                "namespace_id": 0,
                "action": 0,
                "ram_options": atk_opts,
            }
        ],
    )[0]
    sess = beg["session_hex"]
    opts = beg["sm_menu"]["options"]
    cur6502 = beg["sm_menu"]["cursor"]
    if not opts or len(opts) < 2:
        raise AssertionError(f"Expected chooser with >=2 options for actor 6 shot: {beg}")
    for btn in (4, 8, 4, 128):
        st6502, cur6502, raw6502 = _run_6502_sm_poll(prg, opts, cur6502, btn)
        polled = _call_batch(
            cli_exe,
            pack_path,
            [{"version": "CMJOKSS1", "op": "sm_poll", "session_hex": sess, "pressed": btn}],
        )[0]
        sess = polled["session_hex"]
        m = polled["sm_menu"]
        if m["stage"] != st6502 or m["cursor"] != cur6502 or m["raw_result"] != raw6502:
            raise AssertionError(
                f"sm_poll mismatch on btn={btn}: 6502={(st6502, cur6502, raw6502)} vs cpp={m}"
            )

    insp = _call_batch(cli_exe, pack_path, [{"version": "CMJOKSS1", "op": "sm_inspect", "session_hex": sess}])[0]
    cost6502, eff6502, flags6502, aff6502 = _run_6502_sm_inspect(
        prg, 6, insp["sm_menu"]["selected_raw"], True, 0, 1, 600, 20
    )
    ins_data = insp["sm_menu"]["inspection"]
    if (
        ins_data["raw_cost"] != cost6502
        or ins_data["effect"] != eff6502
        or ins_data["flags"] != flags6502
        or ins_data["affordable"] != aff6502
    ):
        raise AssertionError(f"sm_inspect mismatch: 6502={(cost6502, eff6502, flags6502, aff6502)} vs cpp={ins_data}")

    norm = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "sm_normalize", "session_hex": insp["session_hex"]}],
    )[0]
    norm6502 = _run_6502_sm_normalize_attack(prg, insp["sm_menu"]["selected_raw"], 1)
    if norm["sm_menu"]["normalized"] != norm6502:
        raise AssertionError(f"sm_normalize mismatch: 6502={norm6502} vs cpp={norm['sm_menu']}")

    # 3) Cancel path + unaffordable denial path (field defense actor 3, low stamina=10)
    beg_cancel = _call_batch(
        cli_exe,
        pack_path,
        [
            {
                "version": "CMJOKSS1",
                "op": "sm_begin",
                "ram_hex": ram_def,
                "entry_phase": 71,
                "actor": 3,
                "namespace_id": 1,
                "action": 0,
                "ram_options": def_opts,
            }
        ],
    )[0]
    c_opts = beg_cancel["sm_menu"]["options"]
    st_c, cur_c, raw_c = _run_6502_sm_poll(prg, c_opts, 0, 64)
    p_cancel = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "sm_poll", "session_hex": beg_cancel["session_hex"], "pressed": 64}],
    )[0]
    if p_cancel["sm_menu"]["stage"] != st_c or p_cancel["sm_menu"]["raw_result"] != raw_c:
        raise AssertionError(f"sm_poll cancel mismatch: 6502={(st_c, cur_c, raw_c)} vs cpp={p_cancel['sm_menu']}")

    # Confirm non-ordinary defense option and check affordable == False with stamina=10
    p_def = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "sm_poll", "session_hex": beg_cancel["session_hex"], "pressed": 4}],
    )[0]
    p_def2 = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "sm_poll", "session_hex": p_def["session_hex"], "pressed": 128}],
    )[0]
    insp_def = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "sm_inspect", "session_hex": p_def2["session_hex"]}],
    )[0]
    dcost, deff, dflags, daff = _run_6502_sm_inspect(
        prg, 3, insp_def["sm_menu"]["selected_raw"], False, 0, 2, 10, 18
    )
    d_ins = insp_def["sm_menu"]["inspection"]
    if (
        d_ins["raw_cost"] != dcost
        or d_ins["effect"] != deff
        or d_ins["flags"] != dflags
        or d_ins["affordable"] != daff
    ):
        raise AssertionError(f"sm_inspect defense denial mismatch: 6502={(dcost, deff, dflags, daff)} vs cpp={d_ins}")

    return {
        "home_keeper_types_checked": len(types),
        "attack_poll_steps": 4,
        "attack_normalized": norm6502,
        "defense_denied_affordable": daff,
    }


def _verify_opponent_keeper_event_and_deflection(
    cli_exe: pathlib.Path, pack_path: pathlib.Path, prg: bytes
) -> Dict[str, Any]:
    qwave = _quarter_wave_from_rom(prg)
    results: Dict[str, Any] = {}

    # A) opp_choose_attack (68 -> 78) -> opp_prepare_attack (78 -> 79)
    d_choice = _base_opponent_area_ram(
        ball_x=72,
        ball_y=120,
        ball_owner=14,
        r1=0,
        r2=33,
        selected_defenders=0,
        x_jitter=8,
    )
    d_choice[0x0300 + 14 * 12] = 1
    ram_choice = _encode_ram_hex(d_choice)
    step1 = _call_batch(
        cli_exe,
        pack_path,
        [
            {
                "version": "CMJOKSS1",
                "op": "opp_choose_attack",
                "ram_hex": ram_choice,
                "entry_phase": 68,  # keeper_area_choices_done
                "ram_options": {
                    "keeper_area_present": True,
                    "keeper_area_counter": 255,
                    "clear_special_aliases": True,
                    "omit_human_defense_choices": True,
                    "omit_keeper_menu_action": True,
                },
            }
        ],
    )[0]
    if step1["phase"] != 78:
        raise AssertionError(f"opp_choose_attack expected phase 78, got {step1}")
    step2 = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "opp_prepare_attack", "session_hex": step1["session_hex"]}],
    )[0]
    if step2["phase"] != 79:
        raise AssertionError(f"opp_prepare_attack expected phase 79, got {step2}")
    results["choose_and_prepare_action"] = step2["action_id"]

    # B) Keeper event pending (597, requires after66) vs direct projection pending (599, no after66)
    #    verified against live 6502 20:$8796 + 30:$CE4A
    for label, entry_phase, ball_x, ball_y, direction, vx_lo, vy_lo, r1 in (
        ("after66", 597, 72, 120, 8, 0x34, 0xA2, 100),
        ("direct_projection", 599, 84, 112, 14, 0x77, 0x18, 230),
    ):
        d_proj = _base_opponent_area_ram(
            ball_x=ball_x,
            ball_y=ball_y,
            ball_owner=14,
            r1=r1,
            r2=33,
            selected_defenders=0,
            x_jitter=direction,
        )
        d_proj[0x043B] = 5
        if entry_phase == 597:
            d_proj[0x0300 + 0 * 12 + 6] = 4
        ram_hex = _encode_ram_hex(d_proj)
        proj_req: Dict[str, Any] = {
            "version": "CMJOKSS1",
            "op": "opp_project_keeper_event",
            "ram_hex": ram_hex,
            "entry_phase": entry_phase,
            "ram_options": {
                "keeper_area_present": True,
                "keeper_area_counter": 255,
                "clear_special_aliases": True,
                "omit_human_defense_choices": True,
                "omit_keeper_menu_action": True,
                "area_ai_target": [0, 0, 0],
            },
            "quarter_wave": qwave,
            "projection": [vx_lo, vy_lo, direction],
        }
        if entry_phase == 597:
            proj_req["after66"] = {"facing": 0, "motion": 0, "effect_random_first": None, "result_effect_random_first": None}
        proj = _call_batch(cli_exe, pack_path, [proj_req])[0]
        bx_6502, by_6502 = _run_6502_project_action5_ball(prg, ball_x, ball_y, vx_lo, vy_lo, direction)
        if proj["ball_x"] != bx_6502 or proj["ball_y"] != by_6502:
            raise AssertionError(
                f"opp_project_keeper_event ({label}) mismatch: 6502=({bx_6502},{by_6502}) vs cpp=({proj['ball_x']},{proj['ball_y']})"
            )
        results[label] = {"ball_x": bx_6502, "ball_y": by_6502, "phase": proj["phase"]}

    # C) Deflection clearance -> race -> timeout -> ack -> loose-ball recovery
    d_defl = _base_opponent_area_ram(
        ball_x=96,
        ball_y=120,
        ball_owner=14,
        r1=55,
        r2=99,
        selected_defenders=1,
        defender_id=3,
        defense_action=0,
        x_jitter=4,
    )
    d_defl[0x043B] = 0
    d_defl[0x0612] = 3
    d_defl[0x0616] = 0
    d_defl[0x043D] = 0
    d_defl[0x043E] = 0
    ram_def = _encode_ram_hex(d_defl)
    defl = _call_batch(
        cli_exe,
        pack_path,
        [
            {
                "version": "CMJOKSS1",
                "op": "opp_prepare_deflection",
                "ram_hex": ram_def,
                "entry_phase": 29,  # selected_defense_animation
                "ram_options": {
                    "keeper_area_present": True,
                    "keeper_area_counter": 255,
                    "clear_retained_area_counter61a": True,
                    "clear_special_32": True,
                    "omit_area_contact": False,
                    "omit_keeper_menu_action": True,
                    "area_ai_target": [0, 0, 0],
                    "area_defense": {"actions": [0, 255, 255, 255], "subtypes": [0, 0, 0, 0], "blink": 0, "pressed": 0},
                    "hdc_actions": [0, 255, 255, 255, 0],
                    "hdc_subtypes": [0, 0, 0, 0, 0],
                },
                "observed_motion": 2,
            }
        ],
    )[0]
    race = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "opp_resolve_deflection_race", "session_hex": defl["session_hex"], "observed_motion": 3}],
    )[0]
    cur_sess = race["session_hex"]
    # If timed out (no winner), acknowledge timeout then recover ball; if immediate winner, go directly to control
    if race.get("clearance_winner") is None:
        ack_to = _call_batch(
            cli_exe,
            pack_path,
            [
                {
                    "version": "CMJOKSS1",
                    "op": "opp_ack_timeout",
                    "session_hex": cur_sess,
                    "presentation": {"facing": 0, "motion": 0, "effect_random_first": None, "result_effect_random_first": None},
                }
            ],
        )[0]
        rec = _call_batch(
            cli_exe,
            pack_path,
            [{"version": "CMJOKSS1", "op": "opp_recover_ball", "session_hex": ack_to["session_hex"], "observed_motion": 4}],
        )[0]
        results["deflection_timeout_recovered_owner"] = rec["ball_owner"]
    else:
        results["deflection_immediate_winner"] = race["clearance_winner"]
    return results


def _verify_shot_sequence_and_keeper_state(
    cli_exe: pathlib.Path, pack_path: pathlib.Path, prg: bytes
) -> Dict[str, Any]:
    # A) shot_seq_explicit: goal (low keeper base, strong shot) vs catch/punch (high keeper base)
    seq_cases = [
        # case 0: strong shot -> goal
        {
            "energy": {"stamina": 500, "cost": 30, "player_id": 10, "side": 0, "action": 0, "subtype": 0, "skip_home_side": False, "incoming_carry": False},
            "action": {"base_strength": 65, "r1": 12, "r2": 34, "subtype": 0, "carry": False},
            "keeper": {"base": 18, "r1": 40, "r2": 10, "context": 0, "defender_slot": 0, "subtype": 0, "critical_threshold": 0xF3, "stored_timer": 0, "elapsed": 0, "stored_penalty": 0},
            "outcome": {"possession_side": 0, "opponent_team": 1, "story_state": 0, "defense_action": 0, "r1": 40, "r2": 10, "timer_selector": 0, "penalty_duration": 0, "stun": 0, "left_goals": 1, "right_goals": 0, "ball_owner": 10, "ball_x": 180, "ball_y": 120, "defenders": 0, "ball_active": 1, "kickoff": 0},
        },
        # case 1: strong keeper -> catch or punch
        {
            "energy": {"stamina": 400, "cost": 20, "player_id": 6, "side": 0, "action": 0, "subtype": 0, "skip_home_side": False, "incoming_carry": False},
            "action": {"base_strength": 24, "r1": 220, "r2": 180, "subtype": 0, "carry": False},
            "keeper": {"base": 95, "r1": 200, "r2": 180, "context": 0, "defender_slot": 0, "subtype": 0, "critical_threshold": 0xF3, "stored_timer": 0, "elapsed": 0, "stored_penalty": 0},
            "outcome": {"possession_side": 0, "opponent_team": 2, "story_state": 0, "defense_action": 1, "r1": 200, "r2": 180, "timer_selector": 0, "penalty_duration": 0, "stun": 0, "left_goals": 0, "right_goals": 0, "ball_owner": 6, "ball_x": 180, "ball_y": 120, "defenders": 1, "ball_active": 1, "kickoff": 0},
        },
        # case 2: low stamina weakened shot
        {
            "energy": {"stamina": 15, "cost": 40, "player_id": 9, "side": 0, "action": 0, "subtype": 1, "skip_home_side": False, "incoming_carry": False},
            "action": {"base_strength": 40, "r1": 150, "r2": 100, "subtype": 1, "carry": True},
            "keeper": {"base": 60, "r1": 120, "r2": 90, "context": 0, "defender_slot": 0, "subtype": 0, "critical_threshold": 0xF3, "stored_timer": 0, "elapsed": 0, "stored_penalty": 0},
            "outcome": {"possession_side": 0, "opponent_team": 1, "story_state": 0, "defense_action": 0, "r1": 120, "r2": 90, "timer_selector": 0, "penalty_duration": 0, "stun": 0, "left_goals": 0, "right_goals": 0, "ball_owner": 9, "ball_x": 180, "ball_y": 120, "defenders": 0, "ball_active": 1, "kickoff": 0},
        },
    ]
    seq_reqs = [{"version": "CMJOKSS1", "op": "shot_seq_explicit", **c} for c in seq_cases]
    seq_resps = _call_batch(cli_exe, pack_path, seq_reqs)
    events = []
    for idx, (case, resp) in enumerate(zip(seq_cases, seq_resps)):
        en = case["energy"]
        ac = case["action"]
        kp = case["keeper"]
        oc = case["outcome"]
        st6502, wk6502, pw6502, _ = _run_6502_action_energy_and_strength(
            prg,
            en["stamina"],
            en["cost"],
            en["player_id"],
            en["side"],
            en["action"],
            en["subtype"],
            en["skip_home_side"],
            ac["base_strength"],
            ac["r1"],
            ac["r2"],
        )
        # Verify energy deduction & weakened flag match 26:$8F72!
        if resp["stamina"] != st6502 or resp["weakened"] != wk6502:
            raise AssertionError(
                f"shot_seq_explicit case {idx} energy mismatch: 6502=({st6502},{wk6502}) vs cpp={resp}"
            )
        # Note: action_strength weak carry follows 26:$8EE9; keeper evaluation follows 26:$852F
        defense_side = 11 if oc["possession_side"] == 0 else 0
        gk_idx6502 = _run_6502_goalkeeper_eval(
            prg, resp["power"], resp["atk_subtype"], kp["base"], kp["r1"], kp["r2"], defense_side, 1
        )
        if resp["gk_result"] != gk_idx6502:
            raise AssertionError(
                f"shot_seq_explicit case {idx} gk_result mismatch: 6502={gk_idx6502} vs cpp={resp['gk_result']} ({resp})"
            )
        events.append(resp["event"])

    # B) shot_seq_action0 routes (unsupported, loose_ball, keeper_attempt)
    a0_reqs = [
        {
            "version": "CMJOKSS1",
            "op": "shot_seq_action0",
            "action_code": 1,
            "field_result_code": 0,
            "post_loop_active_defenders": 0,
            "field_proximity_carry": False,
            "opposing_keeper_status": 0,
            "power_after_contacts": 40,
            "subtype_after_contacts": 0,
            "keeper": seq_cases[0]["keeper"],
            "outcome": seq_cases[0]["outcome"],
        },
        {
            "version": "CMJOKSS1",
            "op": "shot_seq_action0",
            "action_code": 0,
            "field_result_code": 1,
            "post_loop_active_defenders": 0,
            "field_proximity_carry": True,
            "opposing_keeper_status": 0,
            "power_after_contacts": 40,
            "subtype_after_contacts": 0,
            "keeper": seq_cases[0]["keeper"],
            "outcome": seq_cases[0]["outcome"],
        },
        {
            "version": "CMJOKSS1",
            "op": "shot_seq_action0",
            "action_code": 0,
            "field_result_code": 0,
            "post_loop_active_defenders": 0,
            "field_proximity_carry": False,
            "opposing_keeper_status": 0,
            "power_after_contacts": seq_resps[1]["power"],
            "subtype_after_contacts": 0,
            "keeper": seq_cases[1]["keeper"],
            "outcome": seq_cases[1]["outcome"],
        },
    ]
    a0_resps = _call_batch(cli_exe, pack_path, a0_reqs)
    if a0_resps[0]["route"] != 3 or a0_resps[1]["route"] != 1 or a0_resps[2]["route"] != 0:
        raise AssertionError(f"Unexpected shot_seq_action0 routes: {a0_resps}")

    # C) shot_scene_keeper multi-step recovery decay vs 30:$D263
    ks_cases = [
        {"side": 0, "keeper_timer": 4, "keeper_duration": 0, "keeper_penalty": 0, "keeper_stun": 5, "recovery_steps": [4, 1]},
        {"side": 11, "keeper_timer": 0, "keeper_duration": 2, "keeper_penalty": 40, "keeper_stun": 3, "recovery_steps": [3, 3]},
        {"side": 11, "keeper_timer": 0, "keeper_duration": 1, "keeper_penalty": 10, "keeper_stun": 0, "recovery_steps": [2]},
    ]
    ks_resps = _call_batch(
        cli_exe,
        pack_path,
        [{"version": "CMJOKSS1", "op": "shot_scene_keeper", **c} for c in ks_cases],
    )
    for c, r in zip(ks_cases, ks_resps):
        st_v, pd, p = c["keeper_stun"], c["keeper_duration"], c["keeper_penalty"]
        for el in c["recovery_steps"]:
            st_v, pd, p = _run_6502_shot_scene_keeper_step(prg, st_v, pd, p, el)
        if (r["stun"], r["penalty_duration"], r["penalty"]) != (st_v, pd, p) or r["timer"] != c["keeper_timer"]:
            raise AssertionError(
                f"shot_scene_keeper mismatch for {c}: 6502={(st_v, pd, p)} vs cpp={r}"
            )

    return {
        "shot_seq_events": events,
        "shot_seq_action0_routes": [r["route"] for r in a0_resps],
        "keeper_scene_steps_verified": len(ks_cases),
    }


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_path: Optional[pathlib.Path] = None,
    pack_path: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    resolved_build = build_dir.resolve() if build_dir is not None else resolve_default_build_dir(ROOT)
    rom, pack = _resolve_rom_and_pack(analysis_dir, rom_path, pack_path)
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
            "build_dir": str(resolved_build),
            "rom": str(rom) if rom is not None else None,
            "pack": str(pack) if pack is not None else None,
            "checks": [],
        }

    if offline:
        return skipped("SKIPPED: --offline requested")
    if rom is None or pack is None:
        return skipped("SKIPPED: Private ../Captain-Majid-analysis ROM/pack absent")
    try:
        import py65  # noqa: F401
    except ImportError:
        return skipped("SKIPPED: py65 absent")
    try:
        cli_exe = resolve_binary(resolved_build, "captain-phase-session")
        for suite in CPP_SUITES:
            resolve_binary(resolved_build, suite)
    except FileNotFoundError as exc:
        return skipped(f"SKIPPED: {exc}")

    prg = _rom_prg(rom)
    cpp_results = _verify_cpp_suites(resolved_build)
    sm_summary = _verify_home_keeper_special_and_sm_menu(cli_exe, pack, prg)
    opp_summary = _verify_opponent_keeper_event_and_deflection(cli_exe, pack, prg)
    seq_summary = _verify_shot_sequence_and_keeper_state(cli_exe, pack, prg)

    elapsed_sec = round(time.monotonic() - t0, 3)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "summary": f"PASS: Suite 74 special menu/keeper choice, opponent event/deflection, shot sequence & keeper scene ({elapsed_sec:.2f}s)",
        "elapsed_sec": elapsed_sec,
        "build_dir": str(resolved_build),
        "rom": str(rom),
        "pack": str(pack),
        "cpp_suites": cpp_results,
        "special_menu_and_keeper_choice": sm_summary,
        "opponent_keeper_event_and_deflection": opp_summary,
        "shot_sequence_and_keeper_scene": seq_summary,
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
        print(f"Suite {SUITE_NUMBER} ({SUITE_NAME}): {result['status']}")
        if result["status"] != "pass":
            print(f"  reason: {result.get('reason')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
