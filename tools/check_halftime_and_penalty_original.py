#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for halftime stamina, campaign XP/levels, and penalty rules.

Compares the compiled Classic binaries in --build-dir directly against the approved
Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU execution:
  1. Halftime & pre-ET stamina recovery (30:$D022 -> observed-world-round-tests --period-stamina,
     plus classic-agy-mod-manifest-tests for compute_halftime_stamina_recovery curves).
  2. 34-stage campaign XP & level-up progression (1:$BA90, 1:$B032, 1:$BA4C, 1:$A012/$A015,
     1:$BB10/$BB1A/$BB24, 1:$A018, 2:$AA75 -> classic-progression-content-tests,
     classic-level-progression-tests, classic-original-campaign-progression-tests).
  3. Penalty order & round continuation/scoring rules (26:$95F5, 26:$9611, 26:$9623,
     26:$96CC order menu, 26:$965A, 26:$96BA, 26:$96A3 -> classic-penalty-order-tests,
     classic-penalty-round-tests).

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or py65 is absent.
"""

from __future__ import annotations

import argparse
from collections import deque
import hashlib
import os
import pathlib
import random
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Missing binary in {build_dir}: {stem}{suffix}")


def run_checked(args: Sequence[object], *, cwd: pathlib.Path, timeout: int = 60) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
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


def verify_halftime_stamina(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack: pathlib.Path,
    work: pathlib.Path,
) -> str:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    match_runtime_tests = resolve_binary(build_dir, "match-runtime-tests")
    observed_world_tests = resolve_binary(build_dir, "observed-world-round-tests")
    mod_manifest_tests = resolve_binary(build_dir, "classic-agy-mod-manifest-tests")

    session_path = work / "stamina_base.cmjsession"
    run_checked([match_runtime_tests, "--write-synthetic-pass-target", session_path], cwd=work)

    rng = random.Random(20261204)
    records = bytearray()
    for period in (0, 1, 2, 3):
        for case in range(16):
            raw = bytearray(2048)
            raw[0x22:0x26] = bytes([0, 7, 26, 27])
            raw[0x27] = period
            raw[0x1fe:0x200] = bytes([255, 1])  # RTS target 0x0200
            types = [32 if (pid == 3 and case % 2) else ((pid + case) % 34 + 1) for pid in range(11)]
            before = bytearray()
            for pid in range(11):
                stamina = rng.randrange(1201)
                addr = 0x300 + 12 * pid
                raw[addr] = types[pid]
                raw[addr + 1] = stamina & 255
                raw[addr + 2] = stamina >> 8
                raw[addr + 3] = 0  # matches synthetic session level=0
                before.extend((stamina & 255, stamina >> 8))

            mem = ObservedCartridge(prg, bytes(raw), None, set())
            mem.registers[6:8] = [26, 27]
            mem.select = 7
            cpu = MPU(memory=mem)
            cpu.pc, cpu.sp, cpu.p = 0xd022, 0xfd, cpu.UNUSED
            for _ in range(100_000):
                if cpu.pc == 0x0200:
                    break
                if cpu.pc < 0x8000:
                    raise RuntimeError(f"30:$D022 left PRG at ${cpu.pc:04X}")
                cpu.step()
            else:
                raise RuntimeError("30:$D022 exceeded instruction bound")

            after = bytes(mem[0x301 + 12 * pid + part] for pid in range(11) for part in (0, 1))
            records.extend(bytes((period,)) + bytes(types) + before + after)

    rec_path = work / "stamina_6502.bin"
    rec_path.write_bytes(bytes(records))
    stamina_proc = run_checked(
        [observed_world_tests, "--period-stamina", pack, session_path, rec_path],
        cwd=work,
    )
    mod_proc = run_checked([mod_manifest_tests], cwd=work)
    return f"{stamina_proc.stdout.strip()} (704 player slots across periods 0..3 incl. Misugi type 32); {mod_proc.stdout.strip()}"


def verify_campaign_progression(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack: pathlib.Path,
    work: pathlib.Path,
) -> str:
    export_classic_progression = rom_deps["export_classic_progression"]
    helper_memory = rom_deps["helper_memory"]
    run_helper = rom_deps["run_helper"]

    prog_content_tests = resolve_binary(build_dir, "classic-progression-content-tests")
    level_prog_tests = resolve_binary(build_dir, "classic-level-progression-tests")
    campaign_prog_tests = resolve_binary(build_dir, "classic-original-campaign-progression-tests")

    # 1. Verify 192-byte progression suffix inside private pack
    run_checked([prog_content_tests, "--private-pack", pack], cwd=work)

    prog_bytes = export_classic_progression(prg)
    thresholds = [int.from_bytes(prog_bytes[2 * i : 2 * i + 2], "little") for i in range(64)]

    # 2. Execute 1:$B032 on 6502 CPU across all 64 threshold boundaries
    probe_xps: List[int] = []
    for thr in thresholds:
        if thr > 0:
            probe_xps.append(thr - 1)
        probe_xps.append(thr)
        if thr < 65535:
            probe_xps.append(thr + 1)
    probe_xps = sorted(set(probe_xps))

    lookups: List[Tuple[int, int]] = []
    for xp in probe_xps:
        raw = bytearray(2048)
        raw[0x1fe:0x200] = bytes([255, 1])
        raw[0xe6], raw[0xe7] = xp & 255, xp >> 8
        m, cpu = helper_memory(prg, raw, 1)
        run_helper(m, cpu, 0xb032, limit=5000)
        lookups.append((xp, int(cpu.a)))

    assignments: List[Tuple[int, int, int, int]] = []
    for xp, lvl in lookups[:80]:
        for prev in (lvl, (lvl + 1) % 64, 0, 63):
            assignments.append((prev, xp, lvl, 1 if prev != lvl else 0))

    level_obs = work / "level_obs.txt"
    tokens = [str(t) for t in thresholds]
    tokens.append(str(len(lookups)))
    for xp, lvl in lookups:
        tokens.extend((str(xp), str(lvl)))
    tokens.append(str(len(assignments)))
    for prev, xp, lvl, changed in assignments:
        tokens.extend((str(prev), str(xp), str(lvl), str(changed)))
    level_obs.write_text(" ".join(tokens) + "\n", encoding="ascii")
    lvl_proc = run_checked([level_prog_tests, "--private-observations", level_obs], cwd=work)

    # 3. Execute 1:$A012 (win), 1:$A015 (loss), and 1:$A018 (stage 6/12/16 remaps) on 6502 CPU
    stage_bases = [
        int.from_bytes(prg[8192 + (0xba4c + 2 * s & 8191) : 8192 + (0xba4c + 2 * s & 8191) + 2], "little")
        for s in range(34)
    ]
    remap_rows = [list(prog_bytes[128 + 10 * r : 128 + 10 * (r + 1)]) for r in range(3)]

    lines = [
        "CMJCAMPAIGNOBS1",
        "BASES",
        " ".join(str(b) for b in stage_bases),
        "REMAPS",
        *((" ".join(str(v) for v in row)) for row in remap_rows),
        "AWARDS",
    ]
    award_lines: List[str] = []
    for stage in range(34):
        base_reward = stage_bases[stage]
        for loss in (False, True):
            for pattern in range(4):
                raw = bytearray(2048)
                raw[0x26] = stage
                raw[0x2a] = 1
                before_words = [
                    0
                    if pattern == 0
                    else 65535
                    if pattern == 1
                    else i * 5000
                    if pattern == 2
                    else min(65535, max(0, 65535 - base_reward) + (i % 2))
                    for i in range(11)
                ]
                for i, val in enumerate(before_words):
                    raw[0x454 + 2 * i] = val & 255
                    raw[0x454 + 2 * i + 1] = val >> 8
                m, cpu = helper_memory(prg, raw, 1)
                run_helper(m, cpu, 0xa015 if loss else 0xa012, limit=3000)
                after_words = [m.ram[0x454 + 2 * i] | (m.ram[0x454 + 2 * i + 1] << 8) for i in range(11)]
                award_lines.append(
                    f"A {raw[0x2a]} {stage} {int(loss)} "
                    + " ".join(str(v) for v in before_words)
                    + " "
                    + " ".join(str(v) for v in after_words)
                )
    lines.append(str(len(award_lines)))
    lines.extend(award_lines)

    remap_lines: List[str] = []
    for stage in (0, 5, 6, 11, 12, 15, 16, 17, 33):
        raw = bytearray(2048)
        raw[0x26] = stage
        before_words = [0x1000 + i * 0x111 for i in range(11)]
        for i, val in enumerate(before_words):
            raw[0x454 + 2 * i] = val & 255
            raw[0x454 + 2 * i + 1] = val >> 8
        m, cpu = helper_memory(prg, raw, 1)
        run_helper(m, cpu, 0xa018, limit=3000)
        after_words = [m.ram[0x454 + 2 * i] | (m.ram[0x454 + 2 * i + 1] << 8) for i in range(11)]
        remap_lines.append(
            f"R {stage} " + " ".join(str(v) for v in before_words) + " " + " ".join(str(v) for v in after_words)
        )
    lines.append("REMAPPINGS")
    lines.append(str(len(remap_lines)))
    lines.extend(remap_lines)
    lines.append("END")

    camp_obs = work / "campaign_obs.txt"
    camp_obs.write_text("\n".join(lines) + "\n", encoding="ascii")
    camp_proc = run_checked([campaign_prog_tests, "--private-observations", camp_obs], cwd=work)
    camp_tail = camp_proc.stdout.strip().splitlines()[-1]
    return f"192B suffix OK; {lvl_proc.stdout.strip()}; {camp_tail}"


def run_bank26_until(
    prg: bytes,
    rom_deps: dict,
    raw: bytearray,
    pc: int,
    targets: set,
    *,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    e2: int = 0,
):
    MPU = rom_deps["MPU"]
    LifecycleMemory = rom_deps["LifecycleMemory"]
    m = LifecycleMemory(prg, raw, 0)
    m.registers[6:8] = [26, 27]
    m.select = 7
    m.ram[0xe2] = e2
    m[0x1fe], m[0x1ff] = 255, 1
    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p = pc, 0xfd, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a, x, y
    for _ in range(10_000):
        if cpu.pc in targets or cpu.pc == 0x0200:
            return m, cpu
        if cpu.pc < 0x8000:
            raise RuntimeError(f"26:${pc:04X} left PRG at ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"26:${pc:04X} exceeded bound before reaching {[hex(t) for t in sorted(targets)]}")


def verify_penalty_rules(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    LifecycleTrace = rom_deps["LifecycleTrace"]
    penalty_order_tests = resolve_binary(build_dir, "classic-penalty-order-tests")
    penalty_round_tests = resolve_binary(build_dir, "classic-penalty-round-tests")

    # 1. Penalty order menu helper (26:$96CC -> 26:$981B) across 3 controlled sequences
    order_cases = (
        [128] * 6,
        [4] * 8 + [128] * 6,
        [128, 128, 64, 4, 128, 128, 128, 128, 128],
    )
    order_observations: List[Tuple[List[int], List[int]]] = []
    for keys in order_cases:
        raw = bytearray(2048)
        raw[0x430] = 0
        raw[0x624] = 0
        trace = LifecycleTrace(prg, raw, 0)
        trace.cpu.pc = 0x96cc
        trace.logical_inputs[0x973e] = deque((key & 15, key) for key in keys)
        trace.advance({(26, 0x973e)})
        for _ in keys:
            trace.advance({(26, 0x973e), (26, 0x981b)})
            if trace.at() == (26, 0x981b):
                break
        if trace.at() != (26, 0x981b):
            raise RuntimeError("26:$96CC order menu did not complete at 26:$981B")
        completed = list(trace.memory.ram[0x431:0x43b])
        order_observations.append((completed[:5], completed))

    # 2. Kicker selector (26:$9623), pair index (26:$9611), opening side (26:$95F5)
    sample_orders = (
        [1, 2, 3, 4, 5, 6, 7, 8, 9, 10],
        [10, 8, 6, 4, 2, 1, 3, 5, 7, 9],
        [5, 3, 9, 1, 7, 2, 4, 6, 8, 10],
    )
    selector_obs: List[Tuple[List[int], int, int, int]] = []
    for order in sample_orders:
        for rnd in range(20):
            for side in (0, 11):
                raw = bytearray(2048)
                raw[0x431:0x43b] = bytes(order)
                raw[0x617] = rnd
                raw[0x5fb] = side
                m, _ = run_bank26_until(prg, rom_deps, raw, 0x9623, {0x964a})
                selector_obs.append((order, rnd, side, int(m.ram[0x441])))

    pair_obs: List[Tuple[int, int]] = []
    for counter in range(24):
        raw = bytearray(2048)
        raw[0x616] = counter
        m, _ = run_bank26_until(prg, rom_deps, raw, 0x9611, {0x961e, 0x9623})
        pair_obs.append((counter, int(m.ram[0x617])))

    opening_obs: List[Tuple[int, int, int]] = []
    for e2 in (0, 1, 64, 127, 128, 129, 200, 255):
        for inc in (0, 11):
            raw = bytearray(2048)
            raw[0x5fb] = inc
            m, _ = run_bank26_until(prg, rom_deps, raw, 0x95f5, {0x9602}, a=inc, e2=e2)
            opening_obs.append((e2, inc, int(m.ram[0x5fb])))

    order_tokens: List[str] = [str(len(order_observations))]
    for sel, full in order_observations:
        order_tokens.extend(str(v) for v in sel)
        order_tokens.extend(str(v) for v in full)
    order_tokens.append(str(len(selector_obs)))
    for order, rnd, side, kicker in selector_obs:
        order_tokens.extend(str(v) for v in order)
        order_tokens.extend((str(rnd), str(side), str(kicker)))
    order_tokens.append(str(len(pair_obs)))
    for ctr, pair in pair_obs:
        order_tokens.extend((str(ctr), str(pair)))
    order_tokens.append(str(len(opening_obs)))
    for e2, inc, side in opening_obs:
        order_tokens.extend((str(e2), str(inc), str(side)))

    order_obs_path = work / "penalty_order_obs.txt"
    order_obs_path.write_text(" ".join(order_tokens) + "\n", encoding="ascii")
    order_proc = run_checked([penalty_order_tests, "--private-observations", order_obs_path], cwd=work)

    # 3. Penalty round continuation (26:$965A), credit (26:$96BA/CA), merge (26:$96A3)
    decisions: List[Tuple[int, int, int, int, int, int, int, int]] = []
    for ctr in range(14):
        side = 0 if (ctr % 2 == 0) else 11
        for g0 in range(7):
            for g1 in range(7):
                raw = bytearray(2048)
                raw[0x616] = ctr
                raw[0x5fb] = side
                raw[0x610] = g0
                raw[0x611] = g1
                m, cpu = run_bank26_until(prg, rom_deps, raw, 0x965a, {0x9611, 0x9692})
                continues = 1 if cpu.pc == 0x9611 else 0
                decisions.append(
                    (ctr, side, g0, g1, int(m.ram[0x616]), int(m.ram[0x5fb]), int(m.ram[0x3a]), continues)
                )

    tallies: List[Tuple[int, int, int, int, int, int, int]] = []
    for side in (0, 11):
        for res in (0, 1, 2):
            for g0, g1 in ((0, 0), (3, 2)):
                raw = bytearray(2048)
                raw[0x5fb] = side
                raw[0x612] = res
                raw[0x610] = g0
                raw[0x611] = g1
                if res == 0:
                    m, _ = run_bank26_until(prg, rom_deps, raw, 0x96ba, {0x96c4})
                else:
                    entry = 0x96ca if res == 1 else 0x96cb
                    m, _ = run_bank26_until(prg, rom_deps, raw, entry, {0x0200})
                tallies.append((7, side, res, g0, g1, int(m.ram[0x610]), int(m.ram[0x611])))

    merges: List[Tuple[int, int, int, int, int, int]] = []
    for b0, b1 in ((0, 0), (1, 1), (2, 2)):
        for p0, p1 in ((0, 0), (4, 3), (5, 4), (7, 8)):
            raw = bytearray(2048)
            raw[0x28], raw[0x29] = b0, b1
            raw[0x610], raw[0x611] = p0, p1
            m0, _ = run_bank26_until(prg, rom_deps, raw, 0x96a3, {0x0200}, x=0)
            raw[0x28] = m0.ram[0x28]
            m1, _ = run_bank26_until(prg, rom_deps, raw, 0x96a3, {0x0200}, x=1)
            merges.append((b0, b1, p0, p1, int(m1.ram[0x28]), int(m1.ram[0x29])))

    round_tokens: List[str] = [str(len(decisions))]
    for row in decisions:
        round_tokens.extend(str(v) for v in row)
    round_tokens.append(str(len(tallies)))
    for row in tallies:
        round_tokens.extend(str(v) for v in row)
    round_tokens.append(str(len(merges)))
    for row in merges:
        round_tokens.extend(str(v) for v in row)

    round_obs_path = work / "penalty_round_obs.txt"
    round_obs_path.write_text(" ".join(round_tokens) + "\n", encoding="ascii")
    round_proc = run_checked([penalty_round_tests, "--private-observations", round_obs_path], cwd=work)

    return f"{order_proc.stdout.strip()} | {round_proc.stdout.strip()}"


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


def main(argv: Optional[Sequence[str]] = None) -> int:
    analysis_dir = resolve_analysis_dir(ROOT)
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
        default=analysis_dir / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM in ../Captain-Majid-analysis",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=analysis_dir / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack in ../Captain-Majid-analysis",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()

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
        from export_classic_progression import export_classic_progression
        from observe_classic_lifecycle_original import LifecycleMemory, LifecycleTrace, helper_memory, run_helper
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
        "ObservedCartridge": ObservedCartridge,
        "export_classic_progression": export_classic_progression,
        "LifecycleMemory": LifecycleMemory,
        "LifecycleTrace": LifecycleTrace,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_halftime_penalty_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/3] Verifying halftime & pre-ET stamina recovery (6502 30:$D022 vs C++)...")
        stamina_summary = verify_halftime_stamina(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {stamina_summary}")

        print("[2/3] Verifying 34-stage campaign XP, level-up thresholds & remaps (6502 1:$B032/$A012/$A015/$A018 vs C++)...")
        prog_summary = verify_campaign_progression(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {prog_summary}")

        print("[3/3] Verifying penalty order & round rules (6502 26:$95F5/$9611/$9623/$96CC/$965A/$96BA/$96A3 vs C++)...")
        penalty_summary = verify_penalty_rules(prg, rom_deps, build_dir, work)
        print(f"  PASS: {penalty_summary}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 halftime, campaign XP/levels, and penalty differential checks passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
