#!/usr/bin/env python3
"""Bounded private original penalty/result/XP observations, without device emulation.

All sections are controlled original-only evidence. The penalty fixture enters
95E1 with explicitly zero tallies; this does not claim that 95E1 clears them.
The result fixture additionally executes declared software NMI callbacks at the
general scheduler's wait. That producer/cadence, graphics/audio devices and live
timing are not implemented. ROM data and every observation stay outside Git.
"""
from __future__ import annotations

import argparse
from collections import deque
import hashlib
import json
from pathlib import Path
import platform
import sys

from py65.devices.mpu6502 import MPU

from check_general_pass_original import projected
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


SECTIONS = ("order-menu", "penalty", "roster-levels", "xp-award-remap", "result-levels")
SECTION_COUNTS = {"order-menu": (3, 35), "penalty": (2, 236), "roster-levels": (9, 18),
                  "xp-award-remap": (281, 281), "result-levels": (2, 328)}
PRIVATE_ROOT = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
PK_TARGETS = {(26, address) for address in (
    0x95e1, 0x95e4, 0x95f5, 0x9602, 0x96cc, 0x981b, 0x9827, 0x9611,
    0x9623, 0x964a, 0x964f, 0x9509, 0x9521, 0x9524, 0x9529, 0x9533,
    0x9536, 0x953a, 0x9652, 0x9657, 0x96ae, 0x96bf, 0x96c4, 0x965a,
    0x965d, 0x9685, 0x968f, 0x9692, 0x96a3, 0x969b, 0x96a0,
)}
RESULT_TARGETS = (
    PK_TARGETS | {(30, a) for a in (0xcefe, 0xcf0c, 0xcf1c, 0xc400)} |
    {(2, a) for a in (0xa200, 0xa26a, 0xa855, 0xa86e, 0xa8af)} |
    {(0, a) for a in (0x8000, 0x818b, 0x81e6, 0x81f6, 0x8206, 0x820e,
                      0x822f, 0x824b, 0x8252, 0x8255, 0x80fd, 0x81ee)} |
    {(1, a) for a in (0xa006, 0xa4eb, 0xa580, 0xa583, 0xa611, 0xa628,
                      0xa63b, 0xaf79, 0xaf8a, 0xaf9e, 0xb050, 0xa59d)}
)


def require(value, message):
    if not value:
        raise ValueError(message)


def sha_bytes(value):
    return hashlib.sha256(value).hexdigest()


def sha_file(path):
    return sha_bytes(Path(path).read_bytes())


def source_hashes():
    """Bind the loaded public Python closure, including transitive helpers."""
    root = Path(__file__).resolve().parent
    paths = {Path(__file__).resolve()}
    for module in tuple(sys.modules.values()):
        filename = getattr(module, "__file__", None)
        if filename:
            path = Path(filename).resolve()
            if path.parent == root and path.suffix == ".py":
                paths.add(path)
    return {path.name: sha_file(path) for path in sorted(paths)}


def runtime_hashes():
    return {name: sha_file(Path(module.__file__))
            for name, module in sorted(tuple(sys.modules.items()))
            if (name == "py65" or name.startswith("py65.")) and getattr(module, "__file__", None)}


def word(raw, address):
    return raw[address] | raw[address + 1] << 8


def put_word(raw, address, value):
    raw[address:address + 2] = value.to_bytes(2, "little")


def player_address(ident):
    require(0 <= ident < 32, "Player ID outside owning pointer-table domain")
    return 0x300 + 12 * ident if ident < 22 else 0x408 + 4 * (ident - 22)


def named_values(items):
    names = [name for name, _ in items]
    require(len(names) == len(set(names)), "Duplicate projection column")
    return {"columns": names, "values": [value for _, value in items]}


def projections(raw, kind, pc):
    """Named schemas expose observations; core227 canonicalizes inactive IDs."""
    if kind == "award":
        return {"award-v1": named_values(
            [("stage26", raw[0x26]), ("campaign2a", raw[0x2a])] +
            [(f"physical_xp_word.{i}", word(raw, 0x454 + 2 * i)) for i in range(11)])}
    if kind == "remap":
        return {"remap-v1": named_values(
            [("new_stage26", raw[0x26])] +
            [(f"physical_xp_word.{i}", word(raw, 0x454 + 2 * i)) for i in range(11)])}
    roster = [(name, raw[address]) for name, address in (
        ("stage26", 0x26), ("campaign2a", 0x2a), ("opponent2b", 0x2b),
        ("home_shape2c", 0x2c), ("campaign_phase27", 0x27),
        ("score28", 0x28), ("score29", 0x29), ("mode446", 0x446))]
    roster += [(f"persistent_xp.{i}", word(raw, 0x454 + 2 * i)) for i in range(10)]
    ids = list(range(11)) + (list(range(22, 32)) if raw[0x26] >= 16 else [])
    for ident in ids:
        at = player_address(ident)
        roster += [(f"roster.{ident}.type", raw[at]),
                   (f"roster.{ident}.stamina", word(raw, at + 1)),
                   (f"roster.{ident}.level", raw[at + 3])]
    if pc == (1, 0xa59d):
        require(raw[0xec] <= len(ids), "Changed-player list exceeds processed roster")
        roster += [("changed_count_ec", raw[0xec])]
        roster += [(f"changed_type.{i}", raw[0x656 + i]) for i in range(raw[0xec])]
    result = {"result-roster-v1": named_values(roster)}
    if kind == "roster" or kind == "result":
        return result
    core = projected(raw)
    require(len(core) == 227, "Existing core projection contract changed")
    items = [(f"core.{i:03}", value) for i, value in enumerate(core)]
    items += [(name, raw[address]) for name, address in (
        ("stage26", 0x26), ("campaign_phase27", 0x27), ("campaign2a", 0x2a),
        ("opponent2b", 0x2b), ("home_shape2c", 0x2c), ("score28", 0x28),
        ("score29", 0x29), ("order_count430", 0x430), ("cursor624", 0x624),
        ("goals610", 0x610), ("goals611", 0x611), ("first_side619", 0x619),
        ("attack43b", 0x43b), ("defense43d", 0x43d), ("attack_subtype43c", 0x43c),
        ("defense_subtype43e", 0x43e), ("move_flags443", 0x443),
        ("defense_effect445", 0x445), ("special_cursor622", 0x622))]
    items += [(f"order431.{i}", raw[0x431 + i]) for i in range(10)]
    items += [("cost43f_word", word(raw, 0x43f))]
    result["penalty-without-ui-strength-v1"] = named_values(items)
    result["penalty-full-v1"] = named_values(items + [("strength32_word", word(raw, 0x32))])
    return result


class LifecycleMemory(ObservedCartridge):
    """Only declared output sinks; all other absent hardware inputs reject."""
    def __init__(self, prg, raw, latch_placeholder):
        super().__init__(prg, raw, None, set(range(2048)))
        self.latch_placeholder = latch_placeholder
        self.outputs, self.latch_reads, self.f3_calls = [], [], []
        self.choice_reads = []
        self.observer_writing = False
        self.controller_held = 0
        self.controller_reads = [0, 0]

    def __getitem__(self, address):
        if address == 0x2002 and self.instruction in ((30, 0xcb5c), (30, 0xcb7f)):
            self.latch_reads.append({"pc": list(self.instruction),
                                     "unobserved_placeholder": self.latch_placeholder})
            return self.latch_placeholder
        if address in (0x4016, 0x4017):
            channel = address - 0x4016
            index = self.controller_reads[channel]
            self.controller_reads[channel] += 1
            held = self.controller_held if channel == 0 else 0
            return (held >> (7 - index)) & 1 if index < 8 else 1
        if (isinstance(address, int) and self.instruction in
                ((16, 0x822c), (16, 0x8677), (16, 0x8150)) and address == self.instruction[1]):
            self.f3_calls.append({"pc": list(self.instruction), "script": self.ram[0x518],
                                  "first": self.ram[0xe2], "second": self.ram[0xe3]})
        if (isinstance(address, int) and 0x606 <= address < 0x610 and
                self.instruction is not None and not self.observer_writing):
            self.choice_reads.append({"pc": list(self.instruction), "address": address})
        return super().__getitem__(address)

    def __setitem__(self, address, value):
        if address == 0x8001 and (self.select & 7) < 6:
            self.registers[self.select & 7] = value
            self._output(address, value, "CHR-output")
            return
        if (address in (0x2000, 0x2001, 0x2003, 0x2005, 0x2006, 0x2007,
                        0xa000, 0xa001, 0xc000, 0xc001, 0xe000, 0xe001) or
                0x4000 <= address <= 0x4017):
            self._output(address, value, "device-output")
            if address == 0x4016:
                self.controller_reads = [0, 0]
            return
        self.observer_writing = True
        try:
            super().__setitem__(address, value)
        finally:
            self.observer_writing = False

    def _output(self, address, value, kind):
        require(len(self.outputs) < 300_000, "Device output bound exceeded")
        self.outputs.append({"pc": list(self.instruction) if self.instruction else None,
                             "address": address, "value": value, "kind": kind})


class LifecycleTrace:
    consumers = {0x973e: 0x973e, 0xd5ea: 0xd5e5, 0xd2b9: 0xd2b4}

    def __init__(self, prg, raw, placeholder, allow_nmi=False):
        self.memory = LifecycleMemory(prg, raw, placeholder)
        m = self.memory
        m.ram[:0x1a] = bytes(0x1a)
        for at, value in ((0, 5), (1, 255), (2, 0x90), (3, 26), (4, 27),
                          (5, 1), (6, 0x50), (7, 26), (8, 27), (0x191, 0x85),
                          (0x192, 0xeb), (0x24, 26), (0x25, 27)):
            m[at] = value
        m[0x23] = m[0x22] | 7
        m.select, m.registers[6:8] = m[0x23], [26, 27]
        self.cpu = MPU(memory=m)
        self.cpu.pc, self.cpu.sp, self.cpu.p = 0x95e1, 0xfd, self.cpu.UNUSED
        m[0x1fe], m[0x1ff] = 255, 1
        self.instructions = self.acknowledgements = 0
        self.inputs, self.nmi_callbacks = [], []
        self.logical_inputs = {}
        self.tap = None
        self.controller = (0, 0)
        self.allow_nmi = allow_nmi
        self.instruction_limit = 12_000_000 if allow_nmi else 2_000_000
        self.acknowledgement_limit = 30_000 if allow_nmi else 4_000

    def at(self):
        return self.memory.bank_at(self.cpu.pc), self.cpu.pc

    def _step(self):
        require(self.cpu.pc >= 0x8000, f"Original execution left PRG at {self.at()}")
        self.memory.instruction = self.at()
        self.cpu.step()
        self.instructions += 1
        require(self.instructions <= self.instruction_limit, "Total CPU bound exceeded")

    def _nmi(self):
        oldpc, oldsp = self.cpu.pc, self.cpu.sp
        self.memory.controller_held = 128 if (len(self.nmi_callbacks) // 8) % 2 else 0
        self.cpu.nmi()
        count = 0
        while self.cpu.pc != oldpc or self.cpu.sp != oldsp:
            require(count < 50_000, "Software NMI callback instruction bound exceeded")
            self._step()
            count += 1
        self.nmi_callbacks.append({"callback": len(self.nmi_callbacks),
                                   "held": self.memory.controller_held, "instructions": count})

    def advance(self, targets):
        per_operation = 1_000_000 if self.allow_nmi else 500_000
        for step in range(per_operation):
            here = self.at()
            if step and here in targets:
                return here
            if self.tap:
                self.tap(self)
            poll = self.consumers.get(self.cpu.pc) if (self.cpu.pc >= 0xc000 or here[0] == 26) else None
            if poll in self.logical_inputs:
                require(self.logical_inputs[poll], f"Missing declared input at {here}")
                self.controller = self.logical_inputs[poll].popleft()
                self.memory.instruction = None
                self.memory[0x1c], self.memory[0x1e] = self.controller
                self.inputs.append({"pc": list(here), "held": self.controller[0],
                                    "pressed": self.controller[1], "instructions": self.instructions})
            if self.cpu.pc == 0x9f04 and here[0] == 0:
                require(self.allow_nmi, "General scheduler needs an explicitly enabled software NMI callback")
                self._nmi()
                self.acknowledgements += 1
            if self.cpu.pc == 0xcaae:
                m = self.memory
                m.instruction = None
                m[0x1b] |= 128
                m[0x515] = 0
                m[0x1c], m[0x1e] = self.controller[0], 0
                if m[0x498]:
                    m[0x498] -= 1
                self.acknowledgements += 1
            require(self.acknowledgements <= self.acknowledgement_limit, "Acknowledgement bound exceeded")
            self._step()
        raise ValueError(f"Per-operation CPU bound exceeded at {self.at()}")


class Recorder:
    def __init__(self, out):
        self.out = out
        self.chains = []
        self.count = 0

    def chain(self, ident, section, metadata):
        require(all(c["id"] != ident for c in self.chains), "Duplicate chain ID")
        path = self.out / f"{ident}.jsonl"
        item = {"id": ident, "section": section, "metadata": metadata,
                "checkpoint_file": path.name, "checkpoint_ids": [], "checkpoints": 0}
        self.chains.append(item)
        return item, path.open("w", encoding="utf-8", newline="\n")

    def checkpoint(self, item, stream, memory, cpu, label, kind):
        ident = f"{item['id']}:{item['checkpoints']:04}"
        raw, pc = bytes(memory.ram[:2048]), (memory.bank_at(cpu.pc), cpu.pc)
        row = {"id": ident, "label": label, "pc": list(pc),
               "cpu": {"A": cpu.a, "X": cpu.x, "Y": cpu.y, "SP": cpu.sp, "P": cpu.p},
               "mapper_registers": list(memory.registers), "ram_hex": raw.hex(),
               "projections": projections(raw, kind, pc)}
        stream.write(json.dumps(row, separators=(",", ":")) + "\n")
        stream.flush()
        item["checkpoint_ids"].append(ident)
        item["checkpoints"] += 1
        self.count += 1
        return row

    def initializer(self, item, memory, cpu):
        """Declared entry input, separately counted from executed CPU cuts."""
        ident = item["id"] + ":initial"
        raw = bytes(memory.ram[:2048])
        pc = (memory.bank_at(cpu.pc), cpu.pc)
        value = {"id": ident, "row_kind": "declared_entry_input", "pc": list(pc),
                 "ram_hex": raw.hex(), "projections": projections(raw, "penalty", pc)}
        path = self.out / (item["id"] + "-initial.json")
        path.write_text(json.dumps(value, separators=(",", ":")), encoding="utf-8")
        item["initializer_file"], item["initializer_id"] = path.name, ident

    def auxiliary(self, item, trace, label):
        """Passive owning positions: no CPU/RAM writes and no extra instructions."""
        ids = item.setdefault("auxiliary_ids", [])
        ident = f"{item['id']}:aux-{len(ids):04}"
        raw, pc = bytes(trace.memory.ram[:2048]), trace.at()
        value = {"id": ident, "row_kind": "passive_owning_cut", "label": label,
                 "pc": list(pc), "instructions": trace.instructions,
                 "cpu": {"A": trace.cpu.a, "X": trace.cpu.x, "Y": trace.cpu.y,
                         "SP": trace.cpu.sp, "P": trace.cpu.p},
                 "ram_hex": raw.hex(), "projections": projections(raw, "penalty", pc)}
        if pc == (30, 0xc54e):
            value["literal_script_request"] = trace.cpu.a
        else:
            poll = trace.consumers.get(trace.cpu.pc)
            if trace.logical_inputs.get(poll):
                held, pressed = trace.logical_inputs[poll][0]
                value["next_declared_input"] = {"held": held, "pressed": pressed}
        path = self.out / (item["id"] + "-auxiliary.jsonl")
        with path.open("a", encoding="utf-8", newline="\n") as stream:
            stream.write(json.dumps(value, separators=(",", ":")) + "\n")
        item["auxiliary_file"] = path.name
        ids.append(ident)

    def finish(self, item, memory, steps, trace=None):
        detail = {"writes": memory.writes, "outputs": memory.outputs,
                  "latch_reads": memory.latch_reads, "F3_calls": memory.f3_calls,
                  "physical_HDC_reads": memory.choice_reads}
        if trace:
            detail.update(input_events=trace.inputs, software_NMI_callbacks=trace.nmi_callbacks)
            item.update(cooperative_acknowledgements=trace.acknowledgements,
                        software_NMI_callbacks=len(trace.nmi_callbacks))
        path = self.out / f"{item['id']}-details.json"
        path.write_text(json.dumps(detail, separators=(",", ":")), encoding="utf-8")
        item.update(original_instructions=steps, details_file=path.name,
                    writes=len(memory.writes), output_writes=len(memory.outputs),
                    latch_reads=len(memory.latch_reads), completed=True)


def helper_memory(prg, raw, upper_bank):
    m = LifecycleMemory(prg, raw, 0)
    require(not (m[0x22] & 64), "Fixture PRG mode bit6 must be clear")
    m.registers[6:8] = [0, upper_bank]
    m.ram[0x24:0x26] = bytes((0, upper_bank))
    m.select = m.ram[0x23] = m.ram[0x22] | 7
    return m, MPU(memory=m)


def run_helper(m, cpu, entry, target=0x200, limit=100_000):
    m.instruction = None
    m[0x1fe], m[0x1ff] = 255, 1
    cpu.pc, cpu.sp, cpu.p = entry, 0xfd, cpu.UNUSED
    for steps in range(limit):
        if cpu.pc == target:
            return steps
        require(cpu.pc >= 0x8000, f"Helper left PRG at {cpu.pc:04X}")
        m.instruction = (m.bank_at(cpu.pc), cpu.pc)
        cpu.step()
    raise ValueError(f"Original helper bound exceeded at {m.bank_at(cpu.pc)}:{cpu.pc:04X}")


def constructor(prg, base, stage):
    raw = bytearray(base)
    raw[0x26], raw[0xe4] = stage, stage
    m, cpu = helper_memory(prg, raw, 2)
    steps = run_helper(m, cpu, 0xa86e, limit=2500)
    return bytes(m.ram[:2048]), steps


def private_content(prg):
    def byte(address):
        return prg[8192 + (address & 8191)]
    def value(address):
        return byte(address) | byte(address + 1) << 8
    rows = [[byte(start + i) for i in range(10)] for start in (0xbb10, 0xbb1a, 0xbb24)]
    require(all(x <= 18 and x % 2 == 0 for row in rows for x in row), "Owning remap byte-offset shape changed")
    return {"payload_sha256": PAYLOAD_SHA256,
            "stage_bases34": [value(0xba4c + 2 * i) for i in range(34)],
            "remap_source_slots3x10": [[x // 2 for x in row] for row in rows],
            "level_thresholds64": [value(0xba90 + 2 * i) for i in range(64)],
            "campaign_offsets3": [byte(0xb9d3 + i) for i in range(3)],
            "player_mappings70": [byte(0xb9d6 + i) for i in range(70)],
            "extraction": "Original PRGbank1 BA4C34words, BB10/1A/24 ten even byte offsets normalized/2, BA90 64words, B9D3/B9D6. Independent ROM reads, not reconstructed expected outputs."}


def penalty_fixture(prg, base, result):
    raw = bytearray(base)
    raw[0x446], raw[0x26], raw[0x2b] = 1, 0, 3
    raw[0xe2], raw[0xe3], raw[0x616] = 0, 156, 37
    raw[0x610] = raw[0x611] = 0  # Declared entry precondition, not an original clear.
    raw[0x430], raw[0x431:0x43b] = 77, bytes([19] * 10)
    for address in (0x28, 0x29, 0x615, 0x448, 0x449):
        raw[address] = 0
    for ident in range(22):
        at = player_address(ident)
        raw[at] = 33 if ident == 0 else 82 if ident == 11 else 1
        put_word(raw, at + 1, 100 if ident in (0, 11) else 400)
        raw[at + 3], raw[at + 10] = 15, 0
    setup_steps = 0
    if result:
        roster, setup_steps = constructor(prg, base, 16)
        for ident in list(range(11)) + list(range(22, 32)):
            at = player_address(ident)
            raw[at] = roster[at]
            if ident >= 22:
                put_word(raw, at + 1, 400)
                raw[at + 3] = 15
        raw[0x446], raw[0x26], raw[0x2a], raw[0x2b], raw[0x2c] = 5, 16, roster[0x2a], 19, roster[0x2c]
        raw[0xe4], raw[0x27], raw[0xe3] = 16, 4, 0
        for i, value in enumerate((0, 23, 255, 1000, 5000, 10000, 20000, 30000, 40000, 60000, 0xa5b6)):
            put_word(raw, 0x454 + 2 * i, value)
    raw[0x307], raw[0x30a], raw[0x38b], raw[0x38e] = 7, 9, 11, 13
    return raw, setup_steps


def observe_penalty(prg, base, recorder, result=False):
    section = "result-levels" if result else "penalty"
    raw, setup_steps = penalty_fixture(prg, base, result)
    paired = []
    for placeholder in (0, 255):
        trace = LifecycleTrace(prg, raw, placeholder, allow_nmi=result)
        trace.logical_inputs[0x973e] = deque([(0, 128)] * 6)
        direction = 8 if result else 1
        for poll in (0xd5e5, 0xd2b4):
            trace.logical_inputs[poll] = deque([(direction, direction), (0, 128)] * 12)
        item, stream = recorder.chain(f"{section}-latch-{placeholder}", section, {
            "logical_profile": section, "unobserved_latch_placeholder": placeholder,
            "entry": [26, 0x95e1], "initial_ram_sha256": sha_bytes(bytes(trace.memory.ram[:2048])),
            "actual_zero_tallies_required_precondition": True,
            "constructor_helper_instructions_separate": setup_steps,
            "software_NMI_callbacks_enabled": result,
            "result_phase27_4_is_declared_precondition": result,
        })
        recorder.initializer(item, trace.memory, trace.cpu)
        in_penalty = [True]
        def tap(current):
            if in_penalty[0] and current.at() in ((26, 0x973e), (30, 0xd5ea), (30, 0xd2b9), (30, 0xc54e)):
                recorder.auxiliary(item, current, "literal-script-request" if current.at() == (30, 0xc54e) else "before-owning-input-consumer")
        trace.tap = tap
        cuts = []
        try:
            for _ in range(1000 if result else 240):
                trace.advance(RESULT_TARGETS if result else PK_TARGETS)
                kind = "result" if result and trace.at()[0] != 26 else "penalty"
                row = recorder.checkpoint(item, stream, trace.memory, trace.cpu, "owning-cut", kind)
                cuts.append(row)
                if trace.at() == (26, 0x96a0):
                    in_penalty[0] = False
                if trace.at() == ((1, 0xa59d) if result else (26, 0x96a0)):
                    break
            else:
                raise ValueError("Owning checkpoint bound exhausted")
            expected = 164 if result else 118
            require(len(cuts) == expected, f"Canonical {section} checkpoint count changed: {len(cuts)}")
            require(len(item.get("auxiliary_ids", [])) == 32, "Canonical passive menu/request cut count changed")
            recorder.finish(item, trace.memory, trace.instructions, trace)
        except Exception as error:
            item.update(completed=False, error=str(error), failure_pc=list(trace.at()),
                        failure_ram_hex=bytes(trace.memory.ram[:2048]).hex())
            raise
        finally:
            stream.close()
        paired.append(cuts)
    require([r["pc"] for r in paired[0]] == [r["pc"] for r in paired[1]], "Latch variants changed checkpoint order")
    require(all(a["ram_hex"] == b["ram_hex"] for a, b in zip(*paired)), "Unobserved latch placeholders changed gameplay RAM")
    return {"unique_controlled_profiles": 1, "placeholder_variants": 2,
            "paired_all_2048_RAM_bytes_equal": True, "checkpoints_per_chain": len(paired[0]),
            "separate_constructor_helper_executions": int(result),
            "separate_constructor_helper_instructions": setup_steps}


def observe_order_menu(prg, base, recorder):
    cases = (("ascending", [128] * 6),
             ("descending-tail", [4] * 8 + [128] * 6),
             ("back-reselect", [128, 128, 64, 4, 128, 128, 128, 128, 128]))
    for name, keys in cases:
        raw, _ = penalty_fixture(prg, base, False)
        trace = LifecycleTrace(prg, raw, 0)
        trace.cpu.pc = 0x96cc
        trace.logical_inputs[0x973e] = deque((key & 15, key) for key in keys)
        item, stream = recorder.chain("order-menu-" + name, "order-menu", {
            "declared_helper_entry": [26, 0x96cc], "pressed_inputs": keys,
            "scope": "Declared96CC helper with dirty prior count/order, actual button consumers, complete list then real graphics restore9827. Ascending overlaps the full penalty caller's order prefix; not another full shootout."})
        recorder.initializer(item, trace.memory, trace.cpu)
        try:
            trace.advance({(26, 0x973e)})
            recorder.checkpoint(item, stream, trace.memory, trace.cpu, "initialized-before-first-input", "penalty")
            for _ in keys:
                trace.advance({(26, 0x973e), (26, 0x981b)})
                recorder.checkpoint(item, stream, trace.memory, trace.cpu, "post-input-before-next-poll-or-restore", "penalty")
                if trace.at() == (26, 0x981b):
                    break
            require(trace.at() == (26, 0x981b) and not trace.logical_inputs[0x973e], "Declared order inputs did not finish exactly")
            require(sorted(trace.memory.ram[0x431:0x43b]) == list(range(1, 11)), "Completed order is not ten unique IDs")
            trace.advance({(26, 0x9827)})
            recorder.checkpoint(item, stream, trace.memory, trace.cpu, "post-graphics-restore-before-RTS", "penalty")
            require(trace.memory.ram[0x8e] == 0 and trace.memory.ram[0x469] == 1,
                    "Original distinct order display writes changed")
            recorder.finish(item, trace.memory, trace.instructions, trace)
        finally:
            stream.close()
    return {"controlled_menu_helper_profiles": 3, "post_input_polls": 29,
            "graphics_restore_endpoints": 3, "ascending_prefix_overlaps_penalty": True}


def observe_roster_levels(prg, base, recorder):
    for stage in (0, 5, 6, 11, 12, 15, 16, 17, 33):
        raw = bytearray(base)
        raw[0x26], raw[0xe4] = stage, stage
        for ident in range(32):
            at = player_address(ident)
            raw[at], raw[at + 3] = 91, 63 if ident % 2 else 0
        for i, xp in enumerate((0, 23, 255, 1000, 5000, 10000, 20000, 30000, 40000, 60000, 65535)):
            put_word(raw, 0x454 + i * 2, xp)
        m, cpu = helper_memory(prg, raw, 2)
        item, stream = recorder.chain(f"roster-levels-{stage:02}", "roster-levels", {"stage": stage, "declared_helper_entries": 2})
        try:
            steps = run_helper(m, cpu, 0xa86e, limit=2500)
            recorder.checkpoint(item, stream, m, cpu, "post-owning-roster-constructor", "roster")
            m.registers[7], m.ram[0x25] = 1, 1
            steps += run_helper(m, cpu, 0xa580, target=0xa59d)
            recorder.checkpoint(item, stream, m, cpu, "post-level-assignments-before-presentation", "roster")
            recorder.finish(item, m, steps)
        finally:
            stream.close()
    return {"controlled_helper_profiles": 9, "full_main11_reserve10_profiles": 3, "level_assignments": 129}


def observe_awards_remaps(prg, base, recorder):
    for stage in range(34):
        at = 8192 + (0xba4c + 2 * stage & 8191)
        original_reward = prg[at] | prg[at + 1] << 8
        for loss in (False, True):
            reward = original_reward >> (2 if loss else 0)
            for pattern in range(4):
                raw = bytearray(base)
                raw[0x26] = stage
                values = [0 if pattern == 0 else 65535 if pattern == 1 else
                          i * 5000 if pattern == 2 else min(65535, max(0, 65535 - reward) + i % 2)
                          for i in range(11)]
                for i, value in enumerate(values):
                    put_word(raw, 0x454 + 2 * i, value)
                m, cpu = helper_memory(prg, raw, 1)
                item, stream = recorder.chain(f"award-{stage:02}-{int(loss)}-{pattern}", "xp-award-remap", {
                    "operation": "award", "stage": stage, "loss": loss,
                    "campaign": raw[0x2a], "before_words": values})
                try:
                    steps = run_helper(m, cpu, 0xa015 if loss else 0xa012, limit=3000)
                    require([word(m.ram, 0x454 + 2 * i) for i in range(11)] ==
                            [min(65535, value + reward) for value in values], "Award arithmetic differs from owning table")
                    recorder.checkpoint(item, stream, m, cpu, "post-award", "award")
                    recorder.finish(item, m, steps)
                finally:
                    stream.close()
    for stage in (0, 5, 6, 11, 12, 15, 16, 17, 33):
        raw = bytearray(base)
        raw[0x26] = stage
        for i in range(11):
            put_word(raw, 0x454 + i * 2, 0x1000 + i * 0x111)
        raw[0x656:0x66a] = bytes([0xa5] * 20)
        m, cpu = helper_memory(prg, raw, 1)
        item, stream = recorder.chain(f"remap-{stage:02}", "xp-award-remap", {
            "operation": "remap", "new_stage": stage,
            "before_words": [word(raw, 0x454 + i * 2) for i in range(11)]})
        try:
            steps = run_helper(m, cpu, 0xa018, limit=3000)
            require(m.ram[0x468:0x46a] == raw[0x468:0x46a], "Remap changed display-word alias")
            recorder.checkpoint(item, stream, m, cpu, "post-remap-or-noop", "remap")
            recorder.finish(item, m, steps)
        finally:
            stream.close()
    return {"award_helpers": 272, "physical_award_word_results": 2992, "remap_helpers": 9, "positive_remaps": 3}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--ram-sha256", help="Optional explicit approved RAM identity; always recorded")
    parser.add_argument("--sections", default="all", help="all or comma-separated " + ",".join(SECTIONS))
    parser.add_argument("--allow-software-nmi-callbacks", action="store_true",
                        help="Required for result-levels: declared callbacks, not device/frame emulation")
    args = parser.parse_args()
    sections = list(SECTIONS) if args.sections == "all" else args.sections.split(",")
    try:
        require(sections and len(sections) == len(set(sections)) and set(sections) <= set(SECTIONS), "Invalid/repeated section")
        require("result-levels" not in sections or args.allow_software_nmi_callbacks,
                "result-levels requires explicit --allow-software-nmi-callbacks")
        require(args.out.resolve().is_relative_to(PRIVATE_ROOT.resolve()), "Outputs must stay in the private sibling Captain-Majid-analysis")
        rom, base = args.rom.read_bytes(), args.ram.read_bytes()
        require(len(rom) == 393232 and rom[:4] == b"NES\x1a" and sha_bytes(rom[16:]) == PAYLOAD_SHA256, "ROM identity mismatch")
        require(len(base) == 2048, "Expected exact2048-byte RAM snapshot")
        require(not args.ram_sha256 or sha_bytes(base) == args.ram_sha256.lower(), "RAM identity mismatch")
        sources, runtime = source_hashes(), runtime_hashes()
        args.out.mkdir(parents=True, exist_ok=False)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Lifecycle observation rejected: {error}\n")
    recorder, coverage = Recorder(args.out), {}
    report = {"format": "captain-classic-lifecycle-original-v1", "original_only": True,
              "completed": False, "sections": sections, "rom_sha256": sha_bytes(rom),
              "payload_sha256": PAYLOAD_SHA256, "ram_sha256": sha_bytes(base),
              "python": platform.python_version(), "source_hashes": sources,
              "py65_source_hashes": runtime,
              "core227_scope": "Existing core227 canonicalizes selected IDs outside actual600 to unrepresented zeroes. Other columns observe RAM, including two velocity words; a native packet must separately declare modeled versus external-reference columns. No physical inactive-tail zero-store claim.",
              "scope": "Controlled helpers/callers with explicit entry conditions and prepared observations. No native/codec/live hardware/render/audio/fullmatch claim. Zero610/611 is a penalty-entry precondition; result software-NMI cadence/controller inputs are declared. Latch0/255 are unobserved placeholders. Repeated prefixes/profile variants are not independent gameplay evidence."}
    try:
        prg = rom[16:262160]
        (args.out / "content-data.json").write_text(json.dumps(private_content(prg), indent=2), encoding="utf-8")
        for section in sections:
            if section == "order-menu":
                coverage[section] = observe_order_menu(prg, base, recorder)
            elif section == "penalty":
                coverage[section] = observe_penalty(prg, base, recorder)
            elif section == "result-levels":
                coverage[section] = observe_penalty(prg, base, recorder, result=True)
            elif section == "roster-levels":
                coverage[section] = observe_roster_levels(prg, base, recorder)
            else:
                coverage[section] = observe_awards_remaps(prg, base, recorder)
            print(json.dumps({"section": section, "completed": True, **coverage[section]}), flush=True)
            observed = [chain for chain in recorder.chains if chain["section"] == section]
            require((len(observed), sum(c["checkpoints"] for c in observed)) == SECTION_COUNTS[section],
                    "Declared section chain/checkpoint scope changed")
        require(sources == source_hashes(), "Source changed during CPU execution")
        require(runtime == runtime_hashes(), "6502 runtime source changed during CPU execution")
        report["completed"] = True
    except Exception as error:
        report["error"] = str(error)
    report.update(chains=recorder.chains, checkpoints=recorder.count, coverage=coverage,
                  separately_counted_declared_initializer_snapshots=sum("initializer_file" in c for c in recorder.chains),
                  separately_counted_passive_owning_snapshots=sum(len(c.get("auxiliary_ids", [])) for c in recorder.chains),
                  original_instructions=sum(c.get("original_instructions", 0) for c in recorder.chains))
    report["files"] = {p.name: sha_file(p) for p in sorted(args.out.iterdir()) if p.is_file()}
    (args.out / "verification.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps({"completed": report["completed"], "sections": sections,
                      "checkpoints": recorder.count, "error": report.get("error")}), flush=True)
    return 0 if report["completed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
