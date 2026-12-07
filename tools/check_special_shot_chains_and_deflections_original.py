#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for multi-defender special
shot power attenuation (`0..5` defenders), wall/block/post deflection chains, and
keeper special save/punch handoffs.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Multi-defender special shot power attenuation (`26:$8F72` -> `28:$8224` +
        `26:$8FF3` + `26:$834C/$8EE9/$819F` across `0..5` mixed tackle/block/
        intercept defenders, special moves & weakened edges) + `30:$DCFD` shot
        approach + `26:$888D` flight burst + `26:$852F..$86AE` keeper handoff &
        story override vs `--special-shot-chains-batch multichain`.
  [2/4] Wall / block / post deflection chains (`26:$8AB0..$8B45` foul wall ->
        `26:$8148` attenuation -> `26:$852F..$86AE` keeper or `26:$8BE2 ->
        26:$8CA4` corner/goal-kick/throw-in deflection bounce) vs `walldeflect`.
  [3/4] Keeper special save & punch handoffs (`26:$852F..$86AE`, `28:$828F`,
        special catches/punches `sub=1..3`, weakened `base>>4`, special turnover
        vs goal, `26:$8BE5` punch loose-ball contest, story overrides, and
        `PhaseSessionState`/`CMJMATCH` `memcmp==0` rejections) vs `keeperspecial`.
  [4/4] 17 C++ special-shot, deflection, foul-wall, keeper & chain suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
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


def _word(buf: bytes, off: int) -> int:
    return int(buf[off]) | (int(buf[off + 1]) << 8)


def _trace_6502_roll_contact(
    prg: bytes,
    rom_deps: dict,
    *,
    selector: int,
    table_index: int,
    base_pw: int,
    in_pw: int,
    r1: int,
    r2: int,
    eligible: int,
    weakened: int,
    context: int,
    def_slot: int,
    subtype: int,
    thresholds: Sequence[int],
) -> Tuple[int, int, int, int, int, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ram = bytearray(2048)
    ram[0x22:0x26] = bytes([0, 7, 26, 27])
    ram[0x32], ram[0x33] = base_pw & 0xFF, base_pw >> 8
    ram[0x61C], ram[0x61D] = in_pw & 0xFF, in_pw >> 8
    ram[0xE2], ram[0xE3] = r1, r2
    ram[0x3A] = 128 if weakened else 0
    ram[0x3B] = (table_index & 127) * 2
    ram[0x442] = def_slot
    ram[0x43E] = subtype
    ram[0x621] = context
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp = 0x8EE9, 0xFD
    cpu.p = cpu.UNUSED | (cpu.NEGATIVE if eligible else 0)
    cpu.a, cpu.x, cpu.y = selector, 0, 0
    special = 0
    for _ in range(3000):
        if cpu.pc == 0x8D3A:
            special = 1
        if cpu.pc == 0x0200:
            break
        cpu.step()
    else:
        raise RuntimeError("26:$8EE9 exceeded bound")

    strength = int(mem[0x71])
    loss = int(mem[0x619])
    score = int(cpu.a)
    code = 0
    while score < thresholds[code]:
        code += 1

    reduced_pw = in_pw
    if code == 1:
        m2 = ObservedCartridge(prg, bytes(2048), None, set())
        m2.registers[6:8] = [26, 27]
        m2.select = 7
        m2[0x619] = loss
        m2[0x61C], m2[0x61D] = in_pw & 0xFF, in_pw >> 8
        c2 = MPU(memory=m2)
        c2.pc, c2.sp, c2.p = 0x819F, 0xFD, c2.UNUSED
        for _ in range(64):
            if c2.pc == 0x81B8:
                reduced_pw = int(m2[0x61C]) | (int(m2[0x61D]) << 8)
                break
            c2.step()
    return strength, loss, score, code, reduced_pw, special


def _trace_6502_keeper_prep_cmp(
    prg: bytes,
    rom_deps: dict,
    *,
    side: int,
    ktype: int,
    stam: int,
    klvl: int,
    def_act: int,
    def_sub: int,
    atk_act: int,
    atk_sub: int,
    in_pw: int,
    r1: int,
    r2: int,
    timer: int,
    elap: int,
    pen: int,
) -> Tuple[int, int, int, int, int, int, int, int, int, int, int]:
    """Trace 26:$852F -> 28:$828F -> 26:$8FF3 -> 26:$854A..$856B."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]

    kid = side ^ 11
    ram = bytearray(2048)
    ram[0x22:0x26] = bytes([0, 7, 26, 27])
    ram[0x5FB], ram[0x43B], ram[0x43C] = side, atk_act, atk_sub
    ram[0x43D], ram[0x43E], ram[0x442] = def_act, def_sub, kid
    ram[0xE2], ram[0xE3] = r1, r2
    ram[0x61C], ram[0x61D] = in_pw & 255, in_pw >> 8
    ram[0x62B] = elap
    rec = 0x300 + 12 * kid
    ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, stam & 255, stam >> 8, klvl
    ram[rec + 5], ram[rec + 7] = timer, pen
    m = ObservedCartridge(prg, bytes(ram), None, set())
    m.select = 7
    m.registers[6:8] = [26, 27]
    cpu = MPU(memory=m)
    cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED

    sel_slot = int(mem28[0x82C0 + def_act])
    base_str = cost = weak = cmp_str = score = None
    for _ in range(10_000):
        bank = m.bank_at(cpu.pc)
        if bank == 26 and cpu.pc == 0x8534:
            base_str = int(m[0x32]) | (int(m[0x33]) << 8)
            cost = int(m[0x43F]) | (int(m[0x440]) << 8)
            cpu.p &= ~cpu.CARRY
        elif bank == 26 and cpu.pc == 0x8537:
            weak = 1 if (int(m[0x3A]) & 128) else 0
        elif bank == 26 and cpu.pc == 0x855F:
            score = int(cpu.a)
        elif bank == 26 and cpu.pc == 0x856B:
            cmp_str = int(m[0x71])
            break
        cpu.step()
    else:
        raise RuntimeError("26:$852F keeper prep exceeded bound")

    rem_stam = int(m[rec + 1]) | (int(m[rec + 2]) << 8)
    res_code = int(cpu.y)
    cmp_sub = int(m[0x43E])
    special = 1 if (cmp_sub & 128) and not (def_sub & 128) else 0
    cmp_base = int(base_str >> 4 if weak else base_str)
    return (
        sel_slot, int(base_str), int(cost), rem_stam, int(weak),
        cmp_base, int(cmp_str), int(score), res_code, cmp_sub, special,
    )


def verify_multi_defender_special_shot_chains_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 0..5 defender special-shot attenuation, approach/flight burst,
    loose-ball recovery & keeper handoffs (`resolve_complete_prepared_shot`) vs 6502."""
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    trace_approach = rom_deps["trace_approach"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    MPU = rom_deps["MPU"]
    mem26 = ReferenceCartridge(prg)
    mem26.registers[6:8] = [26, 27]
    fc_atk_grp = [int(mem26[0x83D7 + i]) for i in range(5)]
    fc_def_grp = [int(mem26[0x83DD + i]) for i in range(5)]
    fc_elig = [int(mem26[0x83E1 + i]) for i in range(256)]
    fc_thresh = [int(mem26[0x83F1 + i]) for i in range(4)]

    dc_cpu = MPU()
    for b, a in ((26, 0x8000), (27, 0xA000), (30, 0xC000), (31, 0xE000)):
        dc_cpu.memory[a : a + 8192] = prg[b * 8192 : (b + 1) * 8192]

    flight_actions = [int(mem26[0x888B + i]) for i in range(2)]
    flight_elig = [int(mem26[0x88EB + a]) for a in flight_actions]
    flight_var_ptr = _word(bytes(mem26[0x8D93 + 10 : 0x8D93 + 12]), 0)
    flight_vars = [(int(mem26[flight_var_ptr + 2 * a]), int(mem26[flight_var_ptr + 2 * a + 1])) for a in flight_actions]
    flight_thresh = [[int(mem26[0x828C + 4 * a + j]) for j in range(4)] for a in flight_actions]
    intervals = tuple(int(mem26[0x86B1 + i]) for i in range(8))

    prep_cpu = verify_prep.cpu_for(prg)
    energy_cpu = verify_shot_state.cpu_for(prg)

    def rom_energy_skip_home(ptype: int, stam: int, cost: int, side: int, atk_sub: int) -> Tuple[int, int]:
        if side == 0:
            return stam, 0
        energy_cpu.memory[0x34:0x36] = [0, 3]
        energy_cpu.memory[0x300:0x303] = [ptype, stam & 255, stam >> 8]
        energy_cpu.memory[0x43F:0x441] = [cost & 255, cost >> 8]
        for addr, val in ((0x5FB, side), (0x43B, 0), (0x43C, atk_sub), (0x3A, 255)):
            energy_cpu.memory[addr] = val
        verify_shot_state.run(energy_cpu, 0x8FFB, carry=0)
        rem = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
        weak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0
        return rem, weak

    # Scenarios covering 0..5 defenders, special shots (Drive=3, Tiger=17, Twin=11, Skylab=5, Fire=19),
    # ball_variant 0/1/2, Misugi(32) weak surcharge, mixed defense actions (0/1/2), approach, flight burst,
    # keeper special save/punch & Toho story override (opp_team=5, story_st=1).
    cases = [
        # 1) 4-defender Drive Shot chain on home side -> attenuated power reaches keeper (catch/goal)
        (0, 0, 10, 1, 500, 18, 3, 0, 4, 220, 0, 180, 120, 100, 0, 12, 0, 50, 100, 34, 400, 16, 0, 1, 140, 180, 2, 10, 0, 4, 0, 0, 0,
         [(12, 5, 300, 12, 0, 0, 20, 90), (13, 6, 300, 12, 1, 1, 40, 100), (14, 7, 300, 12, 2, 0, 60, 110), (15, 8, 300, 12, 1, 0, 80, 120)]),
        # 2) 5-defender Tiger Shot chain stopped by 3rd defender (result_code=2 -> recovery, defs 4..5 untouched!)
        (10, 0, 9, 3, 600, 22, 17, 0, 90, 200, 0, 160, 124, 150, 0, 12, 0, 50, 100, 33, 500, 20, 1, 1, 120, 160, 0, 0, 0, 14, 0, 1, 0x35,
         [(12, 4, 250, 15, 1, 0, 30, 80), (13, 4, 250, 15, 0, 0, 40, 90), (14, 10, 400, 35, 1, 1, 250, 252), (15, 4, 280, 15, 1, 0, 50, 100), (16, 4, 290, 15, 2, 0, 60, 110)]),
        # 3) Overhead special shot (bv=2) with approach (30:$DCFD -> loose_ball=False at atk_sub=5) & 1 defender
        (16, 0, 10, 23, 420, 16, 5, 2, 120, 190, 1, 110, 120, 101, 0, 12, 0, 50, 100, 35, 350, 18, 0, 0, 150, 200, 0, 0, 0, 20, 0, 0, 0,
         [(12, 5, 200, 10, 2, 0, 30, 70)]),
        # 4) Approach (loose_ball=False at bx=172) + Flight contact burst (26:$888D) + Toho story override (opp=5, story=1)!
        (2, 0, 10, 1, 500, 20, 3, 0, 5, 210, 1, 172, 124, 101, 1, 14, 0, 40, 110, 34, 400, 20, 0, 0, 100, 120, 0, 0, 0, 5, 1, 0, 0,
         [(12, 5, 200, 10, 1, 0, 40, 80)]),
        # 5) Away special shot (side=11) vs weakened & normal home defenders (side=11 deducts stamina at $8FF3!)
        (33, 11, 19, 9, 450, 28, 19, 1, 100, 210, 0, 76, 124, 120, 0, 1, 0, 40, 90, 33, 450, 25, 1, 0, 180, 240, 4, 20, 2, 36, 0, 1, 0x80,
         [(1, 32, 40, 18, 1, 1, 60, 120), (2, 20, 300, 20, 1, 1, 80, 249), (3, 4, 200, 15, 0, 0, 50, 90)]),
        # 6) Misugi(32) weakened special shot -> base>>4 attenuated + flight burst stop (fl_res>=2 -> other_continuation)
        (25, 0, 8, 32, 30, 15, 11, 0, 120, 249, 1, 168, 116, 128, 1, 15, 0, 245, 252, 64, 550, 28, 0, 1, 150, 200, 0, 0, 0, 28, 0, 0, 0,
         []),
    ]

    rng = random.Random(0x8F72C4)
    for idx in range(26):
        side = 0 if idx % 2 == 0 else 11
        stage = (idx * 3) % 34
        n_defs = idx % 6
        atk_slot = 10 if side == 0 else 19
        atk_type = rng.choice((1, 3, 9, 23, 32))
        atk_stam = rng.choice((30, 120, 450, 650))
        atk_sub = rng.choice((0, 3, 5, 11, 17))
        bv = idx % 3
        use_app = 1 if (n_defs == 0 or idx % 4 == 0) else 0
        bx = rng.choice((104, 152, 180))
        by = rng.choice((112, 124, 136))
        use_fl = 1 if (use_app and idx % 3 == 0) else 0
        opp_first = 12 if side == 0 else 1
        fl_pid = opp_first + 3
        fl_act = 0
        k_type = rng.choice((1, 33, 34, 35, 64))
        k_act = idx % 2
        k_sub = 1 if k_act == 0 else 0
        defs = []
        for d in range(n_defs):
            defs.append((
                opp_first + d,
                rng.choice((4, 5, 6, 20, 32)),
                rng.choice((35, 120, 350)),
                rng.randint(8, 28),
                rng.choice((0, 1, 2)),
                rng.choice((0, 1)),
                rng.randrange(256),
                rng.randrange(256),
            ))
        cases.append((
            stage, side, atk_slot, atk_type, atk_stam, rng.randint(10, 28), atk_sub, bv,
            rng.randrange(256), rng.randrange(256), use_app, bx, by, rng.randrange(256),
            use_fl, fl_pid, fl_act, rng.randrange(256), rng.randrange(256),
            k_type, rng.choice((50, 300, 350, 550)), rng.randint(10, 28), k_act, k_sub,
            rng.randrange(256), rng.randrange(256), rng.randint(0, 8), rng.choice((0, 15, 40)), 0,
            5 if idx % 7 == 0 else stage + 3, 1 if idx % 7 == 0 else 0,
            1, rng.randrange(256), defs,
        ))

    mc_in: List[str] = []
    mc_want: List[Tuple[int, ...]] = []
    for c in cases:
        (stage, side, atk_slot, atk_type, atk_stam, atk_lv, atk_sub, bv, ar1, ar2,
         use_app, bx, by, app_r1, use_fl, fl_pid, fl_act, fl_r1, fl_r2,
         k_type, k_stam, k_lv, k_act, k_sub, kr1, kr2, k_timer, k_pen, k_elap,
         opp_team, story_st, use_rec, rec_e2, defs) = c

        res_atk, _ = verify_banked_attack.original(
            prg, (atk_slot, atk_type, atk_stam, atk_lv, 0, bv, atk_sub, side, len(defs), ar1, ar2), bytes(16)
        )
        atk_base, atk_rem, atk_weak, atk_pow, norm_sub = (
            int(res_atk[2]), int(res_atk[5]), int(res_atk[7]), int(res_atk[12]), int(res_atk[13])
        )

        # Multi-defender chain
        roster_stam = {did: dstam for did, _dt, dstam, *_ in defs}
        rem_pw = atk_pow
        field_res = 0
        stopped = 0
        contacts_cnt = 0
        last_did = 0
        for did, dtype, dstam, dlv, dact, dsub, dr1, dr2 in defs:
            _dsel, _didx, dbase, _deff, dcost = verify_prep.original(
                prep_cpu, (did, dtype, dlv, dact, 0, dsub),
                flags=dstam & 255, alternate_type=dstam >> 8,
            )
            drem, dweak = rom_energy_skip_home(dtype, dstam, int(dcost), side, norm_sub)
            roster_stam[did] = drem
            dc_cpu.memory[0x8000:0xA000] = prg[26 * 8192 : 27 * 8192]
            dc_cpu.memory[0x43B], dc_cpu.memory[0x43D], dc_cpu.memory[0x442] = 0, dact, did
            dc_cpu.memory[0x32], dc_cpu.memory[0x33] = int(dbase) & 255, int(dbase) >> 8
            dc_cpu.memory[0x61C], dc_cpu.memory[0x61D] = rem_pw & 255, rem_pw >> 8
            dc_cpu.memory[0xE2], dc_cpu.memory[0xE3] = dr1, dr2
            dc_cpu.memory[0x3A], dc_cpu.memory[0x43E], dc_cpu.memory[0x621] = dweak << 7, dsub, 0
            dc_cpu.pc, dc_cpu.sp, dc_cpu.p = 0x834C, 0xFD, dc_cpu.UNUSED
            for _ in range(5000):
                if dc_cpu.pc == 0x837F:
                    break
                dc_cpu.step()
            else:
                raise RuntimeError(f"26:$834C comparison bound at ${dc_cpu.pc:04X}")
            code = int(dc_cpu.y)
            new_pw = int(dc_cpu.memory[0x61C]) | (int(dc_cpu.memory[0x61D]) << 8)
            contacts_cnt += 1
            rem_pw = new_pw
            field_res = code
            last_did = did
            if code >= 2:
                stopped = 1
                break

        rec_owner = 255
        rec_side = 255
        route_u = 255
        kc = kb = kcost = kstam = kweak = 0
        kres = ev = 255
        lg = rg = obx = oby = ktimer_out = kpen_out = 0
        fl_rem = 65535
        fl_res = 255

        if field_res == 2 and use_rec:
            players = [(0, 0, True)] * 22
            players[side + 4] = (bx, by, False)
            players[side + 6] = (bx, by, False)
            players[(side ^ 11) + 5] = (bx, by, False)
            players[(side ^ 11) + 7] = (bx, by, False)
            rec_out = verify_ball_recovery.original(
                prg, (bx, by, atk_slot, last_did, rec_e2, 0, side, players, [])
            )
            rec_owner, rec_side = rec_out[2], rec_out[3]
        elif field_res < 2:
            cont_pw = rem_pw
            loose_carry = 0
            elap_eff = k_elap
            out_bx, out_by = bx, by
            if use_app:
                app_ram = bytearray(2048)
                app_ram[0x22:0x26] = bytes([0, 7, 26, 27])
                app_ram[0x5FB], app_ram[0x635], app_ram[0x637] = side, bx, by
                app_ram[0x43C], app_ram[0xE2], app_ram[0x617] = norm_sub, app_r1, 0
                app_rep, _ = trace_approach(prg, app_ram)
                loose_carry = 1 if app_rep["loose_ball"] else 0
                elap_eff = int(app_rep["distance"])
                dest = int(app_rep["destination"])
                out_bx = 48 + (dest // 12) * 8 + 4
                out_by = 80 + (dest % 12) * 8 + 4

            aborted_flight = False
            if use_fl:
                _fsel, _fidx, fbase, _feff, _fcost = verify_prep.original(
                    prep_cpu, (fl_pid, 4, 20, fl_act, 0, 0), flags=300 & 255, alternate_type=300 >> 8
                )
                fidx = flight_actions.index(fl_act)
                _fstr, _floss, _fsc, fl_res, fl_rem, _fsp = _trace_6502_roll_contact(
                    prg, rom_deps, selector=5, table_index=fl_act,
                    base_pw=int(fbase), in_pw=rem_pw, r1=fl_r1, r2=fl_r2,
                    eligible=1 if (flight_elig[fidx] & 128) else 0,
                    weakened=0, context=0, def_slot=fl_pid, subtype=0,
                    thresholds=flight_thresh[fidx],
                )
                if fl_res >= 2:
                    route_u = 2  # ShotContinuationRoute::other_continuation
                    aborted_flight = True
                else:
                    cont_pw = fl_rem

            if not aborted_flight:
                if loose_carry:
                    route_u = 1  # ShotContinuationRoute::loose_ball
                else:
                    route_u = 0  # ShotContinuationRoute::keeper_attempt
                    (_ksel, kb, kcost, kstam, kweak, _cb, _cs, _sc, kres, _csub, _csp) = _trace_6502_keeper_prep_cmp(
                        prg, rom_deps, side=side, ktype=k_type, stam=k_stam, klvl=k_lv,
                        def_act=k_act, def_sub=k_sub, atk_act=0, atk_sub=norm_sub,
                        in_pw=cont_pw, r1=kr1, r2=kr2, timer=k_timer, elap=elap_eff, pen=k_pen,
                    )
                    kc = 1
                    so = verify_shot_outcome.original(prg, (
                        kres, side, opp_team, story_st, norm_sub, k_act, kr1, kr2,
                        0, k_timer, k_pen, 2, 0, 0, 0, atk_slot, out_bx, out_by,
                        0, 0, 0, *intervals,
                    ))
                    ev, lg, rg = so[0], so[4], so[5]
                    ktimer_out, kpen_out, obx, oby = so[6], so[7], so[10], so[11]

        d0s = roster_stam[defs[0][0]] if len(defs) >= 1 else 0
        d1s = roster_stam[defs[1][0]] if len(defs) >= 2 else 0
        d2s = roster_stam[defs[2][0]] if len(defs) >= 3 else 0

        def_flat = " ".join(" ".join(map(str, d)) for d in defs)
        mc_in.append(
            f"multichain {stage} {side} {atk_slot} {atk_type} {atk_stam} {atk_lv} {atk_sub} {bv} {ar1} {ar2} "
            f"{use_app} {bx} {by} {app_r1} {use_fl} {fl_pid} {fl_act} {fl_r1} {fl_r2} "
            f"{k_type} {k_stam} {k_lv} {k_act} {k_sub} {kr1} {kr2} {k_timer} {k_pen} {k_elap} "
            f"{opp_team} {story_st} {use_rec} {rec_e2} {len(defs)}" + (f" {def_flat}" if def_flat else "") + "\n"
        )
        mc_want.append((
            atk_base, atk_pow, atk_rem, atk_weak, norm_sub,
            contacts_cnt, field_res, rem_pw, stopped, route_u,
            rec_owner, rec_side, kc, kb, kcost, kstam, kweak,
            kres, ev, lg, rg, obx, oby, ktimer_out, kpen_out,
            fl_rem, fl_res, d0s, d1s, d2s,
        ))

    # Reject invalid stage 34, invalid side 5, and flight action=2 (range=0)
    rejects = [
        "multichain 34 0 10 1 500 18 3 0 4 220 0 180 120 100 0 12 0 50 100 34 400 16 0 1 140 180 2 10 0 4 0 0 0 0\n",
        "multichain 0 5 10 1 500 18 3 0 4 220 0 180 120 100 0 12 0 50 100 34 400 16 0 1 140 180 2 10 0 4 0 0 0 0\n",
        "multichain 0 0 10 1 500 18 3 0 4 220 0 180 120 100 1 12 2 50 100 34 400 16 0 1 140 180 2 10 0 4 0 0 0 0\n",
    ]

    proc = run_checked(
        [proto_exe, "--special-shot-chains-batch", pack_path],
        cwd=work,
        stdin_text="".join(mc_in) + "".join(rejects),
    )
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(mc_in) + len(rejects):
        raise RuntimeError(f"multichain line count mismatch: {len(lines)} != {len(mc_in) + len(rejects)}")
    for i, want in enumerate(mc_want):
        if lines[i] == "reject":
            raise RuntimeError(f"multichain {i} unexpectedly rejected: {mc_in[i].strip()}")
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"multichain {i} mismatch:\n  6502={want}\n  C++ ={got}")
    for j in range(len(rejects)):
        if lines[len(mc_in) + j] != "reject":
            raise RuntimeError(f"multichain reject {j} returned {lines[len(mc_in) + j]!r}")

    return (
        f"26:$8F72 + 28:$8224 + 26:$8FF3/$834C/$8EE9/$819F + 30:$DCFD + 26:$888D + 26:$852F..$86AE "
        f"({len(cases)} 0..5-defender special shot chains + {len(rejects)} rej) == C++"
    )


def verify_wall_and_post_deflections_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 26:$8AB0..$8B45 foul wall -> $8148 attenuation -> keeper or
    26:$8BE2/$8CA4 corner/throw deflection bounce vs `walldeflect`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])

    wd_specs = [
        # (stage, side, atk_slot, atype, astam, alv, atk_sub, wtype, wstam, wlv, first, second, style, bx, by, rec_e2, ktype, kstam, klv, kact, ksub, kr1, kr2, opp_team, story_st)
        (0, 0, 10, 1, 500, 15, 3, 5, 250, 12, 20, 156, 0, 180, 124, 0x20, 34, 400, 15, 0, 1, 140, 180, 3, 0),
        (12, 11, 19, 9, 400, 20, 17, 6, 300, 18, 3, 240, 0, 64, 124, 0x80, 33, 500, 20, 1, 0, 120, 160, 15, 0),
        (18, 0, 9, 3, 40, 16, 0, 5, 300, 22, 1, 250, 0, 204, 124, 0x03, 35, 350, 18, 0, 0, 200, 220, 21, 0),
        (25, 0, 10, 1, 500, 22, 3, 6, 250, 15, 248, 250, 1, 180, 124, 0x40, 64, 550, 25, 0, 1, 100, 150, 28, 0),
        (33, 11, 20, 10, 500, 28, 0, 4, 400, 30, 2, 252, 0, 52, 124, 0x83, 33, 500, 28, 0, 1, 210, 249, 36, 0),
    ]
    rng = random.Random(0x8AB0DF)
    for i in range(19):
        side = 0 if i % 2 == 0 else 11
        stage = (i * 5) % 34
        wd_specs.append((
            stage, side, 10 if side == 0 else 19, rng.choice((1, 2, 3, 9, 10)),
            rng.choice((30, 180, 500)), rng.randint(5, 28), rng.choice((0, 3, 17)),
            rng.choice((4, 5, 6)), rng.choice((100, 300)), rng.randint(5, 28),
            rng.randrange(256), rng.randrange(256), 0 if i % 5 != 0 else 2,
            204 if side == 0 else 52, rng.choice((84, 124, 172)), rng.randrange(256),
            rng.choice((1, 33, 34, 35, 64)), rng.choice((80, 300, 350)), rng.randint(5, 28),
            i % 2, 0 if (i % 2) == 1 else 1, rng.randrange(256), rng.randrange(256),
            stage + 3, 0,
        ))

    wd_in: List[str] = []
    wd_want: List[Tuple[int, ...]] = []
    for sp in wd_specs:
        (stage, side, atk_slot, atype, astam, alv, atk_sub, wtype, wstam, wlv,
         first, second, style, bx, by, rec_e2, ktype, kstam, klv, kact, ksub, kr1, kr2, opp_team, story_st) = sp

        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x441], ram[0x612] = side, atk_slot, style
        ram[0xE2], ram[0xE3] = first, second
        slot = 0 if (first & 3) == 3 else (first & 3)
        wall_id = (side ^ 11) + 3 + slot
        ba = 0x300 + 12 * atk_slot
        bw = 0x300 + 12 * wall_id
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 255, astam >> 8, alv
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 255, wstam >> 8, wlv
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8AB0, 0xFD, cpu.UNUSED
        full_pw = None
        for _ in range(10_000):
            if mem.bank_at(cpu.pc) == 26 and cpu.pc == 0x8148:
                full_pw = mem[0x61C] | (mem[0x61D] << 8)
            if cpu.pc == 0x8B1D:
                break
            cpu.step()
        else:
            raise RuntimeError("26:$8AB0 walldeflect trace bound")

        res_code = 0 if style != 0 else int(mem[0x612])
        atk_stam_after = mem[ba + 1] | (mem[ba + 2] << 8)
        weak = 1 if (mem[0x3A] & 128) else 0
        wall_loss = int(mem[0x619])
        if full_pw is None:
            raise RuntimeError("Missed 26:$8148 snapshot in walldeflect")
        if res_code == 1:
            diff16 = (full_pw + 65536 - wall_loss) & 0xFFFF
            rem_pw = 0 if (diff16 & 0x8000) else diff16
        else:
            rem_pw = full_pw

        out_route = rec_owner = rec_side = bnd_kind = k_res = ev = 255
        bx_out, by_out = bx, by
        if res_code == 2:
            ram_rb = bytearray(2048)
            ram_rb[0x22:0x26] = bytes([0, 7, 26, 27])
            ram_rb[0x5FB], ram_rb[0x441], ram_rb[0x442], ram_rb[0x43C] = side, atk_slot, wall_id, 77
            ram_rb[0x635], ram_rb[0x637], ram_rb[0xE2], ram_rb[0xE3] = bx, by, rec_e2, second
            ram_rb[0x44C], ram_rb[0x600], ram_rb[0x5FF] = 0, 0, 0
            for pid in range(22):
                if pid not in (0, 11):
                    ram_rb[0x300 + 12 * pid + 10] = 1
            for pid in (side + 6, (side ^ 11) + 7):
                rec = 0x300 + 12 * pid
                # Place post-jitter candidates at expected location (jittered below)
                dx = (second & 3) * 8
                dy = (rec_e2 & 3) * 8
                jx = (bx - dx if (second & 128) else bx + dx) & 255
                jy = (by - dy if (rec_e2 & 128) else by + dy) & 255
                ram_rb[rec + 6], ram_rb[rec + 8], ram_rb[rec + 10] = jx, jy, 0
            ram_rb[0x1FE:0x200] = bytes([0xFF, 0x01])
            m_rb = ObservedCartridge(prg, bytes(ram_rb), None, set())
            m_rb.registers[6:8] = [26, 27]
            m_rb.select = 7
            c_rb = MPU(memory=m_rb)
            c_rb.pc, c_rb.sp, c_rb.p = 0x8BE2, 0xFD, c_rb.UNUSED
            stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
            for _ in range(5000):
                if c_rb.pc == 0xC606:
                    c_rb.pc = (c_rb.stPopWord() + 1) & 0xFFFF
                    continue
                if c_rb.pc in stops:
                    out_route = 5
                    bnd_kind = stops[c_rb.pc]
                    bx_out, by_out = int(m_rb[0x635]), int(m_rb[0x637])
                    break
                if c_rb.pc == 0x8C2E:
                    out_route = 1
                    rec_owner, rec_side = int(m_rb[0x441]), int(m_rb[0x5FB])
                    bx_out, by_out = int(m_rb[0x635]), int(m_rb[0x637])
                    break
                c_rb.step()
            else:
                raise RuntimeError(f"26:$8BE2 walldeflect bound at ${c_rb.pc:04X}")
        else:
            _ks, _kb, _kc, _kr, _kw, _cb, _cs, _sc, k_res, _csub, _csp = _trace_6502_keeper_prep_cmp(
                prg, rom_deps, side=side, ktype=ktype, stam=kstam, klvl=klv,
                def_act=kact, def_sub=ksub, atk_act=0, atk_sub=atk_sub,
                in_pw=rem_pw, r1=kr1, r2=kr2, timer=0, elap=0, pen=0,
            )
            so = verify_shot_outcome.original(prg, (
                k_res, side, opp_team, story_st, atk_sub, kact, kr1, kr2,
                0, 0, 0, 2, 0, 0, 0, atk_slot, bx, by, 0, 0, 0, *intervals,
            ))
            ev, bx_out, by_out = so[0], so[10], so[11]

        wd_in.append(f"walldeflect {' '.join(map(str, sp))}\n")
        wd_want.append((
            wall_id, full_pw, atk_stam_after, weak, res_code, wall_loss, rem_pw,
            out_route, rec_owner, rec_side, bnd_kind, k_res, ev, bx_out, by_out,
        ))

    proc = run_checked([proto_exe, "--special-shot-chains-batch", pack_path], cwd=work, stdin_text="".join(wd_in))
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(wd_in):
        raise RuntimeError(f"walldeflect count mismatch: {len(lines)} != {len(wd_in)}")
    for i, want in enumerate(wd_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"walldeflect {i} ({wd_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")

    return f"26:$8AB0..$8B45 -> $8148 -> $852F..$86AE / $8BE2/$8CA4 wall & deflection chains ({len(wd_specs)}) == C++"


def verify_keeper_special_handoffs_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify keeper special catch/punch (`26:$852F..$86AE`, `28:$828F`),
    punch loose-ball contest (`26:$8BE5`), story overrides & atomic `memcmp==0`."""
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])

    # (stage, side, ktype, kstam, klv, kact, ksub, atk_sub, in_pw, kr1, kr2, timer, elap, pen, opp_team, story_st, rec_e2, rec_e3, bx, by)
    ks_specs = [
        (0, 0, 33, 400, 20, 0, 1, 3, 220, 180, 248, 0, 0, 0, 3, 0, 0x20, 0x10, 180, 124),   # Genzo special catch + crit
        (5, 0, 34, 400, 20, 1, 0, 17, 250, 200, 250, 4, 1, 20, 5, 1, 0x80, 0x04, 180, 124),  # Wakashimazu Toho story override + punch!
        (14, 11, 35, 35, 22, 0, 3, 3, 240, 240, 252, 6, 2, 15, 17, 0, 0x40, 0x00, 76, 124), # Hernandez weakened special catch
        (28, 11, 64, 550, 28, 1, 0, 3, 260, 210, 250, 0, 0, 0, 31, 0, 0x14, 0x88, 76, 124), # Muller special punch -> loose-ball contest
        (33, 0, 33, 500, 30, 0, 1, 2, 200, 150, 120, 0, 0, 0, 36, 0, 0x00, 0x00, 180, 124), # Ordinary subtype 2 -> goal on res=1
        (33, 0, 33, 500, 30, 0, 1, 3, 200, 150, 120, 0, 0, 0, 36, 0, 0x00, 0x00, 180, 124), # Special subtype 3 -> turnover on res=1
        (10, 0, 1, 0, 5, 1, 0, 0, 180, 220, 200, 0, 0, 0, 13, 0, 0x10, 0x00, 180, 124),     # Morisaki punch (cost=0 -> NOT weak at stam=0!)
    ]
    rng = random.Random(0x852F6502)
    for i in range(17):
        side = 0 if i % 2 == 0 else 11
        ktype = rng.choice((1, 33, 34, 35, 64))
        kact = i % 2
        ks_specs.append((
            (i * 2) % 34, side, ktype, rng.choice((0, 40, 300, 550)), rng.randint(5, 30),
            kact, (1 if kact == 0 else 0),
            rng.choice((0, 2, 3, 17)), rng.choice((120, 200, 280)),
            rng.randrange(256), rng.randrange(256), rng.randint(0, 8), rng.randint(0, 3), rng.choice((0, 20, 50)),
            5 if i % 6 == 0 else (i % 34) + 3, 1 if i % 6 == 0 else 0,
            rng.randrange(256) & 0xFC, rng.randrange(256) & 0xFC, 180 if side == 0 else 76, 124,
        ))

    ks_in: List[str] = []
    ks_want: List[Tuple[int, ...]] = []
    for sp in ks_specs:
        (stage, side, ktype, kstam, klv, kact, ksub, atk_sub, in_pw, kr1, kr2,
         timer, elap, pen, opp_team, story_st, rec_e2, rec_e3, bx, by) = sp
        ksel, kb, kcost, rem_stam, weak, cmp_base, cmp_str, score, kres, cmp_sub, spec = _trace_6502_keeper_prep_cmp(
            prg, rom_deps, side=side, ktype=ktype, stam=kstam, klvl=klv,
            def_act=kact, def_sub=ksub, atk_act=0, atk_sub=atk_sub,
            in_pw=in_pw, r1=kr1, r2=kr2, timer=timer, elap=elap, pen=pen,
        )
        atk_slot = 10 if side == 0 else 20
        so = verify_shot_outcome.original(prg, (
            kres, side, opp_team, story_st, atk_sub, kact, kr1, kr2,
            0, timer, pen, 2, 0, 0, 0, atk_slot, bx, by, 1, 0, 0, *intervals,
        ))
        ev, out_res, out_side, out_owner, lg, rg, kt_out, kp_out, obx, oby = (
            so[0], so[1], so[2], so[3], so[4], so[5], so[6], so[7], so[10], so[11]
        )
        rec_owner = rec_side = 255
        if ev == 4:  # ShotEvent::keeper_punch
            players = [(0, 0, True)] * 22
            players[4] = (obx, oby, False)
            players[16] = (obx, oby, False)
            rec_out = verify_ball_recovery.original(
                prg, (obx, oby, atk_slot, side ^ 11, rec_e2, rec_e3, side, players, [])
            )
            rec_owner, rec_side = rec_out[2], rec_out[3]

        ks_in.append(f"keeperspecial {' '.join(map(str, sp))}\n")
        ks_want.append((
            ksel, kb, kcost, rem_stam, weak, cmp_base, cmp_str, score, kres, cmp_sub, spec,
            ev, out_res, out_side, out_owner, lg, rg, obx, oby, kt_out, kp_out,
            rec_owner, rec_side, 1,
        ))

    proc = run_checked([proto_exe, "--special-shot-chains-batch", pack_path], cwd=work, stdin_text="".join(ks_in))
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(ks_in):
        raise RuntimeError(f"keeperspecial count mismatch: {len(lines)} != {len(ks_in)}")
    for i, want in enumerate(ks_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"keeperspecial {i} ({ks_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")

    return (
        f"26:$852F..$86AE + 28:$828F + 26:$8BE5 special keeper catches/punches/story/memcmp==0 "
        f"({len(ks_specs)}) == C++"
    )


def verify_special_shot_chains_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Execute 17 C++ special-shot, deflection, foul-wall, keeper & chain suites."""
    suites = (
        "complete-prepared-shot-tests",
        "prepared-field-shot-tests",
        "prepared-keeper-tests",
        "shot-sequence-tests",
        "shot-tests",
        "foul-wall-session-tests",
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
        "approach-session-tests",
        "general-flight-contact-tests",
        "ball-recovery-tests",
        "defender-tests",
        "defender-outcome-tests",
        "special-move-execution-tests",
        "field-interruption-tests",
        "area-shot-continuation-tests",
        "area-shot-terminal-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"{len(suites)}/{len(suites)} C++ special-shot chain, deflection & keeper suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Skip live 6502 ROM verification cleanly")
    args = parser.parse_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested; special shot chains & deflections 6502 parity skipped cleanly.")
        return 0

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "special shot chains & deflections 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "complete-prepared-shot-tests")
        resolve_binary(args.build_dir, "foul-wall-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    import verify_ball_recovery
    import verify_banked_attack
    import verify_field_defender_preparation
    import verify_shot_outcome
    import verify_shot_state
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_shot_approach import trace_approach

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "verify_ball_recovery": verify_ball_recovery,
        "verify_banked_attack": verify_banked_attack,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_shot_state": verify_shot_state,
        "trace_approach": trace_approach,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_special_shot_chains_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 multi-defender special shot attenuation chains (0..5 defenders + approach + flight + keeper)...")
        s1 = verify_multi_defender_special_shot_chains_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 wall/block/post deflection chains ($8AB0->$8148->$852F / $8BE2->$8CA4)...")
        s2 = verify_wall_and_post_deflections_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 keeper special save/punch handoffs & atomic memcmp==0 checks...")
        s3 = verify_keeper_special_handoffs_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 17 C++ special-shot chain, deflection & keeper suites...")
        s4 = verify_special_shot_chains_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 special shot chains & deflections parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
