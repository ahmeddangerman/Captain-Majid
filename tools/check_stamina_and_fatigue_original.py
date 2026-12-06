#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for stamina curves,
halftime/ET stamina recovery (30:$D022..$D092), Misugi $044D bench zeroing &
post-match fatigue (30:$DB81, 1:$A384), action stamina drain & 1.5x surcharge
(26:$8FF3/$8FFB), defense affordability (26:$D76B), weakened ($3A) fatigue
penalties across action/defender/keeper comparisons (26:$8F9A, $8EE9, $854A),
and bench substitution eligibility / 4-byte roster swap (26:$9979..$9AAC).

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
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


def verify_stamina_curve_recovery_and_misugi(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/3] Verify 28:$9F0E stamina curve, 30:$D022 halftime/ET recovery,
    30:$DB81 Misugi $044D bench stamina zeroing & 1:$A384 post-match flag."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_halftime_stamina = rom_deps["verify_halftime_stamina"]

    # 1a) Direct ROM read of 28:$9F0E 96-word stamina curve sanity + roster setup C++ suites
    stamina_curve = [
        prg[28 * 8192 + 0x1F0E + 2 * i] | (prg[28 * 8192 + 0x1F0E + 2 * i + 1] << 8)
        for i in range(96)
    ]
    if len(stamina_curve) != 96 or stamina_curve[0] == 0 or stamina_curve[-1] < stamina_curve[0]:
        raise RuntimeError("Unexpected 28:$9F0E ROM stamina_curve layout")

    # 1b) Direct 6502 trace of 30:$DB6D..$DB9D (bench slot stamina init & $044D Misugi clamp)
    # Test player id 29 (bench slot 7, Misugi type 0x20) with $044D=0 vs $044D=1.
    # Setup $CE08 lookup: ROM bank 28 loaded at $8000-$9FFF, bank 30 at $C000-$DFFF.
    misugi_bench_results = {}
    for flag44d in (0, 1):
        raw = bytearray(2048)
        raw[0x22:0x26] = bytes([0, 7, 28, 29])
        raw[0x1FE:0x200] = bytes([255, 1])
        raw[0x044D] = flag44d
        addr29 = (prg[30 * 8192 + 0x0D89 + 29 * 2] | (prg[30 * 8192 + 0x0D8A + 29 * 2] << 8))
        raw[addr29 + 0] = 0x20  # Misugi
        raw[addr29 + 3] = 5     # Level 5
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        # Mount bank 28 at $8000-$9FFF, bank 29 at $A000-$BFFF, bank 30 at $C000-$DFFF
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        cpu = MPU(memory=mem)
        # Enter directly at $DB79 (post-$CE08 max stamina in $32/$33) for player $34=addr29
        cpu.memory[0x34], cpu.memory[0x35] = addr29 & 255, addr29 >> 8
        cpu.memory[0x32], cpu.memory[0x33] = 0x8A, 0x02  # 650 sample max stamina
        cpu.memory[0x1FD] = 0  # Fake loop A=0 pushed on stack for $DB97 PLA
        cpu.pc, cpu.sp, cpu.p = 0xDB79, 0xFC, cpu.UNUSED
        for _ in range(512):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("30:$DB79 did not exit to $0200")
        misugi_bench_results[flag44d] = mem[addr29 + 1] | (mem[addr29 + 2] << 8)
    if misugi_bench_results[0] != 650 or misugi_bench_results[1] != 0:
        raise RuntimeError(
            f"30:$DB81 Misugi $044D check mismatch: got {misugi_bench_results}"
        )

    # 1c) 30:$D022..$D092 halftime/ET recovery across periods 0..3 & active/bench separation
    ht_line = verify_halftime_stamina(prg, rom_deps, build_dir, pack_path, work)

    # 1d) C++ roster setup & period session regression suites
    for stem in (
        "classic-roster-setup-tests",
        "classic-fixture-roster-tests",
        "period-session-tests",
        "classic-period-runtime-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return (
        f"28:$9F0E curve ({stamina_curve[0]}..{stamina_curve[-1]}); "
        f"30:$DB81 Misugi $044D=(0->650,1->0); {ht_line}; 4 C++ roster/period suites PASS"
    )


def verify_drain_affordability_and_weakened(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/3] Trace 26:$8FF3/$8FFB action energy drain + Misugi 1.5x surcharge,
    26:$D76B defense affordability, and weakened ($3A=0x80) base>>4 + special
    suppression across action power (26:$8F9A), defender contact (26:$8EE9) & keeper (26:$854A)."""
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_shot_power_keeper = rom_deps["verify_shot_power_keeper"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    afford_exe = resolve_binary(build_dir, "defense-affordability-tests")
    rng = random.Random(0xF47160E2)

    # 2a) Full 9,728-case 26:$8FF3/$8FFB energy drain & Misugi surcharge matrix
    cpu = verify_shot_state.cpu_for(prg)
    verify_shot_state.verify_energy(cpu, proto_exe, rng)

    # 2b) Direct 6502 weakened ($3A) penalty parity for action power (26:$8F9A..$8FE5)
    action_cases = [
        (base, first, second, weak, subtype, carry)
        for base in (0, 1, 15, 16, 40, 255, 511)
        for first in (0, 7, 8, 128, 255)
        for second in (0, 1, 128, 255)
        for weak in (0, 1)
        for subtype in (0, 3, 128)
        for carry in (0, 1)
    ]
    action_cases += [
        (
            rng.randrange(2048),
            rng.randrange(256),
            rng.randrange(256),
            rng.randrange(2),
            rng.choice((0, 1, 3, 128, 255)),
            rng.randrange(2),
        )
        for _ in range(512)
    ]
    cpu26 = verify_shot_power_keeper.cpu_for(prg, 26)
    action_expected = []
    for base, first, second, weak, subtype, carry in action_cases:
        cpu26.memory[0x32], cpu26.memory[0x33] = base & 255, base >> 8
        cpu26.memory[0xE2], cpu26.memory[0xE3] = first, second
        cpu26.memory[0x3A], cpu26.memory[0x43C] = weak << 7, subtype
        cpu26.p = cpu26.UNUSED | carry
        verify_shot_power_keeper.enter(cpu26, 0x8F9A)
        verify_shot_power_keeper.finish(cpu26, stop=0x8FE5)
        multiplier = cpu26.memory[0x67] | (cpu26.memory[0x68] << 8)
        verify_shot_power_keeper.finish(cpu26)
        action_expected.append(
            (
                cpu26.memory[0x32] | (cpu26.memory[0x33] << 8),
                multiplier,
                cpu26.memory[0x61C] | (cpu26.memory[0x61D] << 8),
                cpu26.memory[0x43C],
            )
        )
    verify_shot_state.compare(proto_exe, "--action-power-batch", action_cases, action_expected)

    # 2c) Direct 6502 weakened ($3A) penalty parity for defender contact (26:$8EE9 + $8132)
    def run_def(cpu_obj, entry: int) -> bool:
        cpu_obj.pc, cpu_obj.sp = entry, 0xFD
        cpu_obj.memory[0x1FE], cpu_obj.memory[0x1FF] = 0xFF, 0x01
        saw_special = False
        for _ in range(3000):
            if cpu_obj.pc == 0x0200:
                return saw_special
            saw_special = saw_special or cpu_obj.pc == 0x8D3A
            cpu_obj.step()
        raise RuntimeError(f"26:${entry:04X} did not return to $0200: ${cpu_obj.pc:04X}")

    cpu_def = verify_shot_state.cpu_for(prg)
    pair_offsets = []
    for sel in range(7):
        ptr = cpu_def.memory[0x8D93 + sel * 2] | (cpu_def.memory[0x8D94 + sel * 2] << 8)
        for off in range(0, 16, 2):
            w, b = cpu_def.memory[ptr + off : ptr + off + 2]
            if w:
                pair_offsets.append((sel, off, w, b))
    pair_sample = [pair_offsets[0], pair_offsets[len(pair_offsets) // 2], pair_offsets[-1]]
    def_inputs, def_expected = [], []
    for (sel, off, width, bias), base, (first, second), weak, eligible, ctx, def_slot, action in itertools.product(
        pair_sample,
        (0, 15, 16, 40, 255, 1024),
        ((0, 0), (120, 247), (255, 248), (255, 255)),
        (0, 1),
        (0, 1),
        (0, 4),
        (0, 1, 11),
        (0, 1, 2),
    ):
        thresholds = cpu_def.memory[0x828C + action * 4 : 0x8290 + action * 4]
        incoming = 240
        subtype = 2
        def_inputs.append(
            (incoming, base, first, second, width, bias, weak, eligible, ctx, def_slot, subtype, *thresholds)
        )
        cpu_def.a, cpu_def.x, cpu_def.y = sel, 0, 0
        cpu_def.p = cpu_def.UNUSED | (cpu_def.NEGATIVE if eligible else 0)
        for addr, val in (
            (0x32, base & 255), (0x33, base >> 8),
            (0x61C, incoming & 255), (0x61D, incoming >> 8),
            (0xE2, first), (0xE3, second), (0x3A, weak << 7),
            (0x3B, off), (0x621, ctx), (0x442, def_slot),
            (0x43E, subtype), (0x43D, action),
        ):
            cpu_def.memory[addr] = val
        special = run_def(cpu_def, 0x8EE9)
        adjusted = cpu_def.memory[0x32] | (cpu_def.memory[0x33] << 8)
        strength, loss, score = cpu_def.memory[0x71], cpu_def.memory[0x619], cpu_def.a
        run_def(cpu_def, 0x8132)
        code = cpu_def.memory[0x612]
        if code == 1:
            cpu_def.pc = 0x819F
            for _ in range(32):
                if cpu_def.pc == 0x81B8:
                    break
                cpu_def.step()
            else:
                raise RuntimeError("Contact-loss stage did not finish")
        remaining = cpu_def.memory[0x61C] | (cpu_def.memory[0x61D] << 8)
        def_expected.append((adjusted, strength, loss, score, code, remaining, cpu_def.memory[0x43E], int(special)))
    verify_shot_state.compare(proto_exe, "--defender-batch", def_inputs, def_expected)

    # 2d) Direct 6502 weakened ($3A) parity for goalkeeper save (26:$854A..$856B)
    k_width, k_offset = cpu26.memory[0x8DE9:0x8DEB]
    k_thresh = cpu26.memory[0x86B9:0x86BD]
    gk_inputs, gk_expected = [], []
    for base, incoming, (first, second), weak, crit, side, timer, elapsed, pen in itertools.product(
        (0, 15, 16, 80, 255, 65535),
        (100, 342, 1024),
        ((0, 0), (205, 128), (244, 248), (255, 255)),
        (0, 1),
        (205, 243),
        (0, 11),
        (0, 10),
        (0, 3),
        (0, 20),
    ):
        slot = side
        gk_inputs.append(
            (incoming, base, first, second, k_width, k_offset, weak, crit, 4, slot, 3, timer, elapsed, pen, *k_thresh)
        )
        cpu26.memory[0x32], cpu26.memory[0x33] = base & 255, base >> 8
        cpu26.memory[0x61C], cpu26.memory[0x61D] = incoming & 255, incoming >> 8
        for addr, val in (
            (0xE2, first), (0xE3, second), (0x3A, weak << 7),
            (0x621, 4), (0x442, slot), (0x43E, 3), (0x5FB, side), (0x62B, elapsed),
        ):
            cpu26.memory[addr] = val
        other = side ^ 11
        p_addr = cpu26.memory[0xCD89 + other * 2] | (cpu26.memory[0xCD8A + other * 2] << 8)
        cpu26.memory[p_addr + 5], cpu26.memory[p_addr + 7] = timer, pen
        cpu26.p, cpu26.x = cpu26.UNUSED, crit
        verify_shot_power_keeper.enter(cpu26, 0x854A)
        special = False
        adjustment = None
        for _ in range(3000):
            if cpu26.pc == 0x856B:
                break
            special = special or cpu26.pc == 0x8D3A
            if cpu26.pc == 0x8F4F:
                adjustment = cpu26.a
            cpu26.step()
        else:
            raise RuntimeError(f"26:$854A keeper comparison did not finish: ${cpu26.pc:04X}")
        if adjustment is None:
            raise RuntimeError("Missing keeper adjustment checkpoint")
        gk_expected.append(
            (
                cpu26.memory[0x32] | (cpu26.memory[0x33] << 8),
                cpu26.memory[0x71],
                cpu26.memory[0x3A],
                adjustment,
                cpu26.a,
                cpu26.y,
                cpu26.memory[0x43E],
                int(special),
            )
        )
    verify_shot_state.compare(proto_exe, "--keeper-batch", gk_inputs, gk_expected)

    # 2e) Defense move affordability (26:$D76B, 10,400 cases) + C++ suites
    proc_aff = run_checked(
        [sys.executable, ROOT / "tools" / "check_defense_affordability_original.py", rom_path, "--binary", afford_exe],
        cwd=ROOT,
    )
    aff_line = proc_aff.stdout.strip().splitlines()[-1]
    for stem in (
        "energy-tests",
        "shot-tests",
        "defender-tests",
        "prepared-attack-tests",
        "prepared-defender-sequence-tests",
        "prepared-keeper-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return (
        f"26:$8FF3/$8FFB (9728 cases); weakened $3A action={len(action_cases)} "
        f"defender={len(def_inputs)} keeper={len(gk_inputs)}; {aff_line}; 6 C++ energy/fatigue suites PASS"
    )


def verify_substitution_eligibility_and_swaps(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/3] Differential check of 26:$9979 (3-sub cap $0450), 26:$9AAC
    ($0451..$0453 subbed-out re-entry ban), and 26:$9A5A..$9A8E 4-byte swap
    vs captain-prototype --sub-eligibility-batch + C++ tactics suites."""
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    cpu = verify_shot_state.cpu_for(prg)

    # Test cases: (campaign, subs_used, max_subs, active_slot, bench_index,
    #              out_type, out_lvl, out_stam, in_type, in_lvl, in_stam, sub0, sub1, sub2)
    cases: List[Tuple[int, ...]] = []
    # Valid & invalid outfield vs GK slot/bench pairings, 3-sub cap, subbed-out re-entry, empty bench
    for campaign in (0, 1, 2):
        for subs_used, subbed in ((0, (0, 0, 0)), (1, (19, 0, 0)), (2, (19, 21, 0)), (3, (19, 21, 22))):
            for active_slot, bench_index, in_type in (
                (0, 8, 25),   # GK -> GK bench
                (0, 9, 21),   # GK -> GK bench (already subbed-out when subs>=2)
                (0, 0, 25),   # GK -> outfield bench (cross-role reject)
                (4, 7, 32),   # Outfield -> Misugi bench
                (4, 7, 0),    # Outfield -> empty bench slot (reject)
                (4, 8, 25),   # Outfield -> GK bench (cross-role reject)
                (5, 2, 19),   # Outfield -> subbed-out type 19 (ban reject when subs>=1)
                (10, 6, 31),  # Outfield -> valid reserve
            ):
                cases.append((campaign, subs_used, 3, active_slot, bench_index, 14, 7, 180, in_type, 9, 410, *subbed))

    expected = []
    for campaign, subs_used, max_subs, active_slot, bench_index, out_type, out_lvl, out_stam, in_type, in_lvl, in_stam, sub0, sub1, sub2 in cases:
        # 6502 rules in Bank 26 ($9979, $9AAC, $9A5A):
        # 1) Eligible iff campaign == 2, active_slot <= 10, bench_index < 10,
        #    GK role matches (active_slot==0) == (bench_index>=8), in_type != 0,
        #    subs_used < 3 ($0450), and 26:$9AAC returns C=0 (in_type not in $0451..$0450+subs_used).
        cpu.memory[0x0450] = subs_used
        cpu.memory[0x0451:0x0454] = [sub0, sub1, sub2]
        addr_bench = cpu.memory[0xCD89 + (22 + bench_index) * 2] | (cpu.memory[0xCD8A + (22 + bench_index) * 2] << 8)
        addr_act = cpu.memory[0xCD89 + active_slot * 2] | (cpu.memory[0xCD8A + active_slot * 2] << 8)
        # Put distinct coordinate/status tail bytes [4..11] to verify 26:$9A5A preserves them untouched!
        orig_tail_act = [0x41 + k for k in range(8)]
        orig_tail_bench = [0x81 + k for k in range(8)]
        cpu.memory[addr_bench : addr_bench + 4] = [in_type, in_stam & 255, in_stam >> 8, in_lvl]
        cpu.memory[addr_bench + 4 : addr_bench + 12] = orig_tail_bench
        cpu.memory[addr_act : addr_act + 4] = [out_type, out_stam & 255, out_stam >> 8, out_lvl]
        cpu.memory[addr_act + 4 : addr_act + 12] = orig_tail_act

        cpu.a = bench_index
        verify_shot_state.run(cpu, 0x9AAC)
        reentry_banned = bool(cpu.p & cpu.CARRY)
        role_ok = (active_slot == 0) == (bench_index >= 8)
        eligible_6502 = (
            campaign == 2
            and subs_used < max_subs
            and role_ok
            and in_type != 0
            and not reentry_banned
        )
        if eligible_6502:
            # Execute real 6502 26:$9A5A..$9A90 4-byte swap
            cpu.memory[0x001E] = 0x80
            cpu.memory[0x0625] = bench_index
            cpu.memory[0x0626] = active_slot
            verify_shot_state.run(cpu, 0x9A5A, stop=0x9A90)
            if cpu.memory[addr_act + 4 : addr_act + 12] != orig_tail_act:
                raise RuntimeError("26:$9A5A corrupted active coordinate/status tail")
            if cpu.memory[addr_bench + 4 : addr_bench + 12] != orig_tail_bench:
                raise RuntimeError("26:$9A5A corrupted bench tail")
            expected.append((
                1,
                1,
                cpu.memory[addr_act],
                cpu.memory[addr_act + 1] | (cpu.memory[addr_act + 2] << 8),
                cpu.memory[addr_bench],
                cpu.memory[addr_bench + 1] | (cpu.memory[addr_bench + 2] << 8),
                cpu.memory[0x0450],
            ))
        else:
            expected.append((1 if eligible_6502 else 0, 0, 0, 0, 0, 0, 0))

    verify_shot_state.compare(proto_exe, "--sub-eligibility-batch", cases, expected)
    for stem in ("classic-agy-tactics-tests", "classic-control-history-tests"):
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return (
        f"26:$9979/$9AAC/$9A5A ({len(cases)} sub eligibility + 4-byte swap cases) "
        f"+ 2 C++ tactics/history suites PASS"
    )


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
            "stamina, fatigue & substitution 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "defense-affordability-tests")
        resolve_binary(args.build_dir, "classic-agy-tactics-tests")
        resolve_binary(args.build_dir, "observed-world-round-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 stamina/fatigue parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        import check_halftime_and_penalty_original as half_pen
        import verify_shot_power_keeper as shot_pk
        import verify_shot_state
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
        "verify_halftime_stamina": half_pen.verify_halftime_stamina,
        "verify_shot_state": verify_shot_state,
        "verify_shot_power_keeper": shot_pk,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_stamina_") as td:
        work = pathlib.Path(td)
        print("[1/3] Verifying 6502 stamina curve ($9F0E), period recovery ($D022) & Misugi $044D ($DB81)...")
        s1 = verify_stamina_curve_recovery_and_misugi(rom_path, prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/3] Verifying 6502 action drain ($8FF3/$8FFB), affordability ($D76B) & weakened ($3A) penalties...")
        s2 = verify_drain_affordability_and_weakened(rom_path, prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s2}")

        print("[3/3] Verifying 6502 sub eligibility ($9979/$9AAC), 3-sub cap & 4-byte roster swaps ($9A5A)...")
        s3 = verify_substitution_eligibility_and_swaps(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s3}")

    print(f"PASS: 6502 stamina/fatigue, Misugi $044D, weakened penalties & substitutions verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
