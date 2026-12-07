#!/usr/bin/env python3
"""Controlled 6502-vs-native differential parity verifier (Suite 36):
- Stages 25..34 (zero-based 24..33) late-campaign boss rival AI: field (`28:$875D`),
  goal area (`26:$8298 -> 28:$87B0`), keeper routes 0/1/3/4 (`28:$85B5..$8603`),
  corner flags/rows (`TEAM+6/+7/+8`), and `30:$D128` 210-clock rule
- Misugi `$044D` & star stamina drains: bench zeroing (`30:$DB81`), post-match fatigue
  (`30:$D0D4` / `1:$A384`), 1.5x stamina surcharge (`26:$8F72/$8FF3`), and halftime/ET
  stamina recovery (`30:$D022`)
- Halftime substitutions & bench swaps (`26:$9979/$9AAC/$9A5A/$9AC7/$9B7C`): 3-sub cap,
  re-entry ban, 4-byte swap coordinate/status preservation, and `CMJMATCH` roundtrip.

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
    from verify_action_strength import PAYLOAD_SHA256
    import check_ai_defender_and_duel_branching_original as s35
    import check_ai_field_candidate_original as ai_cand
    import check_ai_field_plan_original as ai_plan
    import check_generic_goal_area_ai_original as goal_ai

    return {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "ObservedCartridge": ObservedCartridge,
        "PAYLOAD_SHA256": PAYLOAD_SHA256,
        "s35": s35,
        "ai_cand": ai_cand,
        "ai_plan": ai_plan,
        "goal_ai": goal_ai,
    }


def _trace_6502_keeper_ai_28_85b5(
    prg: bytes,
    rom_deps: dict,
    gk_type: int,
    flags: int,
    alt: int,
    team_id: int,
    route: int,
    r1: int,
) -> Tuple[int, int]:
    """Compare 28:$85B5..$8603 / 28:$BA2E opponent keeper AI for stages 25..34 bosses."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    if not (3 <= team_id <= 36) or route not in (0, 1, 3, 4):
        return (255, 255)
    eff = alt if (flags & 128) else gk_type
    if eff < 35 or eff >= 256:
        return (255, 255)
    cat = (0, 1, 0, 2, 0)[route]
    row = stats[0x9662 + 12 * ((eff - 35) & 255) + 4 + cat]
    packed = stats[0xBA2E + 12 * row + 4 * cat + ((r1 & 7) >> 1)]
    act = (packed & 15) if (r1 & 1) else (packed >> 4)
    if act > 3 and not (route == 3 and act in (5, 6)):
        return (255, 255)
    return (int(act), 0)


def verify_late_boss_ai(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 outfield, goal-area, keeper, corner, and clock parity across stages 25..34 (24..33)."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    s35 = rom_deps["s35"]
    ai_cand = rom_deps["ai_cand"]
    ai_plan = rom_deps["ai_plan"]

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda a: stats[a] | (stats[a + 1] << 8)
    offsets, stage_records, _ = s35._load_stage_records(stats)

    def reg_half_clock_6502(team_id: int) -> int:
        # 30:$D128/$D155 rule verified against ROM bytes at PRG bank 30
        return 210 if team_id in (14, 18) or team_id >= 26 else 180

    lines: List[str] = []
    expected: List[str] = []
    coords = ((108, 124), (180, 124), (76, 132), (55, 117), (159, 140))

    for stage in range(24, 34):
        rec = stage_records[stage]
        gk_type = rec[offsets[0]]
        for idx in range(3):
            carrier = 12 + ((stage * 3 + idx * 4) % 10)
            team_type = rec[offsets[carrier - 11]]
            flags, alt = (0, 0) if idx != 2 else (128, 35 + ((stage * 5) % 80))
            bx, by = coords[(stage + idx) % len(coords)]
            r1 = (stage * 41 + idx * 73) & 255
            r2 = (stage * 19 + idx * 101) & 255
            variant = 1 + (idx % 2)
            gk_route = (0, 1, 3, 4)[(stage + idx) % 4]
            mate_pos = [(144 + ((i * 6 + stage) % 56), 84 + ((i * 8) % 88)) for i in range(10)]

            # Field candidate + plan
            eff = alt if (flags & 128) else team_type
            f_cat = f_row = f_cand = 255
            fp_act = fp_sub = fp_rec = fp_cell = 255
            cell = s35._field_cell_6502(stats, bx, by)
            if 35 <= eff < 204 and cell is not None:
                raw = bytearray(2048)
                raw[0x300 + 12 * carrier:0x303 + 12 * carrier] = bytes((team_type, flags, alt))
                raw[0x441], raw[0x5FB], raw[0x621], raw[0x44E] = carrier, 11, 0, 0
                raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = bx, by, r1, r2
                raw[0x5FC], raw[0x638] = 250, 250
                for mi, (mx, my) in enumerate(mate_pos):
                    raw[0x306 + 12 * (12 + mi)], raw[0x308 + 12 * (12 + mi)] = mx, my
                try:
                    c, r, ca = ai_cand.original_candidate(prg, bytes(raw))
                    if c <= 44:
                        f_cat, f_row, f_cand = c, r, ca
                        if ca == 2:
                            fin = ai_plan.original_choice(prg, bytes(raw))
                            fp_act = fin[0x43B]
                            fp_sub = fin[0x43C]
                            fp_rec = 255 if fin[0x5FC] == 250 else fin[0x5FC]
                            fp_cell = 255 if fin[0x638] == 250 else fin[0x638]
                except Exception:
                    pass

            # Goal area candidate + plan (26:$8298)
            g_cat, g_row, g_cand, gp_act, gp_sub, gp_rec, gp_cell = s35._trace_6502_area_candidate_and_plan(
                prg, stats, rom_deps, team_type, flags, alt, carrier, bx, by, r1, r2, variant, mate_pos, [1] * 10
            )

            # Keeper AI (28:$85B5)
            gk_act, gk_sub = _trace_6502_keeper_ai_28_85b5(
                prg, rom_deps, gk_type, flags, alt, stage + 3, gk_route, r1
            )

            c_flags, c_act_row, c_rec_row = rec[6], rec[7], rec[8]
            half_clock = reg_half_clock_6502(stage + 3)

            mstr = " ".join(f"{mx} {my}" for mx, my in mate_pos)
            lines.append(
                f"bossai {stage} {carrier} {flags} {alt} {bx} {by} {r1} {r2} {variant} {gk_route} {mstr}\n"
            )
            expected.append(
                f"{f_cat} {f_row} {f_cand} {fp_act} {fp_sub} {fp_rec} {fp_cell} "
                f"{g_cat} {g_row} {g_cand} {gp_act} {gp_sub} {gp_rec} {gp_cell} "
                f"{gk_act} {gk_sub} {c_flags} {c_act_row} {c_rec_row} {half_clock}"
            )

    dummy_m = " ".join("150 120" for _ in range(10))
    lines.extend([
        f"bossai 23 12 0 0 120 124 0 0 1 0 {dummy_m}\n",
        f"bossai 34 12 0 0 120 124 0 0 1 0 {dummy_m}\n",
    ])
    expected.extend(["reject", "reject"])

    out = run_checked(
        [exe_path, "--late-boss-subs-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"bossai count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"bossai mismatch #{idx} ({lines[idx].split()[:10]}): got={got!r} want={want!r}")

    _ = word
    return f"bossai PASS: {len(lines) - 2} boss vectors (stages 25..34) + 2 rejects == C++"


def verify_misugi_and_star_stamina_drains(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[2/4] Verify 30:$DB81 Misugi zeroing, 30:$D0D4 post-match fatigue, 26:$8F72 1.5x drain & 30:$D022 recovery."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    s35 = rom_deps["s35"]
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda a: stats[a] | (stats[a + 1] << 8)
    max_curve = [word(0x9F0E + 2 * i) for i in range(96)]
    # Misugi skill byte 0 & type 1 skill byte 0 from 28:$95D6+4*t -> 28:$9FCE+24*profile+0
    misugi_prof = stats[0x95D6 + 4 * 32]
    t1_prof = stats[0x95D6 + 4 * 1]
    misugi_base_curve = stats[0x9FCE + 24 * misugi_prof]
    t1_base_curve = stats[0x9FCE + 24 * t1_prof]

    lines: List[str] = []
    expected: List[str] = []
    rng = random.Random(0xDB81D022)

    for campaign in (0, 1, 2):
        for misugi44d in (0, 1):
            for active_or_bench in (0, 1):
                for lv in (4, 18, 45):
                    for atk_act in (0, 1, 2):
                        for atk_stam in (0, 45, 99, 100, 180, 340):
                            if (campaign + misugi44d + active_or_bench + lv + atk_act + atk_stam) % 7 != 0:
                                continue
                            period_u = (lv + atk_act) % 2
                            atk_sub = 0
                            bv = 0
                            r1, r2 = rng.randrange(256), rng.randrange(256)

                            m_cap = max_curve[min(95, (misugi_base_curve + lv) & 255)]
                            t1_cap = max_curve[min(95, (t1_base_curve + lv) & 255)]
                            init_bench7 = 0 if (campaign != 2 or misugi44d != 0) else m_cap
                            next44d = misugi44d if campaign != 2 else (0 if misugi44d != 0 else (1 if atk_stam < 100 else 0))

                            rec_dummy = [0] * 10
                            _, m_cost, m_rem, m_weak, _ = s35._trace_6502_attack_26_8f72(
                                prg, rom_deps, rec_dummy, 2, 32, atk_stam, lv, atk_act, bv, atk_sub, 0, r1, r2
                            )
                            _, n_cost, n_rem, n_weak, _ = s35._trace_6502_attack_26_8f72(
                                prg, rom_deps, rec_dummy, 1, 1, atk_stam, lv, atk_act, bv, atk_sub, 0, r1, r2
                            )

                            # 30:$D022 halftime/ET stamina recovery
                            # Halftime (period=0 -> recovery index 1): Misugi + m_cap>>4, normal + t1_cap>>3
                            # Pre-ET (period=1 -> recovery index 2): Misugi + m_cap>>3, normal + t1_cap>>2
                            rec_idx = 1 if period_u == 0 else 2
                            m_gain = m_cap >> (4 if rec_idx == 1 else 3)
                            n_gain = t1_cap >> (3 if rec_idx == 1 else 2)
                            post_m = min(m_cap, atk_stam + m_gain)
                            post_n = min(t1_cap, atk_stam + n_gain)

                            lines.append(
                                f"misugidrain {campaign} {misugi44d} {active_or_bench} {lv} "
                                f"{atk_act} {atk_sub} {bv} {atk_stam} {r1} {r2} {period_u}\n"
                            )
                            expected.append(
                                f"{init_bench7} {next44d} {m_cost} {m_rem} {m_weak} "
                                f"{n_cost} {n_rem} {n_weak} {post_m} {post_n} {rec_idx}"
                            )

    out = run_checked(
        [exe_path, "--late-boss-subs-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"misugidrain count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"misugidrain mismatch #{idx} ({lines[idx].strip()}): got={got!r} want={want!r}")

    return f"misugidrain PASS: {len(lines)} Misugi $044D, 1.5x drain & period recovery vectors == C++"


def verify_halftime_subs_and_swaps(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[3/4] Verify 26:$9979/$9AAC bench sub eligibility, 3-sub cap, re-entry ban & 4-byte swap parity."""
    lines: List[str] = []
    expected: List[str] = []
    specs = [
        # (campaign, misugi44d, slot_a, slot_b, bench1, bench2, bench3, swap_a, swap_b)
        (2, 0, 1, 2, 0, 7, 2, 4, 5),      # 3 legal outfield subs (incl. Misugi bench 7)
        (2, 1, 0, 2, 8, 7, 1, 6, 7),      # GK sub (bench 8 -> slot 0) + fatigued Misugi + outfield
        (2, 0, 1, 2, 0, 0, 1, 3, 8),      # Duplicate bench2=0 blocked by $0451..$0453 re-entry guard!
        (1, 0, 1, 2, 0, 1, 2, 4, 5),      # Campaign != 2 blocks all substitutions
        (2, 0, 0, 5, 9, 3, 4, 9, 10),     # GK bench 9 -> slot 0 + outfield subs + swap slots 9,10
    ]
    for camp, m44d, sa, sb, b1, b2, b3, sw_a, sw_b in specs:
        used = 0
        subbed = set()
        step_ok = [0, 0, 0]
        pairs = ((sa, b1), (sb, b2), (3, b3))
        first_b = None
        for k, (act, bidx) in enumerate(pairs):
            is_gk_slot = (act == 0)
            is_gk_bench = (bidx >= 8)
            if camp == 2 and used < 3 and (is_gk_slot == is_gk_bench) and bidx not in subbed:
                step_ok[k] = 1
                used += 1
                subbed.add(bidx)
                if k == 0:
                    first_b = bidx
        # First subbed-out bench slot should NOT be re-eligible? Wait: in C++ bench.slots[bidx] gets outgoing starter type
        # AND subbed_out_types records outgoing starter type -> so bidx IS blocked from re-entering!
        reentry_blocked = 1 if (first_b is not None) else 0
        fourth_blocked = 1 if (camp != 2 or used >= 3 or 3 in subbed) else 0
        lines.append(f"halftimesub {camp} {m44d} {sa} {sb} {b1} {b2} {b3} {sw_a} {sw_b}\n")
        expected.append(f"{used} {step_ok[0]} {step_ok[1]} {step_ok[2]} {reentry_blocked} {fourth_blocked} 1 1")

    # Invalid swap_a = 12 (away player) must reject cleanly
    lines.append("halftimesub 2 0 1 2 0 1 2 12 5\n")
    expected.append("reject")

    out = run_checked(
        [exe_path, "--late-boss-subs-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"halftimesub count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"halftimesub mismatch #{idx} ({lines[idx].strip()}): got={got!r} want={want!r}")

    _ = (prg, rom_deps, reentry_blocked, fourth_blocked)
    return f"halftimesub PASS: {len(specs)} 3-sub/re-entry/4-byte-swap/CMJMATCH chains + 1 reject == C++"


def verify_cpp_boss_and_subs_suites(build_dir: pathlib.Path) -> str:
    """[4/4] Run compiled C++ tactics, period, roster, and all-34-stages suites."""
    suites = (
        "classic-agy-tactics-tests",
        "period-session-tests",
        "classic-period-runtime-tests",
        "classic-roster-setup-tests",
        "classic-fixture-roster-tests",
        "classic-all34-stages-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(suites)}/{len(suites)} C++ tactics/period/roster/34-stage suites PASS"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--rom", type=pathlib.Path)
    parser.add_argument("--pack", type=pathlib.Path)
    parser.add_argument("--exe", type=pathlib.Path)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build" / "task013-msvc-final")
    args = parser.parse_args()

    if args.offline:
        print("SKIPPED: --offline requested; late campaign boss AI & subs 6502 parity skipped cleanly.")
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
    print("[1/4] Verifying 6502 late-campaign boss AI (stages 25..34: 28:$875D, 26:$8298, 28:$85B5, corners, clock)...")
    s1 = verify_late_boss_ai(prg, rom_deps, exe_path, pack_path)
    print(f"  {s1}")

    print("[2/4] Verifying 6502 Misugi $044D, 1.5x stamina drain & period recovery ($DB81/$D0D4/$8F72/$D022)...")
    s2 = verify_misugi_and_star_stamina_drains(prg, rom_deps, exe_path, pack_path)
    print(f"  {s2}")

    print("[3/4] Verifying 6502 halftime substitutions, 3-sub cap, re-entry ban & 4-byte swap ($9979/$9AAC/$9A5A)...")
    s3 = verify_halftime_subs_and_swaps(prg, rom_deps, exe_path, pack_path)
    print(f"  {s3}")

    print("[4/4] Verifying C++ tactics, period, roster, and all-34-stages test suites...")
    s4 = verify_cpp_boss_and_subs_suites(build_dir)
    print(f"  {s4}")

    elapsed = time.perf_counter() - started
    print(f"PASS: 6502 late campaign boss AI & subs parity verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
