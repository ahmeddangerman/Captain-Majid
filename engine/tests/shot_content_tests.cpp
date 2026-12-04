#include "captain/shot_content.hpp"
#include "captain/classic_direct_keeper_result.hpp"
#include "captain/defender_selection.hpp"
#include "captain/keeper_outcome_session.hpp"
#include "captain/phase_session_io.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace captain;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <class F>
void rejects(F fn, const char* message = "Expected invalid_argument rejection") {
    bool rejected = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, message);
}

struct PackBuilder {
    std::string bytes;
    void zeros(std::size_t count) { bytes.append(count, '\0'); }
    void repeat(std::size_t count, std::uint8_t value) {
        bytes.append(count, static_cast<char>(value));
    }
    void byte(std::uint8_t value) { bytes.push_back(static_cast<char>(value)); }
    void word(std::uint16_t value) {
        byte(static_cast<std::uint8_t>(value & 255u));
        byte(static_cast<std::uint8_t>(value >> 8u));
    }
    void vector(std::size_t count, std::uint8_t value = 0) {
        word(static_cast<std::uint16_t>(count));
        repeat(count, value);
    }
    void comparison() {
        byte(17);
        zeros(6);
    }
    void field_block() {
        zeros(15);
        for (unsigned action = 0; action < 5; ++action) {
            byte(0);
        }
        zeros(192);
    }
};

std::array<std::array<std::uint8_t, 5>, 7> sample_shot_script_table() {
    // Includes a nonmonotone interior 255 threshold sentinel (row 1, col 1..2)
    // and valid row[4]==0 termination on every row.
    return {{
        {200, 150, 100, 50, 0},
        {210, 255, 80, 40, 0},
        {220, 140, 90, 20, 0},
        {180, 120, 60, 10, 0},
        {190, 130, 70, 30, 0},
        {240, 200, 160, 120, 0},
        {230, 170, 110, 15, 0},
    }};
}

std::string build_synthetic_prefix_through_x(std::uint8_t version_char) {
    PackBuilder p;
    p.bytes = "CMJSHOT";
    p.byte(version_char);
    // SHA-256 (32), ordinary (35), alternate empty (2+0), generic_slot_offsets (11), team_types (2+1*35)
    p.zeros(32 + 35);
    p.vector(0);
    p.zeros(11);
    p.vector(1, 35);
    // field_players.skills (1x31), goalkeepers.skills (1x8)
    p.word(1);
    p.zeros(31);
    p.word(1);
    p.zeros(8);
    // attack & defense
    p.field_block();
    p.field_block();
    // keeper: skill_selectors (4), 4 empty move vectors, strength_curve (192)
    p.zeros(4);
    for (unsigned action = 0; action < 4; ++action) {
        p.byte(0);
    }
    p.zeros(192);
    // field_comparison: attack_groups (5), defense_groups (5), eligibility (2+256),
    // variation (2+1*2), thresholds (4)
    p.zeros(10);
    p.vector(256, 128);
    p.word(1);
    p.byte(17);
    p.byte(19);
    p.zeros(4);
    // keeper_range, keeper_offset, keeper_thresholds (4), punch_intervals (8)
    p.byte(17);
    p.zeros(1 + 4 + 8);
    // '2': approach
    p.zeros(14 + 36);
    // '3': flight
    p.zeros(2 + 2 + 4 + 8);
    // '4': movement
    p.zeros(128 + 8 + 105);
    p.word(0);
    p.word(1);
    p.zeros(4 + 15 + 4800);
    // '5': contact prelude
    p.zeros(14 + 14 + 7);
    // '6': experience (3 offsets + 70 mappings + 48 factors + 34 words=68 bytes)
    p.zeros(3 + 70 + 48);
    p.zeros(68);
    // '7', '8': control movement + world step
    p.zeros(512 + 512 + 192);
    // '9': action_menu
    p.zeros(24 + 10 + 6 + 6);
    // 'A'..'F': area_defense_menu
    p.zeros(3 + 12 + 7);
    p.word(1);
    p.byte(0);
    p.zeros(2 + 1 + 1);
    // 'G', 'H': ai_area_choice
    p.vector(1);
    p.zeros(32);
    p.word(1);
    p.zeros(48);
    p.vector(1);
    p.word(1);
    p.repeat(8, 60);
    // 'I': area_attack6
    p.repeat(3, 1);
    p.byte(2);
    p.zeros(8);
    // 'J', 'K': area_comparison + area_prefix_elapsed
    p.zeros(7 + 5);
    for (unsigned i = 0; i < 10; ++i) {
        p.byte(17);
        p.byte(19);
    }
    p.zeros(4 + 7);
    // 'L', 'M': ai_field_choice
    p.zeros(768);
    p.word(1);
    p.zeros(48);
    p.zeros(118);
    // 'N', 'O': pass_flight_comparison + pass_race
    p.comparison();
    p.zeros(1024);
    // 'P': ai_keeper_choice (team_id=3, profile_rows=663, rows=132, special_options=236)
    p.byte(3);
    p.zeros(663 + 132 + 236);
    // 'Q': kickoff
    p.zeros(88);
    p.repeat(5, 1);
    // 'R', 'S', 'T': field AI gates + keeper menu
    p.zeros(118 + 118 + 6);
    // 'U': ai_pass_defense
    p.zeros(256);
    p.vector(117);
    p.word(1);
    p.zeros(48);
    // 'V', 'W': tackle_options + ordinary_pass_defender_comparison
    p.word(118);
    p.zeros(118);
    p.comparison();
    // 'X': block_options + ordinary_pass_block_comparison
    p.word(118);
    p.zeros(118);
    p.comparison();
    // 'Y', 'Z', 'a': first_match_lineup + 3 generic profile rows + intercept comparison
    p.repeat(11, 1);
    p.zeros(3);
    p.comparison();
    // 'b', 'c': ai_goal_area_choice + area_shot_keeper_comparison
    p.zeros(121);
    p.word(1);
    p.zeros(48);
    p.comparison();
    // 'd': area_shot_field_comparisons (2x7)
    p.comparison();
    p.comparison();
    // 'e', 'f': restart_formations + home keeper directions/icons
    for (unsigned row = 0; row < 8; ++row) {
        for (unsigned id = 0; id < 22; ++id) {
            p.byte(id == 0 || id == 11 ? 255 : 0);
        }
    }
    p.zeros(8 + 4 + 7);
    // 'g': one_two_flight_comparison
    p.comparison();
    // 'h': direct_keeper_challenge
    p.repeat(2, 23);
    p.zeros(8);
    for (unsigned i = 0; i < 2; ++i) {
        p.byte(17);
        p.zeros(2);
    }
    p.zeros(4);
    // 'i': area_attack5
    p.repeat(3, 1);
    p.byte(1);
    p.zeros(4);
    // 'j', 'k', 'l': goal_kick_formation + inner_distance_next + goal_area_keeper_cells
    for (unsigned id = 0; id < 22; ++id) {
        p.byte(id == 0 || id == 11 ? 255 : 0);
    }
    p.zeros(1 + 9);
    // 'm': field_encounter_comparison + flow + one_two_options (exact 186 bytes)
    for (unsigned index = 0; index < 16; ++index) {
        p.byte(static_cast<std::uint8_t>(index % 4 == 3 ? 0 : 31 + index));
        p.byte(static_cast<std::uint8_t>(index % 4 == 3 ? 0 : 71 + index));
    }
    for (unsigned index = 0; index < 16; ++index) {
        p.byte(static_cast<std::uint8_t>(index % 4 == 3 ? 0 : (index & 1 ? 127 : 128)));
    }
    for (unsigned defense = 0; defense < 3; ++defense) {
        p.byte(static_cast<std::uint8_t>(220 - defense));
        p.byte(static_cast<std::uint8_t>(120 - defense));
        p.byte(static_cast<std::uint8_t>(60 - defense));
        p.byte(0);
    }
    p.repeat(4, 9);
    p.repeat(4, 2);
    p.repeat(118, 1);
    // 'n': boundary_restart
    p.repeat(4, 1);
    p.repeat(40, 1);
    p.byte(0x20); // taker = (0x20>>4)+10 = 12, bit 0 == 0
    p.byte(0);    // corner_action_row
    p.byte(0);    // corner_recipient_row
    p.repeat(4, 0x11);
    // 'o': boundary_foul_regions (5 zero lengths)
    p.zeros(5);
    // 'p': goal_foul
    for (unsigned row = 0; row < 2; ++row) {
        p.byte(100);
        p.byte(50);
        p.byte(0);
    }
    for (unsigned row = 0; row < 3; ++row) {
        p.byte(1);
        p.byte(2);
        p.byte(3);
    }
    p.zeros(12); // 3 attack moves
    p.repeat(3, 23);
    p.zeros(12); // 3 keeper moves
    p.byte(17);
    p.byte(19);
    // 'q': boundary_foul_wall + goal_foul_menu
    p.byte(17);
    p.byte(19);
    p.byte(200);
    p.byte(120);
    p.byte(60);
    p.byte(0);
    p.zeros(2);
    // 'r': special_move_content
    p.byte(0); p.byte(0); p.byte(1); // mode_equal_value, pair_home_type, nonzero flag449_mask
    p.byte(0); p.byte(0); p.byte(1); // excluded_route, minimum_story, nonzero flag448_mask
    p.byte(0); p.byte(1); p.byte(2); p.byte(3); // attack_slots 0..3
    p.byte(4); p.byte(5); p.byte(6); // field_defense_slots 4..6
    p.byte(0); p.byte(0); // non_ground_allowed_slots_mask, scalar_keeper_action
    p.byte(0); p.byte(0); // home_keeper action, raw_subtype
    p.zeros(118); // home_keeper.eligible
    for (unsigned type = 0; type < 118; ++type) {
        p.byte(0); // SpecialMoveFirstSlotKind::empty
        p.byte(0); // keeper_subtype
        p.zeros(7); // 7 empty rule lists
    }
    // 's': home_area_defense_profile_rows
    p.zeros(120);
    // 't': capture_clearance (8 destinations of 2 bytes + distance_adjustment)
    p.repeat(16, 80);
    p.byte(4);
    // 'u': stunned_keeper_thresholds
    p.byte(120);
    p.byte(0);
    // 'v': classic_progression_content (64 strictly increasing words starting at 0, 3x10 zeros, 34 zeros)
    for (std::uint16_t lvl = 0; lvl < 64; ++lvl) {
        p.word(static_cast<std::uint16_t>(lvl * 10u));
    }
    p.zeros(30 + 34);
    // 'w': classic_fixture_catalog + classic_result_routes + classic_fixture_restart_rows
    for (std::size_t i = 0; i < 46; ++i) {
        if (i == 11 || i == 23 || i == 45) {
            p.byte(0);
        } else {
            p.byte(1);
        }
    }
    p.byte(1);  // count = 1 stage
    p.byte(0);  // stage = 0
    p.byte(10); // length = 10
    p.zeros(6);
    p.byte(0x20); // corner_team_flags (bit 0 == 0, taker = 12)
    p.byte(0);    // corner_action_row = 0
    p.byte(0);    // corner_recipient_row = 0
    p.byte(15);   // terminator
    p.zeros(34 + 34); // ClassicOriginalResultRoutes
    p.repeat(32 * 4, 0x11); // action_rows
    p.repeat(48 * 8, 60);   // recipient_rows (agrees with H's row 0 = all 60)
    // 'x': initial_area_actions (must match field_comparison.attack_groups and field_encounter_flow.empty_elapsed)
    p.zeros(5);
    p.byte(0);
    p.repeat(4, 2);
    p.byte(2);
    p.byte(2);
    return p.bytes;
}

std::string build_synthetic_pack(std::uint8_t version_char, bool include_script_suffix = true) {
    auto bytes = build_synthetic_prefix_through_x(version_char);
    PackBuilder p;
    if (version_char >= 'y') {
        p.byte(10); p.byte(11);                 // human_keeper_menu_headers
        p.byte(17); p.byte(2); p.byte(1);       // dribble comparison 0 (table 4)
        p.byte(19); p.byte(3); p.byte(1);       // dribble comparison 1 (table 5)
    }
    if (version_char >= 'z') {
        p.byte(5); p.byte(6); p.byte(255); p.byte(255); // human_keeper_directions
        p.byte(180); p.byte(90); p.byte(0);             // dribble_result_thresholds
    }
    if (version_char >= '{' && include_script_suffix) {
        for (const auto& row : sample_shot_script_table()) {
            for (const auto v : row) {
                p.byte(v);
            }
        }
    }
    if (version_char >= '|') {
        p.zeros(83 + 83 + 83); // extended generic AI rows 121..203 (pass_def, goal_area, home_area_def)
        for (unsigned row = 0; row < 2; ++row) {
            for (unsigned id = 0; id < 22; ++id) {
                p.byte(id == 0 || id == 11 ? 255 : 0);
            }
        }
        p.byte(228);
        p.byte(239);
    }
    bytes += p.bytes;
    return bytes;
}

ShotContent load_from_bytes(const std::string& bytes) {
    std::istringstream stream(bytes, std::ios::binary);
    return load_shot_content(stream);
}

void version_progression_and_backward_compat() {
    const auto pack_y = load_from_bytes(build_synthetic_pack('y', false));
    require(pack_y.initial_area_actions.has_value(), "Version y lost initial_area_actions");
    require(pack_y.direct_keeper_flow.has_value(), "Version y missed direct_keeper_flow");
    require(!pack_y.direct_keeper_flow->human_keeper_directions.has_value(),
            "Version y falsely populated version z keeper directions");
    require(!pack_y.direct_keeper_flow->dribble_result_thresholds.has_value(),
            "Version y falsely populated version z dribble thresholds");
    require(!pack_y.direct_keeper_shot_script.has_value(),
            "Version y falsely populated version { direct_keeper_shot_script");

    const auto pack_z = load_from_bytes(build_synthetic_pack('z', false));
    require(pack_z.direct_keeper_flow.has_value(), "Version z missed direct_keeper_flow");
    require(pack_z.direct_keeper_flow->human_keeper_directions == std::array<std::uint8_t, 4>{5, 6, 255, 255},
            "Version z keeper directions mismatch");
    require(pack_z.direct_keeper_flow->dribble_result_thresholds == std::array<std::uint8_t, 3>{180, 90, 0},
            "Version z dribble result thresholds mismatch");
    require(!pack_z.direct_keeper_shot_script.has_value(),
            "Version z falsely populated version { direct_keeper_shot_script");

    const auto pack_curly = load_from_bytes(build_synthetic_pack('{', true));
    require(pack_curly.direct_keeper_flow.has_value(), "Version { missed direct_keeper_flow");
    require(pack_curly.direct_keeper_flow->human_keeper_directions == pack_z.direct_keeper_flow->human_keeper_directions,
            "Version { corrupted direct_keeper_flow directions");
    require(pack_curly.direct_keeper_shot_script.has_value(),
            "Version { did not load direct_keeper_shot_script");
    require(*pack_curly.direct_keeper_shot_script == sample_shot_script_table(),
            "Version { failed to preserve 7x5 table or nonmonotone interior 255 sentinel");
    require(pack_curly.ai_pass_defense->profile_rows.size() == 120 &&
            pack_curly.ai_goal_area_choice->profile_rows.size() == 121 &&
            pack_curly.home_area_defense_profile_rows->size() == 120,
            "Version { altered legacy generic AI profile table sizes");

    const auto pack_pipe = load_from_bytes(build_synthetic_pack('|', true));
    require(pack_pipe.direct_keeper_shot_script == pack_curly.direct_keeper_shot_script,
            "Version | altered direct_keeper_shot_script");
    require(pack_pipe.ai_pass_defense->profile_rows.size() == 203 &&
            pack_pipe.ai_goal_area_choice->profile_rows.size() == 204 &&
            pack_pipe.home_area_defense_profile_rows->size() == 203 &&
            pack_pipe.restart_formations->extended_corner_cells.has_value() &&
            pack_pipe.restart_formations->extended_corner_taker_cells == std::array<std::uint8_t, 2>{228, 239},
            "Version | did not extend generic AI profile tables and extended corner formations 8..9");
}

void version_and_malformed_suffix_rejections() {
    const auto valid_y = build_synthetic_pack('y', false);
    const auto valid_z = build_synthetic_pack('z', false);
    const auto valid_curly = build_synthetic_pack('{', true);

    // Unsupported version tags
    for (const char bad_ver : {'}', '0', '[', '`'}) {
        auto mutated = valid_curly;
        mutated[7] = bad_ver;
        rejects([&] { (void)load_from_bytes(mutated); }, "Unsupported pack version was accepted");
    }

    // Version '|' truncated or out-of-bounds generic AI suffix
    {
        auto truncated_pipe = valid_curly;
        truncated_pipe[7] = '|';
        rejects([&] { (void)load_from_bytes(truncated_pipe); }, "Truncated version | was accepted");
        auto oob_pipe = build_synthetic_pack('|', true);
        oob_pipe[oob_pipe.size() - 47] = 99; // out-of-bounds home-area generic AI row
        rejects([&] { (void)load_from_bytes(oob_pipe); }, "Out-of-bounds version | generic AI row was accepted");
        auto bad_taker_pipe = build_synthetic_pack('|', true);
        bad_taker_pipe.back() = static_cast<char>(240); // out-of-bounds extended corner taker cell
        rejects([&] { (void)load_from_bytes(bad_taker_pipe); }, "Invalid version | extended corner taker was accepted");
    }

    // Version 'y' with version 'z' trailing flow bytes
    {
        auto mismatch = valid_z;
        mismatch[7] = 'y';
        rejects([&] { (void)load_from_bytes(mismatch); }, "Version y with z suffix was accepted");
    }

    // Version 'z' with version '{' 35-byte script suffix
    {
        auto mismatch = valid_curly;
        mismatch[7] = 'z';
        rejects([&] { (void)load_from_bytes(mismatch); }, "Version z with { script suffix was accepted");
    }

    // All 1..35 byte truncations of version '{'
    for (std::size_t cut = 1; cut <= 35; ++cut) {
        rejects([&] { (void)load_from_bytes(valid_curly.substr(0, valid_curly.size() - cut)); },
                "Truncated version { pack was accepted");
    }

    // Trailing extra byte after '{'
    rejects([&] { (void)load_from_bytes(valid_curly + '\x00'); },
            "Version { pack with trailing byte was accepted");

    // Nonzero row[4] terminator in each of the 7 script rows
    const std::size_t suffix_offset = valid_curly.size() - 35u;
    for (std::size_t row = 0; row < 7u; ++row) {
        auto bad_row = valid_curly;
        bad_row[suffix_offset + row * 5u + 4u] = 1;
        rejects([&] { (void)load_from_bytes(bad_row); },
                "Nonzero row[4] terminator in direct_keeper_shot_script was accepted");
    }
    require(valid_y.size() + 7u == valid_z.size() && valid_z.size() + 35u == valid_curly.size(),
            "Unexpected byte size progression across y -> z -> {");
}

PhaseSessionState base_direct_state(FieldSessionPhase phase, std::uint8_t side, std::uint8_t owner) {
    PhaseSessionState s{};
    s.phase = phase;
    auto& f = s.current.field;
    f.side = side;
    f.ball_owner = owner;
    f.ball_x = static_cast<std::uint8_t>(side == 0 ? 200u : 56u);
    f.ball_y = 128;
    f.ball_cell = field_cell_at(f.ball_x, f.ball_y);
    f.selected_defenders = 1;
    f.random_first = 37;
    f.random_second = 0;
    for (std::uint8_t id = 0; id < 22; ++id) {
        f.roster[id] = {1, 1, 500};
        if (id == 0 || id == 11) {
            f.keepers[id == 0 ? 0 : 1] = {40, 80, 20, 0};
        } else {
            f.motion[field_motion_index(id)] = {
                static_cast<std::uint16_t>(120u << 8u), static_cast<std::uint16_t>(100u << 8u), 0, 0};
        }
    }
    const auto keeper = static_cast<std::uint8_t>(side ^ 11u);
    if (phase != FieldSessionPhase::direct_keeper_result_pending) {
        f.keepers[keeper / 11u].stun = 6;
    }

    s.experience = ExperienceState{0, 0, {}};
    s.score = MatchScoreContext{1, 2, 0};
    s.recovery = RecoveryContext{keeper, 0, 0, 1, 0, 0};
    s.control = ControlContext{0, 0, static_cast<std::uint8_t>(side ? 1 : 0), 0, 0, 0, 0};
    s.scheduling = SchedulingContext{0, 0, 0, {keeper, 0, 0, 0, 0}};
    s.action = ActionContext{0, 3, 128, 0, 0, 0, 0, 200};
    s.keeper_menu_action = std::uint8_t{5};
    s.physical_ball_distance62b = std::uint8_t{12};
    s.special_move_context = SpecialMoveSessionContext{};
    s.special_move_context->story_stage2b = std::uint8_t{3};
    s.special_move_context->defense_effect445 = std::uint8_t{0};
    s.special_move_context->defense_subtype43e = std::uint8_t{0};
    s.special_move_context->move_cost43f = std::uint16_t{0};
    s.special_move_context->prepared_strength32 = std::uint16_t{180};
    s.lifecycle = ClassicMatchLifecycleContext{
        ClassicMatchLifecycleStage::timed_match, std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{3}, {}};
    if (side == 0) {
        s.human_defense_choices = HumanDefenseChoices{{5, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    }
    s.area_contact = AreaContactContext{0, 5, 0, 0, 180, 0, 80, 20, 40, 0, false};
    return s;
}

void loaded_curly_pack_drives_direct_result_pipeline() {
    auto content = load_from_bytes(build_synthetic_pack('{', true));
    // Assign distinct stage 0 reward factor so XP gain on goal is directly observable.
    content.experience->reward_factors[0] = 64;
    content.experience->stage_bases[0] = 64;

    // 1. acknowledge_classic_direct_keeper_result (614 -> stunned_keeper_decided)
    {
        auto entry = base_direct_state(FieldSessionPhase::direct_keeper_result_pending, 0, 10);
        entry.area_contact->strength = 120;
        entry.area_contact->loss = 30;
        entry.area_contact->score = 120; // >= threshold[0] -> result=0 (goal classification after script 10)
        entry.area_sequence_result = 0;
        entry.area_contact->result = 0;
        validate_saved_classic_direct_keeper(entry);

        ClassicDirectKeeperResultObservation obs{};
        obs.presentation = FieldEncounterPresentation{64, 9, std::nullopt, std::nullopt, std::nullopt};
        obs.post_script_random = std::array<std::uint8_t, 2>{77, 88};
        const auto adv = acknowledge_classic_direct_keeper_result(entry, content, obs);
        require(adv.state.phase == FieldSessionPhase::stunned_keeper_decided,
                "Expected script10 result0 shot to enter stunned_keeper_decided");
        require(adv.state.current.field.keepers[1].stun == 6,
                "Expected defending keeper stun to be set to 6");
    }

    // 2. acknowledge_classic_direct_keeper_shot_finish across callback ops 0..4 with loaded table
    // Table row 1 = {210, 255, 80, 40, 0} -> attack_subtype=1 picks row 1!
    // Callback checks: ratio < threshold:
    //   210..255 -> op 0 (goal), 80..209 -> op 1 (ballXY reset), 40..79 -> op 2,
    //   0..39 -> op 3 (nearest partner/defender) when random_second == 254 (high score -> low bucket? wait let's check!)
    {
        auto s = base_direct_state(FieldSessionPhase::stunned_keeper_decided, 0, 10);
        s.recovery->attack_subtype = 1;
        s.recovery->x_jitter_control = 40; // updates move_flags from 0 -> 1 in update_shot_callback_flags
        s.area_sequence_result = 0;

        ClassicDirectKeeperResultObservation obs{};
        obs.presentation = FieldEncounterPresentation{0, 12, std::nullopt, std::nullopt, std::nullopt};
        obs.post_script_random = std::array<std::uint8_t, 2>{11, 22};

        // Case op == 0 (goal celebration): random_second=210 >= row[0]=210 -> idx 0 (op=0)
        obs.shot_script = ClassicDirectKeeperShotScriptObservation{std::uint8_t{40}, std::uint8_t{210}};
        const auto goal_adv = acknowledge_classic_direct_keeper_shot_finish(s, content, obs);
        require(goal_adv.state.phase == FieldSessionPhase::goal_celebration_pending,
                "Row1 bucket 0 did not score goal");
        require(goal_adv.state.action->move_flags == 1,
                "Expected x_jitter_control >= 32 to increment move_flags");
        require(goal_adv.state.score->left_goals == 2,
                "Expected goal outcome to increment left_goals");
        require(goal_adv.state.experience->totals[0] == 16,
                "Expected goal outcome XP calculation (base 16 * factor 64 >> 6 == 16)");

        // Case op == 2 (skips 210 & interior 255 sentinel, stops at >= 80 -> idx 2 -> op=2)
        obs.shot_script = ClassicDirectKeeperShotScriptObservation{std::uint8_t{40}, std::uint8_t{100}};
        const auto op2_adv = acknowledge_classic_direct_keeper_shot_finish(s, content, obs);
        require(op2_adv.state.phase == FieldSessionPhase::direct_keeper_recovery_pending,
                "Row1 bucket 2 (after interior 255) did not enter direct_keeper_recovery_pending");
        require(op2_adv.state.area_defender_cursor == 0,
                "Op 2 should preserve area_defender_cursor == 0");

        // Case op == 3 (idx 3: >= 40 -> new scorer & defending opposing_player, attack_subtype=2, goal)
        obs.shot_script = ClassicDirectKeeperShotScriptObservation{std::uint8_t{40}, std::uint8_t{50}};
        const auto op3_adv = acknowledge_classic_direct_keeper_shot_finish(s, content, obs);
        require(op3_adv.state.phase == FieldSessionPhase::goal_celebration_pending &&
                    op3_adv.state.recovery->attack_subtype == 2 &&
                    op3_adv.state.recovery->opposing_player >= 12 &&
                    op3_adv.state.current.field.ball_owner != 10,
                "Op 3 did not transfer scorer/defender before goal outcome");

        // Case op == 4 (idx 4: >= 0 -> defending opposing_player only, goal)
        obs.shot_script = ClassicDirectKeeperShotScriptObservation{std::uint8_t{40}, std::uint8_t{10}};
        const auto op4_adv = acknowledge_classic_direct_keeper_shot_finish(s, content, obs);
        require(op4_adv.state.phase == FieldSessionPhase::goal_celebration_pending &&
                    op4_adv.state.recovery->opposing_player >= 12 &&
                    op4_adv.state.current.field.ball_owner == 10 &&
                    op4_adv.state.recovery->attack_subtype == 1,
                "Op 4 did not preserve scorer and attack_subtype");

        // Case row 0 = [200, 150, 100, 50, 0], attack_subtype=0, random=160 -> idx 1 (op=1, 1A:862A..863F)!
        auto s_op1 = base_direct_state(FieldSessionPhase::stunned_keeper_decided, 0, 10);
        s_op1.recovery->attack_subtype = 0;
        s_op1.recovery->x_jitter_control = 0;
        s_op1.area_sequence_result = 0;
        obs.shot_script = ClassicDirectKeeperShotScriptObservation{std::uint8_t{0}, std::uint8_t{160}};
        const auto op1_adv = acknowledge_classic_direct_keeper_shot_finish(s_op1, content, obs);
        require(op1_adv.state.phase == FieldSessionPhase::direct_keeper_recovery_pending,
                "Op 1 did not enter direct_keeper_recovery_pending");
        require(op1_adv.state.area_defender_cursor == 1,
                "Op 1 did not increment area_defender_cursor");
        require(op1_adv.state.current.field.ball_x == 176 && op1_adv.state.current.field.ball_y == 128,
                "Op 1 missed 1A:862A..863F goal-area edge ball XY reset");
    }

    // 3. acknowledge_classic_direct_keeper_dribble_finish
    {
        auto drib = base_direct_state(FieldSessionPhase::direct_keeper_dribble_result_pending, 11, 20);
        drib.area_sequence_result = 2;
        ClassicDirectKeeperResultObservation obs{};
        obs.presentation = FieldEncounterPresentation{64, 4, std::nullopt, std::nullopt, std::nullopt};
        obs.post_script_random = std::array<std::uint8_t, 2>{99, 101};
        const auto drib_adv = acknowledge_classic_direct_keeper_dribble_finish(drib, content, obs);
        require(drib_adv.state.phase == FieldSessionPhase::direct_keeper_recovery_pending,
                "Dribble finish result 2 did not enter direct_keeper_recovery_pending");
    }

    // 4. prepare_session_keeper_outlet + CMJSESSION round-trip
    {
        auto poss = base_direct_state(FieldSessionPhase::keeper_possession, 11, 11);
        poss.current.field.side = 0; // flipped side on direct keeper_possession (side_before_flip=11)
        poss.current.field.ball_owner = 0;
        poss.recovery->opposing_player = 0;
        poss.scheduling->selected_ids[0] = 0;
        poss.area_sequence_result = 3;
        poss.area_contact->result = 3;
        poss.area_contact->cursor = 0;
        poss.human_defense_choices.reset();
        validate_classic_direct_keeper_result(poss);

        rejects([&] { (void)prepare_session_keeper_outlet(poss, std::nullopt); },
                "Missing keeper_y must be rejected atomically");

        const auto outlet = prepare_session_keeper_outlet(poss, std::uint8_t{108});
        require(outlet.state.phase == FieldSessionPhase::keeper_outlet_pending,
                "prepare_session_keeper_outlet did not reach keeper_outlet_pending");
        require(outlet.state.current.field.ball_y == 108,
                "prepare_session_keeper_outlet did not apply captured_keeper_y");

        std::ostringstream out(std::ios::out | std::ios::binary);
        write_phase_session(out, outlet.state);
        std::istringstream in(out.str(), std::ios::in | std::ios::binary);
        const auto round_tripped = load_phase_session(in);
        validate_classic_direct_keeper_result(round_tripped);
        require(round_tripped.phase == FieldSessionPhase::keeper_outlet_pending &&
                    round_tripped.current.field.ball_y == 108,
                "CMJSESSION round-trip changed direct outlet pending state");
    }
}
} // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"version_progression_and_backward_compat", version_progression_and_backward_compat},
        {"version_and_malformed_suffix_rejections", version_and_malformed_suffix_rejections},
        {"loaded_curly_pack_drives_direct_result_pipeline", loaded_curly_pack_drives_direct_result_pipeline},
    };
    unsigned failed = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "PASS " << test.first << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.first << ": " << e.what() << '\n';
        }
    }
    return failed ? 1 : 0;
}
