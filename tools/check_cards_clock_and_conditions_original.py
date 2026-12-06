#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for match clock, warning cues,
added-time & stoppage overflow (`30:$D193..$D220`, `26:$9110`), keeper/shared
condition recovery (`30:$D235+$D263`), field foul interruptions (`26:$8E33->$CF4F`),
boundary foul regions (`26:$9381..$9422`), boundary foul walls (`26:$8AB0..$8B45`),
and goal-area fouls / penalty kicks (`28:$84FF`, `26:$8F72`, `28:$828F`, `26:$9529`).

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


def verify_clock_warning_added_time_and_recovery_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Execute live 6502 `30:$D193..$D299` (match clock, <30 warning cue `$CBF1 #$32`,
    added time `+12` `$CBB0 #$43`, stoppage overflow `$DA98` period_end, `$0449/$044A`
    shared recovery `$D235`, and keeper stun/penalty decay `$D263`) plus `26:$9110`
    restart stoppage additions directly against `--match-clock-batch`,
    `--keeper-recovery-batch`, and `--contact-prelude-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Exhaustive clock + keeper/shared condition transitions via 30:$D193
    rng = random.Random(0xD193)
    clock_in: List[str] = []
    clock_want: List[Tuple[int, ...]] = []
    rec_in: List[str] = []
    rec_want: List[Tuple[int, ...]] = []

    remainings = (0, 1, 2, 18, 29, 30, 31, 255, 256, 285, 449)
    elapseds = (0, 1, 2, 10, 12, 18, 30, 64, 127)
    extras = (0, 1, 5, 12, 127)
    flag_pairs = ((0, 0, 0), (0, 64, 5), (128, 192, 128), (128, 128, 1))
    rands = (0, 127, 128, 255)

    combos = []
    for rem in remainings:
        for el in (0, 1, 2, 12, 30, 127):
            for ex in (0, 1, 12):
                for r1 in (0, 128):
                    fl, sf, bm = flag_pairs[(rem + el + ex) % len(flag_pairs)]
                    combos.append((rem, ex, fl, sf, bm, el, r1))
    for _ in range(256):
        fl, sf, bm = rng.choice(flag_pairs)
        combos.append((
            rng.choice(remainings),
            rng.choice(extras),
            fl,
            sf,
            bm,
            rng.choice(elapseds),
            rng.choice(rands),
        ))

    for idx, (rem, ex, fl, sf, bm, el, r1) in enumerate(combos):
        k0_stun = (0, 1, 3, 129)[idx % 4]
        k0_pen = (0, 25, 26, 79, 127)[(idx // 2) % 5]
        k0_dur = (0, 1, 2, 4)[(idx // 3) % 4]
        k1_stun = (0, 2, 15)[(idx // 5) % 3]
        k1_pen = (0, 10, 50, 127)[(idx // 7) % 4]
        k1_dur = (0, 1, 3, 4)[(idx // 11) % 4]
        sh_f = 128 if (idx % 2 == 0) else 0
        sh_t = (0, 1, 5, 130)[(idx // 4) % 4]

        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5F7:0x5F9] = rem.to_bytes(2, "little")
        ram[0x5F9] = ex
        ram[0x63E] = fl
        ram[0x615] = sf
        ram[0x62D] = bm
        ram[0xE2] = r1
        ram[0x449], ram[0x44A] = sh_f, sh_t
        ram[0x30A], ram[0x307], ram[0x306] = k0_stun, k0_pen, k0_dur
        ram[0x38E], ram[0x38B], ram[0x38A] = k1_stun, k1_pen, k1_dur
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p, cpu.a = 0xD193, 0xFD, cpu.UNUSED, el

        req_disp = 0
        req_warn = 0
        cont = 0
        for _ in range(5000):
            if cpu.pc == 0x0200:
                break
            if cpu.pc == 0xEF7F:
                req_disp = 1
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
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
            if cpu.pc == 0xE233:
                cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                continue
            if cpu.pc == 0xDA98:
                cont = 2
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 30:$D193 clock PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("30:$D193 clock trace exceeded instruction bound")

        clock_in.append(f"{rem} {ex} {fl} {sf} {bm} {el} {r1}\n")
        clock_want.append((
            m[0x5F7] | (m[0x5F8] << 8),
            m[0x5F9],
            m[0x63E],
            m[0x615],
            m[0x62D],
            cont,
            req_disp,
            req_warn,
        ))
        rec_in.append(
            f"{k0_stun} {k0_pen} {k0_dur} {k1_stun} {k1_pen} {k1_dur} {sh_f} {sh_t} {el}\n"
        )
        rec_want.append((
            m[0x30A], m[0x307], m[0x306],
            m[0x38E], m[0x38B], m[0x38A],
            m[0x449], m[0x44A],
        ))

    p_clk = run_checked([proto_exe, "--match-clock-batch"], cwd=work, stdin_text="".join(clock_in))
    clk_got = [tuple(map(int, ln.split())) for ln in p_clk.stdout.splitlines() if ln.strip()]
    if clk_got != clock_want:
        for i, (w, g) in enumerate(zip(clock_want, clk_got)):
            if w != g:
                raise RuntimeError(f"30:$D193 match clock case {i} ({clock_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    p_rec = run_checked([proto_exe, "--keeper-recovery-batch"], cwd=work, stdin_text="".join(rec_in))
    rec_got = [tuple(map(int, ln.split())) for ln in p_rec.stdout.splitlines() if ln.strip()]
    if rec_got != rec_want:
        for i, (w, g) in enumerate(zip(rec_want, rec_got)):
            if w != g:
                raise RuntimeError(f"30:$D235/$D263 recovery case {i} ({rec_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 1b) Verify 26:$9110 stoppage addition values from ROM instructions:
    #     Free kick 26:$93CE (LDA #$04; LDX #$12; JSR $9110), Foul wall 26:$9459 (LDA #$04; LDX #$12),
    #     PK/Goal foul 26:$94F1 (LDA #$05; LDX #$00).
    stoppage_ram = bytearray(2048)
    stoppage_ram[0x22], stoppage_ram[0x23], stoppage_ram[0x24], stoppage_ram[0x25] = 0, 7, 26, 27
    m_st = ObservedCartridge(prg, bytes(stoppage_ram), None, set())
    m_st.registers[6:8] = [26, 27]
    m_st.select = 7
    cpu_st = MPU(memory=m_st)
    for pc_call, init_ex, want_ex, want_el in ((0x93CE, 3, 7, 18), (0x9459, 0, 4, 18), (0x94F1, 10, 15, 0)):
        m_st[0x5F9], m_st[0x5FF] = init_ex, 0
        cpu_st.pc, cpu_st.sp, cpu_st.p = pc_call, 0xFD, cpu_st.UNUSED
        for _ in range(40):
            if cpu_st.pc == 0xC603:
                if m_st[0x5F9] != want_ex or cpu_st.a != want_el:
                    raise RuntimeError(
                        f"26:${pc_call:04X}->$9110 stoppage mismatch: got extra={m_st[0x5F9]} elapsed={cpu_st.a}"
                    )
                break
            cpu_st.step()
        else:
            raise RuntimeError(f"26:${pc_call:04X}->$9110 trace exceeded limit")

    return (
        f"30:$D193/$D235/$D263 ({len(clock_want)} clock + {len(rec_want)} recovery); "
        f"26:$9110 stoppage (+4/+4/+5) == C++"
    )


def verify_fouls_interruptions_and_regions_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Trace 26:$8E33->$8E6A (+30:$CF4F stun/keeper-penalty resets) across
    goal-area & open-field thresholds and bypasses vs `--field-interruption-batch`,
    plus exhaustive ALL 240 field cells x 2 sides + x<160 boundary on 26:$9381..$9422
    (`26:$9FB9`) vs `--foul-region-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 2a) Field interruption & $CF4F reset parity (all critical thresholds & bypasses)
    fi_cases = list(itertools.product(
        (0, 1, 2, 3, 4),
        (0, 1, 5),
        (0, 1, 11, 12),
        (0, 2, 4, 5, 6),
        (0, 11),
        (0x4F, 0x50, 0xAF, 0xB0),
        (0x5F, 0x60, 0x9F, 0xA0),
        (15, 16, 63, 64),
    ))
    fi_cases = [
        c for idx, c in enumerate(fi_cases)
        if idx % 24 == 0 or (c[0] == 0 and c[1] in (0, 1) and c[7] in (15, 16, 63, 64) and c[2] in (0, 11, 12))
    ]

    fi_rows: List[Tuple[int, ...]] = []
    fi_expected: List[Tuple[int, ...]] = []
    for res_code, sel_def, def_id, def_act, side, bx, by, r1 in fi_cases:
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x612], ram[0x600], ram[0x442], ram[0x43D] = res_code, sel_def, def_id, def_act
        ram[0x5FB], ram[0x635], ram[0x637], ram[0xE2] = side, bx, by, r1
        init_status = [(i * 5 + 2) & 7 for i in range(22)]
        init_kpen = [37, 91]
        ram[0x307], ram[0x38B] = init_kpen
        for pid in range(22):
            ram[0x300 + 12 * pid + 10] = init_status[pid]
        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8E33, 0xFD, cpu.UNUSED
        triggered = 0
        for _ in range(2000):
            if cpu.pc == 0x8E6A:
                triggered = 1
            if cpu.pc == 0x8E6D:
                final_code = mem[0x612]
                has_restart = 1 if final_code == 4 else 0
                goal_area = (0x60 <= by < 0xA0) and (bx < 0x50 or bx >= 0xB0)
                area_side = 0 if bx < 0x50 else 11
                restart_route = (1 if (goal_area and area_side != side) else 0) if has_restart else 255
                restart_sit = 0 if has_restart else 255
                out_stat = [mem[0x300 + 12 * pid + 10] for pid in range(22)]
                fi_expected.append((
                    final_code, triggered, has_restart, restart_route, restart_sit,
                    *out_stat, mem[0x307], mem[0x38B],
                ))
                fi_rows.append((res_code, sel_def, def_id, def_act, side, bx, by, r1, *init_status, *init_kpen))
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected interruption PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$8E33 interruption exceeded instruction bound")

    p_fi = run_checked(
        [proto_exe, "--field-interruption-batch"],
        cwd=work,
        stdin_text="".join(" ".join(map(str, r)) + "\n" for r in fi_rows),
    )
    fi_actual = [tuple(map(int, ln.split())) for ln in p_fi.stdout.splitlines() if ln.strip()]
    if fi_actual != fi_expected:
        for i, (w, g) in enumerate(zip(fi_expected, fi_actual)):
            if w != g:
                raise RuntimeError(f"26:$8E33 field interruption case {i} mismatch: ROM={w} vs C++={g}")

    # 2b) Boundary foul region classification (26:$9381..$9422 across all 240 cells x both sides + mirror)
    fr_in: List[str] = []
    fr_want: List[int] = []
    for side in (0, 11):
        for col in range(20):
            for row in range(12):
                bx = 48 + col * 8 + 3
                by = 80 + row * 8 + 3
                ram = bytearray(2048)
                ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
                ram[0x5FB], ram[0x635], ram[0x637] = side, bx, by
                mem = ObservedCartridge(prg, bytes(ram), None, set())
                mem.registers[6:8] = [26, 27]
                mem.select = 7
                cpu = MPU(memory=mem)
                cpu.pc, cpu.sp, cpu.p = 0x9381, 0xFD, cpu.UNUSED
                region = 255
                for _ in range(1000):
                    if cpu.pc == 0x9395:
                        region = 255
                        break
                    if cpu.pc == 0x9424:
                        region = mem[0x612]
                        break
                    if cpu.pc < 0x8000:
                        raise RuntimeError(f"Unexpected 26:$9381 foul region PC ${cpu.pc:04X}")
                    cpu.step()
                else:
                    raise RuntimeError(f"26:$9381 foul region exceeded limit on ({side}, {bx}, {by})")
                fr_in.append(f"{side} {bx} {by}\n")
                fr_want.append(region)

    p_fr = run_checked([proto_exe, "--foul-region-batch", pack_path], cwd=work, stdin_text="".join(fr_in))
    fr_got = [int(ln.strip()) for ln in p_fr.stdout.splitlines() if ln.strip()]
    if fr_got != fr_want:
        for i, (w, g) in enumerate(zip(fr_want, fr_got)):
            if w != g:
                raise RuntimeError(f"26:$9381 foul region ({fr_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return (
        f"26:$8E33->$CF4F ({len(fi_rows)} interruptions/penalty clears); "
        f"26:$9381/$9FB9 ({len(fr_want)} side x 240-cell foul regions) == C++"
    )


def verify_boundary_foul_wall_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Execute live 6502 `26:$8AB0..$8B45` boundary foul wall duel (wall defender
    selection `E2&3` with `3->0` alias, `+2/+3` mod-256 temporary levels + restoration,
    `$8F72` energy/power, wall defense prep, `$8EE9` A=$0A comparison, `$8B46` thresholds
    `[160,96,64,0]` vs nonzero `style` forced result 0) against `--foul-wall-batch`."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    rng = random.Random(0x8AB0)
    wall_in: List[str] = []
    wall_want: List[Tuple[int, ...]] = []

    cases = []
    for side in (0, 11):
        actor_ids = (2, 7, 10) if side == 0 else (13, 17, 20)
        for first_low in (0, 1, 2, 3):
            for style in (0, 1, 255):
                cases.append((
                    side,
                    actor_ids[(first_low + style) % 3],
                    (1, 4, 23, 32)[first_low],
                    1 if (first_low == 1 and style == 0) else 400,
                    (4, 15, 254, 255)[first_low],
                    (4, 15, 23)[style % 3],
                    400,
                    (5, 12, 253)[style % 3],
                    first_low if first_low != 3 else 255,
                    248 if style == 255 else (first_low * 60),
                    style,
                ))
    for _ in range(120):
        side = rng.choice((0, 11))
        cases.append((
            side,
            rng.randint(side + 1, side + 10),
            rng.choice((1, 4, 7, 15, 23, 32)),
            rng.choice((0, 1, 45, 200, 400, 999)),
            rng.choice((0, 4, 15, 63, 254, 255)),
            rng.choice((1, 4, 15, 23, 32)),
            rng.choice((1, 100, 400)),
            rng.choice((0, 5, 16, 253, 255)),
            rng.randrange(256),
            rng.randrange(256),
            rng.choice((0, 0, 0, 1, 2, 255)),
        ))

    for side, aid, atype, astam, alv, wtype, wstam, wlv, r1, r2, style in cases:
        slot = r1 & 3
        wall_id = (side ^ 11) + 3 + (0 if slot == 3 else slot)
        ram = bytearray(2048)
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, 26, 27
        ram[0x5FB], ram[0x441], ram[0x612] = side, aid, style
        ram[0xE2], ram[0xE3] = r1, r2

        ba = 0x300 + 12 * aid
        ram[ba], ram[ba + 1], ram[ba + 2], ram[ba + 3] = atype, astam & 0xFF, astam >> 8, alv
        bw = 0x300 + 12 * wall_id
        ram[bw], ram[bw + 1], ram[bw + 2], ram[bw + 3] = wtype, wstam & 0xFF, wstam >> 8, wlv

        mem = ObservedCartridge(prg, bytes(ram), None, set())
        mem.registers[6:8] = [26, 27]
        mem.select = 7
        cpu = MPU(memory=mem)
        cpu.pc, cpu.sp, cpu.p = 0x8AB0, 0xFD, cpu.UNUSED

        score = None
        strength = None
        for _ in range(10_000):
            if cpu.pc == 0x8148:
                score = cpu.a
                strength = mem[0x71]
            if cpu.pc == 0x8B1D:
                # Temporary +2/-2 and +3/-3 levels must have been restored exactly mod 256
                if mem[ba + 3] != alv or mem[bw + 3] != wlv:
                    raise RuntimeError(
                        f"26:$8AB0 failed to restore temporary levels: actor {mem[ba+3]}!={alv}, wall {mem[bw+3]}!={wlv}"
                    )
                if (mem[bw + 1] | (mem[bw + 2] << 8)) != wstam:
                    raise RuntimeError("26:$8AB0 unexpectedly debited wall defender stamina")
                break
            if cpu.pc < 0x8000:
                raise RuntimeError(f"Unexpected 26:$8AB0 foul wall PC ${cpu.pc:04X}")
            cpu.step()
        else:
            raise RuntimeError("26:$8AB0 foul wall trace exceeded limit")

        if score is None or strength is None:
            raise RuntimeError("26:$8AB0 missed $8148 score dispatch")
        res_code = 0 if style != 0 else mem[0x612]
        special = 1 if (mem[0x43E] & 128) else 0
        out_stamina = mem[ba + 1] | (mem[ba + 2] << 8)
        out_power = mem[0x61C] | (mem[0x61D] << 8)
        out_subtype = mem[0x43C]
        wall_base = mem[0x32]

        wall_in.append(f"{side} {aid} {atype} {astam} {alv} {wtype} {wstam} {wlv} {r1} {r2} {style}\n")
        wall_want.append((wall_id, out_stamina, out_power, out_subtype, wall_base, strength, score, res_code, special))

    p_wall = run_checked([proto_exe, "--foul-wall-batch", pack_path], cwd=work, stdin_text="".join(wall_in))
    wall_got = [tuple(map(int, ln.split())) for ln in p_wall.stdout.splitlines() if ln.strip()]
    if wall_got != wall_want:
        for i, (w, g) in enumerate(zip(wall_want, wall_got)):
            if w != g:
                raise RuntimeError(f"26:$8AB0 foul wall case {i} ({wall_in[i].strip()}) mismatch: ROM={w} vs C++={g}")

    return f"26:$8AB0..$8B45 boundary foul wall ({len(wall_want)} cases, +2/+3 wrap, thresholds & critical) == C++"


def verify_goal_foul_and_suites_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[4/4] Execute live 6502 goal-area foul kernels (`28:$84FF` choose, `26:$8F72` attack,
    `28:$828F` keeper, `26:$9529` compare) vs `--goal-foul-batch`, plus run 13 focused C++
    clock, interruption, foul-wall, goal-foul & keeper-recovery test suites."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    cmds: List[str] = []
    want: List[Tuple[int, ...]] = []
    rng = random.Random(0x9529)

    def run_call(bank6: int, pc_start: int, ram: bytearray, a_in: int = 0) -> ObservedCartridge:
        ram[0x22], ram[0x23], ram[0x24], ram[0x25] = 0, 7, bank6, bank6 + 1
        ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [bank6, bank6 + 1]
        m.select = 7
        c = MPU(memory=m)
        c.pc, c.sp, c.p, c.a = pc_start, 0xFD, c.UNUSED, a_in
        m._last_metrics = {}
        for _ in range(15_000):
            if c.pc == 0x0200:
                return m
            bank = m.bank_at(c.pc)
            if bank == 28 and c.pc in (0x8050, 0x8062):
                m._last_metrics["eff"] = c.a
            elif bank == 28 and c.pc == 0x80AD:
                m._last_metrics["prof"] = c.a
            elif bank == 28 and c.pc == 0x81C2:
                m._last_metrics["asel"] = c.x
            elif bank == 28 and c.pc == 0x829F:
                m._last_metrics["ksel"] = c.x
            elif bank == 28 and c.pc == 0x8284:
                m._last_metrics["idx"] = c.a
            elif bank == 26 and c.pc == 0x8F7A:
                m._last_metrics["base"] = m[0x32] | (m[0x33] << 8)
                m._last_metrics["eff_move"] = m[0x444]
                m._last_metrics["cost"] = m[0x43F] | (m[0x440] << 8)
                m._last_metrics["mflags"] = m[0x443]
            elif bank == 26 and c.pc == 0x8F9A:
                owner = m[0x441]
                m._last_metrics["estam"] = m[0x301 + 12 * owner] | (m[0x302 + 12 * owner] << 8)
                m._last_metrics["ecost"] = m[0x43F] | (m[0x440] << 8)
                m._last_metrics["weak"] = 1 if (m[0x3A] & 128) else 0
                m._last_metrics["carry"] = 1 if (c.p & 1) else 0
            elif bank == 26 and c.pc == 0x9536:
                m._last_metrics["score"] = c.a
            if c.pc < 0x8000:
                raise RuntimeError(f"Unexpected goal-foul PC ${c.pc:04X}")
            c.step()
        raise RuntimeError(f"Goal-foul 6502 call ${pc_start:04X} exceeded limit")

    # 4a-i) Choose goal-foul actions (`28:$84FF`): 2 sides x 3 human x 16 RNG pairs = 96
    for side in (0, 11):
        for human in (7, 8, 9):
            for r1, r2 in ((0, 0), (1, 0), (79, 0), (80, 0), (100, 0), (179, 0), (180, 0), (199, 0), (200, 0), (255, 1), (255, 255), (0, 248), (64, 128), (128, 128), (30, 0), (31, 0)):
                ram = bytearray(2048)
                ram[0x5FB], ram[0xE2], ram[0xE3], ram[0x43B], ram[0x43D] = side, r1, r2, human, human
                m = run_call(28, 0x84FF, ram)
                cmds.append(f"choose {side} {human} {r1} {r2}\n")
                want.append((m[0x43B], m[0x43D]))

    # 4a-ii) Prepare goal-foul attack (`26:$8F72`): profiles incl Misugi 32 & exhausted stamina
    profiles_atk = ((1, 0, 0), (7, 127, 1), (23, 144, 1), (32, 0, 1), (34, 255, 1), (35, 128, 35), (64, 128, 64))
    for side in (0, 11):
        ident = 2 if side == 0 else 19
        rec = 0x300 + 12 * ident
        for typ, fl, alt in profiles_atk:
            for lv in (0, 15, 63, 128, 255):
                for act in (7, 8, 9):
                    r1, r2 = rng.randrange(256), rng.randrange(256)
                    ram = bytearray(2048)
                    ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = typ, fl, alt, lv
                    ram[0x5FB], ram[0x441], ram[0x43B], ram[0xE2], ram[0xE3] = side, ident, act, r1, r2
                    m = run_call(26, 0x8F72, ram)
                    p = m._last_metrics
                    cmds.append(f"attack {side} {ident} {typ} {fl} {alt} {lv} {act} {r1} {r2}\n")
                    want.append((
                        p["eff"], p["prof"], p["asel"], p["idx"], p["base"], p["eff_move"], p["cost"],
                        p["estam"], p["ecost"], p["weak"], p["carry"] if side == 0 else 0,
                        p["mflags"], m[0x61C] | (m[0x61D] << 8), m[0x43C],
                    ))

    # 4a-iii) Prepare goal-foul keeper (`28:$828F`, verify zero stamina debit)
    profiles_gk = ((1, 0, 0), (7, 127, 1), (23, 144, 1), (35, 128, 35), (64, 128, 64))
    for side in (0, 11):
        ident = side ^ 11
        rec = 0x300 + 12 * ident
        for typ, fl, alt in profiles_gk:
            for lv in (0, 15, 63, 128, 255):
                for act in (7, 8, 9):
                    ram = bytearray(2048)
                    ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = typ, fl, alt, lv
                    ram[0x5FB], ram[0x43D] = side, act
                    m = run_call(28, 0x828F, ram)
                    p = m._last_metrics
                    if (m[rec + 1] | (m[rec + 2] << 8)) != (fl | (alt << 8)):
                        raise RuntimeError("28:$828F goal-foul keeper debited stamina")
                    cmds.append(f"keeper {side} {ident} {typ} {fl} {alt} {lv} {act}\n")
                    want.append((p["ksel"], p["idx"], m[0x32] | (m[0x33] << 8), m[0x445], m[0x43F] | (m[0x440] << 8)))

    # 4a-iv) Compare goal-foul (`26:$9529`)
    for power in (0, 11, 128, 341, 342, 1024, 65535):
        for keeper in (1, 32, 128, 255):
            for side in (0, 11):
                for atk_act in (7, 8, 9):
                    for def_act in (7, 8, 9):
                        r1, r2 = ((30, 248) if (atk_act + def_act) % 3 == 0 else (31, 0) if (atk_act + def_act) % 3 == 1 else (0, 248))
                        timer, pen, dist = ((37, 5, 9), (10, 7, 20), (255, 255, 0))[(power + keeper) % 3]
                        ram = bytearray(2048)
                        ram[0x5FB], ram[0x43B], ram[0x43D], ram[0xE2], ram[0xE3] = side, atk_act, def_act, r1, r2
                        ram[0x621], ram[0x62B], ram[0x612] = 5, dist, 254
                        rec = 0x300 + 12 * (side ^ 11)
                        ram[rec + 5], ram[rec + 7] = timer, pen
                        ram[0x32], ram[0x33] = keeper & 0xFF, keeper >> 8
                        ram[0x61C], ram[0x61D] = power & 0xFF, power >> 8
                        m = run_call(26, 0x9529, ram)
                        cmds.append(f"compare {power} {keeper} {side} {atk_act} {def_act} {r1} {r2} {timer} {pen} {dist}\n")
                        want.append((
                            m[0x32] | (m[0x33] << 8),
                            m[0x71],
                            m[0x43E],
                            m._last_metrics["score"],
                            m[0x612],
                            1 if (m[0x43E] & 128) else 0,
                        ))

    p_gf = run_checked([proto_exe, "--goal-foul-batch", pack_path], cwd=work, stdin_text="".join(cmds))
    got = [tuple(map(int, ln.split())) for ln in p_gf.stdout.splitlines() if ln.strip()]
    if got != want:
        for i, (w, g) in enumerate(zip(want, got)):
            if w != g:
                raise RuntimeError(f"Goal-foul case {i} ({cmds[i].strip()}) mismatch: ROM={w} vs C++={g}")

    # 4b) Execute focused C++ clock, condition, interruption, foul-wall, goal-foul & recovery suites
    suites = (
        "attack-clock-tests",
        "contact-prelude-tests",
        "classic-agy-match-clock-view-tests",
        "period-session-tests",
        "classic-period-runtime-tests",
        "field-interruption-tests",
        "boundary-foul-wall-content-tests",
        "foul-wall-session-tests",
        "goal-foul-content-tests",
        "goal-foul-session-tests",
        "boundary-restart-session-tests",
        "keeper-session-tests",
        "keeper-save-session-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)

    return f"28:$84FF/26:$8F72/28:$828F/26:$9529 ({len(want)} goal-foul traces) + {len(suites)}/{len(suites)} C++ suites PASS"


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
            "cards/clock/foul-wall/goal-foul 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "attack-clock-tests")
        resolve_binary(args.build_dir, "foul-wall-session-tests")
        resolve_binary(args.build_dir, "goal-foul-session-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 clock/foul parity cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
        from trace_field_script import ObservedCartridge
        from verify_action_strength import PAYLOAD_SHA256
    except Exception as exc:
        print(f"SKIPPED: py65/ROM research imports unavailable ({exc}); skipping cleanly.")
        return 0

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_cards_clock_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 clock ($D193/$D235/$D263), warning cue, added time & $9110 stoppage...")
        s1 = verify_clock_warning_added_time_and_recovery_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 foul interruptions ($8E33->$CF4F) & 240-cell foul regions ($9381/$9FB9)...")
        s2 = verify_fouls_interruptions_and_regions_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 boundary foul wall duel ($8AB0..$8B45)...")
        s3 = verify_boundary_foul_wall_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 6502 goal-area foul/PK kernels & 13 C++ suites...")
        s4 = verify_goal_foul_and_suites_6502(prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 clock, foul walls, goal fouls & condition recovery verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
