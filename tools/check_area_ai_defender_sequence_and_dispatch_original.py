#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 57):
Opponent area-attack AI choice & preparation (`28:$81A0/$8301`, `26:$8B8F->$897D/$8980`),
area-defender sequence loop, action 5/6 skip & result presentation (`26:$89DA->$8A3F`),
and area prefix clock, final area dispatch & selected recovery (`26:$8A5D->$8A72`,
`30:$D214/$DA98`, `30:$C606`, `26:$8C31/$8BDF`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 28 `$81A0/$8301` + Bank 26 `$8B8F->$897D/$8980` opponent area AI
        action choice (`--choose-keeper-area-action`), numeric preparation
        (`--prepare-opponent-area-attack`), and defense-entry announcement setup
        (`--begin-prepared-area-defense`) across player types, ball variants,
        formations, RNG pairs, replay rejections & `--interactive` parity.
  [2/4] 6502 Bank 26 `$89DA->$8A3F` complete multi-defender sequence loop
        (`--resolve-area-defender`, `--advance-area-contact-clock`,
        `--present-area-contact-result`, `--advance-area-defender`,
        `--skip-area-defender`) across 1/4 defenders, actions 2/4/5/6, result codes
        0..3, completed-sequence replay rejections & `--interactive` chains.
  [3/4] 6502 Bank 26 `$8A5D->$8A60` + Bank 30 `$D214/$DA98` area prefix clock
        (`--advance-area-prefix-clock`, `--advance-profiled-area-prefix-clock`,
        `--resume-area-prefix-clock`), Bank 26 `$8A6F->$8A72` + Bank 30 `$C606`
        final area dispatch (`--dispatch-area-result` routes 0/2/3), and Bank 26
        `$8C31/$8BDF` selected recovery (`--recover-area-result`) + malformed/replay
        rejections.
  [4/4] 8 C++ area-AI, opponent-area-shot, area-shot-continuation, area-shot-terminal,
        defender-sequence & away-area runtime regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 57
SUITE_NAME = "area_ai_defender_sequence_and_dispatch"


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


def _ai_snapshot(
    poll_snapshot: Any,
    ram: bytes,
    phase: int,
    *,
    action_taken: int,
    cost: bytes = b"\x00\x00",
) -> bytes:
    data = bytearray(poll_snapshot(ram, phase))
    data[393:396] = bytes(
        (
            1,
            ram[0x5FC] if action_taken == 1 else 0,
            ram[0x638] if action_taken == 1 else 0,
        )
    )
    if phase >= 79:
        data[396:398] = cost
    return _to_v130(bytes(data), trailing=0 if phase >= 80 else 255)


def _sequence_snapshot(
    poll_snapshot: Any,
    ram: bytes,
    phase: int,
    cost: bytes,
    *,
    comparison: Optional[dict] = None,
    cursor: Optional[int] = None,
    sequence_result: Optional[int] = None,
) -> bytes:
    data = bytearray(poll_snapshot(ram, phase))
    action = ram[0x43B]
    data[393:396] = bytes((1, ram[0x5FC] if action == 1 else 0, ram[0x638] if action == 1 else 0))
    data[396:398] = cost
    index = ram[0x616] if cursor is None else cursor
    if comparison is not None:
        c = comparison
        data[398:412] = bytes(
            (
                1,
                index,
                ram[0x60B + index],
                c["subtype"],
                c["effect"],
                c["power"] & 255,
                c["power"] >> 8,
                c["cost"] & 255,
                c["cost"] >> 8,
                c["strength"],
                c["loss"],
                c["score"],
                c["result"],
                c["weakened"],
            )
        )
    else:
        data[398:412] = bytes(14)
    data[412] = index
    final_result = (
        0
        if phase == 81
        else comparison["result"]
        if comparison is not None
        else ram[0x612]
    )
    if sequence_result is not None:
        final_result = sequence_result
    if phase in (87, 88, 90, 91, 92) and final_result > 1:
        final_result = 0
    if final_result > 3:
        final_result = 255
    return _to_v130(bytes(data), trailing=final_result)


def _observe_prefix_clock_6502(prg: bytes, raw: bytes, rom_deps: dict) -> Tuple[bytes, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m.ram[:0x1A] = bytes(0x1A)
    for addr, value in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50),
        (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        m[addr] = value
    m[0x23] = m[0x22] | 7
    m.select = m[0x23]
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x8A5D, 0x50, c.UNUSED
    frames = 0
    for _ in range(200000):
        bank = m.bank_at(c.pc)
        if bank == 26 and c.pc == 0x8A60:
            return bytes(m.ram[:2048]), 0
        if bank == 30 and c.pc in (0xD214, 0xDA98):
            return bytes(m.ram[:2048]), 1 if c.pc == 0xD214 else 2
        if c.pc < 0x8000:
            raise RuntimeError(f"Area prefix clock left PRG at ${c.pc:04X}")
        if c.pc == 0xCAAE:
            m[0x1B] |= 128
            m[0x515] = 0
            if m[0x498]:
                m[0x498] -= 1
            frames += 1
            if frames > 60:
                raise RuntimeError("Area prefix clock frame bound exceeded")
        c.step()
    raise RuntimeError("Area prefix clock instruction bound exceeded")


def _observe_area_dispatch_6502(prg: bytes, raw: bytes, rom_deps: dict) -> bytes:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    m = ObservedCartridge(prg, raw, None, set())
    m.ram[:0x1A] = bytes(0x1A)
    for addr, value in (
        (0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27), (5, 1), (6, 0x50),
        (7, 26), (8, 27), (0x191, 0x85), (0x192, 0xEB), (0x24, 26), (0x25, 27),
    ):
        m[addr] = value
    m[0x23] = m[0x22] | 7
    m.select = m[0x23]
    m.registers[6:8] = [26, 27]
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x8A6F, 0x50, c.UNUSED
    frames = 0
    for _ in range(2000000):
        if m.bank_at(c.pc) == 26 and c.pc == 0x8A72:
            return bytes(m.ram[:2048])
        if c.pc < 0x8000:
            raise RuntimeError(f"Area dispatch left PRG at ${c.pc:04X}")
        if c.pc == 0xCAAE:
            m[0x1B] |= 128
            m[0x515] = 0
            if m[0x498]:
                m[0x498] -= 1
            frames += 1
            if frames > 2000:
                raise RuntimeError("Area dispatch frame bound exceeded")
        c.step()
    raise RuntimeError("Area dispatch instruction bound exceeded")


def verify_area_ai_choice_prep_and_entry_6502(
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

    base = bytearray(seeds["last"])
    base[0x61E] = 4
    base[0x60B:0x60F] = bytes([4] * 4)
    base[0x606:0x60A] = bytes(4)

    actions_seen = set()
    cases = 0
    replay_rejected = False
    interactive_checked = False

    for kind in (35, 50, 70, 117):
        for variant in (1, 2):
            for pattern in (0, 2):
                for first, second in ((0, 0), (1, 255), (128, 255), (255, 0)):
                        raw = bytearray(base)
                        actor = raw[0x441]
                        raw[0x300 + 12 * actor : 0x304 + 12 * actor] = bytes((kind, 0, 0, 15))
                        raw[0x44E], raw[0xE2], raw[0xE3] = variant, first, second
                        for idx in range(10):
                            px = 80 if pattern == 0 else 160 if pattern == 1 else 60 + 10 * idx
                            py = 80 + 8 * idx
                            raw[0x306 + 12 * (12 + idx)] = px
                            raw[0x308 + 12 * (12 + idx)] = py

                        tag = f"t{kind}_v{variant}_p{pattern}_r{first}_{second}"
                        src = work / f"ai_{tag}_in.cmjsession"
                        chosen = work / f"ai_{tag}_chosen.cmjsession"
                        prepared = work / f"ai_{tag}_prep.cmjsession"
                        entry = work / f"ai_{tag}_entry.cmjsession"
                        src.write_bytes(_to_v130(poll_snapshot(raw, 72)))

                        report, final_ai = observe_area_attack_choice(prg, raw)
                        run_checked([ps_exe, pack_path, src, "--choose-keeper-area-action", "--capture", chosen], cwd=ROOT)
                        exp_ai = _ai_snapshot(poll_snapshot, final_ai, 78, action_taken=report["action"])
                        if chosen.read_bytes() != exp_ai:
                            raise RuntimeError(f"Area AI choice mismatch ({tag})")

                        _, raw_prep = observe_area_attack_choice(prg, raw, prepare_attack=True)
                        run_checked([ps_exe, pack_path, chosen, "--prepare-opponent-area-attack", "--capture", prepared], cwd=ROOT)
                        exp_prep = _ai_snapshot(
                            poll_snapshot,
                            raw_prep,
                            79,
                            action_taken=report["action"],
                            cost=raw_prep[0x43F:0x441],
                        )
                        if prepared.read_bytes() != exp_prep:
                            raise RuntimeError(f"Area attack prep mismatch ({tag})")

                        pres_rep, raw_pres = trace_area_attack_presentation(prg, raw_prep)
                        pres_run = run_checked(
                            [ps_exe, pack_path, prepared, "--begin-prepared-area-defense", "--capture", entry],
                            cwd=ROOT,
                        )
                        exp_entry = _ai_snapshot(
                            poll_snapshot,
                            raw_pres,
                            80,
                            action_taken=report["action"],
                            cost=raw_pres[0x43F:0x441],
                        )
                        if entry.read_bytes() != exp_entry:
                            raise RuntimeError(f"Area defense entry mismatch ({tag})")
                        reqs = [
                            {"kind": int(k), "id": int(v), "slot": int(s)}
                            for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", pres_run.stdout)
                        ]
                        if reqs != pres_rep["requests"]:
                            raise RuntimeError(f"Area defense entry requests mismatch ({tag}): {reqs} != {pres_rep['requests']}")

                        if not replay_rejected:
                            for flag, bad_src in (
                                ("--choose-keeper-area-action", chosen),
                                ("--prepare-opponent-area-attack", prepared),
                                ("--begin-prepared-area-defense", entry),
                            ):
                                if subprocess.run(
                                    [str(ps_exe), str(pack_path), str(bad_src), flag],
                                    cwd=str(ROOT),
                                    capture_output=True,
                                    timeout=30,
                                ).returncode == 0:
                                    raise RuntimeError(f"Replay of {flag} unexpectedly accepted")
                            replay_rejected = True

                        if not interactive_checked:
                            inter_out = work / "ai_interactive.cmjsession"
                            inter_run = run_checked(
                                [ps_exe, pack_path, src, "--interactive"],
                                cwd=ROOT,
                                stdin_text=f"choose-keeper-area-action\nprepare-opponent-area-attack\nbegin-prepared-area-defense\nsave {inter_out}\nquit\n",
                            )
                            if "Error:" in inter_run.stdout or inter_out.read_bytes() != exp_entry:
                                raise RuntimeError("Interactive AI -> prep -> defense-entry chain mismatch")
                            interactive_checked = True

                        actions_seen.add(report["action"])
                        cases += 1

    if not actions_seen.issuperset({1, 6}):
        raise RuntimeError(f"Unexpectedly narrow area AI actions observed: {sorted(actions_seen)}")
    return f"28:$81A0/$8301->26:$8B8F/$897D/$8980 area AI choice, prep & defense entry ({cases} chains, actions={sorted(actions_seen)})", cases


def verify_area_defender_sequence_and_skip_6502(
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
    trace_area_sequence = rom_deps["trace_area_sequence"]
    observe_contact = rom_deps["observe_contact"]

    patterns = (
        (4, 4, 4, 4),
        (2, 4, 2, 4),
        (5, 6, 5, 6),
        (6, 4, 5, 2),
        (2, 6, 4, 5),
        (5, 5, 4, 6),
    )
    codes_seen = set()
    slots_seen = set()
    contacts = 0
    skips = 0
    sequences = 0
    interactive_checked = False

    for count in (1, 4):
        for variant in (1, 2):
            seed = bytearray(seeds["active" if count == 1 else "last"])
            seed[0x600], seed[0x61E], seed[0x44E] = count, count, variant
            ids = [2, 5, 7, 10][:count]
            seed[0x601:0x606] = bytes(ids + [0] * (5 - count))
            seed[0x60B:0x60F] = bytes([4] * count + [255] * (4 - count))
            seed[0x606:0x60A] = bytes(4)
            _, prepared = observe_area_attack_choice(prg, seed, prepare_attack=True)
            _, base = trace_area_attack_presentation(prg, prepared, announce=True)
            cost = prepared[0x43F:0x441]

            for pat_idx, pattern in enumerate(patterns):
                if count == 4 and pat_idx in (1, 3, 4):
                    continue
                for attack in (1, 6):
                    grid = ((0, 0), (8, 0), (16, 255), (65535, 255)) if count == 1 else ((0, 255), (65535, 0))
                    for power, rnd in grid:
                            raw = bytearray(base)
                            raw[0x43B], raw[0x43C], raw[0x612], raw[0x616] = attack, 0, 0, 0
                            raw[0x60B:0x60F] = bytes(list(pattern[:count]) + [255] * (4 - count))
                            raw[0x606:0x60A] = bytes(
                                [int(act == 2 and pat_idx % 2 == 0) for act in pattern[:count]]
                                + [0] * (4 - count)
                            )
                            for idx, pid in enumerate(ids):
                                raw[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes(
                                    (23 if idx % 2 == 0 else 32, 0 if pat_idx == 4 else 100, 0, 15)
                                )
                            raw[0x61C:0x61E] = power.to_bytes(2, "little")
                            raw[0xE2], raw[0xE3] = rnd, rnd
                            raw[0x5F7:0x5F9] = (449).to_bytes(2, "little")
                            raw[0x5F9] = 0
                            raw[0x517] = 0 if rnd == 0 else 64
                            raw[0x5FC] = 13
                            raw[0x638] = ((raw[0x306 + 12 * 13] - 48) >> 3) * 12 + ((raw[0x308 + 12 * 13] - 80) >> 3)

                            tag = f"n{count}_v{variant}_p{pat_idx}_a{attack}_w{power}_r{rnd}"
                            src = work / f"seq_{tag}_entry.cmjsession"
                            src.write_bytes(_sequence_snapshot(poll_snapshot, raw, 81, cost, cursor=0))
                            commands: List[str] = []
                            last_result = 0
                            final_bytes = b""

                            for cursor in range(count):
                                action = raw[0x60B + cursor]
                                slots_seen.add(cursor)
                                nxt = work / f"seq_{tag}_s{cursor}_next.cmjsession"
                                if action in (5, 6):
                                    rep, after, _ = trace_area_sequence(prg, raw, until="next", cursor=cursor)
                                    phase = 87 if rep["boundary"] == "next_defender" else 88
                                    run = run_checked([ps_exe, pack_path, src, "--skip-area-defender", "--capture", nxt], cwd=ROOT)
                                    commands.append("skip-area-defender")
                                    actual = nxt.read_bytes()
                                    expected = _sequence_snapshot(poll_snapshot, after, phase, cost, sequence_result=last_result)
                                    if actual != expected:
                                        raise RuntimeError(f"Area skip mismatch ({tag}/s{cursor})")
                                    reqs = [
                                        {"kind": int(k), "id": int(v), "slot": int(s)}
                                        for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", run.stdout)
                                    ]
                                    if reqs != rep["requests"]:
                                        raise RuntimeError(f"Area skip requests mismatch ({tag}/s{cursor})")
                                    skips += 1
                                else:
                                    c_path = work / f"seq_{tag}_s{cursor}_c.cmjsession"
                                    k_path = work / f"seq_{tag}_s{cursor}_k.cmjsession"
                                    p_path = work / f"seq_{tag}_s{cursor}_p.cmjsession"

                                    run_checked([ps_exe, pack_path, src, "--resolve-area-defender", "--capture", c_path], cwd=ROOT)
                                    commands.append("resolve-area-defender")
                                    m, c = observe_contact(prg, raw)
                                    m[0x612] = c.y
                                    comp = {
                                        "power": m[0x32] | (m[0x33] << 8),
                                        "cost": m[0x43F] | (m[0x440] << 8),
                                        "effect": m[0x445],
                                        "strength": m[0x71],
                                        "loss": m[0x619],
                                        "score": c.a,
                                        "result": c.y,
                                        "subtype": m[0x43E],
                                        "weakened": int(bool(m[0x3A] & 128)),
                                    }
                                    last_result = c.y
                                    if c_path.read_bytes() != _sequence_snapshot(poll_snapshot, bytes(m.ram[:2048]), 82, cost, comparison=comp):
                                        raise RuntimeError(f"Sequence contact mismatch ({tag}/s{cursor})")
                                    codes_seen.add(c.y)

                                    clk_rep, clk_raw, _ = trace_area_sequence(prg, raw, until="clock", cursor=cursor)
                                    if clk_rep["boundary"] != "clock_done":
                                        raise RuntimeError("Unexpected added-time pause during normal sequence loop")
                                    run_checked([ps_exe, pack_path, c_path, "--advance-area-contact-clock", "--capture", k_path], cwd=ROOT)
                                    commands.append("advance-area-contact-clock")
                                    if k_path.read_bytes() != _sequence_snapshot(poll_snapshot, clk_raw, 83, cost, comparison=comp):
                                        raise RuntimeError(f"Sequence clock mismatch ({tag}/s{cursor})")

                                    pres_rep, pres_raw, _ = trace_area_sequence(prg, raw, cursor=cursor)
                                    if pres_rep["boundary"] != "presented":
                                        raise RuntimeError("Expected presented boundary in area sequence")
                                    pres_run = run_checked([ps_exe, pack_path, k_path, "--present-area-contact-result", "--capture", p_path], cwd=ROOT)
                                    commands.append("present-area-contact-result")
                                    if p_path.read_bytes() != _sequence_snapshot(poll_snapshot, pres_raw, 86, cost, comparison=comp):
                                        raise RuntimeError(f"Sequence presentation mismatch ({tag}/s{cursor})")
                                    pres_reqs = [
                                        {"kind": int(k), "id": int(v), "slot": int(s)}
                                        for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", pres_run.stdout)
                                    ]
                                    if pres_reqs != pres_rep["requests"]:
                                        raise RuntimeError(f"Sequence result presentation requests mismatch ({tag}/s{cursor})")

                                    rep, after, _ = trace_area_sequence(prg, raw, until="next", cursor=cursor)
                                    phase = {"next_defender": 87, "prefix_done": 88, "terminal_result": 89}[rep["boundary"]]
                                    adv_run = run_checked([ps_exe, pack_path, p_path, "--advance-area-defender", "--capture", nxt], cwd=ROOT)
                                    commands.append("advance-area-defender")
                                    actual = nxt.read_bytes()
                                    expected = _sequence_snapshot(
                                        poll_snapshot,
                                        after,
                                        phase,
                                        cost,
                                        comparison=comp if phase == 89 else None,
                                        sequence_result=last_result,
                                    )
                                    if actual != expected:
                                        raise RuntimeError(f"Sequence advance mismatch ({tag}/s{cursor})")
                                    adv_reqs = [
                                        {"kind": int(k), "id": int(v), "slot": int(s)}
                                        for k, v, s in re.findall(r"Presentation request (\d+) \| id (\d+) \| slot (\d+)", adv_run.stdout)
                                    ]
                                    if adv_reqs != rep["requests"][2:]:
                                        raise RuntimeError(f"Sequence advance requests mismatch ({tag}/s{cursor})")
                                    contacts += 1

                                final_bytes = actual
                                if phase in (88, 89):
                                    if sequences == 0:
                                        for bad_op in (
                                            "--resolve-area-defender",
                                            "--skip-area-defender",
                                            "--advance-area-defender",
                                            "--present-area-contact-result",
                                        ):
                                            if subprocess.run(
                                                [str(ps_exe), str(pack_path), str(nxt), bad_op],
                                                cwd=str(ROOT),
                                                capture_output=True,
                                                timeout=30,
                                            ).returncode == 0:
                                                raise RuntimeError(f"Completed sequence accepted replay of {bad_op}")
                                    break
                                src = nxt
                                raw = bytearray(after)
                            else:
                                raise RuntimeError(f"Sequence did not terminate ({tag})")

                            if not interactive_checked and count == 4:
                                inter_out = work / f"seq_{tag}_inter.cmjsession"
                                inter_run = run_checked(
                                    [ps_exe, pack_path, work / f"seq_{tag}_entry.cmjsession", "--interactive"],
                                    cwd=ROOT,
                                    stdin_text="\n".join([*commands, f"save {inter_out}", "quit", ""]),
                                )
                                if "Error:" in inter_run.stdout or inter_out.read_bytes() != final_bytes:
                                    raise RuntimeError(f"Interactive sequence chain mismatch ({tag})")
                                interactive_checked = True
                            sequences += 1

    if codes_seen != {0, 1, 2, 3} or slots_seen != {0, 1, 2, 3}:
        raise RuntimeError(f"Incomplete sequence coverage: codes={sorted(codes_seen)}, slots={sorted(slots_seen)}")
    return f"26:$89DA->$8A3F multi-defender sequences ({sequences} chains, contacts={contacts}, skips={skips}, codes=0..3, slots=0..3)", sequences


def verify_area_prefix_clock_dispatch_and_recovery_6502(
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
    trace_area_sequence = rom_deps["trace_area_sequence"]
    trace_recovery = rom_deps["trace_recovery"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    seed = bytearray(seeds["active"])
    seed[0x61E] = 1
    seed[0x60B:0x60F] = bytes((6, 255, 255, 255))
    seed[0x606:0x60A] = bytes(4)
    for pid in (*range(1, 11), *range(12, 22)):
        seed[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes((23, 100, 0, 15))
    _, prepared = observe_area_attack_choice(prg, seed, prepare_attack=True)
    _, entry = trace_area_attack_presentation(prg, prepared, announce=True)
    _, prefix_raw, _ = trace_area_sequence(prg, entry, until="next")
    cost = prepared[0x43F:0x441]

    ref = ObservedCartridge(prg, prefix_raw, None, set())
    ref.registers[6:8] = [26, 27]

    prefix_cases = 0
    prefix_boundaries = set()
    resumed_cases = 0
    clocked_normal_raw: Optional[bytes] = None

    for action in (1, 4, 6):
        elapsed = int(ref[0x908E + action])
        for rem, ext, rnd in ((449, 0, 0), (1, 5, 255), (0, 0, 0), (0, 100, 255)):
            raw = bytearray(prefix_raw)
            raw[0x43B], raw[0x43C] = action, 0
            raw[0x5F7:0x5F9] = rem.to_bytes(2, "little")
            raw[0x5F9] = ext
            raw[0xE2] = rnd
            raw[0x5FF] = 255
            raw[0x5FC] = 13
            raw[0x638] = ((raw[0x306 + 12 * 13] - 48) >> 3) * 12 + ((raw[0x308 + 12 * 13] - 80) >> 3)
            raw[0x449], raw[0x44A] = 128, 2
            for keeper in (0, 11):
                off = 0x300 + 12 * keeper
                raw[off + 5 : off + 8] = bytes((2, 7, 3))
                raw[off + 10] = 5

            tag = f"a{action}_t{rem}_e{ext}_r{rnd}"
            src = work / f"pfx_{tag}_in.cmjsession"
            dst_man = work / f"pfx_{tag}_man.cmjsession"
            dst_auto = work / f"pfx_{tag}_auto.cmjsession"
            src.write_bytes(_sequence_snapshot(poll_snapshot, raw, 88, cost))

            orig_after, bnd = _observe_prefix_clock_6502(prg, bytes(raw), rom_deps)
            wanted = _sequence_snapshot(poll_snapshot, orig_after, 90 + bnd, cost)

            run_checked([ps_exe, pack_path, src, "--advance-area-prefix-clock", str(elapsed), "--capture", dst_man], cwd=ROOT)
            run_checked([ps_exe, pack_path, src, "--advance-profiled-area-prefix-clock", "--capture", dst_auto], cwd=ROOT)
            if dst_man.read_bytes() != wanted or dst_auto.read_bytes() != wanted:
                raise RuntimeError(f"Area prefix clock mismatch ({tag}, bnd={bnd})")

            if bnd == 0 and clocked_normal_raw is None:
                clocked_normal_raw = orig_after
            if bnd == 1:
                resumed = work / f"pfx_{tag}_resumed.cmjsession"
                run_checked([ps_exe, pack_path, dst_auto, "--resume-area-prefix-clock", "--capture", resumed], cwd=ROOT)
                if resumed.read_bytes() != _sequence_snapshot(poll_snapshot, orig_after, 90, cost):
                    raise RuntimeError(f"Area prefix clock resume mismatch ({tag})")
                resumed_cases += 1

            prefix_boundaries.add(bnd)
            prefix_cases += 1

    if prefix_boundaries != {0, 1, 2}:
        raise RuntimeError(f"Missing area prefix clock boundaries: {sorted(prefix_boundaries)}")

    # Dispatch route 0 (unopposed prefix_clock_done -> phase 93)
    dispatch_cases = 0
    recovery_cases = 0
    recovery_boundaries = set()
    routes_seen = set()

    assert clocked_normal_raw is not None
    for elapsed in (0, 4, 255):
        for first, second in ((0, 0), (255, 255)):
            raw = bytearray(clocked_normal_raw)
            raw[0x5FF] = elapsed
            raw[0xE2], raw[0xE3] = first, second
            tag = f"r0_e{elapsed}_r{first}_{second}"
            src = work / f"disp_{tag}_in.cmjsession"
            dst = work / f"disp_{tag}_out.cmjsession"
            src.write_bytes(_sequence_snapshot(poll_snapshot, raw, 90, cost))
            run = run_checked([ps_exe, pack_path, src, "--dispatch-area-result", "--capture", dst], cwd=ROOT)
            m_route = re.search(r"route (\d+)", run.stdout)
            final = _observe_area_dispatch_6502(prg, bytes(raw), rom_deps)
            exp = _sequence_snapshot(poll_snapshot, final, 90, cost)
            act = dst.read_bytes()
            if not m_route or m_route.group(1) != "0" or act[258] != 93 or act[11:250] != exp[11:250]:
                raise RuntimeError(f"Area dispatch route 0 mismatch ({tag})")
            routes_seen.add(0)
            dispatch_cases += 1

    # Dispatch route 2 (recovery -> --recover-area-result) & route 3 (action=2 capture -> phase 1)
    for power, def_act in ((0, 2), (0, 4), (8, 2), (8, 4)):
        raw = bytearray(entry)
        actor = raw[0x601]
        raw[0x300 + 12 * actor : 0x304 + 12 * actor] = bytes((23, 100, 0, 15))
        raw[0x60B], raw[0x606], raw[0x43B], raw[0x43C] = def_act, 0, 4, 0
        raw[0x61C:0x61E] = power.to_bytes(2, "little")
        raw[0xE2], raw[0xE3] = 255, 255
        raw[0x5F7:0x5F9] = (449).to_bytes(2, "little")
        raw[0x5F9] = 0
        rep, term_raw, _ = trace_area_sequence(prg, raw, until="next")
        if rep["boundary"] != "terminal_result" or rep["comparison"]["result"] not in (2, 3):
            raise RuntimeError("Expected terminal result 2/3 for area dispatch verification")
        comp = rep["comparison"]
        result = comp["result"]
        want_route = 3 if result == 3 and def_act == 2 else 2

        for elapsed in (0, 15, 255):
            for first, second in ((0, 0), (255, 255)):
                d_raw = bytearray(term_raw)
                d_raw[0x5FF] = elapsed
                d_raw[0xE2], d_raw[0xE3] = first, second
                tag = f"p{power}_c{result}_d{def_act}_e{elapsed}_r{first}_{second}"
                src = work / f"disp_{tag}_in.cmjsession"
                dst = work / f"disp_{tag}_out.cmjsession"
                src.write_bytes(_sequence_snapshot(poll_snapshot, d_raw, 89, cost, comparison=comp))

                run = run_checked([ps_exe, pack_path, src, "--dispatch-area-result", "--capture", dst], cwd=ROOT)
                m_route = re.search(r"route (\d+)", run.stdout)
                final = _observe_area_dispatch_6502(prg, bytes(d_raw), rom_deps)
                exp = bytearray(_sequence_snapshot(poll_snapshot, final, 89, cost, comparison=comp))
                if want_route == 3:
                    exp[11 + 9] = 0
                    exp[11 + 10] = d_raw[0x601 + d_raw[0x616]]
                want_phase = 1 if want_route == 3 else 94
                act = dst.read_bytes()
                if not m_route or m_route.group(1) != str(want_route) or act[258] != want_phase or act[11:250] != exp[11:250]:
                    raise RuntimeError(f"Area dispatch route {want_route} mismatch ({tag})")
                routes_seen.add(want_route)
                dispatch_cases += 1

                if want_route == 2:
                    rec_dst = work / f"disp_{tag}_rec.cmjsession"
                    run_checked([ps_exe, pack_path, dst, "--recover-area-result", "--capture", rec_dst], cwd=ROOT)
                    rec_rep, rec_raw = trace_recovery(prg, final, selected_recovery=True)
                    bnd = rec_rep["boundary"]
                    exp_rec = _sequence_snapshot(poll_snapshot, rec_raw, 89, cost, comparison=comp)
                    act_rec = rec_dst.read_bytes()
                    if bnd == "recovered_owner_handoff":
                        if act_rec[258] != 95 or act_rec[11:250] != exp_rec[11:250]:
                            raise RuntimeError(f"Area recovered-owner mismatch ({tag})")
                    elif bnd == "boundary_restart":
                        if act_rec[258] != 5 or act_rec[20:25] != exp_rec[20:25]:
                            raise RuntimeError(f"Area boundary-restart mismatch ({tag})")
                    else:
                        raise RuntimeError(f"Unexpected area recovery boundary {bnd}")
                    recovery_boundaries.add(bnd)
                    recovery_cases += 1

                    if recovery_cases == 1:
                        if subprocess.run(
                            [str(ps_exe), str(pack_path), str(rec_dst), "--recover-area-result"],
                            cwd=str(ROOT),
                            capture_output=True,
                            timeout=30,
                        ).returncode == 0:
                            raise RuntimeError("Replayed --recover-area-result unexpectedly accepted")

    if routes_seen != {0, 2, 3}:
        raise RuntimeError(f"Incomplete area dispatch routes: {sorted(routes_seen)}")
    total = prefix_cases + dispatch_cases + recovery_cases
    return (
        f"26:$8A5D/$8A6F->30:$D214/$DA98/$C606->26:$8C31/$8BDF prefix clock, dispatch & recovery "
        f"({total} cases: prefix={prefix_cases} resumed={resumed_cases}, dispatch={dispatch_cases} routes={sorted(routes_seen)}, recovery={recovery_cases} {sorted(recovery_boundaries)})",
        total,
    )


def verify_area_ai_and_dispatch_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "ai-action-candidate-tests",
        "opponent-area-shot-session-tests",
        "area-shot-continuation-tests",
        "area-shot-terminal-tests",
        "area-shot-pipeline-tests",
        "defender-sequence-tests",
        "prepared-defender-sequence-tests",
        "classic-away-area-runtime-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ area-AI, defender-sequence & dispatch regression suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; area AI, defender sequence & dispatch parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); area AI & dispatch parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    required_bins = (
        "captain-phase-session",
        "ai-action-candidate-tests",
        "opponent-area-shot-session-tests",
        "area-shot-continuation-tests",
        "area-shot-terminal-tests",
        "area-shot-pipeline-tests",
        "defender-sequence-tests",
        "prepared-defender-sequence-tests",
        "classic-away-area-runtime-tests",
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

    from check_area_contact_original import observe_contact
    from check_area_defense_poll_original import defense_entries, poll_snapshot
    from reference_identity import PAYLOAD_SHA256
    from trace_area_attack_choice import observe_area_attack_choice
    from trace_area_attack_presentation import trace_area_attack_presentation
    from trace_area_defender_sequence import trace_area_sequence
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "poll_snapshot": poll_snapshot,
        "observe_area_attack_choice": observe_area_attack_choice,
        "trace_area_attack_presentation": trace_area_attack_presentation,
        "trace_area_sequence": trace_area_sequence,
        "observe_contact": observe_contact,
        "trace_recovery": trace_recovery,
    }
    base = _build_keeper_base_ram(prg, rom_deps)
    seeds = dict(defense_entries(prg, base))

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite57_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_area_ai_choice_prep_and_entry_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_ai_choice_prep_and_entry", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_area_defender_sequence_and_skip_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_defender_sequence_and_skip", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_area_prefix_clock_dispatch_and_recovery_6502(prg, seeds, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "area_prefix_clock_dispatch_and_recovery", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_area_ai_and_dispatch_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_area_ai_and_dispatch_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 area AI, defender sequence & dispatch parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 area AI choice, numeric prep & defense entry (28:$81A0/$8301->26:$8B8F/$897D/$8980)...",
                "[2/4] Verifying 6502 multi-defender area sequence loop, skip & result presentation (26:$89DA->$8A3F)...",
                "[3/4] Verifying 6502 area prefix clock, dispatch & selected recovery (26:$8A5D/$8A6F/30:$D214/$DA98/$C606/26:$8C31/$8BDF)...",
                "[4/4] Verifying 8 C++ area-AI, defender-sequence & dispatch regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
