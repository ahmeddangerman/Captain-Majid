#include "captain/classic_campaign.hpp"

#include <stdexcept>
#include <utility>

namespace captain {
namespace {

constexpr std::array<std::uint8_t, 8> kCampaignMagic{'C', 'M', 'J', 'C', 'A', 'M', 'P', '1'};
constexpr std::uint8_t kCampaignFormatVersion = 1u;
constexpr std::size_t kSerializedCampaignBytes = 8u + 1u + 1u + 1u + 2u + 2u + 35u + (3u * 11u * 2u); // 116 bytes

void write_u16_le(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

std::uint16_t read_u16_le(const std::vector<std::uint8_t>& in, std::size_t offset) {
    return static_cast<std::uint16_t>(
        unsigned(in[offset]) | (unsigned(in[offset + 1u]) << 8u));
}

} // namespace

std::uint16_t classic_regulation_half_clock(std::uint8_t opponent_team) noexcept {
    if (opponent_team == 14u || opponent_team == 18u || opponent_team >= 26u) {
        return 210u;
    }
    return 180u;
}

std::uint8_t default_classic_campaign_for_stage(std::uint8_t stage) {
    if (stage >= 34u) {
        throw std::invalid_argument("Classic campaign stage must be in 0..33");
    }
    if (stage <= 5u) return 0u;
    if (stage <= 12u) return 1u;
    return 2u;
}

void validate_classic_campaign_state(const ClassicCampaignState& state, std::uint8_t total_stages) {
    if (total_stages == 0u || total_stages > 34u) {
        throw std::invalid_argument("Classic total_stages must be in 1..34");
    }
    if (state.current_stage >= total_stages) {
        throw std::invalid_argument("Classic current_stage outside campaign stage count");
    }
    if (state.player_levels[0] != 0u) {
        throw std::invalid_argument("Unused player_type 0 level slot must remain 0");
    }
    for (std::size_t t = 1u; t < state.player_levels.size(); ++t) {
        if (state.player_levels[t] > 127u) {
            throw std::invalid_argument("Classic campaign player level exceeds 7-bit range (0..127)");
        }
    }
}

ClassicMatchFixtureSpec build_classic_campaign_fixture(
    const ClassicCampaignState& state,
    const ClassicStageDefinition& stage_def,
    std::uint8_t opening_kickoff_side) {
    validate_classic_campaign_state(state);
    if (stage_def.stage != state.current_stage) {
        throw std::invalid_argument("Stage definition does not match active campaign current_stage");
    }
    if (stage_def.campaign >= 3u) {
        throw std::invalid_argument("Stage campaign act must be in 0..2");
    }
    if (opening_kickoff_side != 0u && opening_kickoff_side != 11u) {
        throw std::invalid_argument("Opening kickoff side must be 0 or 11");
    }

    ClassicMatchFixtureSpec spec{};
    for (std::size_t slot = 0; slot < 11u; ++slot) {
        const std::uint8_t type = stage_def.default_home_types[slot];
        if (type == 0u || type >= 35u) {
            throw std::invalid_argument("Home campaign lineup requires named player types 1..34");
        }
        spec.home_lineup[slot] = {type, state.player_levels[type], std::nullopt};
    }
    spec.away_lineup = stage_def.away_lineup;
    spec.home_shape = stage_def.default_home_shape;
    spec.away_shape = stage_def.away_shape;
    spec.campaign = stage_def.campaign;
    spec.opponent_stage = stage_def.stage;
    spec.half_clock = classic_regulation_half_clock(stage_def.opponent_team);
    spec.initial_kickoff_side = opening_kickoff_side;
    spec.prior_experience_totals = state.campaign_xp[stage_def.campaign];
    return spec;
}

ClassicCampaignAdvanceResult apply_classic_campaign_match_outcome(
    const ClassicCampaignState& state,
    const FieldRoster& final_roster,
    const ExperienceState& final_experience,
    ClassicResultRoute result_route,
    const ExperienceContent& xp_content,
    const ClassicLevelCurve& level_curve,
    std::uint8_t total_stages,
    bool clear_slot10_display_alias) {
    validate_classic_campaign_state(state, total_stages);
    if (state.completed) {
        throw std::invalid_argument("Cannot apply match outcome to an already completed campaign");
    }
    validate_experience_state(final_experience);
    if (final_experience.opponent_stage != state.current_stage) {
        throw std::invalid_argument("Final match experience stage disagrees with campaign current_stage");
    }
    if (static_cast<unsigned>(result_route) > static_cast<unsigned>(ClassicResultRoute::advance_after_draw)) {
        throw std::invalid_argument("Unsupported ClassicResultRoute");
    }

    ExperienceState cleaned_xp = final_experience;
    if (clear_slot10_display_alias && cleaned_xp.totals[10] == 256u) {
        // Strip $0469 = 1 match-display flag alias when slot 10 holds only the display marker.
        cleaned_xp.totals[10] = 0u;
    }

    // Seed roster levels from persistent campaign levels where higher, then compute XP level-ups.
    FieldRoster synced_roster = final_roster;
    for (std::uint8_t id = 0; id < 11u; ++id) {
        const std::uint8_t type = synced_roster[id].type;
        if (type >= 1u && type < 35u && state.player_levels[type] > synced_roster[id].level) {
            synced_roster[id].level = state.player_levels[type];
        }
    }

    const auto progression = apply_classic_post_match_levels(
        synced_roster, cleaned_xp, xp_content, level_curve);

    ClassicCampaignAdvanceResult result{};
    result.state = state;
    result.level_ups = progression.level_ups;
    result.state.campaign_xp[cleaned_xp.campaign] = cleaned_xp.totals;
    for (std::uint8_t id = 0; id < 11u; ++id) {
        const std::uint8_t type = progression.roster[id].type;
        if (type >= 1u && type < 35u && progression.roster[id].level > result.state.player_levels[type]) {
            result.state.player_levels[type] = progression.roster[id].level;
        }
    }

    if (result.state.total_matches_played < 65535u) {
        ++result.state.total_matches_played;
    }

    const bool advances =
        (result_route == ClassicResultRoute::home_win_scene ||
         result_route == ClassicResultRoute::advance_after_draw);
    if (advances) {
        if (static_cast<unsigned>(result.state.current_stage) + 1u >= total_stages) {
            result.state.completed = true;
            result.campaign_finished = true;
        } else {
            ++result.state.current_stage;
            result.stage_advanced = true;
        }
    } else {
        if (result.state.retries < 65535u) {
            ++result.state.retries;
        }
    }

    validate_classic_campaign_state(result.state, total_stages);
    return result;
}

std::vector<std::uint8_t> serialize_classic_campaign(const ClassicCampaignState& state) {
    validate_classic_campaign_state(state);
    std::vector<std::uint8_t> out;
    out.reserve(kSerializedCampaignBytes);
    out.insert(out.end(), kCampaignMagic.begin(), kCampaignMagic.end());
    out.push_back(kCampaignFormatVersion);
    out.push_back(state.current_stage);
    out.push_back(state.completed ? 1u : 0u);
    write_u16_le(out, state.total_matches_played);
    write_u16_le(out, state.retries);
    out.insert(out.end(), state.player_levels.begin(), state.player_levels.end());
    for (const auto& act_xp : state.campaign_xp) {
        for (const auto val : act_xp) {
            write_u16_le(out, val);
        }
    }
    return out;
}

ClassicCampaignState deserialize_classic_campaign(const std::vector<std::uint8_t>& bytes, std::uint8_t total_stages) {
    if (bytes.size() != kSerializedCampaignBytes) {
        throw std::invalid_argument("Invalid Classic campaign save byte length");
    }
    for (std::size_t i = 0; i < kCampaignMagic.size(); ++i) {
        if (bytes[i] != kCampaignMagic[i]) {
            throw std::invalid_argument("Invalid Classic campaign save magic header");
        }
    }
    if (bytes[8] != kCampaignFormatVersion) {
        throw std::invalid_argument("Unsupported Classic campaign save version");
    }
    if (bytes[10] > 1u) {
        throw std::invalid_argument("Invalid Classic campaign completion flag");
    }

    ClassicCampaignState state{};
    state.current_stage = bytes[9];
    state.completed = (bytes[10] == 1u);
    state.total_matches_played = read_u16_le(bytes, 11u);
    state.retries = read_u16_le(bytes, 13u);
    for (std::size_t i = 0; i < state.player_levels.size(); ++i) {
        state.player_levels[i] = bytes[15u + i];
    }
    std::size_t offset = 50u;
    for (auto& act_xp : state.campaign_xp) {
        for (auto& slot : act_xp) {
            slot = read_u16_le(bytes, offset);
            offset += 2u;
        }
    }
    validate_classic_campaign_state(state, total_stages);
    return state;
}

ClassicOriginalPasswordEncodeInput make_classic_original_password_input(
    const ClassicCampaignState& state,
    const ClassicProgressionContent& progression,
    std::uint8_t mode446,
    std::uint8_t misugi44d,
    std::optional<std::array<std::uint8_t, 2>> entropy_e1_e2) {
    validate_classic_campaign_state(state);
    if (state.completed) {
        throw std::invalid_argument("Completed Classic campaign cannot produce an active original password");
    }
    validate_classic_progression_content(progression);
    const std::uint8_t act = progression.campaign_by_stage[state.current_stage];
    ClassicOriginalPasswordEncodeInput out{};
    for (std::size_t slot = 0; slot < out.experience.size(); ++slot) {
        out.experience[slot] = state.campaign_xp[act][slot];
    }
    out.stage26 = state.current_stage;
    out.mode446 = mode446;
    out.flags448 = static_cast<std::uint8_t>(state.retries & 1u);
    out.misugi44d = misugi44d;
    out.entropy_e1_e2 = entropy_e1_e2;
    return out;
}

ClassicOriginalPasswordEncodeInput make_classic_original_password_input(
    const ClassicOriginalCampaignContinueState& state,
    const ClassicProgressionContent& progression,
    std::optional<std::array<std::uint8_t, 2>> entropy_e1_e2) {
    validate_classic_campaign_state(state.campaign);
    if (state.campaign.completed) {
        throw std::invalid_argument("Completed Classic campaign cannot produce an active original password");
    }
    validate_classic_progression_content(progression);
    if (state.campaign_act != progression.campaign_by_stage[state.campaign.current_stage]) {
        throw std::invalid_argument("Continue state campaign act disagrees with ClassicProgressionContent");
    }
    if (state.flags448 > 1u) {
        throw std::invalid_argument("Continue state flags448 must be 1-bit losses parity (0 or 1)");
    }
    if ((state.campaign.retries & 1u) != state.flags448) {
        throw std::invalid_argument("Continue state flags448 disagrees with campaign retries parity");
    }
    return make_classic_original_password_input(
        state.campaign, progression, state.mode446, state.misugi44d, entropy_e1_e2);
}

ClassicOriginalPasswordSymbols encode_classic_campaign_original_password(
    const ClassicCampaignState& state,
    const ClassicProgressionContent& progression,
    const ClassicOriginalPasswordContent& password_content,
    std::array<std::uint8_t, 2> entropy_e1_e2,
    std::uint8_t mode446,
    std::uint8_t misugi44d) {
    const auto input = make_classic_original_password_input(
        state, progression, mode446, misugi44d, entropy_e1_e2);
    return encode_classic_original_password(input, password_content);
}

ClassicOriginalPasswordSymbols encode_classic_campaign_original_password(
    const ClassicOriginalCampaignContinueState& state,
    const ClassicProgressionContent& progression,
    const ClassicOriginalPasswordContent& password_content,
    std::array<std::uint8_t, 2> entropy_e1_e2) {
    const auto input = make_classic_original_password_input(
        state, progression, entropy_e1_e2);
    return encode_classic_original_password(input, password_content);
}

ClassicOriginalCampaignContinueState restore_classic_campaign_from_original_password(
    const ClassicOriginalPasswordDecoded& decoded,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog) {
    if (decoded.stage26 >= 34u) {
        throw std::invalid_argument("Decoded original password stage outside Classic campaign 0..33");
    }
    validate_classic_progression_content(progression);
    validate_classic_fixture_catalog(fixture_catalog);

    const std::uint8_t act = progression.campaign_by_stage[decoded.stage26];
    const auto home_types = setup_classic_fixture_home_types(
        ClassicFixtureHomeTypes{}, decoded.stage26, std::nullopt, fixture_catalog, true);

    ClassicOriginalLevelPlayers players{};
    for (std::size_t i = 0; i < 11u; ++i) {
        players[i] = {home_types.main_types[i], 0u};
    }
    const unsigned active_count = decoded.stage26 < 16u ? 11u : 21u;
    if (decoded.stage26 >= 16u) {
        for (std::size_t i = 0; i < 10u; ++i) {
            players[11u + i] = {home_types.reserve_types[i], 0u};
        }
    }

    for (unsigned i = 0; i < active_count; ++i) {
        const unsigned mapping_index =
            unsigned(players[i].type) + unsigned(xp_content.campaign_offsets[act]);
        if (mapping_index >= xp_content.player_mappings.size()) {
            throw std::invalid_argument("Original continue experience mapping exceeds provider table");
        }
        const unsigned slot = xp_content.player_mappings[mapping_index] & 15u;
        if (slot >= 10u) {
            throw std::invalid_argument("Original continue XP source must reference password slots 0..9");
        }
    }

    ExperienceState xp{};
    xp.campaign = act;
    xp.opponent_stage = decoded.stage26;
    for (std::size_t slot = 0; slot < 10u; ++slot) {
        xp.totals[slot] = decoded.experience[slot];
    }

    const auto progressed = apply_classic_original_roster_levels(
        players, xp, xp_content, progression.levels, std::nullopt);

    ClassicOriginalCampaignContinueState out{};
    out.campaign_act = act;
    out.opponent_team = static_cast<std::uint8_t>(decoded.stage26 + 3u);
    out.home_formation = home_types.formation;
    out.mode446 = decoded.mode446;
    out.flags448 = static_cast<std::uint8_t>(decoded.flags448 & 1u);
    out.misugi44d = static_cast<std::uint8_t>(decoded.misugi44d & 1u);

    out.campaign.current_stage = decoded.stage26;
    out.campaign.completed = false;
    out.campaign.total_matches_played = 0u;
    out.campaign.retries = out.flags448;
    for (std::size_t slot = 0; slot < 10u; ++slot) {
        out.campaign.campaign_xp[act][slot] = decoded.experience[slot];
    }
    for (std::size_t i = 0; i < 11u; ++i) {
        out.home_players[i] = progressed.players[i];
        out.campaign.player_levels[progressed.players[i].type] = progressed.players[i].level;
    }
    if (decoded.stage26 >= 16u) {
        for (std::size_t i = 0; i < 10u; ++i) {
            out.reserve_players[i] = progressed.players[11u + i];
            out.campaign.player_levels[progressed.players[11u + i].type] =
                progressed.players[11u + i].level;
        }
    }

    validate_classic_campaign_state(out.campaign);
    return out;
}

bool apply_classic_original_password(
    ClassicOriginalCampaignContinueState& state,
    const std::vector<std::uint8_t>& symbols,
    const ClassicOriginalPasswordContent& password_content,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog) {
    const auto decoded = decode_classic_original_password(symbols, password_content);
    if (!decoded) {
        return false;
    }
    auto restored = restore_classic_campaign_from_original_password(
        *decoded, progression, xp_content, fixture_catalog);
    state = std::move(restored);
    return true;
}

bool apply_classic_original_password(
    ClassicOriginalCampaignContinueState& state,
    const ClassicOriginalPasswordSymbols& symbols,
    const ClassicOriginalPasswordContent& password_content,
    const ClassicProgressionContent& progression,
    const ExperienceContent& xp_content,
    const ClassicFixtureCatalog& fixture_catalog) {
    return apply_classic_original_password(
        state,
        std::vector<std::uint8_t>(symbols.begin(), symbols.end()),
        password_content,
        progression,
        xp_content,
        fixture_catalog);
}

} // namespace captain
