#!/usr/bin/env python3
"""Compare retained native boundary restarts with bounded original CPU chains.

Default coverage is goal (60 numeric, 16 same-cell, 16 receipt chains), contacts
(40 single-defender, eight two-defender, four saved-variant chains), and outside
(84 keeper-release chains), continuations (60 actual goal/interception/recovery
control setups on those retained chains), and throw-area (64 real throw callers
through named receipt and the actual area/control branch), and corner-ai-pass
(12 away TEAM3 ordinary passes across both touchlines and six current RNG
inputs, through genuine formation/confirmation/preparation/receipt/control).
The corner-home-pass section adds eight home passes with actual taker/action
polls and target-grid movement before the same delivery/area/control tail.
Corner-contacts adds20 paired-RNG cases including genuine results0..3 on both
sides, successive losses, added-time acknowledgements and empty negative cases.
Foul-plain adds two natural result4 callers through the plain pass, actual
counter255, arrival contacts, named receipt and control setup on both sides.
Foul-regional adds ten natural pass callers across all five owning regions and
both sides, with real taker/confirmation/target/defense-chooser operations.
Goal-foul adds36 correlated callers through actual result dispatch (phase582),
including12 natural upstream fouls and24 declared9366 current-RNG caller cuts;
its241-column projection appends physical score bytes28/29 and kickoff flag629.
Goal-recovery adds four natural result1/2 callers with a genuine unconsumed HDC
action5, through8C31 and the actual area/control branch on both possession sides.
Goal-kickoff adds four actual goal0 callers with declared9366 RNG, both sides and
special44B0/128, through scoring, real options confirmation, kickoff and control.
Foul-wall adds25 real regional wall duels and four declared9366 clock-edge
callers, covering0..3, actual20 ACK, shot flight or retained-prefix recovery,
added-time ACK before transfer, and period termination before transfer.
Corner-shot adds24 true ordinary shots with two real defenders, actual0..3
results and DD11/8006 or genuine recovery/control tails; no keeper menu is faked.
Corner-keeper adds eight such callers through actual ordinary AI/human keeper
choice, comparison0..3, observed script9 flags, rebound/punch recovery and one
current-keeper outlet through receipt/control. Goal rows retain241 columns;
consumed non-goal target context drops to230 core+score columns. Actual outlet
target creation re-enables241; a read-only assertion checks saved flight metadata.
Corner-editor adds two actual formation/editor callers (44 checkpoints), with
player selection, move/cancel, move/commit and exit on both possession sides.
Restart-free adds18 actual empty-target callers (eight home corners, eight home
throws, home plain/regional fouls), through winner-area-before28/62 or timeout52
ACK and non-jittering recovery. Four away-throw named negatives are separately
retained private evidence; no away AI free255 reachability is asserted here.
Goal receipt reruns
the same 16 same-cell fixtures. Target-menu rows add 11 physical bytes to227.
Declared contact, corner and foul matrices continue their nonempty arrivals;
goal/outside numeric matrices deliberately stop before the arrival callback.
All initial variations
precede actual8CA4/955E; later genuine CPU RNG writes survive. Constructed RAM
and cooperative script/frame acknowledgements do not establish live NMI, sound,
rendering, normal-input play or a complete match. --original-only generates an
explicitly original-only oracle without invoking the native driver.

The driver contract performs pure advancement and byte-identical CMJSESSION and
CMJMATCH roundtrips after every command, then CONTINUES from the decoded states.
One driver process retains each chain's state; only explicit start commands
construct a new native state. Inputs and detailed output stay private.
"""

from __future__ import annotations

import argparse
from collections import Counter
from collections import deque
import hashlib
import itertools
import json
from pathlib import Path
import subprocess
import sys
import time

from check_field_encounter_original import FieldTrace
from check_general_pass_original import cell, fixture, projected
from check_opponent_area_shot_session_original import put_word, word
from reference_identity import PAYLOAD_SHA256


FIRST_VALUES = (0, 1, 20, 64, 128, 255, 157, 160, 180, 181)
KEEPER_Y_VALUES = (84, 124, 172)
RECEIPT_FIRST_VALUES = (0, 1, 20, 255)
OFFSETS = ((0, 0), (2, -2))
FRAME_LIMIT = 240
CHAIN_INSTRUCTION_LIMIT = 2_000_000
CHAIN_ACKNOWLEDGEMENT_LIMIT = 4_000
EXPECTED_ROWS = {"numeric": 2408, "same-cell": 32, "receipt": 48}
EXPECTED_CHAINS = {"numeric": 60, "same-cell": 16, "receipt": 16}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class BoundedTrace(FieldTrace):
    """Retain the existing per-call CPU bound and add per-chain bounds."""

    def advance(self, targets, move=False):
        result = super().advance(targets, move)
        require(self.instructions <= CHAIN_INSTRUCTION_LIMIT,
                f"Original chain exceeded total instruction bound at {self.at()}")
        require(self.acknowledgements <= CHAIN_ACKNOWLEDGEMENT_LIMIT,
                f"Original chain exceeded cooperative script acknowledgement bound at {self.at()}")
        return result


class ThrowInputTrace(BoundedTrace):
    """Observe logical input after the actual original throw scheduler poll."""

    def __init__(self, prg, raw):
        super().__init__(prg, raw)
        self.logical_inputs = deque()
        self.controller = (128, 128)
        self.input_observed = False
        self.input_events = []

    def advance(self, targets, move=False):
        for step in range(500_000):
            here = self.at()
            if here in targets and (step or not move):
                return here
            m, cpu = self.memory, self.cpu
            require(cpu.pc >= 0x8000, f"Original throw chain left PRG at {here}")
            if here == (26, 0x9201):
                require(bool(self.logical_inputs), "Throw input observation missing at actual9201 consumer")
                self.controller = self.logical_inputs.popleft()
                self.input_observed = True
                m.instruction = None
                m[0x1c], m[0x1e] = self.controller
                self.input_events.append(dict(pc="26:9201", held=self.controller[0],
                                              pressed=self.controller[1], instructions=self.instructions))
            if cpu.pc == 0xcaae:
                m.instruction = None
                m[0x1b] |= 128
                m[0x515] = 0
                m[0x1c], m[0x1e] = self.controller[0], 0 if self.input_observed else 128
                if m[0x498]:
                    m[0x498] -= 1
                self.acknowledgements += 1
            m.instruction = here
            cpu.step()
            self.instructions += 1
            require(self.instructions <= CHAIN_INSTRUCTION_LIMIT and
                    self.acknowledgements <= CHAIN_ACKNOWLEDGEMENT_LIMIT,
                    f"Original throw chain exceeded total CPU/wait bound at {here}")
        raise RuntimeError(f"Original throw chain exceeded per-operation CPU bound at {self.at()}")


class MenuInputTrace(BoundedTrace):
    """Supply declared logical input at owning consumers after real polls."""

    consumers = {0x9e81: 0x9e7c, 0x9c31: 0x9c2c, 0xd5ea: 0xd5e5,
                 0xd80f: 0xd80a, 0xd87e: 0xd879, 0x9c77: 0x9c72,
                 0x9cb3: 0x9cae, 0x9cea: 0x9ce5, 0x94a0: 0x949b, 0xd2b9: 0xd2b4}

    def __init__(self, prg, raw):
        super().__init__(prg, raw)
        self.logical_inputs = {}
        self.controller = (128, 128)
        self.input_events = []

    def advance(self, targets, move=False):
        for step in range(500_000):
            here = self.at()
            if here in targets and (step or not move):
                return here
            m, cpu = self.memory, self.cpu
            require(cpu.pc >= 0x8000, f"Original menu chain left PRG at {here}")
            poll = self.consumers.get(cpu.pc)
            if poll in self.logical_inputs:
                require(bool(self.logical_inputs[poll]), f"Missing declared input at actual {poll:04X} consumer")
                self.controller = self.logical_inputs[poll].popleft()
                m.instruction = None
                m[0x1c], m[0x1e] = self.controller
                self.input_events.append(dict(pc=f"{here[0]}:{cpu.pc:04X}", held=self.controller[0],
                                              pressed=self.controller[1], instructions=self.instructions))
            if cpu.pc == 0xcaae:
                m.instruction = None
                m[0x1b] |= 128
                m[0x515] = 0
                m[0x1c], m[0x1e] = self.controller[0], 0 if self.input_events else 128
                if m[0x498]:
                    m[0x498] -= 1
                self.acknowledgements += 1
            m.instruction = here
            cpu.step()
            self.instructions += 1
            require(self.instructions <= CHAIN_INSTRUCTION_LIMIT and
                    self.acknowledgements <= CHAIN_ACKNOWLEDGEMENT_LIMIT,
                    f"Original menu chain exceeded total CPU/wait bound at {here}")
        raise RuntimeError(f"Original menu chain exceeded per-operation CPU bound at {self.at()}")


class Recorder:
    def __init__(self, output: Path):
        self.output = output
        self.commands = []
        self.expected = []
        self.labels = []
        self.coverage = Counter()
        self.chains = []
        self.observations = []
        self.current_case = None
        self.command_file = (output / "commands.txt").open("w", encoding="ascii")
        self.original_file = (output / "original.jsonl").open("w", encoding="ascii")
        self.write_file = (output / "writes.jsonl").open("w", encoding="ascii")

    def add(self, command: str, trace: BoundedTrace, case: dict, stage: str, target=False, score=False):
        score = score or case["matrix"] == "corner-keeper"
        raw = bytes(trace.memory.ram[:2048])
        values = projected(raw)
        require(len(values) == 227, "Original projection changed its 227-column contract")
        if target:
            values += [raw[address] for address in (0x5fc, 0x638, 0x624, 0x625, 0x626, 0x627,
                                                    0x430, 0x431, 0x432, 0x433, 0x434)]
        if score:
            values += [raw[address] for address in (0x28, 0x29, 0x629)]
        label = {**case, "stage": stage, "original_pc": f"{trace.at()[0]}:{trace.cpu.pc:04X}"}
        self.commands.append(command)
        self.expected.append(values)
        self.labels.append(label)
        self.coverage[f"{case['matrix']}-rows"] += 1
        self.coverage[f"command-{command.split()[0]}"] += 1
        self.command_file.write(command + "\n")
        self.original_file.write(json.dumps({"checkpoint": len(self.expected) - 1, "label": label,
                                             "ram_hex": raw.hex(), "projection": values,
                                             "instructions": trace.instructions,
                                             "script_acknowledgements": trace.acknowledgements}) + "\n")

    def finish_chain(self, trace: BoundedTrace, case: dict, frames: int):
        self.coverage[f"{case['matrix']}-chains"] += 1
        self.chains.append({**case, "frames": frames, "instructions": trace.instructions,
                            "script_acknowledgements": trace.acknowledgements,
                            "logical_inputs": getattr(trace, "input_events", []),
                            "last_pc": f"{trace.at()[0]}:{trace.cpu.pc:04X}"})
        self.command_file.flush()
        self.original_file.flush()
        self.write_file.write(json.dumps({**case, "writes": trace.memory.writes}) + "\n")
        self.write_file.flush()

    def observation(self, trace: BoundedTrace, case: dict, purpose: str):
        """Log a consumed original postcondition that a native command coalesces."""
        raw = bytes(trace.memory.ram[:2048])
        self.observations.append({**case, "purpose": purpose, "native_comparison": False,
                                  "original_pc": f"{trace.at()[0]}:{trace.cpu.pc:04X}",
                                  "ram_hex": raw.hex(), "projection": projected(raw)})

    def close(self):
        self.command_file.close()
        self.original_file.close()
        self.write_file.close()
        (self.output / "expected.json").write_text(json.dumps(self.expected) + "\n", encoding="ascii")
        (self.output / "labels.json").write_text(json.dumps(self.labels) + "\n", encoding="ascii")
        (self.output / "chains.json").write_text(json.dumps(self.chains, indent=2) + "\n", encoding="ascii")
        (self.output / "observations.json").write_text(json.dumps(self.observations, indent=2) + "\n", encoding="ascii")


def constructed_input(base: bytes, side: int, first: int, keeper_y: int,
                      keeper_x: int | None = None) -> bytearray:
    raw = fixture(base, 0, side, 1)
    raw[0x441] = side + 1
    raw[0x635], raw[0x637] = (40 if side == 0 else 216), 84
    raw[0x306], raw[0x38a] = (196, 60) if keeper_x is None else (keeper_x, keeper_x)
    raw[0x308] = raw[0x38c] = keeper_y
    raw[0x616], raw[0x612], raw[0x61b], raw[0x617], raw[0x43d] = 5, 3, 1, 74, 6
    raw[0x634], raw[0x636], raw[0x62b] = 17, 211, 77
    raw[0xe2], raw[0xe3], raw[0x615] = first, 156, 0
    put_word(raw, 0x5f7, 180)
    raw[0x5f9] = 0
    if keeper_x is not None:
        raw[0x62c] = 91
        put_word(raw, 0x639, 0x1234)
        put_word(raw, 0x63b, 0xfedc)
    return raw


def goal_delivery(prg: bytes, raw: bytearray, ordinary_clock: bool = True) -> BoundedTrace:
    trace = BoundedTrace(prg, raw)
    trace.cpu.pc, trace.cpu.a = 0x8ca4, 0
    require(trace.advance({(26, 0x955e)}) == (26, 0x955e), "Original did not select goal kick")
    require(trace.advance({(26, 0x95cd)}) == (26, 0x95cd), "Original did not complete goal-kick clock")
    m = trace.memory
    require(m[0x441] == m[0x5fb] and m[0x61a] == 26 and m[0x61b] == 1,
            "Original goal caller did not prepare its actual keeper/counter/flag")
    require(m[0x62b] == 77, "Original goal caller changed retained flight distance")
    if ordinary_clock:
        require(word(m, 0x5f7) == 168 and m[0x5f9] == 2,
                "Original goal caller changed its ordinary clock contract")
    return trace


def numeric_chains(prg: bytes, base: bytes, recorder: Recorder):
    recipient_positions = {}
    for side, first, keeper_y in itertools.product((0, 11), FIRST_VALUES, KEEPER_Y_VALUES):
        case = dict(matrix="numeric", side=side, first=first, second=156, keeper_y=keeper_y)
        recorder.current_case = case
        trace = goal_delivery(prg, constructed_input(base, side, first, keeper_y))
        m = trace.memory
        recipient_record = 0x300 + 12 * m[0x5fc]
        position = (m[recipient_record + 6], m[recipient_record + 8])
        key = (side, first)
        require(key not in recipient_positions or recipient_positions[key] == position,
                "Recipient formation changed across keeper-Y fixtures")
        recipient_positions[key] = position
        recorder.add("goal-start " + bytes(m.ram[:2048]).hex(), trace, case, "delivery-ready")
        require(trace.advance({(31, 0xe773), (31, 0xe7cf)}) == (31, 0xe773),
                "Long-flight fixture unexpectedly took the same-cell bypass")
        recorder.add("begin", trace, case, "first-frame-ready")
        frames = 0
        while True:
            # Explicit cooperative frame acknowledgement, not emulated NMI/audio.
            trace.cpu.pc = 0xe778
            frames += 1
            require(frames <= FRAME_LIMIT, "Original numeric flight exceeded frame bound")
            stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
            recorder.add("step", trace, case, "cell-callback" if stop == (31, 0xe7b4) else "numeric-arrival")
            require(m[0xe2] == first and m[0xe3] == 156, "Frozen random provenance changed")
            if stop == (31, 0xe7cc):
                break
            require(m[0x5fe] != m[0x638], "Destination crossing was exposed as a cell callback")
            require(trace.advance({(31, 0xe773), (31, 0xe7cc)}) == (31, 0xe773),
                    "Original nonterminal callback did not return to frame wait")
            recorder.add(f"cell {first} 156", trace, case, "cell-selected")
        require(m[0x5fe] == m[0x638], "Original numeric arrival did not reach destination")
        require(m[0x616] == 5 and m[0x612] == 3 and m[0x43d] == 6,
                "Numeric flight changed inactive cursor/result/defense before arrival callback")
        capacity = 5 if side == 0 else 4
        require(m[0x600] <= capacity, "Original selected prefix exceeded side capacity")
        if m[0x600]:
            recorder.coverage["nonempty-numeric-arrivals"] += 1
            recorder.coverage[f"side-{side}-nonempty-numeric-arrivals"] += 1
        recorder.coverage[f"side-{side}-numeric-arrivals"] += 1
        recorder.finish_chain(trace, case, frames)
        # Deliberately leave E7CC's real nonempty defender callback unexecuted.
    return recipient_positions


def same_cell_chains(prg: bytes, base: bytes, positions: dict, recorder: Recorder, receipt: bool,
                     continue_control=False):
    matrix = "receipt" if receipt else "same-cell"
    for side, first, offset in itertools.product((0, 11), RECEIPT_FIRST_VALUES, OFFSETS):
        receiver_x, receiver_y = positions[(side, first)]
        keeper_x, keeper_y = receiver_x + offset[0], receiver_y + offset[1]
        case = dict(matrix=matrix, side=side, first=first, second=156, offset=list(offset),
                    keeper_x=keeper_x, keeper_y=keeper_y)
        recorder.current_case = case
        trace = goal_delivery(prg, constructed_input(base, side, first, keeper_y, keeper_x))
        m = trace.memory
        initial_ball = bytes(m.ram[0x634:0x638])
        require(m[0x5fe] == m[0x638], "Same-cell fixture did not retain its actual recipient cell")
        recorder.add("goal-start " + bytes(m.ram[:2048]).hex(), trace, case, "delivery-ready")
        require(trace.advance({(31, 0xe773), (31, 0xe7cf)}) == (31, 0xe7cf),
                "Same-cell flight performed an unexpected frame/callback")
        require(bytes(m.ram[0x634:0x638]) == initial_ball and m[0x62c] == 91 and
                word(m, 0x639) == 0x1234 and word(m, 0x63b) == 0xfedc,
                "Same-cell bypass changed position, direction or stale velocities")
        require(m[0x600] == 0 and m[0x5ff] == 0 and m[0x616] == 5 and m[0x612] == 3,
                "Same-cell bypass changed cursor/result or failed to clear count/elapsed")
        recorder.add("begin", trace, case, "already-arrived")
        if receipt:
            require(trace.advance({(26, 0x95d0)}) == (26, 0x95d0), "Original did not return to goal caller")
            require(trace.advance({(31, 0xe0df)}) == (31, 0xe0df), "Original script28 did not reach control entry")
            require(m[0x441] == m[0x5fc] and bytes(m.ram[0x634:0x638]) == initial_ball,
                    "Goal receipt lost recipient ownership or performed ordinary receiver snap")
            require(m[0x517] in (0, 64), "Unsupported original script28 facing")
            if offset != (0, 0):
                receiver_record = 0x300 + 12 * m[0x441]
                require((m[0x635], m[0x637]) != (m[receiver_record + 6], m[receiver_record + 8]),
                        "Offset receipt failed to demonstrate omitted E6EC snap")
                recorder.coverage["offset-receipts-without-receiver-snap"] += 1
            recorder.add(f"return {m[0x517]} {m[0x532]} {m[0x469]}", trace, case, "script28-control-entry")
            if continue_control:
                record_control_setup(trace, recorder, case)
        recorder.finish_chain(trace, case, 0)


def record_numeric_flight(trace: BoundedTrace, recorder: Recorder, case: dict) -> int:
    """Capture every flight operation while retaining this caller's original CPU."""
    m = trace.memory
    first, second = m[0xe2], m[0xe3]
    recorder.add("goal-start " + bytes(m.ram[:2048]).hex(), trace, case, "delivery95CD")
    require(trace.advance({(31, 0xe773), (31, 0xe7cf)}) == (31, 0xe773),
            "Expanded flight matrix unexpectedly took a same-cell bypass")
    recorder.add("begin", trace, case, "first-frameE773")
    frames = 0
    while True:
        trace.cpu.pc = 0xe778  # Declared cooperative frame acknowledgement.
        frames += 1
        require(frames <= FRAME_LIMIT, "Expanded original flight exceeded frame bound")
        stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
        recorder.add("step", trace, case, "cell-callbackE7B4" if stop == (31, 0xe7b4) else "arrivalE7CC")
        require(m[0xe2] == first and m[0xe3] == second, "Original numeric flight changed fixed initial RNG")
        if stop == (31, 0xe7cc):
            return frames
        require(trace.advance({(31, 0xe773), (31, 0xe7cc)}) == (31, 0xe773),
                "Expanded original callback did not return to its frame wait")
        recorder.add(f"cell {m[0xe2]} {m[0xe3]}", trace, case, "cell-selected")


def outside_chains(prg: bytes, base: bytes, recorder: Recorder):
    cases = []
    for side in (0, 11):
        for x, y, first in itertools.product((4, 44, 47) if side == 0 else (208, 212, 252),
                                              KEEPER_Y_VALUES, (0, 157)):
            cases.append((side, x, y, first, 17, 211, "usual-origin"))
        for y, first, (low_x, low_y) in itertools.product(KEEPER_Y_VALUES, (0, 157),
                                                        ((0, 0), (0, 255), (255, 0), (255, 255))):
            cases.append((side, 47 if side == 0 else 208, y, first, low_x, low_y, "fraction-boundary"))
    for side, x, y, first, low_x, low_y, family in cases:
        case = dict(matrix="outside", family=family, side=side, keeper_x=x, keeper_y=y,
                    first=first, second=156, x_fraction=low_x, y_fraction=low_y)
        recorder.current_case = case
        raw = constructed_input(base, side, first, y)
        raw[0x306 if side == 0 else 0x38a] = x
        raw[0x634], raw[0x636] = low_x, low_y
        trace = goal_delivery(prg, raw)
        require(trace.memory[0x5fe] == 255, "Outside keeper fixture did not have actual cell255")
        frames = record_numeric_flight(trace, recorder, case)
        recorder.coverage["outside-first-addition-enters-field" if frames > 1 else
                          "outside-first-addition-forces-arrival"] += 1
        recorder.finish_chain(trace, case, frames)


def contact_configurations():
    choices = {0: ((16, 0, 0), (8, 0, 1), (13, 15, 2), (1, 15, 3)),
               11: ((16, 0, 0), (8, 0, 1), (16, 15, 2), (1, 15, 3))}
    for side in (0, 11):
        for (power, level, result), (remaining, extra) in itertools.product(
                choices[side], ((180, 0), (13, 0), (14, 0), (0, 10), (0, 30))):
            yield dict(matrix="contacts", family="single", side=side,
                       first=157 if side == 0 else 160, second=156, keeper_y=84,
                       power=power, field_level=level, field_type=23,
                       remaining=remaining, extra=extra, variant=0, expected_results=[result])
    for side, power, remaining in itertools.product((0, 11), (8, 16), (180, 14)):
        yield dict(matrix="contacts", family="multi", side=side, first=157, second=156,
                   keeper_y=124, power=power, field_level=0, field_type=23,
                   remaining=remaining, extra=0, variant=0,
                   expected_results=[1, 1] if power == 8 else [0, 0])
    for side, variant in itertools.product((0, 11), (1, 2)):
        yield dict(matrix="contacts", family="saved-variant", side=side,
                   first=157 if side == 0 else 160, second=156, keeper_y=84,
                   power=16, field_level=0, field_type=23, remaining=180, extra=0,
                   variant=variant, expected_results=[0])


def presentation_observation(memory, with_random=True) -> str:
    require(memory[0x517] in (0, 64), "Original presentation yielded unsupported facing")
    values = [memory[0x517], memory[0x532], memory[0x469]]
    if with_random:
        values += [memory[0xe2], memory[0xe3]]
    return " ".join(map(str, values))


def contact_chains(prg: bytes, base: bytes, recorder: Recorder, continue_control=False):
    for case in contact_configurations():
        recorder.current_case = case
        raw = constructed_input(base, case["side"], case["first"], case["keeper_y"])
        put_word(raw, 0x61c, case["power"])
        put_word(raw, 0x5f7, case["remaining"])
        raw[0x5f9], raw[0x44e] = case["extra"], case["variant"]
        for ident in (*range(1, 11), *range(12, 22)):
            raw[0x300 + 12 * ident] = case["field_type"]
            raw[0x303 + 12 * ident] = case["field_level"]
        trace = goal_delivery(prg, raw, ordinary_clock=False)
        m = trace.memory
        m.watched |= {0xe2, 0xe3, 0x441, 0x442, 0x43d, 0x43e, 0x44e, 0x600, 0x612, 0x616,
                      0x61c, 0x61d, 0x5f7, 0x5f8, 0x5f9, *range(0x454, 0x46a)}
        m.writes.clear()
        stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        require(word(m, 0x61c) == case["power"] and m[0x44e] == case["variant"],
                "Goal caller changed retained attack power or incoming variant")
        frames = record_numeric_flight(trace, recorder, case)
        require(m[0x600] == len(case["expected_results"]), "Contact fixture's actual prefix length changed")
        contact_index = 0
        while True:
            require(trace.advance({(26, 0x8845)}) == (26, 0x8845), "Actual contact wait did not reach8845")
            require(m[0x616] == contact_index and m[0x44e] == case["variant"],
                    "Actual wait lost original cursor or saved variant")
            recorder.add("contact-wait", trace, case, "wait-complete8845")
            require(trace.advance({(26, 0x886d)}) == (26, 0x886d), "Actual script7 did not reach prepared886D")
            require(m[0x44e] == 0 and m[0x43d] == 2, "Prepared contact lost temporary variant0 or actual defense2")
            recorder.add("contact-prepare " + presentation_observation(m), trace, case, "prepared886D")
            random_input = f"{m[0xe2]} {m[0xe3]}"
            require(trace.advance({(26, 0x8870)}) == (26, 0x8870), "Actual comparison did not reach8870")
            code = trace.cpu.y
            require(code == case["expected_results"][contact_index] and m[0x612] == code,
                    "Actual original comparison outcome coverage changed")
            recorder.coverage[f"contacts-result-{code}"] += 1
            recorder.add("contact-compare " + random_input, trace, case, "compared8870")

            # The result command consumes post-script11 observations, then runs
            # XP/loss/status/clock and possibly movement. Its input E2 must NOT
            # be taken from the later terminal movement output (often zero).
            branch_entry = (0x8169, 0x819c, 0x88bb, 0x88d5)[code]
            require(trace.advance({(26, branch_entry)}) == (26, branch_entry), "Actual script11 branch entry missing")
            require(m[0x44e] == case["variant"], "Actual arrival failed to restore the saved variant")
            observed = presentation_observation(m)
            recorder.observation(trace, case, "post-script11 before XP/loss/clock/movement; consumed by contact-result")
            target = ((26, 0x888a) if contact_index + 1 == len(case["expected_results"]) else
                      (26, 0x8840)) if code < 2 else (26, 0x81ed) if code == 2 else (26, 0x88e5)
            stop = trace.advance({target, (30, 0xd214), (30, 0xda98)})
            recorder.add("contact-result " + observed, trace, case,
                         "added-time-pendingD214" if stop == (30, 0xd214) else
                         "contact-period-endDA98" if stop == (30, 0xda98) else "contact-numeric-tail")
            if stop == (30, 0xd214):
                recorder.coverage["contacts-added-time"] += 1
                before = bytes(m.ram[:2048])
                require(trace.advance({(30, 0xd21f)}) == (30, 0xd21f), "Actual added-time acknowledgement missing")
                after = bytes(m.ram[:2048])
                require(before[0x454:0x469] == after[0x454:0x469] and
                        before[0x61c:0x61e] == after[0x61c:0x61e] and
                        before[0x5f7:0x5fa] == after[0x5f7:0x5fa],
                        "Added-time acknowledgement repeated XP/loss/clock")
                recorder.add("contact-ack " + presentation_observation(m), trace, case, "clock-resumedD21F")
                random_input = f"{m[0xe2]} {m[0xe3]}"
                stop = trace.advance({target, (30, 0xda98)})
                recorder.add("contact-tail " + random_input, trace, case,
                             "contact-period-endDA98" if stop == (30, 0xda98) else "resumed-contact-tail")
            if stop == (30, 0xda98):
                recorder.coverage["contacts-period-end"] += 1
                break
            require(stop == target, "Actual contact did not reach its declared owning tail")
            if code == 2:
                random_input = f"{m[0xe2]} {m[0xe3]}"
                require(trace.advance({(26, 0x8c31), (26, 0x911c), (26, 0x92ee), (26, 0x955e)}) == (26, 0x8c31),
                        "Blocked contact left supported interior recovery scope")
                recorder.add("contact-recover " + random_input, trace, case, "blocked-recovery-area-entry8C31")
                recorder.coverage["contacts-blocked-recovery"] += 1
                if continue_control:
                    record_area_and_control(trace, recorder, case, blocked=True)
                break
            if code == 3:
                recorder.coverage["contacts-intercepted"] += 1
                # 88E5 is the native terminal boundary. The following E0DF is
                # original-only evidence, not another native comparison claim.
                trace.advance({(31, 0xe0df)})
                recorder.observation(trace, case, "interception E0DF after compared terminal88E5; not a native checkpoint")
                if continue_control:
                    record_control_setup(trace, recorder, case)
                break
            contact_index += 1
            if contact_index < len(case["expected_results"]):
                continue
            trace.advance({(26, 0x95d0)})
            recorder.add("checkpoint", trace, case, "duplicate-numeric-return95D0")
            recorder.coverage["contacts-duplicate-return-checkpoints"] += 1
            trace.advance({(31, 0xe0df)})
            recorder.add("return " + presentation_observation(m, False), trace, case, "goal-script28-controlE0DF")
            recorder.coverage["contacts-goal-returns"] += 1
            if continue_control:
                record_control_setup(trace, recorder, case)
            break
        require([word(m, 0x301 + 12 * ident) for ident in range(22)] == stamina,
                "Arrival contact unexpectedly repeated a stamina debit")
        recorder.coverage[f"contacts-family-{case['family']}"] += 1
        recorder.finish_chain(trace, case, frames)


def continuation_case(case):
    if case["matrix"] in ("throw-area", "continuations", "corner-ai-pass", "corner-home-pass", "corner-contacts", "corner-shot", "corner-keeper", "foul-plain", "foul-regional", "goal-recovery", "foul-wall", "restart-free"):
        return case
    return {**case, "origin_matrix": case["matrix"], "matrix": "continuations"}


def record_control_setup(trace, recorder, case, target=False, score=False):
    case = continuation_case(case)
    m = trace.memory
    require(trace.at() == (31, 0xe0df), "Control comparison requires the actual E0DF handoff")
    before = bytes(m.ram[:2048])
    trace.advance({(31, 0xe233)})
    recorder.observation(trace, case, "control command coalesces actual E233 presentation/map entry")
    trace.advance({(31, 0xe266)})
    recorder.observation(trace, case, "control command coalesces actual E233 numeric exitE266")
    trace.advance({(31, 0xe145)})
    after = bytes(m.ram[:2048])
    require(all(before[a] == after[a] for a in (0x616, 0x612, 0x43d, 0x61b, 0x634, 0x636)),
            "Actual control setup changed inactive cursor/result/defense/flag or ball fractions")
    recorder.add("control", trace, case, "actual-control-readyE145", target=target, score=score)
    recorder.coverage[f"{case['matrix']}-control-ready"] += 1


def record_area_and_control(trace, recorder, case, blocked, score=False,
                            receipt_entry=(30, 0xde88), receipt_return=(30, 0xde8b), receipt_script=28):
    case = continuation_case(case)
    require(trace.at() == ((26, 0x8c31) if blocked else receipt_entry),
            "Area comparison requires the actual blocked or named-receipt caller")
    m = trace.memory
    before = bytes(m.ram[:2048])
    trace.advance({(26, 0x8b4a)})
    recorder.observation(trace, case, "actual8B4A rectangle gate before its selected branch")
    no_area = (26, 0x8c34) if blocked else receipt_return
    stop = trace.advance({(26, 0x8b73), no_area})
    recorder.add("area-route", trace, case,
                 "numeric-area-ready8B73" if stop == (26, 0x8b73) else "noarea-script-pending", score=score)
    require(all(before[a] == m[a] for a in (0x616, 0x612, 0x43d, 0x61b, 0x634, 0x636)),
            "Area gate changed inactive cursor/result/defense/flag or ball fractions")
    if stop == (26, 0x8b73):
        require(m[0x61a] == 255, "Actual area setup failed to set selection counter255")
        recorder.coverage[f"{case['matrix']}-area-ready"] += 1
        recorder.coverage[f"{case['matrix']}-area-route-{m[0x621]}"] += 1
        recorder.observation(trace, case, "numeric area counter061A255 represented by KeeperAreaContext")
        return True
    recorder.coverage[f"{case['matrix']}-noarea"] += 1
    # Named receipt requests28; blocked recovery requests44 and then runs8E86.
    # These fixtures use game mode1; no unobserved story branch is bypassed.
    require(m[0x446] != 4, "Story-mode noarea continuation is outside this matrix")
    trace.advance({(31, 0xe0df)})
    recorder.coverage[f"{case['matrix']}-script-{44 if blocked else receipt_script}-ack"] += 1
    recorder.add("area-ack " + presentation_observation(m, False), trace, case,
                 "script44-controlE0DF" if blocked else f"script{receipt_script}-controlE0DF", score=score)
    record_control_setup(trace, recorder, case, score=score)
    return False


def throw_area_configurations():
    for side, x, bottom, nominal_area, variant in itertools.product(
            (0, 11), (52, 196), (False, True), (False, True), (0, 2)):
        for prefix in ((0, 5 if side == 0 else 4) if nominal_area else (0,)):
            yield dict(matrix="throw-area", family="routes", side=side, x=x, bottom=bottom,
                       nominal_area=nominal_area, variant=variant, prefix=prefix, retained_action=1)
    for side, x, prefix_kind, action in itertools.product((0, 11), (52, 196), (0, 1), (0, 2)):
        yield dict(matrix="throw-area", family="retained-action02", side=side, x=x, bottom=False,
                   nominal_area=True, variant=0, prefix=(5 if side == 0 else 4) if prefix_kind else 0,
                   retained_action=action)


def throw_area_chains(prg, base, recorder):
    for case in throw_area_configurations():
        recorder.current_case = case
        side, x, bottom = case["side"], case["x"], case["bottom"]
        raw = constructed_input(base, side, 20, 124)
        raw[0x635], raw[0x637] = x, 184 if bottom else 72
        raw[0x44e], raw[0x43b] = case["variant"], case["retained_action"]
        # Use the owning private provider solely to choose a controlled home
        # receiver different from the taker BEFORE the actual caller executes.
        probe = BoundedTrace(prg, raw)
        index = int(bool(x & 128)) + 2 * int(bottom)
        if side == 11:
            index ^= 3
        taker = probe.memory[0x92ea + index] + side
        recipient = (6 if taker != 6 else 7) if side == 0 else 12
        rx = x + (8 if x == 52 else -8)
        ry = ((148 if bottom else 108) if side == 0 else (156 if bottom else 100)) if case["nominal_area"] else (172 if bottom else 84)
        for ident in (*range(1, 11), *range(12, 22)):
            record = 0x300 + 12 * ident
            raw[record + 6], raw[record + 8] = 128, 124
            raw[record + 9], raw[record + 10] = 125, 0
        record = 0x300 + 12 * recipient
        raw[record + 6], raw[record + 8] = rx, ry
        raw[record + 9] = ((rx - 48) // 8) * 12 + (ry - 80) // 8
        for ident in range(12 if side == 0 else 1, (12 if side == 0 else 1) + case["prefix"]):
            record = 0x300 + 12 * ident
            raw[record + 6], raw[record + 8] = rx, ry
            raw[record + 9] = ((rx - 48) // 8) * 12 + (ry - 80) // 8
        trace = ThrowInputTrace(prg, raw)
        trace.cpu.pc, trace.cpu.a = 0x8ca4, 0
        m = trace.memory
        if side == 0:
            inputs = [(1 if x == 52 else 2, 0)]
            if case["nominal_area"]:
                inputs += [(8 if bottom else 4, 0)] * 3
            inputs += [(0, 128)]
            trace.logical_inputs = deque(inputs)
            trace.advance({(26, 0x91fc)})
            recorder.add("throw-start " + bytes(m.ram[:2048]).hex(), trace, case, "home-target91FC", target=True)
            for held, pressed in inputs:
                stop = trace.advance({(26, 0x91fc), (26, 0x918b)}, move=True)
                recorder.add(f"throw-poll {held} {pressed}", trace, case,
                             "target-confirmed918B" if stop == (26, 0x918b) else "target-poll91FC", target=True)
            require(stop == (26, 0x918b) and not trace.logical_inputs, "Home throw did not consume every declared input")
        else:
            trace.advance({(26, 0x9298)})
            recorder.add("throw-start " + bytes(m.ram[:2048]).hex(), trace, case, "away-target9298", target=True)
            trace.advance({(26, 0x918b)})
            recorder.add("throw-poll 0 0", trace, case, "away-target-confirmed918B", target=True)
        require(m[0x5fc] == recipient, "Actual throw selected an unexpected controlled recipient")
        trace.advance({(26, 0x9190)})
        recorder.add("throw-ack " + presentation_observation(m, False), trace, case, "throw-script42-clock-ready", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9197)})
        recorder.add("throw-clock " + random_input, trace, case, "throw-clock-applied9197", target=True)
        stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
        recorder.add("begin", trace, case, "throw-flight-initialized", target=True)
        frames = 0
        while stop == (31, 0xe773):
            trace.cpu.pc = 0xe778
            frames += 1
            require(frames <= FRAME_LIMIT, "Throw numeric flight exceeded frame bound")
            stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
            recorder.add("step", trace, case, "throw-cell-callback" if stop == (31, 0xe7b4) else "throw-numeric-arrival", target=True)
            if stop == (31, 0xe7b4):
                trace.advance({(31, 0xe773)})
                recorder.add(f"cell {m[0xe2]} {m[0xe3]}", trace, case, "throw-empty-cell-selection", target=True)
                stop = (31, 0xe773)
            else:
                trace.advance({(31, 0xe7cf)})
                stop = (31, 0xe7cf)
        require(m[0x600] == 0, "True throw counter0 unexpectedly accumulated a defender")
        trace.advance({(30, 0xde88)})
        recorder.add("return", trace, case, "named-throw-receipt-area-callDE88", target=True)
        actual_area = record_area_and_control(trace, recorder, case, blocked=False)
        if case["nominal_area"] and not actual_area:
            require(side == 11 and x == 196 and bottom and m[0x441] == 12,
                    "Unexpected intended-area fixture branch change")
            recorder.coverage["throw-area-taker-self-noarea"] += 1
        require(m[0x43b] == case["retained_action"], "Throw area/control changed the retained attack action")
        recorder.coverage[f"throw-area-family-{case['family']}"] += 1
        recorder.finish_chain(trace, case, frames)


def free_target_cell(memory, rule):
    occupied = {cell(memory[0x306 + 12 * ident], memory[0x308 + 12 * ident]) for ident in range(1, 11)}
    if rule == "old-entry-cell":
        return memory[0x5fe]
    if rule in ("opponent-cell", "opponent-central-cell"):
        return next(cell(memory[0x306 + 12 * ident], memory[0x308 + 12 * ident])
                    for ident in range(12, 22)
                    if cell(memory[0x306 + 12 * ident], memory[0x308 + 12 * ident]) not in occupied and
                    (rule != "opponent-central-cell" or 80 <= memory[0x306 + 12 * ident] < 176))
    return next(target for target in (0, 11, 228, 239, 125, 130)
                if target not in occupied and target != memory[0x624])


def record_free_flight(trace, recorder, case):
    m = trace.memory
    require(m[0x5fc] == 255, "True free flight requires its actual empty-target selection")
    stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
    recorder.add("begin", trace, case, "free-flight-entry", target=True)
    frames = 0
    while stop == (31, 0xe773):
        trace.cpu.pc = 0xe778
        frames += 1
        require(frames <= FRAME_LIMIT, "Free numeric flight exceeded frame bound")
        stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
        recorder.add("step", trace, case, "free-flight-step", target=True)
        if stop == (31, 0xe7b4):
            random_input = f"{m[0xe2]} {m[0xe3]}"
            trace.advance({(31, 0xe773)})
            recorder.add("cell " + random_input, trace, case, "free-flight-cell-selection", target=True)
            stop = (31, 0xe773)
    require(m[0x600] == 0, "Declared free fixture unexpectedly developed an arrival contact")
    trace.advance({(30, 0xde96)})
    recorder.observation(trace, case, "actual free-recipient DE96 race entry, not named-receipt DE82")
    stop = trace.advance({(30, 0xdeb5)})
    rounds = 0
    while stop == (30, 0xdeb5):
        rounds += 1
        require(rounds <= 256, "Original byte-count free race exceeded256 rounds")
        recorder.observation(trace, case, "actual DEB5 numeric race round; no presentation/NMI wait")
        stop = trace.advance({(30, 0xdeb5), (30, 0xdf1c), (30, 0xded4)}, move=True)
    recorder.coverage[f"restart-free-family-{case['family']}"] += 1
    if stop == (30, 0xdf1c):
        script = 28 if m[0x5fb] == case["side"] else 62
        recorder.add("return", trace, case, "free-winner-actual-area-callDF1C-before-script", target=True)
        recorder.coverage[f"restart-free-winner-script-{script}"] += 1
        record_area_and_control(trace, recorder, case, blocked=False, receipt_entry=(30, 0xdf1c),
                                receipt_return=(30, 0xdf1f), receipt_script=script)
    else:
        recorder.add("return", trace, case, "free-timeout-script52-pendingDED4", target=True)
        recorder.coverage["restart-free-timeout"] += 1
        trace.advance({(26, 0x801b)})
        recorder.add("corner-ack " + presentation_observation(m), trace, case,
                     "free-timeout52-ack-actual801B", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x8c31)})
        recorder.add("corner-random " + random_input, trace, case,
                     "free-timeout-no-jitter-recovery8C31", target=True)
        record_area_and_control(trace, recorder, case, blocked=True)
    recorder.coverage["restart-free-over-five-rounds"] += int(rounds > 5)
    return frames


def record_corner_home_target(trace, recorder, case, command_prefix="corner", target_done=(26, 0x9335)):
    m = trace.memory
    for held, pressed in ((2, 2), (0, 128)):
        trace.logical_inputs[0xd5e5] = deque([(held, pressed)])
        stop = trace.advance({(30, 0xd5e5), (30, 0xd7e8)}, move=True)
        recorder.add(f"{command_prefix}-poll {held} {pressed}", trace, case,
                     "pass-script56-pending" if stop[1] == 0xd7e8 else "action-pollD5E5", target=True)
    require(stop == (30, 0xd7e8), "Home corner did not request its actual pass target opening")
    trace.advance({(30, 0xd80a)})
    recorder.add(command_prefix + "-ack " + presentation_observation(m), trace, case, "target-pollD80A", target=True)
    record = 0x300 + 12 * 6
    target = (free_target_cell(m, case["free_target_rule"]) if "free_target_rule" in case else
              ((m[record + 6] - 48) // 8) * 12 + (m[record + 8] - 80) // 8)
    require(target != m[0x624] or "free_target_rule" in case,
            "Named home corner must perform an actual movement/candidate scan")
    for _ in range(50):
        current = m[0x624]
        if current == target:
            break
        direction = ((1 if current // 12 < target // 12 else 2) if current // 12 != target // 12
                     else (4 if current % 12 < target % 12 else 8))
        trace.logical_inputs[0xd80a] = deque([(direction, 0)])
        trace.advance({(30, 0xd80a)}, move=True)
        recorder.add(f"{command_prefix}-poll {direction} 0", trace, case, "target-grid-moveD80A", target=True)
    else:
        raise RuntimeError("Home corner target traversal exceeded its bound")
    trace.logical_inputs[0xd80a] = deque([(0, 128)])
    stop = trace.advance({(30, 0xd879), target_done}, move=True)
    recorder.add(command_prefix + "-poll 0 128", trace, case,
                 "target-multipleD879" if stop[1] == 0xd879 else f"target-confirmed{target_done[1]:04X}", target=True)
    if stop == (30, 0xd879):
        trace.logical_inputs[0xd879] = deque([(0, 128)])
        trace.advance({target_done}, move=True)
        recorder.add(command_prefix + "-poll 0 128", trace, case, f"multiple-confirmed{target_done[1]:04X}", target=True)
    require(m[0x5fc] == (255 if "free_target_rule" in case else 6),
            "Actual home target changed its declared named/free recipient")


def corner_contact_configurations():
    for side, y in ((0, 84), (11, 172)):
        for level, codes in ((0, [0, 0, 0, 0]), (2, [1, 1, 1, 2]), (15, [3])):
            yield dict(matrix="corner-contacts", side=side, y=y, first=14, second=214,
                       defender_level=level, remaining=180, extra=0, expected_results=codes)
        yield dict(matrix="corner-contacts", side=side, y=y, first=14, second=214,
                   defender_level=0, remaining=19, extra=0, expected_results=[0, 0, 0], period_end=True)
    for side, pair, level in itertools.product((0, 11), ((153, 141), (160, 157)), (0, 15)):
        yield dict(matrix="corner-contacts", side=side, y=172 if side == 11 and pair[0] == 160 else 84,
                   first=pair[0], second=pair[1], defender_level=level, remaining=180, extra=0,
                   expected_results=[2] if level == 0 else [3])
    for side, y in itertools.product((0, 11), (84, 172)):
        yield dict(matrix="corner-contacts", side=side, y=y, first=188, second=195,
                   defender_level=0, remaining=180, extra=0, expected_results=[])


def record_restart_contacts(trace, recorder, case, shot=False):
    m = trace.memory
    matrix = case["matrix"]
    prefix_count = m[0x600]
    require(prefix_count > 0 and case["expected_results"], "Corner contact matrix lost its actual nonempty prefix")
    trace.advance({(26, 0x8845)})
    recorder.add("return", trace, case, "arrival-prefix-reset-and-wait8845", target=True)
    for index, expected_code in enumerate(case["expected_results"]):
        require(m[0x616] == index and m[0x44e] == 0, "Corner contact wait lost actual cursor/variant0")
        if index:
            trace.advance({(26, 0x8845)})
            recorder.add("contact-wait", trace, case, "wait-complete8845", target=True)
        trace.advance({(26, 0x886d)})
        recorder.add("contact-prepare " + presentation_observation(m), trace, case, "prepared886D", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x8870)})
        code = trace.cpu.y
        require(code == expected_code and m[0x612] == code, "Genuine corner comparison outcome changed")
        recorder.coverage[f"{matrix}-result-{code}"] += 1
        recorder.coverage[f"{matrix}-side-{case['side']}-result-{code}"] += 1
        recorder.add("contact-compare " + random_input, trace, case, "compared8870", target=True)
        trace.advance({(26, (0x8169, 0x819c, 0x88bb, 0x88d5)[code])})
        observed = presentation_observation(m)
        recorder.observation(trace, case, "actual post-script11 before corner XP/loss/status/clock/movement")
        target = ((26, 0x888a if index + 1 == prefix_count else 0x8840) if code < 2 else
                  (26, 0x81ed if code == 2 else 0x88e5))
        stop = trace.advance({target, (30, 0xd214), (30, 0xda98)})
        recorder.add("contact-result " + observed, trace, case,
                     "added-time-pendingD214" if stop[1] == 0xd214 else "contact-tail", target=True)
        if stop == (30, 0xd214):
            recorder.coverage[f"{matrix}-added-time"] += 1
            before = bytes(m.ram[:2048])
            trace.advance({(30, 0xd21f)})
            require(before[0x454:0x469] == bytes(m.ram[0x454:0x469]) and
                    before[0x61c:0x61e] == bytes(m.ram[0x61c:0x61e]) and
                    before[0x5f7:0x5fa] == bytes(m.ram[0x5f7:0x5fa]),
                    "Corner added-time acknowledgement repeated XP/loss/clock")
            recorder.add("contact-ack " + presentation_observation(m), trace, case, "clock-resumedD21F", target=True)
            random_input = f"{m[0xe2]} {m[0xe3]}"
            stop = trace.advance({target, (30, 0xda98)})
            recorder.add("contact-tail " + random_input, trace, case, "resumed-contact-tail", target=True)
        if stop == (30, 0xda98):
            require(case.get("period_end") and index + 1 == len(case["expected_results"]),
                    "Declared corner-contact period-end boundary changed")
            recorder.coverage[f"{matrix}-period-end"] += 1
            return
        if code == 2:
            random_input = f"{m[0xe2]} {m[0xe3]}"
            trace.advance({(26, 0x8ca4)})
            require(trace.cpu.a == 0, "Actual corner blocked recovery did not enter8CA4 with A0")
            recorder.observation(trace, case, "actual8C8C A0 input to8CA4 before classification/cleanup")
            stop = trace.advance({(26, 0x8c31), (26, 0x911c), (26, 0x92ee), (26, 0x955e)})
            if stop != (26, 0x8c31):
                if not shot:
                    require(stop == (26, 0x92ee) and case["side"] == 11 and
                            ((case["first"] == 14 and case["defender_level"] == 2) or
                             (case["first"] == 153 and case["defender_level"] == 0)),
                            "Declared corner blocked recovery boundary changed")
                # The new restart context has no captured unused target scratch.
                # Keep comparing every represented physical core byte; do not
                # invent knownness for the old626/627/candidate RAM at this cut.
                recorder.add("contact-recover " + random_input, trace, case,
                             f"new-boundary-options-pending{stop[1]:04X}", target=False)
                recorder.coverage[f"{matrix}-outside-new-{'corner' if stop[1] == 0x92ee else 'throw' if stop[1] == 0x911c else 'goal'}"] += 1
                break
            recorder.add("contact-recover " + random_input, trace, case, "blocked-recovery-area8C31", target=True)
            record_area_and_control(trace, recorder, case, blocked=True)
            break
        if code == 3:
            trace.advance({(31, 0xe0df)})
            recorder.observation(trace, case, "corner interception E0DF after actual terminal88E5")
            record_control_setup(trace, recorder, case, target=True)
            break
    else:
        require(m[0x600] == 0, "Corner nonterminal contact loop failed to clear actual prefix")
        if shot:
            trace.advance({(30, 0xdd11)})
            require((m[0x101 + trace.cpu.sp] & 1) == case["approach_carry"], "Shot loop lost DD08 saved carry")
            recorder.observation(trace, case, "actual DD11 saved approach flag after complete shot defender loop")
            trace.advance({(30, 0xdd12)})
            require((trace.cpu.p & 1) == case["approach_carry"], "Actual DD11 PLP did not restore approach carry")
            stop = trace.advance({(26, 0x8006), (26, 0x8018), (26, 0x801b)})
            recorder.add("return", trace, case, f"actual-shot-return-dispatch{stop[1]:04X}", target=True)
            recorder.coverage[f"{matrix}-dispatch-{stop[1]:04X}"] += 1
        else:
            trace.advance({(30, 0xde88)})
            recorder.add("return", trace, case, "named-receipt-after-contactDE88", target=True)
            record_area_and_control(trace, recorder, case, blocked=False)


def throw_free_chains(prg, base, recorder):
    for x, bottom, distance in itertools.product((52, 196), (False, True), (77, 0)):
        case = dict(matrix="restart-free", family="throw", side=0, x=x, bottom=bottom,
                    first=0, second=156, declared_retained_distance_before8CA4=distance)
        recorder.current_case = case
        raw = constructed_input(base, 0, 0, 124)
        raw[0x62b] = distance
        raw[0x635], raw[0x637], raw[0x5fe] = x, 184 if bottom else 72, 255
        trace = ThrowInputTrace(prg, raw)
        trace.cpu.pc, trace.cpu.a = 0x8ca4, 0
        trace.logical_inputs = deque([(0, 128)])
        m = trace.memory
        trace.advance({(26, 0x91fc)})
        recorder.add("throw-start " + bytes(m.ram[:2048]).hex(), trace, case, "free-throw-target91FC", target=True)
        trace.advance({(26, 0x918b)})
        recorder.add("throw-poll 0 128", trace, case, "actual-free-throw-target918B", target=True)
        require(m[0x5fc] == 255, "Genuine home throw no longer chooses free255")
        trace.advance({(26, 0x9190)})
        recorder.add("throw-ack " + presentation_observation(m, False), trace, case,
                     "free-throw-clock-ready9190", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9197)})
        recorder.add("throw-clock " + random_input, trace, case, "free-throw-clock-complete9197", target=True)
        frames = record_free_flight(trace, recorder, case)
        require(not trace.logical_inputs, "Free throw left an unconsumed actual input")
        recorder.finish_chain(trace, case, frames)


def corner_editor_chains(prg, base, recorder):
    for side in (0, 11):
        case = dict(matrix="corner-editor", side=side, y=84, first=5, second=156)
        recorder.current_case = case
        raw = fixture(base, 0, side, 1)
        raw[0x441], raw[0x5fb] = side + 1, side
        raw[0x635], raw[0x637] = (216 if side == 0 else 40), 84
        raw[0x306], raw[0x38a], raw[0x308], raw[0x38c] = 60, 196, 109, 149
        raw[0x307], raw[0x38b] = 91, 83
        raw[0x616], raw[0x612], raw[0x625], raw[0x61b], raw[0x43d] = 5, 3, 7, 1, 6
        raw[0x634], raw[0x636], raw[0x62b] = 17, 211, 77
        raw[0xe2], raw[0xe3], raw[0x615] = 5, 156, 0
        put_word(raw, 0x5f7, 180)
        raw[0x5f9] = 0
        for ident in range(12, 22):
            raw[0x300 + 12 * ident] = 23
        trace = MenuInputTrace(prg, raw)
        trace.cpu.pc, trace.cpu.a = 0x8ca4, 0
        m = trace.memory
        if side == 0:
            trace.logical_inputs[0x9e7c] = deque([(0, 128)])
        trace.advance({(26, 0x92fb)})
        recorder.add("corner-start " + bytes(m.ram[:2048]).hex(), trace, case, "position92FB", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9e7c)} if side == 0 else {(26, 0x9318)})
        recorder.add("corner-position " + random_input, trace, case, "taker-opening", target=True)
        if side == 0:
            trace.advance({(26, 0x9318)}, move=True)
            recorder.add("corner-taker 0 128", trace, case, "taker-selected", target=True)
        trace.advance({(26, 0x9c2c)})
        recorder.add("corner-formation", trace, case, "confirmation", target=True)
        trace.logical_inputs[0x9c2c] = deque([(0, 4), (0, 128)])
        trace.advance({(26, 0x9c2c)}, move=True)
        recorder.add("corner-confirm 0 4", trace, case, "editor-choice-highlight", target=True)
        trace.advance({(30, 0xc54e)}, move=True)
        require(trace.cpu.a == 56, "Actual editor did not request script56")
        recorder.add("corner-confirm 0 128", trace, case, "editor-script56-pending", target=True)
        trace.advance({(26, 0x9c5f)})
        observed = presentation_observation(m)
        trace.advance({(26, 0x9c72)})
        recorder.add("corner-ack " + observed, trace, case, "editor-options568", target=True)
        trace.logical_inputs[0x9c72] = deque([(0, 128)])
        trace.advance({(26, 0x9cae)}, move=True)
        recorder.add("corner-poll 0 128", trace, case, "editor-player569", target=True)
        target = cell(m[0x306 + 12 * 6], m[0x308 + 12 * 6])
        for _ in range(50):
            current = m[0x624]
            if current == target:
                break
            direction = ((1 if current // 12 < target // 12 else 2) if current // 12 != target // 12
                         else (4 if current % 12 < target % 12 else 8))
            trace.logical_inputs[0x9cae] = deque([(0, direction)])
            trace.advance({(26, 0x9cae)}, move=True)
            recorder.add(f"corner-poll 0 {direction}", trace, case, "editor-player-cursor", target=True)
        else:
            raise RuntimeError("Editor player traversal exceeded its bound")
        require(m[0x5fc] == 6, "Actual editor must select editable player6")
        for commit in (False, True):
            trace.logical_inputs[0x9cae] = deque([(0, 128)])
            trace.advance({(26, 0x9ce5)}, move=True)
            recorder.add("corner-poll 0 128", trace, case, "editor-move570", target=True)
            trace.logical_inputs[0x9ce5] = deque([(0, 2), (0, 128 if commit else 64)])
            trace.advance({(26, 0x9ce5)}, move=True)
            recorder.add("corner-poll 0 2", trace, case, "editor-player-position-move", target=True)
            trace.advance({(26, 0x9c72) if commit else (26, 0x9cae)}, move=True)
            recorder.add("corner-poll 0 " + ("128" if commit else "64"), trace, case,
                         "editor-commit-options568" if commit else "editor-cancel-restores-position", target=True)
        trace.logical_inputs[0x9c72] = deque([(0, 4), (0, 128)])
        trace.advance({(26, 0x9c72)}, move=True)
        recorder.add("corner-poll 0 4", trace, case, "editor-exit-highlight", target=True)
        trace.advance({(30, 0xd5e5)} if side == 0 else {(26, 0x9335)}, move=True)
        recorder.add("corner-poll 0 128", trace, case, "editor-finished-owning-route", target=True)
        require(not any(trace.logical_inputs.values()), "Editor did not consume all declared actual input")
        recorder.finish_chain(trace, case, 0)


def record_goal_after_score(trace, recorder, case, tactics=False):
    """Continue an actual85B7 scored caller through its real options inputs."""
    m = trace.memory
    require(trace.at() == (26, 0x85b7), "Scored continuation requires actual85B7 before48")
    trace.advance({(26, 0x85bc)})
    command = "runtime 1 0 0 " + presentation_observation(m)
    recorder.observation(trace, case, "actual script48 postconditions before987B options")
    trace.advance({(26, 0x98a7)})
    recorder.add(command, trace, case, "goal-options-first-poll98A7", target=True, score=True)
    trace.consumers = {**trace.consumers, 0x98ac: 0x98a7}
    if tactics:
        trace.logical_inputs[0x98a7] = deque([(0, 4), (128, 128)])
        for held, pressed, target in ((0, 4, (26, 0x98a7)), (128, 128, (26, 0x98d5))):
            command = f"runtime 0 {held} {pressed} " + presentation_observation(m)
            trace.advance({target}, move=True)
            recorder.add(command, trace, case,
                         "actual-tactics-entry98D5" if target[1] == 0x98d5 else "actual-options-tactics-highlight98A7",
                         target=True, score=True)
        require(m[0x624] == 0, "Actual tactics entry failed to clear physical624")
        recorder.coverage[f"{case['matrix']}-tactics-entry"] += 1
        return
    trace.logical_inputs[0x98a7] = deque([(128, 128)])
    command = "runtime 0 128 128 " + presentation_observation(m)
    trace.advance({(26, 0x85bf)}, move=True)
    recorder.add(command, trace, case, "goal-options-confirmed85BF", target=True, score=True)
    for stage, target in (("goal-side-newkeeper-kickoffflag85DD", (26, 0x85dd)),
                          ("goal-kickoff-cleanup-beforeDAE9", (30, 0xdae9)),
                          ("goal-kickoff-receiver-beforeDB0B", (30, 0xdb0b)),
                          ("goal-kickoff-ball-beforeDB0E", (30, 0xdb0e))):
        command = "runtime 0 0 0 " + presentation_observation(m)
        trace.advance({target})
        recorder.add(command, trace, case, stage, target=True, score=True)
    trace.advance({(31, 0xe0df)})
    recorder.add("runtime 1 0 0 " + presentation_observation(m), trace, case,
                 "goal-kickoff-display-ack-E0DF", target=True, score=True)
    command = "runtime 0 0 0 " + presentation_observation(m)
    trace.advance({(31, 0xe145)})
    recorder.add(command, trace, case, "goal-kickoff-control-readyE145", target=True, score=True)
    recorder.coverage[f"{case['matrix']}-control-ready"] += 1
    recorder.coverage[f"{case['matrix']}-scored-to-control"] += 1


def record_corner_keeper(trace, recorder, case):
    m = trace.memory
    outlet_frames = 0
    require(trace.at() == (26, 0x8006), "Ordinary keeper continuation requires actual DD11/8006")
    command = "runtime 0 0 0 " + presentation_observation(m)
    trace.advance({(26, 0x8509)})
    recorder.add(command, trace, case, "actual-normal-keeper-prefix8509", target=True)
    if case["side"] == 11:
        direction = case["keeper_direction"]
        trace.logical_inputs[0xd2b4] = deque([(direction, direction), (0, 128)])
        trace.advance({(30, 0xd2b4)})
        recorder.add("runtime 1 0 0 " + presentation_observation(m), trace, case,
                     "actual-keeper-script50-ack-first-pollD2B4", target=True)
        for held, pressed in ((direction, direction), (0, 128)):
            command = f"runtime 0 {held} {pressed} " + presentation_observation(m)
            trace.advance({(30, 0xd2b4), (26, 0x8599)}, move=True)
            recorder.add(command, trace, case, "actual-human-keeper-poll-or-compared8599", target=True)
    else:
        command = "runtime 0 0 0 " + presentation_observation(m)
        trace.advance({(26, 0x852f)})
        recorder.observation(trace, case, "actual AI selector2 ordinary keeper choice before stat/energy preparation")
        trace.advance({(26, 0x8599)})
        recorder.add(command, trace, case, "actual-AI-keeper-compared8599-before9", target=True)
    require(trace.at() == (26, 0x8599) and m[0x43d] <= 1 and m[0x43e] == 0,
            "Ordinary keeper fixture selected an unsupported special action/subtype")
    code = m[0x612]
    require(code == case["expected_keeper_result"], "Actual ordinary keeper outcome coverage changed")
    recorder.coverage[f"corner-keeper-save-result-{code}"] += 1
    recorder.coverage[f"corner-keeper-action-{m[0x43d]}"] += 1
    trace.advance({(26, 0x85ac), (26, 0x8605), (26, 0x861c), (26, 0x8646)})
    observed = presentation_observation(m)
    observed_move_flags = m[0x443]
    recorder.observation(trace, case, "actual post-script9 before outcome XP/score/timer/penalty/ownership work")
    target = (26, 0x85b7) if code < 2 else (26, 0x8bdf) if code == 2 else (
        (30, 0xc633) if m[0x43d] == 0 else (26, 0x8be5))
    trace.advance({target})
    recorder.add(f"runtime-post 1 0 0 {observed} {observed_move_flags}", trace, case,
                 "actual-keeper-goal-XP-score85B7" if code < 2 else
                 "actual-keeper-rebound8BDF-before-jitter" if code == 2 else
                 "actual-keeper-catchC633-before-outlet" if target == (30, 0xc633) else
                 "actual-keeper-punch8BE5-skips-jitter", target=code < 2)
    recorder.coverage[f"corner-keeper-tail-{target[1]:04X}"] += 1
    if code < 2:
        record_goal_after_score(trace, recorder, case)
    elif target != (30, 0xc633):
        command = "runtime 0 0 0 " + presentation_observation(m)
        stop = trace.advance({(26, 0x8c31), (26, 0x92ee)})
        recorder.add(command, trace, case,
                     "actual-keeper-recovery-new-boundary92EE" if stop == (26, 0x92ee) else
                     "actual-keeper-recovery-area-call8C31")
        if stop == (26, 0x8c31):
            record_area_and_control(trace, recorder, case, blocked=True, score=True)
        else:
            recorder.coverage["corner-keeper-recovery-outside"] += 1
    elif target == (30, 0xc633):
        # DDFD reads the CURRENT keeperY, which is not a historical formation
        # coordinate and is explicitly supplied at this strict boundary.
        keeper = m[0x5fb]
        keeper_y = m[0x308 + 12 * keeper]
        unchanged_clock = (word(m, 0x5f7), m[0x5f9])
        unchanged_stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        unchanged_xp = bytes(m.ram[0x454:0x46a])
        command = f"runtime-outlet 0 0 0 {presentation_observation(m)} {keeper_y}"
        trace.advance({(30, 0xde38)})
        recorder.add(command, trace, case, "actual-keeper-outlet-DDFD-before58-DE38")
        require(m[0x441] == keeper and m[0x637] == keeper_y and m[0x43b] == 1 and m[0x43c] == 0 and m[0x628] == 0,
                "Actual keeper outlet lost current keeper snap/action/auxiliary writes")
        trace.advance({(30, 0xde3d)})
        observed = presentation_observation(m)
        recorder.observation(trace, case, "actual script58 postcondition before counter26/E059/DF8B, no clock or preparation")
        trace.advance({(30, 0xde69)})
        recorder.add("corner-ack " + observed, trace, case, "actual-keeper-outlet-target-distance-flag-DE69", target=True)
        require(m[0x61a] == 26 and m[0x61b] == 1, "Actual keeper outlet counter/flag changed")
        recorder.add(f"assert-flight {m[0x61a]} {m[0x62b]} {m[0x638]}", trace, case,
                     "read-only-decoded-flight-metadata-assertion", target=True)
        command = "runtime 0 0 0 " + presentation_observation(m)
        stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
        recorder.add(command, trace, case, "actual-keeper-outlet-runtime-flight-entry", target=True)
        while stop == (31, 0xe773):
            trace.cpu.pc = 0xe778
            outlet_frames += 1
            require(outlet_frames <= FRAME_LIMIT, "Keeper outlet numeric flight exceeded frame bound")
            stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
            recorder.add("step", trace, case, "actual-keeper-outlet-flight-step", target=True)
            if stop == (31, 0xe7b4):
                random_input = f"{m[0xe2]} {m[0xe3]}"
                trace.advance({(31, 0xe773)})
                recorder.add("cell " + random_input, trace, case, "actual-keeper-outlet-cell-selection", target=True)
                stop = (31, 0xe773)
        require(m[0x600] == 0, "Declared keeper outlet fixture developed an actual contact")
        trace.advance({(30, 0xde88)})
        recorder.add("return", trace, case, "actual-keeper-outlet-named-receipt-DE88", target=True)
        record_area_and_control(trace, recorder, case, blocked=False, score=True)
        require((word(m, 0x5f7), m[0x5f9]) == unchanged_clock and
                [word(m, 0x301 + 12 * ident) for ident in range(22)] == unchanged_stamina and
                bytes(m.ram[0x454:0x46a]) == unchanged_xp,
                "Keeper outlet repeated clock, energy or XP")
        recorder.coverage["corner-keeper-outlet-to-control"] += 1
    return outlet_frames


def corner_pass_chains(prg, base, recorder, home=False, contacts=False, shots=False, keepers=False, free=False):
    matrix, side = ("corner-home-pass", 0) if home else ("corner-ai-pass", 11)
    first_values = (0, 7, 20, 255) if home else (0, 7, 8, 20, 128, 255)
    shot_codes = {0: [0, 0], 2: [1, 1], 4: [1, 1], 8: [1, 2], 15: [2], 32: [3]}
    cases = ((dict(matrix="corner-shot", side=side, y=y, first=3, second=157, defender_level=level,
                   expected_results=shot_codes[level])
              for side, y, level in itertools.product((0, 11), (84, 172), shot_codes)) if shots else
             corner_contact_configurations() if contacts else
             (dict(matrix=matrix, side=side, y=y, first=first, second=156, team=3)
              for y, first in itertools.product((84, 172), first_values)))
    if keepers:
        shots = True
        cases = [dict(matrix="corner-keeper", side=side, y=84, first=3, second=157,
                      defender_level=0, expected_results=[0, 0], actor_level=actor_level,
                      keeper_level=keeper_level, keeper_direction=direction, expected_keeper_result=result)
                 for side, actor_level, keeper_level, direction, result in (
                     (0, 0, 4, 0, 2), (0, 0, 15, 0, 3), (0, 0, 0, 0, 0), (0, 27, 32, 0, 1),
                     (11, 0, 0, 1, 0), (11, 0, 4, 8, 2), (11, 0, 15, 1, 3), (11, 0, 15, 8, 3))]
    if free:
        cases = [dict(matrix="restart-free", family="corner", side=0, y=y, first=5, second=156,
                      free_target_rule=rule)
                 for y, rule in itertools.product((84, 172), (
                     "empty-cell", "old-entry-cell", "opponent-cell", "opponent-central-cell"))]
    for case in cases:
        matrix, side, y, first = case["matrix"], case["side"], case["y"], case["first"]
        home = side == 0
        recorder.current_case = case
        raw = fixture(base, 0, side, 1)
        raw[0x441], raw[0x5fb] = side + 1, side
        raw[0x635], raw[0x637] = 216 if home else 40, y
        raw[0x306], raw[0x38a], raw[0x308], raw[0x38c] = 60, 196, 109, 149
        raw[0x307], raw[0x38b] = 91, 83
        raw[0x616], raw[0x612], raw[0x625], raw[0x61b], raw[0x43d] = 5, 3, 7, 1, 6
        raw[0x634], raw[0x636], raw[0x62b] = 17, 211, 77
        raw[0xe2], raw[0xe3], raw[0x615] = first, case["second"], 0
        put_word(raw, 0x5f7, case.get("remaining", 180))
        raw[0x5f9] = case.get("extra", 0)
        # Ordinary player profiles are controlled before the actual dispatcher;
        # no action, recipient, power, position or outcome is injected later.
        for ident in range(12, 22):
            raw[0x300 + 12 * ident] = 23
        if (home and not free) or contacts or shots:
            for ident in range(1, 11):
                raw[0x300 + 12 * ident] = 23
        if contacts or shots:
            for ident in (*range(1, 11), *range(12, 22)):
                raw[0x303 + 12 * ident] = case["defender_level"] if (ident < 11) != home else 0
        if keepers:
            raw[0x303 + 12 * (1 if home else 20)] = case["actor_level"]
            raw[0x303 + 12 * (side ^ 11)] = case["keeper_level"]
            # Away AI profile8A62 subtracts35 as a BYTE. Raw12 from the generic
            # fixture would wrap to row233 outside its221-row profile domain.
            # Use the actual TEAM3 generic keeper, supplied before8CA4.
            if home:
                raw[0x384] = 0
                # 8A75 also treats record+1 bit7 as alternate-type metadata.
                # 400 (90/01) would select invalid effective AI type1; use
                # the established positive100/00 generic-keeper record.
                put_word(raw, 0x385, 100)
            case["keeper_raw_type"] = raw[0x300 + 12 * (side ^ 11)]
        trace = MenuInputTrace(prg, raw)
        trace.cpu.pc, trace.cpu.a = 0x8ca4, 0
        trace.logical_inputs[0x9c2c] = deque([(0, 128)])
        if home:
            trace.logical_inputs[0x9e7c] = deque([(0, 128)])
        m = trace.memory
        trace.advance({(26, 0x92fb)})
        require(m[0x430] <= 4, "Corner captured inactive candidate count exceeds current representation")
        recorder.add(("corner-keeper-start " if keepers else "corner-start ") + bytes(m.ram[:2048]).hex(),
                     trace, case, "position92FB", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9e7c) if home else (26, 0x9318)})
        recorder.add("corner-position " + random_input, trace, case,
                     "taker-poll9E7C" if home else "selected9318", target=True)
        if home:
            trace.advance({(26, 0x9318)}, move=True)
            recorder.add("corner-taker 0 128", trace, case, "taker-confirmed9318", target=True)
        trace.advance({(26, 0x9c2c)})
        recorder.add("corner-formation", trace, case, "confirmation9C2C", target=True)
        trace.advance({(30, 0xd5e5) if home else (26, 0x9335)}, move=True)
        recorder.add("corner-confirm 0 128", trace, case,
                     "action-pollD5E5" if home else "attack-prepare-pending9335", target=True)
        if home:
            if shots:
                for held, pressed in ((1, 1), (0, 128)):
                    trace.logical_inputs[0xd5e5] = deque([(held, pressed)])
                    trace.advance({(30, 0xd5e5), (26, 0x9335)}, move=True)
                    recorder.add(f"corner-poll {held} {pressed}", trace, case, "ordinary-shot-action-poll", target=True)
                require(trace.at() == (26, 0x9335), "Actual home shot did not reach once-only preparation")
            else:
                record_corner_home_target(trace, recorder, case)
        actor = 1 if home else 20
        require(m[0x43b] == (0 if shots else 1) and m[0x441] == actor, "Genuine corner changed ordinary action/taker")
        stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9338)})
        recorder.add("corner-prepare " + random_input, trace, case, "once-prepared9338", target=True)
        require(m[0x43c] == (128 if first < 8 else 0), "Corner actual 8F72 subtype threshold changed")
        prepared_stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        require(all(before == after for ident, (before, after) in enumerate(zip(stamina, prepared_stamina)) if ident != actor),
                "Corner preparation changed another player's stamina")
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9342)})
        recorder.add("corner-clock " + random_input, trace, case, "clock-applied9342", target=True)
        require(word(m, 0x5f7) == case.get("remaining", 180) - 18 and m[0x5f9] == 1,
                "Actual corner once-only18/+1 clock changed")
        if shots:
            trace.advance({(26, 0x934c)})
            trace.advance({(30, 0xc54e)})
            require(trace.cpu.a == 37, "Actual ordinary corner shot did not request script37")
            recorder.add("corner-delivery", trace, case, "actual-script37-requestC54E", target=True)
            trace.advance({(26, 0x9351)})
            observed = presentation_observation(m)
            recorder.observation(trace, case, "actual post-script37 before counter102/DD02 approach")
            trace.advance({(30, 0xdd0e)})
            case["approach_carry"] = m[0x101 + trace.cpu.sp] & 1
            recorder.add("corner-ack " + observed, trace, case, "shot-flight-setupDD0E", target=True)
            require(m[0x61a] == 102 and m[0x61b] == 0, "Actual ordinary corner shot counter/flag changed")
        else:
            trace.advance({(26, 0x9359)})
            recorder.add("corner-delivery", trace, case, "script38-pending9359", target=True)
            trace.advance({(30, 0xde69)})
            recorder.add("corner-ack " + presentation_observation(m), trace, case, "flight-setupDE69", target=True)
            require(m[0x61a] == 77 and m[0x61b] == 1 and (home or contacts or m[0x62b] in (3, 4)),
                    "Actual corner pass counter/flag/distance changed")
        if free:
            frames = record_free_flight(trace, recorder, case)
            require([word(m, 0x301 + 12 * ident) for ident in range(22)] == prepared_stamina,
                    "Free corner race repeated an energy debit")
            require(not any(trace.logical_inputs.values()), "Free corner did not consume every declared input")
            recorder.finish_chain(trace, case, frames)
            continue
        stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
        recorder.add("begin", trace, case, "first-frame", target=True)
        frames = 0
        while stop == (31, 0xe773):
            trace.cpu.pc = 0xe778
            frames += 1
            require(frames <= FRAME_LIMIT, "Corner numeric flight exceeded frame bound")
            stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
            recorder.add("step", trace, case, "cell-callback" if stop[1] == 0xe7b4 else "numeric-arrival", target=True)
            if stop[1] == 0xe7b4:
                random_input = f"{m[0xe2]} {m[0xe3]}"
                trace.advance({(31, 0xe773)})
                recorder.add("cell " + random_input, trace, case, "cell-resolved", target=True)
                stop = (31, 0xe773)
        if shots or (contacts and case["expected_results"]):
            require(not shots or m[0x600] == 2, "Actual ordinary corner shot lost its two-defender prefix")
            recorder.coverage[f"{matrix}-positive-prefix"] += 1
            record_restart_contacts(trace, recorder, case, shot=shots)
            if keepers:
                frames += record_corner_keeper(trace, recorder, case)
        else:
            require(m[0x600] == 0, "Declared corner empty-prefix matrix developed an actual contact")
            trace.advance({(30, 0xde88)})
            recorder.add("return", trace, case, "named-receiptDE88", target=True)
            require(m[0x441] == m[0x5fc], "Corner actual named receipt failed to transfer owner")
            record_area_and_control(trace, recorder, case, blocked=False)
            if contacts:
                recorder.coverage["corner-contacts-empty-prefix"] += 1
        require(all(word(m, 0x301 + 12 * ident) == prepared_stamina[ident]
                    for ident in range(22) if not keepers or ident != (side ^ 11)),
                "Corner delivery/receipt/control repeated a stamina debit")
        require(not any(trace.logical_inputs.values()), "Corner did not consume every declared actual input")
        recorder.coverage[f"{matrix}-side-{m[0x5fb]}"] += 1
        recorder.coverage[f"{matrix}-subtype-{128 if first < 8 else 0}"] += 1
        recorder.finish_chain(trace, case, frames)


def foul_plain_chains(prg, base, recorder, regional=False, free=False):
    matrix = "foul-regional" if regional else "foul-plain"
    representatives = ((0, 168, 80), (1, 160, 80), (2, 160, 112), (3, 160, 144), (4, 168, 168))
    cases = (dict(matrix=matrix, side=side, first=1, second=0, region=region, normalized_x=x, normalized_y=y)
             for side, (region, x, y) in itertools.product((0, 11), representatives)) if regional else (
             dict(matrix=matrix, side=side, first=1, second=0) for side in (0, 11))
    if free:
        cases = [dict(matrix="restart-free", family="foul-regional" if regional else "foul-plain",
                      side=0, first=0, second=0, free_target_rule="empty-cell",
                      region=2, normalized_x=160, normalized_y=112)]
    for case in cases:
        side = case["side"]
        recorder.current_case = case
        raw = fixture(base, 1, side, 0)
        owner, ids = side + 1, ([12, 13] if side == 0 else [1, 2])
        raw[0x441], raw[0x600] = owner, 2
        raw[0x601:0x606] = bytes(ids + [0] * 3)
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes((0, 0, 255, 255, 255)), bytes(5)
        raw[0x616], raw[0x612], raw[0x61b] = 5, 0, 1
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2], raw[0xe3] = 1, 0
        x, y = ((case["normalized_x"], case["normalized_y"]) if side == 0 else
                (256 - case["normalized_x"], 255 - case["normalized_y"])) if regional else (100, 124)
        raw[0x635], raw[0x637], raw[0x5fe], raw[0x615] = x, y, cell(x, y), 64
        put_word(raw, 0x5f7, 203)
        if regional:
            for ident in (*range(1, 11), *range(12, 22)):
                raw[0x300 + 12 * ident] = 23
        raw[0x300 + 12 * owner], raw[0x303 + 12 * owner] = 1, 0
        put_word(raw, 0x301 + 12 * owner, 100)
        for ident in ids:
            raw[0x300 + 12 * ident], raw[0x303 + 12 * ident] = 23, 15
            put_word(raw, 0x301 + 12 * ident, 100)
        trace = MenuInputTrace(prg, raw)
        if regional:
            trace.logical_inputs[0x9c2c] = deque([(0, 128)])
            if side == 0:
                trace.logical_inputs[0x9e7c] = deque([(4, 4), (0, 128)])
            else:
                trace.logical_inputs[0x949b] = deque([(0, 128)])
        m = trace.memory
        require(trace.advance({(26, 0x9366), (26, 0x8bdf), (31, 0xe0df)}) == (26, 0x9366),
                "Declared plain field-foul fixture did not produce natural result4")
        recorder.observation(trace, case, "genuine804C result4 before9366 field-foul route; no injected outcome")
        if free:
            m.instruction = None
            m[0xe2], m[0xe3] = 0, 0
            recorder.observation(trace, case, "DECLARED current RNG0/0 at9366 before options; strict sample255 avoids threshold255")
        trace.advance({(26, 0x9381)})
        recorder.add("foul-start " + bytes(m.ram[:2048]).hex(), trace, case, "after-options9381", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        if regional:
            trace.advance({(26, 0x9424)})
            require(m[0x612] == case["region"], "Owning ordered foul region selection changed")
            recorder.observation(trace, case, "actual selected region9424 before taker/formation")
            trace.advance({(26, 0x9e7c) if side == 0 else (26, 0x9429)})
            recorder.add("foul-position " + random_input, trace, case, "regional-taker-opening", target=True)
            if side == 0:
                for held, pressed in ((4, 4), (0, 128)):
                    trace.advance({(26, 0x9e7c), (26, 0x9429)}, move=True)
                    recorder.add(f"foul-poll {held} {pressed}", trace, case, "regional-taker-poll", target=True)
            trace.advance({(26, 0x9c2c)})
            recorder.add("foul-formation", trace, case, "regional-confirmation9C2C", target=True)
            trace.advance({(30, 0xd5e5) if side == 0 else (26, 0x949b)}, move=True)
            recorder.add("foul-poll 0 128", trace, case, "regional-action-or-style-poll", target=True)
            if side == 0:
                record_corner_home_target(trace, recorder, case, command_prefix="foul", target_done=(26, 0x9446))
            else:
                trace.advance({(26, 0x9446)}, move=True)
                recorder.add("foul-poll 0 128", trace, case, "regional-style-confirmed9446", target=True)
            random_input = f"{m[0xe2]} {m[0xe3]}"
            trace.advance({(26, 0x944b)})
            recorder.add("foul-prepare " + random_input, trace, case, "selector14-complete944B", target=True)
            require(m[0x612] == (case["region"] if side == 0 else 0),
                    "Regional pass lost home region/away style distinction")
        else:
            trace.advance({(30, 0xd7e8)} if side == 0 else {(26, 0x93c9)})
            recorder.add("foul-position " + random_input, trace, case,
                         "home-script56-pending" if side == 0 else "away-script24-pending", target=True)
        if side == 0 and not regional:
            trace.advance({(30, 0xd80a)})
            recorder.add("foul-ack " + presentation_observation(m), trace, case, "target-gridD80A", target=True)
            record = 0x300 + 12 * 6
            target = (free_target_cell(m, case["free_target_rule"]) if free else
                      ((m[record + 6] - 48) // 8) * 12 + (m[record + 8] - 80) // 8)
            require(target != m[0x624], "Home foul target requires actual movement/candidate scan")
            for _ in range(50):
                current = m[0x624]
                if current == target:
                    break
                direction = ((1 if current // 12 < target // 12 else 2) if current // 12 != target // 12
                             else (4 if current % 12 < target % 12 else 8))
                trace.logical_inputs[0xd80a] = deque([(direction, 0)])
                trace.advance({(30, 0xd80a)}, move=True)
                recorder.add(f"foul-poll {direction} 0", trace, case, "grid-movedD80A", target=True)
            else:
                raise RuntimeError("Home foul target traversal exceeded its bound")
            trace.logical_inputs[0xd80a] = deque([(0, 128)])
            stop = trace.advance({(30, 0xd879), (26, 0x93c9)}, move=True)
            recorder.add("foul-poll 0 128", trace, case, "target-confirm", target=True)
            if stop == (30, 0xd879):
                trace.logical_inputs[0xd879] = deque([(0, 128)])
                trace.advance({(26, 0x93c9)}, move=True)
                recorder.add("foul-poll 0 128", trace, case, "multiple-confirm", target=True)
        stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        require(word(m, 0x61c) == 13 and m[0x43b] == 1, "Plain foul lost actual retained power/action1")
        trace.advance({(26, 0x9459) if regional else (26, 0x93ce)})
        recorder.add("foul-ack " + presentation_observation(m), trace, case, "clock-ready-after-script24", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9460) if regional else (26, 0x93d5)})
        recorder.add("foul-clock " + random_input, trace, case, "foul-clock-complete", target=True)
        require(word(m, 0x5f7) == 185 and m[0x5f9] == 4, "Plain foul once-only18/+4 clock changed")
        trace.advance({(30, 0xde69)})
        recorder.add("foul-delivery", trace, case, "full-DE52-flight-setupDE69", target=True)
        require(m[0x61a] == 255 and m[0x61b] == 1, "Plain foul lost actual full-pass counter/flag")
        if free:
            frames = record_free_flight(trace, recorder, case)
            require([word(m, 0x301 + 12 * ident) for ident in range(22)] == stamina and word(m, 0x61c) == 13,
                    "Free foul invented an8F72 energy debit")
            require(not any(trace.logical_inputs.values()), "Free foul did not consume every declared input")
            recorder.finish_chain(trace, case, frames)
            continue
        stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
        recorder.add("begin", trace, case, "flight-entry", target=True)
        frames = 0
        while stop == (31, 0xe773):
            trace.cpu.pc = 0xe778
            frames += 1
            require(frames <= FRAME_LIMIT, "Plain foul numeric flight exceeded frame bound")
            stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
            recorder.add("step", trace, case, "flight-step", target=True)
            if stop == (31, 0xe7b4):
                random_input = f"{m[0xe2]} {m[0xe3]}"
                trace.advance({(31, 0xe773)})
                recorder.add("cell " + random_input, trace, case, "cell-selection", target=True)
                stop = (31, 0xe773)
        prefix = list(m[0x601:0x601 + m[0x600]])
        if regional:
            require(len(prefix) == ((0, 2, 1, 0, 2)[case["region"]] if side == 0 else 0),
                    "Regional foul actual flight prefix changed")
        else:
            require(prefix == ([12] if side == 0 else [9, 2]), "Plain foul actual flight prefix changed")
        if prefix:
            case["expected_results"] = [0] * len(prefix)
            record_restart_contacts(trace, recorder, case)
        else:
            trace.advance({(30, 0xde88)})
            recorder.add("return", trace, case, "named-foul-receiptDE88", target=True)
            record_area_and_control(trace, recorder, case, blocked=False)
        require([word(m, 0x301 + 12 * ident) for ident in range(22)] == stamina and word(m, 0x61c) == 13,
                "Plain foul added an8F72 energy debit or repeated contact power/time work")
        require(not any(trace.logical_inputs.values()), "Plain foul did not consume every declared menu input")
        recorder.coverage[f"{matrix}-side-{side}"] += 1
        if regional:
            recorder.coverage[f"foul-regional-region-{case['region']}"] += 1
        recorder.finish_chain(trace, case, frames)


def foul_wall_chains(prg, base, recorder):
    cases = [dict(matrix="foul-wall", side=side, style=style, actor_level=actor_level,
                  wall_level=wall_level, clock_family="ordinary")
             for side, style, actor_level, wall_level in itertools.product(
                 (0, 11), (0, 1), (0, 15), (0, 15, 32))]
    # The original24 grid has no away result1. Add its genuine caller profile
    # before804C rather than dropping the both-side result1 coverage obligation.
    cases.append(dict(matrix="foul-wall", side=11, style=0, actor_level=15,
                      wall_level=3, clock_family="ordinary"))
    cases += [dict(matrix="foul-wall", side=side, style=0, actor_level=0, wall_level=32,
                   clock_family=clock_family)
              for side, clock_family in itertools.product((0, 11), ("added", "period"))]
    for case in cases:
        recorder.current_case = case
        side, style = case["side"], case["style"]
        first, second = (1, 0) if side == 0 else (64, 0)
        case.update(first=first, second=second, declared9366_rng_cut=side == 11,
                    declared9366_clock_cut=case["clock_family"] != "ordinary")
        raw = fixture(base, 1, side, 0)
        owner, ids = side + 1, ([12, 13] if side == 0 else [1, 2])
        raw[0x441], raw[0x600] = owner, 2
        raw[0x601:0x606] = bytes(ids + [0] * 3)
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes((0, 0, 255, 255, 255)), bytes(5)
        raw[0x616], raw[0x612], raw[0x61b] = 5, 0, 1
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2], raw[0xe3] = 1, 0
        raw[0x635], raw[0x637] = (160, 112) if side == 0 else (96, 143)
        raw[0x5fe], raw[0x615] = cell(raw[0x635], raw[0x637]), 64
        put_word(raw, 0x5f7, 203)
        for ident in (*range(1, 11), *range(12, 22)):
            raw[0x300 + 12 * ident] = 23
        raw[0x300 + 12 * owner], raw[0x303 + 12 * owner] = 1, 0
        put_word(raw, 0x301 + 12 * owner, 100)
        for ident in ids:
            raw[0x303 + 12 * ident] = 15
            put_word(raw, 0x301 + 12 * ident, 100)
        actor, wall = (2 if side == 0 else 20), (side ^ 11) + 3 + (first & 3)
        raw[0x303 + 12 * actor], raw[0x303 + 12 * wall] = case["actor_level"], case["wall_level"]
        trace = MenuInputTrace(prg, raw)
        m = trace.memory
        trace.logical_inputs[0x9c2c] = deque([(0, 128)])
        if side == 0:
            trace.logical_inputs[0x9e7c] = deque([(4, 4), (0, 128)])
            trace.logical_inputs[0xd5e5] = deque([(1, 1), (0, 128)])
        trace.logical_inputs[0x949b] = deque(([(4, 4)] if style else []) + [(0, 128)])
        require(trace.advance({(26, 0x9366), (26, 0x8bdf), (31, 0xe0df)}) == (26, 0x9366),
                "Wall fixture lost natural upstream result4")
        recorder.observation(trace, case, "natural804C result4 before9366, no injected comparison outcome")
        if side or case["clock_family"] != "ordinary":
            m.instruction = None
            m[0xe2], m[0xe3] = first, second
            if case["clock_family"] != "ordinary":
                put_word(m, 0x5f7, 20 if case["clock_family"] == "added" else 0)
                m[0x5f9] = 0 if case["clock_family"] == "added" else 15
            recorder.observation(trace, case, "DECLARED9366 current RNG/clock cut before options/formation")
        trace.advance({(26, 0x9381)})
        recorder.add("foul-start " + bytes(m.ram[:2048]).hex(), trace, case, "wall-after-options9381", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9e7c) if side == 0 else (26, 0x9429)})
        recorder.add("foul-position " + random_input, trace, case, "wall-taker-opening", target=True)
        if side == 0:
            for held, pressed in ((4, 4), (0, 128)):
                trace.advance({(26, 0x9e7c), (26, 0x9429)}, move=True)
                recorder.add(f"foul-poll {held} {pressed}", trace, case, "wall-taker-poll", target=True)
        trace.advance({(26, 0x9c2c)})
        recorder.add("foul-formation", trace, case, "wall-confirmation9C2C", target=True)
        trace.advance({(30, 0xd5e5) if side == 0 else (26, 0x949b)}, move=True)
        recorder.add("foul-poll 0 128", trace, case, "wall-action-or-style-poll", target=True)
        if side == 0:
            for held, pressed in ((1, 1), (0, 128)):
                trace.advance({(30, 0xd5e5), (26, 0x949b)}, move=True)
                recorder.add(f"foul-poll {held} {pressed}", trace, case, "wall-home-shot-poll", target=True)
        if style:
            trace.advance({(26, 0x949b)}, move=True)
            recorder.add("foul-poll 4 4", trace, case, "wall-style-toggle", target=True)
        trace.advance({(26, 0x9446)}, move=True)
        recorder.add("foul-poll 0 128", trace, case, "wall-style-confirm9446", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x944b)})
        recorder.add("foul-prepare " + random_input, trace, case, "wall-selector14-complete944B", target=True)
        require(m[0x43b] == 0 and m[0x612] == style, "Genuine wall action/style changed")
        trace.advance({(26, 0x9459)})
        recorder.add("foul-ack " + presentation_observation(m), trace, case, "wall-clock-ready9459", target=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9460)})
        recorder.add("foul-clock " + random_input, trace, case, "wall-regional-clock-complete9460", target=True)
        stamina = [word(m, 0x301 + 12 * ident) for ident in range(22)]
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x8b1d)})
        code = m[0x612]
        require(m[0x441] == actor and m[0x442] == wall and
                m[0x303 + 12 * actor] == case["actor_level"] and
                m[0x303 + 12 * wall] == case["wall_level"], "Wall roles/temporary-level restoration changed")
        recorder.add("foul-prepare " + random_input, trace, case, "wall-duel-levels-restored-script20-pending8B1D", target=True)
        recorder.coverage[f"foul-wall-result-{code}"] += 1
        recorder.coverage[f"foul-wall-side-{side}-result-{code}"] += 1
        require(not style or code == 0, "Actual nonzero style failed to bypass wall collision")
        trace.advance({(26, 0x8b22)})
        observed = presentation_observation(m)
        recorder.observation(trace, case, "actual post-script20 before counter/elapsed writes")
        trace.advance({(26, 0x8b2c)})
        recorder.add("foul-ack " + observed, trace, case, "wall-counter0-elapsed2-ready8B2C", target=True)
        require(m[0x600] == 2 and m[0x61a] == 0 and m[0x5ff] == 2,
                "Wall dispatch invented a prefix reset/counter102 or lost elapsed2")
        random_input = f"{m[0xe2]} {m[0xe3]}"
        frames = 0
        if code < 2:
            trace.advance({(30, 0xdd0e)})
            recorder.add("foul-prepare " + random_input, trace, case, "wall-DD02-flight-setupDD0E-no-script37", target=True)
            require(m[0x61a] == 0 and m[0x61b] == 0, "True wall shot counter/flag changed")
            stop = trace.advance({(31, 0xe773), (31, 0xe7cf)})
            recorder.add("begin", trace, case, "wall-flight-entry", target=True)
            while stop == (31, 0xe773):
                trace.cpu.pc = 0xe778
                frames += 1
                require(frames <= FRAME_LIMIT, "Wall numeric flight exceeded frame bound")
                stop = trace.advance({(31, 0xe7b4), (31, 0xe7cc)})
                recorder.add("step", trace, case, "wall-flight-step", target=True)
                if stop == (31, 0xe7b4):
                    random_input = f"{m[0xe2]} {m[0xe3]}"
                    trace.advance({(31, 0xe773)})
                    recorder.add("cell " + random_input, trace, case, "wall-counter0-no-defender-selection", target=True)
                    stop = (31, 0xe773)
            require(m[0x600] == 0, "True wall counter0 selected a defender")
            stop = trace.advance({(26, 0x8006), (26, 0x8018), (26, 0x801b)})
            recorder.add("return", trace, case, f"wall-actual-DD11-dispatch{stop[1]:04X}", target=True)
            recorder.coverage[f"foul-wall-shot-dispatch-{stop[1]:04X}"] += 1
        elif code == 2:
            trace.advance({(26, 0x8c31)})
            recorder.add("foul-prepare " + random_input, trace, case, "wall-blocked-recovery-actual8C31", target=True)
            require(m[0x600] == 2, "Wall result2 incorrectly cleared retained original prefix")
            record_area_and_control(trace, recorder, case, blocked=True)
        else:
            stop = trace.advance({(26, 0x88e5), (30, 0xd214), (30, 0xda98)})
            recorder.add("foul-prepare " + random_input, trace, case,
                         "wall-capture-added-timeD214" if stop == (30, 0xd214) else
                         "wall-capture-periodDA98" if stop == (30, 0xda98) else "wall-capture-moved88E5", target=True)
            if case["clock_family"] != "ordinary":
                require(m[0x441] == actor and m[0x5ff] == 4, "Wall clock pause occurred after transfer or lost additive elapsed4")
            if stop == (30, 0xd214):
                recorder.coverage["foul-wall-added-time"] += 1
                xp = bytes(m.ram[0x454:0x46a])
                trace.advance({(30, 0xd21f)})
                observed = presentation_observation(m)
                recorder.observation(trace, case, "actual67 acknowledgement before returning to88DF transfer")
                trace.advance({(26, 0x88e5)})
                recorder.add("foul-ack " + observed, trace, case, "wall-added-time-resumed-once88E5", target=True)
                require(bytes(m.ram[0x454:0x46a]) == xp, "Wall ACK repeated XP")
                stop = (26, 0x88e5)
            if stop == (30, 0xda98):
                recorder.coverage["foul-wall-period-end"] += 1
            else:
                trace.advance({(31, 0xe0df)})
                recorder.observation(trace, case, "actual wall interception E0DF handoff")
                record_control_setup(trace, recorder, case, target=True)
        require(not any(trace.logical_inputs.values()), "Wall caller left unconsumed actual menu inputs")
        for ident in range(22):
            if ident != actor or side:
                require(word(m, 0x301 + 12 * ident) == stamina[ident], "Wall repeated or invented energy debit")
        recorder.finish_chain(trace, case, frames)


def goal_foul_chains(prg, base, recorder, recovery=False, kickoff=False, tactics=False):
    kickoff = kickoff or tactics
    cases = [(side, direction, 1, 0, level, False)
             for side, direction, level in itertools.product((0, 11), (1, 2, 8), (1, 15))]
    cases += [(side, direction, first, second, 1, True)
              for side, direction, (first, second) in itertools.product(
                  (0, 11), (1, 2, 8), ((100, 0), (180, 0), (0, 248), (255, 255)))]
    if recovery:
        cases = [(side, 1, 1, 0, level, False) for side, level in itertools.product((0, 11), (1, 15))]
    if kickoff:
        cases = [(side, 1, 100, 0, 1, True, special) for side, special in itertools.product((0, 11), (0, 128))]
        if tactics:
            cases = [case for case in cases if case[-1] == 0]
    else:
        cases = [(*case, 0) for case in cases]
    for side, direction, first, second, keeper_level, caller_cut, special in cases:
        matrix = "goal-tactics" if tactics else "goal-kickoff" if kickoff else "goal-recovery" if recovery else "goal-foul"
        case = dict(matrix=matrix, side=side, direction=direction, first=first, second=second,
                    keeper_level=keeper_level, declared9366_rng_cut=caller_cut)
        if kickoff:
            case["initial_special44b"] = special
        recorder.current_case = case
        raw = fixture(base, 1, side, 0)
        owner, ids = side + 1, ([12, 13] if side == 0 else [1, 2])
        raw[0x441], raw[0x600] = owner, 2
        raw[0x601:0x606] = bytes(ids + [0] * 3)
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes((0, 5 if recovery else 0, 255, 255, 255)), bytes(5)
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
        raw[0x44b] = special
        trace = MenuInputTrace(prg, raw)
        m = trace.memory
        if side == 0:
            trace.logical_inputs[0x9e7c] = deque([(0, 128)])
        trace.logical_inputs[0xd5e5 if side == 0 else 0xd2b4] = deque([(direction, direction), (0, 128)])
        require(trace.advance({(26, 0x9366), (26, 0x8bdf), (31, 0xe0df), (26, 0x80ea)}) == (26, 0x9366),
                "Goal-foul correlated fixture lost natural upstream result4")
        recorder.observation(trace, case, "natural804C result4 before9366; no injected outcome")
        if caller_cut:
            m.instruction = None
            m[0xe2], m[0xe3] = first, second
            recorder.observation(trace, case, "DECLARED current RNG observation at9366 before opening/options/formation")
        trace.advance({(26, 0x94d7)})
        recorder.add("goal-foul-start " + bytes(m.ram[:2048]).hex(), trace, case,
                     "after-goal-options94D7", target=True, score=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x9e7c) if side == 0 else (26, 0x94dc)})
        recorder.add("foul-position " + random_input, trace, case, "goal-taker-opening", target=True, score=True)
        if side == 0:
            trace.advance({(26, 0x94dc)}, move=True)
            recorder.add("corner-taker 0 128", trace, case, "goal-taker-confirmed94DC", target=True, score=True)
        trace.advance({(30, 0xc54e)})
        require(trace.cpu.a == 32, "Actual goal formation did not request script32")
        recorder.add("foul-formation", trace, case, "unchanged-core-actual-script32-requestC54E", target=True, score=True)
        recorder.coverage[f"{matrix}-presentation-request-duplicates"] += 1
        trace.advance({(26, 0x94e1)})
        observed = presentation_observation(m)
        recorder.observation(trace, case, "actual script32 postcondition consumed before formation5/menu opening")
        poll = (30, 0xd5e5) if side == 0 else (30, 0xd2b4)
        trace.advance({poll})
        require(m[0x612] == 4, "Goal formation selector5 incorrectly replaced retained physical result4")
        recorder.add("foul-ack " + observed, trace, case, "goal-route5-first-poll", target=True, score=True)
        for held, pressed in ((direction, direction), (0, 128)):
            random_input = f"{m[0xe2]} {m[0xe3]}"
            trace.advance({poll, (26, 0x9529)}, move=True)
            recorder.add(f"goal-foul-poll {held} {pressed} " + random_input, trace, case,
                         "goal-keeper-prepared9529" if trace.at() == (26, 0x9529) else "goal-route5-poll",
                         target=True, score=True)
        require(trace.at() == (26, 0x9529) and m[0x442] == ids[0],
                "Goal stat preparation changed the retained original field defender0442")
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x94ec)})
        recorder.add("foul-prepare " + random_input, trace, case, "goal-compared94EC", target=True, score=True)
        recorder.coverage[f"{matrix}-result-{m[0x612]}"] += 1
        trace.advance({(30, 0xc54e)})
        require(trace.cpu.a == 33, "Actual goal result did not request script33")
        recorder.add("foul-delivery", trace, case, "unchanged-core-actual-script33-requestC54E", target=True, score=True)
        recorder.coverage[f"{matrix}-presentation-request-duplicates"] += 1
        trace.advance({(26, 0x94f1)})
        recorder.add("foul-ack " + presentation_observation(m), trace, case, "goal-clock-ready94F1", target=True, score=True)
        random_input = f"{m[0xe2]} {m[0xe3]}"
        trace.advance({(26, 0x94f8)})
        require(word(m, 0x5f7) == 203 and m[0x5f9] == 5, "Goal foul repeated clock or lost elapsed0/extra5")
        recorder.add("foul-clock " + random_input, trace, case, "goal-clock-complete94F8", target=True, score=True)
        trace.advance({(26, 0x85ac), (26, 0x8bdf), (26, 0x861c)})
        require(m[0x616] == 1 and m[0x442] == ids[0], "Goal result dispatch lost6161 or old field defender")
        recorder.add("foul-delivery", trace, case, "goal-owning-result-dispatch", target=True, score=True)
        if kickoff:
            require(m[0x612] == 0, "Declared goal kickoff caller did not actually score")
            command = "runtime 0 0 0 " + presentation_observation(m)
            trace.advance({(26, 0x85b7)})
            recorder.add(command, trace, case, "goal-XP-score-before48-85B7", target=True, score=True)
            record_goal_after_score(trace, recorder, case, tactics=tactics)
        if recovery:
            code = m[0x612]
            require(code == (2 if keeper_level == 1 else 1), "Natural goal recovery outcome changed")
            old_actions = (m[0x43b], m[0x43d])
            before = bytes(m.ram[:2048])
            random_input = f"{m[0xe2]} {m[0xe3]}"
            trace.advance({(26, 0x8bdf)})
            recorder.observation(trace, case, "actual goal result1/2 recovery entry; result2 rewards retained0442, not implicit current keeper")
            trace.advance({(26, 0x8ca4)})
            require(trace.cpu.a == 0, "Goal recovery lost actual8CA4 callerA0")
            recorder.observation(trace, case, "actual jitter bounds callback8CA4 A0 before any outside cleanup")
            require(48 <= m[0x635] < 208 and 80 <= m[0x637] < 176,
                    "Declared natural HDC5 recovery fixture unexpectedly left field")
            trace.advance({(26, 0x8be8)})
            recorder.observation(trace, case, "actualC606 movement complete before retained HDC5/nearest-player choice8C42")
            trace.advance({(26, 0x8c31)})
            require(m[0x600] == (2 if code == 1 else 0), "Goal result1 must retain prefix; only result2 clears count")
            if code == 1:
                require(m[0x441] == ids[1] and m[0x60c] == 5,
                        "Goal result1 failed to use genuine unconsumed second HDC action5")
            require((m[0x43b], m[0x43d]) == old_actions and
                    all(m[a] == before[a] for a in (0x634, 0x636, 0x639, 0x63a, 0x63b, 0x63c)),
                    "Goal recovery reset physical7..9 or changed retained fractions/velocity")
            recorder.add("foul-position " + random_input, trace, case,
                         "goal-recovery-actual-area-caller8C31", target=True, score=True)
            record_area_and_control(trace, recorder, case, blocked=True, score=True)
        require(not any(trace.logical_inputs.values()), "Goal foul did not consume all declared actual menu inputs")
        recorder.coverage[f"{matrix}-caller-cut-chains" if caller_cut else f"{matrix}-natural-chains"] += 1
        recorder.finish_chain(trace, case, 0)


def compare_native(args, recorder: Recorder):
    arguments = [str(args.exe.resolve()), str(args.pack.resolve()), str(args.velocity.resolve())]
    if getattr(args, "distance", None) is not None:
        arguments += ["--distance", str(args.distance.resolve())]
    try:
        result = subprocess.run(arguments, input="\n".join(recorder.commands) + "\n", text=True,
                                encoding="ascii", capture_output=True, timeout=args.native_timeout)
    except subprocess.TimeoutExpired as error:
        for stream in ("stdout", "stderr"):
            value = getattr(error, stream) or ""
            if isinstance(value, bytes):
                value = value.decode("ascii", errors="replace")
            (args.out / f"native.{stream}").write_text(value, encoding="utf-8")
        raise RuntimeError("Native retained-state driver exceeded its timeout") from error
    (args.out / "native.stdout").write_text(result.stdout, encoding="ascii")
    (args.out / "native.stderr").write_text(result.stderr, encoding="ascii")
    lines = result.stdout.splitlines()
    (args.out / "native-process.json").write_text(json.dumps(dict(
        returncode=result.returncode, actual_rows=len(lines), expected_rows=len(recorder.expected),
        next_expected=recorder.labels[len(lines)] if len(lines) < len(recorder.labels) else None
    ), indent=2) + "\n", encoding="ascii")
    for index, (line, wanted) in enumerate(zip(lines, recorder.expected)):
        try:
            actual = [int(value) for value in line.split()]
        except ValueError as error:
            raise ValueError(f"Native row {index} was not an integer projection") from error
        if len(actual) != len(wanted) or actual != wanted:
            failure = dict(checkpoint=index, label=recorder.labels[index], actual=actual, expected=wanted,
                           native_returncode=result.returncode, native_rows=len(lines),
                           differences=[(column, expected, got) for column, (expected, got)
                                        in enumerate(zip(wanted, actual)) if expected != got])
            (args.out / "mismatch.json").write_text(json.dumps(failure, indent=2) + "\n", encoding="ascii")
            raise ValueError(f"Original/native mismatch at checkpoint {index}: {failure['label']}; "
                             f"width={len(actual)}, differences={failure['differences'][:8]}")
    require(result.returncode == 0,
            f"Native driver failed with status {result.returncode}: {result.stderr[:500]}")
    require(len(lines) == len(recorder.expected),
            f"Native row count {len(lines)} != all original checkpoints {len(recorder.expected)}")
    return len(lines)


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "velocity", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--exe", type=Path, help="Required native driver unless --original-only is explicit")
    parser.add_argument("--distance", type=Path, help="Private DF8B distance content; required for corner pass matrices")
    parser.add_argument("--sections", nargs="+", choices=("goal", "contacts", "outside", "continuations", "throw-area", "corner-ai-pass", "corner-home-pass", "corner-contacts", "corner-shot", "foul-plain", "foul-regional", "goal-foul", "goal-recovery", "goal-kickoff", "foul-wall", "corner-keeper", "corner-editor", "restart-free", "goal-tactics"),
                        default=["goal", "contacts", "outside", "continuations", "throw-area", "corner-ai-pass", "corner-home-pass", "corner-contacts", "corner-shot", "foul-plain", "foul-regional", "goal-foul", "goal-recovery", "goal-kickoff", "foul-wall", "corner-keeper", "corner-editor", "restart-free", "goal-tactics"],
                        help="Default runs every complete matrix; continuations requires goal and contacts; no case limits")
    parser.add_argument("--original-only", action="store_true",
                        help="Generate a clearly labelled original-only oracle; do not invoke or claim native checks")
    parser.add_argument("--native-timeout", type=int, default=180,
                        help="Bounded native process timeout, in seconds (1..600)")
    args = parser.parse_args()
    if len(args.sections) != len(set(args.sections)):
        parser.error("Select each complete section once")
    if "continuations" in args.sections and not {"goal", "contacts"}.issubset(args.sections):
        parser.error("The complete continuations matrix requires both goal and contacts")
    if not args.original_only and args.exe is None:
        parser.error("Native comparison requires --exe")
    if {"corner-ai-pass", "corner-home-pass", "corner-contacts", "corner-shot", "corner-keeper", "foul-plain", "foul-regional", "restart-free"}.intersection(args.sections) and args.distance is None:
        parser.error("The complete corner/foul pass matrices require --distance")
    repo_root = Path(__file__).resolve().parents[1].resolve()
    private = (repo_root.parent / "Captain-Majid-analysis").resolve()
    if not (private / "Japanese-base-md5-77012436.nes").is_file():
        rom_parent = Path(args.rom).resolve().parent
        if rom_parent.name == "Captain-Majid-analysis" and not rom_parent.is_relative_to(repo_root):
            private = rom_parent
    args.out = args.out.resolve()
    if args.out == private or not args.out.is_relative_to(private) or args.out.exists():
        parser.error("Use a fresh output directory strictly inside private Captain-Majid-analysis")
    for name in ("rom", "ram", "pack", "velocity", "exe", "distance"):
        selected = getattr(args, name)
        if selected is None:
            continue
        path = selected.resolve()
        if not path.is_file():
            parser.error(f"Missing {name} input")
        if name != "exe" and not path.is_relative_to(private):
            parser.error(f"Private {name} input must remain inside Captain-Majid-analysis")
        setattr(args, name, path)
    if not 1 <= args.native_timeout <= 600:
        parser.error("Native timeout must be within 1..600 seconds")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("Expected the approved 393232-byte Japanese reference ROM identity")
    if len(base) != 2048 or base[0x22] & 64:
        parser.error("Expected a private 2048-byte RAM seed with PRG mode bit6 clear")
    if not args.pack.stat().st_size or not args.velocity.stat().st_size:
        parser.error("Private content pack and velocity content must be nonempty")
    return args, rom, base


def validate_coverage(sections, recorder):
    coverage = recorder.coverage
    if "goal" in sections:
        for matrix in EXPECTED_CHAINS:
            require(coverage[f"{matrix}-chains"] == EXPECTED_CHAINS[matrix] and
                    coverage[f"{matrix}-rows"] == EXPECTED_ROWS[matrix],
                    f"Incomplete goal/{matrix} matrix: {dict(coverage)}")
        require(coverage["nonempty-numeric-arrivals"] == 17 and
                coverage["side-0-nonempty-numeric-arrivals"] == 9 and
                coverage["side-11-nonempty-numeric-arrivals"] == 8 and
                coverage["offset-receipts-without-receiver-snap"] == 8,
                "Goal positive-prefix or omitted-receiver-snap coverage changed")
    if "contacts" in sections:
        expected = {"contacts-chains": 52, "contacts-family-single": 40, "contacts-family-multi": 8,
                    "contacts-family-saved-variant": 4, "contacts-result-0": 22, "contacts-result-1": 18,
                    "contacts-result-2": 10, "contacts-result-3": 10, "contacts-added-time": 16,
                    "contacts-period-end": 8, "contacts-blocked-recovery": 8, "contacts-intercepted": 8,
                    "contacts-goal-returns": 28, "contacts-duplicate-return-checkpoints": 28}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "outside" in sections:
        require(coverage["outside-chains"] == 84 and coverage["outside-rows"] == 694 and
                coverage["outside-first-addition-enters-field"] > 0 and
                coverage["outside-first-addition-forces-arrival"] > 0,
                "Incomplete outside-origin or first-addition boundary coverage")
    if "continuations" in sections:
        require(coverage["continuations-control-ready"] == 60 and coverage["continuations-noarea"] == 8 and
                coverage["continuations-rows"] == 76,
                "Incomplete retained goal/interception/recovery control continuation matrix")
    if "throw-area" in sections:
        expected = {"throw-area-chains": 64, "throw-area-family-routes": 48,
                    "throw-area-family-retained-action02": 16, "throw-area-area-ready": 44,
                    "throw-area-noarea": 20, "throw-area-control-ready": 20,
                    "throw-area-taker-self-noarea": 4, "throw-area-area-route-1": 24,
                    "throw-area-area-route-2": 20}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "corner-ai-pass" in sections:
        require(coverage["corner-ai-pass-chains"] == 12 and coverage["corner-ai-pass-rows"] == 264 and
                coverage["corner-ai-pass-subtype-128"] == 4 and coverage["corner-ai-pass-subtype-0"] == 8 and
                coverage["corner-ai-pass-control-ready"] == 2 and coverage["corner-ai-pass-noarea"] == 2 and
                coverage["corner-ai-pass-area-ready"] == 10 and coverage["corner-ai-pass-side-11"] == 12,
                "Incomplete corner AI ordinary-pass matrix")
    if "corner-home-pass" in sections:
        require(coverage["corner-home-pass-chains"] == 8 and coverage["corner-home-pass-rows"] == 272 and
                coverage["corner-home-pass-subtype-128"] == 4 and coverage["corner-home-pass-subtype-0"] == 4 and
                coverage["corner-home-pass-control-ready"] == 4 and coverage["corner-home-pass-noarea"] == 4 and
                coverage["corner-home-pass-area-ready"] == 4 and coverage["corner-home-pass-side-0"] == 8,
                "Incomplete corner home ordinary-pass matrix")
    if "corner-contacts" in sections:
        expected = {"corner-contacts-chains": 20, "corner-contacts-rows": 818,
                    "corner-contacts-positive-prefix": 16,
                    "corner-contacts-empty-prefix": 4, "corner-contacts-result-0": 14,
                    "corner-contacts-result-1": 6, "corner-contacts-result-2": 6,
                    "corner-contacts-result-3": 6, "corner-contacts-added-time": 2,
                    "corner-contacts-period-end": 2, "corner-contacts-outside-new-corner": 2}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
        require(all(coverage[f"corner-contacts-side-{side}-result-{code}"] > 0
                    for side, code in itertools.product((0, 11), range(4))),
                "Corner actual result0..3 coverage must include both sides")
    if "foul-plain" in sections:
        require(coverage["foul-plain-chains"] == 2 and coverage["foul-plain-rows"] == 64 and
                coverage["foul-plain-result-0"] == 3 and coverage["foul-plain-control-ready"] == 2 and
                coverage["foul-plain-side-0"] == coverage["foul-plain-side-11"] == 1,
                "Incomplete natural plain field-foul matrix")
    if "foul-regional" in sections:
        require(coverage["foul-regional-chains"] == 10 and coverage["foul-regional-rows"] == 326 and
                coverage["foul-regional-result-0"] == 5 and
                coverage["foul-regional-control-ready"] + coverage["foul-regional-area-ready"] == 10 and
                coverage["foul-regional-side-0"] == coverage["foul-regional-side-11"] == 5 and
                all(coverage[f"foul-regional-region-{region}"] == 2 for region in range(5)),
                "Incomplete natural regional field-foul pass matrix")
    if "goal-foul" in sections:
        expected = {"goal-foul-chains": 36, "goal-foul-rows": 414, "goal-foul-result-0": 15,
                    "goal-foul-result-1": 10, "goal-foul-result-2": 11, "goal-foul-natural-chains": 12,
                    "goal-foul-caller-cut-chains": 24, "goal-foul-presentation-request-duplicates": 72}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "corner-shot" in sections:
        expected = {"corner-shot-chains": 24, "corner-shot-rows": 682, "corner-shot-positive-prefix": 24,
                    "corner-shot-result-0": 8, "corner-shot-result-1": 20,
                    "corner-shot-result-2": 8, "corner-shot-result-3": 4,
                    "corner-shot-dispatch-8006": 12, "corner-shot-subtype-128": 24}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "goal-recovery" in sections:
        require(coverage["goal-recovery-chains"] == 4 and coverage["goal-recovery-rows"] == 56 and
                coverage["goal-recovery-natural-chains"] == 4 and
                coverage["goal-recovery-result-1"] == coverage["goal-recovery-result-2"] == 2 and
                coverage["goal-recovery-area-ready"] + coverage["goal-recovery-control-ready"] == 4 and
                coverage["goal-recovery-presentation-request-duplicates"] == 8,
                "Incomplete natural both-side goal result1/2 retained-HDC5 recovery matrix")
    if "goal-kickoff" in sections:
        require(coverage["goal-kickoff-chains"] == 4 and coverage["goal-kickoff-caller-cut-chains"] == 4 and
                coverage["goal-kickoff-result-0"] == coverage["goal-kickoff-control-ready"] == 4 and
                coverage["goal-kickoff-presentation-request-duplicates"] == 8,
                "Incomplete both-side goal0/options/kickoff/control special44B0/128 matrix")
    if "foul-wall" in sections:
        require(coverage["foul-wall-chains"] == 29 and coverage["foul-wall-added-time"] == 2 and
                coverage["foul-wall-period-end"] == 2 and
                all(coverage[f"foul-wall-side-{side}-result-{code}"] > 0
                    for side, code in itertools.product((0, 11), range(4))) and
                sum(coverage[f"foul-wall-shot-dispatch-{pc:04X}"] for pc in (0x8006, 0x8018, 0x801b)) == 17,
                "Incomplete true wall0..3/both-side/clock-edge/zero-counter flight matrix")
    if "corner-keeper" in sections:
        expected = {"corner-keeper-chains": 8, "corner-keeper-rows": 330, "corner-keeper-result-0": 16,
                    "corner-keeper-save-result-0": 2, "corner-keeper-save-result-1": 1,
                    "corner-keeper-save-result-2": 2, "corner-keeper-save-result-3": 3,
                    "corner-keeper-action-0": 2, "corner-keeper-action-1": 6,
                    "corner-keeper-tail-85B7": 3, "corner-keeper-tail-8BDF": 2,
                    "corner-keeper-tail-C633": 1, "corner-keeper-tail-8BE5": 2,
                    "corner-keeper-recovery-outside": 1, "corner-keeper-outlet-to-control": 1,
                    "corner-keeper-control-ready": 6, "corner-keeper-area-ready": 1,
                    "corner-keeper-scored-to-control": 3}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "corner-editor" in sections:
        require(coverage["corner-editor-chains"] == 2 and coverage["corner-editor-rows"] == 44,
                "Incomplete both-side original editor select/move/cancel/commit/exit matrix")
    if "restart-free" in sections:
        expected = {"restart-free-chains": 18, "restart-free-rows": 583, "restart-free-family-corner": 8,
                    "restart-free-family-throw": 8, "restart-free-family-foul-plain": 1,
                    "restart-free-family-foul-regional": 1, "restart-free-winner-script-28": 11,
                    "restart-free-winner-script-62": 3, "restart-free-timeout": 4,
                    "restart-free-over-five-rounds": 8, "restart-free-area-ready": 2,
                    "restart-free-control-ready": 16, "restart-free-script-62-ack": 1,
                    "restart-free-script-44-ack": 4}
        for name, wanted in expected.items():
            require(coverage[name] == wanted, f"Incomplete {name}: {coverage[name]} != {wanted}")
    if "goal-tactics" in sections:
        require(coverage["goal-tactics-chains"] == coverage["goal-tactics-tactics-entry"] == 2 and
                coverage["goal-tactics-caller-cut-chains"] == 2 and coverage["goal-tactics-rows"] == 31,
                "Incomplete both-side actual options direction/held-A tactics entry")
    chains = ((92 if "goal" in sections else 0) + (52 if "contacts" in sections else 0) +
              (84 if "outside" in sections else 0) + (64 if "throw-area" in sections else 0) +
              (12 if "corner-ai-pass" in sections else 0) + (8 if "corner-home-pass" in sections else 0) +
              (20 if "corner-contacts" in sections else 0) + (2 if "foul-plain" in sections else 0) +
              (10 if "foul-regional" in sections else 0) + (36 if "goal-foul" in sections else 0) +
              (24 if "corner-shot" in sections else 0) + (4 if "goal-recovery" in sections else 0) +
              (4 if "goal-kickoff" in sections else 0) + (29 if "foul-wall" in sections else 0) +
              (8 if "corner-keeper" in sections else 0) + (2 if "corner-editor" in sections else 0) +
              (18 if "restart-free" in sections else 0) + (2 if "goal-tactics" in sections else 0))
    require(len(recorder.chains) == chains and
            coverage["command-goal-start"] + coverage["command-throw-start"] + coverage["command-corner-start"] +
            coverage["command-foul-start"] + coverage["command-goal-foul-start"] +
            coverage["command-corner-keeper-start"] == chains,
            "Retained-state start/chain count disagrees with selected complete matrices")


def main():
    args, rom, base = arguments()
    args.out.mkdir(parents=True, exist_ok=False)
    started = time.monotonic()
    source_names = (Path(__file__).name, "check_field_encounter_original.py", "check_general_pass_original.py",
                    "check_opponent_area_shot_session_original.py", "trace_field_script.py", "reference_identity.py")
    source_hashes = {name: sha256(Path(__file__).with_name(name)) for name in source_names}
    input_names = ("pack", "velocity", "rom", "ram") if args.original_only else ("exe", "pack", "velocity", "rom", "ram")
    if args.distance is not None:
        input_names += ("distance",)
    input_hashes = {name: sha256(getattr(args, name)) for name in input_names}
    recorder = Recorder(args.out)
    try:
        try:
            if "goal" in args.sections:
                positions = numeric_chains(rom[16:262160], base, recorder)
                same_cell_chains(rom[16:262160], base, positions, recorder, False)
                same_cell_chains(rom[16:262160], base, positions, recorder, True,
                                 continue_control="continuations" in args.sections)
            if "contacts" in args.sections:
                contact_chains(rom[16:262160], base, recorder,
                               continue_control="continuations" in args.sections)
            if "outside" in args.sections:
                outside_chains(rom[16:262160], base, recorder)
            if "throw-area" in args.sections:
                throw_area_chains(rom[16:262160], base, recorder)
            if "corner-ai-pass" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder)
            if "corner-home-pass" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder, home=True)
            if "corner-contacts" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder, contacts=True)
            if "corner-shot" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder, shots=True)
            if "foul-plain" in args.sections:
                foul_plain_chains(rom[16:262160], base, recorder)
            if "foul-regional" in args.sections:
                foul_plain_chains(rom[16:262160], base, recorder, regional=True)
            if "goal-foul" in args.sections:
                goal_foul_chains(rom[16:262160], base, recorder)
            if "goal-recovery" in args.sections:
                goal_foul_chains(rom[16:262160], base, recorder, recovery=True)
            if "goal-kickoff" in args.sections:
                goal_foul_chains(rom[16:262160], base, recorder, kickoff=True)
            if "foul-wall" in args.sections:
                foul_wall_chains(rom[16:262160], base, recorder)
            if "corner-keeper" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder, keepers=True)
            if "corner-editor" in args.sections:
                corner_editor_chains(rom[16:262160], base, recorder)
            if "restart-free" in args.sections:
                corner_pass_chains(rom[16:262160], base, recorder, free=True)
                throw_free_chains(rom[16:262160], base, recorder)
                foul_plain_chains(rom[16:262160], base, recorder, free=True)
                foul_plain_chains(rom[16:262160], base, recorder, regional=True, free=True)
            if "goal-tactics" in args.sections:
                goal_foul_chains(rom[16:262160], base, recorder, tactics=True)
            validate_coverage(args.sections, recorder)
        finally:
            recorder.close()
        rows = 0 if args.original_only else compare_native(args, recorder)
        require(all(input_hashes[name] == sha256(getattr(args, name)) for name in input_hashes),
                "A native/content/original input changed during verification")
        require(all(value == sha256(Path(__file__).with_name(name)) for name, value in source_hashes.items()),
                "An original verifier/helper source changed during verification")
        repeated = recorder.coverage["contacts-duplicate-return-checkpoints"]
        flight_assertions = recorder.coverage["command-assert-flight"]
        captured_starts = (recorder.coverage["command-goal-start"] + recorder.coverage["command-throw-start"] +
                           recorder.coverage["command-corner-start"] + recorder.coverage["command-foul-start"] +
                           recorder.coverage["command-goal-foul-start"] + recorder.coverage["command-corner-keeper-start"])
        report = dict(native_comparison_performed=not args.original_only, native_rows=rows,
                      original_projection_checkpoints=len(recorder.expected),
                      projection_columns=sorted({len(row) for row in recorder.expected}),
                      executed_cpu_chains=len(recorder.chains), sections=args.sections,
                      full_original_matrix=set(args.sections) == {"goal", "contacts", "outside", "continuations", "throw-area", "corner-ai-pass", "corner-home-pass", "corner-contacts", "corner-shot", "foul-plain", "foul-regional", "goal-foul", "goal-recovery", "goal-kickoff", "foul-wall", "corner-keeper", "corner-editor", "restart-free", "goal-tactics"},
                      coverage_scope="All selected declared matrices; not complete restart-domain or playable-match coverage",
                      distinct_fixture_configurations=(76 if "goal" in args.sections else 0) +
                      (52 if "contacts" in args.sections else 0) + (84 if "outside" in args.sections else 0) +
                      (64 if "throw-area" in args.sections else 0) + (12 if "corner-ai-pass" in args.sections else 0) +
                      (8 if "corner-home-pass" in args.sections else 0) + (20 if "corner-contacts" in args.sections else 0) +
                      (2 if "foul-plain" in args.sections else 0) + (10 if "foul-regional" in args.sections else 0) +
                      (36 if "goal-foul" in args.sections else 0) + (24 if "corner-shot" in args.sections else 0) +
                      (4 if "goal-recovery" in args.sections else 0) + (4 if "goal-kickoff" in args.sections else 0) +
                      (29 if "foul-wall" in args.sections else 0) + (8 if "corner-keeper" in args.sections else 0) +
                      (2 if "corner-editor" in args.sections else 0) + (18 if "restart-free" in args.sections else 0) +
                      (2 if "goal-tactics" in args.sections else 0),
                      checkpoints_by_matrix={name[:-5]: count for name, count in recorder.coverage.items() if name.endswith("-rows")},
                      coverage=dict(recorder.coverage),
                      captured_start_projections=captured_starts,
                      duplicate_read_only_return_rows=repeated,
                      read_only_decoded_flight_assertion_rows=flight_assertions,
                      prepared_goal_script_requests_with_unchanged_core=recorder.coverage["goal-foul-presentation-request-duplicates"] +
                      recorder.coverage["goal-recovery-presentation-request-duplicates"] +
                      recorder.coverage["goal-kickoff-presentation-request-duplicates"] +
                      recorder.coverage["goal-tactics-presentation-request-duplicates"],
                      pure_operation_comparisons=rows - captured_starts - repeated - flight_assertions if rows else 0,
                      pure_native_projection_comparisons=rows, phase_roundtrip_driver_checks=rows,
                      match_roundtrip_driver_checks=rows,
                      roundtrip_contract="Driver continues from decoded CMJSESSION then decoded CMJMATCH after every command",
                      native_executable_sha256=input_hashes.get("exe"), content_pack_sha256=input_hashes["pack"],
                      velocity_content_sha256=input_hashes["velocity"], ram_seed_sha256=input_hashes["ram"],
                      pass_distance_content_sha256=input_hashes.get("distance"),
                      rom_payload_sha256=PAYLOAD_SHA256, verifier_source_sha256=source_hashes,
                      elapsed_seconds=round(time.monotonic() - started, 3),
                      consumed_or_coalesced_original_observations=len(recorder.observations),
                      coalescing="contact-prepare coalesces script7 request/ack; contact-result restores saved044E and "
                      "consumes separately logged actual post-script11 observations before XP/clock/movement. "
                      "checkpoint at95D0 is an explicit unchanged projection. Interception E0DF is original-only observation. "
                      "Corner outside recovery observes actual8C8C A0 then coalesces8CA4 to92EE, before script36. "
                      "Its new context compares227core columns; no old unused target-scratch knownness is fabricated.",
                      scope=__doc__, nonempty_arrival_continuation="contacts section covers declared 0..3 matrix; "
                      "corner-contacts covers declared paired-RNG0..3, true outside new-corner handoffs and period ends; "
                      "goal/outside numeric matrices stop at E7CC")
        filename = "original-verification.json" if args.original_only else "verification.json"
        (args.out / filename).write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
        if args.original_only:
            print(f"ORIGINAL ONLY {len(recorder.expected)} checkpoints/{len(recorder.chains)} CPU chains; "
                  f"sections={','.join(args.sections)}; no native checks performed")
        else:
            print(f"GREEN {rows}/{len(recorder.expected)} original/native checkpoints; "
                  f"{len(recorder.chains)} CPU chains; sections={','.join(args.sections)}; "
                  "continued through both decoded codecs; no live timing/presentation claim")
    except Exception as error:
        failure = dict(error_type=type(error).__name__, error=str(error), current_case=recorder.current_case,
                       generated_rows=len(recorder.expected), completed_cpu_chains=len(recorder.chains),
                       coverage=dict(recorder.coverage))
        (args.out / "failure.json").write_text(json.dumps(failure, indent=2) + "\n", encoding="ascii")
        raise


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError, OSError) as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
