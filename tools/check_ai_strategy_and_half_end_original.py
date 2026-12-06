#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for all 34 stages' opponent AI
formations, corner/attack/defense weights & story/roster triggers (`02:$A855`,
`28:$852E..$8583`, `28:$85B5`, `28:$9662`, `28:$8D21/$8D2A`, `30:$DB9E`), halftime
& extra-time stamina recovery + keeper exhaustion boundaries (`30:$D022..$D092`),
late-half/post-match Misugi stamina triggers (`30:$D0D4..$D10F`, `30:$DB81`),
and deterministic mid-match / halftime / campaign save-resume round-trips.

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


def verify_34stage_ai_fixtures_corners_and_triggers_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify all 34 stages' opponent formations, corner flags/action rows/
    recipient rows, corner choice parity (34 stages x 2 corner sides x 8 RNG = 544)
    via `--fixture-select-batch`, plus all-34-stage keeper/outfield AI (`28:$85B5`,
    `28:$9662`, `classic-all34-stages-tests`) and `30:$DB9E` special-team overrides."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    all34_exe = resolve_binary(build_dir, "classic-all34-stages-tests")
    rom_path = pack_path.parent / "Japanese-base-md5-77012436.nes"

    # 1a) Full 34-stage ROM roster, formations, 1,088 keeper AI (28:$85B5) & 340 outfield AI (28:$9662)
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

    # 1b) All 34 stages fixture corner & formation weights vs --fixture-select-batch
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))

    offset = 47
    stage_records: List[bytes] = []
    for _ in range(34):
        length = raw_catalog[offset + 1]
        stage_records.append(bytes(raw_catalog[offset + 2 : offset + 2 + length]))
        offset += 2 + length

    fs_in: List[str] = []
    fs_want: List[Tuple[int, ...]] = []
    for stage, rec in enumerate(stage_records):
        away_form = rec[0] & 3
        cflags = rec[6]
        arow = rec[7]
        rrow = rec[8]
        # Bank 29:$B12E + row * 48 (4 packed nibble pairs evaluated by 28:$8B0B)
        base_off = 29 * 8192 + 0x112E + arow * 48
        choices = list(prg[base_off : base_off + 4])
        for form in (6, 7):
            for rnd in range(8):
                pair = choices[(rnd & 7) // 2]
                candidate = (pair & 0x0F) if (rnd & 1) else (pair >> 4)
                out_form = form + 2 * (cflags & 1)
                taker = (cflags >> 4) + 10
                fs_in.append(f"{stage} {form} {rnd}\n")
                fs_want.append((stage, away_form, cflags, arow, rrow, out_form, taker, candidate, rrow, len(rec)))

    p_fs = run_checked([proto_exe, "--fixture-select-batch", pack_path], cwd=work, stdin_text="".join(fs_in))
    fs_got = [tuple(map(int, ln.split())) for ln in p_fs.stdout.splitlines() if ln.strip()]
    if fs_got != fs_want:
        for i, (w, g) in enumerate(zip(fs_want, fs_got)):
            if w != g:
                raise RuntimeError(f"34-stage fixture-select mismatch row {i} ({fs_in[i].strip()}): ROM={w} vs C++={g}")

    # 1c) Live 6502 30:$DB9E..$DBEE special-team roster/stamina override table audit
    #     team 35 (World Final Brazil sub) -> slot 20=117; team 12 (Argentina) -> slot 20=52 (+$CB80); team 18 -> slot 21=69
    ref30 = ObservedCartridge(prg, bytes(2048), None, set())
    ref30.registers[6:8] = [30, 31]
    ref30.select = 7
    triples = [(ref30[0xDBEA + 3 * i], ref30[0xDBEB + 3 * i], ref30[0xDBEC + 3 * i]) for i in range(3)]
    expected_overrides = [(35, 20, 117), (12, 20, 52), (18, 21, 69)]
    if triples != expected_overrides:
        raise RuntimeError(f"30:$DBEA special-team override mismatch: got {triples} != {expected_overrides}")

    return (
        f"34 stages AI/rosters (1,088 GK + 340 outfield + {len(fs_want)} corner selections); "
        f"30:$DBEA special overrides ({triples}) == C++"
    )


def verify_halftime_et_stamina_and_misugi_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace live 6502 `30:$D022..$D092` halftime/ET stamina recovery across all
    22 slots (including keeper exhaustion at 0, Misugi 32 half-rate recovery `>>4`/`>>3`,
    max-stamina clamp & away-slot `11..21` invariance) vs `--period-stamina-batch`, and
    trace `30:$D0D4..$D10F` late-half/post-match Misugi trigger (`stamina < 100` -> `$044D=1`)
    across 72 cases vs `--misugi-fatigue-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Full 22-slot halftime / ET stamina recovery (`30:$D022..$D092`) vs --period-stamina-batch
    ps_in: List[str] = []
    ps_want: List[Tuple[int, ...]] = []
    rng = random.Random(0xD022)

    roster_templates = [
        # (slot_types 22, slot_levels 22, slot_staminas 22)
        (
            [1] + [2 + (i % 10) for i in range(10)] + [15] + [4 + (i % 10) for i in range(10)],
            [15] * 22,
            [0, 1, 50, 99, 100, 300, 400, 700, 999, 200, 10] + [0, 50, 120, 400, 500, 600, 700, 800, 250, 300, 1],
        ),
        (
            [33, 32, 2, 3, 4, 5, 6, 32, 8, 9, 32] + [23] + [7, 10, 11, 12, 13, 14, 15, 16, 17, 18],
            [63] * 22,
            [0, 0, 999, 950, 10, 20, 30, 99, 100, 101, 500] + [0, 99, 100, 200, 300, 400, 500, 600, 700, 800, 900],
        ),
    ]
    for _ in range(6):
        roster_templates.append((
            [rng.choice((1, 4, 7, 23, 33)) if s in (0, 11) else (32 if (s in (3, 7) and _ % 2 == 0) else rng.randint(1, 34)) for s in range(22)],
            [rng.choice((0, 1, 15, 63, 95)) for _ in range(22)],
            [rng.choice((0, 1, 50, 99, 100, 250, 500, 999)) for _ in range(22)],
        ))

    for period in (0, 1, 2, 3):
        for types, levels, stams in roster_templates:
            ram = bytearray(2048)
            ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
            ram[0x27] = period
            ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
            for slot in range(22):
                b = 0x300 + 12 * slot
                ram[b] = types[slot]
                ram[b + 1] = stams[slot] & 0xFF
                ram[b + 2] = stams[slot] >> 8
                ram[b + 3] = levels[slot]
            m = ObservedCartridge(prg, bytes(ram), None, set())
            m.registers[6:8] = [26, 27]
            m.select = 7
            cpu = MPU(memory=m)
            cpu.pc, cpu.sp, cpu.p = 0xD022, 0xFD, cpu.UNUSED
            for _ in range(50_000):
                if cpu.pc == 0x0200:
                    break
                if cpu.pc < 0x8000:
                    raise RuntimeError(f"Unexpected 30:$D022 PC ${cpu.pc:04X}")
                cpu.step()
            else:
                raise RuntimeError(f"30:$D022 exceeded bound on period={period}")

            out_stams = [m[0x300 + 12 * s + 1] | (m[0x300 + 12 * s + 2] << 8) for s in range(22)]
            # Away slots 11..21 must remain unchanged per 30:$D08E CMP #$0B
            if out_stams[11:] != stams[11:]:
                raise RuntimeError("30:$D022 mutated away team stamina")
            parts = [str(period)]
            for s in range(22):
                parts.extend((str(types[s]), str(levels[s]), str(stams[s])))
            ps_in.append(" ".join(parts) + "\n")
            ps_want.append(tuple(out_stams))

    p_ps = run_checked([proto_exe, "--period-stamina-batch", pack_path], cwd=work, stdin_text="".join(ps_in))
    ps_got = [tuple(map(int, ln.split())) for ln in p_ps.stdout.splitlines() if ln.strip()]
    if ps_got != ps_want:
        for i, (w, g) in enumerate(zip(ps_want, ps_got)):
            if w != g:
                raise RuntimeError(f"30:$D022 period-stamina case {i} mismatch:\n  ROM={w}\n  C++={g}")

    # 2b) Misugi post-match / end-of-regulation stamina trigger (`30:$D0D4..$D10F`)
    mf_in: List[str] = []
    mf_want: List[int] = []
    for campaign in (0, 1, 2):
        for cur44d in (0, 1):
            for mode in ("active0", "active10", "bench7", "absent"):
                for mis_stam in (0, 99, 100, 101, 650):
                    if mode == "absent" and mis_stam not in (0, 100):
                        continue
                    ram = bytearray(2048)
                    ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                    ram[0x2A] = campaign
                    ram[0x44D] = cur44d
                    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01

                    act_types = [1 + i for i in range(11)]
                    act_stams = [400] * 11
                    ben_types = [12 + i for i in range(10)]
                    ben_stams = [400] * 10
                    if mode == "active0":
                        act_types[1], act_stams[1] = 32, mis_stam
                    elif mode == "active10":
                        act_types[10], act_stams[10] = 32, mis_stam
                    elif mode == "bench7":
                        ben_types[7], ben_stams[7] = 32, mis_stam

                    for i in range(11):
                        b = 0x300 + 12 * i
                        ram[b], ram[b + 1], ram[b + 2] = act_types[i], act_stams[i] & 0xFF, act_stams[i] >> 8
                    for j in range(10):
                        b = 0x408 + 4 * j
                        ram[b], ram[b + 1], ram[b + 2] = ben_types[j], ben_stams[j] & 0xFF, ben_stams[j] >> 8

                    m = ObservedCartridge(prg, bytes(ram), None, set())
                    m.registers[6:8] = [26, 27]
                    m.select = 7
                    cpu = MPU(memory=m)
                    cpu.pc, cpu.sp, cpu.p = 0xD0D1, 0xFD, cpu.UNUSED
                    for _ in range(2000):
                        if cpu.pc == 0x0200:
                            break
                        if cpu.pc < 0x8000:
                            raise RuntimeError(f"Unexpected 30:$D0D1 Misugi trigger PC ${cpu.pc:04X}")
                        cpu.step()
                    else:
                        raise RuntimeError("30:$D0D1 Misugi trigger exceeded bound")

                    fields = [campaign, cur44d]
                    for i in range(11):
                        fields.extend((act_types[i], act_stams[i]))
                    for j in range(10):
                        fields.extend((ben_types[j], ben_stams[j]))
                    mf_in.append(" ".join(map(str, fields)) + "\n")
                    mf_want.append(m[0x44D])

    p_mf = run_checked([proto_exe, "--misugi-fatigue-batch"], cwd=work, stdin_text="".join(mf_in))
    mf_got = [int(ln.strip()) for ln in p_mf.stdout.splitlines() if ln.strip()]
    if mf_got != mf_want:
        for i, (w, g) in enumerate(zip(mf_want, mf_got)):
            if w != g:
                raise RuntimeError(f"30:$D0D1 Misugi trigger case {i} mismatch: ROM={w} vs C++={g}")

    return f"30:$D022 ({len(ps_want)} x 22-slot HT/ET recovery); 30:$D0D4 ({len(mf_want)} Misugi $044D triggers) == C++"


def verify_halftime_et_saves_and_passwords(build_dir: pathlib.Path) -> str:
    """[3/4] Verify score-deficit/late-half AI pressure & halftime subs + campaign/CMJPWD01
    + deterministic mid-match/halftime CMJMATCH/CMJSESSION saves across campaign transitions."""
    fuzzer = ROOT / "tools" / "fuzz_classic_human_play.py"
    run_checked(
        [
            sys.executable,
            fuzzer,
            "--build-dir",
            build_dir,
            "--mode",
            "campaign",
            "--stages",
            "1,6,12,16,18,34",
            "--policies",
            "7,10",
            "--steps",
            "6000",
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
            "full-match",
            "--stages",
            "1,18,34",
            "--policies",
            "7,10",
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
    return "Campaign stages (1,6,12,16,18,34) + late-half/tactics/subs saves & CMJPWD01 PASS"


def verify_ai_strategy_and_half_end_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 14 focused C++ AI strategy, fixture, tactics, stamina & period suites."""
    suites = (
        "classic-all34-stages-tests",
        "classic-fixture-catalog-tests",
        "classic-fixture-content-tests",
        "classic-fixture-roster-tests",
        "classic-roster-setup-tests",
        "classic-agy-tactics-tests",
        "classic-period-runtime-tests",
        "period-session-tests",
        "ai-action-candidate-tests",
        "boundary-restart-content-tests",
        "energy-tests",
        "classic-campaign-cleanup-tests",
        "classic-original-campaign-progression-tests",
        "classic-lifecycle-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ AI/fixture/tactics/stamina/period suites PASS"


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
            "AI strategy, halftime recovery & Misugi 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "classic-all34-stages-tests")
        resolve_binary(args.build_dir, "classic-period-runtime-tests")
        resolve_binary(args.build_dir, "classic-agy-tactics-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 AI/halftime parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from reference_cartridge import ReferenceCartridge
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
        "ReferenceCartridge": ReferenceCartridge,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_ai_half_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 34-stage opponent AI fixtures, corner weights & special overrides...")
        s1 = verify_34stage_ai_fixtures_corners_and_triggers_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 HT/ET stamina recovery ($D022) & Misugi triggers ($D0D4)...")
        s2 = verify_halftime_et_stamina_and_misugi_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying late-half/tactics/subs & campaign saves + CMJPWD01 roundtrips...")
        s3 = verify_halftime_et_saves_and_passwords(args.build_dir)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 14 C++ AI strategy, fixture, tactics, stamina & period suites...")
        s4 = verify_ai_strategy_and_half_end_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 34-stage AI strategy, halftime/ET recovery & Misugi triggers verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
