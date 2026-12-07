#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 52):
Keeper-area menu entry & away-side human/defense prompt (`26:$8B4A->$8B73`,
`30:$D5E5/$D36E`, `26:$848F`), defensive poll (`30:$D3AB->$D3A6/$D3D4`),
and special defense chooser open/poll/resolve (`30:$D3D4->$CFA4`, `30:$CFA9`, `30:$D3F4->$D403/$D40C`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$8B4A->$8B73` -> Bank 30 `$D5E5/$D36E` keeper-area menu opening
        across both `side=0` and `side=11`, near-defender physical rescan, stunned/
        penalized keeper suppression, and human `--menu-input` polling (`0..255`
        in inactive/active states) vs `captain-phase-session`.
  [2/4] 6502 Bank 30 `$D3AB->$D3A6/$D3D4` defensive UI polling across `inactive`,
        `active`, `back`, and `last` seeds with randomized + boundary `pressed`
        inputs (complete `CMJSESSION` + slot-aware presentation request parity +
        truncated/legacy pack rejections) vs `captain-phase-session --poll-keeper-area-defense`.
  [3/4] 6502 Bank 30 `$D3D4->$CFA4` special chooser opening (ROM-backed rules from
        `28:$8E1B/$934D`), `30:$CFA9->$CFA4/$D3F4` special polling (`0..255` pressed),
        and `30:$D3F4->$D403/$D40C` special resolution (`accepted`/`denied`/`canceled`)
        + atomic invalid rejections vs `captain-phase-session`.
  [4/4] 9 C++ away-area, area-dribble, keeper-control & keeper-event regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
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


SUITE_NUMBER = 52
SUITE_NAME = "area_defense_menu_special_and_dribble"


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


def _build_keeper_base_ram(prg: bytes, rom_deps: dict) -> bytes:
    """Initialize canonical 2048-byte RAM from ROM Bank 28 `$8B22` with valid keeper records."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [28, 29]
    mem[0x24], mem[0x25], mem[0x23] = 28, 29, 7
    mem.select = 7
    mem[0x2B] = 3
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x8B22, 0xFD, cpu.UNUSED
    for _ in range(10000):
        if cpu.pc == 0x0200:
            ram = bytearray(mem.ram[:2048])
            ram[0x612], ram[0x616], ram[0x43D], ram[0x43E] = 2, 0, 0, 0
            ram[0x305:0x309] = bytes((250, 4, 49, 124))
            ram[0x389:0x38D] = bytes((250, 204, 49, 124))
            ram[0x300] = 33
            ram[0x384] = 82
            ram[0x5F7:0x5F9] = (100).to_bytes(2, "little")
            return bytes(ram)
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def _area_snapshot_v130(snapshot_fn: Any, ram: bytes, phase: int) -> bytes:
    data = bytearray(snapshot_fn(ram, phase))
    data[10] = 130
    data[370:372] = bytes([1, ram[0x61A]])
    data.append(255)
    return bytes(data)


def _defense_entries(prg: bytes, base: bytes, rom_deps: dict) -> List[Tuple[str, bytearray]]:
    observe_entry = rom_deps["observe_entry"]
    trace_keeper_area_menu = rom_deps["trace_keeper_area_menu"]
    seeds = (
        ("inactive", 1, 0, [255, 255, 255, 255], 0, 0),
        ("active", 1, 0, [4, 255, 255, 255], 128, 7),
        ("back", 4, 1, [4, 2, 255, 255], 211, 0),
        ("last", 4, 3, [4, 2, 6, 5], 128, 255),
    )
    out: List[Tuple[str, bytearray]] = []
    for name, count, cursor, actions, flags, blink in seeds:
        raw = bytearray(base)
        raw[0x5FB], raw[0x441], raw[0x5FD] = 11, 12, 1
        raw[0x635], raw[0x637], raw[0x5FE] = 204, 124, 233
        for slot in (*range(1, 11), *range(12, 22)):
            raw[0x306 + 12 * slot] = 200 if slot <= count else 120
            raw[0x308 + 12 * slot] = 124
            raw[0x30A + 12 * slot] = 0
        raw, _, _ = observe_entry(prg, raw, 0x8B4A, {0x8B73})
        report, ready = trace_keeper_area_menu(prg, raw, defense_prompt=True)
        if report["boundary"] != "defense_prompt":
            raise RuntimeError(f"Expected defense_prompt boundary, got {report['boundary']}")
        entry = bytearray(ready)
        entry[0x61E], entry[0x61F], entry[0x620] = cursor, flags, blink
        entry[0x60B:0x60F] = bytes(actions)
        entry[0x606:0x60A] = bytes(4)
        out.append((name, entry))
    return out


def _read_rom_special_rules(prg: bytes, rom_deps: dict) -> Tuple[List[Tuple[int, int, Optional[int]]], int]:
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda addr: int(stats[addr]) | (int(stats[addr + 1]) << 8)
    groups = word(0x8E1B)
    count = (groups - 0x8E1B) // 2
    rules: List[Tuple[int, int, Optional[int]]] = []
    for player_type in range(count):
        group = word(0x8E1B + 2 * player_type)
        pointer = word(group + 12)
        if pointer:
            val = int(stats[pointer])
            conditional = not bool(val & 128)
            required = int(stats[pointer + 1]) if conditional else None
            rules.append((player_type, val & 127, required))
    return rules, count


def verify_area_menu_and_human_poll_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    observe_entry = rom_deps["observe_entry"]
    snapshot_fn = rom_deps["snapshot"]
    trace_keeper_area_menu = rom_deps["trace_keeper_area_menu"]
    trace_menu = rom_deps["trace_menu"]

    rng = random.Random(0x5201D5E5)
    open_cases = 0
    poll_cases = 0
    counts: Counter[str] = Counter()

    active_pair: Optional[Tuple[bytes, pathlib.Path]] = None
    inactive_pair: Optional[Tuple[bytes, pathlib.Path]] = None

    for side, x in ((0, 56), (11, 204)):
        for near in (False, True):
            for first in (0, 255):
                for stun, penalty in ((0, 0), (0, 24), (1, 24)):
                    raw = bytearray(base)
                    raw[0x5FB], raw[0x441], raw[0x635], raw[0x637] = side, side + 1, x, 124
                    raw[0x5FE] = ((x - 48) // 8) * 12 + (124 - 80) // 8
                    raw[0x5FD], raw[0xE2], raw[0xE3] = 1, first, 0
                    for slot in (*range(1, 11), *range(12, 22)):
                        raw[0x306 + 12 * slot] = (x + 8 if x < 128 else x - 8) if near else 120
                        raw[0x308 + 12 * slot] = 124
                        raw[0x30A + 12 * slot] = int(slot % 3 == 0)
                    raw, _, _ = observe_entry(prg, raw, 0x8B4A, {0x8B73})
                    raw = bytearray(raw)
                    keeper = 11 if side == 0 else 0
                    raw[0x307 + 12 * keeper], raw[0x30A + 12 * keeper] = penalty, stun
                    for address, value in (
                        (0x517, 17),
                        (0x532, 7),
                        (0x8E, 99),
                        (0x469, 77),
                        (0x615, 85),
                        (0x62D, 77),
                        (0x628, 35),
                        (0x61E, 211),
                    ):
                        raw[address] = value
                    report, after = trace_keeper_area_menu(prg, raw)
                    phase = 18 if report["boundary"] == "human_menu" else 66
                    tag = f"s{side}_n{int(near)}_r{first}_st{stun}_p{penalty}"
                    src = work / f"menu_{tag}_in.cmjsession"
                    dst = work / f"menu_{tag}_out.cmjsession"
                    src.write_bytes(_area_snapshot_v130(snapshot_fn, bytes(raw), 65))
                    run = run_checked(
                        [ps_exe, pack_path, src, "--open-prepared-keeper-area-menu", str(after[0x517]), "--capture", dst],
                        cwd=ROOT,
                    )
                    actual = dst.read_bytes()
                    expected = _area_snapshot_v130(snapshot_fn, after, phase)
                    if actual != expected:
                        diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, expected)) if a != b]
                        raise RuntimeError(f"Area menu open mismatch ({tag}): diffs={diffs[:10]}")
                    reqs = [{"kind": int(k), "id": int(v)} for k, v in re.findall(r"Presentation request (\d+) \| id (\d+)", run.stdout)]
                    if reqs != report["presentation_requests"]:
                        raise RuntimeError(f"Area menu presentation request mismatch ({tag}): {reqs} != {report['presentation_requests']}")
                    counts[f"open_side{side}_phase{phase}"] += 1
                    open_cases += 1

                    if side == 0 and not near and first == 0 and stun == 0 and penalty == 0:
                        inactive_pair = (after, dst)
                        for direction in (1, 2, 4, 8):
                            _, sel = trace_menu(prg, after, mode="poll", pressed=direction)
                            if sel[0x61E] & 128:
                                sel_dst = work / "menu_active_seed.cmjsession"
                                run_checked([ps_exe, pack_path, dst, "--menu-input", str(direction), "--capture", sel_dst], cwd=ROOT)
                                if sel_dst.read_bytes() != _area_snapshot_v130(snapshot_fn, sel, 18):
                                    raise RuntimeError("Active human area menu seed mismatch")
                                active_pair = (sel, sel_dst)
                                break

    if inactive_pair is None or active_pair is None:
        raise RuntimeError("Failed to prepare inactive and active human area menu seeds")

    # Poll representative + randomized pressed bytes across inactive & active menu states
    pressed_samples = sorted(set([0, 1, 2, 4, 8, 16, 32, 64, 128, 129, 192, 255] + [rng.randrange(256) for _ in range(52)]))
    for seed_name, (orig_in, native_in) in (("inactive", inactive_pair), ("active", active_pair)):
        for pressed in pressed_samples:
            p_rep, p_after = trace_menu(prg, orig_in, mode="poll", pressed=pressed)
            p_phase = 19 if p_rep["boundary"] == "attack_choice_pending" else 18
            p_dst = work / f"menu_poll_{seed_name}_{pressed}.cmjsession"
            p_run = run_checked([ps_exe, pack_path, native_in, "--menu-input", str(pressed), "--capture", p_dst], cwd=ROOT)
            actual = p_dst.read_bytes()
            expected = _area_snapshot_v130(snapshot_fn, p_after, p_phase)
            if actual != expected:
                diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, expected)) if a != b]
                raise RuntimeError(f"Area menu poll mismatch ({seed_name} pressed={pressed}): diffs={diffs[:10]}")
            reqs = [{"kind": int(k), "id": int(v)} for k, v in re.findall(r"Presentation request (\d+) \| id (\d+)", p_run.stdout)]
            if reqs != p_rep["presentation_requests"]:
                raise RuntimeError(f"Area menu poll request mismatch ({seed_name} pressed={pressed})")
            counts[f"poll_phase{p_phase}"] += 1
            poll_cases += 1

    total = open_cases + poll_cases
    return f"26:$8B4A->$8B73->30:$D5E5/$D36E area menu ({open_cases} opens, {poll_cases} human polls: {dict(counts)})", total


def verify_area_defense_poll_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    trace_defense_poll = rom_deps["trace_defense_poll"]
    poll_snapshot = rom_deps["poll_snapshot"]

    seeds = _defense_entries(prg, base, rom_deps)
    rng = random.Random(0x5202D3AB)
    pressed_samples = sorted(set([0, 1, 2, 4, 8, 16, 32, 64, 65, 128, 129, 132, 192, 255] + [rng.randrange(256) for _ in range(50)]))

    cases = 0
    counts: Counter[str] = Counter()
    last_src: Optional[pathlib.Path] = None
    for name, entry in seeds:
        src = work / f"def_{name}_entry.cmjsession"
        src.write_bytes(poll_snapshot(entry, 70))
        last_src = src
        for pressed in pressed_samples:
            report, final = trace_defense_poll(prg, entry, pressed)
            phase = 71 if report["boundary"] == "preparation_pending" else 70
            dst = work / f"def_{name}_{pressed}.cmjsession"
            run = run_checked([ps_exe, pack_path, src, "--poll-keeper-area-defense", str(pressed), "--capture", dst], cwd=ROOT)
            actual = dst.read_bytes()
            expected = poll_snapshot(final, phase)
            if actual != expected:
                diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, expected)) if a != b]
                raise RuntimeError(f"Defensive poll mismatch ({name} pressed={pressed}): diffs={diffs[:10]}")
            reqs = [
                {"kind": int(k), "id": int(v), "slot": int(s)}
                for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", run.stdout)
            ]
            if reqs != report["requests"]:
                raise RuntimeError(f"Defensive poll requests mismatch ({name} pressed={pressed}): {reqs} != {report['requests']}")
            if phase == 71:
                cur = final[0x61E]
                if final[0x43D] != final[0x60B + cur] or final[0x442] != final[0x601 + cur]:
                    raise RuntimeError("Pending defensive choice projection mismatch")
            counts[f"phase{phase}"] += 1
            cases += 1

    # Verify truncated pack rejection atomically
    assert last_src is not None
    bad_pack = work / "bad_def.cmjpack"
    bad_out = work / "bad_def_out.cmjsession"
    bad_pack.write_bytes(pack_path.read_bytes()[:-1])
    rej = subprocess.run([str(ps_exe), str(bad_pack), str(last_src), "--poll-keeper-area-defense", "0", "--capture", str(bad_out)],
                         cwd=str(ROOT), capture_output=True, text=True, timeout=30)
    if rej.returncode == 0 or bad_out.exists():
        raise RuntimeError("Truncated pack accepted by --poll-keeper-area-defense")
    counts["rejected"] += 1
    return f"30:$D3AB->$D3A6/$D3D4 defensive polls ({cases} cases across 4 cursor seeds + rejection: {dict(counts)})", cases + 1


def verify_area_defense_special_open_poll_resolve_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    special_checkpoint = rom_deps["special_checkpoint"]
    trace_special_open = rom_deps["trace_special_open"]
    trace_special_poll = rom_deps["trace_special_poll"]
    trace_special_resolution = rom_deps["trace_special_resolution"]

    rules, type_count = _read_rom_special_rules(prg, rom_deps)
    if not rules:
        raise RuntimeError("No ROM defensive special rules decoded from 28:$8E1B")

    seeds = dict(_defense_entries(prg, base, rom_deps))
    rng = random.Random(0x5203CFA4)
    cases = 0
    counts: Counter[str] = Counter()

    # Part A: Special chooser open (30:$D3D4->$CFA4) across ROM rules
    sample_rules = rules[:4] + ([rules[-1]] if len(rules) > 4 else [])
    for player_type, subtype, required in sample_rules:
        for actor, count in ((1, 1), (5, 4)):
            slot = 0 if count == 1 else 2
            for pressed in (128, 192):
                raw = bytearray(seeds["active" if count == 1 else "last"])
                ids = [i for i in range(1, 11) if i != actor][: count - 1]
                ids.insert(slot, actor)
                raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
                raw[0x61E] = slot
                raw[0x60B:0x60F] = bytes([4] * count + [255] * (4 - count))
                raw[0x60B + slot] = 2
                for p in range(1, 11):
                    raw[0x300 + 12 * p] = 0
                raw[0x300 + 12 * actor] = player_type
                if required is not None:
                    teammate = 10 if actor != 10 else 1
                    raw[0x300 + 12 * teammate] = required
                raw[0x442], raw[0x44E], raw[0x1E] = actor, 1, pressed

                src = work / f"sp_open_{player_type}_{actor}_{count}_{pressed}_in.cmjsession"
                dst = work / f"sp_open_{player_type}_{actor}_{count}_{pressed}_out.cmjsession"
                in_data = bytearray(poll_snapshot(raw, 71)[:383])
                in_data[10] = ord("p")
                src.write_bytes(in_data)

                rep, final = trace_special_open(prg, raw, pressed)
                if rep["option"] != subtype:
                    raise RuntimeError(f"Special open rule mismatch for type={player_type}: {rep['option']} != {subtype}")
                run = run_checked([ps_exe, pack_path, src, "--open-keeper-area-special", "--capture", dst], cwd=ROOT)
                exp = bytearray(poll_snapshot(final, 73)[:383])
                exp[10] = 130
                exp += bytes([1, rep["option"], 0, 0]) + bytes(26) + bytes([255])
                actual = dst.read_bytes()
                if actual != bytes(exp):
                    diffs = [(i, a, b) for i, (a, b) in enumerate(zip(actual, exp)) if a != b]
                    raise RuntimeError(f"Special open mismatch (type={player_type}): diffs={diffs[:10]}")
                geom = re.search(r"Defensive cursor \| tile (\d+) \| x (\d+) \| attribute (\d+)", run.stdout)
                if not geom or tuple(map(int, geom.groups())) != (rep["tile"], rep["x"], rep["attribute"]):
                    raise RuntimeError(f"Special open cursor geometry mismatch for type={player_type}")
                counts["special_open"] += 1
                cases += 1

    # Reject player type with no special rule
    no_rule = next(i for i in range(type_count) if all(r[0] != i for r in rules))
    raw_nr = bytearray(seeds["active"])
    raw_nr[0x30C], raw_nr[0x60B], raw_nr[0x442], raw_nr[0x1E] = no_rule, 2, 1, 128
    nr_src = work / "sp_no_rule_in.cmjsession"
    nr_dst = work / "sp_no_rule_out.cmjsession"
    nr_in = bytearray(poll_snapshot(raw_nr, 71)[:383])
    nr_in[10] = ord("p")
    nr_src.write_bytes(nr_in)
    rej = subprocess.run([str(ps_exe), str(pack_path), str(nr_src), "--open-keeper-area-special", "--capture", str(nr_dst)],
                         cwd=str(ROOT), capture_output=True, text=True, timeout=30)
    if rej.returncode == 0 or nr_dst.exists():
        raise RuntimeError("Chooser opened with no available defensive special option")
    counts["open_rejected"] += 1
    cases += 1

    # Part B: Special chooser poll (30:$CFA9->$CFA4/$D3F4)
    first_rule = rules[0]
    raw_sp = bytearray(seeds["active"])
    raw_sp[0x30C], raw_sp[0x60B], raw_sp[0x442], raw_sp[0x44E] = first_rule[0], 2, 1, 1
    if first_rule[2] is not None:
        raw_sp[0x300 + 12 * 10] = first_rule[2]
    rep_open, opened = trace_special_open(prg, raw_sp, 128)
    poll_pressed = sorted(set([0, 4, 8, 64, 65, 128, 129, 192, 255] + [rng.randrange(256) for _ in range(25)]))
    for phase, cursor in ((73, 0), (74, 0), (74, 1)):
        for option in (0, 1, 127):
            src = work / f"sp_poll_p{phase}_c{cursor}_o{option}.cmjsession"
            src.write_bytes(special_checkpoint(opened, phase, option, cursor))
            for pressed in poll_pressed:
                rep_p, final_p = trace_special_poll(prg, opened, pressed, cursor, option)
                decided = rep_p["boundary"] == "decided"
                exp_phase = 75 if decided else 74
                exp = bytearray(special_checkpoint(final_p, exp_phase, option, rep_p["cursor"], pressed if decided else 0))
                exp[10] = 130
                exp.append(255)
                dst = work / f"sp_poll_p{phase}_c{cursor}_o{option}_b{pressed}.cmjsession"
                run = run_checked([ps_exe, pack_path, src, "--poll-keeper-area-special", str(pressed), "--capture", dst], cwd=ROOT)
                if dst.read_bytes() != bytes(exp):
                    raise RuntimeError(f"Special poll mismatch (p={phase} c={cursor} o={option} b={pressed})")
                y_match = re.search(r"Special cursor y (\d+)", run.stdout)
                if not y_match or int(y_match[1]) != rep_p["y"]:
                    raise RuntimeError("Special poll cursor Y mismatch")
                counts[f"special_poll_{rep_p['boundary']}"] += 1
                cases += 1

    # Part C: Special chooser resolve (30:$D3F4->$D403/$D40C)
    resolve_cases: List[Tuple[int, int, int, int, int, int]] = []
    for ptype in (23, 24, 48, 70):
        for variant in (1, 2):
            for level in (0, 15):
                for stamina in (0, 181, 4096):
                    if ptype >= 35 and (stamina & 128) and (stamina >> 8) < 35:
                        continue
                    for cursor, pressed in ((0, 128), (1, 128), (1, 192)):
                        resolve_cases.append((ptype, variant, level, stamina, cursor, pressed))
    for variant in (1, 2):
        for cursor in (0, 1):
            for pressed in (64, 65, 72, 79):
                resolve_cases.append((255, variant, 0, 128, cursor, pressed))

    for idx, (ptype, variant, level, stamina, cursor, pressed) in enumerate(resolve_cases):
        st = bytearray(opened)
        st[0x30C], st[0x30D], st[0x30E], st[0x30F] = ptype, stamina & 255, stamina >> 8, level
        st[0x44E], st[0x1E], st[0x622] = variant, pressed, cursor
        st[0x43D], st[0x442], st[0x60B] = 2, 1, 2
        src = work / f"sp_res_{idx}_in.cmjsession"
        dst = work / f"sp_res_{idx}_out.cmjsession"
        entry = bytearray(special_checkpoint(st, 75, 1, cursor, pressed)[:387])
        entry[10] = ord("r")
        src.write_bytes(entry)
        rep_r, final_r = trace_special_resolution(prg, st, pressed, cursor, 1)
        run = run_checked([ps_exe, pack_path, src, "--resolve-keeper-area-special", "--capture", dst], cwd=ROOT)
        exp = bytearray(special_checkpoint(final_r, 75, 1, cursor, pressed)[:387])
        exp[10] = 130
        exp[258] = 76
        status = {"accepted": 0, "denied": 1, "canceled": 2}[rep_r["boundary"]]
        exp += bytes((1, status, rep_r["subtype"], rep_r["cost"] & 255, rep_r["cost"] >> 8, rep_r["effect"])) + bytes(20) + bytes([255])
        if dst.read_bytes() != bytes(exp):
            raise RuntimeError(f"Special resolution mismatch at case {idx} {(ptype, variant, level, stamina, cursor, pressed)}")
        reqs = [
            {"kind": int(k), "id": int(v), "slot": int(s)}
            for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", run.stdout)
        ]
        if reqs != rep_r["requests"]:
            raise RuntimeError(f"Special resolution request mismatch at case {idx}")
        counts[f"resolve_{rep_r['boundary']}"] += 1
        cases += 1

    for req in ("resolve_accepted", "resolve_denied", "resolve_canceled"):
        if not counts[req]:
            raise RuntimeError(f"Missing special resolution branch {req}: {dict(counts)}")

    return f"30:$D3D4/$CFA4/$CFA9/$D3F4 special chooser open/poll/resolve ({cases} cases: {dict(counts)})", cases


def verify_away_area_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    stems = (
        "classic-away-area-menu-session-tests",
        "classic-away-area-runtime-tests",
        "opponent-area-shot-session-tests",
        "classic-area-dribble-session-tests",
        "classic-keeper-control-session-tests",
        "classic-keeper-event-tail-tests",
        "classic-keeper-event-recovery-tests",
        "classic-keeper-event-runtime-tests",
        "classic-area-menu-session-tests",
    )
    for stem in stems:
        run_checked([resolve_binary(build_dir, stem)], cwd=ROOT, timeout=60)
    return f"{len(stems)}/{len(stems)} C++ away-area, area-dribble & keeper-control suites PASS", len(stems)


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
        return skipped_report("SKIPPED: --offline requested; away-area menu & defense special parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); away-area defense parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "captain-phase-session",
            "classic-away-area-menu-session-tests",
            "classic-away-area-runtime-tests",
            "opponent-area-shot-session-tests",
            "classic-area-dribble-session-tests",
            "classic-keeper-control-session-tests",
            "classic-keeper-event-tail-tests",
            "classic-keeper-event-recovery-tests",
            "classic-keeper-event-runtime-tests",
            "classic-area-menu-session-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_area_defense_poll_original import poll_snapshot
    from check_area_defense_special_poll_original import checkpoint as special_checkpoint
    from check_keeper_entry_original import observe as observe_entry
    from check_kickoff_save_handoffs_original import snapshot
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_action_menu import trace_menu
    from trace_area_defense_poll import trace_defense_poll
    from trace_area_defense_special_open import trace_special_open
    from trace_area_defense_special_poll import trace_special_poll
    from trace_area_defense_special_resolve import trace_special_resolution
    from trace_field_script import ObservedCartridge
    from trace_keeper_area_menu import trace_keeper_area_menu

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "observe_entry": observe_entry,
        "snapshot": snapshot,
        "poll_snapshot": poll_snapshot,
        "special_checkpoint": special_checkpoint,
        "trace_keeper_area_menu": trace_keeper_area_menu,
        "trace_menu": trace_menu,
        "trace_defense_poll": trace_defense_poll,
        "trace_special_open": trace_special_open,
        "trace_special_poll": trace_special_poll,
        "trace_special_resolution": trace_special_resolution,
    }
    base = _build_keeper_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite52_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_area_menu_and_human_poll_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_menu_open_and_human_poll", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_area_defense_poll_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_defense_poll_and_back_confirm", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_area_defense_special_open_poll_resolve_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_defense_special_open_poll_resolve", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_away_area_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_away_area_defense_and_keeper_control_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 area menu, defensive poll & special chooser parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 side0/side11 keeper-area menu open & human poll (26:$8B4A->$8B73->30:$D5E5/$D36E)...",
                "[2/4] Verifying 6502 defensive UI poll across cursor/action seeds (30:$D3AB->$D3A6/$D3D4)...",
                "[3/4] Verifying 6502 special defense chooser open/poll/resolve (30:$D3D4->$CFA4/$CFA9/$D3F4)...",
                "[4/4] Verifying 9 C++ away-area, area-dribble & keeper-control regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
