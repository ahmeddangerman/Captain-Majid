#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier (Suite 56):
Scored-goal reward/score write & post-goal kickoff cleanup (`26:$85AC->$85F0`,
`26:$85BF->$85DD`), non-goal keeper catch/punch handlers & punch rebound recovery
(`26:$861C/$8646->$8640/$865B/$86AE`, `26:$8BE5`), and session ball-flight setup &
cell-by-cell stepping (`31:$E73E->$E773/$E7CF`, `31:$E778->$E7B4/$E7CC`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] 6502 Bank 26 `$85AC->$85F0` scored-goal reward/score write (`--prepare-scored-goal`
        across stunned/non-stunned, result 0/1, subtypes, score saturation `0/255` &
        scorer types `1/33/64`) and `$85BF->$85DD` post-goal cleanup to kickoff boundary
        (`--continue-prepared-goal-restart`) + replay/mixed-op rejections vs
        `captain-phase-session`.
  [2/4] 6502 Bank 26 `$861C/$8646` non-goal keeper handlers (`--resolve-keeper-save`
        across result 2/3, actions 0..3, keeper types 1/33/64, timer/penalty/saturation
        & all 8x4 punch directions) plus `$8BE5` punch recovery (`--recover-keeper-punch`)
        and `--interactive` parity vs `captain-phase-session`.
  [3/4] 6502 Bank 31 `$E73E` ball-flight setup (`--begin-ball-flight`) and `$E778`
        first-cell stepping (`--advance-ball-cell`) across ordinary, toward-goal,
        unopposed, next-cell, fractional-arrival & already-arrived boundaries +
        malformed `.cmjball` & replay rejections vs `captain-phase-session`.
  [4/4] 10 C++ goal, keeper-save, keeper-outcome, ball-flight, ball-step, ball-recovery &
        scored-restart regression suites.

Exits 0 cleanly with SKIPPED when `--offline` or private
../Captain-Majid-analysis ROM/pack, binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


SUITE_NUMBER = 56
SUITE_NAME = "scored_goal_keeper_saves_and_ball_flight"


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


def _to_v130(data: bytes) -> bytes:
    buf = bytearray(data)
    if len(buf) < 413:
        buf.extend(bytes(413 - len(buf)))
    buf[10] = 130
    if len(buf) == 413:
        buf.append(255)
    else:
        buf[413] = 255
    return bytes(buf[:414])


def _build_base_ram(prg: bytes, rom_deps: dict) -> bytes:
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
            for ident in range(22):
                ram[0x300 + 12 * ident] = 1
                ram[0x301 + 12 * ident] = 100
                ram[0x302 + 12 * ident] = 1
            ram[0x300] = 33
            ram[0x384] = 82
            ram[0x5FB] = 0
            ram[0x441] = 1
            ram[0x43B] = 0
            ram[0x5F7:0x5F9] = (100).to_bytes(2, "little")
            return bytes(ram)
        cpu.step()
    raise RuntimeError("Bank 28 $8B22 base RAM init exceeded instruction limit")


def verify_scored_goal_and_post_goal_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    keeper_checkpoint = rom_deps["keeper_checkpoint"]
    post_save_checkpoint = rom_deps["post_save_checkpoint"]
    observe_scored_goal = rom_deps["observe_scored_goal"]
    observe_post_goal = rom_deps["observe_post_goal"]

    goal_cases = 0
    post_goal_cases = 0

    # 1a) Scored goal reward & score write (26:$85AC->$85F0)
    for stunned in (0, 1):
        for code in (0, 1):
            subtypes = (0, 3, 131) if code == 0 else (0, 2, 128)
            for subtype in subtypes:
                for left in (0, 255):
                    for kind in (1, 33, 64):
                        ram = bytearray(base)
                        count = 0 if stunned else 1
                        for addr, val in (
                            (0x612, code), (0x616, 0), (0x43C, subtype), (0x43D, 0), (0x43E, 0), (0x445, 0),
                            (0x600, count), (0x442, 11), (0x5FF, 0), (0x38E, stunned),
                            (0x28, left), (0x29, 7), (0x629, 4), (0x300 + 12 * ram[0x441], kind),
                        ):
                            ram[addr] = val
                        ram[0x601:0x606] = bytes([11, 0, 0, 0, 0]) if count else bytes(5)
                        ram[0x635], ram[0x637] = 204, 124
                        ram[0x5FE] = ram[0x638] = 233
                        ram[0x61A], ram[0x61B] = 255, 0
                        if left == 255:
                            ram[0x454:0x46A] = (65530).to_bytes(2, "little") * 11

                        src = work / f"sg_{goal_cases}_in.cmjsession"
                        dst = work / f"sg_{goal_cases}_out.cmjsession"
                        src.write_bytes(_to_v130(keeper_checkpoint(ram, 55 if stunned else 56)))
                        final, _ = observe_scored_goal(prg, ram)
                        op = ("--prepare-scored-goal", str(left), "7", "4")
                        run_checked([ps_exe, pack_path, src, *op, "--capture", dst], cwd=ROOT)
                        exp = _to_v130(keeper_checkpoint(final, 59))
                        act = dst.read_bytes()
                        if act != exp:
                            raise RuntimeError(f"Scored goal mismatch (case={goal_cases})")
                        goal_cases += 1

                        if goal_cases == 1:
                            if subprocess.run(
                                [str(ps_exe), str(pack_path), str(dst), *op],
                                cwd=str(ROOT),
                                capture_output=True,
                                timeout=30,
                            ).returncode == 0:
                                raise RuntimeError("Replayed --prepare-scored-goal accepted")
                            if subprocess.run(
                                [str(ps_exe), str(pack_path), str(src), *op, "--resolve-keeper-save"],
                                cwd=str(ROOT),
                                capture_output=True,
                                timeout=30,
                            ).returncode == 0:
                                raise RuntimeError("Mixed scored-goal and keeper-save ops accepted")
                            inter = work / "sg_interactive.cmjsession"
                            inter_run = run_checked(
                                [ps_exe, pack_path, src, "--interactive"],
                                cwd=ROOT,
                                stdin_text=f"prepare-scored-goal {left} 7 4\nsave {inter}\nquit\n",
                            )
                            if "Error:" in inter_run.stdout or inter.read_bytes() != act:
                                raise RuntimeError("Interactive prepare-scored-goal mismatch")

    # 1b) Post-goal cleanup to kickoff boundary (26:$85BF->$85DD)
    for stun in (0, 1, 127, 255):
        for timer, penalty, duration in ((0, 0, 0), (255, 79, 9), (7, 255, 255)):
            ram = bytearray(base)
            for addr, val in (
                (0x5FB, 0), (0x43B, 0), (0x43C, 0), (0x43D, 0), (0x43E, 0), (0x445, 0),
                (0x612, 0), (0x616, 0), (0x442, 11), (0x5FF, 0), (0x62D, 0),
                (0x600, int(stun == 0)), (0x38E, stun), (0x389, timer), (0x38A, duration), (0x38B, penalty),
                (0x28, 12), (0x29, 7), (0x629, 2), (0x635, 204), (0x637, 124),
                (0x5FE, 233), (0x638, 233), (0x61A, 255), (0x61B, 0),
            ):
                ram[addr] = val
            ram[0x601:0x606] = bytes([11, 0, 0, 0, 0]) if not stun else bytes(5)
            src = work / f"pg_{post_goal_cases}_in.cmjsession"
            dst = work / f"pg_{post_goal_cases}_out.cmjsession"
            src.write_bytes(_to_v130(keeper_checkpoint(ram, 59)))
            final = observe_post_goal(prg, ram)
            wanted = bytearray(post_save_checkpoint(final, 60))
            wanted[361:365] = bytes([1, final[0x28], final[0x29], final[0x629]])
            run_checked([ps_exe, pack_path, src, "--continue-prepared-goal-restart", "--capture", dst], cwd=ROOT)
            if dst.read_bytes() != _to_v130(bytes(wanted)):
                raise RuntimeError(f"Post-goal restart mismatch (stun={stun}, timer={timer})")
            post_goal_cases += 1

    total = goal_cases + post_goal_cases
    summary = (
        f"26:$85AC->$85F0/$85BF->$85DD scored goal & cleanup ({total} cases: "
        f"scored_goal={goal_cases}, post_goal={post_goal_cases})"
    )
    return summary, total


def verify_keeper_saves_and_punch_recovery_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    ps_exe = resolve_binary(build_dir, "captain-phase-session")
    keeper_checkpoint = rom_deps["keeper_checkpoint"]
    post_save_checkpoint = rom_deps["post_save_checkpoint"]
    observe_keeper_save = rom_deps["observe_keeper_save"]
    trace_recovery = rom_deps["trace_recovery"]

    cases: List[Tuple[int, int, int, int, int, int, int, int]] = []
    samples = ((0, 0, 250, 49, 0), (63, 255, 7, 79, 1), (64, 128, 255, 80, 0), (255, 15, 0, 255, 1))
    for code in (2, 3):
        for action in range(4):
            for kind in (1, 33, 64):
                for sample in samples:
                    cases.append((code, action, kind, *sample))
    for first in range(8):
        for second in (0, 15, 128, 255):
            cases.append((3, 1, 1, first, second, 0, 0, 0))

    save_cases = 0
    punch_recovery_cases = 0
    for idx, (code, action, kind, first, second, timer, penalty, saturated) in enumerate(cases):
        ram = bytearray(base)
        for addr, val in (
            (0x612, code), (0x616, 0), (0x43D, action), (0x43E, 0), (0x43B, 0), (0x43C, 0),
            (0x600, 1), (0x601, 11), (0x442, 11), (0x5FF, 0), (0xE2, first), (0xE3, second),
            (0x384, kind), (0x389, timer), (0x38A, 9), (0x38B, penalty), (0x38E, 0), (0x443, idx % 4),
        ):
            ram[addr] = val
        ram[0x602:0x606] = bytes(4)
        ram[0x635], ram[0x637] = 204, 124
        ram[0x5FE] = ram[0x638] = 233
        ram[0x61A], ram[0x61B] = 255, 0
        if kind == 64:
            ram[0x385:0x387] = (100).to_bytes(2, "little")
        if saturated:
            ram[0x454:0x46A] = (65530).to_bytes(2, "little") * 11

        src = work / f"ks_{idx}_in.cmjsession"
        dst = work / f"ks_{idx}_out.cmjsession"
        src.write_bytes(_to_v130(keeper_checkpoint(ram, 56)))
        final, phase, _ = observe_keeper_save(prg, ram)
        run_checked([ps_exe, pack_path, src, "--resolve-keeper-save", "--capture", dst], cwd=ROOT)
        exp = _to_v130(post_save_checkpoint(final, phase))
        act = dst.read_bytes()
        if act != exp:
            raise RuntimeError(f"Keeper save mismatch (idx={idx}, code={code}, action={action}, kind={kind})")
        save_cases += 1

        if code == 3 and action == 1 and idx % 8 == 0:
            _, recovered = trace_recovery(prg, final, skip_jitter=True)
            rec_dst = work / f"ks_{idx}_rec.cmjsession"
            run_checked([ps_exe, pack_path, dst, "--recover-keeper-punch", "--capture", rec_dst], cwd=ROOT)
            if rec_dst.read_bytes() != _to_v130(post_save_checkpoint(recovered, 6)):
                raise RuntimeError(f"Keeper punch recovery mismatch (idx={idx})")
            punch_recovery_cases += 1

        if idx == 0:
            if subprocess.run(
                [str(ps_exe), str(pack_path), str(dst), "--resolve-keeper-save"],
                cwd=str(ROOT),
                capture_output=True,
                timeout=30,
            ).returncode == 0:
                raise RuntimeError("Replayed --resolve-keeper-save accepted")
            inter = work / "ks_interactive.cmjsession"
            inter_run = run_checked(
                [ps_exe, pack_path, src, "--interactive"],
                cwd=ROOT,
                stdin_text=f"resolve-keeper-save\nsave {inter}\nquit\n",
            )
            if "Error:" in inter_run.stdout or inter.read_bytes() != act:
                raise RuntimeError("Interactive resolve-keeper-save mismatch")

    total = save_cases + punch_recovery_cases
    summary = (
        f"26:$861C/$8646/$8BE5 keeper saves & punch recovery ({total} cases: "
        f"saves={save_cases}, punch_recovery={punch_recovery_cases})"
    )
    return summary, total


def verify_session_ball_flight_and_arrival_6502(
    prg: bytes,
    base: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, int]:
    MPU = rom_deps["MPU"]
    ObservedCartridge = rom_deps["ObservedCartridge"]
    atk_checkpoint = rom_deps["atk_checkpoint"]
    ps_exe = resolve_binary(build_dir, "captain-phase-session")

    rommem = ObservedCartridge(prg, bytes(2048), None, set())
    words = [rommem[0xFB4C + 2 * i] + 256 * rommem[0xFB4D + 2 * i] for i in range(64)]
    ball_file = work / "flight_velocity.cmjball"
    ball_file.write_text("CMJBALL1\n" + " ".join(map(str, words)) + "\n", encoding="utf-8")

    def encode_flight(ram: bytes, phase: int, loose: bool) -> bytes:
        d = bytearray(atk_checkpoint(ram, phase))
        d[339:344] = bytes([1, ram[0x62B], ram[0x638], ram[0x61A], int(loose)])
        if phase >= 47:
            d[324:330] = bytes(6)
            traj = ram[0x634:0x638] + ram[0x639:0x63D] + bytes([ram[0x62C], ram[0x61B]])
            if phase == 50:
                traj = traj[:4] + bytes(4) + traj[8:]
            d[344:355] = bytes([1]) + traj
        return _to_v130(bytes(d))

    cases = (
        ("ordinary", 120, 100, 64, 192, 221, False),
        ("toward-goal", 160, 96, 255, 1, 233, False),
        ("unopposed", 180, 159, 1, 255, 234, True),
        ("next-cell-arrival", 120, 100, 64, 192, 122, False),
        ("fractional-arrival", 127, 100, 255, 192, 122, False),
        ("already-arrived", 196, 124, 64, 192, 221, False),
    )

    setup_cases = 0
    step_cases = 0
    first_entry: Optional[pathlib.Path] = None
    first_final: Optional[pathlib.Path] = None

    for name, x, y, lx, ly, dest, zero in cases:
        ram = bytearray(base)
        ram[0x600] = 1
        ram[0x601:0x606] = bytes([12, 0, 0, 0, 0])
        ram[0x442] = 12
        ram[0x43C] = 0
        ram[0x43D] = 0
        ram[0x43E] = 0
        ram[0x445] = 0
        ram[0x634:0x638] = ((x << 8) | lx).to_bytes(2, "little") + ((y << 8) | ly).to_bytes(2, "little")
        ram[0x5FE] = ((x - 48) // 8) * 12 + (y - 80) // 8
        ram[0x638] = dest
        ram[0x61A], ram[0x61B], ram[0x617] = 255, 0, 0
        if zero:
            ram[0x600:0x606] = bytes(6)
            ram[0x612] = 0
        else:
            ram[0x612] = 1

        already = ram[0x5FE] == dest
        if already:
            ram[0x639:0x63D] = bytes([0x34, 0x12, 0xDC, 0xFE])
        loose = x < 128

        entry_p = work / f"flt_{name}_entry.cmjsession"
        ready_p = work / f"flt_{name}_ready.cmjsession"
        entry_p.write_bytes(encode_flight(bytes(ram), 46, loose))

        m = ObservedCartridge(prg, bytes(ram), None, set())
        m.registers[6:8] = [26, 27]
        c = MPU(memory=m)
        c.pc, c.sp, c.p = 0xE73E, 0xFD, c.UNUSED
        for _ in range(20000):
            if c.pc in (0xE773, 0xE7CF):
                break
            c.step()
        else:
            raise RuntimeError(f"Original flight setup exceeded instruction limit ({name})")

        ph_ready = 50 if already else 47
        run_checked(
            [ps_exe, pack_path, entry_p, "--begin-ball-flight", ball_file, str(lx), str(ly), "--capture", ready_p],
            cwd=ROOT,
        )
        if ready_p.read_bytes() != encode_flight(bytes(m.ram[:2048]), ph_ready, loose):
            raise RuntimeError(f"Ball flight setup mismatch ({name})")
        setup_cases += 1

        if subprocess.run(
            [str(ps_exe), str(pack_path), str(ready_p), "--begin-ball-flight", str(ball_file), "0", "0"],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Repeated --begin-ball-flight accepted ({name})")

        if not already:
            c.pc = 0xE778
            for _ in range(2_000_000):
                if c.pc in (0xE7B4, 0xE7CC):
                    break
                c.step()
            else:
                raise RuntimeError(f"Original flight step exceeded instruction limit ({name})")
            ph_step = 48 if c.pc == 0xE7B4 else 49
            final_p = work / f"flt_{name}_final.cmjsession"
            run_checked([ps_exe, pack_path, ready_p, "--advance-ball-cell", "--capture", final_p], cwd=ROOT)
            if final_p.read_bytes() != encode_flight(bytes(m.ram[:2048]), ph_step, loose):
                raise RuntimeError(f"Ball flight cell-step mismatch ({name})")
            step_cases += 1
            if subprocess.run(
                [str(ps_exe), str(pack_path), str(final_p), "--advance-ball-cell"],
                cwd=str(ROOT),
                capture_output=True,
                timeout=30,
            ).returncode == 0:
                raise RuntimeError(f"Pending callback --advance-ball-cell replay accepted ({name})")
            if first_entry is None:
                first_entry, first_final = entry_p, final_p

    # Malformed .cmjball rejections
    bad_ball_cases = (
        "BAD\n",
        "CMJBALL1\n" + "0 " * 63,
        "CMJBALL1\n" + "0 " * 64 + "extra",
        "CMJBALL1\n" + "0 " * 63 + "65536",
        "CMJBALL1\n" + "0 " * 63 + "-1",
    )
    bad_ball_rejects = 0
    for idx_bad, text in enumerate(bad_ball_cases):
        bad_p = work / f"bad_{idx_bad}.cmjball"
        bad_p.write_text(text, encoding="utf-8")
        if subprocess.run(
            [str(ps_exe), str(pack_path), str(first_entry), "--begin-ball-flight", str(bad_p), "64", "192"],
            cwd=str(ROOT),
            capture_output=True,
            timeout=30,
        ).returncode == 0:
            raise RuntimeError(f"Malformed .cmjball accepted (#{idx_bad})")
        bad_ball_rejects += 1

    inter_flt = work / "flt_interactive.cmjsession"
    inter_run = run_checked(
        [ps_exe, pack_path, first_entry, "--interactive"],
        cwd=ROOT,
        stdin_text=f"begin-ball-flight {json.dumps(str(ball_file))} 64 192\nadvance-ball-cell\nsave {inter_flt}\nquit\n",
    )
    if "Error:" in inter_run.stdout or inter_flt.read_bytes() != first_final.read_bytes():
        raise RuntimeError("Interactive ball flight trajectory differs")

    total = setup_cases + step_cases + bad_ball_rejects + 1
    summary = (
        f"31:$E73E/$E778 ball flight setup & cell stepping ({total} cases: "
        f"setup={setup_cases}, step={step_cases}, bad_ball_reject={bad_ball_rejects}, interactive=1)"
    )
    return summary, total


def verify_goal_keeper_and_flight_cpp_matrix(build_dir: pathlib.Path) -> Tuple[str, int]:
    binaries = (
        "goal-session-tests",
        "goal-foul-content-tests",
        "goal-foul-session-tests",
        "keeper-session-tests",
        "keeper-save-session-tests",
        "keeper-outcome-session-tests",
        "ball-flight-session-tests",
        "ball-step-tests",
        "ball-recovery-tests",
        "classic-scored-restart-runtime-tests",
    )
    for stem in binaries:
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=ROOT, timeout=120)
    return f"{len(binaries)} C++ goal, keeper-save, ball-flight & scored-restart suites passed", len(binaries)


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
        return skipped_report("SKIPPED: --offline requested; scored goal, keeper saves & ball flight parity skipped cleanly.")

    resolved_analysis = resolve_analysis_dir(ROOT, analysis_dir)
    rom_path = (rom_arg or (resolved_analysis / "Japanese-base-md5-77012436.nes")).resolve()
    pack_path = (pack_arg or (resolved_analysis / "field-ai-pipe-20261204.cmjpack")).resolve()
    resolved_build = build_dir if build_dir is not None else resolve_default_build_dir(ROOT)
    if not resolved_build.is_absolute():
        resolved_build = (ROOT / resolved_build).resolve()

    if not rom_path.is_file() or not pack_path.is_file():
        return skipped_report(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); scored goal & keeper save parity skipped cleanly."
        )
    if not resolved_build.is_dir():
        return skipped_report(f"SKIPPED: Build directory not present ({resolved_build}).")

    try:
        for stem in (
            "captain-phase-session",
            "goal-session-tests",
            "goal-foul-content-tests",
            "goal-foul-session-tests",
            "keeper-session-tests",
            "keeper-save-session-tests",
            "keeper-outcome-session-tests",
            "ball-flight-session-tests",
            "ball-step-tests",
            "ball-recovery-tests",
            "classic-scored-restart-runtime-tests",
        ):
            resolve_binary(resolved_build, stem)
    except FileNotFoundError as exc:
        return skipped_report(f"SKIPPED: Required build artifact missing ({exc}); skipping cleanly.")

    try:
        from py65.devices.mpu6502 import MPU
    except ImportError as exc:
        return skipped_report(f"SKIPPED: Missing py65 ({exc}).")

    from check_attack_clock_original import checkpoint as atk_checkpoint
    from check_keeper_entry_original import keeper_checkpoint
    from check_keeper_saves_original import observe_keeper_save, post_save_checkpoint
    from check_post_goal_original import observe_post_goal
    from check_scored_goal_original import observe_scored_goal
    from reference_identity import PAYLOAD_SHA256
    from trace_ball_recovery_phase import trace_recovery
    from trace_field_script import ObservedCartridge

    rom = rom_path.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError("ROM does not match approved Japanese reference payload")
    prg = rom[16:262160]

    rom_deps = {
        "MPU": MPU,
        "ObservedCartridge": ObservedCartridge,
        "keeper_checkpoint": keeper_checkpoint,
        "post_save_checkpoint": post_save_checkpoint,
        "atk_checkpoint": atk_checkpoint,
        "observe_scored_goal": observe_scored_goal,
        "observe_post_goal": observe_post_goal,
        "observe_keeper_save": observe_keeper_save,
        "trace_recovery": trace_recovery,
    }
    base = _build_base_ram(prg, rom_deps)

    t0 = time.monotonic()
    checks: List[Dict[str, Any]] = []
    with tempfile.TemporaryDirectory(prefix="captain_suite56_parity_") as tmp:
        work = pathlib.Path(tmp)
        s1, n1 = verify_scored_goal_and_post_goal_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "scored_goal_and_post_goal_restart", "status": "pass", "summary": s1, "cases": n1})

        s2, n2 = verify_keeper_saves_and_punch_recovery_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "keeper_saves_and_punch_recovery", "status": "pass", "summary": s2, "cases": n2})

        s3, n3 = verify_session_ball_flight_and_arrival_6502(prg, base, rom_deps, resolved_build, pack_path, work)
        checks.append({"id": "session_ball_flight_and_cell_step", "status": "pass", "summary": s3, "cases": n3})

        s4, n4 = verify_goal_keeper_and_flight_cpp_matrix(resolved_build)
        checks.append({"id": "cpp_goal_keeper_save_and_flight_matrix", "status": "pass", "summary": s4, "cases": n4})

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
        "summary": f"PASS: 6502 scored goal, keeper saves & ball flight parity verified in {elapsed:.2f}s",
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
                "[1/4] Verifying 6502 scored-goal reward/score & post-goal cleanup (26:$85AC->$85F0/$85BF->$85DD)...",
                "[2/4] Verifying 6502 non-goal keeper catch/punch handlers & punch recovery (26:$861C/$8646/$8BE5)...",
                "[3/4] Verifying 6502 session ball-flight setup & cell-by-cell stepping (31:$E73E/$E778)...",
                "[4/4] Verifying 10 C++ goal, keeper-save, ball-flight & scored-restart regression suites...",
            )
            for label, chk in zip(labels, report["checks"]):
                print(label)
                print(f"  PASS: {chk['summary']}")
            print(report["summary"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
