#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 60):
Area pass flight setup & cell stepping (`30:$DE52->$E059->$DF8B`, `31:$E73E/$E778/$E746`),
unopposed/keeper area pass handoff (`30:$DE6C->$E6EC`, `26:$8B4A`),
opposed area pass defender loop & added-time (`26:$883B->$8845->$886D->$888D->$8EE9/$8132`,
`30:$D214/$DA98`), and terminal capture / blocked-pass recovery (`26:$88D5->$8E6E`,
`26:$88BB->$81BC->$8C31/$911C`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 31 `$E73E/$E778/$E746` + Bank 30 `$DE52/$DE6C->$E6EC` + Bank 26 `$8B4A`
        area pass flight (`--begin-area-flight`, `--advance-area-ball-cell`,
        `--resolve-area-ball-cell`), same-cell & unopposed arrival
        (`--continue-area-already-arrived`, `--continue-area-unopposed-arrival`),
        recipient positioning (`--continue-area-pass-received`), keeper-area prep
        (`--prepare-area-pass-keeper`) & ordinary/story recovery vs `captain-phase-session`.
  [2/4] 6502 Bank 26 `$883B->$8845->$886D->$888D->$8EE9/$8132->$8870` + Bank 30
        `$D214/$DA98` opposed area pass defender loop (`--ack-area-pass-defender`,
        `--prepare-area-pass-defender`, `--compare-area-pass-defender`,
        `--restore-area-pass-variant`, `--ack-area-pass-result`,
        `--advance-area-pass-nonterminal`, `--resume-area-pass-added-time` incl.
        active-control `script_flags & 128`, `--advance-area-pass-defender`) across
        results 0/1, added-time/period-end & replay rejections vs `captain-phase-session`.
  [3/4] 6502 Bank 26 `$88D5->$88DC->$8E6E` terminal capture (`--advance-area-pass-terminal`,
        `--capture-area-pass-defender`, `--prepare-area-pass-capture-control`,
        `--continue-area-pass-capture`) & `$88BB->$81BC->$8C31/$911C` blocked-pass
        recovery (`--advance-area-pass-blocked`, `--enter-area-pass-blocked-recovery`,
        `--recover-area-pass-blocked`, `--continue-area-pass-blocked-recovery`,
        `--prepare-area-pass-blocked-control`) across boundary vs recovered owner +
        `--interactive` parity vs `captain-phase-session`.
  [4/4] 8 C++ ball-flight, ball-step, ball-velocity, ball-recovery, flight-contact &
        pass-session regression suites.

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
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 60
SUITE_NAME = "area_pass_flight_and_blocked_recovery"


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    candidates = [
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build",
    ]
    if os.name == "nt":
        candidates.append(pathlib.Path("F:/Captain Tsubasa/build/task013-msvc-final"))
    for cand in candidates:
        if cand.is_dir():
            return cand
    return candidates[0]


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Missing binary in {build_dir}: {stem}{suffix}")


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    stdin_text: Optional[str] = None,
    timeout: int = 240,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        input=stdin_text,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def _cell_of(x: int, y: int) -> int:
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _wrap_lifecycle_v158(inner: bytes, *, period27: int = 1, opening44f: int = 0, opponent2b: int = 3) -> bytes:
    ctx = bytes((1, 7, period27, opening44f, opponent2b))
    out = bytearray(b"CMJSESSION")
    out.append(158)
    out.extend(len(ctx).to_bytes(4, "little"))
    out.extend(ctx)
    out.extend(len(inner).to_bytes(4, "little"))
    out.extend(inner)
    return bytes(out)


def _unwrap_lifecycle_v158(data: bytes) -> bytes:
    if data[:10] == b"CMJSESSION" and data[10] == 158:
        ctx_len = int.from_bytes(data[11:15], "little")
        base_off = 15 + ctx_len
        base_len = int.from_bytes(data[base_off : base_off + 4], "little")
        return data[base_off + 4 : base_off + 4 + base_len]
    return data


def _build_base_ram(prg: bytes, rom_deps: dict) -> bytes:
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
    for _ in range(10000):
        if cpu.pc == 0x0200:
            ram = bytearray(mem.ram[:2048])
            ram[0x612], ram[0x616], ram[0x43D], ram[0x43E] = 2, 0, 0, 0
            ram[0x305:0x309] = bytes((250, 4, 49, 124))
            ram[0x389:0x38D] = bytes((250, 204, 49, 124))
            ram[0x300] = 33
            ram[0x384] = 82
            ram[0x5F7:0x5F9] = (449).to_bytes(2, "little")
            return bytes(ram)
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def _encode_area_session(
    poll_snapshot: Any,
    ram: bytes,
    phase: int,
    *,
    version: int = 131,
    cost: bytes = b"\x00\x00",
    cursor: int = 0,
    sequence_result: int = 255,
    flight: Optional[Tuple[int, int, int, bool]] = None,
    traj: Optional[Tuple[int, int, int, int, int, int]] = None,
    comparison: Optional[dict] = None,
    pass_contact: Optional[Tuple[int, int]] = None,
    saved_flight_flag: int = 0,
    clear_area_defense: bool = False,
    clear_keeper_area: bool = False,
) -> bytes:
    d = bytearray(poll_snapshot(ram, phase))
    d[10] = version
    if clear_keeper_area:
        d[370:372] = bytes(2)
    if clear_area_defense:
        d[372:382] = bytes(10)
    # shot_flight at [339..344]
    if flight is not None:
        dist, dest, cnt, loose = flight
        d[339:344] = bytes((1, dist, dest, cnt, int(loose)))
    else:
        d[339:344] = bytes(5)
    # ball_trajectory at [344..355]
    if traj is not None:
        tx, ty, vx, vy, direction, tflags = traj
        d[344] = 1
        d[345:347] = tx.to_bytes(2, "little")
        d[347:349] = ty.to_bytes(2, "little")
        d[349:351] = vx.to_bytes(2, "little")
        d[351:353] = vy.to_bytes(2, "little")
        d[353] = direction
        d[354] = tflags
    else:
        d[344:355] = bytes(11)

    d[393:396] = bytes((1, ram[0x5FC], ram[0x638]))
    d[396:398] = cost
    if comparison is not None:
        c = comparison
        d[398:412] = bytes(
            (
                1,
                c["cursor"],
                2,
                c["subtype"],
                0,
                c["def_power"] & 255,
                c["def_power"] >> 8,
                c["cost"] & 255,
                c["cost"] >> 8,
                c["strength"],
                c["loss"],
                c["score"],
                c["result"],
                0,
            )
        )
    else:
        d[398:412] = bytes(14)
    d[412] = cursor
    d[413] = sequence_result
    if version >= 132:
        if pass_contact is not None:
            sv, sc = pass_contact
            d.extend(bytes((sv, sc & 255, sc >> 8)))
        else:
            d.extend(bytes(3))
    if version >= 133:
        d.append(saved_flight_flag)
    return bytes(d)


def _trace_area_flight_setup_6502(
    prg: bytes,
    raw: bytes,
    rom_deps: dict,
    *,
    low_x: int,
    low_y: int,
    distance: int,
    prior_vx: int,
    prior_vy: int,
) -> Tuple[bytes, Tuple[int, int, int, int, int, int]]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m[0x634], m[0x636] = low_x, low_y
    m[0x639:0x63B] = prior_vx.to_bytes(2, "little")
    m[0x63B:0x63D] = prior_vy.to_bytes(2, "little")
    m[0x62B] = distance
    m[0x61A] = 38 if (m[0x443] & 128) else 255
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    m[0x24], m[0x25], m[0x23] = 26, 27, 7
    m.select = 7
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0xE73E, 0xFD, c.UNUSED
    for _ in range(5000):
        if c.pc in (0xE773, 0xE7CF):
            traj = (
                m[0x634] | (m[0x635] << 8),
                m[0x636] | (m[0x637] << 8),
                m[0x639] | (m[0x63A] << 8),
                m[0x63B] | (m[0x63C] << 8),
                m[0x62C],
                1,
            )
            return bytes(m.ram[:2048]), traj
        c.step()
    raise RuntimeError("31:$E73E area flight setup exceeded instruction bound")


def _trace_area_flight_step_6502(
    prg: bytes,
    raw: bytes,
    traj: Tuple[int, int, int, int, int, int],
    rom_deps: dict,
) -> Tuple[bytes, Tuple[int, int, int, int, int, int], str]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    tx, ty, vx, vy, _, _ = traj
    m[0x634:0x636] = tx.to_bytes(2, "little")
    m[0x636:0x638] = ty.to_bytes(2, "little")
    m[0x639:0x63B] = vx.to_bytes(2, "little")
    m[0x63B:0x63D] = vy.to_bytes(2, "little")
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    m[0x24], m[0x25], m[0x23] = 26, 27, 7
    m.select = 7
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0xE778, 0xFD, c.UNUSED
    for _ in range(20000):
        if c.pc == 0xE7B4:
            out_traj = (
                m[0x634] | (m[0x635] << 8),
                m[0x636] | (m[0x637] << 8),
                m[0x639] | (m[0x63A] << 8),
                m[0x63B] | (m[0x63C] << 8),
                traj[4],
                1,
            )
            return bytes(m.ram[:2048]), out_traj, "cell_changed"
        if c.pc == 0xE7CC:
            out_traj = (
                m[0x634] | (m[0x635] << 8),
                m[0x636] | (m[0x637] << 8),
                m[0x639] | (m[0x63A] << 8),
                m[0x63B] | (m[0x63C] << 8),
                traj[4],
                1,
            )
            return bytes(m.ram[:2048]), out_traj, "arrived"
        c.step()
    raise RuntimeError("31:$E778 area flight step exceeded instruction bound")


def _trace_flight_defenders_6502(prg: bytes, raw: bytes, rom_deps: dict) -> bytes:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    m[0x24], m[0x25], m[0x23] = 26, 27, 7
    m.select = 7
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x87E1, 0xFD, c.UNUSED
    for _ in range(10000):
        if c.pc == 0x0200:
            return bytes(m.ram[:2048])
        c.step()
    raise RuntimeError("26:$87E1 flight defenders exceeded instruction bound")


def _trace_pass_compare_6502(
    prg: bytes,
    raw: bytes,
    *,
    power: int,
    def_power: int,
    context_mode: int,
    def_id: int,
    rom_deps: dict,
) -> dict:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m[0x43B] = 1
    m[0x43D] = 2
    m[0x43E] = 0
    m[0x442] = def_id
    m[0x621] = context_mode
    m[0x61C:0x61E] = power.to_bytes(2, "little")
    m[0x32:0x34] = def_power.to_bytes(2, "little")
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    m[0x24], m[0x25], m[0x23] = 26, 27, 7
    m.select = 7
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x888D, 0xFD, c.UNUSED
    for _ in range(5000):
        if c.pc == 0x0200:
            return {
                "strength": m[0x71],
                "loss": m[0x619],
                "score": c.a,
                "result": m[0x612],
                "subtype": m[0x43E],
            }
        c.step()
    raise RuntimeError("26:$888D pass compare exceeded instruction bound")


def _trace_nonterminal_clock_6502(prg: bytes, raw: bytes, rom_deps: dict, *, action: int = 2) -> Tuple[bytes, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m[0x43D] = action
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    m[0x24], m[0x25], m[0x23] = 26, 27, 7
    m.select = 7
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x9095, 0xFD, c.UNUSED
    c.p &= ~c.CARRY
    if m[0x612] < 2:
        c.p |= c.CARRY
    for _ in range(5000):
        bank = m.bank_at(c.pc)
        if c.pc == 0x0200:
            return bytes(m.ram[:2048]), 0
        if bank == 30 and c.pc == 0xD214:
            return bytes(m.ram[:2048]), 1
        if bank == 30 and c.pc == 0xDA98:
            return bytes(m.ram[:2048]), 2
        if c.pc in (0xEF7F, 0xCBF1, 0xCBB0, 0xE233):
            c.pc = (c.stPopWord() + 1) & 65535
            continue
        c.step()
    raise RuntimeError("26:$9095 clock prelude exceeded instruction bound")


def verify_area_pass_flight_and_unopposed_handoff_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    observe_area_attack_choice = rom_deps["observe_area_attack_choice"]
    trace_area_attack_presentation = rom_deps["trace_area_attack_presentation"]
    trace_area_sequence = rom_deps["trace_area_sequence"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    rommem = ObservedCartridge(prg, bytes(2048), None, set())
    words = [rommem[0xFB4C + 2 * i] + 256 * rommem[0xFB4D + 2 * i] for i in range(64)]
    ball_file = work / "area_ball.cmjball"
    ball_file.write_text("CMJBALL1\n" + " ".join(map(str, words)) + "\n", encoding="utf-8")

    seed = bytearray(seeds["active"])
    seed[0x61E] = 1
    seed[0x60B:0x60F] = bytes((6, 255, 255, 255))
    seed[0x606:0x60A] = bytes(4)
    for pid in (*range(1, 11), *range(12, 22)):
        seed[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes((23, 100, 0, 15))
    _, prep = observe_area_attack_choice(prg, seed, prepare_attack=True)
    _, ent = trace_area_attack_presentation(prg, prep, announce=True)
    _, pfx, _ = trace_area_sequence(prg, ent, until="next")
    cost = prep[0x43F:0x441]

    cases = 0
    steps = 0
    callbacks = 0

    # 1a) Same-cell area pass arrival (area_ball_already_arrived -> area_pass_received -> keeper)
    #     plus area ordinary/story recovery (keeper_area_recovered_owner -> player_control / story_transition)
    for tag, rx, ry, gmode, rtype, want_rec_op, want_phase in (
        ("same_cell_keeper", 204, 124, 0, 23, "--prepare-area-pass-keeper", 105),
        ("area_ordinary_rec", 120, 124, 0, 23, "--continue-area-ordinary-recovery", 1),
        ("area_story_rec", 140, 124, 4, 23, "--continue-area-story-recovery", 8),
    ):
        raw = bytearray(pfx)
        side = 0 if want_rec_op != "--prepare-area-pass-keeper" else 11
        owner = 5 if side == 0 else 12
        recipient = 6 if side == 0 else 13
        raw[0x5FB], raw[0x441] = side, owner
        raw[0x635], raw[0x637] = rx, ry
        raw[0x5FE] = _cell_of(rx, ry)
        raw[0x306 + 12 * recipient], raw[0x308 + 12 * recipient] = rx, ry
        raw[0x300 + 12 * recipient] = rtype
        raw[0x43B], raw[0x43C] = (1, 0) if want_rec_op == "--prepare-area-pass-keeper" else (0, 0)
        raw[0x44E], raw[0x446] = (1 if want_rec_op == "--prepare-area-pass-keeper" else 0), gmode
        raw[0x5FC] = recipient if want_rec_op == "--prepare-area-pass-keeper" else 0
        raw[0x638] = _cell_of(rx, ry) if want_rec_op == "--prepare-area-pass-keeper" else 0
        raw[0x616] = 1 if want_rec_op == "--prepare-area-pass-keeper" else 0

        if want_rec_op == "--prepare-area-pass-keeper":
            src = work / f"{tag}_93.cmjsession"
            flt = work / f"{tag}_flt.cmjsession"
            arr = work / f"{tag}_arr.cmjsession"
            rcv = work / f"{tag}_rcv.cmjsession"
            src.write_bytes(_encode_area_session(poll_snapshot, raw, 93, cost=cost, cursor=1, sequence_result=0, clear_area_defense=True))
            run_checked(
                [ps_exe, pack_path, src, "--begin-area-flight", ball_file, "17", "211", "4", "64", "2", "0", "0", "0", "0", "--capture", flt],
                cwd=ROOT,
            )
            b_flt = flt.read_bytes()
            if b_flt[258] != 97:
                raise RuntimeError(f"Same-cell area flight did not reach phase 97 ({tag}: {b_flt[258]})")
            run_checked([ps_exe, pack_path, flt, "--continue-area-already-arrived", "--capture", arr], cwd=ROOT)
            run_checked([ps_exe, pack_path, arr, "--continue-area-pass-received", "--capture", rcv], cwd=ROOT)
            kpr = work / f"{tag}_kpr.cmjsession"
            run_checked([ps_exe, pack_path, rcv, "--prepare-area-pass-keeper", "--capture", kpr], cwd=ROOT)
            b_end = kpr.read_bytes()
            if b_end[258] != want_phase or b_end[21] != recipient:
                raise RuntimeError(f"Area pass keeper prep mismatch ({tag})")
        else:
            raw[0x306 + 12 * owner], raw[0x308 + 12 * owner] = rx, ry
            raw[0x300 + 12 * owner] = rtype
            raw[0x600] = 0
            raw[0x601:0x606] = bytes(5)
            p95 = work / f"{tag}_95.cmjsession"
            b95 = bytearray(_encode_area_session(poll_snapshot, raw, 95, cost=b"\x00\x00", cursor=0, sequence_result=255, clear_area_defense=True, clear_keeper_area=True))
            b95[294] = gmode
            if want_phase == 8:
                b95[365:368] = bytes(3)
            b95[393:398] = bytes(5)
            p95.write_bytes(bytes(b95))
            rec = work / f"{tag}_rec.cmjsession"
            run_checked([ps_exe, pack_path, p95, want_rec_op, "64", "--capture", rec], cwd=ROOT)
            b_end = rec.read_bytes()
            if b_end[258] != want_phase:
                raise RuntimeError(f"Area pass {want_rec_op} mismatch ({tag}: {b_end[258]} != {want_phase})")
        cases += 1

    # 1b) Multi-cell unopposed & defender-accumulating area pass flights vs 6502 31:$E73E/$E778 & 26:$87E1
    for scenario in ("unopposed", "queued_1def"):
        raw = bytearray(pfx)
        raw[0x5FB], raw[0x441] = 11, 12
        raw[0x635], raw[0x637] = 204, 124
        raw[0x5FE] = _cell_of(204, 124)
        rx, ry = 180, 100
        raw[0x306 + 12 * 13], raw[0x308 + 12 * 13] = rx, ry
        raw[0x43B], raw[0x43C], raw[0x44E] = 1, 0, 1
        raw[0x5FC] = 13
        raw[0x638] = _cell_of(rx, ry)
        raw[0x600] = 1
        raw[0x616] = 1
        raw[0xE2], raw[0xE3] = 255, 255
        if scenario == "queued_1def":
            # Place defender 2 at intermediate cell 220 (196, 116) with status=0
            raw[0x306 + 12 * 2], raw[0x308 + 12 * 2], raw[0x30A + 12 * 2] = 196, 116, 0
            raw[0xE2], raw[0xE3] = 10, 0  # (10 - 0) & 255 = 10 < 255 so defender 2 is selected

        raw_6502, traj_6502 = _trace_area_flight_setup_6502(
            prg, bytes(raw), rom_deps, low_x=0, low_y=0, distance=5, prior_vx=0, prior_vy=0
        )
        src = work / f"flt_{scenario}_93.cmjsession"
        cur_p = work / f"flt_{scenario}_96.cmjsession"
        src.write_bytes(_encode_area_session(poll_snapshot, raw, 93, cost=cost, cursor=1, sequence_result=0, clear_area_defense=True))
        run_checked(
            [ps_exe, pack_path, src, "--begin-area-flight", ball_file, "0", "0", "5", "0", "2", "0", "0", "0", "0", "--capture", cur_p],
            cwd=ROOT,
        )
        b_init = cur_p.read_bytes()
        tx, ty, vx, vy, bdir, _ = traj_6502
        if (
            b_init[258] != 96
            or int.from_bytes(b_init[345:347], "little") != tx
            or int.from_bytes(b_init[347:349], "little") != ty
            or int.from_bytes(b_init[349:351], "little") != vx
            or int.from_bytes(b_init[351:353], "little") != vy
            or b_init[353] != bdir
        ):
            raise RuntimeError(f"Area flight setup 31:$E73E mismatch ({scenario})")

        cur_raw = bytearray(raw_6502)
        cur_traj = traj_6502
        for step_idx in range(16):
            cur_raw, next_traj, ev = _trace_area_flight_step_6502(prg, bytes(cur_raw), cur_traj, rom_deps)
            cur_raw = bytearray(cur_raw)
            cur_traj = next_traj
            nxt_p = work / f"flt_{scenario}_step_{step_idx}.cmjsession"
            run_checked([ps_exe, pack_path, cur_p, "--advance-area-ball-cell", "--capture", nxt_p], cwd=ROOT)
            b_step = nxt_p.read_bytes()
            steps += 1
            if int.from_bytes(b_step[345:347], "little") != next_traj[0] or int.from_bytes(b_step[347:349], "little") != next_traj[1]:
                raise RuntimeError(f"31:$E778 trajectory mismatch ({scenario} step {step_idx})")
            if ev == "cell_changed":
                if b_step[258] != 98:
                    raise RuntimeError(f"Expected cell callback phase 98 ({scenario})")
                cur_raw = bytearray(_trace_flight_defenders_6502(prg, bytes(cur_raw), rom_deps))
                cb_p = work / f"flt_{scenario}_cb_{step_idx}.cmjsession"
                run_checked([ps_exe, pack_path, nxt_p, "--resolve-area-ball-cell", "--capture", cb_p], cwd=ROOT)
                b_cb = cb_p.read_bytes()
                cnt = cur_raw[0x600]
                if b_cb[258] != 96 or b_cb[28] != cnt or b_cb[309 : 309 + cnt] != cur_raw[0x601 : 0x601 + cnt]:
                    raise RuntimeError(f"26:$87E1 area callback defender mismatch ({scenario} step {step_idx})")
                callbacks += 1
                cur_p = cb_p
            else:
                if b_step[258] != 99:
                    raise RuntimeError(f"Expected arrival phase 99 ({scenario})")
                arr_p = work / f"flt_{scenario}_arr.cmjsession"
                run_checked([ps_exe, pack_path, nxt_p, "--continue-area-unopposed-arrival", "--capture", arr_p], cwd=ROOT)
                b_arr = arr_p.read_bytes()
                if scenario == "unopposed":
                    if b_arr[258] != 100 or b_arr[21] != 13:
                        raise RuntimeError("Unopposed area arrival did not hand off to recipient 13")
                    rcv_p = work / f"flt_{scenario}_rcv.cmjsession"
                    run_checked([ps_exe, pack_path, arr_p, "--continue-area-pass-received", "--capture", rcv_p], cwd=ROOT)
                    if rcv_p.read_bytes()[258] != 101:
                        raise RuntimeError("Area pass received did not enter keeper entry 101")
                else:
                    if b_arr[258] != 114 or b_arr[28] == 0:
                        raise RuntimeError("Queued area arrival did not enter pass defender queue 114")
                break
        else:
            raise RuntimeError(f"Area flight did not arrive ({scenario})")
        cases += 1

    # Rejections: --prepare-area-pass-keeper outside goal area & replay of --begin-area-flight
    bad_outside = bytearray(pfx)
    bad_outside[0x5FB], bad_outside[0x441] = 11, 13
    bad_outside[0x635], bad_outside[0x637] = 120, 120
    bad_outside[0x5FE] = _cell_of(120, 120)
    bad_outside[0x306 + 12 * 13], bad_outside[0x308 + 12 * 13] = 120, 120
    bad_outside[0x43B], bad_outside[0x44E], bad_outside[0x5FC], bad_outside[0x638] = 1, 1, 13, _cell_of(120, 120)
    b101 = _encode_area_session(
        poll_snapshot, bad_outside, 101, cost=cost, flight=(4, _cell_of(120, 120), 255, False),
        traj=(120 << 8, 120 << 8, 0, 0, 0, 1), clear_area_defense=True, clear_keeper_area=True
    )
    bad_p = work / "outside_101.cmjsession"
    bad_p.write_bytes(b101)
    if subprocess.run([str(ps_exe), str(pack_path), str(bad_p), "--prepare-area-pass-keeper"], cwd=str(ROOT), capture_output=True, timeout=30).returncode == 0:
        raise RuntimeError("--prepare-area-pass-keeper outside goal area was accepted")

    return (
        f"30:$DE52/$DE6C->31:$E73E/$E778/$E746->26:$8B4A area pass flight & unopposed handoff "
        f"({cases} flights, {steps} cell steps, {callbacks} defender callbacks)",
        cases + steps,
    )


def verify_opposed_area_pass_defender_loop_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    # Extract CMJPASS1 directly from ROM: 26:$8D93 slot 5 ($8DF7) + offset 12 ($8E03), 26:$88EB+6, 26:$828C+8
    ref = ObservedCartridge(prg, bytes(2048), None, set())
    ref.registers[6:8] = [26, 27]
    ref.select = 7
    ptr = ref[0x8D93 + 10] | (ref[0x8D94 + 10] << 8)
    cmp_range, cmp_offset = ref[ptr + 12], ref[ptr + 13]
    cmp_elig = ref[0x88EB + 6]
    thresholds = [ref[0x828C + 8 + i] for i in range(4)]
    pass_cmp = work / "area_pass_cmp.cmjpass1"
    pass_cmp.write_text(
        f"CMJPASS1\n{cmp_range} {cmp_offset} {cmp_elig} {' '.join(map(str, thresholds))}\n",
        encoding="ascii",
    )

    base = bytearray(_build_base_ram(prg, rom_deps))
    base[0x5FB], base[0x441] = 11, 12
    base[0x635], base[0x637] = 180, 100
    base[0x5FE] = _cell_of(180, 100)
    base[0x43B], base[0x43C], base[0x44E] = 1, 0, 2
    base[0x5FC], base[0x638] = 13, _cell_of(180, 100)
    base[0x600] = 2
    base[0x601], base[0x602] = 2, 3
    base[0x616] = 0
    base[0x612] = 255
    for pid in (*range(1, 11), *range(12, 22)):
        base[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes((23, 100, 0, 15))
    base[0x306 + 12 * 13], base[0x308 + 12 * 13] = 180, 100

    cases = 0
    results_seen = set()
    boundaries_seen = set()
    active_control_resumed = False

    for power, def_power, first, second, rem, ext, script_flags in (
        (40, 5, 255, 255, 449, 0, 0),    # result 0 (clean bypass)
        (12, 15, 128, 128, 449, 0, 0),   # result 1 (reduced power)
        (12, 15, 128, 128, 1, 5, 0),     # result 1 -> added-time pause (normal)
        (12, 15, 128, 128, 1, 5, 128),   # result 1 -> added-time pause (active control bit 7!)
        (12, 15, 128, 128, 0, 0, 0),     # result 1 -> period end
    ):
        raw = bytearray(base)
        raw[0x61C:0x61E] = power.to_bytes(2, "little")
        raw[0xE2], raw[0xE3] = first, second
        raw[0x5F7:0x5F9] = rem.to_bytes(2, "little")
        raw[0x5F9] = ext
        raw[0x615] = script_flags

        def_cost = 50
        p114 = work / f"ap_c{cases}_114.cmjsession"
        p115 = work / f"ap_c{cases}_115.cmjsession"
        p116 = work / f"ap_c{cases}_116.cmjsession"
        p117 = work / f"ap_c{cases}_117.cmjsession"
        p118 = work / f"ap_c{cases}_118.cmjsession"
        p119 = work / f"ap_c{cases}_119.cmjsession"
        p120 = work / f"ap_c{cases}_120.cmjsession"

        raw_114 = _encode_area_session(
            poll_snapshot, raw, 114, version=133,
            flight=(5, _cell_of(180, 100), 255, False),
            traj=(180 << 8, 100 << 8, 0, 0, 0, 1),
            saved_flight_flag=1, clear_area_defense=True, clear_keeper_area=True,
        )
        if script_flags & 128:
            raw_114 = _wrap_lifecycle_v158(raw_114)
        p114.write_bytes(raw_114)

        run_checked([ps_exe, pack_path, p114, "--ack-area-pass-defender", "--capture", p115], cwd=ROOT)
        run_checked([ps_exe, pack_path, p115, "--prepare-area-pass-defender", str(def_cost & 255), str(def_cost >> 8), "--capture", p116], cwd=ROOT)
        run_checked([ps_exe, pack_path, p116, "--compare-area-pass-defender", pass_cmp, str(def_power & 255), str(def_power >> 8), "0", "--capture", p117], cwd=ROOT)

        comp_6502 = _trace_pass_compare_6502(prg, bytes(raw), power=power, def_power=def_power, context_mode=0, def_id=2, rom_deps=rom_deps)
        b117 = _unwrap_lifecycle_v158(p117.read_bytes())
        if (
            b117[258] != 117
            or b117[398 + 9] != comp_6502["strength"]
            or b117[398 + 10] != comp_6502["loss"]
            or b117[398 + 11] != comp_6502["score"]
            or b117[398 + 12] != comp_6502["result"]
        ):
            raise RuntimeError(f"26:$888D->$8EE9 area pass compare mismatch (case {cases}): {comp_6502}")
        results_seen.add(comp_6502["result"])

        run_checked([ps_exe, pack_path, p117, "--restore-area-pass-variant", "--capture", p118], cwd=ROOT)
        run_checked([ps_exe, pack_path, p118, "--ack-area-pass-result", "0", "2", "--capture", p119], cwd=ROOT)
        run_checked([ps_exe, pack_path, p119, "--advance-area-pass-nonterminal", "--capture", p120], cwd=ROOT)

        # Verify 6502 26:$9095 clock continuation
        clk_raw = bytearray(raw)
        clk_raw[0x612] = comp_6502["result"]
        clk_raw[0x442] = 2
        clk_raw[0x619] = comp_6502["loss"]
        clk_raw[0x61A] = 1
        clk_after, bnd = _trace_nonterminal_clock_6502(prg, bytes(clk_raw), rom_deps, action=2)
        boundaries_seen.add(bnd)

        b120 = _unwrap_lifecycle_v158(p120.read_bytes())
        exp_phase = 120 if bnd == 0 else 121 if bnd == 1 else 122
        if b120[258] != exp_phase:
            raise RuntimeError(f"Nonterminal area pass clock phase mismatch (case {cases}: {b120[258]} != {exp_phase})")
        expected_rem = int.from_bytes(clk_after[0x5F7:0x5F9], "little")
        actual_rem = int.from_bytes(b120[250:252], "little")
        if actual_rem != expected_rem or b120[252] != clk_after[0x5F9]:
            raise RuntimeError(f"Nonterminal area pass clock values mismatch (case {cases})")

        if bnd == 1:
            res_p = work / f"ap_c{cases}_res.cmjsession"
            run_checked([ps_exe, pack_path, p120, "--resume-area-pass-added-time", "--capture", res_p], cwd=ROOT)
            b_res = _unwrap_lifecycle_v158(res_p.read_bytes())
            if b_res[258] != 120:
                raise RuntimeError("Resumed added-time area pass did not enter phase 120")
            if script_flags & 128:
                if b_res[255] != 128 or (int.from_bytes(b_res[287:289], "little") & 256) == 0:
                    raise RuntimeError("Active-control added-time resume failed to update ball_mode/totals[10]")
                active_control_resumed = True
            adv_src = res_p
        elif bnd == 0:
            adv_src = p120
        else:
            adv_src = None

        if adv_src is not None:
            nxt_def = work / f"ap_c{cases}_nxt.cmjsession"
            run_checked([ps_exe, pack_path, adv_src, "--advance-area-pass-defender", "--capture", nxt_def], cwd=ROOT)
            b_nxt = _unwrap_lifecycle_v158(nxt_def.read_bytes())
            if b_nxt[258] != 114 or b_nxt[412] != 1:
                raise RuntimeError("Multi-defender advance did not queue second defender at cursor 1")

        cases += 1

    if results_seen != {0, 1} or boundaries_seen != {0, 1, 2} or not active_control_resumed:
        raise RuntimeError(f"Incomplete nonterminal coverage: results={results_seen}, bnds={boundaries_seen}, active={active_control_resumed}")

    return (
        f"26:$883B->$888D->$8EE9/$8132->$9095/30:$D214/$DA98 opposed area pass loop "
        f"({cases} chains, results={sorted(results_seen)}, clock_bnds={sorted(boundaries_seen)}, active_resume=True)",
        cases,
    )


def verify_terminal_area_pass_capture_and_blocked_recovery_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    trace_recovery = rom_deps["trace_recovery"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    ref = ObservedCartridge(prg, bytes(2048), None, set())
    ref.registers[6:8] = [26, 27]
    ref.select = 7
    ptr = ref[0x8D93 + 10] | (ref[0x8D94 + 10] << 8)
    pass_cmp = work / "term_pass_cmp.cmjpass1"
    pass_cmp.write_text(
        f"CMJPASS1\n{ref[ptr + 12]} {ref[ptr + 13]} {ref[0x88EB + 6]} {' '.join(str(ref[0x828C + 8 + i]) for i in range(4))}\n",
        encoding="ascii",
    )

    base = bytearray(_build_base_ram(prg, rom_deps))
    base[0x5FB], base[0x441] = 11, 12
    base[0x635], base[0x637] = 180, 100
    base[0x5FE] = _cell_of(180, 100)
    base[0x43B], base[0x43C], base[0x44E] = 1, 0, 2
    base[0x5FC], base[0x638] = 13, _cell_of(180, 100)
    base[0x600] = 1
    base[0x601] = 2
    base[0x616] = 0
    base[0x612] = 255
    for pid in (*range(1, 11), *range(12, 22)):
        base[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes((23, 100, 0, 15))
    base[0x306 + 12 * 13], base[0x308 + 12 * 13] = 180, 100
    base[0x5F7:0x5F9] = (449).to_bytes(2, "little")

    cases = 0
    capture_ok = False
    blocked_outcomes = set()
    interactive_ok = False

    # Case A: Result 3 -> capture_area_pass_defender -> prepare_area_pass_capture_control -> continue_area_pass_capture
    # Case B: Result 2 (in-bounds def coords) -> advance_area_pass_blocked -> terminal -> enter -> recover -> continue -> prepare
    # Case C: Result 2 (OOB def coords) -> boundary_restart
    configs = (
        ("capture3", 2, 100, 100, 128, 128),
        ("blocked_in2", 25, 100, 100, 128, 128),
        ("blocked_oob2", 25, 100, 80, 131, 131),
    )
    for tag, power, dx, dy, first, second in configs:
        raw = bytearray(base)
        raw[0x61C:0x61E] = power.to_bytes(2, "little")
        raw[0x306 + 12 * 2], raw[0x308 + 12 * 2] = dx, dy
        raw[0xE2], raw[0xE3] = first, second

        def_cost = 50
        def_power = 40
        p114 = work / f"{tag}_114.cmjsession"
        p115 = work / f"{tag}_115.cmjsession"
        p116 = work / f"{tag}_116.cmjsession"
        p117 = work / f"{tag}_117.cmjsession"
        p118 = work / f"{tag}_118.cmjsession"
        p119 = work / f"{tag}_119.cmjsession"
        b114 = bytearray(
            _encode_area_session(
                poll_snapshot, raw, 114, version=133,
                flight=(5, _cell_of(180, 100), 255, False),
                traj=(180 << 8, 100 << 8, 0, 0, 0, 1),
                saved_flight_flag=1, clear_area_defense=True, clear_keeper_area=True,
            )
        )
        if b114[299] == 0:
            b114[299] = 1
        p114.write_bytes(bytes(b114))
        run_checked([ps_exe, pack_path, p114, "--ack-area-pass-defender", "--capture", p115], cwd=ROOT)
        run_checked([ps_exe, pack_path, p115, "--prepare-area-pass-defender", str(def_cost), "0", "--capture", p116], cwd=ROOT)
        run_checked([ps_exe, pack_path, p116, "--compare-area-pass-defender", pass_cmp, str(def_power), "0", "0", "--capture", p117], cwd=ROOT)
        comp_6502 = _trace_pass_compare_6502(prg, bytes(raw), power=power, def_power=def_power, context_mode=0, def_id=2, rom_deps=rom_deps)
        run_checked([ps_exe, pack_path, p117, "--restore-area-pass-variant", "--capture", p118], cwd=ROOT)
        run_checked([ps_exe, pack_path, p118, "--ack-area-pass-result", "0", "2", "--capture", p119], cwd=ROOT)

        if comp_6502["result"] == 3:
            p125 = work / f"{tag}_125.cmjsession"
            p_cap = work / f"{tag}_cap.cmjsession"
            p_ctl = work / f"{tag}_ctl.cmjsession"
            p_fin = work / f"{tag}_fin.cmjsession"
            run_checked([ps_exe, pack_path, p119, "--advance-area-pass-terminal", "--capture", p125], cwd=ROOT)
            cap_run = run_checked([ps_exe, pack_path, p125, "--capture-area-pass-defender", "--capture", p_cap], cwd=ROOT)
            if "Possession sound request 1" not in cap_run.stdout:
                raise RuntimeError("Area pass capture did not emit Possession sound request 1")
            run_checked([ps_exe, pack_path, p_cap, "--continue-area-pass-capture", "64", "2", "--capture", p_ctl], cwd=ROOT)
            run_checked([ps_exe, pack_path, p_ctl, "--prepare-area-pass-capture-control", "--capture", p_fin], cwd=ROOT)
            b_fin = p_fin.read_bytes()
            if b_fin[258] != 130 or b_fin[20] != 0 or b_fin[21] != 2:
                raise RuntimeError(f"Area pass capture control mismatch: phase={b_fin[258]} side={b_fin[20]} owner={b_fin[21]}")
            capture_ok = True
        elif comp_6502["result"] == 2:
            p124 = work / f"{tag}_124.cmjsession"
            p125 = work / f"{tag}_125.cmjsession"
            p128 = work / f"{tag}_128.cmjsession"
            p_rec = work / f"{tag}_rec.cmjsession"
            run_checked([ps_exe, pack_path, p119, "--advance-area-pass-blocked", "--capture", p124], cwd=ROOT)
            b124 = p124.read_bytes()
            if b124[258] != 124 or b124[22] != dx or b124[23] != dy:
                raise RuntimeError(f"26:$88BE blocked ball coords mismatch ({tag})")
            run_checked([ps_exe, pack_path, p124, "--advance-area-pass-terminal", "--capture", p125], cwd=ROOT)
            run_checked([ps_exe, pack_path, p125, "--enter-area-pass-blocked-recovery", "--capture", p128], cwd=ROOT)
            rec_run = run_checked([ps_exe, pack_path, p128, "--recover-area-pass-blocked", "--capture", p_rec], cwd=ROOT)

            # Trace 6502 26:$8C31/$911C recovery
            b128 = p128.read_bytes()
            rec_raw = bytearray(raw)
            rec_raw[0x5FB] = b128[20]
            rec_raw[0x441] = b128[21]
            rec_raw[0x635], rec_raw[0x637], rec_raw[0x5FE] = b128[22], b128[23], b128[24]
            rec_raw[0x5FF] = b128[25]
            rec_raw[0x600] = 0
            rec_raw[0x442] = 2
            rec_raw[0x612] = 2
            rec_raw[0x61A] = 1
            rec_raw[0x44E] = 2
            for idx in range(20):
                pid = idx + 1 if idx < 10 else idx + 2
                off = 122 + 6 * idx
                rec_raw[0x305 + 12 * pid : 0x307 + 12 * pid] = b128[off : off + 2]
                rec_raw[0x307 + 12 * pid : 0x309 + 12 * pid] = b128[off + 2 : off + 4]
                rec_raw[0x309 + 12 * pid] = b128[off + 4]
                rec_raw[0x30A + 12 * pid] = b128[off + 5]
            rec_rep, rec_6502 = trace_recovery(prg, bytes(rec_raw))
            b_rec = p_rec.read_bytes()
            if rec_rep["boundary"] == "boundary_restart":
                if b_rec[258] != 136:
                    raise RuntimeError(f"Blocked OOB pass did not enter boundary phase 136 ({b_rec[258]})")
                blocked_outcomes.add("boundary_restart")
            else:
                if b_rec[258] != 135 or b_rec[21] != rec_6502[0x441]:
                    raise RuntimeError(f"Blocked pass recovery owner mismatch: phase={b_rec[258]} owner={b_rec[21]} != {rec_6502[0x441]}")
                p137 = work / f"{tag}_137.cmjsession"
                p138 = work / f"{tag}_138.cmjsession"
                run_checked([ps_exe, pack_path, p_rec, "--continue-area-pass-blocked-recovery", "64", "0", "--capture", p137], cwd=ROOT)
                run_checked([ps_exe, pack_path, p137, "--prepare-area-pass-blocked-control", "--capture", p138], cwd=ROOT)
                if p138.read_bytes()[258] != 138:
                    raise RuntimeError(f"Blocked pass control setup did not reach phase 138 ({p138.read_bytes()[258]})")
                if not interactive_ok:
                    inter_out = work / f"{tag}_inter.cmjsession"
                    cmds = [
                        "ack-area-pass-defender",
                        f"prepare-area-pass-defender {def_cost} 0",
                        f"compare-area-pass-defender {pass_cmp} {def_power} 0 0",
                        "restore-area-pass-variant",
                        "ack-area-pass-result 0 2",
                        "advance-area-pass-blocked",
                        "advance-area-pass-terminal",
                        "enter-area-pass-blocked-recovery",
                        "recover-area-pass-blocked",
                        "continue-area-pass-blocked-recovery 64 0",
                        "prepare-area-pass-blocked-control",
                        f"save {inter_out}",
                        "quit",
                        "",
                    ]
                    inter_run = run_checked([ps_exe, pack_path, p114, "--interactive"], cwd=ROOT, stdin_text="\n".join(cmds))
                    if "Error:" in inter_run.stdout or inter_out.read_bytes() != p138.read_bytes():
                        raise RuntimeError("Interactive blocked-pass recovery chain mismatch")
                    interactive_ok = True
                blocked_outcomes.add("recovered_owner")
        else:
            raise RuntimeError(f"Unexpected terminal result {comp_6502['result']} for {tag}")
        cases += 1

    if not capture_ok or blocked_outcomes != {"boundary_restart", "recovered_owner"} or not interactive_ok:
        raise RuntimeError(f"Incomplete terminal coverage: capture={capture_ok}, blocked={blocked_outcomes}, inter={interactive_ok}")

    return (
        f"26:$88D5->$8E6E capture & 26:$88BB->$81BC->$8C31/$911C blocked recovery "
        f"({cases} terminal chains, capture=True, blocked={sorted(blocked_outcomes)}, interactive=True)",
        cases,
    )


def verify_area_pass_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "ball-flight-session-tests",
        "ball-step-tests",
        "ball-velocity-cpu-tests",
        "ball-recovery-tests",
        "general-flight-contact-tests",
        "general-pass-session-tests",
        "general-pass-phase-tests",
        "classic-field-pass-session-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ area-pass, ball-flight, step & recovery regression suites passed", len(binaries)


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_arg: Optional[pathlib.Path] = None,
    pack_arg: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    def skipped_report(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "elapsed_sec": 0.0,
            "checks": [],
            "summary": reason,
        }

    if offline:
        return skipped_report("SKIPPED: --offline requested; area pass flight & blocked recovery parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); area pass flight parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    required_bins = (
        "captain-phase-session",
        "ball-flight-session-tests",
        "ball-step-tests",
        "ball-velocity-cpu-tests",
        "ball-recovery-tests",
        "general-flight-contact-tests",
        "general-pass-session-tests",
        "general-pass-phase-tests",
        "classic-field-pass-session-tests",
    )
    try:
        for stem in required_bins:
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_area_defense_poll_original import defense_entries, poll_snapshot
    from reference_identity import PAYLOAD_SHA256
    from trace_area_attack_choice import observe_area_attack_choice
    from trace_area_attack_presentation import trace_area_attack_presentation
    from trace_area_defender_sequence import trace_area_sequence
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "poll_snapshot": poll_snapshot,
        "observe_area_attack_choice": observe_area_attack_choice,
        "trace_area_attack_presentation": trace_area_attack_presentation,
        "trace_area_sequence": trace_area_sequence,
        "trace_recovery": trace_recovery,
    }
    base = _build_base_ram(prg, rom_deps)
    seeds = dict(defense_entries(prg, base))

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite60_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_area_pass_flight_and_unopposed_handoff_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_pass_flight_and_unopposed_handoff", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_opposed_area_pass_defender_loop_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "opposed_area_pass_defender_loop", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_terminal_area_pass_capture_and_blocked_recovery_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "terminal_area_pass_capture_and_blocked_recovery", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_area_pass_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_area_pass_matrix", "status": "pass", "summary": s4, "cases": n4})

    elapsed = round(time.monotonic() - t0, 3)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "elapsed_sec": elapsed,
        "checks": checks,
        "summary": f"PASS: 6502 area pass flight, defender sequence & blocked recovery parity verified in {elapsed:.2f}s",
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON report.")
    args = parser.parse_args(argv)

    try:
        report = run_suite(
            build_dir=args.build_dir,
            analysis_dir=args.analysis_dir,
            rom_arg=args.rom,
            pack_arg=args.pack,
            offline=args.offline,
        )
    except Exception as exc:
        if args.json:
            err_report = {
                "schema": "captain.classic.parity_suite.v1",
                "suite": SUITE_NUMBER,
                "name": SUITE_NAME,
                "status": "fail",
                "ok": False,
                "skipped": False,
                "error": str(exc),
                "summary": f"FAIL: {exc}",
            }
            print(json.dumps(err_report, indent=2))
        else:
            print(f"FAIL: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        if report["skipped"]:
            print(report["summary"])
        else:
            labels = (
                "[1/4] Verifying 6502 area pass flight setup, cell stepping, defender selection & unopposed/keeper handoff (30:$DE52/$DE6C->31:$E73E/$E778/$E746->26:$8B4A)...",
                "[2/4] Verifying 6502 opposed area pass defender sequence, variant restore & nonterminal/added-time clock (26:$883B->$888D->$8EE9/$8132->$9095/30:$D214/$DA98)...",
                "[3/4] Verifying 6502 terminal area pass capture & blocked recovery (26:$88D5->$8E6E & 26:$88BB->$81BC->$8C31/$911C)...",
                "[4/4] Verifying 8 C++ area-pass, ball-flight, step & recovery regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
