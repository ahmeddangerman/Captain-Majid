#!/usr/bin/env python3
"""Contiguous controlled area-shot CPU/native comparisons.

One native state is retained across each chain. Explicit cooperative display,
frame and prepared keeper-choice observations do not emulate live NMI/audio.
ROM-derived inputs and all reports remain in Captain-Majid-analysis.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import random
import subprocess
import sys

from check_opponent_area_shot_session_original import cpu_at, until, word, put_word, projection
from check_area_shot_continuation_original import fixture
from check_area_shot_terminal_original import DEFLECTION, RACE_WINNER, RACE_TIMEOUT, RECOVERY_POLL
from check_keeper_outcome_session_original import OUTCOMES, OUTLET, RECOVERED, RESTARTS, observe
from verify_action_strength import PAYLOAD_SHA256


def projected(raw, phase, *, trajectory=False, flight=False, decision=False, sequence=None):
    n = raw[0x600]
    staged = [n, *raw[0x601:0x601+n], *([0]*(5-n)), raw[0x62a], raw[0x43c], raw[0x44e], raw[0x62c]]
    staged += [raw[0x62b], raw[0x638], raw[0x61a], 0] if flight else [0]*4
    staged += [word(raw,0x634), word(raw,0x636), 0 if phase in (29,32,33,34,35,36,37,94,95) else word(raw,0x639), 0 if phase in (29,32,33,34,35,36,37,94,95) else word(raw,0x63b), raw[0x62c],raw[0x61b]] if trajectory else [0]*6
    staged += ([raw[0x612],0,0,0] if phase==55 else [raw[0x612],raw[0x43d],raw[0x43e],raw[0x445]]) if decision else [0]*4
    staged += [raw[0x28],raw[0x29],raw[0x629]]
    data=bytearray(raw)
    if sequence is not None:data[0x612]=sequence
    return staged+projection(data,phase,-1)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('rom','ram','pack','velocity','exe','out'):ap.add_argument('--'+name,type=Path,required=True)
    a=ap.parse_args()
    private=(Path(__file__).resolve().parents[2]/'Captain-Majid-analysis').resolve()
    if a.out.resolve()==private or not a.out.resolve().is_relative_to(private):ap.error('Evidence must remain private')
    rom,base=a.rom.read_bytes(),a.ram.read_bytes()
    if len(rom)!=393232 or hashlib.sha256(rom[16:]).hexdigest()!=PAYLOAD_SHA256 or len(base)!=2048:ap.error('Expected verified Japanese ROM/private RAM')
    a.out.mkdir(parents=True,exist_ok=False)
    clearance,race=a.out/'clearance.cmjclearance',a.out/'race.cmjrace'
    for tool,path in [('export_capture_clearance.py',clearance),('export_clearance_race.py',race)]:
        subprocess.run([sys.executable,Path(__file__).parent/tool,a.rom,path],check=True)
    prg=rom[16:262160];rng=random.Random(0x00583d1)
    commands=[];expected=[];labels=[];coverage=Counter()
    def add(case,mode,before,final,phase,*,ack=False,choice=0,trajectory=False,flight=False,decision=False,sequence=None,presentation=None):
        facing,motion=(presentation or final)[0x517],(presentation or final)[0x532]
        commands.append(f'step {int(ack)} {facing} {motion} {choice} 3 {before[0x308]} {final[0x615]} {bytes(before).hex()}\n')
        represented=bytearray(final)
        if decision and case<60 and case%11==0:
            represented[0x43d]=represented[0x43e]=represented[0x445]=0
        expected.append(projected(represented,phase,trajectory=trajectory,flight=flight,decision=decision,sequence=sequence))
        labels.append(dict(case=case,mode=mode,phase=phase,owner=before[0x441],defenders=before[0x600],clock=word(before,0x5f7),x=before[0x635],y=before[0x637]))
        coverage[mode]+=1
    def snap(m):return bytes(m.ram[:2048])
    for case in range(60):
        raw=fixture(base,case,rng)
        raw[0x5f9]=0;put_word(raw,0x5f7,31+case*3)
        raw[0x28],raw[0x29],raw[0x629]=case%4,(case//4)%4,2
        raw[0x616]=0;raw[0x612]=0;raw[0x617]=0;raw[0x621]=1;raw[0x61b]=0
        raw[0x30a]=6 if case%11==0 else 0
        for ident in range(1,11):
            at=0x300+12*ident;raw[at+6],raw[at+8],raw[at+9],raw[at+10]=196,164,233,0
        count=case%5
        # Full prefix is executed; skipped defenses retain their original rules.
        actions=[4 if raw[0x601+i]==0 else (5 if i%2 else 6) for i in range(count)]
        raw[0x60b:0x60f]=bytes(actions+[255]*(4-count))
        raw[0x442]=0;raw[0x43d]=3
        raw[0xE2],raw[0xE3]=64,64
        put_word(raw,0x61c,(0,1,4,8,16,32,256,65535)[case%8])
        raw[0x300]=1;put_word(raw,0x301,400);raw[0x307]=case%32;raw[0x308]=107+case%33
        m,c=cpu_at(prg,raw,0x8301 if count else 0x83d1)
        commands.append(f'start {81 if count else 88} {bytes(raw).hex()}\n')
        for cursor in range(count):
            before=snap(m);until(m,c,{(26,0x83ce),(26,0x83d1)})
            phase=88 if m[0x616]==count else 87
            add(case,'defender-skip',before,snap(m),phase)
            if phase==87:until(m,c,{(26,0x8301)})
        before=snap(m);until(m,c,{(26,0x83d4)})
        add(case,'prefix-clock',before,snap(m),90)
        before=snap(m);until(m,c,{(26,0x840b)})
        add(case,'movement-xp',before,snap(m),93)
        before=snap(m);until(m,c,{(26,0x8410)});presented=snap(m)
        until(m,c,{(30,0xdcfd)})
        add(case,'script8-clock',before,snap(m),45,ack=True,presentation=presented)
        before=snap(m);until(m,c,{(30,0xdd08)})
        add(case,'approach',before,snap(m),46,flight=True)
        before=snap(m);stop=until(m,c,{(31,0xe773),(31,0xe7cf)})
        phase=47 if stop[1]==0xe773 else 50
        add(case,'flight-setup',before,snap(m),phase,trajectory=True,flight=True)
        for guard in range(64):
            if phase!=47:break
            before=snap(m);c.pc=0xe778
            stop=until(m,c,{(31,0xe7b4),(31,0xe7cc)})
            phase=48 if stop[1]==0xe7b4 else 49
            add(case,'flight-cell',before,snap(m),phase,trajectory=True,flight=True)
            if phase==48:
                before=snap(m);until(m,c,{(31,0xe773)})
                add(case,'flight-callback',before,snap(m),47,trajectory=True,flight=True);phase=47
        else:raise RuntimeError('Flight bound exceeded')
        if m[0x600]:raise RuntimeError('Unexpected defended arrival in controlled clear-flight chain')
        before=snap(m);until(m,c,{(30,0xdd1c)})
        add(case,'keeper-arrival',before,snap(m),52,trajectory=True,flight=True)
        before=snap(m);stop=until(m,c,{(26,0x8509),(26,0x8900)})
        phase=53 if stop[1]==0x8509 else 54
        add(case,'keeper-entry',before,snap(m),phase,trajectory=True,flight=True)
        sequence=m[0x612];choice=case%2
        before=snap(m)
        if phase==54:
            until(m,c,{(26,0x8917)});phase=55
            add(case,'stunned-comparison',before,snap(m),phase,trajectory=True,flight=True,decision=True,sequence=sequence)
        else:
            # Explicit prepared human catch/punch choice after acknowledged menu.
            m[0x43d],m[0x43e],m[0x621]=choice,0,4;c.pc=0x852f
            until(m,c,{(26,0x8599)});phase=56
            add(case,'keeper-comparison',before,snap(m),phase,ack=True,choice=choice,trajectory=True,flight=True,decision=True,sequence=sequence)
        before=snap(m);c.pc=0x891c if phase==55 else 0x859e
        stop,_=observe(m,c,OUTCOMES)
        phase=OUTCOMES[stop][0];final=snap(m)
        add(case,'outcome',before,final,phase,ack=True,trajectory=True,flight=phase==59,decision=phase==59,sequence=sequence)
        coverage[f'outcome-{phase}']+=1
        before=final
        if phase==59:
            presented=bytearray(before);presented[0x532]=0;presented[0x62d]=0
            m,c=cpu_at(prg,presented,0x85bf);observe(m,c,{(26,0x85dd)})
            add(case,'goal-kickoff',before,snap(m),60,ack=True,trajectory=True,sequence=sequence,presentation=presented)
        elif phase==57:
            observe(m,c,{OUTLET})
            add(case,'catch-outlet',before,snap(m),57,trajectory=True,sequence=sequence)
        else:
            try:stop=until(m,c,{RECOVERED,*RESTARTS},limit=100000)
            except RuntimeError as error:raise RuntimeError(f'Case {case}, outcome {phase}, pc={c.pc:04X}, bank={m.bank_at(c.pc)}: {error}') from error
            add(case,'punch-rebound-recovery',before,snap(m),6 if stop==RECOVERED else 5,trajectory=True,sequence=sequence)
    # Unlike the skipped clear-flight prefixes above, these retain a real
    # action3 comparison all the way through block/deflection and recovery/race.
    for case in range(60,106):
        result=2 if case<80 or case>=100 else 3
        raw=fixture(base,case,rng);count=1+case%4
        for ident in range(1,22):
            if ident!=11:raw[0x300+12*ident+10]=0
        ids=[1+case%10]+[i for i in range(1,11) if i!=1+case%10][:count-1]
        raw[0x600]=raw[0x61e]=count;raw[0x601:0x606]=bytes(ids+[0]*(5-count))
        raw[0x60b:0x60f]=bytes([3]+[5]*(count-1)+[255]*(4-count));raw[0x606:0x60b]=bytes(5)
        raw[0x616]=raw[0x612]=raw[0x617]=raw[0x5ff]=raw[0x61b]=0
        raw[0x43c]=raw[0x44e]=1;raw[0x621]=1;raw[0x442]=0;raw[0x446]=0
        raw[0xe2]=raw[0xe3]=0;raw[0x5f9]=0;put_word(raw,0x5f7,30+case)
        put_word(raw,0x61c,2 if result==2 else 0)
        off=0x300+12*ids[0];raw[off:off+4]=bytes((4,144,1,0))
        raw[0x28],raw[0x29],raw[0x629]=0,0,2
        if case>=100:
            raw[0x635],raw[0x637]=((49,100),(205,100),(90,81),(90,175),(49,81),(205,175))[case-100]
            raw[0x5fe]=(raw[0x635]-48)//8*12+(raw[0x637]-80)//8
        m,c=cpu_at(prg,raw,0x8301);commands.append(f'start 81 {bytes(raw).hex()}\n')
        before=snap(m);until(m,c,{(26,0x8385)})
        if m[0x612]!=result:raise RuntimeError(f'Case {case}: comparison {m[0x612]} differs from required {result}')
        add(case,'field-comparison',before,snap(m),82)
        before=snap(m);until(m,c,{(26,0x8399)})
        add(case,'field-contact-clock',before,snap(m),83)
        before=snap(m);until(m,c,{(26,0x83f5)})
        add(case,'field-contact-presentation',before,snap(m),86,ack=True)
        add(case,'field-terminal-entry',snap(m),snap(m),89)
        before=snap(m)
        until(m,c,{(26,0x8bdf)} if result==2 else {(30,0xc630)})
        add(case,f'terminal-result-{result}',before,snap(m),94 if result==2 else 29,trajectory=True)
        if result==3:
            before=snap(m);until(m,c,{(30,0xd093)});until(m,c,{(31,0xe685)});until(m,c,{DEFLECTION})
            add(case,'deflection-setup',before,snap(m),33,ack=True,trajectory=True)
            before=snap(m);site=until(m,c,{RACE_WINNER,RACE_TIMEOUT})
            add(case,'deflection-race',before,snap(m),34 if site==RACE_WINNER else 35,trajectory=True)
            coverage['deflection-winner' if site==RACE_WINNER else 'deflection-timeout']+=1
            if site==RACE_WINNER:continue
            before=snap(m);until(m,c,{(26,0x8be5)})
            add(case,'deflection-timeout-ack',before,snap(m),36,ack=True,trajectory=True)
        if case>=100:
            m[0xe2],m[0xe3]=((0,129),(0,1),(129,0),(1,0),(129,129),(1,1))[case-100]
        before=snap(m)
        try:site=until(m,c,{RECOVERED,*RESTARTS})
        except RuntimeError as error:raise RuntimeError(f'Terminal case {case}, result {result}, pc={c.pc:04X}, bank={m.bank_at(c.pc)}: {error}') from error
        add(case,'block-recovery' if result==2 else 'deflection-recovery',before,snap(m),
            (95 if result==2 else 37) if site==RECOVERED else 32,trajectory=True)
        if site in RESTARTS:coverage['terminal-boundary-'+str(RESTARTS[site])]+=1
    required=('outcome-59','outcome-57','outcome-58','outcome-2','stunned-comparison',
              'terminal-result-2','terminal-result-3','block-recovery','deflection-race',
              'deflection-winner','deflection-timeout','terminal-boundary-0','terminal-boundary-1','terminal-boundary-2')
    if any(not coverage[key] for key in required):raise RuntimeError(f'Missing required coverage: {dict(coverage)}')
    if {label['owner'] for label in labels if label['mode']=='prefix-clock'}!=set(range(12,22)):raise RuntimeError('Missing area attacker')
    if {label['defenders'] for label in labels if label['mode']=='prefix-clock'}!=set(range(5)):raise RuntimeError('Missing selected prefix count')
    manifest=''.join(commands)
    (a.out/'inputs.tsv').write_text(manifest)
    for mode in ('--original','--runtime-original'):
        run=subprocess.run([str(a.exe.resolve()),str(a.pack.resolve()),str(a.velocity.resolve()),str(clearance),str(race),mode],input=manifest,text=True,capture_output=True,timeout=120)
        (a.out/(mode+'.stdout')).write_text(run.stdout);(a.out/(mode+'.stderr')).write_text(run.stderr)
        actual=[list(map(int,line.split())) for line in run.stdout.splitlines()]
        for i,(got,want) in enumerate(zip(actual,expected)):
            if got!=want:
                diff=[(j,x,y) for j,(x,y) in enumerate(zip(got,want)) if x!=y]
                (a.out/(mode+'-failure.json')).write_text(json.dumps(dict(index=i,label=labels[i],differences=diff,actual=len(got),expected=len(want)),indent=2))
                raise RuntimeError(f'{labels[i]} differs: {diff[:20]}')
        if run.returncode or len(actual)!=len(expected):raise RuntimeError(f'Native {len(actual)}/{len(expected)}; next={labels[len(actual)] if len(actual)<len(labels) else None}: {run.stderr}')
    (a.out/'verification.json').write_text(json.dumps(dict(comparisons=len(actual),runtime_comparisons=len(actual),chains=106,coverage=coverage,scope=__doc__,cases=labels),indent=2))
    print(f'{len(actual)} contiguous original/native boundaries across 106 chains: {dict(coverage)}')
if __name__=='__main__':main()
