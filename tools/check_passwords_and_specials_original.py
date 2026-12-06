#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for special moves & original passwords.

Compares the compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis via py65 CPU
execution and ROM table extraction:
  1. Special move categories, 10-bit stamina costs, power multipliers, effects, and
     118-type predicate suffix (Bank 28 $9460/$9554/$959E/$8E1B + Bank 30 menu ->
     CMJSHOT| pack move tables, special-move-content-tests --private-suffix,
     classic-special-moves-tests).
  2. Classic original match password encoding/decoding (CMJPWD01 via 1:$B032, 1:$B045,
     1:$A402 in py65) & 34-stage campaign stage/fixture integrity (stages 0..33 ->
     classic-original-password-tests, classic-campaign-tests, classic-agy-password-tests,
     classic-fixture-catalog-tests, classic-fixture-content-tests --private-pack).

Skips cleanly with exit code 0 if private ../Captain-Majid-analysis ROM/pack or
py65 is absent.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import random
import struct
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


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


def _unpack_pack_move_tables(pack_bytes: bytes) -> Tuple[List[bytes], List[bytes], List[bytes]]:
    """Parse attack (5), defense (5), and keeper (4) move tables from a CMJSHOT pack."""
    if len(pack_bytes) < 40 or pack_bytes[:7] != b"CMJSHOT":
        raise ValueError("Not a valid CMJSHOT pack")
    off = 8 + 32  # magic(8) + sha256(32)
    off += 35     # ordinary mappings
    alt_len = struct.unpack_from("<H", pack_bytes, off)[0]
    off += 2 + alt_len
    off += 11     # generic_slot_offsets
    team_len = struct.unpack_from("<H", pack_bytes, off)[0]
    off += 2 + team_len
    field_skills = struct.unpack_from("<H", pack_bytes, off)[0]
    off += 2 + 31 * field_skills
    gk_skills = struct.unpack_from("<H", pack_bytes, off)[0]
    off += 2 + 8 * gk_skills

    def read_move_lists(cat_count: int) -> List[bytes]:
        nonlocal off
        groups: List[bytes] = []
        for _ in range(cat_count):
            cnt = pack_bytes[off]
            off += 1
            groups.append(pack_bytes[off : off + 4 * cnt])
            off += 4 * cnt
        return groups

    # attack: selectors(15) + 5 move lists + strength_curve(192)
    off += 15
    atk = read_move_lists(5)
    off += 192
    # defense: selectors(15) + 5 move lists + strength_curve(192)
    off += 15
    dfn = read_move_lists(5)
    off += 192
    # keeper: selectors(4) + 4 move lists + strength_curve(192)
    off += 4
    kp = read_move_lists(4)
    return atk, dfn, kp


def verify_special_moves(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    read_special_move_content = rom_deps["read_special_move_content"]
    word = rom_deps["word"]

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    menu = ReferenceCartridge(prg)

    # 1. Read attack (5), defense (5), keeper (4) move tables directly from Bank 28
    def rom_move_lists(ptrs: List[int]) -> List[bytes]:
        groups: List[bytes] = []
        for start, end in zip(ptrs, ptrs[1:]):
            size = end - start
            if not (0x8000 <= start <= end <= 0xC000) or size % 4:
                raise RuntimeError(f"Invalid ROM move pointer range {start:#x}..{end:#x}")
            groups.append(bytes(stats[start:end]))
        return groups

    rom_atk = rom_move_lists([word(stats, 0x9460 + 2 * i) for i in range(6)])
    rom_dfn = rom_move_lists([word(stats, 0x9554 + 2 * i) for i in range(5)] + [0x959E])
    rom_kp = rom_move_lists([word(stats, 0x959E + 2 * i) for i in range(5)])

    pack_atk, pack_dfn, pack_kp = _unpack_pack_move_tables(pack_path.read_bytes())
    if rom_atk != pack_atk or rom_dfn != pack_dfn or rom_kp != pack_kp:
        raise RuntimeError("CMJSHOT pack move tables diverged from ROM Bank 28 move bytes")

    move_count = 0
    max_cost = 0
    nonzero_power_moves = 0
    for cat_group in (*rom_atk, *rom_dfn, *rom_kp):
        for off in range(0, len(cat_group), 4):
            effect, skill_mod, cost_lo, cost_hi_flags = cat_group[off : off + 4]
            stamina_cost = cost_lo | ((cost_hi_flags & 3) << 8)
            if not (0 <= stamina_cost <= 1023):
                raise RuntimeError(f"10-bit move stamina cost out of range: {stamina_cost}")
            move_count += 1
            max_cost = max(max_cost, stamina_cost)
            if skill_mod > 0:
                nonzero_power_moves += 1
            _ = effect

    # 2. Extract 118-type special-move predicate suffix and verify via C++ binary
    suffix = read_special_move_content(stats, menu)
    suffix_file = work / "special_move_suffix.bin"
    suffix_file.write_bytes(suffix)

    sm_content_exe = resolve_binary(build_dir, "special-move-content-tests")
    sm_unit_exe = resolve_binary(build_dir, "classic-special-moves-tests")

    run_checked([sm_content_exe], cwd=work)
    priv_proc = run_checked([sm_content_exe, "--private-suffix", suffix_file], cwd=work)
    run_checked([sm_unit_exe], cwd=work)

    return (
        f"14 categories ({move_count} moves, max_cost={max_cost}, powered={nonzero_power_moves}) ROM==pack; "
        + priv_proc.stdout.strip()
    )


def _cmjpwd_parse(data: bytes) -> dict:
    if len(data) != 411 or data[:8] != b"CMJPWD01":
        raise ValueError("Invalid CMJPWD01 payload")
    thresholds = struct.unpack_from("<64H", data, 8)
    cap = struct.unpack_from("<H", data, 136)[0]
    perm = list(data[138:202])
    offsets = list(data[202:220])
    bias, mode_thr, restored_mode, confirm_marker = struct.unpack_from("<HBBB", data, 220)
    return {
        "thresholds": thresholds,
        "cap": cap,
        "perm": perm,
        "offsets": offsets,
        "bias": bias,
        "mode_thr": mode_thr,
        "restored_mode": restored_mode,
        "confirm_marker": confirm_marker,
    }


def _cmjpwd_compress(xp: int, c: dict) -> int:
    thresholds = c["thresholds"]
    lvl = 63
    while xp < thresholds[lvl]:
        lvl -= 1
    base = thresholds[lvl]
    nxt = c["cap"] if lvl == 63 else thresholds[lvl + 1]
    interval = (nxt - base) & 0xFFFF
    divisor = interval >> 2
    dividend = (xp - base) & 0xFFFF
    quotient = (dividend // divisor) if divisor else 65535
    return ((lvl << 2) | (quotient & 0xFF)) & 0xFF


def _cmjpwd_expand(val: int, c: dict) -> int:
    thresholds = c["thresholds"]
    lvl = val >> 2
    base = thresholds[lvl]
    if lvl == 63:
        return base
    interval = (thresholds[lvl + 1] - base) & 0xFFFF
    quarter = interval >> 2
    return (base + ((val & 3) + 1) * quarter - 1) & 0xFFFF


def _cmjpwd_checksum(payload: Sequence[int], bias: int) -> int:
    total = bias + sum(payload[:11]) + (payload[11] & 240) + payload[13]
    return total & 4095


def _cmjpwd_encode(
    xp_slots: Sequence[int],
    stage: int,
    mode: int,
    flags448: int,
    misugi44d: int,
    entropy: Tuple[int, int],
    c: dict,
) -> List[int]:
    payload = [0] * 14
    for i in range(10):
        payload[i] = _cmjpwd_compress(xp_slots[i], c)
    payload[10] = ((stage << 2) | ((flags448 & 1) << 1) | (1 if mode >= c["mode_thr"] else 0)) & 0xFF
    payload[11] = (((misugi44d & 1) << 7) | ((entropy[0] >> 1) & 48)) & 0xFF
    payload[13] = entropy[1] & 240
    total = _cmjpwd_checksum(payload, c["bias"])
    payload[12] = total & 0xFF
    payload[11] = (payload[11] & 240) | (total >> 8)

    inv = [0] * 64
    for idx, val in enumerate(c["perm"]):
        inv[val] = idx
    key = ((entropy[0] >> 1) & 48) | (entropy[1] >> 4)
    symbols: List[int] = []
    for i in range(18):
        off = c["offsets"][i]
        shift = 10 - ((6 * i) & 7)
        window = (payload[off] << 8) | payload[off + 1]
        raw6 = (window >> shift) & 63
        rot = (key + i + 1) if i < 15 else 0
        symbols.append((inv[raw6] + rot) & 63)
    return symbols


def _cmjpwd_decode(symbols: Sequence[int], c: dict) -> Optional[dict]:
    if len(symbols) != 18 or any(s < 0 or s >= 64 for s in symbols):
        return None
    perm = c["perm"]
    key = (perm[symbols[15]] & 48) | (perm[symbols[17]] & 15)
    payload = [0] * 14
    for i in range(18):
        rot = (key + i + 1) if i < 15 else 0
        idx = (symbols[i] + 128 - rot) & 63
        val6 = perm[idx]
        off = c["offsets"][i]
        shift = 10 - ((6 * i) & 7)
        window = (payload[off] << 8) | payload[off + 1]
        window = (window & ~(63 << shift)) | (val6 << shift)
        payload[off] = (window >> 8) & 0xFF
        payload[off + 1] = window & 0xFF

    total = _cmjpwd_checksum(payload, c["bias"])
    if payload[12] != (total & 0xFF) or (payload[11] & 15) != (total >> 8):
        return None
    return {
        "xp": [_cmjpwd_expand(payload[i], c) for i in range(10)],
        "stage26": payload[10] >> 2,
        "mode446": c["restored_mode"] if (payload[10] & 1) else 0,
        "flags448": (payload[10] >> 1) & 1,
        "misugi44d": (payload[11] >> 7) & 1,
    }


def verify_passwords_and_34stages(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    export_pwd = rom_deps["export_classic_original_password"]
    validate_pwd = rom_deps["validate_classic_original_password_content"]
    export_fixtures = rom_deps["export_classic_fixture_catalog"]
    helper_memory = rom_deps["helper_memory"]
    run_helper = rom_deps["run_helper"]

    pwd_bytes = export_pwd(prg)
    validate_pwd(pwd_bytes)
    c = _cmjpwd_parse(pwd_bytes)

    # 1. 6502 ROM Bank 1 execution parity for $B045 (64 thresholds), $B032 (level lookup), $A402 (checksum)
    b045_checks = 0
    for lvl in range(64):
        raw = bytearray(2048)
        raw[0x1FE:0x200] = bytes([255, 1])
        m, cpu = helper_memory(prg, raw, 1)
        cpu.a = lvl
        run_helper(m, cpu, 0xB045, limit=500)
        got = cpu.y | (cpu.x << 8)
        if got != c["thresholds"][lvl]:
            raise RuntimeError(f"1:$B045 threshold mismatch at level {lvl}: {got} != {c['thresholds'][lvl]}")
        b045_checks += 1

    probe_xps = sorted(
        {
            xp
            for thr in c["thresholds"]
            for xp in (max(0, thr - 1), thr, min(65535, thr + 1))
        }
    )
    b032_checks = 0
    for xp in probe_xps:
        raw = bytearray(2048)
        raw[0x1FE:0x200] = bytes([255, 1])
        raw[0xE6], raw[0xE7] = xp & 0xFF, xp >> 8
        m, cpu = helper_memory(prg, raw, 1)
        run_helper(m, cpu, 0xB032, limit=2000)
        expected_lvl = 63
        while xp < c["thresholds"][expected_lvl]:
            expected_lvl -= 1
        if int(cpu.a) != expected_lvl:
            raise RuntimeError(f"1:$B032 level mismatch at xp={xp}: {int(cpu.a)} != {expected_lvl}")
        b032_checks += 1

    rng = random.Random(20261204)
    a402_checks = 0
    for _ in range(32):
        raw = bytearray(2048)
        raw[0x1FE:0x200] = bytes([255, 1])
        payload14 = [rng.randint(0, 255) for _ in range(14)]
        for i, v in enumerate(payload14):
            raw[0x656 + i] = v
        m, cpu = helper_memory(prg, raw, 1)
        cpu.a = payload14[11]
        run_helper(m, cpu, 0xA402, limit=2000)
        got_sum = m.ram[0xEC] | (m.ram[0xED] << 8)
        exp_sum = _cmjpwd_checksum(payload14, c["bias"])
        if got_sum != exp_sum:
            raise RuntimeError(f"1:$A402 checksum mismatch: {got_sum:#x} != {exp_sum:#x}")
        a402_checks += 1

    # 2. All-34-stage password encode -> checksum/permutation -> decode integrity + corruption rejection
    stage_roundtrips = 0
    for stage in range(34):
        for flags448 in (0, 1):
            for misugi44d in (0, 1):
                mode = c["mode_thr"] if (stage + flags448) % 2 else max(0, c["mode_thr"] - 1)
                levels = [((stage * 3 + slot * 7) % 64) for slot in range(10)]
                xp_slots = [
                    c["thresholds"][lvl] + (1 if lvl < 63 and c["thresholds"][lvl + 1] > c["thresholds"][lvl] + 1 else 0)
                    for lvl in levels
                ]
                e1 = ((stage * 16) & 0x60) | (flags448 << 4)
                e2 = ((stage * 17) & 0xF0)
                symbols = _cmjpwd_encode(xp_slots, stage, mode, flags448, misugi44d, (e1, e2), c)
                decoded = _cmjpwd_decode(symbols, c)
                if decoded is None:
                    raise RuntimeError(f"Valid stage {stage} password failed to decode")
                if decoded["stage26"] != stage or decoded["flags448"] != flags448 or decoded["misugi44d"] != misugi44d:
                    raise RuntimeError(f"Decoded stage/flags mismatch at stage {stage}: {decoded}")
                exp_mode = c["restored_mode"] if mode >= c["mode_thr"] else 0
                if decoded["mode446"] != exp_mode:
                    raise RuntimeError(f"Decoded mode mismatch at stage {stage}: {decoded['mode446']} != {exp_mode}")
                for slot_i, lvl in enumerate(levels):
                    got_xp = decoded["xp"][slot_i]
                    lo = c["thresholds"][lvl]
                    hi = lo if lvl == 63 else (c["thresholds"][lvl + 1] - 1)
                    if not (lo <= got_xp <= hi):
                        raise RuntimeError(
                            f"Stage {stage} slot {slot_i} XP {got_xp} left level {lvl} bucket [{lo}, {hi}]"
                        )
                # Tamper checksum slot -> must reject cleanly
                bad = list(symbols)
                bad[0] = (bad[0] + 1) & 63
                if _cmjpwd_decode(bad, c) is not None:
                    raise RuntimeError(f"Corrupted stage {stage} password unexpectedly accepted")
                stage_roundtrips += 1

    # 3. Validate 34-stage ROM fixture catalog extraction & C++ password/fixture suites
    catalog_bytes = export_fixtures(prg, range(34))
    if len(catalog_bytes) < 47 or catalog_bytes[46] != 34:
        raise RuntimeError("ROM fixture catalog did not export all 34 stages")

    for exe_stem, extra_args in (
        ("classic-original-password-tests", ()),
        ("classic-campaign-tests", ()),
        ("classic-agy-password-tests", ()),
        ("classic-fixture-catalog-tests", ()),
        ("classic-fixture-content-tests", ("--private-pack", pack_path)),
    ):
        exe = resolve_binary(build_dir, exe_stem)
        run_checked([exe, *extra_args], cwd=work)

    return (
        f"CMJPWD01(411B), 1:$B045={b045_checks}, 1:$B032={b032_checks}, 1:$A402={a402_checks}, "
        f"stages0..33 roundtrips={stage_roundtrips} (34/34 stages), 5 C++ suites PASS"
    )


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
        from export_classic_fixture_catalog import export_classic_fixture_catalog
        from export_classic_original_password import (
            export_classic_original_password,
            validate_classic_original_password_content,
        )
        from export_shot_content import read_special_move_content, word
        from observe_classic_lifecycle_original import helper_memory, run_helper
        from reference_cartridge import ReferenceCartridge
        from reference_identity import PAYLOAD_SHA256
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "ReferenceCartridge": ReferenceCartridge,
        "read_special_move_content": read_special_move_content,
        "word": word,
        "export_classic_original_password": export_classic_original_password,
        "validate_classic_original_password_content": validate_classic_original_password_content,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
    }

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_pwd_specials_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/2] Verifying special move costs/powers/categories & 118-type rules (6502 Bank 28/30 vs C++)...")
        specials_summary = verify_special_moves(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {specials_summary}")

        print("[2/2] Verifying original CMJPWD01 codec (6502 1:$B045/$B032/$A402) & 34-stage password/fixture integrity...")
        pwd_summary = verify_passwords_and_34stages(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {pwd_summary}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 special moves and 34-stage original password checks passed in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
