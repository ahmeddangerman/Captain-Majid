#!/usr/bin/env python3
"""Single-Player Wishlist & Platform Tooling Self-Check Gate (ready for QA Gate 60+).

Runs strictly single-player, zero-ROM checks across:
  1. Dual-host (SDL2 & Win32) `--self-check-all` and `--chiptune-self-check` JSON parity.
  2. Checkpoint-2 single-player C++ wishlist unit/self-check binaries when present in `--build-dir`
     (`classic-agy-tutorial-tests`, `classic-sp-menu-polish-tests`,
     `classic-agy-achievements-tests`, `classic-sp-campaign-flow-tests`).
  3. Zero-ROM mod & expansion story packs (`examples/classic_mod_kit`,
     `examples/rebirth_showcase_kit`, and `examples/asia-cup-story-pack` when present).
  4. Single-player Android Classic scaffold contracts (`verify_android_scaffold.py`).
  5. Portable Windows launcher generation (`Play Asian Cup Mod (Arabic).cmd` + AR/EN/JA/Relay).
  6. 12-theme NES chiptune & mod audio override validation.

By default, Checkpoint-2 C++ binaries and `examples/asia-cup-story-pack` skip gracefully if
not yet merged into the active checkout; pass `--require-wishlist-binaries` /
`--require-asia-cup` / `--require-live-hosts` to fail closed on missing artifacts.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
from typing import Any, Sequence

sys.dont_write_bytecode = True

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import audit_mod_kit_readiness as readiness_audit  # noqa: E402
from tools import classic_creator_studio as studio  # noqa: E402
from tools import classic_mod_validator as validator  # noqa: E402
from tools import package_windows_release as packager  # noqa: E402


WISHLIST_CPP_TEST_STEMS = (
    "classic-agy-tutorial-tests",
    "classic-sp-menu-polish-tests",
    "classic-agy-achievements-tests",
    "classic-sp-campaign-flow-tests",
    "classic-match-weather-cycle-tests",
    "classic-pc-first-run-config-tests",
    "classic-match-audio-director-tests",
    "classic-sprite-animation-timeline-tests",
)


def _exe_candidates(build_dir: Path, stem: str) -> tuple[Path, ...]:
    alt = stem.replace("-", "_")
    names = (
        (f"{stem}.exe", f"{alt}.exe")
        if os.name == "nt"
        else (stem, alt)
    )
    return tuple(build_dir / name for name in names)


def _find_binary(build_dir: Path, stem: str) -> Path | None:
    for cand in _exe_candidates(build_dir, stem):
        if cand.is_file() and not validator.is_link(cand):
            return cand
    return None


def _run_hidden(
    cmd: Sequence[str],
    *,
    cwd: Path,
    env: dict[str, str] | None = None,
    timeout: int = 30,
) -> subprocess.CompletedProcess[str]:
    startupinfo = None
    if os.name == "nt":
        startupinfo = subprocess.STARTUPINFO()
        startupinfo.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startupinfo.wShowWindow = 0
    return subprocess.run(
        list(cmd),
        cwd=str(cwd),
        env=env,
        startupinfo=startupinfo,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )


def check_host_self_check_parity(
    repo_root: Path,
    build_dir: Path,
    *,
    require_live_hosts: bool = False,
) -> dict[str, Any]:
    sdl_exe = _find_binary(build_dir, "captain-classic-sdl")
    win_exe = _find_binary(build_dir, "captain-match-window")
    if sdl_exe is None or win_exe is None:
        missing = [
            name
            for name, found in (("captain-classic-sdl", sdl_exe), ("captain-match-window", win_exe))
            if found is None
        ]
        msg = f"Host binaries absent in {build_dir}: {', '.join(missing)}"
        if require_live_hosts:
            return {"id": "host_self_check_parity", "status": "fail", "message": msg}
        return {"id": "host_self_check_parity", "status": "skip", "message": msg}

    sdl_env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    digests: dict[str, str] = {}
    for flag in (
        "--self-check-all",
        "--chiptune-self-check",
        "--sp-campaign-self-check",
        "--tutorial-self-check",
        "--achievements-self-check",
        "--sp-menu-self-check",
        "--weather-self-check",
        "--first-run-self-check",
        "--audio-director-self-check",
        "--anim-timeline-self-check",
    ):
        sdl_proc = _run_hidden([str(sdl_exe), flag], cwd=repo_root, env=sdl_env, timeout=30)
        win_proc = _run_hidden([str(win_exe), flag], cwd=repo_root, env=None, timeout=30)
        if sdl_proc.returncode != 0 or win_proc.returncode != 0:
            return {
                "id": "host_self_check_parity",
                "status": "fail",
                "message": (
                    f"{flag} exited non-zero (sdl={sdl_proc.returncode}, win={win_proc.returncode}): "
                    f"{(sdl_proc.stderr or win_proc.stderr).strip()}"
                ),
            }
        if sdl_proc.stdout != win_proc.stdout:
            return {
                "id": "host_self_check_parity",
                "status": "fail",
                "message": f"{flag} output drifted between SDL2 and Win32 hosts",
            }
        payload = json.loads(sdl_proc.stdout)
        if not payload.get("all_checks_passed", False):
            return {
                "id": "host_self_check_parity",
                "status": "fail",
                "message": f"{flag} reported all_checks_passed=false",
            }
        digests[flag] = str(
            payload.get("unified_digest") or payload.get("pcm_digest") or payload.get("digest") or ""
        )

    return {
        "id": "host_self_check_parity",
        "status": "pass",
        "message": (
            f"SDL2/Win32 byte-identical parity PASS "
            f"(all={digests.get('--self-check-all')}, chiptune={digests.get('--chiptune-self-check')}, "
            f"weather={digests.get('--weather-self-check')})"
        ),
        "digests": digests,
    }


def check_wishlist_cpp_binaries(
    repo_root: Path,
    build_dir: Path,
    *,
    require_wishlist_binaries: bool = False,
) -> dict[str, Any]:
    ran: list[dict[str, Any]] = []
    missing: list[str] = []
    failures: list[str] = []

    for stem in WISHLIST_CPP_TEST_STEMS:
        exe = _find_binary(build_dir, stem)
        if exe is None:
            missing.append(stem)
            continue
        proc = _run_hidden([str(exe)], cwd=repo_root, timeout=60)
        entry: dict[str, Any] = {"binary": exe.name, "returncode": proc.returncode}
        if proc.returncode != 0:
            failures.append(f"{exe.name} exited {proc.returncode}: {(proc.stdout + proc.stderr).strip()}")
        if stem == "classic-sp-campaign-flow-tests" and proc.returncode == 0:
            sc_proc = _run_hidden([str(exe), "--sp-campaign-self-check"], cwd=repo_root, timeout=30)
            if sc_proc.returncode == 0 and sc_proc.stdout.strip().startswith("{"):
                sc_json = json.loads(sc_proc.stdout)
                entry["self_check_passed"] = bool(sc_json.get("all_checks_passed", False))
                if not entry["self_check_passed"]:
                    failures.append(f"{exe.name} --sp-campaign-self-check returned all_checks_passed=false")
        ran.append(entry)

    if failures:
        return {
            "id": "wishlist_cpp_self_checks",
            "status": "fail",
            "message": "; ".join(failures),
            "ran": ran,
            "missing": missing,
        }
    if missing and require_wishlist_binaries:
        return {
            "id": "wishlist_cpp_self_checks",
            "status": "fail",
            "message": f"Missing required wishlist test binaries in {build_dir}: {', '.join(missing)}",
            "ran": ran,
            "missing": missing,
        }
    if not ran:
        return {
            "id": "wishlist_cpp_self_checks",
            "status": "skip",
            "message": f"Checkpoint-2 wishlist binaries not yet in {build_dir} ({', '.join(missing)})",
            "ran": ran,
            "missing": missing,
        }
    return {
        "id": "wishlist_cpp_self_checks",
        "status": "pass",
        "message": f"Ran {len(ran)}/{len(WISHLIST_CPP_TEST_STEMS)} wishlist C++ self-check binaries cleanly",
        "ran": ran,
        "missing": missing,
    }


def check_mod_and_asia_cup_packs(
    repo_root: Path,
    *,
    require_asia_cup: bool = False,
) -> dict[str, Any]:
    checked: list[str] = []
    for kit_name in ("classic_mod_kit", "rebirth_showcase_kit"):
        kit_dir = repo_root / "examples" / kit_name
        val = validator.validate_pack(str(kit_dir))
        if not val.get("valid") or val.get("errors"):
            return {
                "id": "mod_and_asia_cup_packs",
                "status": "fail",
                "message": f"{kit_name} failed classic_mod_validator: {val.get('errors')}",
            }
        story_res = studio.validate_expansion_story_pack(kit_dir)
        if not story_res.get("ok"):
            return {
                "id": "mod_and_asia_cup_packs",
                "status": "fail",
                "message": f"{kit_name} failed story validator: {story_res.get('summary')}",
            }
        checked.append(kit_name)

    asia_dir = repo_root / "examples" / "asia-cup-story-pack"
    if asia_dir.is_dir() and not validator.is_link(asia_dir):
        val = validator.validate_pack(str(asia_dir))
        if not val.get("valid") or val.get("errors"):
            return {
                "id": "mod_and_asia_cup_packs",
                "status": "fail",
                "message": f"asia-cup-story-pack failed validator: {val.get('errors')}",
            }
        aud = readiness_audit.audit_mod_kit(asia_dir, run_release_gate=True)
        if not aud.get("ready") or aud.get("summary", {}).get("fail", 1) != 0:
            return {
                "id": "mod_and_asia_cup_packs",
                "status": "fail",
                "message": f"asia-cup-story-pack failed readiness audit: {aud.get('summary')}",
            }
        story_res = studio.validate_expansion_story_pack(asia_dir)
        if not story_res.get("ok"):
            return {
                "id": "mod_and_asia_cup_packs",
                "status": "fail",
                "message": f"asia-cup-story-pack failed story validator: {story_res.get('summary')}",
            }
        checked.append("asia-cup-story-pack")
        asia_state = "verified"
    elif require_asia_cup:
        return {
            "id": "mod_and_asia_cup_packs",
            "status": "fail",
            "message": f"Required Asian Cup pack missing: {asia_dir}",
        }
    else:
        asia_state = "pending_checkpoint2"

    return {
        "id": "mod_and_asia_cup_packs",
        "status": "pass",
        "message": f"Validated {', '.join(checked)} (asia-cup-story-pack={asia_state})",
        "checked_packs": checked,
        "asia_cup_state": asia_state,
    }


def check_android_single_player_contract(repo_root: Path) -> dict[str, Any]:
    verifier_path = repo_root / "platforms" / "android-classic" / "verify_android_scaffold.py"
    if not verifier_path.is_file():
        return {
            "id": "android_single_player_contract",
            "status": "fail",
            "message": f"Missing Android verifier: {verifier_path}",
        }
    spec = importlib.util.spec_from_file_location("verify_android_scaffold", verifier_path)
    if spec is None or spec.loader is None:
        return {
            "id": "android_single_player_contract",
            "status": "fail",
            "message": f"Unable to import {verifier_path}",
        }
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    owned = mod.sources()
    headers = {
        name: (repo_root / "engine" / "include" / "captain" / name).read_text(encoding="utf-8")
        for name in mod.HEADERS
    }
    for _name, fn in mod.CHECKS:
        fn(owned, headers)
    mod.negative_tests(owned, headers)
    return {
        "id": "android_single_player_contract",
        "status": "pass",
        "message": f"Android Classic single-player, JNI & RTL contracts PASS ({len(mod.CHECKS)} checks + negatives)",
    }


def check_portable_launcher_and_chiptune_contracts(repo_root: Path) -> dict[str, Any]:
    launchers = packager.render_generated_launchers(True, include_asian_cup=True)
    for required_name in (
        "Play Classic SDL (Arabic).cmd",
        "Play Classic SDL (English).cmd",
        "Play Classic SDL (Japanese).cmd",
        packager.RELAY_LAUNCHER,
        packager.ASIAN_CUP_LAUNCHER,
    ):
        if required_name not in launchers:
            return {
                "id": "portable_launcher_and_chiptune",
                "status": "fail",
                "message": f"Missing generated launcher: {required_name}",
            }
    if not packager.PORTABLE_README.isascii():
        return {
            "id": "portable_launcher_and_chiptune",
            "status": "fail",
            "message": "PORTABLE_README must remain strict ASCII",
        }
    audio_res = studio.test_chiptune_and_mod_audio_overrides(
        repo_root / "examples" / "classic_mod_kit",
        theme_id="world_youth_match",
    )
    if not audio_res.get("ok") or audio_res.get("theme_count") != 12:
        return {
            "id": "portable_launcher_and_chiptune",
            "status": "fail",
            "message": f"Chiptune override check failed: {audio_res.get('summary')}",
        }
    return {
        "id": "portable_launcher_and_chiptune",
        "status": "pass",
        "message": "Portable SDL/Asian-Cup/Relay launchers & 12-theme chiptune override contracts PASS",
    }


def run_wishlist_self_checks(
    repo_root: Path | str = REPO_ROOT,
    build_dir: Path | str | None = None,
    *,
    require_wishlist_binaries: bool = False,
    require_asia_cup: bool = False,
    require_live_hosts: bool = False,
) -> dict[str, Any]:
    root = Path(repo_root).resolve()
    built = Path(build_dir).resolve() if build_dir is not None else (root / "build" / "task013-msvc-final")
    checks = [
        check_host_self_check_parity(root, built, require_live_hosts=require_live_hosts),
        check_wishlist_cpp_binaries(root, built, require_wishlist_binaries=require_wishlist_binaries),
        check_mod_and_asia_cup_packs(root, require_asia_cup=require_asia_cup),
        check_android_single_player_contract(root),
        check_portable_launcher_and_chiptune_contracts(root),
    ]
    passed = sum(1 for c in checks if c["status"] == "pass")
    skipped = sum(1 for c in checks if c["status"] == "skip")
    failed = sum(1 for c in checks if c["status"] == "fail")
    ok = failed == 0
    summary = f"SP Wishlist Self-Checks [{'PASS' if ok else 'FAIL'}]: pass={passed} skip={skipped} fail={failed}"
    return {
        "schema": "captain.classic.sp_wishlist_gate.v1",
        "ok": ok,
        "passed": passed,
        "skipped": skipped,
        "failed": failed,
        "checks": checks,
        "summary": summary,
    }


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=REPO_ROOT)
    parser.add_argument("--build-dir", type=Path, default=None)
    parser.add_argument("--require-wishlist-binaries", action="store_true")
    parser.add_argument("--require-asia-cup", action="store_true")
    parser.add_argument("--require-live-hosts", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    report = run_wishlist_self_checks(
        args.repo_root,
        args.build_dir,
        require_wishlist_binaries=args.require_wishlist_binaries,
        require_asia_cup=args.require_asia_cup,
        require_live_hosts=args.require_live_hosts,
    )
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        for chk in report["checks"]:
            print(f"[{chk['status'].upper()}] {chk['id']}: {chk['message']}")
        print(report["summary"])
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
