"""Compare action5's 17-increment ball projection with the original CPU.

ROM and velocity content remain private; generated cases do not require a game save.
"""
import argparse
import hashlib
import subprocess
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def original(prg, x, y, xf, yf, direction):
    memory = ObservedCartridge(prg, bytes(2048), None, set())
    memory.registers[6:8] = [20, 21]
    memory[0x635], memory[0x637] = x, y
    memory[0x639], memory[0x63b], memory[0x62c] = xf, yf, direction
    memory[0x1fe], memory[0x1ff] = 255, 1
    cpu = MPU(memory=memory); cpu.pc, cpu.sp, cpu.p = 0x8796, 0xfd, cpu.UNUSED
    for _ in range(5000):
        if cpu.pc == 0x200:
            return memory[0x635], memory[0x637]
        if cpu.pc < 0x8000:
            raise RuntimeError(f'Unexpected CPU boundary {cpu.pc:04x}')
        cpu.step()
    raise RuntimeError('Original projection exceeded instruction limit')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'velocity', 'exe'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args(); rom = args.rom.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error('Expected verified Japanese reference ROM')
    cases = [(x, y, xf, yf, direction) for direction in range(256)
             for x, y, xf, yf in ((52,131,0,0), (255,0,255,128), (100,150,17,231))]
    expected = [original(rom[16:262160], *case) for case in cases]
    run = subprocess.run([str(args.exe.resolve()), '--action5-batch', str(args.velocity.resolve())],
                         input=''.join(' '.join(map(str,case))+'\n' for case in cases),
                         capture_output=True, text=True, check=True, timeout=60)
    actual = [tuple(map(int,line.split())) for line in run.stdout.splitlines()]
    if len(actual) != len(expected):
        raise ValueError('Projection result count differs')
    for case, want, got in zip(cases, expected, actual):
        if want != got:
            raise ValueError(f'Projection {case}: original {want}, native {got}')
    print(f'{len(cases)} original action5 ball projections matched')


if __name__ == '__main__':
    main()
