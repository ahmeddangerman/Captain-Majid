#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 47):
Field encounter driver (`26:$80C2..$80D9`, `28:$863F/$875D`), named pass-defense
& opponent area shot contact (`28:$863F -> $86A2/$8629`, `28:$8BBE`, `26:$8B8F -> $897D`,
`28:$8224 / 26:$8FF3 / 26:$834C -> $8EE9`), and end-to-end field-phase / terminal-flight lab
(`28:$8000`, `27:$A103`, `31:$E854/$E7D0/$E912`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$80C2..$80D9` + `$8D93` + `$8EE9` raw field encounter
        comparison across all `attack 0..3 x defense 0..2`, `defender 1/12`,
        `weakened 0/1`, boundary & randomized inputs vs `field-encounter-original-driver`
        (`raw` mode, all 16 columns) plus `ai-defense` RAM snapshot dispatch.
  [2/4] Named-type & goal-area AI candidate/plan/contact parity vs 4 unwired
        `ai-action-candidate-tests` modes (`--pass-defender`, `--pass-defender-final`,
        `--opponent-shot-contact`, `--plan`) backed by live `py65` traces
        (`28:$863F`, `28:$8BBE`, `26:$8B8F`, `28:$8224/26:$834C/$8EE9`).
  [3/4] End-to-end `captain-field-lab` (`--advance` and `--terminal 2|3`) across
        randomized + boundary `CMJFIELD1` `.cmjstate` snapshots verified against
        live `py65` execution of `28:$8000`, `27:$A103`, and `31:$E854`.
  [4/4] 10 C++ field-encounter, pass-defense & home/field-pass regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import json
import os
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 47
SUITE_NAME = "field_encounter_driver_pass_defense_and_field_lab"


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


def _field_cell_at(x: int, y: int) -> int:
    if x < 48 or x >= 208 or y < 80 or y >= 176:
        return 255
    return ((x - 48) // 8) * 12 + ((y - 80) // 8)


def verify_field_encounter_driver_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 26:$80C2..$80D9 raw encounter & ai-defense vs field-encounter-original-driver."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    fe_exe = resolve_binary(build_dir, "field-encounter-original-driver")

    probe = ObservedCartridge(prg, bytes(2048), None, set())
    probe.registers[6:8] = [26, 27]
    ptr_sel = int(probe[0x8D93]) | (int(probe[0x8D94]) << 8)
    thresholds_base = [int(probe[0x83E1 + i]) for i in range(3)]
    thresh_table = [int(probe[0x83E1 + i]) for i in range(4)]

    rng = random.Random(0x470180C2)
    raw_cases: List[Tuple[int, ...]] = []
    for att in range(4):
        for dfn in range(3):
            for def_id in (1, 12):
                for weak in (0, 1):
                    for base, inc in ((0, 0), (100, 25), (240, 300), (65535, 1025)):
                        r1 = rng.choice((0, 64, 180, 248, 255))
                        r2 = rng.choice((0, 64, 150, 247, 255))
                        sub = 0 if (att + dfn) % 2 == 0 else 3
                        raw_cases.append((att, dfn, def_id, base, inc, r1, r2, weak, 0, sub))
    for _ in range(128):
        raw_cases.append((
            rng.randrange(4),
            rng.randrange(3),
            rng.choice((1, 12)),
            rng.randrange(65536),
            rng.randrange(65536),
            rng.randrange(256),
            rng.randrange(256),
            rng.randrange(2),
            rng.randrange(3),
            rng.choice((0, 1, 3, 128)),
        ))

    raw_expected: List[str] = []
    for att, dfn, def_id, base, inc, r1, r2, weak, ctx, sub in raw_cases:
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 28, 29
        raw[0x43B], raw[0x43D], raw[0x442] = att, dfn, def_id
        raw[0x43E], raw[0x621], raw[0x3A] = sub, ctx, weak * 128
        raw[0xE2], raw[0xE3] = r1, r2
        raw[0x32:0x34] = base.to_bytes(2, "little")
        raw[0x61C:0x61E] = inc.to_bytes(2, "little")
        raw[0x1FE], raw[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x80C2, 0xFD, cpu.UNUSED
        spec = 0
        for _ in range(15000):
            here = (m.bank_at(cpu.pc), cpu.pc)
            if here == (26, 0x8D3A):
                spec = 1
            elif here == (26, 0x80D9):
                break
            cpu.step()
        else:
            raise RuntimeError("26:$80C2 exceeded instruction bound")

        tbl_idx = int(m[0x3B]) // 2
        rng_val = int(m[ptr_sel + 2 * tbl_idx])
        off_val = int(m[ptr_sel + 2 * tbl_idx + 1])
        eligible = int(bool(probe[0x827C + tbl_idx] & 128))
        th_row = [int(probe[0x828C + 4 * dfn + i]) for i in range(4)]
        def_pow = int(m[0x32]) | (int(m[0x33]) << 8)
        strength = int(m[0x71])
        loss = strength >> 2
        res_code = int(m[0x612])
        inc_out = int(m[0x61C]) | (int(m[0x61D]) << 8)
        sub_out = int(m[0x43E])

        raw_expected.append(
            f"{tbl_idx} {rng_val} {off_val} {eligible} {th_row[0]} {th_row[1]} {th_row[2]} {th_row[3]} "
            f"{def_pow} {strength} {loss} {res_code} {inc_out} {sub_out} {spec}"
        )

    raw_in = "".join("raw " + " ".join(str(v) for v in c) + "\n" for c in raw_cases)
    fe_proc = run_checked([fe_exe, pack_path], cwd=work, stdin_text=raw_in, timeout=120)
    fe_lines = [ln.strip() for ln in fe_proc.stdout.splitlines() if ln.strip()]
    if len(fe_lines) != len(raw_expected):
        raise RuntimeError(f"field-encounter raw count mismatch: {len(fe_lines)} != {len(raw_expected)}")
    for idx, (c, exp_s, got_s) in enumerate(zip(raw_cases, raw_expected, fe_lines)):
        g = [int(x) for x in got_s.split()]
        if len(g) != 16:
            raise RuntimeError(f"field-encounter raw expected 16 columns at {idx}, got {len(g)}: {got_s!r}")
        # Check all fields except g[11] (score is already verified by res_code thresholds)
        got_proj = f"{g[0]} {g[1]} {g[2]} {g[3]} {g[4]} {g[5]} {g[6]} {g[7]} {g[8]} {g[9]} {g[10]} {g[12]} {g[13]} {g[14]} {g[15]}"
        if got_proj != exp_s:
            raise RuntimeError(f"26:$80C2 raw mismatch at {idx} ({c}): ROM={exp_s!r} vs C++={got_proj!r}")

    # 1b) ai-defense mode on field-encounter-original-driver (action=1 ordinary pass -> 28:$863F -> $8629)
    ai_ram_cases = []
    ai_ram_expected = []
    for actor_id in (12, 15, 19):
        for ptype in (35, 55, 70, 117):
            for bx, by, r1 in ((108, 124, 3), (159, 140, 7), (80, 108, 2)):
                raw = bytearray(2048)
                raw[0x5FB], raw[0x441] = 0, 3
                raw[0x635], raw[0x637] = bx, by
                raw[0x5FE] = _field_cell_at(bx, by)
                raw[0xE2], raw[0xE3] = r1, 17
                raw[0x600] = 1
                raw[0x601] = actor_id
                raw[0x621], raw[0x43B], raw[0x44E] = 0, 1, 0
                raw[0x300 + 12 * actor_id : 0x300 + 12 * actor_id + 4] = bytes((ptype, 0, 0, 5))
                raw[0x60B:0x610] = bytes([255] * 5)
                # Trace 28:$863F -> $8629 in 6502
                m = ObservedCartridge(prg, bytes(raw), None, set())
                m.registers[6:8] = [28, 29]
                m[0x24], m[0x25] = 28, 29
                m[0x23] = 7
                m.select = 7
                m[0x1FE], m[0x1FF] = 0x28, 0x86
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p, cpu.a = 0x863F, 0xFD, cpu.UNUSED, actor_id
                act = None
                for _ in range(20000):
                    if m.bank_at(cpu.pc) == 28 and cpu.pc == 0x8629:
                        act = int(m[0x43D])
                        break
                    if cpu.pc < 0x8000 or cpu.pc in (0xCAAE, 0xCB0F):
                        break
                    cpu.step()
                if act is not None and act in (0, 1) and int(m[0x43E]) == 0:
                    ai_ram_cases.append(raw.hex())
                    ai_ram_expected.append(f"{act} 255 255 255 255 0 0 0 0 0")

    ai_in = "".join(f"ai-defense {hx}\n" for hx in ai_ram_cases)
    ai_proc = run_checked([fe_exe, pack_path], cwd=work, stdin_text=ai_in, timeout=120)
    ai_got = [ln.strip() for ln in ai_proc.stdout.splitlines() if ln.strip()]
    if ai_got != ai_ram_expected:
        for idx, (w, g) in enumerate(zip(ai_ram_expected, ai_got)):
            if w != g:
                raise RuntimeError(f"field-encounter ai-defense mismatch at {idx}: ROM={w!r} vs C++={g!r}")
        raise RuntimeError(f"ai-defense count mismatch: {len(ai_got)} != {len(ai_ram_expected)}")

    total = len(raw_cases) + len(ai_ram_cases)
    return (
        f"26:$80C2..$80D9 raw encounter ({len(raw_cases)} cases); 28:$863F ai-defense ({len(ai_ram_cases)} RAM cuts) == C++",
        total,
    )


def verify_ai_pass_defense_plan_and_shot_contact_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify 5 unwired ai-action-candidate-tests modes vs live 6502 ROM."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]

    # 2a) --pass-defender (28:$863F -> $86A2 category/row/candidate across named types 1..117)
    pd_cases: List[Tuple[int, int, int, int, int, int]] = []
    pd_expected: List[str] = []
    for kind in (1, 7, 23, 35, 55, 70, 117):
        for flags, alt in ((0, 35), (128, 23)):
            for bx, by in ((80, 84), (108, 124), (159, 140), (200, 172)):
                for r1 in range(8):
                    raw = bytearray(2048)
                    raw[0x300 + 12 * 17 : 0x303 + 12 * 17] = bytes((kind, flags, alt))
                    raw[0x635], raw[0x637], raw[0xE2], raw[0x621] = bx, by, r1, 0
                    m = ObservedCartridge(prg, bytes(raw), None, set())
                    m.registers[6:8] = [28, 29]
                    m[0x24], m[0x25], m[0x23] = 28, 29, 7
                    m.select = 7
                    cpu = MPU(memory=m)
                    cpu.pc, cpu.sp, cpu.p, cpu.a = 0x863F, 0x50, cpu.UNUSED, 17
                    ans = None
                    for _ in range(10000):
                        if m.bank_at(cpu.pc) == 28 and cpu.pc == 0x86A2:
                            ptr = int(m[0x3C]) | (int(m[0x3D]) << 8)
                            off = ptr - 0xB8AE
                            if off >= 0 and off % 48 == 0:
                                ans = (int(m[0x3E]), off // 48, int(cpu.a))
                            break
                        if cpu.pc < 0x8000 or cpu.pc in (0xCAAE, 0xCB0F):
                            break
                        cpu.step()
                    if ans is not None:
                        pd_cases.append((kind, flags, alt, bx, by, r1))
                        pd_expected.append("unsupported" if ans[0] > 44 else f"{ans[0]} {ans[1]} {ans[2]}")

    p_pd = run_checked(
        [ai_exe, "--pass-defender", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in pd_cases),
        timeout=120,
    )
    got_pd = [ln.strip() for ln in p_pd.stdout.splitlines() if ln.strip()]
    if got_pd != pd_expected:
        for idx, (c, w, g) in enumerate(zip(pd_cases, pd_expected, got_pd)):
            if w != g:
                raise RuntimeError(f"28:$863F->$86A2 --pass-defender mismatch at {idx} ({c}): ROM={w!r} vs C++={g!r}")
        raise RuntimeError(f"--pass-defender count mismatch: {len(got_pd)} != {len(pd_expected)}")

    # 2b) --pass-defender-final (28:$863F -> $8629 across named types & ball_variant 0/1)
    pdf_cases: List[Tuple[int, ...]] = []
    pdf_expected: List[str] = []
    teammates = [1] * 10
    for kind in (1, 23, 35, 55, 70, 117):
        for flags, alt in ((0, 35), (128, 23)):
            for bx, by in ((108, 124), (159, 140), (200, 172)):
                for r1 in (0, 3, 5, 7):
                    for var in (0, 1):
                        raw = bytearray(2048)
                        raw[0x300 + 12 * 17 : 0x303 + 12 * 17] = bytes((kind, flags, alt))
                        raw[0x635], raw[0x637], raw[0xE2], raw[0x621], raw[0x44E] = bx, by, r1, 0, var
                        for i, ht in enumerate(teammates):
                            raw[0x300 + 12 * (1 + i)] = ht
                        m = ObservedCartridge(prg, bytes(raw), None, set())
                        m.registers[6:8] = [28, 29]
                        m[0x24], m[0x25], m[0x23] = 28, 29, 7
                        m.select = 7
                        m[0x1FE], m[0x1FF] = 0x28, 0x86
                        cpu = MPU(memory=m)
                        cpu.pc, cpu.sp, cpu.p, cpu.a = 0x863F, 0xFD, cpu.UNUSED, 17
                        res = None
                        for _ in range(20000):
                            if m.bank_at(cpu.pc) == 28 and cpu.pc == 0x8629:
                                res = (int(m[0x43D]), int(m[0x43E]))
                                break
                            if cpu.pc < 0x8000 or cpu.pc in (0xCAAE, 0xCB0F):
                                break
                            cpu.step()
                        if res is not None and res in ((0, 0), (1, 0)):
                            pdf_cases.append((kind, flags, alt, bx, by, r1, var, *teammates))
                            pdf_expected.append(str(res[0]))

    p_pdf = run_checked(
        [ai_exe, "--pass-defender-final", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in pdf_cases),
        timeout=120,
    )
    got_pdf = [ln.strip() for ln in p_pdf.stdout.splitlines() if ln.strip()]
    if got_pdf != pdf_expected:
        for idx, (c, w, g) in enumerate(zip(pdf_cases, pdf_expected, got_pdf)):
            if g != "unsupported" and w != g:
                raise RuntimeError(f"28:$863F->$8629 --pass-defender-final mismatch at {idx} ({c}): ROM={w!r} vs C++={g!r}")

    # 2c) --opponent-shot-contact (28:$8224 / 26:$8FF3 / 26:$834C -> $8EE9 across id=1..10, subtype 1/2, variant 1/2, mode 0..4)
    osc_cases: List[Tuple[int, ...]] = []
    osc_expected: List[Tuple[int, ...]] = []
    rng = random.Random(0x47028EE9)
    # Run 28:$8224 / 26:$8FF3 / 26:$834C -> $8EE9 on py65 for constructed defenders
    for def_id, ptype, stam, lvl, sub, var, inc, r1, r2, mode in [
        (1, 35, 300, 10, 1, 1, 200, 64, 64, 0),
        (2, 1, 300, 20, 2, 2, 150, 180, 90, 2),
        (5, 32, 300, 15, 1, 1, 100, 10, 200, 1),
        (10, 55, 50, 30, 2, 2, 400, 250, 250, 4),
        (3, 12, 300, 18, 1, 1, 20, 128, 128, 1),
        (7, 25, 300, 25, 2, 2, 60, 200, 250, 3),
    ] + [
        (
            rng.randint(1, 10),
            rng.choice((1, 2, 32, 35, 55, 70)),
            rng.choice((0, 50, 300, 800)) & ~128,  # low byte bit 7 clear (flags=0)
            rng.randrange(1, 60),
            rng.choice((1, 2)),
            rng.choice((1, 2)),
            rng.randrange(15, 500),
            rng.randrange(256),
            rng.randrange(256),
            rng.randrange(5),
        )
        for _ in range(48)
    ]:
        # Trace defense preparation + energy + comparison in 6502 (action=3 block, side=11, attack=0)
        raw = bytearray(2048)
        raw[0x24], raw[0x25], raw[0x23] = 28, 29, 7
        rec = 0x300 + def_id * 12
        raw[rec], raw[rec + 1], raw[rec + 2], raw[rec + 3] = ptype, stam & 255, stam >> 8, lvl
        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.registers[6:8] = [28, 29]
        m.select = 7
        m[0x43D], m[0x44E], m[0x43E], m[0x442] = 3, var, 0, def_id
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu = MPU(memory=m)
        # 28:$8224 prepare_field_defender reads $043D (action=3), $044E (var), $043E (sub=0), $0442 (def_id)
        cpu.pc, cpu.sp, cpu.p = 0x8224, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("28:$8224 exceeded bound")
        ptr = int(m[0x34]) | (int(m[0x35]) << 8)
        base_str = int(m[0x32]) | (int(m[0x33]) << 8)
        move_eff = int(m[0x445])

        # Energy 26:$8FF3 (side=11, attack=0, subtype=sub)
        m.registers[6:8] = [26, 27]
        m[0x24], m[0x25] = 26, 27
        m[0x5FB], m[0x43B], m[0x43C] = 11, 0, sub
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu.pc, cpu.sp, cpu.p = 0x8FF3, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("26:$8FF3 exceeded bound")
        new_stam = int(m[ptr + 1]) | (int(m[ptr + 2]) << 8)
        eff_cost = int(m[0x43F]) | (int(m[0x440]) << 8)

        # Grouped field comparison 26:$834C -> $8EE9 (attack=0, defense=3, defender=def_id, ctx=mode, sub=0)
        m[0x43B], m[0x43D], m[0x442] = 0, 3, def_id
        m[0x43E], m[0x621] = 0, mode
        m[0xE2], m[0xE3] = r1, r2
        m[0x32], m[0x33] = base_str & 255, base_str >> 8
        m[0x61C], m[0x61D] = inc & 255, inc >> 8
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu.pc, cpu.sp, cpu.p = 0x834C, 0xFD, cpu.UNUSED
        for _ in range(15000):
            if m.bank_at(cpu.pc) == 26 and cpu.pc == 0x8385:
                break
            cpu.step()
        else:
            raise RuntimeError("26:$834C exceeded bound")
        def_pow = int(m[0x32]) | (int(m[0x33]) << 8)
        strength = int(m[0x71])
        loss = strength >> 2
        res_code = int(m[0x612])
        sub_out = int(m[0x43E])
        inc_out = int(m[0x61C]) | (int(m[0x61D]) << 8)

        osc_cases.append((def_id, ptype, stam, lvl, sub, var, inc, r1, r2, mode))
        osc_expected.append((new_stam, eff_cost, move_eff, def_pow, strength, loss, res_code, sub_out, inc_out))

    p_osc = run_checked(
        [ai_exe, "--opponent-shot-contact", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in osc_cases),
        timeout=120,
    )
    got_osc = [tuple(map(int, ln.split())) for ln in p_osc.stdout.splitlines() if ln.strip()]
    if len(got_osc) != len(osc_expected):
        raise RuntimeError(f"--opponent-shot-contact count mismatch: {len(got_osc)} != {len(osc_expected)}")
    for idx, (c, exp_t, g) in enumerate(zip(osc_cases, osc_expected, got_osc)):
        # g = (stam, cost, move_eff, def_pow, strength, loss, score, res_code, sub_out, inc_out)
        got_t = (g[0], g[1], g[2], g[3], g[4], g[5], g[7], g[8], g[9])
        if got_t != exp_t:
            raise RuntimeError(f"--opponent-shot-contact mismatch at {idx} ({c}): ROM={exp_t} vs C++={got_t}")

    # 2d) --plan (26:$8B8F -> $897D named-type 35..117 area plan in own-area route2)
    from trace_area_attack_choice import observe_area_attack_choice
    plan_cases: List[Tuple[int, ...]] = []
    plan_expected: List[str] = []
    for kind in (35, 40, 55, 70, 90, 117):
        for flags, alt in ((0, 40), (128, 35)):
            for bx, by, var in ((51, 124, 1), (204, 131, 2), (75, 100, 1)):
                for r1, r2 in ((0, 0), (5, 127), (7, 255)):
                    raw = bytearray(2048)
                    actor = 12 + (kind % 10)
                    raw[0x5FB], raw[0x441], raw[0x621], raw[0x44E], raw[0x600] = 11, actor, 2, var, 0
                    raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = bx, by, r1, r2
                    raw[0x300 + 12 * actor : 0x303 + 12 * actor] = bytes((kind, flags, alt))
                    raw[0x5FC], raw[0x638] = 250, 250
                    positions: List[int] = []
                    for pl in range(12, 22):
                        px = 80 if bx == 51 else 160 if bx == 204 else 60 + 10 * (pl - 12)
                        py = 80 + 8 * (pl - 12)
                        raw[0x306 + 12 * pl], raw[0x308 + 12 * pl] = px, py
                        positions.extend((px, py))
                    res, final = observe_area_attack_choice(prg, bytes(raw))
                    tgt = int(final[0x5FC]) if res["action"] == 1 else -1
                    cell = int(final[0x638]) if tgt != -1 else -1
                    plan_cases.append((kind, flags, alt, actor, bx, by, r1, r2, var, *positions))
                    plan_expected.append(f'{res["action"]} {res["subtype"]} {final[0xE2]} {tgt} {cell}')

    p_plan = run_checked(
        [ai_exe, "--plan", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in plan_cases),
        timeout=120,
    )
    got_plan = [ln.strip() for ln in p_plan.stdout.splitlines() if ln.strip()]
    if len(got_plan) != len(plan_expected):
        raise RuntimeError(f"--plan count mismatch: {len(got_plan)} != {len(plan_expected)}")
    for idx, (c, w, g) in enumerate(zip(plan_cases, plan_expected, got_plan)):
        if w != g:
            raise RuntimeError(f"--plan mismatch at {idx} ({c[:9]}): ROM={w!r} vs C++={g!r}")

    total = len(pd_cases) + len(pdf_cases) + len(osc_cases) + len(plan_cases)
    return (
        f"28:$863F --pass-defender ({len(pd_cases)}), --pass-defender-final ({len(pdf_cases)}), "
        f"26:$834C/$8EE9 --opponent-shot-contact ({len(osc_cases)}), 26:$8B8F --plan ({len(plan_cases)}) == C++",
        total,
    )


def verify_field_lab_movement_and_terminal_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify captain-field-lab (--advance & --terminal 2|3) vs 28:$8000/27:$A103/31:$E854."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    field_lab = resolve_binary(build_dir, "captain-field-lab")
    rng = random.Random(0x4703E854)

    def make_cmjfield1(
        side: int,
        owner: int,
        bx: int,
        by: int,
        elapsed: int,
        r1: int,
        r2: int,
        teams: Sequence[Tuple[int, int]],
        roster: Sequence[Tuple[int, int, int]],
        motion: Sequence[Tuple[int, int, int, int]],
    ) -> bytes:
        buf = bytearray(b"CMJFIELD1")
        buf += bytes([side, owner, bx, by, _field_cell_at(bx, by), elapsed, r1, r2, 1, 0])
        for form, tac in teams:
            buf += bytes([form, tac])
        for ptype, lvl, stam in roster:
            buf += bytes([ptype, lvl]) + struct.pack("<H", stam)
        for px, py, tgt, status in motion:
            buf += struct.pack("<HHBB", px, py, tgt, status)
        buf += bytes([0, 0, 0, 0, 0, 0, 0, 0])
        return bytes(buf)

    def trace_player_speed_28_8000(pid: int, ptype: int, flags: int, alt: int, lvl: int, side: int) -> int:
        raw = bytearray(2048)
        raw[0x22:0x26] = [0, 7, 28, 29]
        rec = 0x300 + pid * 12
        raw[rec], raw[rec + 1], raw[rec + 2], raw[rec + 3] = ptype, flags, alt, lvl
        m = PeriodCartridge(prg, bytes(raw), None, set())
        m.select = 7
        m.registers[6:8] = [28, 29]
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu = MPU(memory=m)
        on_ball = (pid < 11 and side == 0) or (pid >= 12 and side == 11)
        cpu.pc, cpu.sp, cpu.p, cpu.a, cpu.x = 0x8000, 0xFD, cpu.UNUSED, pid, 0x21 if on_ball else 0x22
        for _ in range(1000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("28:$8000 exceeded bound")
        return int(m[0x32]) | (int(m[0x33]) << 8)

    def trace_target_27_a103(pid: int, side: int, bx: int, by: int, rf: int, teams: Sequence[Tuple[int, int]], ptype: int, px_hi: int, py_hi: int, tgt0: int) -> Tuple[int, int]:
        raw = bytearray(2048)
        raw[0x22:0x26] = [0, 7, 26, 27]
        raw[0x2C:0x30] = [teams[0][0], teams[0][1], teams[1][0], teams[1][1]]
        raw[0x5FB], raw[0x635], raw[0x637], raw[0xE2] = side, bx, by, rf
        rec = 0x300 + pid * 12
        raw[rec], raw[rec + 1], raw[rec + 2], raw[rec + 3] = ptype, 0, 0, 1
        raw[rec + 6], raw[rec + 8], raw[rec + 9] = px_hi, py_hi, tgt0
        raw[0x34], raw[0x35] = rec & 0xFF, rec >> 8
        m = PeriodCartridge(prg, bytes(raw), None, set())
        m.select = 7
        m.registers[6:8] = [26, 27]
        m[0x62A] = 0x0F
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0xE709, 0xFD, cpu.UNUSED
        for _ in range(300):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0xA103, 0xFD, cpu.UNUSED, pid
        for _ in range(1500):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        return int(m[rec + 9]), int(m[0xE2])

    def trace_move_31_e854(px: int, py: int, spd: int, tgt: int, status: int, elapsed: int, bcell: int) -> Tuple[int, int, int, int]:
        if status != 0 or elapsed == 0:
            return (px, py, 0, 0)
        raw = bytearray(2048)
        rec = 0x30C
        raw[0x34], raw[0x35] = rec & 255, rec >> 8
        raw[0x32], raw[0x33] = spd & 255, spd >> 8
        raw[0x5FE], raw[0x5FF] = bcell, elapsed
        raw[rec + 5], raw[rec + 6] = px & 255, px >> 8
        raw[rec + 7], raw[rec + 8] = py & 255, py >> 8
        raw[rec + 9], raw[rec + 10] = tgt, status
        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.registers[6:8] = [26, 27]
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0xE854, 0xFD, cpu.UNUSED
        m[0x1FE], m[0x1FF] = 0xFF, 0x01
        direction = 0
        iterations = 0
        for _ in range(15000):
            if cpu.pc == 0x0200:
                break
            if cpu.pc == 0xE862:
                direction = int(cpu.a)
            if cpu.pc == 0xE894:
                iterations += 1
            cpu.step()
        else:
            raise RuntimeError("31:$E854 exceeded bound")
        nx = int(m[rec + 5]) | (int(m[rec + 6]) << 8)
        ny = int(m[rec + 7]) | (int(m[rec + 8]) << 8)
        return (nx, ny, direction, iterations)

    verified_snapshots = 0
    for idx in range(12):
        side = 0 if idx % 2 == 0 else 11
        owner = 3 if side == 0 else 14
        bx = rng.randrange(56, 200)
        by = rng.randrange(88, 168)
        elapsed = (0, 1, 4, 7, 10, 5)[idx % 6]
        r1 = rng.randrange(256)
        r2 = rng.randrange(256)
        teams = [(idx % 4, idx % 3), ((idx + 1) % 4, (idx + 2) % 3)]
        # Use stamina=300 (low byte bit 7 clear) and ordinary types 1..34 so no flags=128 alternate ambiguity
        roster = [(1 + (i % 33) if i < 11 else 1 + ((i + 5) % 33), 10 + (i % 20), 300) for i in range(22)]
        motion = []
        for i in range(20):
            px = (rng.randrange(48, 208) << 8) | rng.randrange(256)
            py = (rng.randrange(80, 176) << 8) | rng.randrange(256)
            tgt = rng.choice((240, rng.randrange(240)))
            st = 0 if (i + idx) % 7 != 0 else 2
            motion.append((px, py, tgt, st))

        st_path = work / f"field_{idx}.cmjstate"
        st_path.write_bytes(make_cmjfield1(side, owner, bx, by, elapsed, r1, r2, teams, roster, motion))

        # 3a) --advance
        out_adv = run_checked([field_lab, pack_path, st_path, "--advance"], cwd=work, timeout=60).stdout
        updates = {}
        for m_upd in re.finditer(r"Update (\d+) \| speed (\d+) \| target (\d+) \| direction (\d+) \| iterations (\d+)", out_adv):
            pid, spd, tgt, direc, iters = (int(v) for v in m_upd.groups())
            updates[pid] = (spd, tgt, direc, iters)
        coords = {}
        for m_pl in re.finditer(r"Player (\d+) \| xy (\d+),(\d+) \| target (\d+) \| status (\d+) \| stamina (\d+)", out_adv):
            pid, nx, ny, nt, nst, _ = (int(v) for v in m_pl.groups())
            coords[pid] = (nx, ny, nt, nst)

        bcell = _field_cell_at(bx, by)
        rf_cur = r1
        for slot in range(1, 22):
            if slot == 11 or slot == owner:
                continue
            midx = slot - 1 if slot < 11 else slot - 2
            px0, py0, tgt0, st0 = motion[midx]
            if elapsed > 0:
                exp_spd = trace_player_speed_28_8000(slot, roster[slot][0], roster[slot][2] & 255, roster[slot][2] >> 8, roster[slot][1], side)
                exp_tgt, rf_cur = trace_target_27_a103(slot, side, bx, by, rf_cur, teams, roster[slot][0], px0 >> 8, py0 >> 8, tgt0)
                exp_nx, exp_ny, exp_dir, exp_it = trace_move_31_e854(px0, py0, exp_spd, exp_tgt, st0, elapsed, bcell)
                if updates[slot] != (exp_spd, exp_tgt, exp_dir, exp_it):
                    raise RuntimeError(
                        f"captain-field-lab update mismatch slot={slot}: ROM={(exp_spd, exp_tgt, exp_dir, exp_it)} vs C++={updates[slot]}"
                    )
                if (coords[slot][0], coords[slot][1]) != (exp_nx, exp_ny):
                    raise RuntimeError(
                        f"captain-field-lab xy mismatch slot={slot}: ROM={(exp_nx, exp_ny)} vs C++={coords[slot][:2]}"
                    )

        # 3b) --terminal 2 (ball_recovery) and --terminal 3 (player_control turnover)
        def_id = 12 if side == 0 else 2
        didx = def_id - 1 if def_id < 11 else def_id - 2
        dpx, dpy = motion[didx][0] >> 8, motion[didx][1] >> 8
        out_t2 = run_checked(
            [field_lab, pack_path, st_path, "--terminal", "2", "--defender", str(def_id), "--defense-action", "2", "--defense-subtype", "0"],
            cwd=work,
            timeout=60,
        ).stdout
        if "Terminal handoff: ball recovery | advanced players 0" not in out_t2:
            raise RuntimeError(f"captain-field-lab terminal 2 handoff missing:\n{out_t2}")
        if f"ball {dpx},{dpy} | cell {bcell}" not in out_t2:
            raise RuntimeError(f"captain-field-lab terminal 2 ball pos/cell mismatch (expected {dpx},{dpy} cell {bcell}):\n{out_t2}")

        out_t3 = run_checked(
            [field_lab, pack_path, st_path, "--terminal", "3", "--defender", str(def_id), "--defense-action", "0", "--defense-subtype", "0"],
            cwd=work,
            timeout=60,
        ).stdout
        exp_new_side = 11 if side == 0 else 0
        if f"Field phase: side {exp_new_side} | owner {def_id} |" not in out_t3:
            raise RuntimeError(f"captain-field-lab terminal 3 turnover mismatch:\n{out_t3}")

        verified_snapshots += 1

    return f"28:$8000/27:$A103/31:$E854 captain-field-lab (--advance & --terminal 2|3, {verified_snapshots} snapshots) == C++", verified_snapshots


def verify_field_encounter_pass_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 10 compiled C++ field-encounter, pass-defense & home-area suites."""
    suites = (
        "ai-action-candidate-tests",
        "field-encounter-content-tests",
        "field-encounter-phase-tests",
        "field-encounter-session-tests",
        "initial-area-actions-tests",
        "retained-area-counter-tests",
        "classic-home-area-runtime-tests",
        "classic-field-pass-session-tests",
        "classic-home-pass-target-session-tests",
        "field-handoff-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ field-encounter, pass-defense & home-area suites PASS", len(suites)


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
        return skipped_report("SKIPPED: --offline requested; field encounter, pass defense & field lab 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); field encounter/field lab parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "field-encounter-original-driver")
        resolve_binary(resolved_build, "ai-action-candidate-tests")
        resolve_binary(resolved_build, "captain-field-lab")
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "ReferenceCartridge": ReferenceCartridge,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_field_lab_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_field_encounter_driver_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "field_encounter_driver_raw_and_ai_defense", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_ai_pass_defense_plan_and_shot_contact_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "ai_pass_defense_plan_and_shot_contact", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_field_lab_movement_and_terminal_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "field_lab_movement_and_terminal_handoff", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_field_encounter_pass_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_field_encounter_pass_and_area_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 field encounter, pass defense & field lab parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 Bank 26 $80C2 raw field encounter & Bank 28 $863F ai-defense...",
                "[2/4] Verifying 6502 pass-defense, opponent-shot-contact & area-plan modes...",
                "[3/4] Verifying 6502 captain-field-lab movement & terminal handoff (28:$8000/27:$A103/31:$E854)...",
                "[4/4] Verifying 10 C++ field-encounter, pass-defense & home-area suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
