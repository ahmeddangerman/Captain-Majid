#!/usr/bin/env python3
"""Compare the numeric defender post-comparison branch with a private ROM.

This bounds the check before original result-4 presentation; it does not
emulate that presentation, the following menu, or a live match.
"""
import argparse
import hashlib
import itertools
import subprocess
from pathlib import Path

from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def original(prg, base, values):
    result, count, defender, action, x, y, random = values
    ram = bytearray(base)
    for offset, value in ((0x612, result), (0x600, count), (0x442, defender),
                          (0x43d, action), (0x635, x), (0x637, y), (0xe2, random)):
        ram[offset] = value
    memory = ObservedCartridge(prg, ram, None, set())
    memory.registers[6:8] = [26, 27]
    memory[0x24], memory[0x25] = 26, 27
    memory[0x23] = memory[0x22] | 7
    memory.select = memory[0x23]
    cpu = MPU(memory=memory)
    cpu.pc, cpu.sp, cpu.p = 0x8e33, 0xfd, cpu.UNUSED
    for _ in range(200):
        if cpu.pc in (0x8e6a, 0x8e6d):
            return memory[0x612]
        if cpu.pc < 0x8000:
            raise RuntimeError(f'Unexpected original PC {cpu.pc:04x}')
        cpu.step()
    raise RuntimeError('Original post-comparison instruction bound')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'ram', 'exe'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    rom, base = args.rom.read_bytes(), args.ram.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256 or len(base) != 2048:
        parser.error('Expected the verified original ROM and private 2048-byte RAM')
    cases = list(itertools.product((0, 1, 2, 3), (0, 1, 5), (0, 11, 12),
                                   (2, 4, 5, 6), (79, 80, 175, 176),
                                   (95, 96, 159, 160), (15, 16, 63, 64)))
    expected = [original(rom[16:262160], base, case) for case in cases]
    proc = subprocess.run([str(args.exe.resolve()), '--postcompare'],
                          input=''.join(' '.join(map(str, case)) + '\n' for case in cases),
                          text=True, capture_output=True, check=True)
    actual = [int(line) for line in proc.stdout.splitlines()]
    if len(actual) != len(expected):
        raise RuntimeError('Native result count differs')
    for case, got, wanted in zip(cases, actual, expected):
        if got != wanted:
            raise RuntimeError(f'Case {case}: native {got}, original {wanted}')
    print(f'{len(cases)} constructed original defender post-comparison cases matched')


if __name__ == '__main__':
    main()
