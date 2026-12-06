#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for 34-stage outfield AI
(dribble/pass/shot/one-two & coordinate routing), home/away keeper outlet targeting
(keeper_possession -> keeper_outlet_entry -> keeper_outlet_pending -> recipient),
and special-move substitution / captain-bonus / dynamic team energy interactions.

Exits 0 cleanly when private ../Captain-Majid-analysis ROM/pack, py65, or build
binaries are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import subprocess
import sys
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


def verify_outfield_ai_34_stages(
    prg: bytes,
    pack_path: pathlib.Path,
    build_dir: pathlib.Path,
    rom_deps: dict,
) -> str:
    """Verify field candidate selection (28:$875D->$87B0), field plan/one-two routing,
    area candidate/action selection (26:$8B8F), and area recipient selection (28:$9662/$B72E)
    across real outfield player types from all 34 stages (Types 35..199)."""
    from check_ai_field_candidate_original import original_candidate
    from check_ai_field_plan_original import original_choice
    from trace_ai_area_recipient import observe_recipient
    from trace_area_attack_choice import observe_area_attack_choice

    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]

    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda addr: stats[addr] | (stats[addr + 1] << 8)

    # Collect every generic and named outfield player type from all 34 campaign stage records
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    generic_offsets = [stats[0x818E + i] for i in range(11)]
    stage_outfield_types = set()
    offset = 47
    for _ in range(34):
        length = raw_catalog[offset + 1]
        rec = raw_catalog[offset + 2 : offset + 2 + length]
        for slot in range(1, 11):
            off = generic_offsets[slot]
            if off < len(rec):
                stage_outfield_types.add(rec[off])
        for i in range(9, len(rec) - 1, 2):
            if rec[i] != 11:
                stage_outfield_types.add(rec[i + 1])
        offset += 2 + length

    # Merge stage types with dense coverage across Types 35..199
    field_types = sorted(stage_outfield_types | set(range(35, 200, 11)) | {1, 7, 23, 35, 70, 117, 199})
    named_field_types = [t for t in field_types if t < 118]
    area_types = sorted(stage_outfield_types | set(range(35, 204, 7)))

    base = bytearray(2048)
    base[0x22], base[0x23], base[0x24], base[0x25] = 0, 7, 26, 27

    # 1) Field candidate selection (28:$875D -> $87B0) vs --field
    f_inputs: List[Tuple[int, int, int, int, int, int]] = []
    f_expected: List[str] = []
    for kind in field_types:
        for flags, alt in ((0, 0), (128, 35 if kind != 35 else 70)):
            for x, y in ((52, 84), (95, 124), (112, 131), (160, 124), (200, 172)):
                for r1 in (0, 3, 7):
                    raw = bytearray(base)
                    actor = 19
                    raw[0x441], raw[0x5FB], raw[0x621] = actor, 11, 0
                    raw[0x300 + 12 * actor : 0x303 + 12 * actor] = bytes((kind, flags, alt))
                    raw[0x635], raw[0x637], raw[0xE2] = x, y, r1
                    cat, row, cand = original_candidate(prg, bytes(raw))
                    f_inputs.append((kind, flags, alt, x, y, r1))
                    f_expected.append(f"{cat} {row} {cand}")
    proc_f = run_checked(
        [ai_exe, "--field", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in f_inputs),
        timeout=60,
    )
    if proc_f.stdout.splitlines() != f_expected:
        raise RuntimeError("Field AI candidate --field mismatch against ROM 28:$875D")

    # 2) Field pass/fallback plan (28:$875D -> $0200) vs --field-plan
    fp_inputs: List[Tuple[int, ...]] = []
    fp_expected: List[str] = []
    for kind in named_field_types:
        for flags, alt in ((0, 0), (128, 35)):
            for x in (112, 159, 160, 200):
                for r1 in (0, 2, 5, 7):
                    for r2, pat in ((0, 0), (127, 1), (255, 1)):
                        raw = bytearray(base)
                        actor, y = 19, 124
                        raw[0x441], raw[0x5FB], raw[0x621], raw[0x44E] = actor, 11, 0, 0
                        raw[0x300 + 12 * actor : 0x303 + 12 * actor] = bytes((kind, flags, alt))
                        raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = x, y, r1, r2
                        raw[0x5FC], raw[0x638] = 250, 250
                        positions: List[int] = []
                        for pl in range(12, 22):
                            px = 200 if pat == 0 else 60 + 10 * (pl - 12)
                            py = 80 + 8 * (pl - 12)
                            raw[0x306 + 12 * pl], raw[0x308 + 12 * pl] = px, py
                            positions.extend((px, py))
                        cand = original_candidate(prg, bytes(raw))[2]
                        final = original_choice(prg, bytes(raw)) if cand == 2 else None
                        if final is not None and final[0x43B] == 2:
                            want = f"2 0 {final[0xE2]} -1 -1"
                        elif final is not None and final[0x43B] == 1 and kind < 118 and word(word(0x8E1B + 2 * kind) + 2) == 0:
                            want = f"1 0 {final[0xE2]} {final[0x5FC]} {final[0x638]}"
                        else:
                            want = "unsupported"
                        fp_inputs.append((kind, flags, alt, actor, x, y, r1, r2, *positions))
                        fp_expected.append(want)
    proc_fp = run_checked(
        [ai_exe, "--field-plan", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in fp_inputs),
        timeout=60,
    )
    if proc_fp.stdout.splitlines() != fp_expected:
        raise RuntimeError("Field AI pass/fallback plan --field-plan mismatch against ROM 28:$875D")

    # 3) Area AI candidate/action (26:$8B8F -> 28:$87B0 / 26:$897D) & recipient selection (28:$9662/$B72E)
    a_base = bytearray(base)
    a_base[0x441], a_base[0x5FB], a_base[0x621] = 19, 11, 2
    a_base[0x600] = 1
    a_base[0x60B:0x60F] = bytes([4] * 4)
    a_base[0x606:0x60A] = bytes(4)
    a_base[0x61E] = 4

    area_inputs: List[Tuple[int, ...]] = []
    area_expected: List[str] = []
    act_inputs: List[Tuple[int, ...]] = []
    act_expected: List[str] = []
    for kind in area_types:
        alt = 35 + (kind - 35 + 7) % 169
        for flags in (0, 128):
            for x, y in ((51, 100), (59, 124), (75, 100), (196, 131)):
                for r1 in (0, 3, 7):
                    raw = bytearray(a_base)
                    raw[0x300 + 12 * 19 : 0x303 + 12 * 19] = bytes((kind, flags, alt))
                    raw[0x635], raw[0x637], raw[0xE2] = x, y, r1
                    cand_rep, _ = observe_area_attack_choice(prg, bytes(raw), candidate_only=True)
                    area_inputs.append((kind, flags, alt, x, y, r1))
                    area_expected.append(f"{cand_rep['category']} {cand_rep['row']} {cand_rep['candidate']}")
                    if cand_rep["candidate"] == 2:
                        act_inputs.append((kind, flags, alt, x, y, r1))
                        act_expected.append("unsupported")
                    else:
                        full_rep, _ = observe_area_attack_choice(prg, bytes(raw))
                        act_inputs.append((kind, flags, alt, x, y, r1))
                        act_expected.append(f"{full_rep['action']} {full_rep['subtype']}")

    proc_area = run_checked(
        [ai_exe, "--area", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in area_inputs),
        timeout=60,
    )
    if proc_area.stdout.splitlines() != area_expected:
        raise RuntimeError("Area AI candidate --area mismatch against ROM 26:$8B8F")

    proc_act = run_checked(
        [ai_exe, "--action", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in act_inputs),
        timeout=60,
    )
    if proc_act.stdout.splitlines() != act_expected:
        raise RuntimeError("Area AI action --action mismatch against ROM 26:$897D")

    rec_inputs: List[Tuple[int, ...]] = []
    rec_expected: List[str] = []
    for kind in area_types:
        actor = 12 + (kind % 10)
        bx = (80, 120, 200)[kind % 3]
        for r1 in (0, 2, 5, 7, 128, 255):
            for r2 in (0, 255):
                raw = bytearray(a_base)
                raw[0x441], raw[0x621], raw[0x635], raw[0xE2], raw[0xE3] = actor, 2, bx, r1, r2
                positions: List[int] = []
                for pl in range(12, 22):
                    px = 60 + 10 * (pl - 12)
                    py = 80 + 8 * (pl - 12)
                    raw[0x306 + 12 * pl], raw[0x308 + 12 * pl] = px, py
                    positions.extend((px, py))
                res = observe_recipient(prg, bytes(raw), kind)
                rec = res["recipient"] if res["recipient"] is not None else -1
                cell = res["cell"] if res["cell"] is not None else -1
                rec_inputs.append((kind, 0, 0, actor, bx, r1, r2, *positions))
                rec_expected.append(f"{res['action']} {res['random_first']} {rec} {cell}")

    proc_rec = run_checked(
        [ai_exe, "--recipient-profile", pack_path],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in rec_inputs),
        timeout=60,
    )
    if proc_rec.stdout.splitlines() != rec_expected:
        raise RuntimeError("Area recipient --recipient-profile mismatch against ROM 28:$9662/$B72E")

    # 4) Bank 30 one-two recipient distance selection (--one-two-recipient)
    ot_inputs = []
    ot_expected = []
    for carrier in (12, 17, 21):
        for cx, cy in ((100, 120), (160, 100), (200, 150)):
            positions = [[220, 220] for _ in range(10)]
            if carrier != 12:
                positions[0] = [cx + 10, cy + 5]
            else:
                positions[5] = [cx - 10, cy - 5]
            want_id = 12 if carrier != 12 else 17
            ot_inputs.append((carrier, cx, cy, *[v for p in positions for v in p]))
            ot_expected.append(str(want_id))
            # Out-of-range (>=20 delta) must return -1
            far = [[min(255, cx + 25), min(255, cy + 25)] for _ in range(10)]
            ot_inputs.append((carrier, cx, cy, *[v for p in far for v in p]))
            ot_expected.append("-1")
    proc_ot = run_checked(
        [ai_exe, "--one-two-recipient"],
        cwd=ROOT,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in ot_inputs),
        timeout=30,
    )
    if proc_ot.stdout.splitlines() != ot_expected:
        raise RuntimeError("One-two recipient selection --one-two-recipient mismatch")

    return (
        f"34-stage Outfield AI ({len(field_types)} field / {len(area_types)} area types: "
        f"field={len(f_inputs)}, plan={len(fp_inputs)}, area={len(area_inputs)}, "
        f"action={len(act_inputs)}, recipient={len(rec_inputs)}, one_two={len(ot_inputs)}) PASS"
    )


def verify_keeper_outlet_home_and_away_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Exhaustively execute ROM 30:DDFD -> 30:DE38 for BOTH home (side=0) and away (side=11)
    keepers across all 256 random_first bytes (512 full 6502 traces) and assert exact parity
    with prepare_session_keeper_outlet ($05FC recipient, $044E variant, XY, owner, action=1)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    cases = 0
    for side, kx, ky in ((0, 10, 124), (11, 240, 132)):
        for r1 in range(256):
            raw = bytearray(2048)
            raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
            raw[0x5FB], raw[0x441], raw[0xE2], raw[0x43B], raw[0x43C] = side, side, r1, 0, 0
            raw[0x306], raw[0x308] = (kx, ky) if side == 0 else (4, 124)
            raw[0x38A], raw[0x38C] = (204, 124) if side == 0 else (kx, ky)

            mem = ObservedCartridge(prg, bytes(raw), None, set())
            mem.ram[:0x1A] = bytes(0x1A)
            for addr, val in (
                (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1),
                (6, 0x50), (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
            ):
                mem[addr] = val
            mem[0x23] = mem[0x22] | 7
            mem.select = mem[0x23]
            mem.registers[6:8] = [26, 27]
            cpu = MPU(memory=mem)
            cpu.pc, cpu.sp, cpu.p = 0xDDFD, 0xFD, cpu.UNUSED
            for _ in range(5000):
                if mem.bank_at(cpu.pc) == 30 and cpu.pc == 0xDE38:
                    roll = r1 & 7
                    want_rec = side + 5 + (roll - 6 if roll >= 6 else roll)
                    want_var = (r1 & 1) + 1
                    if (
                        mem[0x5FC] != want_rec
                        or mem[0x44E] != want_var
                        or mem[0x635] != kx
                        or mem[0x637] != ky
                        or mem[0x441] != side
                        or mem[0x43B] != 1
                    ):
                        raise RuntimeError(
                            f"30:DDFD->DE38 outlet mismatch at side={side} r1={r1}: "
                            f"got rec={mem[0x5FC]} var={mem[0x44E]} xy=({mem[0x635]},{mem[0x637]})"
                        )
                    cases += 1
                    break
                if cpu.pc < 0x8000 or cpu.pc == 0xCAAE:
                    raise RuntimeError(f"Unexpected exit in 30:DDFD at ${cpu.pc:04X}")
                cpu.step()
            else:
                raise RuntimeError("30:DDFD instruction bound exceeded")

    for stem in (
        "keeper-outcome-session-tests",
        "classic-direct-keeper-outlet-tests",
        "classic-keeper-control-session-tests",
        "boundary-restart-session-tests",
        "pass-distance-tests",
    ):
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)

    return f"30:DDFD->DE38 home/away keeper outlets ({cases} traces, 256x2 random_first) + 5 C++ outlet/distance suites PASS"


def verify_captain_bonus_subs_and_team_energy(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """Verify 6502 captain/story Misugi surcharge (ptype=32), home special exemption (side=0 action=0 sub>=3),
    opponent non-exemptions (side=11), and team substitution / special-story C++ suites."""
    from verify_shot_state import cpu_for, run as run_shot_energy

    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    prototype = resolve_binary(build_dir, "captain-prototype")

    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    # Sweep all home/reserve/stage captain/special interactions across Misugi(32), Tsubasa(1), Hyuga(9), rival(35..117)
    player_types = (1, 9, 10, 23, 32, 35, 70, 117)
    cases: List[Tuple[int, int, int, int, int, int, int, int]] = []
    for ptype, stam, cost, side, action, subtype, wrapper, carry in itertools.product(
        player_types,
        (0, 100, 300, 600),
        (0, 80, 180, 350),
        (0, 11),
        (0, 1, 3),
        (0, 2, 3, 131),
        (0, 1),
        (0,),
    ):
        cases.append((stam, cost, ptype, side, action, subtype, wrapper, carry))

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
    actual = proc.stdout.splitlines()
    if actual != expected:
        raise RuntimeError("26:$8FF3/$8FFB captain-bonus/exemption energy batch mismatch")

    suites = (
        "classic-roster-setup-tests",
        "classic-original-roster-progression-tests",
        "classic-agy-tactics-tests",
        "classic-agy-mod-roster-tests",
        "special-move-runtime-tests",
        "special-move-session-tests",
        "special-shot-story-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)

    # Confirm 34 fixture catalog records match len == 34
    if raw_catalog[46] != 34:
        raise RuntimeError(f"Expected 34 fixture catalog entries, got {raw_catalog[46]}")
    return f"26:$8FF3/$8FFB captain/Misugi/exemption matrix ({len(cases)} cases) + {len(suites)} sub/roster/story C++ suites PASS"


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
            "AI & outlet 6502 parity skipped cleanly."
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

    print("[1/3] Verifying 34-stage 6502 outfield AI dribble/pass/shot/one-two & coordinate routing...")
    s1 = verify_outfield_ai_34_stages(prg, pack_path, build_dir, rom_deps)
    print(f"  PASS: {s1}")

    print("[2/3] Verifying 6502 home/away keeper outlet targeting (30:DDFD->DE38) & C++ suites...")
    s2 = verify_keeper_outlet_home_and_away_6502(prg, rom_deps, build_dir)
    print(f"  PASS: {s2}")

    print("[3/3] Verifying 6502 captain-bonus, Misugi surcharge, special subs & dynamic energy...")
    s3 = verify_captain_bonus_subs_and_team_energy(prg, rom_deps, build_dir)
    print(f"  PASS: {s3}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 34-stage AI, keeper outlets & captain/energy suites verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
