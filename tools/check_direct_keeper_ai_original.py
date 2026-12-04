"""Compare generic route3 goalkeeper choices with a bounded original call.

The supplied private RAM is a captured player8 goal-area action
checkpoint. Random bytes are constructed; this does not simulate live frames.
"""
import argparse
import hashlib
import subprocess
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def original(prg, raw, random):
    memory=ObservedCartridge(prg,raw,None,set())
    memory.registers[6:8]=[26,27]
    memory[0x24],memory[0x25]=26,27
    memory[0x23]=memory[0x22]|7;memory.select=memory[0x23]
    memory[0xe2]=random
    cpu=MPU(memory=memory);cpu.pc,cpu.sp,cpu.p=0xe2ab,0x50,cpu.UNUSED
    for _ in range(500000):
        if memory.bank_at(cpu.pc)==26 and cpu.pc==0x8710:return memory[0x43d],memory[0x43e]
        if cpu.pc<0x8000:raise RuntimeError(f'Unexpected original boundary {cpu.pc:04x}')
        if cpu.pc==0xcaae:
            memory.instruction=None;memory[0x1b]|=128;memory[0x515]=0;memory[0x1c]=memory[0x1e]=0
            if memory[0x498]:memory[0x498]-=1
        memory.instruction=(memory.bank_at(cpu.pc),cpu.pc);cpu.step()
    raise RuntimeError('Original keeper choice instruction limit')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','pack','exe'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();rom=args.rom.read_bytes();raw=args.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(raw)!=2048:
        parser.error('Expected verified Japanese ROM and 2048-byte RAM')
    if (raw[0x2b],raw[0x621],raw[0x441],raw[0x384],raw[0x385])!=(3,0,8,0,0):
        parser.error('Expected first-fixture player8 direct challenge with generic keeper')
    expected=[original(rom[16:262160],raw,i) for i in range(256)]
    batch=''.join(f'0 0 0 3 {i}\n' for i in range(256))
    run=subprocess.run([str(args.exe.resolve()),'--keeper-ai',str(args.pack.resolve())],input=batch,text=True,capture_output=True,check=True)
    got=run.stdout.splitlines()
    if len(got)!=256:raise RuntimeError('Native keeper AI returned wrong number of samples')
    for i,(want,actual) in enumerate(zip(expected,got)):
        if actual!=f'{want[0]} {want[1]}':raise RuntimeError(f'Random {i}: original {want}, native {actual}')
    print('256 generic route3 goalkeeper choices match the original')


if __name__=='__main__':main()
