#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 69):
Observed NMI control clock (`30:$D193` + `30:$C9C5` + `31:$E3CA` + `31:$E27D/$E2BC`),
observed NMI control poll (`31:$E145->$E14A->$E1E7`), observed NMI 22-slot field round
(`31:$E407->$E412->$E4D7`), and observed pass-movement NMI interleaving (`30:$C606` / `31:$E074`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Observed NMI control clock (`--advance-observed-nmi-clock`, `CMJCLOCKNMI1`) vs live
        6502 execution of `30:$D193`, `30:$C9C5` RNG (incl. index wrap `254->255->0`),
        `31:$E3CA` travel accumulation, `31:$E27D` goal-area check & `31:$E2BC` passive
        stamina regen (`+1` Misugi type 32 vs `+2` others, capped by initial stamina curve)
        plus dribble drain (`-5`/`-3`) and negative atomic rejections.
  [2/4] Observed NMI control poll (`--advance-observed-nmi-poll`, `CMJPOLLNMI1`) vs live
        6502 execution of `30:$C9C5`, `31:$E3CA->$E3DE->$E406`, and `31:$E145->$E14A`
        across `decision_timer` decrement, `decision_timer == 0` carrier step (`31:$E854`
        + `31:$E6EC` + `decision_timer` reload 10) for both `side=0` & `side=11`, and
        `pressed=128` human action menu entry (`31:$E1E4` -> `human_action_menu`), plus
        unobserved-travel & wrong-phase rejections.
  [3/4] Observed NMI 22-slot field round (`--advance-observed-nmi-world-file`, `CMJWORLDNMI1`)
        vs live 6502 `31:$E407` across normal round (`field_cycle < 5`), defender scan
        (`field_cycle == 5` -> `31:$E4D7`), and ball-region change (`31:$E709` + `27:$A103`),
        plus observed pass-movement (`--advance-observed-pass-movement`, `CMJNMISEQ1`)
        vs live 6502 `31:$E074` (`30:$C606`) with interleaved NMI random & travel events.
  [4/4] 4 C++ unit suites: `observed-world-round-tests`, `control-travel-tests`,
        `reference-random-cpu-tests`, `classic-control-history-tests`.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))


SUITE_NUMBER = 69
SUITE_NAME = "observed_nmi_clock_poll_world_and_pass_movement"
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
CPP_SUITES = (
    "observed-world-round-tests",
    "control-travel-tests",
    "reference-random-cpu-tests",
    "classic-control-history-tests",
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
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build" / "worktree-msvc",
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


def run_checked(
    cmd: Sequence[Any],
    *,
    cwd: Optional[pathlib.Path] = None,
    timeout: int = 60,
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        [str(c) for c in cmd],
        cwd=str(cwd) if cwd else None,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(str(c) for c in cmd)}\n"
            f"STDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}"
        )
    return proc


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _to_v130(session_bytes: bytes, *, area_seq_res: int = 255) -> bytes:
    out = bytearray(session_bytes)
    if len(out) == 413 and out[10] == 129:
        out[10] = 130
        out.append(area_seq_res & 0xFF)
    return bytes(out)


def _checkpoint_v130(
    checkpoint_v129_fn,
    ram: bytes,
    phase: int,
    *,
    area_seq_res: int = 255,
    clear_kickoff_formation: bool = False,
) -> bytes:
    out = bytearray(_to_v130(checkpoint_v129_fn(ram, phase), area_seq_res=area_seq_res))
    if clear_kickoff_formation:
        out[365:368] = bytes(3)
    return bytes(out)


def _compare_sessions(actual: bytes, expected: bytes, context: str) -> None:
    if len(actual) != len(expected):
        raise RuntimeError(f"{context}: session length mismatch {len(actual)} != {len(expected)}")
    diffs = [(i, actual[i], expected[i]) for i in range(len(actual)) if actual[i] != expected[i]]
    if diffs:
        preview = ", ".join(f"off={i}:{a}->{e}" for i, a, e in diffs[:10])
        raise RuntimeError(f"{context}: CMJSESSION mismatch at {len(diffs)} byte(s): {preview}")


def _load_rom_and_deps(rom_path: pathlib.Path, pack_path: pathlib.Path, build_dir: pathlib.Path) -> Tuple[bytes, dict]:
    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        raise RuntimeError(f"py65 is required for Suite {SUITE_NUMBER}: {exc}") from exc

    from trace_field_script import ObservedCartridge
    from verify_observed_world_round import checkpoint as world_checkpoint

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
        "world_checkpoint": world_checkpoint,
    }


def _build_base_field_ram(prg: bytes, deps: dict) -> bytearray:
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
    ram[0x28], ram[0x29], ram[0x629] = 0, 0, 4
    ram[0x44F] = 0
    ram[0x5F7:0x5F9] = (160).to_bytes(2, "little")
    ram[0x5F9] = 0
    ram[0x5FB] = 0
    ram[0x5FD] = 3
    ram[0x5FF] = 0
    ram[0x600:0x606] = bytes(6)
    ram[0x613] = 0
    ram[0x614] = 5
    ram[0x615] = 0
    ram[0x617] = 0
    ram[0x618] = 0
    ram[0x61A] = 0
    ram[0x61B] = 0
    ram[0x62A] = 7
    ram[0x62D] = 0
    ram[0x63E] = 0
    ram[0x517] = 64
    ram[0x642:0x644] = bytes(2)
    ram[0x441] = 3
    ram[0x442] = 12
    ram[0x43B] = 0
    ram[0x43C] = 0
    ram[0x43D] = 0
    ram[0x443] = 0
    ram[0x444] = 0
    ram[0x446] = 0
    ram[0x449] = 0
    ram[0x44A] = 0
    ram[0x44B] = 0
    ram[0x44C] = 0
    ram[0x44E] = 0
    ram[0x621] = 0
    ram[0x61E] = 0
    ram[0x61F] = 0
    ram[0x628] = 0
    ram[0x61C:0x61E] = bytes(2)
    ram[0x62C] = 0
    ram[0x8E] = 0
    ram[0x532] = 0
    ram[0x308] = 124
    ram[0x38C] = 124

    for idx in range(22):
        rec = 0x300 + 12 * idx
        if idx in (0, 11):
            ram[rec] = 1
            ram[rec + 1:rec + 3] = (300).to_bytes(2, "little")
            ram[rec + 3] = 5
            ram[rec + 5:rec + 8] = bytes(3)
            ram[rec + 10] = 0
            continue
        if ram[rec] == 0:
            ram[rec] = 2
        ram[rec + 1:rec + 3] = (380).to_bytes(2, "little")
        ram[rec + 3] = 5
        # Place home and away far apart by default so defender scan doesn't fire unexpectedly
        px = 124 if idx < 11 else 60
        py = 124 if idx < 11 else 88
        ram[rec + 5:rec + 7] = (px << 8).to_bytes(2, "little")
        ram[rec + 7:rec + 9] = (py << 8).to_bytes(2, "little")
        ram[rec + 9] = 0
        ram[rec + 10] = 0

    ram[0x634], ram[0x635] = 0x11, 124
    ram[0x636], ram[0x637] = 0x22, 124
    ram[0x5FE] = _field_cell(124, 124)
    ram[0x305 + 12 * 3], ram[0x306 + 12 * 3] = 0x11, 124
    ram[0x307 + 12 * 3], ram[0x308 + 12 * 3] = 0x22, 124
    return ram


def _run_6502_nmi_rng(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    sound_byte: int,
    tail_byte: int,
    carry_in: int,
) -> Tuple[bytes, int]:
    """Execute real 6502 30:$C9C5..$C9E8 NMI random update reading live $0300+idx."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    idx = mem[0xE1]
    actual_player_byte = mem[0x300 + idx]
    mem[0x700 + idx] = sound_byte
    mem[(0x780 + idx) & 0x7FF] = tail_byte
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xC9C5, 0xFD, (cpu.UNUSED | (cpu.CARRY if carry_in else 0))
    for _ in range(200):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048]), actual_player_byte
        cpu.step()
    raise RuntimeError("30:$C9C5 did not return to $0200")


def _run_6502_nmi_travel(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    held: int,
) -> Tuple[bytes, bool, int]:
    """Execute real 6502 31:$E3CA..$E406 NMI travel accumulator update."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1C] = held
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE3CA, 0xFD, cpu.UNUSED
    travel_speed = 0
    travel_observed = False
    for _ in range(1_000):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048]), travel_observed, travel_speed
        if mem.bank_at(cpu.pc) == 31 and cpu.pc == 0xE3DE:
            travel_observed = True
            travel_speed = mem[0x32] | (mem[0x33] << 8)
        cpu.step()
    raise RuntimeError("31:$E3CA did not return to $0200")


def _nmi_event_params(step_index: int) -> Tuple[int, int, int, int]:
    player_byte = (0x37 + step_index * 29) & 0xFF
    sound_byte = (0x91 + step_index * 53) & 0xFF
    tail_byte = (0x5D + step_index * 17) & 0xFF
    carry_in = step_index & 1
    return player_byte, sound_byte, tail_byte, carry_in


def _run_6502_clock_tick(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    nmi_rng_params: Tuple[int, int, int, int],
    nmi_travel_held: int,
) -> Tuple[bytes, str, Tuple[int, int, int, int, int, int]]:
    """Execute real 6502 31:$E1E7 (clock 30:$D193 -> 31:$E27D -> INC $613 -> 31:$E2BC) with live NMI RNG/travel."""
    # First run 6502 NMI random & travel as observed before/during clock boundary
    _, s_b, t_b, c_in = nmi_rng_params
    ram_after_rng, p_b = _run_6502_nmi_rng(prg, deps, ram_in, sound_byte=s_b, tail_byte=t_b, carry_in=c_in)
    ram_after_trv, trv_obs, trv_spd = _run_6502_nmi_travel(prg, deps, ram_after_rng, held=nmi_travel_held)

    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_after_trv, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE1E7, 0xFD, cpu.UNUSED
    for _ in range(10_000):
        bank = mem.bank_at(cpu.pc)
        if bank == 31 and cpu.pc == 0xE407:
            return bytes(mem.ram[:2048]), "field_round_pending", (p_b, s_b, t_b, c_in, int(trv_obs), trv_spd)
        if bank == 26 and cpu.pc == 0x8009:
            return bytes(mem.ram[:2048]), "goal_area_action", (p_b, s_b, t_b, c_in, int(trv_obs), trv_spd)
        if cpu.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0xCAAE:
            mem[0x1B] |= 0x80
            mem[0x515] = 0
        cpu.step()
    raise RuntimeError("31:$E1E7 did not reach $E407 or $8009")


def _verify_nmi_clock_section(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify --advance-observed-nmi-clock vs 30:$D193 + 30:$C9C5 + 31:$E3CA + 31:$E27D/$E2BC."""
    world_ckpt = deps["world_checkpoint"]
    base = _build_base_field_ram(prg, deps)

    cases = [
        # (name, side, owner, owner_type, owner_stamina, cycle, rem, init_idx, r1, r2, facing, travel_held)
        ("home_regen_wrap_idx", 0, 3, 2, 340, 0, 160, 254, 17, 42, 64, 1),
        ("home_misugi_regen", 0, 5, 32, 340, 0, 140, 255, 88, 19, 0, 4),
        ("away_carrier_drain", 11, 14, 10, 350, 0, 120, 10, 55, 200, 64, 0),
        ("home_cap_clamp", 0, 3, 2, 350, 0, 110, 31, 12, 99, 64, 2),
    ]
    verified = 0
    for idx_case, (name, side, owner, otype, ostam, cyc, rem, init_idx, r1, r2, facing, trv_held) in enumerate(cases):
        ram = bytearray(base)
        ram[0x5FB] = side
        ram[0x441] = owner
        ram[0x618] = cyc
        ram[0x5F7:0x5F9] = rem.to_bytes(2, "little")
        ram[0xE1], ram[0xE2], ram[0xE3] = init_idx, r1, r2
        ram[0x517] = facing
        ram[0x300 + 12 * owner] = otype
        ram[0x300 + 12 * owner + 1:0x300 + 12 * owner + 3] = ostam.to_bytes(2, "little")
        # Keep non-owner types non-Misugi so passive stamina regen behaves predictably;
        # for home_misugi_regen, set slot 4 to Misugi type 32 so +1 regen runs on non-owner!
        if name == "home_misugi_regen":
            ram[0x300 + 12 * 4] = 32
            ram[0x300 + 12 * 4 + 1:0x300 + 12 * 4 + 3] = (340).to_bytes(2, "little")
        if name == "home_cap_clamp":
            ram[0x300 + 12 * 6 + 1:0x300 + 12 * 6 + 3] = (995).to_bytes(2, "little")
        ram[0x635], ram[0x637] = 124, 124
        ram[0x5FE] = _field_cell(124, 124)
        ram[0x306 + 12 * owner], ram[0x308 + 12 * owner] = 124, 124

        nmi_params = _nmi_event_params(idx_case + 1)
        rom_final, boundary, (p_b, s_b, t_b, c_in, trv_obs, trv_spd) = _run_6502_clock_tick(
            prg, deps, bytes(ram), nmi_rng_params=nmi_params, nmi_travel_held=trv_held
        )
        expected_phase = 16 if boundary == "goal_area_action" else 13
        expected_bytes = _checkpoint_v130(world_ckpt, rom_final, expected_phase)

        src = tmp / f"clk_{name}_in.cmjsession"
        dst = tmp / f"clk_{name}_out.cmjsession"
        ev = tmp / f"clk_{name}_events.txt"
        src.write_bytes(_checkpoint_v130(world_ckpt, bytes(ram), 10))
        lines = [
            "CMJCLOCKNMI1",
            f"R {p_b} {s_b} {t_b} {c_in}",
        ]
        if trv_obs:
            lines.append(f"T {trv_held} {trv_spd & 0xFF} {trv_spd >> 8}")
        lines.extend(["S", "E"])
        ev.write_text("\n".join(lines) + "\n", encoding="utf-8")

        proc = run_checked(
            [phase_exe, pack_path, src, "--advance-observed-nmi-clock", ev, str(init_idx), "--capture", dst],
            cwd=ROOT,
        )
        _compare_sessions(dst.read_bytes(), expected_bytes, f"nmi-clock {name}")
        m = re.findall(r"final random index (\d+);", proc.stdout)
        if m != [str(rom_final[0xE1])]:
            raise RuntimeError(f"nmi-clock {name}: random index {m} != {rom_final[0xE1]}")
        verified += 1

    # Negative atomic rejections: warning remaining<=30, missing E boundary, out-of-order E before S, bad header
    bad_rem = bytearray(base)
    bad_rem[0x5F7:0x5F9] = (30).to_bytes(2, "little")
    bad_rem_file = tmp / "clk_bad_rem.cmjsession"
    bad_rem_file.write_bytes(_checkpoint_v130(world_ckpt, bytes(bad_rem), 12))
    good_ev = tmp / "clk_good_ev.txt"
    good_ev.write_text("CMJCLOCKNMI1\nS\nE\n", encoding="utf-8")
    no_e_ev = tmp / "clk_no_e.txt"
    no_e_ev.write_text("CMJCLOCKNMI1\nS\n", encoding="utf-8")
    order_ev = tmp / "clk_order.txt"
    order_ev.write_text("CMJCLOCKNMI1\nE\nS\n", encoding="utf-8")
    bad_hdr = tmp / "clk_bad_hdr.txt"
    bad_hdr.write_text("BADHDR\nS\nE\n", encoding="utf-8")

    ok_src = tmp / "clk_home_regen_wrap_idx_in.cmjsession"
    for rej_src, rej_ev in (
        (bad_rem_file, good_ev),
        (ok_src, no_e_ev),
        (ok_src, order_ev),
        (ok_src, bad_hdr),
    ):
        r = subprocess.run(
            [str(phase_exe), str(pack_path), str(rej_src), "--advance-observed-nmi-clock", str(rej_ev), "0"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if r.returncode == 0:
            raise RuntimeError(f"Invalid --advance-observed-nmi-clock accepted: {rej_ev.name}")

    return {"nmi_clock_cases": verified, "negative_rejections": 4}


def _apply_nmi_rng_and_travel(
    prg: bytes,
    deps: dict,
    mem: Any,
    *,
    held: int,
    sound_byte: int,
    tail_byte: int,
    carry_in: int,
) -> Tuple[int, bool, int]:
    """Run 30:$C9C5 and 31:$E3CA into mem.ram without clobbering active stack/fiber ZP."""
    saved_zp = bytes(mem.ram[0x0000:0x0026])
    saved_stk = bytes(mem.ram[0x0100:0x0200])
    rng_ram, p_b = _run_6502_nmi_rng(
        prg, deps, bytes(mem.ram[:2048]),
        sound_byte=sound_byte, tail_byte=tail_byte, carry_in=carry_in,
    )
    trv_ram, has_trv, spd = _run_6502_nmi_travel(prg, deps, rng_ram, held=held)
    mem.ram[:2048] = trv_ram
    mem.ram[0x0000:0x0026] = saved_zp
    mem.ram[0x0100:0x0200] = saved_stk
    return p_b, has_trv, spd


def _run_6502_nmi_poll(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    held: int,
    pressed: int,
    nmi_rng_params: Tuple[int, int, int, int],
) -> Tuple[bytes, int, Tuple[int, int, int, int, int, int]]:
    """Execute real 6502 31:$E145 single NMI poll frame with live 30:$C9C5 + 31:$E3CA."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE145, 0xFD, cpu.UNUSED

    p_b, s_b, t_b, c_in = nmi_rng_params
    nmi_done = False
    trv_obs = 0
    trv_spd = 0
    yield_count = 0

    for _ in range(20_000):
        bank = mem.bank_at(cpu.pc)
        if cpu.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0xCAAE:
            yield_count += 1
            if yield_count > 1:
                raise RuntimeError("Unexpected second yield inside single poll test")
            # Run real 30:$C9C5 NMI RNG and 31:$E3CA NMI travel preserving foreground stack/ZP
            p_b, has_trv, spd = _apply_nmi_rng_and_travel(
                prg, deps, mem, held=held, sound_byte=s_b, tail_byte=t_b, carry_in=c_in,
            )
            trv_obs = 1 if has_trv else 0
            trv_spd = spd
            mem[0x1C], mem[0x1E] = held, pressed
            mem[0x1B] |= 0x80
            mem[0x515] = 0
            nmi_done = True
        elif nmi_done and bank == 31 and cpu.pc == 0xE145:
            return bytes(mem.ram[:2048]), 9, (p_b, s_b, t_b, c_in, trv_obs, trv_spd)
        elif bank == 31 and cpu.pc == 0xE1E7:
            return bytes(mem.ram[:2048]), 10, (p_b, s_b, t_b, c_in, trv_obs, trv_spd)
        elif bank == 31 and cpu.pc in (0xE38A, 0xE1E4):
            # 31:$E38A (after STA $0600/$0615) / 31:$E1E4 -> human_action_menu (phase 11)
            return bytes(mem.ram[:2048]), 11, (p_b, s_b, t_b, c_in, trv_obs, trv_spd)
        elif bank == 31 and cpu.pc == 0xE1AF:
            # 28:$8006 entry -> ai_cell_decision (phase 12)
            return bytes(mem.ram[:2048]), 12, (p_b, s_b, t_b, c_in, trv_obs, trv_spd)
        cpu.step()
    raise RuntimeError(f"31:$E145 exceeded instruction bound at ${cpu.pc:04X}")


def _verify_nmi_poll_section(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify --advance-observed-nmi-poll vs 30:$C9C5 + 31:$E3CA + 31:$E145."""
    world_ckpt = deps["world_checkpoint"]
    base = _build_base_field_ram(prg, deps)

    cases = [
        # (name, side, owner, timer, held, pressed, facing, init_idx)
        ("home_timer_dec_right", 0, 3, 5, 1, 0, 64, 12),
        ("home_timer_zero_step_right", 0, 3, 0, 1, 0, 64, 255),
        ("home_timer_zero_idle", 0, 3, 0, 0, 0, 0, 77),
        ("away_timer_zero_step", 11, 14, 0, 0, 0, 0, 100),
        ("home_open_menu_b", 0, 3, 4, 64, 64, 64, 44),
    ]
    verified = 0
    for idx_case, (name, side, owner, timer, held, pressed, facing, init_idx) in enumerate(cases):
        ram = bytearray(base)
        ram[0x5FB] = side
        ram[0x441] = owner
        ram[0x614] = timer
        ram[0x517] = facing
        ram[0xE1] = init_idx
        ram[0x305 + 12 * owner], ram[0x306 + 12 * owner] = 0x33, 124
        ram[0x307 + 12 * owner], ram[0x308 + 12 * owner] = 0x44, 124
        ram[0x634], ram[0x635] = 0x33, 124
        ram[0x636], ram[0x637] = 0x44, 124
        ram[0x5FE] = _field_cell(124, 124)

        nmi_params = _nmi_event_params(idx_case + 20)
        rom_final, out_phase, (p_b, s_b, t_b, c_in, trv_obs, trv_spd) = _run_6502_nmi_poll(
            prg, deps, bytes(ram), held=held, pressed=pressed, nmi_rng_params=nmi_params
        )
        expected_bytes = _checkpoint_v130(world_ckpt, rom_final, out_phase)

        src = tmp / f"poll_{name}_in.cmjsession"
        dst = tmp / f"poll_{name}_out.cmjsession"
        ev = tmp / f"poll_{name}_events.txt"
        src.write_bytes(_checkpoint_v130(world_ckpt, bytes(ram), 9))
        row = [held, pressed, p_b, s_b, t_b, c_in, trv_obs, held if trv_obs else 0, trv_spd & 0xFF if trv_obs else 0, trv_spd >> 8 if trv_obs else 0]
        ev.write_text("CMJPOLLNMI1\n" + " ".join(map(str, row)) + "\n", encoding="utf-8")

        proc = run_checked(
            [phase_exe, pack_path, src, "--advance-observed-nmi-poll", ev, str(init_idx), "--capture", dst],
            cwd=ROOT,
        )
        _compare_sessions(dst.read_bytes(), expected_bytes, f"nmi-poll {name}")
        m = re.findall(r"final random index (\d+);", proc.stdout)
        if m != [str(rom_final[0xE1])]:
            raise RuntimeError(f"nmi-poll {name}: random index {m} != {rom_final[0xE1]}")
        verified += 1

    # Negative rejections: wrong phase (13), unobserved travel with nonzero speed
    bad_phase = tmp / "poll_bad_phase.cmjsession"
    bad_phase.write_bytes(_checkpoint_v130(world_ckpt, bytes(base), 13))
    good_ev = tmp / "poll_home_timer_dec_right_events.txt"
    bad_trv_ev = tmp / "poll_bad_trv.txt"
    bad_trv_ev.write_text("CMJPOLLNMI1\n0 0 1 2 3 0 0 1 0 0\n", encoding="utf-8")
    ok_src = tmp / "poll_home_timer_dec_right_in.cmjsession"

    for rej_src, rej_ev in ((bad_phase, good_ev), (ok_src, bad_trv_ev)):
        r = subprocess.run(
            [str(phase_exe), str(pack_path), str(rej_src), "--advance-observed-nmi-poll", str(rej_ev), "0"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if r.returncode == 0:
            raise RuntimeError(f"Invalid --advance-observed-nmi-poll accepted: {rej_src.name} / {rej_ev.name}")

    return {"nmi_poll_cases": verified, "negative_rejections": 2}


def _run_6502_nmi_world_round(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    held_mask: int,
    pressed_mask: int,
    seed_offset: int,
) -> Tuple[bytes, int, List[Tuple[int, int, int, int, int, int, int, int, int, int]]]:
    """Execute real 6502 31:$E407 22-slot world round with live 30:$C9C5 NMI RNG & 31:$E3CA travel."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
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
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE407, 0x4E, cpu.UNUSED

    rows: List[Tuple[int, int, int, int, int, int, int, int, int, int]] = []
    for _ in range(1_000_000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f"31:$E407 jumped out of PRG to ${cpu.pc:04X}")
        bank = mem.bank_at(cpu.pc)
        if cpu.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0xCAAE:
            step_i = len(rows)
            _, s_b, t_b, c_in = _nmi_event_params(seed_offset + step_i)
            p_b, has_trv, spd = _apply_nmi_rng_and_travel(
                prg, deps, mem, held=held_mask, sound_byte=s_b, tail_byte=t_b, carry_in=c_in,
            )
            mem[0x1C], mem[0x1E] = held_mask, pressed_mask
            mem[0x1B] |= 0x80
            mem[0x515] = 0
            rows.append((
                held_mask, pressed_mask, p_b, s_b, t_b, c_in,
                1 if has_trv else 0,
                held_mask if has_trv else 0,
                spd & 0xFF if has_trv else 0,
                spd >> 8 if has_trv else 0,
            ))
        elif bank == 31 and cpu.pc == 0xE4B5:
            return bytes(mem.ram[:2048]), 9, rows
        elif bank == 31 and cpu.pc == 0xE4BE:
            return bytes(mem.ram[:2048]), 15, rows
        elif bank == 31 and cpu.pc == 0xE20C:
            return bytes(mem.ram[:2048]), 17, rows
        cpu.step()
    raise RuntimeError("31:$E407 exceeded instruction bound")


def _run_6502_pass_movement(
    prg: bytes,
    deps: dict,
    ram_in: bytes,
    *,
    seed_offset: int,
    travel_held: int,
) -> Tuple[bytes, List[str]]:
    """Execute real 6502 31:$E074 (30:$C606) 22-slot field movement with live NMI RNG & travel."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, ram_in, None, set())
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
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xE074, 0xFD, cpu.UNUSED

    event_lines: List[str] = ["CMJNMISEQ1"]
    slot_idx = 0
    for _ in range(1_000_000):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048]), event_lines
        if cpu.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0xCAAE:
            _, s_b, t_b, c_in = _nmi_event_params(seed_offset + slot_idx)
            p_b, has_trv, spd = _apply_nmi_rng_and_travel(
                prg, deps, mem, held=travel_held, sound_byte=s_b, tail_byte=t_b, carry_in=c_in,
            )
            event_lines.append(f"R {p_b} {s_b} {t_b} {c_in}")
            if has_trv:
                event_lines.append(f"T {travel_held} {spd & 0xFF} {spd >> 8}")
            event_lines.append(f"P {slot_idx}")
            slot_idx += 1
            mem[0x1B] |= 0x80
            mem[0x515] = 0
        cpu.step()
    raise RuntimeError("31:$E074 exceeded instruction bound")


def _encode_ordinary_pass_dispatch_v130(world_ckpt, ram: bytes) -> bytes:
    """Encode a phase-37 ordinary_pass_dispatch_clock CMJSESSION v130 from RAM."""
    b = bytearray(world_ckpt(ram, 37))
    # Set ordinary_pass_recipient (offset 398..400), human_pass_cursor (393..395),
    # ordinary_pass_candidates (395..401? No — use phase-session binary builder via
    # phase=37? Wait: let's inspect exact CMJSESSION v130 offsets cleanly or capture via CLI!)
    return _to_v130(bytes(b))


def _verify_nmi_world_and_pass_movement_section(
    prg: bytes,
    deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify --advance-observed-nmi-world-file (31:$E407) & --advance-observed-pass-movement (30:$C606)."""
    world_ckpt = deps["world_checkpoint"]
    base = _build_base_field_ram(prg, deps)

    world_cases = [
        # (name, side, owner, held, cycle, ball_x, ball_y, init_idx, close_defender)
        ("home_round_idle", 0, 3, 0, 1, 124, 124, 10, False),
        ("home_region_change_right", 0, 3, 1, 2, 164, 124, 250, False),
        ("home_cycle5_contact", 0, 3, 1, 5, 124, 124, 80, True),
        ("away_round_cycle2", 11, 14, 0, 2, 124, 124, 199, False),
    ]
    world_ok = 0
    for idx_case, (name, side, owner, held, cyc, bx, by, init_idx, close_def) in enumerate(world_cases):
        ram = bytearray(base)
        ram[0x5FB] = side
        ram[0x441] = owner
        ram[0x5FF] = 1
        ram[0x613] = cyc
        ram[0xE1] = init_idx
        ram[0x635], ram[0x637] = bx, by
        ram[0x5FE] = _field_cell(bx, by)
        ram[0x306 + 12 * owner], ram[0x308 + 12 * owner] = bx, by
        if name == "home_region_change_right":
            # Force old movement_region to differ from current region so 31:$E709 sets bit 7 -> 27:$A103!
            ram[0x62A] = 0
        if close_def:
            ram[0x306 + 12 * 12], ram[0x308 + 12 * 12] = bx + 2, by
            # Run 31:$E407 with close opposing player at cycle=5 -> defender scan triggers contact
        rom_final, out_phase, rows = _run_6502_nmi_world_round(
            prg, deps, bytes(ram), held_mask=held, pressed_mask=0, seed_offset=50 + idx_case * 30
        )
        if len(rows) != 22:
            raise RuntimeError(f"nmi-world {name}: expected 22 NMI rows, got {len(rows)}")
        expected_bytes = _checkpoint_v130(world_ckpt, rom_final, out_phase)

        src = tmp / f"wld_{name}_in.cmjsession"
        dst = tmp / f"wld_{name}_out.cmjsession"
        ev = tmp / f"wld_{name}_events.txt"
        src.write_bytes(_checkpoint_v130(world_ckpt, bytes(ram), 13))
        ev.write_text(
            "CMJWORLDNMI1\n" + "".join(" ".join(map(str, r)) + "\n" for r in rows),
            encoding="utf-8",
        )
        proc = run_checked(
            [phase_exe, pack_path, src, "--advance-observed-nmi-world-file", ev, str(init_idx), "--capture", dst],
            cwd=ROOT,
        )
        _compare_sessions(dst.read_bytes(), expected_bytes, f"nmi-world {name}")
        m = re.findall(r"final random index (\d+);", proc.stdout)
        if m != [str(rom_final[0xE1])]:
            raise RuntimeError(f"nmi-world {name}: random index {m} != {rom_final[0xE1]}")
        world_ok += 1

    # Also test --advance-observed-pass-movement (30:$C606 / 31:$E074) from ordinary_pass_dispatch_clock:
    # Build a clean ordinary_pass_dispatch_clock CMJSESSION by stepping through
    # begin_ordinary_human_pass_target -> confirm -> begin_defenses -> prepare_ordinary_pass?
    # Wait: prepare_first_ordinary_pass_defender has old route whitelists, OR we can encode
    # ordinary_pass_dispatch_clock (phase 37) directly in CMJSESSION v130!
    # Let's check: does phase_session_io write phase 37 cleanly without any route whitelist?
    # Let's check control_tick.cpp:663: advance_observed_pass_field_movement ONLY checks
    # input.phase == ordinary_pass_dispatch_clock && elapsed > 0 && control != nullopt!
    # Let's build the exact v130 CMJSESSION for ordinary_pass_dispatch_clock via a fresh
    # ordinary pass target confirm + append pass_defenses bytes? Even simpler: let's check
    # phase_session_io.cpp layout or drive --begin-ordinary-human-pass-target -> --confirm -> etc.,
    # OR let's verify via CMJSESSION directly!
    # Let's start from phase 18 (human_action_menu) -> --begin-ordinary-human-pass-target -> --confirm ->
    # Check what CMJSESSION offsets hold ordinary_pass_defenses vs phase=37:
    pass_ram = bytearray(base)
    pass_ram[0x5FB] = 0
    pass_ram[0x441] = 3
    pass_ram[0x5FF] = 1
    pass_ram[0x600] = 1
    pass_ram[0x601] = 12
    pass_ram[0xE1] = 200
    pass_ram[0x43B] = 1
    pass_ram[0x61E] = 128
    pass_ram[0x621] = 0
    pass_ram[0x635], pass_ram[0x637] = 124, 124
    pass_ram[0x5FE] = _field_cell(124, 124)
    pass_ram[0x306 + 12 * 3], pass_ram[0x308 + 12 * 3] = 124, 124
    # Place recipient 5 at (156, 124)
    pass_ram[0x306 + 12 * 5], pass_ram[0x308 + 12 * 5] = 156, 124

    # Step 1: get a clean human_action_menu -> ordinary_human_pass_target -> ordinary_human_pass_confirmed
    # using existing non-whitelisted phase_session commands!
    menu_src = tmp / "pass_menu_in.cmjsession"
    menu_src.write_bytes(_checkpoint_v130(world_ckpt, bytes(pass_ram), 19))
    tgt_cmj = tmp / "pass_tgt.cmjsession"
    run_checked([phase_exe, pack_path, menu_src, "--begin-ordinary-human-pass-target", "--capture", tgt_cmj], cwd=ROOT)
    # Poll cursor once towards ally 5 at (156, 124) (right = 1)
    poll_cmj = tmp / "pass_poll.cmjsession"
    run_checked([phase_exe, pack_path, tgt_cmj, "--poll-ordinary-human-pass-cursor", "1", "0", "--capture", poll_cmj], cwd=ROOT)
    conf_cmj = tmp / "pass_conf.cmjsession"
    run_checked([phase_exe, pack_path, poll_cmj, "--confirm-ordinary-human-pass-target", "--capture", conf_cmj], cwd=ROOT)
    def_cmj = tmp / "pass_def.cmjsession"
    run_checked([phase_exe, pack_path, conf_cmj, "--begin-ordinary-pass-defenses", "--capture", def_cmj], cwd=ROOT)
    rec_cmj = tmp / "pass_rec.cmjsession"
    run_checked([phase_exe, pack_path, def_cmj, "--record-ordinary-pass-defense", "12", "1", "0", "--capture", rec_cmj], cwd=ROOT)
    prep_cmj = tmp / "pass_prep.cmjsession"
    run_checked([phase_exe, pack_path, rec_cmj, "--prepare-ordinary-pass", "--capture", prep_cmj], cwd=ROOT)

    # Upgrade ordinary_pass_prepared (335) -> ordinary_pass_dispatch_clock (342) in v150 layout:
    prep_bytes = bytearray(prep_cmj.read_bytes())
    prep_bytes[258] = 342 & 0xFF
    prep_bytes[259] = 342 >> 8
    prep_bytes[294] = 1  # recovery.ball_variant = 1
    prep_bytes[399] = 1  # area_contact.present = 1
    prep_bytes[400] = 0  # cursor = 0
    prep_bytes[401] = 1  # defense_action = 1
    prep_bytes[413] = 0  # area_defender_cursor = 0
    prep_bytes[414] = 0  # area_sequence_result = 0
    # Sync carrier slot 3 stamina (spent by --prepare-ordinary-pass) into pass_ram for 6502 30:$C606
    pass_ram[0x300 + 12 * 3 + 1:0x300 + 12 * 3 + 3] = prep_bytes[48:50]

    pass_ok = 0
    for trv_held in (0, 1):
        pass_in = tmp / f"pass_mv_{trv_held}_in.cmjsession"
        pass_out = tmp / f"pass_mv_{trv_held}_out.cmjsession"
        pass_ev = tmp / f"pass_mv_{trv_held}_ev.txt"
        pass_in.write_bytes(bytes(prep_bytes))

        rom_pass_final, ev_lines = _run_6502_pass_movement(
            prg, deps, bytes(pass_ram), seed_offset=300 + trv_held * 40, travel_held=trv_held
        )
        pass_ev.write_text("\n".join(ev_lines) + "\n", encoding="utf-8")

        proc = run_checked(
            [phase_exe, pack_path, pass_in, "--advance-observed-pass-movement", pass_ev, "200", "--capture", pass_out],
            cwd=ROOT,
        )
        out_bytes = pass_out.read_bytes()
        expected_field_ckpt = world_ckpt(rom_pass_final, 0)
        if out_bytes[11:250] != expected_field_ckpt[11:250]:
            diffs = [(i, out_bytes[i], expected_field_ckpt[i]) for i in range(11, 250) if out_bytes[i] != expected_field_ckpt[i]]
            raise RuntimeError(f"pass-movement held={trv_held}: field mismatch {diffs[:8]}")
        m = re.findall(r"final random index (\d+);", proc.stdout)
        if m != [str(rom_pass_final[0xE1])]:
            raise RuntimeError(f"pass-movement held={trv_held}: random index {m} != {rom_pass_final[0xE1]}")
        rep_r = subprocess.run(
            [str(phase_exe), str(pack_path), str(pass_out), "--advance-observed-pass-movement", str(pass_ev), "200"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if rep_r.returncode == 0:
            raise RuntimeError(f"Repeated --advance-observed-pass-movement accepted for held={trv_held}")
        pass_ok += 1

    # Negative atomic rejections for --advance-observed-nmi-world-file: wrong phase, incomplete 21 rows
    bad_wld_src = tmp / "wld_bad_phase.cmjsession"
    bad_wld_src.write_bytes(_checkpoint_v130(world_ckpt, bytes(base), 9))
    good_wld_ev = tmp / "wld_home_round_idle_events.txt"
    short_wld_ev = tmp / "wld_short_events.txt"
    short_wld_ev.write_text("CMJWORLDNMI1\n" + "\n".join(["0 0 0 0 0 0 0 0 0 0"] * 21) + "\n", encoding="utf-8")
    ok_wld_src = tmp / "wld_home_round_idle_in.cmjsession"
    for rej_src, rej_ev in ((bad_wld_src, good_wld_ev), (ok_wld_src, short_wld_ev)):
        r = subprocess.run(
            [str(phase_exe), str(pack_path), str(rej_src), "--advance-observed-nmi-world-file", str(rej_ev), "0"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if r.returncode == 0:
            raise RuntimeError(f"Invalid --advance-observed-nmi-world-file accepted: {rej_src.name} / {rej_ev.name}")

    return {"nmi_world_cases": world_ok, "nmi_pass_movement_cases": pass_ok, "negative_rejections": 2}


def _run_cxx_suites(build_dir: pathlib.Path) -> List[str]:
    ran: List[str] = []
    for target in CPP_SUITES:
        exe = resolve_binary(build_dir, target)
        run_checked([exe], cwd=ROOT, timeout=60)
        ran.append(exe.name)
    return ran


def _resolve_rom_and_pack(
    analysis_dir: Optional[pathlib.Path],
    rom_path: Optional[pathlib.Path],
    pack_path: Optional[pathlib.Path],
) -> Tuple[Optional[pathlib.Path], Optional[pathlib.Path]]:
    base_dir = resolve_analysis_dir(ROOT, analysis_dir)
    rom = rom_path.resolve() if rom_path is not None else (base_dir / "Japanese-base-md5-77012436.nes")
    pack = pack_path.resolve() if pack_path is not None else (base_dir / "field-ai-pipe-20261204.cmjpack")
    return (rom if rom.is_file() else None), (pack if pack.is_file() else None)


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

    with tempfile.TemporaryDirectory(prefix="cmj-suite69-") as tmp:
        tmp_dir = pathlib.Path(tmp)
        clock_res = _verify_nmi_clock_section(prg, deps, phase_exe, resolved_pack, tmp_dir)
        poll_res = _verify_nmi_poll_section(prg, deps, phase_exe, resolved_pack, tmp_dir)
        world_pass_res = _verify_nmi_world_and_pass_movement_section(
            prg, deps, phase_exe, resolved_pack, tmp_dir
        )
        cxx_suites = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "observed_nmi_clock_6502_parity", **clock_res},
        {"section": "2/4", "name": "observed_nmi_poll_6502_parity", **poll_res},
        {"section": "3/4", "name": "observed_nmi_world_and_pass_movement_6502_parity", **world_pass_res},
        {"section": "4/4", "name": "cxx_suites", "count": len(cxx_suites), "suites": cxx_suites},
    ]
    summary = (
        f"PASS: Suite 69 NMI clock ({clock_res['nmi_clock_cases']}), poll ({poll_res['nmi_poll_cases']}), "
        f"world+pass ({world_pass_res['nmi_world_cases']}+{world_pass_res['nmi_pass_movement_cases']}), "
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