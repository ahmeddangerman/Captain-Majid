#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 43):
Original PK kicker order cursor/stat-redraw, 10-slot selector & tie-breaks,
and full Goal-Foul / PK shootout duel pipeline.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Interactive PK order cursor & 24:$8C04 stat-actor redraw (`26:$973E..$9828`,
        `24:$8C04..$8C46`, `26:$96CC`), plus randomized 5-kicker permutations,
        10-slot selector & away reversal (`26:$9623`), physical pair index
        (`26:$9611`), and incoming-A opening branch (`26:$95F5`) vs
        `classic-penalty-order-tests --private-observations` and
        `--penalty-order-batch` (incl. duplicate/zero/OOB atomic rejections).
  [2/4] Randomized & boundary PK round continuation (`26:$965A`), goal-only credit
        (`26:$96BA/$96CA/$96CB`), early-clinch, sudden-death pair-complete tie-break,
        and independent byte score merge (`26:$96A3`) vs
        `classic-penalty-round-tests --private-observations` and
        `--penalty-round-batch`.
  [3/4] 6502 Bank 26/28/30 Goal-Foul / PK duel pipeline (`28:$84FF` choose,
        `26:$8F72` attack, `28:$828F` keeper, `26:$9529` compare) across randomized
        + boundary inputs vs `--goal-foul-batch`, plus `--replay-checkpoint-batch`
        `pkind=5` PK `CMJSESSION`/`CMJMATCH` order_menu->shootout determinism.
  [4/4] 7 C++ penalty order, round, launch, session, runtime & IO regression suites.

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


SUITE_NUMBER = 43
SUITE_NAME = "original_pk_order_cursor_and_runtime"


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


def _run_banked_sub(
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
    max_steps: int = 20000,
) -> Tuple[Any, Any]:
    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    ram = bytearray(2048)
    if ram_init:
        for addr, val in ram_init.items():
            ram[addr] = val & 0xFF
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = PeriodCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem.ram[0x22:0x26] = bytes([0, 7, bank6, bank7])
    mem.select = 7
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


def _trace_order_complete_26_97f9(prg: bytes, rom_deps: dict, selected5: Sequence[int]) -> Tuple[int, ...]:
    """Run Bank 26 $97F9 (`$96CC` kicker auto-completion) in py65."""
    ram_init: Dict[int, int] = {0x0430: 5}
    for idx, val in enumerate(selected5):
        ram_init[0x0431 + idx] = val
    # $97F9..$9827 fills 0431+5..0431+9 then jumps to $9827 / RTS or $C515
    mem, _ = _run_banked_sub(
        prg,
        rom_deps,
        bank6=26,
        bank7=27,
        entry=0x97F9,
        ram_init=ram_init,
        ignore_jsrs=(0xC515, 0xC52A, 0xC52D, 0xC530, 0x9828, 0x982C),
        stop_pcs=(0x0200, 0x981A, 0x9825, 0x96ED),
    )
    return tuple(int(mem[0x0431 + i]) for i in range(10))


def _trace_order_menu_step_26_973e(
    prg: bytes,
    rom_deps: dict,
    *,
    count: int,
    cursor: int,
    order: Sequence[int],
    pressed: int,
    actor441: int,
) -> Tuple[int, int, Tuple[int, ...], int, bool]:
    """Run one interactive button poll at 26:$973E..$9828 + 24:$8C04 stat-actor redraw."""
    ram_init: Dict[int, int] = {
        0x0430: count,
        0x0624: cursor,
        0x0441: actor441,
        0x001E: pressed,
    }
    for i, val in enumerate(order):
        ram_init[0x0431 + i] = val

    MPU = rom_deps["MPU"]
    PeriodCartridge = rom_deps["PeriodCartridge"]
    ram = bytearray(2048)
    for addr, val in ram_init.items():
        ram[addr] = val & 0xFF
    ram[0x1FE:0x200] = bytes([0xFF, 0x01])
    mem = PeriodCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [26, 27]
    mem.ram[0x22:0x26] = bytes([0, 7, 26, 27])
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x973E, 0xFD, cpu.UNUSED

    completed = False
    for _ in range(4000):
        if cpu.pc == 0x97F6 or cpu.pc == 0x9739:
            break
        if cpu.pc == 0x981A or cpu.pc == 0x9825 or cpu.pc == 0x96ED:
            completed = True
            break
        # Stub PPU/cursor draw calls while executing actual $986B -> 24:$8C04 logic
        if cpu.pc in (0x9828, 0x982C, 0xC515, 0xC52A):
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        if cpu.pc == 0x986B:
            # 26:$986B seeds $0441=1 and schedules Bank 24:$8C04 stat-actor redraw loop until $49==11.
            mem[0x0441] = 1
            for _round in range(12):
                mem24, _ = _run_banked_sub(
                    prg,
                    rom_deps,
                    bank6=24,
                    bank7=25,
                    entry=0x8C04,
                    ram_init={
                        0x0430: int(mem[0x0430]),
                        0x0441: int(mem[0x0441]),
                        0x3C: 2,
                        **{0x0431 + i: int(mem[0x0431 + i]) for i in range(10)},
                    },
                    ignore_jsrs=(0x8D1A, 0xC527, 0x8C55),
                    stop_pcs=(0x0200, 0x8C46),
                )
                mem[0x0441] = mem24[0x0441]
                if int(mem24[0x49]) >= 11:
                    break
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        cpu.step()
    else:
        raise RuntimeError(f"26:$973E exceeded bound at ${cpu.pc:04X}")

    out_count = int(mem[0x0430])
    out_cursor = int(mem[0x0624])
    out_order = tuple(int(mem[0x0431 + i]) for i in range(10))
    out_actor = int(mem[0x0441])
    return out_count, out_cursor, out_order, out_actor, completed


def verify_pk_order_cursor_and_selector_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[1/4] Verify 26:$973E..$9828 interactive order menu + 24:$8C04 stat redraw quirk,
    26:$96CC order completion, 26:$9623 10-slot selector, 26:$9611 pair index & 26:$95F5 opening."""
    pk_mod = rom_deps["pk_mod"]
    order_exe = resolve_binary(build_dir, "classic-penalty-order-tests")
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Interactive PK order cursor, B-undo, A-pick & 24:$8C04 trailing-ID actor quirk
    # Picking cursor=0 with [7,8,9,10] selects ID 1; 24:$8C04 skips 7..10 to 11 without overwriting -> $0441 == 7!
    c, cur, ord_arr, act, done = _trace_order_menu_step_26_973e(
        prg, rom_deps, count=4, cursor=0, order=[7, 8, 9, 10, 0, 0, 0, 0, 0, 0], pressed=128, actor441=5,
    )
    if (c, cur, ord_arr[:5], act, done) != (5, 0, (7, 8, 9, 10, 1), 7, False):
        raise RuntimeError(f"24:$8C04 trailing-skip actor quirk failed: {(c, cur, ord_arr[:5], act, done)}")
    # Picking cursor=2 from empty count=0 selects ID 3; ID 10 is unselected so $0441 == 11!
    c2, cur2, ord2, act2, done2 = _trace_order_menu_step_26_973e(
        prg, rom_deps, count=0, cursor=2, order=[0] * 10, pressed=128, actor441=5,
    )
    if (c2, cur2, ord2[0], act2, done2) != (1, 2, 3, 11, False):
        raise RuntimeError(f"26:$979A pick failed: {(c2, cur2, ord2[0], act2, done2)}")
    # Up/Down clamp & B-undo (unselected ID 10 remains, so B-undo redraw sets $0441 == 11)
    c3, cur3, ord3, act3, _ = _trace_order_menu_step_26_973e(
        prg, rom_deps, count=3, cursor=6, order=[1, 2, 3, 0, 0, 0, 0, 0, 0, 0], pressed=4, actor441=4,
    )
    if (c3, cur3) != (3, 6):  # clamped at 9 - count = 6!
        raise RuntimeError(f"26:$9746 cursor clamp failed: {(c3, cur3)}")
    c4, cur4, ord4, act4, _ = _trace_order_menu_step_26_973e(
        prg, rom_deps, count=3, cursor=6, order=[1, 2, 3, 0, 0, 0, 0, 0, 0, 0], pressed=64, actor441=4,
    )
    if (c4, cur4, act4) != (2, 6, 11):
        raise RuntimeError(f"26:$9777 B-undo failed: {(c4, cur4, act4)}")

    # 1b) Randomized 5-kicker permutations -> 26:$97F9/$96CC, 26:$9623, 26:$9611, 26:$95F5
    rng = random.Random(0x4396CC)
    orders_obs: List[Tuple[Tuple[int, ...], Tuple[int, ...]]] = []
    selectors_obs: List[Tuple[Tuple[int, ...], int, int, int]] = []
    pairs_obs: List[Tuple[int, int]] = []
    openings_obs: List[Tuple[int, int, int]] = []

    po_in: List[str] = []
    po_want: List[Tuple[int, ...]] = []

    for i in range(180):
        perm = rng.sample(range(1, 11), 5)
        full10 = _trace_order_complete_26_97f9(prg, rom_deps, perm)
        orders_obs.append((tuple(perm), full10))

        # 26:$9623 10-slot kicker selector & away reversal (round 0..255, side 0|11)
        rnd_idx = i if i < 26 else rng.randrange(256)
        side = 0 if (i & 1) == 0 else 11
        m23, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 26, 0x9623,
            {0x617: rnd_idx, 0x5FB: side, **{0x431 + k: full10[k] for k in range(10)}},
            stop_pcs={0x964A},
        )
        kicker = int(m23[0x441])
        selectors_obs.append((full10, rnd_idx, side, kicker))

        # 26:$9611 pair index (counter 0..255 >> 1)
        ctr = i if i < 30 else rng.randrange(256)
        m11, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 26, 0x9611, {0x616: ctr}, stop_pcs={0x961E, 0x9623},
        )
        pair = int(m11[0x617])
        pairs_obs.append((ctr, pair))

        # 26:$95F5 opening BIT $E2; BPL (preserves incoming A if E2 < 128, else 11)
        e2 = 127 if i == 0 else (128 if i == 1 else rng.randrange(256))
        inc_a = (0, 11, 37, 255)[i % 4]
        mem_o, cpu_o = _run_banked_sub(
            prg, rom_deps, bank6=26, bank7=27, entry=0x95F5,
            ram_init={0xE2: e2}, a=inc_a, stop_pcs=(0x9602,),
        )
        first_side = int(mem_o[0x5FB])
        openings_obs.append((e2, inc_a, first_side))

        po_in.append(" ".join(map(str, (*perm, ctr, rnd_idx, side, e2, inc_a))) + "\n")
        po_want.append((kicker, pair, first_side, *full10))

    # Atomic duplicate / zero / out-of-range rejections on --penalty-order-batch
    po_rejects = [
        "1 2 3 4 4 0 0 0 0 0\n",
        "0 2 3 4 5 0 0 0 0 0\n",
        "1 2 3 4 11 0 0 0 0 0\n",
        "1 2 3 4 5 0 0 1 0 0\n",
    ]
    p_po = run_checked([proto_exe, "--penalty-order-batch"], cwd=work, stdin_text="".join(po_in) + "".join(po_rejects))
    po_lines = [ln.strip() for ln in p_po.stdout.splitlines() if ln.strip()]
    if len(po_lines) != len(po_want) + len(po_rejects):
        raise RuntimeError(f"penalty-order-batch count mismatch: {len(po_lines)} != {len(po_want) + len(po_rejects)}")
    for i, want in enumerate(po_want):
        got = tuple(map(int, po_lines[i].split()))
        if got != want:
            raise RuntimeError(f"penalty-order-batch[{i}] mismatch: ROM={want} vs C++={got}")
    for j in range(len(po_rejects)):
        if po_lines[len(po_want) + j] != "reject":
            raise RuntimeError(f"penalty-order-batch reject[{j}] returned {po_lines[len(po_want) + j]!r}")

    # Feed exact ROM traces into classic-penalty-order-tests --private-observations
    obs_parts: List[str] = [str(len(orders_obs))]
    for perm, full10 in orders_obs:
        obs_parts.append(" ".join(map(str, (*perm, *full10))))
    obs_parts.append(str(len(selectors_obs)))
    for full10, rnd_idx, side, kicker in selectors_obs:
        obs_parts.append(" ".join(map(str, (*full10, rnd_idx, side, kicker))))
    obs_parts.append(str(len(pairs_obs)))
    for ctr, pair in pairs_obs:
        obs_parts.append(f"{ctr} {pair}")
    obs_parts.append(str(len(openings_obs)))
    for e2, inc_a, first_side in openings_obs:
        obs_parts.append(f"{e2} {inc_a} {first_side}")

    order_obs_path = work / "pk_order_obs.txt"
    order_obs_path.write_text("\n".join(obs_parts) + "\n", encoding="utf-8")
    run_checked([order_exe, "--private-observations", order_obs_path], cwd=work)

    total = 4 + len(po_want) + len(po_rejects)
    return (
        f"26:$973E/24:$8C04 order cursor & actor redraw (4); "
        f"26:$96CC/$9623/$9611/$95F5 ({len(po_want)} perms + {len(po_rejects)} rejects) == C++"
    ), total


def verify_pk_round_and_tiebreak_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[2/4] Verify randomized & boundary PK round continuation (26:$965A), credit
    (26:$96BA/$96CA/$96CB), and independent byte score merge (26:$96A3)."""
    pk_mod = rom_deps["pk_mod"]
    round_exe = resolve_binary(build_dir, "classic-penalty-round-tests")
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    rng = random.Random(0x43965A)
    decisions_obs: List[Tuple[int, ...]] = []
    tallies_obs: List[Tuple[int, ...]] = []
    merges_obs: List[Tuple[int, ...]] = []
    pr_in: List[str] = []
    pr_want: List[Tuple[int, ...]] = []

    # Boundary + randomized (ctr, side, g0, g1, res, m0, m1) cases
    cases: List[Tuple[int, int, int, int, int, int, int]] = [
        # Clinch boundaries in rounds 3..5, sudden death pair-complete, 255 byte wrap
        (5, 0, 3, 0, 1, 2, 2),
        (5, 11, 0, 3, 2, 1, 1),
        (6, 0, 3, 1, 0, 0, 0),
        (8, 11, 4, 3, 0, 255, 1),
        (9, 0, 4, 4, 0, 255, 255),
        (10, 0, 5, 4, 1, 3, 3),  # mid-SD pair (ctr 10->11) NEVER clinches!
        (11, 11, 5, 4, 1, 3, 3), # end of SD pair clinches!
        (19, 11, 9, 9, 0, 10, 10),
        (254, 0, 254, 254, 0, 1, 1),
    ]
    for _ in range(150):
        ctr = rng.randrange(0, 32)
        side = 0 if (ctr & 1) == 0 else 11
        g0 = rng.randrange(0, 12)
        g1 = rng.randrange(0, 12)
        res = rng.randrange(0, 3)
        m0 = rng.randrange(0, 256)
        m1 = rng.randrange(0, 256)
        cases.append((ctr, side, g0, g1, res, m0, m1))

    for ctr, side, g0, g1, res, m0, m1 in cases:
        # 26:$96BA / $96CA / $96CB tally credit
        entry_cred = 0x96BA if res == 0 else (0x96CA if res == 1 else 0x96CB)
        stops_cred = {0x96C4} if res == 0 else {0x0200}
        m_cred, _ = _run_banked_sub(
            prg, rom_deps, bank6=26, bank7=27, entry=entry_cred,
            ram_init={0x5FB: side, 0x612: res, 0x610: g0, 0x611: g1},
            stop_pcs=tuple(stops_cred),
        )
        g0_after, g1_after = int(m_cred[0x610]), int(m_cred[0x611])
        tallies_obs.append((ctr, side, res, g0, g1, g0_after, g1_after))

        # 26:$965A round continuation
        m_adv, cpu_adv = _run_banked_sub(
            prg, rom_deps, bank6=26, bank7=27, entry=0x965A,
            ram_init={0x616: ctr, 0x5FB: side, 0x610: g0_after, 0x611: g1_after},
            stop_pcs=(0x9611, 0x9692),
        )
        continues = 1 if cpu_adv.pc == 0x9611 else 0
        ctr_after = int(m_adv[0x616])
        side_after = int(m_adv[0x5FB])
        bound_3a = int(m_adv[0x3A])
        decisions_obs.append((ctr, side, g0_after, g1_after, ctr_after, side_after, bound_3a, continues))

        # 26:$9692 -> 26:$96A3 (X=0, X=1) independent byte merge
        m_mrg, _ = _run_banked_sub(
            prg, rom_deps, bank6=26, bank7=27, entry=0x9692,
            ram_init={0x28: m0, 0x29: m1, 0x610: g0_after, 0x611: g1_after},
            stop_pcs=(0x0200, 0x969B),
        )
        mg0, mg1 = int(m_mrg[0x28]), int(m_mrg[0x29])
        merges_obs.append((m0, m1, g0_after, g1_after, mg0, mg1))

        pr_in.append(f"{ctr} {side} {g0} {g1} {res} {m0} {m1}\n")
        pr_want.append((ctr_after, side_after, g0_after, g1_after, bound_3a, continues, mg0, mg1))

    p_pr = run_checked([proto_exe, "--penalty-round-batch"], cwd=work, stdin_text="".join(pr_in))
    pr_got = [tuple(map(int, ln.split())) for ln in p_pr.stdout.splitlines() if ln.strip()]
    if pr_got != pr_want:
        for i, (w, g) in enumerate(zip(pr_want, pr_got)):
            if w != g:
                raise RuntimeError(f"penalty-round-batch[{i}] mismatch: ROM={w} vs C++={g}")

    obs_parts: List[str] = [str(len(decisions_obs))]
    for row in decisions_obs:
        obs_parts.append(" ".join(map(str, row)))
    obs_parts.append(str(len(tallies_obs)))
    for row in tallies_obs:
        obs_parts.append(" ".join(map(str, row)))
    obs_parts.append(str(len(merges_obs)))
    for row in merges_obs:
        obs_parts.append(" ".join(map(str, row)))

    round_obs_path = work / "pk_round_obs.txt"
    round_obs_path.write_text("\n".join(obs_parts) + "\n", encoding="utf-8")
    run_checked([round_exe, "--private-observations", round_obs_path], cwd=work)

    return (
        f"26:$96BA/$965A/$96A3 PK round, SD tie-break & merge ({len(cases)} traces) == C++"
    ), len(cases)


def verify_goal_foul_and_pk_checkpoint_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    """[3/4] Verify 6502 Goal-Foul / PK Duel Pipeline (`28:$84FF` choose, `26:$8F72`
    attack, `28:$828F` keeper, `26:$9529` compare) vs `--goal-foul-batch`, plus
    `--replay-checkpoint-batch` `pkind=5` PK order_menu->shootout determinism."""
    pk_mod = rom_deps["pk_mod"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    rng = random.Random(0x439529)

    gf_in: List[str] = []
    gf_want: List[Tuple[int, ...]] = []

    # 3a) `choose`: 28:$84FF across both sides, human actions 7..9, randomized E2/E3
    choose_cases: List[Tuple[int, int, int, int]] = []
    for side in (0, 11):
        for h_act in (7, 8, 9):
            for _ in range(12):
                choose_cases.append((side, h_act, rng.randrange(256), rng.randrange(256)))
    for side, h_act, r1, r2 in choose_cases:
        m_act, _, _ = pk_mod._run_rom_sub(
            prg, rom_deps, 28, 0x84FF,
            {0x5FB: side, 0x43B: h_act, 0x43D: h_act},
            e2=r1, e3=r2,
        )
        gf_in.append(f"choose {side} {h_act} {r1} {r2}\n")
        gf_want.append((int(m_act[0x43B]), int(m_act[0x43D])))

    # 3b) `attack`: 26:$8F72 PK attacker prep + energy across varied types, levels & stamina
    atk_rows = []
    for side in (0, 11):
        for ptype in (1, 10, 17, 20, 32, 34):
            for act in (7, 8, 9):
                stam = rng.choice((0, 50, 100, 300, 600))
                lvl = rng.choice((0, 10, 25, 40))
                r1, r2 = rng.randrange(256), rng.randrange(256)
                pid = 3 if side == 0 else 14
                s_lo, s_hi = stam & 255, stam >> 8
                rec = 0x300 + 12 * pid
                m_a, _, _ = pk_mod._run_rom_sub(
                    prg, rom_deps, 26, 0x8F72,
                    {
                        0x5FB: side, 0x441: pid, 0x43B: act,
                        rec: ptype, rec + 1: s_lo, rec + 2: s_hi, rec + 3: lvl,
                    },
                    e2=r1, e3=r2,
                )
                # Note: goalfoul `attack` passes (side, id, type, flags, alt, level, act, r1, r2)
                gf_in.append(f"attack {side} {pid} {ptype} {s_lo} {s_hi} {lvl} {act} {r1} {r2}\n")
                out_stam = int(m_a[rec + 1]) | (int(m_a[rec + 2]) << 8)
                weak = 1 if (int(m_a[0x3A]) & 128) else 0
                pwr = int(m_a[0x61C]) | (int(m_a[0x61D]) << 8)
                sub = int(m_a[0x43C])
                atk_rows.append((out_stam, weak, pwr, sub))

    # Run goalfoul choose + attack, and verify compare separately with exact columns
    p_gf = run_checked([proto_exe, "--goal-foul-batch", pack_path], cwd=work, stdin_text="".join(gf_in))
    gf_lines = [tuple(map(int, ln.split())) for ln in p_gf.stdout.splitlines() if ln.strip()]
    if len(gf_lines) != len(choose_cases) + len(atk_rows):
        raise RuntimeError("goalfoul choose+attack count mismatch")
    for i, w in enumerate(gf_want):
        if gf_lines[i] != w:
            raise RuntimeError(f"goalfoul choose[{i}] mismatch: ROM={w} vs C++={gf_lines[i]}")
    for i, (out_stam, weak, pwr, sub) in enumerate(atk_rows):
        got = gf_lines[len(choose_cases) + i]
        if (got[7], got[9], got[12], got[13]) != (out_stam, weak, pwr, sub):
            raise RuntimeError(f"goalfoul attack[{i}] mismatch: ROM={(out_stam, weak, pwr, sub)} vs C++={got}")

    # 3c) `keeper` + `compare`: 28:$828F keeper prep + 26:$9529 compare across randomized rolls & post-bar edges
    kc_in: List[str] = []
    kc_want: List[Tuple[int, ...]] = []
    for stage in (0, 6, 14, 24, 33):
        for side in (0, 11):
            gk_id = side ^ 11
            for gkt in (1, 20, 33, 34, 38):
                for d_act in (7, 8, 9):
                    gkl = rng.choice((0, 8, 22, 30))
                    grec = 0x300 + 12 * gk_id
                    m_k, _, _ = pk_mod._run_rom_sub(
                        prg, rom_deps, 28, 0x828F,
                        {0x2B: stage + 3, 0x5FB: side, 0x43D: d_act, 0x43E: 0,
                         grec: gkt, grec + 1: 0, grec + 2: 0, grec + 3: gkl},
                    )
                    kbase = int(m_k[0x32]) | (int(m_k[0x33]) << 8)
                    keff = int(m_k[0x445])
                    kcost = int(m_k[0x43F]) | (int(m_k[0x440]) << 8)
                    kc_in.append(f"keeper {side} {gk_id} {gkt} 0 0 {gkl} {d_act}\n")
                    kc_want.append((kbase, keff, kcost))

    cmp_want: List[Tuple[int, ...]] = []
    for _ in range(60):
        apow = rng.randrange(20, 450)
        kp = rng.randrange(20, 256)
        side = rng.choice((0, 11))
        a_act = rng.choice((7, 8, 9))
        d_act = rng.choice((7, 8, 9))
        r1 = rng.choice((0, 15, 30, 31, 120, 205, 244, 255))
        r2 = rng.choice((0, 50, 199, 248, 255))
        ktm = rng.choice((0, 4, 8))
        kpn = rng.choice((0, 25, 79))
        rdist = rng.choice((0, 1, 2, 5))
        m_c, _, met_c = pk_mod._run_rom_sub(
            prg, rom_deps, 26, 0x9529,
            {0x5FB: side, 0x43B: a_act, 0x43D: d_act, 0x43E: 0,
             0x621: 5, 0x62B: rdist, 0x612: 254,
             0x32: kp & 255, 0x33: kp >> 8,
             0x61C: apow & 255, 0x61D: apow >> 8,
             (0x300 + 12 * (side ^ 11)) + 5: ktm,
             (0x300 + 12 * (side ^ 11)) + 7: kpn},
            e2=r1, e3=r2,
        )
        kc_in.append(f"compare {apow} {kp} {side} {a_act} {d_act} {r1} {r2} {ktm} {kpn} {rdist}\n")
        cmp_want.append((int(m_c[0x43E]), int(met_c["cmp_score"]), int(m_c[0x612])))

    p_kc = run_checked([proto_exe, "--goal-foul-batch", pack_path], cwd=work, stdin_text="".join(kc_in))
    kc_got = [tuple(map(int, ln.split())) for ln in p_kc.stdout.splitlines() if ln.strip()]
    n_k = len(kc_want)
    if len(kc_got) != n_k + len(cmp_want):
        raise RuntimeError("goalfoul keeper+compare count mismatch")
    for i, w in enumerate(kc_want):
        # keeper outputs (skill_sel, skill_idx, base_str, effect, cost)
        got = kc_got[i]
        if (got[2], got[3], got[4]) != w:
            raise RuntimeError(f"goalfoul keeper[{i}] mismatch: ROM={w} vs C++={got}")
    for i, w in enumerate(cmp_want):
        # compare outputs (keeper_power, strength, subtype, score, result, critical)
        got = kc_got[n_k + i]
        if (got[2], got[3], got[4]) != w:
            raise RuntimeError(f"goalfoul compare[{i}] mismatch: ROM={w} vs C++={got}")

    # 3d) `--oob-replay-batch` pkind=5 (PK order_menu -> shootout CMJMATCH/CMJSESSION determinism)
    rc_in = [
        f"replaydet {st} {0x4300 + st} 5 12 0 0\n"
        for st in (0, 6, 16, 22, 32, 33)
    ]
    p_rc = run_checked([proto_exe, "--oob-replay-batch", pack_path], cwd=work, stdin_text="".join(rc_in))
    rc_got = [tuple(map(int, ln.split())) for ln in p_rc.stdout.splitlines() if ln.strip()]
    if len(rc_got) != len(rc_in):
        raise RuntimeError("replaydet pkind=5 count mismatch")
    for i, g in enumerate(rc_got):
        if g[0] != 1 or g[1] != 1 or g[2] != 1 or g[3] != 1:
            raise RuntimeError(f"replaydet pkind=5[{i}] save/session determinism failed: {g}")

    total = len(choose_cases) + len(atk_rows) + len(kc_want) + len(cmp_want) + len(rc_got)
    return (
        f"28:$84FF/26:$8F72/28:$828F/$9529 goalfoul ({total - len(rc_got)}); "
        f"pkind=5 PK CMJSESSION/CMJMATCH determinism ({len(rc_got)}) == C++"
    ), total


def verify_pk_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> Tuple[str, int]:
    """[4/4] Run 7 compiled C++ penalty order, round, launch, session, runtime & IO suites."""
    suites = (
        "classic-penalty-order-tests",
        "classic-penalty-round-tests",
        "classic-penalty-launch-tests",
        "classic-penalty-session-tests",
        "classic-original-penalty-session-tests",
        "original-penalty-runtime-tests",
        "original-penalty-session-io-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ penalty order, round, session & runtime suites PASS", len(suites)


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
        return skipped_report("SKIPPED: --offline requested; original PK order cursor & runtime 6502 parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); PK order/runtime parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        resolve_binary(resolved_build, "captain-prototype")
        resolve_binary(resolved_build, "classic-penalty-order-tests")
        resolve_binary(resolved_build, "classic-penalty-round-tests")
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
    import check_pk_shootout_order_dive_and_sudden_death_original as pk_mod

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "PeriodCartridge": PeriodCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "pk_mod": pk_mod,
    }

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_pk_order_runtime_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_pk_order_cursor_and_selector_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "pk_order_cursor_and_selector", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_pk_round_and_tiebreak_6502(prg, rom_deps, resolved_build, work)
        checks.append({"id": "pk_round_and_tiebreak", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_goal_foul_and_pk_checkpoint_6502(prg, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "goal_foul_and_pk_checkpoint", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_pk_cpp_matrix(resolved_build, work)
        checks.append({"id": "cpp_pk_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 original PK order cursor, tie-break & shootout runtime parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 interactive PK order cursor, 24:$8C04 actor redraw & selector...",
                "[2/4] Verifying 6502 PK round continuation, sudden-death tie-breaks & score merge...",
                "[3/4] Verifying 6502 Goal-Foul/PK duel pipeline & pkind=5 CMJMATCH determinism...",
                "[4/4] Verifying 7 C++ penalty order, round, session & runtime suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
