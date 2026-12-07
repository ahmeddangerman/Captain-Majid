#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 58):
Ordinary human pass target initialization & ball-fraction retention (`30:$D7E8->31:$E6EC->30:$D80A`),
pass target cursor navigation, candidate scan & confirmation/cancel (`30:$D80F..$D832`,
`30:$D8F7..$D949`, `30:$D84B`, `30:$D83E->$D5E5`), and pass defense selection, attacker
preparation & target/distance math (`26:$804C->$804F`, `30:$E059`, `30:$DF8B`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 30 `$D7E8->31:$E6EC->$D80A` ordinary human pass target setup
        (`--begin-ordinary-human-pass-target`) across carrier positions, low-byte
        fractions `(0..255)` & ball-fraction retention + replay rejection vs
        `captain-phase-session`.
  [2/4] 6502 Bank 30 `$D80F..$D832` cursor movement + `$D8F7..$D949` candidate scan
        (`--poll-ordinary-human-pass-cursor`) across D-pad directions, edges & 0/1/2-ally
        occupancies, `$D84B` confirmation (`--confirm-ordinary-human-pass-target` incl.
        multi-ally chooser rejection & `pressed & 192` poll rejection), and `$D83E->$D5E5`
        B-cancel vs `captain-phase-session` + `py65`.
  [3/4] 6502 Bank 30 `$E059` target-cell & `$DF8B` pass-distance math + Bank 26
        `$804C->$804F` ordinary pass defense selection & attacker prep
        (`--begin-ordinary-pass-defenses`, `--record-ordinary-pass-defense`,
        `--prepare-ordinary-pass`) across 1..3 defenders, actions 0..2, out-of-order
        rejections & `--interactive` chains vs `captain-phase-session`.
  [4/4] 8 C++ home-pass-target, field-pass-session, pass-distance, pass-target,
        control-travel & general-pass regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 58
SUITE_NAME = "ordinary_pass_cursor_target_and_field_handoff"


def resolve_analysis_dir(repo_root: pathlib.Path, explicit: Optional[pathlib.Path] = None) -> pathlib.Path:
    if explicit is not None:
        return explicit
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    candidates = [
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build",
    ]
    if os.name == "nt":
        candidates.append(pathlib.Path("F:/Captain Tsubasa/build/task013-msvc-final"))
    for cand in candidates:
        if cand.is_dir():
            return cand
    return candidates[0]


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


def _build_kickoff_menu_seeds(prg: bytes, rom_deps: dict) -> Tuple[bytes, bytes, bytes]:
    """Build deterministic side-0 control_ready (9), menu_open (11), and pass_selected (19) RAM."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    trace_recovery = rom_deps["trace_recovery"]
    trace_menu = rom_deps["trace_menu"]

    m = ObservedCartridge(prg, bytes(2048), None, set())
    m.registers[6:8] = [28, 29]
    m[0x24], m[0x25], m[0x23] = 28, 29, 7
    m.select = 7
    m[0x2B] = 3
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x8B22, 0xFD, c.UNUSED
    for _ in range(10000):
        if c.pc == 0x0200:
            break
        c.step()
    else:
        raise RuntimeError("Bank 28 $8B22 base init exceeded instruction limit")

    ram = bytearray(m.ram[:2048])
    for ident in range(22):
        ram[0x300 + 12 * ident : 0x304 + 12 * ident] = bytes((1, 100, 1, 15))
    ram[0x300], ram[0x384] = 33, 82
    ram[0x5F7:0x5F9] = (449).to_bytes(2, "little")
    ram[0x5FB], ram[0x629] = 0, 0

    m2 = ObservedCartridge(prg, bytes(ram), None, set())
    m2.registers[6:8] = [26, 27]
    m2[0x24], m2[0x25], m2[0x23] = 26, 27, 7
    m2.select = 7
    c2 = MPU(memory=m2)
    c2.pc, c2.sp, c2.p = 0xDAE9, 0xFD, c2.UNUSED
    for _ in range(20000):
        if c2.pc == 0xDB0E:
            break
        c2.step()
    else:
        raise RuntimeError("Kickoff $DAE9->$DB0E exceeded instruction limit")
    c2.pc = 0xDB13
    for _ in range(50):
        if c2.pc == 0xDB1E:
            break
        c2.step()
    else:
        raise RuntimeError("Kickoff $DB13->$DB1E exceeded instruction limit")

    _, ram9 = trace_recovery(prg, bytes(m2.ram[:2048]), prepare_control=True)
    _, ram11 = trace_menu(prg, ram9, "open")
    _, ram19 = trace_menu(prg, ram11, "poll", 2)
    return ram9, ram11, ram19


def _trace_cursor_and_candidates_6502(
    prg: bytes,
    ram_before: bytes,
    held: int,
    rom_deps: dict,
) -> bytes:
    """Execute 30:$D80F..$D832 (cursor move) + 30:$D8F7..$D949 (candidate scan) if cursor changed."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, ram_before, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1C], mem[0x1E] = held, 0
    old_cursor = mem[0x624]

    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD80F, 0xFD, cpu.UNUSED
    for _ in range(80):
        if cpu.pc in (0xD832, 0xD837):
            break
        cpu.step()
    else:
        raise RuntimeError("30:$D80F cursor arithmetic did not stop")

    if mem[0x624] != old_cursor:
        cpu.pc, cpu.sp, cpu.p = 0xD8F7, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0xD949:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError("30:$D8F7 candidate scan left PRG")
            cpu.step()
        else:
            raise RuntimeError("30:$D8F7 candidate scan exceeded instruction bound")
    return bytes(mem.ram[:2048])


def _trace_confirm_target_6502(
    prg: bytes,
    ram_target: bytes,
    rom_deps: dict,
) -> bytes:
    """Execute 30:$D83F->$D852->$D84B target confirmation for empty (0 allies) or single ally."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, ram_target, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1C], mem[0x1E] = 0, 128

    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD83F, 0xFD, cpu.UNUSED
    for _ in range(500):
        bank = mem.bank_at(cpu.pc)
        if bank == 30 and cpu.pc in (0xD84B, 0xD868):
            return bytes(mem.ram[:2048])
        if cpu.pc < 0x8000:
            raise RuntimeError(f"30:$D83F confirmation left PRG at ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError("30:$D83F confirmation exceeded instruction bound")


def _trace_cancel_target_6502(
    prg: bytes,
    ram_target: bytes,
    mask: int,
    rom_deps: dict,
) -> bytes:
    """Execute 30:$D837->$D83E B-cancel return."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, ram_target, None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x1C], mem[0x1E] = mask, mask
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01

    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD837, 0xFD, cpu.UNUSED
    for _ in range(100):
        if cpu.pc == 0x0200:
            return bytes(mem.ram[:2048])
        if cpu.pc < 0x8000:
            raise RuntimeError(f"30:$D837 cancel left PRG at ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError("30:$D837 cancel exceeded instruction bound")


def verify_ordinary_pass_target_open_and_fractions_6502(
    prg: bytes,
    ram11: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int, bytes]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    trace_menu = rom_deps["trace_menu"]
    original_target = rom_deps["original_target"]
    checkpoint = rom_deps["checkpoint"]
    compare_target = rom_deps["compare_target"]

    cases = 0
    sample_target_ram: Optional[bytes] = None
    owner = ram11[0x441]
    rec = 0x300 + 12 * owner

    for x, y in ((48, 80), (64, 96), (108, 108), (207, 175)):
        for xfrac, yfrac in ((0, 255), (1, 127), (127, 1), (255, 0)):
            for player_low in (0, 255):
                seed = bytearray(ram11)
                seed[rec + 5], seed[rec + 6] = player_low, x
                seed[rec + 7], seed[rec + 8] = player_low, y
                seed[0x634], seed[0x636] = xfrac, yfrac

                _, ram19 = trace_menu(prg, bytes(seed), "poll", 2)
                orig_t = original_target(
                    prg,
                    bytes(seed),
                    (x << 8) | player_low,
                    (y << 8) | player_low,
                    include_fractions=True,
                    return_ram=True,
                )

                tag = f"x{x}_y{y}_f{xfrac}_{yfrac}_l{player_low}"
                src = work / f"open_{tag}_in.cmjsession"
                dst = work / f"open_{tag}_out.cmjsession"
                src.write_bytes(checkpoint(ram19, 19))
                run_checked([ps_exe, pack_path, src, "--begin-ordinary-human-pass-target", "--capture", dst], cwd=ROOT)
                act = dst.read_bytes()
                compare_target(act, orig_t)
                if orig_t[0x634] != xfrac or orig_t[0x636] != yfrac:
                    raise RuntimeError(f"Ball fraction changed ({tag})")

                if cases == 0:
                    sample_target_ram = orig_t
                    if subprocess.run(
                        [str(ps_exe), str(pack_path), str(dst), "--begin-ordinary-human-pass-target"],
                        cwd=str(ROOT),
                        capture_output=True,
                        timeout=30,
                    ).returncode == 0:
                        raise RuntimeError("Replayed --begin-ordinary-human-pass-target accepted")
                cases += 1

    assert sample_target_ram is not None
    return f"30:$D7E8->31:$E6EC->$D80A target init & ball-fraction retention ({cases} cases)", cases, sample_target_ram


def verify_ordinary_pass_cursor_confirm_and_cancel_6502(
    prg: bytes,
    ram11: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int, bytes, bytes]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    trace_menu = rom_deps["trace_menu"]
    original_target = rom_deps["original_target"]
    checkpoint = rom_deps["checkpoint"]
    compare_target = rom_deps["compare_target"]
    compare_confirmed_target = rom_deps["compare_confirmed_target"]

    # Build a clean target RAM at (108, 108) with explicit field player placements
    seed11 = bytearray(ram11)
    owner = seed11[0x441]
    seed11[0x300 + 12 * owner + 5 : 0x300 + 12 * owner + 9] = bytes((0, 108, 0, 108))
    _, ram19 = trace_menu(prg, bytes(seed11), "poll", 2)
    base_t = bytearray(original_target(prg, bytes(seed11), 108 << 8, 108 << 8, include_fractions=True, return_ram=True))

    # Clear all other players to (48, 80), then place:
    # - single ally (#3) at cell 99 (x=116, y=108 -> right of 87 (108, 108))
    # - two allies (#4, #6) at cell 75 (x=100, y=108 -> left of 87)
    # - opponent (#15) at cell 88 (x=108, y=116 -> down from 87)
    for pid in range(1, 22):
        if pid in (11, owner):
            continue
        off = 0x300 + 12 * pid
        base_t[off + 5 : off + 11] = bytes((0, 52, 0, 84, 0, 0))
    # Ally 3 at (116, 108) -> cell 99
    base_t[0x300 + 12 * 3 + 6], base_t[0x300 + 12 * 3 + 8] = 116, 108
    # Allies 4 & 6 at (100, 108) -> cell 75
    base_t[0x300 + 12 * 4 + 6], base_t[0x300 + 12 * 4 + 8] = 100, 108
    base_t[0x300 + 12 * 6 + 6], base_t[0x300 + 12 * 6 + 8] = 100, 108
    # Opponent 15 at (108, 116) -> cell 88
    base_t[0x300 + 12 * 15 + 6], base_t[0x300 + 12 * 15 + 8] = 108, 116

    # Sync ram19 positions so --begin-ordinary-human-pass-target starts with identical motion
    r19_sync = bytearray(ram19)
    r19_sync[0x300 : 0x300 + 12 * 22] = base_t[0x300 : 0x300 + 12 * 22]
    src19 = work / "cur_base19.cmjsession"
    src19.write_bytes(checkpoint(r19_sync, 19))
    init_p = work / "cur_init.cmjsession"
    run_checked([ps_exe, pack_path, src19, "--begin-ordinary-human-pass-target", "--capture", init_p], cwd=ROOT)
    compare_target(init_p.read_bytes(), bytes(base_t))

    poll_cases = 0
    confirm_cases = 0
    cancel_cases = 0
    confirmed_empty_bytes = b""
    confirmed_ally_bytes = b""

    # D-pad cursor moves across interior + boundary cells
    cursor_tests = (
        (87, 0),    # idle
        (87, 1),    # right -> cell 99 (single ally #3)
        (87, 2),    # left  -> cell 75 (two allies #4, #6)
        (87, 4),    # down  -> cell 88 (opponent #15, 0 allies)
        (87, 8),    # up    -> cell 86 (empty)
        (87, 5),    # down+right
        (87, 10),   # up+left
        (0, 2),     # top-left edge clamp
        (0, 8),     # top-left up clamp
        (239, 1),   # bottom-right edge clamp
        (239, 4),   # bottom-right down clamp
    )
    for start_cursor, held in cursor_tests:
        cur_ram = bytearray(base_t)
        cur_ram[0x624] = start_cursor
        after_ram = _trace_cursor_and_candidates_6502(prg, bytes(cur_ram), held, rom_deps)

        # Build matching native session at phase 331 with cursor=start_cursor
        adj = bytearray(init_p.read_bytes())
        adj[419] = start_cursor
        in_p = work / f"poll_c{start_cursor}_h{held}_in.cmjsession"
        out_p = work / f"poll_c{start_cursor}_h{held}_out.cmjsession"
        in_p.write_bytes(bytes(adj))
        run_checked([ps_exe, pack_path, in_p, "--poll-ordinary-human-pass-cursor", str(held), "0", "--capture", out_p], cwd=ROOT)
        act = out_p.read_bytes()
        compare_target(act, after_ram)
        poll_cases += 1

        if held == 1 and start_cursor == 87:
            # Confirm single ally (#3 at cell 99)
            orig_conf = _trace_confirm_target_6502(prg, after_ram, rom_deps)
            conf_p = work / "conf_single_ally.cmjsession"
            run_checked([ps_exe, pack_path, out_p, "--confirm-ordinary-human-pass-target", "--capture", conf_p], cwd=ROOT)
            confirmed_ally_bytes = conf_p.read_bytes()
            compare_confirmed_target(confirmed_ally_bytes, orig_conf)
            if confirmed_ally_bytes[-1] != 3:
                raise RuntimeError(f"Expected single-ally recipient 3, got {confirmed_ally_bytes[-1]}")
            confirm_cases += 1

        if held == 4 and start_cursor == 87:
            # Confirm empty/opponent-only cell (0 allies at cell 88 -> recipient 255)
            orig_conf = _trace_confirm_target_6502(prg, after_ram, rom_deps)
            conf_p = work / "conf_empty.cmjsession"
            run_checked([ps_exe, pack_path, out_p, "--confirm-ordinary-human-pass-target", "--capture", conf_p], cwd=ROOT)
            confirmed_empty_bytes = conf_p.read_bytes()
            compare_confirmed_target(confirmed_empty_bytes, orig_conf)
            if confirmed_empty_bytes[-1] != 255:
                raise RuntimeError(f"Expected empty-target recipient 255, got {confirmed_empty_bytes[-1]}")
            confirm_cases += 1

        if held == 2 and start_cursor == 87:
            # Multi-ally cell 75 (#4, #6) must be rejected atomically by --confirm-ordinary-human-pass-target
            bad_conf = work / "conf_multi_rejected.cmjsession"
            if subprocess.run(
                [str(ps_exe), str(pack_path), str(out_p), "--confirm-ordinary-human-pass-target", "--capture", str(bad_conf)],
                cwd=str(ROOT),
                capture_output=True,
                timeout=30,
            ).returncode == 0 or bad_conf.exists():
                raise RuntimeError("Multi-ally target confirmation was not rejected atomically")
            confirm_cases += 1

    # Pressed A/B (192) on --poll-ordinary-human-pass-cursor must reject cleanly
    for bad_pressed in (64, 128, 192):
        if subprocess.run(
            [str(ps_exe), str(pack_path), str(init_p), "--poll-ordinary-human-pass-cursor", "0", str(bad_pressed)],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Poll with pressed={bad_pressed} was accepted")

    # Verify 30:$D83E->$D5E5 B-cancel in py65 returns to action menu with subtype cleared
    for mask in (64, 192):
        canceled = _trace_cancel_target_6502(prg, bytes(base_t), mask, rom_deps)
        if canceled[0x43C] != 0:
            raise RuntimeError(f"B-cancel mask={mask} did not preserve zero attack subtype")
        cancel_cases += 1

    total = poll_cases + confirm_cases + cancel_cases
    return (
        f"30:$D80F..$D832/$D8F7..$D949/$D84B/$D83E cursor, scan, confirm & cancel "
        f"({total} cases: poll={poll_cases}, confirm={confirm_cases}, cancel={cancel_cases})",
        total,
        confirmed_ally_bytes,
        confirmed_empty_bytes,
    )


def verify_pass_math_defense_and_prep_6502(
    prg: bytes,
    ram11: bytes,
    confirmed_ally_bytes: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    trace_menu = rom_deps["trace_menu"]
    original_target = rom_deps["original_target"]
    checkpoint = rom_deps["checkpoint"]
    compare_confirmed_target = rom_deps["compare_confirmed_target"]
    compare_defenses = rom_deps["compare_defenses"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    # 3a) Extract ROM 30:$DFBD..$DFD1 pass distance table & verify 30:$DF8B + 30:$E059 in py65
    ref = ReferenceCartridge(prg)
    dist_table = bytes(ref[0xDFBD:0xDFD1])
    dist_file = work / "pass_distance.cmjpdist"
    dist_file.write_bytes(b"CMJPDST1" + dist_table)

    cpu = MPU(memory=ref)
    math_cases = 0
    for bx, by in ((48, 80), (64, 100), (108, 128), (160, 140), (207, 175)):
        for cell in (0, 11, 87, 99, 120, 228, 239):
            ref[0x635], ref[0x637], ref[0x638], ref[0x62B] = bx, by, cell, 255
            ref[0x1FE], ref[0x1FF] = 0xFF, 0x01
            cpu.pc, cpu.sp, cpu.p = 0xDF8B, 0xFD, cpu.UNUSED
            cpu.a = cpu.x = cpu.y = 0
            for _ in range(300):
                if cpu.pc == 0x0200:
                    break
                cpu.step()
            else:
                raise RuntimeError("30:$DF8B pass distance exceeded bound")
            tx = 52 + 8 * (cell // 12)
            ty = 84 + 8 * (cell % 12)
            band = max(abs(tx - bx), abs(ty - by)) // 8
            if ref[0x62B] != dist_table[band]:
                raise RuntimeError(f"30:$DF8B mismatch ({bx},{by}->{cell}): {ref[0x62B]} != {dist_table[band]}")
            math_cases += 1

    for recipient in (1, 3, 7, 10, 12, 17, 21, 255):
        for px, py in ((48, 80), (108, 108), (160, 140), (207, 175)):
            ref[0x5FC], ref[0x638] = recipient, 42
            if recipient != 255:
                off = 0x300 + 12 * recipient
                ref[off + 5 : off + 9] = bytes((px ^ 255, px, py ^ 255, py))
            ref[0x1FE], ref[0x1FF] = 0xFF, 0x01
            cpu.pc, cpu.sp, cpu.p = 0xE059, 0xFD, cpu.UNUSED
            cpu.a = cpu.x = cpu.y = 0
            for _ in range(500):
                if cpu.pc == 0x0200:
                    break
                cpu.step()
            else:
                raise RuntimeError("30:$E059 target cell exceeded bound")
            want_cell = 42 if recipient == 255 else ((px - 48) // 8) * 12 + (py - 80) // 8
            if ref[0x638] != want_cell:
                raise RuntimeError(f"30:$E059 mismatch (r={recipient}, {px},{py}): {ref[0x638]} != {want_cell}")
            math_cases += 1

    # 3b) Ordinary pass defense selection + attacker preparation (26:$804F)
    seed11 = bytearray(ram11)
    owner = seed11[0x441]
    seed11[0x300 + 12 * owner + 5 : 0x300 + 12 * owner + 9] = bytes((0, 108, 0, 108))
    for pid in range(1, 22):
        if pid in (11, owner):
            continue
        off = 0x300 + 12 * pid
        seed11[off + 5 : off + 9] = bytes((0, 52, 0, 84))
    seed11[0x300 + 12 * 3 + 6], seed11[0x300 + 12 * 3 + 8] = 116, 108

    _, ram19 = trace_menu(prg, bytes(seed11), "poll", 2)
    base_t = bytearray(original_target(prg, bytes(seed11), 108 << 8, 108 << 8, include_fractions=True, return_ram=True))
    base_t[0x300 : 0x300 + 12 * 22] = seed11[0x300 : 0x300 + 12 * 22]

    prep_cases = 0
    for count in (1, 2, 3):
        ids = [12, 14, 17][:count]
        for act_idx, acts in enumerate(((0, 1, 2), (2, 0, 1))):
            for stamina in (0, 20, 400):
                if count == 3 and stamina == 20:
                    continue
                r_in = bytearray(ram19)
                r_in[0x600] = count
                r_in[0x601:0x606] = bytes(ids + [0] * (5 - count))
                r_in[0x300 + 12 * owner + 1 : 0x300 + 12 * owner + 3] = stamina.to_bytes(2, "little")

                tag = f"def_c{count}_a{act_idx}_s{stamina}"
                e19 = work / f"{tag}_in.cmjsession"
                e19.write_bytes(checkpoint(r_in, 19))
                t_p = work / f"{tag}_tgt.cmjsession"
                run_checked([ps_exe, pack_path, e19, "--begin-ordinary-human-pass-target", "--capture", t_p], cwd=ROOT)
                polled_p = work / f"{tag}_polled.cmjsession"
                run_checked([ps_exe, pack_path, t_p, "--poll-ordinary-human-pass-cursor", "1", "0", "--capture", polled_p], cwd=ROOT)
                conf_p = work / f"{tag}_conf.cmjsession"
                run_checked([ps_exe, pack_path, polled_p, "--confirm-ordinary-human-pass-target", "--capture", conf_p], cwd=ROOT)

                sel_p = work / f"{tag}_sel.cmjsession"
                run_checked([ps_exe, pack_path, conf_p, "--begin-ordinary-pass-defenses", "--capture", sel_p], cwd=ROOT)
                cur = sel_p
                for idx in range(count):
                    nxt = work / f"{tag}_rec{idx}.cmjsession"
                    run_checked(
                        [ps_exe, pack_path, cur, "--record-ordinary-pass-defense", str(ids[idx]), str(acts[idx]), "0", "--capture", nxt],
                        cwd=ROOT,
                    )
                    cur = nxt

                prep_p = work / f"{tag}_prep.cmjsession"
                run_checked([ps_exe, pack_path, cur, "--prepare-ordinary-pass", "--capture", prep_p], cwd=ROOT)

                # Execute 26:$804F (Bank 26 $8F72 attacker preparation) in py65 on identical RAM
                orig_ram = bytearray(base_t)
                orig_ram[0x600] = count
                orig_ram[0x601:0x606] = bytes(ids + [0] * (5 - count))
                orig_ram[0x60B:0x60F] = bytes(list(acts[:count]) + [255] * (4 - count))
                orig_ram[0x606:0x60A] = bytes(4)
                orig_ram[0x300 + 12 * owner + 1 : 0x300 + 12 * owner + 3] = stamina.to_bytes(2, "little")
                orig_ram[0x43B], orig_ram[0x43C], orig_ram[0x44E], orig_ram[0x621] = 1, 0, 0, 0
                orig_ram[0x5FC], orig_ram[0x638], orig_ram[0x624], orig_ram[0x62D] = 3, 99, 99, 0
                orig_ram[0x442] = ids[count - 1]
                orig_ram[0x430], orig_ram[0x625], orig_ram[0x431] = 1, 1, 3

                m_p = ObservedCartridge(prg, bytes(orig_ram), None, set())
                m_p.registers[6:8] = [26, 27]
                m_p[0x24], m_p[0x25], m_p[0x23] = 26, 27, 7
                m_p.select = 7
                c_p = MPU(memory=m_p)
                c_p.pc, c_p.sp, c_p.p = 0x804C, 0xFD, c_p.UNUSED
                for _ in range(5000):
                    if m_p.bank_at(c_p.pc) == 26 and c_p.pc == 0x804F + 3:
                        break
                    if m_p.bank_at(c_p.pc) == 26 and c_p.pc == 0x8052:
                        break
                    c_p.step()
                # Trace directly through 26:$8F72 -> $8FF3 -> $8052
                m_p2 = ObservedCartridge(prg, bytes(orig_ram), None, set())
                m_p2.registers[6:8] = [26, 27]
                m_p2[0x24], m_p2[0x25], m_p2[0x23] = 26, 27, 7
                m_p2.select = 7
                c_p2 = MPU(memory=m_p2)
                c_p2.pc, c_p2.sp, c_p2.p = 0x8F72, 0xFD, c_p2.UNUSED
                m_p2[0x1FE], m_p2[0x1FF] = 0xFF, 0x01
                for _ in range(5000):
                    if c_p2.pc == 0x0200:
                        break
                    c_p2.step()
                else:
                    raise RuntimeError("26:$8F72 ordinary pass prep exceeded bound")

                orig_after = bytes(m_p2.ram[:2048])
                compare_defenses(prep_p.read_bytes(), orig_after, orig_ram, 335, count)
                prep_cases += 1

                if prep_cases == 1:
                    # Out-of-order defender must reject
                    if subprocess.run(
                        [str(ps_exe), str(pack_path), str(sel_p), "--record-ordinary-pass-defense", "20", "0", "0"],
                        cwd=str(ROOT),
                        capture_output=True,
                        timeout=30,
                    ).returncode == 0:
                        raise RuntimeError("Out-of-order ordinary pass defender accepted")
                    # Replay of --prepare-ordinary-pass must reject
                    if subprocess.run(
                        [str(ps_exe), str(pack_path), str(prep_p), "--prepare-ordinary-pass"],
                        cwd=str(ROOT),
                        capture_output=True,
                        timeout=30,
                    ).returncode == 0:
                        raise RuntimeError("Replayed --prepare-ordinary-pass accepted")
                    # Invalid defense action (action=4 on field ordinary pass) must reject
                    if subprocess.run(
                        [str(ps_exe), str(pack_path), str(sel_p), "--record-ordinary-pass-defense", str(ids[0]), "4", "0"],
                        cwd=str(ROOT),
                        capture_output=True,
                        timeout=30,
                    ).returncode == 0:
                        raise RuntimeError("Unsupported action=4 ordinary pass defense accepted")

    total = math_cases + prep_cases
    return f"30:$DF8B/$E059 math & 26:$8F72 ordinary pass defense/prep ({total} cases: math={math_cases}, prep={prep_cases})", total


def verify_ordinary_pass_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "classic-home-pass-target-session-tests",
        "classic-field-pass-session-tests",
        "pass-distance-tests",
        "pass-distance-cpu-tests",
        "pass-target-tests",
        "control-travel-tests",
        "general-pass-phase-tests",
        "general-pass-session-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ ordinary-pass target, distance, travel & session regression suites passed", len(binaries)


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_arg: Optional[pathlib.Path] = None,
    pack_arg: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    def skipped_report(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "elapsed_sec": 0.0,
            "checks": [],
            "summary": reason,
        }

    if offline:
        return skipped_report("SKIPPED: --offline requested; ordinary pass cursor, target & handoff parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); ordinary pass parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    required_bins = (
        "captain-phase-session",
        "classic-home-pass-target-session-tests",
        "classic-field-pass-session-tests",
        "pass-distance-tests",
        "pass-distance-cpu-tests",
        "pass-target-tests",
        "control-travel-tests",
        "general-pass-phase-tests",
        "general-pass-session-tests",
    )
    try:
        for stem in required_bins:
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_action_menu import trace_menu
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge
    from verify_captured_pass_defenses import compare_defenses
    from verify_captured_pass_target import compare_confirmed_target, compare_target
    from verify_observed_world_round import checkpoint
    from verify_ordinary_pass_initialization import original_target

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "trace_recovery": trace_recovery,
        "trace_menu": trace_menu,
        "original_target": original_target,
        "checkpoint": checkpoint,
        "compare_target": compare_target,
        "compare_confirmed_target": compare_confirmed_target,
        "compare_defenses": compare_defenses,
    }
    _ram9, ram11, _ram19 = _build_kickoff_menu_seeds(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite58_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1, _ = verify_ordinary_pass_target_open_and_fractions_6502(
            prg, ram11, rom_deps, resolved_build, pack_path, work
        )
        checks.append({"id": "ordinary_pass_target_open_and_fractions", "status": "pass", "summary": s1, "cases": n1})

        s2, n2, conf_ally, _conf_empty = verify_ordinary_pass_cursor_confirm_and_cancel_6502(
            prg, ram11, rom_deps, resolved_build, pack_path, work
        )
        checks.append({"id": "ordinary_pass_cursor_confirm_and_cancel", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_pass_math_defense_and_prep_6502(
            prg, ram11, conf_ally, rom_deps, resolved_build, pack_path, work
        )
        checks.append({"id": "pass_math_defense_and_prep", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_ordinary_pass_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_ordinary_pass_matrix", "status": "pass", "summary": s4, "cases": n4})

    elapsed = round(time.monotonic() - t0, 3)
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "elapsed_sec": elapsed,
        "checks": checks,
        "summary": f"PASS: 6502 ordinary pass cursor, target & defense prep parity verified in {elapsed:.2f}s",
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON report.")
    args = parser.parse_args(argv)

    try:
        report = run_suite(
            build_dir=args.build_dir,
            analysis_dir=args.analysis_dir,
            rom_arg=args.rom,
            pack_arg=args.pack,
            offline=args.offline,
        )
    except Exception as exc:
        if args.json:
            err_report = {
                "schema": "captain.classic.parity_suite.v1",
                "suite": SUITE_NUMBER,
                "name": SUITE_NAME,
                "status": "fail",
                "ok": False,
                "skipped": False,
                "error": str(exc),
                "summary": f"FAIL: {exc}",
            }
            print(json.dumps(err_report, indent=2))
        else:
            print(f"FAIL: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        if report["skipped"]:
            print(report["summary"])
        else:
            labels = (
                "[1/4] Verifying 6502 ordinary human pass target init & ball-fraction retention (30:$D7E8->31:$E6EC->$D80A)...",
                "[2/4] Verifying 6502 ordinary pass cursor navigation, candidate scan, confirm & cancel (30:$D80F/$D8F7/$D84B/$D83E)...",
                "[3/4] Verifying 6502 pass distance/target math & defense selection/prep (30:$DF8B/$E059/26:$8F72)...",
                "[4/4] Verifying 8 C++ ordinary-pass target, distance, travel & session regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
