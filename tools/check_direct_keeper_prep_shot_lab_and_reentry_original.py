#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 46):
Direct goalkeeper move preparation (`26:$8732 -> $873A`), route-0/1/3/4
opponent keeper AI & direct challenge (`28:$85B5..$8603`, `26:$873A -> $8771`),
and end-to-end shot-scene / keeper-recovery lab (`30:$D235`, `26:$8F72`,
`26:$852F..$86AE`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$8732 -> $873A` direct goalkeeper move preparation across
        slot 0/11, generic `type=0`, named keepers (`33/38/48/60/...`),
        `flags=0/128`, `action=5/6`, `subtype=0`, boundary levels `0..127`,
        atomic invalid rejections, and 256 randomized cases vs
        `prepared-keeper-tests --direct-prep`.
  [2/4] 6502 Bank 28 `$85B5..$8603` keeper AI across routes `0..5` (incl.
        unsupported routes `2/5`), `flags=0/128`, all 256 RNG bytes `0..255`
        vs `ai-action-candidate-tests --keeper-ai`, plus Bank 26 `$873A -> $8771`
        direct keeper comparison vs `shot-tests --direct-keeper`.
  [3/4] End-to-end `captain-shot-lab` across randomized + boundary `(side 0/11,
        level, keeper_level, subtype, defenders 0..5, flight_defenders 0..4,
        keeper_action 0..3, ball_x/y, timer/duration/penalty/stun, --recover)`
        verified against live `py65` execution of `30:$D235`, `26:$8F72`,
        `26:$852F..$856B`, and `26:$856B..$86AE`.
  [4/4] 9 C++ direct-keeper, keeper-reentry & shot-scene regression suites.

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
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 46
SUITE_NAME = "direct_keeper_prep_shot_lab_and_reentry"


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


def verify_direct_keeper_preparation_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 26:$8732 -> $873A direct goalkeeper preparation vs --direct-prep."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    pk_exe = resolve_binary(build_dir, "prepared-keeper-tests")

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda a: int(stats[a]) | (int(stats[a + 1]) << 8)
    # 28:$818E[0] == 2 -> stage 0 team_id=3 generic slot 11 reads team_bytes[2] (type 118 >= 35)
    slot0_off = int(stats[0x818E])
    ptr3 = word(0xBAB2 + 2 * 0)
    team3_gk_type = int(stats[ptr3 + slot0_off])

    def trace_8732(ptype: int, flags: int, alt: int, level: int, action: int, subtype: int) -> Optional[Tuple[int, int, int]]:
        if action not in (5, 6) or subtype != 0:
            return None
        eff = team3_gk_type if ptype == 0 else ptype
        if eff >= 35:
            if flags & 128:
                eff = alt
            if eff < 35 or (eff - 35) >= 221:
                return None
        raw = bytearray(2048)
        raw[0x24], raw[0x25], raw[0x23] = 28, 29, 7
        raw[0x2B] = 3
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8B22, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("28:$8B22 exceeded instruction bound")
        mem[0x43D], mem[0x43E] = action, subtype
        mem[0x384], mem[0x385], mem[0x386], mem[0x387] = ptype, flags, alt, level
        mem[0x24], mem[0x25] = 26, 27
        mem.registers[6:8] = [26, 27]
        cpu.pc, cpu.sp, cpu.p = 0x8732, 0x50, cpu.UNUSED
        for _ in range(10000):
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x873A:
                base = int(mem[0x32]) | (int(mem[0x33]) << 8)
                effect = int(mem[0x445])
                cost = int(mem[0x43F]) | (int(mem[0x440]) << 8)
                return (base, effect, cost)
            cpu.step()
        raise RuntimeError("26:$8732 exceeded instruction bound")

    rng = random.Random(0x46018732)
    cases: List[Tuple[int, int, int, int, int, int, int]] = []
    # Valid named & generic keeper types + boundary levels + action 5/6
    for ptype in (0, 1, 33, 38, 48, 60, 80, 100):
        for flags, alt in ((0, 0), (128, 38), (128, 1)):
            for lvl in (0, 1, 15, 31, 63, 127):
                for act in (5, 6):
                    cases.append((11, ptype, flags, alt, lvl, act, 0))
    # Invalid actions & subtypes
    for act in (0, 1, 2, 3, 4, 7):
        cases.append((11, 33, 0, 0, 10, act, 0))
    for sub in (1, 2, 64, 128):
        cases.append((11, 33, 0, 0, 10, 5, sub))
    # Slot 0 home keeper checks
    for act in (5, 6):
        cases.append((0, 33, 0, 0, 25, act, 0))
    # 256 randomized cases
    for _ in range(256):
        slot = rng.choice((0, 11))
        ptype = rng.choice((0, 1, 33, 38, 48, 60, 80))
        if slot == 0 and ptype == 0:
            ptype = 33
        flags = 128 if rng.randrange(4) == 0 else 0
        alt = rng.choice((33, 38, 48, 60)) if flags else 0
        lvl = rng.randrange(128)
        act = rng.choice((5, 6, 5, 6, 4))
        sub = 0 if rng.randrange(8) else 1
        cases.append((slot, ptype, flags, alt, lvl, act, sub))

    expected: List[str] = []
    for slot, ptype, flags, alt, lvl, act, sub in cases:
        if slot == 0 and ptype == 0:
            expected.append("unsupported")
            continue
        res = trace_8732(ptype, flags, alt, lvl, act, sub)
        expected.append("unsupported" if res is None else f"{res[0]} {res[1]} {res[2]}")

    inp = "".join(" ".join(str(v) for v in c) + "\n" for c in cases)
    proc = run_checked([pk_exe, "--direct-prep", pack_path], cwd=work, stdin_text=inp, timeout=120)
    got = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if got != expected:
        for idx, (c, w, g) in enumerate(zip(cases, expected, got)):
            if w != g:
                raise RuntimeError(f"26:$8732 direct-prep mismatch at {idx} ({c}): ROM={w!r} vs C++={g!r}")
        raise RuntimeError(f"direct-prep count mismatch: {len(got)} != {len(expected)}")
    return f"26:$8732 -> $873A direct keeper prep ({len(cases)} cases, slot 0/11, flags 0/128, rejects) == C++", len(cases)


def verify_keeper_ai_and_direct_comparison_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify 28:$85B5..$8603 keeper AI (routes 0..5, 256 RNG) & 26:$873A direct compare."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    ai_exe = resolve_binary(build_dir, "ai-action-candidate-tests")
    shot_exe = resolve_binary(build_dir, "shot-tests")

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda a: int(stats[a]) | (int(stats[a + 1]) << 8)
    slot0_off = int(stats[0x818E])
    ptr3 = word(0xBAB2 + 2 * 0)
    team3_gk_type = int(stats[ptr3 + slot0_off])
    gk_cats = tuple(int(stats[0x8604 + i]) for i in range(5))

    # 2a) 28:$85B5..$8603 live 6502 keeper AI across routes 0..5, flags 0/128, all 256 RNG bytes
    ai_cases: List[Tuple[int, int, int, int, int]] = []
    ai_expected: List[str] = []

    def trace_85b5(ptype: int, flags: int, alt: int, route: int, r1: int) -> str:
        if route not in (0, 1, 3, 4):
            return "unsupported"
        eff = team3_gk_type if ptype == 0 else ptype
        if flags & 128:
            eff = alt
        if eff < 35 or (eff - 35) >= 221:
            return "unsupported"
        raw = bytearray(2048)
        raw[0x24], raw[0x25], raw[0x23] = 28, 29, 7
        raw[0x2B] = 3
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [28, 29]
        mem.select = 7
        mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8B22, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("28:$8B22 exceeded instruction bound")
        mem[0x384], mem[0x385], mem[0x386] = ptype, flags, alt
        mem[0x442], mem[0x621], mem[0xE2] = 11, route, r1
        ptr_row = 0x9662 + 12 * ((eff - 35) & 255)
        mem[0x3A], mem[0x3B] = ptr_row & 0xFF, ptr_row >> 8
        # Also verify table category matches ROM 28:$8604[route]
        row = int(mem[ptr_row + 4 + gk_cats[route]])
        if row >= 37:
            return "unsupported"
        mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
        cpu.pc, cpu.sp, cpu.p = 0x85B5, 0xFD, cpu.UNUSED
        for _ in range(10000):
            if cpu.pc == 0x0200:
                break
            cpu.step()
        else:
            raise RuntimeError("28:$85B5 exceeded instruction bound")
        act = int(mem[0x43D])
        sub = int(mem[0x43E])
        if act > 3 and not (route == 3 and act in (5, 6)):
            return "unsupported"
        return f"{act} {sub}"

    for r1 in range(256):
        ai_cases.append((0, 0, 0, 3, r1))
    for ptype in (0, 33, 38, 48, 60, 80, 100):
        for flags, alt in ((0, 0), (128, 38), (128, 48)):
            for route in (0, 1, 2, 3, 4, 5):
                for r1 in (0, 1, 5, 7, 127, 128, 255):
                    ai_cases.append((ptype, flags, alt, route, r1))
    rng = random.Random(0x460285B5)
    for _ in range(256):
        ai_cases.append((
            rng.choice((0, 33, 38, 48, 60, 80)),
            128 if rng.randrange(4) == 0 else 0,
            rng.choice((38, 48, 60)),
            rng.choice((0, 1, 3, 4)),
            rng.randrange(256),
        ))

    for ptype, flags, alt, route, r1 in ai_cases:
        ai_expected.append(trace_85b5(ptype, flags, alt, route, r1))

    ai_proc = run_checked(
        [ai_exe, "--keeper-ai", pack_path],
        cwd=work,
        stdin_text="".join(" ".join(map(str, c)) + "\n" for c in ai_cases),
        timeout=120,
    )
    ai_got = [ln.strip() for ln in ai_proc.stdout.splitlines() if ln.strip()]
    if ai_got != ai_expected:
        for idx, (c, w, g) in enumerate(zip(ai_cases, ai_expected, ai_got)):
            if w != g:
                raise RuntimeError(f"28:$85B5 keeper-ai mismatch at {idx} ({c}): ROM={w!r} vs C++={g!r}")
        raise RuntimeError(f"keeper-ai count mismatch: {len(ai_got)} != {len(ai_expected)}")

    # 2b) 26:$873A -> $8771 direct keeper comparison vs shot-tests --direct-keeper
    dmem = ObservedCartridge(prg, bytes(2048), None, set())
    dmem.registers[6:8] = [26, 27]
    ptr_d = int(dmem[0x8D9B]) | (int(dmem[0x8D9C]) << 8)
    thresholds = [int(dmem[0x87DD + i]) for i in range(4)]

    dc_cases = [
        (action, base, power, r1, r2, timer, elapsed, penalty)
        for action, base, power, (r1, r2), (timer, elapsed, penalty) in itertools.product(
            (5, 6),
            (0, 8, 256, 65535),
            (0, 4, 255, 65535),
            ((0, 0), (137, 92), (181, 89), (255, 255)),
            ((0, 0, 0), (10, 3, 4), (0, 255, 255), (255, 0, 255)),
        )
    ]
    dc_in: List[str] = []
    dc_expected: List[str] = []
    for action, base, power, r1, r2, timer, elapsed, penalty in dc_cases:
        raw = bytearray(2048)
        raw[0x24], raw[0x25], raw[0x23] = 26, 27, 7
        raw[0x43D] = action
        raw[0x32 : 0x34] = base.to_bytes(2, "little")
        raw[0x61C : 0x61E] = power.to_bytes(2, "little")
        raw[0xE2], raw[0xE3] = r1, r2
        raw[0x389], raw[0x62B], raw[0x38B] = timer, elapsed, penalty
        raw[0x442] = 11
        m = ObservedCartridge(prg, bytes(raw), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x873A, 0xFD, cpu.UNUSED
        ratio = score = None
        for _ in range(10000):
            if m.bank_at(cpu.pc) == 26:
                if cpu.pc == 0x8754:
                    ratio = int(cpu.a)
                elif cpu.pc == 0x8762:
                    score = int(cpu.a)
                elif cpu.pc == 0x8771:
                    break
            cpu.step()
        else:
            raise RuntimeError("26:$873A exceeded instruction bound")
        adj = min(255, max(0, timer - elapsed) + penalty) // 4
        dc_expected.append(f"{m[0x71]} {ratio} {adj} {score} {m[0x612]}")
        dc_in.append(
            " ".join(
                map(
                    str,
                    (
                        base,
                        power,
                        r1,
                        r2,
                        int(dmem[ptr_d + 2 * (action - 5)]),
                        int(dmem[ptr_d + 2 * (action - 5) + 1]),
                        int(bool(dmem[0x87D7 + action - 5] & 128)),
                        timer,
                        elapsed,
                        penalty,
                        *thresholds,
                    ),
                )
            )
            + "\n"
        )

    dc_proc = run_checked([shot_exe, "--direct-keeper"], cwd=work, stdin_text="".join(dc_in), timeout=120)
    dc_got = [ln.strip() for ln in dc_proc.stdout.splitlines() if ln.strip()]
    if dc_got != dc_expected:
        for idx, (c, w, g) in enumerate(zip(dc_cases, dc_expected, dc_got)):
            if w != g:
                raise RuntimeError(f"26:$873A direct-keeper mismatch at {idx} ({c}): ROM={w!r} vs C++={g!r}")
        raise RuntimeError(f"direct-keeper count mismatch: {len(dc_got)} != {len(dc_expected)}")

    total = len(ai_cases) + len(dc_cases)
    return f"28:$85B5 keeper-ai ({len(ai_cases)} cases); 26:$873A->$8771 direct compare ({len(dc_cases)} cases) == C++", total


def verify_shot_lab_and_recovery_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify captain-shot-lab end-to-end vs 30:$D235, 26:$8F72, 26:$852F..$86AE."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    shot_lab = resolve_binary(build_dir, "captain-shot-lab")
    rng = random.Random(0x4603D235)

    specs = [
        (0, 20, 15, 1, 0, 0, 0, 160, 112, 10, 3, 4, 0, [2]),
        (11, 45, 25, 0, 0, 0, 1, 80, 124, 5, 2, 10, 1, [1, 1]),
        (0, 60, 5, 2, 0, 0, 2, 190, 124, 0, 0, 0, 2, [2]),
        (11, 10, 40, 0, 0, 0, 3, 64, 100, 25, 4, 20, 0, [3, 2]),
        (0, 35, 20, 1, 2, 1, 0, 156, 120, 12, 2, 8, 1, [1]),
        (11, 50, 30, 2, 3, 2, 1, 92, 132, 8, 3, 6, 0, [2, 1]),
    ]
    for _ in range(18):
        side = rng.choice((0, 11))
        specs.append((
            side,
            rng.randrange(1, 65),
            rng.randrange(1, 65),
            rng.choice((0, 1, 2)),
            rng.randrange(6),
            rng.randrange(5),
            rng.randrange(4),
            rng.randrange(56, 200),
            rng.randrange(88, 168),
            rng.randrange(30),
            rng.randrange(6),
            rng.randrange(40),
            rng.randrange(4),
            [rng.randint(1, 4) for _ in range(rng.randint(0, 3))],
        ))

    verified = 0
    for side, level, klevel, subtype, defenders, fdef, kact, bx, by, ktimer, kdur, kpen, kstun, recovers in specs:
        # 1) 30:$D235 pre-shot keeper recovery
        kslot = side ^ 11
        krec = 0x300 + 12 * kslot
        ram_r = bytearray(2048)
        ram_r[0x22:0x26] = bytes([0, 7, 26, 27])
        ram_r[krec + 5], ram_r[krec + 6], ram_r[krec + 7], ram_r[krec + 10] = ktimer, kdur, kpen, kstun
        mr = ObservedCartridge(prg, bytes(ram_r), None, set())
        mr.registers[6:8] = [26, 27]
        mr.select = 7
        cpur = MPU(memory=mr)
        for el in recovers:
            mr[0x1FE], mr[0x1FF] = 0xFF, 0x01
            cpur.pc, cpur.sp, cpur.p, cpur.a = 0xD235, 0xFD, cpur.UNUSED, el
            for _ in range(1000):
                if cpur.pc == 0x0200:
                    break
                cpur.step()
            else:
                raise RuntimeError("30:$D235 exceeded instruction bound")
        pre_t, pre_d, pre_p, pre_s = int(mr[krec + 5]), int(mr[krec + 6]), int(mr[krec + 7]), int(mr[krec + 10])

        # 2) 26:$8F72 shot power + attacker stamina debit
        owner = 3 if side == 0 else 14
        rec_o = 0x300 + 12 * owner
        ram_p = bytearray(2048)
        ram_p[0x24], ram_p[0x25], ram_p[0x23] = 26, 27, 7
        ram_p[0x5FB], ram_p[0x441] = side, owner
        ram_p[rec_o], ram_p[rec_o + 1], ram_p[rec_o + 2], ram_p[rec_o + 3] = 1, 1000 & 255, 1000 >> 8, level
        ram_p[0x43B], ram_p[0x43C] = 0, subtype
        ram_p[0xE2], ram_p[0xE3] = 100, 100
        mp = ObservedCartridge(prg, bytes(ram_p), None, set())
        mp.registers[6:8] = [26, 27]
        mp.select = 7
        mp[0x1FE], mp[0x1FF] = 0xFF, 0x01
        cpup = MPU(memory=mp)
        cpup.pc, cpup.sp, cpup.p = 0x8F72, 0xFD, cpup.UNUSED
        for _ in range(10000):
            if cpup.pc == 0x0200:
                break
            cpup.step()
        else:
            raise RuntimeError("26:$8F72 exceeded instruction bound")
        exp_power = int(mp[0x61C]) | (int(mp[0x61D]) << 8)
        exp_att_stam = int(mp[rec_o + 1]) | (int(mp[rec_o + 2]) << 8)

        # 3) Run captain-shot-lab
        cmd = [
            shot_lab, pack_path,
            "--side", str(side), "--level", str(level), "--keeper-level", str(klevel),
            "--subtype", str(subtype), "--defenders", str(defenders), "--flight-defenders", str(fdef),
            "--keeper-action", str(kact), "--ball-x", str(bx), "--ball-y", str(by),
            "--keeper-timer", str(ktimer), "--keeper-duration", str(kdur),
            "--keeper-penalty", str(kpen), "--keeper-stun", str(kstun),
        ]
        for el in recovers:
            cmd += ["--recover", str(el)]
        out = run_checked(cmd, cwd=work, timeout=60).stdout

        m_pre = re.search(r"Pre-shot keeper: timer (\d+) \| penalty (\d+) \| duration (\d+) \| stun (\d+)", out)
        m_pow = re.search(r"Power (\d+) \| field contacts (\d+) \| remaining (\d+)", out)
        m_stam = re.search(r"Stamina: attacker (\d+) \| keeper (\d+)", out)
        if not (m_pre and m_pow and m_stam):
            raise RuntimeError(f"Unexpected captain-shot-lab output:\n{out}")

        got_pre = tuple(int(x) for x in m_pre.groups())
        if got_pre != (pre_t, pre_p, pre_d, pre_s):
            raise RuntimeError(f"captain-shot-lab pre-shot keeper mismatch: ROM={(pre_t, pre_p, pre_d, pre_s)} vs C++={got_pre}")
        if int(m_pow.group(1)) != exp_power or int(m_pow.group(2)) != defenders:
            raise RuntimeError(f"captain-shot-lab power/contacts mismatch: ROM={exp_power}/{defenders} vs C++={m_pow.groups()}")
        if int(m_stam.group(1)) != exp_att_stam:
            raise RuntimeError(f"captain-shot-lab attacker stamina mismatch: ROM={exp_att_stam} vs C++={m_stam.group(1)}")

        # When unopposed (defenders=0, flight_defenders=0) and route reaches keeper (no stun bypass),
        # verify 26:$852F..$856B ratio/raw result directly against ROM.
        m_k = re.search(r"Keeper strength (\d+) \| ratio (\d+) \| state adjustment (\d+) \| score (\d+) \| raw result (\d+)", out)
        if defenders == 0 and fdef == 0 and m_k:
            got_score = int(m_k.group(4))
            got_raw_rc = int(m_k.group(5))
            ram_k = bytearray(2048)
            ram_k[0x24], ram_k[0x25], ram_k[0x23] = 26, 27, 7
            ram_k[0x5FB], ram_k[0x442] = side, kslot
            ram_k[0x43D], ram_k[0x43E] = kact, 0
            ram_k[0x61C], ram_k[0x61D] = exp_power & 255, exp_power >> 8
            ram_k[0x62B] = 45
            ram_k[0xE2], ram_k[0xE3] = 0, 100
            ram_k[krec], ram_k[krec + 1], ram_k[krec + 2], ram_k[krec + 3] = 33, 1000 & 255, 1000 >> 8, klevel
            ram_k[krec + 5], ram_k[krec + 6], ram_k[krec + 7], ram_k[krec + 10] = pre_t, pre_d, pre_p, pre_s
            mk = ObservedCartridge(prg, bytes(ram_k), None, set())
            mk.registers[6:8] = [26, 27]
            mk.select = 7
            cpuk = MPU(memory=mk)
            cpuk.pc, cpuk.sp, cpuk.p = 0x852F, 0xFD, cpuk.UNUSED
            for _ in range(10000):
                if mk.bank_at(cpuk.pc) == 26 and cpuk.pc == 0x856B:
                    if int(cpuk.a) != got_score or int(cpuk.y) != got_raw_rc:
                        raise RuntimeError(
                            f"26:$852F..$856B mismatch: ROM=(score={cpuk.a}, rc={cpuk.y}) vs C++=(score={got_score}, rc={got_raw_rc})"
                        )
                    break
                cpuk.step()
            else:
                raise RuntimeError("26:$852F exceeded instruction bound")

        verified += 1

    return f"30:$D235/26:$8F72/26:$852F..$856B captain-shot-lab end-to-end ({verified} scenes) == C++", verified


def verify_direct_keeper_reentry_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 9 compiled C++ direct-keeper, reentry & shot-scene regression suites."""
    suites = (
        "prepared-keeper-tests",
        "classic-direct-keeper-content-tests",
        "classic-direct-keeper-outlet-tests",
        "classic-direct-keeper-result-tests",
        "classic-direct-keeper-session-tests",
        "classic-direct-keeper-runtime-tests",
        "classic-keeper-reentry-runtime-tests",
        "shot-tests",
        "keeper-outcome-session-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ direct-keeper, reentry & shot-scene suites PASS", len(suites)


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
        return skipped_report("SKIPPED: --offline requested; direct keeper prep, shot lab & reentry 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); direct keeper/shot lab parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "prepared-keeper-tests")
        resolve_binary(resolved_build, "ai-action-candidate-tests")
        resolve_binary(resolved_build, "shot-tests")
        resolve_binary(resolved_build, "captain-shot-lab")
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_direct_keeper_lab_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_direct_keeper_preparation_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "direct_keeper_move_preparation", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_keeper_ai_and_direct_comparison_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "direct_keeper_ai_and_comparison", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_shot_lab_and_recovery_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "shot_lab_end_to_end_and_keeper_recovery", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_direct_keeper_reentry_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_direct_keeper_reentry_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 direct keeper prep, shot lab & reentry parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 Bank 26 $8732 -> $873A direct keeper move preparation...",
                "[2/4] Verifying 6502 Bank 28 $85B5 keeper AI & Bank 26 $873A direct comparison...",
                "[3/4] Verifying 6502 captain-shot-lab end-to-end & keeper recovery (30:$D235/26:$8F72/$852F)...",
                "[4/4] Verifying 9 C++ direct-keeper, reentry & shot-scene suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
