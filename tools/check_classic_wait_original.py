#!/usr/bin/env python3
"""Compare captured original wait/RNG/sound boundaries and native wait queues.

The private capture contains events.csv and event-NNNNNN.ram from an
instrumented, hash-checked original emulator replay. Columns are event, frame,
kind, PC(hex), mapped bank, write address/value(hex), A/X/Y/P/SP(hex), actual
8000/A000 banks(decimal). Kinds: nmi, nmi_return, rng_before/after, sound_before/after,
write and hardware_write. This verifier executes original PRG on py65; it does
not generate sound RAM, NMI timing, PPU reads, controller inputs or audio.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import subprocess

from check_opponent_area_shot_session_original import cpu_at, until
from verify_action_strength import PAYLOAD_SHA256


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_events(path):
    events = []
    for row in csv.reader((path / 'events.csv').open()):
        require(len(row) == 14, 'Expected 14 columns in captured events.csv')
        ident, frame = map(int, row[:2])
        require(ident == len(events), 'Nonsequential original event numbers')
        require(frame > 0 and (not events or frame >= events[-1]['frame']), 'Invalid frame order')
        require(row[2] in ('nmi', 'nmi_return', 'rng_before', 'rng_after', 'sound_before', 'sound_after',
                          'write', 'hardware_write'), 'Unknown captured event kind')
        require(0x8000 <= int(row[3], 16) <= 0xffff and 0 <= int(row[4]) <= 31,
                'Invalid captured CPU PC/bank')
        require(0 <= int(row[5], 16) <= 0xffff and 0 <= int(row[6], 16) <= 255,
                'Invalid captured write address/value')
        require(all(len(x) == 2 and 0 <= int(x, 16) <= 255 for x in row[7:12]),
                'Invalid captured byte register')
        require(all(0 <= int(x) <= 31 for x in row[12:14]), 'Invalid captured mapper banks')
        events.append(dict(id=ident, frame=frame, kind=row[2], pc=int(row[3], 16),
                           bank=int(row[4]), address=int(row[5], 16), value=int(row[6], 16),
                           regs=[int(x, 16) for x in row[7:12]],
                           banks=[int(x) for x in row[12:14]]))
    return events


def ram(path, event):
    raw = (path / f"event-{event['id']:06d}.ram").read_bytes()
    require(len(raw) == 2048, 'Expected 2048-byte original RAM capture')
    return raw


def original_call(prg, before, entry, stop, apu_expected=None, details=None, mapper_select=None):
    # cpu_at supplies the bounded cartridge. Restore every captured RAM byte:
    # its usual area-shot scratch setup is inappropriate for sound/RNG replay.
    memory, cpu = cpu_at(prg, before, entry['pc'])
    memory.ram[:2048] = before
    memory.registers[6:8] = entry['banks']
    memory.select = before[0x23] if mapper_select is None else mapper_select
    cpu.a, cpu.x, cpu.y, cpu.p, cpu.sp = entry['regs']
    apu, required, written = [], set(), set()
    base_class = type(memory)

    class CapturedSoundMemory(base_class):
        def __getitem__(self, address):
            if isinstance(address, int) and address < 0x2000:
                canonical = address & 2047
                if canonical not in written:
                    required.add(canonical)
            if details is not None and isinstance(address, int) and address >= 0x8000:
                details.setdefault('rom_banks', set()).add(self.bank_at(address))
            return super().__getitem__(address)

        def __setitem__(self, address, value):
            if isinstance(address, int):
                if 0x4000 <= address <= 0x4017:
                    apu.append((address, value))
                    return  # Record a write-only APU boundary, never invent reads.
                if address < 0x2000:
                    written.add(address & 2047)
                    if details is not None:
                        details.setdefault('ram_writes', set()).add(address & 2047)
            super().__setitem__(address, value)

    memory.__class__ = CapturedSoundMemory
    until(memory, cpu, {(stop['bank'], stop['pc'])}, 200000)
    if apu_expected is not None:
        require(apu == apu_expected, f"Original sound APU writes differ at frame {entry['frame']}")
    require(memory.registers[6:8] == stop['banks'], 'Original mapper banks differ')
    return bytes(memory.ram[:2048]), [cpu.a, cpu.x, cpu.y, cpu.p, cpu.sp], required, apu


def verify_capture(prg, path, lines, report):
    events = load_events(path)
    source_report = json.loads((path / 'report.json').read_text())
    require(source_report['state_hash_mismatches'] == 0, 'Original capture failed replay hashes')
    require(isinstance(source_report.get('frames'), int) and source_report['frames'] > 0 and
            isinstance(source_report.get('initial_sha256'), str) and
            len(source_report['initial_sha256']) == 64, 'Malformed capture provenance')
    if 'controlled_clock_injection' in source_report:
        injection = source_report['controlled_clock_injection']
        require(injection == dict(after_frame=122, address=0x5f7, value=113, other_RAM_injection=False) and
                source_report.get('reference_hash_comparisons_before_injection') == 121,
                'Unrecognized controlled capture provenance')
    frames = {}
    required_sound_inputs, sound_hashes, sound_scratch, sound_rom_banks = set(), set(), set(), set()
    coverage = Counter()
    carries, windows, frame_rows = Counter(), [], {}
    for event in events:
        frames.setdefault(event['frame'], []).append(event)
    for frame, ordered in frames.items():
        milestones = [e for e in ordered if e['kind'] not in ('write', 'hardware_write')]
        require([e['kind'] for e in milestones] ==
                ['nmi', 'rng_before', 'rng_after', 'nmi_return', 'sound_before', 'sound_after'],
                f'Unexpected frame/NMI/random/sound order at frame {frame}')
        _, rng_in, rng_out, nmi_return, sound_in, sound_out = milestones
        controller = [e for e in ordered if e['kind'] == 'hardware_write' and e['address'] == 0x4016]
        require(len(controller) == 2 and all(rng_out['id'] < e['id'] < nmi_return['id'] for e in controller),
                'Original controller strobes did not follow RNG and precede cooperative sound')
        require(any(e['kind'] == 'hardware_write' and e['address'] == 0x4014 and
                    e['id'] < rng_in['id'] for e in ordered), 'Missing original OAM DMA before random update')
        coverage['original_controller_strobe_writes'] += len(controller)
        countdowns = [e for e in ordered if e['kind'] == 'write' and e['pc'] == 0xcaa1 and
                      e['address'] in (5, 9, 13, 17, 21)]
        require(all(nmi_return['id'] < e['id'] for e in countdowns),
                'Original scheduler countdown preceded NMI return')
        coverage['original_task_countdown_writes'] += len(countdowns)
        coverage['task_countdowns_before_sound'] += sum(e['id'] < sound_in['id'] for e in countdowns)
        coverage['task_countdowns_after_sound'] += sum(e['id'] > sound_out['id'] for e in countdowns)
        coverage['frames_without_task_countdown'] += not countdowns
        before, after = ram(path, rng_in), ram(path, rng_out)
        result, registers, _, _ = original_call(prg, before, rng_in, rng_out)
        require(result == after and registers == rng_out['regs'],
                f'Original random CPU mismatch at frame {frame}')
        writes = [e['address'] for e in ordered
                  if rng_in['id'] < e['id'] < rng_out['id'] and e['kind'] == 'write']
        # ROL/INC produce both dummy and final bus writes on the real NES CPU.
        require(writes == [0xe2] * 5 + [0xe3, 0xe1, 0xe1], 'Original E2/E3/E1 write order differs')
        carry = rng_in['regs'][3] & 1
        carries[carry] += 1
        frame_rows[frame] = (before, after, carry)
        lines.append(f'observed 1 {carry} {before.hex()} {after.hex()}\n')
        coverage['original_rng_cpu_calls'] += 1
        # Both incoming carry values against unchanged authentic sound/player
        # bytes. This second call is controlled, not an observed NMI outcome.
        variant = {**rng_in, 'regs': list(rng_in['regs'])}
        variant['regs'][3] ^= 1
        controlled, _, _, _ = original_call(prg, before, variant, rng_out)
        lines.append(f'observed 1 {carry ^ 1} {before.hex()} {controlled.hex()}\n')
        coverage['controlled_opposite_carry_calls'] += 1

        sound_before, sound_after = ram(path, sound_in), ram(path, sound_out)
        apu_expected = [(e['address'], e['value']) for e in ordered
                        if sound_in['id'] < e['id'] < sound_out['id'] and
                        e['kind'] == 'hardware_write' and 0x4000 <= e['address'] <= 0x4017]
        details = {}
        result, registers, needed, apu = original_call(prg, sound_before, sound_in, sound_out, apu_expected, details)
        require(result == sound_after and registers == sound_out['regs'],
                f'Original bank12 sound CPU mismatch at frame {frame}')
        required_sound_inputs.update(needed)
        sound_scratch.update(a for a in details['ram_writes'] if a < 0x700)
        sound_rom_banks.update(details['rom_banks'])
        # Measure initial-RAM independence in the observed branches. Keep CPU
        # state and hardware mapping explicit; never substitute this poison for
        # an actual captured sound input in a native observed wait.
        poisoned = bytearray(sound_before)
        for address in range(0x700):
            poisoned[address] = (address * 37 + frame * 19) & 255
        counterfactual, poisoned_regs, _, _ = original_call(
            prg, poisoned, sound_in, sound_out, apu_expected, mapper_select=sound_before[0x23])
        require(counterfactual[0x700:] == sound_after[0x700:] and poisoned_regs == sound_out['regs'],
                'Sound depends on initial RAM outside the measured input set')
        coverage['controlled_external_ram_poison_calls'] += 1
        sound_hashes.add(hashlib.sha256(sound_before[0x700:]).hexdigest())
        coverage['original_sound_cpu_calls'] += 1
        coverage['original_apu_writes'] += len(apu)
        for length in (1, 2, 3, 5, 10, 20):
            lines.append(f'provisional {length} {0x12345678 ^ frame} {before.hex()}\n')
            coverage['native_provisional_frames'] += length

    # Locate complete actual task0 waits using original RNG-entry countdown,
    # not a clock/owner whitelist. Test all suffix lengths without altering RAM.
    for frame in sorted(frame_rows):
        before = frame_rows[frame][0]
        count = before[5]
        if count < 2 or frame_rows.get(frame - 1, (bytes(2048),))[0][5] == count + 1:
            continue
        if not all(frame + i in frame_rows and frame_rows[frame + i][0][5] == count - i
                   for i in range(count)):
            continue
        final = frames[frame + count - 1]
        require(any(e['kind'] == 'write' and e['address'] == 5 and e['value'] == 0 and
                    e['pc'] == 0xcaa1 for e in final), 'Wait did not decrement to zero in CPU')
        windows.append(dict(first_frame=frame, length=count, clock=before[0x5f7] | before[0x5f8] << 8,
                            owner=before[0x441]))
        for length in (1, 2, 3, 5, 10, 20):
            if length > count:
                continue
            lines.append(f'observed {length} ')
            for index in range(frame + count - length, frame + count):
                b, a, carry = frame_rows[index]
                lines.append(f'{carry} {b.hex()} {a.hex()} ')
            lines.append('\n')
            coverage['native_observed_multiframe_frames'] += length
    require(any(w['length'] == 20 for w in windows), 'Missing actual 20-frame original wait')
    external = sorted(a for a in required_sound_inputs if not 0x700 <= a <= 0x7ff)
    report.append(dict(capture=str(path), capture_provenance=source_report,
                       coverage=dict(coverage), actual_incoming_carries=dict(carries),
                       actual_waits=windows, distinct_sound_ram_states=len(sound_hashes),
                       sound_read_before_write_addresses=sorted(required_sound_inputs),
                       sound_inputs_outside_0700_07ff=external,
                       sound_scratch_written_outside_0700_07ff=sorted(sound_scratch),
                       sound_rom_banks_read=sorted(sound_rom_banks),
                       conclusion='These captured bank12 branches read initial RAM only in $0700..07FF; '
                       'zero-page/stack scratch is written before use. Poisoning every other initial RAM byte '
                       'preserves sound RAM, CPU exit registers and APU writes with explicit entry registers '
                       'and mapper state. This measured set is not proof for unobserved commands/channels. '
                       'ROM/mapper context and actual preceding scheduler/script sound-command writes remain '
                       'required. Whole-frame NMI/PPU/controller/tasks are outside this sound-kernel replay.'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--capture', type=Path, action='append', required=True)
    parser.add_argument('--exe', type=Path, required=True, help='classic-wait-scheduler-tests executable')
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    private = (Path(__file__).resolve().parents[1].parent / 'Captain-Majid-analysis').resolve()
    destination = args.out.resolve()
    require(destination != private and destination.is_relative_to(private),
            'Outputs must remain beneath private Captain-Majid-analysis')
    require(not destination.exists(), 'Choose a fresh private output directory for each verification attempt')
    rom = args.rom.read_bytes()
    require(len(rom) == 393232 and hashlib.sha256(rom[16:]).hexdigest() == PAYLOAD_SHA256,
            'Expected approved Japanese original ROM')
    args.out.mkdir(parents=True, exist_ok=False)
    lines, captures = [], []
    for path in args.capture:
        verify_capture(rom[16:262160], path, lines, captures)
    input_path = args.out / 'native-input.txt'
    input_path.write_text(''.join(lines))
    run = subprocess.run([str(args.exe.resolve()), '--original', str(input_path.resolve())],
                         capture_output=True, text=True, timeout=120)
    (args.out / 'native.log').write_text(run.stdout + run.stderr)
    require(run.returncode == 0, f'Native wait comparison failed: {run.stderr}')
    expected_rows = ['PASS ' + ' '.join(line.split()[:2]) for line in lines
                     if line.startswith(('observed ', 'provisional '))]
    require(run.stdout.splitlines() == expected_rows, 'Native comparison row count/order differs')
    result = dict(format='classic-wait-original-v1', captures=captures,
                  native_rows=len(run.stdout.splitlines()),
                  observed_order='NMI entry/PPU/OAM/mapper work, RNG, controller polling, '
                  'NMI return, cooperative scheduler/tasks and bank12 sound. Main-task rounds can '
                  'straddle video frames: task countdowns occur both before and after sound. '
                  'Verified event ordering is bounded to captured branches; hardware writes do not emulate reads.',
                  scope='Captured CPU boundaries and explicit countdown/RNG queues only. '
                  'No native sound, scheduler/NMI, audio or current native clock113 provenance is reconstructed.')
    (args.out / 'verification.json').write_text(json.dumps(result, indent=2))
    print(json.dumps(dict(native_rows=result['native_rows'], captures=len(captures), status='PASS')))


if __name__ == '__main__':
    main()
