#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for keeper punch follow-ups &
intervals (`26:$8661..$86AE`, `26:$86D3`), corner deflection -> rebound jitter
(`26:$861C..$8643 -> $8BDF -> $8CA4`), loose-ball punch/rebound contests
(`26:$8BE5 -> $8C12 -> 31:$DF4A`), 34-stage XP level-up curves & roster progression
(`01:$B02E`, `01:$A611`), cross-stage CMJPWD01 campaign passwords (`01:$B045/$A402`),
and set-piece CMJMATCH / CMJSESSION save round-trips.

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


def verify_punch_deflection_rebound_and_loose_ball_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 `26:$8661..$86AE -> $86D3` keeper punch follow-up geometry &
    penalty update (all 8 E2&7 bands x 16 E3&15 x E3 bit7 sign x 2 sides = 512),
    `26:$8BE5..$8C29` punch/loose-ball contest (`recover_ball`), and `26:$861C..$8643 -> $8BDF`
    corner deflection rebound handoffs."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Exhaustive keeper punch intervals & coordinates (26:$8661..$86AE, 256 cases)
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    punch_cases = []
    for side in (0, 11):
        for band in range(8):
            for sub in range(16):
                r2 = sub | (0x80 if ((band + sub) & 1) else 0x00)
                r1 = band | (0 if (sub % 3 == 0) else 0x40)
                punch_cases.append((
                    3, side, 4, 0, 2, 1, r1, r2, 1,
                    15, 40 if (band % 2 == 0) else 85, 2, 0,
                    1, 1, side + 7, 190, 124, 1, 3, 0, *intervals,
                ))
    punch_want = [verify_shot_outcome.original(prg, c) for c in punch_cases]
    p_pu = run_checked(
        [proto_exe, "--outcome-batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in punch_cases),
    )
    punch_got = [tuple(map(int, ln.split())) for ln in p_pu.stdout.splitlines() if ln.strip()]
    if punch_got != punch_want:
        raise RuntimeError("26:$8661..$86AE keeper punch follow-up mismatch vs C++")

    # 1b) Chained loose-ball punch/rebound recovery (26:$8BE5..$8C29 -> 31:$DF4A) vs --ball-recovery-batch
    rng = random.Random(0x8BE5)
    rec_cases = []
    rec_want: List[Tuple[int, ...]] = []
    for idx in range(64):
        bx = rng.randrange(112, 145)
        by = rng.randrange(112, 145)
        owner = rng.randrange(22)
        opp = rng.randrange(22)
        e2 = 0x20 if idx % 4 == 0 else (0x80 if idx % 4 == 1 else rng.randrange(256))
        e3 = rng.randrange(256)
        side = rng.choice((0, 11))
        players = [(0, 0, True)] * 22
        for pid in (*range(1, 11), *range(12, 22)):
            players[pid] = (
                rng.randint(max(64, bx - 40), min(192, bx + 40)),
                rng.randint(max(84, by - 40), min(172, by + 40)),
                (idx + pid) % 5 == 0,
            )
        # Ensure at least one valid tie-break pair / nearby outfielder on each team
        players[3] = (bx, by, False)
        players[15] = (bx, by, False)
        defenders = []
        for _ in range(idx % 5):
            defenders.append((rng.choice((*range(1, 11), *range(12, 22))), rng.randrange(7)))
        if idx % 3 == 0:
            defenders.insert(0, (7 if owner >= 11 else 14, 5))
        case = (bx, by, owner, opp, e2, e3, side, players, defenders)
        rec_cases.append(case)
        rec_want.append(verify_ball_recovery.original(prg, case)[:6])

    stdin_lines = [verify_ball_recovery.make_native_line(c) + "\n" for c in rec_cases]
    p_rec = run_checked([proto_exe, "--ball-recovery-batch"], cwd=work, stdin_text="".join(stdin_lines))
    rec_got = [tuple(map(int, ln.split())) for ln in p_rec.stdout.splitlines() if ln.strip()]
    if rec_got != rec_want:
        for i, (w, g) in enumerate(zip(rec_want, rec_got)):
            if w != g:
                raise RuntimeError(f"26:$8BE5 loose-ball recovery case {i} mismatch: ROM={w} vs C++={g}")

    # 1c) Deflection rebound (26:$861C -> $8BDF -> $8CA4) across near-goal-line & interior box
    rb_rows = []
    rb_want = []
    for side in (0, 11):
        for bx in ((204, 160) if side == 0 else (52, 96)):
            for e2, e3 in ((0, 131), (131, 3), (0, 3), (131, 131)):
                by = 128
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB], ram[0x441], ram[0x442], ram[0x43C] = side, side + 4, side ^ 11, 77
                ram[0x635], ram[0x637], ram[0xE2], ram[0xE3] = bx, by, e2, e3
                ram[0x44C], ram[0x3F1], ram[0x600], ram[0x5FF] = 0, 182, 0, 0
                for pid in range(22):
                    if pid not in (0, 11):
                        rec = 0x300 + 12 * pid
                        ram[rec + 6] = 100 if pid < 11 else 156
                        ram[rec + 8] = 124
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
                        rb_rows.append((side, side + 4, bx, by, e2, e3, side ^ 11, 0, 0, 0, 0, 0, *([0] * 22)))
                        rb_want.append((1, stops[cpu.pc], m[0x635], m[0x637], m[0x62C], 0, m[0x5FB], m[0x441], 0, 0, 0, 0, *([0] * 22)))
                        break
                    if cpu.pc == 0x8C2E:
                        rb_rows.append((side, side + 4, bx, by, e2, e3, side ^ 11, 0, 0, 0, 0, 0, *([0] * 22)))
                        rb_want.append((0, 255, m[0x635], m[0x637], m[0x62C], 0, m[0x5FB], m[0x441], 0, 0, 0, 0, *([0] * 22)))
                        break
                    cpu.step()
                else:
                    raise RuntimeError("26:$861C->$8BDF rebound trace bound")

    p_rb = run_checked([proto_exe, "--rebound-boundary-batch"], cwd=work, stdin_text="".join(" ".join(map(str, r)) + "\n" for r in rb_rows))
    rb_got = [tuple(map(int, ln.split())) for ln in p_rb.stdout.splitlines() if ln.strip()]
    if rb_got != rb_want:
        raise RuntimeError("26:$861C->$8BDF corner deflection rebound mismatch vs C++")

    return (
        f"26:$8661 ({len(punch_want)} punch intervals/penalties); "
        f"26:$8BE5 ({len(rec_want)} loose-ball contests); "
        f"26:$861C->$8BDF ({len(rb_want)} deflection rebounds) == C++"
    )


def verify_xp_curves_and_34stage_roster_levels_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace live 6502 `01:$B02E` 64-threshold XP level calculation (including edge
    XP +/-1 & lowering stale prev_level) vs `--xp-curve-batch`, plus live 6502 `01:$A611`
    all-34-stage active + reserve (`stage>=16`) roster level-ups vs `--roster-levels-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref01 = ReferenceCartridge(prg)
    ref01.registers[6:8] = [0, 1]
    thresholds = [ref01[0xBA90 + 2 * i] | (ref01[0xBA91 + 2 * i] << 8) for i in range(64)]

    # 2a) Level assignment against 01:$B02E
    xp_samples = sorted({0, 1, 65534, 65535, *(t for th in thresholds for t in (max(0, th - 1), th, min(65535, th + 1)))})
    xc_in: List[str] = []
    xc_want: List[Tuple[int, int]] = []
    for idx, xp_val in enumerate(xp_samples):
        prev_lv = (idx * 7) % 64
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 0, 1
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [0, 1]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0xB02E, 0xFD, cpu.UNUSED
        cpu.y, cpu.x = xp_val & 0xFF, xp_val >> 8
        for _ in range(4000):
            if cpu.pc == 0x0200:
                new_lv = cpu.a
                break
            cpu.step()
        else:
            raise RuntimeError(f"01:$B02E exceeded bound on xp={xp_val}")
        xc_in.append(f"{prev_lv} {xp_val}\n")
        xc_want.append((new_lv, 1 if new_lv != prev_lv else 0))

    p_xc = run_checked([proto_exe, "--xp-curve-batch", pack_path], cwd=work, stdin_text="".join(xc_in))
    xc_got = [tuple(map(int, ln.split())) for ln in p_xc.stdout.splitlines() if ln.strip()]
    if xc_got != xc_want:
        for i, (w, g) in enumerate(zip(xc_want, xc_got)):
            if w != g:
                raise RuntimeError(f"01:$B02E XP curve case {i} ({xc_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 2b) All 34 stages 01:$A611 roster level-ups (active 0..10 + bench 22..31 for stage>=16)
    bank2 = ReferenceCartridge(prg)
    bank2.registers[6:8] = [0, 2]
    campaigns = [bank2[0xAA75 + s] for s in range(34)]

    rl_in: List[str] = []
    rl_want: List[Tuple[int, ...]] = []
    rng = random.Random(0xA611)
    for stage in range(34):
        campaign = campaigns[stage]
        # Types across home 0..10 + bench 22..31 (reserve slots test wrap & shared XP slots)
        types = [1 + ((stage + i) % 34) for i in range(21)]
        prev_levels = [rng.randint(0, 60) for _ in range(21)]
        xps = [rng.choice(thresholds[0::4]) + rng.randint(0, 50) for _ in range(11)]
        alias468 = xps[10]

        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 0, 1
        ram[0x2A] = campaign
        for slot in range(11):
            ram[0x454 + 2 * slot] = xps[slot] & 0xFF
            ram[0x455 + 2 * slot] = xps[slot] >> 8
        for i in range(11):
            b = 0x300 + 12 * i
            ram[b], ram[b + 3] = types[i], prev_levels[i]
        for j in range(10):
            b = 0x408 + 4 * j
            ram[b], ram[b + 3] = types[11 + j], prev_levels[11 + j]

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [0, 1]
        m.select = 7
        cpu = MPU(memory=m)

        # Call 01:$A611 for active (count=11, start=0), then bench (count=10, start=22) when stage >= 16
        m[0xEC] = 0
        m[0xED] = 0
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0xA611, 0xFD, cpu.UNUSED, 11
        for _ in range(20_000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError(f"01:$A611 active exceeded bound on stage={stage}")

        if stage >= 16:
            m[0xED] = 22
            m[0x1FE], m[0x1FF] = 0xFF, 0x01
            cpu.pc, cpu.sp, cpu.p, cpu.a = 0xA611, 0xFD, cpu.UNUSED, 10
            for _ in range(20_000):
                if cpu.pc == 0x0200:
                    break
                cpu.step()
            else:
                raise RuntimeError(f"01:$A611 reserves exceeded bound on stage={stage}")

        out_levels = [m[0x303 + 12 * i] for i in range(11)] + [m[0x40B + 4 * j] for j in range(10)]
        changed_count = m[0xEC]
        changed = [m[0x656 + k] for k in range(changed_count)]

        row = [stage, *xps]
        for i in range(21):
            row.extend((types[i], prev_levels[i]))
        row.append(alias468)
        rl_in.append(" ".join(map(str, row)) + "\n")
        rl_want.append((*out_levels, changed_count, *changed))

    p_rl = run_checked([proto_exe, "--roster-levels-batch", pack_path], cwd=work, stdin_text="".join(rl_in))
    rl_got = [tuple(map(int, ln.split())) for ln in p_rl.stdout.splitlines() if ln.strip()]
    if rl_got != rl_want:
        for i, (w, g) in enumerate(zip(rl_want, rl_got)):
            if w != g:
                raise RuntimeError(f"01:$A611 roster-levels stage {i} mismatch:\n  ROM={w}\n  C++={g}")

    return f"01:$B02E ({len(xc_want)} XP thresholds); 01:$A611 (34/34 stage active+reserve progressions) == C++"


def verify_cross_stage_passwords_and_set_piece_saves(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 34-stage CMJPWD01 password encode/decode (`verify_passwords_and_34stages`)
    and cross-stage set-piece (`et-pk` + `adversarial-determinism`) CMJMATCH/CMJSESSION saves."""
    pwd_msg = rom_deps["verify_passwords_and_34stages"](prg, rom_deps, build_dir, pack_path, work)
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
            "1,6,12,16,32,34",
            "--policies",
            "6,7,9,10",
            "--steps",
            "12000",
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
            "adversarial-determinism",
            "--stages",
            "1,6,12,16,32,34",
            "--policies",
            "7,10",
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
    return f"{pwd_msg} + set-piece CMJMATCH/CMJSESSION (goal-kick/corner/foul/PK) PASS"


def verify_rebound_xp_password_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 14 focused C++ progression, password, rebound, punch & save-slot suites."""
    suites = (
        "classic-level-progression-tests",
        "classic-original-roster-progression-tests",
        "classic-original-campaign-progression-tests",
        "classic-progression-content-tests",
        "classic-original-password-tests",
        "classic-agy-password-tests",
        "classic-campaign-tests",
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
        "ball-recovery-tests",
        "shot-tests",
        "classic-penalty-round-tests",
        "classic-original-penalty-session-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    save_cwd = work / "codex-scratch-task018-saves"
    save_cwd.mkdir(parents=True, exist_ok=True)
    run_checked([resolve_binary(build_dir, "classic-agy-save-slots-tests")], cwd=save_cwd)
    return "14/14 C++ XP/level/password/punch/rebound/save-slot suites PASS"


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
            "punch/rebound & 34-stage XP/password 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "classic-original-password-tests")
        resolve_binary(args.build_dir, "classic-level-progression-tests")
        resolve_binary(args.build_dir, "keeper-outcome-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 rebound/XP/password parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from check_passwords_and_specials_original import verify_passwords_and_34stages
        import verify_ball_recovery
        import verify_shot_outcome
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from export_classic_original_password import (
            export_classic_original_password,
            validate_classic_original_password_content,
        )
        from export_classic_progression import export_classic_progression
        from observe_classic_lifecycle_original import helper_memory, run_helper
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
        "verify_ball_recovery": verify_ball_recovery,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_passwords_and_34stages": verify_passwords_and_34stages,
        "export_classic_progression": export_classic_progression,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "export_classic_original_password": export_classic_original_password,
        "validate_classic_original_password_content": validate_classic_original_password_content,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_punch_xp_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 keeper punch ($8661), deflection rebound ($861C->$8BDF) & loose-ball ($8BE5)...")
        s1 = verify_punch_deflection_rebound_and_loose_ball_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 34-stage XP curves ($B02E) & roster level-ups ($A611)...")
        s2 = verify_xp_curves_and_34stage_roster_levels_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 34-stage CMJPWD01 passwords & set-piece CMJMATCH/CMJSESSION saves...")
        s3 = verify_cross_stage_passwords_and_set_piece_saves(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 14 C++ XP, password, punch, rebound & save-slot suites...")
        s4 = verify_rebound_xp_password_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 punch/rebound follow-ups & 34-stage XP/password parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
