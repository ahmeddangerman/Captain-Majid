#!/usr/bin/env python3
"""Export verified Japanese development data to a private local CMJSHOT pack."""
import argparse
import hashlib
import struct
from pathlib import Path
from reference_cartridge import ReferenceCartridge
from export_goal_area_keeper_cells import goal_area_keeper_cells
from verify_action_strength import PAYLOAD_SHA256
from export_classic_progression import export_classic_progression
from export_classic_fixture_catalog import export_classic_fixture_catalog, export_classic_result_routes, export_classic_corner_ai_pools
from export_direct_keeper_flow import (export_direct_keeper_flow,
    read_direct_keeper_human_directions, read_direct_keeper_result_thresholds,
    read_direct_keeper_shot_script)


def word(memory, address):
    return memory[address] | memory[address + 1] << 8


def read_special_move_content(stats, menu):
    """Export typed ordered rules and owning predicate operands, without pointers."""
    def require(condition, message):
        if not condition:
            raise ValueError(message)

    def immediate(memory, address, opcode):
        require(memory[address] == opcode, 'Changed special move owning instruction')
        return memory[address + 1]

    def instruction(memory, address, expected):
        require(bytes(memory[address:address + len(expected)]) == expected,
                'Changed special move owning predicate semantics')

    mode = immediate(stats, 0x8CCF, 0xC9)
    pair = immediate(stats, 0x8D10, 0xC9)
    route = immediate(stats, 0x8D2D, 0xC9)
    story = immediate(stats, 0x8D34, 0xC9)
    wildcard = immediate(stats, 0x8CD9, 0xC9)
    require(wildcard == 255 and wildcard == immediate(stats, 0x8CFF, 0xC9),
            'Inconsistent special wildcard wire representation')
    # BIT/BPL tests the sign bit; LDA/BNE tests the entire nonzero byte.
    instruction(stats, 0x8D21, bytes((0x2C, 0x49, 0x04, 0x10)))
    instruction(stats, 0x8D38, bytes((0xAD, 0x48, 0x04, 0xD0)))
    instruction(stats, 0x8D41, bytes((0xAD, 0x4E, 0x04, 0xD0)))
    attack_count = immediate(stats, 0x8C06, 0xE0)
    defense_count = immediate(stats, 0x8D65, 0xE0)
    defense_base = immediate(stats, 0x8D79, 0x69)
    aerial_defense = immediate(stats, 0x8D6E, 0xE0)
    require(attack_count == 4 and defense_count == 3 and defense_base == attack_count,
            'Unsupported special move slot dimensions')
    require(immediate(stats, 0x8C0F, 0xE0) == 2 and aerial_defense < defense_count,
            'Changed special move aerial dispatch')
    scalar_action = immediate(stats, 0x8DA6, 0xE0)
    require(scalar_action < 4, 'Invalid special move operand')
    action = immediate(menu, 0xD2DC, 0xC9)
    require(action == immediate(menu, 0xD2EB, 0xA9) and action < 4,
            'Inconsistent human keeper special action')
    human_type = immediate(menu, 0xD2E7, 0xC9)
    human_raw = immediate(menu, 0xD2AC, 0xA9)
    require(human_type < 118 and human_raw < 64, 'Invalid human keeper special operand')
    data = bytearray((mode, pair, 1 << 7, route, story, (1 << 8) - 1))
    data.extend(range(attack_count))
    data.extend(range(defense_base, defense_base + defense_count))
    data.extend(((1 << 0) | (1 << (defense_base + aerial_defense)), scalar_action, action, human_raw))
    data.extend(int(raw_type == human_type) for raw_type in range(118))
    predicates = {0x8CC7: 0, 0x8CCC: 1, 0x8CD4: 2, 0x8CFA: 3, 0x8D21: 4, 0x8D2A: 5}

    def mapped(pointer, size=1):
        require(0x8000 <= pointer and pointer + size <= 0xA000,
                'Special move list leaves owning stats banks')

    def rule(subtype, variant, predicate, home):
        require(1 <= subtype < 64, 'Invalid special move subtype')
        return bytes((subtype, 255 if variant is None else variant, predicate,
                      255 if home is None or home == wildcard else home))

    for raw_type in range(118):
        group = word(stats, 0x8E1B + 2 * raw_type)
        mapped(group, 14)
        pointers = [word(stats, group + 2 * slot) for slot in range(7)]
        scalar = pointers[0] if 0 < pointers[0] < 0x8000 else 0
        require(scalar < 64, 'Invalid scalar keeper special group')
        data.extend((2 if scalar else int(bool(pointers[0])), scalar))
        for slot, pointer in enumerate(pointers):
            rules = []
            if pointer and not (slot == 0 and scalar):
                mapped(pointer)
                if slot == 0:
                    for _ in range(65):
                        mapped(pointer)
                        encoded = stats[pointer]; pointer += 1
                        if encoded & 3 == 3:
                            break
                        require(len(rules) < 64, 'Oversized special shot list')
                        subtype = encoded >> 2
                        require(3 <= subtype <= 34, 'Unknown special shot dispatch')
                        handler = word(stats, 0x8C87 + 2 * (subtype - 3))
                        require(handler in predicates, 'Unknown special shot predicate')
                        predicate = predicates[handler]
                        home = None
                        if predicate in (2, 3, 4):
                            mapped(pointer); home = stats[pointer]; pointer += 1
                        rules.append(rule(subtype, encoded & 3, predicate, home))
                    else:
                        raise ValueError('Unterminated special shot list')
                else:
                    first = stats[pointer]
                    conditional = slot >= 3
                    predicate = 2 if conditional and not first & 128 else 0
                    home = None
                    if predicate:
                        mapped(pointer, 2); home = stats[pointer + 1]
                    rules.append(rule(first & 127 if conditional and first & 128 else first,
                                      0 if slot == 1 else None, predicate, home))
            data.append(len(rules))
            for entry in rules:
                data.extend(entry)
    return bytes(data)


def read_home_area_defense_profile_rows(stats, row_count):
    """Read owning bank28 profile+9 rows, separate from pass-defense +7."""
    if not 1 <= row_count <= 64 or 0xB8AE + 48 * row_count > 0xC000:
        raise ValueError('Unsupported shared home-area defense AI row bounds')
    # 8A62 resolves the effective type before this profile lookup. 8ADE adds
    # context2 to the base offset7; no ROM profile values are embedded here.
    rows = bytes(stats[0x9662 + 12 * ((kind - 35) & 255) + 9]
                 for kind in range(1, 121))
    if any(row >= row_count for row in rows):
        raise ValueError('Home-area defense profile row leaves the shared candidate table')
    return rows


def read_stunned_keeper_thresholds(gameplay):
    """Read the terminating table used by the owning 8905 CMP abs,Y."""
    if bytes(gameplay[0x8905:0x8908]) != bytes((0xD9,0x28,0x89)):
        raise ValueError('Unsupported owning stunned keeper threshold lookup')
    thresholds=bytes(gameplay[0x8928:0x892A])
    if len(thresholds)!=2 or thresholds[1]:
        raise ValueError('Stunned keeper thresholds must terminate at zero')
    return thresholds


def read_capture_clearance_content(fixed):
    """Read the fixed-bank E688 destinations and retained distance adjustment."""
    pairs = bytes(fixed[0xE6CF:0xE6DF])
    if len(pairs) != 16:
        raise ValueError('Truncated owning capture-clearance destinations')
    for x, y in zip(pairs[::2], pairs[1::2]):
        if not (48 <= x < 208 and 80 <= y < 176):
            raise ValueError('Capture-clearance destination leaves the field')
    return pairs + bytes((fixed[0xE6C8],))


def no_variant_zero_shot_option(memory, pointer):
    """Conservatively gate ordinary shots when variant-zero special entries exist."""
    if not pointer:
        return True
    if not 0x8000 <= pointer < 0xc000:
        return False
    possible = False
    for _ in range(128):
        if not 0x8000 <= pointer < 0xc000:
            raise ValueError('Shot option list leaves mapped stats banks')
        encoded = memory[pointer]; pointer += 1
        if encoded & 3 == 3:
            return not possible
        possible |= encoded & 3 == 0
        if encoded >> 2 in (8, 9, 10, 17, 19):
            if pointer >= 0xc000: raise ValueError('Shot option operand leaves mapped stats banks')
            pointer += 1
    raise ValueError('Shot option list lacks a bounded terminator')


def read_goal_foul_menu_content(menu):
    """Read the away route5 owning background/title, separate from home arrays."""
    if bytes(menu[0xD54F:0xD552]) != bytes(menu[0xD6DE + 7:0xD6DE + 10]):
        raise ValueError('Goal foul keeper icons differ from the supplied shared action icons')
    if bytes(menu[0xD36A:0xD36E]) != bytes(menu[0xD6E8 + 20:0xD6E8 + 24]):
        raise ValueError('Goal foul keeper directions differ from the supplied route5 action row')
    return bytes((menu[0xD35E], menu[0xD361]))


def read_boundary_foul_wall_content(gameplay):
    """Read the distinct A10 wall comparison pair and style-zero thresholds."""
    pointer = word(gameplay, 0x8D93 + 2 * 10)
    if not 0x8000 <= pointer <= 0xBFFE:
        raise ValueError('Foul wall comparison pointer leaves gameplay banks')
    variation = bytes(gameplay[pointer:pointer + 2])
    thresholds = bytes(gameplay[0x8B46:0x8B4A])
    if len(variation) != 2 or len(thresholds) != 4 or not variation[0]:
        raise ValueError('Invalid foul wall comparison variation')
    if thresholds[-1] or any(a < b for a, b in zip(thresholds, thresholds[1:])):
        raise ValueError('Foul wall thresholds must descend to zero')
    return variation + thresholds


def read_goal_foul_content(stats, gameplay):
    """Read dedicated physical action7..9 rows and their owning comparison."""
    def record(memory, pointer, length):
        if not 0x8000 <= pointer or pointer + length > 0xC000:
            raise ValueError('Goal foul record leaves owning mapped banks')
        data = bytes(memory[pointer:pointer + length])
        if len(data) != length:
            raise ValueError('Truncated goal foul record')
        return data
    thresholds = record(stats, 0x8528, 6)
    for offset in (0, 3):
        if thresholds[offset + 2] or not thresholds[offset] >= thresholds[offset + 1] >= thresholds[offset + 2]:
            raise ValueError('Invalid goal foul opponent thresholds')
    attack_selectors = bytearray(); attack_moves = bytearray()
    keeper_selectors = bytearray(); keeper_moves = bytearray()
    for action in range(7, 10):
        selectors = record(stats, 0x8206 + 3 * action, 3)
        if not 1 <= selectors[0] <= 30 or any(value != 255 and not 1 <= value <= 30 for value in selectors[1:]):
            raise ValueError('Invalid goal foul attack skill selector')
        attack_selectors.extend(selectors)
        attack_moves.extend(record(stats, word(stats, 0x9460 + 2 * action), 4))
        selector = stats[0x82C0 + action]
        if not 23 <= selector <= 30:
            raise ValueError('Invalid goal foul goalkeeper skill selector')
        keeper_selectors.append(selector)
        keeper_moves.extend(record(stats, word(stats, 0x959E + 2 * action), 4))
    variation = record(gameplay, word(gameplay, 0x8D93 + 18), 2)
    if not variation[0]:
        raise ValueError('Goal foul comparison requires a nonzero variation range')
    return bytes(thresholds + attack_selectors + attack_moves + keeper_selectors + keeper_moves + variation)


def read_boundary_foul_regions(gameplay):
    """Read the five owning FF-terminated bank26 foul-region lists."""
    regions = []
    for index in range(5):
        pointer = word(gameplay, 0x9FB9 + 2 * index)
        cells = bytearray()
        for _ in range(241):
            if not 0x8000 <= pointer < 0xC000:
                raise ValueError('Foul region list leaves mapped gameplay banks')
            cell = gameplay[pointer]; pointer += 1
            if cell == 255:
                regions.append(bytes(cells))
                break
            if cell >= 240 or len(cells) >= 240:
                raise ValueError('Invalid or oversized foul region list')
            cells.append(cell)
        else:
            raise ValueError('Foul region list lacks a bounded terminator')
    return regions


def selected_team_bytes(stats, team_id, minimum_size=0):
    """Read a caller-selected, original team record; selection remains external."""
    if team_id is None or not 3 <= team_id <= 36:
        raise ValueError('Only campaign team IDs 3..36 are supported')
    pointer = word(stats, 0xBAB2 + 2 * (team_id - 3))
    size = max(max(stats[0x818E:0x8199]) + 1, minimum_size)
    if not (0x8000 <= pointer and pointer + size <= 0xC000):
        raise ValueError('Selected team record is outside the mapped team banks')
    return bytes(stats[pointer:pointer + size])


def export_data(rom, team_id=None, include_field_ai=False, include_field_ai_pass=False, include_pass_flight=False, include_pass_race=False, include_keeper_ai=False, include_kickoff=False, include_cell_ai=False, include_cell_shots=False, include_keeper_menu=False, include_pass_defense=False, include_first_match=False, include_generic_pass_defense=False, include_pass_action2=False, include_goal_area_ai=False, include_area_shot_keeper=False, include_area_shot_field=False, include_corner_formations=False, include_keeper_defense_menu=False, include_one_two_flight=False, include_direct_keeper=False, include_area_attack5=False, include_goal_kick=False, include_approach_next=False, include_keeper_cells=False, include_field_encounter=False, include_boundary_restart=False, include_boundary_foul_regions=False, include_goal_foul=False, include_boundary_foul_wall=False, include_special_moves=False, include_home_area_defense=False, include_capture_clearance=False, include_stunned_keeper=False, include_classic_progression=False, include_fixture_catalog=False, fixture_stages=(0, 1), include_initial_area_actions=False, include_direct_keeper_flow=False, include_direct_keeper_menu_results=False, include_direct_keeper_shot_script=False, include_all_stage_generic_ai=False):
    if len(rom) != 393232 or rom[:4] != b'NES\x1a' or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise ValueError('ROM does not match verified Japanese reference')
    prg = rom[16:262160]
    include_direct_keeper_shot_script = include_direct_keeper_shot_script or include_all_stage_generic_ai
    include_direct_keeper_menu_results = include_direct_keeper_menu_results or include_direct_keeper_shot_script
    include_direct_keeper_flow = include_direct_keeper_flow or include_direct_keeper_menu_results
    include_initial_area_actions = include_initial_area_actions or include_direct_keeper_flow
    include_fixture_catalog = include_fixture_catalog or include_initial_area_actions
    include_classic_progression = include_classic_progression or include_fixture_catalog
    include_stunned_keeper = include_stunned_keeper or include_classic_progression
    include_capture_clearance = include_capture_clearance or include_stunned_keeper
    include_home_area_defense = include_home_area_defense or include_capture_clearance
    include_special_moves = include_special_moves or include_home_area_defense
    include_boundary_foul_wall = include_boundary_foul_wall or include_special_moves
    include_goal_foul = include_goal_foul or include_boundary_foul_wall
    include_boundary_foul_regions = include_boundary_foul_regions or include_goal_foul
    include_boundary_restart = include_boundary_restart or include_boundary_foul_regions
    include_field_encounter = include_field_encounter or include_boundary_restart
    include_keeper_cells = include_keeper_cells or include_field_encounter
    include_approach_next = include_approach_next or include_keeper_cells
    include_goal_kick = include_goal_kick or include_approach_next
    include_area_attack5 = include_area_attack5 or include_goal_kick
    include_direct_keeper = include_direct_keeper or include_area_attack5
    include_one_two_flight = include_one_two_flight or include_direct_keeper
    include_keeper_defense_menu = include_keeper_defense_menu or include_one_two_flight
    include_corner_formations = include_corner_formations or include_keeper_defense_menu
    include_area_shot_field = include_area_shot_field or include_corner_formations
    include_area_shot_keeper = include_area_shot_keeper or include_area_shot_field
    include_goal_area_ai = include_goal_area_ai or include_area_shot_keeper
    include_pass_action2 = include_pass_action2 or include_goal_area_ai
    include_generic_pass_defense = include_generic_pass_defense or include_pass_action2
    include_first_match = include_first_match or include_generic_pass_defense
    if include_first_match and team_id!=3:
        raise ValueError('The traced first fixture requires opponent team ID 3')
    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    gameplay = ReferenceCartridge(prg)
    include_pass_defense = include_pass_defense or include_first_match
    include_keeper_menu = include_keeper_menu or include_pass_defense
    include_cell_shots = include_cell_shots or include_keeper_menu
    include_cell_ai = include_cell_ai or include_cell_shots
    include_kickoff = include_kickoff or include_cell_ai
    include_keeper_ai = include_keeper_ai or include_kickoff
    if include_keeper_ai and (team_id is None or not 3 <= team_id <= 36):
        raise ValueError('Keeper AI requires an explicit campaign team ID 3..36')
    include_pass_race = include_pass_race or include_keeper_ai
    include_pass_flight = include_pass_flight or include_pass_race
    include_field_ai_pass = include_field_ai_pass or include_pass_flight
    include_field_ai = include_field_ai or include_field_ai_pass
    data = bytearray((b'CMJSHOTm' if include_field_encounter else b'CMJSHOTl' if include_keeper_cells else b'CMJSHOTk' if include_approach_next else b'CMJSHOTj' if include_goal_kick else b'CMJSHOTi' if include_area_attack5 else b'CMJSHOTh' if include_direct_keeper else b'CMJSHOTg' if include_one_two_flight else b'CMJSHOTf' if include_keeper_defense_menu else b'CMJSHOTe' if include_corner_formations else b'CMJSHOTd' if include_area_shot_field else b'CMJSHOTc' if include_area_shot_keeper else b'CMJSHOTb' if include_goal_area_ai else b'CMJSHOTa' if include_pass_action2 else b'CMJSHOTZ' if include_generic_pass_defense else b'CMJSHOTY' if include_first_match else b'CMJSHOTX' if include_pass_defense else b'CMJSHOTT' if include_keeper_menu else b'CMJSHOTS' if include_cell_shots else b'CMJSHOTR' if include_cell_ai else b'CMJSHOTQ' if include_kickoff else b'CMJSHOTP' if include_keeper_ai else b'CMJSHOTO' if include_pass_race else b'CMJSHOTN' if include_pass_flight else b'CMJSHOTM' if include_field_ai_pass else b'CMJSHOTL' if include_field_ai else b'CMJSHOTK') + hashlib.sha256(rom[16:]).digest())

    def vector(values):
        data.extend(struct.pack('<H', len(values)))
        data.extend(values)

    def move_lists(pointers):
        for start, end in zip(pointers, pointers[1:]):
            size = end - start
            if not (0x8000 <= start <= end <= 0xC000) or size % 4 or size > 256:
                raise ValueError('Unsupported move table bounds')
            data.append(size // 4)
            data.extend(stats[start:end])

    data.extend(stats[0x95D6 + 4 * i] for i in range(35))
    vector([stats[0x9662 + 12 * i] for i in range(221)])
    data.extend(stats[0x818E:0x8199])
    vector([] if team_id is None else selected_team_bytes(stats, team_id))
    data.extend(struct.pack('<H', 256))
    for profile in range(256):
        data.extend(stats[0x9FCE + 24 * profile:0x9FCE + 24 * profile + 31])
    data.extend(struct.pack('<H', 256))
    for profile in range(256):
        data.extend(stats[0xAE86 + 8 * profile:0xAE86 + 8 * profile + 8])
    curve = stats[0x9E4E:0x9F0E]
    data.extend(stats[0x8206:0x8215])
    move_lists([word(stats, 0x9460 + 2 * i) for i in range(6)])
    data.extend(curve)
    data.extend(stats[0x824C:0x825B])
    move_lists([word(stats, 0x9554 + 2 * i) for i in range(5)] + [0x959E])
    data.extend(curve)
    data.extend(stats[0x82C0 + i] for i in (0, 1, 2, 5))
    move_lists([word(stats, 0x959E + 2 * i) for i in range(5)])
    data.extend(curve)
    data.extend(gameplay[0x83D7:0x83DC])
    data.extend(gameplay[0x83DD:0x83E2])
    vector(gameplay[0x83E1:0x84E1])
    data.extend(struct.pack('<H', 128))
    variation = word(gameplay, 0x8D95)
    data.extend(gameplay[variation:variation + 256])
    data.extend(gameplay[0x83F1:0x83F5])
    # Pointer table starts at8D93; keeper selector3 indexes its fourth pointer.
    keeper_variation = word(gameplay, 0x8D93 + 6)
    data.extend(gameplay[keeper_variation:keeper_variation + 2])
    data.extend(gameplay[0x86B9:0x86BD])
    data.extend(gameplay[0x86B1:0x86B9])
    data.extend(gameplay[0xDDCB:0xDDD9])
    data.extend(gameplay[0xDDD9:0xDDFD])
    # Only the two supported action0 flight variants; do not export adjacent
    # instruction bytes as hypothetical action1..4 eligibility/threshold rows.
    flight_actions = gameplay[0x888B:0x888D]
    data.extend(flight_actions)
    data.extend(gameplay[0x88EB + action] for action in flight_actions)
    flight_variation = word(gameplay, 0x8D93 + 10)
    for action in flight_actions:
        data.extend(gameplay[flight_variation + 2 * action:flight_variation + 2 * action + 2])
    for action in flight_actions:
        data.extend(gameplay[0x828C + 4 * action:0x828C + 4 * action + 4])
    data.extend(gameplay[0xFACC:0xFB4C])
    data.extend(gameplay[0xE8ED:0xE8F5])
    for player_type in range(35):
        data.extend(stats[0x95D6 + 4 * player_type + 1:0x95D6 + 4 * player_type + 4])
    data.extend(struct.pack('<H', 221))
    for alternate in range(221):
        data.extend(stats[0x9662 + 12 * alternate + 1:0x9662 + 12 * alternate + 4])
    data.extend(struct.pack('<H', 256))
    for profile in range(256):
        data.extend(stats[0xAFAE + 12 * profile + 4:0xAFAE + 12 * profile + 8])
    data.extend(gameplay[0xA1DC:0xA1EB])
    for table, count, lower, upper in ((0xA6AD, 4, 0xA6B5, 0xAB65),
                                      (0xAB65, 12, 0xAB7D, 0xB98D)):
        for index in range(count):
            start = word(gameplay, table + 2 * index)
            if not lower <= start <= upper - 300:
                raise ValueError('Unsupported field formation template bounds')
            data.extend(gameplay[start:start + 300])
    data.extend(gameplay[0x90E6:0x90F4])
    data.extend(gameplay[0x90F4:0x9102])
    data.extend(gameplay[0x9102:0x9109])
    progression = ReferenceCartridge(prg)
    progression.registers[6:8] = [0, 1]
    data.extend(progression[0xB9D3:0xB9D6])
    data.extend(progression[0xB9D6:0xBA1C])
    data.extend(progression[0xBA1C:0xBA4C])
    data.extend(progression[0xBA4C:0xBA90])
    for profile in range(256):
        data.extend(stats[0xAFAE + 12 * profile + 2:0xAFAE + 12 * profile + 4])
    for profile in range(256):
        data.extend(stats[0xAFAE + 12 * profile:0xAFAE + 12 * profile + 2])
    data.extend(stats[0x9F0E:0x9FCE])
    # Human action-menu directions, icons, titles and backgrounds from fixed bank30.
    menu = ReferenceCartridge(prg)
    data.extend(menu[0xD6E8:0xD700])
    data.extend(menu[0xD6DE:0xD6E8])
    data.extend(menu[0xD706:0xD70C])
    data.extend(menu[0xD700:0xD706])
    data.extend(menu[0xD552:0xD555])
    data.extend(menu[0xD555:0xD561])
    for action in range(7):
        pointer=word(menu,0xD52B+2*action)
        if not 0xD539 <= pointer < 0xD548:
            raise ValueError('Unsupported defensive icon pointer')
        data.append(menu[pointer])
    # Original8D65..8E1A uses raw player type, not resolved skill profile.
    groups=word(stats,0x8E1B)
    if not 0x8E1D<=groups<=0x901B or (groups-0x8E1B)%2:
        raise ValueError('Unsupported defensive option type table')
    count=(groups-0x8E1B)//2
    data.extend(struct.pack('<H',count))
    for player_type in range(count):
        group=word(stats,0x8E1B+2*player_type)
        if not groups<=group<=0x934D-14:
            raise ValueError('Unsupported defensive option group')
        pointer=word(stats,group+12)  # action2 is group slot(action+4).
        data.append(int(bool(pointer)))
        if pointer:
            if not 0x934D<=pointer<0x9460:
                raise ValueError('Unsupported defensive option rule pointer')
            value=stats[pointer];conditional=not bool(value&128)
            if conditional and pointer+1>=0x9460:
                raise ValueError('Truncated defensive teammate condition')
            data.extend((value&127,int(conditional),stats[pointer+1] if conditional else 0))
    # Count-one special chooser cursor: tile and horizontal position.
    data.extend((menu[0xD003],menu[0xD01B]))
    data.append(menu[0xD00B])  # Count-one chooser cursor Y origin.
    # The action2 list must have a second icon for its supported special subtype.
    action2=word(menu,0xD52B+2*2)
    next_action=word(menu,0xD52B+2*3)
    if not 0xD539<=action2<action2+1<next_action<=0xD548:
        raise ValueError('Unsupported action2 special icon bounds')
    data.append(menu[action2+1])
    categories=[stats[0x9662+12*i+6] for i in range((0x9E4E-0x9662)//12)]
    vector(categories)
    data.extend(stats[0x8B9E:0x8BBE])
    rows=max(categories)+1
    if rows>64 or 0xB12E+48*rows>0xC000:raise ValueError('Unsupported AI row bounds')
    data.extend(struct.pack('<H',rows))
    data.extend(stats[0xB12E:0xB12E+48*rows])
    recipients=[stats[0x9662+12*i+10] for i in range((0x9E4E-0x9662)//12)]
    vector(recipients)
    recipient_rows=max(recipients)+1
    if recipient_rows>64 or 0xB72E+8*recipient_rows>0xC000:raise ValueError('Unsupported AI recipient bounds')
    data.extend(struct.pack('<H',recipient_rows))
    data.extend(stats[0xB72E:0xB72E+8*recipient_rows])
    data.extend(stats[0x8206+18:0x8206+21])
    start=word(stats,0x9460+12);end=word(stats,0x9460+14)
    if not 0x9474<=start<end<=0x9554 or end-start!=8:raise ValueError('Unsupported area attack6 move bounds')
    data.append(2);data.extend(stats[start:end])
    data.extend(gameplay[0x8A63:0x8A6A])
    data.extend(gameplay[0x8A6A:0x8A6F])
    area_variation=word(gameplay,0x8D93+16)
    data.extend(gameplay[area_variation:area_variation+20])
    data.extend(gameplay[0x8AAC:0x8AB0])
    data.extend(gameplay[0x908E:0x9095])
    if include_field_ai:
        # Selector wraps the type-minus-35 index to a byte before multiplying by 12.
        field_rows=[stats[0x9662+12*((kind-35)&255)+4] for kind in range(256)]
        data.extend(field_rows)
        data.extend(stats[0x9662+12*((kind-35)&255)+10] for kind in range(256))
        data.extend(stats[0x8BBE:0x8CBE])
        rows=max(field_rows[1:118])+1
        if rows>64 or 0xB12E+48*rows>0xC000:raise ValueError('Unsupported field AI row bounds')
        data.extend(struct.pack('<H',rows))
        data.extend(stats[0xB12E:0xB12E+48*rows])
    if include_field_ai_pass:
        if count!=118:raise ValueError('Unsupported field pass-option type count')
        for player_type in range(count):
            group=word(stats,0x8E1B+2*player_type)
            if not groups<=group<=0x934D-4:raise ValueError('Unsupported field pass-option group')
            data.append(int(word(stats,group+2)==0))
    if include_pass_flight:
        pointer=word(gameplay,0x8D9D);index=6
        data.extend((gameplay[pointer+2*index],gameplay[pointer+2*index+1],gameplay[0x88EB+index]))
        data.extend(gameplay[0x8294:0x8298])
    if include_pass_race:
        for profile in range(256):data.extend(stats[0xAFAE+12*profile+8:0xAFAE+12*profile+12])
    if include_keeper_ai:
        data.append(team_id)
        for profile in range(221):data.extend(stats[0x9662+12*profile+4:0x9662+12*profile+7])
        data.extend(stats[0xBA2E:0xBAB2])
        for player_type in range(count):
            group=word(stats,0x8E1B+2*player_type)
            if not groups<=group<=0x934D-2:raise ValueError('Unsupported keeper AI special-option group')
            data.extend(stats[group:group+2])
    if include_kickoff:
        data.extend(gameplay[0xDC87:0xDCDF]);data.extend(gameplay[0xDC82:0xDC87])
    if include_cell_ai:
        if count!=118:raise ValueError('Unsupported field action2-option type count')
        for player_type in range(count):
            group=word(stats,0x8E1B+2*player_type)
            if not groups<=group<=0x934D-6:raise ValueError('Unsupported field action2-option group')
            data.append(int(word(stats,group+4)==0))
    if include_cell_shots:
        for player_type in range(count):
            group=word(stats,0x8E1B+2*player_type)
            if not groups<=group<=0x934D-2:raise ValueError('Unsupported field shot-option group')
            data.append(int(no_variant_zero_shot_option(stats,word(stats,group))))
    if include_keeper_menu:
        data.extend(menu[0xD366:0xD36A]);data.extend(menu[0xD548:0xD54A])
    if include_pass_defense:
        offset=stats[0x86B5]
        if offset!=0:raise ValueError('Unsupported original pass-defense situation')
        data.extend(stats[0x8BBE:0x8CBE])
        profiles=[stats[0x9662+12*((kind-35)&255)+7+offset] for kind in range(1,118)]
        vector(profiles)
        rows=max(profiles)+1
        if rows>64 or 0xB8AE+48*rows>0xC000:raise ValueError('Unsupported pass-defense AI row bounds')
        pass_defense_row_count=rows
        data.extend(struct.pack('<H',rows));data.extend(stats[0xB8AE:0xB8AE+48*rows])
        data.extend(struct.pack('<H',count))
        for kind in range(count):
            group=word(stats,0x8E1B+2*kind);pointer=word(stats,group+10)
            data.append(int(bool(pointer)))
            if pointer:
                if not 0x934D<=pointer<0x9460:raise ValueError('Unsupported pass-defense special-option pointer')
                value=stats[pointer];conditional=not bool(value&128)
                if conditional and pointer+1>=0x9460:raise ValueError('Truncated pass-defense teammate condition')
                data.extend((value&127,int(conditional),stats[pointer+1] if conditional else 0))
        # Bank26:$80C2 selects direct table entry (ordinary pass, action1 defense).
        direct=word(gameplay,0x8D93)
        data.extend((gameplay[direct+10],gameplay[direct+11],int(bool(gameplay[0x827C+5]&128))))
        data.extend(gameplay[0x8290:0x8294])
        data.extend(struct.pack('<H',count))
        for kind in range(count):
            group=word(stats,0x8E1B+2*kind);pointer=word(stats,group+8)
            data.append(int(bool(pointer)))
            if pointer:
                if not 0x934D<=pointer<0x9460:raise ValueError('Unsupported pass-defense block-option pointer')
                value=stats[pointer];conditional=not bool(value&128)
                if conditional and pointer+1>=0x9460:raise ValueError('Truncated pass-defense block teammate condition')
                data.extend((value&127,int(conditional),stats[pointer+1] if conditional else 0))
        data.extend((gameplay[direct+8],gameplay[direct+9],int(bool(gameplay[0x827C+4]&128))))
        data.extend(gameplay[0x8290:0x8294])
    if include_first_match:
        opening=ReferenceCartridge(prg);opening.registers[6:8]=[0,2]
        data.extend(opening[0xAA47:0xAA52])
    if include_generic_pass_defense:
        extra=bytes(stats[0x9662+12*((kind-35)&255)+7] for kind in range(118,121))
        if any(row>=rows for row in extra):raise ValueError('Generic pass-defense row outside existing table')
        data.extend(extra)
    if include_pass_action2:
        data.extend((gameplay[direct+12],gameplay[direct+13],int(bool(gameplay[0x827C+6]&128))))
        data.extend(gameplay[0x8290:0x8294])
    if include_goal_area_ai:
        profiles=[0]+[stats[0x9662+12*((kind-35)&255)+5] for kind in range(1,121)]
        rows=max(profiles)+1
        if rows>64 or 0xB12E+48*rows>0xC000:raise ValueError('Unsupported goal-area AI rows')
        data.extend(profiles);data.extend(struct.pack('<H',rows));data.extend(stats[0xB12E:0xB12E+48*rows])
    if include_area_shot_keeper:
        index=4*gameplay[0x83D7]+2
        if index!=10:raise ValueError('Unsupported area shot goalkeeper comparison index')
        direct=word(gameplay,0x8D95)
        data.extend((gameplay[direct+2*index],gameplay[direct+2*index+1],int(bool(gameplay[0x83E1+index]&128))))
        data.extend(gameplay[0x83F1:0x83F5])
    if include_area_shot_field:
        direct=word(gameplay,0x8D95)
        for action in (2,3):
            index=4*gameplay[0x83D7]+gameplay[0x83DD+action]
            if index!=(8 if action==2 else 9):raise ValueError('Unsupported area shot field comparison index')
            data.extend((gameplay[direct+2*index],gameplay[direct+2*index+1],int(bool(gameplay[0x83E1+index]&128))))
            data.extend(gameplay[0x83F1:0x83F5])
    if include_corner_formations:
        for selection in range(8):
            pointer=word(gameplay,0x9ff0+2*selection)
            if pointer<0x8000 or pointer+22>0xc000:raise ValueError('Invalid original restart formation pointer')
            cells=bytes(gameplay[pointer:pointer+22])
            if cells[0]!=255 or cells[11]!=255 or any(value>=240 and value!=255 for value in cells):raise ValueError('Invalid original restart formation cells')
            data.extend(cells)
        cells=bytes(gameplay[0xa0f8:0xa100])
        if any(value>=240 for value in cells):raise ValueError('Invalid original restart taker cells')
        data.extend(cells)
    if include_keeper_defense_menu:
        data.extend(menu[0xD561:0xD565]);data.extend(menu[0xD548:0xD54F])
    if include_one_two_flight:
        pointer=word(gameplay,0x8D9D);index=3*4+2
        data.extend((gameplay[pointer+2*index],gameplay[pointer+2*index+1],gameplay[0x88EB+index]))
        data.extend(gameplay[0x8294:0x8298])
    if include_direct_keeper:
        data.extend(stats[0x82C0+i] for i in (5,6))
        for action in (5,6):
            pointer=word(stats,0x959E+2*action)
            if not 0x8000<=pointer<=0xBFFC:raise ValueError('Invalid direct keeper move pointer')
            data.extend(stats[pointer:pointer+4])
        pointer=word(gameplay,0x8D9B)
        for index in (0,1):
            data.extend((gameplay[pointer+2*index],gameplay[pointer+2*index+1],int(bool(gameplay[0x87D7+index]&128))))
        data.extend(gameplay[0x87DD:0x87E1])
    if include_area_attack5:
        data.extend(stats[0x8215:0x8218])
        start=word(stats,0x946a);end=word(stats,0x946c)
        if not 0x9474<=start<end<=0x9554 or end-start!=4:raise ValueError('Unsupported area attack5 move bounds')
        data.append(1);data.extend(stats[start:end])
    if include_goal_kick:
        pointer=word(gameplay,0x9ff0+20)
        if pointer<0x8000 or pointer+22>0xc000 or gameplay[0xa0f8+10]!=255:raise ValueError('Invalid goalkeeper restart formation')
        cells=bytes(gameplay[pointer:pointer+22])
        if cells[0]!=255 or cells[11]!=255 or any(value>=240 and value!=255 for value in cells):raise ValueError('Invalid goalkeeper restart cells')
        data.extend(cells)
    if include_approach_next:
        # This byte follows the inner distance table and is read by the observed edge-cell shot.
        data.append(gameplay[0xDDFD])
    if include_keeper_cells:
        data.extend(goal_area_keeper_cells(rom))
    if include_field_encounter:
        # Ordinary field80C2 uses selector0/direct pairs. Grouped834C area
        # content above and the sampled pass subsets do not supply this table.
        pointer = word(gameplay, 0x8D93)
        if not 0x8000 <= pointer <= 0xC000 - 32:
            raise ValueError('Invalid ordinary field comparison pointer')
        pairs = bytes(gameplay[pointer:pointer + 32])
        eligibility = bytes(gameplay[0x827C:0x828C])
        thresholds = bytes(gameplay[0x828C:0x8298])
        for index in range(16):
            if index % 4 == 3:
                if pairs[2 * index:2 * index + 2] != bytes(2) or eligibility[index]:
                    raise ValueError('Unreachable ordinary field defense content')
            elif not pairs[2 * index]:
                raise ValueError('Missing ordinary field comparison range')
        for defense in range(3):
            row = thresholds[4 * defense:4 * defense + 4]
            if row[-1] or any(row[i] > row[i - 1] for i in range(1, 4)):
                raise ValueError('Invalid ordinary field comparison thresholds')
        data.extend(pairs + eligibility + thresholds)
        data.extend(gameplay[0x8278:0x827C])
        #90DD loads9109,X before C603;90E4 is its JMP operand, not data.
        data.extend(gameplay[0x9109:0x910D])
        for raw_type in range(118):
            group = word(stats, 0x8E1B + 2 * raw_type)
            if not groups <= group <= 0x934D - 8:
                raise ValueError('Invalid ordinary one-two option group')
            pointer = word(stats, group + 6)
            if pointer and not 0x934D <= pointer < 0x9460:
                raise ValueError('Invalid ordinary one-two option pointer')
            data.append(int(pointer == 0))
    if include_boundary_restart:
        team = selected_team_bytes(stats, team_id, 9)
        metadata = team[6:9]
        flags, action_row, recipient_row = metadata
        if not 12 <= (flags >> 4) + 10 <= 21 or flags & 1 or action_row >= 32 or recipient_row >= 48:
            raise ValueError('Unsupported original corner team or formation content')
        actions = bytes(stats[0xB12E + 48 * action_row:0xB12E + 48 * action_row + 4])
        if any((pair & 15) not in (1, 2) or (pair >> 4) not in (1, 2) for pair in actions):
            raise ValueError('Unsupported original corner action')
        takers = bytes(gameplay[0x92EA:0x92EE])
        navigation = bytes(gameplay[0x9EBB:0x9EE3])
        if any(not 1 <= player <= 10 for player in takers + navigation):
            raise ValueError('Invalid original restart taker or navigation')
        data[7] = ord('n')
        data.extend(takers + navigation + metadata + actions)
    if include_boundary_foul_regions:
        regions = read_boundary_foul_regions(gameplay)
        data[7] = ord('o')
        data.extend(len(cells) for cells in regions)
        for cells in regions:
            data.extend(cells)
    if include_goal_foul:
        data[7] = ord('p')
        data.extend(read_goal_foul_content(stats, gameplay))
    if include_boundary_foul_wall:
        data[7] = ord('q')
        data.extend(read_boundary_foul_wall_content(gameplay))
        data.extend(read_goal_foul_menu_content(menu))
    if include_special_moves:
        data[7] = ord('r')
        data.extend(read_special_move_content(stats, menu))
    if include_home_area_defense:
        data[7] = ord('s')
        data.extend(read_home_area_defense_profile_rows(stats, pass_defense_row_count))
    if include_capture_clearance:
        data[7] = ord('t')
        data.extend(read_capture_clearance_content(menu))
    if include_stunned_keeper:
        data[7] = ord('u')
        data.extend(read_stunned_keeper_thresholds(gameplay))
    if include_classic_progression:
        data[7] = ord('v')
        data.extend(export_classic_progression(prg))
    if include_fixture_catalog:
        fixture_stages = tuple(fixture_stages)
        data[7] = ord('w')
        data.extend(export_classic_fixture_catalog(prg, fixture_stages))
        data.extend(export_classic_result_routes(prg))
        data.extend(export_classic_corner_ai_pools(prg))
        if team_id - 3 not in fixture_stages:
            raise ValueError('Fixture catalog must include the selected base team stage')
    if include_initial_area_actions:
        from export_initial_area_actions import export_initial_area_actions
        data[7] = ord('x')
        data.extend(export_initial_area_actions(prg))
    if include_direct_keeper_flow:
        data[7] = ord('y')
        data.extend(export_direct_keeper_flow(bytes(gameplay[0x8000:0xC000]), bytes(menu[0xC000:0x10000])))
    if include_direct_keeper_menu_results:
        data[7] = ord('z')
        data.extend(read_direct_keeper_human_directions(bytes(menu[0xC000:0x10000])))
        data.extend(read_direct_keeper_result_thresholds(bytes(gameplay[0x8000:0xC000])))
    if include_direct_keeper_shot_script:
        scene = ReferenceCartridge(prg)
        scene.registers[6:8] = [16, 17]
        shot_script = read_direct_keeper_shot_script(bytes(scene[0x8000:0xC000]))
        if len(shot_script) != 35 or any(shot_script[5 * row + 4] for row in range(7)):
            raise ValueError('Direct-keeper shot script rows must terminate in zero')
        data[7] = ord('{')
        data.extend(shot_script)
    if include_all_stage_generic_ai:
        # Valid bank28 player profile table $9662..$9E4E covers types 35..203.
        # Extend pass-defense (+7), goal-area (+5), and home-area defense (+9)
        # from 120 to 203 so all generic types (118..199) across all 34 stages resolve.
        extra_pass_def = bytes(stats[0x9662 + 12 * ((kind - 35) & 255) + 7] for kind in range(121, 204))
        extra_goal_area = bytes(stats[0x9662 + 12 * ((kind - 35) & 255) + 5] for kind in range(121, 204))
        extra_home_area = bytes(stats[0x9662 + 12 * ((kind - 35) & 255) + 9] for kind in range(121, 204))
        if any(r >= pass_defense_row_count for r in extra_pass_def):
            raise ValueError('Extended pass-defense generic AI row exceeds exported table')
        if any(r >= rows for r in extra_goal_area):
            raise ValueError('Extended goal-area generic AI row exceeds exported table')
        if any(r >= pass_defense_row_count for r in extra_home_area):
            raise ValueError('Extended home-area defense generic AI row exceeds exported table')
        # Also export extended corner formations 8..9 (26:$9FF0 + 2*8..9, 26:$A100..$A101)
        # used by 28:$852E..$8538 whenever TEAM+6 bit 0 is set (stages 4, 6, 18, 24, 29, 32, 33).
        ext_corner_cells = bytearray()
        for selection in (8, 9):
            pointer = word(gameplay, 0x9FF0 + 2 * selection)
            if pointer < 0x8000 or pointer + 22 > 0xC000:
                raise ValueError('Invalid extended corner formation pointer')
            cells = bytes(gameplay[pointer:pointer + 22])
            if cells[0] != 255 or cells[11] != 255 or any(v >= 240 and v != 255 for v in cells):
                raise ValueError('Invalid extended corner formation cells')
            ext_corner_cells.extend(cells)
        ext_corner_takers = bytes(gameplay[0xA100:0xA102])
        if any(v >= 240 for v in ext_corner_takers):
            raise ValueError('Invalid extended corner taker cells')
        data[7] = ord('|')
        data.extend(extra_pass_def)
        data.extend(extra_goal_area)
        data.extend(extra_home_area)
        data.extend(ext_corner_cells)
        data.extend(ext_corner_takers)
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rom', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--team-id', type=int, help='Explicit observed opposing team ID (3..36)')
    parser.add_argument('--include-field-ai', action='store_true', help='Include provisional-runtime field AI selector tables (CMJSHOTL)')
    parser.add_argument('--include-field-ai-pass', action='store_true', help='Include field AI and zero-pass-option gates (CMJSHOTM)')
    parser.add_argument('--include-pass-flight', action='store_true', help='Include opponent ordinary pass flight comparison (CMJSHOTN)')
    parser.add_argument('--include-pass-race', action='store_true', help='Include free-pass race speeds (CMJSHOTO)')
    parser.add_argument('--include-keeper-ai', action='store_true', help='Include team-specific opposing goalkeeper AI (CMJSHOTP)')
    parser.add_argument('--include-kickoff', action='store_true', help='Include kickoff formations and receiver table (CMJSHOTQ)')
    parser.add_argument('--include-cell-ai', action='store_true', help='Include field action2 option gates (CMJSHOTR)')
    parser.add_argument('--include-cell-shots', action='store_true', help='Include safe variant-zero opponent shot gates (CMJSHOTS)')
    parser.add_argument('--include-keeper-menu', action='store_true', help='Include home goalkeeper menu tables (CMJSHOTT)')
    parser.add_argument('--include-pass-defense', action='store_true', help='Include opponent pass-defense candidate, special-option and comparison tables (CMJSHOTX)')
    parser.add_argument('--include-first-match', action='store_true', help='Include the traced first-match home lineup (CMJSHOTY)')
    parser.add_argument('--include-generic-pass-defense', action='store_true', help='Include first-fixture generic pass-defense profiles (CMJSHOTZ)')
    parser.add_argument('--include-pass-action2', action='store_true', help='Include ordinary pass action2 comparison (CMJSHOTa)')
    parser.add_argument('--include-goal-area-ai', action='store_true', help='Include generic opponent goal-area AI data (CMJSHOTb)')
    parser.add_argument('--include-area-shot-keeper', action='store_true', help='Include attacking-area shot goalkeeper comparison (CMJSHOTc)')
    parser.add_argument('--include-area-shot-field', action='store_true', help='Include attacking-area shot field-defender comparisons (CMJSHOTd)')
    parser.add_argument('--include-corner-formations', action='store_true', help='Include original restart formations (CMJSHOTe)')
    parser.add_argument('--include-keeper-defense-menu', action='store_true', help='Include goalkeeper defensive direction and icon tables (CMJSHOTf)')
    parser.add_argument('--include-one-two-flight', action='store_true', help='Include ordinary one-two return flight comparison (CMJSHOTg)')
    parser.add_argument('--include-direct-keeper', action='store_true', help='Include ordinary direct goalkeeper action5/6 data (CMJSHOTh)')
    parser.add_argument('--include-area-attack5', action='store_true', help='Include opponent goal-area action5 data (CMJSHOTi)')
    parser.add_argument('--include-goal-kick', action='store_true', help='Include goalkeeper restart formation (CMJSHOTj)')
    parser.add_argument('--include-approach-next', action='store_true', help='Include observed byte after the shot distance table (CMJSHOTk)')
    parser.add_argument('--include-keeper-cells', action='store_true', help='Include goal-area goalkeeper selection cells (CMJSHOTl)')
    parser.add_argument('--include-field-encounter', action='store_true', help='Include raw ordinary field comparison and flow content (CMJSHOTm)')
    parser.add_argument('--include-boundary-restart', action='store_true', help='Include owning throw-in and corner selection tables (CMJSHOTn)')
    parser.add_argument('--include-boundary-foul-regions', action='store_true', help='Include ordered field-foul region lists after restart tables (CMJSHOTo)')
    parser.add_argument('--include-goal-foul', action='store_true', help='Include dedicated goal-foul action7..9 content after region tables (CMJSHOTp)')
    parser.add_argument('--include-boundary-foul-wall', action='store_true', help='Include dedicated A10 foul-wall comparison content (CMJSHOTq)')
    parser.add_argument('--include-special-moves', action='store_true', help='Include typed ordered special-move rules and owning predicate operands (CMJSHOTr)')
    parser.add_argument('--include-home-area-defense', action='store_true', help='Include owning context2 field-defender AI profile rows after special rules (CMJSHOTs)')
    parser.add_argument('--include-capture-clearance', action='store_true', help='Include owning E688 capture-clearance destinations and distance adjustment (CMJSHOTt)')
    parser.add_argument('--include-stunned-keeper', action='store_true', help='Include owning 8900 stunned keeper thresholds after capture-clearance content (CMJSHOTu)')
    parser.add_argument('--include-classic-progression', action='store_true', help='Include original level thresholds, XP remaps and campaign metadata after U (CMJSHOTv)')
    parser.add_argument('--include-fixture-catalog', action='store_true', help='Include explicit stage/team records and result route tables after V (CMJSHOTw)')
    parser.add_argument('--include-initial-area-actions', action='store_true', help='Include complete initial-area attack groups and empty-prefix clock operands after W (CMJSHOTx)')
    parser.add_argument('--include-direct-keeper-flow', action='store_true', help='Include direct human-keeper menu headers and dribble comparison rows after X (CMJSHOTy)')
    parser.add_argument('--include-direct-keeper-menu-results', action='store_true', help='Include direct human-keeper directions and dribble result thresholds after Y (CMJSHOTz)')
    parser.add_argument('--include-direct-keeper-shot-script', action='store_true', help='Include direct-keeper script12 7x5 callback table after Z (CMJSHOT{)')
    parser.add_argument('--include-all-stage-generic-ai', action='store_true', help='Include extended generic AI profile rows 121..203 for all 34 stages after { (CMJSHOT|)')
    parser.add_argument('--fixture-stages', default='0,1', help='Distinct ascending catalog stages, e.g. 0,1 or all')
    args = parser.parse_args()
    if args.output.suffix != '.cmjpack':
        parser.error('Output must use the .cmjpack extension (ignored by Git)')
    try:
        if args.include_field_encounter or args.include_boundary_restart or args.include_boundary_foul_regions or args.include_goal_foul or args.include_boundary_foul_wall or args.include_special_moves or args.include_home_area_defense or args.include_capture_clearance or args.include_stunned_keeper or args.include_classic_progression or args.include_fixture_catalog or args.include_initial_area_actions or args.include_direct_keeper_flow or args.include_direct_keeper_menu_results or args.include_direct_keeper_shot_script or args.include_all_stage_generic_ai:
            private = (Path(__file__).resolve().parents[2] / 'Captain-Majid-analysis').resolve()
            if not args.output.resolve().is_relative_to(private):
                raise ValueError('Field encounter packs must remain in private Captain-Majid-analysis')
        data = export_data(args.rom.read_bytes(), args.team_id, args.include_field_ai, args.include_field_ai_pass, args.include_pass_flight, args.include_pass_race, args.include_keeper_ai, args.include_kickoff, args.include_cell_ai, args.include_cell_shots, args.include_keeper_menu, args.include_pass_defense, args.include_first_match, args.include_generic_pass_defense, args.include_pass_action2, args.include_goal_area_ai, args.include_area_shot_keeper, args.include_area_shot_field, args.include_corner_formations, args.include_keeper_defense_menu, args.include_one_two_flight, args.include_direct_keeper, args.include_area_attack5, args.include_goal_kick, args.include_approach_next, args.include_keeper_cells, args.include_field_encounter)
        if args.include_all_stage_generic_ai:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_all_stage_generic_ai=True, fixture_stages=stages)
        elif args.include_direct_keeper_shot_script:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_direct_keeper_shot_script=True, fixture_stages=stages)
        elif args.include_direct_keeper_menu_results:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_direct_keeper_menu_results=True, fixture_stages=stages)
        elif args.include_direct_keeper_flow:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_direct_keeper_flow=True, fixture_stages=stages)
        elif args.include_initial_area_actions:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_initial_area_actions=True, fixture_stages=stages)
        elif args.include_fixture_catalog:
            stages = tuple(range(34)) if args.fixture_stages == 'all' else tuple(int(value) for value in args.fixture_stages.split(','))
            data = export_data(args.rom.read_bytes(), args.team_id, include_fixture_catalog=True, fixture_stages=stages)
        elif args.include_classic_progression:
            data = export_data(args.rom.read_bytes(), args.team_id, include_classic_progression=True)
        elif args.include_stunned_keeper:
            data = export_data(args.rom.read_bytes(), args.team_id, include_stunned_keeper=True)
        elif args.include_capture_clearance:
            data = export_data(args.rom.read_bytes(), args.team_id, include_capture_clearance=True)
        elif args.include_home_area_defense:
            data = export_data(args.rom.read_bytes(), args.team_id, include_home_area_defense=True)
        elif args.include_special_moves:
            data = export_data(args.rom.read_bytes(), args.team_id, include_special_moves=True)
        elif args.include_boundary_foul_wall:
            data = export_data(args.rom.read_bytes(), args.team_id, include_boundary_foul_wall=True)
        elif args.include_goal_foul:
            data = export_data(args.rom.read_bytes(), args.team_id, include_goal_foul=True)
        elif args.include_boundary_foul_regions:
            data = export_data(args.rom.read_bytes(), args.team_id, include_boundary_foul_regions=True)
        elif args.include_boundary_restart:
            data = export_data(args.rom.read_bytes(), args.team_id, include_boundary_restart=True)
        with args.output.open('xb') as output:
            output.write(data)
    except (OSError, ValueError) as error:
        parser.exit(1, f'Export stopped: {error}\n')
    print(f'Exported {len(data)} bytes to {args.output}; private data-only development pack.')
    print('Team selection must be supplied by the caller; graphics, audio and text are not included.')


if __name__ == '__main__':
    main()
