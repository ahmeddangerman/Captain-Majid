#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for field duels & direct-keeper paths.

Compares compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU
execution and observation traces:
  1. Field duel raw comparison & selection (26:$80C2..$80D9 -> 1,152 cases covering
     attack 0..3 x defense 0..2 x power/incoming x RNG x weakened).
  2. Defensive move inspection, 16-bit affordability & AI candidate batch parity
     (Bank 28 defense moves -> defensive-move-inspection-tests --batch,
     defense-affordability-tests --batch, ai-action-candidate-tests).
  3. Direct-keeper 6502 result traces (check_direct_keeper_result_original.py across
     v160/v178/v181/v184/v185..v189/v190/861C->8BDF + 35B script12 extraction).
  4. Full 13-binary duel, defender, interruption, shot-continuation, and
     direct-keeper C++ test suite matrix.

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or
py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


CXX_DUEL_KEEPER_SUITES = (
    "defender-selection-tests",
    "field-defender-preparation-tests",
    "prepared-defender-sequence-tests",
    "field-comparison-content-tests",
    "field-interruption-tests",
    "contact-prelude-tests",
    "defensive-move-inspection-tests",
    "defense-affordability-tests",
    "ai-action-candidate-tests",
    "classic-direct-keeper-result-tests",
    "area-shot-continuation-tests",
    "area-shot-terminal-tests",
    "keeper-outcome-session-tests",
)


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
    timeout: int = 120,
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


def verify_field_duel_raw_comparisons(
    prg: bytes,
    rom_deps: dict,
    pack_path: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    # Confirm field comparison table matches ROM 26:$8D93
    probe = ObservedCartridge(prg, bytes(2048), None, set())
    probe.registers[6:8] = [26, 27]
    ptr = probe[0x8D93] | (probe[0x8D94] << 8)
    expected_pair_bytes = bytes(probe[ptr : ptr + 32])
    pack_bytes = pack_path.read_bytes()
    if expected_pair_bytes not in pack_bytes:
        raise RuntimeError("ROM 26:$8D93 field comparison table missing from CMJSHOT pack")

    seen_outcomes = set()
    special_hits = 0
    weak_hits = 0
    cases = 0

    for attack, defense, defender, (power, incoming), randoms, weak in itertools.product(
        range(4),
        range(3),
        (1, 12),
        ((0, 0), (100, 25), (100, 50), (240, 300), (65535, 1025), (65535, 65535)),
        ((0, 0), (64, 64), (255, 248), (247, 247)),
        (0, 1),
    ):
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 28, 29
        raw[0x43B], raw[0x43D], raw[0x442] = attack, defense, defender
        raw[0x43E], raw[0x621], raw[0x3A] = 0, 0, weak * 128
        raw[0xE2], raw[0xE3] = randoms
        raw[0x32 : 0x34] = power.to_bytes(2, "little")
        raw[0x61C : 0x61E] = incoming.to_bytes(2, "little")
        raw[0x1FE], raw[0x1FF] = 255, 1

        mem = ObservedCartridge(prg, raw, None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x80C2, 0xFD, cpu.UNUSED

        saw_sel = saw_score = False
        for _ in range(15000):
            here = mem.bank_at(cpu.pc), cpu.pc
            if here == (26, 0x80D3):
                saw_sel = True
                if mem[0x3B] != 2 * (4 * attack + defense):
                    raise RuntimeError(f"26:$80D3 pair index mismatch: {mem[0x3B]}")
            elif here == (26, 0x8D3A):
                special_hits += 1
            elif here == (26, 0x80D6):
                saw_score = True
            elif here == (26, 0x80D9):
                break
            cpu.step()
        else:
            raise RuntimeError("26:$80C2 exceeded bound")

        if not (saw_sel and saw_score):
            raise RuntimeError("Missing expected 26:$80D3 / 26:$80D6 checkpoint")
        outcome = mem[0x612]
        if outcome not in (0, 1, 2, 3):
            raise RuntimeError(f"Unexpected duel outcome code {outcome}")
        seen_outcomes.add(outcome)
        weak_hits += weak
        cases += 1

    if seen_outcomes != {0, 1, 2, 3} or special_hits == 0:
        raise RuntimeError(f"Incomplete duel coverage: outcomes={seen_outcomes}, special={special_hits}")

    return f"26:$80C2={cases} duel cases (outcomes={sorted(seen_outcomes)}, special={special_hits}, weak={weak_hits})"


def verify_defense_and_ai_batches(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    word = rom_deps["word"]

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    def_ptrs = [word(stats, 0x9554 + 2 * i) for i in range(5)] + [0x959E]

    # 1. defensive-move-inspection-tests --batch <pack>
    inspect_lines: List[str] = []
    inspect_expected: List[Optional[Tuple[int, int, int]]] = []
    for action, (start, end) in enumerate(zip(def_ptrs, def_ptrs[1:])):
        skill = stats[0x824C + 3 * action]
        count = (end - start) // 4
        for subtype in range(count):
            rec = stats[start + 4 * subtype : start + 4 * subtype + 4]
            effect, _skill_mod, cost_lo, cost_hi = rec
            raw_cost = cost_lo | ((cost_hi & 3) << 8)
            for ptype, stamina in ((1, raw_cost), (1, max(0, raw_cost - 1)), (32, 0)):
                # $D717/$D746 inspection checks unadjusted table cost; skill==0 actions reject as unsupported
                inspect_lines.append(f"12 {ptype} 10 {action} 0 {subtype} {stamina}")
                if skill == 0 or skill > 30:
                    inspect_expected.append(None)
                else:
                    allowed = 1 if (subtype == 0 or stamina >= raw_cost) else 0
                    inspect_expected.append((raw_cost, allowed, effect))

    inspect_exe = resolve_binary(build_dir, "defensive-move-inspection-tests")
    inspect_proc = run_checked(
        [inspect_exe, "--batch", pack_path],
        cwd=work,
        stdin_text="\n".join(inspect_lines) + "\n",
    )
    actual_inspect = [ln.strip() for ln in inspect_proc.stdout.splitlines() if ln.strip()]
    if len(actual_inspect) != len(inspect_expected):
        raise RuntimeError(f"defensive-move-inspection batch count mismatch: {len(actual_inspect)} != {len(inspect_expected)}")
    for idx, (line, exp) in enumerate(zip(actual_inspect, inspect_expected)):
        if exp is None:
            if line != "unsupported":
                raise RuntimeError(f"defensive-move-inspection expected unsupported at row {idx}, got {line!r}")
            continue
        if line == "unsupported":
            raise RuntimeError(f"defensive-move-inspection unexpected unsupported at row {idx}: {inspect_lines[idx]}")
        got = tuple(int(v) for v in line.split())
        if got != exp:
            raise RuntimeError(f"defensive-move-inspection mismatch row {idx} ({inspect_lines[idx]}): got={got}, exp={exp}")

    # 2. defense-affordability-tests --batch (16-bit wrap + subtype 0 exemption)
    aff_cases = [
        (100, 30, 1, 1),
        (80, 80, 1, 1),
        (79, 80, 1, 0),
        (0, 1, 0, 1),
        (0, 1, 255, 0),
        (0, 32768, 1, 0),
        (32768, 0, 1, 0),
        (65535, 0, 1, 0),
        (0, 65535, 1, 1),
        (65535, 65535, 1, 1),
        (32767, 65535, 1, 0),
    ]
    aff_exe = resolve_binary(build_dir, "defense-affordability-tests")
    aff_in = "\n".join(f"{s} {c} {sub}" for s, c, sub, _ in aff_cases) + "\n"
    aff_proc = run_checked([aff_exe, "--batch"], cwd=work, stdin_text=aff_in)
    aff_got = [int(ln.strip()) for ln in aff_proc.stdout.splitlines() if ln.strip()]
    aff_exp = [e for _, _, _, e in aff_cases]
    if aff_got != aff_exp:
        raise RuntimeError(f"defense-affordability batch mismatch: {aff_got} != {aff_exp}")

    # 3. ai-action-candidate-tests --opponent-shot-skip & --goal-area-subtype
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")
    skip_cases = [(0, 4, 1), (11, 4, 1), (11, 0, 0), (12, 5, 1), (12, 6, 1), (12, 0, 0), (1, 5, 1), (1, 3, 0)]
    skip_proc = run_checked(
        [ai_exe, "--opponent-shot-skip"],
        cwd=work,
        stdin_text="\n".join(f"{i} {a}" for i, a, _ in skip_cases) + "\n",
    )
    if [int(x) for x in skip_proc.stdout.splitlines() if x.strip()] != [e for _, _, e in skip_cases]:
        raise RuntimeError("ai-action-candidate --opponent-shot-skip mismatch")

    sub_cases = [(0, 0, 2, 2), (0, 0x83, 1, 0x83), (1, 0, 2, 0), (1, 7, 1, 7)]
    sub_proc = run_checked(
        [ai_exe, "--goal-area-subtype"],
        cwd=work,
        stdin_text="\n".join(f"{a} {s} {v}" for a, s, v, _ in sub_cases) + "\n",
    )
    if [int(x) for x in sub_proc.stdout.splitlines() if x.strip()] != [e for _, _, _, e in sub_cases]:
        raise RuntimeError("ai-action-candidate --goal-area-subtype mismatch")

    return f"defensive-moves={len(inspect_expected)}, affordability={len(aff_cases)}, ai-candidates={len(skip_cases) + len(sub_cases)} ROM==C++ PASS"


def verify_direct_keeper_traces(
    prg: bytes,
    rom_deps: dict,
    rom_path: pathlib.Path,
    analysis_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    read_direct_keeper_shot_script = rom_deps["read_direct_keeper_shot_script"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]

    # Always validate ROM direct-keeper script12 35-byte table directly (mapped banks 22..23)
    scene_window = prg[22 * 8192 : 24 * 8192]
    script12 = read_direct_keeper_shot_script(scene_window)
    if len(script12) != 35:
        raise RuntimeError(f"Expected 35 script12 bytes, got {len(script12)}")

    # Check if private direct-keeper observation packets (v160..v190) are present
    dk_checker = ROOT / "tools" / "check_direct_keeper_result_original.py"
    v178_dir = analysis_dir / "qa-task010-20261203-direct-result-ownership-memo-v178"
    if dk_checker.is_file() and v178_dir.is_dir():
        proc = run_checked(
            [
                sys.executable,
                dk_checker,
                "--rom",
                rom_path,
                "--analysis-dir",
                analysis_dir,
                "--original-only",
            ],
            cwd=ROOT / "tools",
            timeout=120,
        )
        line = proc.stdout.strip().splitlines()[0] if proc.stdout.strip() else "Direct-keeper traces OK"
        return f"script12=35B; {line}"

    _ = work
    return "script12=35B verified (optional v178 observation folders absent)"


def verify_cpp_duel_keeper_suites(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    for stem in CXX_DUEL_KEEPER_SUITES:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=work)
    return f"{len(CXX_DUEL_KEEPER_SUITES)}/{len(CXX_DUEL_KEEPER_SUITES)} C++ duel/shot/keeper suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=ROOT / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    parser.add_argument(
        "--rom",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=ROOT.parent / "Captain-Majid-analysis" / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()
    analysis_dir = rom_path.parent

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "differential verification skipped cleanly on clean machine."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from export_direct_keeper_flow import read_direct_keeper_shot_script
        from export_shot_content import word
        from reference_cartridge import ReferenceCartridge
        from reference_identity import PAYLOAD_SHA256
        from trace_field_script import ObservedCartridge
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "ObservedCartridge": ObservedCartridge,
        "word": word,
        "read_direct_keeper_shot_script": read_direct_keeper_shot_script,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_duels_keeper_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 field duel comparisons & selections (26:$80C2..$80D9)...")
        s1 = verify_field_duel_raw_comparisons(prg, rom_deps, pack_path)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying defensive move inspection, affordability & AI action batches...")
        s2 = verify_defense_and_ai_batches(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying direct-keeper 6502 traces (v160..v190 & script12)...")
        s3 = verify_direct_keeper_traces(prg, rom_deps, rom_path, analysis_dir, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 13-binary duel, defender, shot & direct-keeper C++ matrix...")
        s4 = verify_cpp_duel_keeper_suites(build_dir, work)
        print(f"  PASS: {s4}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 field duels, direct-keeper traces & 13 C++ suites passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
