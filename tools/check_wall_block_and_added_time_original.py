#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for foul-wall clearance &
multi-blocker shot deflection chains, added-time / period-end clock boundaries,
and 34-stage XP awards, level progression & match stat consistency.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Foul wall (`26:$8AB0..$8B45`) + clearance recovery (`26:$8BE2`) and
        multi-blocker (`0..3` defenders: `28:$8224` + `26:$8FF3` + `26:$834C` +
        `26:$8E33` field interruption + `26:$8BE2` deflection recovery +
        `26:$853A..$86AE` keeper outcome) vs C++ `--wall-block-batch`.
  [2/4] Attack-clock added-time / `<30` warning / non-cutoff boundaries
        (`26:$9095` -> `30:$D193..$D220`, `$CBF1 #$32`, `$CBB0 #$43`, `$DA98`)
        and all 34 stages x 4 periods x tied/lead transitions (`00:$8000` +
        `30:$D128` + `30:$D022` + `$CF4F`) vs C++ `--added-time-batch`.
  [3/4] 34-stage per-action XP rewards & byte-truncated stage scaling + 65535
        saturation (`01:$AFC2` -> `00:$9DEE` -> `01:$B02E`) and monotonic
        post-match roster level-ups + stat accumulation invariants vs C++
        `--xp-stats-batch`.
  [4/4] 16 C++ foul-wall, blocker/deflection, added-time, period & XP/stat
        regression suites.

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


def verify_wall_block_and_deflection_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify `26:$8AB0..$8B45` foul wall + `26:$8BE2` clearance recovery (`wallclear`)
    and `28:$8224 + 26:$8FF3 + 26:$834C + 26:$8E33 + 26:$8BE2 + 26:$853A..$86AE` multi-blocker
    shot, deflection & keeper handoff (`blockshot`) vs `--wall-block-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    prep_cpu = verify_prep.cpu_for(prg)
    energy_cpu = verify_shot_state.cpu_for(prg)

    # 1a) Foul wall duel (`26:$8AB0..$8B45`) + clearance recovery (`26:$8BE2`)
    wc_in: List[str] = []
    wc_want: List[Tuple[int, ...]] = []
    wc_rng = random.Random(0x8AB0C1)
    wc_cases = (
        # side, atk_id, atk_type, atk_stam, atk_lv, wall_type, wall_stam, wall_lv, r1, r2, style, rx, ry, rec_e2
        (0, 3, 2, 144, 4, 5, 200, 5, 20, 156, 0, 112, 96, 0x20),
        (11, 14, 2, 144, 4, 5, 200, 5, 20, 156, 0, 144, 128, 0x80),
        (0, 4, 2, 20, 254, 5, 200, 253, 1, 248, 0, 120, 120, 0x40),   # weak stam (<80) + lvl wrap 254/253
        (11, 16, 2, 320, 10, 6, 250, 12, 3, 200, 0, 108, 100, 0x11),   # first&3==3 -> slot0 alias + away charge
        (0, 9, 2, 300, 12, 5, 200, 10, 248, 250, 1, 130, 130, 0x7F),   # nonzero style forces result 0
    )
    extra_wc = [
        (
            wc_rng.choice((0, 11)),
            wc_rng.randint(1, 10) if i % 2 == 0 else wc_rng.randint(12, 21),
            wc_rng.randint(1, 30),
            wc_rng.choice((20, 79, 80, 300, 600)),
            wc_rng.randint(0, 30),
            wc_rng.randint(1, 30),
            wc_rng.choice((50, 200, 500)),
            wc_rng.randint(0, 30),
            wc_rng.randrange(256),
            wc_rng.randrange(256),
            wc_rng.choice((0, 0, 0, 2)),
            wc_rng.randint(96, 156),
            wc_rng.randint(96, 156),
            wc_rng.randrange(256),
        )
        for i in range(43)
    ]
    for side, atk_id, atype, astam, alv, wtype, wstam, wlv, r1, r2, style, rx, ry, rec_e2 in (*wc_cases, *extra_wc):
        if side == 0 and atk_id >= 11:
            atk_id = 1 + (atk_id % 10)
        elif side == 11 and atk_id < 12:
            atk_id = 12 + (atk_id % 10)

        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x612] = side, atk_id, style
        ram[0xE2], ram[0xE3] = r1, r2
        slot = 0 if (r1 & 3) == 3 else (r1 & 3)
        wall_id = (side ^ 11) + 3 + slot
        ba = 0x300 + 12 * atk_id
        bw = 0x300 + 12 * wall_id
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 0xFF, astam >> 8, alv
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 0xFF, wstam >> 8, wlv
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8AB0, 0xFD, cpu.UNUSED
        saw_8148 = False
        for _ in range(10_000):
            if cpu.pc == 0x8148:
                saw_8148 = True
            if cpu.pc == 0x8B1D:
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$8AB0 wall PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$8AB0 wall trace exceeded limit")
        if not saw_8148:
            raise RuntimeError("26:$8AB0 missed $8148 dispatch")
        res_code = 0 if style != 0 else int(mem[0x612])
        atk_stam_after = mem[ba + 1] | (mem[ba + 2] << 8)
        rem_pw = mem[0x61C] | (mem[0x61D] << 8)

        # Follow result_code -> DefenderRoute (0=continue_action, 1=recover_ball, 3=player_control, 4=defense_animation, 5=restart_decision)
        if res_code == 2:
            players = [(0, 0, True)] * 22
            same_cand = side + 6
            opp_cand = (side ^ 11) + 7
            players[same_cand] = (rx, ry, False)
            players[opp_cand] = (rx, ry, False)
            rec_out = verify_ball_recovery.original(
                prg, (rx, ry, atk_id, wall_id, rec_e2, 0, side, players, [])
            )
            route = 1  # DefenderRoute::recover_ball
            out_side = rec_out[3]
            out_owner = rec_out[2]
        elif res_code == 4:
            route = 5  # DefenderRoute::restart_decision
            out_side = side
            out_owner = atk_id
        elif res_code == 3:
            route = 4  # DefenderRoute::defense_animation (wall action=0)
            out_side = side
            out_owner = atk_id
        else:
            route = 0  # DefenderRoute::continue_action
            out_side = side
            out_owner = atk_id

        wc_in.append(
            f"wallclear {side} {atk_id} {atype} {astam} {alv} {wtype} {wstam} {wlv} "
            f"{r1} {r2} {style} {rx} {ry} 1 {rec_e2}\n"
        )
        wc_want.append((wall_id, atk_stam_after, res_code, rem_pw, route, out_side, out_owner))

    # 1b) Multi-blocker shot + field interruption + deflection recovery + keeper continuation (`blockshot`)
    cpu26 = MPU()
    cpu26.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
    cpu26.memory[0xA000:0xC000] = prg[27 * 8192 : 28 * 8192]
    cpu26.memory[0xC000:0xE000] = prg[30 * 8192 : 31 * 8192]
    cpu26.memory[0xE000:0x10000] = prg[31 * 8192 : 32 * 8192]
    k_range = int(cpu26.memory[0x853B])
    k_offset = int(cpu26.memory[0x8554])
    k_thresholds = tuple(int(cpu26.memory[0x86B9 + i]) for i in range(4))
    intervals = tuple(int(cpu26.memory[0x86B1 + i]) for i in range(8))

    bs_in: List[str] = []
    bs_want: List[Tuple[int, ...]] = []
    bs_specs = [
        # side, atype, astam, alv, asub, pw, nblk, dtype, dstam, dlv, dact, dsub, r1, r2, use_int, bx, by, ir1, use_rec, rec_e2, kact
        (0, 1, 400, 15, 0, 220, 0, 4, 200, 10, 0, 0, 40, 80, 0, 120, 120, 0, 0, 0, 0),
        (11, 2, 400, 15, 3, 180, 1, 4, 300, 20, 0, 0, 50, 90, 0, 120, 120, 0, 0, 0, 1),
        (0, 1, 500, 20, 0, 240, 2, 5, 250, 15, 0, 0, 30, 100, 0, 120, 120, 0, 0, 0, 0),
        (11, 3, 500, 20, 0, 40, 3, 6, 400, 30, 0, 0, 230, 240, 0, 112, 112, 0, 1, 0x20, 0),
        (11, 3, 500, 20, 0, 40, 2, 6, 400, 30, 0, 0, 230, 240, 0, 136, 116, 0, 1, 0x80, 0),
        (0, 1, 400, 10, 0, 90, 2, 5, 250, 25, 2, 0, 220, 230, 1, 140, 110, 15, 1, 0x30, 2),
        (11, 2, 400, 10, 0, 20, 2, 5, 250, 25, 1, 0, 240, 240, 1, 100, 120, 64, 0, 0, 0),
        (0, 4, 400, 18, 0, 150, 3, 4, 70, 18, 0, 0, 100, 120, 0, 120, 120, 0, 1, 0x55, 1),
    ]
    bs_rng = random.Random(0x834C8BE2)
    for _ in range(40):
        side = bs_rng.choice((0, 11))
        nblk = bs_rng.randint(0, 3)
        use_int = bs_rng.choice((0, 1)) if nblk > 0 else 0
        use_rec = bs_rng.choice((0, 1))
        dact = bs_rng.choice((0, 1, 2))
        bs_specs.append((
            side,
            bs_rng.randint(1, 10),
            400,
            bs_rng.randint(5, 30),
            bs_rng.choice((0, 3)),
            bs_rng.choice((20, 60, 110, 180, 240)),
            nblk,
            bs_rng.randint(1, 10),
            bs_rng.choice((40, 150, 350)),
            bs_rng.randint(5, 30),
            dact,
            0,
            bs_rng.randint(10, 245),  # keep < 255 / test critical range safely
            bs_rng.randint(10, 245),
            use_int,
            bs_rng.choice((0x48, 0x70, 0xB4)),
            bs_rng.choice((0x68, 0x80)),
            bs_rng.choice((15, 16, 63, 64)) if use_int else 0,
            use_rec,
            bs_rng.randrange(256),
            bs_rng.choice((0, 1, 2)),
        ))

    dc_cpu = MPU()
    for b, a in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
        dc_cpu.memory[a : a + 8192] = prg[b * 8192 : (b + 1) * 8192]

    for spec in bs_specs:
        (
            side, atype, astam, alv, asub, pw, nblk, dtype, dstam, dlv, dact, dsub,
            r1, r2, use_int, bx, by, ir1, use_rec, rec_e2, kact,
        ) = spec
        opp_first = 12 if side == 0 else 1
        atk_slot = 10 if side == 0 else 20
        rem_pw = pw
        res_code = 0  # Resolved no-defender default in resolve_prepared_field_handoff
        stopped = 0
        contacts_count = 0
        def_stams = [dstam, dstam, dstam]
        last_did = 0
        last_dact = 0
        inter_trig = 255
        fi_status = [0] * 22
        fi_kpen = [0, 0]

        for i in range(nblk):
            did = opp_first + i
            dr1 = ir1 if (use_int and i == 0) else r1
            # 1) Prep 28:$8224
            _, _, dbase, _, dcost = verify_prep.original(
                prep_cpu, (did, dtype, dlv, dact, 0, dsub),
                flags=dstam & 255, alternate_type=dstam >> 8,
            )
            # 2) Energy 26:$8FF3 (skip_home_side = True)
            energy_cpu.memory[0x34:0x36] = [0, 3]
            energy_cpu.memory[0x300:0x303] = [dtype, dstam & 255, dstam >> 8]
            energy_cpu.memory[0x43F:0x441] = [dcost & 255, dcost >> 8]
            for addr, val in ((0x5FB, side), (0x43B, 0), (0x43C, asub), (0x3A, 255)):
                energy_cpu.memory[addr] = val
            verify_shot_state.run(energy_cpu, 0x8FF3, carry=0)
            def_stams[i] = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
            weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0

            # 3) Contact 26:$834C..$837F
            dc_cpu.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
            dc_cpu.memory[0x43B], dc_cpu.memory[0x43D], dc_cpu.memory[0x442] = 0, dact, did
            dc_cpu.memory[0x32], dc_cpu.memory[0x33] = dbase & 255, dbase >> 8
            dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = rem_pw & 255, rem_pw >> 8
            dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = dr1, r2
            dc_cpu.memory[0x3A], dc_cpu.memory[0x43E], dc_cpu.memory[0x621] = weak << 7, dsub, 0
            dc_cpu.pc, dc_cpu.sp, dc_cpu.p = 0x834C, 0xFD, dc_cpu.UNUSED
            for _ in range(5000):
                if dc_cpu.pc == 0x837F:
                    break
                dc_cpu.step()
            else:
                raise RuntimeError(f"26:$834C comparison bound at ${dc_cpu.pc:04X}")
            step_code = int(dc_cpu.y)
            new_pw = int(dc_cpu.memory[0x61C]) | (int(dc_cpu.memory[0x61D]) << 8)
            rem_pw = new_pw
            res_code = step_code

            if use_int:
                iram = bytearray(2048)
                iram[0x22], iram[0x23], iram[0x24], iram[0x25] = 0, 7, 26, 27
                iram[0x612], iram[0x600], iram[0x442], iram[0x43D] = res_code, nblk, did, dact
                iram[0x5FB], iram[0x635], iram[0x637], iram[0xE2] = side, bx, by, dr1
                iram[0x307], iram[0x38B] = fi_kpen
                for pid in range(22):
                    iram[0x300 + 12 * pid + 10] = fi_status[pid]
                imem = ObservedCartridge(prg, bytes(iram), None, set())
                imem.registers[6:8] = [26, 27]
                imem.select = 7
                icpu = MPU(memory=imem)
                icpu.pc, icpu.sp, icpu.p = 0x8E33, 0xFD, icpu.UNUSED
                triggered = 0
                for _ in range(2000):
                    if icpu.pc == 0x8E6A:
                        triggered = 1
                    if icpu.pc == 0x8E6D:
                        res_code = int(imem[0x612])
                        fi_status = [int(imem[0x300 + 12 * pid + 10]) for pid in range(22)]
                        fi_kpen = [int(imem[0x307]), int(imem[0x38B])]
                        inter_trig = triggered
                        break
                    if icpu.pc < 0x8000:
                        raise RuntimeError(f"Unexpected 26:$8E33 PC ${icpu.pc:04X}")
                    icpu.step()
                else:
                    raise RuntimeError("26:$8E33 exceeded step limit")

            contacts_count += 1
            last_did = did
            last_dact = dact
            if res_code >= 2:
                stopped = 1
                break

        # Defender outcome (+ 26:$8BE2 loose-ball recovery on res_code == 2 when recovery given)
        rec_owner = 255
        if contacts_count == 0 or res_code < 2:
            route, out_side, out_owner = 0, side, atk_slot
        elif res_code == 2:
            if use_rec:
                players = [(0, 0, True)] * 22
                same_cand = side + 4
                opp_cand = (side ^ 11) + 5
                players[same_cand] = (bx, by, False)
                players[opp_cand] = (bx, by, False)
                rec_out = verify_ball_recovery.original(
                    prg, (bx, by, atk_slot, opp_first, rec_e2, 0, side, players, [])
                )
                route = 1  # DefenderRoute::recover_ball
                rec_owner = rec_out[2]
                out_owner = rec_out[2]
                out_side = rec_out[3]
            else:
                route, out_side, out_owner = 1, side, atk_slot
        elif res_code == 3:
            route = 3 if last_dact == 2 else 4
            out_side = (side ^ 11) if last_dact == 2 else side
            out_owner = last_did if last_dact == 2 else atk_slot
        else:
            route, out_side, out_owner = 5, side, atk_slot

        def0_stam = def_stams[0] if nblk > 0 else 0
        def1_stam = def_stams[1] if nblk > 1 else 0

        has_cont = 0
        kres = 255
        ev = 255
        if res_code < 2:
            has_cont = 1
            # 26:$8553..$856B with base = 48, eligible = 0 -> $8F1F compare + $855F thresholds
            kcpu = MPU()
            kcpu.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
            kcpu.memory[0xA000:0xC000] = prg[27 * 8192 : 28 * 8192]
            kcpu.memory[0xC000:0xE000] = prg[30 * 8192 : 31 * 8192]
            kcpu.memory[0xE000:0x10000] = prg[31 * 8192 : 32 * 8192]
            kcpu.memory[0x32], kcpu.memory[0x33] = 48, 0
            kcpu.memory[0xE2], kcpu.memory[0xE3] = r1, r2
            kcpu.memory[0x61C], kcpu.memory[0x61D] = rem_pw & 255, rem_pw >> 8
            kcpu.memory[0x3A], kcpu.memory[0x43E], kcpu.memory[0x621] = 0, 0, 0
            kcpu.memory[0x442] = side ^ 11
            kcpu.memory[0x853B] = k_range
            kcpu.memory[0x8554] = k_offset
            kcpu.memory[0x86B9:0x86BD] = k_thresholds
            kcpu.pc, kcpu.sp, kcpu.p, kcpu.a, kcpu.x = 0x8553, 0xFD, kcpu.UNUSED, 0, 0
            for _ in range(5000):
                if kcpu.pc == 0x856B:
                    break
                kcpu.step()
            else:
                raise RuntimeError(f"26:$8553 keeper compare bound at ${kcpu.pc:04X}")
            kres = int(kcpu.y)
            so = verify_shot_outcome.original(
                prg,
                (
                    kres, out_side, 9, 0, asub, kact, r1, r2, 99,
                    0, 0, 0, 0, 1, 2, out_owner, 0, 0, 0, 0, 0, *intervals,
                ),
            )
            ev = int(so[0])

        bs_in.append(
            "blockshot "
            + " ".join(
                map(
                    str,
                    (
                        side, atype, astam, alv, asub, pw, nblk, dtype, dstam, dlv,
                        dact, dsub, r1, r2, use_int, bx, by, ir1, use_rec, rec_e2, kact,
                    ),
                )
            )
            + "\n"
        )
        bs_want.append((
            contacts_count, res_code, rem_pw, stopped, inter_trig,
            route, out_side, out_owner, rec_owner,
            def0_stam, def1_stam, has_cont, kres, ev,
        ))

    p_wc = run_checked([proto_exe, "--wall-block-batch", pack_path], cwd=work, stdin_text="".join(wc_in))
    wc_got = [tuple(map(int, ln.split())) for ln in p_wc.stdout.splitlines() if ln.strip()]
    if wc_got != wc_want:
        for i, (w, g) in enumerate(zip(wc_want, wc_got)):
            if w != g:
                raise RuntimeError(f"wallclear case {i} ({wc_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_bs = run_checked([proto_exe, "--wall-block-batch", pack_path], cwd=work, stdin_text="".join(bs_in))
    bs_got = [tuple(map(int, ln.split())) for ln in p_bs.stdout.splitlines() if ln.strip()]
    if bs_got != bs_want:
        for i, (w, g) in enumerate(zip(bs_want, bs_got)):
            if w != g:
                raise RuntimeError(f"blockshot case {i} ({bs_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$8AB0+$8BE2 ({len(wc_want)} foul-wall clearances); "
        f"28:$8224->26:$8FF3/$834C/$8E33/$8BE2/$8553..$86AE ({len(bs_want)} 0..3 blocker+deflection+keeper chains) == C++"
    )


def verify_added_time_and_period_end_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify `26:$9095 -> 30:$D193..$D220` added-time, `<30` warning & non-cutoff
    (`attackclock` + `resume_session_attack_clock`), plus all 34 stages x 4 periods
    (`00:$8000` + `30:$D128` + `30:$D022` + `$CF4F`, `periodend`) vs `--added-time-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    LifecycleTrace = rom_deps["LifecycleTrace"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Attack-clock boundary via 26:$9095 -> 30:$D193..$D220
    ac_in: List[str] = []
    ac_want: List[Tuple[int, ...]] = []
    rng = random.Random(0xD19343)

    ac_cases = []
    for side in (0, 11):
        rems = (0, 1, 2, 29, 30, 31, 180, 449) if side == 0 else (15, 29, 30, 31, 180, 449)
        for rem in rems:
            for ex in (0, 1, 12, 30):
                for cursor, dact, uact in ((1, 0, 0), (1, 2, 0), (0, 0, 0), (0, 0, 2)):
                    fl = 0 if (rem + ex) % 2 == 0 else 128
                    sf = 0 if cursor else 64
                    bm = 0 if side == 0 else 5
                    r1 = 0 if (rem % 3 == 0) else 128
                    el = 0 if (ex % 2 == 0) else 5
                    ac_cases.append((side, rem, ex, fl, sf, bm, r1, el, (side ^ 11) + 2, cursor, dact, uact))
    for _ in range(32):
        side = rng.choice((0, 11))
        cursor = rng.choice((0, 1))
        rem = rng.choice((0, 1, 2, 15, 29, 30, 31, 285)) if side == 0 else rng.choice((15, 29, 30, 31, 285))
        ac_cases.append((
            side,
            rem,
            rng.choice((0, 1, 5, 12, 40)),
            rng.choice((0, 128)),
            rng.choice((0, 64, 192)),
            rng.choice((0, 1, 5, 128)),
            rng.choice((0, 127, 128, 255)),
            rng.choice((0, 1, 7)),
            (side ^ 11) + rng.randint(1, 10),
            cursor,
            rng.choice((0, 2)),
            rng.choice((0, 1, 2, 5)),
        ))

    for side, rem, ex, fl, sf, bm, r1, el, did, cursor, dact, uact in ac_cases:
        owner = side + 9
        eff_act = dact if cursor else uact
        raw = bytearray(2048)
        raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 26, 27
        raw[0x5FB], raw[0x441], raw[0x442], raw[0x43D] = side, owner, did, eff_act
        raw[0x5F7], raw[0x5F8], raw[0x5F9] = rem & 255, rem >> 8, ex
        raw[0x63E], raw[0x615], raw[0x62D] = fl, sf, bm
        raw[0xE2], raw[0x5FF] = r1, el
        raw[0x1FE], raw[0x1FF] = 255, 1
        mem = ObservedCartridge(prg, bytes(raw), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x9095, 0xFD, cpu.UNUSED | cpu.CARRY

        req_warn = 0
        cont = 0
        for _ in range(2000):
            if cpu.pc in (0xD21F, 0xD234, 0x0200):
                break
            if cpu.pc == 0xCBF1:
                if cpu.a == 0x32:
                    req_warn = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xCBB0:
                if cpu.a == 0x43:
                    cont = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc in (0xEF7F, 0xE233):
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xDA98:
                cont = 2
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$9095->30:$D193 PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$9095->30:$D193 exceeded step limit")

        phase_after = 4 if cont == 2 else (44 if cont == 1 else 45)
        resumed = 45 if phase_after == 44 else 0
        added_flag = 1 if cont == 1 else 0
        out_rem = mem[0x5F7] | (mem[0x5F8] << 8)
        out_ex = mem[0x5F9]
        out_el = mem[0x5FF]

        ac_in.append(f"attackclock {side} {rem} {ex} {fl} {sf} {bm} {r1} {el} {did} {cursor} {dact} {uact}\n")
        ac_want.append((phase_after, out_rem, out_ex, cont, added_flag, req_warn, resumed, out_el))

    p_ac = run_checked([proto_exe, "--added-time-batch", pack_path], cwd=work, stdin_text="".join(ac_in))
    ac_got = [tuple(map(int, ln.split())) for ln in p_ac.stdout.splitlines() if ln.strip()]
    if ac_got != ac_want:
        for i, (w, g) in enumerate(zip(ac_want, ac_got)):
            if w != g:
                raise RuntimeError(f"attackclock case {i} ({ac_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 2b) All 34 stages x 4 periods x tied/home/away + halftime/pre-ET stamina recovery (`30:$D022`)
    # Precompute ROM 30:$D022 recovered home stamina for initial=40, type=6, level=5 on period 0..3
    rec_stam_by_recidx = {}
    for period, rec_idx in ((1, 1), (2, 2)):
        sraw = bytearray(2048)
        sraw[0x22:0x26] = bytes([0, 7, 26, 27])
        sraw[0x27] = period
        sraw[0x1FE:0x200] = bytes([255, 1])
        for pid in range(11):
            b = 0x300 + 12 * pid
            sraw[b], sraw[b + 1], sraw[b + 2], sraw[b + 3] = (pid % 11) + 1, 40, 0, 5
        smem = ObservedCartridge(prg, bytes(sraw), None, set())
        smem.registers[6:8] = [26, 27]
        smem.select = 7
        scpu = MPU(memory=smem)
        scpu.pc, scpu.sp, scpu.p = 0xD022, 0xFD, scpu.UNUSED
        for _ in range(100_000):
            if scpu.pc == 0x0200:
                break
            scpu.step()
        else:
            raise RuntimeError("30:$D022 stamina trace exceeded limit")
        b5 = 0x300 + 12 * 5
        rec_stam_by_recidx[rec_idx] = smem[b5 + 1] | (smem[b5 + 2] << 8)
    rec_stam_by_recidx[0] = 40

    pe_in: List[str] = []
    pe_want: List[Tuple[int, ...]] = []
    # Trace all 34 stages across periods 0..3 with tie/win/loss scores and opening side
    for stage in range(34):
        opp_team = stage + 3
        for period in range(4):
            open_side = 0 if (stage + period) % 2 == 0 else 11
            scores = ((2, 1), (1, 2), (2, 2)) if (period in (1, 3) or stage % 5 == 0) else ((2, 2),)
            for home_g, away_g in scores:
                lraw = bytearray(2048)
                lraw[0x22], lraw[0x23], lraw[0x24], lraw[0x25] = 0, 7, 0, 2
                lraw[0x26], lraw[0x27], lraw[0x28], lraw[0x29] = stage, period, home_g, away_g
                lraw[0x2B], lraw[0x44F] = opp_team, open_side
                rng_b = 0x80 if (stage % 2) else 0x00
                lraw[0xE2] = rng_b
                lmem = PeriodCartridge(prg, bytes(lraw), None, set())
                lmem.select, lmem.registers[6:8] = 7, [0, 2]
                lcpu = MPU(memory=lmem)
                lcpu.pc, lcpu.sp, lcpu.p = 0x8000, 0x50, lcpu.UNUSED
                for _ in range(400):
                    boundary = (lmem.bank_at(lcpu.pc), lcpu.pc)
                    if boundary == (30, 0xD022):
                        next_period = int(lmem[0x27])
                        craw = bytearray(2048)
                        craw[0x22], craw[0x23], craw[0x24], craw[0x25] = 0, 7, 26, 27
                        craw[0x27], craw[0x2B], craw[0x44F] = next_period, opp_team, open_side
                        cmem = PeriodCartridge(prg, bytes(craw), None, set())
                        cmem.select, cmem.registers[6:8] = 7, [26, 27]
                        ccpu = MPU(memory=cmem)
                        ccpu.pc, ccpu.sp, ccpu.p = 0xD128, 0x50, ccpu.UNUSED
                        for _ in range(10_000):
                            if (cmem.bank_at(ccpu.pc), ccpu.pc) == (30, 0xDAC7):
                                next_clk = cmem[0x5F7] | (cmem[0x5F8] << 8)
                                next_side = int(cmem[0x5FB])
                                break
                            ccpu.step()
                        else:
                            raise RuntimeError("30:$D128 clock trace exceeded limit")
                        st_idx = 1 if next_period == 1 else (2 if next_period == 2 else 0)
                        pe_in.append(f"periodend {period} {home_g} {away_g} {stage} {opp_team} {open_side} {rng_b}\n")
                        pe_want.append((0, next_period, next_clk, next_side, st_idx, 255, next_clk, next_side, rec_stam_by_recidx[st_idx], 1))
                        break
                    if boundary == (0, 0x8017):
                        next_period = int(lmem[0x27])
                        if next_period == 4:
                            pe_in.append(f"periodend {period} {home_g} {away_g} {stage} {opp_team} {open_side} {rng_b}\n")
                            pe_want.append((1, 255, 0, 0, 0, 255, 0, 255, 0, 1))
                            break
                        craw = bytearray(2048)
                        craw[0x22], craw[0x23], craw[0x24], craw[0x25] = 0, 7, 26, 27
                        craw[0x27], craw[0x2B], craw[0x44F] = next_period, opp_team, open_side
                        cmem = PeriodCartridge(prg, bytes(craw), None, set())
                        cmem.select, cmem.registers[6:8] = 7, [26, 27]
                        ccpu = MPU(memory=cmem)
                        ccpu.pc, ccpu.sp, ccpu.p = 0xD128, 0x50, ccpu.UNUSED
                        for _ in range(10_000):
                            if (cmem.bank_at(ccpu.pc), ccpu.pc) == (30, 0xDAC7):
                                next_clk = cmem[0x5F7] | (cmem[0x5F8] << 8)
                                next_side = int(cmem[0x5FB])
                                break
                            ccpu.step()
                        else:
                            raise RuntimeError("30:$D128 clock trace exceeded limit")
                        pe_in.append(f"periodend {period} {home_g} {away_g} {stage} {opp_team} {open_side} {rng_b}\n")
                        pe_want.append((0, next_period, next_clk, next_side, 0, 255, next_clk, next_side, rec_stam_by_recidx[0], 1))
                        break
                    if boundary == (0, 0x8206):
                        pe_in.append(f"periodend {period} {home_g} {away_g} {stage} {opp_team} {open_side} {rng_b}\n")
                        pe_want.append((2, 255, 0, 0, 0, 0, 0, 255, 0, 1))
                        break
                    if boundary in ((0, 0x81E6), (0, 0x81D1)):
                        outcome = 1 if away_g > home_g else 2
                        pe_in.append(f"periodend {period} {home_g} {away_g} {stage} {opp_team} {open_side} {rng_b}\n")
                        pe_want.append((2, 255, 0, 0, 0, outcome, 0, 255, 0, 1))
                        break
                    lcpu.step()
                else:
                    raise RuntimeError(f"00:$8000 period dispatch bound at stage={stage} period={period} pc={lcpu.pc:04X}")

    p_pe = run_checked([proto_exe, "--added-time-batch", pack_path], cwd=work, stdin_text="".join(pe_in))
    pe_got = [tuple(map(int, ln.split())) for ln in p_pe.stdout.splitlines() if ln.strip()]
    if pe_got != pe_want:
        for i, (w, g) in enumerate(zip(pe_want, pe_got)):
            if w != g:
                raise RuntimeError(f"periodend case {i} ({pe_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$9095->30:$D193 ($CBF1/#$43/$DA98, {len(ac_want)} attack-clock traces); "
        f"00:$8000+30:$D128+$D022+$CF4F ({len(pe_want)} 34-stage period/ET/PK/stamina transitions) == C++"
    )


def verify_xp_progression_and_match_stats_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Execute live 6502 `01:$AFC2` (+ `00:$9DEE`, `$B9D3/$B9D6/$BA1C/$BA4C`,
    stage_base>>2 byte scaling & 65535 saturation) + `01:$B02E` level curve across
    ALL 34 stages, plus monotonic roster level-ups (`postlevels`) and stat invariants
    (`statsevents`) vs `--xp-stats-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    ref01 = ReferenceCartridge(prg)
    ref01.registers[6:8] = [0, 1]
    campaigns = []
    ref02 = ReferenceCartridge(prg)
    ref02.registers[6:8] = [0, 2]
    campaigns = [ref02[0xAA75 + s] for s in range(34)]
    thresholds = [ref01[0xBA90 + 2 * i] | (ref01[0xBA91 + 2 * i] << 8) for i in range(64)]

    def rom_b02e_level(xp_val: int) -> int:
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 0, 1
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [0, 1]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0xB02E, 0xFD, cpu.UNUSED
        cpu.y, cpu.x = xp_val & 0xFF, xp_val >> 8
        for _ in range(4000):
            if cpu.pc == 0x0200:
                return int(cpu.a)
            cpu.step()
        raise RuntimeError(f"01:$B02E bound for xp={xp_val}")

    # 3a) xpaward across ALL 34 stages x named types + generic gates + saturation
    xa_in: List[str] = []
    xa_want: List[Tuple[int, ...]] = []
    rng = random.Random(0xAFC2B02E)
    for stage in range(34):
        camp = campaigns[stage]
        # Test both named players (1..34) and generic gate (0, 35) across selectors 0..7 + saturation
        samples = [
            (1, stage % 8, 0, 0),
            (1 + (stage % 34), (stage + 3) % 8, 65520, 62),
            (34, 7, 65535, 63),
            (0, 2, 1200, 10),
            (35, 5, 1200, 10),
        ]
        for ptype, sel, init_xp, prev_lv in samples:
            if ptype == 0 or ptype >= 35:
                lv = rom_b02e_level(init_xp)
                xa_in.append(f"xpaward {camp} {stage} {ptype} {sel} {init_xp} {prev_lv}\n")
                xa_want.append((0, 255, 0, 0, init_xp, lv, 1 if lv != prev_lv else 0))
                continue

            raw = bytearray(2048)
            raw[0x22], raw[0x23], raw[0x24], raw[0x25] = 0, 7, 0, 1
            raw[0x2A], raw[0x26] = camp, stage
            for s in range(11):
                raw[0x454 + 2 * s] = init_xp & 0xFF
                raw[0x455 + 2 * s] = init_xp >> 8
            raw[0x1FE], raw[0x1FF] = 0xFF, 0x01
            mem = ObservedCartridge(prg, bytes(raw), None, set())
            mem.registers[6:8] = [0, 1]
            mem.select = 7
            cpu = MPU(memory=mem)
            cpu.pc, cpu.sp, cpu.p, cpu.a, cpu.x = 0xAFC2, 0xFD, cpu.UNUSED, ptype, sel
            for _ in range(5000):
                if cpu.pc == 0x0200:
                    break
                if cpu.pc < 0x8000:
                    raise RuntimeError(f"Unexpected 01:$AFC2 PC ${cpu.pc:04X}")
                cpu.step()
            else:
                raise RuntimeError(f"01:$AFC2 exceeded bound for stage={stage} ptype={ptype} sel={sel}")

            slot = int(mem[0xEB] & 0x0F)
            award = int(mem[0xED])
            new_total = mem[0x454 + 2 * slot] | (mem[0x455 + 2 * slot] << 8)
            sat = 1 if (init_xp + award > 65535) else 0
            lv = rom_b02e_level(new_total)
            xa_in.append(f"xpaward {camp} {stage} {ptype} {sel} {init_xp} {prev_lv}\n")
            xa_want.append((1, slot, award, sat, new_total, lv, 1 if lv != prev_lv else 0))

    p_xa = run_checked([proto_exe, "--xp-stats-batch", pack_path], cwd=work, stdin_text="".join(xa_in))
    xa_got = [tuple(map(int, ln.split())) for ln in p_xa.stdout.splitlines() if ln.strip()]
    if xa_got != xa_want:
        for i, (w, g) in enumerate(zip(xa_want, xa_got)):
            if w != g:
                raise RuntimeError(f"01:$AFC2+$B02E xpaward case {i} ({xa_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 3b) Post-match level promotion monotonicity across 34 stages (`01:$B02E` + generic skip)
    pl_in: List[str] = []
    pl_want: List[Tuple[int, ...]] = []
    for stage in range(34):
        camp = campaigns[stage]
        mapping_off = ref01[0xB9D3 + camp]
        xps = [rng.choice(thresholds[::5]) + rng.randint(0, 40) for _ in range(11)]
        ptypes = [((stage + i) % 34 + 1) if i != 9 else (0 if stage % 2 else 35) for i in range(11)]
        old_lvs = [rng.choice((0, 3, 25, 62)) for _ in range(11)]
        out_lvs = []
        ups = 0
        for ptype, old_lv in zip(ptypes, old_lvs):
            if ptype == 0 or ptype >= 35:
                out_lvs.append(old_lv)
                continue
            slot = ref01[0xB9D6 + mapping_off + ptype] & 0x0F
            comp_lv = rom_b02e_level(xps[slot]) if slot < 11 else old_lv
            if comp_lv > old_lv:
                out_lvs.append(comp_lv)
                ups += 1
            else:
                out_lvs.append(old_lv)
        row = [camp, stage]
        for pt, olv in zip(ptypes, old_lvs):
            row.extend((pt, olv))
        row.extend(xps)
        pl_in.append("postlevels " + " ".join(map(str, row)) + "\n")
        pl_want.append((*out_lvs, ups))

    p_pl = run_checked([proto_exe, "--xp-stats-batch", pack_path], cwd=work, stdin_text="".join(pl_in))
    pl_got = [tuple(map(int, ln.split())) for ln in p_pl.stdout.splitlines() if ln.strip()]
    if pl_got != pl_want:
        for i, (w, g) in enumerate(zip(pl_want, pl_got)):
            if w != g:
                raise RuntimeError(f"01:$B02E postlevels stage {i} mismatch: ROM={w} vs C++={g}")

    # 3c) Match stats accumulation consistency (possession half-up rounding & shot/goal rollup)
    se_cases = (
        (0, 0, 0, 0, 0, 0, 0, 0, 0),
        (5, 5, 3, 2, 1, 2, 1, 4, 3),
        (3, 1, 0, 1, 0, 1, 0, 0, 2),
        (1, 2, 4, 1, 3, 2, 5, 6, 1),
    )
    se_in: List[str] = []
    se_want: List[Tuple[int, ...]] = []
    for hp, ap, pc, pa, sot, g, ks, ic, sm in se_cases:
        tot = hp + ap
        h_pct = 50 if tot == 0 else (hp * 200 + tot) // (2 * tot)
        a_pct = 50 if tot == 0 else (ap * 200 + tot) // (2 * tot)
        se_in.append(f"statsevents {hp} {ap} {pc} {pa} {sot} {g} {ks} {ic} {sm}\n")
        se_want.append((h_pct, a_pct, pc + pa, pc, sot + g, sot + g, g, ks, ic, sm))

    p_se = run_checked([proto_exe, "--xp-stats-batch", pack_path], cwd=work, stdin_text="".join(se_in))
    se_got = [tuple(map(int, ln.split())) for ln in p_se.stdout.splitlines() if ln.strip()]
    if se_got != se_want:
        raise RuntimeError(f"Match stat rollup mismatch: want={se_want} vs got={se_got}")

    return (
        f"01:$AFC2+$9DEE+$B02E ({len(xa_want)} 34-stage XP rewards & saturation, "
        f"{len(pl_want)} monotonic post-match promotions, {len(se_want)} stat rollup checks) == C++"
    )


def verify_wall_added_time_and_xp_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 16 C++ foul-wall, blocker/deflection, added-time, period & XP/stat suites."""
    suites = (
        "foul-wall-session-tests",
        "boundary-foul-wall-content-tests",
        "prepared-defender-sequence-tests",
        "prepared-field-shot-tests",
        "staged-shot-tests",
        "attack-clock-tests",
        "field-interruption-tests",
        "classic-period-runtime-tests",
        "period-session-tests",
        "classic-period-owner-tests",
        "classic-agy-match-stats-tests",
        "classic-level-progression-tests",
        "classic-original-roster-progression-tests",
        "classic-progression-content-tests",
        "classic-result-tests",
        "observed-world-round-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ wall-block, added-time, period & XP/stat suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = args.rom if args.rom is not None else (analysis_dir / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack if args.pack is not None else (analysis_dir / "field-ai-pipe-20261204.cmjpack")

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "wall-block, added-time & XP/stats 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "foul-wall-session-tests")
        resolve_binary(args.build_dir, "attack-clock-tests")
        resolve_binary(args.build_dir, "classic-agy-match-stats-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except Exception as exc:
        print(f"SKIPPED: py65 unavailable ({exc}); skipping cleanly.")
        return 0

    import verify_ball_recovery
    import verify_field_defender_preparation
    import verify_shot_outcome
    import verify_shot_state
    from observe_classic_lifecycle_original import LifecycleTrace
    from reference_cartridge import ReferenceCartridge
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge
    from verify_action_strength import PAYLOAD_SHA256

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "LifecycleTrace": LifecycleTrace,
        "PeriodCartridge": PeriodCartridge,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_state": verify_shot_state,
        "verify_ball_recovery": verify_ball_recovery,
        "verify_shot_outcome": verify_shot_outcome,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_wall_time_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 foul-wall clearance ($8AB0+$8BE2) & multi-blocker deflection/keeper chains...")
        s1 = verify_wall_block_and_deflection_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 added-time/warning clock ($9095->$D193) & 34-stage period transitions ($D128/$D022)...")
        s2 = verify_added_time_and_period_end_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 34-stage XP awards ($AFC2->$9DEE), level progression ($B02E) & stats rollup...")
        s3 = verify_xp_progression_and_match_stats_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 16 C++ wall-block, added-time, period & XP/stat suites...")
        s4 = verify_wall_added_time_and_xp_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 wall-block, added-time & 34-stage XP/stats verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
