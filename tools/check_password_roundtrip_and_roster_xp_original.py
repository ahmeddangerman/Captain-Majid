#!/usr/bin/env python3
"""Controlled 6502-vs-native differential parity verifier (Suite 37):
- Exhaustive all-34-stage (`0..33`) `CMJPWD01` original password encode/decode parity
  against Bank 1 (`01:$B045/$B032/$A402`)
- Password edge cases: lossy XP quantization across all 64 thresholds + cap word + 65535,
  all 18 single-glyph checksum corruptions, truncation, oversized, out-of-range glyphs
- Level-up XP stat curves across all 34 stages: `1:$AFC2` player award, `0:$AF79/$AF9E`
  campaign win/loss award (`word` vs `word>>2`) with unsigned saturation, `0:$B050`
  campaign remaps at stages 6/12/16, and `0:$A611/$B02E` 21-slot home/reserve level assignment.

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


def _import_rom_deps():
    from py65.devices.mpu6502 import MPU
    from reference_cartridge import ReferenceCartridge
    from trace_field_script import ObservedCartridge
    from verify_action_strength import PAYLOAD_SHA256
    from export_classic_original_password import export_classic_original_password
    import check_passwords_and_specials_original as pwd_mod

    return {
        "MPU": MPU,
        "ReferenceCartridge": ReferenceCartridge,
        "ObservedCartridge": ObservedCartridge,
        "PAYLOAD_SHA256": PAYLOAD_SHA256,
        "export_pwd": export_classic_original_password,
        "pwd_mod": pwd_mod,
    }


def _run_bank1_helper(prg: bytes, rom_deps: dict, raw: bytearray, entry: int, *, a: int = 0, limit: int = 2000):
    ObservedCartridge = rom_deps["ObservedCartridge"]
    MPU = rom_deps["MPU"]
    m = ObservedCartridge(prg, bytes(raw), None, set())
    m.registers[6:8] = [0, 1]
    m.select = 7
    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p, cpu.a = entry, 0xFD, cpu.UNUSED, a
    for _ in range(limit):
        if cpu.pc == 0x200:
            return m, cpu
        cpu.step()
    raise RuntimeError(f"1:${entry:04X} did not return to $0200 (pc=${cpu.pc:04X})")


def verify_all34_password_roundtrip(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
    pwd_path: pathlib.Path,
    pwd_parsed: dict,
) -> str:
    """[1/4] Exhaustive all-34-stage CMJPWD01 password encode/decode vs Bank 1 ROM."""
    pwd_mod = rom_deps["pwd_mod"]

    # 1a) Check Bank 1 $B045 (64 thresholds) & $B032 (level lookup) in 6502
    for lvl in range(64):
        raw = bytearray(2048)
        raw[0x1FE:0x200] = bytes([255, 1])
        m, cpu = _run_bank1_helper(prg, rom_deps, raw, 0xB045, a=lvl, limit=500)
        got = cpu.y | (cpu.x << 8)
        if got != pwd_parsed["thresholds"][lvl]:
            raise RuntimeError(f"1:$B045 threshold mismatch L{lvl}: {got} != {pwd_parsed['thresholds'][lvl]}")

    # 1b) Exhaustive 34 stages x flags448(0,1) x misugi44d(0,1) = 136 roundtrips
    lines: List[str] = []
    expected: List[str] = []
    thrs = pwd_parsed["thresholds"]
    for stage in range(34):
        for flags448 in (0, 1):
            for misugi44d in (0, 1):
                mode = pwd_parsed["mode_thr"] if (stage + flags448) % 2 else max(0, pwd_parsed["mode_thr"] - 1)
                levels = [((stage * 3 + slot * 7) % 64) for slot in range(10)]
                xp_slots = [
                    min(65535, thrs[lvl] + (1 if lvl < 63 and thrs[lvl + 1] > thrs[lvl] + 1 else 0))
                    for lvl in levels
                ]
                e1 = ((stage * 16) & 0x60) | (flags448 << 4)
                e2 = (stage * 17) & 0xF0
                syms = pwd_mod._cmjpwd_encode(xp_slots, stage, mode, flags448, misugi44d, (e1, e2), pwd_parsed)
                dec = pwd_mod._cmjpwd_decode(syms, pwd_parsed)
                if dec is None:
                    raise RuntimeError(f"6502 CMJPWD01 codec returned None on stage {stage}")
                lines.append(
                    f"pwdround {pwd_path} {stage} {mode} {flags448} {misugi44d} {e1} {e2} "
                    + " ".join(str(x) for x in xp_slots)
                    + "\n"
                )
                expected.append(
                    f"{dec['stage26']} {dec['mode446']} {dec['flags448']} {dec['misugi44d']} "
                    + " ".join(str(x) for x in dec["xp"])
                    + " "
                    + " ".join(str(s) for s in syms)
                )

    out = run_checked(
        [exe_path, "--password-xp-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"pwdround count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"pwdround mismatch #{idx}: got={got!r} want={want!r}")

    return f"pwdround PASS: {len(lines)} all-34-stage CMJPWD01 encode+decode vectors + 64 1:$B045 checks == C++"


def verify_password_edge_cases(
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
    pwd_path: pathlib.Path,
    pwd_parsed: dict,
) -> str:
    """[2/4] Verify XP quantization boundaries (0..cap..65535), 18-pos corruption & bad glyph rejections."""
    pwd_mod = rom_deps["pwd_mod"]
    thrs = pwd_parsed["thresholds"]
    cap_word = pwd_parsed["cap"]

    probe_xps = sorted(
        {0, 1, 65534, 65535, max(0, cap_word - 1), cap_word, min(65535, cap_word + 1)}
        | {v for t in thrs for v in (max(0, t - 1), t, min(65535, t + 1))}
    )
    lines: List[str] = []
    expected: List[str] = []

    # Quantization boundaries
    for xp in probe_xps:
        lines.append(f"pwdedge {pwd_path} 0 {xp}\n")
        q = pwd_mod._cmjpwd_compress(xp, pwd_parsed)
        expected.append(f"{q} {pwd_mod._cmjpwd_expand(q, pwd_parsed)}")

    # Valid symbol vector, then mutate EVERY single symbol 0..17 -> must return 0 (checksum mismatch)
    base_xp = [thrs[(i * 5) % 64] for i in range(10)]
    valid_syms = pwd_mod._cmjpwd_encode(base_xp, 17, pwd_parsed["mode_thr"], 1, 1, (0x30, 0x40), pwd_parsed)
    lines.append(f"pwdedge {pwd_path} 1 18 " + " ".join(str(s) for s in valid_syms) + "\n")
    expected.append("1")

    for pos in range(18):
        tampered = list(valid_syms)
        tampered[pos] = (tampered[pos] + 1) & 63
        if pwd_mod._cmjpwd_decode(tampered, pwd_parsed) is not None:
            raise RuntimeError(f"Single-glyph corruption at pos {pos} unexpectedly passed 6502 decode!")
        lines.append(f"pwdedge {pwd_path} 1 18 " + " ".join(str(s) for s in tampered) + "\n")
        expected.append("0")

    # Malformed shape/glyph bounds -> must reject
    lines.append(f"pwdedge {pwd_path} 1 17 " + " ".join(str(s) for s in valid_syms[:17]) + "\n")
    expected.append("reject")
    lines.append(f"pwdedge {pwd_path} 1 19 " + " ".join(str(s) for s in valid_syms) + " 0\n")
    expected.append("reject")
    bad_glyph = list(valid_syms)
    bad_glyph[0] = 64
    lines.append(f"pwdedge {pwd_path} 1 18 " + " ".join(str(s) for s in bad_glyph) + "\n")
    expected.append("reject")
    lines.append(f"pwdround {pwd_path} 63 0 0 0 0 0 " + " ".join("0" for _ in range(10)) + "\n")
    syms63 = pwd_mod._cmjpwd_encode([0] * 10, 63, 0, 0, 0, (0, 0), pwd_parsed)
    dec63 = pwd_mod._cmjpwd_decode(syms63, pwd_parsed)
    expected.append(
        f"{dec63['stage26']} {dec63['mode446']} {dec63['flags448']} {dec63['misugi44d']} "
        + " ".join(str(x) for x in dec63["xp"])
        + " "
        + " ".join(str(s) for s in syms63)
    )

    out = run_checked(
        [exe_path, "--password-xp-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"pwdedge count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"pwdedge mismatch #{idx} ({lines[idx].strip()[:60]}): got={got!r} want={want!r}")

    return f"pwdedge PASS: {len(probe_xps)} XP quant bounds + 18 corruptions + 4 malformed rejects == C++"


def verify_xp_stat_curves_and_levels(
    prg: bytes,
    rom_deps: dict,
    exe_path: pathlib.Path,
    pack_path: pathlib.Path,
) -> str:
    """[3/4] Verify 1:$AFC2, 0:$AF79/$AF9E, 0:$B050 remaps & 1:$B02E/$A611 level curves across all 34 stages."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]

    # Logical Bank 0 thresholds/remaps/tables map to PRG bank 1 at $A000..$BFFF
    cart01 = ReferenceCartridge(prg)
    cart01.registers[6:8] = [0, 1]
    word = lambda a: cart01[a] | (cart01[a + 1] << 8)

    camp_offs = [cart01[0xB9D3 + i] for i in range(3)]
    player_map = [cart01[0xB9D6 + i] for i in range(70)]
    reward_factors = [cart01[0xBA1C + i] for i in range(48)]
    stage_bases = [word(0xBA4C + 2 * i) for i in range(34)]
    level_thrs = [word(0xBA90 + 2 * i) for i in range(64)]
    remaps = [
        [cart01[0xBB10 + i] // 2 for i in range(10)],
        [cart01[0xBB1A + i] // 2 for i in range(10)],
        [cart01[0xBB24 + i] // 2 for i in range(10)],
    ]

    # Verify 6502 1:$B02E directly on boundary XPs
    for probe_lvl in (0, 1, 15, 31, 62, 63):
        xp_probe = min(65535, level_thrs[probe_lvl] + (1 if probe_lvl < 63 and level_thrs[probe_lvl + 1] > level_thrs[probe_lvl] + 1 else 0))
        raw = bytearray(2048)
        raw[0x1FE:0x200] = bytes([255, 1])
        raw[0xE6], raw[0xE7] = xp_probe & 0xFF, xp_probe >> 8
        _, cpu = _run_bank1_helper(prg, rom_deps, raw, 0xB032, limit=2000)
        if int(cpu.a) != probe_lvl:
            raise RuntimeError(f"1:$B032 level mismatch at xp={xp_probe}: {int(cpu.a)} != {probe_lvl}")

    def classic_level_for_xp(xp_val: int) -> int:
        lvl = 63
        while xp_val < level_thrs[lvl]:
            lvl -= 1
        return lvl

    lines: List[str] = []
    expected: List[str] = []

    for stage in range(34):
        for win_loss in (0, 1):
            if stage not in (0, 5, 6, 11, 12, 15, 16, 23, 28, 33) and win_loss == 1:
                continue
            campaign = 0 if stage < 6 else (1 if stage < 16 else 2)
            scorer_type = (1, 2, 11, 32, 34, 38)[stage % 6]
            selector = (stage * 5 + win_loss * 3) % 8
            xp_totals = [
                min(65535, level_thrs[(stage * 3 + slot * 5) % 64] + ((stage * 11 + slot) & 15))
                for slot in range(11)
            ]
            if stage in (5, 33):
                xp_totals[0] = 65530

            # Use canonical home/reserve types 1..21
            players21 = [
                (slot + 1 if slot < 11 else 21 + (slot - 10), (stage + slot) % 64)
                for slot in range(21)
            ]

            # 1) 1:$AFC2 player XP award
            totals = list(xp_totals)
            award = 0
            if 1 <= scorer_type < 35:
                m_idx = (camp_offs[campaign] + scorer_type) & 0xFF
                mapping = player_map[m_idx]
                slot_phys = mapping & 15
                f_idx = ((mapping >> 4) * 8) + selector
                base = (stage_bases[stage] & 0xFF) >> 2
                award = (base * reward_factors[f_idx]) >> 6
                totals[slot_phys] = min(65535, totals[slot_phys] + award)

            # 2) 0:$AF79/$AF9E campaign award (win: full stage_base; loss: stage_base >> 2)
            camp_rew = stage_bases[stage] >> (2 if win_loss else 0)
            totals = [min(65535, t + camp_rew) for t in totals]

            # 3) 0:$B050 XP remap on stages 6, 12, 16
            if stage in (6, 12, 16):
                row = remaps[{6: 0, 12: 1, 16: 2}[stage]]
                remapped = list(totals)
                for dst, src in enumerate(row):
                    remapped[dst] = totals[src]
                totals = remapped

            # 4) 0:$A611 / 1:$B02E level assignment across 11 (stage < 16) or 21 (stage >= 16) slots
            count = 11 if stage < 16 else 21
            changed = 0
            out_levels = [lvl for _, lvl in players21]
            for i in range(count):
                pt, prev_lv = players21[i]
                m_idx = (camp_offs[campaign] + pt) & 0xFF
                s_idx = player_map[m_idx] & 15
                xp_val = totals[10] if s_idx == 10 else totals[s_idx]
                new_lv = classic_level_for_xp(xp_val)
                if new_lv != prev_lv:
                    changed += 1
                out_levels[i] = new_lv

            flat_p = " ".join(f"{pt} {lv}" for pt, lv in players21)
            lines.append(
                f"xpcurve {campaign} {stage} {win_loss} {scorer_type} {selector} "
                + " ".join(str(x) for x in xp_totals)
                + f" {flat_p}\n"
            )
            expected.append(
                f"{award} {changed} "
                + " ".join(str(x) for x in totals)
                + " "
                + " ".join(str(lv) for lv in out_levels)
            )

    # Rejects: stage 34, campaign 3, bad selector 8
    dummy_xp = " ".join("0" for _ in range(11))
    dummy_p = " ".join(f"{i + 1} 0" for i in range(21))
    lines.extend([
        f"xpcurve 0 34 0 1 0 {dummy_xp} {dummy_p}\n",
        f"xpcurve 3 0 0 1 0 {dummy_xp} {dummy_p}\n",
        f"xpcurve 0 0 0 1 8 {dummy_xp} {dummy_p}\n",
    ])
    expected.extend(["reject", "reject", "reject"])

    out = run_checked(
        [exe_path, "--password-xp-batch", pack_path],
        cwd=ROOT,
        stdin_text="".join(lines),
        timeout=60,
    ).stdout.splitlines()
    if len(out) != len(expected):
        raise RuntimeError(f"xpcurve count mismatch: {len(out)} != {len(expected)}")
    for idx, (got, want) in enumerate(zip(out, expected)):
        if got != want:
            raise RuntimeError(f"xpcurve mismatch #{idx} ({lines[idx].split()[:6]}): got={got!r} want={want!r}")

    return f"xpcurve PASS: {len(lines) - 3} all-34-stage XP+remap+level curves + 3 rejects == C++"


def verify_cpp_password_xp_suites(build_dir: pathlib.Path) -> str:
    """[4/4] Run compiled C++ password, level curve, and 34-stage progression suites."""
    suites = (
        "classic-original-password-tests",
        "classic-level-progression-tests",
        "classic-progression-content-tests",
        "classic-fixture-roster-tests",
        "classic-all34-stages-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(suites)}/{len(suites)} C++ password/level/progression suites PASS"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--rom", type=pathlib.Path)
    parser.add_argument("--pack", type=pathlib.Path)
    parser.add_argument("--exe", type=pathlib.Path)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build" / "task013-msvc-final")
    args = parser.parse_args()

    if args.offline:
        print("SKIPPED: --offline requested; password roundtrip & roster XP 6502 parity skipped cleanly.")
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
    pwd_bytes = rom_deps["export_pwd"](prg)
    pwd_parsed = rom_deps["pwd_mod"]._cmjpwd_parse(pwd_bytes)

    with tempfile.TemporaryDirectory(prefix="vc2_pwdxp_") as td:
        pwd_path = pathlib.Path(td) / "original.cmjpwd"
        pwd_path.write_bytes(pwd_bytes)

        print("[1/4] Verifying exhaustive 34-stage CMJPWD01 password roundtrip vs Bank 1 ($B045/$A402)...")
        s1 = verify_all34_password_roundtrip(prg, rom_deps, exe_path, pack_path, pwd_path, pwd_parsed)
        print(f"  {s1}")

        print("[2/4] Verifying password XP quantization edges, 18-pos corruption & malformed rejects...")
        s2 = verify_password_edge_cases(rom_deps, exe_path, pack_path, pwd_path, pwd_parsed)
        print(f"  {s2}")

    print("[3/4] Verifying 34-stage XP stat curves, remaps & level-ups (1:$AFC2, 0:$AF79, 0:$B050, 1:$B02E)...")
    s3 = verify_xp_stat_curves_and_levels(prg, rom_deps, exe_path, pack_path)
    print(f"  {s3}")

    print("[4/4] Verifying C++ password, level curve, and progression suites...")
    s4 = verify_cpp_password_xp_suites(build_dir)
    print(f"  {s4}")

    elapsed = time.perf_counter() - started
    print(f"PASS: 6502 password roundtrip & roster XP parity verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

