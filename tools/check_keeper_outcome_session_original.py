#!/usr/bin/env python3
"""Compare prepared keeper decisions and aftermath with the original NES CPU.

The goal menu is an explicit capture boundary. Recovery uses the existing
cooperative scheduler acknowledgement and staged random bytes. Outputs stay
private and do not establish live NMI, presentation, audio or RNG parity.
"""
import argparse
from collections import Counter
import hashlib
from itertools import product
import json
from pathlib import Path
import subprocess

from check_opponent_area_shot_session_original import cpu_at, until
from export_phase_session import export_session
from verify_action_strength import PAYLOAD_SHA256


AREA = 26
OUTLET = (30, 0xDE38)
RECOVERED = (AREA, 0x8C31)
RESTARTS = {(AREA, 0x911C): 0, (AREA, 0x92EE): 1, (AREA, 0x955E): 2}
OUTCOMES = {(AREA, 0x85F0): (59, 0), (AREA, 0x8640): (2, 2),
            (AREA, 0x865B): (57, 3), (AREA, 0x86AE): (58, 4)}


def observe(memory, cpu, targets):
    for instructions in range(50000):
        location = (memory.bank_at(cpu.pc), cpu.pc)
        if location in targets:
            return location, instructions
        if cpu.pc == 0xCAAE or cpu.pc < 0x8000:
            raise RuntimeError(f"Unexpected presentation or invalid CPU address ${cpu.pc:04X}")
        cpu.step()
    raise RuntimeError(f"No prepared keeper outcome at ${cpu.pc:04X}")


def checkpoint(raw, phase, *, track=True, prefix=None, formation_y=None):
    normalized = bytearray(raw)
    normalized[0x600:0x606] = bytes(6)
    data = bytearray(export_session(normalized))
    data.extend(bytes(90))
    data[10], data[258] = 130, phase
    count = raw[0x600]
    if count > 1:
        raise RuntimeError("Keeper outcome observer expected at most one active defender")
    data[28] = count
    data[309:314] = raw[0x601:0x601 + count] + bytes(5 - count)
    data[344:355] = bytes([1]) + raw[0x634:0x638] + raw[0x639:0x63D] + bytes([raw[0x62C], raw[0x61B]])
    if phase in (55, 56, 59):
        data[339:344] = bytes([1, raw[0x62B], raw[0x638], raw[0x61A], 0])
        data[355:358] = bytes([1, raw[0x616], raw[0x612]])
        if not raw[0x30A if raw[0x5FB] == 11 else 0x38E]:
            data[358:361] = bytes([raw[0x43D], raw[0x43E], raw[0x445]])
    data[361:365] = bytes([1, raw[0x28], raw[0x29], raw[0x629]])
    if track:
        historical_y = formation_y if formation_y is not None else (raw[0x308], raw[0x38C])
        data[365:368] = bytes([1, *historical_y])
    if prefix is not None and phase in (55, 56, 59):
        data[370:372] = bytes([1, 255])
        data[372:383] = bytes([1, *prefix, 0, 0, 0, 0, 0, 0])
        data[393:398] = bytes([1, 0, 0, 20, 0])
    data[412:414] = bytes([raw[0x616], 0 if prefix is not None else 255])
    if raw[0x61B]:
        data[10] = 133
        data += bytes([0, 0, 0, raw[0x61B]])
    return bytes(data)


def fixture(base, side, code, action, stun, index, *, area=False):
    raw = bytearray(base)
    keeper = side ^ 11
    owner = side + 1 + index % 10
    x = 204 if side == 0 else 52
    y = (124, 132, 120)[index % 3]
    if area:
        y = 124 if index % 2 == 0 else 132
    destination = ((x - 48) // 8) * 12 + (y - 80) // 8
    attack_subtype = (0, 2, 128, 194)[index % 4]
    if code != 1 and index >= 4:
        attack_subtype = (3, 131, 67, 195)[index % 4]
    if area:
        attack_subtype = 1 + index % 2
    for address, value in (
        (0x5FB, side), (0x441, owner), (0x442, keeper), (0x43B, 0),
        (0x43C, attack_subtype),
        (0x43D, action), (0x43E, 0 if stun else 128 * (index % 2)), (0x445, 0),
        (0x600, int(not stun)), (0x601, keeper if not stun else 0), (0x612, code),
        (0x616, 0), (0x617, 0), (0x5FF, 0), (0xE2, index % 8), (0xE3, (0, 15, 128, 255)[index % 4]),
        (0x634, (91 + index) % 256), (0x636, (179 + index) % 256),
        (0x635, x), (0x637, y), (0x5FE, destination), (0x638, destination), (0x61A, 255),
        (0x61B, 0), (0x62B, index), (0x62C, index % 4 * 64), (0x62D, 0),
        (0x305, (250, 7, 255)[index % 3]), (0x306, (4, 53, 64)[index % 3]),
        (0x307, (49, 79, 80)[index % 3]), (0x308, 108 + index % 47), (0x30A, stun if keeper == 0 else 0),
        (0x389, (250, 7, 255)[index % 3]), (0x38A, (204, 197, 180)[index % 3]),
        (0x38B, (49, 79, 80)[index % 3]), (0x38C, 155 - index % 47), (0x38E, stun if keeper == 11 else 0),
        (0x44B, (0, 1, 128, 255)[index % 4]), (0x2F, index % 3), (0x44C, 0),
        (0x628, 20 + index % 10), (0x44E, 1 + index % 2), (0x532, 0), (0x517, 64),
        (0x5FD, 1 + index % 10), (0x61E, (2 if stun else 227 if action == 1 else 224) if area else 0),
        (0x621, 4 if side and not stun else 0), (0x443, index % 4),
        (0x28, 255 if index % 2 else 0), (0x29, 255 if index % 2 else 7), (0x629, index % 5),
        (0x300 + 12 * keeper, (1, 33, 64)[index % 3]),
        (0x300 + 12 * owner, (1, 33, 64)[(index + 1) % 3]),
    ):
        raw[address] = value
    raw[0x602:0x606] = bytes(4)
    raw[0x639:0x63D] = bytes([35, 1, 145, 2])
    raw[0x454:0x46A] = (65530 if index % 2 else 0).to_bytes(2, "little") * 11
    for ident in (*range(1, 11), *range(12, 22)):
        record = 0x300 + 12 * ident
        raw[record + 5:record + 11] = bytes([21, 52 + ident * 6, 171, 92 + ident * 2, 125, 0])
    return raw


def compare_cases(prg, base, add):
    ordinary = [(0, 0, 0), (1, 1, 0), (2, 0, 0), (2, 1, 0), (3, 0, 0), (3, 1, 0), (0, 0, 3), (1, 0, 7)]
    for side, index in product((0, 11), range(8)):
        choices = ordinary + ([(2, 3, 0), (3, 3, 0)] if side == 0 else [])
        for code, action, stun in choices:
            run_case(prg, base, add, side, code, action, stun, index, tracked=not stun)
    for index, (code, action, stun) in product(range(4), ordinary):
        run_case(prg, base, add, 11, code, action, stun, index, area=True)
    # Force the original boundary router with each goal line and both touchlines.
    # Own-end entries probe the router from controlled in-field coordinates.
    for side, x, y, r_first, r_second in (
        (0, 52, 124, 0, 131), (0, 204, 124, 0, 3), (11, 52, 124, 0, 131), (11, 204, 124, 0, 3),
        (0, 156, 84, 131, 0), (11, 100, 172, 3, 0),
    ):
        run_case(prg, base, add, side, 2, 0, 0, 0, placement=(x, y, r_first, r_second))
    for placement in ((52, 124, 0, 1), (52, 124, 0, 131)):
        run_case(prg, base, add, 11, 2, 0, 0, 0, placement=placement, special_owner=True)
    # A formation snapshot is historical, while DDFD reads the current Y.
    for side in (0, 11):
        for current_y in (107, 139):
            historical_y = 139 if current_y == 107 else 107
            run_case(prg, base, add, side, 3, 0, 0, 0, keeper_y=current_y,
                     formation_y=(historical_y, historical_y))


def run_case(prg, base, add, side, code, action, stun, index, *, area=False, tracked=True,
             placement=None, special_owner=False, keeper_y=None, formation_y=None):
    raw = fixture(base, side, code, action, stun, index, area=area)
    if keeper_y is not None:
        raw[0x38C if side == 0 else 0x308] = keeper_y
    if placement:
        raw[0x635], raw[0x637], raw[0xE2], raw[0xE3] = placement
        x, y, _, _ = placement
        raw[0x5FE] = raw[0x638] = ((x - 48) // 8) * 12 + (y - 80) // 8
    prefix = (3, 5, 255, 255) if area else None
    if area:
        tracked = False
    if code == 2 and not placement:
        # Inward or stationary X jitter permits both keepers' recovered-owner path.
        raw[0xE3] = (0, 129, 130, 131)[index % 4] if side == 0 else index % 4
    if special_owner:
        raw[0x441], raw[0x44C], raw[0x3F1] = 20, 128, 182
    raw = bytes(raw)
    phase = 55 if stun else 56
    label = dict(side=side, code=code, action=action, stun=stun, index=index, area=area,
                 placement=placement, special_owner=special_owner, keeper_y=keeper_y, formation_y=formation_y)
    memory, cpu = cpu_at(prg, raw, 0x891C if stun else 0x859E)
    stop, instructions = observe(memory, cpu, OUTCOMES)
    out_phase, outcome = OUTCOMES[stop]
    prepared = bytes(memory.ram[:2048])
    add(label, "outcome", checkpoint(raw, phase, track=tracked, prefix=prefix, formation_y=formation_y),
        checkpoint(prepared, out_phase, track=tracked, prefix=prefix, formation_y=formation_y), outcome, stop, instructions)
    if out_phase == 59:
        presented = bytearray(prepared)
        presented[0x517], presented[0x532], presented[0x615], presented[0x62D] = index % 2 * 64, 0, index * 8, 0
        memory, cpu = cpu_at(prg, bytes(presented), 0x85BF)
        stop, instructions = observe(memory, cpu, {(AREA, 0x85DD)})
        add(label, "goal", checkpoint(prepared, 59, track=tracked, prefix=prefix, formation_y=formation_y),
            checkpoint(bytes(memory.ram[:2048]), 60, track=tracked, prefix=prefix, formation_y=formation_y), -1, stop, instructions,
            tuple(presented[address] for address in (0x517, 0x532, 0x615, 0x62D)))
    elif out_phase == 57:
        stop, instructions = observe(memory, cpu, {OUTLET})
        final = bytes(memory.ram[:2048])
        actual_y = raw[0x38C if side == 0 else 0x308]
        add(label, "outlet", checkpoint(prepared, 57, track=tracked, prefix=prefix, formation_y=formation_y),
            checkpoint(final, 57, track=tracked, prefix=prefix, formation_y=formation_y), final[0x5FC], stop, instructions,
            (actual_y, 0, 0, 0))
    else:
        stop = until(memory, cpu, {RECOVERED, *RESTARTS}, limit=100000)
        final = bytes(memory.ram[:2048])
        add(label, "recovery", checkpoint(prepared, out_phase, track=tracked, prefix=prefix, formation_y=formation_y),
            checkpoint(final, 6 if stop == RECOVERED else 5, track=tracked, prefix=prefix, formation_y=formation_y),
            RESTARTS.get(stop, -1), stop, None, (final[0x532], 0, 0, 0))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "pack", "exe", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    root = (Path(__file__).resolve().parents[1].parent / "Captain-Majid-analysis").resolve()
    if not args.out.resolve().is_relative_to(root):
        parser.error("Original RAM and reports must stay in Captain-Majid-analysis")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(base) != 2048:
        parser.error("Expected the verified Japanese ROM and a captured RAM checkpoint")
    args.out.mkdir(parents=True, exist_ok=False)
    cases = []

    def add(label, mode, before, expected, event, stop, instructions, numbers=(0, 0, 0, 0)):
        command = f"{mode} {' '.join(map(str, numbers))} {before.hex()}"
        cases.append((dict(label, mode=mode, stop=[stop[0], f"{stop[1]:04X}"],
                           instructions=instructions, event=event), command, expected))

    compare_cases(rom[16:262160], base, add)
    manifest = "\n".join(case[1] for case in cases) + "\n"
    (args.out / "checkpoints.txt").write_text(manifest, encoding="ascii")
    run = subprocess.run([str(args.exe.resolve()), "--original", str(args.pack.resolve())],
                         input=manifest, text=True, capture_output=True, timeout=120, check=False)
    (args.out / "native-output.txt").write_text(run.stdout, encoding="ascii")
    results = []
    for line, (report, _, expected) in zip(run.stdout.splitlines(), cases):
        event, encoded = line.split()
        actual = bytes.fromhex(encoded)
        if int(event) != report["event"] or actual != expected:
            diff = [(i, a, b) for i, (a, b) in enumerate(zip(actual, expected)) if a != b]
            raise RuntimeError(f"{report}: event={event} diffs={diff}, lengths={len(actual)}/{len(expected)}")
        results.append(report)
    if len(cases) != len(results) or run.returncode:
        pending = cases[len(results)][0] if len(results) < len(cases) else None
        raise RuntimeError(f"Native driver stopped at {pending}: {run.stderr.strip()}")
    counts = Counter(report["mode"] for report in results)
    routes = Counter(report["stop"][1] for report in results)
    (args.out / "verification.json").write_text(json.dumps(dict(
        comparisons=len(results), counts=counts, original_boundaries=routes, cases=results,
        scope=__doc__), indent=2) + "\n", encoding="utf-8")
    print(f"{len(results)} exact keeper outcome checkpoints match: {dict(counts)} / {dict(routes)}")


if __name__ == "__main__":
    main()
