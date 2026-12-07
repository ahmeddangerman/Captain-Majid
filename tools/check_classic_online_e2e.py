#!/usr/bin/env python3
"""End-to-end readiness check for the Classic online stack (stdlib only).

Checks, in order, against executables found in ``--build-dir``:

  1. ``captain-online-relay --smoke-self-check`` -> exit 0 + deterministic JSON
     (room created, 2P join, 64 echoed inputs, clean teardown, ``loop_heap_allocs == 0``);
     run twice and compared byte-for-byte.
  2. ``captain-online-relay`` CLI contract: ephemeral port, ``--stop-after-ms``,
     ``--json-status`` final event with zero loop heap allocations, usage errors exit 2.
  3. ``classic-host-online-tests`` -> exit 0 and the ``[PASS]`` banner (live localhost UDP 2P,
     relay 2P/4P + late join, reordering rollback recovery, CMJNLOG1 replay, allocs=0).
  4. Host CLI readiness. The SDL2 / Win32 hosts are wired in Phase 2. This step distinguishes:
       * ``pre-phase-2``  : --online-host / --online-join / --online-relay are not in the host
                            sources yet. Relay + bridge + adapter readiness is still verified by
                            steps 1-3 and the run passes (unless --require-live-hosts).
       * ``wired``        : all three flags exist in a host source. Each host executable found in the
                            build dir must then pass ``<host> --online-self-check`` (Phase-2 contract:
                            exit 0, JSON line with ``"ok":true``) or the run fails.
     ``--require-live-hosts`` turns ``pre-phase-2`` into a failure.

Exit codes: 0 pass, 1 check failed, 2 usage / missing executable.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import subprocess
import sys
import time
from typing import Dict, List, Optional, Sequence, Tuple

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
RELAY_NAME = "captain-online-relay"
TESTS_NAME = "classic-host-online-tests"
HOST_FLAGS = ("--online-host", "--online-join", "--online-relay")
HOST_SOURCES = ("engine/src/classic_window_sdl.cpp", "engine/src/match_window_win32.cpp")
HOST_EXECUTABLES = ("captain-classic-sdl", "captain-match-window")

SMOKE_REQUIRED = {
    "ok": True,
    "failure": "none",
    "rooms_created": 1,
    "seats_joined": 2,
    "echoes": 64,
    "packets_forwarded": 65,
    "spoofed_rejected": 0,
    "corrupt_rejected": 0,
    "sessions_after_teardown": 0,
    "loop_heap_allocs": 0,
}


class CheckFailure(Exception):
    pass


def find_exe(build_dir: pathlib.Path, name: str) -> Optional[pathlib.Path]:
    suffixes = [".exe", ""] if os.name == "nt" else ["", ".exe"]
    for sub in ("", "Release", "Debug", "RelWithDebInfo"):
        for suffix in suffixes:
            candidate = build_dir / sub / (name + suffix)
            if candidate.is_file():
                return candidate
    return None


def run(cmd: Sequence[str], timeout: float) -> Tuple[int, str, str, float]:
    started = time.monotonic()
    try:
        proc = subprocess.run(
            list(cmd),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=timeout,
            check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise CheckFailure(f"timeout after {timeout:.0f}s: {' '.join(map(str, cmd))}") from exc
    elapsed = time.monotonic() - started
    return (
        proc.returncode,
        proc.stdout.decode("utf-8", errors="replace"),
        proc.stderr.decode("utf-8", errors="replace"),
        elapsed,
    )


def last_json_line(text: str, what: str) -> Dict[str, object]:
    for line in reversed(text.strip().splitlines()):
        line = line.strip()
        if line.startswith("{") and line.endswith("}"):
            try:
                return json.loads(line)
            except json.JSONDecodeError as exc:
                raise CheckFailure(f"{what}: invalid JSON line: {exc}: {line[:200]}") from exc
    raise CheckFailure(f"{what}: no JSON line in output: {text[:300]!r}")


def check_relay_smoke(relay: pathlib.Path, timeout: float) -> str:
    outputs: List[str] = []
    for attempt in (1, 2):
        code, out, err, _ = run([str(relay), "--smoke-self-check"], timeout)
        if code != 0:
            raise CheckFailure(f"relay smoke run {attempt} exited {code}: {out.strip()} {err.strip()}")
        outputs.append(out.strip())
    data = last_json_line(outputs[0], "relay smoke")
    for key, expected in SMOKE_REQUIRED.items():
        if data.get(key) != expected:
            raise CheckFailure(f"relay smoke: {key}={data.get(key)!r}, expected {expected!r}")
    if outputs[0] != outputs[1]:
        raise CheckFailure("relay smoke output is not deterministic across runs")
    return f"rooms={data['rooms_created']} echoes={data['echoes']} forwarded={data['packets_forwarded']} allocs={data['loop_heap_allocs']}"


def check_relay_cli(relay: pathlib.Path, timeout: float) -> str:
    code, out, err, _ = run(
        [str(relay), "--port", "0", "--max-rooms", "4", "--stop-after-ms", "300", "--json-status"], timeout
    )
    if code != 0:
        raise CheckFailure(f"relay --stop-after-ms exited {code}: {out.strip()} {err.strip()}")
    events = [json.loads(l) for l in out.splitlines() if l.strip().startswith("{")]
    kinds = [e.get("event") for e in events]
    if "listening" not in kinds or kinds[-1] != "final":
        raise CheckFailure(f"relay events unexpected: {kinds}")
    listening = next(e for e in events if e.get("event") == "listening")
    final = events[-1]
    if not (1 <= int(listening["port"]) <= 65535):
        raise CheckFailure(f"relay did not bind an ephemeral port: {listening}")
    if final.get("loop_heap_allocs") != 0:
        raise CheckFailure(f"relay loop allocated: {final.get('loop_heap_allocs')}")
    if final.get("max_rooms") != 4 or final.get("over_cap") is not False:
        raise CheckFailure(f"relay status fields wrong: {final}")
    for bad in (["--port", "70000"], ["--max-rooms", "0"], ["--max-rooms", "17"], ["--bogus"], ["--stop-after-ms"]):
        code, _, _, _ = run([str(relay), *bad], timeout)
        if code != 2:
            raise CheckFailure(f"relay {' '.join(bad)} should exit 2, got {code}")
    code, out, _, _ = run([str(relay), "--help"], timeout)
    if code != 0 or "--smoke-self-check" not in out:
        raise CheckFailure("relay --help contract broken")
    return f"port={listening['port']} final_allocs={final['loop_heap_allocs']} usage_errors=exit2"


def check_unit_tests(tests: pathlib.Path, timeout: float) -> str:
    code, out, err, elapsed = run([str(tests)], timeout)
    banner = next((l for l in out.splitlines() if l.startswith("[PASS] classic_host_online_tests")), None)
    if code != 0 or banner is None:
        raise CheckFailure(f"classic-host-online-tests failed (exit {code}): {out.strip()} {err.strip()}")
    return f"{banner[len('[PASS] '):]} in {elapsed:.1f}s"


def host_flags_wired(repo_root: pathlib.Path) -> Dict[str, List[str]]:
    wired: Dict[str, List[str]] = {}
    for rel in HOST_SOURCES:
        path = repo_root / rel
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        wired[rel] = [flag for flag in HOST_FLAGS if flag in text]
    return wired


def check_host_cli(build_dir: pathlib.Path, repo_root: pathlib.Path, require_live: bool, timeout: float) -> Tuple[str, str]:
    wired = host_flags_wired(repo_root)
    complete = [rel for rel, flags in wired.items() if len(flags) == len(HOST_FLAGS)]
    if not complete:
        detail = "; ".join(f"{rel}: {flags or 'none'}" for rel, flags in wired.items()) or "no host sources found"
        if require_live:
            raise CheckFailure(f"--require-live-hosts: hosts are not wired for online play yet ({detail})")
        return "pre-phase-2", f"relay+bridge+adapter ready, host CLI not wired ({detail})"
    results: List[str] = []
    for exe_name in HOST_EXECUTABLES:
        exe = find_exe(build_dir, exe_name)
        if exe is None:
            if require_live:
                raise CheckFailure(f"{exe_name} not found in {build_dir}")
            results.append(f"{exe_name}=missing")
            continue
        code, out, err, _ = run([str(exe), "--online-self-check"], timeout)
        if code != 0:
            raise CheckFailure(f"{exe_name} --online-self-check exited {code}: {out.strip()} {err.strip()}")
        data = last_json_line(out, f"{exe_name} --online-self-check")
        if data.get("ok") is not True:
            raise CheckFailure(f"{exe_name} --online-self-check reported failure: {data}")
        results.append(f"{exe_name}=ok")
    return "wired", ", ".join(results)


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--build-dir", type=pathlib.Path, default=REPO_ROOT / "build" / "task013-msvc-final")
    parser.add_argument("--repo-root", type=pathlib.Path, default=REPO_ROOT)
    parser.add_argument("--require-live-hosts", action="store_true",
                        help="fail unless the SDL2/Win32 hosts expose --online-host/--online-join/--online-relay")
    parser.add_argument("--timeout", type=float, default=180.0, help="per-process timeout in seconds")
    parser.add_argument("--json", action="store_true", help="emit one JSON summary line")
    args = parser.parse_args(argv)

    build_dir = args.build_dir.resolve()
    relay = find_exe(build_dir, RELAY_NAME)
    tests = find_exe(build_dir, TESTS_NAME)
    missing = [n for n, p in ((RELAY_NAME, relay), (TESTS_NAME, tests)) if p is None]
    if missing:
        print(f"error: missing executable(s) in {build_dir}: {', '.join(missing)}", file=sys.stderr)
        return 2

    steps = [
        ("relay smoke-self-check", lambda: ("pass", check_relay_smoke(relay, args.timeout))),
        ("relay CLI contract", lambda: ("pass", check_relay_cli(relay, args.timeout))),
        ("classic-host-online-tests", lambda: ("pass", check_unit_tests(tests, args.timeout))),
        ("host CLI readiness", lambda: check_host_cli(build_dir, args.repo_root.resolve(), args.require_live_hosts, args.timeout)),
    ]
    summary: List[Dict[str, str]] = []
    failed = False
    for name, fn in steps:
        try:
            status, detail = fn()
        except CheckFailure as exc:
            status, detail = "FAIL", str(exc)
            failed = True
        summary.append({"check": name, "status": status, "detail": detail})
        if not args.json:
            print(f"[{status.upper():>12}] {name}: {detail}")
        if failed:
            break

    host_state = next((s["status"] for s in summary if s["check"] == "host CLI readiness"), "not-run")
    ok = not failed
    if args.json:
        print(json.dumps({"ok": ok, "host_cli": host_state, "build_dir": str(build_dir), "checks": summary}))
    else:
        print(f"classic online e2e: {'OK' if ok else 'FAILED'} (host CLI: {host_state})")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
