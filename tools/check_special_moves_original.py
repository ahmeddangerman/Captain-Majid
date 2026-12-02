#!/usr/bin/env python3
"""Compare the declared original special catalog and raw chooser helper scopes.

Every selected original row is accounted for. Mechanical keeper helper calls on
field-pointer groups are retained as diagnostics and checked for strict native
namespace rejection, not fabricated scalar matches. The primary helper driver
is pure. The separate field-menus scope executes real caller prefixes and
continues both decoded saves; two unchanged velocity columns are references.
Story-shot and human-defense additionally trace actual event/goal or defensive menu callers through retained native runtime checkpoints. These scopes do not establish live presentation or a complete playable match.
All ROM-derived data, commands and detailed logs must remain private.
--keeper-action3 adds a separately counted nonmatching-action helper proof;
it does not relabel the original61442 primary scope.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import time

import observe_special_moves_original as original
from reference_identity import PAYLOAD_SHA256


PRIVATE = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
HELPER_SECTIONS = ("catalog", "predicates", "keeper", "chooser")
SECTIONS = (*HELPER_SECTIONS, "field-menus", "field-execution", "story-shot", "human-defense", "opponent-area")
FULL_COUNTS = {"catalog": 4956, "predicates": 54272, "keeper": 708, "chooser": 1506}
SMOKE_TYPES = (0, 1, 17, 23, 24, 26, 28, 32, 34, 48, 70, 82, 86, 116)
SOURCE_NAMES = (Path(__file__).name, "observe_special_moves_original.py",
                "trace_field_script.py", "reference_cartridge.py", "reference_identity.py",
                "check_boundary_restart_original.py", "check_post_restart_control_original.py",
                "check_general_pass_original.py", "check_field_encounter_original.py",
                "check_opponent_area_shot_session_original.py")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def source_hashes():
    return {name: digest(Path(__file__).with_name(name)) for name in SOURCE_NAMES}


def query_for(row, base):
    mode, route, story, flag448, flag449 = row.get("context", (0, 0, 3, 0, 0))
    raw = original.raw_fixture(base, row["side"], row["type"], row.get("variant", 0),
                               mode=mode, route=route, story=story,
                               flag448=flag448, flag449=flag449,
                               partners=row.get("partners", ()))
    return [row["type"], row["action"], row.get("variant", 0), mode, route,
            story, flag448, flag449] + [raw[0x300 + 12 * ident] for ident in range(1, 11)]


def catalog_line(options):
    return " ".join(map(str, [len(options), *options]))


class ComparisonPlan:
    def __init__(self, output, base, tables):
        self.output, self.base, self.tables = output, base, tables
        self.commands, self.expected, self.labels = [], [], []
        self.coverage = Counter()
        self.original_rows = 0
        self.original_instructions = self.original_acks = 0
        self.log = (output / "original.jsonl").open("w", encoding="utf-8")
        self.ledger = (output / "accounting.jsonl").open("w", encoding="utf-8")

    def add(self, command, expected, row, kind, detail=None):
        self.commands.append(command)
        self.expected.append(expected)
        self.labels.append({"original_case": row["case"], "section": row["section"],
                            "kind": kind, "type": row["type"],
                            "action": row["action"], "detail": detail})
        self.coverage[kind] += 1

    def emit(self, section, payload):
        row = {"section": section, "case": self.original_rows, **payload}
        self.original_rows += 1
        self.original_instructions += row["instructions"]
        self.original_acks += row["cooperative_acks"]
        self.coverage[section + "-original-rows"] += 1
        start = len(self.commands)
        table, query = self.tables[row["type"]], query_for(row, self.base)
        namespace = row.get("executed_namespace", row.get("namespace", "keeper"))
        # A keeper query only reads the shared first group word for action0.
        invalid_keeper = (namespace == "keeper" and row["action"] == 0 and
                          table["slots"][0] >= 0x8000)
        if section == "chooser":
            self.add("chooser-start " + namespace + " " + " ".join(map(str, query)),
                     "0 -1", row, "chooser-initial-state")
            for index, poll in enumerate(row["polls"]):
                terminal = poll["stop"] == 0x200
                result = row["returned_raw_subtype"] if terminal else -1
                self.add(f"chooser-poll {poll['pressed']}", f"{poll['cursor']} {result}",
                         row, "chooser-poll", {"poll": index, "terminal": terminal})
            require(bool(row["polls"]) and row["polls"][-1]["stop"] == 0x200,
                    "Cached chooser sequence lacks its actual terminal poll")
        else:
            wanted = row["decoded_expected"]
            require(row["selected"] == wanted,
                    "Original helper list and recorded decoded expectation disagree")
            if invalid_keeper:
                # The original helper mechanically returns a field pointer's low
                # byte. It is not evidence that this is a valid goalkeeper role.
                self.add("catalog keeper " + " ".join(map(str, query)), "reject", row,
                         "api-namespace-rejection", {"mechanical_original_list": wanted})
                self.coverage["mechanical-keeper-field-pointer-diagnostics"] += 1
            else:
                self.add("catalog " + namespace + " " + " ".join(map(str, query)),
                         catalog_line(wanted), row, "original-catalog-list")
            if row.get("requested_namespace") == "attack" and namespace == "keeper":
                # The old original matrix explicitly substituted the keeper
                # entry rather than executing a scalar as a field-list pointer.
                self.add("catalog attack " + " ".join(map(str, query)), "reject", row,
                         "api-field-scalar-rejection")
                self.coverage["original-explicit-scalar-namespace-substitutions"] += 1
        self.log.write(json.dumps(row, separators=(",", ":")) + "\n")
        self.ledger.write(json.dumps({"case": row["case"], "section": section,
                                     "command_start": start,
                                     "command_count": len(self.commands) - start,
                                     "mechanical_only": invalid_keeper}) + "\n")
        require(len(self.commands) > start, "An original row was silently unaccounted")

    def close(self):
        self.log.close()
        self.ledger.close()
        (self.output / "commands.txt").write_text("\n".join(self.commands) + "\n")
        (self.output / "expected.json").write_text(json.dumps(self.expected) + "\n")
        (self.output / "labels.json").write_text(json.dumps(self.labels) + "\n")


def load_cache(args, plan, tables):
    cache = args.cache
    header = json.loads((cache / "observations.json").read_text())
    require(header.get("original_only") and header.get("format") ==
            "captain-special-move-original-observations-v1", "Unsupported original helper cache")
    require(header["rom_payload_sha256"] == PAYLOAD_SHA256 and
            header["ram_seed_sha256"] == digest(args.ram), "Cached original identity differs")
    for name, value in header["source_sha256"].items():
        require(digest(Path(__file__).with_name(name)) == value,
                "Cached original helper source changed: " + name)
    require(json.loads((cache / "ordered-rules-private.json").read_text()) == tables,
            "Cached rule decode differs from approved current ROM")
    require((set(args.sections) & set(HELPER_SECTIONS)) <= set(header["sections"]),
            "Cache lacks a selected helper section")
    require(not args.smoke, "A cache replay uses the complete declared cached scope; no implicit smoke")
    with (cache / "original.jsonl").open() as stream:
        for line in stream:
            row = json.loads(line)
            if row["section"] in args.sections:
                plan.emit(row["section"], row)
    return header


def native_compare(args, plan, exe=None, content=None):
    command = [str(exe or args.exe), str(content or args.rules_suffix)]
    result = subprocess.run(command, input="\n".join(plan.commands) + "\n",
                            text=True, capture_output=True, timeout=180, check=False)
    (plan.output / "native.stdout.txt").write_text(result.stdout)
    (plan.output / "native.stderr.txt").write_text(result.stderr)
    lines = [" ".join(line.split()) for line in result.stdout.splitlines()]
    require(result.returncode == 0,
            f"Native special driver exited{result.returncode}: {result.stderr[-1000:]}")
    require(len(lines) == len(plan.expected),
            f"Native row count{len(lines)} differs from expected{len(plan.expected)}")
    for index, (actual, expected) in enumerate(zip(lines, plan.expected)):
        if actual != expected:
            (plan.output / "mismatch.json").write_text(json.dumps({"command_index": index,
                "command": plan.commands[index], "label": plan.labels[index],
                "expected": expected, "actual": actual}, indent=2) + "\n")
            raise RuntimeError(f"Native special mismatch at command{index}: {actual!r} != {expected!r}")
    return len(lines)


class FieldMenuPlan:
    def __init__(self, output):
        self.output = output
        output.mkdir()
        self.commands, self.expected, self.labels, self.chains = [], [], [], []
        self.coverage = Counter()
        self.log = (output / "original.jsonl").open("w", encoding="utf-8")

    def add(self, command, trace, case, stage, kind="CPU-cut"):
        from check_general_pass_original import projected
        raw = bytes(trace.memory.ram[:2048])
        values = projected(raw) + [raw[a] for a in (0x2B, 0x448, 0x622, 0x445, 0x43E)]
        values += [original.word(raw, 0x43F), original.word(raw, 0x32)]
        require(len(values) == 234, "Field-menu projection width changed")
        self.commands.append(command)
        self.expected.append(" ".join(map(str, values)))
        label = {"case": case["label"], "stage": stage, "kind": kind,
                 "original_pc": list(trace.at())}
        self.labels.append(label)
        self.coverage[kind] += 1
        self.log.write(json.dumps({"label": label, "ram_hex": raw.hex(),
                                   "projection": values}, separators=(",", ":")) + "\n")

    def close(self):
        self.log.close()
        (self.output / "commands.txt").write_text("\n".join(self.commands) + "\n")
        (self.output / "expected.json").write_text(json.dumps(self.expected) + "\n")
        (self.output / "labels.json").write_text(json.dumps(self.labels) + "\n")
        (self.output / "chains.json").write_text(json.dumps(self.chains, indent=2) + "\n")


def original_field_menus(args, base, prg, tables):
    """Run true throw/control/field callers; never enter a fabricated menu phase."""
    from collections import deque
    import check_boundary_restart_original as boundary
    from check_post_restart_control_original import ActiveDefenseTrace, FollowupDone

    stats = original.Trace(prg, base, args.max_instructions).memory
    options = original.expected_moves(tables[1], original.raw_fixture(base, 0, 1), "attack", 0)
    require(bool(options), "Declared field actor lost its actual ground special list")
    pointer = original.word(stats, 0x9460)
    def cost(raw):
        return stats[pointer + 4 * raw + 2] | ((stats[pointer + 4 * raw + 3] & 3) << 8)
    ordinary_cost, special_cost = cost(0), cost(options[0])
    cases = [{"label": label, "choice": choice, "cancel": cancel, "guts": guts}
             for label, choice, cancel, guts in (
                 ("special", 1, False, 400), ("ordinary", 0, False, 400),
                 ("cancel", 1, True, 400),
                 ("ordinary-below", 0, False, ordinary_cost + 2),
                 ("ordinary-exact", 0, False, ordinary_cost + 3),
                 ("special-below", 1, False, special_cost + 2),
                 ("special-exact", 1, False, special_cost + 3))]
    if args.smoke:
        cases = cases[:3]
    plan = FieldMenuPlan(args.out / "field-menus")
    current = None
    old_trace, old_control, old_cases = (boundary.ThrowInputTrace,
                                        boundary.record_control_setup,
                                        boundary.throw_area_configurations)

    class MenuTrace(ActiveDefenseTrace):
        def __init__(self, program, raw):
            raw = bytearray(raw)
            raw[0x348], raw[0x34B] = 1, 0
            boundary.put_word(raw, 0x349, current["guts"])
            for ident in (12, 13):
                raw[0x303 + 12 * ident] = 32
            super().__init__(program, raw)
            self.memory.watched |= {0x2B, 0x32, 0x33, 0x43E, 0x43F, 0x440, 0x445, 0x448, 0x622}

    def control(trace, recorder, case, target=False, score=False):
        old_control(trace, recorder, case, target, score)
        memory = trace.memory
        trace.followup, trace.next_control_input = True, (1, 1)
        trace.menu_inputs = deque([(1, 1), (128, 128)])
        for _ in range(10):
            trace.advance({(31, 0xE145)}, move=True)
        trace.advance({(31, 0xE1E7)}, move=True)
        trace.advance({(31, 0xE1FA)})
        require(trace.advance({(31, 0xE4B6), (31, 0xE145)}) == (31, 0xE4B6)
                and memory[0x600] == 2, "True field caller lost its selected two-defender prefix")
        trace.next_control_input = (0, 0)
        trace.advance({(30, 0xD5E5)})
        trace.advance({(30, 0xD5E5)}, move=True)
        trace.advance({(30, 0xD67C)}, move=True)
        initial = bytes(memory.ram[:2048])
        start = len(plan.commands)
        plan.add("start attack " + initial.hex(), trace, current, "D67C", "caller-initializer")
        trace.advance({(30, 0xCFA9)})
        require(memory[0x622] == 0 and memory[0x430] > 0,
                "Actual D67C did not enter the declared nonempty raw chooser")
        plan.add("begin 6 attack 0", trace, current, "first-CFA9")
        actual_options = list(memory.ram[0x431:0x431 + memory[0x430]])
        plan.add("assert-options " + " ".join(map(str, [len(actual_options), *actual_options])),
                 trace, current, "retained-catalog", "read-only-catalog-duplicate")
        choices = [*memory.ram[0x60B:0x610], *memory.ram[0x606:0x60B]]
        plan.add("assert-choices " + " ".join(map(str, choices)), trace, current,
                 "retained-HDC", "read-only-HDC-duplicate")
        for _ in range(current["choice"]):
            memory.instruction = None
            memory[0x1C] = memory[0x1E] = 4
            trace.controller = (4, 4)
            trace.input_events.append({"pc": "30:CFA9", "held": 4, "pressed": 4})
            memory.instruction = trace.at()
            trace.cpu.step()
            trace.instructions += 1
            trace.advance({(30, 0xCFA9)})
            plan.add("poll 4", trace, current, "actual-Down")
        if current["cancel"]:
            memory.instruction = None
            memory[0x1C] = memory[0x1E] = 64
            trace.controller = (64, 64)
            trace.input_events.append({"pc": "30:CFA9", "held": 64, "pressed": 64})
            memory.instruction = trace.at()
            trace.cpu.step()
            trace.instructions += 1
            trace.advance({(30, 0xD6BC)})
            plan.add("poll 64", trace, current, "D6BC-cancel-return")
            plan.add("inspect", trace, current, "logical-cancel-consume", "logical-cancel-duplicate")
        else:
            trace.controller = (128, 128)
            trace.input_events.append({"pc": "30:CFA9", "held": 128, "pressed": 128})
            trace.advance({(30, 0xD6C1)}, move=True)
            plan.add("poll 128", trace, current, "D6C1-selected-stored")
            stop = trace.advance({(30, 0xD792), (30, 0xD73E)})
            plan.add("inspect", trace, current, "D792-accepted" if stop[1] == 0xD792 else "D73E-before61")
            if stop == (30, 0xD792):
                trace.advance({(30, 0xD70C)})
                plan.add("normalize", trace, current, "D70C-before-AI-and-energy")
        plan.chains.append({**current, "command_start": start,
                            "command_count": len(plan.commands) - start,
                            "initial_state_sha256": hashlib.sha256(initial).hexdigest(),
                            "instructions": trace.instructions,
                            "cooperative_acks": trace.acknowledgements,
                            "inputs": trace.input_events})
        recorder.finish_chain(trace, case, 0)
        raise FollowupDone()

    try:
        boundary.ThrowInputTrace, boundary.record_control_setup = MenuTrace, control
        for index, current in enumerate(cases):
            directory = plan.output / f"constructor-{index}"
            directory.mkdir()
            recorder = boundary.Recorder(directory)
            boundary.throw_area_configurations = lambda: [dict(matrix="throw-area", family="routes",
                side=0, x=52, bottom=False, nominal_area=False, variant=0, prefix=0, retained_action=1)]
            try:
                try:
                    boundary.throw_area_chains(prg, base, recorder)
                except FollowupDone:
                    pass
            finally:
                recorder.close()
        require(len(plan.chains) == len(cases), "A selected field caller was not completed")
        if not args.smoke:
            require(len(plan.commands) == 50, "Declared full field-menu operation count changed")
    finally:
        boundary.ThrowInputTrace, boundary.record_control_setup = old_trace, old_control
        boundary.throw_area_configurations = old_cases
        plan.close()
    return plan



class FieldExecutionPlan(FieldMenuPlan):
    def add(self, command, trace, case, stage, kind="CPU-cut", core=False):
        from check_general_pass_original import projected
        raw = bytes(trace.memory.ram[:2048])
        core = core or trace.at() == (31, 0xE0DF)
        values = projected(raw)
        if not core:
            values += [raw[a] for a in (0x2B, 0x448, 0x622, 0x445, 0x43E)]
            values += [original.word(raw, 0x43F), original.word(raw, 0x32)]
        self.commands.append(command)
        self.expected.append(" ".join(map(str, values)))
        label = {"case": case["label"], "stage": stage, "kind": kind,
                 "original_pc": list(trace.at()), "comparison_columns": len(values)}
        self.labels.append(label)
        self.coverage[kind] += 1
        self.coverage["projection-" + str(len(values))] += 1
        self.log.write(json.dumps({"label": label, "ram_hex": raw.hex(),
                                   "projection": values}, separators=(",", ":")) + "\n")


def original_field_execution(args, base, prg):
    """Retain genuine callers through the first field contact; initialize native at804C."""
    from collections import deque
    import check_boundary_restart_original as boundary
    from check_post_restart_control_original import FollowupTrace, FollowupDone
    cases = [{"label": label, "actor_level": attack, "defender_level": defense,
              "defender_type": kind}
             for label, attack, defense, kind in (
                 ("ordinary-result1", 0, 32, 0), ("named-result0-a", 0, 0, 28),
                 ("named-result3", 0, 32, 28), ("named-result0-b", 15, 0, 28),
                 ("named-result1", 15, 32, 28))]
    cases.append({"label": "declared-presentation-effect-hit", "actor_level": 0,
                  "defender_level": 0, "defender_type": 28, "actor_type": 41,
                  "actor_stamina": 300, "selected_subtype": 34,
                  "presentation_random_first": 128})
    # Keep the requested profile label distinct from the actual AI choice.
    # The recorded RAM and HDC rows, rather than this label, establish which
    # block/tackle/intercept action and raw special the real chooser selects.
    cases += [{"label": f"defender-profile-{kind}-level-{level}",
               "actor_level": 15, "defender_level": level, "defender_type": kind}
              for kind in (20, 48) for level in (0, 32)]
    cases += [{"label": f"defender-profile-20-stamina-400-level-{level}",
               "actor_level": 15, "defender_level": level, "defender_type": 20,
               "defender_stamina": 400}
              for level in (0, 32)]
    if args.smoke:
        cases = cases[:1]
    plan = FieldExecutionPlan(args.out / "field-execution")
    current = None
    old_trace, old_control, old_cases = (boundary.ThrowInputTrace,
                                        boundary.record_control_setup,
                                        boundary.throw_area_configurations)

    class ExecutionTrace(FollowupTrace):
        def __init__(self, program, raw):
            raw = bytearray(raw)
            raw[0x348], raw[0x34B] = current.get("actor_type", 1), current["actor_level"]
            if "actor_stamina" in current:
                boundary.put_word(raw, 0x349, current["actor_stamina"])
            # Declare every profile and nearby position before actual8CA4.
            # ActiveDefenseTrace is an ordinary-only constructor and replaces
            # these identities with type0; using it would silently lose the
            # named-defender scope while retaining misleading case labels.
            raw[0x613] = 4
            raw[0x606:0x60B] = bytes((3, 128, 3, 128, 3))
            for ident, y in ((12, 84), (13, 92)):
                record = 0x300 + 12 * ident
                raw[record], raw[record + 3] = current["defender_type"], current["defender_level"]
                boundary.put_word(raw, record + 1, current.get("defender_stamina", 100))
                boundary.put_word(raw, record + 5, 64 * 256 + 123)
                boundary.put_word(raw, record + 7, y * 256 + 234)
                raw[record + 9] = boundary.cell(64, y)
            super().__init__(program, raw)
            self.memory.watched |= {0x2B, 0x32, 0x33, 0x43E, 0x43F, 0x440, 0x445, 0x448, 0x622}
            self.result_effect_samples = []
            self.field_movement_calls = []
            owner, prior_memory = self, type(self.memory)

            class ResultEffectMemory(prior_memory):
                def __getitem__(memory, address):
                    value = super().__getitem__(address)
                    if (isinstance(address, int) and memory.instruction == (16, 0x8677)
                            and address == 0x8677 and memory.ram[0x518] == 0):
                        owner.result_effect_samples.append({
                            "pc": [16, 0x8677], "script": 0,
                            "random_first": memory.ram[0xE2],
                            "attack_effect": memory.ram[0x444],
                            "target": memory.ram[0x442]})
                    if (isinstance(address, int) and memory.instruction == (30, 0xC606)
                            and address == 0xC606):
                        owner.field_movement_calls.append({
                            "pc": [30, 0xC606], "result": memory.ram[0x612],
                            "defense": memory.ram[0x43D], "raw_subtype": memory.ram[0x43E]})
                    return value

            self.memory.__class__ = ResultEffectMemory

    def control(trace, recorder, case, target=False, score=False):
        old_control(trace, recorder, case, target, score)
        memory = trace.memory
        trace.followup, trace.next_control_input = True, (1, 1)
        trace.menu_inputs = deque([(1, 1), (128, 128)])
        for _ in range(10):
            trace.advance({(31, 0xE145)}, move=True)
        trace.advance({(31, 0xE1E7)}, move=True)
        trace.advance({(31, 0xE1FA)})
        require(trace.advance({(31, 0xE4B6), (31, 0xE145)}) == (31, 0xE4B6)
                and memory[0x600] == 2, "Execution caller lost its real selected prefix")
        trace.next_control_input = (0, 0)
        trace.advance({(30, 0xD5E5)})
        trace.advance({(30, 0xD5E5)}, move=True)
        trace.advance({(30, 0xD67C)}, move=True)
        trace.advance({(30, 0xCFA9)})
        require(memory[0x430] == 1 and memory[0x431] == current.get("selected_subtype", 3),
                "Execution caller lost its declared actual ground special list")
        memory.instruction = None
        memory[0x1C] = memory[0x1E] = 4
        trace.controller = (4, 4)
        trace.input_events.append({"pc": "30:CFA9", "held": 4, "pressed": 4})
        memory.instruction = trace.at()
        trace.cpu.step()
        trace.instructions += 1
        trace.advance({(30, 0xCFA9)})
        trace.controller = (128, 128)
        trace.input_events.append({"pc": "30:CFA9", "held": 128, "pressed": 128})
        trace.advance({(30, 0xD6C1)}, move=True)
        trace.advance({(30, 0xD792)})
        trace.advance({(26, 0x804C)})
        require(all(memory[0x300 + 12 * ident] == current["defender_type"] for ident in (12, 13)),
                "Actual pre8CA4 constructor lost a declared defender identity")
        initial = bytes(memory.ram[:2048])
        start = len(plan.commands)
        plan.add("start-execution " + initial.hex(), trace, current, "804C-after-real-AI-choices", "caller-initializer")
        random = f"{memory[0xE2]} {memory[0xE3]}"
        trace.advance({(26, 0x804F)})
        plan.add("prepare " + random, trace, current, "804F-prepared-once")
        random = f"{memory[0xE2]} {memory[0xE3]}"
        trace.advance({(26, 0x8074)})
        plan.add("prefix " + random, trace, current, "8074-prefix-initialized")
        trace.advance({(26, 0x8176)})
        plan.add("contact", trace, current, "8176-before-attack-presentation")
        trace.advance({(26, 0x8188)})
        observed = boundary.presentation_observation(memory)
        trace.advance({(26, 0x8081)})
        plan.add("attack-ack " + observed, trace, current, "8081-after-attack-variant-write")
        trace.advance({(26, 0x80C2)})
        plan.add("contact", trace, current, "80C2-after-numeric-selector7-and-raw-restore")
        random = f"{memory[0xE2]} {memory[0xE3]}"
        trace.advance({(26, 0x80D9)})
        plan.add("compare " + random, trace, current, "80D9-classified")
        trace.advance({(26, 0x8154)})
        plan.add("postcheck", trace, current, "8154-before-decimal-script0")
        if "presentation_random_first" in current:
            # Explicit controlled presentation input on the same real caller.
            # The cooperative host does not reproduce the NMI RNG producer.
            memory.instruction = None
            memory[0xE2] = current["presentation_random_first"]
            trace.input_events.append({"pc": "26:8154", "random_first": memory[0xE2],
                "scope": "declared presentation RNG dependency; NMI producer unmodeled"})
        first_effect = len(trace.result_effect_samples)
        trace.advance({(26, 0x8159)})
        effect_calls = trace.result_effect_samples[first_effect:]
        require(len(effect_calls) == 1, "Field result script0 did not consume exactly one observed8677 sample")
        observed = boundary.presentation_observation(memory)
        first_movement = len(trace.field_movement_calls)
        # Result2 hands off at8BDF. Waiting only for8074/E0DF would execute
        # jitter, field movement and possession recovery beyond this operation.
        trace.advance({(26, 0x8074), (26, 0x8BDF), (31, 0xE0DF)})
        post_result_core = len(trace.field_movement_calls) != first_movement
        plan.add("result-effect " + observed + " " + str(effect_calls[0]["random_first"]),
                 trace, current, "field-first-result-tail",
                 core=post_result_core)
        if trace.at() == (26, 0x8BDF) and memory[0x600] == 0:
            retained_count = initial[0x600]
            retained_ids = list(memory.ram[0x601:0x601 + retained_count])
            plan.add("assert-retained-prefix " + " ".join(map(str, [retained_count, *retained_ids])),
                     trace, current, "blocked-retained-physical-601-history",
                     "read-only-retained-prefix", core=post_result_core)
        plan.chains.append({**current, "command_start": start,
                            "command_count": len(plan.commands) - start,
                            "initial_state_sha256": hashlib.sha256(initial).hexdigest(),
                            "instructions": trace.instructions,
                            "cooperative_acks": trace.acknowledgements,
                            "post_result_pc": list(trace.at()),
                            "inputs": trace.input_events, "writes": memory.writes,
                            "field_result_effect_calls": effect_calls,
                            "field_result_movement_calls": trace.field_movement_calls[first_movement:]})
        recorder.finish_chain(trace, case, 0)
        raise FollowupDone()

    try:
        boundary.ThrowInputTrace, boundary.record_control_setup = ExecutionTrace, control
        for index, current in enumerate(cases):
            directory = plan.output / f"constructor-{index}"
            directory.mkdir()
            recorder = boundary.Recorder(directory)
            boundary.throw_area_configurations = lambda: [dict(matrix="throw-area", family="routes",
                side=0, x=52, bottom=False, nominal_area=False, variant=0, prefix=0, retained_action=1)]
            try:
                try:
                    boundary.throw_area_chains(prg, base, recorder)
                except FollowupDone:
                    pass
            finally:
                recorder.close()
        require(len(plan.chains) == len(cases) and
                len(plan.commands) == 9 * len(cases) + plan.coverage["read-only-retained-prefix"],
                "A declared execution caller or operation was not completed")
    finally:
        boundary.ThrowInputTrace, boundary.record_control_setup = old_trace, old_control
        boundary.throw_area_configurations = old_cases
        plan.close()
    return plan



class ScoredCallerPlan(FieldMenuPlan):
    def add(self, command, trace, case, stage, kind="CPU-cut", score=True, core=False):
        from check_general_pass_original import projected
        raw = bytes(trace.memory.ram[:2048])
        values = projected(raw)
        if not core:
            values += [raw[a] for a in (0x2B, 0x448, 0x622, 0x445, 0x43E)]
            values += [original.word(raw, 0x43F), original.word(raw, 0x32)]
        if score:
            values += [raw[a] for a in (0x28, 0x29, 0x629)]
        self.commands.append(command)
        self.expected.append(" ".join(map(str, values)))
        label = {"case": case["label"], "stage": stage, "kind": kind,
                 "original_pc": list(trace.at()), "comparison_columns": len(values)}
        self.labels.append(label)
        self.coverage[kind] += 1
        self.coverage["projection-" + str(len(values))] += 1
        self.log.write(json.dumps({"label": label, "ram_hex": raw.hex(),
                                   "projection": values}, separators=(",", ":")) + "\n")


def original_scored_callers(args, base, prg, section):
    """Run real story/home and away/human callers with declared controller consumers."""
    from collections import deque
    import check_boundary_restart_original as boundary
    from check_post_restart_control_original import FollowupTrace, FollowupDone
    cases = ([{"label": "first-use18", "kind": "story", "guts": 1000},
              {"label": "accepted17", "kind": "flag17", "guts": 1000}]
             if section == "story-shot" else
             [{"label": label, "kind": "defense", "guts": guts, "cancel": cancel}
              for label, guts, cancel in (("confirmed", 400, False),
                                          ("canceled", 400, True), ("denied61", 0, False))])
    if args.smoke:
        cases = cases[:1]
    plan = ScoredCallerPlan(args.out / section)
    current = None
    old_trace, old_control, old_area, old_cases = (boundary.ThrowInputTrace,
        boundary.record_control_setup, boundary.record_area_and_control,
        boundary.throw_area_configurations)

    class CallerTrace(FollowupTrace):
        def __init__(self, program, raw):
            raw = bytearray(raw)
            kind = current["kind"]
            if kind == "defense":
                raw[0x390], raw[0x393] = 72, 15
                for ident in range(1, 11):
                    offset = 0x300 + 12 * ident
                    raw[offset], raw[offset + 3] = 28, 0
                    boundary.put_word(raw, offset + 1, current["guts"])
                    boundary.put_word(raw, offset + 5, 116 * 256 + 123)
                    boundary.put_word(raw, offset + 7, 84 * 256 + 234)
                    raw[offset + 9], raw[offset + 10] = boundary.cell(116, 84), 0
                raw[0x606:0x60B] = bytes((128, 3, 128, 3, 128))
            else:
                raw[0x348], raw[0x34B] = 1, 15
                boundary.put_word(raw, 0x349, current["guts"])
                if kind == "story":
                    raw[0x446], raw[0x2B], raw[0x448], raw[0x449] = 5, 33, 0, 0
                    for ident, player_type, x in ((0, 33, 60), (11, 82, 196)):
                        offset = 0x300 + 12 * ident
                        raw[offset], raw[offset + 3] = player_type, 0
                        boundary.put_word(raw, offset + 1, 400 if ident == 0 else 100)
                        raw[offset + 5:offset + 11] = bytes((0, x, 0, 124, 0, 0))
                else:
                    raw[0x449], raw[0x44A], raw[0x354], raw[0x613] = 128, 100, 26, 4
                    raw[0x606:0x60B] = bytes((3, 128, 3, 128, 3))
                    for ident, y in ((12, 84), (13, 92)):
                        offset = 0x300 + 12 * ident
                        raw[offset], raw[offset + 3] = 0, 32
                        boundary.put_word(raw, offset + 1, 100)
                        boundary.put_word(raw, offset + 5, 64 * 256 + 123)
                        boundary.put_word(raw, offset + 7, y * 256 + 234)
                        raw[offset + 9] = boundary.cell(64, y)
            super().__init__(program, raw)
            self.special_inputs = {}
            self.memory.watched |= {0x2B, 0x32, 0x33, 0x43E, 0x43F, 0x440, 0x445, 0x448, 0x622}

        def advance(self, targets, move=False):
            # Stop at each extra real consumer, supply declared external buttons,
            # then execute its actual instruction. No PC/phase/action injection.
            while True:
                stopped = super().advance(set(targets) | set(self.special_inputs), move)
                if stopped in targets:
                    return stopped
                queue = self.special_inputs[stopped]
                require(bool(queue), "Missing declared special caller controller observation")
                held, pressed = queue.popleft()
                self.controller = held, pressed
                self.memory.instruction = None
                self.memory[0x1C], self.memory[0x1E] = held, pressed
                self.input_events.append({"pc": f"{stopped[0]}:{stopped[1]:04X}",
                                          "held": held, "pressed": pressed})
                self.memory.instruction = stopped
                self.cpu.step()
                self.instructions += 1
                require(self.instructions <= boundary.CHAIN_INSTRUCTION_LIMIT,
                        "Special caller exceeded its total instruction bound")
                move = False

    def add(command, trace, stage, kind="CPU-cut", core=False):
        plan.add(command, trace, current, stage, kind,
                 score=current["kind"] != "flag17", core=core)

    def choices(trace):
        raw = trace.memory.ram
        add("assert-choices " + " ".join(map(str, [*raw[0x60B:0x610], *raw[0x606:0x60B]])),
            trace, "read-only-decoded-HDC", "read-only-HDC-duplicate")

    def raw_poll(trace, pressed, target):
        memory = trace.memory
        memory.instruction = None
        memory[0x1C] = memory[0x1E] = pressed
        trace.controller = pressed, pressed
        trace.input_events.append({"pc": "30:CFA9", "held": pressed, "pressed": pressed})
        memory.instruction = trace.at()
        trace.cpu.step()
        trace.instructions += 1
        trace.advance({target})

    def finish(trace, recorder, case, start, initial):
        plan.chains.append({**current, "command_start": start,
            "command_count": len(plan.commands) - start,
            "initial_state_sha256": hashlib.sha256(initial).hexdigest(),
            "instructions": trace.instructions, "cooperative_acks": trace.acknowledgements,
            "inputs": trace.input_events, "writes": trace.memory.writes})
        recorder.finish_chain(trace, case, 0)
        raise FollowupDone()

    def menu_and_story(trace, recorder, case):
        memory = trace.memory
        kind = current["kind"]
        trace.advance({(30, 0xD67C)}, move=True)
        initial = bytes(memory.ram[:2048])
        start = len(plan.commands)
        add(("start-story" if kind == "story" else "start") + " attack " + initial.hex(),
            trace, "D67C", "caller-initializer")
        trace.advance({(30, 0xCFA9)})
        add("begin 6 attack 0", trace, "first-CFA9")
        expected_list = [14, 4, 18] if kind == "story" else [3, 17]
        require(list(memory.ram[0x431:0x431 + memory[0x430]]) == expected_list,
                "Story or flag17 caller lost its actual eligible list")
        for _ in range(3 if kind == "story" else 2):
            raw_poll(trace, 4, (30, 0xCFA9))
            add("poll 4", trace, "actual-Down")
        raw_poll(trace, 128, (30, 0xD6C1))
        add("poll 128", trace, "D6C1-selected-store")
        trace.advance({(30, 0xD792)})
        add("inspect", trace, "D792-no-energy-debit")
        if kind == "flag17":
            trace.advance({(30, 0xD70C)})
            require(memory[0x449] == memory[0x44A] == 0,
                    "Actual accepted17 failed its owning flag stores")
            add("normalize-shot", trace, "D70C-after17-flags")
            finish(trace, recorder, case, start, initial)
        trace.advance({(30, 0xD7B0)})
        add("normalize-shot", trace, "D7B0-after-INC448-and-mode-clear")
        add("assert-requests 1 1 70", trace, "real70-request", "read-only-request-duplicate")
        trace.advance({(30, 0xD7B5)})
        observed = boundary.presentation_observation(memory)
        trace.advance({(30, 0xD7C7)})
        add("story-prepare " + observed, trace, "D7C7-after-once8F72")
        choices(trace)
        trace.advance({(26, 0x85B7)})
        add("story-goal", trace, "85B7-direct-goal-score-XP")
        add("assert-requests 1 1 48", trace, "real48-request", "read-only-request-duplicate")
        choices(trace)
        trace.advance({(26, 0x85BC)})
        observed = boundary.presentation_observation(memory, False)
        trace.advance({(26, 0x98A7)})
        add("goal-options " + observed, trace, "98A7-real-options")
        trace.special_inputs[(26, 0x98AC)] = deque([(128, 128)])
        trace.advance({(26, 0x85BF)}, move=True)
        add("options-poll 128 128", trace, "85BF-real-A-confirm")
        for command, target in (("goal-restart", (26, 0x85DD)),
                                ("kickoff-cleanup", (30, 0xDAE9))):
            trace.advance({target})
            add(command, trace, f"{target[0]}:{target[1]:04X}")
        first = memory[0xE2]
        trace.advance({(30, 0xDB0B)})
        add("kickoff-receiver " + str(first), trace, "DB0B-current-receiver")
        trace.advance({(30, 0xDB0E)})
        add("kickoff-ball", trace, "DB0E-integer-ball-placement")
        trace.advance({(31, 0xE0DF)})
        add("kickoff-ack " + boundary.presentation_observation(memory, False), trace, "E0DF-after54")
        trace.advance({(31, 0xE145)})
        add("control", trace, "E145-control-ready")
        choices(trace)
        finish(trace, recorder, case, start, initial)

    def defense(trace, recorder, case):
        memory = trace.memory
        trace.special_inputs[(30, 0xD3AB)] = deque([(8, 8), (128, 128)])
        for _ in range(100):
            stopped = trace.advance({(31, 0xE145), (31, 0xE1E7), (31, 0xE19B), (30, 0xD3A6)}, move=True)
            if stopped == (30, 0xD3A6):
                break
            if stopped == (31, 0xE1E7):
                trace.advance({(31, 0xE1FA)})
                if trace.advance({(31, 0xE145), (30, 0xD3A6)}) == (30, 0xD3A6):
                    break
            elif stopped == (31, 0xE19B):
                if trace.advance({(31, 0xE1E7), (30, 0xD3A6)}) == (30, 0xD3A6):
                    break
        else:
            raise RuntimeError("No actual human field menu within100 declared control polls")
        trace.advance({(30, 0xD3A6)}, move=True)
        trace.advance({(30, 0xD3C7)}, move=True)
        initial = bytes(memory.ram[:2048])
        start = len(plan.commands)
        add("start-runtime defense " + initial.hex(), trace, "D3C7-before-43D-store", "caller-initializer")
        trace.advance({(30, 0xCFA9)})
        require(memory[0x43D] == 1 and memory[0x430] == 1 and memory[0x431] == 3,
                "Actual human tackle catalog lost43D or raw3")
        add("runtime-tick 0 0", trace, "CFA9-after-43D-and-442-store")
        raw_poll(trace, 4, (30, 0xCFA9))
        add("runtime-tick 4 4", trace, "actual-Down")
        if current["cancel"]:
            raw_poll(trace, 64, (30, 0xD40C))
            add("runtime-tick 64 64", trace, "D40C-canceled-return")
            add("runtime-tick 0 0", trace, "logical-cancel-consume", "logical-cancel-duplicate")
            trace.advance({(30, 0xD3A6)})
            add("runtime-tick 0 0", trace, "D3A6-cancel-redraw")
        else:
            raw_poll(trace, 128, (30, 0xD3FD))
            add("runtime-tick 128 128", trace, "D3FD-after-43E-store")
            stopped = trace.advance({(30, 0xD762), (30, 0xD769)})
            require((stopped == (30, 0xD769)) == bool(current["guts"]),
                    "Actual human field affordability branch changed")
            add("runtime-tick 0 0", trace, "D746-loader-return-or-before61")
            add("projection-core", trace, "declared-UI-scratch-boundary", "projection-mode-duplicate", core=True)
            observed = None
            if not current["guts"]:
                trace.advance({(30, 0xD767)})
                observed = boundary.presentation_observation(memory)
            trace.advance({(30, 0xD3A6)})
            add("runtime-ack " + observed if observed else "runtime-tick 0 0", trace,
                "D3A6-registration-or-post61-redraw", core=True)
            add("assert-strength-unknown", trace, "UI32-retired", "read-only-knownness-duplicate", core=True)
        finish(trace, recorder, case, start, initial)

    def control(trace, recorder, case, target=False, score=False):
        old_control(trace, recorder, case, target, score)
        trace.followup = True
        trace.next_control_input = (0, 0) if current["kind"] == "defense" else (1, 1)
        if current["kind"] == "defense":
            defense(trace, recorder, case)
        else:
            memory = trace.memory
            trace.menu_inputs = deque([(1, 1), (128, 128)])
            for _ in range(10):
                trace.advance({(31, 0xE145)}, move=True)
            trace.advance({(31, 0xE1E7)}, move=True)
            trace.advance({(31, 0xE1FA)})
            require(trace.advance({(31, 0xE4B6), (31, 0xE145)}) == (31, 0xE4B6)
                    and memory[0x600] == 2, "Accepted17 lost its real selected field prefix")
            trace.next_control_input = (0, 0)
            trace.advance({(30, 0xD5E5)})
            trace.advance({(30, 0xD5E5)}, move=True)
            menu_and_story(trace, recorder, case)

    def area(trace, recorder, case, blocked, score=False, **kwargs):
        result = old_area(trace, recorder, case, blocked, score, **kwargs)
        if current["kind"] != "story":
            return result
        require(result, "Declared story caller did not reach actual area entry")
        trace.followup = True
        trace.menu_inputs = deque([(1, 1), (128, 128)])
        trace.advance({(30, 0xD5E5)})
        trace.advance({(30, 0xD5E5)}, move=True)
        menu_and_story(trace, recorder, case)

    try:
        boundary.ThrowInputTrace = CallerTrace
        boundary.record_control_setup, boundary.record_area_and_control = control, area
        for index, current in enumerate(cases):
            kind = current["kind"]
            boundary.throw_area_configurations = lambda: [dict(matrix="throw-area", family="routes",
                side=11 if kind == "defense" else 0,
                x=124 if kind == "defense" else 196 if kind == "story" else 52,
                bottom=False, nominal_area=kind == "story", variant=2 if kind == "story" else 0,
                prefix=0, retained_action=1)]
            directory = plan.output / f"constructor-{index}"
            directory.mkdir()
            recorder = boundary.Recorder(directory)
            try:
                try:
                    boundary.throw_area_chains(prg, base, recorder)
                except FollowupDone:
                    pass
            finally:
                recorder.close()
        expected_count = (23 if args.smoke else 30) if section == "story-shot" else (8 if args.smoke else 22)
        require(len(plan.chains) == len(cases) and len(plan.commands) == expected_count,
                "A declared scored caller or runtime operation was not completed")
    finally:
        boundary.ThrowInputTrace, boundary.record_control_setup = old_trace, old_control
        boundary.record_area_and_control, boundary.throw_area_configurations = old_area, old_cases
        plan.close()
    return plan


class OpponentAreaPlan(FieldMenuPlan):
    def add(self, command, trace, case, stage, kind="CPU-cut", core=False):
        from check_general_pass_original import projected
        raw = bytes(trace.memory.ram[:2048])
        values = projected(raw)
        if not core:
            values += [raw[a] for a in (0x2B, 0x448, 0x622, 0x445, 0x43E)]
            values += [original.word(raw, 0x43F), original.word(raw, 0x32)]
        values += [raw[a] for a in (0x28, 0x29, 0x629)]
        self.commands.append(command)
        self.expected.append(" ".join(map(str, values)))
        label = {"case": case["label"], "stage": stage, "kind": kind,
                 "original_pc": list(trace.at()), "comparison_columns": len(values)}
        self.labels.append(label)
        self.coverage[kind] += 1
        self.coverage["projection-" + str(len(values))] += 1
        self.log.write(json.dumps({"label": label, "ram_hex": raw.hex(),
                                   "projection": values}, separators=(",", ":")) + "\n")


def original_opponent_area(args, base, prg):
    """True pre8CA4 away callers, with explicit two-call VM samples and tails."""
    from collections import deque
    import check_boundary_restart_original as boundary
    from check_post_restart_control_original import FollowupDone
    cases = [dict(label=f"aerial-{kind}-variant-{variant}", actor_type=kind,
                  variant=variant, level=0, clock=180, x=52)
             for kind, variant in ((17, 1), (21, 1), (32, 2))]
    cases += [dict(label=f"aerial-result-level-{level}", actor_type=17, variant=1,
                   level=level, clock=180, x=52, tail=level in (15, 32))
              for level in (8, 15, 32, 63)]
    cases += [dict(label=f"aerial-clock-{clock}", actor_type=17, variant=1,
                   level=level, clock=clock, x=52)
              for level, clock in ((15, 11), (8, 12), (15, 10))]
    cases += [dict(label=f"aerial-special-intercept-{kind}", actor_type=kind,
                   variant=variant, level=0, clock=180, x=52, defender_type=defender)
              for kind, variant, defender in ((17, 1, 48), (32, 2, 70))]
    cases.append(dict(label="aerial-interior-stale-cell", actor_type=17, variant=1,
                      level=15, clock=180, x=76, tail=True))
    if args.smoke:
        cases = [cases[0], cases[10], cases[12]]
    plan = OpponentAreaPlan(args.out / "opponent-area")
    current = None
    old_trace, old_area, old_cases = (boundary.ThrowInputTrace,
                                     boundary.record_area_and_control,
                                     boundary.throw_area_configurations)

    class AreaTrace(boundary.MenuInputTrace):
        consumers = {**boundary.MenuInputTrace.consumers,
                     0xD3AB: 0xD3A6, 0xCFA9: 0xCFA9}

        def __init__(self, program, raw):
            raw = bytearray(raw)
            boundary.put_word(raw, 0x5F7, current["clock"])
            raw[0x390], raw[0x393] = current["actor_type"], 15
            boundary.put_word(raw, 0x391, 1000)
            raw[0xE2], raw[0xE3], raw[0x448], raw[0x449] = 153, 214, 0, 0
            for ident in (1, 2):
                at = 0x300 + 12 * ident
                raw[at], raw[at + 3] = current.get("defender_type", 28), current["level"]
                if "defender_type" in current:
                    boundary.put_word(raw, at + 1, 300)
            for ident, kind, x in ((0, 33, 60), (11, 82, 196)):
                at = 0x300 + 12 * ident
                raw[at], raw[at + 3] = kind, 0
                boundary.put_word(raw, at + 1, 400)
                raw[at + 5:at + 11] = bytes((0, x, 0, 124, 0, 0))
            super().__init__(program, raw)
            direction = 2 if "defender_type" in current else 1
            self.logical_inputs[0xD2B4] = deque([(4, 4), (0, 128)] * 10)
            self.logical_inputs[0xD3A6] = deque([(direction, direction), (0, 128),
                                                (direction, direction), (0, 128), (0, 128)])
            self.logical_inputs[0xCFA9] = deque([(4, 4), (0, 128)] * 4)
            self.effect_calls = []
            self.memory.watched |= set(range(0x430, 0x44F)) | set(range(0x600, 0x629)) | {0x32, 0x33, 0x517, 0x532}
            owner, prior = self, type(self.memory)

            class AreaMemory(prior):
                def __getitem__(memory, address):
                    value = super().__getitem__(address)
                    if (isinstance(address, int) and address == 0x822C
                            and memory.instruction == (16, 0x822C)):
                        owner.effect_calls.append({"script": memory.ram[0x518],
                            "cursor": memory.ram[0x616], "random_first": memory.ram[0xE2],
                            "attacker": memory.ram[0x441], "defender": memory.ram[0x442]})
                    return value
            self.memory.__class__ = AreaMemory

        def advance(self, targets, move=False):
            # Script2 for a real special-intercept prefix exceeds the ordinary
            # 500K operation bound. Every operation and whole chain stays bounded.
            for step in range(1_500_000):
                here = self.at()
                if here in targets and (step or not move):
                    return here
                memory, cpu = self.memory, self.cpu
                require(cpu.pc >= 0x8000, f"Area caller left PRG at {here}")
                poll = self.consumers.get(cpu.pc)
                if poll in self.logical_inputs:
                    require(bool(self.logical_inputs[poll]), f"Missing real area input at {poll:04X}")
                    self.controller = self.logical_inputs[poll].popleft()
                    memory.instruction = None
                    memory[0x1C], memory[0x1E] = self.controller
                    self.input_events.append(dict(pc=f"{here[0]}:{cpu.pc:04X}",
                        held=self.controller[0], pressed=self.controller[1], instructions=self.instructions))
                if cpu.pc == 0xCAAE:
                    memory.instruction = None
                    memory[0x1B] |= 128
                    memory[0x515] = 0
                    memory[0x1C], memory[0x1E] = self.controller[0], 0 if self.input_events else 128
                    if memory[0x498]:
                        memory[0x498] -= 1
                    self.acknowledgements += 1
                memory.instruction = here
                cpu.step()
                self.instructions += 1
                require(self.instructions <= 6_000_000 and self.acknowledgements <= 10_000,
                        f"Area caller exceeded total CPU/ACK bound at {here}")
            raise RuntimeError(f"Area caller exceeded operation bound at {self.at()}")

    def area(trace, recorder, case, blocked, score=False, **kwargs):
        require(old_area(trace, recorder, case, blocked, score, **kwargs),
                "Declared away caller did not enter its actual initial area")
        memory = trace.memory
        core = False
        start = len(plan.commands)

        def go(*targets, move=False):
            return trace.advance(set(targets), move=move)

        def rng():
            return f"{memory[0xE2]} {memory[0xE3]}"

        def observation():
            return " ".join(str(memory[a]) for a in (0x517, 0x532, 0x469, 0xE2, 0xE3))

        def add(command, stage, kind="CPU-cut"):
            plan.add(command, trace, current, stage, kind, core=core)

        go((26, 0x8298))
        require(memory[0x390] == current["actor_type"] and memory[0x441] == 12,
                "Original area constructor changed its declared actor identity")
        add("start-area " + bytes(memory.ram[:2048]).hex(), "actual-pre-AI8298")
        before = rng(); go((26, 0x829D)); add("choose " + before, "actual-selected829D")
        require(memory[0x43B] == 0 and memory[0x43C] >= 3,
                "Declared away profile did not genuinely choose a special shot")
        before = rng(); go((26, 0x82A0)); add("prepare " + before, "actual-once-prepared82A0")
        add("prefix", "pending-prefix-physical-duplicate", "pending-request-duplicate")
        go((26, 0x82F4)); observed = observation()
        go((26, 0x8306)); add("prefix-ack " + observed, "post-prefix8306")
        count = memory[0x600]
        require(0 < count <= 4, "Declared away prefix capacity changed")
        terminal = False
        for index in range(count):
            require(memory[0x616] == index, "Original area cursor changed unexpectedly")
            before = rng(); go((26, 0x8385)); add("compare " + before, "post-stat-compare-foul8385")
            before = rng(); stop = go((26, 0x8399), (30, 0xD214), (30, 0xDA98))
            add("clock " + before, "contact-clock")
            if stop == (30, 0xDA98):
                terminal = True
                break
            if stop == (30, 0xD214):
                go((30, 0xD21F)); observed = observation()
                go((26, 0x8399)); add("clock-ack " + observed, "actual67-contact-ACK")
            first_call = len(trace.effect_calls)
            go((26, 0x83A2))
            calls = trace.effect_calls[first_call:]
            require(len(calls) == 2 and calls[0]["script"] in (5, 6) and calls[1]["script"] == 7,
                    "Area result presentation did not execute exactly its two actual822C calls")
            add(f"result-effects {calls[0]['random_first']} {calls[1]['random_first']} " + observation(),
                "post-two-real-effects83A2")
            code = memory[0x612]
            plan.coverage[f"actual-result-{code}"] += 1
            go((26, 0x83BC) if code >= 2 else (26, 0x83C6))
            add("next", "actual-next-or-terminal")
            if code >= 2:
                terminal = True
                break
            if index + 1 < count:
                go((26, 0x8306))
        if trace.at() != (30, 0xDA98):
            if terminal:
                go((26, 0x83F5))
            else:
                before = rng(); stop = go((26, 0x83F5), (30, 0xD214), (30, 0xDA98))
                add("prefix-clock " + before, "prefix-clock")
                if stop == (30, 0xD214):
                    go((30, 0xD21F)); observed = observation()
                    go((26, 0x83F5)); add("prefix-clock-ack-post " + observed, "actual67-prefix-ACK")
            if trace.at() != (30, 0xDA98):
                before = rng(); core = True
                if terminal:
                    code = memory[0x612]
                    require(code in (2, 3), "Unmodeled actual terminal in declared area matrix")
                    go((26, 0x8BDF) if code == 2 else (30, 0xC630))
                    add(f"dispatch-post {memory[0x532]} " + before, "terminal-after-real-C606")
                    if current.get("tail"):
                        before = rng()
                        if code == 2:
                            stop = go((26, 0x8CA4))
                            inside = 48 <= memory[0x635] < 208 and 80 <= memory[0x637] < 176
                            if not inside:
                                go((26, 0x8CD2))
                                add("recovery-outside " + before, "post-CF4F-before-classification8CD2")
                            else:
                                go((26, 0x8C31)); add(f"recovery-post {memory[0x532]} " + before, "actual-recovered8C31")
                                before = rng(); go((26, 0x8B73), (26, 0x8C34)); add("area-route " + before, "actual-stale-cell-area-gate")
                        else:
                            go((31, 0xE688)); before = rng(); motion = memory[0x532]
                            go((30, 0xDE96)); add(f"deflection-post {motion} " + before, "post-task2-placementDE96")
                            before = rng(); stop = go((30, 0xDED4), (30, 0xDF1C))
                            require(stop == (30, 0xDED4), "Declared timeout fixture became a race winner")
                            add(f"race-post {memory[0x532]} " + before, "actual-timeout52-pendingDED4")
                            go((26, 0x801B)); add("timeout-ack " + observation(), "actual52-ACK801B")
                            before = rng(); go((26, 0x8C31)); add(f"recovery-post {memory[0x532]} " + before, "actual-nonjitter-recovery8C31")
                            before = rng(); go((26, 0x8C34)); add("area-route " + before, "actual-noarea44-pending")
                            go((26, 0x8C39)); add("possession-ack " + observation(), "actual44-ACK")
                            go((31, 0xE145)); add("control", "actual-E145-ready")
                else:
                    go((26, 0x840B)); add(f"dispatch-post {memory[0x532]} " + before, "actual-script8-pending")
                    go((26, 0x8410)); observed = observation()
                    go((26, 0x8433)); add("attack-ack " + observed, "actual-script8-ACK")
                    before = rng(); go((30, 0xDD0B)); add("approach " + before, "actual-before-E73E-DD0B")
        plan.chains.append({**current, "rows": len(plan.commands) - start,
            "instructions": trace.instructions, "cooperative_acks": trace.acknowledgements,
            "inputs": trace.input_events, "effect_calls": trace.effect_calls,
            "terminal_pc": list(trace.at())})
        raise FollowupDone()

    try:
        boundary.ThrowInputTrace, boundary.record_area_and_control = AreaTrace, area
        for number, current in enumerate(cases):
            boundary.throw_area_configurations = lambda: [dict(matrix="throw-area", family="routes",
                side=11, x=current["x"], bottom=False, nominal_area=True,
                variant=current["variant"], prefix=2, retained_action=1)]
            upstream = plan.output / f"upstream-{number:02d}"
            upstream.mkdir()
            recorder = boundary.Recorder(upstream)
            try:
                try:
                    boundary.throw_area_chains(prg, base, recorder)
                except FollowupDone:
                    pass
            finally:
                recorder.close()
        require(len(plan.chains) == len(cases) and len(plan.commands) == (46 if args.smoke else 191),
                "An original opponent-area chain or declared command was silently omitted")
    finally:
        boundary.ThrowInputTrace, boundary.record_area_and_control = old_trace, old_area
        boundary.throw_area_configurations = old_cases
        plan.close()
    return plan


def execute_keeper_action3(args, plan, prg, base):
    kinds = SMOKE_TYPES if args.smoke else range(original.TYPE_COUNT)
    before = (plan.original_rows, plan.original_instructions, plan.original_acks)
    for side in (0, 11):
        for kind in kinds:
            raw = original.raw_fixture(base, side, kind)
            raw[0x300 + 12 * side] = kind
            trace = original.Trace(prg, raw, args.max_instructions)
            trace.call(0x800C, a=side, x=3)
            require(trace.selected() == [], "Original keeper action3 failed to return empty")
            plan.emit("keeper-action3", {"side": side, "type": kind, "action": 3,
                "namespace": "keeper", "actor": side, "variant": 0,
                "decoded_expected": [], "gameplay_role_validity_claimed": False,
                **trace.observation()})
    return tuple(value - start for value, start in zip(
        (plan.original_rows, plan.original_instructions, plan.original_acks), before))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    for name in ("exe", "rules-suffix", "phase-exe", "execution-exe", "opponent-area-exe", "pack", "cache"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--sections", nargs="+", choices=SECTIONS, default=list(SECTIONS))
    parser.add_argument("--original-only", action="store_true")
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--keeper-action3", action="store_true",
                        help="Add separately counted actual nonmatching keeper-action3 calls")
    parser.add_argument("--max-instructions", type=int, default=30000)
    args = parser.parse_args()
    if len(args.sections) != len(set(args.sections)):
        parser.error("Select each complete section once")
    for name in ("rom", "ram", "out", "exe", "rules_suffix", "phase_exe", "execution_exe", "opponent_area_exe", "pack", "cache"):
        path = getattr(args, name)
        if path and not path.resolve().is_relative_to(PRIVATE.resolve()):
            parser.error("All data, frozen driver and output paths must remain private")
    if args.out.exists():
        parser.error("Output must be a new private directory")
    helpers_selected = bool(set(args.sections) & set(HELPER_SECTIONS)) or args.keeper_action3
    if not args.original_only and helpers_selected and (args.exe is None or args.rules_suffix is None):
        parser.error("Native comparison requires --exe and --rules-suffix")
    if not args.original_only and bool(set(args.sections) & {"field-menus", "story-shot", "human-defense"}) and (args.phase_exe is None or args.pack is None):
        parser.error("Selected field/scored caller comparison requires --phase-exe and the complete --pack")
    if not args.original_only and "field-execution" in args.sections and (args.execution_exe is None or args.pack is None):
        parser.error("Field-execution comparison requires --execution-exe and the complete --pack")
    if not args.original_only and "opponent-area" in args.sections and (args.opponent_area_exe is None or args.pack is None):
        parser.error("Opponent-area comparison requires --opponent-area-exe and the complete --pack")
    if not 1 <= args.max_instructions <= 300000:
        parser.error("Instruction bound must be1..300000")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("Expected approved original Japanese payload")
    if len(base) != 2048:
        parser.error("RAM must contain exactly2048 private bytes")
    args.out.mkdir(parents=True)
    started = time.monotonic()
    sources = source_hashes()
    inputs = {name: digest(getattr(args, name)) for name in ("rom", "ram", "exe", "rules_suffix", "phase_exe", "execution_exe", "opponent_area_exe", "pack")
              if getattr(args, name) is not None}
    cache_hashes = ({name: digest(args.cache / name) for name in
                    ("observations.json", "ordered-rules-private.json", "original.jsonl")}
                   if args.cache else {})
    tables = original.decode_tables(rom[16:262160], base, args.max_instructions)
    (args.out / "ordered-rules-private.json").write_text(json.dumps(tables, indent=2) + "\n")
    plan = ComparisonPlan(args.out, base, tables)
    cache_header = None
    extra = (0, 0, 0)
    primary_rows = primary_instructions = primary_acks = 0
    try:
        try:
            if args.cache:
                cache_header = load_cache(args, plan, tables)
            else:
                kinds = SMOKE_TYPES if args.smoke else range(original.TYPE_COUNT)
                functions = {"catalog": original.execute_catalog, "predicates": original.execute_predicates,
                             "keeper": original.execute_keeper, "chooser": original.execute_chooser}
                for section in (s for s in args.sections if s in HELPER_SECTIONS):
                    functions[section](rom[16:262160], base, tables, args.max_instructions,
                                       lambda name, row: plan.emit(name, row), plan.coverage, kinds)
                    print(f"Observed {plan.coverage[section + '-original-rows']} {section} rows", flush=True)
            primary_rows, primary_instructions, primary_acks = (
                plan.original_rows, plan.original_instructions, plan.original_acks)
            if args.keeper_action3:
                extra = execute_keeper_action3(args, plan, rom[16:262160], base)
        finally:
            plan.close()
        if not args.smoke:
            for section in (s for s in args.sections if s in HELPER_SECTIONS):
                require(plan.coverage[section + "-original-rows"] == FULL_COUNTS[section],
                        "Incomplete declared section: " + section)
            if set(HELPER_SECTIONS) <= set(args.sections):
                require(primary_rows == 61442 and
                        plan.coverage["mechanical-keeper-field-pointer-diagnostics"] == 124 and
                        plan.coverage["original-explicit-scalar-namespace-substitutions"] == 18,
                        "Full helper/namespace accounting disagrees")
            if args.keeper_action3:
                require(extra[0] == 236, "Incomplete additional keeper action3 scope")
        native_rows = 0 if args.original_only or not plan.commands else native_compare(args, plan)
        field_plan = original_field_menus(args, base, rom[16:262160], tables) if "field-menus" in args.sections else None
        field_rows = (native_compare(args, field_plan, args.phase_exe, args.pack)
                      if field_plan is not None and not args.original_only else 0)
        execution_plan = original_field_execution(args, base, rom[16:262160]) if "field-execution" in args.sections else None
        execution_rows = (native_compare(args, execution_plan, args.execution_exe, args.pack)
                          if execution_plan is not None and not args.original_only else 0)
        scored_plans = {section: original_scored_callers(args, base, rom[16:262160], section)
                        for section in ("story-shot", "human-defense") if section in args.sections}
        scored_rows = {section: (native_compare(args, selected, args.phase_exe, args.pack)
                       if not args.original_only else 0) for section, selected in scored_plans.items()}
        scored_total = sum(scored_rows.values())
        opponent_plan = original_opponent_area(args, base, rom[16:262160]) if "opponent-area" in args.sections else None
        opponent_rows = (native_compare(args, opponent_plan, args.opponent_area_exe, args.pack)
                         if opponent_plan is not None and not args.original_only else 0)
        require(source_hashes() == sources, "Verifier/helper source changed during run")
        require(all(digest(getattr(args, name)) == value for name, value in inputs.items()),
                "An original/content/driver input changed during run")
        require(all(digest(args.cache / name) == value for name, value in cache_hashes.items()),
                "A cached original input changed during run")
        report = {"original_only": args.original_only, "native_comparison_performed": not args.original_only,
                  "sections": args.sections, "full_declared_helper_scope": not args.smoke and set(HELPER_SECTIONS) <= set(args.sections),
                  "original_rows_accounted": plan.original_rows,
                  "primary_helper_rows": primary_rows,
                  "additional_keeper_action3_rows": extra[0],
                  "planned_native_commands": len(plan.commands), "native_commands": native_rows,
                  "original_helper_sequences_executed_this_run": extra[0] + (0 if args.cache else primary_rows),
                  "cached_original_helper_sequences": primary_rows if args.cache else 0,
                  "original_instructions_executed_this_run": extra[1] + (0 if args.cache else primary_instructions),
                  "cooperative_acks_executed_this_run": extra[2] + (0 if args.cache else primary_acks),
                  "coverage": dict(plan.coverage), "source_sha256": sources,
                  "input_sha256": inputs, "cache_sha256": cache_hashes,
                  "cached_original_source": str(args.cache) if args.cache else None,
                  "rom_payload_sha256": PAYLOAD_SHA256,
                  "field_menu_native_rows": field_rows,
                  "full_declared_field_menu_scope": field_plan is not None and not args.smoke,
                  "field_menu_original_cpu_chains": len(field_plan.chains) if field_plan else 0,
                  "field_menu_original_instructions": sum(c["instructions"] for c in field_plan.chains) if field_plan else 0,
                  "field_menu_cooperative_acks": sum(c["cooperative_acks"] for c in field_plan.chains) if field_plan else 0,
                  "field_menu_projection_columns": 234 if field_plan else 0,
                  "field_menu_represented_native_columns": 232 if field_plan else 0,
                  "field_menu_external_velocity_columns": [223, 224] if field_plan else [],
                  "field_menu_coverage": dict(field_plan.coverage) if field_plan else {},
                  "field_execution_native_rows": execution_rows,
                  "full_declared_field_execution_scope": execution_plan is not None and not args.smoke,
                  "field_execution_original_cpu_chains": len(execution_plan.chains) if execution_plan else 0,
                  "field_execution_original_instructions": sum(c["instructions"] for c in execution_plan.chains) if execution_plan else 0,
                  "field_execution_cooperative_acks": sum(c["cooperative_acks"] for c in execution_plan.chains) if execution_plan else 0,
                  "field_execution_coverage": dict(execution_plan.coverage) if execution_plan else {},
                  "field_execution_external_velocity_columns": [223, 224] if execution_plan else [],
                  "scored_caller_sections": {section: {
                      "native_rows": scored_rows[section], "planned_rows": len(selected.commands),
                      "original_cpu_chains": len(selected.chains),
                      "original_instructions": sum(c["instructions"] for c in selected.chains),
                      "cooperative_acks": sum(c["cooperative_acks"] for c in selected.chains),
                      "coverage": dict(selected.coverage)} for section, selected in scored_plans.items()},
                  "opponent_area_native_rows": opponent_rows,
                  "full_declared_opponent_area_scope": opponent_plan is not None and not args.smoke,
                  "opponent_area_original_cpu_chains": len(opponent_plan.chains) if opponent_plan else 0,
                  "opponent_area_original_instructions": sum(c["instructions"] for c in opponent_plan.chains) if opponent_plan else 0,
                  "opponent_area_cooperative_acks": sum(c["cooperative_acks"] for c in opponent_plan.chains) if opponent_plan else 0,
                  "opponent_area_coverage": dict(opponent_plan.coverage) if opponent_plan else {},
                  "opponent_area_external_velocity_columns": [223, 224] if opponent_plan else [],
                  "session_codec_comparisons": field_rows + execution_rows + scored_total + opponent_rows,
                  "match_codec_comparisons": field_rows + execution_rows + scored_total + opponent_rows,
                  "limits": {"helper_per_advance_instructions": args.max_instructions,
                             "caller_per_advance_instructions": 500000, "caller_chain_instructions": 2000000,
                             "caller_chain_acknowledgements": 4000,
                             "chooser_cooperative_acks": 100, "native_timeout_seconds": 180,
                             "opponent_area_per_advance_instructions": 1500000,
                             "opponent_area_chain_instructions": 6000000,
                             "opponent_area_chain_acknowledgements": 10000},
                  "elapsed_seconds": round(time.monotonic() - started, 3),
                  "scope": "Primary catalog/raw chooser helpers remain pure.124 mechanical field-pointer keeper calls require API rejection, not numeric scalar matches;18 scalar namespace substitutions have separate requested-field rejection checks. Selected field-menus separately execute true throw/control/field callers through D67C/raw return/D717/D792, continuing both decoded codecs; two unchanged velocity columns remain external references. Selected field-execution separately initializes native at genuine804C and covers once-only energy/first contact/result; result3E0DF drops unrepresented32scratch to core227. Selected story-shot adds genuine area18event/directgoal and flag17normalization; human-defense adds real away-to-human chooser runtime with explicit UI32 knownness retirement. Selected opponent-area adds thirteen declared pre8CA4 away special-shot/defender/clock/tail profiles, with two independent822C observations per contact, full237 to C606 then230 and two unchanged external velocity columns. Prior eight-section reports exclude this addition; no home-area, later special-flight, live-presentation or complete-match claim."}
        (args.out / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
        print(("ORACLE ONLY" if args.original_only else "GREEN") +
              f" {plan.original_rows} original helper rows; {native_rows} helper commands; "
              f"field menus {field_rows}/{len(field_plan.commands) if field_plan else 0}; "
              f"field execution {execution_rows}/{len(execution_plan.commands) if execution_plan else 0}; "
              f"scored callers {scored_rows}; opponent area {opponent_rows}/{len(opponent_plan.commands) if opponent_plan else 0}; "
              f"decoded codecs{field_rows+execution_rows+scored_total+opponent_rows}")
        return 0
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
        (args.out / "failure.json").write_text(json.dumps({"error": str(error),
            "original_rows_accounted": plan.original_rows, "coverage": dict(plan.coverage)}, indent=2) + "\n")
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
