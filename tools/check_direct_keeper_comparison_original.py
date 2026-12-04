"""Compare direct goalkeeper mode4 arithmetic to controlled original CPU calls.

The ordinary-shot/action5 and action6 table entries are exercised. Inputs are
constructed and supplied through a private RAM checkpoint; no live frames run.
"""
import argparse
import hashlib
import itertools
import subprocess
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_cartridge import ReferenceCartridge
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def original(prg, source, case):
    action,base,power,r1,r2,timer,elapsed,penalty=case
    raw=bytearray(source);raw[0x43d]=action;raw[0x32:0x34]=base.to_bytes(2,'little');raw[0x61c:0x61e]=power.to_bytes(2,'little')
    raw[0xe2],raw[0xe3]=r1,r2;raw[0x389],raw[0x62b],raw[0x38b]=timer,elapsed,penalty
    memory=ObservedCartridge(prg,raw,None,set());memory.registers[6:8]=[26,27]
    memory[0x24],memory[0x25]=26,27;memory[0x23]=memory[0x22]|7;memory.select=memory[0x23]
    cpu=MPU(memory=memory);cpu.pc,cpu.sp,cpu.p=0x873a,0xfd,cpu.UNUSED
    ratio=score=None
    for _ in range(10000):
        if memory.bank_at(cpu.pc)==26:
            if cpu.pc==0x8754:ratio=cpu.a
            elif cpu.pc==0x8762:score=cpu.a
            elif cpu.pc==0x8771:
                if ratio is None or score is None:raise RuntimeError('Missing comparison boundary')
                return memory[0x71],ratio,min(255,max(0,timer-elapsed)+penalty)//4,score,memory[0x612]
        if cpu.pc<0x8000 or cpu.pc==0xcaae:raise RuntimeError(f'Unexpected original boundary {cpu.pc:04x}')
        memory.instruction=(memory.bank_at(cpu.pc),cpu.pc);cpu.step()
    raise RuntimeError('Direct keeper comparison instruction limit')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','exe'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();rom=args.rom.read_bytes();raw=args.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(raw)!=2048:parser.error('Expected verified ROM and RAM')
    if (raw[0x43b],raw[0x43d],raw[0x442])!=(0,5,11):parser.error('Expected prepared action0 versus keeper action5')
    prg=rom[16:262160];game=ReferenceCartridge(prg);pointer=game[0x8d9b]|game[0x8d9c]<<8
    thresholds=list(game[0x87dd:0x87e1])
    cases=[(action,base,power,*random,*state) for action,base,power,random,state in itertools.product((5,6),(0,8,256,65535),(0,4,255,65535),((0,0),(137,92),(181,89),(255,255)),((0,0,0),(10,3,4),(0,255,255),(255,0,255)))]
    expected=[original(prg,raw,case) for case in cases]
    batch=''.join(' '.join(map(str,(base,power,r1,r2,game[pointer+2*(action-5)],game[pointer+2*(action-5)+1],int(bool(game[0x87d7+action-5]&128)),timer,elapsed,penalty,*thresholds)))+'\n' for action,base,power,r1,r2,timer,elapsed,penalty in cases)
    result=subprocess.run([str(args.exe.resolve()),'--direct-keeper'],input=batch,text=True,capture_output=True,check=True)
    got=result.stdout.splitlines()
    if len(got)!=len(expected):raise RuntimeError('Native batch length differs')
    for case,want,actual in zip(cases,expected,got):
        if actual!=' '.join(map(str,want)):raise RuntimeError(f'{case}: original {want}, native {actual}')
    print(f'{len(cases)} constructed direct-keeper comparisons match')


if __name__=='__main__':main()
