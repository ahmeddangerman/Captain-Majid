"""Trace a captured goal-area action to the original human menu.

ROM, RAM and all resulting observations remain outside the checkout. Display
requests are acknowledged cooperatively; this does not simulate NES NMI/audio.
"""
import argparse
import hashlib
import json
from pathlib import Path
from py65.devices.mpu6502 import MPU
from reference_identity import PAYLOAD_SHA256
from trace_field_script import ObservedCartridge


def observe(prg, raw):
    memory = ObservedCartridge(prg, raw, None, {0x616, 0x61b, 0x44e})
    memory.registers[6:8] = [26, 27]
    memory[0x24], memory[0x25] = 26, 27
    memory[0x23] = memory[0x22] | 7
    memory.select = memory[0x23]
    cpu = MPU(memory=memory)
    cpu.pc, cpu.sp, cpu.p = 0xe2ab, 0x50, cpu.UNUSED
    frames = 0
    for steps in range(2_000_000):
        bank = memory.bank_at(cpu.pc)
        if bank == 30 and cpu.pc == 0xd5e5:
            return bytes(memory.ram[:2048]), {'instructions':steps,'frames':frames,'writes':memory.writes}
        if cpu.pc < 0x8000:raise RuntimeError(f'Original action left PRG at {cpu.pc:04x}')
        if cpu.pc == 0xcaae:
            memory.instruction = None
            memory[0x1b] |= 128
            memory[0x515] = 0
            memory[0x1c] = memory[0x1e] = 0
            if memory[0x498]:memory[0x498] -= 1
            frames += 1
        memory.instruction = (bank,cpu.pc)
        cpu.step()
    raise RuntimeError('Original goal-area action instruction limit')


def observe_shot(prg, raw, seeds, through_handoff=False, through_outlet=False, through_flight=False, through_reception=False, through_control=False):
    """Replay menu polls and capture the shot without discarding the caller stack."""
    memory=ObservedCartridge(prg,raw,None,set());memory.registers[6:8]=[26,27]
    memory[0x24],memory[0x25]=26,27;memory[0x23]=memory[0x22]|7;memory.select=memory[0x23]
    cpu=MPU(memory=memory);cpu.pc,cpu.sp,cpu.p=0xe2ab,0x50,cpu.UNUSED
    stage=poll=frames=0;captured={};cells=0
    for steps in range(2_000_000):
        bank=memory.bank_at(cpu.pc)
        if bank==30 and cpu.pc==0xd5e5 and stage<2:stage+=1
        if bank==30 and cpu.pc==0xd5ea and stage and poll<2:
            seed=seeds[poll];memory[0xe2],memory[0xe3]=seed&255,(seed>>8)&255
            memory[0x1c]=memory[0x1e]=1 if poll==0 else 128;poll+=1
        if (through_reception or through_control) and bank==31 and cpu.pc==0xe7b4:
            captured[f'cell-{cells:02d}']=bytes(memory.ram[:2048]);cells+=1
        if (through_reception or through_control) and bank==31 and cpu.pc==0xe7b7:
            captured[f'callback-{cells-1:02d}']=bytes(memory.ram[:2048])
        if (through_reception or through_control) and bank==31 and cpu.pc==0xe7cc:
            captured.setdefault('arrival',bytes(memory.ram[:2048]))
        if (bank==26 and cpu.pc in (0x871b,0x873a,0x8771,0x8779,0x87c3)) or ((through_handoff or through_outlet or through_flight or through_reception or through_control) and cpu.pc==0xc633) or ((through_outlet or through_flight or through_reception or through_control) and cpu.pc in (0xde11,0xde2b,0xde35,0xde3d,0xde5e,0xde64,0xe773,0xde6c,0xde76,0xe0df,0xe14a)):
            captured.setdefault(f'{cpu.pc:04x}',bytes(memory.ram[:2048]))
            if (not through_handoff and not through_outlet and not through_flight and not through_reception and not through_control and cpu.pc==0x8779) or (through_handoff and not through_outlet and not through_flight and not through_reception and not through_control and cpu.pc==0xc633) or (through_outlet and not through_flight and not through_reception and not through_control and cpu.pc==0xde5e) or (through_flight and not through_reception and not through_control and cpu.pc==0xe773) or (through_reception and not through_control and cpu.pc==0xde6c) or (through_control and cpu.pc==0xe14a):return captured,{'instructions':steps,'frames':frames,'polls':poll,'poll_seeds':seeds,'flight_cells':cells}
        if cpu.pc<0x8000:raise RuntimeError(f'Original action left PRG at {cpu.pc:04x}')
        if cpu.pc==0xcaae:
            memory.instruction=None;memory[0x1b]|=128;memory[0x515]=0;memory[0x1c]=memory[0x1e]=0
            if memory[0x498]:memory[0x498]-=1
            frames+=1
        memory.instruction=(bank,cpu.pc);cpu.step()
    raise RuntimeError('Original goal-area shot instruction limit')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','output'):parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--shot-poll-seeds',type=int,nargs=2,help='Replay the two controlled shot-menu poll seeds')
    parser.add_argument('--through-handoff',action='store_true',help='Continue the controlled shot through its observed handoff')
    parser.add_argument('--through-outlet',action='store_true',help='Continue through the goalkeeper outlet-pass setup')
    parser.add_argument('--through-flight',action='store_true',help='Continue through goalkeeper outlet flight initialization')
    parser.add_argument('--through-reception',action='store_true',help='Continue through goalkeeper outlet flight arrival')
    parser.add_argument('--through-control',action='store_true',help='Continue through the outlet receiver control setup')
    args=parser.parse_args();rom=args.rom.read_bytes();raw=args.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(raw)!=2048:
        parser.error('Expected verified Japanese ROM and 2048-byte RAM')
    if (raw[0x5fb],raw[0x441],raw[0x635],raw[0x637],raw[0x5f7])!=(0,8,197,124,135):
        parser.error('Expected the captured player8 goal-area action')
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[1]):parser.error('Private observations must remain outside checkout')
    if args.shot_poll_seeds is not None:
        if any(not 0<=seed<=0xffffffff for seed in args.shot_poll_seeds):parser.error('Poll seeds must fit 32 bits')
        snapshots,report=observe_shot(rom[16:262160],raw,args.shot_poll_seeds,args.through_handoff,args.through_outlet,args.through_flight,args.through_reception,args.through_control)
    else:
        if args.through_handoff or args.through_outlet or args.through_flight or args.through_reception or args.through_control:parser.error('Continuation requires --shot-poll-seeds')
        result,report=observe(rom[16:262160],raw)
    args.output.mkdir(parents=True,exist_ok=False)
    if args.shot_poll_seeds is None:(args.output/'menu.ram').write_bytes(result)
    else:
        for name,snapshot in snapshots.items():(args.output/(name+'.ram')).write_bytes(snapshot)
    (args.output/'report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(f"Original boundary reached after {report['instructions']} instructions and {report['frames']} acknowledgements")


if __name__=='__main__':main()
