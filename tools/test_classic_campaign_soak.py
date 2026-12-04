#!/usr/bin/env python3
"""Zero-ROM Classic campaign, progression, penalty, CLI lab, and Creator/packager soak suite.

Uses only the Python standard library to orchestrate compiled C++ test binaries,
headless CLI laboratory determinism checks, and the Creator Studio / packager
Python unittest suite.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence


BAD_OUTPUT_RE = re.compile(
    r"\b(?:nan|-nan|inf|-inf|unhandled exception|segmentation fault|assertion failed)\b",
    re.I,
)
UNITTEST_RAN_RE = re.compile(r"Ran (\d+) tests? in ([0-9.]+)s")

CAMPAIGN_PROGRESSION_BINARIES = (
    "classic-fixture-catalog-tests",
    "classic-original-campaign-progression-tests",
    "classic-original-roster-progression-tests",
    "classic-level-progression-tests",
    "classic-penalty-order-tests",
    "classic-penalty-round-tests",
    "classic-original-penalty-session-tests",
    "classic-result-routes-tests",
    "classic-campaign-cleanup-tests",
    "classic-all34-stages-tests",
)

PROTOTYPE_CLI_SCRIPTS = (
    "engine/tests/check_cli.py",
    "engine/tests/check_shot_cli.py",
    "engine/tests/check_state_cli.py",
    "engine/tests/check_preparation_cli.py",
)

EDITOR_UNITTEST_MODULES = (
    "tools/test_rebirth_editor.py",
    "tools/test_classic_mod_validator.py",
    "tools/test_classic_asset_pack_builder.py",
    "tools/test_classic_audio_previewer.py",
    "tools/test_classic_localization_studio.py",
    "tools/test_classic_scene_renderer.py",
    "tools/test_scene_editor.py",
    "tools/test_package_windows_release.py",
)


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Required binary not found in {build_dir}: {stem}{suffix}")


def detect_editor_python(repo_root: pathlib.Path, override: Optional[pathlib.Path]) -> pathlib.Path:
    if override is not None:
        resolved = override.resolve()
        if not resolved.is_file():
            raise FileNotFoundError(f"Specified --editor-python not found: {resolved}")
        return resolved
    candidates = [
        repo_root / "build" / "rebirth-editor-python" / "Scripts" / "python.exe",
        repo_root / "build" / "rebirth-editor-python" / "bin" / "python",
    ]
    for candidate in candidates:
        if candidate.is_file():
            return candidate.resolve()
    return pathlib.Path(sys.executable).resolve()


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    env: Optional[Dict[str, str]] = None,
    timeout: int = 60,
    expected_rc: Optional[int] = 0,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    combined = f"{proc.stdout}\n{proc.stderr}"
    if BAD_OUTPUT_RE.search(combined):
        raise RuntimeError(f"Suspicious NaN/Inf/exception output from {' '.join(cmd)}:\n{combined.strip()}")
    if expected_rc is not None and proc.returncode != expected_rc:
        raise RuntimeError(
            f"Command exited {proc.returncode} (expected {expected_rc}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def synthetic_cmjshot5_pack() -> bytes:
    """Build a minimal zero-ROM CMJSHOT5 content pack supporting shot-lab, field-lab, and phase-session."""
    p = bytearray(b"CMJSHOT5")
    p.extend(bytes(32 + 35))  # SHA-256 + ordinary mappings
    p.extend(b"\x00\x00")     # empty alternate vector
    p.extend(bytes(11))       # generic_slot_offsets
    p.extend(b"\x01\x00" + bytes([1]))        # team_types
    p.extend(b"\x01\x00" + bytes([10] * 31))  # field_players skills
    p.extend(b"\x01\x00" + bytes([10] * 8))   # goalkeepers skills

    # attack: 15 selectors (1..30), 5 move lists (1 move each), 192 curve
    p.extend(bytes([1] * 15))
    for _ in range(5):
        p.extend(b"\x01\x01\x00\x64\x00")
    p.extend(bytes([50] * 192))

    # defense: 15 selectors (1..30), 5 move lists (1 move each), 192 curve
    p.extend(bytes([1] * 15))
    for _ in range(5):
        p.extend(b"\x01\x01\x00\x64\x00")
    p.extend(bytes([50] * 192))

    # keeper: 4 selectors (23..30), 4 move lists (skill=23), 192 curve
    p.extend(bytes([23] * 4))
    for _ in range(4):
        p.extend(b"\x01\x17\x00\x64\x00")
    p.extend(bytes([50] * 192))

    # field_comparison
    p.extend(bytes(10))
    p.extend((256).to_bytes(2, "little") + bytes([128] * 256))
    p.extend((1).to_bytes(2, "little") + bytes([17, 19]))
    p.extend(bytes(4))
    p.extend(bytes([17]) + bytes(1 + 4 + 8))

    # '2': approach, '3': flight
    p.extend(bytes(14 + 36))
    p.extend(bytes(2 + 2 + 4 + 8))

    # '4': movement (sorted 64-entry direction_thresholds ending in 65535 + axis_signs + curve/tables)
    for i in range(64):
        val = 65535 if i == 63 else (i + 1) * 1000
        p.extend(val.to_bytes(2, "little"))
    p.extend(bytes([1] * 8))
    p.extend(bytes(105) + b"\x00\x00\x01\x00" + bytes(4 + 15 + 4800))

    # '5': contact prelude
    p.extend(bytes(14 + 14 + 7))
    return bytes(p)


def synthetic_cmjfield1_state() -> bytes:
    """Build a minimal 239-byte CMJFIELD1 field snapshot for captain-field-lab."""
    b = bytearray(b"CMJFIELD1")
    b.extend(bytes([0, 3, 120, 128, 0, 1, 10, 20, 0, 0]))
    b.extend(bytes(4))  # teams[2]
    for _ in range(22):
        b.extend(bytes([1, 1]) + (500).to_bytes(2, "little"))
    for _ in range(20):
        b.extend((0x6000).to_bytes(2, "little") + (0x8000).to_bytes(2, "little") + bytes([0, 0]))
    b.extend(bytes(8))  # keepers[2]
    return bytes(b)


def run_campaign_progression_tests(build_dir: pathlib.Path, work: pathlib.Path) -> int:
    for stem in CAMPAIGN_PROGRESSION_BINARIES:
        exe = resolve_binary(build_dir, stem)
        t0 = time.monotonic()
        run_checked([exe], cwd=work, timeout=60)
        dt = time.monotonic() - t0
        print(f"  [cpp] {stem} PASS ({dt:.2f}s)")
    return len(CAMPAIGN_PROGRESSION_BINARIES)


def run_cli_lab_checks(repo_root: pathlib.Path, build_dir: pathlib.Path, work: pathlib.Path) -> None:
    shot_lab = resolve_binary(build_dir, "captain-shot-lab")
    field_lab = resolve_binary(build_dir, "captain-field-lab")
    phase_session = resolve_binary(build_dir, "captain-phase-session")
    prototype = resolve_binary(build_dir, "captain-prototype")
    match_runtime_tests = resolve_binary(build_dir, "match-runtime-tests")

    # 1. Strict usage exit codes (rc == 2) on all 4 CLI labs.
    for tool in (shot_lab, field_lab, phase_session, prototype):
        proc = run_checked([tool], cwd=work, expected_rc=2)
        if "Usage:" not in proc.stderr:
            raise RuntimeError(f"Expected Usage banner on stderr for {tool.name}, got: {proc.stderr!r}")
    print("  [cli] usage guard exit=2 verified for shot-lab, field-lab, phase-session, prototype")

    pack = work / "synthetic_v5.cmjpack"
    pack.write_bytes(synthetic_cmjshot5_pack())

    # 2. captain-shot-lab deterministic scene calculation (run twice).
    shot_args = [
        shot_lab,
        pack,
        "--side",
        "0",
        "--level",
        "3",
        "--keeper-level",
        "3",
        "--ball-x",
        "180",
        "--ball-y",
        "128",
    ]
    shot_a = run_checked(shot_args, cwd=work)
    shot_b = run_checked(shot_args, cwd=work)
    if shot_a.stdout != shot_b.stdout or "Outcome: goal | score 1:0" not in shot_a.stdout:
        raise RuntimeError(f"captain-shot-lab deterministic check failed:\n{shot_a.stdout}")
    print("  [cli] captain-shot-lab deterministic run OK (Outcome: goal | score 1:0)")

    # 3. captain-field-lab deterministic --advance --capture (run twice).
    field_state = work / "field_in.cmjstate"
    field_state.write_bytes(synthetic_cmjfield1_state())
    dir_fa = work / "field_a"
    dir_fb = work / "field_b"
    dir_fa.mkdir()
    dir_fb.mkdir()
    fld_a = run_checked([field_lab, pack, field_state, "--advance", "--capture", "out.cmjstate"], cwd=dir_fa)
    fld_b = run_checked([field_lab, pack, field_state, "--advance", "--capture", "out.cmjstate"], cwd=dir_fb)
    bytes_fa = (dir_fa / "out.cmjstate").read_bytes()
    bytes_fb = (dir_fb / "out.cmjstate").read_bytes()
    if (
        fld_a.stdout != fld_b.stdout
        or "Advanced 19 field players" not in fld_a.stdout
        or not bytes_fa.startswith(b"CMJFIELD1")
        or bytes_fa != bytes_fb
    ):
        raise RuntimeError("captain-field-lab deterministic advance/capture failed")
    print(f"  [cli] captain-field-lab deterministic --advance --capture OK ({len(bytes_fa)} bytes CMJFIELD1)")

    # 4. captain-phase-session deterministic cursor poll + capture (run twice).
    session_in = work / "pass_target.cmjsession"
    run_checked([match_runtime_tests, "--write-synthetic-pass-target", session_in], cwd=work)
    dir_pa = work / "ps_a"
    dir_pb = work / "ps_b"
    dir_pa.mkdir()
    dir_pb.mkdir()
    run_pa = run_checked(
        [phase_session, pack, session_in, "--poll-ordinary-human-pass-cursor", "0", "0", "--capture", "out.cmjsession"],
        cwd=dir_pa,
    )
    run_pb = run_checked(
        [phase_session, pack, session_in, "--poll-ordinary-human-pass-cursor", "0", "0", "--capture", "out.cmjsession"],
        cwd=dir_pb,
    )
    bytes_pa = (dir_pa / "out.cmjsession").read_bytes()
    bytes_pb = (dir_pb / "out.cmjsession").read_bytes()
    if (
        run_pa.stdout != run_pb.stdout
        or "ordinary human pass target initialized" not in run_pa.stdout
        or not bytes_pa.startswith(b"CMJSESSION")
        or bytes_pa != bytes_pb
    ):
        raise RuntimeError("captain-phase-session deterministic poll/capture failed")
    ps_hash = hashlib.sha256(bytes_pa).hexdigest()[:16]
    print(f"  [cli] captain-phase-session deterministic --capture OK ({len(bytes_pa)} bytes, sha256={ps_hash})")

    # 5. captain-prototype research protocol / replica verification scripts.
    for rel_script in PROTOTYPE_CLI_SCRIPTS:
        script_path = repo_root / rel_script
        if not script_path.is_file():
            raise FileNotFoundError(f"Missing CLI check script: {script_path}")
        run_checked([sys.executable, script_path, "--binary", prototype], cwd=repo_root, timeout=45)
    print(f"  [cli] captain-prototype protocol suites OK ({len(PROTOTYPE_CLI_SCRIPTS)}/{len(PROTOTYPE_CLI_SCRIPTS)} scripts)")


def run_editor_unittest_suite(repo_root: pathlib.Path, editor_python: pathlib.Path) -> int:
    env = dict(os.environ)
    env["QT_QPA_PLATFORM"] = "offscreen"
    tools_dir = str(repo_root / "tools")
    root_dir = str(repo_root)
    existing_pp = env.get("PYTHONPATH", "")
    pp_parts = [tools_dir, root_dir] + ([existing_pp] if existing_pp else [])
    env["PYTHONPATH"] = os.pathsep.join(pp_parts)

    total_tests = 0
    for rel_module in EDITOR_UNITTEST_MODULES:
        mod_path = repo_root / rel_module
        if not mod_path.is_file():
            raise FileNotFoundError(f"Missing unittest file: {mod_path}")
        proc = run_checked(
            [editor_python, "-m", "unittest", rel_module],
            cwd=repo_root,
            env=env,
            timeout=180,
        )
        combined = f"{proc.stdout}\n{proc.stderr}"
        m = UNITTEST_RAN_RE.search(combined)
        count = int(m.group(1)) if m else 0
        elapsed = m.group(2) if m else "?"
        total_tests += count
        print(f"  [py] {rel_module} OK ({count} tests in {elapsed}s)")
    return total_tests


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Path to compiled Classic build directory (default: build/task013-msvc-final)",
    )
    parser.add_argument(
        "--editor-python",
        type=pathlib.Path,
        default=None,
        help="Python interpreter for Creator Studio / PySide6 tests (auto-detects build/rebirth-editor-python)",
    )
    parser.add_argument(
        "--skip-editor-suite",
        action="store_true",
        help="Skip the Python Creator Studio & packaging unittest suite",
    )
    args = parser.parse_args(argv)

    started = time.monotonic()
    build_dir = args.build_dir.resolve()
    editor_python = detect_editor_python(repo_root, args.editor_python)

    try:
        with tempfile.TemporaryDirectory(prefix="captain_campaign_soak_") as tmp:
            work = pathlib.Path(tmp)

            print(f"[1/3] Running {len(CAMPAIGN_PROGRESSION_BINARIES)} Classic campaign/progression/penalty C++ test binaries...")
            cpp_count = run_campaign_progression_tests(build_dir, work)

            print("[2/3] Running headless CLI lab checks (shot-lab, field-lab, phase-session, prototype)...")
            run_cli_lab_checks(repo_root, build_dir, work)

        py_count = 0
        if not args.skip_editor_suite:
            print(f"[3/3] Running Creator Studio & packaging Python unittest suite ({editor_python})...")
            py_count = run_editor_unittest_suite(repo_root, editor_python)
        else:
            print("[3/3] Skipped Creator Studio & packaging Python unittest suite (--skip-editor-suite)")

        elapsed = time.monotonic() - started
        print(
            f"PASS: Classic campaign & toolchain soak complete in {elapsed:.2f}s "
            f"({cpp_count}/{cpp_count} C++ suites, 4/4 CLI labs, {py_count} Python/Qt tests)"
        )
        return 0
    except Exception as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
