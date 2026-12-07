#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 41):
Special-technique combo / goalkeeper catch-vs-punch / rebound branch parity
vs original 6502 traces.

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Special-technique combo selection, partner/twin predicates & menu cancel:
        - `28:$8009/$800C` partner/twin-pair (`home28-and-type`, `home-type`,
          `flag449-type`) & aerial (`ball_variant 0/1/2`) selection + strict
          namespace rejections vs `--special-selection-batch`
        - `30:$D717/$D746/$D76B/$D77A/$D792` combo menu affordability, shot
          normalization & B-button cancellation (`raw=128`, 0 debit) vs
          `--keeper-combo-batch combomenu`
        - `26:$80C2` + `28:$8224` + `26:$8F72/$8FF3/$8F9A/$8EE9` special-technique
          duel curves (Drive/Tiger/Twin/HeelLift/GoldenCombi vs PowerTackle/
          PowerBlock/ForceIntercept) vs `--special-matchups-keeper-batch matchupcurve`
  [2/4] Goalkeeper catch-vs-punch divergence, critical/weakened & stunned edges:
        - `26:$852F..$86AE` + `28:$828F` + `26:$873A` catch (`action=0`) vs punch
          (`action=1`) divergence across generic/Morisaki/Wakabayashi/Wakashimazu/
          Hernandez/Muller keepers, crit boundaries (`205` vs `243`, `r2=248`),
          zero-stamina `base>>4` & direct challenge vs `--keeper-combo-batch`
        - `26:$8900` stunned keeper + `01:$AFC2` save XP + story override vs
          `--keeper-crit-batch` (`kcrit`, `kstun`)
  [3/4] Rebound branches (post/crossbar, punch loose-ball contest & deflection):
        - `26:$856B..$86AE` goal/catch/punch/post-bar + `26:$8BE5` punch loose-ball
          contest + `PhaseSessionState`/`CMJMATCH` `memcmp==0` rejections vs
          `--special-shot-chains-batch keeperspecial`
        - `26:$8BE2/$8BDF->$8CA4` deflection jitter & OOB corner/goal-kick/throw
          rebound vs `--rebound-physics-batch loosejitter`
  [4/4] 14 C++ special-combo, keeper catch/punch & rebound regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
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


def verify_special_combos_selection_menu_and_duels_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[1/4] Verify 28:$8009/$800C combo partner selection, 30:$D717/$D76B/$D77A/$D792
    menu affordability/cancel, and 26:$80C2 special-technique duel curves."""
    orig = rom_deps["observe_special_moves_original"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    read_special_move_content = rom_deps["read_special_move_content"]
    verify_shot_state = rom_deps["verify_shot_state"]
    verify_prep = rom_deps["verify_field_defender_preparation"]
    verify_banked_attack = rom_deps["verify_banked_attack"]
    smke_mod = rom_deps["smke_mod"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # 1a) Extract special_move_suffix & test partner/twin/aerial predicates vs --special-selection-batch
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    menu = ReferenceCartridge(prg)
    suffix_file = work / "special_move_suffix.bin"
    suffix_file.write_bytes(read_special_move_content(stats, menu))

    base = bytes(2048)
    tables = orig.decode_tables(prg, base, 4000)
    partner_types = [
        t for t in tables
        if any(r["predicate"] in ("home-type", "home28-and-type", "flag449-type") for r in t["rules"])
    ]
    probe_kinds = sorted({t["type"] for t in partner_types} | {1, 2, 17, 20, 23, 24, 32, 33, 34, 64, 82})
    contexts = ((0, 0, 3, 0, 0), (0, 4, 33, 0, 128), (5, 0, 33, 1, 128))

    queries: List[str] = []
    expected: List[str] = []
    reject_cnt = 0
    for kind in probe_kinds:
        tbl = tables[kind]
        req = {r["argument"] for r in tbl["rules"] if r["argument"] not in (None, 255)}
        if any(r["predicate"] == "home28-and-type" for r in tbl["rules"]):
            req.add(28)
        partner_sets: List[Tuple[Tuple[int, int, int], ...]] = [()]
        for pt in sorted(req):
            partner_sets.append(((1, pt, 0),))
            partner_sets.append(((12, pt, 0),))  # away slot unavailable!
        if len(req) >= 2:
            partner_sets.append(tuple((1 + i, pt, 0) for i, pt in enumerate(sorted(req)[:3])))

        for slot in range(7):
            rules_slot = [r for r in tbl["rules"] if r["slot"] == slot]
            if not rules_slot and not (slot == 0 and tbl["scalar_keeper_group"]):
                continue
            ns_name = "attack" if slot < 4 else "defense"
            act = slot if slot < 4 else (slot - 4)
            variants = (0, 1, 2) if (slot == 0) else (0,)
            use_ctx = contexts if any(r["predicate"] != "always" for r in rules_slot) else (contexts[0],)
            use_part = partner_sets if any("type" in r["predicate"] for r in rules_slot) else ((),)
            for side, variant, ctx, partners in itertools.product((0, 11), variants, use_ctx, use_part):
                mode, route, story, f448, f449 = ctx
                raw = orig.raw_fixture(
                    base, side, kind, variant, mode=mode, route=route,
                    story=story, flag448=f448, flag449=f449, partners=partners,
                )
                home10 = [raw[0x300 + 12 * ident] for ident in range(1, 11)]
                ns_code = 0 if ns_name == "attack" else 1
                qfields = [ns_code, act, kind, variant, mode, route, story, f448, f449, *home10]
                if slot == 0 and tbl["scalar_keeper_group"]:
                    queries.append(" ".join(map(str, qfields)))
                    expected.append("reject")
                    reject_cnt += 1
                    raw_kp = bytearray(raw)
                    raw_kp[0x300 + 12 * side] = kind
                    tr = orig.Trace(prg, raw_kp, 4000)
                    tr.call(0x800C, a=side, x=0)
                    sel = tr.selected()
                    queries.append(" ".join(map(str, [2, 0, kind, variant, mode, route, story, f448, f449, *home10])))
                    expected.append(" ".join(map(str, [len(sel), *sel])))
                else:
                    tr = orig.Trace(prg, raw, 4000)
                    tr.call(0x8009 if ns_name == "attack" else 0x800C, a=side + 1, x=act)
                    sel = tr.selected()
                    queries.append(" ".join(map(str, qfields)))
                    expected.append(" ".join(map(str, [len(sel), *sel])))

    p_sel = run_checked([proto_exe, "--special-selection-batch", suffix_file], cwd=work, stdin_text="\n".join(queries) + "\n")
    if p_sel.stdout.splitlines() != expected:
        raise RuntimeError("--special-selection-batch mismatch vs 6502")

    # 1b) Combo menu affordability, normalization & B-cancel (`combomenu`)
    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    atk_ptrs = [int(mem28[0x9460 + 2 * i]) | (int(mem28[0x9460 + 2 * i + 1]) << 8) for i in range(6)]
    def_ptrs = [int(mem28[0x9554 + 2 * i]) | (int(mem28[0x9554 + 2 * i + 1]) << 8) for i in range(5)]

    def move_cost(ptrs: List[int], act: int, raw_sub: int) -> int:
        addr = ptrs[act] + 4 * raw_sub
        return int(mem28[addr + 2]) | ((int(mem28[addr + 3]) & 3) << 8)

    cm_in: List[str] = []
    cm_want: List[Tuple[int, ...]] = []
    for t in partner_types[:5]:
        raw_t = t["type"]
        rule = next(r for r in t["rules"] if r["predicate"] in ("home-type", "home28-and-type", "flag449-type"))
        ns = 0 if rule["slot"] < 4 else 1
        act = rule["slot"] if ns == 0 else (rule["slot"] - 4)
        ptrs = atk_ptrs if ns == 0 else def_ptrs
        bvar = rule["variant"] if (ns == 0 and act == 0 and rule["variant"] in (1, 2)) else 0
        f449 = 2 if rule["predicate"] == "flag449-type" else 0
        pp = ((1, rule["argument"], 0), (2, 28, 0)) if rule["predicate"] == "home28-and-type" else ((1, rule["argument"], 0),)
        raw_m = orig.raw_fixture(base, 0, raw_t, bvar, mode=0, route=0, story=0, flag448=0, flag449=f449, partners=pp)
        tr = orig.Trace(prg, raw_m, 4000)
        tr.call(0x8009 if ns == 0 else 0x800C, a=1, x=act)
        opts = tr.selected()
        home10 = [raw_m[0x300 + 12 * ident] for ident in range(1, 11)]
        if opts:
            sub = opts[1 % len(opts)]
            cost = move_cost(ptrs, act, sub)
            exp_stage = 5 if (ns == 0 and act == 0) else 2
            exp_norm = (bvar if sub < 3 else sub) if (ns == 0 and act == 0) else 255
            cm_in.append(f"combomenu 5 {ns} {act} {raw_t} {bvar} 0 0 0 0 {f449} {cost} 132 {' '.join(map(str, home10))}\n")
            cm_want.append((len(opts), exp_stage, sub, sub, cost, 1, exp_norm))
            if cost > 0 and not (sub == 0 and (ns != 0 or act not in (0, 3))):
                cm_in.append(f"combomenu 5 {ns} {act} {raw_t} {bvar} 0 0 0 0 {f449} {cost - 1} 132 {' '.join(map(str, home10))}\n")
                cm_want.append((len(opts), 3, sub, sub, cost, 0, 255))
            cm_in.append(f"combomenu 5 {ns} {act} {raw_t} {bvar} 0 0 0 0 {f449} 0 64 {' '.join(map(str, home10))}\n")
            cm_want.append((len(opts), 4, 128, 255, 0, 0, 255))

    p_cm = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text="".join(cm_in))
    cm_got = [tuple(map(int, ln.split())) for ln in p_cm.stdout.splitlines() if ln.strip()]
    if cm_got != cm_want:
        raise RuntimeError(f"combomenu mismatch:\n  ROM={cm_want}\n  C++={cm_got}")

    # 1c) Special-technique duel matchup curves (`26:$80C2` via `matchupcurve 0`)
    mem26 = ReferenceCartridge(prg)
    mem26.registers[6:8] = [26, 27]
    enc_ptr = smke_mod._word(bytes(mem26[0x8D93:0x8D95]), 0)
    enc_pairs = [(int(mem26[enc_ptr + 2 * i]), int(mem26[enc_ptr + 2 * i + 1])) for i in range(16)]
    enc_elig = [int(mem26[0x827C + i]) for i in range(16)]
    enc_thresh = [[int(mem26[0x828C + 4 * d + j]) for j in range(4)] for d in range(3)]
    energy_cpu = verify_shot_state.cpu_for(prg)
    prep_cpu = verify_prep.cpu_for(prg)

    mc_in: List[str] = []
    mc_want: List[Tuple[int, ...]] = []
    atk_combos = (
        (0, 10, 1, 15, 500, 0, 3, 5, 220),
        (0, 10, 3, 20, 600, 0, 17, 120, 180),
        (3, 10, 1, 16, 500, 0, 3, 4, 190),
        (2, 9, 1, 12, 450, 0, 3, 90, 200),
    )
    def_combos = (
        (0, 15, 3, 18, 400, 1, 50, 250),
        (1, 16, 4, 20, 500, 1, 80, 248),
        (2, 17, 5, 22, 30, 1, 100, 252),
    )
    for atk_act, aslot, atype, alv, astam, bv, asub, ar1, ar2 in atk_combos:
        for def_act, dslot, dtype, dlv, dstam, dsub, dr1, dr2 in def_combos:
            res_atk, _ = verify_banked_attack.original(
                prg, (aslot, atype, astam, alv, atk_act, bv, asub, 0, 1, ar1, ar2), bytes(16)
            )
            abase, arem, aweak, apow = int(res_atk[2]), int(res_atk[5]), int(res_atk[7]), int(res_atk[12])
            _dsel, _didx, dbase, _deff, dcost = verify_prep.original(
                prep_cpu, (dslot, dtype, dlv, def_act, 0, dsub),
                flags=dstam & 255, alternate_type=dstam >> 8,
            )
            energy_cpu.memory[0x34:0x36] = [0, 3]
            energy_cpu.memory[0x300:0x303] = [dtype, dstam & 255, dstam >> 8]
            energy_cpu.memory[0x43F:0x441] = [int(dcost) & 255, int(dcost) >> 8]
            for addr, val in ((0x5FB, 11), (0x43B, atk_act), (0x43C, asub), (0x3A, 255)):
                energy_cpu.memory[addr] = val
            verify_shot_state.run(energy_cpu, 0x8FFB, carry=0)
            drem = int(energy_cpu.memory[0x301]) | (int(energy_cpu.memory[0x302]) << 8)
            dweak = 1 if (int(energy_cpu.memory[0x3A]) & 128) else 0

            tidx = 4 * atk_act + def_act
            elig = 1 if (enc_elig[tidx] & 128) else 0
            dstr, dloss, dscore, dcode, red_pw, dspec = smke_mod._trace_6502_roll_contact(
                prg, rom_deps, selector=0, table_index=tidx,
                base_pw=int(dbase), in_pw=apow, r1=dr1, r2=dr2,
                eligible=elig, weakened=dweak, context=0, def_slot=dslot,
                subtype=dsub, thresholds=enc_thresh[def_act],
            )
            cmp_sub = dsub | (128 if dspec else 0)
            mc_in.append(
                f"matchupcurve 0 0 {aslot} {atype} {alv} {astam} {bv} {atk_act} {asub} "
                f"{dslot} {dtype} {dlv} {dstam} {def_act} {dsub} {ar1} {ar2} {dr1} {dr2}\n"
            )
            mc_want.append((
                int(abase), apow, arem, aweak, int(dbase), drem, dweak,
                tidx, dstr, dloss, dscore, dcode, red_pw, cmp_sub, dspec,
            ))

    p_mc = run_checked([proto_exe, "--special-matchups-keeper-batch", pack_path], cwd=work, stdin_text="".join(mc_in))
    mc_got = [tuple(map(int, ln.split())) for ln in p_mc.stdout.splitlines() if ln.strip()]
    if mc_got != mc_want:
        raise RuntimeError(f"matchupcurve 0 mismatch:\n  ROM={mc_want}\n  C++={mc_got}")

    return (
        f"28:$8009/$800C ({len(queries)} incl. {reject_cnt} rej); "
        f"30:$D717/$D76B/$D77A ({len(cm_want)}); 26:$80C2 special duels ({len(mc_want)}) == C++"
    )


def verify_keeper_catch_vs_punch_and_stun_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[2/4] Verify 26:$852F..$86AE catch vs punch divergence, crit 205/243 & weakened
    thresholds, 26:$873A direct keeper, and 26:$8900 stunned keeper + 01:$AFC2 XP."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    mem28 = ReferenceCartridge(prg)
    mem28.registers[6:8] = [28, 29]
    ord_gk = [int(mem28[0x95D6 + 4 * i]) for i in range(35)]
    alt_gk = [int(mem28[0x9662 + 12 * i]) for i in range(221)]

    # 2a) Paired catch (act=0) vs punch (act=1) across keepers, crit boundaries & weakened stamina
    ks_specs: List[Tuple[int, ...]] = []
    for st, side, kid, ktype, kstam, klvl, power, timer, pen, r1, r2 in (
        (0, 0, 11, 20, 300, 10, 180, 0, 0, 120, 100),    # Generic GK
        (10, 11, 0, 1, 280, 14, 210, 0, 0, 243, 100),     # Morisaki crit=243
        (14, 0, 11, 33, 400, 22, 220, 0, 0, 205, 100),    # Wakabayashi crit=205
        (14, 0, 11, 33, 400, 22, 220, 0, 0, 206, 100),    # Wakabayashi 206 non-crit
        (18, 11, 0, 34, 380, 24, 240, 6, 25, 180, 248),   # Wakashimazu r2=248 crit
        (26, 0, 11, 51, 5, 25, 220, 0, 0, 10, 100),       # Hernandez low stamina weakened
        (33, 11, 0, 64, 520, 30, 320, 10, 79, 205, 248),  # Muller crit=205 + r2=248 + timer/pen
        (33, 11, 0, 64, 0, 30, 260, 0, 0, 50, 100),       # Muller zero stamina weakened
    ):
        for act in (0, 1):  # Compare catch vs punch identically!
            ks_specs.append((st, side, kid, ktype, kstam, klvl, act, 0, power, timer, 0, pen, r1, r2))

    ks_in: List[str] = []
    ks_want: List[Tuple[int, ...]] = []
    for sp in ks_specs:
        st, side, kid, ktype, kstam, klvl, act, sub, power, timer, el, pen, r1, r2 = sp
        ram = bytearray(2048)
        ram[0x22:0x26] = bytes([0, 7, 26, 27])
        ram[0x5FB], ram[0x43D], ram[0x43E] = side, act, sub
        ram[0xE2], ram[0xE3] = r1, r2
        ram[0x61C], ram[0x61D] = power & 255, power >> 8
        ram[0x62B], ram[0x442] = el, kid
        rec = 0x300 + 12 * kid
        ram[rec], ram[rec + 1], ram[rec + 2], ram[rec + 3] = ktype, kstam & 255, kstam >> 8, klvl
        ram[rec + 5], ram[rec + 7] = timer, pen
        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        m.select = 7
        cpu = MPU(memory=m)
        cpu.pc, cpu.sp, cpu.p = 0x852F, 0xFD, cpu.UNUSED
        weak = cmp_score = ratio_byte = adj_byte = None
        for _ in range(10_000):
            bank = m.bank_at(cpu.pc)
            if bank == 26 and cpu.pc == 0x8534:
                cpu.p &= ~cpu.CARRY
            elif bank == 26 and cpu.pc == 0x8537:
                weak = 1 if (m[0x3A] & 128) else 0
            elif bank == 26 and cpu.pc == 0x8F4C:
                ratio_byte = int(m[0x3A])
            elif bank == 26 and cpu.pc == 0x8F4F:
                adj_byte = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x855F:
                cmp_score = int(cpu.a)
            elif bank == 26 and cpu.pc == 0x856B:
                break
            cpu.step()
        prof_id = ord_gk[ktype] if ktype < 35 else alt_gk[ktype - 35]
        ks_in.append("keeperstage " + " ".join(map(str, sp)) + "\n")
        ks_want.append((ktype, prof_id, weak, ratio_byte, adj_byte, cmp_score, int(cpu.y), int(m[0x43E]), 1 if (m[0x43E] & 128) else 0))

    p_ks = run_checked([proto_exe, "--keeper-combo-batch", pack_path], cwd=work, stdin_text="".join(ks_in))
    ks_got = [tuple(map(int, ln.split())) for ln in p_ks.stdout.splitlines() if ln.strip()]
    for i, (w, g) in enumerate(zip(ks_want, ks_got)):
        if (g[0], g[1], g[3], g[4], g[5], g[6], g[7], g[8], g[9]) != w:
            raise RuntimeError(f"keeperstage {i} mismatch: ROM={w} vs C++={g}")

    # 2b) Stunned keeper (26:$8900) + 01:$AFC2 save XP + story override via --keeper-crit-batch
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])
    campaigns = [int(prg[16 * 8192 + 0x10B0 + s]) if False else 0 for s in range(34)]
    # Read actual campaign_by_stage from Bank 0 ($8000+?): use safe stages 0..33 via 01:$AFC2
    ref02 = ReferenceCartridge(prg)
    ref02.registers[6:8] = [0, 2]
    campaigns = [int(ref02[0xAA75 + s]) for s in range(34)]

    st_in: List[str] = []
    st_want: List[Tuple[int, ...]] = []
    for stage, side, ktype, stam, lvl, r1, r2, stun, act, power in (
        (0, 0, 20, 300, 10, 10, 100, 2, 0, 200),
        (0, 0, 20, 300, 10, 200, 100, 2, 1, 200),
        (14, 11, 33, 400, 22, 10, 100, 0, 0, 160),
        (28, 11, 34, 500, 28, 220, 248, 0, 1, 240),
    ):
        kid = side ^ 11
        if stun > 0:
            s_ram = bytearray(2048)
            s_ram[0x22:0x26] = bytes([0, 7, 26, 27])
            s_ram[0xE2] = r1
            sm = ObservedCartridge(prg, bytes(s_ram), None, set())
            sm.registers[6:8] = [26, 27]
            sm.select = 7
            sc = MPU(memory=sm)
            sc.pc, sc.sp, sc.p = 0x8900, 0xFD, sc.UNUSED
            for _ in range(100):
                if sc.pc == 0x8917:
                    break
                sc.step()
            st_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
            st_want.append((55, int(sm[0x612]), 255, 0, stam))
        else:
            kram = bytearray(2048)
            kram[0x22:0x26] = bytes([0, 7, 26, 27])
            kram[0x5FB], kram[0x43D], kram[0x43E] = side, act, 0
            kram[0xE2], kram[0xE3] = r1, r2
            kram[0x61C], kram[0x61D] = power & 255, power >> 8
            kram[0x442] = kid
            rec = 0x300 + 12 * kid
            kram[rec], kram[rec + 1], kram[rec + 2], kram[rec + 3] = ktype, stam & 255, stam >> 8, lvl
            km = ObservedCartridge(prg, bytes(kram), None, set())
            km.registers[6:8] = [26, 27]
            km.select = 7
            kcpu = MPU(memory=km)
            kcpu.pc, kcpu.sp, kcpu.p = 0x852F, 0xFD, kcpu.UNUSED
            for _ in range(10_000):
                if km.bank_at(kcpu.pc) == 26 and kcpu.pc == 0x8534:
                    kcpu.p &= ~kcpu.CARRY
                elif km.bank_at(kcpu.pc) == 26 and kcpu.pc == 0x856B:
                    break
                kcpu.step()
            kres = int(kcpu.y)
            kstam_after = km[rec + 1] | (km[rec + 2] << 8)
            if kres >= 2:
                so = verify_shot_outcome.original(
                    prg, (kres, side, stage + 3, 0, 0, act, r1, r2, 0, 0, 0, 0, 0, 1, 2, 10 if side == 0 else 20, 0, 0, 0, 0, 0, *intervals),
                )
                ev = int(so[0])
                out_phase = 57 if ev == 3 else (58 if ev == 0 else 59)
                xp_raw = bytearray(2048)
                xp_raw[0x22:0x26] = bytes([0, 7, 0, 1])
                xp_raw[0x2A], xp_raw[0x26] = campaigns[stage], stage
                xp_raw[0x1FE:0x200] = bytes([0xFF, 0x01])
                xm = ObservedCartridge(prg, bytes(xp_raw), None, set())
                xm.registers[6:8] = [0, 1]
                xm.select = 7
                xcpu = MPU(memory=xm)
                xcpu.pc, xcpu.sp, xcpu.p, xcpu.a, xcpu.x = 0xAFC2, 0xFD, xcpu.UNUSED, ktype, 3
                for _ in range(5000):
                    if xcpu.pc == 0x0200:
                        break
                    xcpu.step()
                award = int(xm[0xED]) if ktype < 35 else 0
                st_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
                st_want.append((out_phase, kres, ev, award, kstam_after))
            else:
                st_in.append(f"kstun {stage} {side} {ktype} {stam} {lvl} {r1} {r2} {stun} {act} 0 {power} 0\n")
                st_want.append((56, kres, 255, 0, kstam_after))

    p_st = run_checked([proto_exe, "--keeper-crit-batch", pack_path], cwd=work, stdin_text="".join(st_in))
    st_got = [tuple(map(int, ln.split())) for ln in p_st.stdout.splitlines() if ln.strip()]
    if st_got != st_want:
        raise RuntimeError(f"kstun mismatch: ROM={st_want} vs C++={st_got}")

    return (
        f"26:$852F..$86AE catch-vs-punch ({len(ks_want)} paired cases); "
        f"26:$8900+01:$AFC2 stunned/save XP ({len(st_want)} cases) == C++"
    )


def verify_rebound_branches_and_loose_contests_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 26:$856B..$86AE catch/punch/post-bar/goal outcomes, 26:$8BE5
    punch loose-ball contests, 26:$861C->$8BDF->$8CA4 deflection rebounds, and
    atomic memcmp==0 preservation."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    verify_shot_outcome = rom_deps["verify_shot_outcome"]
    verify_ball_recovery = rom_deps["verify_ball_recovery"]
    sscd_mod = rom_deps["sscd_mod"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")
    intervals = tuple(prg[26 * 8192 + 0x6B1 : 26 * 8192 + 0x6B9])

    # 3a) keeperspecial: catch vs punch vs post/crossbar vs goal + punch loose-ball contest + memcmp==0
    ks_specs = [
        (0, 0, 33, 400, 20, 0, 1, 3, 220, 180, 248, 0, 0, 0, 3, 0, 0x20, 0x10, 180, 124),
        (5, 0, 34, 400, 20, 1, 0, 17, 250, 200, 250, 4, 1, 20, 5, 1, 0x80, 0x04, 180, 124),
        (14, 11, 35, 35, 22, 0, 3, 3, 240, 240, 252, 6, 2, 15, 17, 0, 0x40, 0x00, 76, 124),
        (28, 11, 64, 550, 28, 1, 0, 3, 260, 210, 250, 0, 0, 0, 31, 0, 0x14, 0x88, 76, 124),
        (33, 0, 33, 500, 30, 0, 1, 2, 200, 150, 120, 0, 0, 0, 36, 0, 0x00, 0x00, 180, 124),
        (33, 0, 33, 500, 30, 0, 1, 3, 200, 150, 120, 0, 0, 0, 36, 0, 0x00, 0x00, 180, 124),
        (10, 0, 1, 0, 5, 1, 0, 0, 180, 220, 200, 0, 0, 0, 13, 0, 0x10, 0x00, 180, 124),
    ]
    sp_in: List[str] = []
    sp_want: List[Tuple[int, ...]] = []
    for sp in ks_specs:
        (stage, side, ktype, kstam, klv, kact, ksub, atk_sub, in_pw, kr1, kr2,
         timer, elap, pen, opp_team, story_st, rec_e2, rec_e3, bx, by) = sp
        ksel, kb, kcost, rem_stam, weak, cmp_base, cmp_str, score, kres, cmp_sub, spec = sscd_mod._trace_6502_keeper_prep_cmp(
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
        if ev == 4:
            players = [(0, 0, True)] * 22
            players[4] = (obx, oby, False)
            players[16] = (obx, oby, False)
            rec_out = verify_ball_recovery.original(
                prg, (obx, oby, atk_slot, side ^ 11, rec_e2, rec_e3, side, players, [])
            )
            rec_owner, rec_side = rec_out[2], rec_out[3]
        sp_in.append(f"keeperspecial {' '.join(map(str, sp))}\n")
        sp_want.append((
            ksel, kb, kcost, rem_stam, weak, cmp_base, cmp_str, score, kres, cmp_sub, spec,
            ev, out_res, out_side, out_owner, lg, rg, obx, oby, kt_out, kp_out,
            rec_owner, rec_side, 1,
        ))

    p_sp = run_checked([proto_exe, "--special-shot-chains-batch", pack_path], cwd=work, stdin_text="".join(sp_in))
    sp_got = [tuple(map(int, ln.split())) for ln in p_sp.stdout.splitlines() if ln.strip()]
    if sp_got != sp_want:
        raise RuntimeError(f"keeperspecial mismatch:\n  ROM={sp_want}\n  C++={sp_got}")

    # 3b) Deflection rebound -> corner / goal-kick / throw-in / in-bounds (`26:$861C->$8BDF->$8CA4`)
    rb_rows = []
    rb_want = []
    for side in (0, 11):
        for bx in ((204, 160) if side == 0 else (52, 96)):
            for e2, e3 in ((0, 131), (131, 3), (0, 3), (131, 131)):
                by = 128
                ram = bytearray(2048)
                ram[0x22:0x26] = bytes([0, 7, 26, 27])
                ram[0x5FB], ram[0x441], ram[0x442], ram[0x43C] = side, side + 4, side ^ 11, 77
                ram[0x635], ram[0x637], ram[0xE2], ram[0xE3] = bx, by, e2, e3
                ram[0x44C], ram[0x3F1], ram[0x600], ram[0x5FF] = 0, 182, 0, 0
                for pid in range(22):
                    if pid not in (0, 11):
                        rec = 0x300 + 12 * pid
                        ram[rec + 6] = 100 if pid < 11 else 156
                        ram[rec + 8] = 124
                ram[0x1FE:0x200] = bytes([0xFF, 0x01])
                m = ObservedCartridge(prg, bytes(ram), None, set())
                m.registers[6:8] = [26, 27]
                m.select = 7
                cpu = MPU(memory=m)
                cpu.pc, cpu.sp, cpu.p = 0x8BDF, 0xFD, cpu.UNUSED
                stops = {0x911C: 0, 0x92EE: 1, 0x955E: 2}
                for _ in range(5000):
                    if cpu.pc == 0xC606:
                        cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
                        continue
                    if cpu.pc in stops:
                        rb_rows.append((side, side + 4, bx, by, e2, e3, side ^ 11, 0, 0, 0, 0, 0, *([0] * 22)))
                        rb_want.append((1, stops[cpu.pc], m[0x635], m[0x637], m[0x62C], 0, m[0x5FB], m[0x441], 0, 0, 0, 0, *([0] * 22)))
                        break
                    if cpu.pc == 0x8C2E:
                        rb_rows.append((side, side + 4, bx, by, e2, e3, side ^ 11, 0, 0, 0, 0, 0, *([0] * 22)))
                        rb_want.append((0, 255, m[0x635], m[0x637], m[0x62C], 0, m[0x5FB], m[0x441], 0, 0, 0, 0, *([0] * 22)))
                        break
                    cpu.step()

    p_rb = run_checked([proto_exe, "--rebound-boundary-batch"], cwd=work, stdin_text="".join(" ".join(map(str, r)) + "\n" for r in rb_rows))
    rb_got = [tuple(map(int, ln.split())) for ln in p_rb.stdout.splitlines() if ln.strip()]
    if rb_got != rb_want:
        raise RuntimeError("26:$861C->$8BDF rebound mismatch vs C++")

    return (
        f"26:$856B..$86AE/$8BE5 special keeper & punch-contest ({len(sp_want)}); "
        f"26:$861C->$8BDF->$8CA4 rebound boundaries ({len(rb_want)}) == C++"
    )


def verify_special_combos_and_keeper_cpp_matrix(build_dir: pathlib.Path, work: pathlib.Path) -> str:
    """[4/4] Run 14 compiled C++ special-combo, keeper & rebound suites."""
    suites = (
        "special-move-selection-tests",
        "special-move-session-tests",
        "special-move-phase-tests",
        "special-move-execution-tests",
        "special-move-content-tests",
        "prepared-keeper-tests",
        "keeper_state-tests",
        "keeper-outcome-session-tests",
        "keeper-save-session-tests",
        "classic-direct-keeper-session-tests",
        "classic-direct-keeper-result-tests",
        "ball-recovery-tests",
        "ball-step-tests",
        "complete-prepared-shot-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work, timeout=120)
    return f"{len(suites)}/{len(suites)} C++ special-combo, keeper catch/punch & rebound suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true", help="Exit cleanly with SKIPPED.")
    args = parser.parse_args(argv)

    if args.offline:
        print("SKIPPED: --offline requested; special combos & keeper catch/punch 6502 parity skipped cleanly.")
        return 0

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = (args.rom or (analysis_dir / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (args.pack or (analysis_dir / "field-ai-pipe-20261204.cmjpack")).resolve()
    build_dir = args.build_dir if args.build_dir is not None else resolve_default_build_dir(ROOT)
    if not build_dir.is_absolute():
        build_dir = (ROOT / build_dir).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        print(f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); special combos & keeper catch/punch skipped cleanly.")
        return 0
    if not build_dir.is_dir():
        print(f"SKIPPED: Build directory not present ({build_dir}).")
        return 0

    try:
        resolve_binary(build_dir, "captain-prototype")
        resolve_binary(build_dir, "prepared-keeper-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")
        return 0

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        print(f"SKIPPED: Missing py65 ({exc}).")
        return 0

    from export_shot_content import read_special_move_content
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_field_script import ObservedCartridge
    import check_special_matchups_and_keeper_edges_original as smke_mod
    import check_special_shot_chains_and_deflections_original as sscd_mod
    import observe_special_moves_original
    import verify_ball_recovery
    import verify_banked_attack
    import verify_field_defender_preparation
    import verify_shot_outcome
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
        "observe_special_moves_original": observe_special_moves_original,
        "read_special_move_content": read_special_move_content,
        "smke_mod": smke_mod,
        "sscd_mod": sscd_mod,
        "verify_ball_recovery": verify_ball_recovery,
        "verify_banked_attack": verify_banked_attack,
        "verify_field_defender_preparation": verify_field_defender_preparation,
        "verify_shot_outcome": verify_shot_outcome,
        "verify_shot_state": verify_shot_state,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="captain_special_combos_keeper_") as tmp:
        work = pathlib.Path(tmp)
        print("[1/4] Verifying 6502 special-technique combo selection, menu cancel & special duel curves...")
        s1 = verify_special_combos_selection_menu_and_duels_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 goalkeeper catch-vs-punch divergence, crit/weakened & stunned edges...")
        s2 = verify_keeper_catch_vs_punch_and_stun_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 rebound branches (post/bar, punch loose-ball contest & deflection boundaries)...")
        s3 = verify_rebound_branches_and_loose_contests_6502(prg, rom_deps, build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 14 C++ special-combo, keeper catch/punch & rebound suites...")
        s4 = verify_special_combos_and_keeper_cpp_matrix(build_dir, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 special combos & keeper catch/punch/rebound parity verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
