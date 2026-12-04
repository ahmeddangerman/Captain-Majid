#!/usr/bin/env python3
"""Check private source-bound lifecycle oracles and retained native processes.

Without a native argument this verifies evidence integrity only and claims zero
native comparisons. --campaign-exe uses the isolated XP helper's strict private
observation protocol. --packet supports a later session driver without inventing
its operations: each command must name an existing checkpoint/projection and
every unrepresented original cut must be explicitly accounted for. No new CPU
execution occurs here. ROM-derived data and full logs stay private.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import subprocess

from observe_classic_lifecycle_original import PRIVATE_ROOT, PAYLOAD_SHA256, SECTION_COUNTS, require, sha_file, runtime_hashes, source_hashes, projections


def private_path(path):
    require(path.resolve().is_relative_to(PRIVATE_ROOT.resolve()), "Detailed inputs/outputs must stay in private Captain-Majid-analysis")
    return path


def contained(root, name):
    path = (root / name).resolve()
    require(path.is_relative_to(root.resolve()), "Evidence path escapes its oracle directory")
    return path


def identity(path, expected):
    require(bool(re.fullmatch(r"[0-9a-fA-F]{64}", expected)), "Expected a complete SHA256 identity")
    require(sha_file(path) == expected.lower(), f"Identity differs: {path.name}")


def bindings(path):
    if path is None:
        return {}
    value = json.loads(path.read_bytes())
    if isinstance(value, list):
        require(all(isinstance(row, dict) and "Path" in row and "SHA256" in row for row in value),
                "Invalid explicit source binding rows")
        entries = {row["Path"]: row["SHA256"] for row in value}
        require(len(entries) == len(value), "Duplicate source binding path")
    else:
        require(isinstance(value, dict), "Expected explicit source binding object/list")
        entries = value.get("source_sha256", value.get("source_hashes", {}))
    require(isinstance(entries, dict) and entries, "Binding must contain nonempty source_sha256/source_hashes")
    out = {}
    for name, expected in entries.items():
        source = Path(name)
        if not source.is_absolute():
            source = path.parent / source
        identity(source, expected)
        out[str(source.resolve())] = expected.lower()
    return out


def load_oracle(root):
    private_path(root)
    report_path = root / "verification.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    require(report.get("format") == "captain-classic-lifecycle-original-v1", "Unsupported oracle format")
    require(report.get("completed") is True and report.get("original_only") is True, "Oracle did not complete as original-only evidence")
    require(report.get("payload_sha256") == PAYLOAD_SHA256, "Oracle ROM identity differs")
    require(report.get("py65_source_hashes") == runtime_hashes(), "6502 runtime source binding differs")
    sections = report.get("sections")
    require(isinstance(sections, list) and sections and len(sections) == len(set(sections)) and
            set(sections) <= set(SECTION_COUNTS), "Invalid/repeated original sections")
    files, sources = report.get("files"), report.get("source_hashes")
    require(isinstance(files, dict) and files, "Missing oracle file bindings")
    require(isinstance(sources, dict) and sources, "Missing observer source bindings")
    expected_sources = set(source_hashes()) - {Path(__file__).name}
    require(set(sources) == expected_sources and "observe_classic_lifecycle_original.py" in sources,
            "Observer/transitive public source closure bindings are incomplete")
    consumed = {"content-data.json"}
    for chain in report["chains"]:
        consumed |= {chain["checkpoint_file"], chain["details_file"]}
        needs_initializer = chain["section"] in ("order-menu", "penalty", "result-levels")
        needs_auxiliary = chain["section"] in ("penalty", "result-levels")
        require(("initializer_file" in chain) == needs_initializer, "Missing/unexpected declared entry snapshot")
        require(("auxiliary_file" in chain) == needs_auxiliary, "Missing/unexpected passive owning snapshots")
        if "initializer_file" in chain:
            consumed.add(chain["initializer_file"])
        if "auxiliary_file" in chain:
            consumed.add(chain["auxiliary_file"])
    require(consumed <= set(files), "A consumed content/checkpoint/details/initializer file lacks its hash binding")
    for name, expected in files.items():
        identity(contained(root, name), expected)
    tools = Path(__file__).resolve().parent
    for name, expected in sources.items():
        identity(contained(tools, name), expected)
    rows, chains, initializers, auxiliary = {}, {}, 0, 0
    for chain in report["chains"]:
        require(chain.get("completed") is True, "Incomplete original chain")
        require(chain["id"] not in chains, "Repeated original chain")
        chains[chain["id"]] = chain
        if "initializer_file" in chain:
            initial = json.loads(contained(root, chain["initializer_file"]).read_text(encoding="utf-8"))
            require(initial.get("row_kind") == "declared_entry_input" and
                    initial["id"] == chain["initializer_id"] and initial["id"] not in rows,
                    "Malformed declared initializer snapshot")
            require(len(bytes.fromhex(initial["ram_hex"])) == 2048, "Malformed initializer RAM")
            require(initial["projections"] == projections(bytes.fromhex(initial["ram_hex"]), "penalty", tuple(initial["pc"])),
                    "Initializer projection does not match its bound original RAM")
            rows[initial["id"]] = initial
            initializers += 1
        actual_ids = []
        for line in contained(root, chain["checkpoint_file"]).read_text(encoding="utf-8").splitlines():
            row = json.loads(line)
            require(row["id"] not in rows, "Repeated checkpoint ID")
            require(len(bytes.fromhex(row["ram_hex"])) == 2048, "Malformed original RAM checkpoint")
            kind = "penalty"
            if chain["section"] == "xp-award-remap":
                kind = chain["metadata"]["operation"]
            elif chain["section"] == "roster-levels":
                kind = "roster"
            elif chain["section"] == "result-levels" and row["pc"][0] != 26:
                kind = "result"
            require(row["projections"] == projections(bytes.fromhex(row["ram_hex"]), kind, tuple(row["pc"])),
                    "Recorded projection differs from its bound original RAM/schema")
            for schema in row["projections"].values():
                names, values = schema["columns"], schema["values"]
                require(names and len(names) == len(set(names)) == len(values), "Projection schema/width differs")
                require(all(type(x) is int and 0 <= x <= 65535 for x in values), "Invalid projected scalar")
            rows[row["id"]] = row
            actual_ids.append(row["id"])
        require(actual_ids == chain["checkpoint_ids"] and len(actual_ids) == chain["checkpoints"], "Checkpoint count/order differs")
        if "auxiliary_file" in chain:
            aux_ids = []
            for line in contained(root, chain["auxiliary_file"]).read_text(encoding="utf-8").splitlines():
                row = json.loads(line)
                require(row.get("row_kind") == "passive_owning_cut" and row["id"] not in rows,
                        "Invalid/repeated passive owning snapshot")
                raw = bytes.fromhex(row["ram_hex"])
                require(len(raw) == 2048 and row["projections"] == projections(raw, "penalty", tuple(row["pc"])),
                        "Passive owning projection differs from its original RAM")
                rows[row["id"]] = row
                aux_ids.append(row["id"])
            require(aux_ids == chain.get("auxiliary_ids") and len(aux_ids) == 32,
                    "Passive owning snapshot count/order differs")
            auxiliary += len(aux_ids)
    require(initializers == report.get("separately_counted_declared_initializer_snapshots", 0), "Initializer count differs")
    require(auxiliary == report.get("separately_counted_passive_owning_snapshots", 0), "Passive snapshot count differs")
    require(len(rows) - initializers - auxiliary == report["checkpoints"], "Oracle total checkpoint count differs")
    require({c["section"] for c in chains.values()} == set(sections), "Section declarations differ from observed chains")
    for section in sections:
        group = [c for c in chains.values() if c["section"] == section]
        require((len(group), sum(c["checkpoints"] for c in group)) == SECTION_COUNTS[section],
                f"Incomplete canonical original section: {section}")
    for row in rows.values():
        for schema in row["projections"].values():
            require(len(schema["columns"]) == len(set(schema["columns"])) == len(schema["values"]),
                    "Initializer/projection schema differs")
            require(all(type(x) is int and 0 <= x <= 65535 for x in schema["values"]),
                    "Invalid initializer/projected scalar")
    return report, rows, chains, sha_file(report_path)


def run_campaign(exe, expected_sha, root, report, rows, out):
    identity(exe, expected_sha)
    content = json.loads(contained(root, "content-data.json").read_text(encoding="utf-8"))
    require(content["payload_sha256"] == PAYLOAD_SHA256, "Private provider ROM binding differs")
    awards, remaps, covered = [], [], set()
    for chain in report["chains"]:
        if chain["section"] != "xp-award-remap":
            continue
        require(chain["checkpoints"] == 1, "Campaign helper must have one returned checkpoint")
        ident = chain["checkpoint_ids"][0]
        row, meta = rows[ident], chain["metadata"]
        if meta["operation"] == "award":
            schema = row["projections"]["award-v1"]
            observed = dict(zip(schema["columns"], schema["values"]))
            awards.append([meta["campaign"], meta["stage"], int(meta["loss"]),
                           *meta["before_words"],
                           *[observed[f"physical_xp_word.{i}"] for i in range(11)]])
        else:
            require(meta["operation"] == "remap", "Unknown campaign helper operation")
            schema = row["projections"]["remap-v1"]
            observed = dict(zip(schema["columns"], schema["values"]))
            remaps.append([meta["new_stage"], *meta["before_words"],
                           *[observed[f"physical_xp_word.{i}"] for i in range(11)]])
        covered.add(ident)
    require(len(awards) == 272 and len(remaps) == 9, "Full declared campaign helper scope is required")
    bases, mapping = content["stage_bases34"], content["remap_source_slots3x10"]
    require(len(bases) == 34 and len(mapping) == 3 and all(len(row) == 10 for row in mapping), "Private provider shape differs")
    text = ["CMJCAMPAIGNOBS1", "BASES " + " ".join(map(str, bases)),
            "REMAPS " + " ".join(str(x) for row in mapping for x in row), f"AWARDS {len(awards)}"]
    text += ["A " + " ".join(map(str, row)) for row in awards]
    text += [f"REMAPPINGS {len(remaps)}"]
    text += ["R " + " ".join(map(str, row)) for row in remaps]
    text += ["END"]
    inputs = out / "campaign-observations.txt"
    inputs.write_text("\n".join(text) + "\n", encoding="ascii")
    result = subprocess.run([str(exe.resolve()), "--private-observations", str(inputs.resolve())],
                            capture_output=True, text=True, timeout=60)
    (out / "campaign.stdout").write_text(result.stdout, encoding="utf-8")
    (out / "campaign.stderr").write_text(result.stderr, encoding="utf-8")
    require(result.returncode == 0 and not result.stderr, "Native campaign helper rejected/differed; see private logs")
    require(re.search(r"^PASS private awards=272 remaps=9$", result.stdout, re.MULTILINE), "Native helper did not acknowledge every declared row")
    identity(exe, expected_sha)
    return {"award_helpers": 272, "remap_helpers": 9, "physical_word_comparisons": 3091,
            "exe_sha256": expected_sha.lower(), "inputs_sha256": sha_file(inputs),
            "codec_continuations": 0,
            "scope": "Isolated data-fed numeric helper equality only; no menu/runtime/codec/fullresult claim."}, covered


def build_penalty_packet(report, rows, chains, oracle_hash, pack, runtime):
    """Generate commands from owning cuts, including actual C60032 retirement.

    The six-duel projection has118 primary cuts plus32 passive owning positions.
    Atomic native operations represent61 of their151 snapshots (entry included).
    Remaining intermediate cuts are listed, never silently discarded.
    """
    private_path(pack)
    require(pack.is_file(), "Missing explicit private content pack")
    selected = [c for c in report["chains"] if c["section"] in ("order-menu", "penalty")]
    require(selected, "Oracle has no supported penalty/order section")
    packet = {"format": "captain-classic-lifecycle-native-packet-v1",
              "oracle_verification_sha256": oracle_hash,
              "argv": (["--runtime"] if runtime else []) + [str(pack.resolve())],
              "input_files": {str(pack.resolve()): sha_file(pack)}, "stdout_format": "json",
              "driver_contract": {"retains_one_state": True,
                                  "continued_decoded_codecs": ["CMJSESSION", "CMJMATCH"],
                                  "initialization_commands": ["start-pk"]},
              "oracle_chains": [], "chains": [], "unrepresented_cuts": [],
              "scope": "Order helpers overlap the complete PK prefix; paired latch variants repeat one controlled fullPK profile. Prepared ACKs, three external references, unrepresented atomic intermediates and retired UI32 remain explicit."}
    references = ["core.223", "core.224", "campaign_phase27"]
    for chain in selected:
        initial = rows[chain["initializer_id"]]
        primary = [rows[ident] for ident in chain["checkpoint_ids"]]
        auxiliary = [rows[ident] for ident in chain.get("auxiliary_ids", [])]
        commands, used = [], set()
        def add(command, row, known=False):
            commands.append({"command": command, "checkpoint": row["id"],
                             "projection": "penalty-full-v1" if known else "penalty-without-ui-strength-v1",
                             "external_reference_columns": references})
            used.add(row["id"])
        def raw(row):
            return bytes.fromhex(row["ram_hex"])
        def ack(row):
            memory = raw(row)
            return f"pk-ack {memory[0x517]} {memory[0x532]} {memory[0x469]}"
        add("start-pk " + initial["ram_hex"], initial, True)
        if chain["section"] == "order-menu":
            keys = chain["metadata"]["pressed_inputs"]
            require(primary[-2]["pc"] == [26, 0x981b] and primary[-1]["pc"] == [26, 0x9827], "Order restore boundaries differ")
            add("pk-next", primary[0])
            for index, key in enumerate(keys):
                target = primary[index + 1] if index + 1 < len(keys) else primary[-1]
                add(f"pk-buttons {key & 15} {key}", target)
        else:
            bypc, requests = defaultdict(list), defaultdict(list)
            for row in primary:
                bypc[tuple(row["pc"])].append(row)
            for row in auxiliary:
                if "literal_script_request" in row:
                    requests[row["literal_script_request"]].append(row)
            order = [r for r in auxiliary if r["pc"] == [26, 0x973e]]
            menus = [r for r in auxiliary if r["pc"][1] in (0xd5ea, 0xd2b9)]
            require(len(order) == 6 and len(menus) == 12 and len(requests[34]) == len(requests[35]) == 6,
                    "Canonical penalty consumer/request scope differs")
            add("pk-next", order[0])
            for index in range(6):
                add("pk-buttons 0 128", order[index + 1] if index < 5 else bypc[(26, 0x9827)][0])
            opening = bypc[(26, 0x95f5)][0]
            add("pk-next", opening)
            add(f"pk-opening {raw(opening)[0xe2]}", requests[57][0])
            add(ack(bypc[(26, 0x9611)][0]), bypc[(26, 0x9611)][0])
            known = False
            for index in range(6):
                add("pk-next", requests[34][index], known)
                # ACK operands belong to actual post34/964F, not post-menu RAM.
                # C600 then repurposes32 via the UI loader on both sides.
                known = False
                add(ack(bypc[(26, 0x964f)][index]), menus[2 * index], known)
                direction = menus[2 * index]["next_declared_input"]
                add(f"pk-buttons {direction['held']} {direction['pressed']}", menus[2 * index + 1], known)
                confirmation = menus[2 * index + 1]["next_declared_input"]
                memory = raw(menus[2 * index + 1])
                # Only HOME D717 establishes typed32 at confirmation. AWAY
                # humanGK confirmation has no corresponding stats loader.
                known = memory[0x5fb] == 0
                add(f"pk-confirm {confirmation['held']} {confirmation['pressed']} {memory[0xe2]} {memory[0xe3]}",
                    bypc[(26, 0x9521)][index], known)
                attack, compare = raw(bypc[(26, 0x9521)][index]), raw(bypc[(26, 0x9533)][index])
                known = True
                add(f"pk-numeric {attack[0xe2]} {attack[0xe3]} {compare[0xe2]} {compare[0xe3]}", requests[35][index], known)
                post_result = bypc[(26, 0x9657)][index]
                add(ack(post_result), post_result, known)
                add("pk-next", bypc[(26, 0x965a)][index], known)
                add("pk-next", bypc[(26, 0x968f)][index] if index < 5 else bypc[(26, 0x9692)][0], known)
            add("pk-next", requests[51][0], True)
            add(ack(bypc[(26, 0x96a0)][0]), bypc[(26, 0x96a0)][0], True)
            require(len(commands) == 61, "Full penalty native command scope changed")
        packet["oracle_chains"].append(chain["id"])
        packet["chains"].append({"oracle_chain": chain["id"], "rows": commands})
        for row in primary + auxiliary + [initial]:
            if row["id"] not in used:
                packet["unrepresented_cuts"].append({
                    "checkpoint": row["id"], "kind": "coalesced",
                    "reason": "Owning position is inside an atomic native operation or duplicates its returned boundary. Original RAM is retained; numeric lower stages overlap the separate composed-duel helper proof."})
    return packet


def run_packet(path, exe, expected_sha, oracle_hash, rows, chains, out):
    private_path(path)
    identity(exe, expected_sha)
    packet = json.loads(path.read_bytes())
    require(packet.get("format") == "captain-classic-lifecycle-native-packet-v1", "Unsupported native packet format")
    require(packet.get("oracle_verification_sha256") == oracle_hash, "Packet is bound to a different original oracle")
    require(isinstance(packet.get("argv", []), list) and all(isinstance(x, str) for x in packet.get("argv", [])), "Invalid native CLI arguments")
    contract = packet.get("driver_contract", {})
    require(contract.get("retains_one_state") is True and
            contract.get("continued_decoded_codecs") == ["CMJSESSION", "CMJMATCH"],
            "Session packet must declare the retained-state/two-decoded-codec driver contract")
    starters = contract.get("initialization_commands")
    require(isinstance(starters, list) and starters and all(isinstance(x, str) and x and not any(c.isspace() for c in x) for x in starters),
            "Driver must explicitly name its initialization commands")
    argv = packet.get("argv", [])
    input_files = packet.get("input_files", {})
    require(isinstance(input_files, dict), "Invalid explicit native input bindings")
    for filename, expected in input_files.items():
        private_path(Path(filename))
        identity(Path(filename), expected)
    stdout_format = packet.get("stdout_format", "integers")
    require(stdout_format in ("integers", "json"), "Unknown native stdout format")
    for i, arg in enumerate(argv):
        if arg in ("--export-dir", "--session-output", "--match-output"):
            require(i + 1 < len(argv), "Missing private export path")
            private_path(Path(argv[i + 1]))
    covered, omitted, comparisons, external, commands = set(), set(), 0, 0, 0
    declared_chains = packet.get("oracle_chains")
    require(isinstance(declared_chains, list) and declared_chains and len(declared_chains) == len(set(declared_chains)), "Packet must declare unique nonempty oracle chains")
    require(set(declared_chains) <= set(chains), "Packet names an unknown original chain")
    eligible = {ident for name in declared_chains for ident in chains[name]["checkpoint_ids"]}
    eligible |= {chains[name]["initializer_id"] for name in declared_chains if "initializer_id" in chains[name]}
    eligible |= {ident for name in declared_chains for ident in chains[name].get("auxiliary_ids", [])}
    for omission in packet.get("unrepresented_cuts", []):
        ident = omission["checkpoint"]
        require(ident in eligible and ident not in omitted and omission.get("reason"), "Invalid/duplicate/unexplained omitted cut")
        require(omission.get("kind") in ("coalesced", "unmodeled"), "Omission kind must be explicit")
        omitted.add(ident)
    executed_chains = set()
    for index, chain in enumerate(packet.get("chains", [])):
        name = chain.get("oracle_chain")
        require(name in declared_chains and name not in executed_chains,
                "Each declared original chain needs exactly one retained native process")
        executed_chains.add(name)
        stages = chain.get("rows", [])
        require(stages, "Empty native chain")
        lines, expected = [], []
        for row_index, stage in enumerate(stages):
            ident = stage["checkpoint"]
            ids = set(chains[name]["checkpoint_ids"])
            ids |= set(chains[name].get("auxiliary_ids", []))
            if "initializer_id" in chains[name]:
                ids.add(chains[name]["initializer_id"])
                require(row_index != 0 or ident == chains[name]["initializer_id"],
                        "Initializer command must compare its actual declared entry snapshot")
            require(ident in ids and ident not in omitted, "Native row/source checkpoint mismatch")
            projection = stage["projection"]
            require(projection in rows[ident]["projections"], "Unknown original projection")
            schema = rows[ident]["projections"][projection]
            command = stage["command"]
            require(isinstance(command, str) and command and "\n" not in command and "\r" not in command, "Expected one complete native command")
            require((command.split()[0] in starters) == (row_index == 0),
                    "A native chain must initialize once, at its first command only")
            references = stage.get("external_reference_columns", [])
            require(isinstance(references, list) and len(references) == len(set(references)) and set(references) <= set(schema["columns"]), "Invalid external-reference declaration")
            require(set(references) <= {"core.223", "core.224", "campaign_phase27"},
                    "Only the explicitly bounded prior velocities/unchanged PK campaign-phase references are supported")
            lines.append(command)
            expected.append((ident, schema))
            covered.add(ident)
            external += len(references)
            comparisons += len(schema["values"]) - len(references)
        prefix = out / f"native-chain-{index:04}"
        inputs = "\n".join(lines) + "\n"
        prefix.with_suffix(".commands.txt").write_text(inputs, encoding="ascii")
        result = subprocess.run([str(exe.resolve()), *packet.get("argv", [])], input=inputs,
                                capture_output=True, text=True, timeout=60)
        prefix.with_suffix(".stdout").write_text(result.stdout, encoding="utf-8")
        prefix.with_suffix(".stderr").write_text(result.stderr, encoding="utf-8")
        require(result.returncode == 0 and not result.stderr, f"Native chain{index} rejected; see private logs")
        actual = result.stdout.splitlines()
        require(len(actual) == len(expected), f"Native chain{index} emitted {len(actual)} rows for {len(expected)} commands")
        for row_index, ((ident, schema), line) in enumerate(zip(expected, actual)):
            try:
                parsed = json.loads(line) if stdout_format == "json" else [int(x) for x in line.split()]
            except ValueError as error:
                raise ValueError(f"Malformed native chain{index} row{row_index} projection") from error
            if stdout_format == "json":
                require(isinstance(parsed, dict) and parsed.get("schema") == stages[row_index]["projection"],
                        "Native JSON row selected a different schema")
                values = parsed.get("values")
                require(isinstance(values, list) and all(type(x) is int for x in values), "Native JSON projection contains non-integers")
                references = stages[row_index].get("external_reference_columns", [])
                native_external = parsed.get("external_columns")
                require(isinstance(native_external, list) and
                        all(type(x) is int for x in native_external) and
                        len(native_external) == len(set(native_external)) and
                        set(native_external) == {schema["columns"].index(name) for name in references},
                        "Native/packet external-reference declarations differ")
                require(parsed.get("codecs") == contract["continued_decoded_codecs"],
                        "Native row did not declare both continued decoded codecs")
                if "literal_script_request" in rows[ident]:
                    requests = parsed.get("requests")
                    require(isinstance(requests, list) and len(requests) == 1 and
                            isinstance(requests[0], dict) and
                            requests[0].get("id") == rows[ident]["literal_script_request"],
                            f"Native literal script request differs at checkpoint{ident}")
                source = bytes.fromhex(rows[ident]["ram_hex"])
                require(parsed.get("hdc") == {"actions": list(source[0x60b:0x610]), "subtypes": list(source[0x606:0x60b])},
                        f"Native HDC history differs at checkpoint{ident}")
                comparisons += 10
            else:
                values = parsed
            require(len(values) == len(schema["values"]), f"Native width differs chain{index} row{row_index} checkpoint{ident}")
            if values != schema["values"]:
                column = next(i for i, (left, right) in enumerate(zip(values, schema["values"])) if left != right)
                raise ValueError(f"Native mismatch chain{index} row{row_index} checkpoint{ident} column{schema['columns'][column]} native{values[column]} original{schema['values'][column]}")
        commands += len(lines)
    require(executed_chains == set(declared_chains), "Declared original chains lack native processes")
    require(covered and covered.isdisjoint(omitted) and covered | omitted == eligible,
            "Every declared original cut must be compared or explicitly unrepresented; no silent subset")
    identity(exe, expected_sha)
    for filename, expected in input_files.items():
        identity(Path(filename), expected)
    return {"commands": commands, "modeled_scalar_comparisons": comparisons,
            "compared_external_reference_scalars": external,
            "unique_compared_original_cuts": len(covered), "explicitly_unrepresented_cuts": len(omitted),
            "original_chains": declared_chains, "packet_sha256": sha_file(path),
            "exe_sha256": expected_sha.lower(),
            "declared_driver_contract": packet.get("driver_contract", {}),
            "stdout_format": stdout_format,
            "input_files": input_files, "native_cli_content_binding_missing": not bool(input_files),
            "logical_metadata_not_compared_to_ROM_scalars": ["stage", "phase", "request_kind", "nonliteral_UI_requests"] if stdout_format == "json" else [],
            "scope": "One retained native process per declared chain. Codec behavior is a separately source-bound driver contract, not inferred from stdout. Unrepresented/coalesced cuts and external references remain explicit."}, covered, omitted


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--oracle", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--campaign-exe", type=Path)
    parser.add_argument("--campaign-exe-sha256")
    parser.add_argument("--exe", type=Path)
    parser.add_argument("--exe-sha256")
    parser.add_argument("--packet", type=Path)
    parser.add_argument("--pack", type=Path, help="Automatically generate all available canonical order/PK commands for this explicit private pack")
    parser.add_argument("--runtime-driver", action="store_true", help="Generated packet invokes the driver's real --runtime mode")
    parser.add_argument("--binding", type=Path, help="Optional explicit frozen source_sha256/source_hashes binding")
    args = parser.parse_args()
    result = {"format": "captain-classic-lifecycle-check-v1", "passed": False,
              "new_original_cpu_executions": 0, "native": {},
              "checker_sha256": sha_file(Path(__file__))}
    created = False
    try:
        private_path(args.out)
        require(bool(args.campaign_exe) == bool(args.campaign_exe_sha256), "Campaign executable requires its SHA256")
        require(bool(args.exe) == bool(args.exe_sha256), "Session executable requires its SHA256")
        require(not (args.packet and args.pack), "Choose a bound packet or automatic --pack generation")
        require(bool(args.exe) == bool(args.packet or args.pack), "Session executable needs a packet or automatic --pack")
        require(not args.runtime_driver or args.pack, "--runtime-driver belongs to automatic --pack generation")
        require(not args.exe or args.binding, "Session execution needs an explicit frozen source binding")
        require(args.out.resolve() != args.oracle.resolve(), "Checker output must not overwrite the original oracle")
        report, rows, chains, oracle_hash = load_oracle(args.oracle)
        guarded = bindings(args.binding)
        args.out.mkdir(parents=True, exist_ok=False)
        created = True
        result.update(oracle_verification_sha256=oracle_hash, oracle_sections=report["sections"],
                      original_checkpoints=report["checkpoints"],
                      separately_counted_initializer_snapshots=report.get("separately_counted_declared_initializer_snapshots", 0),
                      separately_counted_passive_owning_snapshots=report.get("separately_counted_passive_owning_snapshots", 0),
                      available_projection_snapshots=len(rows), guarded_sources=guarded)
        covered, omitted = set(), set()
        if args.campaign_exe:
            receipt, matched = run_campaign(args.campaign_exe, args.campaign_exe_sha256,
                                            args.oracle, report, rows, args.out)
            result["native"]["campaign_helpers"] = receipt
            covered |= matched
        if args.exe:
            packet_path = args.packet
            if args.pack:
                packet_path = args.out / "generated-pk-packet.json"
                generated = build_penalty_packet(report, rows, chains, oracle_hash, args.pack, args.runtime_driver)
                packet_path.write_text(json.dumps(generated, indent=2), encoding="utf-8")
            receipt, matched, unrepresented = run_packet(packet_path, args.exe, args.exe_sha256,
                                                        oracle_hash, rows, chains, args.out)
            result["native"]["session_packet"] = receipt
            covered |= matched
            omitted |= unrepresented
        for path, expected in guarded.items():
            identity(Path(path), expected)
        # Re-read every bound file and public source after native execution.
        require(load_oracle(args.oracle)[3] == oracle_hash, "Original oracle changed during native execution")
        require(sha_file(Path(__file__)) == result["checker_sha256"], "Checker changed during execution")
        result.update(passed=True, unique_native_compared_original_cuts=len(covered),
                      native_compared_cpu_primary_cuts=len(covered & {ident for c in chains.values() for ident in c["checkpoint_ids"]}),
                      native_compared_passive_owning_snapshots=len(covered & {ident for c in chains.values() for ident in c.get("auxiliary_ids", [])}),
                      native_compared_declared_entry_snapshots=len(covered & {c["initializer_id"] for c in chains.values() if "initializer_id" in c}),
                      explicitly_unrepresented_cuts=len(omitted),
                      original_cuts_not_in_this_native_receipt=len(set(rows) - covered - omitted),
                      integrity_only=not result["native"])
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError, subprocess.SubprocessError) as error:
        result["error"] = str(error)
    if created:
        (args.out / "verification.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps({"passed": result["passed"], "integrity_only": result.get("integrity_only"),
                      "unique_native_compared_original_cuts": result.get("unique_native_compared_original_cuts", 0),
                      "error": result.get("error")}), flush=True)
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
