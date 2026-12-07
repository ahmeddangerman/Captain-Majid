#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for aerial cross-box shot &
intercept priority / keeper-area & boundary fallbacks, free-kick foul-wall
player selection & shot-power attenuation edges, and 34-stage captain/star
initial stamina, Misugi surcharge & low-stamina penalty parity.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Aerial cross-box shot & volley/overhead priority vs defender intercept
        edges (`26:$8F72` -> `28:$8224` + `26:$8FF3` + `26:$8F9A` + `26:$834C`),
        goal-area keeper box eligibility (`26:$848F`), cross-box foul-zone
        mirroring (`26:$9381`), and loose-ball boundary fallbacks (`26:$8BE2`)
        plus malformed rejections vs `--aerial-wall-captain-batch`.
  [2/4] Free-kick wall player slot mapping (`first & 3`, `3 -> 0` alias on both
        sides), `+2/+3` level boosts & uint8 wrap, `boundary_foul_wall_content`
        threshold classification & shot-power attenuation (`26:$8AB0..$8B45`,
        `26:$8148`), style!=0 bypass, and malformed wall/actor rejections.
  [3/4] All 34 campaign stages (`0..33`): ROM stage rosters, half clock
        (`180`/`210`), `28:$9F0E` 96-word stamina curve across captain/ace/star/
        keeper slots, Misugi (`0x20`) 1.5x cost surcharge vs home-special
        exemption (`26:$8FF3/$8FFB`), weakened `$3A` `base>>4` penalty edges
        (`26:$8F9A`), and malformed roster/override rejections.
  [4/4] 14 C++ aerial-shot, foul-wall, energy & roster regression suites.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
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


def verify_aerial_cross_box_and_fallback_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 6502 aerial volley/overhead vs defender intercept (`26:$8F72` + `26:$834C`),
    goal-area keeper eligibility (`26:$848F`), cross-box foul regions (`26:$9381`), and
    loose-ball boundary fallbacks (`26:$8BE2`) + rejections."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Aerial cross-box shots (ball_variant 0=ground, 1=low volley, 2=high overhead/bicycle)
    #     and special shots (subtype>=3 forcing situation=0) vs defender intercept/block/tackle.
    team_blank = bytes(32)
    prep_cpu = verify_prep.cpu_for(prg)
    energy_cpu = verify_shot_state.cpu_for(prg)
    dc_cpu = MPU()
    for b, a in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
        dc_cpu.memory[a : a + 8192] = prg[b * 8192 : (b + 1) * 8192]

    as_specs: List[Tuple[int, ...]] = []
    as_want: List[Tuple[int, ...]] = []

    # Curated aerial & ground matrix covering volley (1), overhead (2), special overhead/twin (>=3),
    # both sides (0, 11), Misugi(32), Tsubasa(1), Hyuga(9), weakened stamina (<cost), and defense 0,1,2.
    rng = random.Random(0x8F72AE)
    curated_as = [
        # side, atk_id, atype, astam, alv, def_id, dtype, dstam, dlv, atk_act, atk_sub, bvar, def_act, def_sub, r1, r2
        (0, 10, 1, 400, 12, 14, 5, 300, 8, 0, 0, 1, 0, 0, 20, 180),    # Home low volley vs block
        (0, 10, 1, 400, 12, 14, 5, 300, 8, 0, 0, 2, 2, 0, 20, 180),    # Home high overhead vs intercept
        (0, 10, 1, 400, 12, 14, 5, 300, 8, 0, 4, 2, 0, 0, 4, 220),     # Home special shot on high ball (forces sit=0)
        (0, 10, 1, 400, 12, 14, 5, 300, 8, 0, 3, 1, 2, 0, 4, 220),     # Home special shot on low ball (forces sit=0)
        (11, 19, 9, 400, 15, 4, 32, 80, 10, 0, 0, 2, 0, 0, 12, 200),   # Away overhead vs Misugi block (home skip energy)
        (11, 19, 9, 20, 15, 4, 1, 300, 10, 0, 0, 1, 2, 0, 250, 250),   # Away volley vs home intercept (away unweakened at $8F72)
        (0, 8, 32, 90, 10, 15, 6, 30, 8, 0, 0, 2, 2, 0, 90, 160),      # Home Misugi weak (90 < 1.5x cost) overhead
        (0, 9, 9, 100, 10, 13, 6, 200, 8, 1, 0, 0, 2, 0, 3, 240),      # Ground pass vs intercept + RNG boost
    ]
    for _ in range(32):
        side = rng.choice((0, 11))
        aid = rng.randint(1, 10) if side == 0 else rng.randint(12, 21)
        did = rng.randint(12, 21) if side == 0 else rng.randint(1, 10)
        atype = rng.choice((1, 2, 9, 10, 23, 24, 32))
        dtype = rng.choice((1, 5, 6, 12, 23, 32))
        astam = rng.choice((0, 40, 120, 300, 600))
        dstam = rng.choice((0, 50, 200, 400))
        alv = rng.randint(0, 31)
        dlv = rng.randint(0, 31)
        atk_act = rng.choice((0, 0, 1, 2))
        bvar = rng.choice((0, 1, 2)) if atk_act == 0 else 0
        atk_sub = rng.choice((0, 3, 4)) if atk_act == 0 else 0
        def_act = rng.choice((0, 2)) if bvar != 0 else rng.choice((0, 1, 2))
        r1 = rng.randrange(256)
        r2 = rng.randrange(256)
        curated_as.append((side, aid, atype, astam, alv, did, dtype, dstam, dlv, atk_act, atk_sub, bvar, def_act, 0, r1, r2))

    for row in curated_as:
        side, aid, atype, astam, alv, did, dtype, dstam, dlv, aact, asub, bvar, dact, dsub, r1, r2 = row
        res_atk, _ = verify_banked_attack.original(
            prg, (aid, atype, astam, alv, aact, bvar, asub, side, 1, r1, r2), team_blank
        )
        # res_atk = (selector, index, base, effect, orig_cost, rem_stam, adj_cost, weakened, carry, flags, out_base, mult, power, out_subtype)
        abase_orig = res_atk[2]
        acost_orig = res_atk[4]
        arem_stam = res_atk[5]
        aweak = res_atk[7]
        apower = res_atk[12]
        asub_out = res_atk[13]

        _, _, dbase, _, dcost = verify_prep.original(
            prep_cpu, (did, dtype, dlv, dact, bvar, dsub), flags=dstam & 255, alternate_type=dstam >> 8
        )
        energy_cpu.memory[0x34:0x36] = [0, 3]
        energy_cpu.memory[0x300:0x303] = [dtype, dstam & 255, dstam >> 8]
        energy_cpu.memory[0x43F:0x441] = [dcost & 255, dcost >> 8]
        for addr, val in ((0x5FB, side ^ 11), (0x43B, aact), (0x43C, asub), (0x3A, 255)):
            energy_cpu.memory[addr] = val
        verify_shot_state.run(energy_cpu, 0x8FF3, carry=0)
        dweak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0

        dc_cpu.memory[0x43B], dc_cpu.memory[0x43D], dc_cpu.memory[0x442] = aact, dact, did
        dc_cpu.memory[0x32], dc_cpu.memory[0x33] = dbase & 255, dbase >> 8
        dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = apower & 255, apower >> 8
        dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = r1, r2
        dc_cpu.memory[0x3A], dc_cpu.memory[0x43E], dc_cpu.memory[0x621] = dweak << 7, dsub, 0
        dc_cpu.pc, dc_cpu.sp, dc_cpu.p = 0x834C, 0xFD, dc_cpu.UNUSED
        for _ in range(5000):
            if dc_cpu.pc == 0x837F:
                break
            dc_cpu.step()
        else:
            raise RuntimeError(f"26:$834C aerial contact exceeded bound at ${dc_cpu.pc:04X}")
        cmp_res = int(dc_cpu.y)
        cmp_loss = int(dc_cpu.memory[0x619])
        raw_pw = int(dc_cpu.memory[0x61C]) | (int(dc_cpu.memory[0x61D]) << 8)
        rem_pw = max(0, raw_pw - cmp_loss) if cmp_res == 1 else raw_pw

        as_specs.append((aid, atype, astam, alv, did, dtype, dstam, dlv, side, aact, asub, bvar, dact, dsub, r1, r2))
        as_want.append((abase_orig, apower, acost_orig, arem_stam, aweak, asub_out, dbase, dcost, cmp_res, cmp_loss, rem_pw))

    as_rejects = [
        "aerialshot 10 1 400 12 14 5 300 8 5 0 0 2 0 0 10 20\n",    # bad side 5
        "aerialshot 10 1 400 12 14 5 300 8 0 0 0 3 0 0 10 20\n",    # bad ball_variant 3
        "aerialshot 10 1 400 12 14 5 300 8 0 5 0 1 0 0 10 20\n",    # unsupported atk_action 5
        "aerialshot 10 1 400 12 14 5 300 8 0 0 0 1 5 0 10 20\n",    # unsupported def_action 5
        "aerialshot 10 1 400 12 14 5 300 8 0 2 0 1 0 0 10 20\n",    # dribble cannot use aerial ball_variant=1
        "aerialshot 10 1 400 12 14 5 300 8 0 0 60 2 0 0 10 20\n",   # nonexistent aerial move subtype 60
    ]

    # 1b) Goal-area keeper box eligibility (26:$848F) across cross-box coords, RNG cutoffs 51/85, capacity & stun
    gk_specs: List[Tuple[int, int, int, int, int, int]] = []
    gk_want: List[int] = []
    for side, x, y, r1, count, stun in itertools.product(
        (0, 11),
        (56, 72, 176, 192, 200),
        (96, 120, 128, 152),
        (0, 51, 52, 85, 86),
        (0, 4, 5),
        (0, 1),
    ):
        if side == 11 and count > 4:
            continue
        ram = bytearray(2048)
        ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, x, y, r1
        keeper = 11 if side == 0 else 0
        ram[0x300 + 12 * keeper + 10] = stun
        ram[0x600] = count
        ids = [12, 13, 14, 15, 16] if side == 0 else [1, 2, 3, 4, 5]
        ram[0x601:0x606] = bytes(ids)
        mem_gk = ObservedCartridge(prg, bytes(ram), None, set())
        mem_gk.registers[6:8] = [26, 27]
        mem_gk[0x1FE], mem_gk[0x1FF] = 255, 1
        cpu_gk = MPU(memory=mem_gk)
        cpu_gk.pc, cpu_gk.sp, cpu_gk.p = 0x848F, 0xFD, cpu_gk.UNUSED
        for _ in range(10000):
            if cpu_gk.pc == 0x200:
                break
            cpu_gk.step()
        else:
            raise RuntimeError("26:$848F goal-area keeper exceeded instruction limit")
        inserted = int(mem_gk[0x600] == count + 1)
        gk_specs.append((side, x, y, r1, count, stun))
        gk_want.append(inserted)
    gk_rejects = [
        "goalareakeeper 5 192 120 0 0 0\n",   # bad side 5
        "goalareakeeper 0 192 120 0 6 0\n",   # home selected_count > 5
        "goalareakeeper 11 56 120 0 5 0\n",   # away selected_count > 4
    ]

    # 1c) Cross-box foul/zone regions (26:$9381) + loose-ball jitter/boundary restart fallbacks (26:$8BE2)
    fr_specs: List[Tuple[int, int, int]] = []
    fr_want: List[int] = []
    for side in (0, 11):
        for bx in (48, 120, 160, 176, 192, 204):
            for by in (84, 108, 124, 148, 168):
                ram_fr = bytearray(2048)
                ram_fr[0x22], ram_fr[0x23], ram_fr[0x24], ram_fr[0x25] = 0, 7, 26, 27
                ram_fr[0x5FB], ram_fr[0x635], ram_fr[0x637] = side, bx, by
                mem_fr = ObservedCartridge(prg, bytes(ram_fr), None, set())
                mem_fr.registers[6:8] = [26, 27]
                mem_fr.select = 7
                cpu_fr = MPU(memory=mem_fr)
                cpu_fr.pc, cpu_fr.sp, cpu_fr.p = 0x9381, 0xFD, cpu_fr.UNUSED
                found_fr = None
                for _ in range(1000):
                    if cpu_fr.pc == 0x9395:
                        found_fr = 255
                        break
                    if cpu_fr.pc == 0x9424:
                        found_fr = int(mem_fr[0x612])
                        break
                    if cpu_fr.pc < 0x8000:
                        raise RuntimeError(f"Unexpected 26:$9381 PC ${cpu_fr.pc:04X}")
                    cpu_fr.step()
                if found_fr is None:
                    raise RuntimeError("26:$9381 foul region limit exceeded")
                fr_specs.append((side, bx, by))
                fr_want.append(found_fr)
    fr_rejects = ["foulregion 5 180 120\n"]

    lf_specs: List[Tuple[int, int, int, int]] = []
    lf_want: List[Tuple[int, int, int, int, int]] = []
    for bx, by, e2, e3 in (
        (120, 120, 0x00, 0x00),   # interior ball stays in play
        (48, 80, 0x83, 0x00),     # y jitter below 80 -> throw-in (1)
        (48, 175, 0x03, 0x40),    # y jitter >= 176 -> throw-in (1)
        (207, 120, 0x00, 0x03),   # x >= 208 corner (2)
        (48, 120, 0x00, 0x83),    # x jitter below 48 -> goal_kick (3)
        (200, 100, 0x01, 0x81),   # interior high-Y zone
    ):
        # Execute 26:$8BE2 jitter sequence up to $8BEA (inside) vs $8C42 (outside boundary fallback)
        ram_lb = bytearray(2048)
        ram_lb[0x635], ram_lb[0x637] = bx, by
        ram_lb[0xE2], ram_lb[0xE3] = e2, e3
        ram_lb[0x1FE], ram_lb[0x1FF] = 0xFF, 0x01
        cpu_lb = MPU()
        for bank, addr in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
            cpu_lb.memory[addr : addr + 8192] = prg[bank * 8192 : (bank + 1) * 8192]
        cpu_lb.memory[0:2048] = ram_lb
        cpu_lb.pc, cpu_lb.sp, cpu_lb.p = 0x8BE2, 0xFD, cpu_lb.UNUSED
        inside = None
        for _ in range(3000):
            if cpu_lb.pc in (0x8CEA, 0x8CF4, 0xCF4F):
                # Failed interior-field bounds check -> outside boundary restart!
                inside = 0
                break
            if cpu_lb.pc == 0x8BEB:
                # Passed interior-field bounds check!
                inside = 1
                break
            cpu_lb.step()
        if inside is None:
            raise RuntimeError("26:$8BE2 loose-ball jitter limit exceeded")
        jx = int(cpu_lb.memory[0x635])
        jy = int(cpu_lb.memory[0x637])
        ctrl = int(cpu_lb.memory[0x62C])
        rk = 0 if inside else (1 if 48 <= jx < 208 else (2 if (jx & 128) else 3))
        lf_specs.append((bx, by, e2, e3))
        lf_want.append((jx, jy, ctrl, inside, rk))

    batch_in = (
        "".join("aerialshot " + " ".join(map(str, sp)) + "\n" for sp in as_specs)
        + "".join(as_rejects)
        + "".join("goalareakeeper " + " ".join(map(str, sp)) + "\n" for sp in gk_specs)
        + "".join(gk_rejects)
        + "".join("foulregion " + " ".join(map(str, sp)) + "\n" for sp in fr_specs)
        + "".join(fr_rejects)
        + "".join("loosefallback " + " ".join(map(str, sp)) + "\n" for sp in lf_specs)
    )
    proc = run_checked([proto_exe, "--aerial-wall-captain-batch", pack_path], cwd=work, stdin_text=batch_in)
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    expected_total = (
        len(as_specs) + len(as_rejects)
        + len(gk_specs) + len(gk_rejects)
        + len(fr_specs) + len(fr_rejects)
        + len(lf_specs)
    )
    if len(lines) != expected_total:
        raise RuntimeError(f"Part 1 count mismatch: {len(lines)} != {expected_total}")

    cursor = 0
    for i, want in enumerate(as_want):
        got = tuple(map(int, lines[cursor + i].split()))
        if got != want:
            raise RuntimeError(f"aerialshot {i} ({as_specs[i]}) mismatch: ROM={want} vs C++={got}")
    cursor += len(as_specs)
    for j in range(len(as_rejects)):
        if lines[cursor + j] != "reject":
            raise RuntimeError(f"aerialshot reject {j} returned {lines[cursor + j]!r}")
    cursor += len(as_rejects)

    for i, want in enumerate(gk_want):
        got = int(lines[cursor + i])
        if got != want:
            raise RuntimeError(f"goalareakeeper {i} ({gk_specs[i]}) mismatch: ROM={want} vs C++={got}")
    cursor += len(gk_specs)
    for j in range(len(gk_rejects)):
        if lines[cursor + j] != "reject":
            raise RuntimeError(f"goalareakeeper reject {j} returned {lines[cursor + j]!r}")
    cursor += len(gk_rejects)

    for i, want in enumerate(fr_want):
        got = int(lines[cursor + i])
        if got != want:
            raise RuntimeError(f"foulregion {i} ({fr_specs[i]}) mismatch: ROM={want} vs C++={got}")
    cursor += len(fr_specs)
    for j in range(len(fr_rejects)):
        if lines[cursor + j] != "reject":
            raise RuntimeError(f"foulregion reject {j} returned {lines[cursor + j]!r}")
    cursor += len(fr_rejects)

    for i, want in enumerate(lf_want):
        got = tuple(map(int, lines[cursor + i].split()))
        if got != want:
            raise RuntimeError(f"loosefallback {i} ({lf_specs[i]}) mismatch: ROM={want} vs C++={got}")

    return (
        f"aerialshot 26:$8F72/$834C ({len(as_specs)}+{len(as_rejects)} rej); "
        f"goalareakeeper 26:$848F ({len(gk_specs)}+{len(gk_rejects)} rej); "
        f"foulregion 26:$9381 ({len(fr_specs)}+{len(fr_rejects)} rej); "
        f"loosefallback 26:$8BE2 ({len(lf_specs)}) == C++"
    )


def verify_foul_wall_attenuation_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 6502 foul-wall defender selection (`first & 3`, `3 -> 0` alias), `+2/+3` level
    boosts & wrap, `boundary_foul_wall_content` threshold attenuation & saturation, style bypass,
    and malformed wall/actor rejections (`26:$8AB0..$8B45`, `26:$8148`)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    rng = random.Random(0x8AB0F001)
    fw_specs: List[Tuple[int, ...]] = []
    fw_want: List[Tuple[int, ...]] = []

    base_cases = [
        # side, atk_id, atype, astam, alv, wtype, wstam, wlv, r1, r2, style
        (0, 9, 9, 400, 10, 5, 200, 8, 0, 180, 0),      # side=0 r1&3=0 -> wall 14
        (0, 9, 9, 400, 10, 5, 200, 8, 1, 180, 0),      # side=0 r1&3=1 -> wall 15
        (0, 9, 9, 400, 10, 5, 200, 8, 2, 180, 0),      # side=0 r1&3=2 -> wall 16
        (0, 9, 9, 400, 10, 5, 200, 8, 3, 180, 0),      # side=0 r1&3=3 -> wall 14 alias
        (11, 15, 2, 300, 10, 6, 250, 8, 0, 180, 0),    # side=11 r1&3=0 -> wall 3
        (11, 15, 2, 300, 10, 6, 250, 8, 1, 180, 0),    # side=11 r1&3=1 -> wall 4
        (11, 15, 2, 300, 10, 6, 250, 8, 2, 180, 0),    # side=11 r1&3=2 -> wall 5
        (11, 15, 2, 300, 10, 6, 250, 8, 3, 180, 0),    # side=11 r1&3=3 -> wall 3 alias
        (0, 4, 2, 20, 254, 5, 200, 253, 5, 240, 0),    # weakened stamina (<80) + uint8 level wrap 254+2=0 / 253+3=0
        (0, 10, 1, 400, 12, 5, 200, 10, 249, 250, 1),  # nonzero style=1 forces result_code=0 bypass
    ]
    for _ in range(42):
        side = rng.choice((0, 11))
        aid = rng.randint(1, 10) if side == 0 else rng.randint(12, 21)
        atype = rng.randint(1, 30)
        astam = rng.choice((10, 79, 80, 300, 600))
        alv = rng.randint(0, 31)
        wtype = rng.randint(1, 30)
        wstam = rng.choice((50, 200, 400))
        wlv = rng.randint(0, 31)
        r1 = rng.randrange(256)
        r2 = rng.randrange(256)
        style = rng.choice((0, 0, 0, 2))
        base_cases.append((side, aid, atype, astam, alv, wtype, wstam, wlv, r1, r2, style))

    for side, aid, atype, astam, alv, wtype, wstam, wlv, r1, r2, style in base_cases:
        slot = 0 if (r1 & 3) == 3 else (r1 & 3)
        wall_id = (side ^ 11) + 3 + slot

        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x612] = side, aid, style
        ram[0xE2], ram[0xE3] = r1, r2
        ba = 0x300 + 12 * aid
        bw = 0x300 + 12 * wall_id
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 255, astam >> 8, alv
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 255, wstam >> 8, wlv
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01

        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8AB0, 0xFD, cpu.UNUSED
        atk_pw_init = None
        def_base = None
        for _ in range(10000):
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x8148:
                atk_pw_init = int(mem[0x61C]) | (int(mem[0x61D]) << 8)
                def_base = int(mem[0x32]) | (int(mem[0x33]) << 8)
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x8B1D:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$8AB0 PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$8AB0 wall trace exceeded bound")
        if atk_pw_init is None or def_base is None:
            raise RuntimeError("Missed 26:$8148 attacker/wall snapshot")
        atk_stam_after = int(mem[ba + 1]) | (int(mem[ba + 2]) << 8)
        atk_weak = 1 if (int(mem[0x3A]) & 128) else 0
        res_code = 0 if style != 0 else int(mem[0x612])
        cmp_loss = int(mem[0x619])
        # Attenuation saturates via 16-bit two's complement subtraction
        diff16 = (atk_pw_init + 65536 - cmp_loss) & 0xFFFF
        rem_pw = 0 if (diff16 & 0x8000) else diff16

        fw_specs.append((side, aid, atype, astam, alv, wall_id, wtype, wstam, wlv, r1, r2, style))
        fw_want.append((wall_id, atk_pw_init, def_base, atk_stam_after, atk_weak, res_code, cmp_loss, rem_pw))

    fw_rejects = [
        "foulwall 5 9 9 400 10 14 5 200 8 0 180 0\n",     # bad side 5
        "foulwall 0 9 9 400 10 15 5 200 8 0 180 0\n",     # mismatched wall_id 15 when r1=0 expects 14
        "foulwall 0 14 9 400 10 14 5 200 8 0 180 0\n",    # taker id 14 not on home side 0
        "foulwall 11 4 2 300 10 3 6 250 8 0 180 0\n",     # taker id 4 not on away side 11
    ]

    fw_in = "".join("foulwall " + " ".join(map(str, sp)) + "\n" for sp in fw_specs) + "".join(fw_rejects)
    proc = run_checked([proto_exe, "--aerial-wall-captain-batch", pack_path], cwd=work, stdin_text=fw_in)
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(fw_specs) + len(fw_rejects):
        raise RuntimeError(f"foulwall count mismatch: {len(lines)} != {len(fw_specs) + len(fw_rejects)}")
    for i, want in enumerate(fw_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"foulwall {i} ({fw_specs[i]}) mismatch: ROM={want} vs C++={got}")
    for j in range(len(fw_rejects)):
        if lines[len(fw_specs) + j] != "reject":
            raise RuntimeError(f"foulwall reject {j} returned {lines[len(fw_specs) + j]!r}")

    return f"26:$8AB0..$8B45 foul wall selection, +2/+3 levels, attenuation & style bypass ({len(fw_specs)}+{len(fw_rejects)} rej) == C++"


def verify_captain_morale_and_stage_stamina_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify all 34 stages (0..33): ROM rosters, clock (180/210), 28:$9F0E initial
    stamina curve across captains/stars/keepers, Misugi (0x20) 1.5x surcharge vs home special
    exemption (26:$8FF3/$8FFB), and weakened ($3A) power>>4 edges (26:$8F9A)."""
    MPU = rom_deps["MPU"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    export_classic_fixture_catalog = rom_deps["export_classic_fixture_catalog"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1) Extract authoritative ROM stamina_curve (28:$9F0E), field/keeper skill profiles, and stage rosters
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    stamina_curve = [int(mem28[0x9F0E + 2 * i]) | (int(mem28[0x9F0F + 2 * i]) << 8) for i in range(96)]
    if len(stamina_curve) != 96 or stamina_curve[0] == 0 or stamina_curve[-1] < stamina_curve[0]:
        raise RuntimeError("Invalid ROM 28:$9F0E stamina_curve")

    # Check 34-stage binary catalog fixture rosters & ROM bank-28 profile tables
    raw_catalog = export_classic_fixture_catalog(prg, tuple(range(34)))
    seeds = raw_catalog[:46]
    cat_count = raw_catalog[46]
    if cat_count != 34:
        raise RuntimeError(f"Expected 34 ROM catalog entries, got {cat_count}")
    stages_parsed = []
    pos = 47
    for _ in range(cat_count):
        st_idx, rec_len = raw_catalog[pos], raw_catalog[pos + 1]
        rec_bytes = raw_catalog[pos + 2 : pos + 2 + rec_len]
        pos += 2 + rec_len
        if st_idx < 6 or (12 <= st_idx < 16):
            home_types = list(seeds[0:11])
        else:
            home_types = list(seeds[12:23])
        # Build 11 away slot types from generic base + named star pairs (1-based slot -> value)
        away_slots = [0] * 11
        named_pairs = list(zip(rec_bytes[9:-1:2], rec_bytes[10:-1:2]))
        for s_one_based, s_type in named_pairs:
            away_slots[s_one_based - 1] = s_type
        stages_parsed.append((st_idx, rec_bytes, home_types, away_slots))

    # Verify ROM half clock logic (30:$D128: stages 14, 18, >=26 -> 210 else 180) directly from ROM bank 30
    mem30 = ReferenceCartridge(prg)
    mem30.registers[6:8] = [30, 31]
    generic_offsets = [int(mem28[0x818E + i]) for i in range(11)]
    ordinary_map = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    alternate_map = [int(mem28[0x9662 + 12 * i]) for i in range(221)]
    fp_stamina = [int(mem28[0x9FCE + 24 * pid]) for pid in range(256)]
    gk_stamina = [int(mem28[0xAE86 + 8 * pid]) for pid in range(256)]

    energy_cpu = verify_shot_state.cpu_for(prg)
    pwr_cpu = verify_shot_state.cpu_for(prg)

    def expected_init_stam(slot_id: int, ptype: int, level: int, alt_ov: Optional[int], team_rec: bytes) -> int:
        t_eff = ptype
        if t_eff == 0:
            t_eff = team_rec[generic_offsets[slot_id - 11]]
        if t_eff >= 35:
            use_t = alt_ov if alt_ov is not None else t_eff
            pid = alternate_map[use_t - 35]
        else:
            pid = ordinary_map[t_eff]
        base_stam = gk_stamina[pid] if slot_id in (0, 11) else fp_stamina[pid]
        return stamina_curve[min(base_stam + level, 95)]

    sm_specs: List[Tuple[int, ...]] = []
    sm_want: List[Tuple[int, ...]] = []

    for st_idx, rec_bytes, home_types, away_slots in stages_parsed:
        # Find best away star outfielder (slot 12..21) and away keeper type (slot 11)
        away_star = next(
            ((11 + i, away_slots[i]) for i in range(1, 11) if away_slots[i] >= 35),
            (20, away_slots[9]),
        )
        probe_slots = [
            (10, home_types[10], 0, None, 0, 0, 3, 12, 200, 65535, 180),
            (away_star[0], away_star[1], 11, None, 11, 0, 0, 6, 220, 65535, 180),
            (11, away_slots[0], 31, None, 11, 0, 0, 20, 180, 65535, 120),
            (0, home_types[0], 20, None, 0, 0, 0, 8, 190, 65535, 100),
        ]
        # On select stages also verify boundary levels 0, 95, 127 & weakened edges
        if st_idx in (0, 6, 14, 18, 25, 33):
            probe_slots.append((9, 32, 15, None, 0, 0, 0, 10, 200, 119, 80))   # Misugi 0x20 cost=80->120 -> 119 weak!
            probe_slots.append((9, 32, 15, None, 0, 0, 3, 10, 200, 100, 80))   # Misugi home shot special exempt -> 80 cost!
            probe_slots.append((9, 32, 15, None, 11, 0, 3, 10, 200, 119, 80))  # Away Misugi special NOT exempt -> 120 cost, 119 weak!
            probe_slots.append((10, 1, 127, None, 0, 0, 0, 0, 255, 65535, 100)) # Level 127 cap on stamina_curve[95]
            if away_star[1] >= 35:
                probe_slots.append((away_star[0], away_star[1], 63, away_star[1], 11, 0, 0, 5, 210, 65535, 80))

        for slot_id, ptype, level, alt_ov, side, act, sub, r1, r2, stam_ovr, cost_in in probe_slots:
            if slot_id < 11 and (ptype == 0 or ptype >= 35):
                ptype = 1
            init_stam = expected_init_stam(slot_id, ptype, level, alt_ov, rec_bytes)
            cur_stam = init_stam if stam_ovr == 65535 else stam_ovr

            # Verify 6502 26:$8FFB exact energy calculation (always deducts, Misugi 0x20 surcharge + home exempt)
            energy_cpu.memory[0x34:0x36] = [0, 3]
            energy_cpu.memory[0x300:0x303] = [ptype, cur_stam & 255, cur_stam >> 8]
            energy_cpu.memory[0x43F:0x441] = [cost_in & 255, cost_in >> 8]
            for addr, val in ((0x5FB, side), (0x43B, act), (0x43C, sub), (0x3A, 255)):
                energy_cpu.memory[addr] = val
            verify_shot_state.run(energy_cpu, 0x8FFB, carry=0)
            rem_stam = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
            adj_cost = int(energy_cpu.memory[0x43F]) | (int(energy_cpu.memory[0x440]) << 8)
            weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0
            out_carry = energy_cpu.p & 1

            # Base strength from 6502 28:$8224 (field) or 28:$828F (keeper)
            alt_flags = 0x80 if alt_ov is not None else 0
            alt_byte = alt_ov if alt_ov is not None else 0
            if slot_id in (0, 11):
                # Call 26:$852F -> 28:$828F -> 26:$8534 keeper defense prep via ObservedCartridge
                ObservedCartridge = rom_deps["ObservedCartridge"]
                ram_k = bytearray(2048)
                ram_k[0x22], ram_k[0x23], ram_k[0x24], ram_k[0x25] = 0, 7, 26, 27
                ram_k[0x38], ram_k[0x39] = 0x00, 0x05
                ram_k[0x500 : 0x500 + len(rec_bytes)] = rec_bytes
                ram_k[0x5FB] = slot_id ^ 11
                ram_k[0x442], ram_k[0x43D], ram_k[0x43E] = slot_id, 0, 0
                rec_off = 0x300 + 12 * slot_id
                ram_k[rec_off : rec_off + 4] = [ptype, alt_flags, alt_byte, level]
                mem_k = ObservedCartridge(prg, bytes(ram_k), None, set())
                mem_k.registers[6:8] = [26, 27]
                mem_k.select = 7
                cpu_k = MPU(memory=mem_k)
                cpu_k.pc, cpu_k.sp, cpu_k.p = 0x852F, 0xFD, cpu_k.UNUSED
                for _ in range(2000):
                    if mem_k.bank_at(cpu_k.pc) == 26 and cpu_k.pc == 0x8534:
                        break
                    cpu_k.step()
                else:
                    raise RuntimeError("26:$852F keeper prep exceeded limit")
                base_str = int(mem_k[0x32]) | (int(mem_k[0x33]) << 8)
            else:
                res_atk, _ = verify_banked_attack.original(
                    prg,
                    (slot_id, ptype, alt_flags | (alt_byte << 8), level, act, 0, sub, side, 1, r1, r2),
                    rec_bytes,
                )
                base_str = res_atk[2]

            # Power from 6502 26:$8F9A action power multiplier (with weakened $3A >> 4!)
            pwr_cpu.memory[0x32], pwr_cpu.memory[0x33] = base_str & 255, base_str >> 8
            pwr_cpu.memory[0xE2], pwr_cpu.memory[0xE3] = r1, r2
            pwr_cpu.memory[0x3A], pwr_cpu.memory[0x43C] = weak << 7, sub
            pwr_cpu.memory[0x1FE], pwr_cpu.memory[0x1FF] = 0xFF, 0x01
            pwr_cpu.memory[0x8000:0xC000] = prg[26 * 8192 : 28 * 8192]
            pwr_cpu.pc, pwr_cpu.sp = 0x8F9A, 0xFD
            pwr_cpu.p = (pwr_cpu.UNUSED | pwr_cpu.CARRY) if out_carry else (pwr_cpu.UNUSED & ~pwr_cpu.CARRY)
            for _ in range(1000):
                if pwr_cpu.pc == 0x200:
                    break
                pwr_cpu.step()
            else:
                raise RuntimeError("26:$8F9A action power exceeded limit")
            out_pw = int(pwr_cpu.memory[0x61C]) | (int(pwr_cpu.memory[0x61D]) << 8)

            sm_specs.append((st_idx, slot_id, ptype, level, 1 if alt_ov is not None else 0, alt_byte, side, act, sub, r1, r2, stam_ovr, cost_in))
            sm_want.append((init_stam, rem_stam, adj_cost, weak, out_carry, base_str, out_pw))

    sm_rejects = [
        "stagemorale 0 22 1 10 0 0 0 0 0 10 20 65535 100\n",    # slot_id > 21
        "stagemorale 0 10 1 128 0 0 0 0 0 10 20 65535 100\n",   # level > 127
        "stagemorale 0 10 35 10 0 0 0 0 0 10 20 65535 100\n",   # home slot with type >= 35
        "stagemorale 0 20 5 10 1 35 11 0 0 10 20 65535 100\n",  # alt override on non-star type < 35
    ]

    sm_in = "".join("stagemorale " + " ".join(map(str, sp)) + "\n" for sp in sm_specs) + "".join(sm_rejects)
    proc = run_checked([proto_exe, "--aerial-wall-captain-batch", pack_path], cwd=work, stdin_text=sm_in)
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(sm_specs) + len(sm_rejects):
        raise RuntimeError(f"stagemorale count mismatch: {len(lines)} != {len(sm_specs) + len(sm_rejects)}")
    for i, want in enumerate(sm_want):
        if lines[i] == "reject":
            raise RuntimeError(f"stagemorale {i} ({sm_specs[i]}) unexpectedly returned 'reject' (ROM={want})")
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"stagemorale {i} ({sm_specs[i]}) mismatch: ROM={want} vs C++={got}")
    for j in range(len(sm_rejects)):
        if lines[len(sm_specs) + j] != "reject":
            raise RuntimeError(f"stagemorale reject {j} returned {lines[len(sm_specs) + j]!r}")

    return f"34/34 stages: 28:$9F0E stamina_curve, clock 180/210, Misugi 0x20 1.5x/exempt, weak>>4 ({len(sm_specs)}+{len(sm_rejects)} rej) == C++"


def verify_aerial_wall_morale_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 15 C++ aerial-shot, foul-wall, energy & roster regression suites."""
    suites = (
        "foul-wall-session-tests",
        "boundary-foul-wall-content-tests",
        "boundary-restart-session-tests",
        "home-area-shot-session-tests",
        "opponent-area-shot-session-tests",
        "special-flight-session-tests",
        "field-encounter-session-tests",
        "defender-selection-tests",
        "defender-tests",
        "field-defender-preparation-tests",
        "prepared-attack-tests",
        "energy-tests",
        "classic-roster-setup-tests",
        "classic-campaign-tests",
        "capture-clearance-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ aerial, foul-wall, energy & roster suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "aerial cross-box, foul-wall attenuation & 34-stage captain morale 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    from observe_classic_fixture_catalog_original import export_classic_fixture_catalog
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    import verify_ball_recovery
    import verify_banked_attack
    import verify_field_defender_preparation
    import verify_shot_state

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "export_classic_fixture_catalog": export_classic_fixture_catalog,
        "verify_ball_recovery": verify_ball_recovery,
        "verify_banked_attack": verify_banked_attack,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_aerial_wall_cap_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 aerial cross-box priority ($8F72/$834C), goal-area keeper ($848F) & boundary fallbacks ($9381/$8BE2)...")
        s1 = verify_aerial_cross_box_and_fallback_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 foul-wall selection, +2/+3 level boosts & attenuation ($8AB0..$8B45)...")
        s2 = verify_foul_wall_attenuation_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 34-stage captain stamina ($9F0E), Misugi 0x20 surcharge/exemptions ($8FFB) & weak>>4 ($8F9A)...")
        s3 = verify_captain_morale_and_stage_stamina_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 15 C++ aerial, foul-wall, energy & roster suites...")
        s4 = verify_aerial_wall_morale_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 aerial cross-box, foul-wall attenuation & 34-stage stamina parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
