#!/usr/bin/env python3
"""Controlled 6502-vs-native differential parity verifier (Suite 38):
- Bit-exact `CMJMATCH` save/load + `CMJSESSION` checkpoint & input replay determinism across
  kickoff, field movement, duels, halftime, ET1, ET2, and PK5/PKSD across stages 0..33
- Corrupt `CMJMATCH` & `CMJSESSION` reload `memcmp == 0` atomic error preservation
- Original 6502 period transitions & clocks (`30:$D128/$D155/$CF1F`, `00:$818B`),
  extra-time, stage 22/32 special draws, PK first-kicker (`26:$95E1: $00E2 & 128`), and
  5-round / sudden-death shootout (`26:$9642`) parity.

Exits 0 cleanly with SKIPPED when `--offline` is passed or private ROM/pack/binaries/py65
are absent.
"""

from __future__ import annotations

import argparse
import hashlib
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


def _import_rom_deps():
    from py65.devices.mpu6502 import MPU
    from reference_cartridge import ReferenceCartridge
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge
    from verify_action_strength import PAYLOAD_SHA256
    import check_campaign_full_loop_parity_original as camp

    return {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "PAYLOAD_SHA256": PAYLOAD_SHA256,
        "camp": camp,
    }


def verify_matchflow_checkpoint_determinism(
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[1/4] Bit-exact CMJMATCH + CMJSESSION checkpoint save/load + input replay across stages."""
    rng = random.Random(0x5245504C)
    lines: List[str] = []
    # Valid multi-stage replay scenarios covering kickoff, movement, action menus & duels
    cases = [
        (0, 0x11223344, 60, 10),
        (5, 0x55AA66BB, 90, 35),
        (11, 0xCAFEBABE, 110, 50),
        (16, 0xDEADBEEF, 80, 20),
        (24, 0x13579BDF, 120, 60),
        (33, 0x2468ACE0, 140, 75),
    ]
    for stage, seed, steps, ckpt in cases:
        # Mix confirm (128), d-pad sweeps (1, 2, 4, 8), and idle (0) frames
        masks: List[int] = []
        for s in range(steps):
            if s in (0, 1, 2) or s % 17 == 0:
                masks.append(128)
            elif s % 7 == 0:
                masks.append(0)
            else:
                masks.append((1, 2, 4, 8)[rng.randrange(4)])
        mstr = " ".join(str(m) for m in masks)
        lines.append(f"matchflow {stage} {seed} {steps} {ckpt} {mstr}\n")

    # Rejects: stage 34 and ckpt >= steps
    lines.append("matchflow 34 1 10 5 " + " ".join("0" for _ in range(10)) + "\n")
    lines.append("matchflow 0 1 10 10 " + " ".join("0" for _ in range(10)) + "\n")

    payload = "".join(lines)
    out_a = run_checked(
        [exe_path, "--replay-checkpoint-batch", pack_path],
        cwd=ROOT,
        stdin_text=payload,
        timeout=90,
    ).stdout.splitlines()
    out_b = run_checked(
        [exe_path, "--replay-checkpoint-batch", pack_path],
        cwd=ROOT,
        stdin_text=payload,
        timeout=90,
    ).stdout.splitlines()

    if len(out_a) != len(lines) or out_a != out_b:
        raise RuntimeError(f"Non-deterministic matchflow replay across independent runs: {out_a!r} vs {out_b!r}")

    for idx in range(len(cases)):
        parts = out_a[idx].split()
        if len(parts) != 8:
            raise RuntimeError(f"Unexpected matchflow output #{idx}: {out_a[idx]!r}")
        actual_steps, _, _, _, _, ckpt_captured, final_replay_ok, atomic_corrupt_ok = map(int, parts)
        if actual_steps < cases[idx][3] + 1:
            raise RuntimeError(f"matchflow #{idx} stopped early at step {actual_steps} <= ckpt {cases[idx][3]}")
        if (ckpt_captured, final_replay_ok, atomic_corrupt_ok) != (1, 1, 1):
            raise RuntimeError(f"matchflow #{idx} checkpoint/replay/atomic check failed: {out_a[idx]!r}")

    for idx in (len(cases), len(cases) + 1):
        if out_a[idx] != "reject":
            raise RuntimeError(f"matchflow reject #{idx} accepted unexpectedly: {out_a[idx]!r}")

    return f"matchflow PASS: {len(cases)} multi-stage replay+CMJMATCH+CMJSESSION+atomic checks x2 runs + 2 rejects == bit-exact"


def verify_period_et_pk_determinism(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[2/4] Compare halftime -> ET1 -> ET2 -> PK5/PKSD period flow & memcmp==0 vs 6502 ROM."""
    camp = rom_deps["camp"]
    # Compare 6502 Bank 30/0/26 period & PK resolution across key campaign stages
    lines: List[str] = []
    expected: List[str] = []

    specs = [
        (0, 2, 1, 0x00, 0b11111, 0b00000),      # Stage 1: Home lead after halftime -> finish_match at H2
        (5, 1, 1, 0x00, 0b11111, 0b00000),      # Stage 6: Tied -> ET1 -> ET2 -> PK5 (home wins 3-0)
        (8, 1, 1, 0x80, 0b00000, 0b11111),      # Stage 9 (penalties_immediately): Tied H2 -> PK5 (away wins, away kicks first)
        (13, 1, 1, 0x00, 0b111111, 0b011111),   # Stage 14 (clock=210): Tied -> ET1 -> ET2 -> PK6 Sudden Death (home wins 6-5!)
        (22, 1, 1, 0x00, 0b00000, 0b00000),     # Stage 23 (draw rule): Tied H2 -> immediate finish_match (draw/loss_scene)
        (28, 1, 1, 0x80, 0b101010, 0b111010),   # Stage 29 (boss clock=210): ET1 -> ET2 -> PK SD (away wins)
        (32, 1, 1, 0x00, 0b00000, 0b00000),     # Stage 33 (advance_after_draw): ET1 -> ET2 -> finish_match
        (33, 1, 1, 0x80, 0b11111, 0b00110),     # Stage 34 Final (Brazil): ET1 -> ET2 -> PK5 (home wins 4-2)
    ]

    for stage, hg, ag, r1, pk_h, pk_a in specs:
        reg_clk = camp._trace_6502_half_clock(prg, rom_deps, stage)
        actions = [255, 255, 255, 255]
        next_clks = [0, 0, 0]
        last_act = None
        for p in range(4):
            act, _nxt, _route = camp._trace_6502_period_step(prg, rom_deps, stage, p, hg, ag, 0)
            clk = reg_clk if (p == 0 and act == 0) else (90 if act == 0 else 0)
            actions[p] = act
            last_act = act
            if p < 3 and act == 0:
                next_clks[p] = clk
            if act != 0:
                break

        pk_first = 255
        pk_hs = 0
        pk_as = 0
        pk_win = 255
        if last_act == 1:
            kicks: List[Tuple[int, int, int]] = []
            # Build exact kick list matching alternating PK schedule and verify against 26:$95F5/$96BA/$96CA/$965A
            ht = at = 0
            cur = 11 if (r1 & 128) else 0
            for _ in range(16):
                if cur == 0:
                    sc = (pk_h >> (ht & 7)) & 1
                    pk_hs += sc
                    ht += 1
                else:
                    sc = (pk_a >> (at & 7)) & 1
                    pk_as += sc
                    at += 1
                kicks.append((0, 0, sc))
                if ht <= 5 and at <= 5:
                    if pk_hs > pk_as + (5 - at) or pk_as > pk_hs + (5 - ht):
                        break
                    if ht == 5 and at == 5 and pk_hs != pk_as:
                        break
                elif ht == at and pk_hs != pk_as:
                    break
                cur = 11 if cur == 0 else 0
            pk_first, pk_win_side = camp._trace_6502_pk_outcome(prg, rom_deps, r1, kicks)
            pk_win = 1 if pk_win_side == 11 else (0 if pk_win_side == 0 else 255)

        lines.append(f"periodetpk {stage} {hg} {ag} {r1} {pk_h} {pk_a}\n")
        expected.append(
            f"{actions[0]} {actions[1]} {actions[2]} {actions[3]} "
            f"{next_clks[0]} {next_clks[1]} {next_clks[2]} "
            f"{pk_first} {pk_hs} {pk_as} {pk_win} 1"
        )

    lines.append("periodetpk 34 0 0 0 0 0\n")
    expected.append("reject")

    out = run_checked(
        [exe_path, "--replay-checkpoint-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"periodetpk count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"periodetpk mismatch #{idx} ({lines[idx].strip()}): got={got!r} want={want!r}")

    return f"periodetpk PASS: {len(specs)} halftime/ET1/ET2/PK5/PKSD/draw-route flows + memcmp==0 + 1 reject == C++"


def verify_6502_period_and_pk_tables(
    prg: bytes,
    rom_deps: dict,
) -> str:
    """[3/4] Direct 6502 ROM verification of all-34-stage period clocks (30:$D128/$D155) & PK (26:$95E1/$9642)."""
    camp = rom_deps["camp"]
    clocks = [camp._trace_6502_half_clock(prg, rom_deps, s) for s in range(34)]
    for s, c in enumerate(clocks):
        team = s + 3
        want = 210 if (team in (14, 18) or team >= 26) else 180
        if c != want:
            raise RuntimeError(f"30:$D128/$D155 half clock mismatch at stage {s} (team {team}): {c} != {want}")

    pk_checks = 0
    kick_scenarios = (
        # 5-kick home early clinch (3-0)
        (((0, 0, 1), (0, 0, 0), (0, 0, 1), (0, 0, 0), (0, 0, 1), (0, 0, 0)), 0, 11),
        # 5-kick away early clinch (0-3 -> side 11 wins)
        (((0, 0, 0), (0, 0, 1), (0, 0, 0), (0, 0, 1), (0, 0, 0), (0, 0, 1)), 11, 0),
        # 5-round draw -> SD pair 1 home scores, away misses -> first kicker wins
        (((0, 0, 1),) * 10 + ((0, 0, 1), (0, 0, 0)), 0, 11),
    )
    for r1 in (0x00, 0x7F, 0x80, 0xFF):
        want_first = 11 if (r1 & 128) else 0
        for kicks, win_if_first0, win_if_first11 in kick_scenarios:
            first_out, win_out = camp._trace_6502_pk_outcome(prg, rom_deps, r1, kicks)
            want_win = win_if_first11 if want_first == 11 else win_if_first0
            if first_out != want_first or win_out != want_win:
                raise RuntimeError(
                    f"26:$95F5/$965A PK mismatch r1={r1:#x}: got=({first_out},{win_out}) want=({want_first},{want_win})"
                )
            pk_checks += 1

    return f"6502 period/PK checks PASS: 34 stage clocks (30:$D128/$D155) + {pk_checks} 26:$95E1/$9642 sweeps"


def verify_cpp_replay_period_suites(build_dir: pathlib.Path) -> str:
    """[4/4] Run compiled C++ match runtime, client, save, period, lifecycle, and penalty suites."""
    suites = (
        "match-runtime-tests",
        "match-client-tests",
        "period-session-tests",
        "classic-period-runtime-tests",
        "classic-lifecycle-tests",
        "classic-result-tests",
        "classic-result-routes-tests",
        "classic-penalty-order-tests",
        "classic-penalty-round-tests",
        "classic-penalty-session-tests",
        "observed-world-round-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(suites)}/{len(suites)} C++ replay/save/period/lifecycle/penalty suites PASS"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--rom", type=pathlib.Path)
    parser.add_argument("--pack", type=pathlib.Path)
    parser.add_argument("--exe", type=pathlib.Path)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build" / "task013-msvc-final")
    args = parser.parse_args()

    if args.offline:
        print("SKIPPED: --offline requested; replay checkpoint determinism 6502 parity skipped cleanly.")
        return 0

    analysis = resolve_analysis_dir(ROOT)
    rom_path = args.rom or (analysis / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack or (analysis / "field-ai-pipe-20261204.cmjpack")
    build_dir = args.build_dir
    if not build_dir.is_absolute():
        build_dir = (ROOT / build_dir).resolve()
    exe_path = args.exe or (build_dir / ("captain-prototype.exe" if os.name == "nt" else "captain-prototype"))

    if not rom_path.is_file() or not pack_path.is_file():
        print(f"SKIPPED: private ROM or pack absent under {analysis}")
        return 0
    if not exe_path.is_file():
        print(f"SKIPPED: binary absent at {exe_path}")
        return 0
    try:
        rom_deps = _import_rom_deps()
    except ImportError as exc:
        print(f"SKIPPED: py65 or ROM helper unavailable ({exc})")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != rom_deps["PAYLOAD_SHA256"]:
        raise RuntimeError(f"ROM payload SHA-256 mismatch at {rom_path}")
    prg = rom[16:262160]

    started = time.perf_counter()
    print("[1/4] Verifying bit-exact CMJMATCH + CMJSESSION checkpoint save/load + input replay determinism...")
    s1 = verify_matchflow_checkpoint_determinism(exe_path, pack_path)
    print(f"  {s1}")

    print("[2/4] Verifying 6502 halftime -> ET1 -> ET2 -> PK5/PKSD period flow & CMJMATCH memcmp==0...")
    s2 = verify_period_et_pk_determinism(prg, rom_deps, exe_path, pack_path)
    print(f"  {s2}")

    print("[3/4] Verifying 6502 34-stage period clocks (30:$D128/$D155) & PK hooks (26:$95E1/$9642)...")
    s3 = verify_6502_period_and_pk_tables(prg, rom_deps)
    print(f"  {s3}")

    print("[4/4] Verifying C++ match runtime, client, period, lifecycle, and penalty suites...")
    s4 = verify_cpp_replay_period_suites(build_dir)
    print(f"  {s4}")

    elapsed = time.perf_counter() - started
    print(f"PASS: 6502 replay checkpoint determinism parity verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
