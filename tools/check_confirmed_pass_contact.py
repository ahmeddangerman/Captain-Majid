"""Compare private native pass checkpoints through interception and control."""
import argparse
import hashlib
from pathlib import Path

from export_phase_session import export_session
from reference_identity import PAYLOAD_SHA256
from trace_ball_recovery_phase import trace_recovery
from check_ai_field_plan_original import original_choice
from verify_player7_pass_end_to_end import compare_represented


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('rom', 'original', 'native-prefix', 'control-prefix'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--next-observation',type=Path)
    parser.add_argument('--one-two-original',type=Path)
    parser.add_argument('--shot-original',type=Path)
    parser.add_argument('--rebound-shot-original',type=Path)
    parser.add_argument('--two-defender-original',type=Path)
    parser.add_argument('--home6-original',type=Path,help='private four-defender original replay directory')
    args = parser.parse_args()
    rom = args.rom.read_bytes()
    if len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        parser.error('Expected verified Japanese reference')
    for boundary, suffix, extended in (('prepared','2',True),
            ('defender-prepared','3',True), ('compared','4',True), ('handoff','5',False)):
        native = Path(str(args.native_prefix) + '-equalizer5-pass-' + suffix + '.cmjsession').read_bytes()
        raw = (args.original / (boundary + '.ram')).read_bytes()
        compare_represented(native, export_session(raw,0), extended, 'equalizer pass', boundary)
        if boundary == 'compared' and (raw[0x612],raw[0x442],raw[0x71]) != (3,17,7):
            raise ValueError('Expected observed interception by defender17')
    raw = (args.original / 'control.ram').read_bytes()
    native = Path(str(args.control_prefix) + '-equalizer17-control.cmjsession').read_bytes()
    compare_represented(native,export_session(raw,0),False,'equalizer pass','control')
    if (raw[0x441],raw[0x5fb],raw[0x635],raw[0x637],raw[0x5f7]) != (17,11,118,107,163):
        raise ValueError('Unexpected original control owner, location or clock')
    poll = Path(str(args.control_prefix) + '-equalizer17-poll.cmjsession').read_bytes()
    injected = bytearray(raw)
    injected[0xe2:0xe4] = poll[26:28]
    observation, final = trace_recovery(rom[16:262160],injected,control_input=(0,0))
    if observation['boundary'] != 'control_poll_wait':
        raise ValueError('Original next control poll reached a different boundary')
    compare_represented(poll,export_session(final,0),False,'equalizer pass','next control poll')
    journey = Path(str(args.control_prefix) + '-equalizer17-journey.txt')
    count = 0
    for line in journey.read_text().splitlines():
        index, phase, first, second, next_phase = map(int,line.split())
        injected = bytearray(raw)
        injected[0xe2:0xe4] = bytes((first,second))
        params = {9: {'control_input': (0,0)}, 10: {'control_tick': True},
                  13: {'world_inputs': [(0,0)] * 22}}[phase]
        observation, raw = trace_recovery(rom[16:262160],injected,**params)
        expected = 'player_control_ready' if phase == 13 and next_phase == 9 else {
            9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending'}[next_phase]
        if observation['boundary'] != expected:
            raise ValueError(f'Journey {index}: unexpected original boundary')
        native = Path(str(args.control_prefix) + f'-equalizer17-journey-{index}.cmjsession').read_bytes()
        compare_represented(native,export_session(raw,0),False,'interceptor journey',str(index))
        count += 1
    if count != 37 or next_phase != 12 or (raw[0x441],raw[0x5f7]) != (17,161):
        raise ValueError('Journey did not reach the observed player17 decision')
    unsupported, seed, choice_phase = map(int,Path(str(args.control_prefix) + '-equalizer17-choice.txt').read_text().split())
    if unsupported != -1:
        raise ValueError('Native interceptor AI choice stopped')
    injected = bytearray(raw)
    injected[0xe2:0xe4] = bytes((seed & 255,(seed >> 8) & 255))
    choice = original_choice(rom[16:262160],injected)
    native = Path(str(args.control_prefix) + '-equalizer17-choice.cmjsession').read_bytes()
    compare_represented(native,export_session(choice,0),False,'interceptor','AI choice')
    raw = choice
    for line in Path(str(args.control_prefix) + '-equalizer17-continuation.txt').read_text().splitlines():
        index, phase, first, second, next_phase = map(int,line.split())
        injected = bytearray(raw)
        injected[0xe2:0xe4] = bytes((first,second))
        if phase == 12:
            raw = original_choice(rom[16:262160],injected)
        else:
            _, raw = trace_recovery(rom[16:262160],injected,**{
                9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
        native = Path(str(args.control_prefix) + f'-equalizer17-continuation-{index}.cmjsession').read_bytes()
        compare_represented(native,export_session(raw,0),False,'interceptor continuation',str(index))
    stopped = Path(str(args.control_prefix) + '-equalizer17-stopped.txt')
    if next_phase == 12 and stopped.exists():
        seed = int(stopped.read_text())
        seed ^= (seed << 13) & 0xffffffff
        seed ^= seed >> 17
        seed ^= (seed << 5) & 0xffffffff
        injected = bytearray(raw)
        injected[0xe2:0xe4] = bytes((seed & 255,(seed >> 8) & 255))
        pending = original_choice(rom[16:262160],injected)
        print(f'Next original choice: action{pending[0x43b]}, subtype{pending[0x43c]}, recipient{pending[0x5fc]}, seed{seed}, clock{pending[0x5f7]}.')
        if args.next_observation:
            if args.next_observation.resolve().is_relative_to(Path(__file__).resolve().parents[1]):
                raise ValueError('Private observations must stay outside checkout')
            from check_unopposed_ai_pass_original import observe
            outcome, checkpoints = observe(rom[16:262160],injected,expected_action=3,stop_at_second_arrival=True)
            args.next_observation.mkdir(parents=True,exist_ok=False)
            for name, checkpoint in checkpoints.items():
                (args.next_observation / (name + '.ram')).write_bytes(checkpoint)
            (args.next_observation / 'decision.ram').write_bytes(injected)
            print(f'Original one-two outcome: {outcome}; boundaries: {list(checkpoints)}')
    print(f'Original/native AI choice matches: action{choice[0x43b]}, native phase{choice_phase}.')
    if args.one_two_original:
        for suffix, boundary in (('prepared','prepared'), ('setup-1','preclock'),
                ('setup-3','return-target'), ('setup-4','flight'),
                ('swap','swap-after'), ('return-flight','return-flight'),
                ('return-contact','return-defender-cleanup'), ('received','return-area'),
                ('area','area-setup'), ('area-selection','area-selection'),
                ('area-choice','area-choice'), ('area-prepared','area-prepared')):
            native = Path(str(args.control_prefix) + '-equalizer17-one-two-' + suffix + '.cmjsession').read_bytes()
            raw = (args.one_two_original / (boundary + '.ram')).read_bytes()
            compare_represented(native,export_session(raw,0),False,'interceptor one-two',boundary)
        print('Twelve one-two/goal-area boundaries match through player17 shot preparation.')
    if args.shot_original:
        pairs=[('shot-clock','83f5-1'),('shot-field','83f8-1'),('shot-flight','e773-1')]
        pairs += [(f'shot-flight-{i}',f'e773-{i}') for i in range(2,6)]
        pairs += [('shot-arrival','e7cc-1'),('shot-keeper','dd1c-1')]
        pairs += [(f'keeper-menu-{i}',f'keeper-{name}') for i,name in enumerate(('open','selected','compared'))]
        pairs += [('keeper-punched','keeper-saved'),('keeper-recovered','keeper-recovered')]
        for suffix, boundary in pairs:
            raw=bytearray((args.shot_original/(boundary+'.ram')).read_bytes())
            keeper_selected=bool(raw[0x600] and raw[0x601]==0)
            # Legacy field exporter rejects keeper IDs; restore the actual ID
            # in the represented scheduling slot after exporting the prefix.
            if keeper_selected:raw[0x601]=10
            expected=bytearray(export_session(raw,0))
            if keeper_selected:expected[309]=0
            native=Path(str(args.control_prefix)+'-equalizer17-'+suffix+'.cmjsession').read_bytes()
            compare_represented(native,expected,False,'interceptor shot',boundary)
        for boundary in ('handoff','area'):
            raw=bytearray((args.shot_original/('rebound-'+boundary+'.ram')).read_bytes())
            keeper_selected=bool(raw[0x600] and raw[0x601]==0)
            if keeper_selected:raw[0x601]=10
            expected=bytearray(export_session(raw,0))
            if keeper_selected:expected[309]=0
            native=Path(str(args.control_prefix)+'-equalizer19-rebound-'+boundary+'.cmjsession').read_bytes()
            compare_represented(native,expected,False,'rebound',boundary)
        print('Shot flight, keeper result2, rebound recovery and player19 goal-area handoff match.')
    if args.rebound_shot_original:
        pairs=[('rebound-selection',args.shot_original,'rebound-selection'),
               ('rebound-choice',args.shot_original,'rebound-choice'),
               ('rebound-prepared',args.shot_original,'rebound-prepared'),
               ('shot-clock',args.rebound_shot_original,'83f5-1'),
               ('shot-field',args.rebound_shot_original,'83f8-1'),
               ('shot-keeper',args.rebound_shot_original,'dd1c-1')]
        pairs += [(f'keeper-menu-{i}',args.rebound_shot_original,f'keeper-{n}') for i,n in enumerate(('open','selected','compared'))]
        pairs.append(('goal',args.rebound_shot_original,'goal'))
        pairs.append(('goal-restart',args.rebound_shot_original,'restart'))
        pairs += [(f'goal-{name}',args.rebound_shot_original,f'kickoff-{name}') for name in ('formation','receiver','ball','handoff','control')]
        for suffix,directory,boundary in pairs:
            if directory is None:raise ValueError('--rebound-shot-original requires --shot-original')
            raw=bytearray((directory/(boundary+'.ram')).read_bytes())
            keeper_selected=bool(raw[0x600] and raw[0x601]==0)
            if keeper_selected:raw[0x601]=10
            expected=bytearray(export_session(raw,0))
            if keeper_selected:expected[309]=0
            native=Path(str(args.control_prefix)+'-equalizer19-'+suffix+'.cmjsession').read_bytes()
            compare_represented(native,expected,False,'rebound shot',boundary)
        print('Player19 rebound shot, 1-2 goal and home kickoff control match.')
        raw=(args.rebound_shot_original/'kickoff-control.ram').read_bytes()
        journey=Path(str(args.control_prefix)+'-rebound-kickoff-journey.txt')
        rebound_count=0
        for line in journey.read_text().splitlines():
            index,phase,held,first,second,next_phase,unsupported=map(int,line.split())
            if unsupported!=-1:raise ValueError(f'Rebound kickoff stopped at {index}: {unsupported}')
            injected=bytearray(raw);injected[0xe2:0xe4]=bytes((first,second))
            params={9:{'control_input':(held,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase]
            _,raw=trace_recovery(rom[16:262160],injected,**params)
            native=Path(str(args.control_prefix)+f'-rebound-kickoff-journey-{index}.cmjsession').read_bytes()
            compare_represented(native,export_session(raw,0),False,'rebound kickoff journey',str(index))
            rebound_count+=1
        if rebound_count!=65 or (raw[0x441],raw[0x5f7],raw[0x600],raw[0x601],raw[0x602])!=(5,148,2,17,20):
            raise ValueError('Rebound kickoff did not reach the observed two-defender contact')
        print('65 further control and movement boundaries match through contact with defenders17 and20.')
        unsupported,seed=map(int,Path(str(args.control_prefix)+'-rebound-contact.txt').read_text().split())
        if unsupported!=-1:raise ValueError('Rebound contact menu unsupported')
        injected=bytearray(raw);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
        from trace_action_menu import trace_menu
        observation,menu=trace_menu(rom[16:262160],injected)
        if observation['boundary']!='human_action_menu':raise ValueError('Unexpected rebound contact menu')
        native=Path(str(args.control_prefix)+'-rebound-contact.cmjsession').read_bytes()
        compare_represented(native,export_session(menu,0),False,'rebound','contact menu')
        print('Two-defender contact opens the matching human action menu.')
        from verify_ordinary_pass_initialization import original_target
        opened=menu
        for line in Path(str(args.control_prefix)+'-rebound-pass-choice.txt').read_text().splitlines():
            index,pressed,unsupported,phase,seed=map(int,line.split())
            if unsupported!=-1:raise ValueError('Two-defender pass choice unsupported')
            injected=bytearray(menu);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
            if index<2:_,menu=trace_menu(rom[16:262160],injected,'poll',pressed)
            else:
                target=bytearray(opened);target[0xe2:0xe4]=injected[0xe2:0xe4]
                carrier=0x300+12*5;x=target[carrier+5]|target[carrier+6]<<8;y=target[carrier+7]|target[carrier+8]<<8
                menu=original_target(rom[16:262160],target,x,y,return_ram=True)
            native=Path(str(args.control_prefix)+f'-rebound-pass-choice-{index}.cmjsession').read_bytes()
            compare_represented(native,export_session(menu,0),index==2,'two-defender pass choice',str(index))
        print('Ordinary pass selection and target initialization match with both defenders.')
        if args.two_defender_original:
            for index,name in ((4,'defender-prepared'),(5,'compared'),(6,'80dc-1'),(7,'80b6-2'),(8,'80d9-2'),(9,'80dc-2')):
                original=(args.two_defender_original/(name+'.ram')).read_bytes()
                native=Path(str(args.control_prefix)+f'-rebound-two-defender-pass-{index}.cmjsession').read_bytes()
                compare_represented(native,export_session(original,0),True,'two defenders',name)
                if index in (5,8) and (native[408],native[409],native[410],native[411])!=(3,0,149,1):
                    raise ValueError(f'Unexpected two-defender comparison at {name}')
            print('Both defender preparations, zero-loss comparisons and clock updates match.')
            for index,name in ((10,'80ed-1'),(11,'80f0-1'),(12,'de64-1')):
                original=(args.two_defender_original/(name+'.ram')).read_bytes()
                native=Path(str(args.control_prefix)+f'-rebound-two-defender-pass-{index}.cmjsession').read_bytes()
                compare_represented(native,export_session(original,0),True,'two defenders',name)
            from verify_captured_pass_defenses import compare_flight_setup,compare_control_entry
            for index,name,phase in [(13+2*i,f'e773-{i+1}',345) for i in range(7)]+[(26,'e7cc-1',347)]:
                original=(args.two_defender_original/(name+'.ram')).read_bytes()
                native=Path(str(args.control_prefix)+f'-rebound-two-defender-pass-{index}.cmjsession').read_bytes()
                compare_flight_setup(native,original,'two defenders',phase,name)
            native=Path(str(args.control_prefix)+'-rebound-two-defender-pass-29.cmjsession').read_bytes()
            compare_control_entry(native,(args.two_defender_original/'handoff.ram').read_bytes(),'two defenders')
            native=Path(str(args.control_prefix)+'-rebound-two-defender-pass-30.cmjsession').read_bytes()
            control=(args.two_defender_original/'control.ram').read_bytes()
            compare_represented(native,export_session(control,0),False,'two defenders','control')
            if (control[0x441],control[0x5fb],control[0x635],control[0x637],control[0x5f7])!=(8,0,163,124,145):
                raise ValueError('Unexpected recipient control')
            print('Pass dispatch, seven flight boundaries and player8 control match.')
            raw=control;count8=0
            for line in Path(str(args.control_prefix)+'-rebound-player8-journey.txt').read_text().splitlines():
                index,phase,held,first,second,next_phase,unsupported=map(int,line.split())
                if unsupported!=-1:raise ValueError(f'Player8 journey stopped at {index}: {unsupported}')
                injected=bytearray(raw);injected[0xe2:0xe4]=bytes((first,second))
                params={9:{'control_input':(held,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase]
                observation,raw=trace_recovery(rom[16:262160],injected,**params)
                native=Path(str(args.control_prefix)+f'-rebound-player8-journey-{index}.cmjsession').read_bytes()
                compare_represented(native,export_session(raw,0),False,'player8 journey',str(index));count8+=1
            if count8!=129 or observation['boundary']!='goal_area_action' or (raw[0x441],raw[0x635],raw[0x637],raw[0x5f7])!=(8,197,124,135):
                raise ValueError('Player8 journey did not reach the observed goal-area action')
            print('129 player8 movement and clock boundaries match through goal-area action.')
            from trace_goal_area_action import observe as observe_goal_area_action
            original,_=observe_goal_area_action(rom[16:262160],raw)
            if (original[0x600],original[0x601],original[0x621],original[0x43d],original[0x43e])!=(1,11,3,5,0):
                raise ValueError('Unexpected direct goalkeeper menu selection')
            # The legacy exporter rejects keeper IDs; restore the observed ID
            # immediately after exporting the represented scheduling prefix.
            exportable=bytearray(original);exportable[0x601]=10
            expected=bytearray(export_session(exportable,0));expected[309]=11
            native=Path(str(args.control_prefix)+'-rebound-player8-goal-menu.cmjsession').read_bytes()
            compare_represented(native,expected,False,'player8','direct goalkeeper menu')
            print('Player8 direct goalkeeper menu matches the original.')
            shot_poll_seeds=[]
            for line in Path(str(args.control_prefix)+'-rebound-player8-direct-menu.txt').read_text().splitlines():
                index,pressed,unsupported,phase,seed=map(int,line.split())
                shot_poll_seeds.append(seed)
                if unsupported!=-1:raise ValueError('Player8 goalkeeper menu poll unsupported')
                injected=bytearray(original);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
                _,original=trace_menu(rom[16:262160],injected,'poll',pressed)
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                native=Path(str(args.control_prefix)+f'-rebound-player8-direct-menu-{index}.cmjsession').read_bytes()
                compare_represented(native,expected,False,'player8 direct menu',str(index))
            if original[0x43b]!=0:raise ValueError('Expected selected ordinary shot')
            print('Direct goalkeeper-menu shot selection matches.')
            from trace_goal_area_action import observe_shot
            snapshots,_=observe_shot(rom[16:262160],raw,shot_poll_seeds,through_control=True)
            original=snapshots['871b']
            if (original[0x43d],original[0x43e],original[0x61c],original[0x61d])!=(5,0,4,0):
                raise ValueError('Unexpected direct goalkeeper shot preparation')
            exportable=bytearray(original);exportable[0x601]=10
            expected=bytearray(export_session(exportable,0));expected[309]=11
            native=Path(str(args.control_prefix)+'-rebound-player8-direct-shot.cmjsession').read_bytes()
            compare_represented(native,expected,False,'player8','direct shot preparation')
            print('Player8 direct shot preparation matches the original.')
            prepared_path=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-prepared.cmjsession')
            if prepared_path.exists():
                original=snapshots['873a']
                if (original[0x32],original[0x33],original[0x445],original[0x43f],original[0x440])!=(8,0,152,50,0):
                    raise ValueError('Unexpected original direct goalkeeper preparation')
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                compare_represented(prepared_path.read_bytes(),expected,True,'player8','direct goalkeeper preparation')
                print('Player8 direct goalkeeper preparation matches the original.')
                for label,address in (('compared','8771'),('possession','c633')):
                    original=snapshots[address]
                    if label=='compared' and (original[0x71],original[0x612])!=(4,3):raise ValueError('Unexpected original goalkeeper comparison')
                    if label=='possession' and (original[0x5fb],original[0x441])!=(11,11):raise ValueError('Unexpected original goalkeeper possession')
                    exportable=bytearray(original);exportable[0x601]=10
                    expected=bytearray(export_session(exportable,0));expected[309]=11
                    actual=Path(str(args.control_prefix)+f'-rebound-player8-direct-keeper-{label}.cmjsession').read_bytes()
                    compare_represented(actual,expected,True,'player8',f'direct goalkeeper {label}')
                print('Direct goalkeeper comparison and goalkeeper11 possession match the original.')
                original=snapshots['de11']
                if original[0x5fc]!=21:raise ValueError('Unexpected original goalkeeper outlet recipient')
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-outlet.cmjsession').read_bytes()
                compare_represented(actual,expected,True,'player8','direct goalkeeper outlet choice')
                print('Goalkeeper11 selects outlet player21, matching the original.')
                original=snapshots['de2b']
                if (original[0x635],original[0x637],original[0x44e])!=(204,132,2):raise ValueError('Unexpected original goalkeeper outlet placement')
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-placed.cmjsession').read_bytes()
                compare_represented(actual,expected,True,'player8','direct goalkeeper outlet placement')
                print('Goalkeeper outlet ball placement matches the original.')
                original=snapshots['de35']
                if (original[0x43b],original[0x43c])!=(1,0):raise ValueError('Unexpected original goalkeeper outlet action')
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-pass.cmjsession').read_bytes()
                compare_represented(actual,expected,True,'player8','direct goalkeeper outlet pass')
                print('Goalkeeper outlet pass setup matches the original.')
                original=snapshots['de64']
                if (original[0x5fc],original[0x638],original[0x61a],original[0x62b])!=(21,174,26,4):raise ValueError('Unexpected original goalkeeper outlet target')
                exportable=bytearray(original);exportable[0x601]=10
                expected=bytearray(export_session(exportable,0));expected[309]=11
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-target.cmjsession').read_bytes()
                compare_represented(actual,expected,True,'player8','direct goalkeeper outlet target')
                print('Goalkeeper outlet target and distance match the original.')
                original=snapshots['e773']
                if (original[0x634],original[0x636],original[0x62c],*original[0x639:0x63d])!=(181,106,128,0,255,0,0):raise ValueError('Unexpected original goalkeeper outlet flight initialization')
                expected=export_session(original,0)
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-flight.cmjsession').read_bytes()
                compare_represented(actual,expected,True,'player8','direct goalkeeper outlet flight')
                print('Goalkeeper outlet flight initialization matches the original.')
                for i in range(4):
                    for kind in ('cell','callback'):
                        original=snapshots[f'{kind}-{i:02d}']
                        actual=Path(str(args.control_prefix)+f'-rebound-player8-direct-keeper-{kind}-{i}.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original,0),True,'player8',f'outlet {kind} {i}')
                print('Four outlet flight cells and defender callbacks match the original.')
                original=snapshots['arrival']
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-arrival.cmjsession').read_bytes()
                compare_represented(actual,export_session(original,0),True,'player8','outlet arrival')
                print('Goalkeeper outlet arrival matches the original.')
                original=snapshots['de76']
                if (original[0x5fb],original[0x441])!=(11,21):raise ValueError('Unexpected goalkeeper outlet recipient')
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-received.cmjsession').read_bytes()
                compare_represented(actual,export_session(original,0),True,'player8','outlet recipient')
                print('Opponent player21 receives the goalkeeper outlet, matching the original.')
                original=snapshots['e0df']
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-control-entry.cmjsession').read_bytes()
                compare_represented(actual,export_session(original,0),True,'player8','outlet receiver control entry')
                print('Player21 control entry matches the original.')
                original=snapshots['e14a']
                actual=Path(str(args.control_prefix)+'-rebound-player8-direct-keeper-control-ready.cmjsession').read_bytes()
                compare_represented(actual,export_session(original,0),False,'player8','outlet receiver control ready')
                print('Player21 control setup matches the original.')
                journey=Path(str(args.control_prefix)+'-rebound-player21-journey.txt')
                if journey.exists():
                    raw=original;count21=0
                    for line in journey.read_text().splitlines():
                        if line.startswith('unsupported '):break
                        index,phase,first,second,next_phase=map(int,line.split())
                        injected=bytearray(raw);injected[0xe2:0xe4]=bytes((first,second))
                        params={9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase]
                        observation,raw=trace_recovery(rom[16:262160],injected,**params)
                        expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                        if observation['boundary']!=expected_boundary:raise ValueError(f'Player21 journey {index}: unexpected original boundary {observation["boundary"]}')
                        actual=Path(str(args.control_prefix)+f'-rebound-player21-journey-{index}.cmjsession').read_bytes()
                        compare_represented(actual,export_session(raw,0),False,'player21 journey',str(index));count21+=1
                    print(f'{count21} player21 control boundaries match; final phase {next_phase}, owner {raw[0x441]}, defenders {list(raw[0x601:0x601+raw[0x600]])}.')
                    menu_path=Path(str(args.control_prefix)+'-rebound-player21-defense-menu.cmjsession')
                    if menu_path.exists():
                        from trace_opponent_contact_menu import observe as observe_opponent_contact
                        menu_snapshots,_=observe_opponent_contact(rom[16:262160],raw)
                        menu_original=menu_snapshots['30-d3a6']
                        compare_represented(menu_path.read_bytes(),export_session(menu_original,0),False,'player21','defender4 menu')
                        print('Player21 defender4 menu matches the original.')
                        from trace_area_defense_poll import trace_defense_poll
                        for name,pressed,wanted_boundary in (('direction',4,'poll_wait'),('confirm',128,'preparation_pending')):
                            seed,action,cursor,flash,blink=map(int,Path(str(args.control_prefix)+f'-rebound-player21-defense-{name}.txt').read_text().split())
                            injected=bytearray(menu_original);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
                            report,menu_original=trace_defense_poll(rom[16:262160],injected,pressed)
                            if report['boundary']!=wanted_boundary or (menu_original[0x60b],menu_original[0x61e],menu_original[0x61f],menu_original[0x620])!=(action,cursor,flash,blink):raise ValueError(f'Player21 defense {name} differs from original')
                            actual=Path(str(args.control_prefix)+f'-rebound-player21-defense-{name}.cmjsession').read_bytes()
                            compare_represented(actual,export_session(menu_original,0),False,'player21',f'defense {name}')
                        print('Player21 defender4 skip choice and confirmation match the original.')
                        report,menu_original=trace_defense_poll(rom[16:262160],menu_original,128,preparation=True)
                        if report['boundary']!='poll_wait' or menu_original[0x61e]!=1:raise ValueError('Player21 defender registration differs')
                        registered_original=menu_original
                        actual=Path(str(args.control_prefix)+'-rebound-player21-defense-register.cmjsession').read_bytes()
                        compare_represented(actual,export_session(menu_original,0),False,'player21','defense registration')
                        seed=int(Path(str(args.control_prefix)+'-rebound-player21-defense-complete.txt').read_text())
                        injected=bytearray(menu_original);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
                        report,menu_original=trace_defense_poll(rom[16:262160],injected,128)
                        if report['boundary']!='complete':raise ValueError('Player21 defender menu did not complete')
                        actual=Path(str(args.control_prefix)+'-rebound-player21-defense-complete.cmjsession').read_bytes()
                        compare_represented(actual,export_session(menu_original,0),False,'player21','defense completion')
                        print('Player21 defender4 skip registration and menu completion match the original.')
                        choice_values=list(map(int,Path(str(args.control_prefix)+'-rebound-player21-ai-choice.txt').read_text().split()))
                        seed,action,subtype=choice_values[:3];injected=bytearray(menu_original);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
                        original=original_choice(rom[16:262160],injected)
                        if (original[0x43b],original[0x43c])!=(action,subtype):raise ValueError('Player21 opponent choice differs')
                        if action==1 and (original[0x5fc],original[0x638])!=tuple(choice_values[3:5]):raise ValueError('Player21 opponent pass target differs')
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-choice.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original,0),False,'player21','opponent choice')
                        print(f'Player21 opponent choice matches: action {action}, target {choice_values[3:]}.')
                        from check_ai_field_preparation_original import original_preparation
                        injected=bytearray(registered_original);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255))
                        prepared_original=original_preparation(rom[16:262160],injected)
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-prepared.cmjsession').read_bytes()
                        compare_represented(actual,export_session(prepared_original,0),False,'player21','opponent pass preparation')
                        print(f'Player21 opponent pass preparation matches, power {prepared_original[0x61c]|prepared_original[0x61d]<<8}.')
                        original_clock=original_preparation(rom[16:262160],injected,through_clock=True)
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-clock.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_clock,0),False,'player21','opponent pass clock')
                        print('Player21 opponent pass clock matches the original.')
                        original_handoff=original_preparation(rom[16:262160],injected,through_handoff=True)
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-handoff.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_handoff,0),False,'player21','opponent pass handoff')
                        print('Player21 opponent pass handoff matches the original.')
                        original_player21_target=original_preparation(rom[16:262160],injected,through_target=True)
                        target_values=tuple(map(int,Path(str(args.control_prefix)+'-rebound-player21-ai-target.txt').read_text().split()))
                        if (original_player21_target[0x5fc],original_player21_target[0x638],original_player21_target[0x62b])!=target_values:raise ValueError('Player21 pass target/distance differs')
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-target.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_player21_target,0),False,'player21','opponent pass target')
                        original_flight=original_preparation(rom[16:262160],injected,through_flight=True)
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-flight.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_flight,0),False,'player21','opponent pass flight setup')
                        print(f'Player21 pass target and flight setup match: {target_values}.')
                        from check_ai_field_preparation_original import observe_pass_flight
                        original_pass=observe_pass_flight(rom[16:262160],injected,through_control=True)
                        rows=Path(str(args.control_prefix)+'-rebound-player21-ai-flight-steps.txt').read_text().splitlines()
                        if len(original_pass['cells'])!=3:raise ValueError('Unexpected player21 pass cell count')
                        for i,pair in enumerate(original_pass['cells']):
                            if len(pair)!=2:raise ValueError('Missing original player21 pass callback')
                            for part,raw_pass in enumerate(pair):
                                values=list(map(int,rows[2*i+part].split()));_,_,_,cell,x,y,n,*defenders=values
                                original_x=raw_pass[0x634]|raw_pass[0x635]<<8;original_y=raw_pass[0x636]|raw_pass[0x637]<<8
                                original_defenders=list(raw_pass[0x601:0x601+raw_pass[0x600]])
                                if (cell,x,y,n,defenders)!=(raw_pass[0x5fe],original_x,original_y,len(original_defenders),original_defenders):raise ValueError(f'Player21 flight cell {i} part {part} differs')
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-received.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_pass['handoff'],0),False,'player21','player19 reception')
                        print('Player21 pass crosses three cells, meets defender4, and reaches player19, matching the original.')
                        actual=Path(str(args.control_prefix)+'-rebound-player21-ai-received-control.cmjsession').read_bytes()
                        compare_represented(actual,export_session(original_pass['control'],0),False,'player21','player19 control setup')
                        print('Player19 control setup matches the original.')
                        journey19=Path(str(args.control_prefix)+'-rebound-player19-after-outlet-journey.txt')
                        if journey19.exists():
                            raw19=original_pass['control'];count19=0
                            for line in journey19.read_text().splitlines():
                                if line.startswith('unsupported '):break
                                index,phase,first,second,next_phase=map(int,line.split())
                                injected19=bytearray(raw19);injected19[0xe2:0xe4]=bytes((first,second))
                                params={9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase]
                                observation,raw19=trace_recovery(rom[16:262160],injected19,**params)
                                expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                if observation['boundary']!=expected_boundary:raise ValueError(f'Player19 journey {index}: unexpected original boundary {observation["boundary"]}')
                                actual=Path(str(args.control_prefix)+f'-rebound-player19-after-outlet-journey-{index}.cmjsession').read_bytes()
                                compare_represented(actual,export_session(raw19,0),False,'player19 outlet journey',str(index));count19+=1
                            print(f'{count19} player19 control boundaries match; final phase {next_phase}, owner {raw19[0x441]}.')
                            choice_path=Path(str(args.control_prefix)+'-rebound-player19-after-outlet-choice.cmjsession')
                            if choice_path.exists():
                                seed19=int(Path(str(args.control_prefix)+'-rebound-player19-after-outlet-choice.txt').read_text());injected19=bytearray(raw19);injected19[0xe2:0xe4]=bytes((seed19&255,(seed19>>8)&255))
                                choice19=original_choice(rom[16:262160],injected19)
                                if (choice19[0x43b],choice19[0x43c])!=(2,0):raise ValueError('Player19 next AI choice differs')
                                compare_represented(choice_path.read_bytes(),export_session(choice19,0),False,'player19 outlet','AI choice')
                                print('Player19 next action2 choice matches the original.')
                                seed19,phase19=map(int,Path(str(args.control_prefix)+'-rebound-player19-after-outlet-clock.txt').read_text().split());injected19=bytearray(choice19);injected19[0xe2:0xe4]=bytes((seed19&255,(seed19>>8)&255))
                                observation,clock19=trace_recovery(rom[16:262160],injected19,control_tick=True)
                                expected_boundary={9:'player_control_ready',13:'field_round_pending',16:'goal_area_action'}[phase19]
                                if observation['boundary']!=expected_boundary:raise ValueError(f'Player19 action2 clock boundary differs: {observation["boundary"]}')
                                actual=Path(str(args.control_prefix)+'-rebound-player19-after-outlet-clock.cmjsession').read_bytes()
                                compare_represented(actual,export_session(clock19,0),False,'player19 outlet','action2 clock')
                                print('Player19 action2 clock matches the original.')
                                later19=Path(str(args.control_prefix)+'-rebound-player19-after-action2-journey.txt');count_later=0
                                for line in later19.read_text().splitlines():
                                    if line.startswith('unsupported '):break
                                    index,phase,first,second,next_phase=map(int,line.split());injected19=bytearray(clock19);injected19[0xe2:0xe4]=bytes((first,second))
                                    observation,clock19=trace_recovery(rom[16:262160],injected19,**{9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                    expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                    if observation['boundary']!=expected_boundary:raise ValueError(f'Player19 later journey {index}: unexpected original boundary {observation["boundary"]}')
                                    actual=Path(str(args.control_prefix)+f'-rebound-player19-after-action2-journey-{index}.cmjsession').read_bytes()
                                    compare_represented(actual,export_session(clock19,0),False,'player19 after action2',str(index));count_later+=1
                                print(f'{count_later} further player19 boundaries match; final phase {next_phase}, owner {clock19[0x441]}, clock {clock19[0x5f7]}.')
                                choice_path=Path(str(args.control_prefix)+'-rebound-player19-later-choice.txt')
                                if choice_path.exists():
                                    unsupported,seed19,action19,phase19=map(int,choice_path.read_text().split())
                                    if unsupported!=-1:raise ValueError('Player19 later AI choice unsupported')
                                    injected19=bytearray(clock19);injected19[0xe2:0xe4]=bytes((seed19&255,(seed19>>8)&255));choice19=original_choice(rom[16:262160],injected19)
                                    if choice19[0x43b]!=action19:raise ValueError('Player19 later AI action differs')
                                    actual=Path(str(args.control_prefix)+'-rebound-player19-later-choice.cmjsession').read_bytes()
                                    compare_represented(actual,export_session(choice19,0),False,'player19 outlet','later AI choice')
                                    print(f'Player19 later action{action19} choice matches the original, target {choice19[0x5fc]}, cell {choice19[0x638]}.')
                                    from check_unopposed_ai_pass_original import observe as observe_unopposed_pass
                                    outcome19,pass19=observe_unopposed_pass(rom[16:262160],injected19,expected_action=action19)
                                    if outcome19!='ready':raise ValueError(f'Player19 later pass original outcome {outcome19}')
                                    for index,boundary in ((0,'prepared'),(2,'preclock'),(3,'handoff'),(4,'target'),(5,'flight'),(17,'control')):
                                        if boundary not in pass19:continue
                                        actual=Path(str(args.control_prefix)+f'-rebound-player19-later-pass-{index}.cmjsession').read_bytes()
                                        compare_represented(actual,export_session(pass19[boundary],0),False,'player19 later pass',boundary)
                                    print(f'Player19 later pass original/native handoff matches; recipient {pass19["control"][0x441]}.')
                                    actual=Path(str(args.control_prefix)+'-rebound-player19-later-pass-control.cmjsession').read_bytes()
                                    compare_represented(actual,export_session(pass19['ready'],0),False,'player19 later pass','receiver control setup')
                                    print('Player17 subsequent control setup matches the original.')
                                    journey17=Path(str(args.control_prefix)+'-rebound-player17-after-pass-journey.txt')
                                    if journey17.exists():
                                        raw17=pass19['ready'];count17=0
                                        for line in journey17.read_text().splitlines():
                                            if line.startswith('unsupported '):break
                                            index,phase,first,second,next_phase=map(int,line.split());injected17=bytearray(raw17);injected17[0xe2:0xe4]=bytes((first,second))
                                            observation,raw17=trace_recovery(rom[16:262160],injected17,**{9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                            expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                            if observation['boundary']!=expected_boundary:raise ValueError(f'Player17 journey {index}: unexpected original boundary {observation["boundary"]}')
                                            actual=Path(str(args.control_prefix)+f'-rebound-player17-after-pass-journey-{index}.cmjsession').read_bytes()
                                            compare_represented(actual,export_session(raw17,0),False,'player17 after pass',str(index));count17+=1
                                        print(f'{count17} player17 control boundaries match; final phase {next_phase}, owner {raw17[0x441]}, clock {raw17[0x5f7]}.')
                                        choice_path=Path(str(args.control_prefix)+'-rebound-player17-after-pass-choice.cmjsession')
                                        if choice_path.exists():
                                            seed17=int(Path(str(args.control_prefix)+'-rebound-player17-after-pass-choice.txt').read_text());injected17=bytearray(raw17);injected17[0xe2:0xe4]=bytes((seed17&255,(seed17>>8)&255));choice17=original_choice(rom[16:262160],injected17)
                                            if (choice17[0x43b],choice17[0x43c])!=(2,0):raise ValueError('Player17 next action differs')
                                            compare_represented(choice_path.read_bytes(),export_session(choice17,0),False,'player17 after pass','next action')
                                            print('Player17 next action2 choice matches the original.')
                                            later17=Path(str(args.control_prefix)+'-rebound-player17-later-journey.txt');count_later17=0
                                            for line in later17.read_text().splitlines():
                                                if line.startswith('unsupported '):break
                                                index,phase,first,second,next_phase=map(int,line.split());injected17=bytearray(choice17);injected17[0xe2:0xe4]=bytes((first,second))
                                                observation,choice17=trace_recovery(rom[16:262160],injected17,**{9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                                expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                                if observation['boundary']!=expected_boundary:raise ValueError(f'Player17 later journey {index}: unexpected original boundary {observation["boundary"]}')
                                                actual=Path(str(args.control_prefix)+f'-rebound-player17-later-journey-{index}.cmjsession').read_bytes()
                                                compare_represented(actual,export_session(choice17,0),False,'player17 later journey',str(index));count_later17+=1
                                            print(f'{count_later17} further player17 boundaries match; final phase {next_phase}, owner {choice17[0x441]}, clock {choice17[0x5f7]}.')
                                            later_choice=Path(str(args.control_prefix)+'-rebound-player17-later-choice.txt')
                                            if later_choice.exists():
                                                unsupported,seed17,action17,phase17=map(int,later_choice.read_text().split())
                                                if unsupported!=-1:raise ValueError('Player17 later AI choice unsupported')
                                                injected17=bytearray(choice17);injected17[0xe2:0xe4]=bytes((seed17&255,(seed17>>8)&255));original17=original_choice(rom[16:262160],injected17)
                                                if original17[0x43b]!=action17:raise ValueError('Player17 later action differs')
                                                actual=Path(str(args.control_prefix)+'-rebound-player17-later-choice.cmjsession').read_bytes()
                                                compare_represented(actual,export_session(original17,0),False,'player17 later','AI choice')
                                                print(f'Player17 later action{action17} choice matches the original.')
                                                continuation=Path(str(args.control_prefix)+'-rebound-opponent-continuation.txt');count_cont=0
                                                for line in continuation.read_text().splitlines():
                                                    if line.startswith('unsupported '):break
                                                    index,phase,first,second,next_phase=map(int,line.split());injected17=bytearray(original17);injected17[0xe2:0xe4]=bytes((first,second))
                                                    if phase==12:
                                                        shot_input=injected17;original17=original_choice(rom[16:262160],injected17)
                                                    else:
                                                        observation,original17=trace_recovery(rom[16:262160],injected17,**{9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                                        expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                                        if observation['boundary']!=expected_boundary:raise ValueError(f'Opponent continuation {index}: unexpected original boundary {observation["boundary"]}')
                                                    actual=Path(str(args.control_prefix)+f'-rebound-opponent-continuation-{index}.cmjsession').read_bytes()
                                                    compare_represented(actual,export_session(original17,0),False,'opponent continuation',str(index));count_cont+=1
                                                print(f'{count_cont} additional opponent boundaries match; final phase {next_phase}, owner {original17[0x441]}, clock {original17[0x5f7]}.')
                                                shot_path=Path(str(args.control_prefix)+'-rebound-opponent-shot-choice.cmjsession')
                                                if shot_path.exists():
                                                    from check_unopposed_ai_shot_original import observe as observe_opponent_shot
                                                    if shot_input[0x43d]!=2:raise ValueError('Original retained defender action differs before shot')
                                                    outcome,shot_states=observe_opponent_shot(rom[16:262160],shot_input)
                                                    if outcome!='flight':raise ValueError(f'Original opponent shot outcome {outcome}')
                                                    for index,boundary in ((0,'prepared'),(1,'clocked'),(3,'approach'),(4,'target'),(5,'flight')):
                                                        actual=Path(str(args.control_prefix)+f'-rebound-opponent-shot-{index}.cmjsession').read_bytes()
                                                        compare_represented(actual,export_session(shot_states[boundary],0),False,'generic opponent shot',boundary)
                                                    print('Generic player17 shot preparation, clock, approach, target and flight setup match the original.')
                                                    records=shot_states['flight-records']
                                                    if len(records)%2049:raise ValueError('Invalid original opponent shot flight records')
                                                    for i in range(len(records)//2049):
                                                        raw_shot=records[i*2049+1:(i+1)*2049];actual=Path(str(args.control_prefix)+f'-rebound-opponent-shot-{6+i}.cmjsession').read_bytes()
                                                        exportable=bytearray(raw_shot)
                                                        keeper_selected=exportable[0x600]==1 and exportable[0x601]==0
                                                        if keeper_selected:exportable[0x601]=1
                                                        expected=bytearray(export_session(exportable,0))
                                                        if keeper_selected:expected[309]=0
                                                        compare_represented(actual,expected,False,'generic opponent shot flight',str(i))
                                                    print(f'{len(records)//2049} opponent shot flight and keeper-entry boundaries match.')
                                                    from check_human_keeper_menu_original import menu_trace
                                                    keeper_seed=int(Path(str(args.control_prefix)+'-rebound-opponent-keeper-seed.txt').read_text())
                                                    keeper_entry=next(records[i+1:i+2049] for i in range(0,len(records),2049) if records[i]==3)
                                                    keeper_states=menu_trace(rom[16:262160],keeper_entry,1,keeper_seed)
                                                    for name,boundary in (('open','open'),('direction','selected'),('confirm','compared')):
                                                        exportable=bytearray(keeper_states[boundary]);exportable[0x601]=1;expected=bytearray(export_session(exportable,0));expected[309]=0
                                                        actual=Path(str(args.control_prefix)+f'-rebound-opponent-keeper-{name}.cmjsession').read_bytes()
                                                        compare_represented(actual,expected,False,'generic opponent keeper',name)
                                                    phase,result,keeper_seed=map(int,Path(str(args.control_prefix)+'-rebound-opponent-keeper-result.txt').read_text().split())
                                                    if result!=keeper_states['compared'][0x612]:raise ValueError('Home goalkeeper result differs')
                                                    print(f'Home goalkeeper menu and result {result} match the original.')
                                                    from check_keeper_saves_original import observe_keeper_save
                                                    caught,phase,_=observe_keeper_save(rom[16:262160],keeper_states['compared'])
                                                    if phase!=57 or (caught[0x5fb],caught[0x441])!=(0,0):raise ValueError('Original home goalkeeper did not catch')
                                                    exportable=bytearray(caught);exportable[0x601]=1;expected=bytearray(export_session(exportable,0));expected[309]=0
                                                    actual=Path(str(args.control_prefix)+'-rebound-opponent-keeper-caught.cmjsession').read_bytes()
                                                    compare_represented(actual,expected,False,'generic opponent keeper','caught')
                                                    print('Home goalkeeper0 catches and controls the ball, matching the original.')
                                                    from check_keeper_catch_auto_original import trace_catch_outlet
                                                    outlet_lines=Path(str(args.control_prefix)+'-rebound-home-keeper-outlet.txt').read_text().splitlines()
                                                    outlet_seed=int(outlet_lines[0].split()[-1]);injected_caught=bytearray(caught);injected_caught[0xe2:0xe4]=bytes((outlet_seed&255,(outlet_seed>>8)&255))
                                                    original_outlet=trace_catch_outlet(rom[16:262160],injected_caught,capture_flight=True)
                                                    if original_outlet['chosen'][0x5fc]!=6:raise ValueError('Home goalkeeper outlet recipient differs')
                                                    for index,boundary in ((0,'chosen'),(1,'prepared'),(3,'flight_setup'),(33,'control_entry')):
                                                        original_home=bytearray(original_outlet[boundary]);keeper_selected=original_home[0x600]==1 and original_home[0x601]==0
                                                        if keeper_selected:original_home[0x601]=1
                                                        expected=bytearray(export_session(original_home,0))
                                                        if keeper_selected:expected[309]=0
                                                        actual=Path(str(args.control_prefix)+f'-rebound-home-keeper-outlet-{index}.cmjsession').read_bytes()
                                                        compare_represented(actual,expected,False,'home goalkeeper outlet',boundary)
                                                    print('Home goalkeeper outlet selects player6 and reaches their control entry, matching the original.')
                                                    if len(original_outlet['flight_cells'])!=14:raise ValueError('Unexpected home goalkeeper outlet cell count')
                                                    for i,pair in enumerate(original_outlet['flight_cells']):
                                                        if len(pair)!=2:raise ValueError('Missing home outlet defender callback')
                                                        for part,original_home in enumerate(pair):
                                                            values=list(map(int,outlet_lines[4+2*i+part].split()));cell,x,y,flight_count=values[5:9]
                                                            expected_x=original_home[0x634]|original_home[0x635]<<8;expected_y=original_home[0x636]|original_home[0x637]<<8
                                                            if (cell,x,y,flight_count)!=(original_home[0x5fe],expected_x,expected_y,original_home[0x600]):raise ValueError(f'Home goalkeeper outlet cell {i} part {part} differs')
                                                    print('Fourteen home goalkeeper outlet cells and callbacks match the original.')
                                                    actual=Path(str(args.control_prefix)+'-rebound-home-keeper-control.cmjsession').read_bytes()
                                                    compare_represented(actual,export_session(original_outlet['control_ready'],0),False,'home goalkeeper outlet','player6 control setup')
                                                    print('Home player6 control setup matches the original.')
                                                    raw6=original_outlet['control_ready'];count6=0
                                                    for line in Path(str(args.control_prefix)+'-rebound-home6-journey.txt').read_text().splitlines():
                                                        if line.startswith('unsupported '):break
                                                        index,phase,held,first,second,next_phase=map(int,line.split());injected6=bytearray(raw6);injected6[0xe2:0xe4]=bytes((first,second))
                                                        observation,raw6=trace_recovery(rom[16:262160],injected6,**{9:{'control_input':(held,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                                        expected_boundary='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',13:'field_round_pending',15:'field_contact_pending',16:'goal_area_action',18:'action_menu_pending'}[next_phase]
                                                        if observation['boundary']!=expected_boundary:raise ValueError(f'Home player6 journey {index}: unexpected original boundary {observation["boundary"]}')
                                                        actual=Path(str(args.control_prefix)+f'-rebound-home6-journey-{index}.cmjsession').read_bytes()
                                                        compare_represented(actual,export_session(raw6,0),False,'home player6 journey',str(index));count6+=1
                                                    print(f'{count6} home player6 control boundaries match; final phase {next_phase}, ball {raw6[0x635]}/{raw6[0x637]}, clock {raw6[0x5f7]}, defenders {list(raw6[0x601:0x601+raw6[0x600]])}.')
                                                    menu_path=Path(str(args.control_prefix)+'-rebound-home6-contact-menu.cmjsession')
                                                    if menu_path.exists():
                                                        from trace_action_menu import trace_menu
                                                        seed6=int(Path(str(args.control_prefix)+'-rebound-home6-contact-menu-seed.txt').read_text());injected6=bytearray(raw6);injected6[0xe2:0xe4]=bytes((seed6&255,(seed6>>8)&255))
                                                        report,menu6=trace_menu(rom[16:262160],injected6,'open')
                                                        if report['boundary']!='human_action_menu':raise ValueError('Home player6 menu boundary differs')
                                                        compare_represented(menu_path.read_bytes(),export_session(menu6,0),False,'home player6','contact menu')
                                                        print('Home player6 four-defender action menu matches the original.')
                                                        opened_home6=menu6
                                                        for line in Path(str(args.control_prefix)+'-rebound-home6-pass-menu.txt').read_text().splitlines():
                                                            index,pressed,seed6=map(int,line.split());injected6=bytearray(menu6);injected6[0xe2:0xe4]=bytes((seed6&255,(seed6>>8)&255))
                                                            _,menu6=trace_menu(rom[16:262160],injected6,'poll',pressed)
                                                            actual=Path(str(args.control_prefix)+f'-rebound-home6-pass-menu-{index}.cmjsession').read_bytes()
                                                            compare_represented(actual,export_session(menu6,0),False,'home player6',f'pass selection {index}')
                                                        print('Home player6 pass selection matches the original.')
                                                        opened6=bytearray(opened_home6);opened6[0xe2:0xe4]=injected6[0xe2:0xe4];carrier=0x300+12*6
                                                        x=opened6[carrier+5]|opened6[carrier+6]<<8;y=opened6[carrier+7]|opened6[carrier+8]<<8
                                                        target6=original_target(rom[16:262160],opened6,x,y,return_ram=True)
                                                        actual=Path(str(args.control_prefix)+'-rebound-home6-target-open.cmjsession').read_bytes()
                                                        compare_represented(actual,export_session(target6,0),True,'home player6','pass target open')
                                                        from verify_captured_pass_target import compare_target
                                                        compare_target(actual,target6)
                                                        print('Home player6 pass target initialization matches the original.')
                                                        from check_human_keeper_menu_original import keeper_target_move
                                                        for line in Path(str(args.control_prefix)+'-rebound-home6-target-polls.txt').read_text().splitlines():
                                                            if line.startswith('unsupported '):break
                                                            index,pressed,seed6,phase6,recipient6=map(int,line.split())
                                                            if pressed==128:break
                                                            target6=keeper_target_move(rom[16:262160],target6,seed6,pressed)
                                                            actual=Path(str(args.control_prefix)+f'-rebound-home6-target-{index}.cmjsession').read_bytes()
                                                            compare_represented(actual,export_session(target6,0),True,'home player6',f'target direction {index}')
                                                            compare_target(actual,target6)
                                                        print('Home player6 pass target movement matches the original.')
                                                        from trace_action_menu import trace_target_confirmation
                                                        confirmed6=trace_target_confirmation(rom[16:262160],target6,seed6)
                                                        if confirmed6[0x5fc]!=255 or recipient6!=255:raise ValueError('Home player6 selected a nonempty pass target')
                                                        actual=Path(str(args.control_prefix)+'-rebound-home6-target-4.cmjsession').read_bytes()
                                                        compare_represented(actual,export_session(confirmed6,0),True,'home player6','empty pass confirmation')
                                                        print('Home player6 empty pass target confirmation matches the original.')
                                                        from check_generic_pass_defense_original import original as generic_defense
                                                        progress=Path(str(args.control_prefix)+'-rebound-home6-pass-progress.txt').read_text().splitlines()
                                                        observed=[]
                                                        for index,actor in enumerate((12,13,15,21),1):
                                                            fields=progress[index].split()
                                                            if fields[0]=='unsupported':break
                                                            step,old_phase,new_phase,seed6,sequence=map(int,fields);injected6=bytearray(confirmed6);injected6[0xe2:0xe4]=bytes((seed6&255,(seed6>>8)&255))
                                                            action,subtype=generic_defense(rom[16:262160],injected6,actor);observed.append(action)
                                                            actual=Path(str(args.control_prefix)+f'-rebound-home6-pass-progress-{index}.cmjsession').read_bytes()
                                                            if actual[-11]!=index or list(actual[-10:-10+index])!=observed or subtype:raise ValueError(f'Home player6 defender {actor} choice differs')
                                                        if observed!=[1,2,0,2]:raise ValueError(f'Unexpected home player6 defender choices {observed}')
                                                        print('Home player6 four original defender choices match: 1, 2, 0, 2.')
                                                        if args.home6_original:
                                                            checkpoints=(('pass-progress-5','prepared',True),('pass-progress-6','defender-prepared',True),('pass-progress-7','compared',True),('pass-progress-8','handoff',False),('intercept-control','control',False))
                                                            for suffix,boundary,extended in checkpoints:
                                                                actual=Path(str(args.control_prefix)+f'-rebound-home6-{suffix}.cmjsession').read_bytes()
                                                                original=(args.home6_original/(boundary+'.ram')).read_bytes()
                                                                compare_represented(actual,export_session(original,0),extended,'home player6 interception',boundary)
                                                            print('Home player6 pass preparation, interception, handoff and player12 control match the original.')
                                                            journey12=Path(str(args.control_prefix)+'-rebound-player12-journey.txt')
                                                            if journey12.exists():
                                                                raw12=(args.home6_original/'control.ram').read_bytes();count12=0;next_phase=9
                                                                for line in journey12.read_text().splitlines():
                                                                    if line.startswith('unsupported '):break
                                                                    index,phase,first,second,next_phase=map(int,line.split());injected12=bytearray(raw12);injected12[0xe2:0xe4]=bytes((first,second))
                                                                    observation,raw12=trace_recovery(rom[16:262160],injected12,**{9:{'control_input':(0,0)},10:{'control_tick':True},13:{'world_inputs':[(0,0)]*22}}[phase])
                                                                    expected='player_control_ready' if phase==13 and next_phase==9 else {9:'control_poll_wait',10:'control_clock_pending',12:'ai_cell_decision',13:'field_round_pending',15:'field_contact_pending'}[next_phase]
                                                                    if observation['boundary']!=expected:raise ValueError(f'Player12 journey {index}: unexpected original boundary {observation["boundary"]}')
                                                                    actual=Path(str(args.control_prefix)+f'-rebound-player12-journey-{index}.cmjsession').read_bytes()
                                                                    compare_represented(actual,export_session(raw12,0),False,'player12 after interception',str(index));count12+=1
                                                                print(f'{count12} player12 control boundaries match; final phase {next_phase}, owner {raw12[0x441]}, clock {raw12[0x5f7]}.')
                                                                choice12=Path(str(args.control_prefix)+'-rebound-player12-choice.txt')
                                                                if choice12.exists():
                                                                    fields=choice12.read_text().split()
                                                                    if fields[0]=='unsupported':
                                                                        print('Player12 next native AI choice is unsupported:', ' '.join(fields[1:]))
                                                                    else:
                                                                        seed12,action12,phase12=map(int,fields);injected12=bytearray(raw12);injected12[0xe2:0xe4]=bytes((seed12&255,(seed12>>8)&255))
                                                                        choice=original_choice(rom[16:262160],injected12)
                                                                        if choice[0x43b]!=action12:raise ValueError(f'Player12 AI action differs: original {choice[0x43b]}, native {action12}')
                                                                        actual=Path(str(args.control_prefix)+'-rebound-player12-choice.cmjsession').read_bytes()
                                                                        compare_represented(actual,export_session(choice,0),False,'player12 after interception','AI choice')
                                                                        print(f'Player12 next AI choice matches: action {action12}, native phase {phase12}.')
                                                                        if action12==1:
                                                                            from check_unopposed_ai_pass_original import observe as observe_player12_pass
                                                                            outcome12,pass12=observe_player12_pass(rom[16:262160],injected12,expected_action=action12)
                                                                            passlog=Path(str(args.control_prefix)+'-rebound-player12-pass.txt').read_text().splitlines()
                                                                            for index,boundary in ((0,'prepared'),(2,'preclock'),(3,'handoff'),(4,'target'),(5,'flight')):
                                                                                if boundary not in pass12 or index>=len(passlog) or passlog[index].startswith('unsupported '):break
                                                                                actual=Path(str(args.control_prefix)+f'-rebound-player12-pass-{index}.cmjsession').read_bytes()
                                                                                compare_represented(actual,export_session(pass12[boundary],0),False,'player12 pass',boundary)
                                                                            print(f'Player12 original pass outcome: {outcome12}; native progression: {passlog[-1] if passlog else "no steps"}.')
                                                stopped=Path(str(args.control_prefix)+'-rebound-opponent-stopped.txt')
                                                if next_phase==12 and stopped.exists():
                                                    seed=int(stopped.read_text());seed^=(seed<<13)&0xffffffff;seed^=seed>>17;seed^=(seed<<5)&0xffffffff;seed&=0xffffffff
                                                    injected=bytearray(original17);injected[0xe2:0xe4]=bytes((seed&255,(seed>>8)&255));pending=original_choice(rom[16:262160],injected)
                                                    print(f'Next original opponent choice: action {pending[0x43b]}, subtype {pending[0x43c]}, recipient {pending[0x5fc]}, cell {pending[0x638]}, random {seed&255}/{(seed>>8)&255}, owner {pending[0x441]}, position {pending[0x635]}/{pending[0x637]}, clock {pending[0x5f7]}.')
    print('Six represented boundaries match; opponent player17 controls at (118,107), clock163, and continues control.')
    print(f'{count} further movement/clock/control boundaries match through player17 AI decision, clock161.')


if __name__ == '__main__':
    main()
