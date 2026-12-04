#!/usr/bin/env python3
"""Source-bound Team3/4 profile/AI/fixture-view retarget, not a gameplay proof.

Consumes retained original lower-query observations. Actual query record bytes,
positions, routes and RNG are input; expected outputs never reach the driver.
W must include its complete corner pools. No original CPU is executed here.
"""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CONTRACT = {"contract": "classic-fixture-views-v1", "stateful_gameplay": False,
            "continued_codecs": [], "outcome_ram_inputs": False, "source_immutable": True}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def keeper_rejected(row, admit_team4_direct=False):
    if row["action"] <= 3:
        return False
    raw_type, flags, _, _ = row["record"]
    return not ((row["stage"] == 0 or (admit_team4_direct and row["stage"] == 1)) and row["route"] == 3 and row["action"] in (5, 6)
                and raw_type == 0 and not (flags & 128))


def corner_values(record, pool):
    require(len(pool) == 512 and len(record) >= 9, "Missing complete fixture corner provider")
    flags, action, recipient = record[6:9]
    require(0 <= flags <= 255 and 0 <= action < 32 and 0 <= recipient < 48, "Fixture corner row outside owning pool")
    return [flags, action, recipient, *pool[4 * action:4 * action + 4], *pool[128 + 8 * recipient:136 + 8 * recipient]]


def validate_query(row, setups):
    require(row.get("stage") in (0, 1) and row.get("operation") in ("profile-maximum", "field-ai-candidate", "keeper-ai-choice"), "Unexpected original helper role")
    require(type(row.get("id")) is int and 11 <= row["id"] <= 21, "Original query has invalid actor")
    record = row.get("record")
    require(type(record) is list and len(record) == 4 and all(type(x) is int and 0 <= x <= 255 for x in record), "Invalid original four-byte player record")
    original = setups[row["stage"]]
    at = 0x300 + 12 * row["id"]
    require(record == list(original[at:at + 4]), "Query type/level/stamina differs from its actual constructor")
    if row["operation"] == "field-ai-candidate":
        require(row["id"] >= 12, "Field AI query used keeper role")
    if row["operation"] == "keeper-ai-choice":
        require(row["id"] == 11, "Keeper query used a field actor")
    for key in ("x", "y", "E2", "route"):
        if key in row:
            require(type(row[key]) is int and 0 <= row[key] <= 255, "Query input exceeds byte width")


def compare_row(actual, expected):
    require(actual.get("immutable_source") is True and actual.get("op") == expected["op"], "Native role/source immutability contract differs")
    if expected.get("unsupported"):
        require(actual.get("status") == "unsupported" and actual.get("reason") == "Unsupported keeper AI action", "Unadmitted keeper action was hidden, admitted or rejected for the wrong dependency")
        return 0
    require(actual.get("status") == "ok", "Admitted helper unexpectedly rejected")
    if expected["op"] == "view":
        for key in ("stage", "selected_stage", "field_types", "keeper_types", "keeper_team", "corner"):
            require(actual.get(key) == expected[key], "Selected fixture view differs: " + key)
        return len(expected["field_types"]) + len(expected["keeper_types"]) + len(expected["corner"]) + 1
    require(actual.get("values") == expected["values"], "Original/native helper scalar differs")
    return len(expected["values"])


def checked_files(base, entries):
    result = set()
    for name, digest in entries.items():
        path = (base / name).resolve(strict=True)
        require(path.is_relative_to(base) and sha(path) == digest, "Retained original artifact binding differs")
        result.add(path)
    return result


REQUIRED = {
    "engine/tests/classic_fixture_original_driver.cpp",
    "engine/include/captain/classic_fixture_content.hpp", "engine/src/classic_fixture_content.cpp",
    "engine/include/captain/classic_fixture_catalog.hpp", "engine/src/classic_fixture_catalog.cpp",
    "engine/include/captain/classic_fixture_restart_content.hpp",
    "engine/include/captain/shot_content.hpp", "engine/src/shot_content.cpp",
    "engine/include/captain/ai_action_candidate.hpp", "engine/src/ai_action_candidate.cpp",
    "engine/include/captain/classic_roster_setup.hpp", "engine/src/classic_roster_setup.cpp",
    "engine/include/captain/field_player_profile.hpp", "engine/src/field_player_profile.cpp",
}


def binding(args):
    if args.binding is None:
        require(not args.run, "Native run requires an explicit matching fixture build binding")
        return set(), None
    data = json.loads(args.binding.read_text(encoding="utf-8-sig"))
    require(data.get("format") == "classic-fixture-driver-binding-v1", "Wrong fixture build binding")
    require(args.executable and sha(args.executable) == data["driver_sha256"], "Wrong bound fixture executable")
    core = Path(data["core"]).resolve(strict=True)
    require(sha(core) == data["core_sha256"], "Fixture core binding differs")
    require(REQUIRED <= set(data["source_hashes"]), "Fixture build binding omits an owning source/header")
    sources = set()
    for name, digest in data["source_hashes"].items():
        path = (ROOT / name).resolve(strict=True)
        require(not Path(name).is_absolute() and path.is_relative_to(ROOT) and sha(path) == digest, "Fixture source/header changed")
        sources.add(path)
    return sources | {args.binding, core, args.executable}, data


def validate_team4_role_rows(observations, primary):
    require(type(observations) is list and len(observations) == 16, "Direct keeper authority needs both teams/all8 samples")
    seen = set()
    for row in observations:
        team, first = row.get("team"), row.get("first")
        require(team in (3, 4) and type(first) is int and first in range(8) and (team, first) not in seen, "Direct keeper role partition differs")
        seen.add((team, first))
        before, after = bytes.fromhex(row.get("before_hex", "")), bytes.fromhex(row.get("after_hex", ""))
        require(len(before) == len(after) == 2048, "Direct keeper proof lacks original RAM")
        record = row.get("gk_actual_record")
        require(record == list(before[0x384:0x388]) and record[0] == 0 and not (record[1] & 128) and before[0x2b] == team and before[0xe2] == first, "Direct keeper actor/type/flags/RNG owner differs")
        points = row.get("points")
        require(type(points) is list, "Direct keeper proof has no owning checkpoints")
        def point(name):
            matches = [x for x in points if x.get("pc") == name]
            require(len(matches) == 1, "Missing or duplicated direct keeper owning checkpoint")
            return matches[0]
        caller, selected, result = point("26:870B"), point("28:863F"), point("26:8710")
        require(points.index(caller) < points.index(selected) < points.index(result), "Direct keeper caller order differs")
        for value in (caller, selected):
            require([value.get(k) for k in ("A", "route", "count", "prefix0", "defender", "E2")] == [11, 3, 1, 11, 11, first], "Original direct keeper caller did not establish selector2 role")
        require([result.get(k) for k in ("route", "count", "prefix0", "defender", "E2")] == [3, 1, 11, 11, first] and result.get("action") in (5, 6) and result.get("subtype") == 0, "Direct keeper final action/subtype role differs")
        require([after[a] for a in (0x621, 0x600, 0x601, 0x442, 0x43d, 0x43e)] == [3, 1, 11, 11, result["action"], 0], "Direct keeper endpoint metadata differs from stored RAM")
        source = primary.get((team, first))
        require(source is not None and source["record"][0] == 0 and not (source["record"][1] & 128) and
                [source["action"], source["subtype"]] == [result["action"], result["subtype"]], "Direct owning role does not match the retained primary numeric query")
    require(seen == {(team, first) for team in (3, 4) for first in range(8)}, "Direct keeper role grid is incomplete")


def load_team4_role_proof(args, rows):
    if not args.admit_team4_direct:
        require(args.team4_role_proof is None, "Unused Team4 proof requires explicit opt-in")
        return set(), None
    require(args.team4_role_proof is not None, "Team4 admission requires owning86F6 proof")
    directory = args.team4_role_proof
    authority_path = directory / "verification.json"
    authority = json.loads(authority_path.read_text())
    require(authority.get("passed") is True and authority.get("controlled_direct_keeper_callers") == 16, "Direct keeper authority is incomplete")
    files = {authority_path, directory / "observations.json"}
    for name, digest in authority["source_hashes"].items():
        require(sha(name) == digest, "Direct keeper original source binding changed")
        files.add(Path(name))
    primary = {(x["stage"] + 3, x["E2"]): x for x in rows if x["operation"] == "keeper-ai-choice" and x["route"] == 3}
    observations = json.loads((directory / "observations.json").read_text())
    validate_team4_role_rows(observations, primary)
    counts = {}
    for row in observations:
        result = next(x for x in row["points"] if x["pc"] == "26:8710")
        key = str((row["team"], result["action"]))
        counts[key] = counts.get(key, 0) + 1
    require(counts == authority["actions_by_team"], "Direct keeper action aggregate differs")
    return files, {"authority": str(authority_path), "authority_sha256": sha(authority_path), "controlled_original_role_calls": 16,
                   "additional_native_numeric_admissions": 8, "new_original_cpu_executions_here": 0,
                   "consumed_join": "team,type0,unflagged,route3,E2; level/alternate ignored by this unflagged selector"}


def prepare(args, out):
    ref = args.reference_dir
    proof = json.loads((ref / "profile-ai-verification.json").read_text())
    require(proof.get("passed") is True and sha(ref / "profile-audit.py") == proof["source_sha256"], "Profile original source binding differs")
    baseproof = json.loads((ref / "verification.json").read_text())
    require(baseproof.get("passed") is True, "Constructor authority is incomplete")
    # The historical constructor receipt also binds the then-exporter version.
    # It is not executed/imported here; newer W exporter work is not falsely
    # advertised as a re-execution of that old source closure.
    files = checked_files(ref, baseproof["files"])
    files.update({ref / "verification.json", ref / "profile-ai-verification.json", ref / "profile-ai-observations.json", ref / "profile-audit.py", ref / "oracle.py"})
    sources = baseproof["source_hashes"]
    require(sha(ref / "oracle.py") == sources[str(ref / "oracle.py")], "Constructor original script changed")
    historical_drift = [name for name, digest in sources.items() if not Path(name).is_file() or sha(name) != digest]
    cp = args.corner_proof_dir
    cornerproof = json.loads((cp / "verification.json").read_text())
    require(cornerproof.get("passed") is True and cornerproof.get("pool_bytes") == 512, "Corner original authority is incomplete")
    poolfile = cp / "corner-ai-pools512.bin"
    pool = poolfile.read_bytes()
    require(len(pool) == 512 and sha(poolfile) == cornerproof["pool_sha256"], "Corner pool is not bound to original proof")
    files.update(checked_files(cp, cornerproof["files"]))
    for name, digest in cornerproof["source_hashes"].items():
        require(sha(name) == digest, "Owning corner original source changed")
        files.add(Path(name))
    files.update({cp / "verification.json", cp / "extraction-verification.json", poolfile})
    extraction = json.loads((cp / "extraction-verification.json").read_text())
    require(extraction.get("passed") is True and extraction.get("sha256") == sha(poolfile), "Corner extraction binding differs")
    numeric = json.loads((ref / "numeric-setup-observations.json").read_text())
    setups = {stage: bytes.fromhex(next(x for x in numeric if x["stage"] == stage and x["initial_mode446"] == 0)["after_team_hex"]) for stage in (0, 1)}
    require(all(len(x) == 2048 for x in setups.values()), "Invalid original constructor RAM size")
    catalog = json.loads((ref / "catalog-data-private.json").read_text())
    records = {x["stage"]: x for x in catalog["entries"]}
    rows = json.loads((ref / "profile-ai-observations.json").read_text())
    counts = {name: sum(x["operation"] == name for x in rows) for name in ("profile-maximum", "field-ai-candidate", "keeper-ai-choice")}
    require(len(rows) == proof["controlled_original_queries"] == 406 and list(counts.values()) == [22, 320, 64], "Original helper partition differs")
    role_files, role_proof = load_team4_role_proof(args, rows)
    files.update(role_files)
    commands, expected = [], []
    for stage in (0, 1):
        record = records[stage]["team_record"]
        require(records[stage]["team2b"] == stage + 3 and setups[stage][0x2b] == stage + 3, "Selected original constructor team differs")
        commands.append("view " + str(stage))
        expected.append({"op": "view", "stage": stage, "selected_stage": stage, "field_types": record, "keeper_types": record,
                         "keeper_team": records[stage]["team2b"], "corner": corner_values(record, pool)})
    rejected = 0
    for row in rows:
        validate_query(row, setups)
        player = [row["stage"], row["id"], *row["record"]]
        if row["operation"] == "profile-maximum":
            command = "maximum " + " ".join(map(str, player))
            result = {"op": "maximum", "values": [row["effective_type"], row["profile_id"], row["maximum_stamina"]]}
        elif row["operation"] == "field-ai-candidate":
            command = "field " + " ".join(map(str, player + [row["x"], row["y"], row["E2"]]))
            result = {"op": "field", "values": [row["category"], row["row"], row["candidate"]]}
        else:
            command = "keeper " + " ".join(map(str, player + [row["route"], row["E2"]]))
            result = {"op": "keeper", "unsupported": keeper_rejected(row, args.admit_team4_direct), "values": [row["action"], row["subtype"]]}
            rejected += result["unsupported"]
        commands.append(command)
        expected.append(result)
    expected_rejections = 1 if args.admit_team4_direct else 9
    require(rejected == expected_rejections, "Selected keeper-role version differs from its declared boundary")
    for stage in (34, 255):
        commands.append("guard " + str(stage))
        expected.append({"op": "guard", "stage": stage})
    (out / "commands.txt").write_text("\n".join(commands) + "\n", encoding="ascii")
    (out / "expected.json").write_text(json.dumps(expected, indent=2) + "\n")
    bound_files, build = binding(args)
    files.update(bound_files | {Path(__file__).resolve(), ROOT / "engine/tests/classic_fixture_original_driver.cpp", out / "commands.txt", out / "expected.json"})
    if args.pack:
        files.add(args.pack)
    manifest = {"format": "classic-fixture-views-retarget-v2" if args.admit_team4_direct else "classic-fixture-views-retarget-v1", "status": "prepared", "keeper_role_contract": "Team4-direct-v2" if args.admit_team4_direct else "Team3-generic-route3-only-v1",
                "team4_direct_role_proof": role_proof,
                "source_queries": counts, "controlled_original_queries": 406, "expected_keeper_api_rejections": expected_rejections,
                "expected_keeper_scalar_comparisons": 64 - expected_rejections, "constructor_view_queries": 2, "negative_stage_queries": 2,
                "historical_constructor_source_drift_not_reexecuted": historical_drift, "build_binding": build,
                "files": {str(path.resolve()): sha(path) for path in sorted(files)}, "new_original_cpu_executions": 0,
                "scope": "22max/profile,320fieldAI,versioned64keeper partition,2atomicselectedviews. Explicit Team4 opt-in reuses8 original scalar expectations after owning-role proof; no values are replaced. No menu/energy/flight/fullmatch/savecodec claim.512pool view is not64selector9 caller comparisons."}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return manifest, expected


def run(args, out, manifest, expected):
    require(args.executable and args.pack, "Native execution needs explicit matching driver and complete W pack")
    binary = args.executable.read_bytes()
    if os.name == "nt":
        ctypes.windll.kernel32.SetErrorMode(0x8003)
        require(binary[:2] == b"MZ", "Expected native Windows executable")
        pe = struct.unpack_from("<I", binary, 60)[0]
        require(struct.unpack_from("<Q", binary, pe + 96)[0] == 8388608, "Fixture driver needs8MiB stack")
        user = ctypes.WinDLL("user32", use_last_error=True)
        user.GetThreadDesktop.restype = ctypes.c_void_p
        desktop = user.GetThreadDesktop(ctypes.windll.kernel32.GetCurrentThreadId())
        name, length = ctypes.create_unicode_buffer(256), ctypes.c_ulong()
        require(user.GetUserObjectInformationW(ctypes.c_void_p(desktop), 2, name, ctypes.sizeof(name), ctypes.byref(length)) and name.value != "Default", "Use a private isolated desktop")
    require(all(sha(path) == digest for path, digest in manifest["files"].items()), "Fixture source/input binding changed")
    driver_args = [str(args.executable), str(args.pack)]
    if args.admit_team4_direct:
        driver_args.append("--admit-team4-direct")
    result = subprocess.run(driver_args, input=(out / "commands.txt").read_text(), text=True, capture_output=True, timeout=120,
                            creationflags=0x08000000 if os.name == "nt" else 0)
    (out / "native.stdout.jsonl").write_text(result.stdout)
    (out / "native.stderr.txt").write_text(result.stderr)
    require(result.returncode == 0, "Native fixture provider/helper rejected: " + result.stderr)
    rows = [json.loads(x) for x in result.stdout.splitlines()]
    contract = dict(CONTRACT, contract="classic-fixture-views-v2") if args.admit_team4_direct else CONTRACT
    require(rows and rows.pop(0) == contract and len(rows) == len(expected), "Fixture driver protocol/count differs")
    scalar_count = view_count = reject_count = 0
    for index, (actual, wanted) in enumerate(zip(rows, expected)):
        if wanted["op"] == "guard":
            require(actual == {"op": "guard", "status": "rejected", "stage": wanted["stage"], "immutable_source": True}, "Out-of-range fixture fallback admitted")
            continue
        try:
            count = compare_row(actual, wanted)
        except ValueError as error:
            raise ValueError("Fixture query" + str(index) + ": " + str(error)) from error
        if wanted["op"] == "view":
            view_count += count
        else:
            scalar_count += count
        reject_count += bool(wanted.get("unsupported"))
    require(all(sha(path) == digest for path, digest in manifest["files"].items()), "Fixture source/data/executable changed during retarget")
    manifest.update(status="passed", source_artifact_guards_unchanged=True, native_queries=len(rows), original_numeric_scalar_comparisons=scalar_count,
                    selected_view_scalar_comparisons=view_count, keeper_api_rejections=reject_count, stateful_codec_rows=0)
    (out / "verification.json").write_text(json.dumps(manifest, indent=2) + "\n")


def self_test():
    class ContractTests(unittest.TestCase):
        def test_keeper_boundary_is_explicit(self):
            base = {"stage": 1, "route": 1, "record": [0, 0, 119, 19], "action": 4}
            self.assertTrue(keeper_rejected(base))
            for action in (5, 6):
                self.assertTrue(keeper_rejected(dict(base, route=3, action=action)))
                self.assertFalse(keeper_rejected(dict(base, stage=0, route=3, action=action)))
            self.assertFalse(keeper_rejected(dict(base, action=3)))
        def test_team4_admission_requires_the_explicit_version(self):
            row = {"stage": 1, "route": 3, "record": [0, 0, 119, 19], "action": 5}
            self.assertTrue(keeper_rejected(row))
            self.assertFalse(keeper_rejected(row, admit_team4_direct=True))
            self.assertTrue(keeper_rejected(dict(row, route=1, action=4), admit_team4_direct=True))
        def test_direct_keeper_role_proof_rejects_tampered_ownership(self):
            observations, primary = [], {}
            for team in (3, 4):
                for first in range(8):
                    action = 5 if first % 2 else 6
                    before, after = bytearray(2048), bytearray(2048)
                    before[0x2b], before[0xe2] = team, first
                    for address, value in zip((0x621, 0x600, 0x601, 0x442, 0x43d, 0x43e), (3, 1, 11, 11, action, 0)):
                        after[address] = value
                    base = {"A": 11, "route": 3, "count": 1, "prefix0": 11, "defender": 11, "E2": first}
                    points = [dict(base, pc="26:870B"), dict(base, pc="28:863F"), dict(base, pc="26:8710", action=action, subtype=0)]
                    observations.append({"team": team, "first": first, "gk_actual_record": [0, 0, 0, 0], "before_hex": before.hex(), "after_hex": after.hex(), "points": points})
                    primary[(team, first)] = {"record": [0, 0, 119, 19], "action": action, "subtype": 0}
            validate_team4_role_rows(observations, primary)
            for mutation in range(4):
                bad = json.loads(json.dumps(observations))
                if mutation == 0:
                    bad[0]["points"][1]["route"] = 1
                if mutation == 1:
                    bad[0]["points"].pop(0)
                if mutation == 2:
                    bad[0]["team"] = 5
                if mutation == 3:
                    bad[0]["gk_actual_record"] = [0, 128, 0, 0]
                with self.assertRaises(ValueError):
                    validate_team4_role_rows(bad, primary)
        def test_flag_and_alternate_bytes_have_distinct_roles(self):
            base = {"stage": 0, "route": 3, "action": 5}
            self.assertTrue(keeper_rejected(dict(base, record=[0, 128, 77, 19])))
            self.assertFalse(keeper_rejected(dict(base, record=[0, 0, 128, 19])))
        def test_actual_record_prevents_shadowed_actor(self):
            raw = bytearray(2048)
            raw[0x390:0x394] = bytes([36, 0, 119, 19])
            row = {"stage": 1, "operation": "field-ai-candidate", "id": 12, "record": [36, 0, 119, 19], "x": 80, "y": 84, "E2": 0}
            validate_query(row, {1: raw})
            with self.assertRaises(ValueError):
                validate_query(dict(row, record=[0, 0, 119, 19]), {1: raw})
        def test_corner_rows_use_separate_global_pools(self):
            pool = bytes(range(256)) * 2
            values = corner_values([0, 0, 0, 0, 0, 0, 17, 2, 3], pool)
            self.assertEqual(values, [17, 2, 3, *pool[8:12], *pool[152:160]])
            with self.assertRaises(ValueError):
                corner_values([0] * 9, pool[:-1])
        def test_api_rejection_cannot_hide_missing_provider(self):
            expected = {"op": "keeper", "unsupported": True}
            compare_row({"op": "keeper", "status": "unsupported", "reason": "Unsupported keeper AI action", "immutable_source": True}, expected)
            for bad in [{"op": "keeper", "status": "ok", "values": [4, 0], "immutable_source": True},
                        {"op": "keeper", "status": "unsupported", "reason": "Missing keeper team profile", "immutable_source": True}]:
                with self.assertRaises(ValueError):
                    compare_row(bad, expected)
        def test_bound_reference_tamper_rejects(self):
            with tempfile.TemporaryDirectory() as folder:
                base = Path(folder).resolve()
                path = base / "synthetic.json"
                path.write_text("reference")
                entries = {path.name: sha(path)}
                checked_files(base, entries)
                path.write_text("changed")
                with self.assertRaises(ValueError):
                    checked_files(base, entries)
    return unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(ContractTests)).wasSuccessful()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    for name in ("reference-dir", "corner-proof-dir", "team4-role-proof", "pack", "executable", "binding", "output-dir"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--prepare-only", action="store_true")
    parser.add_argument("--run", action="store_true")
    parser.add_argument("--admit-team4-direct", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return 0 if self_test() else 1
    require(args.prepare_only != args.run and args.reference_dir and args.corner_proof_dir and args.output_dir, "Choose explicit prepare/run and private source/output paths")
    for key in ("reference_dir", "corner_proof_dir", "team4_role_proof", "pack", "executable", "binding"):
        value = getattr(args, key)
        if value:
            value = value.resolve(strict=True)
            require(key in ("executable", "binding") or not value.is_relative_to(ROOT), "Original input must stay outside checkout")
            setattr(args, key, value)
    out = args.output_dir.resolve()
    require(not out.is_relative_to(ROOT), "Fixture observations/results must stay private")
    out.mkdir(parents=True, exist_ok=False)
    manifest = None
    try:
        manifest, expected = prepare(args, out)
        if args.run:
            run(args, out, manifest, expected)
        print(out / "manifest.json")
        return 0
    except Exception as error:
        (out / "failure.json").write_text(json.dumps({"status": "failed", "error": str(error), "new_original_cpu_executions": 0,
            "guarded_inputs_unchanged": all(sha(path) == digest for path, digest in manifest["files"].items()) if manifest else None}, indent=2) + "\n")
        raise


if __name__ == "__main__":
    raise SystemExit(main())
