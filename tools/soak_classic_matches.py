#!/usr/bin/env python3
"""Zero-ROM multi-seed Classic simulation soak, CMJMATCH roundtrip, and mod-kit verifier.

Uses only the Python standard library and compiled headless/host binaries in a build
directory (default: build/task013-msvc-final) with synthetic CMJSHOT1 / CMJSESSION data.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import time
from typing import Dict, List, Optional, Sequence, Tuple


FORBIDDEN_EXTENSIONS = {
    ".nes",
    ".fds",
    ".ips",
    ".bps",
    ".ups",
    ".xdelta",
    ".cmjpack",
    ".cmjpdist",
    ".cmjball",
    ".ram",
    ".sav",
    ".state",
}

BAD_OUTPUT_RE = re.compile(r"\b(?:nan|-nan|inf|-inf|unhandled exception|segmentation fault|assertion failed)\b", re.I)
SEQUENCE_LINE_RE = re.compile(r"^sequence (\d+) phase (\d+) random (\d+),(\d+)$")


def synthetic_pack() -> bytes:
    """Build a minimal redistributable CMJSHOT1 content pack without ROM data."""
    one_profile = b"\x01\x00"
    empty_vector = b"\x00\x00"
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b"".join(
        (
            b"CMJSHOT1",
            bytes(32),
            bytes(35),
            empty_vector,
            bytes(11),
            empty_vector,
            one_profile,
            bytes(31),
            one_profile,
            bytes(8),
            field_actions,
            field_actions,
            keeper_actions,
            bytes(10),
            one_profile,
            bytes(1),
            one_profile,
            bytes(2),
            bytes(4),
            bytes(2),
            bytes(4),
            bytes(8),
        )
    )


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Required executable not found in {build_dir}: {stem}{suffix}")


def optional_binary(build_dir: pathlib.Path, stem: str) -> Optional[pathlib.Path]:
    try:
        return resolve_binary(build_dir, stem)
    except FileNotFoundError:
        return None


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    env: Optional[Dict[str, str]] = None,
    timeout: int = 30,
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
        raise RuntimeError(f"Suspicious error/NaN/Inf output from {' '.join(cmd)}:\n{combined.strip()}")
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def parse_sequence_lines(stdout: str, expected_start: int, expected_count: int) -> List[Tuple[int, int, int, int]]:
    rows: List[Tuple[int, int, int, int]] = []
    for line in stdout.splitlines():
        m = SEQUENCE_LINE_RE.match(line.strip())
        if m:
            seq, phase, r1, r2 = (int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)))
            if not (0 <= r1 <= 255 and 0 <= r2 <= 255):
                raise RuntimeError(f"Random byte out of range in line: {line}")
            rows.append((seq, phase, r1, r2))
    if len(rows) != expected_count:
        raise RuntimeError(f"Expected {expected_count} sequence lines, got {len(rows)}")
    expected_seqs = list(range(expected_start, expected_start + expected_count))
    actual_seqs = [row[0] for row in rows]
    if actual_seqs != expected_seqs:
        raise RuntimeError(f"Non-monotonic sequences: expected {expected_seqs[:3]}..{expected_seqs[-1]}, got {actual_seqs[:3]}..{actual_seqs[-1]}")
    return rows


def verify_bmp(path: pathlib.Path) -> Tuple[int, int]:
    if not path.is_file():
        raise RuntimeError(f"Expected rendered BMP missing: {path}")
    data = path.read_bytes()
    if len(data) < 54 or not data.startswith(b"BM"):
        raise RuntimeError(f"Invalid BMP header in {path} (size={len(data)})")
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    if width <= 0 or height == 0 or bpp not in (24, 32):
        raise RuntimeError(f"Unexpected BMP geometry in {path}: {width}x{height}@{bpp}bpp")
    if len(data) <= 10_000:
        raise RuntimeError(f"BMP payload unexpectedly small ({len(data)} bytes): {path}")
    return width, abs(height)


def verify_cmjmatch_header(path: pathlib.Path) -> bytes:
    data = path.read_bytes()
    if len(data) < 64 or not data.startswith(b"CMJMATCH"):
        raise RuntimeError(f"Invalid CMJMATCH save file {path}: size={len(data)}, magic={data[:8]!r}")
    return data


def run_multi_seed_soak(
    *,
    match_lab: pathlib.Path,
    match_runtime_tests: pathlib.Path,
    work: pathlib.Path,
    pack: pathlib.Path,
    pass_target_session: pathlib.Path,
    seeds: int,
    ticks: int,
) -> Dict[int, Tuple[bytes, List[Tuple[int, int, int, int]]]]:
    # Also verify synthetic-session creation & clean handling.
    basic_session = work / "synthetic_basic.cmjsession"
    run_checked([match_runtime_tests, "--write-synthetic-session", basic_session], cwd=work)
    basic_save = work / "synthetic_basic.cmjmatch"
    run_checked([match_lab, pack, basic_session, "--demo", "1", "1", "--save", basic_save], cwd=work)
    verify_cmjmatch_header(basic_save)

    results: Dict[int, Tuple[bytes, List[Tuple[int, int, int, int]]]] = {}
    unique_hashes = set()

    for seed in range(1, seeds + 1):
        save_a = work / f"seed_{seed}_a.cmjmatch"
        save_b = work / f"seed_{seed}_b.cmjmatch"
        proc_a = run_checked(
            [match_lab, pack, pass_target_session, "--demo", str(seed), str(ticks), "--save", save_a],
            cwd=work,
        )
        proc_b = run_checked(
            [match_lab, pack, pass_target_session, "--demo", str(seed), str(ticks), "--save", save_b],
            cwd=work,
        )
        rows_a = parse_sequence_lines(proc_a.stdout, 1, ticks)
        rows_b = parse_sequence_lines(proc_b.stdout, 1, ticks)
        if rows_a != rows_b:
            raise RuntimeError(f"Seed {seed} trajectory mismatch between deterministic runs")

        bytes_a = verify_cmjmatch_header(save_a)
        bytes_b = verify_cmjmatch_header(save_b)
        if bytes_a != bytes_b:
            raise RuntimeError(f"Seed {seed} CMJMATCH binary mismatch between deterministic runs")

        digest = sha256_bytes(bytes_a)
        unique_hashes.add(digest)
        results[seed] = (bytes_a, rows_a)
        print(f"  [seed {seed:2d}/{seeds}] {ticks} ticks deterministic OK | last={rows_a[-1]} | sha256={digest[:16]}")

    if len(unique_hashes) != seeds:
        raise RuntimeError(f"Expected {seeds} distinct seed hashes across seeds 1..{seeds}, got {len(unique_hashes)}")

    # Parameterized option soak (ball fractions + retained defense action) on boundary seeds.
    for seed in (1, seeds):
        opt_a = work / f"opt_seed_{seed}_a.cmjmatch"
        opt_b = work / f"opt_seed_{seed}_b.cmjmatch"
        cmd_base = [
            match_lab,
            pack,
            pass_target_session,
            "--demo",
            str(seed),
            str(ticks),
            "--ball-fractions",
            "128",
            "64",
            "--retained-defense-action",
            "3",
        ]
        pa = run_checked([*cmd_base, "--save", opt_a], cwd=work)
        pb = run_checked([*cmd_base, "--save", opt_b], cwd=work)
        ra = parse_sequence_lines(pa.stdout, 1, ticks)
        rb = parse_sequence_lines(pb.stdout, 1, ticks)
        ba = verify_cmjmatch_header(opt_a)
        bb = verify_cmjmatch_header(opt_b)
        if ra != rb or ba != bb:
            raise RuntimeError(f"Parameterized demo soak determinism mismatch on seed {seed}")
    print(f"  [options] ball-fractions + retained-defense-action deterministic OK (seeds 1, {seeds})")
    return results


def run_roundtrip_checks(
    *,
    match_lab: pathlib.Path,
    period_runtime_tests: pathlib.Path,
    work: pathlib.Path,
    pack: pathlib.Path,
    pass_target_session: pathlib.Path,
    seed_baselines: Dict[int, Tuple[bytes, List[Tuple[int, int, int, int]]]],
    ticks: int,
) -> None:
    if ticks < 3:
        raise ValueError("--ticks must be >= 3 for 3-stage split roundtrip checks")
    chunk1 = ticks // 3
    chunk2 = ticks // 3
    chunk3 = ticks - chunk1 - chunk2

    for seed, (baseline_bytes, baseline_rows) in sorted(seed_baselines.items()):
        p1 = work / f"rt_{seed}_1.cmjmatch"
        p2 = work / f"rt_{seed}_2.cmjmatch"
        p3 = work / f"rt_{seed}_3.cmjmatch"

        proc1 = run_checked(
            [match_lab, pack, pass_target_session, "--demo", str(seed), str(chunk1), "--save", p1],
            cwd=work,
        )
        proc2 = run_checked(
            [match_lab, pack, "--resume", p1, str(chunk2), "--save", p2],
            cwd=work,
        )
        proc3 = run_checked(
            [match_lab, pack, "--resume", p2, str(chunk3), "--save", p3],
            cwd=work,
        )
        combined_rows = (
            parse_sequence_lines(proc1.stdout, 1, chunk1)
            + parse_sequence_lines(proc2.stdout, chunk1 + 1, chunk2)
            + parse_sequence_lines(proc3.stdout, chunk1 + chunk2 + 1, chunk3)
        )
        if combined_rows != baseline_rows:
            raise RuntimeError(f"Seed {seed} split-resume trajectory diverged from continuous run")
        resumed_bytes = verify_cmjmatch_header(p3)
        if resumed_bytes != baseline_bytes:
            raise RuntimeError(
                f"Seed {seed} CMJMATCH 3-stage roundtrip mismatch: "
                f"{sha256_bytes(resumed_bytes)[:16]} != {sha256_bytes(baseline_bytes)[:16]}"
            )
        # Extended +1 tick CLI phase continuation parity across baseline vs split-resumed save
        ext_a = work / f"ext_{seed}_a.cmjmatch"
        ext_b = work / f"ext_{seed}_b.cmjmatch"
        pa_ext = run_checked([match_lab, pack, "--resume", work / f"seed_{seed}_a.cmjmatch", "1", "--save", ext_a], cwd=work)
        pb_ext = run_checked([match_lab, pack, "--resume", p3, "1", "--save", ext_b], cwd=work)
        if (
            parse_sequence_lines(pa_ext.stdout, ticks + 1, 1) != parse_sequence_lines(pb_ext.stdout, ticks + 1, 1)
            or verify_cmjmatch_header(ext_a) != verify_cmjmatch_header(ext_b)
        ):
            raise RuntimeError(f"Seed {seed} post-resume +1 tick continuation diverged")
    print(
        f"  [roundtrip] {len(seed_baselines)}/{len(seed_baselines)} seeds 3-stage split-resume "
        f"({chunk1}+{chunk2}+{chunk3}) +1-tick continuation byte-identical OK"
    )

    # Negative atomic-rejection checks: corrupted save and mismatched pack identity.
    sample_save = work / "seed_1_a.cmjmatch"
    corrupt_save = work / "corrupt.cmjmatch"
    raw = bytearray(sample_save.read_bytes())
    raw[-17] ^= 0xFF
    corrupt_save.write_bytes(bytes(raw))
    corrupt_proc = subprocess.run(
        [str(match_lab), str(pack), "--resume", str(corrupt_save), "1"],
        cwd=str(work),
        capture_output=True,
        text=True,
        timeout=15,
    )
    if corrupt_proc.returncode == 0:
        raise RuntimeError("Corrupted CMJMATCH save was unexpectedly accepted")

    wrong_pack = work / "wrong.cmjpack"
    wrong_pack.write_bytes(synthetic_pack() + b"x")
    mismatch_proc = subprocess.run(
        [str(match_lab), str(wrong_pack), "--resume", str(sample_save), "1"],
        cwd=str(work),
        capture_output=True,
        text=True,
        timeout=15,
    )
    if mismatch_proc.returncode == 0:
        raise RuntimeError("Mismatched CMJSHOT pack identity was unexpectedly accepted")
    print("  [roundtrip] atomic rejection of corrupted save + pack identity mismatch OK")

    run_checked([period_runtime_tests], cwd=work)
    print("  [roundtrip] classic-period-runtime-tests OK")


def run_replay_theater_host_determinism(
    *,
    build_dir: pathlib.Path,
    work: pathlib.Path,
    pack: pathlib.Path,
    seeds: int,
) -> None:
    sdl_host = optional_binary(build_dir, "captain-classic-sdl")
    win32_host = optional_binary(build_dir, "captain-match-window")
    if sdl_host is None and win32_host is None:
        return
    save_dir = work / "replay_saves"
    save_dir.mkdir(exist_ok=True)
    sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")

    checked_hosts: List[str] = []
    if sdl_host is not None:
        for seed in range(1, seeds + 1):
            bmp_base = work / f"rt_sdl_base_{seed}.bmp"
            bmp_split = work / f"rt_sdl_split_{seed}.bmp"
            run_checked(
                [
                    sdl_host, pack, "--resume", work / f"seed_{seed}_a.cmjmatch",
                    "--save-dir", save_dir, "--replay-theater", "--no-audio", "--render-check", bmp_base,
                ],
                cwd=work, env=sdl_env,
            )
            run_checked(
                [
                    sdl_host, pack, "--resume", work / f"rt_{seed}_3.cmjmatch",
                    "--save-dir", save_dir, "--replay-theater", "--no-audio", "--render-check", bmp_split,
                ],
                cwd=work, env=sdl_env,
            )
            verify_bmp(bmp_base)
            if bmp_base.read_bytes() != bmp_split.read_bytes():
                raise RuntimeError(f"SDL replay-theater render diverged after split-resume on seed {seed}")
        checked_hosts.append(f"SDL {seeds}/{seeds}")

    if win32_host is not None:
        for seed in range(1, seeds + 1):
            bmp_base = work / f"rt_win_base_{seed}.bmp"
            bmp_split = work / f"rt_win_split_{seed}.bmp"
            run_checked(
                [
                    win32_host, pack, "--resume", work / f"seed_{seed}_a.cmjmatch",
                    "--save-dir", save_dir, "--replay-theater", "--no-audio", "--render-check", bmp_base,
                ],
                cwd=work,
            )
            run_checked(
                [
                    win32_host, pack, "--resume", work / f"rt_{seed}_3.cmjmatch",
                    "--save-dir", save_dir, "--replay-theater", "--no-audio", "--render-check", bmp_split,
                ],
                cwd=work,
            )
            verify_bmp(bmp_base)
            if bmp_base.read_bytes() != bmp_split.read_bytes():
                raise RuntimeError(f"Win32 replay-theater render diverged after split-resume on seed {seed}")
        checked_hosts.append(f"Win32 {seeds}/{seeds}")

    print(f"  [replay-theater] deterministic host bookmark/highlight smoke OK ({', '.join(checked_hosts)})")


def run_agy_platform_suites(
    *,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> None:
    save_slots_cwd = work / "codex-scratch-task018-saves"
    save_slots_cwd.mkdir(parents=True, exist_ok=True)
    for stem, suite_cwd in (
        ("classic-agy-save-slots-tests", save_slots_cwd),
        ("classic-agy-replay-theater-tests", work),
        ("classic-agy-input-map-tests", work),
    ):
        exe = resolve_binary(build_dir, stem)
        run_checked([exe], cwd=suite_cwd)
        print(f"  [agy] {stem} OK")


def audit_mod_kit_tree(mod_kit: pathlib.Path) -> None:
    if not mod_kit.is_dir():
        raise FileNotFoundError(f"Mod kit directory does not exist: {mod_kit}")
    manifest_path = mod_kit / "manifest.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Mod kit missing manifest.json: {manifest_path}")

    for item in mod_kit.rglob("*"):
        if item.is_file() and item.suffix.lower() in FORBIDDEN_EXTENSIONS:
            raise RuntimeError(f"Forbidden ROM/patch/RAM file inside mod kit: {item}")

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("schema_version") != 1:
        raise RuntimeError(f"Unexpected schema_version in {manifest_path}: {manifest.get('schema_version')!r}")
    if not manifest.get("pack_id") or not isinstance(manifest.get("layers"), dict):
        raise RuntimeError(f"Malformed manifest.json fields in {manifest_path}")

    for layer_name, rel in manifest["layers"].items():
        if not isinstance(rel, str) or not rel or ".." in pathlib.PurePosixPath(rel).parts:
            raise RuntimeError(f"Unsafe layer path for {layer_name!r}: {rel!r}")
        layer_path = mod_kit / rel
        if not layer_path.exists():
            raise RuntimeError(f"Missing mod layer {layer_name!r}: {layer_path}")
        if layer_path.suffix.lower() == ".json":
            json.loads(layer_path.read_text(encoding="utf-8"))

    audio_manifest = mod_kit / manifest["layers"]["audio"]
    audio_data = json.loads(audio_manifest.read_text(encoding="utf-8"))
    for cue in audio_data.get("cues", {}).values():
        rel_wav = cue.get("file") if isinstance(cue, dict) else None
        if rel_wav:
            wav_path = audio_manifest.parent / rel_wav
            if not wav_path.is_file():
                raise RuntimeError(f"Missing audio cue file: {wav_path}")


def run_mod_kit_checks(
    *,
    build_dir: pathlib.Path,
    mod_kit: pathlib.Path,
    mod_manifest_tests: pathlib.Path,
    work: pathlib.Path,
    pack: pathlib.Path,
    save_file: pathlib.Path,
) -> None:
    audit_mod_kit_tree(mod_kit)
    print(f"  [mod-kit] static zero-ROM manifest & tree audit OK ({mod_kit})")

    manifest_proc = run_checked([mod_manifest_tests], cwd=work)
    print(f"  [mod-kit] classic-agy-mod-manifest-tests OK ({manifest_proc.stdout.strip()})")

    sdl_host = optional_binary(build_dir, "captain-classic-sdl")
    win32_host = optional_binary(build_dir, "captain-match-window")
    if sdl_host is None and win32_host is None:
        raise RuntimeError(f"Neither captain-classic-sdl nor captain-match-window found in {build_dir}")

    sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    if sdl_host is not None:
        for lang in ("en", "ar", "ja"):
            bmp = work / f"sdl_mod_{lang}.bmp"
            run_checked(
                [
                    sdl_host,
                    pack,
                    "--resume",
                    save_file,
                    "--mod-pack",
                    mod_kit,
                    "--story-preview",
                    "--lang",
                    lang,
                    "--no-audio",
                    "--render-check",
                    bmp,
                ],
                cwd=work,
                env=sdl_env,
            )
            w, h = verify_bmp(bmp)
        print(f"  [mod-kit] captain-classic-sdl --mod-pack (en/ar/ja, {w}x{h} BMP) OK")

        missing_mod = work / "missing_mod_dir"
        neg_proc = subprocess.run(
            [
                str(sdl_host),
                str(pack),
                "--resume",
                str(save_file),
                "--mod-pack",
                str(missing_mod),
                "--no-audio",
                "--render-check",
                str(work / "should_not_exist.bmp"),
            ],
            cwd=str(work),
            env=sdl_env,
            capture_output=True,
            text=True,
            timeout=15,
        )
        if neg_proc.returncode == 0 or (work / "should_not_exist.bmp").exists():
            raise RuntimeError("captain-classic-sdl unexpectedly succeeded on missing --mod-pack")
        print("  [mod-kit] captain-classic-sdl missing-mod rejection OK")

    if win32_host is not None:
        for lang in ("en", "ar", "ja"):
            bmp = work / f"win32_mod_{lang}.bmp"
            run_checked(
                [
                    win32_host,
                    pack,
                    "--resume",
                    save_file,
                    "--mod-pack",
                    mod_kit,
                    "--story-preview",
                    "--language",
                    lang,
                    "--no-audio",
                    "--render-check",
                    bmp,
                ],
                cwd=work,
            )
            w, h = verify_bmp(bmp)
        print(f"  [mod-kit] captain-match-window --mod-pack (en/ar/ja, {w}x{h} BMP) OK")


def main(argv: Optional[Sequence[str]] = None) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=pathlib.Path,
        default=repo_root / "build" / "task013-msvc-final",
        help="Path to compiled build directory containing Classic CLI/host binaries",
    )
    parser.add_argument(
        "--mod-kit",
        type=pathlib.Path,
        default=repo_root / "examples" / "classic_mod_kit",
        help="Path to zero-ROM Classic mod kit directory",
    )
    parser.add_argument("--seeds", type=int, default=15, help="Number of seeds 1..N to soak (default: 15)")
    parser.add_argument("--ticks", type=int, default=120, help="Simulation ticks per seed (default: 120)")
    args = parser.parse_args(argv)

    if args.seeds < 1:
        print("Error: --seeds must be >= 1", file=sys.stderr)
        return 2
    if args.ticks < 3:
        print("Error: --ticks must be >= 3", file=sys.stderr)
        return 2

    started = time.monotonic()
    build_dir = args.build_dir.resolve()
    mod_kit = args.mod_kit.resolve()

    try:
        match_lab = resolve_binary(build_dir, "captain-match-lab")
        match_runtime_tests = resolve_binary(build_dir, "match-runtime-tests")
        mod_manifest_tests = resolve_binary(build_dir, "classic-agy-mod-manifest-tests")
        period_runtime_tests = resolve_binary(build_dir, "classic-period-runtime-tests")

        with tempfile.TemporaryDirectory(prefix="captain_soak_") as tmp:
            work = pathlib.Path(tmp)
            pack = work / "synthetic.cmjpack"
            pack.write_bytes(synthetic_pack())

            pass_target_session = work / "synthetic_pass_target.cmjsession"
            run_checked([match_runtime_tests, "--write-synthetic-pass-target", pass_target_session], cwd=work)

            print(f"[1/4] Multi-seed Classic simulation soak (seeds 1..{args.seeds}, {args.ticks} ticks x2)...")
            baselines = run_multi_seed_soak(
                match_lab=match_lab,
                match_runtime_tests=match_runtime_tests,
                work=work,
                pack=pack,
                pass_target_session=pass_target_session,
                seeds=args.seeds,
                ticks=args.ticks,
            )

            print("[2/4] CMJMATCH binary save/reload roundtrip & replay-theater determinism checks...")
            run_roundtrip_checks(
                match_lab=match_lab,
                period_runtime_tests=period_runtime_tests,
                work=work,
                pack=pack,
                pass_target_session=pass_target_session,
                seed_baselines=baselines,
                ticks=args.ticks,
            )
            run_replay_theater_host_determinism(
                build_dir=build_dir,
                work=work,
                pack=pack,
                seeds=args.seeds,
            )

            print("[3/4] AGY save-slots, replay-theater & input-map C++ suites...")
            run_agy_platform_suites(build_dir=build_dir, work=work)

            print("[4/4] Zero-ROM mod-kit load checks...")
            run_mod_kit_checks(
                build_dir=build_dir,
                mod_kit=mod_kit,
                mod_manifest_tests=mod_manifest_tests,
                work=work,
                pack=pack,
                save_file=work / "seed_1_a.cmjmatch",
            )

        elapsed = time.monotonic() - started
        print(
            f"PASS: Classic zero-ROM soak complete in {elapsed:.2f}s "
            f"({args.seeds}/{args.seeds} seeds deterministic, {args.seeds}/{args.seeds} 3-stage CMJMATCH + replay-theater roundtrips, 3/3 AGY suites, mod-kit verified)"
        )
        return 0
    except Exception as exc:
        print(f"FAIL: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
