"""Observe the captured opponent field contact to its first defensive menu poll.

Private original state remains outside the checkout. Display requests are acknowledged;
no live NMI, audio, rendering or input timing is simulated.
"""
import argparse
import hashlib
import json
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def observe(prg, raw):
    memory=ObservedCartridge(prg,raw,None,set());memory.ram[:0x1a]=bytes(0x1a)
    for address,value in ((0,5),(1,255),(2,0x90),(3,26),(4,27),(5,1),(6,0x50),(7,26),(8,27),(0x191,0x85),(0x192,0xeb),(0x24,26),(0x25,27)):memory[address]=value
    memory[0x23]=memory[0x22]|7;memory.select=memory[0x23];memory.registers[6:8]=[26,27]
    cpu=MPU(memory=memory);cpu.pc,cpu.sp,cpu.p=0xe4be,0x50,cpu.UNUSED
    frames=0;captured={}
    for steps in range(2_000_000):
        bank=memory.bank_at(cpu.pc)
        if (bank,cpu.pc) in ((26,0x8003),(26,0x803c),(30,0xd390),(30,0xd3a6)):
            captured.setdefault(f"{bank:02d}-{cpu.pc:04x}",bytes(memory.ram[:2048]))
            if (bank,cpu.pc)==(30,0xd3a6):return captured,{'instructions':steps,'frames':frames}
        if cpu.pc<0x8000:raise RuntimeError(f"Original contact left PRG at {cpu.pc:04x}")
        if cpu.pc==0xcaae:
            memory.instruction=None;memory[0x1b]|=128;memory[0x515]=0;memory[0x1c]=memory[0x1e]=0
            if memory[0x498]:memory[0x498]-=1
            frames+=1
        memory.instruction=(bank,cpu.pc);cpu.step()
    raise RuntimeError(f"Original contact instruction limit at bank {memory.bank_at(cpu.pc)}:{cpu.pc:04x}")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','output'):parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args();rom=args.rom.read_bytes();raw=args.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(raw)!=2048:parser.error('Expected verified original ROM and 2048-byte RAM')
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[1]):parser.error('Observations must stay outside checkout')
    if (raw[0x5fb],raw[0x441],raw[0x600],raw[0x601])!=(11,21,1,4):parser.error('Expected the captured player21 contact with defender4')
    snapshots,report=observe(rom[16:262160],raw);args.output.mkdir(parents=True,exist_ok=False)
    for name,data in snapshots.items():(args.output/(name+'.ram')).write_bytes(data)
    (args.output/'report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(f"Original defense menu reached after {report['instructions']} instructions and {report['frames']} acknowledgements: {list(snapshots)}")


if __name__=='__main__':main()
