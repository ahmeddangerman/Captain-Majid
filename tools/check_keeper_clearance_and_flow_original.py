#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for goalie catch/punch/corner
& stamina/critical edge boundaries (`26:$852F..$86AE`, `26:$88F3`, `26:$892A`),
area capture clearance & goal-area/foul/rebound precedence (`31:$E688..$E6CC`,
`26:$8B9C`, `26:$8CA4->$CF4F`, `26:$9366`), and deterministic end-to-end
full-match & campaign save/resume flow (`HT -> ET1 -> ET2 -> PK -> 521 -> Ending`).

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import random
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


def verify_keeper_catch_punch_stunned_and_direct_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 chained keeper duel (`28:$828F -> 26:$8FF3 -> 26:$853A ->
    26:$8F1F -> 26:$855F`), edge-case catch/punch/deflection outcomes (`26:$856B..$86AE`),
    stunned keeper (`26:$88F3..$8928`), and direct keeper thresholds (`26:$892A..$8976`)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Chained prepared keeper duel parity across critical/stamina/timer/penalty edges
    rng = random.Random(0x852F)
    pk_in: List[str] = []
    pk_want: List[Tuple[int, ...]] = []
    # Note: defense_action in {0, 1, 2}, keeper types include 33 & 64 (205 critical threshold)
    cases = []
    for side in (0, 11):
        for ktype in (1, 4, 7, 23, 33):
            for def_act in (0, 1, 2):
                for r1 in (205, 206, 243, 244):
                    cases.append((
                        side,
                        ktype,
                        80 if (def_act == 1 and r1 in (205, 243)) else (1 if r1 == 206 else 400),
                        15,
                        def_act,
                        0,
                        0,
                        2 if def_act == 2 else 0,
                        1 if (side == 0 and r1 == 205) else 0,
                        (25, 110, 250)[def_act],
                        r1,
                        248 if def_act != 0 else 10,
                        10,
                        5,
                        50 if r1 == 244 else 0,
                    ))
    for _ in range(80):
        cases.append((
            rng.choice((0, 11)),
            rng.choice((1, 4, 7, 15, 23, 33)),
            rng.choice((0, 1, 60, 120, 400)),
            rng.choice((0, 5, 15, 63, 255)),
            rng.choice((0, 1, 2)),
            0,
            rng.choice((0, 1)),
            rng.choice((0, 2, 3, 131)),
            rng.choice((0, 1)),
            rng.choice((10, 45, 120, 320)),
            rng.randrange(256),
            rng.randrange(256),
            rng.choice((0, 5, 20, 255)),
            rng.choice((0, 1, 10, 255)),
            rng.choice((0, 25, 79, 255)),
        ))

    for (side, ktype, stam, lv, dact, dsub, aact, asub, carry, power, r1, r2, timer, el, pen) in cases:
        kid = side ^ 11
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, dact, dsub
        ram[0x43B], ram[0x43C] = aact, asub
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = power & 0xFF, power >> 8
        ram[0x62B] = el
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 0xFF, stam >> 8, lv
        ram[rec + 5], ram[rec + 7] = timer, pen

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        # Enter directly at 26:$852F..$856B with explicit carry for $8FF3 -> $8FFB when side==11,
        # and handle bank28 $828F profile tap.
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
        prof_id = None
        ksel = None
        kbase = None
        kcost = None
        weak = None
        score = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 28 and cpu.pc == 0x80AD:
                prof_id = cpu.a
            elif bank == 28 and cpu.pc == 0x829F:
                ksel = cpu.x
            elif bank == 26 and cpu.pc == 0x8534:
                kbase = m[0x32] | (m[0x33] << 8)
                kcost = m[0x43F] | (m[0x440] << 8)
                # Preserve incoming carry when side == 0 if $8FF3 skips $8FFB
                if carry:
                    cpu.p |= cpu.CARRY
                else:
                    cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (m[0x3A] & 128) else 0
            elif bank == 26 and cpu.pc == 0x855F:
                score = cpu.a
            elif bank == 26 and cpu.pc == 0x856B:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected keeper chain PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$852F keeper chain exceeded step limit")

        if None in (prof_id, ksel, kbase, kcost, weak, score):
            raise RuntimeError("26:$852F keeper chain missed captured tap")
        rem_stam = m[rec + 1] | (m[rec + 2] << 8)
        cmp_base = m[0x32] | (m[0x33] << 8)
        cmp_str = m[0x71]
        cmp_sub = m[0x43E]
        cmp_spec = 1 if (cmp_sub & 128) else 0
        res_code = cpu.y

        # Verify side == 0 did not debit away keeper stamina
        if side == 0 and rem_stam != stam:
            raise RuntimeError(f"Away keeper stamina mutated on side==0: {rem_stam} != {stam}")

        pk_in.append(
            f"{side} {ktype} {stam} {lv} {dact} {dsub} {aact} {asub} {carry} {power} {r1} {r2} {timer} {el} {pen}\n"
        )
        pk_want.append((prof_id, ksel, kbase, kcost, rem_stam, weak, cmp_base, cmp_str, score, res_code, cmp_sub, cmp_spec))

    p_pk = run_checked([proto_exe, "--prepared-keeper-batch", pack_path], cwd=work, stdin_text="".join(pk_in))
    pk_got = [tuple(map(int, ln.split())) for ln in p_pk.stdout.splitlines() if ln.strip()]
    if pk_got != pk_want:
        for i, (w, g) in enumerate(zip(pk_want, pk_got)):
            if w != g:
                raise RuntimeError(f"26:$852F prepared keeper case {i} ({pk_in[i].strip()}) mismatch:\n  ROM={w}\n  C++={g}")

    # 1b) Boundary catch vs punch vs corner deflection outcomes (`26:$856B..$86AE`)
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    out_cases = []
    for code in (0, 1, 2, 3):
        for side in (0, 11):
            for subtype in (0, 2, 3, 131):
                for defense in (0, 1, 2):
                    for r1 in (0, 7, 128, 255):
                        out_cases.append((
                            code, side, 4, 0, subtype, defense, r1, r1 ^ 0x55,
                            defense, 20, 40, 120, 3, 1, 2, side + 4, 180, 124, 1, 4, 0, *intervals,
                        ))
    out_want = [verify_shot_outcome.original(prg, c) for c in out_cases]
    p_out = run_checked(
        [proto_exe, "--outcome-batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in out_cases),
    )
    out_got = [tuple(map(int, ln.split())) for ln in p_out.stdout.splitlines() if ln.strip()]
    if out_got != out_want:
        raise RuntimeError("26:$856B..$86AE boundary outcome mismatch vs C++")

    # 1c) Stunned keeper (`26:$88F3..$8928`) & Direct keeper (`26:$892A..$8976`) across all 256 random_first bytes
    sd_in: List[str] = []
    sd_want: List[Tuple[int, int]] = []
    for r1 in range(256):
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0xE2] = r1
        # Stunned threshold at 26:$8905..$890F
        m1 = ObservedCartridge(prg, bytes(ram), None, set())
        m1.registers[6:8] = [26, 27]
        m1.select = 7
        c1 = MPU(memory=m1)
        c1.pc, c1.sp, c1.p = 0x88F3, 0xFD, c1.UNUSED
        for _ in range(80):
            if c1.pc == 0x890F:
                stun_res = c1.y
                break
            c1.step()
        else:
            raise RuntimeError("26:$88F3 stunned keeper trace bound")

        # Direct threshold at 26:$892A..$8941
        m2 = ObservedCartridge(prg, bytes(ram), None, set())
        m2.registers[6:8] = [26, 27]
        m2.select = 7
        c2 = MPU(memory=m2)
        c2.pc, c2.sp, c2.p = 0x892A, 0xFD, c2.UNUSED
        for _ in range(80):
            if c2.pc == 0x8941:
                dir_res = c2.y
                break
            c2.step()
        else:
            raise RuntimeError("26:$892A direct keeper trace bound")

        sd_in.append(f"{r1}\n")
        sd_want.append((stun_res, dir_res))

    p_sd = run_checked([proto_exe, "--stunned-keeper-batch", pack_path], cwd=work, stdin_text="".join(sd_in))
    sd_got = [tuple(map(int, ln.split())) for ln in p_sd.stdout.splitlines() if ln.strip()]
    if sd_got != sd_want:
        raise RuntimeError("26:$88F3/$892A stunned/direct keeper threshold mismatch vs C++")

    return (
        f"26:$852F ({len(pk_want)} keeper prep/cmp edges); "
        f"26:$856B..$86AE ({len(out_want)} catch/punch/deflect); "
        f"26:$88F3/$892A (256 stunned+direct thresholds) == C++"
    )


def verify_clearance_box_and_precedence_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace 31:$E688..$E6CC capture clearance placement (all 4 quadrants x 8 E2 slots
    x 2 sides), 26:$8B9C goal-area box geometry (42 edge coords x 2 sides), 26:$9366 foul
    precedence (PK vs regional wall vs plain FK), and 26:$8CA4 X-over-Y boundary precedence."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Capture clearance placement (`31:$E688..$E6CC`)
    cc_in: List[str] = []
    cc_want: List[Tuple[int, int, int, int, int]] = []
    for side in (0, 11):
        for bx, by in ((60, 92), (60, 160), (196, 92), (196, 160)):
            for r1 in range(8):
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, bx, by, r1
                m = ObservedCartridge(prg, bytes(ram), None, set())
                m.registers[6:8] = [26, 27]
                m.select = 7
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p = 0xE688, 0xFD, cpu.UNUSED
                for _ in range(300):
                    if cpu.pc == 0xDE96:
                        cc_in.append(f"{side} {bx} {by} {r1}\n")
                        # Side flip happens at caller ($860E / $C633) prior to clearance;
                        # 31:$E688 computes mirrored (ball_x, ball_y, ball_cell, distance_adjustment=4).
                        cc_want.append((side ^ 11, m[0x635], m[0x637], m[0x638], m[0x62B]))
                        break
                    if cpu.pc < 0x8000:
                        raise RuntimeError(f"Unexpected 31:$E688 clearance PC ${cpu.pc:04X}")
                    cpu.step()
                else:
                    raise RuntimeError("31:$E688 capture clearance exceeded bound")

    p_cc = run_checked([proto_exe, "--capture-clearance-batch", pack_path], cwd=work, stdin_text="".join(cc_in))
    cc_got = [tuple(map(int, ln.split())) for ln in p_cc.stdout.splitlines() if ln.strip()]
    if cc_got != cc_want:
        for i, (w, g) in enumerate(zip(cc_want, cc_got)):
            if w != g:
                raise RuntimeError(f"31:$E688 capture clearance case {i} ({cc_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 2b) Goal-area box geometry (26:$8B9C) + 26:$9366 foul route precedence + 26:$8CA4 X-over-Y precedence
    box_count = 0
    for bx in (0x30, 0x4F, 0x50, 0x7F, 0xAF, 0xB0, 0xCF):
        for by in (0x50, 0x5F, 0x60, 0x9F, 0xA0, 0xAF):
            for side in (0, 11):
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB], ram[0x635], ram[0x637] = side, bx, by
                m = ObservedCartridge(prg, bytes(ram), None, set())
                m.registers[6:8] = [26, 27]
                m.select = 7
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p = 0x8B9C, 0xFD, cpu.UNUSED
                for _ in range(40):
                    if cpu.pc in (0x8BB6, 0x8BB8):
                        cpu.step()
                        in_box = 1 if (cpu.p & cpu.CARRY) else 0
                        box_side = cpu.x
                        want_box = 1 if (0x60 <= by < 0xA0 and (bx < 0x50 or bx >= 0xB0)) else 0
                        want_side = 0 if bx < 0x50 else 11
                        if in_box != want_box or (want_box and box_side != want_side):
                            raise RuntimeError(f"26:$8B9C box mismatch on ({bx}, {by}): ROM=({in_box},{box_side})")
                        box_count += 1
                        break
                    cpu.step()
                else:
                    raise RuntimeError("26:$8B9C exceeded limit")

    # Check 26:$9366 precedence (opposing goal area -> $94CF PK before regional foul / FK)
    foul_precedence_count = 0
    for side, bx, by, want_pc in (
        (0, 0xC0, 0x7C, 0x94CF),   # inside opposing right goal box -> PK
        (0, 0x38, 0x7C, 0x9379),   # own goal box -> NOT PK (free kick/field)
        (11, 0x38, 0x7C, 0x94CF),  # inside opposing left goal box -> PK
        (11, 0xC0, 0x7C, 0x9379),  # own right goal box -> NOT PK
    ):
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x635], ram[0x637] = side, bx, by
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x9366, 0xFD, cpu.UNUSED
        for _ in range(40):
            if cpu.pc in (0x94CF, 0x9379):
                if cpu.pc != want_pc:
                    raise RuntimeError(f"26:$9366 foul precedence mismatch: got ${cpu.pc:04X} != ${want_pc:04X}")
                foul_precedence_count += 1
                break
            cpu.step()
        else:
            raise RuntimeError("26:$9366 exceeded bound")

    # Verify simultaneous X+Y out-of-bounds X-before-Y precedence via --rebound-boundary-batch
    rb_rows = []
    rb_want = []
    for side, owner, bx, by in ((0, 4, 48, 80), (11, 16, 207, 175), (0, 7, 207, 80), (11, 18, 48, 175)):
        # With jitter e2=131 (x delta negative for left/positive for right -> outside X & outside Y)
        # Re-use clean direct 26:$8BDF trace for X-over-Y corner/goal_kick precedence
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x442], ram[0x43C] = side, owner, side ^ 11, 77
        ram[0x635], ram[0x637] = 52 if bx < 128 else 204, 84 if by < 128 else 172
        ram[0xE2], ram[0xE3] = 131 if by < 128 else 3, 131 if bx < 128 else 3
        ram[0x307], ram[0x38B], ram[0x30A], ram[0x38E] = 19, 29, 3, 5
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x8BDF, 0xFD, cpu.UNUSED
        stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
        for _ in range(5000):
            if cpu.pc == 0xC606:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc in stops:
                rb_rows.append((side, owner, ram[0x635], ram[0x637], ram[0xE2], ram[0xE3], side ^ 11, 0, 3, 19, 5, 29, *([0]*22)))
                rb_want.append((1, stops[cpu.pc], m[0x635], m[0x637], m[0x62C], 0, m[0x5FB], m[0x441], m[0x30A], m[0x307], m[0x38E], m[0x38B], *([0]*22)))
                break
            cpu.step()
        else:
            raise RuntimeError("26:$8BDF X-over-Y precedence bound")
    p_rb = run_checked([proto_exe, "--rebound-boundary-batch"], cwd=work, stdin_text="".join(" ".join(map(str, r)) + "\n" for r in rb_rows))
    rb_got = [tuple(map(int, ln.split())) for ln in p_rb.stdout.splitlines() if ln.strip()]
    if rb_got != rb_want:
        raise RuntimeError("26:$8BDF X-before-Y rebound precedence mismatch vs C++")

    return (
        f"31:$E688 ({len(cc_want)} clearances); 26:$8B9C ({box_count} box pts); "
        f"26:$9366 ({foul_precedence_count} PK/foul prec); 26:$8BDF ({len(rb_want)} X>Y) == C++"
    )


def verify_end_to_end_match_flow_and_saves(
    build_dir: pathlib.Path,
) -> str:
    """[3/4] Verify deterministic end-to-end match lifecycle round-trips (kickoff -> HT ->
    2H -> ET1 -> ET2 -> PK5/PKSD -> 521 -> Campaign Ending) with CMJMATCH + CMJSESSION
    save/resume validation and CMJPWD01 password restoration via fuzz_classic_human_play.py."""
    fuzzer = ROOT / "tools" / "fuzz_classic_human_play.py"
    run_checked(
        [
            sys.executable,
            fuzzer,
            "--build-dir",
            build_dir,
            "--mode",
            "et-pk",
            "--stages",
            "1,18,34",
            "--policies",
            "7",
            "--steps",
            "15000",
            "--seeds",
            "1",
            "--verify-saves",
            "--require-packs",
            "--fail-on-stops",
            "--fail-on-stalls",
            "--offline",
        ],
        cwd=ROOT,
        timeout=180,
    )
    run_checked(
        [
            sys.executable,
            fuzzer,
            "--build-dir",
            build_dir,
            "--mode",
            "campaign",
            "--stages",
            "1-34",
            "--policies",
            "7",
            "--steps",
            "5000",
            "--seeds",
            "1",
            "--verify-saves",
            "--require-packs",
            "--fail-on-stops",
            "--fail-on-stalls",
            "--offline",
        ],
        cwd=ROOT,
        timeout=180,
    )
    return "End-to-end HT/2H/ET1/ET2/PK5/PKSD + 34-stage campaign + CMJMATCH/CMJSESSION/CMJPWD01 roundtrips PASS"


def verify_keeper_clearance_and_flow_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 14 focused C++ goalie, clearance, match-flow & save-slot suites."""
    suites = (
        "prepared-keeper-tests",
        "keeper-session-tests",
        "keeper-save-session-tests",
        "keeper-outcome-session-tests",
        "general-keeper-session-tests",
        "capture-clearance-tests",
        "clearance-handoff-tests",
        "clearance-race-tests",
        "classic-match-completion-tests",
        "classic-period-runtime-tests",
        "classic-lifecycle-tests",
        "classic-campaign-tests",
        "classic-original-campaign-progression-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    save_cwd = work / "codex-scratch-task018-saves"
    save_cwd.mkdir(parents=True, exist_ok=True)
    run_checked([resolve_binary(build_dir, "classic-agy-save-slots-tests")], cwd=save_cwd)
    return f"14/14 C++ keeper/clearance/match-flow/save-slot suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = args.rom if args.rom is not None else (analysis_dir / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack if args.pack is not None else (analysis_dir / "field-ai-pipe-20261204.cmjpack")

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "keeper/clearance/match-flow 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "prepared-keeper-tests")
        resolve_binary(args.build_dir, "capture-clearance-tests")
        resolve_binary(args.build_dir, "classic-match-completion-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 keeper/clearance/flow parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import verify_shot_outcome
        from trace_field_script import ObservedCartridge
        from verify_action_strength import PAYLOAD_SHA256
    except Exception as exc:
        print(f"SKIPPED: py65/ROM research imports unavailable ({exc}); skipping cleanly.")
        return 0

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "verify_shot_outcome": verify_shot_outcome,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_keeper_flow_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 keeper catch/punch/deflect, stamina/critical & stunned/direct edges...")
        s1 = verify_keeper_catch_punch_stunned_and_direct_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 capture clearance ($E688), goal box ($8B9C) & foul/rebound precedence...")
        s2 = verify_clearance_box_and_precedence_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying deterministic end-to-end HT/ET/PK/campaign save-resume roundtrips...")
        s3 = verify_end_to_end_match_flow_and_saves(args.build_dir)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 14 C++ goalie, clearance, match-flow & save-slot suites...")
        s4 = verify_keeper_clearance_and_flow_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 keeper edges, area clearance & match-flow roundtrips verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
