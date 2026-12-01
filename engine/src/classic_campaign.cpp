#include "captain/classic_campaign.hpp"

#include <stdexcept>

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

} // namespace captain
