#!/usr/bin/env python3
"""Compare ordinary field encounter boundaries with the approved original CPU.

Evidence remains private. Constructed RAM, frozen random inputs and explicit
cooperative acknowledgements do not reproduce live NMI, audio or presentation.
"""
import argparse
from collections import Counter
import hashlib
import itertools
import json
from pathlib import Path
import subprocess

from check_opponent_area_shot_session_original import cpu_at, word, put_word
from export_shot_content import export_data
from check_general_pass_original import fixture, projected, cell
from verify_action_strength import PAYLOAD_SHA256

FIELD_IDS = (*range(1, 11), *range(12, 22))


class FieldTrace:
    def __init__(self, prg, raw):
        self.memory, self.cpu = cpu_at(prg, raw, 0x804c)
        self.memory.watched |= {0x308, 0x38c}
        self.memory.writes.clear()
        self.score = None
        self.instructions = self.acknowledgements = 0

    def at(self):
        return self.memory.bank_at(self.cpu.pc), self.cpu.pc

    def advance(self, targets, move=False):
        for step in range(500000):
            here = self.at()
            if here in targets and (step or not move):
                return here
            require(self.cpu.pc >= 0x8000, "Original field chain left PRG")
            if here == (26, 0x80d6):
                self.score = self.cpu.a
            if self.cpu.pc == 0xcaae:
                self.memory.instruction = None
                self.memory[0x1b] |= 128
                self.memory[0x515] = 0
                self.memory[0x1c] = self.memory[0x1e] = 128
                if self.memory[0x498]:
                    self.memory[0x498] -= 1
                self.acknowledgements += 1
            self.memory.instruction = here
            self.cpu.step()
            self.instructions += 1
        raise RuntimeError(f"Original field chain exceeded instruction bound at {self.at()}")


def field_projection(memory, phase, contact):
    raw = bytes(memory.ram[:2048])
    mapped = bytearray(raw)
    if phase == 535:
        mapped[0x600] = 5  # The recovery context retains its former prefix.
    values = projected(mapped)
    values[8] = raw[0x600]
    choices = 524 <= phase <= 537
    values += [int(choices)] + (list(raw[0x60b:0x610]) + list(raw[0x606:0x60b]) if choices else [0] * 10)
    has_contact = phase in (528, 529, 530, 531, 535, 536)
    values += [int(has_contact)] + (contact if has_contact else [0] * 11)
    return values


def session_chains(prg, base, commands, expected, labels, coverage, limit=None, start_case=0):
    cases = [(*row, 2, 203, 0, False) for row in itertools.product(
        (0, 11), range(4), range(3), ((0, 15), (0, 0), (15, 0)),
        ((0, 0), (1, 0), (64, 64), (255, 248)))]
    # Separate capacity, skip and clock branches retain their genuine CPU chain.
    cases += [(side, action, defense, (15, 0), randoms, count, 203, 0, True)
              for side in (0, 11) for count in range(0, (5 if side == 0 else 4) + 1)
              for action in range(4) for defense in (0, 6) for randoms in ((0, 0), (255, 248))]
    cases += [(side, action, defense, levels, randoms, 2, remaining, extra, True)
              for side, action, defense, levels, randoms in (
                  (0, 0, 0, (0, 15), (0, 0)), (11, 0, 0, (0, 15), (0, 0)),
                  (0, 0, 0, (0, 15), (255, 248)), (11, 0, 0, (0, 15), (255, 248)),
                  (0, 2, 1, (0, 0), (1, 0)), (11, 2, 1, (0, 0), (1, 0)))
              for remaining, extra in ((0, 0), (1, 0), (1, 5), (0, 5), (2, 0), (2, 5))]
    for case, (side, action, defense, levels, randoms, count, remaining, extra, edge) in enumerate(cases):
        if case < start_case:
            continue
        if limit is not None and case >= start_case + limit:
            break
        raw = fixture(base, case, side, action)
        owner = side + 1 + case % 10
        ids = list(range(12 if side == 0 else 1, (12 if side == 0 else 1) + count))
        raw[0x441], raw[0x600] = owner, len(ids)
        raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
        raw[0x60b:0x610] = bytes([defense] * count + [255] * (5 - count))
        raw[0x606:0x60b] = bytes(5)
        raw[0x616], raw[0x612], raw[0x61b] = case % 6, (2, 3, 4, 255)[case % 4] if defense == 6 else 0, 0
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2], raw[0xe3] = randoms
        raw[0x635], raw[0x637] = 100, 124
        raw[0x5fe] = cell(100, 124)
        raw[0x615] = 64
        put_word(raw, 0x5f7, remaining)
        raw[0x5f9] = extra
        raw[0x300 + 12 * owner], raw[0x303 + 12 * owner] = 1, levels[0]
        put_word(raw, 0x301 + 12 * owner, 100)
        for defender in ids:
            raw[0x300 + 12 * defender], raw[0x303 + 12 * defender] = 23, levels[1]
            put_word(raw, 0x301 + 12 * defender, 100)
        raw[0x308], raw[0x38c] = (109, 149) if case % 2 == 0 else (149, 109)
        trace = FieldTrace(prg, raw)
        memory = trace.memory
        commands.append(f"start 524 {bytes(raw).hex()}\n")
        tracked = case % 4 < 2
        runtime_commands = [f"runtime-start{'-tracked' if tracked else ''} 524 {bytes(raw).hex()}\n"]
        runtime_expected, runtime_labels = [], []
        runtime_random = list(randoms)
        runtime_presentation = [raw[0x517], raw[0x532], raw[0x469]]
        contact = None

        def emit(command, phase, boundary, clock=0):
            nonlocal runtime_random
            commands.append(command + "\n")
            expected.append([phase, boundary, clock] + field_projection(memory, phase, contact))
            labels.append({"mode": command, "case": case, "side": side, "action": action,
                           "defense": defense, "levels": levels, "random": randoms,
                           "prefix": count, "clock": [remaining, extra], "edge": edge,
                           "original_pc": f"{trace.at()[0]}:{trace.cpu.pc:04X}"})
            coverage[command.split()[0]] += 1
            # A second persistent native adapter consumes the SAME CPU checkpoints.
            # This duplicates native comparisons, never original observations.
            name = command.split()[0]
            ack = name in ("attack-ack", "finish", "resume", "prefix-resume")
            presentation = name in ("attack-ack", "finish", "resume", "prefix-resume")
            runtime_commands.append(f"runtime-step {int(ack)} {runtime_random[0]} {runtime_random[1]} "
                                    f"{int(presentation)} {' '.join(map(str, runtime_presentation))}\n")
            runtime_expected.append([phase] + field_projection(memory, phase, contact))
            runtime_labels.append(dict(labels[-1], native="strict-runtime"))
            runtime_random = [memory[0xe2], memory[0xe3]]

        def observed_ack(command):
            nonlocal runtime_random, runtime_presentation
            runtime_random = [memory[0xe2], memory[0xe3]]
            runtime_presentation = [memory[0x517], memory[0x532], memory[0x469]]
            commands.append(f"random {memory[0xe2]} {memory[0xe3]}\n")
            return f"{command} {memory[0x517]} {memory[0x532]} {memory[0x469]}"

        def prefix_tail():
            stop = trace.advance({(26, 0x80ed), (30, 0xd214), (30, 0xda98)})
            emit("prefix", 534 if stop == (26, 0x80ed) else 533 if stop == (30, 0xd214) else 4,
                 9 if stop == (26, 0x80ed) else 8 if stop == (30, 0xd214) else 13,
                 0 if stop == (26, 0x80ed) else 1 if stop == (30, 0xd214) else 2)
            if stop == (30, 0xd214):
                trace.advance({(30, 0xd217)}, move=True)
                commands.append(observed_ack("ack") + "\n")
                trace.advance({(26, 0x80ed)})
                emit("prefix-resume", 534, 9)
                stop = (26, 0x80ed)
            if stop == (26, 0x80ed):
                trace.advance({(26, 0x80f0)})
                emit("dispatch", 1 if action == 2 else 537, 11 if action == 2 else 9)

        trace.advance({(26, 0x804f)})
        emit("prepare", 525, 0)
        trace.advance({(26, 0x8074), (26, 0x8127)})
        emit("initialize", 526 if count else 532, 1 if count else 7)
        if not count:
            prefix_tail()
            # No actual contact loop exists on this branch.
            loop = ()
        else:
            loop = range(12)
        for _ in loop:
            stop = trace.advance({(26, 0x8176), (26, 0x80b9), (26, 0x80ea), (26, 0x8074)}, move=True)
            if stop == (26, 0x8176) and action == 2:
                #8176 returns immediately for dribble; no script boundary exists.
                stop = trace.advance({(26, 0x80b9), (26, 0x8074), (26, 0x80ea)})
            if stop == (26, 0x8176):
                emit("contact", 527, 2)
                trace.advance({(26, 0x8081)})
                emit(observed_ack("attack-ack"), 526, 1)
                stop = trace.advance({(26, 0x80b9), (26, 0x8074), (26, 0x80ea)})
            if stop in ((26, 0x8074), (26, 0x80ea)):
                emit("contact", 526 if stop == (26, 0x8074) else 532, 6 if stop == (26, 0x8074) else 7)
                if stop == (26, 0x8074):
                    continue
                contact = None
                prefix_tail()
                break
            contact = [memory[0x616], memory[0x43d], 0, memory[0x445], word(memory, 0x32),
                       word(memory, 0x43f), 0, 0, 0, 0, int(bool(memory[0x3a] & 128))]
            emit("contact", 528, 3)
            trace.advance({(26, 0x80d9)})
            contact[2], contact[6], contact[7] = memory[0x43e], memory[0x71], memory[0x619]
            contact[8], contact[9] = trace.score, memory[0x612]
            emit("compare", 529, 4)
            trace.advance({(26, 0x8154)})
            contact[9] = memory[0x612]
            emit("postcheck", 530, 5)
            trace.advance({(26, 0x8159)})
            commands.append(observed_ack("ack") + "\n")
            stop = trace.advance({(26, 0x8074), (26, 0x80ea), (26, 0x8bdf), (31, 0xe0df),
                                  (26, 0x9366), (30, 0xd214), (30, 0xda98)})
            code = memory[0x612]
            coverage[f"chain-result-{code}"] += 1
            phase, boundary = {(26, 0x8074): (526, 6), (26, 0x80ea): (532, 7),
                               (26, 0x8bdf): (535, 10), (31, 0xe0df): (1, 11),
                               (26, 0x9366): (536, 12), (30, 0xd214): (531, 8),
                               (30, 0xda98): (4, 13)}[stop]
            emit("finish", phase, boundary, 1 if phase == 531 else 2 if phase == 4 else 0)
            if stop == (30, 0xd214):
                trace.advance({(30, 0xd217)}, move=True)
                commands.append(observed_ack("ack") + "\n")
                stop = trace.advance({(26, 0x8074), (26, 0x80ea), (26, 0x8bdf), (31, 0xe0df)})
                phase, boundary = {(26, 0x8074): (526, 6), (26, 0x80ea): (532, 7),
                                   (26, 0x8bdf): (535, 10), (31, 0xe0df): (1, 11)}[stop]
                emit("resume", phase, boundary)
            if stop == (26, 0x8074):
                contact = None
                continue
            if stop == (26, 0x8bdf):
                trace.advance({(26, 0x8b4d)})
                contact = None
                area = bool(trace.cpu.p & trace.cpu.CARRY)
                emit("recover", 7 if area else 1, 9 if area else 11)
                coverage["blocked-recovery-original"] += 1
            if stop == (26, 0x80ea):
                contact = None
                prefix_tail()
            break
        else:
            if not count:
                pass
            else:
                raise RuntimeError("Original field prefix exceeded selected capacity")
        require(not memory.writes, "Observed field chain wrote seeded current keeper Y")
        commands.extend(runtime_commands)
        expected.extend(runtime_expected)
        labels.extend(runtime_labels)
        coverage["strict-runtime-checkpoints"] += len(runtime_expected)
        coverage["session-chains"] += 1
        coverage["keeper-y-preserved-chains"] += 1
        coverage["keeper-y-tracked-chains" if tracked else "keeper-y-absent-chains"] += 1
        coverage["original-instructions"] += trace.instructions


def require(condition, message):
    if not condition:
        raise ValueError(message)


def raw_comparisons(prg, base, commands, expected, labels, coverage):
    """80C2..80D9: direct selection, original arithmetic and classification."""
    for attack, defense, defender, (power, incoming), randoms, weak in itertools.product(
            range(4), range(3), FIELD_IDS, ((0, 0), (100, 25), (100, 50), (240, 300), (65535, 1025), (65535, 65535)),
            ((0, 0), (64, 64), (255, 248), (247, 247)), (0, 1)):
        raw = bytearray(base)
        raw[0x43b], raw[0x43d], raw[0x442] = attack, defense, defender
        raw[0x43e], raw[0x621], raw[0x3a] = 0, 0, weak * 128
        raw[0xe2], raw[0xe3] = randoms
        put_word(raw, 0x32, power)
        put_word(raw, 0x61c, incoming)
        memory, cpu = cpu_at(prg, raw, 0x80c2)
        selection = score = None
        special = False
        for _ in range(15000):
            here = memory.bank_at(cpu.pc), cpu.pc
            if here == (26, 0x80d3):
                offset = memory[0x3b]
                pointer = word(memory, 0x8d93)
                selection = [offset // 2, memory[pointer + offset], memory[pointer + offset + 1],
                             int(bool(cpu.y & 128)),
                             *memory[0x828c + 4 * defense:0x8290 + 4 * defense]]
                require(offset == 2 * (4 * attack + defense), "Original field pair index changed")
            if here == (26, 0x8d3a):
                special = True
            if here == (26, 0x80d6):
                score = cpu.a
            if here == (26, 0x80d9):
                break
            require(cpu.pc >= 0x8000 and cpu.pc not in (0xcaae, 0xcb0f),
                    "Raw comparison unexpectedly entered presentation/scheduler")
            cpu.step()
        else:
            raise RuntimeError("Original field comparison exceeded instruction bound")
        require(selection is not None and score is not None, "Missing original comparison checkpoints")
        expected.append(selection + [word(memory, 0x32), memory[0x71], memory[0x619], score,
                                     memory[0x612], incoming, memory[0x43e], int(special)])
        commands.append(f"raw {attack} {defense} {defender} {power} {incoming} {randoms[0]} {randoms[1]} {weak} 0 0\n")
        labels.append({"mode": "raw", "attack": attack, "defense": defense, "defender": defender,
                       "power": power, "incoming": incoming, "random": randoms, "weak": weak})
        coverage["raw"] += 1
        coverage[f"raw-result-{memory[0x612]}"] += 1
        coverage["raw-special"] += special
        coverage["raw-weakened"] += weak


def ai_defense_choices(prg, base, commands, expected, labels, coverage):
    """One original8047 selector2 call, including its entire chosen prefix."""
    for owner, count, action, first in itertools.product(range(1, 11), range(1, 6), range(4), (0, 16, 64, 255)):
        raw = fixture(base, 0, 0, action)
        raw[0x441], raw[0x600] = owner, count
        raw[0x601:0x606] = bytes(list(range(12, 12 + count)) + [0] * (5 - count))
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes([255] * 5), bytes(5)
        raw[0x621] = raw[0x44e] = raw[0x43c] = 0
        raw[0xe2], raw[0xe3] = first, 64
        for defender in range(12, 22):
            raw[0x300 + 12 * defender] = 0
            put_word(raw, 0x301 + 12 * defender, 100)
        trace = FieldTrace(prg, raw)
        trace.cpu.pc = 0x8047
        trace.advance({(26, 0x804c)})
        got = list(trace.memory.ram[0x60b:0x610]) + list(trace.memory.ram[0x606:0x60b])
        require(all(value in (0, 1, 2) for value in got[:count]), "AI case entered unmodeled special defense")
        commands.append(f"ai-defense {bytes(raw).hex()}\n")
        expected.append(got)
        labels.append(dict(mode="ai-defense", owner=owner, count=count, action=action, first=first))
        coverage["ai-defense-prefixes"] += 1
        coverage["ai-defense-players"] += count


def attack_preparations(prg, base, commands, expected, labels, coverage):
    """Actual804C preparation, including raw type32, weak stamina and carry."""
    for case, (side, action, kind, stamina, carry) in enumerate(itertools.product(
            (0, 11), range(4), (1, 32), (0, 1, 10, 100, 1000), (False, True))):
        raw = fixture(base, case, side, action)
        owner = side + 1 + case % 10
        raw[0x441], raw[0x600] = owner, 1
        raw[0x601:0x606] = bytes((12 if side == 0 else 1, 0, 0, 0, 0))
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes((0, 255, 255, 255, 255)), bytes(5)
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0x616], raw[0x612], raw[0x61b] = case % 6, case % 5, case % 2
        raw[0xe2], raw[0xe3] = ((7, 0), (8, 255))[case % 2]
        raw[0x300 + 12 * owner] = kind
        put_word(raw, 0x301 + 12 * owner, stamina)
        trace = FieldTrace(prg, raw)
        if carry:
            trace.cpu.p |= trace.cpu.CARRY
        trace.advance({(26, 0x804f)})
        commands.append(f"start 524 {bytes(raw).hex()}\nprepare\n")
        expected.append([525, 0, 0] + field_projection(trace.memory, 525, None))
        labels.append(dict(mode="attack-energy", side=side, action=action, owner=owner,
                           raw_type=kind, stamina=stamina, incoming_carry=carry))
        coverage["attack-preparations"] += 1
        coverage["attack-raw-type32"] += kind == 32


def prepared_pass_tails(prg, base, commands, expected, labels, coverage):
    """Retain one CPU from804C through the true prepared pass/one-two caller."""
    for case, (side, action, count, near) in enumerate(itertools.product((0, 11), (1, 3), (0, 2), (False, True))):
        raw = fixture(base, case, side, action)
        owner, recipient = side + 1 + case % 10, side + 1 + (case + 2) % 10
        ids = list(range(12 if side == 0 else 1, (12 if side == 0 else 1) + count))
        raw[0x441], raw[0x5fc], raw[0x600] = owner, recipient, count
        raw[0x638] = 0  # A deliberately stale target; owning E059 must refresh it.
        raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes([0] * count + [255] * (5 - count)), bytes(5)
        raw[0x616], raw[0x612] = 5, (2, 3, 4, 255)[case % 4] if not count else 0
        raw[0x61b] = raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2] = raw[0xe3] = 64
        raw[0x635], raw[0x637] = ((179 if side == 0 else 76), 84) if near else (100, 124)
        raw[0x5fe] = cell(raw[0x635], raw[0x637])
        raw[0x615] = 64
        put_word(raw, 0x5f7, 203)
        raw[0x300 + 12 * owner], raw[0x303 + 12 * owner] = 1, 15
        put_word(raw, 0x301 + 12 * owner, 100)
        raw[0x306 + 12 * recipient], raw[0x308 + 12 * recipient] = ((187 if side == 0 else 68), 100) if near else (132, 140)
        for defender in ids:
            raw[0x300 + 12 * defender], raw[0x303 + 12 * defender] = 23, 0
            put_word(raw, 0x301 + 12 * defender, 100)
        trace = FieldTrace(prg, raw)
        trace.advance({(26, 0x80f0), (26, 0x8bdf), (31, 0xe0df), (26, 0x9366)})
        require(trace.at() == (26, 0x80f0), "Prepared pass fixture did not exhaust its original prefix")

        def emit(command, phase, flight, duplicate=False):
            m = trace.memory
            header = [phase, m[0x5fc], m[0x638], 0, int(flight)]
            header += [m[0x62b], m[0x638], m[0x61a], 0] if flight else [0] * 4
            header += [int(flight)]
            commands.append(command + "\n")
            expected.append(header + field_projection(m, phase, None))
            labels.append(dict(mode=command.split()[0], case=case, side=side, action=action,
                               prefix=count, near=near, original_pc=f"{trace.at()[0]}:{trace.cpu.pc:04X}",
                               duplicate_native_comparison=duplicate))
            coverage["prepared-tail-checkpoints"] += not duplicate
            coverage["prepared-tail-strict-duplicates"] += duplicate

        if action == 1:
            commands.append(f"tail-start 537 {bytes(trace.memory.ram[:2048]).hex()}\n")
            trace.advance({(26, 0x810f)})
            emit("tail-target", 537, False)
        trace.advance({(30, 0xde52)} if action == 1 else {(30, 0xdfd9)})
        # This second native factory is explicitly the authentic post8170 prepared
        # caller. The original CPU remains continuous; script execution is not
        # invented or transplanted into a native presentation implementation.
        m = trace.memory
        commands.append(f"tail-start 537 {bytes(m.ram[:2048]).hex()}\n")
        position = f"{m[0x634]} {m[0x636]} {word(m, 0x639)} {word(m, 0x63b)} {m[0x62b]}"
        trace.advance({(31, 0xe773), (31, 0xe7cf)})
        phase = 345 if trace.at() == (31, 0xe773) else 347
        emit("tail-flight " + position, phase, True)
        emit("runtime-tail-flight " + position, phase, True, True)
        coverage["prepared-tail-original-chains"] += 1


def prepared_shot_tails(prg, base, commands, expected, labels, coverage):
    """Continuous804C→80F0→8170/C618/DCFD→first real flight frame."""
    for case, (side, count, first) in enumerate(itertools.product((0, 11), (0, 2), (0, 64))):
        raw = fixture(base, case, side, 0)
        owner = side + 1
        ids = list(range(12 if side == 0 else 1, (12 if side == 0 else 1) + count))
        raw[0x441], raw[0x600] = owner, count
        raw[0x601:0x606] = bytes(ids + [0] * (5 - count))
        raw[0x60b:0x610], raw[0x606:0x60b] = bytes([0] * count + [255] * (5 - count)), bytes(5)
        raw[0x616], raw[0x612], raw[0x61b] = 4, 1, 1
        raw[0x43c] = raw[0x44e] = raw[0x621] = 0
        raw[0xe2], raw[0xe3] = first, 64
        raw[0x635], raw[0x637], raw[0x5fe], raw[0x615] = 100, 124, cell(100, 124), 64
        put_word(raw, 0x5f7, 203)
        raw[0x300 + 12 * owner] = 1
        put_word(raw, 0x301 + 12 * owner, 100)
        for player in FIELD_IDS:
            raw[0x30a + 12 * player] = 8 if player not in ids and player != owner else 0
        for defender in ids:
            raw[0x300 + 12 * defender] = 23
            put_word(raw, 0x301 + 12 * defender, 100)
        trace = FieldTrace(prg, raw)
        stop = trace.advance({(26, 0x80f0), (26, 0x8bdf), (31, 0xe0df), (26, 0x9366)})
        require(stop == (26, 0x80f0), "Prepared shot fixture did not reach original80F0")
        m = trace.memory
        commands.append(f"runtime-shot-start 537 {bytes(m.ram[:2048]).hex()}\n")
        loose = False

        def emit(command, phase):
            commands.append(command + "\n")
            flight = phase in (46, 47, 50)
            header = [phase, int(flight)] + ([m[0x62b], m[0x638], m[0x61a], int(loose)] if flight else [0] * 4)
            expected.append(header + [int(phase in (47, 50))] + field_projection(m, phase, None))
            # The original HDC remains physical through the field-origin shot.
            expected[-1][-23:-12] = [1] + list(m.ram[0x60b:0x610]) + list(m.ram[0x606:0x60b])
            labels.append(dict(mode="prepared-shot", command=command.split()[0], case=case, side=side,
                               prefix=count, first=first, original_pc=f"{trace.at()[0]}:{trace.cpu.pc:04X}"))
            coverage["prepared-shot-strict-checkpoints"] += 1

        def step(ack=False, observed=False):
            return f"runtime-shot-step {int(ack)} {m[0xe2]} {m[0xe3]} {int(observed)} {m[0x517]} {m[0x532]} {m[0x469]}"

        if not count:
            command = step()
            trace.advance({(26, 0x8176)})
            emit(command, 527)
            trace.advance({(30, 0xc618)})
            emit(step(True, True), 537)
        command = step()
        trace.advance({(30, 0xdcfd)})
        emit(command, 45)
        command = step()
        trace.advance({(30, 0xdd08)})
        loose = bool(trace.cpu.p & trace.cpu.CARRY)
        emit(command, 46)
        position = f"{m[0x634]} {m[0x636]} {word(m, 0x639)} {word(m, 0x63b)} 0"
        trace.advance({(31, 0xe773), (31, 0xe7cf)})
        emit("runtime-shot-flight " + position, 47 if trace.at() == (31, 0xe773) else 50)
        coverage["prepared-shot-original-chains"] += 1


def validate_inputs(args, parser):
    private = (Path(__file__).resolve().parents[2] / "Captain-Majid-analysis").resolve()
    output = args.out.resolve()
    if output == private or not output.is_relative_to(private) or output.exists():
        parser.error("Use a fresh output directory strictly inside private Captain-Majid-analysis")
    for name in ("rom", "ram", "pack", "exe", "distance", "velocity"):
        if getattr(args, name) is None:
            continue
        if not getattr(args, name).is_file():
            parser.error(f"Missing {name} input")
        if name != "exe" and not getattr(args, name).resolve().is_relative_to(private):
            parser.error(f"Original {name} input must remain inside private Captain-Majid-analysis")
    rom, ram, pack = args.rom.read_bytes(), args.ram.read_bytes(), args.pack.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("Expected the approved original Japanese ROM")
    if len(ram) != 2048 or ram[0x22] & 64:
        parser.error("Expected compatible private 2048-byte RAM")
    if len(pack) < 226 or pack[:8] != b"CMJSHOTm" or pack[8:40].hex() != PAYLOAD_SHA256:
        parser.error("Expected original-derived CMJSHOT-m field encounter content")
    prg = rom[16:262160]
    memory, _ = cpu_at(prg, ram, 0x80c2)
    pointer = word(memory, 0x8d93)
    actual_content = bytes(memory[pointer:pointer + 32]) + bytes(memory[0x827c:0x8298])
    actual_content += bytes(memory[0x8278:0x827c]) + bytes(memory[0x9109:0x910d])
    if pack[-186:-118] != actual_content:
        parser.error("Field comparison/flow content does not match the original owning tables")
    if pack != export_data(rom, team_id=3, include_field_encounter=True):
        parser.error("Expected the complete original-derived first-fixture field encounter pack")
    return rom, ram, pack


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "exe", "out"):
        parser.add_argument("--" + name, required=True, type=Path)
    for name in ("distance", "velocity"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--sections", default="raw,chains,ai,energy,tails,shot")
    parser.add_argument("--limit", type=int, help="Explicit development limit on session chains")
    parser.add_argument("--start-case", type=int, default=0, help="Explicit development start in the session matrix")
    args = parser.parse_args()
    sections = args.sections.split(",")
    if not sections or len(sections) != len(set(sections)) or any(s not in ("raw", "chains", "ai", "energy", "tails", "shot") for s in sections):
        parser.error("Select raw, chains, ai, energy, tails and/or shot once each")
    if bool(args.distance) != bool(args.velocity) or (any(s in sections for s in ("tails", "shot")) and not args.distance):
        parser.error("Prepared tails require both private --distance and --velocity content")
    if args.limit is not None and not 1 <= args.limit <= 100000:
        parser.error("Session development limit must be positive and bounded")
    if not 0 <= args.start_case < 100000 or (args.start_case and args.limit is None):
        parser.error("A bounded development start requires an explicit limit")
    rom, base, pack = validate_inputs(args, parser)
    args.out.mkdir(parents=True, exist_ok=False)
    commands, expected, labels = [], [], []
    coverage = Counter()
    if "raw" in sections:
        raw_comparisons(rom[16:262160], base, commands, expected, labels, coverage)
    if "chains" in sections:
        session_chains(rom[16:262160], base, commands, expected, labels, coverage, args.limit, args.start_case)
    if "ai" in sections:
        ai_defense_choices(rom[16:262160], base, commands, expected, labels, coverage)
    if "energy" in sections:
        attack_preparations(rom[16:262160], base, commands, expected, labels, coverage)
    if "tails" in sections:
        prepared_pass_tails(rom[16:262160], base, commands, expected, labels, coverage)
    if "shot" in sections:
        prepared_shot_tails(rom[16:262160], base, commands, expected, labels, coverage)
    text = "".join(commands)
    (args.out / "commands.txt").write_text(text, encoding="ascii")
    (args.out / "expected.json").write_text(json.dumps(expected), encoding="ascii")
    (args.out / "labels.json").write_text(json.dumps(labels), encoding="ascii")
    arguments = [str(args.exe.resolve()), str(args.pack.resolve())]
    if args.distance:
        arguments += [str(args.distance.resolve()), str(args.velocity.resolve())]
    result = subprocess.run(arguments, input=text,
                            text=True, capture_output=True, timeout=180)
    (args.out / "native.stdout").write_text(result.stdout, encoding="utf-8")
    (args.out / "native.stderr").write_text(result.stderr, encoding="utf-8")
    actual = [list(map(int, row.split())) for row in result.stdout.splitlines()]
    if result.returncode or len(actual) != len(expected):
        failure = {"returncode": result.returncode, "actual_rows": len(actual), "expected_rows": len(expected),
                   "next_case": labels[len(actual)] if len(actual) < len(labels) else None, "stderr": result.stderr}
        (args.out / "failure.json").write_text(json.dumps(failure, indent=2))
        raise RuntimeError(f"Native field driver failed: {failure}")
    for number, (got, wanted) in enumerate(zip(actual, expected)):
        if got != wanted:
            failure = {"row": number, "case": labels[number], "actual": got, "expected": wanted}
            (args.out / "failure.json").write_text(json.dumps(failure, indent=2))
            differences = [(i, a, b) for i, (a, b) in enumerate(zip(got, wanted)) if a != b]
            raise RuntimeError(f"Original field encounter row {number}, {labels[number]}, differences {differences[:12]}")
    if "raw" in sections:
        require(all(coverage[f"raw-result-{result}"] for result in range(4)) and coverage["raw-special"],
                "Original comparison outcome coverage incomplete")
    duplicate_count = coverage["strict-runtime-checkpoints"] + coverage["prepared-tail-strict-duplicates"]
    report = {"native_rows": len(actual), "original_checkpoints": len(expected) - duplicate_count,
              "duplicate_strict_runtime_comparisons": duplicate_count, "coverage": dict(coverage),
              "pack_sha256": hashlib.sha256(pack).hexdigest(), "rom_payload_sha256": PAYLOAD_SHA256,
              "ram_sha256": hashlib.sha256(base).hexdigest(), "cases": labels,
              "sections": sections, "development_start_case": args.start_case, "development_limit": args.limit,
              "scope": "Controlled original raw80C2..80D9, same-CPU804C preparation/contact/result/prefix chains, "
                       "and home8047 selector2 defender choices when selected. Strict native comparisons duplicate the same "
                       "original checkpoints. Frozen current E2/E3; cooperative original script acknowledgements with explicit "
                       "post-script facing/motion/0469 observations. No live NMI/audio, sound RAM reconstruction, "
                       "rendered original presentation, full match or special-action continuation claim."}
    (args.out / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(actual)} original field encounter boundaries matched: {dict(coverage)}")


if __name__ == "__main__":
    main()
