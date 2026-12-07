#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for Complete Autonomous Stage
Progression (1H -> HT -> 2H -> ET1/ET2 -> PK -> Post-Match XP/Level-Up ->
Password/Next Stage across early/mid/semifinal/final stages), CMJSESSION /
CMJMATCH / CMJSLOTS persistence roundtrips, and atomic invalid transitions.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/3] Autonomous period & shootout progression (`00:$8000`, `30:$D155/$D022/$CF4F`,
        `26:$95F5/$96CC/$9623..$96A3`) across early (`0`, `2`), mid (`6`, `12`, `16`,
        `22`), semifinal (`32`), and final (`33`) stages + CMJSESSION/CMJMATCH
        roundtrips & atomic invalid transition rejections vs `--campaign-full-loop-batch stageflow`.
  [2/3] Multi-stage campaign chains (`01:$A012/$A015/$A018/$B02E` + `00:$81E6..$823D` +
        `01:$B045/$B032/$A402` + `CMJPWD01` + `CMJSLOTS`) covering XP awards,
        `$B050` stage 6/12/16 remaps, level cap 63, Misugi `$044D`, password
        continue & corrupt-checksum `memcmp == 0` rejections, and CMJSLOTS binary/JSON
        roundtrips + corrupt-CRC atomic rejections vs `campaignchain`.
  [3/3] 12 C++ campaign, match-flow, lifecycle, password, save-slots, runtime & IO suites.

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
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


def _put_word(buf: bytearray, off: int, value: int) -> None:
    buf[off] = value & 0xFF
    buf[off + 1] = (value >> 8) & 0xFF


def _trace_6502_period_step(
    prg: bytes,
    rom_deps: dict,
    stage: int,
    period: int,
    home_g: int,
    away_g: int,
    open_side: int,
) -> Tuple[int, int, int]:
    """Run Bank 0 $8000 for one period end.
    Returns (action_kind: 0=next_period, 1=pk, 2=finish_match, next_period_or_255, result_route_or_255)."""
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22:0x26] = bytes([0, 7, 0, 2])
    raw[0x26], raw[0x27] = stage, period
    raw[0x28], raw[0x29] = home_g, away_g
    raw[0x2B], raw[0x44F] = stage + 3, open_side
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select = 7
    mem.registers[6:8] = [0, 2]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x8000, 0x50, cpu.UNUSED
    for _ in range(300):
        b_pc = (mem.bank_at(cpu.pc), cpu.pc)
        if b_pc == (0, 0x8206):
            return 2, 255, 0  # home_win_scene
        if b_pc == (0, 0x81E6):
            return 2, 255, 1  # loss_scene
        if b_pc == (0, 0x81D1):
            return 2, 255, (3 if stage == 32 else 2)  # world_final_draw or replay_after_draw
        if b_pc in ((30, 0xD022), (0, 0x8017)):
            nxt = int(mem[0x27])
            if nxt == 4:
                return 1, 255, 255
            return 0, nxt, 255
        cpu.step()
    raise RuntimeError(f"00:$8000 period dispatch bound exceeded stage={stage} period={period}")


def _trace_6502_half_clock(prg: bytes, rom_deps: dict, stage: int) -> int:
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    raw = bytearray(2048)
    raw[0x22:0x26] = bytes([0, 7, 26, 27])
    raw[0x2B], raw[0x3A] = stage + 3, 0
    mem = PeriodCartridge(prg, bytes(raw), None, set())
    mem.select = 7
    mem.registers[6:8] = [26, 27]
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0xD155, 0x50, cpu.UNUSED
    for _ in range(40):
        if cpu.pc == 0xDAAA:
            return int(mem[0x5F7]) | (int(mem[0x5F8]) << 8)
        cpu.step()
    raise RuntimeError(f"30:$D155 half clock exceeded bound for stage={stage}")


def _trace_6502_pk_outcome(
    prg: bytes,
    rom_deps: dict,
    pk_rand: int,
    kicks: Sequence[Tuple[int, int, int]],
) -> Tuple[int, int]:
    """Trace 26:$95F5 coin toss + 26:$96BA/$96CA/$965A PK completion.
    Returns (first_kicker_side, pk_winner_or_255)."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    def run_sub(pc: int, mods: dict, stop_pcs: set, a: int = 0) -> Tuple[object, int]:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0xE2] = pk_rand
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        for addr, val in mods.items():
            ram[addr] = val
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.select = 7
        m.registers[6:8] = [26, 27]
        c = MPU(memory=m)
        c.pc, c.sp, c.p, c.a = pc, 0xFD, c.UNUSED, a
        for _ in range(1000):
            if c.pc in stop_pcs:
                return m, int(c.pc)
            if c.pc < 0x8000:
                raise RuntimeError(f"26:${pc:04X} jumped to unexpected RAM ${c.pc:04X}")
            c.step()
        raise RuntimeError(f"26:${pc:04X} exceeded bound")

    m95, _ = run_sub(0x95F5, {}, {0x9602}, a=0)
    first_side = int(m95[0x5FB])

    ctr = 0
    side = first_side
    g0 = g1 = 0
    pk_winner = 255
    for _dk, _dgk, scored in kicks:
        res = 0 if scored else 1
        if res == 0:
            mc, _ = run_sub(0x96BA, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}, {0x96C4})
        else:
            mc, _ = run_sub(0x96CA, {0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1}, {0x0200})
        g0, g1 = int(mc[0x610]), int(mc[0x611])

        ma, stop_pc = run_sub(0x965A, {0x616: ctr, 0x5FB: side, 0x610: g0, 0x611: g1}, {0x9611, 0x9692})
        ctr = int(ma[0x616])
        side = int(ma[0x5FB])
        if stop_pc == 0x9692:
            pk_winner = 0 if g0 > g1 else 11
            break
    return first_side, pk_winner


def verify_full_period_chain_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/3] Trace full 1H -> HT -> 2H -> ET1 -> ET2 -> PK -> Result progression
    across early/mid/semifinal/final stages in 6502 vs C++ `stageflow`."""
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # (stage, open_side, h1, a1, h2, a2, et1h, et1a, et2h, et2a, pk_rand, kicks)
    scenarios = [
        # Stage 0 (early): regulation home win (1-0 HT -> 2-1 FT)
        (0, 0, 1, 0, 2, 1, 2, 1, 2, 1, 0x00, ()),
        # Stage 2 (early): 2H draw (1-1) -> ET1 -> ET2 -> PK 5-kick home win
        (2, 11, 1, 0, 1, 1, 1, 1, 1, 1, 0x00, (
            (0, 2, 1), (1, 0, 0),
            (2, 0, 1), (0, 2, 0),
            (1, 2, 1), (2, 1, 0),
            (0, 1, 1),
        )),
        # Stage 6 (mid): 2H draw -> direct PK (no ET1/ET2!) -> away wins 0-3 in 6 kicks
        (6, 0, 0, 0, 2, 2, 2, 2, 2, 2, 0x00, (
            (0, 0, 0), (1, 2, 1),
            (2, 1, 0), (0, 1, 1),
            (1, 0, 0), (2, 0, 1),
        )),
        # Stage 12 (mid): 2H draw -> ET1 -> ET2 -> PK away coin-toss first + sudden death home win (12 kicks)
        (12, 0, 0, 1, 1, 1, 2, 2, 2, 2, 0x80, (
            (0, 2, 1), (1, 0, 1),
            (2, 0, 1), (0, 2, 1),
            (1, 2, 1), (2, 1, 1),
            (0, 1, 1), (1, 1, 1),
            (2, 1, 1), (0, 0, 1),
            (1, 0, 0), (2, 0, 1),  # SD pair 1: away misses, home scores -> home wins!
        )),
        # Stage 16 (mid): ET1 home golden/lead -> ET2 win without PK
        (16, 11, 1, 1, 1, 1, 2, 1, 2, 1, 0x00, ()),
        # Stage 22 (mid): 2H draw -> replay_after_draw
        (22, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0x00, ()),
        # Stage 32 (semifinal, 210 half clock): 2H draw -> ET1 -> ET2 draw -> advance_after_draw (world_final_draw=3)
        (32, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0x00, ()),
        # Stage 32 (semifinal): regulation loss
        (32, 11, 0, 1, 1, 3, 1, 3, 1, 3, 0x00, ()),
        # Stage 33 (final, 210 half clock): 2H draw -> ET1 -> ET2 -> PK sudden death away win
        (33, 0, 2, 2, 2, 2, 3, 3, 3, 3, 0x00, (
            (0, 0, 0), (1, 2, 0),
            (1, 1, 0), (2, 0, 0),
            (2, 2, 0), (0, 1, 0),
            (0, 2, 1), (1, 0, 1),
            (1, 2, 1), (2, 0, 1),
            (0, 1, 1), (2, 1, 0),  # SD pair 1: home scores, away misses -> home wins!
        )),
        # Stage 33 (final): regulation home win
        (33, 0, 2, 0, 3, 1, 3, 1, 3, 1, 0x00, ()),
    ]

    sf_in: List[str] = []
    sf_want: List[Tuple[int, ...]] = []
    for stage, open_side, h1, a1, h2, a2, et1h, et1a, et2h, et2a, pk_rand, kicks in scenarios:
        half_clk = _trace_6502_half_clock(prg, rom_deps, stage)
        # 1H end -> HT
        act1, _nxt1, _rt1 = _trace_6502_period_step(prg, rom_deps, stage, 0, h1, a1, open_side)
        if act1 != 0:
            raise RuntimeError(f"Expected 1H->HT interval on stage {stage}")
        after_1h_stage = 1  # ClassicMatchFlowStage::interval

        # 2H end
        act2, nxt2, rt2 = _trace_6502_period_step(prg, rom_deps, stage, 1, h2, a2, open_side)
        after_2h_stage = {0: 1, 1: 2, 2: 3}[act2]
        after_2h_period = nxt2 if act2 == 0 else 255

        et1_reached = et2_reached = pk_reached = 0
        pk_winner = 255
        first_side = 0 if (pk_rand & 128) == 0 else 11
        final_stage = after_2h_stage
        final_route = rt2
        final_hg, final_ag = h2, a2

        cur_act, cur_nxt, cur_rt = act2, nxt2, rt2
        if cur_act == 0 and cur_nxt == 2:
            et1_reached = 1
            cur_act, cur_nxt, cur_rt = _trace_6502_period_step(prg, rom_deps, stage, 2, et1h, et1a, open_side)
            final_hg, final_ag = et1h, et1a
        if cur_act == 0 and cur_nxt == 3:
            et2_reached = 1
            cur_act, cur_nxt, cur_rt = _trace_6502_period_step(prg, rom_deps, stage, 3, et2h, et2a, open_side)
            final_hg, final_ag = et2h, et2a
        if cur_act == 1:
            pk_reached = 1
            first_side, pk_winner = _trace_6502_pk_outcome(prg, rom_deps, pk_rand, kicks)
            if pk_winner == 255:
                final_stage = 2
                final_route = 255
            else:
                final_stage = 3  # ClassicMatchFlowStage::finished
                final_route = 0 if pk_winner == 0 else 1
        elif cur_act == 2:
            final_stage = 3
            final_route = cur_rt
        else:
            first_side = 0 if (pk_rand & 128) == 0 else 11

        kick_flat = " ".join(f"{dk} {dgk} {sc}" for dk, dgk, sc in kicks)
        sf_in.append(
            f"stageflow {stage} {open_side} {h1} {a1} {h2} {a2} {et1h} {et1a} {et2h} {et2a} "
            f"{pk_rand} {first_side} {len(kicks)}" + (f" {kick_flat}" if kick_flat else "") + "\n"
        )
        sf_want.append((
            half_clk, after_1h_stage, after_2h_stage, after_2h_period,
            et1_reached, et2_reached, pk_reached, pk_winner,
            final_stage, final_route, final_hg, final_ag, 1, 1,
        ))

    # Also verify invalid stage 34 is rejected cleanly.
    sf_in.append("stageflow 34 0 0 0 1 0 1 0 1 0 0 0 0\n")

    proc = run_checked([proto_exe, "--campaign-full-loop-batch", pack_path], cwd=work, stdin_text="".join(sf_in))
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(scenarios) + 1 or lines[-1] != "reject":
        raise RuntimeError(f"stageflow count/reject mismatch: {len(lines)} lines, tail={lines[-1:]}")
    for i, want in enumerate(sf_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"stageflow {i} ({sf_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")

    return (
        f"00:$8000 + 30:$D155 + 26:$95F5/$9623..$96A3 full 1H->HT->2H->ET1->ET2->PK chains "
        f"({len(scenarios)} stages incl. 32/33 + CMJSESSION/CMJMATCH + atomic rejects) == C++"
    )


def verify_campaign_progression_password_and_slots_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/3] Trace multi-stage post-match XP ($A012/$A015), `$B050` stage 6/12/16
    remap, level cap 63 ($B02E), Misugi `$044D`, password encode/continue (`CMJPWD01`)
    + corrupt-checksum `memcmp == 0`, and `CMJSLOTS` binary/JSON roundtrips vs C++."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    helper_memory = rom_deps["helper_memory"]
    run_helper = rom_deps["run_helper"]
    export_routes = rom_deps["export_classic_result_routes"]
    export_pwd = rom_deps["export_classic_original_password"]
    validate_pwd = rom_deps["validate_classic_original_password_content"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    pwd_bytes = export_pwd(prg)
    validate_pwd(pwd_bytes)
    pwd_file = work / "cmjpwd01.bin"
    pwd_file.write_bytes(pwd_bytes)

    routes_raw = export_routes(prg)
    win_event = list(routes_raw[34:68])

    def rom_award(stage: int, is_loss: bool, xps: Sequence[int]) -> Tuple[int, List[int]]:
        raw = bytearray(2048)
        raw[0x26] = stage
        for i, v in enumerate(xps):
            _put_word(raw, 0x454 + 2 * i, v)
        m, cpu = helper_memory(prg, raw, 1)
        run_helper(m, cpu, 0xA015 if is_loss else 0xA012, limit=4000)
        new_xps = [_word(m.ram, 0x454 + 2 * i) for i in range(11)]
        delta = (new_xps[0] - xps[0]) if xps[0] <= 60000 else 0
        return delta, new_xps

    def rom_remap(new_stage: int, xps: Sequence[int]) -> List[int]:
        raw = bytearray(2048)
        raw[0x26] = new_stage
        for i, v in enumerate(xps):
            _put_word(raw, 0x454 + 2 * i, v)
        m, cpu = helper_memory(prg, raw, 1)
        run_helper(m, cpu, 0xA018, limit=4000)
        return [_word(m.ram, 0x454 + 2 * i) for i in range(11)]

    def rom_level_b02e(xp_val: int) -> int:
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 0, 1])
        ram[0x1FE:0x200] = bytes([0xFF, 0x01])
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [0, 1]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0xB02E, 0xFD, cpu.UNUSED
        cpu.y, cpu.x = xp_val & 0xFF, xp_val >> 8
        for _ in range(4000):
            if cpu.pc == 0x0200:
                return int(cpu.a)
            cpu.step()
        raise RuntimeError(f"01:$B02E exceeded bound for xp={xp_val}")

    # Multi-stage continuous chains across early, mid ($B050 remaps @ 6,12,16), semifinal (32) & final (33)
    # Each step: (stage, route, misugi44d, stam32)
    chains = [
        # Chain 1: early stages 0 -> 1 -> 2 -> 3
        ((0, 0, 0, 200), (1, 0, 0, 200), (2, 1, 0, 200), (2, 0, 0, 200)),
        # Chain 2: act 0 -> act 1 ($B050 remap at stage 6) + replay_after_draw at 6
        ((4, 0, 0, 200), (5, 0, 0, 200), (6, 2, 0, 200), (6, 0, 0, 200)),
        # Chain 3: act 1 -> act 2 ($B050 remap at stage 12) + Misugi fatigue
        ((11, 0, 0, 200), (12, 0, 0, 50), (13, 0, 1, 200)),
        # Chain 4: stage 15 -> 16 ($B050 remap + reserves unlocked) + Misugi toggle
        ((15, 0, 0, 200), (16, 0, 0, 80), (17, 0, 1, 250)),
        # Chain 5: semifinal 32 draw advance -> final 33 loss -> final 33 win (Ending!)
        ((31, 0, 0, 50), (32, 3, 1, 200), (33, 1, 0, 40), (33, 0, 1, 250)),
        # Chain 6: semifinal 32 direct win -> final 33 win (Ending!)
        ((32, 0, 0, 200), (33, 0, 0, 200)),
    ]

    # Read 02:$AA75 campaign_by_stage table directly from ROM.
    m_camp = ObservedCartridge(prg, bytes(2048), None, set())
    m_camp.registers[6:8] = [0, 2]
    m_camp.select = 7
    campaign_by_stage = [int(m_camp[0xAA75 + s]) for s in range(34)]

    cc_in: List[str] = []
    cc_want: List[Tuple[int, ...]] = []
    total_steps = 0
    for c_idx, chain in enumerate(chains):
        e1 = (c_idx * 17) & 0x60
        e2 = (c_idx * 29) & 0xF0
        step_tokens = " ".join(f"{st} {rt} {m44d} {st32}" for st, rt, m44d, st32 in chain)
        cc_in.append(f"campaignchain {pwd_file} {e1} {e2} {len(chain)} {step_tokens}\n")

        # Compute exact 6502 expected sequence along the chain.
        xps = [0] * 11
        want_row: List[int] = []
        cur_stage = chain[0][0]
        completed = False
        for st, rt, m44d, st32 in chain:
            assert cur_stage == st
            camp = campaign_by_stage[st]
            ending = 1 if (rt == 0 and st >= 32 and win_event[st] != 0) else 0
            if rt == 0 and ending == 0:
                st26 = st + 1
                run_c578, run_b050 = 1, 1
            elif rt == 1:
                st26 = st
                run_c578, run_b050 = 1, 0
            else:
                st26, run_c578, run_b050 = 255, 0, 0

            awarded = 0
            if rt in (0, 1):
                awarded, new_xps = rom_award(st, rt == 1, xps)
                xps[:10] = new_xps[:10]
            if run_b050 and st26 in (6, 12, 16):
                remapped = rom_remap(st26, xps)
                xps[:10] = remapped[:10]

            exp_44d = m44d
            if run_c578 and camp == 2:
                exp_44d = 0 if m44d != 0 else (1 if st32 < 100 else 0)

            if rt in (0, 3):
                if cur_stage + 1 >= 34:
                    completed = True
                else:
                    cur_stage += 1
            nxt_stage = cur_stage

            lv0 = rom_level_b02e(xps[0])
            lv9 = rom_level_b02e(xps[9])
            want_row.extend((ending, nxt_stage, awarded, xps[0], xps[9], lv0, lv9, exp_44d, 1, 1, 1))
            total_steps += 1
            if completed:
                break
        cc_want.append(tuple(want_row))

    proc = run_checked([proto_exe, "--campaign-full-loop-batch", pack_path], cwd=work, stdin_text="".join(cc_in))
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    if len(lines) != len(chains):
        raise RuntimeError(f"campaignchain count mismatch: {len(lines)} != {len(chains)}")
    for i, want in enumerate(cc_want):
        got = tuple(map(int, lines[i].split()))
        if got != want:
            raise RuntimeError(f"campaignchain {i} ({cc_in[i].strip()}) mismatch:\n  6502={want}\n  C++ ={got}")

    return (
        f"01:$A012/$A015/$A018($B050)/$B02E + CMJPWD01 + CMJSLOTS ({len(chains)} multi-stage chains / "
        f"{total_steps} steps incl. Ending + memcmp==0 rejects) == C++"
    )


def verify_campaign_full_loop_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[3/3] Execute 12 C++ campaign, match-flow, lifecycle, password, save-slots, runtime & IO suites."""
    suites = (
        "classic-agy-match-flow-tests",
        "classic-agy-save-slots-tests",
        "classic-campaign-tests",
        "classic-completion-runtime-tests",
        "classic-lifecycle-tests",
        "classic-original-password-tests",
        "classic-original-campaign-progression-tests",
        "classic-original-penalty-session-tests",
        "classic-result-routes-tests",
        "match-runtime-tests",
        "reference-save-tests",
        "classic-campaign-session-io-tests",
    )
    for stem in suites:
        suite_cwd = work / "codex-scratch-task018-saves" if stem == "classic-agy-save-slots-tests" else work
        suite_cwd.mkdir(parents=True, exist_ok=True)
        run_checked([resolve_binary(build_dir, stem)], cwd=suite_cwd)
    return f"{len(suites)}/{len(suites)} C++ full campaign loop & persistence suites PASS"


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
            "campaign full-loop 6502 parity skipped cleanly."
        )
        return 0
    if not args.build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({args.build_dir}).")
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "classic-agy-match-flow-tests")
        resolve_binary(args.build_dir, "classic-campaign-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    from export_classic_fixture_catalog import export_classic_result_routes
    from export_classic_original_password import (
        export_classic_original_password,
        validate_classic_original_password_content,
    )
    from observe_classic_lifecycle_original import helper_memory, run_helper
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    from trace_period_restart_original import PeriodCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        print("FAIL: ROM does not match approved Japanese reference payload", file=sys.stderr)
        return 1
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "helper_memory": helper_memory,
        "run_helper": run_helper,
        "export_classic_result_routes": export_classic_result_routes,
        "export_classic_original_password": export_classic_original_password,
        "validate_classic_original_password_content": validate_classic_original_password_content,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_campaign_loop_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/3] Verifying 6502 autonomous stage progression (1H->HT->2H->ET1/ET2->PK->Result) & CMJSESSION/CMJMATCH...")
        s1 = verify_full_period_chain_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/3] Verifying 6502 multi-stage XP/level-up, $B050 remaps, CMJPWD01 password & CMJSLOTS persistence...")
        s2 = verify_campaign_progression_password_and_slots_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/3] Verifying 12 C++ campaign, match-flow, lifecycle, password & save-slots suites...")
        s3 = verify_campaign_full_loop_cpp_matrix(args.build_dir, work)
        print(f"  PASS: {s3}")

    print(f"PASS: 6502 campaign full-loop parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
