#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 62):
Staged shot defender loop, contact/dispatch clock & added-time (`26:$82F4->$83D4`,
`26:$83F5`, `30:$D214/$DA98`), selected loose-ball recovery (`26:$8BDF/$8C31->$911C`),
and Bank 28 field AI story prelude & direct shot candidates (`28:$884A/$8855/$8860/$88A8`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$82F4->$837F->$9095->$83F5` & Bank 30 `$D214/$DA98` staged
        shot defender stepping (`--step-shot-defense`, `--resume-shot-clock`,
        `--dispatch-shot`, `--shot-defenders-file`) across multi-defender chains,
        terminal stop, added-time pause/resume, interruption status clear & period-end.
  [2/4] 6502 Bank 26 `$8BDF/$8C31->$911C/$8CA4` selected loose-ball recovery
        (`--recover-selected-file`, `--continue-selected-recovery`) across nearest-tie
        breaks, unvisited action-5 capture with fractional coords, OOB boundary restart
        & goal-area / story continuation rejections.
  [3/4] 6502 Bank 28 `$884A/$8855/$8860/$88A8` field AI direct shots (candidates 5/6)
        & story preludes (candidates 7/8 -> scripts 21/22, `$044B/$044C`, clock bit 6,
        away roster `12..21` vs `roster[20]` stamina `$03F1/$03F2`, repeat guard) vs
        `captain-prototype --story-prelude-batch` against real `.cmjpack` records.
  [4/4] 8 C++ staged-shot, session-shot, selected-recovery, selected-dispatch,
        prepared-defender, special-field-ai, classic-area-dribble & direct-keeper suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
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


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 62
SUITE_NAME = "staged_shot_defense_selected_recovery_and_field_story"


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit.resolve()
    env_dir = os.environ.get("CAPTAIN_MAJID_ANALYSIS_DIR")
    if env_dir:
        return pathlib.Path(env_dir).resolve()
    sibling = (repo_root.parent / "Captain-Majid-analysis").resolve()
    if sibling.is_dir():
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
    for rel in (
        pathlib.Path("build/task013-msvc-final"),
        pathlib.Path("build/msvc-work"),
        pathlib.Path("build/Release"),
        pathlib.Path("build"),
    ):
        cand = repo_root / rel
        if cand.is_dir():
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
    stdin_text: Optional[str] = None,
    timeout: int = 120,
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(
        [str(c) for c in cmd],
        cwd=str(cwd) if cwd else None,
        input=stdin_text,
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


def verify_rom_deps(rom_path: pathlib.Path, pack_path: pathlib.Path, build_dir: pathlib.Path) -> dict:
    from py65.devices.mpu6502 import MPU
    from reference_identity import PAYLOAD_SHA256
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_loop import trace_loop
    from trace_field_script import ObservedCartridge

    for stem in (
        "captain-phase-session",
        "captain-prototype",
        "staged-shot-tests",
        "session-shot-tests",
        "selected-recovery-tests",
        "selected-dispatch-tests",
        "prepared-defender-sequence-tests",
        "special-field-ai-tests",
        "classic-area-dribble-session-tests",
        "classic-direct-keeper-session-tests",
    ):
        resolve_binary(build_dir, stem)

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload SHA-256 for {rom_path}")
    prg = rom[16:262160]

    return {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "trace_loop": trace_loop,
        "trace_recovery": trace_recovery,
        "prg": prg,
        "pack_bytes": pack_path.read_bytes(),
    }


def _field_cell(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + (y - 80) // 8


def _field_motion_slot(pid: int) -> int:
    if 1 <= pid <= 10:
        return pid - 1
    if 12 <= pid <= 21:
        return pid - 2
    raise ValueError(f"No motion slot for player {pid}")


def _encode_staged_shot_session(
    *,
    phase: int,
    ball_owner: int,
    ball_x: int,
    ball_y: int,
    elapsed: int,
    clock_remaining: int,
    extra_time: int,
    power: int,
    selected_ids: Sequence[int],
    defense_actions: Sequence[int] = (),
    r1: int = 0x55,
    r2: int = 0x66,
    shot_progress: Optional[Tuple[int, int, int, int, int]] = None,
    positions: Optional[Dict[int, Tuple[int, int, int, int]]] = None,
    roster_types: Optional[Dict[int, Tuple[int, int]]] = None,
) -> Tuple[bytearray, bytearray]:
    """Encode CMJSESSION v130 + matching 2048-byte NES RAM for staged shot / selected recovery."""
    ram = bytearray(2048)
    buf = bytearray(414)
    buf[0:10] = b"CMJSESSION"
    buf[10] = 130
    buf[11:20] = b"CMJFIELD1"

    cell = _field_cell(ball_x, ball_y)
    if cell == 255:
        raise ValueError(f"Expected interior ball coordinate, got ({ball_x}, {ball_y})")
    sel = list(selected_ids)
    n_sel = len(sel)

    buf[20] = 0  # side 0
    buf[21] = ball_owner
    buf[22] = ball_x
    buf[23] = ball_y
    buf[24] = cell
    buf[25] = elapsed
    buf[26] = r1
    buf[27] = r2
    buf[28] = n_sel
    buf[29] = 255

    ram[0x5FB] = 0
    ram[0x441] = ball_owner
    ram[0x635] = ball_x
    ram[0x637] = ball_y
    ram[0x638] = cell
    ram[0x5FE] = cell
    ram[0x5FF] = elapsed
    ram[0xE2] = r1
    ram[0xE3] = r2
    ram[0x600] = n_sel
    ram[0x62A] = 255

    # Roster: 22 players x 4 bytes
    for pid in range(22):
        ptype, stamina = (1, 350)
        if pid in (0, 11):
            ptype, stamina = 1, 350
        elif roster_types and pid in roster_types:
            ptype, stamina = roster_types[pid]
        else:
            ptype, stamina = 10 + (pid % 11), 350
        off = 34 + 4 * pid
        buf[off] = ptype
        buf[off + 1] = 3
        struct.pack_into("<H", buf, off + 2, stamina)
        r_off = 0x300 + 12 * pid
        ram[r_off] = ptype
        ram[r_off + 1] = stamina & 0xFF
        ram[r_off + 2] = stamina >> 8
        ram[r_off + 3] = 3

    # Motion: 20 field slots x 6 bytes
    for m_idx in range(20):
        pid = m_idx + 1 if m_idx < 10 else m_idx + 2
        px, py, frac_x, frac_y = (160, 140, 0x17, 0x2D)
        if positions and pid in positions:
            px, py, frac_x, frac_y = positions[pid]
        elif pid == ball_owner:
            px, py = ball_x, ball_y
        off = 122 + 6 * m_idx
        struct.pack_into("<HH", buf, off, (px << 8) | frac_x, (py << 8) | frac_y)
        r_off = 0x300 + 12 * pid
        struct.pack_into("<HH", ram, r_off + 5, (px << 8) | frac_x, (py << 8) | frac_y)

    # Clock: 250..257
    struct.pack_into("<H", buf, 250, clock_remaining)
    buf[252] = extra_time
    struct.pack_into("<H", ram, 0x5F7, clock_remaining)
    ram[0x5F9] = extra_time

    # Phase
    buf[258] = phase

    # Experience present
    buf[264] = 1

    # Recovery present: 289..296
    opp = sel[0] if (shot_progress and shot_progress[0] > 0) else 0
    buf[289] = 1
    buf[290] = opp
    ram[0x442] = opp

    # Control present: 296..305
    buf[296] = 1
    buf[297] = 10
    buf[298] = 64
    buf[299] = 1
    ram[0x614] = 10
    ram[0x517] = 64
    ram[0x5FD] = 1

    # Scheduling present: 305..314
    buf[305] = 1
    for i in range(5):
        val = sel[i] if i < n_sel else 0
        buf[309 + i] = val
        ram[0x601 + i] = val
    for i, act in enumerate(defense_actions):
        ram[0x60B + i] = act

    # Action present: 314..324
    buf[314] = 1
    buf[315] = 0  # action 0 (shot)
    struct.pack_into("<H", buf, 322, power)
    ram[0x43B] = 0
    struct.pack_into("<H", ram, 0x61C, power)

    # Shot progress: 324..330 (present only on staged/recovery phases >= 23)
    if shot_progress is not None:
        buf[324] = 1
        buf[325:330] = bytes(shot_progress)
        ram[0x616] = shot_progress[0]
        ram[0x612] = shot_progress[1]
        ram[0x43D] = shot_progress[3]
        ram[0x43E] = shot_progress[4]

    return buf, ram


def _run_26_82f4_step_sequence(
    prg: bytes,
    ram_bytes: bytes,
    deps: dict,
    *,
    def_steps: Sequence[Tuple[int, int, int, int]],
) -> Dict[str, Any]:
    """Run 6502 Bank 26 `$82F4 -> $837F -> $9095 -> $83F5` / `30:$D214/$DA98`
    feeding exact `(action, subtype, random_first, random_second)` per defender."""
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]

    ram = bytearray(ram_bytes)
    ram[:0x1A] = bytes(0x1A)
    for addr, val in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
        (5, 1), (6, 0x50), (7, 26), (8, 27),
        (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        ram[addr] = val
    ram[0x23] = ram[0x22] | 7
    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.registers[6:8] = [26, 27]
    m.select = m[0x23]

    # Populate `$060B` (actions) and `$0606` (subtypes)
    for idx, (act, sub, _, _) in enumerate(def_steps):
        m[0x60B + idx] = act
        m[0x606 + idx] = sub

    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p = 0x82F4, 0x50, cpu.UNUSED
    comparisons: List[Dict[str, Any]] = []
    boundary: Optional[str] = None

    for _ in range(250000):
        if cpu.pc < 0x8000:
            raise RuntimeError(f"26:$82F4 escaped PRG: ${cpu.pc:04X}")
        bank = m.bank_at(cpu.pc)
        if cpu.pc == 0xCAAE:
            m[0x1B] |= 128
            m[0x515] = 0
            m[0x1C], m[0x1E] = 128, 128
            if m[0x498]:
                m[0x498] -= 1
        if bank == 26 and cpu.pc == 0x834C:
            idx = m[0x616]
            if idx < len(def_steps):
                m[0xE2], m[0xE3] = def_steps[idx][2], def_steps[idx][3]
        elif bank == 26 and cpu.pc == 0x837F:
            comparisons.append(
                {
                    "cursor": m[0x616],
                    "defender": m[0x442],
                    "power": m[0x61C] | (m[0x61D] << 8),
                    "strength": m[0x71],
                    "score": cpu.a,
                    "result": cpu.y,
                }
            )
        elif bank == 30 and cpu.pc == 0xD214:
            # Capture added-time pause state, then simulate resume (`$D217` RTS) if needed?
            # Here stop cleanly so caller sees exact contact/dispatch added-time trigger.
            boundary = "added_time"
            break
        elif bank == 30 and cpu.pc == 0xDA98:
            boundary = "period_end"
            break
        elif bank == 26 and cpu.pc == 0x83F5:
            boundary = "field_dispatch"
            break
        cpu.step()

    if boundary is None:
        raise RuntimeError("26:$82F4 trace exceeded instruction bound")

    return {
        "boundary": boundary,
        "result_code": m[0x612],
        "cursor": m[0x616],
        "elapsed": m[0x5FF],
        "clock": m[0x5F7] | (m[0x5F8] << 8),
        "extra_time": m[0x5F9],
        "power": m[0x61C] | (m[0x61D] << 8),
        "comparisons": comparisons,
        "statuses": [m[0x300 + 12 * pid + 10] for pid in range(22)],
    }


def verify_staged_shot_defense_loop_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    cases = 0
    boundaries_seen: set[str] = set()

    # 1a) Nonterminal 2-defender staged stepping vs 6502 `26:$82F4 -> $83F5`, plus final `--dispatch-shot`
    sess, ram = _encode_staged_shot_session(
        phase=20,
        ball_owner=2,
        ball_x=95,
        ball_y=100,
        elapsed=1,
        clock_remaining=451,
        extra_time=0,
        power=45,
        selected_ids=[12, 13],
        r1=100,
        r2=100,
        roster_types={2: (1, 200), 12: (1, 300), 13: (1, 300)},
    )
    def_steps = [(0, 0, 100, 100), (2, 0, 110, 120)]
    exp = _run_26_82f4_step_sequence(prg, bytes(ram), deps, def_steps=def_steps)
    boundaries_seen.add(exp["boundary"])

    p20 = work / "ss_0_20.cmjsession"
    p23 = work / "ss_0_23.cmjsession"
    p25 = work / "ss_0_25.cmjsession"
    p27 = work / "ss_0_27.cmjsession"
    p20.write_bytes(sess)

    run_checked([ps_exe, pack_path, p20, "--step-shot-defense", "0", "0", "100", "100", "--capture", p23], cwd=ROOT)
    b23 = p23.read_bytes()
    if b23[258] != 23 or b23[325] != 1:
        raise RuntimeError(f"Expected phase 23 cursor 1 after 1st staged defender, got phase={b23[258]} cursor={b23[325]}")
    run_checked([ps_exe, pack_path, p23, "--step-shot-defense", "2", "0", "110", "120", "--capture", p25], cwd=ROOT)
    b25 = p25.read_bytes()
    if b25[258] != 25 or b25[325] != 2:
        raise RuntimeError(f"Expected phase 25 cursor 2 after 2nd staged defender, got phase={b25[258]} cursor={b25[325]}")
    run_checked([ps_exe, pack_path, p25, "--dispatch-shot", "2", "--capture", p27], cwd=ROOT)
    b27 = p27.read_bytes()
    cpp_clock = struct.unpack_from("<H", b27, 250)[0]
    cpp_power = struct.unpack_from("<H", b27, 322)[0]
    # Note `dispatch-shot 2` applies the final 2-unit post-prefix clock (`449->447`, `3->5`), matching 26:$83D4->$83F5.
    if (
        b27[258] != 27
        or b27[326] != exp["result_code"]
        or cpp_power != exp["power"]
        or cpp_clock != exp["clock"]
        or b27[25] != exp["elapsed"]
    ):
        raise RuntimeError(
            f"Staged shot loop mismatch vs 6502 26:$82F4->$83F5: "
            f"cpp=(res={b27[326]}, pwr={cpp_power}, clk={cpp_clock}, el={b27[25]}) vs 6502={exp}"
        )

    # Also verify `--shot-defenders-file` batch reaches phase 21 (`shot_field_complete`) with identical power/roster stamina
    def_file = work / "shot_defenders.txt"
    def_file.write_text("0 0 100 100\n2 0 110 120\n", encoding="ascii")
    p_batch = work / "ss_0_batch.cmjsession"
    run_checked([ps_exe, pack_path, p20, "--shot-defenders-file", def_file, "--capture", p_batch], cwd=ROOT)
    bb = p_batch.read_bytes()
    if bb[258] != 21 or struct.unpack_from("<H", bb, 322)[0] != exp["power"] or bb[34 + 4*12 : 34 + 4*14] != b25[34 + 4*12 : 34 + 4*14]:
        raise RuntimeError(f"--shot-defenders-file output mismatch: phase={bb[258]} pwr={struct.unpack_from('<H', bb, 322)[0]}")
    cases += 2

    # 1b) Added-time pause (`clock == 1, extra_time == 5`) -> phase 24 -> `--resume-shot-clock` -> phase 25
    # Verify 6502 hits `30:$D214` (added_time) on step 1
    sess_at, ram_at = _encode_staged_shot_session(
        phase=20,
        ball_owner=2,
        ball_x=95,
        ball_y=100,
        elapsed=1,
        clock_remaining=1,
        extra_time=5,
        power=45,
        selected_ids=[12, 13],
        r1=100,
        r2=100,
        roster_types={2: (1, 200), 12: (1, 300), 13: (1, 300)},
    )
    exp_at = _run_26_82f4_step_sequence(prg, bytes(ram_at), deps, def_steps=def_steps)
    boundaries_seen.add(exp_at["boundary"])
    if exp_at["boundary"] != "added_time":
        raise RuntimeError(f"Expected 6502 added_time at clock=1, got {exp_at['boundary']}")

    pat20 = work / "ss_at_20.cmjsession"
    pat24 = work / "ss_at_24.cmjsession"
    pat_res = work / "ss_at_res.cmjsession"
    pat25 = work / "ss_at_25.cmjsession"
    pat26 = work / "ss_at_26.cmjsession"
    pat27 = work / "ss_at_27.cmjsession"
    pat20.write_bytes(sess_at)

    run_checked([ps_exe, pack_path, pat20, "--step-shot-defense", "0", "0", "100", "100", "--capture", pat24], cwd=ROOT)
    if pat24.read_bytes()[258] != 24:
        raise RuntimeError(f"Expected phase 24 added-time pause, got {pat24.read_bytes()[258]}")
    run_checked([ps_exe, pack_path, pat24, "--resume-shot-clock", "--capture", pat_res], cwd=ROOT)
    run_checked([ps_exe, pack_path, pat_res, "--step-shot-defense", "2", "0", "110", "120", "--capture", pat25], cwd=ROOT)
    if pat25.read_bytes()[252] != 4:  # extra_time decremented from 5 to 4
        raise RuntimeError(f"Expected extra_time=4 after 2nd defender, got {pat25.read_bytes()[252]}")

    # Final dispatch clock added-time pause (`clock=1, extra_time=5 -> phase 26 -> resume -> 27`)
    sess_d, _ = _encode_staged_shot_session(
        phase=20, ball_owner=2, ball_x=95, ball_y=100, elapsed=1, clock_remaining=1, extra_time=5,
        power=45, selected_ids=[], r1=100, r2=100, roster_types={2: (1, 200)},
    )
    psd20 = work / "ssd_20.cmjsession"
    psd20.write_bytes(sess_d)
    run_checked([ps_exe, pack_path, psd20, "--dispatch-shot", "1", "--capture", pat26], cwd=ROOT)
    if pat26.read_bytes()[258] != 26:
        raise RuntimeError(f"Expected final dispatch pause phase 26, got {pat26.read_bytes()[258]}")
    run_checked([ps_exe, pack_path, pat26, "--resume-shot-clock", "--capture", pat27], cwd=ROOT)
    if pat27.read_bytes()[258] != 27 or pat27.read_bytes()[252] != 5:
        raise RuntimeError("Final dispatch added-time resume failed or double-decremented extra_time")
    cases += 2

    # 1c) Period end (`clock == 0, extra_time == 0`) -> 30:$DA98 vs phase 14 (`period_end`)
    sess_pe, ram_pe = _encode_staged_shot_session(
        phase=20, ball_owner=2, ball_x=95, ball_y=100, elapsed=1, clock_remaining=0, extra_time=0,
        power=45, selected_ids=[12], r1=100, r2=100, roster_types={2: (1, 200), 12: (1, 300)},
    )
    exp_pe = _run_26_82f4_step_sequence(prg, bytes(ram_pe), deps, def_steps=[(0, 0, 100, 100)])
    boundaries_seen.add(exp_pe["boundary"])
    if exp_pe["boundary"] != "period_end":
        raise RuntimeError(f"Expected 6502 30:$DA98 period_end, got {exp_pe['boundary']}")
    ppe20 = work / "ss_pe_20.cmjsession"
    ppe4 = work / "ss_pe_4.cmjsession"
    ppe20.write_bytes(sess_pe)
    run_checked([ps_exe, pack_path, ppe20, "--step-shot-defense", "0", "0", "100", "100", "--capture", ppe4], cwd=ROOT)
    if ppe4.read_bytes()[258] != 4:
        raise RuntimeError(f"Expected C++ phase 4 period_end, got {ppe4.read_bytes()[258]}")
    cases += 1

    # 1d) Terminal stop on defender 1 (low shot power=2, random_first=0 -> result >= 2 stops before defender 2!)
    sess_term, ram_term = _encode_staged_shot_session(
        phase=20, ball_owner=2, ball_x=95, ball_y=100, elapsed=1, clock_remaining=440, extra_time=0,
        power=2, selected_ids=[12, 13], r1=0, r2=0, roster_types={2: (1, 200), 12: (2, 350), 13: (2, 350)},
    )
    exp_term = _run_26_82f4_step_sequence(prg, bytes(ram_term), deps, def_steps=[(0, 0, 0, 0), (2, 0, 0, 0)])
    p_term20 = work / "ss_term_20.cmjsession"
    p_term_out = work / "ss_term_out.cmjsession"
    p_term20.write_bytes(sess_term)
    run_checked([ps_exe, pack_path, p_term20, "--step-shot-defense", "0", "0", "0", "0", "--capture", p_term_out], cwd=ROOT)
    bt = p_term_out.read_bytes()
    if bt[258] != 27 or bt[325] != 1 or bt[326] != exp_term["result_code"]:
        raise RuntimeError(
            f"Terminal defender 1 stop mismatch: cpp=(phase={bt[258]}, cur={bt[325]}, res={bt[326]}) vs 6502={exp_term}"
        )
    cases += 1

    if boundaries_seen != {"field_dispatch", "added_time", "period_end"}:
        raise RuntimeError(f"Missing expected shot defense boundaries: {boundaries_seen}")

    return (
        f"26:$82F4->$83F5 & 30:$D214/$DA98 staged shot defense/clock "
        f"({cases} chains, boundaries={sorted(boundaries_seen)}, batch_eq=True)",
        cases,
    )


def verify_selected_recovery_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    trace_recovery = deps["trace_recovery"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    cases = 0
    outcomes: set[str] = set()

    scenarios = [
        # (tag, bx, by, r1, r2, sel_ids, choices, pos_map)
        ("tie_home", 120, 100, 0x00, 0x80, [12, 13], [0, 0], {1: (124, 100, 0x17, 0x2D), 12: (124, 100, 0x33, 0x44)}),
        ("tie_away", 120, 100, 0x80, 0x80, [12, 13], [0, 0], {1: (124, 100, 0x17, 0x2D), 12: (124, 100, 0x33, 0x44)}),
        ("act5_suffix", 120, 100, 0x20, 0x80, [12, 13], [0, 5], {1: (120, 100, 0x17, 0x2D), 13: (150, 130, 0x55, 0x66)}),
        ("oob_left", 48, 120, 0x00, 129, [12, 13], [0, 0], {1: (60, 120, 0x17, 0x2D)}),
        ("keeper_area_blk", 64, 120, 0x80, 0x80, [12, 13], [0, 0], {2: (64, 120, 0x17, 0x2D)}),
    ]

    for tag, bx, by, r1, r2, sel_ids, choices, pos_map in scenarios:
        sess, ram = _encode_staged_shot_session(
            phase=28,
            ball_owner=2,
            ball_x=bx,
            ball_y=by,
            elapsed=1,
            clock_remaining=449,
            extra_time=0,
            power=20,
            selected_ids=sel_ids,
            defense_actions=choices,
            r1=r1,
            r2=r2,
            shot_progress=(1, 2, sel_ids[0], 0, 0),
            positions=pos_map,
        )
        ram[0x600] = len(sel_ids)
        rep, ram_out = trace_recovery(prg, bytes(ram), selected_recovery=True)

        p28 = work / f"sr_{tag}_28.cmjsession"
        act_file = work / f"sr_{tag}_act.txt"
        p_out = work / f"sr_{tag}_out.cmjsession"
        p_ctrl = work / f"sr_{tag}_ctrl.cmjsession"
        p28.write_bytes(sess)
        act_file.write_text(" ".join(str(c) for c in choices) + "\n", encoding="ascii")

        run_checked([ps_exe, pack_path, p28, "--recover-selected-file", act_file, "--capture", p_out], cwd=ROOT)
        bo = p_out.read_bytes()

        if rep["boundary"] == "boundary_restart":
            outcomes.add("boundary_restart")
            if bo[258] != 32 or bo[22] != ram_out[0x635] or bo[23] != ram_out[0x637] or bo[28] != len(sel_ids):
                raise RuntimeError(
                    f"Selected boundary_restart mismatch on {tag}: cpp=(ph={bo[258]}, x={bo[22]}, y={bo[23]}, n={bo[28]}) "
                    f"vs 6502=({ram_out[0x635]}, {ram_out[0x637]})"
                )
            fail = subprocess.run(
                [ps_exe, pack_path, p_out, "--continue-selected-recovery", "--capture", p_ctrl],
                cwd=ROOT,
                capture_output=True,
                text=True,
            )
            if fail.returncode == 0:
                raise RuntimeError("continue-selected-recovery accepted boundary_restart")
        else:
            outcomes.add("recovered_owner")
            win = ram_out[0x441]
            m_slot = _field_motion_slot(win)
            got_lx = bo[122 + 6 * m_slot]
            got_ly = bo[122 + 6 * m_slot + 2]
            if (
                bo[258] != 31
                or win != bo[21]
                or ram_out[0x5FB] != bo[20]
                or ram_out[0x635] != bo[22]
                or ram_out[0x637] != bo[23]
                or got_lx != ram_out[0x300 + 12 * win + 5]
                or got_ly != ram_out[0x300 + 12 * win + 7]
            ):
                raise RuntimeError(
                    f"Selected recovered owner mismatch on {tag}: cpp=(ph={bo[258]}, own={bo[21]}, side={bo[20]}, "
                    f"xy=({bo[22]},{bo[23]}), frac=({got_lx},{got_ly})) vs 6502=(own={win}, side={ram_out[0x5FB]})"
                )
            if tag == "keeper_area_blk":
                fail = subprocess.run(
                    [ps_exe, pack_path, p_out, "--continue-selected-recovery", "--capture", p_ctrl],
                    cwd=ROOT,
                    capture_output=True,
                    text=True,
                )
                if fail.returncode == 0:
                    raise RuntimeError("continue-selected-recovery bypassed goal-area block")
            else:
                run_checked([ps_exe, pack_path, p_out, "--continue-selected-recovery", "--capture", p_ctrl], cwd=ROOT)
                bc = p_ctrl.read_bytes()
                if bc[258] != 1 or bc[28] != len(sel_ids):
                    raise RuntimeError(f"continue-selected-recovery did not reach player_control (1) retaining prefix ({bc[258]})")
                p_ready = work / f"sr_{tag}_ready.cmjsession"
                run_checked([ps_exe, pack_path, p_ctrl, "--setup-control", "--capture", p_ready], cwd=ROOT)
                br = p_ready.read_bytes()
                if br[258] != 9 or br[28] != 0:
                    raise RuntimeError(f"setup-control after selected recovery failed: phase={br[258]} sel={br[28]}")
        cases += 1

    if outcomes != {"boundary_restart", "recovered_owner"}:
        raise RuntimeError(f"Incomplete selected recovery coverage: {outcomes}")

    return (
        f"26:$8BDF/$8C31->$911C/$8CA4 selected recovery "
        f"({cases} chains, tiebreaks+act5_suffix+oob+keeper_guard verified)",
        cases,
    )


def verify_story_prelude_6502(
    prg: bytes,
    deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # Verified pack rows triggering Bank 28 `$884A` (cand 5), `$8855` (cand 6), `$8860` (cand 7), `$88A8` (cand 8)
    tests = [
        # (entry_addr, pid, ptype, bx, by, r1, sp_flags, sp_owner, script_flags, again)
        (0x884A, 17, 14, 72, 120, 2, 0, 0, 64, 0),
        (0x8855, 17, 14, 72, 120, 0, 0, 0, 64, 0),
        (0x8860, 17, 53, 168, 120, 3, 0, 0, 64, 1),
        (0x8860, 17, 53, 168, 120, 3, 128, 0, 64, 0),  # already guarded -> script -1
        (0x88A8, 17, 96, 112, 120, 4, 0, 0, 64, 1),
        (0x88A8, 17, 96, 112, 120, 4, 0, 128, 64, 0),  # already guarded -> script -1
    ]

    stdin_lines = "".join(
        f"{pid} {ptype} 0 0 {bx} {by} {r1} 0 {spf} {spo} {scf} {again}\n"
        for (_addr, pid, ptype, bx, by, r1, spf, spo, scf, again) in tests
    )
    proc = run_checked([proto_exe, "--story-prelude-batch", pack_path], cwd=ROOT, stdin_text=stdin_lines)
    got_lines = proc.stdout.splitlines()
    if len(got_lines) != len(tests):
        raise RuntimeError(f"--story-prelude-batch returned {len(got_lines)} lines for {len(tests)} inputs")

    for idx, ((entry_addr, pid, ptype, bx, by, r1, spf, spo, scf, again), line) in enumerate(zip(tests, got_lines)):
        parts = [int(x) for x in line.split()]
        cpp_act, cpp_sub, cpp_sc, cpp_scr, cpp_rep, cpp_spf, cpp_spo, cpp_scf, cpp_s12, cpp_s20, cpp_s21 = parts

        # Trace 6502 Bank 28 `$884A / $8855 / $8860 / $88A8` directly
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 28, 29
        ram[0x44B] = spf
        ram[0x44C] = spo
        ram[0x615] = scf
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [28, 29]
        m.select = 7

        # Watch `$C54E` (`JMP $CBEB` script trigger) without needing NMI wait inside script audio
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = entry_addr, 0xFD, cpu.UNUSED
        scripts_6502: List[int] = []
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            if cpu.pc == 0xC54E:
                scripts_6502.append(cpu.a)
                # Return cleanly via stack RTS (`pop + 1`) so remaining RAM effects complete cleanly
                lo = m[0x100 + ((cpu.sp + 1) & 0xFF)]
                hi = m[0x100 + ((cpu.sp + 2) & 0xFF)]
                cpu.sp = (cpu.sp + 2) & 0xFF
                cpu.pc = ((lo | (hi << 8)) + 1) & 0xFFFF
                continue
            if cpu.pc < 0x8000:
                raise RuntimeError(f"28:${entry_addr:04X} jumped outside PRG: ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError(f"28:${entry_addr:04X} exceeded instruction bound")

        exp_act = m[0x43B]
        exp_sub = m[0x43C]
        exp_scr = scripts_6502[0] if scripts_6502 else -1
        exp_spf = m[0x44B]
        exp_spo = m[0x44C]
        exp_scf = m[0x615]
        exp_s12 = m[0x300 + 12 * 12 + 1] | (m[0x300 + 12 * 12 + 2] << 8)
        exp_s20 = m[0x300 + 12 * 20 + 1] | (m[0x300 + 12 * 20 + 2] << 8)
        exp_s21 = m[0x300 + 12 * 21 + 1] | (m[0x300 + 12 * 21 + 2] << 8)

        if (cpp_act, cpp_sub, cpp_scr, cpp_spf, cpp_spo, cpp_scf, cpp_s12, cpp_s20, cpp_s21) != (
            exp_act, exp_sub, exp_scr, exp_spf, exp_spo, exp_scf, exp_s12, exp_s20, exp_s21
        ):
            raise RuntimeError(
                f"28:${entry_addr:04X} story prelude mismatch idx={idx}: "
                f"cpp={(cpp_act, cpp_sub, cpp_scr, cpp_spf, cpp_spo, cpp_scf, cpp_s12, cpp_s20, cpp_s21)} "
                f"vs 6502={(exp_act, exp_sub, exp_scr, exp_spf, exp_spo, exp_scf, exp_s12, exp_s20, exp_s21)}"
            )
        if again and cpp_rep != -1:
            raise RuntimeError(f"Story prelude repeat was not suppressed at idx={idx}: rep={cpp_rep}")

    return f"28:$884A/$8855/$8860/$88A8 field AI direct shots & story preludes ({len(tests)} cases, roster20=$03F1 verified)", len(tests)


def verify_staged_recovery_story_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "staged-shot-tests",
        "session-shot-tests",
        "selected-recovery-tests",
        "selected-dispatch-tests",
        "prepared-defender-sequence-tests",
        "special-field-ai-tests",
        "classic-area-dribble-session-tests",
        "classic-direct-keeper-session-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ staged-shot, selected-recovery & field-story regression suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; staged shot, selected recovery & story prelude parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Required private analysis input missing ({rom_path} / {pack_path}); skipping cleanly."
        )

    try:
        deps = verify_rom_deps(rom_path, pack_path, resolved_build)
    except (ImportError, FileNotFoundError) as exc:
        return skipped_report(f"SKIPPED: Required ROM/build/py65 dependency missing ({exc}); skipping cleanly.")

    t0 = time.perf_counter()
    prg = deps["prg"]
    checks: List[Dict[str, Any]] = []

    with tempfile.TemporaryDirectory(prefix="captain_suite62_") as tmp:
        work = pathlib.Path(tmp)

        print("[1/4] Verifying 6502 staged shot defender loop, added-time & period-end (26:$82F4->$83F5, 30:$D214/$DA98)...")
        s1, c1 = verify_staged_shot_defense_loop_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s1}")
        checks.append({"id": "staged_shot_defense_loop", "summary": s1, "cases": c1})

        print("[2/4] Verifying 6502 selected loose-ball recovery & continuation (26:$8BDF/$8C31->$911C/$8CA4)...")
        s2, c2 = verify_selected_recovery_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s2}")
        checks.append({"id": "selected_loose_ball_recovery", "summary": s2, "cases": c2})

        print("[3/4] Verifying 6502 Bank 28 field AI direct shots & story preludes (28:$884A/$8855/$8860/$88A8)...")
        s3, c3 = verify_story_prelude_6502(prg, deps, resolved_build, pack_path, work)
        print(f"  PASS: {s3}")
        checks.append({"id": "field_ai_story_prelude", "summary": s3, "cases": c3})

        print("[4/4] Verifying 8 C++ staged-shot, selected-recovery & field-story regression suites...")
        s4, c4 = verify_staged_recovery_story_cpp_matrix(resolved_build)
        print(f"  PASS: {s4}")
        checks.append({"id": "cpp_regression_matrix", "summary": s4, "cases": c4})

    elapsed = round(time.perf_counter() - t0, 2)
    summary = f"PASS: 6502 staged shot, selected recovery & story prelude parity verified in {elapsed:.2f}s"
    print(summary)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "passed",
        "ok": True,
        "skipped": False,
        "elapsed_sec": elapsed,
        "checks": checks,
        "summary": summary,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(list(argv) if argv is not None else None)

    report = run_suite(
        build_dir=args.build_dir,
        analysis_dir=args.analysis_dir,
        rom_arg=args.rom,
        pack_arg=args.pack,
        offline=args.offline,
    )
    if args.json:
        print(json.dumps(report, indent=2))
    elif report.get("skipped"):
        print(report["summary"])
    return 0 if report.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
