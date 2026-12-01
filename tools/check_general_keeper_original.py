#!/usr/bin/env python3
"""Compare Classic keeper entry, confirmed choices and decisions with original CPU runs."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import random
import subprocess

from check_opponent_area_shot_session_original import cpu_at, projection, put_word
from verify_action_strength import PAYLOAD_SHA256


ENTRY = (30, 0xDD1C)
NORMAL = (26, 0x8509)
STUNNED = (26, 0x8900)
CHOICE = (26, 0x852F)
COMPARED = (26, 0x8599)
STUNNED_COMPARED = (26, 0x8917)
MENU_POLL = (30, 0xD2B4)


def snapshot(memory):
    return bytes(memory.ram[:2048])


def advance(memory, cpu, targets, visits, direction=0):
    """Run the original with an explicit display acknowledgement and frozen RNG."""
    waits = menu_step = pressed = 0
    for _ in range(300_000):
        bank, pc = memory.bank_at(cpu.pc), cpu.pc
        boundary = (bank, pc)
        if boundary in targets:
            return boundary
        if pc < 0x8000:
            raise RuntimeError(f"Keeper routine left PRG at ${pc:04X}")
        if pc == 0xCAAE:
            memory.instruction = None
            memory[0x1B] |= 128
            memory[0x515] = 0
            memory[0x1C] = memory[0x1E] = pressed
            if memory[0x498]:
                memory[0x498] -= 1
            waits += 1
            if waits > 1000:
                raise RuntimeError(f"Keeper preparation exceeded display acknowledgements at ${pc:04X}")
        if direction and boundary == MENU_POLL:
            menu_step += 1
            pressed = direction if menu_step == 1 else 128 if menu_step == 2 else 0
        visits[boundary] += 1
        memory.instruction = boundary
        cpu.step()
    raise RuntimeError("Keeper routine exceeded the instruction bound")


def fixture(prg, base, side, area, number, rng, team=3):
    raw = bytearray(base)
    keeper = side ^ 11
    keeper_offset = 0x300 + 12 * keeper
    raw[0x2A], raw[0x26], raw[0x2B] = 0, 0, team
    table = 28 * 8192 + (0xBAB2 - 0x8000) + 2 * (team - 3)
    raw[0x38:0x3A] = prg[table:table + 2]
    raw[0x2C:0x30] = bytes((number % 4, number % 3, (number + 2) % 4, (number + 1) % 3))
    raw[0x600:0x606] = bytes(6)
    raw[0x606:0x60B] = bytes(5)
    prefix = number % (5 if area else 6)
    raw[0x616], raw[0x61E] = prefix, prefix if area else rng.randrange(256)
    raw[0x60B:0x60F] = bytes([3] * prefix + [255] * (4 - prefix)) if area else bytes(4)
    raw[0x612], raw[0x617], raw[0x442] = number % 2, 0, (side ^ 11) + 1
    raw[0x441], raw[0x5FB], raw[0x43B] = side + 1 + number % 10, side, 0
    raw[0x43C] = (1 + number % 2) if area else (0, 128, 1, 2)[number % 4]
    raw[0x43D], raw[0x43E], raw[0x621] = 0, 0, 0
    raw[0x44E], raw[0x446] = 1 + number % 2, 0
    raw[0x5FD], raw[0x5FF], raw[0x61A], raw[0x61B] = 1 + number % 10, 0, 255, 0
    raw[0x62B], raw[0x62C], raw[0x517], raw[0x532] = (0, 3, 9, 18, 40, 255)[number % 6], 128, 64 * (number % 2), 16
    raw[0x635], raw[0x637] = (204 if side == 0 else 52), (124 if number % 2 == 0 else 132)
    raw[0x5FE] = raw[0x638] = (233 if side == 0 else 5) + number % 2
    raw[0x634], raw[0x636] = rng.randrange(256), rng.randrange(256)
    put_word(raw, 0x639, rng.randrange(65536))
    put_word(raw, 0x63B, rng.randrange(65536))
    put_word(raw, 0x5F7, 1 + rng.randrange(449))
    raw[0x5F9], raw[0x63E], raw[0x615], raw[0x62D] = number % 15, 0, 64, 1
    raw[0xE2], raw[0xE3] = rng.randrange(256), rng.randrange(256)
    raw[keeper_offset], raw[keeper_offset + 3] = (
        (1, 1, 32, 33, 34)[number % 5] if side == 11 else 0, number % 14)
    raw[keeper_offset + 5] = (0, 0, 0, 1, 8, 12)[number % 6]
    raw[keeper_offset + 7] = (0, 0, 0, 4, 0, 12)[number % 6]
    raw[keeper_offset + 10] = 0
    put_word(raw, keeper_offset + 1, (0, 19, 20, 39, 40, 100, 399)[number % 7] if side == 11 else 100)
    put_word(raw, 0x61C, (0, 1, 3, 5, 8, 16, 64, 65535)[number % 8])
    return raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "exe", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    private_root = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
    if not args.out.resolve().is_relative_to(private_root.resolve()):
        parser.error("RAM observations and reports must stay in the private Captain-Majid-analysis directory")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(base) != 2048:
        parser.error("Expected verified original ROM and private 2048-byte RAM")
    args.out.mkdir(parents=True, exist_ok=False)
    prg = rom[16:262160]
    if prg[26 * 8192 + 0x928:26 * 8192 + 0x92A] != bytes((16, 0)):
        raise RuntimeError("Original stunned comparison thresholds differ from the driver")
    rng = random.Random(0xDD1C8596)
    inputs, expected, labels, traces = [], [], [], []
    coverage, instructions = Counter(), Counter()

    def add(mode, before_phase, before, phase, final, area, choice=0, subtype=0, team=3):
        inputs.append(f"{mode} {before_phase} {int(area)} {choice} {subtype} {team} {before.hex()}\n")
        active = final[0x600]
        keeper_decision = [0] * 4
        if phase == 55:
            keeper_decision[0] = final[0x612]
        elif phase == 56:
            keeper_decision = [final[a] for a in (0x612, 0x43D, 0x43E, 0x445)]
        projected = bytearray(final)
        if phase in (55, 56):
            # The new result occupies KeeperDecisionContext, while the older
            # completed prefix result is still retained in area_sequence_result.
            projected[0x612] = before[0x612]
        expected.append([active, *final[0x601:0x601 + active], *([0] * (5 - active)),
                         final[0x61E], *keeper_decision, *projection(projected, phase, -1)])
        labels.append({"mode": mode, "side": before[0x5FB], "area": area, "phase": phase,
                       "input_cursor": before[0x616], "menu_route": before[0x621], "result": keeper_decision[0],
                       "choice": keeper_decision[1], "subtype": keeper_decision[2]})
        coverage[mode] += 1
        if phase in (55, 56):
            coverage[f"phase-{phase}-side-{before[0x5FB]}-result-{keeper_decision[0]}"] += 1
        if phase == 56:
            coverage[f"side-{before[0x5FB]}-choice-{keeper_decision[1]}"] += 1
            coverage[f"side-{before[0x5FB]}-critical"] += bool(keeper_decision[2] & 128)

    def run(raw, area=False, *, direction=0, team=3, explicit_choice=None):
        memory, cpu = cpu_at(prg, raw, ENTRY[1])
        side = raw[0x5FB]
        keeper_address = 0x300 + 12 * (side ^ 11)
        memory.watched = {0x616, 0x612, 0x43D, 0x43E, 0x621, keeper_address + 1, keeper_address + 2}
        landed = advance(memory, cpu, {NORMAL, STUNNED}, instructions)
        before = snapshot(memory)
        if before[0x616] != raw[0x616] or any(row["address"] == 0x616 for row in memory.writes):
            raise RuntimeError("Original entry modified the previous defender cursor")
        add("entry", 52, raw, 53 if landed == NORMAL else 54, before, area, team=team)
        if landed == STUNNED:
            advance(memory, cpu, {STUNNED_COMPARED}, instructions)
            add("stun", 54, before, 55, snapshot(memory), area, team=team)
            expected_pc = 0x8914
        else:
            if explicit_choice is not None:
                memory.instruction = None
                memory[0x43D], memory[0x43E] = explicit_choice, 0
                cpu.pc = CHOICE[1]  # Explicitly prepared away choice for story cases.
                after_choice = snapshot(memory)
            else:
                advance(memory, cpu, {CHOICE}, instructions, direction)
                after_choice = snapshot(memory)
            action, subtype = after_choice[0x43D], after_choice[0x43E]
            if direction and (action != int(direction == 8) or subtype):
                raise RuntimeError("Original keeper chooser returned the wrong ordinary action")
            if action not in (0, 1, 3) or subtype:
                if action == 4 and before[0x621] != 1:
                    raise RuntimeError("Area keeper skip appeared outside its injected menu route")
                add("ai-unsupported", 53, before, 53, before, area, team=team)
                coverage[f"unsupported-action-{action}"] += 1
                coverage["unsupported-subtype"] += bool(subtype)
                return
            advance(memory, cpu, {COMPARED}, instructions)
            after = snapshot(memory)
            if side == 11 or explicit_choice is not None:
                add("choice", 53, after_choice, 56, after, area, action, subtype, team)
            else:
                add("ai", 53, before, 56, after, area, team=team)
            if team == 5 and raw[0x446]:
                coverage[f"story-result-{after[0x612]}"] += 1
            expected_pc = 0x8596
        cursor_writes = [row for row in memory.writes if row["address"] == 0x616]
        if len(cursor_writes) != 1 or (cursor_writes[0]["bank"], cursor_writes[0]["pc"], cursor_writes[0]["after"]) != (26, expected_pc, 0):
            raise RuntimeError(f"Unexpected original keeper cursor writes {cursor_writes}")
        traces.append({"case": len(labels) - 1, "writes": memory.writes})

    for side, area in ((0, False), (11, False), (11, True)):
        for roll in range(256):
            raw = fixture(prg, base, side, area, roll, rng)
            raw[0x300 + 12 * (side ^ 11) + 10] = (1, 7, 127, 255)[roll % 4]
            raw[0xE2] = roll
            run(raw, area)
        for number in range(128):
            raw = fixture(prg, base, side, area, number, rng)
            if side == 11:
                run(raw, area, direction=8 if (number // 8) % 2 else 1)
            else:
                raw[0x621] = (0, 0, 1, 4)[(number // 8) % 4]
                raw[0x384] = (0, 0, 35, 64, 95)[(number // 9) % 5]
                run(raw)
        # Result 1 occupies only scores 187..190. Pin score 188 on each
        # keeper/route independently of the wider power/stamina survey.
        for direction in ((0,) if side == 0 else (1, 8)):
            raw = fixture(prg, base, side, area, 0, rng)
            raw[0xE2] = raw[0xE3] = 64
            offset = 0x300 + 12 * (side ^ 11)
            if side == 11:
                put_word(raw, offset + 1, 400)
            raw[offset + 7] = 24 if direction == 1 else 18
            put_word(raw, 0x61C, 6 if direction == 1 else 8)
            run(raw, area, direction=direction)

    raw = fixture(prg, base, 0, False, 0, rng)
    # Type 41 has a valid ordinary-shot AI row and selects action 2 here.
    raw[0x384], raw[0xE2] = 41, 1
    run(raw)

    for story, attack in ((0, 3), (1, 0), (1, 1), (4, 1), (4, 3), (4, 131)):
        for roll in (0, 127, 128, 255):
            raw = fixture(prg, base, 0, False, roll, rng, team=5)
            raw[0x384], raw[0x43C], raw[0x446], raw[0xE2], raw[0xE3] = 64, attack, story, roll, 255
            put_word(raw, 0x61C, 255)
            run(raw, team=5, explicit_choice=0)

    (args.out / "inputs.tsv").write_text("".join(inputs))
    (args.out / "expected.json").write_text(json.dumps(expected))
    (args.out / "cases.json").write_text(json.dumps(labels, indent=2))
    (args.out / "writes.json").write_text(json.dumps(traces, indent=2))
    process = subprocess.run([str(args.exe.resolve()), str(args.pack.resolve())],
                             input="".join(inputs), text=True, capture_output=True, timeout=120)
    (args.out / "native.stdout").write_text(process.stdout)
    (args.out / "native.stderr").write_text(process.stderr)
    if process.returncode:
        raise RuntimeError(f"Native comparison stopped after {len(process.stdout.splitlines())} rows: {process.stderr}")
    actual = [list(map(int, line.split())) for line in process.stdout.splitlines()]
    if len(actual) != len(expected):
        raise RuntimeError(f"Expected {len(expected)} native rows, received {len(actual)}")
    for index, (got, wanted) in enumerate(zip(actual, expected)):
        if got != wanted:
            differences = [(i, x, y) for i, (x, y) in enumerate(zip(got, wanted)) if x != y]
            failure = {"row": index + 1, "case": labels[index], "differences": differences,
                       "actual_count": len(got), "expected_count": len(wanted)}
            (args.out / "failure.json").write_text(json.dumps(failure, indent=2))
            raise RuntimeError(f"Keeper comparison differs: {failure}")
    required = [f"phase-56-side-{side}-result-{result}" for side in (0, 11) for result in range(4)]
    required += [f"phase-55-side-{side}-result-{result}" for side in (0, 11) for result in range(2)]
    required += ["side-0-choice-0", "side-0-choice-1", "side-0-choice-3", "side-11-choice-0",
                 "side-11-choice-1", "side-11-critical", "story-result-2", "story-result-3",
                 "unsupported-action-2", "unsupported-subtype"]
    if any(not coverage[key] for key in required):
        raise RuntimeError(f"Missing original keeper coverage: {[key for key in required if not coverage[key]]}")
    rejected = coverage["ai-unsupported"]
    table = 28 * 8192 + (0xBA2E - 0x8000)
    category_actions = {}
    for index, name in enumerate(("ordinary_shot", "goal_area", "direct_challenge")):
        candidates = (item for row in range(11)
                      for item in prg[table + row * 12 + index * 4:table + row * 12 + index * 4 + 4])
        category_actions[name] = dict(Counter(nibble for item in candidates for nibble in (item >> 4, item & 15)))
    if 4 in category_actions["ordinary_shot"] or 4 not in category_actions["goal_area"]:
        raise RuntimeError("Unexpected role for the original keeper skip action")
    report = {"comparisons": len(actual) - rejected, "atomic_native_rejections": rejected,
              "original_ai_category_actions": category_actions,
              "coverage": dict(coverage), "executed_banks": sorted({bank for bank, _ in instructions}),
              "branch_entries": {f"{bank:02d}:${pc:04X}": count for (bank, pc), count in instructions.items()
                                 if (bank, pc) in (ENTRY, NORMAL, STUNNED, CHOICE, (26, 0x8534),
                                                  (26, 0x855C), (26, 0x8589), (26, 0x8596),
                                                  (26, 0x8914), MENU_POLL)},
              "scope": "Original CPU with explicit frame/presentation acknowledgement and supplied frozen RNG. "
                       "Human catch/punch direction and confirmation execute original menu code. "
                       "Team 5 branch probes supply the away choice at $852F. "
                       "Injected menu route 1 tests the earlier area-only keeper skip against the general guard. "
                       "Comparison stops before result presentation and XP/outcome routing."}
    (args.out / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(actual) - rejected} original keeper session boundaries matched and {rejected} native rejections passed")
    print(dict(coverage))


if __name__ == "__main__":
    main()
