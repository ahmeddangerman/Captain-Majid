#!/usr/bin/env python3
"""Compare true restart receipts with the next control/action operation.

Five bounded CPU chains use three constructed throw fixtures. Home shot,
home movement, away ordinary-AI preparation and home one-two picker/cancel use
separate declared input sequences. The fifth starts with two nearby defenders
and old subtype bytes, then reaches a real selected-prefix field encounter.
No post-entry phase/action/timer/position/subtype is injected. Frame/script
ACKs and sampled controller/RNG/presentation values are explicit dependencies,
not live NMI/audio/presentation or complete-match evidence.
"""
import argparse
from collections import deque
import hashlib
import json
from pathlib import Path
import subprocess
import sys

import check_boundary_restart_original as boundary
from reference_identity import PAYLOAD_SHA256


PRIVATE = Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"
SECTIONS = ("home-action", "home-movement", "away-action", "home-one-two", "home-active-defense")


class FollowupDone(Exception):
    pass


class FollowupRecorder(boundary.Recorder):
    def add(self, command, *args, **kwargs):
        if command.startswith("throw-start "):
            command = "throw-start-choices " + command[len("throw-start "):]
        return super().add(command, *args, **kwargs)


class FollowupTrace(boundary.ThrowInputTrace):
    def __init__(self, prg, raw):
        super().__init__(prg, raw)
        self.followup = False
        self.next_control_input = (0, 0)
        self.menu_inputs = deque()
        self.field_round_inputs = []
        self.memory.watched |= set(range(0x430, 0x44F)) | set(range(0x600, 0x639))
        self.memory.watched.add(0x5FD)

    def advance(self, targets, move=False):
        for step in range(500000):
            here = self.at()
            if here in targets and (step or not move):
                return here
            m, cpu = self.memory, self.cpu
            boundary.require(cpu.pc >= 0x8000, f"Original follow-up left PRG at {here}")
            if here == (26, 0x9201):
                boundary.require(bool(self.logical_inputs), "Missing actual throw input")
                self.controller = self.logical_inputs.popleft()
                self.input_observed = True
                m.instruction = None
                m[0x1C], m[0x1E] = self.controller
                self.input_events.append(dict(pc="26:9201", held=self.controller[0], pressed=self.controller[1]))
            if self.followup:
                if cpu.pc == 0xE412:
                    # E40C pushed the actual loop ID before its real frame
                    # wait. E412 calls E349, which consumes these buttons.
                    ident = m.ram[0x100 + ((cpu.sp + 1) & 255)]
                    self.field_round_inputs.append({"id": ident, "held": m[0x1C],
                        "pressed": m[0x1E], "pc": "31:E412",
                        "controlled_player_before": m[0x5FD]})
                if cpu.pc == 0xE14A:
                    self.controller = self.next_control_input
                    m.instruction = None
                    m[0x1C], m[0x1E] = self.controller
                    self.input_events.append(dict(pc="31:E14A", held=self.controller[0], pressed=self.controller[1]))
                if cpu.pc == 0xD5EA:
                    boundary.require(bool(self.menu_inputs), "Actual action menu needs a declared input")
                    self.controller = self.menu_inputs.popleft()
                    m.instruction = None
                    m[0x1C], m[0x1E] = self.controller
                    self.input_events.append(dict(pc="30:D5EA", held=self.controller[0], pressed=self.controller[1]))
                if cpu.pc == 0xCFA9:
                    m.instruction = None
                    m[0x1C] = m[0x1E] = 128
                    self.input_events.append(dict(pc="30:CFA9", held=128, pressed=128))
            if cpu.pc == 0xCAAE:
                m.instruction = None
                m[0x1B] |= 128
                m[0x515] = 0
                m[0x1C], m[0x1E] = self.controller[0], 0 if self.input_observed else 128
                if m[0x498]:
                    m[0x498] -= 1
                self.acknowledgements += 1
            m.instruction = here
            cpu.step()
            self.instructions += 1
            boundary.require(self.instructions <= boundary.CHAIN_INSTRUCTION_LIMIT and
                             self.acknowledgements <= boundary.CHAIN_ACKNOWLEDGEMENT_LIMIT,
                             f"Original follow-up exceeded total CPU/wait bounds at {here}")
        raise RuntimeError(f"Original follow-up exceeded operation bound at {self.at()}")


class ActiveDefenseTrace(FollowupTrace):
    def __init__(self, prg, raw):
        # These controlled inputs precede the real8CA4 caller. Selection and
        # subsequent subtype replacement execute only original instructions.
        raw = bytearray(raw)
        raw[0x613] = 4
        raw[0x606:0x60B] = bytes((3, 128, 3, 128, 3))
        for ident, y in ((12, 84), (13, 92)):
            raw[0x300 + 12 * ident] = 0
            boundary.put_word(raw, 0x301 + 12 * ident, 100)
            boundary.put_word(raw, 0x305 + 12 * ident, 64 * 256 + 123)
            boundary.put_word(raw, 0x307 + 12 * ident, y * 256 + 234)
            raw[0x309 + 12 * ident] = boundary.cell(64, y)
        super().__init__(prg, raw)


def random_bytes(memory):
    return f"{memory[0xE2]} {memory[0xE3]}"


def runtime_command(memory, held=0, pressed=0):
    return f"runtime-field 0 {held} {pressed} " + boundary.presentation_observation(memory)


def followup(trace, recorder, case):
    memory = trace.memory
    trace.followup = True
    case = {**case, "matrix": "post-restart-control"}
    section = case["followup"]
    original_scratch = {address: memory[address] for address in
                        (0x616, 0x612, 0x625, 0x43D, *range(0x606, 0x610))}

    def add(command, stage):
        recorder.add(command, trace, case, stage)

    def assert_choices():
        raw = memory.ram
        values = [*raw[0x60B:0x610], *raw[0x606:0x60B]]
        add("assert-choices " + " ".join(map(str, values)), "read-only-decoded-HDC-assertion")
        recorder.coverage["read-only-HDC-assertions"] += 1

    if section == "home-movement":
        start_fraction = (memory[0x634], memory[0x636])
        trace.next_control_input = (1, 1)
        boundary.require(memory[0x614] == 10, "Actual control setup timer is not10")
        for index in range(10):
            command = "field-poll 1 1 " + random_bytes(memory)
            trace.advance({(31, 0xE145)}, move=True)
            boundary.require(memory[0x614] == 9 - index, "Actual poll timer failed to decrement")
            add(command, f"actual-control-poll-timer-{memory[0x614]}")
        command = "field-poll 1 1 " + random_bytes(memory)
        trace.advance({(31, 0xE1E7)}, move=True)
        boundary.require((memory[0x634], memory[0x636]) == start_fraction,
                         "Actual movement changed ball low fractions")
        boundary.require(memory[0x635] == 63 and memory[0x637] == 84,
                         "Declared movement case no longer reaches actual63/84")
        add(command, "actual-decision-movement-before-control-clock-E1E7")
        assert_choices()
    elif section == "home-active-defense":
        trace.next_control_input = (1, 1)
        for index in range(10):
            command = "field-poll 1 1 " + random_bytes(memory)
            trace.advance({(31, 0xE145)}, move=True)
            add(command, f"active-prefix-control-timer-{memory[0x614]}")
        command = "field-poll 1 1 " + random_bytes(memory)
        trace.advance({(31, 0xE1E7)}, move=True)
        add(command, "active-prefix-decision-before-clock-E1E7")
        command = "field-clock " + random_bytes(memory)
        trace.advance({(31, 0xE1FA)})
        add(command, "active-prefix-clock-before-field-round-E1FA")
        round_random = random_bytes(memory)
        first_sample = len(trace.field_round_inputs)
        stop = trace.advance({(31, 0xE4B6), (31, 0xE145)})
        boundary.require(stop == (31, 0xE4B6) and memory[0x600] == 2,
                         "True post-restart round did not select its two supplied nearby defenders")
        recorder.observation(trace, case, "actual E4B6 selected prefix still retains old3/128 subtypes")
        trace.advance({(31, 0xE4BE)})
        samples = trace.field_round_inputs[first_sample:]
        boundary.require([sample["id"] for sample in samples] == list(range(22)),
                         "Positive-prefix round lost its ordered22 controller samples")
        command = "field-round-observed " + round_random + " " + " ".join(
            str(sample[key]) for sample in samples for key in ("held", "pressed"))
        recorder.observation(trace, case, "actual positive-prefix22 E412 samples: " + json.dumps(samples))
        add(command, "actual-selected-prefix-before-home-menu-E4BE")
        assert_choices()
        trace.next_control_input = (0, 0)
        trace.menu_inputs = deque([(1, 1), (128, 128)])
        trace.advance({(30, 0xD5E5)})
        # Opening consumes actual post-script facing/motion, which differ
        # from the pre-menu movement sample in this selected-prefix case.
        add(runtime_command(memory), "actual-selected-prefix-home-menu-D5E5")
        for held, pressed, target, stage in (
                (1, 1, (30, 0xD5E5), "actual-selected-prefix-Up-shot"),
                (128, 128, (30, 0xD67C), "actual-selected-prefix-A-confirmed")):
            command = runtime_command(memory, held, pressed)
            trace.advance({target}, move=True)
            add(command, stage)
        command = runtime_command(memory)
        trace.advance({(26, 0x8047)})
        recorder.observation(trace, case, "actual8047 before selector2 still has old active3/128")
        trace.advance({(26, 0x804C)})
        recorder.observation(trace, case, "actual selector2 writes active606/607 at28:8634 BEFORE8F72")
        boundary.require(list(memory.ram[0x606:0x60B]) == [0, 0, 3, 128, 3],
                         "Owning AI chooser failed to replace only active old subtype bytes")
        trace.advance({(26, 0x804F)})
        add(command, "actual-selected-prefix-attack-prepared-804F")
        assert_choices()
    elif section in ("home-action", "home-one-two"):
        trace.next_control_input = (64, 64)
        command = "field-poll 64 64 " + random_bytes(memory)
        trace.advance({(31, 0xE38A)})
        add(command, "actual-action-menu-pending-decimal68-hex44")
        command = runtime_command(memory)
        trace.advance({(30, 0xD5E5)})
        add(command, "actual-home-action-menu-D5E5")
        direction = 4 if section == "home-one-two" else 1
        trace.menu_inputs = deque([(direction, direction), (128, 128)])
        for held, pressed, target, stage in (
                (direction, direction, (30, 0xD5E5), "actual-home-direction-ordinary-one-two" if section == "home-one-two" else "actual-home-direction-ordinary-shot"),
                (128, 128, (30, 0xD67C), "actual-home-attack-choice-D67C")):
            command = runtime_command(memory, held, pressed)
            trace.advance({target}, move=True)
            add(command, stage)
        command = runtime_command(memory)
        if section == "home-one-two":
            fractions = (memory[0x634], memory[0x636])
            for target, purpose in (((30, 0xD717), "actual one-two raw0 affordability before selector6 bookkeeping"),
                                    ((30, 0xD979), "actual post-affordability move flags before script56"),
                                    ((30, 0xD986), "actual post56 presentation before integer-only E6EC"),
                                    ((30, 0xD989), "actual E6EC retains original ball low fractions")):
                trace.advance({target})
                recorder.observation(trace, case, purpose)
            trace.advance({(30, 0xD9DC)})
            boundary.require(memory[0x430] > 0 and memory[0x625] == 0,
                             "Declared true one-two case lost its actual nonempty partner picker")
            boundary.require((memory[0x634], memory[0x636]) == fractions,
                             "Actual one-two entry copied carrier fractions")
            add(command, "actual-one-two-partner-picker-D9DC")
            command = runtime_command(memory, 0, 64)
            trace.advance({(30, 0xD9E1)})
            memory.instruction = None
            memory[0x1C], memory[0x1E] = 0, 64
            trace.controller = (0, 64)
            trace.input_events.append(dict(pc="30:D9E1", held=0, pressed=64))
            trace.advance({(30, 0xD5E5)})
            boundary.require(memory[0x62D] == 130 and (memory[0x634], memory[0x636]) == fractions,
                             "Actual one-two cancel changed its retained mode or ball fractions")
            add(command, "actual-one-two-B-cancel-menu-D5E5")
            assert_choices()
        else:
            for target, purpose in (((30, 0xD717), "actual raw0 affordability before normalization"),
                                    ((30, 0xD792), "actual post-affordability shot normalization"),
                                    ((30, 0xD70C), "actual menu exit before new preparation"),
                                    ((26, 0x8F72), "actual once-only new attack preparation entry")):
                trace.advance({target})
                recorder.observation(trace, case, purpose)
            trace.advance({(26, 0x804F)})
            add(command, "actual-new-home-ordinary-shot-prepared-804F")
            assert_choices()
            command = runtime_command(memory)
            trace.advance({(26, 0x8127)})
            add(command, "actual-new-empty-field-prefix-8127")
    else:
        trace.next_control_input = (0, 0)
        for _ in range(100):
            command = "field-poll 0 0 " + random_bytes(memory)
            stop = trace.advance({(31, 0xE145), (31, 0xE1E7), (31, 0xE19B)}, move=True)
            add(command, "actual-away-AI-cell-decision-E19B" if stop[1] == 0xE19B else
                "actual-away-control-clock-pending-E1E7" if stop[1] == 0xE1E7 else
                "actual-away-control-timer-poll-E145")
            if stop == (31, 0xE19B):
                break
            if stop == (31, 0xE1E7):
                command = "field-clock " + random_bytes(memory)
                trace.advance({(31, 0xE1FA)})
                add(command, "actual-control-clock-and-energy-before-field-round-E1FA")
                round_random = random_bytes(memory)
                first_sample = len(trace.field_round_inputs)
                trace.advance({(31, 0xE145)})
                samples = trace.field_round_inputs[first_sample:]
                boundary.require([sample["id"] for sample in samples] == list(range(22)),
                                 "Original field round did not consume exactly ordered22 player samples")
                command = "field-round-observed " + round_random + " " + " ".join(
                    str(sample[key]) for sample in samples for key in ("held", "pressed"))
                recorder.observation(trace, case, "actual22 ordered E412/E349 controller samples: " + json.dumps(samples))
                add(command, "actual-observed-field-round-before-next-control-E145")
        else:
            raise RuntimeError("Actual away carrier did not reach a new AI cell within100 polls")
        command = runtime_command(memory)
        for target, purpose in (((31, 0xE1B2), "actual bank28 AI chooser return, new physical638 independent of624"),
                                ((26, 0x8F72), "actual new away preparation entry")):
            trace.advance({target})
            recorder.observation(trace, case, purpose)
        trace.advance({(31, 0xE1CB)})
        add(command, "actual-new-away-AI-pass-prepared-E1CB")
        assert_choices()
    boundary.require(all(memory[address] == value for address, value in original_scratch.items()
                         if not (section == "home-one-two" and address == 0x625)
                         and not (section == "home-active-defense" and
                                  (address == 0x43D or 0x606 <= address < 0x608 or 0x60B <= address < 0x60D))),
                     "Next action unexpectedly wrote retained616/612/625/HDC/043D; investigate owning instruction")
    recorder.finish_chain(trace, case, 0)
    raise FollowupDone()


def original(prg, base, output, sections):
    recorder = FollowupRecorder(output)
    prior_trace = boundary.ThrowInputTrace
    prior_configurations = boundary.throw_area_configurations
    prior_control = boundary.record_control_setup
    boundary.ThrowInputTrace = FollowupTrace

    def control(trace, result, case, target=False, score=False):
        prior_control(trace, result, case, target, score)
        followup(trace, result, case)
    boundary.record_control_setup = control
    try:
        for section in sections:
            boundary.ThrowInputTrace = ActiveDefenseTrace if section == "home-active-defense" else FollowupTrace
            side = 11 if section == "away-action" else 0
            case = dict(matrix="throw-area", family="routes", side=side, x=196 if side else 52,
                        bottom=False, nominal_area=False, variant=0, prefix=0,
                        retained_action=1, followup=section)
            boundary.throw_area_configurations = lambda: [case]
            try:
                boundary.throw_area_chains(prg, base, recorder)
            except FollowupDone:
                pass
        return recorder
    finally:
        recorder.close()
        boundary.ThrowInputTrace = prior_trace
        boundary.throw_area_configurations = prior_configurations
        boundary.record_control_setup = prior_control


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "ram", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    for name in ("exe", "pack", "velocity", "distance"):
        parser.add_argument("--" + name, type=Path)
    parser.add_argument("--original-only", action="store_true")
    parser.add_argument("--sections", nargs="+", choices=SECTIONS, default=list(SECTIONS))
    args = parser.parse_args()
    if len(args.sections) != len(set(args.sections)):
        parser.error("Select each complete section once")
    repo_root = Path(__file__).resolve().parents[1].resolve()
    private = PRIVATE.resolve()
    if not (private / "Japanese-base-md5-77012436.nes").is_file():
        rom_parent = args.rom.resolve().parent
        if rom_parent.name == "Captain-Majid-analysis" and not rom_parent.is_relative_to(repo_root):
            private = rom_parent
    for path in (args.rom, args.ram, args.out, args.pack, args.velocity, args.distance):
        if path and not path.resolve().is_relative_to(private):
            parser.error("All input data/output paths must remain in private Captain-Majid-analysis")
    if args.out.exists():
        parser.error("Output must be a new private directory")
    if not args.original_only and any(getattr(args, name) is None for name in ("exe", "pack", "velocity", "distance")):
        parser.error("Native comparison needs --exe --pack --velocity --distance")
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or rom[:4] != b"NES\x1a" or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error("Expected approved original payload")
    if len(base) != 2048:
        parser.error("Expected private2048-byte RAM seed")
    args.out.mkdir(parents=True)
    sources = [Path(__file__), Path(boundary.__file__),
               *[Path(__file__).with_name(name) for name in (
                   "check_field_encounter_original.py", "check_general_pass_original.py",
                   "check_opponent_area_shot_session_original.py", "trace_field_script.py", "reference_identity.py")]]
    hashes = {path.name: boundary.sha256(path) for path in sources}
    recorder, native_rows = None, []
    try:
        recorder = original(rom[16:262160], base, args.out, args.sections)
        boundary.require(len(recorder.chains) == len(args.sections), "A declared follow-up chain was omitted")
        native_rows = []
        run = None
        if not args.original_only:
            command = [str(args.exe.resolve()), str(args.pack.resolve()), str(args.velocity.resolve()),
                       "--distance", str(args.distance.resolve())]
            run = subprocess.run(command, input="\n".join(recorder.commands) + "\n",
                                 text=True, capture_output=True, timeout=120)
            (args.out / "native.stdout").write_text(run.stdout)
            (args.out / "native.stderr").write_text(run.stderr)
            native_rows = [list(map(int, line.split())) for line in run.stdout.splitlines()]
            for index, (got, wanted) in enumerate(zip(native_rows, recorder.expected)):
                boundary.require(got == wanted, f"Native mismatch at row{index} {recorder.labels[index]}: "
                                 f"{[(i,a,b) for i,(a,b) in enumerate(zip(got,wanted)) if a!=b][:20]}; widths{len(got)}/{len(wanted)}")
            boundary.require(run.returncode == 0, f"Native exited{run.returncode} after{len(native_rows)} exact rows: {run.stderr.strip()}")
            boundary.require(len(native_rows) == len(recorder.expected), "Native row count differs; no subset comparison accepted")
        boundary.require(hashes == {path.name: boundary.sha256(path) for path in sources}, "Oracle source changed during run")
        summary = {"original_only": args.original_only, "sections": args.sections,
                   "original_checkpoints": len(recorder.expected), "native_rows": len(native_rows),
                   "cpu_chains": len(recorder.chains), "starting_RAM_configurations":
                       int(any(section not in ("away-action", "home-active-defense") for section in args.sections)) +
                       int("away-action" in args.sections) + int("home-active-defense" in args.sections),
                   "projection_widths": sorted({len(row) for row in recorder.expected}),
                   "coverage": dict(recorder.coverage), "source_sha256": hashes,
                   "rom_payload_sha256": PAYLOAD_SHA256, "ram_sha256": boundary.sha256(args.ram),
                   "native_executable_sha256": boundary.sha256(args.exe) if args.exe else None,
                   "content_pack_sha256": boundary.sha256(args.pack) if args.pack else None,
                   "velocity_content_sha256": boundary.sha256(args.velocity) if args.velocity else None,
                   "pass_distance_content_sha256": boundary.sha256(args.distance) if args.distance else None,
                   "scope": __doc__, "knownness": "New field dispatch compares227 core columns. Old target scratch is original-only metadata. Read-only HDC assertions separately check all10 decoded bytes; no reset is invented.",
                   "field_round_inputs": "Every round logs22 actual post-wait E412/E349 samples and supplies them to the native existing observed-round API. Cooperative ACK button samples are retained, not silently replaced by idle input.",
                   "roundtrip_contract": "Native driver retains runtime across commands and continues from decoded CMJSESSION and CMJMATCH every row"}
        (args.out / "verification.json").write_text(json.dumps(summary, indent=2) + "\n")
        print(f"{'OBSERVED' if args.original_only else 'GREEN'} {len(recorder.expected)} checkpoints /{len(recorder.chains)} true caller CPU chains; post-restart follow-up only")
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        (args.out / "failure.json").write_text(json.dumps({"error": str(error), "source_sha256": hashes,
            "native_rows": len(native_rows), "original_checkpoints": len(recorder.expected) if recorder else None,
            "next_label": recorder.labels[len(native_rows)] if recorder and len(native_rows)<len(recorder.labels) else None,
            "native_executable_sha256": boundary.sha256(args.exe) if args.exe else None}, indent=2) + "\n")
        print(str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
