#!/usr/bin/env python3
"""Compare goal-foul value kernels with bounded approved-original CPU calls.

The default executes complete declared matrices:36 correlated caller chains,
every byte-pair opponent choice, and constructed attack/keeper/comparison edge
matrices. Correlated callers include12 natural804C result4 chains and24 clearly
labelled9366 caller-cut RNG observations before options/formation. Value-driver
commands are stateless; this is not session/save, live presentation or complete
match verification. All ROM/RAM/content, inputs and detailed logs stay private.

The14-column attack interface retains away energy.carry as an API placeholder.
It is masked from ROM comparison and independently required to be0. Actual CPU
carry is logged separately. Away energy cost refers to loaded cost scratch,
stamina is its observed unchanged record and weakened is the actual cleared3A;
these do not claim that the skipped8FFB energy operation ran.
"""
from __future__ import annotations

import argparse
from collections import Counter, deque
import hashlib
import itertools
import json
from pathlib import Path
import subprocess
import sys
import time

from check_boundary_restart_original import MenuInputTrace
from check_general_pass_original import cell, fixture
from check_opponent_area_shot_session_original import put_word, word
from reference_identity import PAYLOAD_SHA256


RNG_PAIRS = ((0, 0), (1, 0), (7, 255), (8, 0), (31, 248), (100, 0), (180, 0), (255, 255))
LEVELS = (0, 15, 63, 95, 96, 127, 128, 255)
PROFILES = ((1, 0, 0), (7, 127, 1), (23, 144, 1), (32, 0, 1), (34, 255, 1),
            (35, 0, 0), (35, 128, 35), (64, 128, 64), (255, 0, 0), (255, 128, 255))
RETURN_PC = 0x0200
INSTRUCTION_LIMIT = 20_000


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class ValueTrace(MenuInputTrace):
    def __init__(self, prg, raw):
        super().__init__(prg, raw)
        self.consumers = {**self.consumers, 0xd2b9: 0xd2b4}
        self.metrics = {}
        self.tapping = None
        original_step = self.cpu.step

        def step():
            self.tap()
            return original_step()

        self.cpu.step = step

    def tap(self):
        if self.tapping is None:
            return
        m, c, values = self.memory, self.cpu, self.metrics
        bank, pc = self.at()
        if bank == 28:
            if pc in (0x8050, 0x8062):
                values["effective_type"] = c.a
            elif pc == 0x80ad:
                values["profile_id"] = c.a
            elif pc == 0x81c2 and self.tapping == "attack":
                values["selector"] = c.x
            elif pc == 0x829f and self.tapping == "keeper":
                values["selector"] = c.x
            elif pc == 0x8284:
                values["index"] = c.a
        elif bank == 26:
            if pc == 0x8f7a:
                values.update(base=word(m, 0x32), effect=m[0x444], cost=word(m, 0x43f), flags=m[0x443])
            elif pc == 0x8f9a:
                owner = m[0x441]
                values.update(energy_stamina=word(m, 0x301 + 12 * owner), energy_cost=word(m, 0x43f),
                              weakened=bool(m[0x3a] & 128), actual_cpu_carry=bool(c.p & 1))
            elif pc == 0x9536:
                values["score"] = c.a

    def reset_call(self, bank, pc, a=0, x=0):
        m, c = self.memory, self.cpu
        m.instruction = None
        m.registers[6:8] = [bank, bank + 1]
        m[0x24], m[0x25] = bank, bank + 1
        m[0x23] = m[0x22] | 7
        m.select = m[0x23]
        c.pc, c.sp, c.p, c.a, c.x, c.y = pc, 0xfd, c.UNUSED, a, x, 0
        m[0x1fe], m[0x1ff] = 0xff, 0x01
        self.metrics = {}

    def finish_call(self):
        before = self.instructions
        for _ in range(INSTRUCTION_LIMIT):
            if self.cpu.pc == RETURN_PC:
                return self.instructions - before
            require(self.cpu.pc >= 0x8000 and self.cpu.pc != 0xcaae,
                    f"Pure goal-foul call reached unsupported boundary{self.at()}")
            self.memory.instruction = self.at()
            self.cpu.step()
            self.instructions += 1
        raise ValueError(f"Pure goal-foul CPU instruction limit at{self.at()}")


class Recorder:
    def __init__(self, output):
        self.output = output
        self.commands = (output / "commands.txt").open("w", encoding="ascii")
        self.expected = (output / "oracle.jsonl").open("w", encoding="ascii")
        self.correlated = (output / "correlated.jsonl").open("w", encoding="ascii")
        self.coverage = Counter()
        self.current_case = None
        self.rows = 0

    def emit(self, section, command, wanted, case, observations=None, mask=None, api_contract=None):
        self.current_case = case
        require(all(isinstance(value, int) for value in wanted), "Non-integer original output")
        compare = list(range(len(wanted))) if mask is None else mask
        item = dict(row=self.rows, section=section, command=command.split()[0], case=case,
                    expected=wanted, rom_columns=compare, api_contract=api_contract or {},
                    observations=observations or {})
        self.commands.write(command + "\n")
        self.expected.write(json.dumps(item, separators=(",", ":")) + "\n")
        self.coverage[f"{section}-rows"] += 1
        self.coverage["rom-compared-columns"] += len(compare)
        self.coverage["api-contract-columns"] += len(api_contract or {})
        self.rows += 1

    def close(self):
        self.commands.close()
        self.expected.close()
        self.correlated.close()


def attack_values(trace, side):
    m, p = trace.memory, trace.metrics
    required = ("effective_type", "profile_id", "selector", "index", "base", "effect", "cost", "flags",
                "energy_stamina", "energy_cost", "weakened", "actual_cpu_carry")
    require(all(name in p for name in required), f"Missing original attack tap: {p}")
    wanted = [p["effective_type"], p["profile_id"], p["selector"], p["index"], p["base"], p["effect"], p["cost"],
              p["energy_stamina"], p["energy_cost"], int(p["weakened"]),
              int(p["actual_cpu_carry"]) if side == 0 else 0, p["flags"], word(m, 0x61c), m[0x43c]]
    return wanted, (None if side == 0 else [index for index in range(14) if index != 10]), (
        None if side == 0 else {10: 0})


def keeper_values(trace):
    m, p = trace.memory, trace.metrics
    require(all(name in p for name in ("selector", "index")), f"Missing original keeper tap: {p}")
    return [p["selector"], p["index"], word(m, 0x32), m[0x445], word(m, 0x43f)]


def player_fields(m, ident):
    start = 0x300 + 12 * ident
    return [ident, m[start], m[start + 1], m[start + 2], m[start + 3]]


def command(name, values):
    return name + " " + " ".join(map(str, values))


def correlated_chains(prg, base, recorder):
    cases = [(side, direction, 1, 0, level, False)
             for side, direction, level in itertools.product((0, 11), (1, 2, 8), (1, 15))]
    cases += [(side, direction, first, second, 1, True)
              for side, direction, (first, second) in itertools.product(
                  (0, 11), (1, 2, 8), ((100, 0), (180, 0), (0, 248), (255, 255)))]
    for side, direction, first, second, keeper_level, caller_cut in cases:
        case = dict(side=side, direction=direction, first=first, second=second,
                    keeper_level=keeper_level, declared9366_rng_cut=caller_cut)
        recorder.current_case = case
        raw = fixture(base, 1, side, 0)
        owner, ids = side + 1, ([12, 13] if side == 0 else [1, 2])
        raw[0x441], raw[0x600] = owner, 2
        raw[0x601:0x606] = bytes(ids + [0] * 3)
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes((0, 0, 255, 255, 255)), bytes(5)
        raw[0x616], raw[0x612], raw[0x61b] = 5, 0, 1
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2], raw[0xe3] = 1, 0
        raw[0x635], raw[0x637] = (196 if side == 0 else 60), 124
        raw[0x5fe], raw[0x615] = cell(raw[0x635], raw[0x637]), 64
        put_word(raw, 0x5f7, 203)
        raw[0x300 + 12 * owner], raw[0x303 + 12 * owner] = 1, 0
        put_word(raw, 0x301 + 12 * owner, 100)
        for ident in ids:
            raw[0x300 + 12 * ident], raw[0x303 + 12 * ident] = 23, 15
            put_word(raw, 0x301 + 12 * ident, 100)
        raw[0x303 + 12 * (side ^ 11)] = keeper_level
        trace = ValueTrace(prg, raw)
        m = trace.memory
        if side == 0:
            trace.logical_inputs[0x9e7c] = deque([(0, 128)])
        trace.logical_inputs[0xd5e5 if side == 0 else 0xd2b4] = deque([(direction, direction), (0, 128)])
        points = []

        def capture(stage):
            points.append(dict(stage=stage, pc=trace.at(), a=trace.cpu.a, p=trace.cpu.p,
                               ram_hex=bytes(m.ram[:2048]).hex(), instructions=trace.instructions))

        require(trace.advance({(26, 0x9366), (26, 0x8bdf), (31, 0xe0df), (26, 0x80ea)}) == (26, 0x9366),
                "Correlated goal-foul fixture lost natural upstream result4")
        capture("natural-result4-before9366")
        if caller_cut:
            m.instruction = None
            m[0xe2], m[0xe3] = first, second
            capture("DECLARED-current-RNG-at9366-caller-cut-before-opening")
        trace.advance({(28, 0x84ff)})
        require(not trace.cpu.p & 1, "Real selector13 wrapper did not supply carry0")
        human = m[0x43b] if side == 0 else m[0x43d]
        choose_input = [side, human, m[0xe2], m[0xe3]]
        trace.advance({(26, 0x9521)})
        capture("before-attacker8F72")
        recorder.emit("correlated", command("choose", choose_input), [m[0x43b], m[0x43d]], case)
        attack_input = [side, *player_fields(m, m[0x441]), m[0x43b], m[0xe2], m[0xe3]]
        trace.tapping, trace.metrics = "attack", {}
        trace.advance({(26, 0x9524)})
        capture("after-attacker8F72")
        wanted, mask, api = attack_values(trace, side)
        recorder.emit("correlated", command("attack", attack_input), wanted, case,
                      dict(actual_cpu_carry_at8F9A=trace.metrics["actual_cpu_carry"], energy_routine_ran=side == 0), mask, api)
        keeper_input = [side, *player_fields(m, side ^ 11), m[0x43d]]
        keeper_stamina = word(m, 0x301 + 12 * (side ^ 11))
        trace.tapping, trace.metrics = "keeper", {}
        trace.advance({(26, 0x9529)})
        capture("after-selector8-keeper-stat-preparation")
        require(word(m, 0x301 + 12 * (side ^ 11)) == keeper_stamina, "Original selector8 debited keeper energy")
        recorder.emit("correlated", command("keeper", keeper_input), keeper_values(trace), case,
                      dict(keeper_stamina_unchanged=keeper_stamina))
        keeper_base = word(m, 0x32)
        keeper_record = 0x300 + 12 * (side ^ 11)
        compare_input = [word(m, 0x61c), keeper_base, side, m[0x43b], m[0x43d], m[0xe2], m[0xe3],
                         m[keeper_record + 5], m[keeper_record + 7], m[0x62b]]
        trace.tapping, trace.metrics = "compare", {}
        trace.advance({(26, 0x94ec)})
        capture("compared-and-result-stored-before-script33")
        result = [keeper_base, m[0x71], m[0x43e], trace.metrics["score"], m[0x612], int(bool(m[0x43e] & 128))]
        recorder.emit("correlated", command("compare", compare_input), result, case)
        recorder.coverage[f"correlated-result-{m[0x612]}"] += 1
        trace.advance({(26, 0x94f8)})
        capture("clock-complete94F8")
        require(word(m, 0x5f7) == 203 and m[0x5f9] == 5, "Goal-foul elapsed0/extra5 clock changed")
        trace.advance({(26, 0x85ac), (26, 0x8bdf), (26, 0x861c)})
        capture("actual-owning-result-dispatch")
        require(not any(trace.logical_inputs.values()), "Unconsumed correlated goal-foul input")
        recorder.coverage["correlated-caller-cut-chains" if caller_cut else "correlated-natural-chains"] += 1
        recorder.correlated.write(json.dumps(dict(case=case, points=points, inputs=trace.input_events,
                                                   writes=m.writes, instructions=trace.instructions)) + "\n")


def pure_matrices(prg, base, recorder, sections):
    trace = ValueTrace(prg, base)
    m = trace.memory
    if "choose" in sections:
        trace.tapping = None
        for index, (side, human, first, second) in enumerate(itertools.product((0, 11), (7, 8, 9), range(256), range(256))):
            case = dict(side=side, human=human, first=first, second=second)
            recorder.current_case = case
            trace.reset_call(28, 0x84ff)
            m[0x5fb], m[0xe2], m[0xe3], m[0x43b], m[0x43d] = side, first, second, human, human
            trace.finish_call()
            recorder.emit("choose", command("choose", [side, human, first, second]), [m[0x43b], m[0x43d]], case)
            if (index + 1) % 65536 == 0:
                print(f"Original choose {index + 1}/393216", flush=True)
    if "attack" in sections:
        for side in (0, 11):
            profiles = PROFILES + (((0, 0, 0), (0, 128, 35)) if side == 11 else ())
            ident = 1 if side == 0 else 20
            record = 0x300 + 12 * ident
            for (kind, flags, alternate), level, action, (first, second) in itertools.product(profiles, LEVELS, (7, 8, 9), RNG_PAIRS):
                values = [side, ident, kind, flags, alternate, level, action, first, second]
                case = dict(operands=values)
                recorder.current_case = case
                trace.reset_call(26, 0x8f72)
                trace.tapping = "attack"
                m[record], m[record + 1], m[record + 2], m[record + 3] = kind, flags, alternate, level
                m[0x5fb], m[0x441], m[0x43b], m[0xe2], m[0xe3] = side, ident, action, first, second
                m[0x43c] = m[0x44e] = 0
                m[0x444], m[0x43f], m[0x440], m[0x443] = 253, 254, 255, 252
                trace.finish_call()
                wanted, mask, api = attack_values(trace, side)
                recorder.emit("attack", command("attack", values), wanted, case,
                              dict(actual_cpu_carry_at8F9A=trace.metrics["actual_cpu_carry"], energy_routine_ran=side == 0), mask, api)
    if "keeper" in sections:
        for side in (0, 11):
            ident = side ^ 11
            profiles = PROFILES + (((0, 0, 0),) if ident == 11 else ())
            record = 0x300 + 12 * ident
            for (kind, flags, alternate), level, action in itertools.product(profiles, LEVELS, (7, 8, 9)):
                values = [side, ident, kind, flags, alternate, level, action]
                case = dict(operands=values)
                recorder.current_case = case
                trace.reset_call(28, 0x828f)
                trace.tapping = "keeper"
                m[record], m[record + 1], m[record + 2], m[record + 3] = kind, flags, alternate, level
                m[0x5fb], m[0x43d], m[0x43e] = side, action, 0
                m[0x445], m[0x43f], m[0x440] = 253, 254, 255
                before = word(m, record + 1)
                trace.finish_call()
                require(word(m, record + 1) == before, "Pure original keeper preparation debited stamina")
                recorder.emit("keeper", command("keeper", values), keeper_values(trace), case,
                              dict(keeper_stamina_unchanged=before))
    if "compare" in sections:
        for power, keeper, side, attack, defense, (first, second), (timer, penalty, distance) in itertools.product(
                (0, 1, 11, 64, 128, 255, 341, 342, 511, 65535), (0, 1, 8, 64, 128, 255),
                (0, 11), (7, 8, 9), (7, 8, 9), RNG_PAIRS,
                ((0, 0, 0), (37, 5, 9), (255, 255, 0), (14, 0, 255))):
            values = [power, keeper, side, attack, defense, first, second, timer, penalty, distance]
            case = dict(operands=values)
            recorder.current_case = case
            trace.reset_call(26, 0x9529)
            trace.tapping = "compare"
            m[0x5fb], m[0x43b], m[0x43d], m[0xe2], m[0xe3] = side, attack, defense, first, second
            m[0x43e], m[0x621], m[0x62b], m[0x612] = 0, 5, distance, 254
            record = 0x300 + 12 * (side ^ 11)
            m[record + 5], m[record + 7] = timer, penalty
            put_word(m, 0x32, keeper)
            put_word(m, 0x61c, power)
            trace.finish_call()
            require("score" in trace.metrics, "Original comparison missed actual9536 score")
            wanted = [word(m, 0x32), m[0x71], m[0x43e], trace.metrics["score"], m[0x612], int(bool(m[0x43e] & 128))]
            require(wanted[0] == keeper, "Goal-foul comparison unexpectedly weakened keeper base")
            recorder.emit("compare", command("compare", values), wanted, case)
            recorder.coverage[f"compare-result-{m[0x612]}"] += 1


def compare_native(args, rows):
    with (args.out / "commands.txt").open("rb") as source, (args.out / "native.stdout").open("wb") as output, (
            args.out / "native.stderr").open("wb") as errors:
        try:
            process = subprocess.run([str(args.exe), str(args.pack)], stdin=source, stdout=output, stderr=errors,
                                     timeout=args.native_timeout)
        except subprocess.TimeoutExpired as error:
            raise RuntimeError("Goal-foul native driver exceeded its timeout") from error
    actual_rows = 0
    rom_columns = api_columns = 0
    with (args.out / "oracle.jsonl").open(encoding="ascii") as expected, (args.out / "native.stdout").open(encoding="ascii") as output:
        for index, (oracle_line, actual_line) in enumerate(itertools.zip_longest(expected, output)):
            require(oracle_line is not None and actual_line is not None, f"Native goal-foul row count diverged at{index}")
            oracle = json.loads(oracle_line)
            try:
                actual = [int(value) for value in actual_line.split()]
            except ValueError as error:
                raise ValueError(f"Native goal-foul row{index} is not an integer projection") from error
            wanted = oracle["expected"]
            differences = [(column, wanted[column], actual[column]) for column in oracle["rom_columns"]
                           if column < len(actual) and wanted[column] != actual[column]]
            api_differences = [(int(column), value, actual[int(column)]) for column, value in oracle["api_contract"].items()
                               if int(column) < len(actual) and value != actual[int(column)]]
            if len(actual) != len(wanted) or differences or api_differences:
                failure = dict(row=index, oracle=oracle, actual=actual, rom_differences=differences,
                               api_contract_differences=api_differences, returncode=process.returncode)
                (args.out / "mismatch.json").write_text(json.dumps(failure, indent=2) + "\n", encoding="ascii")
                raise ValueError(f"Goal-foul row{index}/{oracle['section']} differs: ROM={differences[:5]}, "
                                 f"API={api_differences[:5]}, width={len(actual)}/{len(wanted)}")
            actual_rows += 1
            rom_columns += len(oracle["rom_columns"])
            api_columns += len(oracle["api_contract"])
    require(process.returncode == 0, f"Native goal-foul driver failed: {(args.out / 'native.stderr').read_text()[:500]}")
    require(actual_rows == rows, f"Native goal-foul rows{actual_rows} != original{rows}")
    return actual_rows, rom_columns, api_columns


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--exe", type=Path)
    parser.add_argument("--original-only", action="store_true")
    parser.add_argument("--sections", nargs="+", choices=("correlated", "choose", "attack", "keeper", "compare"),
                        default=["correlated", "choose", "attack", "keeper", "compare"])
    parser.add_argument("--native-timeout", type=int, default=180)
    args = parser.parse_args()
    if len(args.sections) != len(set(args.sections)):
        parser.error("Select each complete section only once")
    if not args.original_only and args.exe is None:
        parser.error("Native comparison requires --exe")
    private = (Path(__file__).resolve().parents[2] / "Captain-Majid-analysis").resolve()
    for name in ("rom", "ram", "pack", "exe"):
        value = getattr(args, name)
        if value is None:
            continue
        value = value.resolve()
        if not value.is_file() or (name != "exe" and not value.is_relative_to(private)):
            parser.error(f"Missing/private-path-invalid {name}")
        setattr(args, name, value)
    args.out = args.out.resolve()
    if args.out == private or not args.out.is_relative_to(private) or args.out.exists():
        parser.error("Use a fresh output directory strictly inside private Captain-Majid-analysis")
    if not 1 <= args.native_timeout <= 600:
        parser.error("Native timeout must be1..600 seconds")
    rom, raw, pack = args.rom.read_bytes(), args.ram.read_bytes(), args.pack.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("Expected the approved Japanese ROM identity")
    if len(raw) != 2048 or raw[0x22] & 64:
        parser.error("Expected private2048-byte RAM with PRG mode bit6 clear")
    if pack[:8] != b"CMJSHOTp" or pack[8:40] != bytes.fromhex(PAYLOAD_SHA256):
        parser.error("Expected an identity-bound private P goal-foul content pack")
    return args, rom, raw


def main():
    args, rom, raw = arguments()
    args.out.mkdir(parents=True)
    started = time.monotonic()
    source_names = (Path(__file__).name, "check_boundary_restart_original.py", "check_general_pass_original.py",
                    "check_field_encounter_original.py", "check_opponent_area_shot_session_original.py",
                    "trace_field_script.py", "reference_identity.py", "verify_action_strength.py")
    sources = {name: sha256(Path(__file__).with_name(name)) for name in source_names}
    inputs = {name: sha256(getattr(args, name)) for name in ("rom", "ram", "pack")}
    if args.exe is not None:
        inputs["exe"] = sha256(args.exe)
    recorder = Recorder(args.out)
    try:
        try:
            if "correlated" in args.sections:
                correlated_chains(rom[16:262160], raw, recorder)
            pure_matrices(rom[16:262160], raw, recorder, args.sections)
            counts = {"correlated": 144, "choose": 393216, "attack": 4224, "keeper": 504, "compare": 34560}
            for section in args.sections:
                require(recorder.coverage[f"{section}-rows"] == counts[section], f"Incomplete declared {section} matrix")
            if "correlated" in args.sections:
                require(recorder.coverage["correlated-natural-chains"] == 12 and
                        recorder.coverage["correlated-caller-cut-chains"] == 24 and
                        all(recorder.coverage[f"correlated-result-{code}"] for code in range(3)),
                        "Correlated natural/caller-cut/outcome coverage changed")
        finally:
            recorder.close()
        native = (0, 0, 0) if args.original_only else compare_native(args, recorder.rows)
        require(all(value == sha256(getattr(args, name)) for name, value in inputs.items()), "An input changed during verification")
        require(all(value == sha256(Path(__file__).with_name(name)) for name, value in sources.items()), "A source changed during verification")
        report = dict(original_rows=recorder.rows, native_rows=native[0], native_comparison_performed=not args.original_only,
                      rom_compared_columns=native[1], api_contract_checked_columns=native[2], sections=args.sections,
                      coverage=dict(recorder.coverage), input_sha256=inputs, verifier_source_sha256=sources,
                      rom_payload_sha256=PAYLOAD_SHA256, elapsed_seconds=round(time.monotonic() - started, 3),
                      scope=__doc__, session_or_match_codec_claim=False,
                      column_schema=dict(choose=["attack", "defense"],
                        attack=["effective_type", "profile_id", "selector", "skill_index", "base", "effect", "cost_scratch",
                                "observed_stamina", "loaded_or_consumed_cost", "weakened_3A", "energy_carry_or_masked_API_placeholder",
                                "move_flags", "power", "attack_subtype"],
                        keeper=["selector", "skill_index", "base", "effect", "cost_scratch"],
                        compare=["keeper_base", "rolled_strength", "defense_subtype", "score", "result", "critical"]))
        name = "original-verification.json" if args.original_only else "verification.json"
        (args.out / name).write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
        print(f"{'ORIGINAL ONLY' if args.original_only else 'GREEN'} {native[0] if native[0] else recorder.rows} "
              f"goal-foul value rows; sections={','.join(args.sections)}; ROM columns={native[1]}, "
              f"separate API placeholder checks={native[2]}")
    except Exception as error:
        (args.out / "failure.json").write_text(json.dumps(dict(error_type=type(error).__name__, error=str(error),
            current_case=recorder.current_case, generated_rows=recorder.rows, coverage=dict(recorder.coverage)), indent=2) + "\n")
        raise


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError, OSError) as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
