#!/usr/bin/env python3
"""Observe ordered original special-move namespaces and chooser inputs.

This is an original-only research oracle, not a native-engine comparison.
ROM-derived rules, constructed RAM, writes and results remain private. Calls
use synthetic returns; chooser frame waits use explicit cooperative ACKs.
No live NMI, audio, presentation or complete gameplay claim is made.
"""
import argparse
from collections import Counter
import hashlib
from itertools import product
import json
from pathlib import Path
import sys

from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


PRIVATE = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
TYPE_COUNT = 118
ROSTER_TYPES = {0x300 + 12 * ident for ident in range(22)}
ROSTER_STATUS = {address + 10 for address in ROSTER_TYPES}
WATCHED = {*ROSTER_TYPES, *ROSTER_STATUS, *range(0x430, 0x44F), 0x622, 0x623}
HANDLERS = {0x8CC7: "always", 0x8CCC: "mode5", 0x8CD4: "home-type",
            0x8CFA: "home28-and-type", 0x8D21: "flag449-and-type",
            0x8D2A: "story-and-route"}


def require(value, message):
    if not value:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def word(memory, address):
    return memory[address] | (memory[address + 1] << 8)


class ObservedMoves(ObservedCartridge):
    def __init__(self, prg, raw):
        super().__init__(prg, raw, None, WATCHED)
        self.roster_reads = []

    def __getitem__(self, address):
        value = super().__getitem__(address)
        if isinstance(address, int) and self.instruction is not None:
            canonical = address & 2047 if address < 0x2000 else address
            if canonical in ROSTER_TYPES or canonical in ROSTER_STATUS:
                self.roster_reads.append([*self.instruction, canonical, value])
        return value


class Trace:
    def __init__(self, prg, raw, limit):
        self.memory = ObservedMoves(prg, raw)
        # Standard bounded foreground/background scheduler setup, matching the
        # existing public CPU research helpers. It is declared host context,
        # not recovered live task/NMI state from the RAM seed.
        self.memory.ram[:0x1A] = bytes(0x1A)
        for address, value in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
                               (5, 1), (6, 0x50), (7, 28), (8, 29),
                               (0x191, 0x85), (0x192, 0xEB)):
            self.memory[address] = value
        self.memory.registers[6:8] = [28, 29]
        self.memory[0x22] = 0
        self.memory[0x24], self.memory[0x25], self.memory[0x23] = 28, 29, 7
        self.memory.select = 7
        self.cpu = MPU(memory=self.memory)
        self.limit = limit
        self.instructions = self.acks = 0

    def at(self):
        return self.memory.bank_at(self.cpu.pc), self.cpu.pc

    def entry(self, address, a=0, x=0):
        self.memory.instruction = None
        self.memory[0x1FE], self.memory[0x1FF] = 255, 1
        self.cpu.pc, self.cpu.sp = address, 0xFD
        self.cpu.a, self.cpu.x, self.cpu.y, self.cpu.p = a, x, 0, self.cpu.UNUSED

    def advance(self, targets, *, move=False, cooperative=False):
        for count in range(self.limit):
            if self.cpu.pc in targets and (count or not move):
                self.memory.instruction = None
                return self.cpu.pc
            require(self.cpu.pc >= 0x8000,
                    f"Original special trace left PRG at {self.cpu.pc:04X}")
            if cooperative and self.cpu.pc == 0xCAAE:
                self.memory.instruction = None
                self.memory[0x1B] |= 128
                self.memory[0x515] = 0
                self.memory[0x1C] = self.memory[0x1E] = 128
                if self.memory[0x498]:
                    self.memory[0x498] -= 1
                self.acks += 1
                require(self.acks <= 100, "Chooser exceeded cooperative ACK bound")
            self.memory.instruction = self.at()
            self.cpu.step()
            self.instructions += 1
        raise RuntimeError(f"Original special trace instruction bound at {self.at()}")

    def call(self, address, a=0, x=0):
        self.entry(address, a, x)
        self.advance({0x200})

    def selected(self):
        count = self.memory[0x430]
        require(count <= 10, f"Original list count exceeds observed scratch at {count}")
        return list(self.memory.ram[0x431:0x431 + count])

    def observation(self):
        return {"instructions": self.instructions, "cooperative_acks": self.acks,
                "selected": self.selected(), "writes": self.memory.writes,
                "roster_reads": self.memory.roster_reads,
                "registers": {"a": self.cpu.a, "x": self.cpu.x,
                              "y": self.cpu.y, "p": self.cpu.p}}


def raw_fixture(base, side, kind, variant=0, *, mode=0, route=0, story=3,
                flag448=0, flag449=0, partners=()):
    raw = bytearray(base)
    for ident in range(22):
        raw[0x300 + 12 * ident] = raw[0x30A + 12 * ident] = 0
    for ident, partner_type, status in partners:
        raw[0x300 + 12 * ident], raw[0x30A + 12 * ident] = partner_type, status
    actor = side + 1
    raw[0x300 + 12 * actor] = kind
    raw[0x441], raw[0x5FB] = actor, side
    raw[0x44E], raw[0x446], raw[0x621] = variant, mode, route
    raw[0x2B], raw[0x448], raw[0x449] = story, flag448, flag449
    raw[0x430:0x43B] = bytes(11)
    return raw


def decode_tables(prg, base, limit):
    memory = Trace(prg, base, limit).memory
    tables = []
    for kind in range(TYPE_COUNT):
        group = word(memory, 0x8E1B + 2 * kind)
        require(0x8000 <= group < 0xA000, f"Invalid type group for {kind}")
        slots = [word(memory, group + 2 * index) for index in range(7)]
        entry = {"type": kind, "group_address": group, "slots": slots,
                 "scalar_keeper_group": bool(0 < slots[0] < 0x8000), "rules": []}
        for index, pointer in enumerate(slots):
            if not pointer or (index == 0 and entry["scalar_keeper_group"]):
                continue
            require(0x8000 <= pointer < 0xA000,
                    f"Invalid list pointer for type {kind}, slot {index}")
            if index == 0:
                offset = 0
                for _ in range(64):
                    encoded = memory[pointer + offset]
                    if encoded & 3 == 3:
                        break
                    subtype = encoded >> 2
                    require(3 <= subtype <= 34, "Unknown owning shot dispatch subtype")
                    handler = word(memory, 0x8C87 + 2 * (subtype - 3))
                    require(handler in HANDLERS, f"Unknown shot predicate {handler:04X}")
                    extra = subtype in (8, 9, 10, 17, 19)
                    rule = {"slot": index, "subtype": subtype,
                            "variant": encoded & 3, "predicate": HANDLERS[handler],
                            "source_address": pointer + offset, "handler": handler,
                            "argument": memory[pointer + offset + 1] if extra else None}
                    entry["rules"].append(rule)
                    offset += 1 + int(extra)
                else:
                    raise RuntimeError("Shot list exceeded structural bound")
            else:
                first = memory[pointer]
                conditional = index == 3 or index >= 4
                entry["rules"].append({"slot": index,
                    "subtype": first & 127 if conditional and first & 128 else first,
                    "variant": 0 if index == 1 else None,
                    "predicate": "always" if not conditional or first & 128 else "home-type",
                    "argument": None if not conditional or first & 128 else memory[pointer + 1],
                    "source_address": pointer})
        tables.append(entry)
    return tables


def expected_moves(table, raw, namespace, action):
    if namespace == "keeper":
        scalar = table["slots"][0]
        return [scalar & 255] if action == 0 and scalar else []
    if namespace == "attack" and action != 0 and raw[0x44E]:
        # 8C06 bypasses dribble/one-two at8C0F; pass reaches8D41,
        # which independently rejects a nonzero variant at8D44.
        return []
    if namespace == "defense" and raw[0x44E] and action != 2:
        return []
    slot = action + (4 if namespace == "defense" else 0)
    home = {raw[0x300 + 12 * ident] for ident in range(1, 11)}
    result = []
    for rule in table["rules"]:
        if rule["slot"] != slot:
            continue
        if rule["variant"] is not None and rule["variant"] != raw[0x44E]:
            continue
        predicate, argument = rule["predicate"], rule["argument"]
        eligible = {
            "always": True,
            "mode5": raw[0x446] == 5,
            "home-type": argument == 255 or argument in home,
            "home28-and-type": argument == 255 or (28 in home and argument in home),
            "flag449-and-type": bool(raw[0x449] & 128) and (argument == 255 or argument in home),
            "story-and-route": raw[0x621] != 4 and (raw[0x2B] >= 33 or raw[0x448] != 0),
        }[predicate]
        if eligible:
            result.append(rule["subtype"])
    return result


def execute_catalog(prg, base, tables, limit, emit, coverage, kinds):
    for side, variant, kind, namespace in product((0, 11), range(3), kinds,
                                                  ("attack", "defense")):
        table = tables[kind]
        for action in range(4 if namespace == "attack" else 3):
            raw = raw_fixture(base, side, kind, variant)
            actor, observed_namespace = side + 1, namespace
            # This group word is a scalar, not an executable field-shot list.
            # Execute the real keeper namespace explicitly; never silently skip
            # or claim the result came from field attack slot0.
            if namespace == "attack" and action == 0 and table["scalar_keeper_group"]:
                observed_namespace, actor = "keeper", side
                raw[0x300 + 12 * actor] = kind
                coverage["catalog-explicit-scalar-namespace-cases"] += 1
            trace = Trace(prg, raw, limit)
            trace.call(0x8009 if observed_namespace == "attack" else 0x800C,
                       a=actor, x=action)
            wanted = expected_moves(table, raw, observed_namespace, action)
            require(trace.selected() == wanted,
                    f"Decoded catalog disagrees with CPU: {side}/{kind}/{namespace}/{action}/{variant}")
            emit("catalog", {"side": side, "type": kind, "action": action,
                 "variant": variant, "requested_namespace": namespace,
                 "executed_namespace": observed_namespace, "actor": actor,
                 "input_ram_sha256": hashlib.sha256(raw).hexdigest(),
                 "decoded_expected": wanted, **trace.observation()})
            coverage[f"catalog-{observed_namespace}"] += 1


def execute_predicates(prg, base, tables, limit, emit, coverage, kinds):
    contexts = [(mode, route, story, f448, f449)
                for mode, route, story, f448, f449 in product((0, 5), (0, 4),
                                                             (3, 33), (0, 1), (0, 128))]
    for table in tables:
        if table["type"] not in kinds:
            continue
        for slot in range(7):
            rules = [rule for rule in table["rules"] if rule["slot"] == slot]
            if not any(rule["predicate"] != "always" for rule in rules):
                continue
            namespace, action = ("attack", slot) if slot < 4 else ("defense", slot - 4)
            required = {rule["argument"] for rule in rules
                        if rule["argument"] not in (None, 255)}
            if any(rule["predicate"] == "home28-and-type" for rule in rules):
                required.add(28)
            placements = [()]
            for partner_type in sorted(required):
                placements += [((ident, partner_type, status),)
                               for ident, status in product((0, 9, 10, 11, 20, 21), (0, 128))]
            if len(required) > 1:
                require(len(required) <= 2, "Expand predicate matrix for more than two required types")
                first, second = sorted(required)
                placements += [((9, first, status), (10, second, status)) for status in (0, 128)]
                placements += [((20, first, status), (21, second, status)) for status in (0, 128)]
            variants = sorted({rule["variant"] for rule in rules if rule["variant"] is not None}) or [0, 1, 2]
            for side, variant, context, partners in product((0, 11), variants, contexts, placements):
                mode, route, story, f448, f449 = context
                raw = raw_fixture(base, side, table["type"], variant, mode=mode, route=route,
                                  story=story, flag448=f448, flag449=f449, partners=partners)
                trace = Trace(prg, raw, limit)
                trace.call(0x8009 if namespace == "attack" else 0x800C, a=side + 1, x=action)
                wanted = expected_moves(table, raw, namespace, action)
                require(trace.selected() == wanted,
                        f"Predicate model disagrees with original for type {table['type']}/slot {slot}")
                require(not any(row[2] in ROSTER_STATUS for row in trace.memory.roster_reads),
                        "Original predicate read status; unstunned assumption needs investigation")
                emit("predicates", {"side": side, "type": table["type"],
                     "namespace": namespace, "action": action, "variant": variant,
                     "context": context, "partners": partners, "decoded_expected": wanted,
                     **trace.observation()})
                coverage[f"predicate-{namespace}"] += 1


def execute_keeper(prg, base, tables, limit, emit, coverage, kinds):
    for side, kind, action in product((0, 11), kinds, range(3)):
        raw = raw_fixture(base, side, kind)
        raw[0x300 + 12 * side] = kind
        trace = Trace(prg, raw, limit)
        trace.call(0x800C, a=side, x=action)
        wanted = expected_moves(tables[kind], raw, "keeper", action)
        require(trace.selected() == wanted, "Keeper scalar CPU/model mismatch")
        emit("keeper", {"side": side, "type": kind, "action": action,
             "actor": side, "declared_helper_role": "keeper",
             "gameplay_role_validity_claimed": False,
             "decoded_expected": wanted, **trace.observation()})
        coverage["keeper-scalar-calls"] += 1
        if wanted and wanted[0] > 63:
            coverage["keeper-nonsubtype-field-group-controlled-cuts"] += 1


def execute_chooser(prg, base, tables, limit, emit, coverage, kinds):
    for side, variant, kind, namespace in product((0, 11), range(3), kinds,
                                                 ("attack", "defense")):
        for action in range(4 if namespace == "attack" else 3):
            if namespace == "attack" and action == 0 and tables[kind]["scalar_keeper_group"]:
                continue  # Catalog records the explicit namespace substitution.
            raw = raw_fixture(base, side, kind, variant)
            expected = expected_moves(tables[kind], raw, namespace, action)
            if not expected:
                continue  # No chooser exists for a genuinely empty special list.
            keys_cases = [[4] * cursor + [128] for cursor in range(len(expected) + 1)]
            keys_cases += [[64], [12, 192], [4] * (len(expected) + 2) + [8, 128]]
            for keys in keys_cases:
                trace = Trace(prg, raw, limit)
                trace.call(0x8009 if namespace == "attack" else 0x800C, a=side + 1, x=action)
                require(trace.selected() == expected, "Catalog changed before chooser")
                # A declared helper sequence retains the same CPU/memory. This
                # is not the full D67C caller or a defense-menu session proof.
                trace.entry(0xD77A)
                trace.advance({0xCFA9}, cooperative=True)
                cursor, polls = 0, []
                for key in keys:
                    trace.memory[0x1E] = key
                    if key & 8:
                        cursor = max(cursor - 1, 0)
                    elif key & 4:
                        cursor = min(cursor + 1, len(expected))
                    stop = trace.advance({0xCFA9, 0x200}, move=True, cooperative=True)
                    polls.append({"pressed": key, "cursor": trace.memory[0x622],
                                  "stop": stop, "original_pc": trace.at() if stop != 0x200 else None})
                    require(trace.memory[0x622] == cursor, "Chooser cursor precedence/clamp mismatch")
                    if key & 192:
                        require(stop == 0x200, "Chooser confirm/cancel did not return")
                        chosen = (expected[cursor - 1] if cursor else 0) if key & 128 else 128
                        require(trace.cpu.a == chosen, "Chooser selected raw subtype mismatch")
                        break
                    require(stop == 0xCFA9, "Chooser returned without A/B")
                else:
                    raise RuntimeError("Chooser key sequence did not terminate")
                emit("chooser", {"side": side, "type": kind, "action": action,
                     "namespace": namespace, "variant": variant, "keys": keys,
                     "polls": polls, "returned_raw_subtype": trace.cpu.a,
                     "scope": "Retained catalog -> D77A helper sequence; no affordability/debit",
                     **trace.observation()})
                coverage["chooser-helper-sequences"] += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--sections", nargs="+", choices=("catalog", "predicates", "keeper", "chooser"),
                        default=["catalog", "predicates", "keeper", "chooser"])
    parser.add_argument("--smoke", action="store_true", help="Explicit reduced type sample; never full coverage")
    parser.add_argument("--max-instructions", type=int, default=30000)
    args = parser.parse_args()
    root = PRIVATE.resolve()
    for path in (args.rom, args.ram, args.out):
        if not path.resolve().is_relative_to(root):
            parser.error("All ROM/RAM/output paths must remain under private Captain-Majid-analysis")
    if args.out.exists():
        parser.error("Output must be a new private directory")
    if not 1 <= args.max_instructions <= 300000:
        parser.error("Instruction bound must be1..300000")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("ROM does not match approved original payload")
    if len(base) != 2048:
        parser.error("RAM must be exactly2048 private bytes")
    args.out.mkdir(parents=True)
    files = [Path(__file__), Path(__file__).with_name("trace_field_script.py"),
             Path(__file__).with_name("reference_cartridge.py"),
             Path(__file__).with_name("reference_identity.py")]
    source_hashes = {path.name: digest(path) for path in files}
    coverage = Counter()
    kinds = (0, 1, 17, 23, 24, 26, 28, 32, 34, 48, 70, 82, 86, 116) if args.smoke else range(TYPE_COUNT)
    prg = rom[16:262160]
    tables = decode_tables(prg, base, args.max_instructions)
    (args.out / "ordered-rules-private.json").write_text(json.dumps(tables, indent=2) + "\n")
    rows = instructions = acks = 0
    try:
        with (args.out / "original.jsonl").open("w") as log:
            def emit(section, row):
                nonlocal rows, instructions, acks
                row = {"section": section, "case": rows, **row}
                log.write(json.dumps(row, separators=(",", ":")) + "\n")
                rows += 1
                instructions += row["instructions"]
                acks += row["cooperative_acks"]
                coverage[section + "-rows"] += 1
            functions = {"catalog": execute_catalog, "predicates": execute_predicates,
                         "keeper": execute_keeper, "chooser": execute_chooser}
            for section in args.sections:
                functions[section](prg, base, tables, args.max_instructions, emit, coverage, kinds)
                log.flush()
                print(f"Observed {coverage[section + '-rows']} {section} cases", flush=True)
        require(source_hashes == {path.name: digest(path) for path in files},
                "Oracle/helper source changed during run")
        result = {"format": "captain-special-move-original-observations-v1",
                  "original_only": True, "native_comparison_performed": False,
                  "rows": rows, "bounded_helper_sequences": rows,
                  "instructions": instructions, "cooperative_acknowledgements": acks,
                  "sections": args.sections, "full_declared_type_matrix": not args.smoke,
                  "type_count": len(kinds), "coverage": dict(coverage),
                  "rom_payload_sha256": PAYLOAD_SHA256,
                  "ram_seed_sha256": hashlib.sha256(base).hexdigest(),
                  "source_sha256": source_hashes,
                  "scalar_keeper_types": [row["type"] for row in tables if row["scalar_keeper_group"]],
                  "limits": {"per_advance_instructions": args.max_instructions,
                             "chooser_cooperative_acks": 100},
                  "scope": "Constructed helper calls and retained catalog-to-chooser helper sequences; not natural full gameplay callers or engine parity",
                  "scheduler_host_setup": "Foreground5/background1, SP50/EB85 background return, declared banks28/29; every helper call uses a synthetic0200 return and SPFD",
                  "namespace_accounting": "Scalar keeper group words are explicitly executed at the keeper entry instead of invalid field-shot pointer execution. All other empty lists are recorded by catalog; chooser sequences only exist for nonempty lists.",
                  "missing_operations": ["Full D67C caller affordability/raw-vs-normalized aerial subtype",
                                         "Continuous special contact/flight/keeper result/save codecs"]}
        (args.out / "observations.json").write_text(json.dumps(result, indent=2) + "\n")
        print(f"OBSERVED {rows} bounded original-only helper sequences; no native comparison", flush=True)
    except (OSError, RuntimeError, ValueError) as error:
        (args.out / "failure.json").write_text(json.dumps({"error": str(error), "rows": rows,
                                                       "coverage": dict(coverage)}, indent=2) + "\n")
        print(f"Original observation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
