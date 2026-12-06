#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for:
  1. All 34 stages' starting formations, kickoff coordinates (26:$DC07), captain flags & GK slots,
  2. Offensive/defensive tactics, live/halftime substitutions & swap energy/stat continuity,
  3. ClassicSaveSlotManager (CMJSLOTS) & Stage 1 -> Stage 34 campaign roster persistence.

Gracefully skips with exit code 0 when private ../Captain-Majid-analysis ROM/pack,
py65, or build binaries are absent.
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
    if (sibling / "field-ai-pipe-20261204.cmjpack").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "field-ai-pipe-20261204.cmjpack").is_file():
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


def verify_34stage_formations_and_kickoffs(
    prg: bytes,
    pack_path: pathlib.Path,
    rom_path: pathlib.Path,
    build_dir: pathlib.Path,
    rom_deps: dict,
) -> str:
    """Verify ROM 26:$DC07 kickoff placement across all 34 stages' home/away formations
    and full 4x4x2 matrix vs kickoff-formation-tests --batch, plus check_all34_stages_original."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]

    kf_exe = resolve_binary(build_dir, "kickoff-formation-tests")
    all34_exe = resolve_binary(build_dir, "classic-all34-stages-tests")

    # 1) Full 34-stage ROM roster/formation/tactic/GK differential matrix
    run_checked(
        [
            sys.executable,
            ROOT / "tools" / "check_all34_stages_original.py",
            "--rom",
            rom_path,
            "--pack",
            pack_path,
            "--exe",
            all34_exe,
        ],
        cwd=ROOT,
        timeout=120,
    )

    # 2) Extract 46 home seeds & 34 opponent team records directly from ROM
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    seeds = raw_catalog[:46]
    offset = 47
    stage_away_formations: List[int] = []
    for _ in range(34):
        length = raw_catalog[offset + 1]
        rec = raw_catalog[offset + 2 : offset + 2 + length]
        stage_away_formations.append(rec[0] & 0x0F)
        offset += 2 + length

    ref = ReferenceCartridge(prg)
    ref.registers[6:8] = [26, 27]
    on_ball = [ref[i] for i in range(0xDC87, 0xDCB3)]
    off_ball = [ref[i] for i in range(0xDCB3, 0xDCDF)]

    rng = random.Random(0x34F0)
    combos: List[Tuple[int, int, int, int]] = []
    # Every stage 0..33 exact home_formation & away_formation on both kickoff sides
    for stage in range(34):
        home_form = seeds[45] if stage >= 16 else (seeds[11] if stage >= 12 else (seeds[23] if stage >= 6 else seeds[11]))
        away_form = stage_away_formations[stage]
        combos.append((0, home_form, away_form, stage))
        combos.append((11, home_form, away_form, stage))
    # Exhaustive 2 x 4 x 4 matrix
    for side in (0, 11):
        for left in range(4):
            for right in range(4):
                combos.append((side, left, right, -1))

    native_inputs: List[str] = []
    expected: List[List[int]] = []
    for side, left, right, _stage in combos:
        ram = bytearray(2048)
        ram[0x5FB] = side
        ram[0x2C] = left
        ram[0x2E] = right
        positions: List[int] = []
        for slot in range(22):
            x = rng.randrange(65536)
            y = rng.randrange(65536)
            positions.extend((x, y))
            base = 0x300 + slot * 12
            ram[base + 5 : base + 7] = x.to_bytes(2, "little")
            ram[base + 7 : base + 9] = y.to_bytes(2, "little")
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xDC07, 0xFD, cpu.UNUSED
        mem[0x1FE], mem[0x1FF] = 255, 1
        for _ in range(20_000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("26:$DC07 kickoff formation exceeded instruction bound")
        vals: List[int] = []
        for slot in range(22):
            base = 0x300 + slot * 12
            vals.extend((mem[base + 5] | (mem[base + 6] << 8), mem[base + 7] | (mem[base + 8] << 8)))
        native_inputs.append(" ".join(map(str, (side, left, right, *on_ball, *off_ball, *positions))) + "\n")
        expected.append(vals)

    proc = run_checked([kf_exe, "--batch"], cwd=ROOT, stdin_text="".join(native_inputs), timeout=60)
    actual = [[int(v) for v in ln.split()] for ln in proc.stdout.splitlines()]
    if actual != expected:
        raise RuntimeError("26:$DC07 kickoff formation coordinate mismatch against kickoff-formation-tests --batch")

    return f"All 34 stage rosters/formations + {len(combos)} 6502 26:$DC07 placements (22 slots each) PASS"


def verify_tactics_subs_and_team_continuity(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Verify offensive/defensive tactics, substitution/swap continuity, and 6502
    captain/substituted player stamina drain parity."""
    from verify_shot_state import cpu_for, run as run_shot_energy

    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    prototype = resolve_binary(build_dir, "captain-prototype")
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    seeds = raw_catalog[:46]
    # Include all unique home starter + bench types + Misugi captain/special types
    home_types = sorted(set(seeds[:11]) | set(seeds[12:23]) | set(seeds[24:35]) | set(seeds[35:45]) | {32})

    cases: List[Tuple[int, int, int, int, int, int, int, int]] = []
    for ptype in home_types:
        for stam in (0, 60, 180, 450):
            for cost, action, subtype in ((0, 0, 0), (120, 0, 3), (180, 1, 128), (280, 2, 0)):
                cases.append((stam, cost, ptype, 0, action, subtype, 0, 0))
                cases.append((stam, cost, ptype, 0, action, subtype, 1, 1))

    cpu = cpu_for(prg)
    expected: List[str] = []
    batch_lines: List[str] = []
    for stam, cost, ptype, side, action, subtype, wrapper, carry in cases:
        cpu.memory[0x34:0x36] = [0, 3]
        cpu.memory[0x300:0x303] = [ptype, stam & 0xFF, stam >> 8]
        cpu.memory[0x43F:0x441] = [cost & 0xFF, cost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, action), (0x43C, subtype), (0x3A, 255)):
            cpu.memory[addr] = val
        run_shot_energy(cpu, 0x8FF3 if wrapper else 0x8FFB, carry=carry)
        rem = cpu.memory[0x301] | (cpu.memory[0x302] << 8)
        adj_cost = cpu.memory[0x43F] | (cpu.memory[0x440] << 8)
        weak = int(bool(cpu.memory[0x3A] & 128))
        out_carry = cpu.p & cpu.CARRY
        expected.append(f"{rem} {adj_cost} {weak} {out_carry}")
        batch_lines.append(f"{stam} {cost} {ptype} {side} {action} {subtype} {wrapper} {carry}\n")

    proc = run_checked([prototype, "--energy-batch"], cwd=ROOT, stdin_text="".join(batch_lines), timeout=60)
    if proc.stdout.splitlines() != expected:
        raise RuntimeError("26:$8FF3/$8FFB sub/captain home energy batch mismatch")

    suites = (
        "classic-agy-tactics-tests",
        "classic-agy-mod-roster-tests",
        "classic-roster-setup-tests",
        "classic-original-roster-progression-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)

    return f"Subs/swaps/home-captain energy ({len(cases)} 6502 cases, {len(home_types)} types) + {len(suites)} tactics/roster C++ suites PASS"


def verify_save_slots_and_campaign_persistence(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Verify ClassicSaveSlotManager (CMJSLOTS), campaign roster seed transitions (02:$A855/$A86E),
    and Stage 1 -> Stage 34 ending completion C++ suites."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]

    # Cross-check ROM Bank 2 seed table vs catalog header (46 bytes) & act transitions
    bank2 = ReferenceCartridge(prg)
    bank2.registers[6:8] = [0, 2]
    rom_seeds = bytes(bank2[0xAA47:0xAA75])
    cat_seeds = export_classic_fixture_catalog(prg, tuple(range(34)))[:46]
    if rom_seeds != cat_seeds:
        raise RuntimeError("02:$AA47 home/reserve seeds mismatch against exported catalog")

    suites = (
        "classic-agy-save-slots-tests",
        "classic-original-campaign-progression-tests",
        "classic-campaign-tests",
        "classic-completion-runtime-tests",
        "classic-fixture-catalog-tests",
    )
    with tempfile.TemporaryDirectory(prefix="tactics_save_slots_") as tmp:
        slots_cwd = pathlib.Path(tmp) / "codex-scratch-task018-saves"
        slots_cwd.mkdir(parents=True, exist_ok=True)
        for stem in suites:
            run_checked(
                [resolve_binary(build_dir, stem)],
                cwd=slots_cwd if stem == "classic-agy-save-slots-tests" else ROOT,
                timeout=60,
            )

    return f"02:$AA47 seeds/acts + CMJSLOTS & {len(suites)} campaign/save-slot C++ suites PASS"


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
            "tactics & formations 6502 parity skipped cleanly."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 dependency ({exc}).")
        return 0

    from export_classic_fixture_catalog import export_classic_fixture_catalog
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
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
    }

    started = time.monotonic()

    print("[1/3] Verifying 34-stage starting formations, 26:$DC07 kickoff slots, captain/GK assignments...")
    s1 = verify_34stage_formations_and_kickoffs(prg, pack_path, rom_path, build_dir, rom_deps)
    print(f"  PASS: {s1}")

    print("[2/3] Verifying tactics, subs/swaps & substituted home-player 6502 energy continuity...")
    s2 = verify_tactics_subs_and_team_continuity(prg, rom_deps, build_dir)
    print(f"  PASS: {s2}")

    print("[3/3] Verifying ClassicSaveSlotManager (CMJSLOTS) & 34-stage campaign roster persistence...")
    s3 = verify_save_slots_and_campaign_persistence(prg, rom_deps, build_dir)
    print(f"  PASS: {s3}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 formations, tactics/subs & CMJSLOTS/campaign verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
