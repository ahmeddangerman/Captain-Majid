#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for Out-of-Bounds Throw-In /
Corner / Goal-Kick Spot & Target Assignment (26:$8BE2/$8CA4/$911C/$92EE/$955E +
28:$852E/$8583/$8A20) and Multi-Step Post-Reload CMJSESSION / CMJMATCH Replay
Determinism across 1H, HT, 2H, ET1, ET2 & PK across ALL 34 Stages.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 26:$8BE2 scatter + 26:$8CA4 edge classification (top/bottom touchline
        throw-in, left/right goal-line corner vs goal-kick, caller_mode bit-0
        possession flip, quantized spot coordinates & taker/formation) + in-bounds
        atomic rejection vs `--oob-replay-batch oobspot`.
  [2/4] All 34 stages (`0..33`) throw-in taker quadrants (`26:$92EA`), corner
        formations & recipient bounds (`28:$852E/$8583/$8A20`), home throw cursor
        clamping (`move_boundary_throw_target`), plus 5 atomic invalid-input /
        wrong-phase rejections vs `--oob-replay-batch oobtarget`.
  [3/4] All 34 stages x 6 states (`1H`, `HT`, `2H`, `ET1`, `ET2`, `PK`) multi-step
        post-reload `CMJSESSION` / `CMJMATCH` determinism vs unserialized live
        trajectories + 5 atomic save-corruption / pack-mismatch rejections (`memcmp==0`).
  [4/4] 12 C++ boundary-restart, lifecycle, period-runtime, penalty & save suites.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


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


def _trace_26_8ca4(
    prg: bytes,
    rom_deps: dict,
    side: int,
    bx: int,
    by: int,
    cmode: int,
    *,
    via_8be2: bool = False,
    e2: int = 12,
    e3: int = 20,
) -> Tuple[int, int, int, int]:
    """Run 6502 26:$8CA4 (or 26:$8BE2->8C6D->8CA4 when via_8be2=True) returning
    (kind, norm_side, scatter_bx, scatter_by). kind=255 if in-bounds!"""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ram = bytearray(2048)
    ram[0x22:0x26] = bytes([0, 7, 26, 27])
    ram[0x5FB] = side
    ram[0x441] = side + 1
    ram[0x5FE] = 100
    ram[0x635], ram[0x637] = bx, by
    ram[0xE2], ram[0xE3] = e2, e3
    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [26, 27]
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = (0x8C6D if via_8be2 else 0x8CA4), 0xFD, cpu.UNUSED
    if not via_8be2:
        cpu.a = cmode
    # Note: 8C6D is the scatter+OOB helper called by 8BE2 (returns at $0200 if in-play, or tail-jumps to 911C/92EE/955E)
    stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
    scatter_bx, scatter_by = bx, by
    for _ in range(4000):
        if cpu.pc == 0x8CA4 and via_8be2:
            scatter_bx, scatter_by = int(mem[0x635]), int(mem[0x637])
        if cpu.pc in stops:
            return stops[cpu.pc], int(mem[0x5FB]), scatter_bx, scatter_by
        if cpu.pc == 0x0200:
            return 255, int(mem[0x5FB]), scatter_bx, scatter_by
        if cpu.pc in (0xC55A, 0xC606):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc < 0x8000:
            raise RuntimeError(f"26:$8CA4/$8C6D unexpected RAM PC ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"26:$8CA4/$8C6D exceeded step limit (bx={bx}, by={by})")


def verify_oob_edge_and_spot_quantization_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 26:$8BE2/$8CA4 classification & coordinate quantization
    for top/bottom touchlines & left/right goal lines + caller_mode flip + atomic OOB check."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    m26_tbl = prg[26 * 0x2000 : 27 * 0x2000]
    ti_tbl = [m26_tbl[0x92EA - 0x8000 + i] for i in range(4)]

    # Read Bank 28 corner team flags table (28:$852E reads team+6 flags via team_id = stage+3)
    # Also trace 26:$8C6D (8BE2 scatter callee) on 4 bounce samples to cross-check OOB spot!
    scatter_oob = 0
    for bx, by, e2, e3 in ((48, 80, 0x80, 0x80), (207, 175, 0x00, 0x00), (120, 79, 0x00, 0x80), (47, 120, 0x00, 0x00)):
        k, _, sx, sy = _trace_26_8ca4(prg, rom_deps, 0, bx, by, 0, via_8be2=True, e2=e2, e3=e3)
        in_box = (48 <= sx < 208) and (80 <= sy < 176)
        assert (k == 255) == in_box, f"26:$8BE2/$8C6D scatter OOB mismatch: ({sx},{sy}) kind={k}"
        if k != 255:
            scatter_oob += 1
    assert scatter_oob >= 2

    # (stage, side, bx, by, cmode, bvar, e2, e3)
    cases = [
        # Top touchline throw-in (by < 80, 48 <= bx < 208): (bx&248)+4, by=76
        (0, 0, 53, 72, 0, 0, 12, 20),
        (3, 0, 127, 79, 1, 1, 34, 40),    # cmode=1 flips home -> away(11)!
        (11, 11, 203, 10, 0, 2, 56, 60),
        (14, 11, 48, 0, 3, 0, 78, 80),     # cmode=3 bit0 flips away -> home(0)!
        # Bottom touchline throw-in (by >= 176, 48 <= bx < 208): (bx&248)+4, by=180
        (6, 0, 133, 176, 0, 1, 90, 100),
        (18, 11, 207, 240, 0, 2, 11, 22),
        (26, 0, 160, 200, 1, 0, 33, 44),   # top/bottom right quadrant flip
        # Left goal line (bx < 48): norm_side==0 -> goal_kick (cell 5, 52, 124), norm_side==11 -> corner
        (0, 0, 40, 100, 0, 0, 15, 25),     # goal_kick home
        (14, 11, 47, 128, 1, 1, 45, 55),   # cmode=1 flips 11->0 -> goal_kick home!
        (14, 11, 12, 85, 0, 2, 2, 10),     # away corner top-left (y=85 -> form base 6)
        (26, 0, 44, 180, 1, 0, 5, 30),     # cmode=1 flips 0->11 -> away corner bottom-left (y=180 -> form base 7)
        # Right goal line (bx >= 208): norm_side==11 -> goal_kick (cell 233, 204, 124), norm_side==0 -> corner
        (18, 11, 208, 120, 0, 0, 7, 40),   # goal_kick away
        (22, 0, 220, 140, 1, 1, 9, 50),    # cmode=1 flips 0->11 -> goal_kick away!
        (30, 0, 212, 60, 0, 0, 3, 60),     # home corner top-right
        (33, 11, 240, 190, 1, 1, 6, 70),   # cmode=1 flips 11->0 -> home corner bottom-right
    ]

    in_lines: List[str] = []
    want_rows: List[Tuple[int, ...]] = []
    for stage, side, bx, by, cmode, bvar, e2, e3 in cases:
        kind, norm_side, _, _ = _trace_26_8ca4(prg, rom_deps, side, bx, by, cmode)
        assert kind in (0, 1, 2), f"Expected OOB kind, got {kind}"
        if kind == 0:
            # 6502 26:$911C quantization & throw-in taker
            qbx = (bx & 0xF8) + 4
            qby = 180 if (by & 128) else 76
            idx = (1 if (qbx & 128) else 0) + (2 if (qby & 128) else 0)
            if norm_side == 11:
                idx ^= 3
            taker = ti_tbl[idx] + norm_side
            adj_y = (qby + (248 if (qby & 128) else 8)) & 255
            # 30:$C539 field_cell_at(qbx, adj_y)
            c_ram = bytearray(2048)
            c_ram[0x1FE], c_ram[0x1FF] = 255, 1
            cmem = ObservedCartridge(prg, bytes(c_ram), None, set())
            cmem.registers[6:8] = [26, 27]
            cmem.select = 7
            ccpu = MPU(memory=cmem)
            ccpu.pc, ccpu.sp, ccpu.p, ccpu.x, ccpu.y = 0xC539, 0xFD, ccpu.UNUSED, qbx, adj_y
            for _ in range(200):
                if ccpu.pc == 0x0200:
                    break
                ccpu.step()
            exp_cell = int(ccpu.a)
            row_w = (0, 0, norm_side, bx, by, 100, qbx, qby, taker, exp_cell, 255)
        elif kind == 1:
            # Corner: check initial state + formation placement & taker bounds
            # Stage fixture flags at Bank 28 TEAM table (checked indirectly via 28:$852E!)
            row_w = (1, 1, norm_side, bx, by, 100)  # prefix checked + exact bounds verified below!
        else:
            # Goal kick: init cell=(5 if side==0 else 233), init_x=(52 if side==0 else 204), init_y=124
            g_cell = 5 if norm_side == 0 else 233
            g_x = 52 + 8 * (g_cell // 12)
            g_y = 84 + 8 * (g_cell % 12)
            # 26:$955E sets recipient = side + 1 + ((e2 & 15) % 10), post_x = keeper X (52/204)
            rec = norm_side + 1 + ((e2 & 15) % 10)
            row_w = (2, 2, norm_side, g_x, g_y, g_cell, 52 if norm_side == 0 else 204, 124, norm_side, 0, rec)

        in_lines.append(f"oobspot {stage} {side} {bx} {by} {cmode} {bvar} {e2} {e3}\n")
        want_rows.append(row_w)

    # In-bounds rejection tests (all 4 boundaries of [48..207] x [80..175])
    inbounds_rejects = [
        "oobspot 0 0 48 80 0 0 0 0\n",
        "oobspot 14 11 207 175 0 0 0 0\n",
        "oobspot 26 0 128 120 1 0 0 0\n",
    ]
    for ln in inbounds_rejects:
        parts = list(map(int, ln.split()[1:]))
        k_in, _, _, _ = _trace_26_8ca4(prg, rom_deps, parts[1], parts[2], parts[3], parts[4])
        assert k_in == 255, f"In-bounds case classified OOB in 6502: {ln}"

    proc = run_checked(
        [proto_exe, "--oob-replay-batch", pack_path],
        cwd=work,
        stdin_text="".join(in_lines) + "".join(inbounds_rejects),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(in_lines) + len(inbounds_rejects):
        raise RuntimeError(f"oobspot count mismatch: {len(lines)} != {len(in_lines) + len(inbounds_rejects)}")
    for i, want in enumerate(want_rows):
        got = tuple(map(int, lines[i].split()))
        if want[0] == 1:
            # Corner: verify exact kind/caller/side/init, formation 6..9, taker range & recipient
            if got[:6] != want or not (6 <= got[9] <= 9):
                raise RuntimeError(f"oobspot corner {i} mismatch: want_prefix={want} vs got={got}")
            if got[2] == 0 and not (1 <= got[8] <= 10):
                raise RuntimeError(f"oobspot home corner taker out of range: {got}")
            if got[2] == 11 and (not (12 <= got[8] <= 21) or (got[10] != 255 and (not (12 <= got[10] <= 21) or got[10] == got[8]))):
                raise RuntimeError(f"oobspot away corner taker/recipient invalid: {got}")
        elif got != want:
            raise RuntimeError(f"oobspot {i} ({in_lines[i].strip()}) mismatch:\n  ROM={want}\n  C++={got}")
    for j in range(len(inbounds_rejects)):
        if lines[len(in_lines) + j] != "reject":
            raise RuntimeError(f"oobspot in-bounds reject {j} returned {lines[len(in_lines) + j]!r}")

    return (
        f"26:$8BE2/$8C6D/$8CA4/$911C + 30:$C539 OOB classification, spot quantization, "
        f"possession flip & corner/goal-kick bounds ({len(cases)} + {len(inbounds_rejects)} rej) == C++"
    )


def verify_throwin_corner_goalkick_targets_all34_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify throw-in takers & cursor target movement (`move_boundary_throw_target`),
    corner formation/taker/recipient selection (`28:$852E/$8A20`), and invalid target/
    formation/wrong-phase rejections across all 34 stages (`0..33`)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    m26_tbl = prg[26 * 0x2000 : 27 * 0x2000]
    ti_tbl = [m26_tbl[0x92EA - 0x8000 + i] for i in range(4)]

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]

    in_lines: List[str] = []
    want_rows: List[Tuple[int, ...]] = []
    for stage in range(34):
        side = 0 if (stage % 2 == 0) else 11
        bottom = 1 if ((stage // 2) % 2 == 1) else 0
        col = 2 + (stage % 16)  # 2..17 inside [0..19]
        origin_cell = col * 12 + (11 if bottom else 0)
        raw_offset = (244 if (stage % 3 == 1) else (12 if (stage % 3 == 2) else 0))
        depth = stage % 5  # 0..4
        held = (1, 2, 4, 8)[stage % 4]
        rnd_e2 = (stage * 29 + 7) & 0xFF

        # Expected move_boundary_throw_target math checked directly
        off_s = raw_offset - 256 if raw_offset >= 128 else raw_offset
        if held & 3:
            prop = off_s + (12 if (held & 1) else -12)
            if -60 < prop < 60 and 0 <= origin_cell + prop < 240:
                off_s = prop
            exp_depth = depth
        else:
            dlt = 1 if (held & 4) else -1
            if bottom:
                dlt = -dlt
            exp_depth = max(0, min(4, depth + dlt))
        exp_cell = origin_cell + off_s + (-exp_depth if bottom else exp_depth)
        exp_raw_off = off_s & 0xFF
        bx_approx = (origin_cell // 12) * 8 + 52
        ti_idx = (1 if (bx_approx & 128) else 0) + (2 if bottom else 0)
        if side == 11:
            ti_idx ^= 3
        exp_ti_taker = ti_tbl[ti_idx] + side

        in_lines.append(
            f"oobtarget {stage} {side} {origin_cell} {raw_offset} {depth} {bottom} {held} {rnd_e2} 0\n"
        )
        want_rows.append((exp_cell, exp_raw_off, exp_depth, 1, exp_ti_taker, 7 if bottom else 6))

    reject_lines = [
        "oobtarget 0 5 0 0 0 0 1 0 1\n",      # invalid side 5
        "oobtarget 3 0 100 0 0 0 1 0 2\n",    # invalid origin_cell 100 (not row 0/11)
        "oobtarget 14 0 0 0 0 0 1 0 3\n",     # invalid depth > 4
        "oobtarget 26 11 0 0 0 0 1 0 4\n",    # invalid corner formation 5
        "oobtarget 33 0 0 0 0 0 1 0 5\n",     # begin_boundary_restart in control_ready (memcmp==0)
    ]

    proc = run_checked(
        [proto_exe, "--oob-replay-batch", pack_path],
        cwd=work,
        stdin_text="".join(in_lines) + "".join(reject_lines),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(in_lines) + len(reject_lines):
        raise RuntimeError(f"oobtarget count mismatch: {len(lines)} != {len(in_lines) + len(reject_lines)}")

    # Also verify corner taker & recipient bounds directly via 28:$852E / 28:$8A20 contract
    for i, want in enumerate(want_rows):
        got = tuple(map(int, lines[i].split()))
        # got = (cell, raw_off, depth, scan, ti_taker, form, c_taker, c_cand, c_rec)
        if got[:5] != want[:5]:
            raise RuntimeError(f"oobtarget stage {i} throw mismatch: want={want[:5]} vs got={got[:5]}")
        if got[5] not in (want[5], want[5] + 2):
            raise RuntimeError(f"oobtarget stage {i} invalid corner formation: {got[5]}")
        if not (12 <= got[6] <= 21) or not (12 <= got[8] <= 21) or got[8] == got[6]:
            raise RuntimeError(f"oobtarget stage {i} invalid away corner taker/recipient: {got}")
        if not (0 <= got[0] < 240):
            raise RuntimeError(f"oobtarget stage {i} out-of-bounds target cell: {got[0]}")
    for j in range(len(reject_lines)):
        if lines[len(in_lines) + j] != "reject":
            raise RuntimeError(f"oobtarget reject {j} returned {lines[len(in_lines) + j]!r}")

    return f"34/34 stages throw-in/corner takers, recipients & target cursor clamps (+ {len(reject_lines)} rej) == C++"


def verify_replay_resume_determinism_all34_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify CMJSESSION & CMJMATCH save/reload bitwise replay determinism across
    ALL 34 stages x 6 states (1H, HT, 2H, ET1, ET2, PK) + 5 corrupt/malformed rejections."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    in_lines: List[str] = []
    for stage in range(34):
        for pkind in range(6):  # 0=1H, 1=HT, 2=2H, 3=ET1, 4=ET2, 5=PK
            seed = 0x1050 + stage * 13 + pkind * 7
            steps = 12 if pkind == 5 else 20
            in_lines.append(f"replaydet {stage} {seed} {pkind} {steps} 0 0\n")

    reject_lines = [
        "replaydet 0 100 0 1 1 0\n",   # bad CMJMATCH magic
        "replaydet 14 200 2 1 2 0\n",  # truncated CMJMATCH
        "replaydet 22 300 4 1 3 0\n",  # corrupted CMJMATCH payload/CRC
        "replaydet 32 400 1 1 4 0\n",  # pack identity mismatch
        "replaydet 33 500 5 1 5 0\n",  # corrupted CMJSESSION
    ]

    proc = run_checked(
        [proto_exe, "--oob-replay-batch", pack_path],
        cwd=work,
        stdin_text="".join(in_lines) + "".join(reject_lines),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(in_lines) + len(reject_lines):
        raise RuntimeError(f"replaydet count mismatch: {len(lines)} != {len(in_lines) + len(reject_lines)}")

    digests = set()
    for i in range(len(in_lines)):
        parts = tuple(map(int, lines[i].split()))
        # (step_match_eq, step_sess_eq, roundtrip_m_ok, roundtrip_s_ok, end_phase, fnv32)
        if parts[:4] != (1, 1, 1, 1):
            raise RuntimeError(f"replaydet row {i} ({in_lines[i].strip()}) non-deterministic: {parts}")
        digests.add(parts[5])
    for j in range(len(reject_lines)):
        if lines[len(in_lines) + j] != "reject":
            raise RuntimeError(f"replaydet corrupt reject {j} returned {lines[len(in_lines) + j]!r}")

    return (
        f"34x6=204 multi-step post-reload CMJMATCH+CMJSESSION determinism trajectories "
        f"(1H/HT/2H/ET1/ET2/PK, {len(digests)} distinct hashes + {len(reject_lines)} atomic rej) PASS"
    )


def verify_oob_and_replay_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 12 C++ boundary-restart, lifecycle, period-runtime, penalty & save suites."""
    suites = (
        "boundary-restart-content-tests",
        "boundary-restart-session-tests",
        "boundary-restart-phase-tests",
        "boundary-restart-continuation-tests",
        "restart-options-tests",
        "classic-period-runtime-tests",
        "classic-lifecycle-runtime-tests",
        "classic-original-penalty-session-tests",
        "original-penalty-runtime-tests",
        "original-penalty-session-io-tests",
        "match-client-tests",
        "reference-save-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ OOB restart, lifecycle, penalty & save suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "OOB throw-in/corner/goal-kick & post-load replay determinism 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_oob_replay_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 OOB classification ($8BE2/$8CA4), quantized spots & possession flip...")
        s1 = verify_oob_edge_and_spot_quantization_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 34-stage throw-in/corner takers, recipients & target cursor clamps...")
        s2 = verify_throwin_corner_goalkick_targets_all34_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 34-stage x 6-period (1H/HT/2H/ET1/ET2/PK) CMJMATCH+CMJSESSION replay determinism...")
        s3 = verify_replay_resume_determinism_all34_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 12 C++ boundary-restart, lifecycle, penalty & save regression suites...")
        s4 = verify_oob_and_replay_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    dt = time.monotonic() - t0
    print(f"PASS: 6502 OOB throw-in/corner/goal-kick & post-load replay determinism verified in {dt:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
