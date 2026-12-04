#!/usr/bin/env python3
"""Retarget retained original period evidence; no 6502 execution or live rendering.

The driver retains one native process/state per original profile and compares a
pure Session transition against client_input/step_match. Explicit post-panel
travel is a bound callback input, never a post-state patch. Private data stays
outside this checkout. Use --prepare-only before a matching driver is supplied.
"""
import argparse
import ctypes
import hashlib
import importlib
import json
import os
from pathlib import Path
import re
import subprocess
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CONTRACT = {"contract": "saved-period-dual-v2", "continued_codecs": ["CMJSESSION", "CMJMATCH"],
            "original_cpu_executions": 0, "single_initializer": True, "outer_owner": "real-runtime"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def parse_case(line):
    values = line.split()
    require(len(values) == 12, "Period case needs exactly12 fields")
    require(re.fullmatch(r"(?:branch-\d{3}|full-\d{2})", values[0]), "Invalid period case ID")
    require(all(re.fullmatch(r"-?\d+", x) for x in values[1:]), "Invalid period integer token")
    keys = ["full", "period", "stage", "team", "opening", "home", "away", "kickoff", "flags", "penalty_random", "travel"]
    row = dict(zip(keys, map(int, values[1:])))
    require(row["full"] in (0, 1) and row["period"] in range(4) and row["stage"] in range(34), "Period source domain")
    require(3 <= row["team"] <= 36 and row["opening"] in (0, 11), "Opponent/opening source domain")
    require(all(0 <= row[k] <= 255 for k in ("home", "away", "kickoff", "flags")), "Period byte width")
    require(-1 <= row["penalty_random"] <= 255 and -1 <= row["travel"] <= 65535, "Period observation width")
    row["id"] = values[0]
    require(bool(row["full"]) == values[0].startswith("full-"), "Case role disagrees with ID")
    return row


def parse_outcome(line):
    values = line.split()
    require(len(values) == 9 and re.fullmatch(r"(?:branch-\d{3}|full-\d{2})", values[0]), "Invalid original decision row")
    require(all(re.fullmatch(r"-?\d+", x) for x in values[1:]), "Invalid original decision integer")
    numbers = list(map(int, values[1:]))
    require(numbers[0] in (0, 1, 2), "Invalid original action")
    require(numbers[1] in (-1, 1, 2, 3) and 0 <= numbers[2] <= 65535 and numbers[3] in (0, 11), "Invalid timed decision")
    require(numbers[4] in (0, 1, 2) and numbers[5] in (-1, 0, 1, 2) and numbers[6] in (-1, 0, 1, 2, 3), "Invalid original route")
    require(numbers[7] in (-1, 0, 11), "Invalid historical PK-side diagnostic")
    return values[0], numbers


def ram(path):
    data = Path(path).read_bytes()
    require(len(data) == 2048, "Original RAM must have exactly2048 bytes")
    return data


def word(raw, address):
    return int.from_bytes(raw[address:address + 2], "little")


def addresses(raw, strength):
    result = {0x5fb, 0x441, 0x635, 0x637, 0x5fe, 0x5ff, 0xe2, 0xe3, 0x600, 0x62a, 0x2c, 0x2d, 0x2e, 0x2f}
    require(raw[0x600] <= 5, "Original prefix exceeds represented capacity")
    for ident in range(22):
        at = 0x300 + 12 * ident
        result.update(at + x for x in (0, 1, 2, 3))
        result.update(at + x for x in ((5, 6, 7, 10) if ident in (0, 11) else (5, 6, 7, 8, 9, 10)))
    result.update((0x5f7, 0x5f8, 0x5f9, 0x63e, 0x615, 0x62d, 0x449, 0x44a, 0x26, 0x2a))
    result.update(range(0x454, 0x46a))
    result.update((0x442, 0x43c, 0x44c, 0x44e, 0x446, 0x62c, 0x614, 0x517, 0x5fd, 0x617, 0x642, 0x643, 0x8e, 0x532))
    result.update((0x613, 0x618, 0x44b))
    result.update(range(0x601, 0x601 + raw[0x600]))
    result.update((0x43b, 0x621, 0x61e, 0x61f, 0x628, 0x444, 0x443, 0x61c, 0x61d))
    result.update((0x616, 0x612, 0x61b, 0x28, 0x29, 0x629, 0x27, 0x44f, 0x2b, 0x448, 0x622, 0x445, 0x43e, 0x43f, 0x440, 0xe4))
    if strength:
        result.update((0x32, 0x33))
    return result


def projection_addresses(original, row, spec):
    if spec["subset"] is None:
        return addresses(original, row["prepared32_known"])
    # D092 is a graphics/menu domain: its600 byte is not an admitted field
    # prefix. Validate only the protocol's native owner layout here. This
    # synthetic shape supplies addresses, never original expected byte values.
    prefix = row["ram"].get(str(0x600))
    require(type(prefix) is int and 0 <= prefix <= 5, "Native partial-scope prefix layout is invalid")
    shape = bytearray(2048)
    shape[0x600] = prefix
    return addresses(shape, row["prepared32_known"])


def compare_map(actual, original, selected):
    require(type(actual) is dict, "Missing native RAM projection")
    require(all(re.fullmatch(r"\d+", k) and type(v) is int and 0 <= v <= 255 for k, v in actual.items()), "Invalid native physical byte")
    require(set(selected) <= {int(x) for x in actual}, "Native omitted a consumed physical field")
    differences = [(a, original[a], actual[str(a)]) for a in sorted(selected) if original[a] != actual[str(a)]]
    require(not differences, "Original/native physical differences " + repr([(hex(a), e, v) for a, e, v in differences[:12]]))
    return len(selected)


def checkpoint(path, strength, subset=None, observation_echo=()):
    return {"ram": str(Path(path).resolve()), "prepared32_known": strength,
            "subset": sorted(subset) if subset is not None else None,
            "observation_echo": list(observation_echo)}


def source_dependencies():
    # The retained constructor is imported only for byte construction. Its CPU
    # tracing functions are never called by this verifier.
    sys.path.insert(0, str(ROOT / "tools"))
    old = importlib.import_module("check_classic_period_original")
    export = importlib.import_module("export_phase_session")
    deps = {Path(__file__).resolve(), ROOT / "engine/tests/classic_lifecycle_original_driver.cpp"}
    for module in tuple(sys.modules.values()):
        source = getattr(module, "__file__", None)
        if source and Path(source).is_file():
            path = Path(source).resolve()
            if path.is_relative_to(ROOT / "tools") or "py65" in path.parts:
                deps.add(path)
    return old, export, deps


REQUIRED_BINDING_SOURCES = {
    "engine/tests/classic_lifecycle_original_driver.cpp",
    "engine/include/captain/classic_lifecycle.hpp", "engine/src/classic_lifecycle.cpp",
    "engine/include/captain/classic_match_lifecycle_context.hpp", "engine/include/captain/classic_result.hpp", "engine/src/classic_result.cpp",
    "engine/include/captain/period_session.hpp", "engine/src/period_session.cpp",
    "engine/include/captain/period_runtime.hpp", "engine/src/period_runtime.cpp",
    "engine/include/captain/phase_session.hpp", "engine/src/phase_session.cpp", "engine/src/phase_session_io.cpp",
    "engine/include/captain/match_runtime.hpp", "engine/src/match_runtime.cpp", "engine/src/match_client.cpp",
    "engine/src/match_save.cpp", "engine/include/captain/shot_content.hpp", "engine/src/shot_content.cpp",
}


def build_binding(args):
    if args.binding is None:
        require(not args.run, "Native execution requires an explicit matching build binding")
        return set(), None
    data = json.loads(args.binding.read_text(encoding="utf-8-sig"))
    require(data.get("format") == "saved-period-driver-binding-v1", "Unsupported build binding")
    require(args.executable is not None and sha(args.executable) == data["driver_sha256"], "Wrong bound driver")
    core = Path(data["core"]).resolve(strict=True)
    require(sha(core) == data["core_sha256"], "Wrong bound core")
    sources = data["source_hashes"]
    require(REQUIRED_BINDING_SOURCES <= set(sources), "Build binding omits a consumed source/header")
    require(all(not Path(name).is_absolute() and (ROOT / name).resolve().is_relative_to(ROOT) and sha(ROOT / name) == digest for name, digest in sources.items()), "Bound source/header changed")
    return {args.binding, core, *(ROOT / name for name in sources)}, data


def header_callback_values(summary, observations):
    require(type(summary.get("cases")) is list and type(observations) is list, "Missing callback observations")
    rows = {x.get("name"): x for x in observations}
    entries = {x.get("case"): x for x in summary["cases"]}
    require(len(rows) == len(observations) and len(entries) == len(summary["cases"]) and set(rows) == set(entries), "Callback case partition differs or duplicates")
    result = {}
    total_entries = total_calls = 0
    for name, proof in entries.items():
        require(type(name) is str and re.fullmatch(r"full-\d{2}", name), "Invalid callback case identity")
        row = rows[name]
        events, calls = row.get("header_E3CA_entries"), row.get("header_CE08_calls")
        require(type(events) is list and type(calls) is list, "Missing actual callback samples")
        require(type(row.get("has_restart")) is bool and type(proof.get("has_header")) is bool and proof["has_header"] == row["has_restart"] == bool(events), "Header role disagrees with actual samples")
        require(proof.get("E3CA_entries") == len(events) and proof.get("CE08_writes") == len(calls), "Callback count binding differs")
        wanted = []
        for event in events:
            held, side = event.get("held1c"), event.get("side5fb")
            require(type(held) is int and 0 <= held <= 255 and side in (0, 11), "Invalid actual callback byte")
            require(type(event.get("will_query")) is bool and event["will_query"] == bool(side or (held & 15)), "Actual callback guard differs")
            if event["will_query"]:
                wanted.append(event)
        require(len(wanted) == len(calls), "Stat callback partition differs")
        for event, call in zip(wanted, calls):
            require(call.get("held1c") == event["held1c"] and call.get("side5fb") == event["side5fb"] and
                    call.get("A") == event.get("actor441") and call.get("X") == 32 and
                    type(call.get("step")) is int and call["step"] >= event["step"], "Actual stat query lost callback ownership")
        require(proof.get("constant_side5fb") == sorted({x["side5fb"] for x in events}), "Callback side summary differs")
        require(proof.get("first_callback") == (events[0] if events else None), "Callback first sample differs")
        if events:
            held_values = {x["held1c"] for x in events}
            require(len(held_values) == 1, "A varying frame schedule cannot use one constant observation")
            held = next(iter(held_values))
            require(proof.get("constant_observed_held1c") == held, "Callback held summary differs from actual samples")
            result[name] = held
        else:
            require(proof.get("constant_observed_held1c") is None, "Invented held value on a no-header route")
        total_entries += len(events)
        total_calls += len(calls)
    require(summary.get("total_E3CA_entries") == total_entries and summary.get("total_CE08_calls") == total_calls, "Callback aggregate count differs")
    return result


def load_header_callbacks(path, cases):
    directory = path.parent
    files = {path, directory / "verification.json", directory / "observations.json", directory / "oracle.py"}
    summary = json.loads(path.read_text())
    authority = json.loads((directory / "verification.json").read_text())
    require(summary.get("passed") is True and authority.get("passed") is True, "Callback authority is incomplete")
    require(summary.get("verification_sha256") == sha(directory / "verification.json") and
            authority.get("source_sha256") == sha(directory / "oracle.py"), "Callback authority/source hash differs")
    observations = json.loads((directory / "observations.json").read_text())
    expected = {x["id"]: x for x in cases if x["full"]}
    require(len(observations) == authority.get("repeated_Task004_profiles") == len(expected), "Callback authority is not the complete retained profile partition")
    for row in observations:
        require(row.get("name") in expected, "Unknown callback profile")
        case = expected[row["name"]]
        constructor = [case["period"], case["stage"], case["team"], case["opening"], [case["home"], case["away"]]]
        require(row.get("input_constructor") == constructor and row.get("variant") == int(case["id"].split("-")[1]), "Callback samples belong to a different original initializer")
    held = header_callback_values(summary, observations)
    require(len(held) == authority.get("restart_profiles"), "Callback header count differs")
    return held, files, {"profiles": len(held), "samples": summary["total_E3CA_entries"], "stat_queries": summary["total_CE08_calls"]}


def prepare(args, out):
    old, export, sources = source_dependencies()
    bound_files, binding = build_binding(args)
    files = set(sources) | bound_files | {args.seed, args.pack, args.task004 / "cases.txt", args.task004 / "original.txt", args.task004 / "verification.json",
                            args.dirty / "verification.json", args.dirty / "summary.json", args.dirty / "oracle.py", args.e4 / "verification.json", args.e4 / "oracle.py"}
    seed = ram(args.seed)
    dirty = json.loads((args.dirty / "verification.json").read_text(encoding="utf-8"))
    require(sha(args.seed) == dirty["seed"]["sha256"], "Seed is not bound to the retained dirty original authority")
    require(all(sha(Path(p)) == digest for p, digest in dirty["source_hashes"].items()), "Dirty evidence/source binding changed")
    dirty_files = {(args.dirty / p).resolve(): digest for p, digest in dirty["files"].items()}
    require(all(p.is_relative_to(args.dirty) for p in dirty_files), "Dirty artifact path escapes its owning directory")
    require(all(sha(p) == digest for p, digest in dirty_files.items()), "Dirty retained file binding changed")
    require(dirty.get("status") == "PASS", "Dirty original authority is incomplete")
    files.update(Path(p) for p in dirty["source_hashes"])
    files.update(dirty_files)
    cases = [parse_case(x) for x in (args.task004 / "cases.txt").read_text().splitlines()]
    require(len(cases) == 428 and sum(x["full"] for x in cases) == 20 and len({x["id"] for x in cases}) == 428, "Expected408 decision-only plus20 full source callers")
    outcome_rows = [parse_outcome(x) for x in (args.task004 / "original.txt").read_text().splitlines()]
    require(len(outcome_rows) == 428 and len({x[0] for x in outcome_rows}) == 428, "Original decision rows are duplicated or incomplete")
    outcomes = dict(outcome_rows)
    header_held, header_files, header_counts = load_header_callbacks(args.header_callbacks, cases)
    files.update(header_files)
    require({x["id"] for x in cases} == {"branch-%03d" % n for n in range(408)} | {"full-%02d" % n for n in range(20)}, "Noncanonical retained case partition")
    require(set(outcomes) == {x["id"] for x in cases}, "Original decision partition is incomplete or duplicated")
    packets = []
    # Projection at D092 is deliberately partial: original side15 and UI629
    # are graphics/menu roles, not native Field domain bytes.
    stamina_subset = {0x301 + 12 * n + part for n in range(11) for part in (0, 1)}
    alias_subset = {0x26, 0x27, 0x2b, 0x44f, 0x446, 0x448, 0x449, 0x43e, 0x445, 0x43f, 0x440, 0xe4, 0x28, 0x29}

    def packet(name, raw, expected, points, source_role):
        commands = ["start " + raw.hex(), "tick", "ack -1", "query"]
        checks = {"0": {"initializer": True}, "3": {"decision": expected}}
        for index, spec in points.items():
            checks[str(index)] = spec
        if expected[0] == 0:
            commands += ["ack -1", "ack -1"]
            final = points[6]
            travel = word(ram(final["ram"]), 0x642)
            held = header_held.get(name)
            commands += ["ack " + str(travel) + (" " + str(held) if held is not None else "")]
        # Terminal native continuation intentionally stops at the consumed
        # dispatcher query, before an unrepresented scene or PK operation.
        destination = out / "packets" / name
        destination.mkdir(parents=True)
        source = destination / "commands.txt"
        source.write_text("\n".join(commands) + "\n", encoding="ascii")
        packets.append({"id": name, "source_role": source_role, "commands": str(source), "checks": checks,
                        "steps": len(commands), "header_held1c": header_held.get(name), "sha256": sha(source), "initializer_ram_sha256": hashlib.sha256(raw).hexdigest()})

    for case in cases:
        name = case["id"]
        raw = bytes(old.make_case(seed, case["period"], case["stage"], case["team"], case["opening"], (case["home"], case["away"]), int(name.split("-")[1])))
        points = {}
        if case["full"]:
            directory = args.task004 / name
            saved = directory / "input.cmjsession"
            require(export.export_session(raw, phase=4) == saved.read_bytes(), "Retained initializer/session differs: " + name)
            files.add(saved)
            for index, tag in [(1, "display"), (2, "dispatch")]:
                path = directory / (tag + ".bin")
                files.add(path)
                points[index] = checkpoint(path, True)
            if outcomes[name][0] == 0:
                restored = case["period"] != 2
                stamina = directory / "stamina.bin"
                if not stamina.is_file():
                    stamina = directory / "restart.bin"
                files.add(stamina)
                points[4] = checkpoint(stamina, not restored, stamina_subset | alias_subset)
                for index, tag in [(5, "restart"), (6, "kickoff")]:
                    path = directory / (tag + ".bin")
                    files.add(path)
                    points[index] = checkpoint(path, None if index == 6 else not restored,
                                               observation_echo=(0x642, 0x643) if index == 6 else ())
        if not case["full"]:
            # Only query the saved-helper decision. No full original interval
            # state exists for these408 lower dispatcher configurations.
            # Prevent the packet helper from scheduling an interval continuation.
            commands = ["start " + raw.hex(), "tick", "ack -1", "query"]
            dest = out / "packets" / name
            dest.mkdir(parents=True)
            target = dest / "commands.txt"
            target.write_text("\n".join(commands) + "\n", encoding="ascii")
            packets.append({"id": name, "source_role": "Task004-decision-only", "commands": str(target), "checks": {"0": {"initializer": True}, "3": {"decision": outcomes[name]}},
                            "steps": 4, "sha256": sha(target), "initializer_ram_sha256": hashlib.sha256(raw).hexdigest()})
        else:
            packet(name, raw, outcomes[name], points, "Task004-retained-full-caller")

    for case in dirty["cases"]:
        name = "dirty-" + case["name"]
        original = case["constructor"]
        raw = ram(args.dirty / (case["name"] + "-declared-input.bin"))
        require(raw[0x27] == original[0] and raw[0x26] == original[1] and raw[0x2b] == original[2], "Dirty entry metadata disagrees with its constructor")
        directory = args.dirty / case["name"]
        paths = {tag: directory / (tag + "-1.bin") for tag in ("display", "dispatch", "stamina_complete", "restart", "kickoff")}
        files.add(args.dirty / (case["name"] + "-declared-input.bin"))
        files.update(paths.values())
        points = {1: checkpoint(paths["display"], True), 2: checkpoint(paths["dispatch"], True),
                  4: checkpoint(paths["stamina_complete"], False, stamina_subset | alias_subset),
                  5: checkpoint(paths["restart"], False), 6: checkpoint(paths["kickoff"], None, observation_echo=(0x642, 0x643))}
        packet(name, raw, list(case["baseline"]["decision"]), points, "dirty-v36-same-retained-profile")

    e4 = json.loads((args.e4 / "verification.json").read_text())
    require(e4.get("passed") is True and sha(args.e4 / "oracle.py") == e4["source_sha256"], "E4 original authority binding failed")
    raw = ram(args.e4 / "declared-interval-input.bin")
    files.add(args.e4 / "declared-interval-input.bin")
    # This profile has no retained DAA0 snapshot. No expected display RAM is
    # manufactured; compare actual C400, D092, DAAA and DAE9 files only.
    known = {(point["pc"][0], point["pc"][1]): args.e4 / ("cut-%02d-%d-%04x.bin" % (i + 1, *point["pc"])) for i, point in enumerate(e4["points"])}
    paths = [known[x] for x in [(30, 0xc400), (30, 0xd092), (30, 0xdaaa), (30, 0xdae9)]]
    files.update(paths)
    points = {2: checkpoint(paths[0], True), 4: checkpoint(paths[1], False, stamina_subset | alias_subset),
              5: checkpoint(paths[2], False), 6: checkpoint(paths[3], None, observation_echo=(0x642, 0x643))}
    packet("e4-v42", raw, [0, 1, 180, 11, 1, -1, -1, -1], points, "controlled-E4-v42")
    for entry in packets:
        files.add(Path(entry["commands"]))
    if args.executable:
        files.add(args.executable)
    manifest = {"format": "saved-period-retarget-v2", "status": "prepared", "new_original_cpu_executions": 0,
                "Task004_total": 428, "Task004_full": 20, "Task004_additional_decisions": 408,
                "extra_overlapping_profiles": 3, "packets": packets, "build_binding": binding, "header_callback_source": header_counts,
                "files": {str(p.resolve()): sha(p) for p in sorted(files)},
                "scope": "Pure/runtime dual Session equality, actual client events and both decoded codecs. Decision-only408, retained20 callers stop before PK/result scenes; dirty2 and E4one overlap. Prepared ACKs and explicit travel, no NMI/render/frame proof.",
                "exclusions": ["D092 graphics-side15/UI629 and non-stamina modeled-field bytes", "inactive601 tails and all HDC", "043D keeper intent", "unrepresented original scene/PPU/sound scratch", "historical forecast95F5 side", "callback travel642/643 are checked echoes, not independent computed values", "header-held1C is a bound constant observed input, never neutral-host inference or an independently computed field", "original branches after terminal query and post-DAE9 kickoff/control"]}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def run_native(args, out, manifest):
    require(args.executable is not None, "--run requires an explicit matching executable")
    if os.name == "nt":
        binary = args.executable.read_bytes()
        require(binary[:2] == b"MZ", "Expected a native Windows driver")
        pe = struct.unpack_from("<I", binary, 60)[0]
        require(struct.unpack_from("<Q", binary, pe + 96)[0] == 8388608, "Driver requires an8MiB PE stack")
        ctypes.windll.kernel32.SetErrorMode(0x8003)
        # Native assertion/error windows must stay on the caller's private
        # desktop. The documented QA wrapper supplies it, not a global switch.
        user = ctypes.WinDLL("user32", use_last_error=True)
        user.GetThreadDesktop.restype = ctypes.c_void_p
        desktop = user.GetThreadDesktop(ctypes.windll.kernel32.GetCurrentThreadId())
        name = ctypes.create_unicode_buffer(256)
        length = ctypes.c_ulong()
        require(bool(user.GetUserObjectInformationW(ctypes.c_void_p(desktop), 2, name, ctypes.sizeof(name), ctypes.byref(length))), "Cannot identify QA desktop")
        require(name.value != "Default", "Use the isolated-desktop QA worker, never the user's default desktop")
    require(all(sha(Path(p)) == h for p, h in manifest["files"].items()), "Prepared source/data/executable binding changed")
    totals = {"native_processes": 0, "commands": 0, "modeled_byte_comparisons": 0, "callback_echo_bytes": 0, "decision_scalars": 0, "stateful_both_codecs": 0, "initializer_rows": 0, "partial_projection_rows": 0, "partial_uncompared_protocol_bytes": 0, "header_callback_input_bytes": 0}
    for packet in manifest["packets"]:
        folder = Path(packet["commands"]).parent
        commands = Path(packet["commands"]).read_text()
        result = subprocess.run([str(args.executable), str(args.pack)], input=commands, capture_output=True, text=True, timeout=90,
                                creationflags=0x08000000 if os.name == "nt" else 0)
        (folder / "native.stdout.jsonl").write_text(result.stdout, encoding="utf-8")
        (folder / "native.stderr.txt").write_text(result.stderr, encoding="utf-8")
        require(result.returncode == 0, packet["id"] + " native rejected: " + result.stderr)
        rows = [json.loads(x) for x in result.stdout.splitlines()]
        require(rows and rows.pop(0) == CONTRACT and len(rows) == packet["steps"], "Native driver contract/row count mismatch")
        require(sum(x.get("command") == "start" for x in rows) == 1, "Retained process has wrong initializer partition")
        for index, row in enumerate(rows):
            require(type(row.get("e4_known")) is bool and row["e4_known"], "Captured knownE4 was lost/defaulted")
            expected_held = packet.get("header_held1c") if index == 6 else None
            require(row.get("held1c_observation") == (expected_held if expected_held is not None else -1), "Native callback observation echo differs")
            if expected_held is not None:
                totals["header_callback_input_bytes"] += 1
            spec = packet["checks"].get(str(index))
            if spec is None:
                continue
            if spec.get("initializer"):
                totals["initializer_rows"] += 1
                continue
            if "decision" in spec:
                expected = spec["decision"]
                require(row["command"] == "query" and row.get("resolution", [])[:7] == expected[:7], packet["id"] + " consumed decision differs")
                entry_hex = commands.splitlines()[0].split()[1]
                finished = int(entry_hex[0x27 * 2:0x27 * 2 + 2], 16)
                expected_period = expected[1] if expected[0] == 0 else 4 if expected[0] == 1 else finished
                require(row["commit_period"] == expected_period, "Dispatcher physical27 store differs")
                expected_stage_write = int(entry_hex[0x26 * 2:0x26 * 2 + 2], 16) + 1 if expected[0] == 2 and expected[6] == 3 else -1
                require(row["stage26_write"] == expected_stage_write, "Dispatcher stage26 store differs")
                totals["decision_scalars"] += 9
                continue
            original = ram(spec["ram"])
            strength = row.get("prepared32_known")
            require(type(strength) is bool, "Missing prepared32 role knownness")
            if spec["prepared32_known"] is not None:
                require(strength == spec["prepared32_known"], "Prepared32 knownness contradicts its owning write/retirement")
            expected_addresses = projection_addresses(original, row, spec)
            require(set(row["ram"]) == {str(x) for x in expected_addresses}, "Native physical projection omitted/invented an owner")
            selected = expected_addresses if spec["subset"] is None else set(spec["subset"])
            echoes = set(spec["observation_echo"])
            if spec["subset"] is not None:
                totals["partial_projection_rows"] += 1
                totals["partial_uncompared_protocol_bytes"] += len(expected_addresses - selected)
            try:
                totals["modeled_byte_comparisons"] += compare_map(row["ram"], original, selected - echoes)
                totals["callback_echo_bytes"] += compare_map(row["ram"], original, selected & echoes)
            except ValueError as error:
                raise ValueError(packet["id"] + " command" + str(index) + ": " + str(error)) from error
        totals["native_processes"] += 1
        totals["commands"] += len(rows)
        totals["stateful_both_codecs"] += len(rows)
    require(all(sha(Path(p)) == h for p, h in manifest["files"].items()), "Source/data/executable changed during retarget")
    manifest.update(status="passed", totals=totals, source_and_artifact_guards_unchanged=True)
    (out / "verification.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return totals


def self_test():
    class ContractTests(unittest.TestCase):
        def test_case_layout_and_widths(self):
            sample = "full-00 1 0 0 3 0 2 1 4 0 -1 60269"
            self.assertEqual(parse_case(sample)["period"], 0)
            for bad in [sample + " 0", sample.replace("60269", "65536"), sample.replace(" 0 2 1", " 1 2 1"), sample.replace(" 2 1 4", " -2 1 4"), sample.replace("full-00", "../full-00")]:
                with self.assertRaises(ValueError):
                    parse_case(bad)
        def test_outcome_partition(self):
            self.assertEqual(parse_outcome("full-00 0 1 180 11 1 -1 -1 -1")[1][:3], [0, 1, 180])
            with self.assertRaises(ValueError):
                parse_outcome("full-00 0 1 180 11 1 -1 -1 -1 extra")
        def test_projection_tamper_and_missing_are_failures(self):
            raw = bytes(range(256)) * 8
            self.assertEqual(compare_map({"3": 3}, raw, {3}), 1)
            for bad in [{"3": 4}, {}, {"3": True}, {"3": "3"}]:
                with self.assertRaises(ValueError):
                    compare_map(bad, raw, {3})
        def test_exact_ram_boundary(self):
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "synthetic.bin"
                path.write_bytes(bytes(2048))
                self.assertEqual(len(ram(path)), 2048)
                path.write_bytes(bytes(2047))
                with self.assertRaises(ValueError):
                    ram(path)
        def test_graphics_prefix_only_uses_declared_partial_scope(self):
            original = bytearray(2048)
            original[0x600] = 15
            row = {"ram": {str(0x600): 2}, "prepared32_known": False}
            projected = projection_addresses(original, row, {"subset": [0x301]})
            self.assertIn(0x602, projected)
            self.assertNotIn(0x603, projected)
            self.assertEqual(original[0x600], 15)
            with self.assertRaises(ValueError):
                projection_addresses(original, row, {"subset": None})
            row["ram"][str(0x600)] = 6
            with self.assertRaises(ValueError):
                projection_addresses(original, row, {"subset": [0x301]})
        def test_callback_observation_is_bound_not_defaulted(self):
            summary = {"cases": [{"case": "full-00", "has_header": True, "E3CA_entries": 1,
                "CE08_writes": 1, "constant_observed_held1c": 64, "constant_side5fb": [11],
                "first_callback": {"step": 10, "side5fb": 11, "held1c": 64, "actor441": 3, "will_query": True}}],
                "total_E3CA_entries": 1, "total_CE08_calls": 1}
            observations = [{"name": "full-00", "has_restart": True,
                "header_E3CA_entries": [summary["cases"][0]["first_callback"]],
                "header_CE08_calls": [{"step": 11, "A": 3, "X": 32, "held1c": 64, "side5fb": 11}]}]
            self.assertEqual(header_callback_values(summary, observations), {"full-00": 64})
            for kind in range(5):
                bad_summary = json.loads(json.dumps(summary))
                bad_rows = json.loads(json.dumps(observations))
                if kind == 0:
                    bad_summary["cases"][0]["constant_observed_held1c"] = 0
                if kind == 1:
                    bad_rows[0]["header_E3CA_entries"][0]["held1c"] = 0
                if kind == 2:
                    bad_rows[0]["header_CE08_calls"][0]["held1c"] = 0
                if kind == 3:
                    bad_summary["total_E3CA_entries"] = 2
                if kind == 4:
                    bad_rows[0]["header_E3CA_entries"] = []
                with self.assertRaises(ValueError):
                    header_callback_values(bad_summary, bad_rows)
        def test_inactive_prefix_is_not_fabricated(self):
            raw = bytearray(2048)
            raw[0x600] = 2
            projected = addresses(raw, False)
            self.assertIn(0x602, projected)
            self.assertNotIn(0x603, projected)
            self.assertNotIn(0x606, projected)
            self.assertNotIn(0x32, projected)
    return unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(ContractTests)).wasSuccessful()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    for name in ("task004", "dirty", "e4", "seed", "pack", "header-callbacks", "executable", "binding", "output-dir"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--prepare-only", action="store_true")
    parser.add_argument("--run", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return 0 if self_test() else 1
    require(args.prepare_only != args.run, "Choose exactly --prepare-only or --run")
    require(all(getattr(args, x) is not None for x in ("task004", "dirty", "e4", "seed", "pack", "header_callbacks", "output_dir")), "Explicit private source/data/output paths required")
    for key in ("task004", "dirty", "e4", "seed", "pack", "header_callbacks", "executable", "binding"):
        path = getattr(args, key)
        if path is not None:
            path = path.resolve(strict=True)
            require(not path.is_relative_to(ROOT) if key not in ("executable", "binding") else True, "Original/data files must stay outside checkout")
            setattr(args, key, path)
    out = args.output_dir.resolve()
    require(not out.is_relative_to(ROOT), "Private result must stay outside checkout")
    out.mkdir(parents=True, exist_ok=False)
    try:
        manifest = prepare(args, out)
        if args.run:
            print(json.dumps(run_native(args, out, manifest), indent=2))
        print(out / "manifest.json")
        return 0
    except Exception as error:
        (out / "failure.json").write_text(json.dumps({"status": "failed", "error": str(error), "new_original_cpu_executions": 0, "guarded_inputs_unchanged": all(sha(Path(p)) == h for p, h in manifest["files"].items()) if "manifest" in locals() else None}, indent=2) + "\n", encoding="utf-8")
        raise


if __name__ == "__main__":
    raise SystemExit(main())
