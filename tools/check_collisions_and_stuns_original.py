#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for goalpost/crossbar rebounds,
boundary out-of-bounds restarts ($8BDF->$8C6D->$8CA4->$CF4F), field interruption
foul/stun resets ($8E33->$8E6A), defender result-3 ownership handoffs ($844B),
and multi-defender aerial/intercept chains ($89DA->$8A4F + $8FF3).

Follows the standard gracefully-optional convention: exits 0 cleanly with
SKIPPED when private ../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import random
import subprocess
import sys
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
    timeout: int = 180,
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


def verify_rebounds_and_outcomes(
    prg: bytes,
    rom_path: pathlib.Path,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[1/3] Trace 26:$856B->$861C/$8646/$85AC shot outcomes & 26:$8BDF->$8C6D->$8CA4->$CF4F
    post/crossbar rebound jitter -> throw-in / goal-kick / corner vs interior recovery."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]

    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Keeper outcome handoff (goal / turnover / rebound / catch / punch)
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    rng = random.Random(0xC0A12026)
    outcome_cases = []
    for code in range(4):
        for side in (0, 11):
            for subtype in (0, 2, 3, 131):
                for defense in (0, 1, 2):
                    for _ in range(3):
                        outcome_cases.append((
                            code, side, rng.choice((4, 5, 6)), rng.choice((0, 1, 3, 4)),
                            subtype, defense, rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(80),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), rng.randrange(256), rng.randrange(256),
                            rng.randrange(256), *intervals,
                        ))
    outcome_expected = [verify_shot_outcome.original(prg, c) for c in outcome_cases]
    proc = run_checked(
        [proto_exe, "--outcome-batch"],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in outcome_cases),
        timeout=30,
    )
    outcome_actual = [tuple(map(int, line.split())) for line in proc.stdout.splitlines()]
    if outcome_actual != outcome_expected:
        raise RuntimeError("Shot outcome 6502 parity mismatch")

    # 1b) Post/rebound jitter -> out-of-bounds restarts (goal_kick/corner/throw_in + $CF4F) & interior recovery
    # Rebound coordinates near both goalposts (x=52/204, y=120..136) and corners/sidelines, plus simultaneous X+Y out-of-bounds
    rebound_cases = []
    edge_coords = (
        # Near left goal / corners: x=52, y=80/124/175 with random offsets (-24..+24)
        (0, 3, 52, 124, 0, 131, 11, 0),
        (0, 3, 52, 124, 0, 3, 11, 0),
        (11, 19, 52, 124, 0, 131, 0, 0),
        (11, 20, 52, 124, 0, 131, 0, 128),  # special owner 20 cleanup before corner
        (11, 20, 52, 124, 0, 1, 0, 128),    # special owner 20 cleanup before interior recovery
        # Near right goal / corners
        (0, 9, 204, 124, 0, 3, 11, 0),
        (11, 14, 204, 124, 0, 3, 0, 0),
        # Sidelines (throw-in)
        (0, 5, 128, 84, 131, 0, 11, 0),
        (11, 15, 140, 172, 3, 0, 0, 0),
        # Simultaneous X+Y out of bounds (X goal_kick/corner takes precedence over Y throw_in at $8CA4)
        (0, 4, 52, 84, 131, 131, 11, 0),
        (11, 16, 204, 172, 3, 3, 0, 0),
        (0, 7, 204, 84, 131, 3, 11, 0),
        (11, 18, 52, 172, 3, 131, 0, 0),
        # Interior rebound recovery checks across stunned players
        (0, 6, 120, 124, 2, 1, 11, 0),
        (11, 15, 132, 128, 130, 129, 0, 0),
    )
    for idx, (side, owner, bx, by, e2, e3, opp, flags) in enumerate(edge_coords):
        k0_stun, k0_pen = (3, 40) if (idx % 2 == 0) else (0, 15)
        k1_stun, k1_pen = (5, 70) if (idx % 3 == 0) else (2, 10)
        statuses = [((i + idx) % 4) if (i in (1, 5, 12, 17) and i != owner) else 0 for i in range(22)]
        statuses[0] = k0_stun
        statuses[11] = k1_stun
        rebound_cases.append((
            side, owner, bx, by, e2, e3, opp, flags,
            k0_stun, k0_pen, k1_stun, k1_pen, statuses,
        ))

    def original_rebound_boundary(case):
        (side, owner, bx, by, e2, e3, opp, flags,
         k0_stun, k0_pen, k1_stun, k1_pen, statuses) = case
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x442] = side, owner, opp
        ram[0x635], ram[0x637] = bx, by
        ram[0xE2], ram[0xE3] = e2, e3
        ram[0x44C], ram[0x3F1] = flags, 182
        ram[0x600] = 0
        ram[0x5FF] = 0
        ram[0x43C] = 77
        ram[0x307], ram[0x38B] = k0_pen, k1_pen
        for pid in range(22):
            rec = 0x300 + 12 * pid
            ram[rec + 10] = statuses[pid]
            if pid not in (0, 11):
                ram[rec + 6] = 100 if pid < 11 else 156
                ram[rec + 8] = 124
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8BDF, 0xFD, cpu.UNUSED
        mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
        boundary_stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
        for _ in range(5000):
            if cpu.pc in boundary_stops:
                out_stat = [mem[0x300 + 12 * pid + 10] for pid in range(22)]
                return (
                    1, boundary_stops[cpu.pc], mem[0x635], mem[0x637], mem[0x62C],
                    1 if (flags & 128 and owner == 20 and mem[0x44C] == 0 and mem[0x3F1] == 0) else 0,
                    mem[0x5FB], mem[0x441], mem[0x30A], mem[0x307], mem[0x38E], mem[0x38B], *out_stat,
                )
            if cpu.pc == 0xC606:
                # Zero-speed movement profile leaves player positions unchanged
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0x8C2E:
                out_stat = [mem[0x300 + 12 * pid + 10] for pid in range(22)]
                return (
                    0, 255, mem[0x635], mem[0x637], mem[0x62C],
                    1 if (flags & 128 and owner == 20 and mem[0x44C] == 0 and mem[0x3F1] == 0) else 0,
                    mem[0x5FB], mem[0x441], mem[0x30A], mem[0x307], mem[0x38E], mem[0x38B], *out_stat,
                )
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected rebound PC ${cpu.pc:04X}")
            cpu.step()
        raise RuntimeError("Rebound 6502 trace exceeded limit")

    rb_expected = [original_rebound_boundary(c) for c in rebound_cases]
    rb_input = "\n".join(
        " ".join(map(str, (*c[:12], *c[12]))) for c in rebound_cases
    ) + "\n"
    rb_proc = run_checked([proto_exe, "--rebound-boundary-batch"], cwd=ROOT, stdin_text=rb_input, timeout=30)
    rb_actual = [tuple(map(int, line.split())) for line in rb_proc.stdout.splitlines()]
    if rb_actual != rb_expected:
        for i, (want, got) in enumerate(zip(rb_expected, rb_actual)):
            if want != got:
                raise RuntimeError(f"Rebound case {i} mismatch:\n  ROM={want}\n  C++={got}")

    # 1c) Dense 512-case interior loose-ball recovery parity
    run_checked([sys.executable, ROOT / "tools" / "verify_ball_recovery.py", rom_path, "--binary", proto_exe, "--cases", "512"], cwd=ROOT, timeout=60)

    # 1d) Focused rebound & outcome C++ suites
    for stem in ("shot-tests", "keeper-outcome-session-tests", "keeper-save-session-tests", "ball-recovery-tests"):
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)

    return (
        f"26:$856B->$861C ({len(outcome_cases)} shot outcomes); "
        f"26:$8BDF->$8CA4->$CF4F ({len(rebound_cases)} post/boundary/special-20 cases); "
        f"512 ball-recovery traces; 4 C++ rebound/outcome suites PASS"
    )


def verify_interruptions_and_defender_handoffs(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[2/3] Trace 26:$8E33->$8E6A (+$CF4F stun/penalty clear) & 26:$844B result-3 swaps."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_defender_outcome = rom_deps["verify_defender_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Field interruption & $CF4F full status/penalty reset parity
    fi_cases = list(itertools.product(
        (0, 1, 2, 3, 4),          # result_code
        (0, 1, 5),                # selected_defenders
        (0, 1, 11, 12),           # defender_id
        (0, 2, 4, 5, 6),          # defense_action
        (0, 11),                  # possession_side
        (0x4F, 0x50, 0xAF, 0xB0), # ball_x boundary
        (0x5F, 0x60, 0x9F, 0xA0), # ball_y boundary
        (15, 16, 63, 64),         # random_first thresholds
    ))
    # Subsample deterministically to ~576 crisp boundary combinations covering all factors
    fi_cases = [c for idx, c in enumerate(fi_cases) if idx % 20 == 0 or (c[0] == 0 and c[1] == 1 and c[7] in (15, 16, 63, 64) and c[2] in (0, 12) and c[3] in (2, 4, 5))]

    def original_field_interruption(case):
        res_code, sel_def, def_id, def_act, side, bx, by, r1 = case
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x612], ram[0x600], ram[0x442], ram[0x43D] = res_code, sel_def, def_id, def_act
        ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, bx, by, r1
        init_status = [(i * 3 + 1) & 7 for i in range(22)]
        init_kpen = [12, 34]
        ram[0x307], ram[0x38B] = init_kpen
        for pid in range(22):
            ram[0x300 + 12 * pid + 10] = init_status[pid]
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8E33, 0xFD, cpu.UNUSED
        triggered = False
        for _ in range(2000):
            if cpu.pc == 0x8E6A:
                triggered = True
            if cpu.pc == 0x8E6D:
                final_code = mem[0x612]
                has_restart = 1 if final_code == 4 else 0
                goal_area = (0x60 <= by < 0xA0) and (bx < 0x50 or bx >= 0xB0)
                area_side = 0 if bx < 0x50 else 11
                restart_route = (1 if (goal_area and area_side != side) else 0) if has_restart else 255
                restart_sit = 0 if has_restart else 255
                out_stat = [mem[0x300 + 12 * pid + 10] for pid in range(22)]
                return (
                    final_code, int(triggered), has_restart, restart_route, restart_sit,
                    *out_stat, mem[0x307], mem[0x38B],
                ), init_status, init_kpen
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected interruption PC ${cpu.pc:04X}")
            cpu.step()
        raise RuntimeError("Field interruption instruction bound exceeded")

    fi_rows = []
    fi_expected = []
    for c in fi_cases:
        exp, init_stat, init_kpen = original_field_interruption(c)
        fi_expected.append(exp)
        fi_rows.append((*c, *init_stat, *init_kpen))
    fi_proc = run_checked(
        [proto_exe, "--field-interruption-batch"],
        cwd=ROOT,
        stdin_text="\n".join(" ".join(map(str, row)) for row in fi_rows) + "\n",
        timeout=30,
    )
    fi_actual = [tuple(map(int, line.split())) for line in fi_proc.stdout.splitlines()]
    if fi_actual != fi_expected:
        for i, (want, got) in enumerate(zip(fi_expected, fi_actual)):
            if want != got:
                raise RuntimeError(f"Field interruption case {i} {fi_cases[i]}:\n  ROM={want}\n  C++={got}")

    # 2b) Result-3 defender outcome ownership swaps (26:$844B)
    def_cases = list(itertools.product((0, 11), (0, 7, 255), (0, 1, 10, 11, 12, 255), (0, 1, 2, 3)))
    def_expected = [verify_defender_outcome.original(prg, *c) for c in def_cases]
    def_rows = [(3, *c) for c in def_cases]
    def_proc = run_checked(
        [proto_exe, "--defender-outcome-batch"],
        cwd=ROOT,
        stdin_text="\n".join(" ".join(map(str, r)) for r in def_rows) + "\n",
        timeout=20,
    )
    def_actual = [tuple(map(int, line.split())) for line in def_proc.stdout.splitlines()]
    if def_actual != def_expected:
        raise RuntimeError("Defender outcome 6502 parity mismatch")

    return f"26:$8E33->$8E6A/$CF4F ({len(fi_cases)} interruption/stun cases); 26:$844B ({len(def_cases)} result-3 handoffs)"


def verify_chained_aerial_intercepts_and_suites(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[3/3] Trace multi-defender aerial chains (26:$89DA->$8A4F), special-block energy, & C++ suites."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ai_tests = resolve_binary(build_dir, "ai-action-candidate-tests")

    # Test 26:$89DA->$8A4F multi-defender cursor advance vs terminal exit across actions & ball variants
    aerial_chains = 0
    contact_cases: List[Tuple[int, ...]] = []
    contact_expected: List[str] = []
    for variant in (1, 2):
        for act in (0, 1, 2, 5, 6):
            for atk_power in (18, 96, 255):
                for r1, r2 in ((12, 200), (145, 73), (240, 250)):
                    ram = bytearray(2048)
                    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                    ram[0x5FB] = 11
                    ram[0x441] = 12
                    ram[0x43B] = 4
                    ram[0x43C] = 0
                    ram[0x44E] = variant
                    ram[0x61C], ram[0x61D] = atk_power, 0
                    ram[0x600] = 3
                    ram[0x601:0x604] = bytes([1, 2, 3])
                    ram[0x60B:0x60E] = bytes([act, 2, 1])
                    ram[0x616] = 0
                    ram[0xE2], ram[0xE3] = r1, r2
                    for slot in (1, 2, 3):
                        rec = 0x300 + 12 * slot
                        ram[rec] = 10
                        ram[rec + 1:rec + 3] = (400).to_bytes(2, "little")
                        ram[rec + 3] = 5
                    mem = ObservedCartridge(prg, bytes(ram), None, set())
                    mem.registers[6:8] = [26, 27]
                    mem[0x24], mem[0x25] = 26, 27
                    mem[0x23] = mem[0x22] | 7
                    mem.select = mem[0x23]
                    cpu = MPU(memory=mem)
                    cpu.pc, cpu.sp, cpu.p = 0x89DA, 0xFD, cpu.UNUSED
                    ignored = {0x9095, 0xC54E}
                    terminal_stop = False
                    cursor_inc = False
                    cmp_a = 0
                    for _ in range(4000):
                        if cpu.pc == 0x8A28:
                            cmp_a = cpu.a
                        if cpu.pc in ignored:
                            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                            continue
                        if cpu.pc == 0x8A4F:
                            cursor_inc = True
                            break
                        if cpu.pc == 0x8A60:
                            terminal_stop = True
                            break
                        if cpu.pc < 0x8000:
                            raise RuntimeError(f"Unexpected aerial chain PC ${cpu.pc:04X}")
                        cpu.step()
                    if act in (5, 6):
                        if not cursor_inc:
                            raise RuntimeError(f"Aerial bypass action {act} failed to advance cursor at $8A4F")
                        # Bypass actions do not debit stamina
                        if mem[0x30D] + 256 * mem[0x30E] != 400:
                            raise RuntimeError(f"Aerial bypass action {act} mutated defender stamina")
                    else:
                        if not (cursor_inc or terminal_stop):
                            raise RuntimeError("Aerial comparison failed to reach cursor advance or terminal stop")
                        res = mem[0x612]
                        if (res < 2 and not cursor_inc) or (res >= 2 and not terminal_stop):
                            raise RuntimeError(f"Aerial branch mismatch for result={res}")
                        if act == 2:
                            cost = mem[0x43F] + 256 * mem[0x440]
                            rem = mem[0x30D] + 256 * mem[0x30E]
                            p_base = mem[0x32] + 256 * mem[0x33]
                            contact_cases.append((1, 10, 400 & 255, 400 >> 8, 5, 4, 0, variant, 2, 0, atk_power, r1, r2))
                            contact_expected.append(
                                f"{rem} {cost} {mem[0x445]} {p_base} {mem[0x71]} {mem[0x619]} "
                                f"{cmp_a} {mem[0x612]} {mem[0x43E]} {mem[0x61C] + 256 * mem[0x61D]}"
                            )
                    aerial_chains += 1

    # Verify native aerial contact oracle batch against ai-action-candidate-tests + C++ suites
    c_proc = run_checked(
        [ai_tests, "--contact", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, row)) + "\n" for row in contact_cases),
        timeout=60,
    )
    c_actual = [line.strip() for line in c_proc.stdout.splitlines()]
    if c_actual != contact_expected:
        for i, (want, got) in enumerate(zip(contact_expected, c_actual)):
            if want != got:
                raise RuntimeError(f"Aerial contact case {i} {contact_cases[i]}:\n  ROM={want}\n  C++={got}")
    run_checked([ai_tests], cwd=ROOT, timeout=60)
    cpp_suites = (
        "field-interruption-tests",
        "defender-outcome-tests",
        "defender-selection-tests",
        "defender-sequence-tests",
        "field-encounter-session-tests",
        "general-pass-session-tests",
        "clearance-race-tests",
    )
    for stem in cpp_suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)

    return f"26:$89DA->$8A4F ({aerial_chains} aerial chain steps); ai-action-candidate + {len(cpp_suites)} C++ collision/stun/chain suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    analysis = resolve_analysis_dir(ROOT)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=analysis / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese NES ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=analysis / "field-ai-pipe-20261204.cmjpack",
        help="Path to private CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "collisions, stuns & rebounds 6502 parity skipped cleanly."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
        import verify_shot_outcome
        import verify_ball_recovery
        import verify_defender_outcome
    except ImportError as exc:
        print(f"SKIPPED: Optional 6502 verification dependency missing ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES ROM identity: {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_ball_recovery": verify_ball_recovery,
        "verify_defender_outcome": verify_defender_outcome,
    }

    t0 = time.monotonic()
    print("[1/3] Verifying 6502 post/crossbar rebounds, boundary restarts & loose-ball recovery...")
    s1 = verify_rebounds_and_outcomes(prg, rom_path, rom_deps, build_dir)
    print(f"  PASS: {s1}")

    print("[2/3] Verifying 6502 field interruption/foul resets ($8E33->$8E6A/$CF4F) & result-3 swaps...")
    s2 = verify_interruptions_and_defender_handoffs(prg, rom_deps, build_dir)
    print(f"  PASS: {s2}")

    print("[3/3] Verifying 6502 multi-defender aerial chains ($89DA->$8A4F) & collision/stun C++ suites...")
    s3 = verify_chained_aerial_intercepts_and_suites(prg, rom_deps, build_dir, pack_path)
    print(f"  PASS: {s3}")

    print(f"PASS: 6502 rebounds, interruptions/stuns & multi-defender chains verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
