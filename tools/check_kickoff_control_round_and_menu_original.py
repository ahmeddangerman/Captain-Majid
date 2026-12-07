#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 54):
Kickoff formation, receiver selection, ball placement & handoff (`26:$DAE9->$DAF5`,
`26:$DAF5->$DB0B`, `26:$DB0B->$DB0E`, `26:$DB13->$DB1E`), kickoff control setup/polling/
clock & idle field round (`30:$E0DF->$E145`, `30:$E14A`, `31:$E1E7`, `31:$E2C6..$E3C9`),
and kickoff action menu opening, input polling & basic shot prep (`30:$D2F0..$D340`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$DAE9->$DB1E` post-goal kickoff formation placement, receiver
        selection (`0xDC82..0xDC86`), interior/boundary ball placement (`$E6EC`), and
        post-display kickoff handoff across `side in (0, 11)`, formation pairs, RNG
        samples, receiver slots & old_control bytes vs `captain-phase-session`.
  [2/4] 6502 Bank 30 `$E0DF->$E145` control setup, `$E14A` control polling across
        timers/cells/inputs, Bank 31 `$E1E7` control clock/stamina tick, and `$E2C6`
        22-poll idle kickoff field round vs `captain-phase-session`.
  [3/4] 6502 Bank 30 `$D2F0..$D340` kickoff action menu opening (direct & late-round),
        combined/staged `--menu-input` polling, `--prepare-basic-shot`, and atomic
        replay/invalid rejections vs `captain-phase-session`.
  [4/4] 7 C++ kickoff-formation, kickoff-selection, kickoff-session, control-travel &
        control/ball-history regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
import os
import pathlib
import random
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 54
SUITE_NAME = "kickoff_control_round_and_menu"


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


def _to_v130(data: bytes) -> bytes:
    buf = bytearray(data)
    if len(buf) < 413:
        buf.extend(bytes(413 - len(buf)))
    buf[10] = 130
    if len(buf) == 413:
        buf.append(255)
    else:
        buf[413] = 255
    return bytes(buf[:414])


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
            for ident in range(22):
                ram[0x300 + 12 * ident] = 1
                ram[0x301 + 12 * ident] = 100
                ram[0x302 + 12 * ident] = 1
            ram[0x300] = 33
            ram[0x384] = 82
            ram[0x5F7:0x5F9] = (100).to_bytes(2, "little")
            return bytes(ram)
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def _formation_snapshot(post_save_checkpoint: Any, ram: bytes, phase: int) -> bytes:
    data = bytearray(post_save_checkpoint(ram, phase))
    data[361:365] = bytes([1, ram[0x28], ram[0x29], ram[0x629]])
    if phase == 61:
        data[365:368] = bytes([1, ram[0x308], ram[0x38C]])
    return _to_v130(bytes(data))


def _control_snapshot(post_save_checkpoint: Any, ram: bytes, phase: int) -> bytes:
    data = bytearray(post_save_checkpoint(ram, phase))
    data[361:365] = bytes([1, ram[0x28], ram[0x29], ram[0x629]])
    data[365:368] = bytes([1, ram[0x308], ram[0x38C]])
    if phase == 64:
        data[368:370] = bytes([1, ram[0x5FC]])
    return _to_v130(bytes(data))


def verify_kickoff_formation_receiver_ball_handoff_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int, List[Tuple[int, int, int, bytearray, pathlib.Path]]]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    post_save_checkpoint = rom_deps["post_save_checkpoint"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    rommem = ObservedCartridge(prg, bytes(2048), None, set())
    rommem.registers[6:8] = [26, 27]
    cells = [rommem[x] for x in range(0xDC87, 0xDCDF)]
    rec_table = [rommem[x] for x in range(0xDC82, 0xDC87)]
    kick_file = work / "kickoff_formation.cmjkick"
    kick_file.write_text("CMJKICKFORMATION1\n" + " ".join(map(str, cells)) + "\n", encoding="utf-8")

    rng = random.Random(0x5401DC07)
    formation_cases = 0
    receiver_cases = 0
    ball_cases = 0
    handoff_cases = 0
    phase64_seeds: List[Tuple[int, int, int, bytearray, pathlib.Path]] = []

    formations = ((0, 0), (1, 2), (2, 3), (3, 1))
    ball_points = [(48, 80), (207, 175), (48, 175), (207, 80), (55, 87), (56, 88)]
    ball_points += [(rng.randrange(48, 208), rng.randrange(80, 176)) for _ in range(10)]

    for side in (0, 11):
        owner = 12 if side == 0 else 1
        for left_fmt, right_fmt in formations:
            ram = bytearray(base)
            for slot in range(22):
                rec = 0x300 + slot * 12
                ram[rec + 5 : rec + 9] = bytes(rng.randrange(256) for _ in range(4))
            for addr, val in (
                (0x5FB, side),
                (0x441, owner),
                (0x43B, 0),
                (0x5FF, 0),
                (0x62D, 0),
                (0x600, 1),
                (0x601, side),
                (0x442, side),
                (0x305, 0),
                (0x307, 0),
                (0x30A, 0),
                (0x389, 0),
                (0x38B, 0),
                (0x38E, 0),
                (0x28, 3),
                (0x29, 2),
                (0x629, 4),
                (0x635, 204),
                (0x637, 124),
                (0x5FE, 233),
                (0x2C, left_fmt),
                (0x2E, right_fmt),
                (0xE2, 2),
            ):
                ram[addr] = val
            ram[0x602:0x606] = bytes(4)

            s60_path = work / f"k60_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
            s60_path.write_bytes(_formation_snapshot(post_save_checkpoint, bytes(ram), 60))

            m_form = ObservedCartridge(prg, bytes(ram), None, set())
            m_form.registers[6:8] = [26, 27]
            c_form = MPU(memory=m_form)
            c_form.pc, c_form.sp, c_form.p = 0xDAE9, 0xFD, c_form.UNUSED
            for _ in range(20000):
                if c_form.pc == 0xDAF5:
                    break
                c_form.step()
            else:
                raise RuntimeError("Bank 26 $DAE9->$DAF5 exceeded instruction limit")

            s61_path = work / f"k61_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
            run_checked(
                [ps_exe, pack_path, s60_path, "--prepare-kickoff-formation", kick_file, str(side), "--capture", s61_path],
                cwd=ROOT,
            )
            ram61 = bytearray(m_form.ram[:2048])
            if s61_path.read_bytes() != _formation_snapshot(post_save_checkpoint, bytes(ram61), 61):
                raise RuntimeError(f"Kickoff formation mismatch (side={side}, l={left_fmt}, r={right_fmt})")
            formation_cases += 1

            if formation_cases == 1:
                replay = subprocess.run(
                    [str(ps_exe), str(pack_path), str(s61_path), "--prepare-kickoff-formation", str(kick_file), str(side)],
                    cwd=str(ROOT),
                    capture_output=True,
                    timeout=30,
                )
                if replay.returncode == 0:
                    raise RuntimeError("Replayed --prepare-kickoff-formation unexpectedly succeeded")
                inter_path = work / "k61_interactive.cmjsession"
                inter_run = run_checked(
                    [ps_exe, pack_path, s60_path, "--interactive"],
                    cwd=ROOT,
                    stdin_text=f"prepare-kickoff-formation {json.dumps(str(kick_file))} {side}\nsave {inter_path}\nquit\n",
                )
                if "Error:" in inter_run.stdout or inter_path.read_bytes() != s61_path.read_bytes():
                    raise RuntimeError("Interactive prepare-kickoff-formation mismatch")

            # Receiver selection (26:$DAF5->$DB0B) across RNG samples
            rnd_samples = (0, 1, 2, 127, 255) if (left_fmt, right_fmt) == (0, 0) else (2,)
            saved61 = bytearray(s61_path.read_bytes())
            for r_val in rnd_samples:
                m_rec = ObservedCartridge(prg, bytes(ram61), None, set())
                m_rec.registers[6:8] = [26, 27]
                m_rec[0x5FB] = side
                m_rec[0xE2] = r_val
                c_rec = MPU(memory=m_rec)
                c_rec.pc, c_rec.sp, c_rec.p = 0xDAF5, 0xFD, c_rec.UNUSED
                for _ in range(100):
                    if c_rec.pc == 0xDB0B:
                        break
                    c_rec.step()
                else:
                    raise RuntimeError("Bank 26 $DAF5->$DB0B exceeded instruction limit")

                s62_path = work / f"k62_s{side}_l{left_fmt}_r{right_fmt}_rnd{r_val}.cmjsession"
                run_checked(
                    [ps_exe, pack_path, s61_path, "--prepare-kickoff-receiver", str(r_val), *map(str, rec_table), "--capture", s62_path],
                    cwd=ROOT,
                )
                exp62 = bytearray(saved61)
                exp62[258] = 62
                exp62[368:370] = bytes([1, m_rec[0x5FC]])
                if s62_path.read_bytes() != bytes(exp62):
                    raise RuntimeError(f"Kickoff receiver mismatch (side={side}, r={r_val})")
                receiver_cases += 1

                if r_val == 2 and (left_fmt, right_fmt) == (0, 0):
                    # Ball placement (26:$DB0B->$DB0E / $E6EC)
                    motion_off = 122 + (7 if side == 0 else 17) * 6
                    for idx_pt, (bx, by) in enumerate(ball_points):
                        src62_bytes = bytearray(exp62)
                        fx, fy = rng.randrange(256), rng.randrange(256)
                        src62_bytes[motion_off : motion_off + 4] = bytes([fx, bx, fy, by])
                        b_in = work / f"k62_ball_s{side}_{idx_pt}.cmjsession"
                        b_in.write_bytes(bytes(src62_bytes))

                        ram_ball = bytearray(2048)
                        ram_ball[0x441] = side + 8
                        rec_b = 0x300 + 12 * (side + 8)
                        ram_ball[rec_b + 5 : rec_b + 9] = src62_bytes[motion_off : motion_off + 4]
                        ram_ball[0x634], ram_ball[0x636] = 0x91, 0x72
                        m_b = ObservedCartridge(prg, ram_ball, None, set())
                        m_b.registers[6:8] = [26, 27]
                        c_b = MPU(memory=m_b)
                        c_b.pc, c_b.sp, c_b.p = 0xDB0B, 0xFD, c_b.UNUSED
                        for _ in range(500):
                            if c_b.pc == 0xDB0E:
                                break
                            c_b.step()
                        else:
                            raise RuntimeError("Bank 26 $DB0B->$DB0E exceeded instruction limit")
                        if m_b[0x634] != 0x91 or m_b[0x636] != 0x72:
                            raise RuntimeError("Original $DB0B unexpectedly mutated fractional ball bytes")

                        b_out = work / f"k63_ball_s{side}_{idx_pt}.cmjsession"
                        run_checked([ps_exe, pack_path, b_in, "--prepare-kickoff-ball", "--capture", b_out], cwd=ROOT)
                        exp63 = bytearray(src62_bytes)
                        exp63[22:25] = bytes([m_b[0x635], m_b[0x637], m_b[0x5FE]])
                        exp63[258] = 63
                        if b_out.read_bytes() != bytes(exp63):
                            raise RuntimeError(f"Kickoff ball mismatch (side={side}, bx={bx}, by={by})")
                        ball_cases += 1

                    # Handoff (26:$DB13->$DB1E) across slots and old_control values
                    s63_default = work / f"k63_ball_s{side}_0.cmjsession"
                    base63 = bytearray(s63_default.read_bytes())
                    for r_slot in (5, 6, 7, 9, 10):
                        for old_ctrl in (0, 1, 10, 255):
                            h_in_bytes = bytearray(base63)
                            h_in_bytes[369] = side + r_slot
                            h_in_bytes[299] = old_ctrl
                            h_in = work / f"k63_hand_s{side}_p{r_slot}_c{old_ctrl}.cmjsession"
                            h_in.write_bytes(bytes(h_in_bytes))

                            ram_h = bytearray(2048)
                            ram_h[0x5FC], ram_h[0x5FD], ram_h[0x441] = side + r_slot, old_ctrl, side + 8
                            m_h = ObservedCartridge(prg, ram_h, None, set())
                            m_h.registers[6:8] = [26, 27]
                            c_h = MPU(memory=m_h)
                            c_h.pc, c_h.p = 0xDB13, c_h.UNUSED
                            for _ in range(30):
                                if c_h.pc == 0xDB1E:
                                    break
                                c_h.step()
                            else:
                                raise RuntimeError("Bank 26 $DB13->$DB1E exceeded instruction limit")

                            h_out = work / f"k64_hand_s{side}_p{r_slot}_c{old_ctrl}.cmjsession"
                            run_checked([ps_exe, pack_path, h_in, "--continue-prepared-kickoff", "--capture", h_out], cwd=ROOT)
                            exp64 = bytearray(h_in_bytes)
                            exp64[21], exp64[299], exp64[258] = m_h[0x441], m_h[0x5FD], 64
                            if h_out.read_bytes() != bytes(exp64):
                                raise RuntimeError(f"Kickoff handoff mismatch (side={side}, slot={r_slot}, old={old_ctrl})")
                            handoff_cases += 1

            # Also build full RAM + phase64 snapshot for Stage [2/4] & [3/4]
            m_full = ObservedCartridge(prg, bytes(ram), None, set())
            m_full.registers[6:8] = [26, 27]
            c_full = MPU(memory=m_full)
            c_full.pc, c_full.sp, c_full.p = 0xDAE9, 0xFD, c_full.UNUSED
            for _ in range(20000):
                if c_full.pc == 0xDB0E:
                    break
                c_full.step()
            else:
                raise RuntimeError("Full kickoff $DAE9->$DB0E exceeded instruction limit")
            c_full.pc = 0xDB13
            for _ in range(50):
                if c_full.pc == 0xDB1E:
                    break
                c_full.step()
            else:
                raise RuntimeError("Full kickoff $DB13->$DB1E exceeded instruction limit")
            ram64 = bytearray(m_full.ram[:2048])
            p64_path = work / f"k64_full_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
            p64_path.write_bytes(_control_snapshot(post_save_checkpoint, bytes(ram64), 64))
            phase64_seeds.append((side, left_fmt, right_fmt, ram64, p64_path))

    if not (formation_cases and receiver_cases and ball_cases and handoff_cases):
        raise RuntimeError(
            f"Incomplete kickoff coverage: f={formation_cases}, r={receiver_cases}, b={ball_cases}, h={handoff_cases}"
        )
    total = formation_cases + receiver_cases + ball_cases + handoff_cases
    summary = (
        f"26:$DAE9->$DB1E kickoff chain ({total} cases: formation={formation_cases}, "
        f"receiver={receiver_cases}, ball={ball_cases}, handoff={handoff_cases})"
    )
    return summary, total, phase64_seeds


def verify_kickoff_control_poll_clock_and_round_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
    phase64_seeds: List[Tuple[int, int, int, bytearray, pathlib.Path]],
) -> Tuple[str, int, List[Tuple[int, int, int, bytearray, pathlib.Path]]]:
    post_save_checkpoint = rom_deps["post_save_checkpoint"]
    trace_recovery = rom_deps["trace_recovery"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    setup_cases = 0
    poll_cases = 0
    clock_cases = 0
    round_cases = 0
    ready_seeds: List[Tuple[int, int, int, bytearray, pathlib.Path]] = []

    boundaries = {
        "control_poll_wait": 9,
        "control_clock_pending": 10,
        "action_menu_pending": 11,
        "ai_cell_decision": 12,
    }
    poll_inputs = (
        (0, 0), (1, 0), (2, 0), (4, 0), (8, 0),
        (64, 0), (0, 64), (0, 128), (0, 192), (9, 128),
    )

    for side, left_fmt, right_fmt, ram64, p64_path in phase64_seeds:
        rep_setup, ram9 = trace_recovery(prg, bytes(ram64), prepare_control=True)
        if rep_setup["boundary"] != "player_control_ready":
            raise RuntimeError(f"Expected player_control_ready, got {rep_setup['boundary']}")
        p9_path = work / f"ctrl_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
        run_checked([ps_exe, pack_path, p64_path, "--setup-control", "--capture", p9_path], cwd=ROOT)
        if p9_path.read_bytes() != _control_snapshot(post_save_checkpoint, bytes(ram9), 9):
            raise RuntimeError(f"Control setup mismatch (side={side}, l={left_fmt}, r={right_fmt})")
        setup_cases += 1
        ready_seeds.append((side, left_fmt, right_fmt, bytearray(ram9), p9_path))

        # Control poll matrix on (0,0) formation per side
        if (left_fmt, right_fmt) == (0, 0):
            for timer, changed_cell in ((0, False), (0, True), (1, False), (10, False)):
                for held, pressed in poll_inputs:
                    r_poll_in = bytearray(ram9)
                    r_poll_in[0x614] = timer
                    if changed_cell and side == 11:
                        r_poll_in[0x617] = 255
                    rep_p, ram_p = trace_recovery(prg, bytes(r_poll_in), control_input=(held, pressed))
                    if rep_p["boundary"] not in boundaries:
                        raise RuntimeError(f"Unexpected control poll boundary: {rep_p['boundary']}")
                    ph_p = boundaries[rep_p["boundary"]]
                    p_in_file = work / f"poll_in_s{side}_t{timer}_c{int(changed_cell)}_h{held}_p{pressed}.cmjsession"
                    p_out_file = work / f"poll_out_s{side}_t{timer}_c{int(changed_cell)}_h{held}_p{pressed}.cmjsession"
                    p_in_file.write_bytes(_control_snapshot(post_save_checkpoint, bytes(r_poll_in), 9))
                    run_checked([ps_exe, pack_path, p_in_file, "--poll-control", str(held), str(pressed), "--capture", p_out_file], cwd=ROOT)
                    if p_out_file.read_bytes() != _control_snapshot(post_save_checkpoint, bytes(ram_p), ph_p):
                        raise RuntimeError(f"Control poll mismatch (side={side}, timer={timer}, held={held}, pressed={pressed})")
                    poll_cases += 1

        # Control clock (--advance-control) and idle 22-poll field round (--advance-world 0 0)
        r_clk_in = bytearray(ram9)
        r_clk_in[0x614] = 0
        rep_idle, ram10 = trace_recovery(prg, bytes(r_clk_in), control_input=(0, 0))
        if rep_idle["boundary"] != "control_clock_pending":
            raise RuntimeError(f"Expected control_clock_pending, got {rep_idle['boundary']}")
        rep_tick, ram13 = trace_recovery(prg, bytes(ram10), control_tick=True)
        if rep_tick["boundary"] != "field_round_pending":
            raise RuntimeError(f"Expected field_round_pending, got {rep_tick['boundary']}")

        p10_file = work / f"clk_in_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
        p13_file = work / f"clk_out_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
        p10_file.write_bytes(_control_snapshot(post_save_checkpoint, bytes(ram10), 10))
        run_checked([ps_exe, pack_path, p10_file, "--advance-control", "--capture", p13_file], cwd=ROOT)
        if p13_file.read_bytes() != _control_snapshot(post_save_checkpoint, bytes(ram13), 13):
            raise RuntimeError(f"Advance-control mismatch (side={side}, l={left_fmt}, r={right_fmt})")
        clock_cases += 1

        rep_rnd, ram_rnd = trace_recovery(prg, bytes(ram13), world_inputs=[(0, 0)] * 22)
        if rep_rnd["boundary"] != "player_control_ready":
            raise RuntimeError(f"Expected player_control_ready after field round, got {rep_rnd['boundary']}")
        p_rnd_file = work / f"rnd_out_s{side}_l{left_fmt}_r{right_fmt}.cmjsession"
        run_checked([ps_exe, pack_path, p13_file, "--advance-world", "0", "0", "--capture", p_rnd_file], cwd=ROOT)
        if p_rnd_file.read_bytes() != _control_snapshot(post_save_checkpoint, bytes(ram_rnd), 9):
            raise RuntimeError(f"Idle field-round mismatch (side={side}, l={left_fmt}, r={right_fmt})")
        round_cases += 1

    total = setup_cases + poll_cases + clock_cases + round_cases
    summary = (
        f"30:$E0DF/$E14A/31:$E1E7/$E2C6 control & field round ({total} cases: "
        f"setup={setup_cases}, poll={poll_cases}, clock={clock_cases}, round={round_cases})"
    )
    return summary, total, ready_seeds


def verify_kickoff_action_menu_and_basic_shot_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
    ready_seeds: List[Tuple[int, int, int, bytearray, pathlib.Path]],
) -> Tuple[str, int]:
    post_save_checkpoint = rom_deps["post_save_checkpoint"]
    trace_recovery = rom_deps["trace_recovery"]
    trace_menu = rom_deps["trace_menu"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    menu_cases = 0
    shot_cases = 0
    counts: Counter[str] = Counter()

    for side, left_fmt, right_fmt, ram9, _p9_path in ready_seeds:
        if side != 0:
            continue
        for mode in ("direct", "late"):
            if mode == "late":
                r_tmp = bytearray(ram9)
                r_tmp[0x614] = 0
                _, r_clk = trace_recovery(prg, bytes(r_tmp), control_input=(0, 0))
                _, r_fld = trace_recovery(prg, bytes(r_clk), control_tick=True)
                samples = [(0, 0)] * 22
                samples[6] = (64, 0)
                rep_m, ram11 = trace_recovery(prg, bytes(r_fld), world_inputs=samples)
            else:
                rep_m, ram11 = trace_recovery(prg, bytes(ram9), control_input=(64, 0))
            if rep_m["boundary"] != "action_menu_pending":
                raise RuntimeError(f"Expected action_menu_pending, got {rep_m['boundary']}")

            for choice, inputs in (("combined", (129,)), ("staged", (128, 1, 1, 0, 128))):
                tag = f"l{left_fmt}_r{right_fmt}_{mode}_{choice}"
                src_path = work / f"menu_{tag}_in.cmjsession"
                src_path.write_bytes(_control_snapshot(post_save_checkpoint, bytes(ram11), 11))
                step_idx = 0

                def check_step(after_ram: bytes, target_phase: int, op: Sequence[str]) -> pathlib.Path:
                    nonlocal src_path, step_idx
                    step_idx += 1
                    dst = work / f"menu_{tag}_{step_idx}.cmjsession"
                    run_checked([ps_exe, pack_path, src_path, *op, "--capture", dst], cwd=ROOT)
                    exp = _control_snapshot(post_save_checkpoint, after_ram, target_phase)
                    if dst.read_bytes() != exp:
                        raise RuntimeError(f"Kickoff menu/shot mismatch ({tag} step={step_idx} op={op})")
                    src_path = dst
                    return dst

                _, cur_ram = trace_menu(prg, bytes(ram11))
                check_step(cur_ram, 18, ("--open-action-menu",))
                menu_cases += 1

                cur_phase = 18
                for pressed in inputs:
                    rep_poll, cur_ram = trace_menu(prg, cur_ram, mode="poll", pressed=pressed)
                    cur_phase = 19 if rep_poll["boundary"] == "attack_choice_pending" else 18
                    check_step(cur_ram, cur_phase, ("--menu-input", str(pressed)))
                    menu_cases += 1

                if cur_phase != 19 or cur_ram[0x43B] != 0:
                    raise RuntimeError(f"Expected confirmed ordinary shot (phase={cur_phase}, action={cur_ram[0x43B]})")

                _, shot_ram = trace_menu(prg, cur_ram, mode="basic-shot")
                shot_path = check_step(shot_ram, 20, ("--prepare-basic-shot",))
                shot_cases += 1
                counts[f"{mode}_{choice}"] += 1

                replay = subprocess.run(
                    [str(ps_exe), str(pack_path), str(shot_path), "--prepare-basic-shot"],
                    cwd=str(ROOT),
                    capture_output=True,
                    timeout=30,
                )
                if replay.returncode == 0:
                    raise RuntimeError("Prepared kickoff basic shot accepted a second stamina charge")

    total = menu_cases + shot_cases
    summary = (
        f"30:$D2F0..$D340 kickoff menu & basic shot ({total} cases: "
        f"menu_ops={menu_cases}, shots={shot_cases}, chains={dict(counts)})"
    )
    return summary, total


def verify_kickoff_and_control_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "kickoff-formation-tests",
        "kickoff-selection-tests",
        "kickoff-session-tests",
        "control-travel-tests",
        "classic-control-history-tests",
        "classic-ball-history-io-tests",
        "classic-ball-history-retirement-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ kickoff, selection, travel & history suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; kickoff control, field round & menu parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); kickoff control & menu parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "captain-phase-session",
            "kickoff-formation-tests",
            "kickoff-selection-tests",
            "kickoff-session-tests",
            "control-travel-tests",
            "classic-control-history-tests",
            "classic-ball-history-io-tests",
            "classic-ball-history-retirement-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_keeper_saves_original import post_save_checkpoint
    from reference_identity import PAYLOAD_SHA256
    from trace_action_menu import trace_menu
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "post_save_checkpoint": post_save_checkpoint,
        "trace_recovery": trace_recovery,
        "trace_menu": trace_menu,
    }
    base = _build_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite54_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1, phase64_seeds = verify_kickoff_formation_receiver_ball_handoff_6502(
            prg, base, rom_deps, resolved_build, pack_path, work
        )
        checks.append({"id": "kickoff_formation_receiver_ball_handoff", "status": "pass", "summary": s1, "cases": n1})

        s2, n2, ready_seeds = verify_kickoff_control_poll_clock_and_round_6502(
            prg, rom_deps, resolved_build, pack_path, work, phase64_seeds
        )
        checks.append({"id": "kickoff_control_poll_clock_field_round", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_kickoff_action_menu_and_basic_shot_6502(
            prg, rom_deps, resolved_build, pack_path, work, ready_seeds
        )
        checks.append({"id": "kickoff_action_menu_and_basic_shot", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_kickoff_and_control_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_kickoff_and_control_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 kickoff chain, control round & action menu parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 kickoff formation, receiver, ball placement & handoff (26:$DAE9->$DB1E)...",
                "[2/4] Verifying 6502 kickoff control setup, polling, clock & 22-poll field round (30:$E0DF/31:$E2C6)...",
                "[3/4] Verifying 6502 kickoff action menu open/poll & basic shot prep (30:$D2F0..$D340)...",
                "[4/4] Verifying 7 C++ kickoff, selection, travel & control-history regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
