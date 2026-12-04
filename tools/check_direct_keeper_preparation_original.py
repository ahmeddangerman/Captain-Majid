"""Compare ordinary direct keeper move preparation with original CPU calls.

This surveys the first-fixture generic opposing keeper and subtype0; profiles,
levels and stamina bytes are constructed, with no live presentation timing.
"""
import argparse
import hashlib
import subprocess
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def original(prg, source, action, stamina_low, level):
    raw=bytearray(source);raw[0x43d]=action;raw[0x43e]=0
    raw[0x384]=0;raw[0x385]=stamina_low;raw[0x386]=0;raw[0x387]=level
    memory=ObservedCartridge(prg,raw,None,set());memory.registers[6:8]=[26,27]
    memory[0x24],memory[0x25]=26,27;memory[0x23]=memory[0x22]|7;memory.select=memory[0x23]
    cpu=MPU(memory=memory);cpu.pc,cpu.sp,cpu.p=0x8732,0x50,cpu.UNUSED
    for _ in range(10000):
        if memory.bank_at(cpu.pc)==26 and cpu.pc==0x873a:
            return memory[0x32]|memory[0x33]<<8,memory[0x445],memory[0x43f]|memory[0x440]<<8
        if cpu.pc<0x8000 or cpu.pc==0xcaae:raise RuntimeError(f'Unexpected original boundary {cpu.pc:04x}')
        memory.instruction=(memory.bank_at(cpu.pc),cpu.pc);cpu.step()
    raise RuntimeError('Direct keeper preparation instruction limit')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','pack','exe'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();rom=args.rom.read_bytes();raw=args.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(raw)!=2048:parser.error('Expected verified ROM and RAM')
    if (raw[0x2b],raw[0x441],raw[0x442],raw[0x621])!=(3,8,11,3):parser.error('Expected first-fixture direct goalkeeper challenge')
    cases=[(action,flags,level) for action in (5,6) for flags in (0,1,127) for level in range(256)]
    expected=[original(rom[16:262160],raw,*case) for case in cases]
    batch=''.join(f'11 0 {flags} 0 {level} {action} 0\n' for action,flags,level in cases)
    result=subprocess.run([str(args.exe.resolve()),'--direct-prep',str(args.pack.resolve())],input=batch,text=True,capture_output=True,check=True)
    got=result.stdout.splitlines()
    if len(got)!=len(expected):raise RuntimeError('Native batch length differs')
    for case,want,actual in zip(cases,expected,got):
        if actual!=' '.join(map(str,want)):raise RuntimeError(f'{case}: original {want}, native {actual}')
    print(f'{len(cases)} constructed direct-keeper preparations match')


if __name__=='__main__':main()
