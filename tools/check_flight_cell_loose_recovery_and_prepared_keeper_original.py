#!/usr/bin/env python3
"""Suite 67: Classic flight cell defender accumulation, loose recovery, & prepared keeper parity.

Verifies genuinely uncovered Classic 6502 subroutines against ``Japanese-base-md5-77012436.nes``
and ``field-ai-pipe-*.cmjpack`` using live ``py65`` emulation and ``captain-phase-session``:
  [1/4] Bank 26:$87E1 flight-cell defender accumulation (``--resolve-ball-cell`` across
        empty/retained/full queues, random-borrow samples, stunned skip, side=0 vs side=11).
  [2/4] Bank 30:$DD11->$DD14/$DD1C unopposed flight return + Bank 26:$8BE5/$8C31 no-jitter
        shot-loose recovery & post-recovery routing (``--continue-flight-arrival``,
        ``--recover-shot-loose``, ``--continue-recovery``, ``--setup-control``).
  [3/4] Bank 26:$852F->$8599 prepared keeper stat-load, stamina, random comparison, and
        story overrides (``--resolve-prepared-keeper`` across actions, keeper types,
        threshold boundaries, powers, story overrides, interactive mode, and rejections).
  [4/4] C++ unit suites: ``ball-flight-session-tests``, ``ball-recovery-tests``,
        ``keeper-session-tests``, ``prepared-keeper-tests``.

Standalone acceptance CLI matches ``tools/verify_all_offline.py``'s ``_run_optional_6502_script``
contract (``--build-dir``, ``--rom``, ``--pack``, plus ``--offline`` and ``--json``).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOLS_DIR = pathlib.Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

SUITE_NUMBER = 67
SUITE_NAME = "flight_cell_loose_recovery_and_prepared_keeper"
EXPECTED_PAYLOAD_SHA256 = "77012436c2e2d40b8f09bf87ef7d68d69788b7bc075567b7bc62f184bb458b94"

PHASE_SESSION_EXE_NAME = "captain-phase-session.exe" if os.name == "nt" else "captain-phase-session"
CPP_SUITES = (
    "ball-flight-session-tests",
    "ball-recovery-tests",
    "keeper-session-tests",
    "prepared-keeper-tests",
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


def _to_v130(session_bytes: bytes, *, area_seq_res: int = 0) -> bytes:
    """Upgrade a 413-byte version-129 CMJSESSION checkpoint to version-130 (414 bytes)."""
    out = bytearray(session_bytes)
    if len(out) == 413 and out[10] == 129:
        out[10] = 130
        out.append(area_seq_res & 0xFF)
    return bytes(out)


def _encode_ball_cell_v130(checkpoint_fn, export_fn, ram: bytes, phase: int) -> bytes:
    if ram[0x5FB] == 0:
        b = bytearray(checkpoint_fn(ram, phase))
    else:
        tmp_ram = bytearray(ram)
        tmp_ram[0x5FF] = 1
        b = bytearray(export_fn(bytes(tmp_ram), 13, None, True, True, True, True, False))
        b[25] = ram[0x5FF]
        b[10], b[258] = 129, phase
        b += bytes(15 + 74)
    b[324:330] = bytes(6)
    b[339:344] = bytes([1, ram[0x62B], ram[0x638], ram[0x61A], 1])
    b[344:355] = bytes([1]) + ram[0x634:0x638] + ram[0x639:0x63D] + bytes([ram[0x62C], ram[0x61B]])
    return _to_v130(bytes(b))


def _encode_recovered_v130(export_fn, ram: bytes, phase: int) -> bytes:
    raw = bytearray(export_fn(ram, phase))
    if len(raw) == 324:
        raw[10] = 129
        raw += bytes(89)
    return _to_v130(bytes(raw))


def _load_rom_and_deps(rom_path: pathlib.Path, pack_path: pathlib.Path) -> Tuple[bytes, dict]:
    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        raise RuntimeError(f"py65 is required for Suite {SUITE_NUMBER} live verification: {exc}") from exc

    from check_attack_clock_original import checkpoint as base_checkpoint
    from check_keeper_entry_original import keeper_checkpoint
    from export_phase_session import export_session
    from flight_checkpoint import flight_checkpoint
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
        "base_checkpoint": base_checkpoint,
        "keeper_checkpoint": keeper_checkpoint,
        "export_session": export_session,
        "flight_checkpoint": flight_checkpoint,
        "trace_recovery": trace_recovery,
        "pack_bytes": pack_bytes,
    }


def _build_base_field_ram(prg: bytes, rom_deps: dict) -> bytearray:
    """Build deterministic clean 2048-byte classic field RAM via ROM 28:$8B22 team init."""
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
    ram[0x26], ram[0x27], ram[0x2A], ram[0x2B] = 0, 0, 0, 4
    for idx in range(22):
        rec = 0x300 + idx * 12
        ram[rec + 2:rec + 4] = (300).to_bytes(2, "little")
        ram[rec + 6] = 180 if idx < 11 else 210
        ram[rec + 8] = 124
        ram[rec + 9] = 12 + idx
    ram[0x380:0x382] = (180).to_bytes(2, "little")
    ram[0x384] = 33
    ram[0x389] = 250
    ram[0x38B] = 79
    ram[0x43B] = 0
    ram[0x43D] = 0
    ram[0x441] = 2
    ram[0x442] = 11
    ram[0x5F7:0x5F9] = (448).to_bytes(2, "little")
    ram[0x5FB] = 0
    ram[0x5FC] = 1
    ram[0x5FD] = 1
    ram[0x5FE] = 233
    ram[0x612] = 0
    ram[0x616] = 4
    ram[0x61A] = 255
    ram[0x61B] = 0
    ram[0x62B] = 18
    ram[0x635] = 204
    ram[0x637] = 124
    ram[0x638] = 233
    ram[0x639:0x63B] = (256).to_bytes(2, "little")
    return ram


def _verify_ball_cell_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify 26:$87E1 flight-cell defender accumulation via --resolve-ball-cell."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    base_cp = rom_deps["base_checkpoint"]
    export_fn = rom_deps["export_session"]
    base = _build_base_field_ram(prg, rom_deps)

    cases = [
        ("empty_s0", 0, 0, 1, 0, False),
        ("retained3_s0", 0, 3, 1, 0, False),
        ("retained4_s0", 0, 4, 1, 0, False),
        ("full5_s0", 0, 5, 1, 0, False),
        ("borrow255_s0", 0, 0, 0, 0, False),
        ("borrow254_s0", 0, 0, 0, 1, False),
        ("stunned_s0", 0, 0, 1, 0, True),
    ]

    for name, side, prior, first, second, stun in cases:
        ram = bytearray(base)
        ram[0x5FB] = side
        ram[0x441] = 2 if side == 0 else 13
        ram[0x5FF] = 0
        ram[0x635], ram[0x637] = 180, 124
        ram[0x5FE] = ((180 - 48) // 8) * 12 + (124 - 80) // 8
        ram[0x638] = 233 if side == 0 else 41
        ram[0x619] = ram[0x62C] = 0
        opp_base = 12 if side == 0 else 1
        ram[0x600] = prior
        ram[0x601:0x606] = bytes([opp_base + i if i < prior else 0 for i in range(5)])
        ram[0xE2], ram[0xE3] = first, second
        ram[0x43C] = 0
        for slot in range(opp_base, opp_base + 10):
            rec = 0x300 + slot * 12
            ram[rec + 6] = ram[0x635]
            ram[rec + 8] = ram[0x637]
            ram[rec + 10] = int(stun and slot in (opp_base, opp_base + 2))

        entry = tmp / f"cell_{name}_entry.cmjsession"
        final = tmp / f"cell_{name}_native.cmjsession"
        entry.write_bytes(_encode_ball_cell_v130(base_cp, export_fn, bytes(ram), 48))

        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x87E1, 0xFD, cpu.UNUSED
        mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
        for _ in range(10_000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError(f"26:$87E1 exceeded instruction bound on {name}")

        run_checked([phase_exe, pack_path, entry, "--resolve-ball-cell", "--capture", final], cwd=ROOT)
        expected = _encode_ball_cell_v130(base_cp, export_fn, bytes(mem.ram[:2048]), 47)
        actual = final.read_bytes()
        if actual != expected:
            diffs = [(i, x, y) for i, (x, y) in enumerate(zip(actual, expected)) if x != y]
            raise RuntimeError(f"--resolve-ball-cell mismatch on {name}: diffs={diffs[:10]}")

        replay = subprocess.run(
            [str(phase_exe), str(pack_path), str(final), "--resolve-ball-cell"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if replay.returncode == 0:
            raise RuntimeError(f"Repeated --resolve-ball-cell accepted on {name}")

    return {"ball_cell_cases": len(cases)}


def _verify_loose_recovery_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify 30:$DD11 return routing + 26:$8BE5/$8C31 loose recovery & continuation."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    flight_cp = rom_deps["flight_checkpoint"]
    export_fn = rom_deps["export_session"]
    trace_recovery = rom_deps["trace_recovery"]
    base = _build_base_field_ram(prg, rom_deps)

    cases = [
        ("interior", 156, True),
        ("goal_area", 196, True),
        ("keeper_bound", 204, False),
        ("opponent_tie", 156, True),
    ]
    recoveries = 0

    for name, x, loose in cases:
        ram = bytearray(base)
        ram[0x600:0x606] = bytes(6)
        ram[0x5FF] = 0
        ram[0x635], ram[0x637] = x, 124
        ram[0x5FE] = ((x - 48) // 8) * 12 + 5
        ram[0x638] = ram[0x5FE]
        ram[0x61B] = 0
        ram[0x43C] = 0
        ram[0xE2] = 128 if name == "opponent_tie" else 1
        ram[0xE3] = 0
        if name == "opponent_tie":
            for slot in (*range(1, 11), *range(12, 22)):
                rec = 0x300 + slot * 12
                ram[rec + 6], ram[rec + 8], ram[rec + 10] = 156, 124, 0

        entry = tmp / f"loose_{name}_entry.cmjsession"
        routed = tmp / f"loose_{name}_routed.cmjsession"
        entry.write_bytes(_to_v130(flight_cp(ram, 49, loose)))

        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xDD11, 0xFD, cpu.UNUSED
        mem[0x1FE] = cpu.UNUSED | int(loose)
        for _ in range(10):
            if cpu.pc in (0xDD14, 0xDD1C):
                break
            cpu.step()
        else:
            raise RuntimeError(f"30:$DD11 exceeded branch bound on {name}")
        target_phase = 51 if cpu.pc == 0xDD14 else 52

        run_checked([phase_exe, pack_path, entry, "--continue-flight-arrival", "--capture", routed], cwd=ROOT)
        if routed.read_bytes() != _to_v130(flight_cp(bytes(mem.ram[:2048]), target_phase, loose)):
            raise RuntimeError(f"--continue-flight-arrival mismatch on {name}")

        replay = subprocess.run(
            [str(phase_exe), str(pack_path), str(routed), "--continue-flight-arrival"],
            cwd=str(ROOT), capture_output=True, text=True, timeout=30,
        )
        if replay.returncode == 0:
            raise RuntimeError(f"--continue-flight-arrival replay accepted on {name}")

        if loose:
            _, final_ram = trace_recovery(prg, bytes(ram), skip_jitter=True)
            dest = tmp / f"loose_{name}_recovered.cmjsession"
            run_checked([phase_exe, pack_path, routed, "--recover-shot-loose", "--capture", dest], cwd=ROOT)
            expected = _encode_recovered_v130(export_fn, final_ram, 6)
            actual = dest.read_bytes()
            if actual != expected:
                diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, expected)) if a != b]
                raise RuntimeError(f"--recover-shot-loose mismatch on {name}: diffs={diffs[:10]}")

            rep_rec = subprocess.run(
                [str(phase_exe), str(pack_path), str(dest), "--recover-shot-loose"],
                cwd=str(ROOT), capture_output=True, text=True, timeout=30,
            )
            if rep_rec.returncode == 0:
                raise RuntimeError(f"--recover-shot-loose replay accepted on {name}")

            continued = tmp / f"loose_{name}_continued.cmjsession"
            run_checked([phase_exe, pack_path, dest, "--continue-recovery", "--capture", continued], cwd=ROOT)
            wanted_phase = 7 if x >= 176 else 1
            if continued.read_bytes()[258] != wanted_phase:
                raise RuntimeError(f"--continue-recovery phase mismatch on {name}")
            if name == "opponent_tie" and final_ram[0x5FB] != 11:
                raise RuntimeError("Opponent tie recovery did not switch possession to side 11")
            if wanted_phase == 1:
                ctrl = tmp / f"loose_{name}_control.cmjsession"
                run_checked([phase_exe, pack_path, continued, "--setup-control", "--capture", ctrl], cwd=ROOT)
                if ctrl.read_bytes()[258] != 9:
                    raise RuntimeError(f"--setup-control after recovery failed on {name}")
            recoveries += 1

    return {"arrival_routes": len(cases), "loose_recoveries": recoveries}


def _observe_keeper_comparison_6502(prg: bytes, rom_deps: dict, ram: bytes) -> Tuple[bytes, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25] = 26, 27
    mem[0x23] = mem[0x22] | 7
    mem.select = mem[0x23]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
    for count in range(20_000):
        if cpu.pc == 0x8599:
            return bytes(mem.ram[:2048]), count
        if cpu.pc < 0x8000:
            raise RuntimeError(f"26:$852F left PRG to ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError("26:$852F instruction limit exceeded")


def _verify_prepared_keeper_section(
    prg: bytes,
    rom_deps: dict,
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
    tmp: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify 26:$852F..$8599 prepared keeper comparison & story overrides."""
    keeper_cp = rom_deps["keeper_checkpoint"]
    base = _build_base_field_ram(prg, rom_deps)

    # Full stratified coverage across actions 0..3, keeper types 1/33/64, threshold RNGs, powers, & story overrides
    cases: List[Tuple[int, int, int, int, int, int, int, int, int, int, int, int]] = []
    for action in range(4):
        for keeper_type, r1, r2, power in (
            (1, 0, 0, 0),
            (1, 127, 128, 100),
            (1, 205, 249, 65535),
            (33, 206, 255, 100),
            (33, 243, 247, 100),
            (33, 244, 248, 65535),
            (33, 255, 255, 0),
        ):
            cases.append((action, keeper_type, r1, r2, power, 4, 0, 0, 0, 0, 0, 0))
    for story, subtype, first in ((1, 1, 0), (1, 1, 128), (4, 1, 255), (4, 3, 127), (4, 3, 128), (4, 131, 255)):
        cases.append((0, 33, first, 249, 100, 5, story, subtype, 250, 79, 0, 0))
    for action in range(4):
        for context, first in ((0, 205), (4, 206), (0, 243), (4, 244), (4, 255)):
            cases.append((action, 64, first, 255, 100, 4, 0, 0, 250, 79, 0, context))

    for index, (action, kind, first, second, power, team, story, attack_sub, timer, penalty, def_sub, context) in enumerate(cases):
        ram = bytearray(base)
        for addr, val in (
            (0x600, 1), (0x601, 11), (0x442, 11), (0x43D, action), (0x43E, def_sub),
            (0x43C, attack_sub), (0x2B, team), (0x446, story), (0xE2, first), (0xE3, second),
            (0x384, kind), (0x389, timer), (0x38B, penalty), (0x621, context),
            (0x38E, 0), (0x5FF, 0), (0x616, 4),
        ):
            ram[addr] = val
        if kind == 64:
            ram[0x385:0x387] = (100).to_bytes(2, "little")
        ram[0x602:0x606] = bytes(4)
        ram[0x61C:0x61E] = power.to_bytes(2, "little")
        ram[0x635], ram[0x637] = 204, 124
        ram[0x5FE] = ram[0x638] = 233
        ram[0x61A], ram[0x61B] = 255, 0

        src = tmp / f"prep_{index}_entry.cmjsession"
        dst = tmp / f"prep_{index}_native.cmjsession"
        src.write_bytes(_to_v130(keeper_cp(ram, 53)))
        final, _ = _observe_keeper_comparison_6502(prg, rom_deps, bytes(ram))
        run_checked(
            [phase_exe, pack_path, src, "--resolve-prepared-keeper", str(action), str(def_sub), str(team), "--capture", dst],
            cwd=ROOT,
        )
        wanted = _to_v130(keeper_cp(final, 56))
        actual = dst.read_bytes()
        if actual != wanted:
            diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, wanted)) if a != b]
            raise RuntimeError(f"--resolve-prepared-keeper mismatch on case {index}: diffs={diffs[:10]}")

        if index == 0:
            replay = subprocess.run(
                [str(phase_exe), str(pack_path), str(dst), "--resolve-prepared-keeper", str(action), str(def_sub), str(team)],
                cwd=str(ROOT), capture_output=True, text=True, timeout=30,
            )
            if replay.returncode == 0:
                raise RuntimeError("Prepared keeper comparison replay accepted")
            inter = tmp / "interactive_prep_keeper.cmjsession"
            irun = run_checked(
                [phase_exe, pack_path, src, "--interactive"],
                cwd=ROOT,
                stdin_text=f"resolve-prepared-keeper {action} 0 {team}\nsave {inter}\nquit\n",
            )
            if "Error:" in irun.stdout or inter.read_bytes() != actual:
                raise RuntimeError("Interactive resolve-prepared-keeper mismatch")
            for bad in (
                ["--resolve-prepared-keeper", "4", "0", "4"],
                ["--resolve-prepared-keeper", "0", "128", "4"],
                ["--resolve-prepared-keeper", "0", "0", "256"],
                ["--resolve-prepared-keeper", "0", "0", "4", "--prepare-keeper-entry"],
            ):
                rej = subprocess.run(
                    [str(phase_exe), str(pack_path), str(src), *bad],
                    cwd=str(ROOT), capture_output=True, text=True, timeout=30,
                )
                if rej.returncode == 0:
                    raise RuntimeError(f"Invalid keeper comparison CLI accepted: {bad}")

    return {"prepared_keeper_cases": len(cases)}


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
    with tempfile.TemporaryDirectory(prefix="cmj_suite67_") as tmp_dir:
        tmp = pathlib.Path(tmp_dir)
        s1 = _verify_ball_cell_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        s2 = _verify_loose_recovery_section(prg, rom_deps, phase_exe, resolved_pack, tmp)
        s3 = _verify_prepared_keeper_section(prg, rom_deps, phase_exe, resolved_pack, tmp)

    cpp_results: Dict[str, str] = {}
    for suite in CPP_SUITES:
        exe = resolved_build / exe_name(suite)
        if not exe.is_file():
            raise RuntimeError(f"Missing required C++ test binary: {exe}")
        run_checked([exe], cwd=ROOT)
        cpp_results[suite] = "pass"

    elapsed = round(time.monotonic() - t0, 2)
    summary = (
        f"PASS: Suite {SUITE_NUMBER} ball cell ({s1['ball_cell_cases']} cases), "
        f"loose arrival & recovery ({s2['arrival_routes']}/{s2['loose_recoveries']}), "
        f"prepared keeper ({s3['prepared_keeper_cases']} cases), & {len(CPP_SUITES)}/{len(CPP_SUITES)} C++ suites ({elapsed:.2f}s)"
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
            "ball_cell": s1,
            "loose_recovery": s2,
            "prepared_keeper": s3,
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
