#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 55):
Area-defense raw-type options & ordinary registration (`28:$8224`, `30:$D3D4->$D3E6->$D3A6`),
area-defense special redraw & tail continuation (`30:$D3F4->$D40C->$D41F->$D3A6`),
and prepared area defender announcement, first defender contact & contact clock
(`26:$89D5`, `26:$89DA->$8A28->$8A3F`, `30:$D214`, `30:$DA98`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 28 `$8224` + Bank 30 `$D3D4->$D3E6->$D3A6` raw-type defensive special
        availability (`--inspect-keeper-area-defense`) and ordinary fallback registration
        (`--prepare-keeper-area-defense`) across ROM special/ordinary types, partner
        rules, variants, actions, unknown-type & malformed-pack rejections.
  [2/4] 6502 Bank 30 `$D3F4/$D40C/$D41F` special decision redraw (`--redraw-keeper-area-special`),
        tail continuation (`--continue-keeper-area-special` incl. full-prefix scratch
        direction rejections), special-subtype `--poll-keeper-area-defense`, and
        `--interactive` parity.
  [3/4] 6502 Bank 26 `$89D5` prepared defender announcement (`--announce-prepared-area-defenders`),
        `$89DA->$8A28` defender contact (`--resolve-area-defender` covering all 4 comparison
        result codes `0..3` + replay rejection), and `$8A3F`/`30:$D214`/`30:$DA98` contact
        clock & resume (`--advance-area-contact-clock`, `--resume-area-contact-clock`).
  [4/4] 9 C++ defensive-move, affordability, defender-selection, defender-sequence,
        defender-outcome & area-menu regression suites.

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


SUITE_NUMBER = 55
SUITE_NAME = "area_defense_options_redraw_and_contact"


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


def _to_v130(data: bytes, trailing: int = 255) -> bytes:
    buf = bytearray(data)
    if len(buf) < 413:
        buf.extend(bytes(413 - len(buf)))
    buf[10] = 130
    if len(buf) == 413:
        buf.append(trailing)
    else:
        buf[413] = trailing
    return bytes(buf[:414])


def _build_keeper_base_ram(prg: bytes, rom_deps: dict) -> bytes:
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


def _read_rom_special_rules(prg: bytes, rom_deps: dict) -> Tuple[Dict[int, Tuple[int, Optional[int]]], int]:
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    word = lambda addr: int(stats[addr]) | (int(stats[addr + 1]) << 8)
    groups = word(0x8E1B)
    count = (groups - 0x8E1B) // 2
    rules: Dict[int, Tuple[int, Optional[int]]] = {}
    for player_type in range(count):
        group = word(0x8E1B + 2 * player_type)
        pointer = word(group + 12)
        if pointer:
            val = int(stats[pointer])
            conditional = not bool(val & 128)
            required = int(stats[pointer + 1]) if conditional else None
            rules[player_type] = (val & 127, required)
    return rules, count


def _redraw_snapshot_v130(special_checkpoint: Any, ram: bytes, phase: int, cursor: int, pressed: int, option: int, decision: dict) -> bytes:
    data = bytearray(special_checkpoint(ram, phase, option, cursor, pressed)[:387])
    data[10] = 130
    data[258] = phase
    status = {"accepted": 0, "denied": 1, "canceled": 2}[decision["status"]]
    cost = decision["cost"]
    data += bytes((1, status, decision["subtype"], cost & 255, cost >> 8, decision["effect"]))
    return _to_v130(bytes(data), trailing=255)


def _announcement_snapshot_v130(poll_snapshot: Any, ram: bytes, phase: int, trailing: Optional[int] = None) -> bytes:
    data = bytearray(poll_snapshot(ram, phase))
    action = ram[0x43B]
    data[393:396] = bytes((1, ram[0x5FC] if action == 1 else 0, ram[0x638] if action == 1 else 0))
    data[396:398] = ram[0x43F:0x441]
    if trailing is None:
        trailing = 0 if phase >= 81 else 255
    return _to_v130(bytes(data), trailing=trailing)


def _observe_contact_clock(prg: bytes, raw: bytes, rom_deps: dict) -> Tuple[bytes, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m.ram[:0x1A] = bytes(0x1A)
    for address, value in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50),
        (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        m[address] = value
    m[0x23] = m[0x22] | 7
    m.select = m[0x23]
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x89DA, 0x50, c.UNUSED
    frames = 0
    for _ in range(200000):
        bank = m.bank_at(c.pc)
        if bank == 26 and c.pc == 0x8A3F:
            return bytes(m.ram[:2048]), 83
        if bank == 30 and c.pc == 0xD214:
            return bytes(m.ram[:2048]), 84
        if bank == 30 and c.pc == 0xDA98:
            return bytes(m.ram[:2048]), 85
        if c.pc < 0x8000:
            raise RuntimeError(f"Area contact clock left original PRG at ${c.pc:04X}")
        if c.pc == 0xCAAE:
            m[0x1B] |= 128
            m[0x515] = 0
            if m[0x498]:
                m[0x498] -= 1
            frames += 1
            if frames > 60:
                raise RuntimeError("Area contact clock frame bound exceeded")
        c.step()
    raise RuntimeError("Area contact clock instruction bound exceeded")


def verify_area_defense_options_and_registration_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    trace_defense_poll = rom_deps["trace_defense_poll"]

    rules, type_count = _read_rom_special_rules(prg, rom_deps)
    conditional_types = [t for t, (_sub, req) in sorted(rules.items()) if req is not None]
    unconditional_types = [t for t, (_sub, req) in sorted(rules.items()) if req is None]
    ordinary_types = [t for t in (0, 1, 2, 17, 32, 33, 35, 64, 116, type_count - 1) if t not in rules and t < type_count]
    sample_types = sorted(set(ordinary_types[:6] + conditional_types[:6] + unconditional_types[:4]))

    inspect_cases = 0
    registered = 0
    special_rejections = 0
    base_active = seeds["active"]

    for player_type in sample_types:
        actor = 1 + (player_type % 10)
        rule = rules.get(player_type)
        for partner in (False, True):
            for variant in (1, 2):
                for action in (0, 1, 2):
                    raw = bytearray(base_active)
                    raw[0x601] = raw[0x442] = actor
                    for player in range(1, 11):
                        raw[0x300 + 12 * player] = 0
                    raw[0x300 + 12 * actor] = player_type
                    if partner and rule and rule[1] is not None:
                        teammate = 10 if actor != 10 else 1
                        raw[0x300 + 12 * teammate] = rule[1]
                    raw[0x60B], raw[0x44E], raw[0x1E] = action, variant, 128

                    tag = f"t{player_type}_p{int(partner)}_v{variant}_a{action}"
                    src = work / f"opt_{tag}_in.cmjsession"
                    src.write_bytes(poll_snapshot(raw, 71))

                    report, _ = trace_defense_poll(prg, raw, 128, preparation=True, options_only=True)
                    ins_dst = work / f"opt_{tag}_ins.cmjsession"
                    ins_run = run_checked(
                        [ps_exe, pack_path, src, "--inspect-keeper-area-defense", "--capture", ins_dst],
                        cwd=ROOT,
                    )
                    m_opt = re.search(r"Special defensive option: (none|\d+)", ins_run.stdout)
                    got_opt = None if m_opt and m_opt[1] == "none" else int(m_opt[1]) if m_opt else "missing"
                    if got_opt != report["option"] or ins_dst.read_bytes() != src.read_bytes():
                        raise RuntimeError(f"Area defense inspect mismatch ({tag}): got={got_opt}, want={report['option']}")
                    inspect_cases += 1

                    reg_dst = work / f"opt_{tag}_reg.cmjsession"
                    reg_proc = subprocess.run(
                        [str(ps_exe), str(pack_path), str(src), "--prepare-keeper-area-defense", "--capture", str(reg_dst)],
                        cwd=str(ROOT),
                        capture_output=True,
                        text=True,
                        encoding="utf-8",
                        errors="replace",
                        timeout=30,
                    )
                    if got_opt is not None:
                        if reg_proc.returncode == 0 or reg_dst.exists():
                            raise RuntimeError(f"Special-available choice silently registered ({tag})")
                        special_rejections += 1
                    else:
                        if reg_proc.returncode != 0:
                            raise RuntimeError(f"Ordinary registration failed ({tag}): {reg_proc.stderr}")
                        tail, final = trace_defense_poll(prg, raw, 128, preparation=True)
                        if tail["boundary"] != "poll_wait" or reg_dst.read_bytes() != poll_snapshot(final, 70):
                            raise RuntimeError(f"Ordinary registration state mismatch ({tag})")
                        reqs = [
                            {"kind": int(k), "id": int(v), "slot": int(slot)}
                            for k, v, slot in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", reg_proc.stdout)
                        ]
                        if reqs != tail["requests"]:
                            raise RuntimeError(f"Ordinary registration requests mismatch ({tag})")
                        registered += 1

    # Negative bounds: unknown raw type and truncated pack must reject atomically
    unk_raw = bytearray(base_active)
    unk_raw[0x601] = unk_raw[0x442] = 1
    unk_raw[0x30C] = type_count
    unk_raw[0x60B] = 2
    unk_raw[0x1E] = 128
    unk_src = work / "opt_unknown_type.cmjsession"
    unk_src.write_bytes(poll_snapshot(unk_raw, 71))
    unk_dst = work / "opt_unknown_out.cmjsession"
    if subprocess.run(
        [str(ps_exe), str(pack_path), str(unk_src), "--inspect-keeper-area-defense", "--capture", str(unk_dst)],
        cwd=str(ROOT),
        capture_output=True,
        timeout=30,
    ).returncode == 0 or unk_dst.exists():
        raise RuntimeError("Unknown raw defensive type accepted")

    bad_pack = work / "opt_truncated.cmjpack"
    bad_pack.write_bytes(pack_path.read_bytes()[:-5])
    bad_dst = work / "opt_truncated_out.cmjsession"
    if subprocess.run(
        [str(ps_exe), str(bad_pack), str(unk_src), "--inspect-keeper-area-defense", "--capture", str(bad_dst)],
        cwd=str(ROOT),
        capture_output=True,
        timeout=30,
    ).returncode == 0 or bad_dst.exists():
        raise RuntimeError("Truncated pack accepted by --inspect-keeper-area-defense")

    total = inspect_cases + registered + special_rejections + 2
    summary = (
        f"28:$8224/30:$D3D4->$D3A6 raw defense options ({total} cases: "
        f"inspect={inspect_cases}, ordinary={registered}, special_reject={special_rejections}, negative=2)"
    )
    return summary, total


def verify_area_defense_special_redraw_and_tail_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    special_checkpoint = rom_deps["special_checkpoint"]
    trace_defense_poll = rom_deps["trace_defense_poll"]
    trace_special_resolution = rom_deps["trace_special_resolution"]
    trace_special_redraw = rom_deps["trace_special_redraw"]
    trace_special_tail = rom_deps["trace_special_tail"]

    redraw_fixtures = (
        ("single", 1, 0, [2, 255, 255, 255], [0, 0, 0, 0]),
        ("current_special", 1, 0, [2, 255, 255, 255], [1, 0, 0, 0]),
        ("early", 4, 0, [2, 255, 255, 255], [1, 0, 0, 0]),
        ("middle", 4, 1, [2, 2, 255, 255], [1, 1, 0, 0]),
        ("last", 4, 3, [2, 4, 6, 2], [1, 0, 0, 1]),
    )
    redraw_choices = (
        ("ordinary", 0, 128, 0, 1),
        ("special", 1, 128, 200, 1),
        ("denied", 1, 128, 0, 1),
        ("canceled", 1, 64, 0, 1),
        ("both_buttons", 1, 192, 200, 1),
        ("option_zero", 1, 128, 0, 0),
    )

    redraw_cases = 0
    tail_cases = 0
    unrep_rejects = 0
    subtype_poll_cases = 0

    for fname, count, slot, actions, subtypes in redraw_fixtures:
        for cname, cursor, pressed, stamina, option in redraw_choices:
            raw = bytearray(seeds["active" if count == 1 else "last"])
            actor = slot + 1
            raw[0x600], raw[0x61E] = count, slot
            raw[0x601:0x606] = bytes(list(range(1, count + 1)) + [0] * (5 - count))
            raw[0x60B:0x60F] = bytes(actions)
            raw[0x606:0x60A] = bytes(subtypes)
            rec = 0x300 + 12 * actor
            raw[rec], raw[rec + 1], raw[rec + 2], raw[rec + 3] = 23, stamina & 255, stamina >> 8, 0
            raw[0x43D], raw[0x442], raw[0x44E], raw[0x1E] = 2, actor, 1, pressed

            resolved, pre = trace_special_resolution(prg, raw, pressed, cursor, option)
            report, final = trace_special_redraw(prg, raw, pressed, cursor, option)
            dec = {
                "status": resolved["boundary"],
                "subtype": resolved["subtype"],
                "cost": resolved["cost"],
                "effect": resolved["effect"],
            }
            if dec != report["decision"]:
                raise RuntimeError(f"Special redraw decision observer disagreement ({fname}/{cname})")

            src = work / f"red_{fname}_{cname}_in.cmjsession"
            dst = work / f"red_{fname}_{cname}_out.cmjsession"
            src.write_bytes(_redraw_snapshot_v130(special_checkpoint, pre, 76, cursor, pressed, option, dec))
            run = run_checked([ps_exe, pack_path, src, "--redraw-keeper-area-special", "--capture", dst], cwd=ROOT)
            exp = _redraw_snapshot_v130(special_checkpoint, final, 77, cursor, pressed, option, dec)
            if dst.read_bytes() != exp:
                raise RuntimeError(f"Special redraw state mismatch ({fname}/{cname})")
            reqs = [
                {"kind": int(k), "id": int(v), "slot": int(s)}
                for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", run.stdout)
            ]
            exp_reqs = [r for r in report["requests"] if r["kind"] != 1]
            if reqs != exp_reqs:
                raise RuntimeError(f"Special redraw requests mismatch ({fname}/{cname}): {reqs} != {exp_reqs}")
            redraw_cases += 1

            if fname == "last" and cname == "special":
                inter_dst = work / "red_interactive.cmjsession"
                inter_run = run_checked(
                    [ps_exe, pack_path, src, "--interactive"],
                    cwd=ROOT,
                    stdin_text=f"redraw-keeper-area-special\nsave {inter_dst}\nquit\n",
                )
                if "Error:" in inter_run.stdout or inter_dst.read_bytes() != dst.read_bytes():
                    raise RuntimeError("Interactive redraw-keeper-area-special mismatch")

    # Tail continuations (30:$D41F -> $D3A6) across single/middle/last & pressed direction samples
    tail_fixtures = (
        ("single", 1, 0, [2, 255, 255, 255], [1, 0, 0, 0]),
        ("middle", 4, 1, [2, 2, 255, 255], [1, 1, 0, 0]),
        ("last", 4, 3, [2, 4, 6, 2], [1, 0, 0, 1]),
    )
    tail_modes = (
        ("ordinary", 0, 0, (128, 129, 130, 132, 136, 192)),
        ("special", 1, 200, (128, 129, 130, 132, 136, 192)),
        ("denied", 1, 0, (128, 129, 132, 192)),
        ("cancel", 1, 0, (64, 65, 68, 127)),
    )
    for fname, count, slot, actions, subtypes in tail_fixtures:
        for mname, cursor, stamina, samples in tail_modes:
            for pressed in samples:
                raw = bytearray(seeds["active" if count == 1 else "last"])
                actor = slot + 1
                raw[0x600], raw[0x61E] = count, slot
                raw[0x601:0x606] = bytes(list(range(1, count + 1)) + [0] * (5 - count))
                raw[0x60B:0x60F] = bytes(actions)
                raw[0x606:0x60A] = bytes(subtypes)
                rec = 0x300 + 12 * actor
                raw[rec], raw[rec + 1], raw[rec + 2], raw[rec + 3] = 23, stamina & 255, stamina >> 8, 0
                raw[0x43D], raw[0x442], raw[0x44E], raw[0x1E] = 2, actor, 1, pressed

                redraw_rep, pre = trace_special_redraw(prg, raw, pressed, cursor, 1)
                dec = redraw_rep["decision"]
                unrepresented = dec["status"] != "canceled" and pre[0x61E] == count and not (pressed & 64) and bool(pressed & 15)

                src = work / f"tail_{fname}_{mname}_b{pressed}_in.cmjsession"
                dst = work / f"tail_{fname}_{mname}_b{pressed}_out.cmjsession"
                src.write_bytes(_redraw_snapshot_v130(special_checkpoint, pre, 77, cursor, pressed, 1, dec))
                proc = subprocess.run(
                    [str(ps_exe), str(pack_path), str(src), "--continue-keeper-area-special", "--capture", str(dst)],
                    cwd=str(ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=30,
                )
                if unrepresented and proc.returncode != 0:
                    if dst.exists():
                        raise RuntimeError(f"Rejected special tail wrote output ({fname}/{mname}/b{pressed})")
                    unrep_rejects += 1
                    continue
                if proc.returncode != 0:
                    raise RuntimeError(f"Special tail failed ({fname}/{mname}/b{pressed}): {proc.stderr}")

                t_rep, t_final = trace_special_tail(prg, raw, pressed, cursor, 1)
                exp_tail = _to_v130(poll_snapshot(t_final, 70), trailing=255)
                if dst.read_bytes() != exp_tail:
                    raise RuntimeError(f"Special tail state mismatch ({fname}/{mname}/b{pressed})")
                reqs = [
                    {"kind": int(k), "id": int(v), "slot": int(s)}
                    for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", proc.stdout)
                ]
                if reqs != t_rep["requests"]:
                    raise RuntimeError(f"Special tail requests mismatch ({fname}/{mname}/b{pressed})")
                tail_cases += 1

    # Special subtype retention/clear across subsequent --poll-keeper-area-defense
    probe_raw = bytearray(seeds["last"])
    probe_raw[0x61E], probe_raw[0x61F], probe_raw[0x620] = 1, 0, 0
    probe_raw[0x60B:0x60F] = bytes((4, 2, 255, 255))
    probe_raw[0x606:0x60A] = bytes((0, 1, 0, 0))
    unchanged_dir = None
    changed_dir = None
    for dir_idx in range(4):
        _, probe_final = trace_defense_poll(prg, bytearray(probe_raw), 1 << dir_idx)
        if probe_final[0x60C] == 2 and unchanged_dir is None:
            unchanged_dir = dir_idx
        elif probe_final[0x60C] not in (2, 255) and changed_dir is None:
            changed_dir = dir_idx
    if unchanged_dir is None or changed_dir is None:
        raise RuntimeError("Failed to locate unchanged and changed defense direction bits from ROM")
    for p_name, pressed in (("blink", 0), ("back", 64), ("unchanged", 1 << unchanged_dir), ("changed", 1 << changed_dir)):
        raw_p = bytearray(seeds["last"])
        raw_p[0x61E], raw_p[0x61F], raw_p[0x620] = 1, 0, 0
        raw_p[0x60B:0x60F] = bytes((4, 2, 255, 255))
        raw_p[0x606:0x60A] = bytes((0, 1, 0, 0))
        p_src = work / f"subpoll_{p_name}_in.cmjsession"
        p_dst = work / f"subpoll_{p_name}_out.cmjsession"
        p_src.write_bytes(_to_v130(poll_snapshot(raw_p, 70), trailing=255))
        p_rep, p_final = trace_defense_poll(prg, raw_p, pressed)
        p_run = run_checked([ps_exe, pack_path, p_src, "--poll-keeper-area-defense", str(pressed), "--capture", p_dst], cwd=ROOT)
        if p_dst.read_bytes() != _to_v130(poll_snapshot(p_final, 70), trailing=255):
            raise RuntimeError(f"Special subtype poll mismatch ({p_name})")
        if p_name == "unchanged" and p_final[0x607] != 1:
            raise RuntimeError("Unchanged defense action lost special subtype")
        if p_name == "changed" and p_final[0x607] != 0:
            raise RuntimeError("Changed defense action retained stale special subtype")
        reqs = [
            {"kind": int(k), "id": int(v), "slot": int(s)}
            for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", p_run.stdout)
        ]
        if reqs != p_rep["requests"]:
            raise RuntimeError(f"Special subtype poll requests mismatch ({p_name})")
        subtype_poll_cases += 1

    if not (redraw_cases and tail_cases and unrep_rejects and subtype_poll_cases):
        raise RuntimeError(
            f"Incomplete special redraw/tail coverage: redraw={redraw_cases}, tail={tail_cases}, "
            f"unrep={unrep_rejects}, subtype_poll={subtype_poll_cases}"
        )
    total = redraw_cases + tail_cases + unrep_rejects + subtype_poll_cases
    summary = (
        f"30:$D3F4/$D40C/$D41F special redraw & tail ({total} cases: "
        f"redraw={redraw_cases}, tail={tail_cases}, unrep_reject={unrep_rejects}, subtype_poll={subtype_poll_cases})"
    )
    return summary, total


def verify_area_announcement_contact_and_clock_6502(
    prg: bytes,
    seeds: Dict[str, bytearray],
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    poll_snapshot = rom_deps["poll_snapshot"]
    observe_area_attack_choice = rom_deps["observe_area_attack_choice"]
    trace_area_attack_presentation = rom_deps["trace_area_attack_presentation"]
    observe_contact = rom_deps["observe_contact"]

    announce_cases = 0
    contact_cases = 0
    clock_cases = 0
    codes_seen = set()
    clock_phases_seen = set()

    # 3a) Defender announcements (phase 80 -> 81)
    for count in (1, 4):
        for actions in ([4] * 4, [6] * 4, [2, 4, 6, 2], [5, 2, 6, 4]):
            for variant in (1, 2):
                for rnd in (0, 128):
                    raw = bytearray(seeds["active" if count == 1 else "last"])
                    ids = [2, 5, 7, 10][:count]
                    raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
                    raw[0x60B:0x60F] = bytes(actions[:count] + [255] * (4 - count))
                    raw[0x606:0x60A] = bytes([int(x == 2) for x in actions[:count]] + [0] * (4 - count))
                    raw[0x61E] = count
                    raw[0x44E], raw[0xE2] = variant, rnd
                    _, prepared = observe_area_attack_choice(prg, raw, prepare_attack=True)
                    _, entry = trace_area_attack_presentation(prg, prepared)
                    rep, after = trace_area_attack_presentation(prg, prepared, announce=True)

                    tag = f"n{count}_a{actions[0]}_{actions[-1]}_v{variant}_r{rnd}"
                    src = work / f"ann_{tag}_in.cmjsession"
                    dst = work / f"ann_{tag}_out.cmjsession"
                    src.write_bytes(_announcement_snapshot_v130(poll_snapshot, entry, 80))
                    run = run_checked(
                        [ps_exe, pack_path, src, "--announce-prepared-area-defenders", str(after[0x517]), "--capture", dst],
                        cwd=ROOT,
                    )
                    if dst.read_bytes() != _announcement_snapshot_v130(poll_snapshot, after, 81):
                        raise RuntimeError(f"Announce mismatch ({tag})")
                    reqs = [
                        {"kind": int(k), "id": int(v), "slot": int(s)}
                        for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", run.stdout)
                    ]
                    if reqs != rep["requests"][1:]:
                        raise RuntimeError(f"Announce requests mismatch ({tag})")
                    announce_cases += 1

    # 3b) First defender contact (26:$89DA->$8A28, phase 81 -> 82) + clock/resume (phase 82 -> 83/84/85)
    clock_keys = set()
    for count in (1, 4):
        for variant in (1, 2):
            seed = bytearray(seeds["active" if count == 1 else "last"])
            seed[0x61E] = count
            seed[0x44E] = variant
            seed[0x60B:0x60F] = bytes([4] * count + [255] * (4 - count))
            seed[0x606:0x60A] = bytes(4)
            _, prepared = observe_area_attack_choice(prg, seed, prepare_attack=True)
            _, announced = trace_area_attack_presentation(prg, prepared, announce=True)
            attack_cost = prepared[0x43F:0x441]

            for defense, subtype in ((2, 0), (2, 1), (4, 0)):
                for kind in (23, 32):
                    for stamina in (0, 100, 65535):
                        for attack in (1, 4, 6):
                            for power in (0, 16, 65535):
                                for first, second in ((0, 0), (255, 255)):
                                    # Keep representative slices fast while covering full 4-code matrix
                                    if count == 4 and kind == 32 and stamina == 100:
                                        continue
                                    raw = bytearray(announced)
                                    actor = raw[0x601]
                                    off = 0x300 + 12 * actor
                                    raw[off : off + 4] = bytes((kind, stamina & 255, stamina >> 8, 15))
                                    raw[0x43B] = attack
                                    raw[0x60B], raw[0x606], raw[0x616] = defense, subtype, 0
                                    raw[0x61C:0x61E] = power.to_bytes(2, "little")
                                    raw[0xE2], raw[0xE3] = first, second
                                    raw[0x43C] = 0
                                    raw[0x5FC] = 13
                                    raw[0x638] = ((raw[0x306 + 12 * 13] - 48) >> 3) * 12 + ((raw[0x308 + 12 * 13] - 80) >> 3)

                                    tag = f"n{count}_v{variant}_d{defense}s{subtype}_k{kind}_e{stamina}_a{attack}_p{power}_r{first}"
                                    src_c = work / f"cnt_{tag}_in.cmjsession"
                                    dst_c = work / f"cnt_{tag}_out.cmjsession"
                                    d_in = bytearray(_announcement_snapshot_v130(poll_snapshot, raw, 81))
                                    d_in[396:398] = attack_cost
                                    src_c.write_bytes(bytes(d_in))

                                    run_checked([ps_exe, pack_path, src_c, "--resolve-area-defender", "--capture", dst_c], cwd=ROOT)
                                    m, c = observe_contact(prg, raw)
                                    m[0x612] = c.y
                                    exp = bytearray(_announcement_snapshot_v130(poll_snapshot, bytes(m.ram[:2048]), 82, trailing=c.y))
                                    exp[396:398] = attack_cost
                                    exp[398:412] = bytes(
                                        (1, 0, defense, m[0x43E], m[0x445], m[0x32], m[0x33], m[0x43F], m[0x440], m[0x71], m[0x619], c.a, c.y, int(bool(m[0x3A] & 128)))
                                    )
                                    act = dst_c.read_bytes()
                                    if act != bytes(exp):
                                        raise RuntimeError(f"Area defender contact mismatch ({tag})")
                                    codes_seen.add(c.y)
                                    contact_cases += 1

                                    if contact_cases == 1:
                                        if subprocess.run(
                                            [str(ps_exe), str(pack_path), str(dst_c), "--resolve-area-defender"],
                                            cwd=str(ROOT),
                                            capture_output=True,
                                            timeout=30,
                                        ).returncode == 0:
                                            raise RuntimeError("Replayed --resolve-area-defender charged stamina twice")
                                        inter_c = work / "cnt_interactive.cmjsession"
                                        inter_r = run_checked(
                                            [ps_exe, pack_path, src_c, "--interactive"],
                                            cwd=ROOT,
                                            stdin_text=f"resolve-area-defender\nsave {inter_c}\nquit\n",
                                        )
                                        if "Error:" in inter_r.stdout or inter_c.read_bytes() != act:
                                            raise RuntimeError("Interactive resolve-area-defender mismatch")

                                    clk_key = (variant, defense, c.y, first)
                                    if clk_key not in clock_keys and len(clock_keys) < 6:
                                        clock_keys.add(clk_key)
                                        for lbl, rem, ext, elap in (
                                            ("normal", 449, 0, 0),
                                            ("added", 1, 5, 0),
                                            ("period-end", 0, 0, 0),
                                            ("overtime", 0, 100, 0),
                                            ("elapsed-wrap", 449, 0, 255),
                                        ):
                                            clk_raw = bytearray(raw)
                                            clk_raw[0x5F7:0x5F9] = rem.to_bytes(2, "little")
                                            clk_raw[0x5F9] = ext
                                            clk_raw[0x5FF] = elap
                                            clk_raw[0x449], clk_raw[0x44A] = 128, 2
                                            for keeper in (0, 11):
                                                at = 0x300 + 12 * keeper
                                                clk_raw[at + 5 : at + 8] = bytes((2, 7, 3))
                                                clk_raw[at + 10] = 5
                                            orig_m, orig_c = observe_contact(prg, clk_raw)
                                            orig_m[0x612] = orig_c.y
                                            ent_b = bytearray(_announcement_snapshot_v130(poll_snapshot, bytes(orig_m.ram[:2048]), 82, trailing=orig_c.y))
                                            ent_b[396:412] = exp[396:412]
                                            c_src = work / f"clk_{tag}_{lbl}_in.cmjsession"
                                            c_dst = work / f"clk_{tag}_{lbl}_out.cmjsession"
                                            c_src.write_bytes(bytes(ent_b))
                                            run_checked([ps_exe, pack_path, c_src, "--advance-area-contact-clock", "--capture", c_dst], cwd=ROOT)
                                            after_clk, clk_ph = _observe_contact_clock(prg, bytes(clk_raw), rom_deps)
                                            w_clk = bytearray(_announcement_snapshot_v130(poll_snapshot, after_clk, clk_ph, trailing=orig_c.y))
                                            w_clk[396:412] = exp[396:412]
                                            if c_dst.read_bytes() != bytes(w_clk):
                                                raise RuntimeError(f"Area contact clock mismatch ({tag}/{lbl})")
                                            clock_phases_seen.add(clk_ph)
                                            clock_cases += 1

                                            if clk_ph == 84:
                                                res_dst = work / f"clk_{tag}_{lbl}_res.cmjsession"
                                                run_checked([ps_exe, pack_path, c_dst, "--resume-area-contact-clock", "--capture", res_dst], cwd=ROOT)
                                                w_res = bytearray(w_clk)
                                                w_res[258] = 83
                                                if res_dst.read_bytes() != bytes(w_res):
                                                    raise RuntimeError(f"Area contact clock resume mismatch ({tag}/{lbl})")
                                            elif subprocess.run(
                                                [str(ps_exe), str(pack_path), str(c_dst), "--resume-area-contact-clock"],
                                                cwd=str(ROOT),
                                                capture_output=True,
                                                timeout=30,
                                            ).returncode == 0:
                                                raise RuntimeError(f"Unpaused contact clock resumed ({tag}/{lbl})")

    if codes_seen != set(range(4)):
        raise RuntimeError(f"Incomplete area contact result coverage: {sorted(codes_seen)}")
    if clock_phases_seen != {83, 84, 85}:
        raise RuntimeError(f"Incomplete area contact clock phases: {sorted(clock_phases_seen)}")

    total = announce_cases + contact_cases + clock_cases
    summary = (
        f"26:$89D5/$89DA->$8A28/$8A3F/30:$D214/$DA98 announcement, contact & clock "
        f"({total} cases: announce={announce_cases}, contact={contact_cases} codes=0..3, clock={clock_cases})"
    )
    return summary, total


def verify_area_defense_and_contact_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "defensive-move-inspection-tests",
        "defense-affordability-tests",
        "defender-selection-tests",
        "defender-sequence-tests",
        "defender-outcome-tests",
        "defender-tests",
        "prepared-defender-sequence-tests",
        "classic-area-menu-session-tests",
        "classic-away-area-menu-session-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ area-defense, affordability & defender-contact suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; area defense options, redraw & contact parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); area defense options & contact parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "captain-phase-session",
            "defensive-move-inspection-tests",
            "defense-affordability-tests",
            "defender-selection-tests",
            "defender-sequence-tests",
            "defender-outcome-tests",
            "defender-tests",
            "prepared-defender-sequence-tests",
            "classic-area-menu-session-tests",
            "classic-away-area-menu-session-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_area_contact_original import observe_contact
    from check_area_defense_poll_original import defense_entries, poll_snapshot
    from check_area_defense_special_poll_original import checkpoint as special_checkpoint
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_area_attack_choice import observe_area_attack_choice
    from trace_area_attack_presentation import trace_area_attack_presentation
    from trace_area_defense_poll import trace_defense_poll
    from trace_area_defense_special_redraw import trace_special_redraw
    from trace_area_defense_special_resolve import trace_special_resolution
    from trace_area_defense_special_tail import trace_special_tail
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "poll_snapshot": poll_snapshot,
        "special_checkpoint": special_checkpoint,
        "trace_defense_poll": trace_defense_poll,
        "trace_special_resolution": trace_special_resolution,
        "trace_special_redraw": trace_special_redraw,
        "trace_special_tail": trace_special_tail,
        "observe_area_attack_choice": observe_area_attack_choice,
        "trace_area_attack_presentation": trace_area_attack_presentation,
        "observe_contact": observe_contact,
    }
    base = _build_keeper_base_ram(prg, rom_deps)
    seeds = dict(defense_entries(prg, base))

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite55_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_area_defense_options_and_registration_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_defense_options_and_registration", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_area_defense_special_redraw_and_tail_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_defense_special_redraw_and_tail", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_area_announcement_contact_and_clock_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_announcement_contact_and_clock", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_area_defense_and_contact_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_area_defense_and_contact_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 area defense options, special redraw & contact clock parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 raw defensive special availability & ordinary registration (28:$8224/30:$D3D4->$D3A6)...",
                "[2/4] Verifying 6502 area defense special redraw, tail & subtype polling (30:$D3F4/$D40C/$D41F)...",
                "[3/4] Verifying 6502 area defender announcement, contact & contact clock (26:$89D5/$89DA->$8A3F/30:$D214/$DA98)...",
                "[4/4] Verifying 9 C++ area-defense, affordability & defender-contact regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
