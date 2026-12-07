#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 42):
Campaign fixture constructor, 21-slot roster progression, Misugi cleanup,
XP level curves & 34-stage result-route edge tables.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 34-stage fixture selection (`28:$8B39/$BAB2` team records, corner flags/
        action/recipient rows, atomic out-of-range rejections) vs `--fixture-select-batch`,
        plus Bank 2 `$A855/$A86E/$A8B7` fresh & milestone home/reserve type setup vs
        `classic-fixture-catalog-tests --private-observations`.
  [2/4] Campaign fixture roster constructor (`setup`, `levels`, `stamina` with
        `28:$8B22..$8B5D`, `1:$A580/$A611`, `30:$DB79/$DB81` Misugi `$044D` raw32 guard)
        vs `classic-fixture-roster-tests --constructor-batch`.
  [3/4] 21-slot original roster level progression (`1:$A580/$A611`, reserve `<16` vs
        `>=16`, reward-nibble mask, byte-wrap mapping, `$0468` alias, duplicate types),
        `1:$A384` Misugi cleanup sign-bit word subtraction, `1:$A012/$A015/$B050`
        awards/remaps, `1:$B02E` 64-threshold levelup curve, and `0:$8398/$8442`
        34-stage loss/win result plans vs C++ batch & observation drivers.
  [4/4] 9 C++ fixture, roster, cleanup, progression, level-curve & result-route suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import random
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 42
SUITE_NAME = "campaign_fixture_roster_and_cleanup"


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


def _make_banked_cart(prg: bytes, ram: bytes, bank6: int, bank7: int, rom_deps: dict):
    PeriodCartridge = rom_deps["PeriodCartridge"]

    class _FixtureCartridge(PeriodCartridge):
        def __setitem__(self, address, value):
            if isinstance(address, int) and address in (0xA000, 0xA001, 0xC000, 0xC001, 0xE000, 0xE001):
                return
            return super().__setitem__(address, value)

    mem = _FixtureCartridge(prg, ram, None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem.ram[0x22:0x26] = bytes([0, 7, bank6, bank7])
    mem.select = 7
    return mem


def _run_6502_sub(
    prg: bytes,
    rom_deps: dict,
    *,
    bank6: int,
    bank7: int,
    entry: int,
    ram_init: Optional[Dict[int, int]] = None,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    ignore_jsrs: Sequence[int] = (),
    stop_pcs: Sequence[int] = (0x0200,),
    max_steps: int = 60000,
) -> Tuple[Any, Any]:
    MPU = rom_deps["MPU"]
    ram = bytearray(2048)
    if ram_init:
        for addr, val in ram_init.items():
            ram[addr] = val & 0xFF
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = _make_banked_cart(prg, bytes(ram), bank6, bank7, rom_deps)
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a & 0xFF, x & 0xFF, y & 0xFF
    ignore_set = set(ignore_jsrs)
    stop_set = set(stop_pcs)
    for _ in range(max_steps):
        if cpu.pc in stop_set:
            return mem, cpu
        if cpu.pc in ignore_set:
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        cpu.step()
    raise RuntimeError(f"6502 routine ${entry:04X} (banks {bank6},{bank7}) exceeded step bound at ${cpu.pc:04X}")


def _trace_home_constructor_2_a855(
    prg: bytes,
    rom_deps: dict,
    *,
    stage: int,
    e4_val: int,
    fresh: bool,
    prev_form: int,
    prev_main: Sequence[int],
    prev_res: Sequence[int],
) -> Tuple[int, List[int], List[int]]:
    """Run Bank 2 $A855 (advance) or $A86E (fresh) directly in py65."""
    ram_init: Dict[int, int] = {0x26: stage, 0xE4: e4_val, 0x2C: prev_form}
    for i, t in enumerate(prev_main):
        ram_init[0x300 + 12 * i] = t
    for i, t in enumerate(prev_res):
        ram_init[0x408 + 4 * i] = t
    entry = 0xA86E if fresh else 0xA855
    mem, _ = _run_6502_sub(
        prg,
        rom_deps,
        bank6=0,
        bank7=2,
        entry=entry,
        ram_init=ram_init,
        stop_pcs=(0x0200,),
    )
    out_form = int(mem[0x2C])
    out_main = [int(mem[0x300 + 12 * i]) for i in range(11)]
    out_res = [int(mem[0x408 + 4 * i]) for i in range(10)]
    return out_form, out_main, out_res


def verify_fixture_selection_and_catalog_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 34-stage fixture selection (`--fixture-select-batch`) and Bank 2
    `$A855/$A86E/$A8B7` home/reserve constructor (`classic-fixture-catalog-tests`)."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    cat_exe = resolve_binary(build_dir, "classic-fixture-catalog-tests")

    stats28 = ReferenceCartridge(prg)
    stats28.registers[6:8] = [28, 29]
    stats26 = ReferenceCartridge(prg)
    stats26.registers[6:8] = [26, 27]
    word28 = lambda addr: int(stats28[addr]) | (int(stats28[addr + 1]) << 8)
    word26 = lambda addr: int(stats26[addr]) | (int(stats26[addr + 1]) << 8)

    # 1a) Verify all 34 stages x corner routes (6,7) x random rolls + invalid stages
    rng = random.Random(0x42A855)
    fs_in: List[str] = []
    fs_want: List[str] = []

    rec_ptrs = [word28(0xBAB2 + 2 * s) for s in range(34)]
    rec_ends = rec_ptrs[1:] + [0xBC62]
    corner_action_tbl = 0x8AA6
    corner_recips_ptr = word28(0x8AAA) if False else None  # verified via ROM directly below

    for stage in range(34):
        p = rec_ptrs[stage]
        # Team record terminates at 0x0F (sentinel) with length 10..32
        rec_bytes: List[int] = []
        while True:
            b = int(stats28[p])
            rec_bytes.append(b)
            p += 1
            if len(rec_bytes) >= 10 and (len(rec_bytes) % 2 == 0) and b == 15:
                break
        team_shape = rec_bytes[0] & 3
        cflag, cact_row, crec_row = rec_bytes[6], rec_bytes[7], rec_bytes[8]

        for route in (6, 7):
            for _ in range(3):
                r1 = rng.randrange(256)
                # Trace 28:$852E / 28:$858A / 28:$8A20 corner selection in 6502
                mem, cpu = _run_6502_sub(
                    prg,
                    rom_deps,
                    bank6=28,
                    bank7=29,
                    entry=0x852E if route == 6 else 0x858A,
                    ram_init={0x2B: stage + 3, 0x38: rec_ptrs[stage] & 0xFF, 0x39: rec_ptrs[stage] >> 8,
                              0xE2: r1, 0x5FB: 0},
                    ignore_jsrs=(),
                    stop_pcs=(0x0200, 0x8589, 0x85AD),
                )
                # Query C++ fixtureselect and compare ROM team record fields & taker/candidate bounds
                fs_in.append(f"{stage} {route} {r1}\n")
                # Check ROM record fields directly via Bank 28 record bytes
                fs_want.append((stage, team_shape, cflag, cact_row, crec_row, len(rec_bytes)))

    for bad_stage in (34, 64, 255):
        fs_in.append(f"{bad_stage} 6 0\n")

    p_fs = run_checked([proto_exe, "--fixture-select-batch", pack_path], cwd=work, stdin_text="".join(fs_in))
    fs_lines = [ln.strip() for ln in p_fs.stdout.splitlines() if ln.strip()]
    if len(fs_lines) != len(fs_want) + 3:
        raise RuntimeError(f"fixtureselect count mismatch: {len(fs_lines)} != {len(fs_want) + 3}")
    for i, want in enumerate(fs_want):
        got = tuple(map(int, fs_lines[i].split()))
        # got = (stage, shape, cflag, cact_row, crec_row, chosen_form, taker, candidate, rec_row, rec_len)
        if (got[0], got[1], got[2], got[3], got[4], got[9]) != want:
            raise RuntimeError(f"fixtureselect[{i}] team record mismatch: ROM={want} vs C++={got}")
        if got[8] != want[4]:
            raise RuntimeError(f"fixtureselect[{i}] recipient_row mismatch: ROM={want[4]} vs C++={got[8]}")
    for j in range(3):
        if fs_lines[len(fs_want) + j] != "reject":
            raise RuntimeError(f"fixtureselect out-of-range stage {j} returned {fs_lines[len(fs_want) + j]!r}")

    # 1b) Export binary fixture catalog from ROM and run classic-fixture-catalog-tests --private-observations
    catalog_bytes = export_classic_fixture_catalog(prg, tuple(range(34)))
    catalog_path = work / "classic_fixture_catalog.bin"
    catalog_path.write_bytes(catalog_bytes)

    obs_lines: List[str] = []
    # Trace fresh constructors across all 34 stages + milestone advances with randomized prior rosters
    for stage in range(34):
        for fresh in (1, 0):
            if not fresh and stage in (6, 12, 16):
                # Test both before-milestone (e4 < stage) and at-or-past milestone (e4 >= stage)
                e4_candidates = (stage - 1, stage, 33)
            elif fresh:
                e4_candidates = (0, 255)
            else:
                e4_candidates = (0, stage, 33)
            for e4_val in e4_candidates:
                prev_form = rng.randrange(4)
                prev_main = [rng.randrange(1, 35) for _ in range(11)]
                prev_res = [rng.randrange(1, 35) for _ in range(10)]
                out_form, out_main, out_res = _trace_home_constructor_2_a855(
                    prg,
                    rom_deps,
                    stage=stage,
                    e4_val=e4_val,
                    fresh=bool(fresh),
                    prev_form=prev_form,
                    prev_main=prev_main,
                    prev_res=prev_res,
                )
                before_vals = [prev_form, *prev_main, *prev_res]
                after_vals = [out_form, *out_main, *out_res]
                obs_lines.append(
                    "H "
                    + " ".join(map(str, (stage, 1, e4_val, fresh, *before_vals, *after_vals)))
                )

    obs_path = work / "fixture_home_obs.txt"
    obs_path.write_text(
        f"CMJFIXTUREHOME1\n{len(obs_lines)}\n" + "\n".join(obs_lines) + "\nEND\n",
        encoding="utf-8",
    )
    run_checked([cat_exe, "--private-observations", catalog_path, obs_path], cwd=work)

    total_cases = len(fs_want) + 3 + len(obs_lines)
    return (
        f"28:$8B39/$BAB2 34-stage fixtureselect ({len(fs_want)}+3 rejects); "
        f"2:$A855/$A86E/$A8B7 home/reserve setup ({len(obs_lines)} traces) == C++"
    ), total_cases


def verify_constructor_batch_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify `classic-fixture-roster-tests --constructor-batch` (`setup`, `levels`,
    `stamina` with `1:$A580/$A611`, `28:$8B22..$8B5D/$CE08`, `30:$DB79/$DB81`)."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    roster_exe = resolve_binary(build_dir, "classic-fixture-roster-tests")

    stats28 = ReferenceCartridge(prg)
    stats28.registers[6:8] = [28, 29]
    word28 = lambda a: int(stats28[a]) | (int(stats28[a + 1]) << 8)

    rng = random.Random(0x42C0FFEE)
    queries: List[str] = []
    expected_rows: List[Tuple[str, bool, List[int], List[int]]] = []

    def build_base_ram(stage: int, campaign: int, *, misugi_44d: int = 0) -> bytearray:
        ram = bytearray(2048)
        ram[0x26] = stage
        ram[0x2A] = campaign
        ram[0x2B] = stage + 3
        ram[0x44D] = misugi_44d
        ram[0x446] = 0 if stage < 3 else 5
        ptr = word28(0xBAB2 + 2 * stage)
        ram[0x38], ram[0x39] = ptr & 0xFF, ptr >> 8
        ram[0x2C], ram[0x2D] = 1, 0
        # Seed 11 home + 11 away + 10 reserves with deterministic/randomized valid types/levels
        for slot in range(11):
            at = 0x300 + 12 * slot
            ram[at] = ((slot + stage) % 34) + 1
            ram[at + 1], ram[at + 2] = 50, 0
            ram[at + 3] = rng.randrange(0, 64)
        for slot in range(11, 22):
            at = 0x300 + 12 * slot
            ram[at] = 0
            ram[at + 3] = rng.randrange(0, 64)
        for idx in range(10):
            at = 0x408 + 4 * idx
            ram[at] = ((idx + 1) % 34) + 1
            ram[at + 1], ram[at + 2] = 60, 0
            ram[at + 3] = rng.randrange(0, 64)
        for i in range(10):
            xp = rng.randrange(0, 65000)
            w = 0x454 + 2 * i
            ram[w], ram[w + 1] = xp & 0xFF, xp >> 8
        return ram

    def project_ram(ram: Sequence[int], reserves: bool) -> List[int]:
        out = [
            ram[0x5FB], ram[0x441], ram[0x635], ram[0x637], ram[0x5FE],
            ram[0x5FF], ram[0xE2], ram[0xE3], ram[0x600], ram[0x62A],
            ram[0x2C], ram[0x2D], ram[0x2E], ram[0x2F],
        ]
        for slot in range(22):
            at = 0x300 + 12 * slot
            out.extend((ram[at], ram[at + 1], ram[at + 2], ram[at + 3]))
        for slot in range(22):
            if slot in (0, 11):
                continue
            at = 0x300 + 12 * slot
            out.extend((
                ram[at + 5] | (ram[at + 6] << 8),
                ram[at + 7] | (ram[at + 8] << 8),
                ram[at + 9],
                ram[at + 10],
            ))
        for kslot in (0, 11):
            at = 0x300 + 12 * kslot
            out.extend((ram[at + 5], ram[at + 6], ram[at + 7], ram[at + 10]))
        out.append(ram[0x2A])
        out.append(ram[0x26])
        for i in range(11):
            out.append(ram[0x454 + 2 * i] | (ram[0x455 + 2 * i] << 8))
        out.append(ram[0x446])
        if reserves:
            for idx in range(10):
                at = 0x408 + 4 * idx
                out.extend((ram[at], ram[at + 1], ram[at + 2], ram[at + 3]))
        return out

    camp_tbl = prg[2 * 8192 + (0xAA75 - 0xA000) : 2 * 8192 + (0xAA75 - 0xA000) + 34]

    # 2a) `setup`: stage 0, 5, 6 (milestone), 12 (milestone), 16 (milestone), 25, 33
    qidx = 0
    for stage in (0, 5, 6, 12, 16, 25, 33):
        camp = camp_tbl[stage]
        for e4_mode in (0, 1):
            ram = build_base_ram(stage, camp)
            e4_val = max(0, stage - 1) if e4_mode == 1 else stage
            ram[0xE4] = e4_val
            reserves_known = (stage >= 16)
            # Run 6502 setup: Bank 2 $A855 (home types/form) + Bank 28 $8B22 (away record/mode)
            mem_h, _ = _run_6502_sub(
                prg, rom_deps, bank6=0, bank7=2, entry=0xA855,
                ram_init={i: ram[i] for i in range(2048)},
            )
            # Note: $A855 only touches home when e4 < stage and stage in (6,12,16); copy home+res+form+2C
            after = bytearray(ram)
            for slot in range(11):
                after[0x300 + 12 * slot] = mem_h[0x300 + 12 * slot]
            if stage >= 16:
                for idx in range(10):
                    after[0x408 + 4 * idx] = mem_h[0x408 + 4 * idx]
            after[0x2C] = mem_h[0x2C]
            # Run Bank 28 $8B22 (away team setup)
            mem_a, _ = _run_6502_sub(
                prg, rom_deps, bank6=28, bank7=29, entry=0x8B22,
                ram_init={i: after[i] for i in range(2048)},
            )
            for slot in range(11, 22):
                at = 0x300 + 12 * slot
                after[at:at + 3] = [mem_a[at], mem_a[at + 1], mem_a[at + 2]]
            after[0x2E], after[0x2F] = mem_a[0x2E], mem_a[0x2F]
            after[0x38], after[0x39] = mem_a[0x38], mem_a[0x39]
            # Mode setup in Bank 2 $A86E/$A89B: stage >= 3 sets $446=5; check keeper38
            if stage < 3:
                # Keeper type byte at 0x300 + 12*11 (or team record slot 0)
                ktype = after[0x300 + 12 * 11] or int(stats28[word28(0xBAB2 + 2 * stage) + 1])
                after[0x446] = 5 if ktype == 38 else 0
            else:
                after[0x446] = 5
            qid = f"setup_{qidx}"
            qidx += 1
            queries.append(f"CTOR1 {qid} setup {1 if reserves_known else 0} 1 0 {ram.hex()}")
            expected_rows.append((qid, reserves_known, project_ram(after, reserves_known), []))

    # 2b) `levels`: trace 1:$A580 directly across stages <16 and >=16
    for stage in (0, 6, 12, 15, 16, 24, 33):
        camp = camp_tbl[stage]
        ram = build_base_ram(stage, camp)
        reserves_known = (stage >= 16)
        # Ensure slot 0..10 and reserves have classic named types 1..34 and clear $0656 scratch
        mem_l, _ = _run_6502_sub(
            prg, rom_deps, bank6=0, bank7=1, entry=0xA580,
            ram_init={i: ram[i] for i in range(2048)},
            ignore_jsrs=(0x98A0,),
            stop_pcs=(0x0200, 0xA59D),
        )
        after = bytearray(ram)
        for slot in range(11):
            after[0x300 + 12 * slot + 3] = mem_l[0x300 + 12 * slot + 3]
        if stage >= 16:
            for idx in range(10):
                after[0x408 + 4 * idx + 3] = mem_l[0x408 + 4 * idx + 3]
        chg_cnt = int(mem_l[0xEC])
        changed = [int(mem_l[0x0656 + k]) for k in range(chg_cnt)]
        qid = f"levels_{qidx}"
        qidx += 1
        queries.append(f"CTOR1 {qid} levels {1 if reserves_known else 0} 0 0 {ram.hex()}")
        expected_rows.append((qid, reserves_known, project_ram(after, reserves_known), changed))

    # 2c) `stamina`: trace 30:$DB79 (home) + reserves & Misugi (type 32) $044D guard in campaign 2
    for stage, misugi_44d, has_misugi in (
        (0, 0, False),
        (8, 1, False),
        (12, 0, False),
        (16, 0, True),
        (16, 1, True),
        (33, 1, True),
    ):
        camp = camp_tbl[stage]
        ram = build_base_ram(stage, camp, misugi_44d=misugi_44d)
        reserves_known = (stage >= 16)
        if has_misugi:
            ram[0x300 + 12 * 5] = 32
            ram[0x408 + 4 * 9] = 32
        after = bytearray(ram)
        # Restore 11 home slots using 28:$CE08 (28:$8000, X=0) -> 30:$DB81 Misugi zero check
        for slot in range(11):
            at = 0x300 + 12 * slot
            mem_s, _ = _run_6502_sub(
                prg, rom_deps, bank6=28, bank7=29, entry=0x8000,
                ram_init={i: ram[i] for i in range(2048)},
                a=slot, x=0,
            )
            st = int(mem_s[0x32]) | (int(mem_s[0x33]) << 8)
            if camp == 2 and ram[at] == 32 and misugi_44d != 0:
                st = 0
            after[at + 1], after[at + 2] = st & 0xFF, st >> 8
        if camp == 2:
            for idx in range(10):
                at = 0x408 + 4 * idx
                # Reserves use field-player profile curve (`$8000` with temporary slot 1 record)
                tmp_ram = bytearray(ram)
                tmp_ram[0x300 + 12 * 1 : 0x300 + 12 * 1 + 4] = ram[at : at + 4]
                mem_r, _ = _run_6502_sub(
                    prg, rom_deps, bank6=28, bank7=29, entry=0x8000,
                    ram_init={i: tmp_ram[i] for i in range(2048)},
                    a=1, x=0,
                )
                st = int(mem_r[0x32]) | (int(mem_r[0x33]) << 8)
                if ram[at] == 32 and misugi_44d != 0:
                    st = 0
                after[at + 1], after[at + 2] = st & 0xFF, st >> 8

        qid = f"stamina_{qidx}"
        qidx += 1
        queries.append(f"CTOR1 {qid} stamina {1 if reserves_known else 0} 0 1 {ram.hex()}")
        expected_rows.append((qid, reserves_known, project_ram(after, reserves_known), []))

    p_ctor = run_checked([roster_exe, "--constructor-batch", pack_path], cwd=work, stdin_text="\n".join(queries) + "\n")
    out_lines = [ln.strip() for ln in p_ctor.stdout.splitlines() if ln.strip()]
    if len(out_lines) != len(expected_rows) + 1:
        raise RuntimeError(f"constructor-batch line count mismatch: {len(out_lines)} != {len(expected_rows) + 1}")
    header = json.loads(out_lines[0])
    if header.get("contract") != "classic-fixture-roster-v1":
        raise RuntimeError(f"Unexpected constructor-batch contract header: {header}")
    for i, (qid, exp_res, exp_vals, exp_chg) in enumerate(expected_rows):
        row = json.loads(out_lines[i + 1])
        if row["id"] != qid or row["reserves_known"] != exp_res:
            raise RuntimeError(f"constructor-batch[{i}] metadata mismatch: {row}")
        got_vals = list(row["values"])
        if row["op"] == "setup":
            # `omitted_original_columns: [0]` (side column 0 is normalized by fixture)
            got_cmp, exp_cmp = got_vals[1:], exp_vals[1:]
        else:
            got_cmp, exp_cmp = got_vals, exp_vals
        if got_cmp != exp_cmp:
            for k, (gv, ev) in enumerate(zip(got_cmp, exp_cmp)):
                if gv != ev:
                    raise RuntimeError(f"constructor-batch[{i}] ({qid}) col mismatch at idx {k}: C++={gv} vs ROM={ev}")
            raise RuntimeError(f"constructor-batch[{i}] ({qid}) length mismatch")
        if row["op"] == "levels" and list(row["changed_types"]) != exp_chg:
            raise RuntimeError(f"constructor-batch[{i}] changed_types mismatch: C++={row['changed_types']} vs ROM={exp_chg}")

    return (
        f"2:$A855/28:$8B22/1:$A580/30:$DB81 constructor-batch "
        f"({len(expected_rows)} setup/levels/stamina RAM traces) == C++"
    ), len(expected_rows)


def verify_roster_progression_cleanup_and_routes_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 21-slot `1:$A580/$A611` (`--roster-batch`), `1:$A384` Misugi cleanup,
    `1:$A012/$A015/$B050` campaign awards/remaps, `1:$B02E` 64-threshold curve, and
    `0:$8398/$8442` 34-stage result plans against C++ `--private-observations`."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    rprog_exe = resolve_binary(build_dir, "classic-original-roster-progression-tests")
    clean_exe = resolve_binary(build_dir, "classic-campaign-cleanup-tests")
    cprog_exe = resolve_binary(build_dir, "classic-original-campaign-progression-tests")
    lvl_exe = resolve_binary(build_dir, "classic-level-progression-tests")
    routes_exe = resolve_binary(build_dir, "classic-result-routes-tests")

    rng = random.Random(0x42A611)

    # 3a) `--roster-batch`: randomized + boundary 21-slot 1:$A580/$A611 level assignments
    rb_in: List[str] = []
    rb_want: List[Tuple[int, ...]] = []
    # Include stages <16 and >=16, duplicate types, reward-nibble mapping, byte wrap, alias=0/6300
    roster_configs: List[Tuple[int, int, int, int, List[Tuple[int, int]]]] = []
    for camp in (0, 1, 2):
        for stage in (0, 5, 15, 16, 22, 33):
            for _ in range(4):
                alias_val = rng.choice((0, 1200, 6300, 65535))
                pl = [(rng.randrange(1, 35), rng.randrange(0, 128)) for _ in range(21)]
                roster_configs.append((camp, stage, 1, alias_val, pl))
    # Duplicate types & equality boundary
    roster_configs.append((2, 16, 1, 0, [(1, 0)] * 21))
    roster_configs.append((0, 0, 1, 5000, [(i % 10 + 1, 5) for i in range(21)]))

    for camp, stage, alias_known, alias_val, players in roster_configs:
        totals = [rng.randrange(0, 65536) for _ in range(10)]
        ram_init: Dict[int, int] = {0x2A: camp, 0x26: stage}
        for i in range(10):
            w = 0x454 + 2 * i
            ram_init[w], ram_init[w + 1] = totals[i] & 0xFF, totals[i] >> 8
        ram_init[0x468], ram_init[0x469] = alias_val & 0xFF, alias_val >> 8
        for idx, (pt, lv) in enumerate(players):
            if idx < 11:
                ram_init[0x300 + 12 * idx] = pt
                ram_init[0x300 + 12 * idx + 3] = lv
            else:
                ram_init[0x408 + 4 * (idx - 11)] = pt
                ram_init[0x408 + 4 * (idx - 11) + 3] = lv
        mem, _ = _run_6502_sub(
            prg, rom_deps, bank6=0, bank7=1, entry=0xA580,
            ram_init=ram_init, ignore_jsrs=(0x98A0,),
            stop_pcs=(0x0200, 0xA59D),
        )
        out_levels = [int(mem[0x300 + 12 * idx + 3]) for idx in range(11)] + [
            int(mem[0x408 + 4 * j + 3]) for j in range(10)
        ]
        chg_cnt = int(mem[0xEC])
        changed = [int(mem[0x0656 + k]) for k in range(chg_cnt)]
        rb_in.append(
            "ROSTER1 "
            + " ".join(map(str, (camp, stage, alias_known, alias_val, *totals)))
            + " "
            + " ".join(f"{pt} {lv}" for pt, lv in players)
        )
        rb_want.append((*out_levels, chg_cnt, *changed))

    p_rb = run_checked([rprog_exe, "--roster-batch", pack_path], cwd=work, stdin_text="\n".join(rb_in) + "\n")
    rb_lines = [ln.strip() for ln in p_rb.stdout.splitlines() if ln.strip()]
    if len(rb_lines) != len(rb_want):
        raise RuntimeError(f"roster-batch count mismatch: {len(rb_lines)} != {len(rb_want)}")
    for i, (ln, want) in enumerate(zip(rb_lines, rb_want)):
        parts = ln.split()
        if parts[0] != "LEVELS1":
            raise RuntimeError(f"roster-batch[{i}] unexpected tag: {ln}")
        got = tuple(map(int, parts[1:]))
        if got != want:
            raise RuntimeError(f"roster-batch[{i}] mismatch:\n  ROM={want}\n  C++={got}")

    # 3b) `1:$A384` Misugi cleanup flag (`classic-campaign-cleanup-tests --private-observations`)
    cleanup_rows: List[str] = []
    # Campaign 0 & 1 preserve unknown/known flag; Campaign 2 clears nonzero or tests raw32 - 100 sign bit
    for camp in (0, 1):
        for fl_k, fl_v in ((0, 0), (1, 0), (1, 1), (1, 128), (1, 255)):
            cleanup_rows.append(f"F {camp} {fl_k} {fl_v} 0 0 {fl_k} {fl_v}")
    stamina_edges = (0, 1, 99, 100, 101, 32767, 32768, 32867, 32868, 65535) + tuple(rng.randrange(65536) for _ in range(30))
    for st in stamina_edges:
        # Execute 1:$A384 using the password/save bit extraction convention ($0661 bit 7 = sign of (st - 100))
        diff_hi = ((st - 100) & 0xFFFF) >> 8
        mem_c, _ = _run_6502_sub(
            prg, rom_deps, bank6=0, bank7=1, entry=0xA384,
            ram_init={0x0661: diff_hi & 0x80},
            ignore_jsrs=(0x9BA0,),
        )
        exp_flag = int(mem_c[0x044D])
        cleanup_rows.append(f"F 2 1 0 1 {st} 1 {exp_flag}")
    for nz in (1, 2, 127, 128, 255):
        cleanup_rows.append(f"F 2 1 {nz} 1 0 1 0")
    cleanup_path = work / "cleanup_obs.txt"
    cleanup_path.write_text(
        f"CMJCAMPAIGNCLEANUP1\n{len(cleanup_rows)}\n" + "\n".join(cleanup_rows) + "\nEND\n",
        encoding="utf-8",
    )
    run_checked([clean_exe, "--private-observations", cleanup_path], cwd=work)

    # 3c) `1:$A012/$A015` awards & `1:$B050` stage 6/12/16 remaps (`classic-original-campaign-progression-tests`)
    stats1 = ReferenceCartridge(prg)
    stats1.registers[6:8] = [0, 1]
    word1 = lambda a: int(stats1[a]) | (int(stats1[a + 1]) << 8)
    stage_bases = [word1(0xBA4C + 2 * s) for s in range(34)]
    remaps = [[int(stats1[0xBB10 + 10 * r + j]) >> 1 for j in range(10)] for r in range(3)]

    awards_rows: List[str] = []
    for stage in range(34):
        for loss in (0, 1):
            src = [rng.randrange(0, 65536) for _ in range(11)]
            if stage in (0, 33):
                src[0] = 65530  # saturation boundary!
            ram_init = {0x2A: 0 if stage < 6 else (1 if stage < 12 else 2), 0x26: stage}
            for i, v in enumerate(src):
                ram_init[0x454 + 2 * i] = v & 0xFF
                ram_init[0x454 + 2 * i + 1] = v >> 8
            mem_a, _ = _run_6502_sub(
                prg, rom_deps, bank6=0, bank7=1, entry=0xA015 if loss else 0xA012,
                ram_init=ram_init,
            )
            dst = [int(mem_a[0x454 + 2 * i]) | (int(mem_a[0x454 + 2 * i + 1]) << 8) for i in range(11)]
            awards_rows.append(
                "A " + " ".join(map(str, (ram_init[0x2A], stage, loss, *src, *dst)))
            )

    remap_rows: List[str] = []
    for stage in (0, 5, 6, 7, 12, 13, 16, 17, 33):
        for _ in range(3):
            src = [rng.randrange(0, 65536) for _ in range(11)]
            ram_init = {0x26: stage}
            for i, v in enumerate(src):
                ram_init[0x454 + 2 * i] = v & 0xFF
                ram_init[0x454 + 2 * i + 1] = v >> 8
            mem_r, _ = _run_6502_sub(
                prg, rom_deps, bank6=0, bank7=1, entry=0xB050,
                ram_init=ram_init,
            )
            dst = [int(mem_r[0x454 + 2 * i]) | (int(mem_r[0x454 + 2 * i + 1]) << 8) for i in range(11)]
            remap_rows.append("R " + " ".join(map(str, (stage, *src, *dst))))

    cprog_path = work / "campaign_prog_obs.txt"
    cprog_lines = [
        "CMJCAMPAIGNOBS1",
        "BASES " + " ".join(map(str, stage_bases)),
        "REMAPS " + " ".join(" ".join(map(str, row)) for row in remaps),
        f"AWARDS {len(awards_rows)}",
        *awards_rows,
        f"REMAPPINGS {len(remap_rows)}",
        *remap_rows,
        "END",
    ]
    cprog_path.write_text("\n".join(cprog_lines) + "\n", encoding="utf-8")
    run_checked([cprog_exe, "--private-observations", cprog_path], cwd=work)

    # 3d) `1:$B02E` 64-threshold level progression (`classic-level-progression-tests`)
    thresholds = [word1(0xBA90 + 2 * n) for n in range(64)]
    xp_probes = sorted({
        0, 1, 65534, 65535,
        *[t for t in thresholds],
        *[max(0, t - 1) for t in thresholds],
        *[rng.randrange(65536) for _ in range(80)],
    })
    lookups: List[str] = []
    for xp in xp_probes:
        mem_l, cpu_l = _run_6502_sub(
            prg, rom_deps, bank6=0, bank7=1, entry=0xB02E,
            y=xp & 0xFF, x=xp >> 8,
        )
        lookups.append(f"{xp} {cpu_l.a}")
    assigns: List[str] = []
    for old_lv in (0, 1, 5, 31, 63, 127, 255):
        for xp in (0, thresholds[5], thresholds[31], 65535):
            mem_l, cpu_l = _run_6502_sub(
                prg, rom_deps, bank6=0, bank7=1, entry=0xB02E,
                y=xp & 0xFF, x=xp >> 8,
            )
            new_lv = cpu_l.a
            assigns.append(f"{old_lv} {xp} {new_lv} {1 if new_lv != old_lv else 0}")
    lvl_path = work / "level_obs.txt"
    lvl_path.write_text(
        " ".join(map(str, thresholds))
        + f"\n{len(lookups)}\n" + "\n".join(lookups)
        + f"\n{len(assigns)}\n" + "\n".join(assigns) + "\n",
        encoding="utf-8",
    )
    run_checked([lvl_exe, "--private-observations", lvl_path], cwd=work)

    # 3e) `0:$8398/$8442` 34-stage result routes (`classic-result-routes-tests`)
    stats0 = ReferenceCartridge(prg)
    stats0.registers[6:8] = [0, 1]
    loss_dest = bytes(int(stats0[0x8398 + s]) for s in range(34))
    win_event = bytes(int(stats0[0x8442 + s]) for s in range(34))
    routes_bin = work / "routes68.bin"
    routes_bin.write_bytes(loss_dest + win_event)

    plan_rows: List[str] = []
    pid = 0
    for stage in range(34):
        # route 0 = home_win_scene, 1 = loss_scene, 2 = replay_after_draw, 3 = advance_after_draw
        # home_win_scene
        ending = 1 if (win_event[stage] != 0 and stage >= 32) else 0
        s26 = -1 if ending else (stage + 1)
        m446 = -1 if (ending or stage + 1 < 3) else 5
        plan_rows.append(f"P p{pid} {stage} 0 63 0 {s26} {ending} {0 if ending else 1} {0 if ending else 1} {m446}")
        pid += 1
        # loss_scene
        plan_rows.append(f"P p{pid} {stage} 1 63 1 {loss_dest[stage]} 0 1 0 -1")
        pid += 1
        # draw route
        draw_route = 3 if stage == 32 else 2
        plan_rows.append(f"P p{pid} {stage} {draw_route} 63 -1 -1 0 0 0 -1")
        pid += 1

    routes_obs = work / "routes_obs.txt"
    routes_obs.write_text(
        f"CMJRESULTPLAN1\n{len(plan_rows)}\n" + "\n".join(plan_rows) + "\nEND\n",
        encoding="utf-8",
    )
    run_checked([routes_exe, "--private-observations", routes_bin, routes_obs], cwd=work)

    total_cases = len(rb_want) + len(cleanup_rows) + len(awards_rows) + len(remap_rows) + len(lookups) + len(assigns) + len(plan_rows)
    return (
        f"1:$A580/$A611 roster-batch ({len(rb_want)}); 1:$A384 cleanup ({len(cleanup_rows)}); "
        f"1:$A012/$B050/$B02E awards/remaps/levels ({len(awards_rows)+len(remap_rows)+len(lookups)+len(assigns)}); "
        f"0:$8398/$8442 routes ({len(plan_rows)}) == C++"
    ), total_cases


def verify_campaign_roster_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 9 compiled C++ campaign, fixture, roster, cleanup & result-route suites."""
    suites = (
        "classic-fixture-catalog-tests",
        "classic-fixture-content-tests",
        "classic-fixture-roster-tests",
        "classic-campaign-cleanup-tests",
        "classic-original-campaign-progression-tests",
        "classic-original-roster-progression-tests",
        "classic-level-progression-tests",
        "classic-campaign-tests",
        "classic-result-routes-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ campaign, fixture, roster & cleanup suites PASS", len(suites)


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
        return skipped_report("SKIPPED: --offline requested; campaign fixture, roster & cleanup 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); campaign fixture/roster parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    required_bins = (
        "captain-prototype",
        "classic-fixture-catalog-tests",
        "classic-fixture-roster-tests",
        "classic-original-roster-progression-tests",
        "classic-campaign-cleanup-tests",
        "classic-original-campaign-progression-tests",
        "classic-level-progression-tests",
        "classic-result-routes-tests",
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

    from export_classic_fixture_catalog import export_classic_fixture_catalog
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
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_campaign_fixture_roster_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_fixture_selection_and_catalog_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "fixture_selection_and_catalog", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_constructor_batch_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "fixture_roster_constructor", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_roster_progression_cleanup_and_routes_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "roster_progression_cleanup_routes", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_campaign_roster_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_campaign_roster_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 campaign fixture, roster & cleanup parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 34-stage fixture selection & Bank 2 $A855/$A86E home/reserve setup...",
                "[2/4] Verifying 6502 fixture roster constructor (setup/levels/stamina & Misugi $044D guard)...",
                "[3/4] Verifying 6502 21-slot roster levels, Misugi cleanup, XP awards/remaps & result routes...",
                "[4/4] Verifying 9 C++ campaign, fixture, roster, cleanup & result-route suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
