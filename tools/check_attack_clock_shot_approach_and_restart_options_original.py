#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 59):
Nonterminal shot dispatch (`26:$83F5->$8408`), prepared & unopposed attack clock
+ added-time resume (`26:$8410`, `30:$D214`, `30:$DA98`), shot approach (`30:$DCFD->$DD08`),
and selected restart routing, prepared restart-options menu open/polling & session
control-travel stepping (`26:$98A1->$98D2`, `31:$E3CA`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$83F5->$8408` nonterminal shot-result dispatch
        (`--resolve-shot-result` across pass0/pass1/unopposed/moving), Bank 26
        `$8410` + Bank 30 `$D214/$DA98` prepared & unopposed attack clock
        (`--continue-prepared-attack`, `--continue-unopposed-attack`,
        `--resume-attack-clock` across normal/added-time/period-end/wrap),
        replay rejections & `--interactive` parity vs `captain-phase-session`.
  [2/4] 6502 Bank 30 `$DCFD->$DD08` shot approach (`--prepare-shot-approach`
        across loose/threshold127/threshold128/keeper-even/keeper-odd/unopposed/
        subtype128, verifying `$062B` distance, `$0638` destination, `$061A`
        counter & carry bit) + Bank 31 `$E3CA` session control travel
        (`--advance-control-travel`, `--advance-profiled-control-travel`) vs
        `captain-phase-session`.
  [3/4] 6502 Bank 26 `$98A1->$98CF/$98D2` selected restart routing
        (`--route-selected-restart` across field vs goal-area `(x, y)` thresholds),
        prepared restart options menu open (`--open-prepared-restart-options`),
        vertical toggle/A-confirm/no-edge polling (`--restart-options-input`),
        replay rejections & `--interactive` chains vs `captain-phase-session`.
  [4/4] 11 C++ attack-clock, approach-session, selected-dispatch, selected-recovery,
        restart-options, restart-route & prepared-shot regression suites.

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


SUITE_NUMBER = 59
SUITE_NAME = "attack_clock_shot_approach_and_restart_options"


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


def _atk_checkpoint(export_session: Any, ram: bytes, phase: int) -> bytes:
    b = bytearray(export_session(bytes(ram), 20))
    b[10], b[258] = 129, phase
    count = ram[0x600]
    progress = [count, ram[0x612], ram[0x600 + count], ram[0x43D], ram[0x43E]] if count else [0] * 5
    b += bytes([1, *progress, 0, 0, 0, 0, 0, 0, 0, 0, 0])
    b += bytes(74)
    return bytes(b)


def _build_shot_seed_ram(prg: bytes, rom_deps: dict) -> Tuple[bytes, bytes]:
    """Return (control_ready_ram9, selected_shot_ram27) built directly from ROM kickoff."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    trace_recovery = rom_deps["trace_recovery"]
    trace_menu = rom_deps["trace_menu"]

    m = ObservedCartridge(prg, bytes(2048), None, set())
    m.registers[6:8] = [28, 29]
    m[0x24], m[0x25], m[0x23] = 28, 29, 7
    m.select = 7
    m[0x2B] = 3
    m[0x1FE], m[0x1FF] = 0xFF, 0x01
    c = MPU(memory=m)
    c.pc, c.sp, c.p = 0x8B22, 0xFD, c.UNUSED
    for _ in range(10000):
        if c.pc == 0x0200:
            break
        c.step()
    else:
        raise RuntimeError("Bank 28 $8B22 base init exceeded instruction limit")

    ram = bytearray(m.ram[:2048])
    for ident in range(22):
        ram[0x300 + 12 * ident : 0x304 + 12 * ident] = bytes((1, 100, 1, 15))
    ram[0x300], ram[0x384] = 33, 82
    ram[0x5F7:0x5F9] = (449).to_bytes(2, "little")
    ram[0x5FB], ram[0x629] = 0, 0

    m2 = ObservedCartridge(prg, bytes(ram), None, set())
    m2.registers[6:8] = [26, 27]
    m2[0x24], m2[0x25], m2[0x23] = 26, 27, 7
    m2.select = 7
    c2 = MPU(memory=m2)
    c2.pc, c2.sp, c2.p = 0xDAE9, 0xFD, c2.UNUSED
    for _ in range(20000):
        if c2.pc == 0xDB0E:
            break
        c2.step()
    else:
        raise RuntimeError("Kickoff $DAE9->$DB0E exceeded instruction limit")
    c2.pc = 0xDB13
    for _ in range(50):
        if c2.pc == 0xDB1E:
            break
        c2.step()
    else:
        raise RuntimeError("Kickoff $DB13->$DB1E exceeded instruction limit")

    _, ram9 = trace_recovery(prg, bytes(m2.ram[:2048]), prepare_control=True)
    _, ram11 = trace_menu(prg, ram9, "open")
    _, ram19 = trace_menu(prg, ram11, "poll", 1)

    r27 = bytearray(ram19)
    r27[0x5FB], r27[0x43B], r27[0x43C], r27[0x617], r27[0x621] = 0, 0, 0, 0, 0
    r27[0x600], r27[0x601], r27[0x442], r27[0x612], r27[0x43D], r27[0x43E] = 1, 12, 12, 0, 0, 0
    r27[0x5FF] = 3
    r27[0x5F7:0x5F9] = (449).to_bytes(2, "little")
    r27[0x635], r27[0x637] = 120, 100
    return ram9, bytes(r27)


def _trace_restart_options_open_6502(prg: bytes, rom_deps: dict, cursor: int = 4) -> Tuple[int, int]:
    """Execute Bank 26 $98A1..$98AC open & redraw setup in py65."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x5FF] = 133

    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p, cpu.a = 0x98A1, 0xFD, cpu.UNUSED, cursor
    for _ in range(200):
        bank = mem.bank_at(cpu.pc)
        if bank == 26 and cpu.pc == 0x98A7:
            return mem[0x624], mem[0x5FF]
        if bank == 26 and cpu.pc == 0x9D1B:
            # 26:$9D1B sprite draw sets cursor sprite position; return to $98A7
            cpu.pc = 0x98A7
            continue
        cpu.step()
    raise RuntimeError("26:$98A1 open exceeded instruction bound")


def _trace_restart_options_poll_6502(
    prg: bytes,
    rom_deps: dict,
    cursor: int,
    held: int,
    pressed: int,
) -> Tuple[int, Optional[str]]:
    """Execute Bank 26 $98AC..$98D2 input poll in py65."""
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]

    mem = ObservedCartridge(prg, bytes(2048), None, set())
    mem.registers[6:8] = [26, 27]
    mem[0x24], mem[0x25], mem[0x23] = 26, 27, 7
    mem.select = 7
    mem[0x624], mem[0x1C], mem[0x1E] = cursor, held, pressed
    mem[0x1FE], mem[0x1FF] = 0xFF, 0x01

    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = 0x98AC, 0xFD, cpu.UNUSED
    for _ in range(120):
        bank = mem.bank_at(cpu.pc)
        if bank == 26 and cpu.pc == 0x98BB:
            # Skip $9D1B sprite redraw call
            cpu.pc = 0x98BE
            continue
        if bank == 26 and cpu.pc == 0x98C3:
            # Skip $990C overlay redraw call
            cpu.pc = 0x98C6
            continue
        if bank == 26 and cpu.pc == 0x98A7:
            return mem[0x624], None
        if bank == 26 and cpu.pc == 0x98CF:
            return mem[0x624], "done"
        if bank == 26 and cpu.pc == 0x98D5:
            return mem[0x624], "tactics"
        cpu.step()
    raise RuntimeError("26:$98AC poll exceeded instruction bound")


def verify_dispatch_and_attack_clock_6502(
    prg: bytes,
    r27: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int, bytes]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    trace_loop = rom_deps["trace_loop"]
    export_session = rom_deps["export_session"]

    dispatch_cases = 0
    clock_cases = 0
    resumed_cases = 0
    sample_r43: Optional[bytes] = None

    # 1a) Nonterminal shot dispatch (26:$83F5->$8408, phase 27 -> 43)
    for name, code, count, elapsed in (
        ("pass0", 0, 1, 3),
        ("pass1", 1, 1, 3),
        ("unopposed", 0, 0, 1),
        ("moving", 0, 1, 7),
    ):
        ram = bytearray(r27)
        ram[0x612], ram[0x600], ram[0x5FF] = code, count, elapsed
        if not count:
            ram[0x601:0x606] = bytes(5)
            ram[0x442] = 0
        final = bytearray()
        rep = trace_loop(prg, bytes(ram), dispatch_only=True, final_ram=final)
        if rep["boundary"] != "selected_attack_presentation":
            raise RuntimeError(f"Expected selected_attack_presentation, got {rep['boundary']}")

        src = work / f"disp_{name}_27.cmjsession"
        dst = work / f"disp_{name}_43.cmjsession"
        src.write_bytes(_atk_checkpoint(export_session, ram, 27))
        run_checked([ps_exe, pack_path, src, "--resolve-shot-result", "--capture", dst], cwd=ROOT)
        exp = _to_v130(_atk_checkpoint(export_session, final, 43))
        if dst.read_bytes() != exp:
            raise RuntimeError(f"Nonterminal shot dispatch mismatch ({name})")
        if subprocess.run(
            [str(ps_exe), str(pack_path), str(dst), "--resolve-shot-result"],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Replayed --resolve-shot-result accepted ({name})")
        if name == "pass0":
            sample_r43 = bytes(final)
        dispatch_cases += 1

    # 1b) Prepared & unopposed attack clock + added-time resume (26:$8410, 30:$D214/$DA98)
    assert sample_r43 is not None
    atk_cases = (
        ("ordinary", 449, 0, 0, 0, 0, False),
        ("action2", 449, 0, 1, 2, 0, False),
        ("added-time", 1, 5, 0, 0, 0, False),
        ("period-end", 0, 0, 0, 0, 0, False),
        ("elapsed-wrap", 449, 0, 0, 0, 255, False),
        ("unopposed", 449, 0, 0, 2, 0, True),
        ("unopposed-added", 1, 5, 0, 2, 0, True),
    )
    phase_map = {"shot_approach_entry": 45, "attack_added_time": 44, "period_end": 4}

    for name, rem, ext, code, action, elapsed, unopposed in atk_cases:
        ram = bytearray(sample_r43)
        ram[0x617], ram[0x612], ram[0x43D], ram[0x5FF] = 0, code, action, elapsed
        ram[0x5F7:0x5F9] = rem.to_bytes(2, "little")
        ram[0x5F9] = ext
        if unopposed:
            ram[0x600:0x606] = bytes(6)
            ram[0x442] = 0
        final = bytearray()
        rep = trace_loop(prg, bytes(ram), attack_tail=True, final_ram=final)
        ph = phase_map[rep["boundary"]]
        op = ["--continue-unopposed-attack", str(action)] if unopposed else ["--continue-prepared-attack"]

        src = work / f"atk_{name}_43.cmjsession"
        dst = work / f"atk_{name}_out.cmjsession"
        src.write_bytes(_atk_checkpoint(export_session, ram, 43))
        run_checked([ps_exe, pack_path, src, *op, "--capture", dst], cwd=ROOT)
        exp = _to_v130(_atk_checkpoint(export_session, final, ph))
        if dst.read_bytes() != exp:
            raise RuntimeError(f"Attack clock mismatch ({name})")
        if subprocess.run(
            [str(ps_exe), str(pack_path), str(dst), *op],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Replayed attack clock accepted ({name})")

        if ph == 44:
            res_p = work / f"atk_{name}_resumed.cmjsession"
            run_checked([ps_exe, pack_path, dst, "--resume-attack-clock", "--capture", res_p], cwd=ROOT)
            wanted = bytearray(exp)
            wanted[258] = 45
            if res_p.read_bytes() != bytes(wanted):
                raise RuntimeError(f"Attack clock resume mismatch ({name})")
            if subprocess.run(
                [str(ps_exe), str(pack_path), str(res_p), "--resume-attack-clock"],
                cwd=str(ROOT),
                capture_output=True,
                timeout=30,
            ).returncode == 0:
                raise RuntimeError(f"Replayed --resume-attack-clock accepted ({name})")
            resumed_cases += 1

        if not unopposed and name == "added-time":
            inter_p = work / "atk_interactive.cmjsession"
            inter_run = run_checked(
                [ps_exe, pack_path, src, "--interactive"],
                cwd=ROOT,
                stdin_text=f"continue-prepared-attack\nresume-attack-clock\nsave {inter_p}\nquit\n",
            )
            if "Error:" in inter_run.stdout or inter_p.read_bytes() != res_p.read_bytes():
                raise RuntimeError("Interactive attack-clock -> resume chain mismatch")

        clock_cases += 1

    total = dispatch_cases + clock_cases + resumed_cases
    return (
        f"26:$83F5->$8408 dispatch ({dispatch_cases}) & 26:$8410/30:$D214/$DA98 attack clock "
        f"({clock_cases} cases, resumed={resumed_cases})",
        total,
        sample_r43,
    )


def verify_shot_approach_and_control_travel_6502(
    prg: bytes,
    ram9: bytes,
    sample_r43: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    trace_loop = rom_deps["trace_loop"]
    trace_approach = rom_deps["trace_approach"]
    export_session = rom_deps["export_session"]
    checkpoint = rom_deps["checkpoint"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    # Build phase-45 entry RAM from attack_tail
    r45_seed = bytearray(sample_r43)
    r45_seed[0x617], r45_seed[0x612], r45_seed[0x43D], r45_seed[0x5FF] = 0, 0, 0, 0
    r45_seed[0x5F7:0x5F9] = (449).to_bytes(2, "little")
    r45_seed[0x5F9] = 0
    r45_ram = bytearray()
    rep45 = trace_loop(prg, bytes(r45_seed), attack_tail=True, final_ram=r45_ram)
    if rep45["boundary"] != "shot_approach_entry":
        raise RuntimeError("Expected shot_approach_entry for shot approach base")

    approach_cases = 0
    first_app_src: Optional[pathlib.Path] = None
    first_app_bytes: Optional[bytes] = None

    for name, x, y, rnd, zero, st in (
        ("loose", 120, 100, 101, False, 0),
        ("threshold127", 127, 100, 100, False, 0),
        ("threshold128", 128, 100, 101, False, 0),
        ("keeper-even", 160, 96, 100, False, 0),
        ("keeper-odd", 180, 159, 101, False, 0),
        ("unopposed", 160, 100, 101, True, 0),
        ("subtype128", 120, 100, 101, False, 128),
    ):
        ram = bytearray(r45_ram)
        ram[0x635], ram[0x637], ram[0xE2], ram[0x617], ram[0x43C] = x, y, rnd, 0, st
        if zero:
            ram[0x600:0x606] = bytes(6)
            ram[0x442] = 0
            ram[0x612] = 0

        rep, final = trace_approach(prg, bytes(ram))
        if rep["loose_ball"] != (x < 128 and st != 128):
            raise RuntimeError(f"Shot approach loose_ball boundary mismatch ({name})")

        src = work / f"app_{name}_45.cmjsession"
        dst = work / f"app_{name}_46.cmjsession"
        src.write_bytes(_atk_checkpoint(export_session, ram, 45))
        run_checked([ps_exe, pack_path, src, "--prepare-shot-approach", "--capture", dst], cwd=ROOT)

        exp_raw = bytearray(_atk_checkpoint(export_session, final, 46))
        exp_raw[339:344] = bytes(
            (1, rep["distance"], rep["destination"], rep["counter"], int(rep["loose_ball"]))
        )
        exp = _to_v130(bytes(exp_raw))
        act = dst.read_bytes()
        if act != exp:
            raise RuntimeError(f"Shot approach mismatch ({name})")
        if subprocess.run(
            [str(ps_exe), str(pack_path), str(dst), "--prepare-shot-approach"],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Replayed --prepare-shot-approach accepted ({name})")
        if first_app_src is None:
            first_app_src = src
            first_app_bytes = act
        approach_cases += 1

    assert first_app_src is not None and first_app_bytes is not None
    inter_app = work / "app_interactive.cmjsession"
    inter_run = run_checked(
        [ps_exe, pack_path, first_app_src, "--interactive"],
        cwd=ROOT,
        stdin_text=f"prepare-shot-approach\nsave {inter_app}\nquit\n",
    )
    if "Error:" in inter_run.stdout or inter_app.read_bytes() != first_app_bytes:
        raise RuntimeError("Interactive prepare-shot-approach mismatch")

    # 2b) Session control travel (31:$E3CA) via --advance-control-travel & --advance-profiled-control-travel
    stats28 = ReferenceCartridge(prg)
    stats28.registers[6:8] = [28, 29]
    ptr0 = int(stats28[0xBAB2]) | (int(stats28[0xBAB3]) << 8)
    travel_cases = 0

    for side in (0, 11):
        pid = 5 if side == 0 else 15
        for ptype in (1, 20, 34):
            for facing in (0, 64):
                for held in ((0, 1, 8) if side == 0 else (0, 1)):
                    r_ctrl = bytearray(ram9)
                    r_ctrl[0x5FB], r_ctrl[0x441], r_ctrl[0x517] = side, pid, facing
                    r_ctrl[0x300 + 12 * pid : 0x304 + 12 * pid] = bytes((ptype, 100, 0, 15))
                    r_ctrl[0x642], r_ctrl[0x643] = 0x34, 0x12

                    # Run Bank 31 $E3CA..$E407 in py65
                    raw65 = bytearray(r_ctrl)
                    raw65[0x22:0x26] = bytes([0, 7, 26, 27])
                    raw65[0x38], raw65[0x39] = ptr0 & 255, ptr0 >> 8
                    raw65[0x1C] = held
                    raw65[0x1FE], raw65[0x1FF] = 0xFF, 0x01
                    mem = ObservedCartridge(prg, bytes(raw65), None, set())
                    mem.registers[6:8] = [26, 27]
                    mem.select = 7
                    cpu = MPU(memory=mem)
                    cpu.pc, cpu.sp, cpu.p = 0xE3CA, 0xFD, cpu.UNUSED
                    loaded_spd = None
                    for _ in range(2000):
                        if cpu.pc == 0x0200:
                            break
                        if cpu.pc == 0xE3DE:
                            loaded_spd = int(mem[0x32]) | (int(mem[0x33]) << 8)
                        cpu.step()
                    else:
                        raise RuntimeError("31:$E3CA travel exceeded bound")

                    want_travel = int(mem[0x642]) | (int(mem[0x643]) << 8)
                    tag = f"s{side}_t{ptype}_f{facing}_h{held}"
                    p9_in = work / f"trv_{tag}_in.cmjsession"
                    p9_prof = work / f"trv_{tag}_prof.cmjsession"
                    p9_in.write_bytes(checkpoint(r_ctrl, 9))
                    prof_run = run_checked(
                        [ps_exe, pack_path, p9_in, "--advance-profiled-control-travel", str(held), "--capture", p9_prof],
                        cwd=ROOT,
                    )
                    if loaded_spd is not None:
                        m_spd = re.search(r"loaded speed (\d+)", prof_run.stdout)
                        if not m_spd or int(m_spd.group(1)) != loaded_spd:
                            raise RuntimeError(f"Profiled travel speed mismatch ({tag})")
                        p9_man = work / f"trv_{tag}_man.cmjsession"
                        run_checked(
                            [
                                ps_exe,
                                pack_path,
                                p9_in,
                                "--advance-control-travel",
                                str(held),
                                str(loaded_spd & 255),
                                str(loaded_spd >> 8),
                                "--capture",
                                p9_man,
                            ],
                            cwd=ROOT,
                        )
                        if p9_man.read_bytes() != p9_prof.read_bytes():
                            raise RuntimeError(f"Manual vs profiled travel mismatch ({tag})")

                    # Travel accumulator is at bytes 292..293 in v130 (Wait: let's check via checkpoint!)
                    exp_ctrl = bytearray(r_ctrl)
                    exp_ctrl[0x642], exp_ctrl[0x643] = want_travel & 255, want_travel >> 8
                    exp_bytes = _to_v130(checkpoint(exp_ctrl, 9))
                    # Note: checkpoint sets travel to r_ctrl[0x642..0x643] if exported; compare full v130
                    if p9_prof.read_bytes() != exp_bytes:
                        raise RuntimeError(f"Control travel checkpoint mismatch ({tag})")
                    travel_cases += 1

    total = approach_cases + travel_cases
    return (
        f"30:$DCFD->$DD08 shot approach ({approach_cases}) & 31:$E3CA session control travel ({travel_cases})",
        total,
    )


def verify_restart_route_and_options_6502(
    prg: bytes,
    r27: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    export_session = rom_deps["export_session"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    route_cases = 0
    options_cases = 0
    phases_seen = set()

    for bx, by in (
        (60, 100),
        (120, 100),
        (175, 100),
        (176, 95),
        (176, 96),
        (176, 159),
        (176, 160),
        (190, 124),
    ):
        for def_act in (0, 2):
            ram = bytearray(r27)
            ram[0x612], ram[0x43D] = 4, def_act
            ram[0x635], ram[0x637] = bx, by
            ram[0x5FE] = ((bx - 48) // 8) * 12 + (by - 80) // 8

            tag = f"x{bx}_y{by}_d{def_act}"
            p30 = work / f"rst_{tag}_30.cmjsession"
            p_routed = work / f"rst_{tag}_routed.cmjsession"
            p30.write_bytes(_atk_checkpoint(export_session, ram, 30))

            run_checked([ps_exe, pack_path, p30, "--route-selected-restart", "--capture", p_routed], cwd=ROOT)
            is_goal = bx >= 176 and 96 <= by < 160
            want_phase = 39 if is_goal else 38
            routed_bytes = p_routed.read_bytes()
            if routed_bytes[258] != want_phase:
                raise RuntimeError(f"Restart route phase mismatch ({tag}): {routed_bytes[258]} != {want_phase}")
            phases_seen.add(want_phase)
            route_cases += 1

            if (bx, def_act) in ((120, 0), (190, 0)):
                # Replay of --route-selected-restart must reject
                if subprocess.run(
                    [str(ps_exe), str(pack_path), str(p_routed), "--route-selected-restart"],
                    cwd=str(ROOT),
                    capture_output=True,
                    timeout=30,
                ).returncode == 0:
                    raise RuntimeError(f"Replayed --route-selected-restart accepted ({tag})")

                # Open prepared restart options (26:$98A1->$98A7, phase 38/39 -> 40)
                want_cursor, want_mode = _trace_restart_options_open_6502(prg, rom_deps, cursor=4)
                p40 = work / f"opt_{tag}_40.cmjsession"
                run_checked([ps_exe, pack_path, p_routed, "--open-prepared-restart-options", "--capture", p40], cwd=ROOT)
                b40 = p40.read_bytes()
                if b40[258] != 40 or b40[336] != 1 or b40[337] != int(is_goal) or b40[338] != want_cursor:
                    raise RuntimeError(f"Restart options open mismatch ({tag})")
                if want_cursor != 4 or want_mode != 133:
                    raise RuntimeError("ROM $98A1 open check sanity failed")

                # Poll matrix against 26:$98AC..$98D2
                for held, pressed in ((0, 128), (0, 4), (0, 8), (0, 12), (128, 0), (128, 4), (128, 8)):
                    orig_cur, orig_out = _trace_restart_options_poll_6502(prg, rom_deps, 4, held, pressed)
                    p_poll = work / f"opt_{tag}_h{held}_p{pressed}.cmjsession"
                    run_checked(
                        [ps_exe, pack_path, p40, "--restart-options-input", str(held), str(pressed), "--capture", p_poll],
                        cwd=ROOT,
                    )
                    b_poll = p_poll.read_bytes()
                    want_ph = 42 if orig_out == "done" else 41 if orig_out == "tactics" else 40
                    if b_poll[258] != want_ph:
                        raise RuntimeError(
                            f"Restart options poll phase mismatch ({tag}, h={held}, p={pressed}): {b_poll[258]} != {want_ph}"
                        )
                    # Check cursor preserved/toggled at byte 338 (restart_options.cursor)
                    if b_poll[338] != orig_cur:
                        raise RuntimeError(
                            f"Restart options cursor mismatch ({tag}, h={held}, p={pressed}): {b_poll[338]} != {orig_cur}"
                        )
                    if want_ph in (41, 42):
                        if subprocess.run(
                            [str(ps_exe), str(pack_path), str(p_poll), "--restart-options-input", "128", "0"],
                            cwd=str(ROOT),
                            capture_output=True,
                            timeout=30,
                        ).returncode == 0:
                            raise RuntimeError(f"Completed restart options accepted replay ({tag}, ph={want_ph})")
                    options_cases += 1

                # Interactive chain (open -> toggle -> confirm -> tactics)
                inter_opt = work / f"opt_{tag}_inter.cmjsession"
                inter_run = run_checked(
                    [ps_exe, pack_path, p_routed, "--interactive"],
                    cwd=ROOT,
                    stdin_text=f"open-prepared-restart-options\nrestart-options-input 128 4\nsave {inter_opt}\nquit\n",
                )
                if "Error:" in inter_run.stdout or inter_opt.read_bytes()[258] != 41:
                    raise RuntimeError(f"Interactive restart-options chain mismatch ({tag})")

    if phases_seen != {38, 39}:
        raise RuntimeError(f"Incomplete restart route phases: {sorted(phases_seen)}")
    total = route_cases + options_cases
    return (
        f"26:$98A1->$98D2 restart route ({route_cases}, phases={sorted(phases_seen)}) & options menu/poll ({options_cases})",
        total,
    )


def verify_attack_clock_approach_and_restart_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "attack-clock-tests",
        "approach-session-tests",
        "selected-dispatch-tests",
        "selected-recovery-tests",
        "restart-options-tests",
        "restart-route-tests",
        "restart-execution-provider-tests",
        "prepared-attack-tests",
        "prepared-field-shot-tests",
        "prepared-keeper-tests",
        "complete-prepared-shot-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ attack-clock, shot-approach, restart-options & prepared-shot suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; attack clock, shot approach & restart options parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); attack clock & restart parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    required_bins = (
        "captain-phase-session",
        "attack-clock-tests",
        "approach-session-tests",
        "selected-dispatch-tests",
        "selected-recovery-tests",
        "restart-options-tests",
        "restart-route-tests",
        "restart-execution-provider-tests",
        "prepared-attack-tests",
        "prepared-field-shot-tests",
        "prepared-keeper-tests",
        "complete-prepared-shot-tests",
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

    from export_phase_session import export_session
    from reference_cartridge import ReferenceCartridge
    from reference_identity import PAYLOAD_SHA256
    from trace_action_menu import trace_menu
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_loop import trace_loop
    from trace_field_script import ObservedCartridge
    from trace_shot_approach import trace_approach
    from verify_observed_world_round import checkpoint

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "ReferenceCartridge": ReferenceCartridge,
        "trace_recovery": trace_recovery,
        "trace_menu": trace_menu,
        "trace_loop": trace_loop,
        "trace_approach": trace_approach,
        "export_session": export_session,
        "checkpoint": checkpoint,
    }
    ram9, r27 = _build_shot_seed_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite59_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1, sample_r43 = verify_dispatch_and_attack_clock_6502(prg, r27, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "dispatch_and_attack_clock", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_shot_approach_and_control_travel_6502(
            prg, ram9, sample_r43, rom_deps, resolved_build, pack_path, work
        )
        checks.append({"id": "shot_approach_and_control_travel", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_restart_route_and_options_6502(prg, r27, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "restart_route_and_options", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_attack_clock_approach_and_restart_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_attack_clock_and_restart_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 attack clock, shot approach & restart options parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 nonterminal shot dispatch & attack clock/resume (26:$83F5/$8410/30:$D214/$DA98)...",
                "[2/4] Verifying 6502 shot approach & session control travel (30:$DCFD->$DD08/31:$E3CA)...",
                "[3/4] Verifying 6502 selected restart routing & options menu/polling (26:$98A1->$98D2)...",
                "[4/4] Verifying 11 C++ attack-clock, shot-approach, restart-options & prepared-shot suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
