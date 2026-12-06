#!/usr/bin/env python3
"""Compile/invoke classic_chiptune_sequencer_tests to export and audit 44100 Hz PCM16 mono preview WAVs.

Exports strictly outside the Git checkout (to a user-supplied --out-dir or OS temp directory)
and independently verifies every WAV header, peak bound (|pcm| <= 32767), RMS, and 64-bit FNV-1a digest.
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True

REPO_ROOT = Path(__file__).resolve().parent.parent
SEQUENCER_CPP = REPO_ROOT / "engine" / "src" / "classic_chiptune_sequencer.cpp"
SEQUENCER_TESTS_CPP = REPO_ROOT / "engine" / "tests" / "classic_chiptune_sequencer_tests.cpp"
INCLUDE_DIR = REPO_ROOT / "engine" / "include"

EXPECTED_THEMES = (
    "title_theme",
    "password_menu",
    "sao_paulo_match",
    "japan_youth_match",
    "world_youth_match",
    "brazil_final_match",
    "rival_duel_tension",
    "special_shot_climax",
    "halftime_tactics",
    "victory_fanfare",
    "defeat_reflect",
    "penalty_shootout",
)

EXPECTED_STINGERS = (
    "goal_sting",
    "whistle_break",
    "level_up_jingle",
    "stage_clear_chime",
    "password_valid_chime",
    "rival_intro_sting",
)

VSDEVCMD_CANDIDATES = (
    Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"),
    Path(r"C:\Program Files\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"),
    Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"),
    Path(r"C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"),
    Path(r"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat"),
)


def fnv1a_64_bytes(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def is_inside_repo(candidate: Path, repo_root: Path = REPO_ROOT) -> bool:
    try:
        resolved = candidate.resolve()
        root_resolved = repo_root.resolve()
        resolved.relative_to(root_resolved)
        return True
    except ValueError:
        return False


def validate_out_dir(out_dir_raw: str, repo_root: Path = REPO_ROOT) -> Path:
    if not out_dir_raw or not out_dir_raw.strip():
        raise ValueError("--out-dir must not be empty")
    out_dir = Path(out_dir_raw)
    if out_dir.exists() and not out_dir.is_dir():
        raise ValueError(f"--out-dir exists and is not a directory: {out_dir}")
    if is_inside_repo(out_dir, repo_root=repo_root):
        raise ValueError(
            f"Refusing to write preview .wav files inside Git checkout: {out_dir.resolve()}"
        )
    return out_dir


def find_vsdevcmd() -> Path | None:
    for p in VSDEVCMD_CANDIDATES:
        if p.is_file():
            return p
    return None


def compile_sequencer_tests(build_dir: Path) -> Path:
    build_dir.mkdir(parents=True, exist_ok=True)
    if os.name == "nt":
        exe_path = build_dir / "classic_chiptune_sequencer_tests.exe"
        obj_dir = build_dir / "obj"
        obj_dir.mkdir(parents=True, exist_ok=True)
        vsdev = find_vsdevcmd()
        if vsdev is not None:
            bat_path = build_dir / "build_chiptune_tests.bat"
            bat_content = (
                "@echo off\n"
                f'call "{vsdev}" -arch=amd64 -host_arch=amd64 >nul || exit /b 1\n'
                f'cl.exe /nologo /std:c++17 /W4 /WX /permissive- /utf-8 /EHsc /O2 /MD '
                f'/I"{INCLUDE_DIR}" /Fo"{obj_dir}\\\\" /Fe:"{exe_path}" '
                f'"{SEQUENCER_CPP}" "{SEQUENCER_TESTS_CPP}" || exit /b 1\n'
            )
            bat_path.write_text(bat_content, encoding="ascii")
            proc = subprocess.run(
                ["cmd.exe", "/c", str(bat_path)],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=120,
            )
        else:
            proc = subprocess.run(
                [
                    "cl.exe", "/nologo", "/std:c++17", "/W4", "/WX", "/permissive-",
                    "/utf-8", "/EHsc", "/O2", "/MD",
                    f"/I{INCLUDE_DIR}", f"/Fo{obj_dir}\\", f"/Fe:{exe_path}",
                    str(SEQUENCER_CPP), str(SEQUENCER_TESTS_CPP),
                ],
                cwd=str(REPO_ROOT),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=120,
            )
        if proc.returncode != 0 or not exe_path.is_file():
            raise RuntimeError(f"Failed to compile chiptune tests:\n{proc.stdout}\n{proc.stderr}")
        return exe_path

    exe_path = build_dir / "classic_chiptune_sequencer_tests"
    compiler = os.environ.get("CXX", "c++")
    proc = subprocess.run(
        [
            compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            f"-I{INCLUDE_DIR}", str(SEQUENCER_CPP), str(SEQUENCER_TESTS_CPP),
            "-o", str(exe_path),
        ],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )
    if proc.returncode != 0 or not exe_path.is_file():
        raise RuntimeError(f"Failed to compile chiptune tests:\n{proc.stdout}\n{proc.stderr}")
    return exe_path


def verify_wav_file(wav_path: Path, expected_sample_count: int, expected_digest_hex: str) -> dict:
    raw = wav_path.read_bytes()
    if len(raw) < 44:
        raise ValueError(f"{wav_path.name}: truncated WAV header ({len(raw)} bytes)")
    riff_tag, riff_size, wave_tag = struct.unpack_from("<4sI4s", raw, 0)
    fmt_tag, fmt_size, audio_fmt, channels, sample_rate, byte_rate, block_align, bits_per_sample = (
        struct.unpack_from("<4sIHHIIHH", raw, 12)
    )
    data_tag, data_bytes = struct.unpack_from("<4sI", raw, 36)

    if riff_tag != b"RIFF" or wave_tag != b"WAVE":
        raise ValueError(f"{wav_path.name}: invalid RIFF/WAVE header")
    if fmt_tag != b"fmt " or fmt_size != 16 or audio_fmt != 1:
        raise ValueError(f"{wav_path.name}: invalid PCM fmt chunk")
    if channels != 1 or sample_rate != 44100 or byte_rate != 88200 or block_align != 2 or bits_per_sample != 16:
        raise ValueError(
            f"{wav_path.name}: unexpected PCM format ch={channels} sr={sample_rate} bps={bits_per_sample}"
        )
    if data_tag != b"data":
        raise ValueError(f"{wav_path.name}: missing data chunk")
    if len(raw) != 44 + data_bytes or riff_size != 36 + data_bytes:
        raise ValueError(f"{wav_path.name}: RIFF/data byte size mismatch")
    if data_bytes != expected_sample_count * 2:
        raise ValueError(f"{wav_path.name}: sample count mismatch ({data_bytes // 2} != {expected_sample_count})")

    pcm_bytes = raw[44:]
    samples = struct.unpack("<" + "h" * expected_sample_count, pcm_bytes)
    peak_abs = max(abs(s) for s in samples) if samples else 0
    if peak_abs > 32767:
        raise ValueError(f"{wav_path.name}: sample clipping violation peak_abs={peak_abs} > 32767")
    if peak_abs <= 1000:
        raise ValueError(f"{wav_path.name}: unexpectedly silent peak_abs={peak_abs}")

    rms = math.sqrt(sum((s / 32768.0) ** 2 for s in samples) / len(samples))
    if rms < 0.03:
        raise ValueError(f"{wav_path.name}: RMS too low ({rms:.6f} < 0.03)")

    digest_hex = f"0x{fnv1a_64_bytes(pcm_bytes):016X}"
    if digest_hex != expected_digest_hex:
        raise ValueError(f"{wav_path.name}: digest mismatch ({digest_hex} != {expected_digest_hex})")

    return {
        "filename": wav_path.name,
        "sample_count": expected_sample_count,
        "file_bytes": len(raw),
        "peak_abs": peak_abs,
        "rms": round(rms, 6),
        "fnv1a_64": digest_hex,
    }


def export_and_audit(out_dir_raw: str, binary_path: Path | None = None) -> dict:
    out_dir = validate_out_dir(out_dir_raw)
    out_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="chiptune-build-") as tmp_build:
        exe = binary_path if binary_path is not None else compile_sequencer_tests(Path(tmp_build))
        if not exe.is_file():
            raise FileNotFoundError(f"Test binary not found: {exe}")

        manifest_proc = subprocess.run(
            [str(exe), "--export-manifest"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=30,
        )
        if manifest_proc.returncode != 0:
            raise RuntimeError(f"--export-manifest failed: {manifest_proc.stderr}")
        manifest = json.loads(manifest_proc.stdout)

        export_proc = subprocess.run(
            [str(exe), "--export-wav-dir", str(out_dir)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            timeout=60,
        )
        if export_proc.returncode != 0:
            raise RuntimeError(f"--export-wav-dir failed: {export_proc.stderr}")
        summary = json.loads(export_proc.stdout)

    if summary.get("sample_rate") != 44100:
        raise ValueError(f"Unexpected sample_rate: {summary.get('sample_rate')}")
    if summary.get("theme_count") != 12 or summary.get("stinger_count") != 6:
        raise ValueError("Unexpected theme/stinger count in export summary")

    files = summary.get("files", [])
    if len(files) != 18:
        raise ValueError(f"Expected 18 exported WAV files, got {len(files)}")

    seen_ids: set[str] = set()
    seen_digests: set[str] = set()
    audited_files = []
    for entry in files:
        fid = entry["id"]
        seen_ids.add(fid)
        wav_path = out_dir / entry["filename"]
        if not wav_path.is_file():
            raise FileNotFoundError(f"Missing exported WAV: {wav_path}")
        checked = verify_wav_file(wav_path, int(entry["sample_count"]), str(entry["fnv1a_64"]))
        seen_digests.add(checked["fnv1a_64"])
        audited_files.append(checked)

    expected_all = set(EXPECTED_THEMES) | set(EXPECTED_STINGERS)
    if seen_ids != expected_all:
        raise ValueError(f"ID mismatch: missing={expected_all - seen_ids}, extra={seen_ids - expected_all}")
    if len(seen_digests) != 18:
        raise ValueError("Duplicate WAV digests detected across exported themes/stingers")

    return {
        "status": "PASS",
        "out_dir": str(out_dir.resolve()),
        "manifest_theme_count": manifest.get("theme_count"),
        "manifest_sfx_count": manifest.get("sfx_count"),
        "exported_file_count": len(audited_files),
        "unique_digest_count": len(seen_digests),
        "files": audited_files,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Export and audit 44100 Hz PCM16 mono chiptune preview WAVs outside the Git checkout."
    )
    parser.add_argument(
        "--out-dir",
        required=True,
        help="Destination directory outside the Git repository for preview .wav files.",
    )
    parser.add_argument(
        "--binary",
        default=None,
        help="Optional prebuilt classic_chiptune_sequencer_tests executable path.",
    )
    args = parser.parse_args(argv)

    try:
        bin_path = Path(args.binary) if args.binary else None
        report = export_and_audit(args.out_dir, binary_path=bin_path)
    except Exception as exc:  # noqa: BLE001
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1

    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
