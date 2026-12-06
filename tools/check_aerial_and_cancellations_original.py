#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for boundary restarts, aerial duels,
and one-two / special move B-cancellations.

Compares compiled Classic binaries and CMJSHOT| pack in --build-dir directly
against the approved Japanese NES ROM in ../Captain-Majid-analysis (or F:/Captain-Majid-analysis)
via py65 CPU execution:
  1. Boundary Restarts: Bank 26/30 corner/throw/foul tables + 6502 corner-ai-pass &
     corner-editor CPU chains (308/308 checkpoints) + 11 C++ suites.
  2. Aerial Duels (ball_variant 1 low / 2 high): 6502 26:$89DA->$8A28 area duel
     preparation & comparison across 0..3 outcomes vs ai-action-candidate-tests
     (--defender & --contact) plus C++ aerial special-move suites.
  3. One-Two & Special Cancellations: 6502 Bank 30 one-two B-cancel (30:D9DC->D9E1->D5E5
     preserving $062D=130 & ball fractions) and attack special menu B-cancel
     (30:D67C->CFA9->D6BC without stamina debit), verified alongside C++ runtime suites.

Skips cleanly with exit code 0 if private ROM/pack/RAM seed or py65 is absent.
"""

from __future__ import annotations

import argparse
from collections import deque
import hashlib
import os
import pathlib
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


def verify_aerial_duels_6502(
    prg: bytes,
    pack_path: pathlib.Path,
    base_ram: bytes,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    from py65.devices.mpu6502 import MPU
    from trace_field_script import ObservedCartridge

    def trace_contact_entry(raw_bytes: bytearray, stop_pc: int):
        mem = ObservedCartridge(prg, bytes(raw_bytes), None, set())
        mem.registers[6:8] = [26, 27]
        mem[0x24], mem[0x25] = 26, 27
        mem[0x23] = mem[0x22] | 7
        mem.select = mem[0x23]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x89DA, 0xFD, cpu.UNUSED
        for _ in range(6000):
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == stop_pc:
                return mem, cpu
            if cpu.pc < 0x8000 or cpu.pc in (0xCB0F, 0xCAAE):
                raise RuntimeError(f"Unsupported 26:$89DA aerial path at pc=${cpu.pc:04X}")
            cpu.step()
        raise RuntimeError("Aerial duel 26:$89DA instruction limit exceeded")

    ai_cand_exe = resolve_binary(build_dir, "ai-action-candidate-tests")
    randoms = ((0, 0), (1, 0), (7, 255), (127, 128), (247, 247), (255, 255))
    def_cases: List[Tuple[int, ...]] = []
    def_expected: List[str] = []
    contact_cases: List[Tuple[int, ...]] = []
    contact_expected: List[str] = []
    codes = set()
    variants_seen = set()

    for kind in (23, 24, 32):
        actor = 1 + kind % 10
        off = 0x300 + 12 * actor
        for variant in (1, 2):
            variants_seen.add(variant)
            for defense, subtype in ((2, 0), (2, 1), (4, 0)):
                for attack in (1, 4, 6):
                    for stamina in (0, 80, 65535):
                        raw = bytearray(base_ram)
                        raw[0x5FB], raw[0x441], raw[0x3A] = 11, 12, 0
                        raw[off : off + 4] = bytes((kind, stamina & 255, stamina >> 8, 15))
                        raw[0x601] = actor
                        raw[0x60B] = defense
                        raw[0x606] = subtype
                        raw[0x44E] = variant
                        raw[0x43B] = attack
                        raw[0x43C] = 0
                        raw[0x616] = 0
                        m_def, c_def = trace_contact_entry(raw, 0x8A05)
                        p_base = m_def[0x32] + 256 * m_def[0x33]
                        cost = m_def[0x43F] + 256 * m_def[0x440]
                        rem = m_def[off + 1] + 256 * m_def[off + 2]
                        def_cases.append((actor, kind, stamina & 255, stamina >> 8, 15, attack, 0, variant, defense, subtype))
                        def_expected.append(f"{p_base} {m_def[0x445]} {cost} {rem} {int(bool(m_def[0x3A] & 128))} {c_def.p & 1}")

            for first, second in randoms:
                for power in (0, 12, 18, 25, 257, 65535):
                    raw = bytearray(base_ram)
                    raw[0x5FB], raw[0x441], raw[0x3A] = 11, 12, 0
                    raw[off : off + 4] = bytes((kind, 80, 0, 15))
                    raw[0x601] = actor
                    raw[0x60B] = 2
                    raw[0x606] = 0
                    raw[0x44E] = variant
                    raw[0x43B] = 4
                    raw[0x43C] = 0
                    raw[0x616] = 0
                    raw[0x61C : 0x61E] = power.to_bytes(2, "little")
                    raw[0xE2], raw[0xE3] = first, second
                    m_cmp, c_cmp = trace_contact_entry(raw, 0x8A28)
                    cost = m_cmp[0x43F] + 256 * m_cmp[0x440]
                    rem = m_cmp[off + 1] + 256 * m_cmp[off + 2]
                    p_base = m_cmp[0x32] + 256 * m_cmp[0x33]
                    contact_cases.append((actor, kind, 80, 0, 15, 4, 0, variant, 2, 0, power, first, second))
                    contact_expected.append(
                        f"{rem} {cost} {m_cmp[0x445]} {p_base} {m_cmp[0x71]} {m_cmp[0x619]} "
                        f"{c_cmp.a} {c_cmp.y} {m_cmp[0x43E]} {m_cmp[0x61C] + 256 * m_cmp[0x61D]}"
                    )
                    codes.add(c_cmp.y)

    def_proc = run_checked(
        [ai_cand_exe, "--defender", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, row)) + "\n" for row in def_cases),
    )
    def_actual = def_proc.stdout.splitlines()
    if len(def_actual) != len(def_expected):
        raise RuntimeError(f"Aerial defender batch count mismatch: {len(def_actual)} != {len(def_expected)}")
    for idx, (row, got, exp) in enumerate(zip(def_cases, def_actual, def_expected)):
        if got != exp:
            raise RuntimeError(f"Aerial defender 6502 mismatch row {idx} {row}: C++={got!r} != 6502={exp!r}")

    cmp_proc = run_checked(
        [ai_cand_exe, "--contact", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, row)) + "\n" for row in contact_cases),
    )
    cmp_actual = cmp_proc.stdout.splitlines()
    if len(cmp_actual) != len(contact_expected):
        raise RuntimeError(f"Aerial contact batch count mismatch: {len(cmp_actual)} != {len(contact_expected)}")
    for idx, (row, got, exp) in enumerate(zip(contact_cases, cmp_actual, contact_expected)):
        if got != exp:
            raise RuntimeError(f"Aerial contact 6502 mismatch row {idx} {row}: C++={got!r} != 6502={exp!r}")
    if codes != {0, 1, 2, 3} or variants_seen != {1, 2}:
        raise RuntimeError(f"Incomplete aerial duel coverage: outcomes={codes}, variants={variants_seen}")

    for stem in ("special-move-runtime-tests", "classic-area-menu-session-tests", "area-shot-continuation-tests"):
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=60)

    return (
        f"26:$89DA->$8A28 aerial(v=1,2) prep={len(def_cases)} & contact={len(contact_cases)} "
        f"(outcomes={sorted(codes)}) + 3 C++ suites PASS"
    )


def verify_one_two_and_special_cancellations_6502(
    prg: bytes,
    base_ram: bytes,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    from py65.devices.mpu6502 import MPU
    from trace_field_script import ObservedCartridge

    def make_menu_cpu(ram_seed: bytearray):
        mem = ObservedCartridge(prg, bytes(ram_seed), None, set())
        mem.ram[:0x1A] = bytes(0x1A)
        for addr, val in (
            (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1),
            (6, 0x50), (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB),
            (0x24, 26), (0x25, 27),
        ):
            mem[addr] = val
        mem[0x23] = mem[0x22] | 7
        mem.select = mem[0x23]
        mem.registers[6:8] = [26, 27]
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xE38A, 0x50, cpu.UNUSED
        return mem, cpu

    # 1. One-two B-cancel in py65: 30:D5E5 -> D67C -> D9DC ($062D=130) -> B at D9E1 -> D5E5
    raw_ot = bytearray(base_ram)
    raw_ot[0x430:0x435] = bytes(5)
    raw_ot[0x634], raw_ot[0x636] = 17, 203
    mem, cpu = make_menu_cpu(raw_ot)
    stage, held, pressed = 0, 0, 0
    ot_fractions = (mem[0x634], mem[0x636])
    saw_d9dc = False
    for _ in range(1_000_000):
        bank = mem.bank_at(cpu.pc)
        if bank == 30 and cpu.pc == 0xD5E5:
            if stage == 0:
                held, pressed, stage = 4, 4, 1   # select One-Two
            elif stage == 1:
                held, pressed, stage = 128, 128, 2  # confirm A -> D67C
            elif stage == 5:
                if mem[0x62D] != 130 or (mem[0x634], mem[0x636]) != ot_fractions:
                    raise RuntimeError(
                        f"6502 one-two B-cancel corrupted $062D ({mem[0x62D]}) or fractions {(mem[0x634], mem[0x636])}"
                    )
                break
        if bank == 30 and cpu.pc == 0xD67C and stage == 2:
            held, pressed, stage = 0, 0, 3
        if bank == 30 and cpu.pc == 0xD9DC and stage == 3:
            if mem[0x62D] != 130 or mem[0x430] == 0:
                raise RuntimeError(f"6502 one-two D9DC did not populate $062D=130 ($062D={mem[0x62D]}, $0430={mem[0x430]})")
            saw_d9dc = True
            held, pressed, stage = 0, 0, 4
        if bank == 30 and cpu.pc == 0xD9E1 and stage == 4:
            held, pressed, stage = 64, 64, 5   # cancel B
        if cpu.pc == 0xCAAE:
            mem.instruction = None
            mem[0x1B] |= 128
            mem[0x515] = 0
            mem[0x1C], mem[0x1E] = held, pressed
            if mem[0x498]:
                mem[0x498] -= 1
        cpu.step()
    else:
        raise RuntimeError("6502 one-two B-cancel instruction bound exceeded")
    if not saw_d9dc:
        raise RuntimeError("6502 one-two trace never reached 30:D9DC")

    # 2. Attack Special Menu B-cancel in py65 (Tsubasa type=1, variant=2 high ball):
    #    30:D5E5 -> D67C -> CFA9 (Down cursor -> B cancel) -> D6BC -> D5E5 with 0 stamina debit
    raw_sp = bytearray(base_ram)
    raw_sp[0x430:0x435] = bytes(5)
    owner_sp = raw_sp[0x441]
    raw_sp[0x5FB] = 0
    raw_sp[0x44E] = 2  # high ball aerial
    raw_sp[0x635], raw_sp[0x637] = 180, 124
    raw_sp[0x5FE] = ((180 - 48) // 8) * 12 + (124 - 80) // 8
    off_sp = 0x300 + 12 * owner_sp
    raw_sp[off_sp] = 1   # Tsubasa
    raw_sp[off_sp + 1 : off_sp + 3] = (400).to_bytes(2, "little")
    mem2, cpu2 = make_menu_cpu(raw_sp)
    stage2, held2, pressed2 = 0, 0, 0
    saw_cfa9 = saw_d6bc = False
    for _ in range(1_000_000):
        bank = mem2.bank_at(cpu2.pc)
        if bank == 30 and cpu2.pc == 0xD5E5:
            if stage2 == 0:
                held2, pressed2, stage2 = 1, 1, 1  # Up -> Shot
            elif stage2 == 1:
                held2, pressed2, stage2 = 128, 128, 2  # A -> D67C
            elif stage2 == 6:
                rem_sp = mem2[off_sp + 1] + 256 * mem2[off_sp + 2]
                if rem_sp != 400:
                    raise RuntimeError(f"6502 special menu B-cancel debited stamina: {rem_sp} != 400")
                break
        if bank == 30 and cpu2.pc == 0xD67C and stage2 == 2:
            held2, pressed2, stage2 = 0, 0, 3
        if bank == 30 and cpu2.pc == 0xCFA9:
            if mem2[0x430] == 0:
                raise RuntimeError("Expected Tsubasa aerial special catalog at 30:CFA9")
            saw_cfa9 = True
            if stage2 == 3:
                mem2[0x1C] = mem2[0x1E] = 4
                held2, pressed2, stage2 = 0, 0, 4
            elif stage2 == 4:
                mem2[0x1C] = mem2[0x1E] = 64
                held2, pressed2, stage2 = 0, 0, 5
        if bank == 30 and cpu2.pc == 0xD6BC and stage2 == 5:
            saw_d6bc = True
            held2, pressed2, stage2 = 0, 0, 6
        if cpu2.pc == 0xCAAE:
            mem2.instruction = None
            mem2[0x1B] |= 128
            mem2[0x515] = 0
            mem2[0x1C], mem2[0x1E] = held2, pressed2
            if mem2[0x498]:
                mem2[0x498] -= 1
        cpu2.step()
    else:
        raise RuntimeError("6502 special attack menu B-cancel instruction bound exceeded")
    if not (saw_cfa9 and saw_d6bc):
        raise RuntimeError(f"6502 special menu trace incomplete: cfa9={saw_cfa9}, d6bc={saw_d6bc}")

    for stem in ("special-move-session-tests", "classic-away-area-menu-session-tests", "match-client-tests"):
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=60)

    return (
        "30:D9DC->D9E1(B)->D5E5 one-two cancel ($062D=130 & fractions) + "
        "30:CFA9->D6BC(B)->D5E5 aerial special cancel (0 debit) + 3 C++ suites PASS"
    )


def main(argv: Optional[Sequence[str]] = None) -> int:
    analysis_dir = resolve_analysis_dir(ROOT)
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
        default=analysis_dir / "Japanese-base-md5-77012436.nes",
        help="Path to approved Japanese ROM outside checkout",
    )
    parser.add_argument(
        "--pack",
        type=pathlib.Path,
        default=analysis_dir / "field-ai-pipe-20261204.cmjpack",
        help="Path to CMJSHOT| pack outside checkout",
    )
    parser.add_argument(
        "--ram",
        type=pathlib.Path,
        default=analysis_dir / "equalizer5-pass-choice-entry-original.ram",
        help="Path to private 2048-byte RAM baseline outside checkout",
    )
    parser.add_argument(
        "--skip-boundaries",
        action="store_true",
        help="Skip invoking check_boundary_and_corners_original.py subprocess",
    )
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    rom_path = args.rom.resolve()
    pack_path = args.pack.resolve()
    ram_path = args.ram.resolve()

    if not rom_path.is_file() or not pack_path.is_file() or not ram_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack/RAM not present ({rom_path}); "
            "6502 boundary/aerial/cancellation differential skipped cleanly."
        )
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0
    try:
        from verify_action_strength import PAYLOAD_SHA256  # noqa: F401
        import py65  # noqa: F401
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 or helper dependency ({exc}).")
        return 0

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]
    base_ram = ram_path.read_bytes()
    if len(base_ram) != 2048:
        print("FAIL: Expected 2048-byte private RAM snapshot", file=sys.stderr)
        return 1

    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_waveb_rom_") as tmp:
        work = pathlib.Path(tmp)
        step = 1
        total_steps = 2 if args.skip_boundaries else 3
        if not args.skip_boundaries:
            print(f"[{step}/{total_steps}] Verifying 6502 boundary restarts & corners...")
            proc = run_checked(
                [
                    sys.executable,
                    ROOT / "tools" / "check_boundary_and_corners_original.py",
                    "--build-dir",
                    build_dir,
                    "--rom",
                    rom_path,
                    "--pack",
                    pack_path,
                ],
                cwd=ROOT,
                timeout=180,
            )
            print(f"  PASS: {proc.stdout.strip().splitlines()[-1]}")
            step += 1

        print(f"[{step}/{total_steps}] Verifying 6502 aerial duels (ball_variant 1 & 2) vs ai-action-candidate-tests...")
        s_aerial = verify_aerial_duels_6502(prg, pack_path, base_ram, build_dir, work)
        print(f"  PASS: {s_aerial}")
        step += 1

        print(f"[{step}/{total_steps}] Verifying 6502 one-two & aerial special-move B-cancellations...")
        s_cancel = verify_one_two_and_special_cancellations_6502(prg, base_ram, build_dir, work)
        print(f"  PASS: {s_cancel}")

    elapsed = time.monotonic() - started
    print(f"PASS: 6502 boundary restarts, aerial duels & cancellations verified in {elapsed:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
