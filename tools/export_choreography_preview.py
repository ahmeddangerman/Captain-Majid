#!/usr/bin/env python3
"""Export and validate Vanilla Classic match choreography timelines outside Git."""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
from typing import Any, Dict, List, Optional, Sequence, Tuple


REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent

AUTHENTIC_CLIP_KEYS = frozenset(
    {
        "idle",
        "run",
        "dribble",
        "shoot",
        "pass",
        "tackle",
        "block",
        "intercept",
        "stunned",
        "celebrate",
    }
)

AUTHENTIC_EXPR_KEYS = frozenset(
    {
        "neutral",
        "determined",
        "shocked",
        "shouting",
        "smiling",
        "exhausted",
    }
)

EXPECTED_SHOT_ARCHETYPES = frozenset(
    {
        "ordinary",
        "drive",
        "tiger",
        "falcon",
        "fire",
        "twin",
        "skylab",
        "cyclone",
        "overhead",
        "volley",
    }
)

EXPECTED_KEEPER_REACTIONS = frozenset(
    {
        "catch",
        "punch_rebound",
        "blow_away_net",
        "post_ricochet",
        "stunned_recovery",
    }
)

EXPECTED_PK_OUTCOMES = frozenset({"goal_scored", "keeper_save", "post_miss"})
EXPECTED_CEREMONIES = frozenset(
    {"kickoff_whistle", "halftime_whistle", "extra_time_banner", "trophy_lift"}
)

VSDEVCMD_CANDIDATES = (
    pathlib.Path(
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat"
    ),
    pathlib.Path(
        r"C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat"
    ),
)


def is_path_inside_repo(path: pathlib.Path, repo_root: pathlib.Path = REPO_ROOT) -> bool:
    resolved_target = path.resolve()
    resolved_repo = repo_root.resolve()
    return resolved_target == resolved_repo or resolved_repo in resolved_target.parents


def validate_out_dir_outside_repo(
    out_dir_str: str, repo_root: pathlib.Path = REPO_ROOT
) -> pathlib.Path:
    if not out_dir_str or not out_dir_str.strip():
        raise ValueError("Output directory must be non-empty.")
    out_dir = pathlib.Path(out_dir_str)
    if out_dir.exists() and not out_dir.is_dir():
        raise ValueError(f"Output path exists and is not a directory: {out_dir}")
    if is_path_inside_repo(out_dir, repo_root):
        raise ValueError(
            f"Refusing repo-internal --out-dir ({out_dir.resolve()}); "
            "export strictly outside the Git checkout or to a temp directory."
        )
    return out_dir.resolve()


def _find_vsdevcmd() -> Optional[pathlib.Path]:
    for candidate in VSDEVCMD_CANDIDATES:
        if candidate.is_file():
            return candidate
    return None


def compile_host_bridge_binary(
    bin_dir: pathlib.Path, repo_root: pathlib.Path = REPO_ROOT
) -> pathlib.Path:
    bin_dir.mkdir(parents=True, exist_ok=True)
    srcs = [
        repo_root / "engine" / "src" / "classic_cinematic_choreography.cpp",
        repo_root / "engine" / "src" / "classic_choreo_host_bridge.cpp",
        repo_root / "engine" / "tests" / "classic_choreo_host_bridge_tests.cpp",
    ]
    inc = repo_root / "engine" / "include"

    if os.name == "nt":
        exe_path = bin_dir / "host-bridge-tests.exe"
        obj_dir = bin_dir / "obj"
        obj_dir.mkdir(parents=True, exist_ok=True)
        vsdev = _find_vsdevcmd()
        if vsdev is None and shutil.which("cl.exe") is None:
            raise RuntimeError("Neither cl.exe nor VsDevCmd.bat found on Windows.")

        cl_cmd = (
            f'cl.exe /nologo /std:c++17 /W4 /WX /permissive- /utf-8 /O2 /MD /EHsc '
            f'/I"{inc}" /Fo"{obj_dir}\\\\" '
            + " ".join(f'"{s}"' for s in srcs)
            + f' /Fe:"{exe_path}"'
        )
        if vsdev is not None:
            bat_path = bin_dir / "build_host_bridge.bat"
            bat_path.write_text(
                f'@echo off\r\ncall "{vsdev}" -arch=amd64 -host_arch=amd64 >nul\r\n'
                f'if errorlevel 1 exit /b %errorlevel%\r\n'
                f'{cl_cmd}\r\n',
                encoding="utf-8",
            )
            proc = subprocess.run(
                ["cmd.exe", "/c", str(bat_path)],
                cwd=str(repo_root),
                capture_output=True,
                text=True,
                check=False,
            )
        else:
            proc = subprocess.run(
                ["cmd.exe", "/c", cl_cmd],
                cwd=str(repo_root),
                capture_output=True,
                text=True,
                check=False,
            )
        if proc.returncode != 0 or not exe_path.is_file():
            raise RuntimeError(
                f"MSVC compile failed ({proc.returncode}):\n{proc.stdout}\n{proc.stderr}"
            )
        return exe_path

    exe_path = bin_dir / "host-bridge-tests"
    cxx = shutil.which("g++") or shutil.which("clang++") or "c++"
    proc = subprocess.run(
        [cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", f"-I{inc}"]
        + [str(s) for s in srcs]
        + ["-o", str(exe_path)],
        cwd=str(repo_root),
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0 or not exe_path.is_file():
        raise RuntimeError(
            f"C++ compile failed ({proc.returncode}):\n{proc.stdout}\n{proc.stderr}"
        )
    return exe_path


def validate_manifest_dict(manifest: Dict[str, Any]) -> None:
    if manifest.get("schema_version") != 1:
        raise ValueError("Invalid manifest schema_version")
    if set(manifest.get("clip_keys", [])) != AUTHENTIC_CLIP_KEYS:
        raise ValueError("Manifest clip_keys mismatch")
    if set(manifest.get("portrait_expressions", [])) != AUTHENTIC_EXPR_KEYS:
        raise ValueError("Manifest portrait_expressions mismatch")
    shots = {item.get("name") for item in manifest.get("shot_archetypes", [])}
    if shots != EXPECTED_SHOT_ARCHETYPES:
        raise ValueError(f"Shot archetype coverage mismatch: {shots}")
    if set(manifest.get("keeper_reactions", [])) != EXPECTED_KEEPER_REACTIONS:
        raise ValueError("Keeper reaction coverage mismatch")
    if set(manifest.get("pk_outcomes", [])) != EXPECTED_PK_OUTCOMES:
        raise ValueError("PK outcome coverage mismatch")
    if set(manifest.get("ceremonies", [])) != EXPECTED_CEREMONIES:
        raise ValueError("Ceremony coverage mismatch")


def validate_timeline_dict(timeline: Dict[str, Any]) -> None:
    if timeline.get("schema_version") != 1:
        raise ValueError("Timeline schema_version != 1")
    frames = timeline.get("frames")
    if not isinstance(frames, list) or not frames:
        raise ValueError("Timeline frames must be a non-empty list")
    if timeline.get("replay_seek_verified") is not True:
        raise ValueError("Timeline replay_seek_verified must be true")
    final_digest = str(timeline.get("final_state_digest", ""))
    seek_digest = str(timeline.get("seek_roundtrip_digest", ""))
    if len(final_digest) != 16 or final_digest != seek_digest:
        raise ValueError(
            f"Replay seek digest mismatch: final={final_digest!r}, seek={seek_digest!r}"
        )
    max_net = float(timeline.get("max_net_ripple_norm", -1.0))
    max_post = float(timeline.get("max_post_clang_disp", -1.0))
    if not (0.0 <= max_net <= 1.0):
        raise ValueError(f"max_net_ripple_norm out of bounds [0,1]: {max_net}")
    if not (0.0 <= max_post <= 1.0):
        raise ValueError(f"max_post_clang_disp out of bounds [0,1]: {max_post}")

    for idx, frame in enumerate(frames):
        pclip = frame.get("primary_clip")
        sclip = frame.get("secondary_clip")
        pexpr = frame.get("primary_expr")
        sexpr = frame.get("secondary_expr")
        if pclip not in AUTHENTIC_CLIP_KEYS or sclip not in AUTHENTIC_CLIP_KEYS:
            raise ValueError(f"Frame {idx} invalid clip key: {pclip!r}/{sclip!r}")
        if pexpr not in AUTHENTIC_EXPR_KEYS or sexpr not in AUTHENTIC_EXPR_KEYS:
            raise ValueError(f"Frame {idx} invalid expression key: {pexpr!r}/{sexpr!r}")
        net = float(frame.get("net_ripple_norm", -1.0))
        dx = float(frame.get("post_clang_disp_x", 2.0))
        dy = float(frame.get("post_clang_disp_y", 2.0))
        zoom = float(frame.get("camera_zoom", 0.0))
        if not (0.0 <= net <= 1.0):
            raise ValueError(f"Frame {idx} net_ripple_norm out of [0,1]: {net}")
        if not (-1.0 <= dx <= 1.0) or not (-1.0 <= dy <= 1.0):
            raise ValueError(f"Frame {idx} post_clang_disp out of [-1,1]: ({dx}, {dy})")
        if not (0.5 <= zoom <= 3.0):
            raise ValueError(f"Frame {idx} camera_zoom out of [0.5,3.0]: {zoom}")
        dig = str(frame.get("state_digest", ""))
        if len(dig) != 16:
            raise ValueError(f"Frame {idx} invalid state_digest: {dig!r}")


def validate_exported_choreography_dir(out_dir: pathlib.Path) -> Dict[str, Any]:
    manifest_path = out_dir / "manifest.json"
    if not manifest_path.is_file():
        raise ValueError(f"Missing manifest.json in {out_dir}")
    index_data = json.loads(manifest_path.read_text(encoding="utf-8"))
    validate_manifest_dict(index_data["manifest"])
    files: List[str] = list(index_data.get("files", []))
    expected_count = (
        len(EXPECTED_SHOT_ARCHETYPES)
        + len(EXPECTED_KEEPER_REACTIONS)
        + len(EXPECTED_PK_OUTCOMES)
        + len(EXPECTED_CEREMONIES)
    )
    if len(files) != expected_count or index_data.get("exported_count") != expected_count:
        raise ValueError(f"Expected {expected_count} timelines, got {len(files)}")

    for fname in files:
        fpath = out_dir / fname
        if not fpath.is_file():
            raise ValueError(f"Missing timeline file: {fpath}")
        tdata = json.loads(fpath.read_text(encoding="utf-8"))
        validate_timeline_dict(tdata)
    return index_data


def run_export_and_verify(
    out_dir_str: str,
    exe_path: Optional[pathlib.Path] = None,
    repo_root: pathlib.Path = REPO_ROOT,
) -> Tuple[pathlib.Path, Dict[str, Any]]:
    out_dir = validate_out_dir_outside_repo(out_dir_str, repo_root=repo_root)
    if exe_path is None:
        bin_dir = pathlib.Path(tempfile.gettempdir()) / "captain_choreo_preview_bin"
        exe_path = compile_host_bridge_binary(bin_dir, repo_root=repo_root)

    manifest_proc = subprocess.run(
        [str(exe_path), "--export-manifest"],
        capture_output=True,
        text=True,
        check=False,
    )
    if manifest_proc.returncode != 0:
        raise RuntimeError(
            f"--export-manifest failed ({manifest_proc.returncode}): {manifest_proc.stderr}"
        )
    validate_manifest_dict(json.loads(manifest_proc.stdout))

    export_proc = subprocess.run(
        [str(exe_path), "--export-sequence-json", str(out_dir)],
        capture_output=True,
        text=True,
        check=False,
    )
    if export_proc.returncode != 0:
        raise RuntimeError(
            f"--export-sequence-json failed ({export_proc.returncode}): {export_proc.stderr}"
        )
    summary = validate_exported_choreography_dir(out_dir)
    return out_dir, summary


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Export and verify Classic choreography JSON timelines outside Git."
    )
    parser.add_argument(
        "--out-dir",
        required=True,
        help="Destination directory strictly outside the Git repository.",
    )
    parser.add_argument(
        "--exe",
        default="",
        help="Optional prebuilt host-bridge-tests executable.",
    )
    args = parser.parse_args(argv)

    try:
        exe_opt = pathlib.Path(args.exe) if args.exe else None
        out_dir, summary = run_export_and_verify(args.out_dir, exe_path=exe_opt)
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 1

    print(
        json.dumps(
            {
                "status": "PASS",
                "out_dir": str(out_dir),
                "exported_count": summary["exported_count"],
                "files": summary["files"],
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
