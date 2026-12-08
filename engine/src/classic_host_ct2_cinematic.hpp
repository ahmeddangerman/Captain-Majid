#pragma once

#include "captain/chr_tile.hpp"
#include "captain/classic_agy_sprite_pack.hpp"
#include "captain/classic_chr_catalog.hpp"
#include "captain/classic_localization.hpp"
#include "captain/classic_pc_first_run_config.hpp"
#include "captain/match_client.hpp"
#include "captain/match_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain {

enum class ClassicCt2SceneKind : std::uint8_t {
    none = 0u,
    dribble = 1u,
    duel = 2u,
    shot_charge = 3u,
    ball_flight = 4u,
    keeper_save = 5u,
    goal_celebration = 6u,
    penalty_kick = 7u,
    story_cutscene = 8u,
    shot_keeper = keeper_save,
};

inline constexpr std::string_view to_string(ClassicCt2SceneKind scene) noexcept {
    switch (scene) {
    case ClassicCt2SceneKind::dribble: return "dribble";
    case ClassicCt2SceneKind::duel: return "duel";
    case ClassicCt2SceneKind::shot_charge: return "shot_charge";
    case ClassicCt2SceneKind::ball_flight: return "ball_flight";
    case ClassicCt2SceneKind::keeper_save: return "keeper_save";
    case ClassicCt2SceneKind::goal_celebration: return "goal_celebration";
    case ClassicCt2SceneKind::penalty_kick: return "penalty_kick";
    case ClassicCt2SceneKind::story_cutscene: return "story_cutscene";
    case ClassicCt2SceneKind::none:
    default: return "none";
    }
}

inline bool parse_classic_ct2_scene_kind(std::string_view name, ClassicCt2SceneKind& out) noexcept {
    if (name == "none") { out = ClassicCt2SceneKind::none; return true; }
    if (name == "dribble" || name == "kickoff") { out = ClassicCt2SceneKind::dribble; return true; }
    if (name == "duel" || name == "duel_clash") { out = ClassicCt2SceneKind::duel; return true; }
    if (name == "shot_charge" || name == "special_shot") { out = ClassicCt2SceneKind::shot_charge; return true; }
    if (name == "ball_flight" || name == "pass_flight") { out = ClassicCt2SceneKind::ball_flight; return true; }
    if (name == "keeper_save" || name == "shot_keeper" || name == "shot") { out = ClassicCt2SceneKind::keeper_save; return true; }
    if (name == "goal_celebration" || name == "goal") { out = ClassicCt2SceneKind::goal_celebration; return true; }
    if (name == "penalty_kick" || name == "penalty" || name == "pk") { out = ClassicCt2SceneKind::penalty_kick; return true; }
    if (name == "story_cutscene" || name == "story") { out = ClassicCt2SceneKind::story_cutscene; return true; }
    return false;
}

struct ClassicCt2StageInput {
    ClassicCt2SceneKind scene{ClassicCt2SceneKind::dribble};
    bool right_to_left{false};
    bool home_possession{true};
    std::uint8_t stage0{0u};
    std::uint8_t anim_tick{0u};
    bool chr_overlay_enabled{true};
    const ClassicSpritePackRenderer* sprite_pack{nullptr};
    const std::vector<ChrTile>* raw_chr_tiles{nullptr};
    std::uint8_t actor_id{10u};
    std::uint8_t opponent_id{20u};
    std::uint8_t actor_type{1u};
    std::uint8_t opponent_type{2u};
    std::uint8_t home_score{0u};
    std::uint8_t away_score{0u};
    std::uint16_t clock_remaining{180u};
    std::uint8_t ball_x{128u};
    std::uint8_t ball_y{128u};
    std::uint8_t beat_progress_pct{0u};
    bool beat_pending{false};
};

struct ClassicCt2RadarMarker {
    std::uint16_t norm_x{500u};
    std::uint16_t norm_y{500u};
    bool is_home{true};
    bool is_gk{false};
    bool is_carrier{false};
};

struct ClassicCt2BottomPanelView {
    bool active{false};
    bool right_to_left{false};
    ClassicCt2SceneKind scene{ClassicCt2SceneKind::dribble};
    ClassicTeamKit home_kit{};
    ClassicTeamKit away_kit{};
    ClassicTeamKit actor_kit{};
    std::wstring_view mode_chip{};
    std::wstring actor_name{};
    std::wstring lv_guts_badge{};
    std::uint8_t guts_pct{75u};
    std::uint8_t selected_cmd{0u};
    std::wstring_view command_labels[4]{};
    std::wstring_view commentary_line1{};
    std::wstring_view commentary_line2{};
    ClassicCt2RadarMarker radar_markers[26]{};
    std::size_t radar_marker_count{0u};
    bool has_ball{false};
    std::uint16_t ball_x{500u};
    std::uint16_t ball_y{500u};
};

struct ClassicCt2ActiveBeat {
    bool active{false};
    FieldSessionPhase phase{FieldSessionPhase::field};
    std::uint64_t sequence{0u};
    std::uint8_t frames_elapsed{0u};
    std::uint8_t target_frames{18u};
    bool skip_requested{false};

    void reset() noexcept {
        active = false;
        phase = FieldSessionPhase::field;
        sequence = 0u;
        frames_elapsed = 0u;
        target_frames = 18u;
        skip_requested = false;
    }

    std::uint8_t progress_pct() const noexcept {
        if (!active || target_frames == 0u) {
            return 0u;
        }
        return static_cast<std::uint8_t>(std::min<unsigned>(
            100u, (static_cast<unsigned>(frames_elapsed) * 100u) / static_cast<unsigned>(target_frames)));
    }
};

inline std::uint8_t classic_ct2_beat_duration_frames(ClassicCt2SceneKind scene) noexcept {
    switch (scene) {
    case ClassicCt2SceneKind::goal_celebration: return 32u;
    case ClassicCt2SceneKind::keeper_save: return 24u;
    case ClassicCt2SceneKind::penalty_kick: return 22u;
    case ClassicCt2SceneKind::shot_charge: return 20u;
    case ClassicCt2SceneKind::ball_flight: return 16u;
    case ClassicCt2SceneKind::duel: return 16u;
    case ClassicCt2SceneKind::story_cutscene: return 16u;
    case ClassicCt2SceneKind::dribble:
    case ClassicCt2SceneKind::none:
    default: return 14u;
    }
}

inline std::wstring_view classic_ct2_pick(
    ClassicLanguage lang,
    std::wstring_view en,
    std::wstring_view ar,
    std::wstring_view ja) noexcept {
    switch (lang) {
    case ClassicLanguage::arabic: return ar;
    case ClassicLanguage::japanese: return ja;
    case ClassicLanguage::english:
    default: return en;
    }
}

// Pure semantic phase -> CT2 scene mapper across all 8 gameplay scenes (zero coordinate/clock/demo_rng hardcoding).
inline ClassicCt2SceneKind resolve_classic_ct2_scene(
    const MatchRuntimeState& state,
    ClassicCt2SceneKind preview_override,
    bool ct2_enabled,
    bool story_active = false) noexcept {
    if (preview_override != ClassicCt2SceneKind::none) {
        return preview_override;
    }
    if (!ct2_enabled) {
        return ClassicCt2SceneKind::none;
    }
    const FieldSessionPhase phase = state.session.phase;
    if (story_active || phase == FieldSessionPhase::story_transition) {
        return ClassicCt2SceneKind::story_cutscene;
    }

    if (phase == FieldSessionPhase::penalty_shootout_pending ||
        state.session.original_penalty.has_value()) {
        return ClassicCt2SceneKind::penalty_kick;
    }
    if (state.session.boundary_restart &&
        state.session.boundary_restart->caller == BoundaryRestartCaller::goal_foul &&
        (phase == FieldSessionPhase::restart_goal_foul_choice ||
         phase == FieldSessionPhase::restart_goal_foul_attack_prepared ||
         phase == FieldSessionPhase::restart_goal_foul_keeper_prepared ||
         phase == FieldSessionPhase::restart_goal_foul_compared ||
         phase == FieldSessionPhase::restart_foul_result_ready ||
         phase == FieldSessionPhase::restart_shot_keeper_entry ||
         phase == FieldSessionPhase::restart_shot_loose_entry ||
         phase == FieldSessionPhase::restart_shot_stunned_keeper_entry ||
         phase == FieldSessionPhase::restart_foul_attack_pending ||
         phase == FieldSessionPhase::restart_foul_style_poll ||
         phase == FieldSessionPhase::restart_foul_formation_pending)) {
        return ClassicCt2SceneKind::penalty_kick;
    }

    switch (phase) {
    // 6. Goal celebration & full-time result
    case FieldSessionPhase::goal_celebration_pending:
    case FieldSessionPhase::area_action4_keeper_result0_goal:
    case FieldSessionPhase::sampled_opponent_goal_scored:
    case FieldSessionPhase::sampled_opponent_goal_presented:
    case FieldSessionPhase::sampled_player19_return_goal_scored:
    case FieldSessionPhase::sampled_player19_return_goal_presented:
    case FieldSessionPhase::sampled_score24_goal_scored:
    case FieldSessionPhase::sampled_score24_goal_presented:
    case FieldSessionPhase::ordinary_return_goal_area_goal_scored:
    case FieldSessionPhase::player3_area_goal_scored:
    case FieldSessionPhase::match_result_pending:
        return ClassicCt2SceneKind::goal_celebration;

    // 5. Keeper save / keeper duel / stunned keeper
    case FieldSessionPhase::shot_keeper_entry:
    case FieldSessionPhase::keeper_presentation_pending:
    case FieldSessionPhase::stunned_keeper_pending:
    case FieldSessionPhase::stunned_keeper_decided:
    case FieldSessionPhase::keeper_decided:
    case FieldSessionPhase::keeper_possession:
    case FieldSessionPhase::keeper_punch_recovery:
    case FieldSessionPhase::keeper_interaction:
    case FieldSessionPhase::keeper_outlet_pending:
    case FieldSessionPhase::keeper_outlet_entry:
    case FieldSessionPhase::restart_shot_keeper_entry:
    case FieldSessionPhase::restart_shot_stunned_keeper_entry:
    case FieldSessionPhase::restart_goal_foul_keeper_prepared:
    case FieldSessionPhase::restart_foul_result_ready:
    case FieldSessionPhase::area_action4_keeper_entry:
    case FieldSessionPhase::area_action4_keeper_presented:
    case FieldSessionPhase::area_action4_keeper_prepared:
    case FieldSessionPhase::area_action4_keeper_stamina_done:
    case FieldSessionPhase::area_action4_keeper_compared:
    case FieldSessionPhase::area_action4_keeper_dispatch_entry:
    case FieldSessionPhase::area_action4_keeper_result0_entry:
    case FieldSessionPhase::area_action4_keeper_result1_recovery:
    case FieldSessionPhase::direct_keeper_prepared:
    case FieldSessionPhase::direct_keeper_compared:
    case FieldSessionPhase::direct_keeper_possession:
    case FieldSessionPhase::direct_keeper_entry:
    case FieldSessionPhase::direct_keeper_menu_pending:
    case FieldSessionPhase::direct_keeper_attack_ready:
    case FieldSessionPhase::direct_keeper_result_pending:
    case FieldSessionPhase::player8_area_keeper_chosen:
    case FieldSessionPhase::player8_area_keeper_compared:
    case FieldSessionPhase::player8_area_keeper_clocked:
    case FieldSessionPhase::player4_area_keeper_chosen:
    case FieldSessionPhase::player4_area_keeper_compared:
    case FieldSessionPhase::player4_area_keeper_clocked:
    case FieldSessionPhase::player3_area_keeper_entry:
    case FieldSessionPhase::player3_area_keeper_ready:
    case FieldSessionPhase::player3_area_keeper_decided:
    case FieldSessionPhase::sampled_shot_keeper_prompt:
    case FieldSessionPhase::sampled_shot_keeper_selected:
    case FieldSessionPhase::sampled_shot_keeper_confirmed:
    case FieldSessionPhase::sampled_shot_keeper_precompare:
    case FieldSessionPhase::sampled_shot_keeper_compared:
    case FieldSessionPhase::sampled_player19_return_keeper_prompt:
    case FieldSessionPhase::sampled_player19_return_keeper_selected:
    case FieldSessionPhase::sampled_player19_return_keeper_confirmed:
    case FieldSessionPhase::sampled_player19_return_keeper_precompare:
    case FieldSessionPhase::sampled_player19_return_keeper_compared:
    case FieldSessionPhase::sampled_score23_keeper_prompt:
    case FieldSessionPhase::sampled_score23_keeper_selected:
    case FieldSessionPhase::sampled_score23_keeper_confirmed:
    case FieldSessionPhase::sampled_score23_keeper_precompare:
    case FieldSessionPhase::sampled_score23_keeper_compared:
    case FieldSessionPhase::ordinary_return_goal_area_keeper_arrival:
    case FieldSessionPhase::ordinary_return_goal_area_keeper_ready:
    case FieldSessionPhase::ordinary_return_goal_area_keeper_compared:
    case FieldSessionPhase::keeper_event_pending:
    case FieldSessionPhase::keeper_event_projected:
    case FieldSessionPhase::keeper_event_projection_pending:
    case FieldSessionPhase::keeper_event_control_presentation:
        return ClassicCt2SceneKind::keeper_save;

    // 3. Shot charge / special shot windup / approach presentation
    case FieldSessionPhase::attack_prepared:
    case FieldSessionPhase::selected_attack_presentation:
    case FieldSessionPhase::shot_approach_ready:
    case FieldSessionPhase::shot_dispatch_clock:
    case FieldSessionPhase::shot_dispatch_added_time:
    case FieldSessionPhase::shot_dispatch_ready:
    case FieldSessionPhase::route1_shot_presentation_pending:
    case FieldSessionPhase::field_attack_prepared:
    case FieldSessionPhase::field_attack_presentation:
    case FieldSessionPhase::ordinary_return_shot_choice:
    case FieldSessionPhase::ordinary_return_shot_prepared:
    case FieldSessionPhase::ordinary_return_goal_area_shot_choice:
    case FieldSessionPhase::ordinary_return_goal_area_shot_prepared:
    case FieldSessionPhase::player8_area_shot_prepared:
    case FieldSessionPhase::player6_area_shot_prepared:
    case FieldSessionPhase::player6_area_shot_clocked:
    case FieldSessionPhase::player6_area_shot_dispatch:
    case FieldSessionPhase::player4_area_shot_prepared:
    case FieldSessionPhase::player3_area_shot_prepared:
    case FieldSessionPhase::player3_area_shot_dispatch:
    case FieldSessionPhase::sampled_opponent_shot_choice:
    case FieldSessionPhase::sampled_opponent_shot_prepared:
    case FieldSessionPhase::sampled_opponent_shot_presented:
    case FieldSessionPhase::sampled_opponent_shot_clock:
    case FieldSessionPhase::sampled_opponent_shot_approach:
    case FieldSessionPhase::sampled_player19_shot_choice:
    case FieldSessionPhase::sampled_player19_shot_prepared:
    case FieldSessionPhase::sampled_player19_return_shot_choice:
    case FieldSessionPhase::sampled_player19_return_shot_prepared:
    case FieldSessionPhase::sampled_player19_return_shot_presented:
    case FieldSessionPhase::sampled_player19_return_shot_clock:
    case FieldSessionPhase::sampled_player19_return_shot_approach:
    case FieldSessionPhase::sampled_score23_shot_choice:
    case FieldSessionPhase::sampled_score23_shot_prepared:
    case FieldSessionPhase::sampled_score23_shot_presented:
    case FieldSessionPhase::sampled_score23_shot_clock:
    case FieldSessionPhase::sampled_score23_shot_approach:
    case FieldSessionPhase::restart_attack_prepare:
    case FieldSessionPhase::restart_delivery_presentation:
    case FieldSessionPhase::keeper_area_attack_prepared:
    case FieldSessionPhase::keeper_area_special_ready:
    case FieldSessionPhase::keeper_area_special_poll:
    case FieldSessionPhase::keeper_area_special_decided:
    case FieldSessionPhase::keeper_area_special_inspected:
    case FieldSessionPhase::keeper_area_special_redrawn:
        return ClassicCt2SceneKind::shot_charge;

    // 4. Ball flight / pass & shot trajectory
    case FieldSessionPhase::shot_flight_pending:
    case FieldSessionPhase::ball_advance_ready:
    case FieldSessionPhase::ball_cell_callback:
    case FieldSessionPhase::ball_arrival_callback:
    case FieldSessionPhase::ball_already_arrived:
    case FieldSessionPhase::capture_clearance_flight:
    case FieldSessionPhase::area_ball_advance_ready:
    case FieldSessionPhase::area_ball_already_arrived:
    case FieldSessionPhase::area_ball_cell_callback:
    case FieldSessionPhase::area_ball_arrival_callback:
    case FieldSessionPhase::area_pass_received:
    case FieldSessionPhase::ordinary_pass_flight_target:
    case FieldSessionPhase::ordinary_pass_flight_ready:
    case FieldSessionPhase::ordinary_pass_flight_callback:
    case FieldSessionPhase::ordinary_pass_flight_arrival:
    case FieldSessionPhase::ordinary_pass_received:
    case FieldSessionPhase::ordinary_return_shot_target:
    case FieldSessionPhase::ordinary_return_shot_flight_ready:
    case FieldSessionPhase::ordinary_return_shot_flight_callback:
    case FieldSessionPhase::ordinary_return_shot_flight_arrival:
    case FieldSessionPhase::ordinary_return_goal_area_handoff:
    case FieldSessionPhase::ordinary_return_goal_area_target:
    case FieldSessionPhase::postgoal_opponent_flight_handoff:
    case FieldSessionPhase::postgoal_opponent_first_flight_ready:
    case FieldSessionPhase::postgoal_opponent_first_flight_callback:
    case FieldSessionPhase::postgoal_opponent_first_flight_arrived:
    case FieldSessionPhase::postgoal_opponent_return_flight_ready:
    case FieldSessionPhase::postgoal_opponent_return_flight_callback:
    case FieldSessionPhase::postgoal_opponent_return_flight_arrived:
    case FieldSessionPhase::player2_opponent_pass_target:
    case FieldSessionPhase::player2_opponent_pass_flight_ready:
    case FieldSessionPhase::player2_opponent_pass_flight_callback:
    case FieldSessionPhase::player2_opponent_pass_arrived:
    case FieldSessionPhase::direct_keeper_outlet_pass:
    case FieldSessionPhase::direct_keeper_outlet_target:
    case FieldSessionPhase::direct_keeper_outlet_flight:
    case FieldSessionPhase::direct_keeper_outlet_received:
    case FieldSessionPhase::restart_flight_ready:
    case FieldSessionPhase::restart_flight_callback:
    case FieldSessionPhase::restart_flight_arrival:
    case FieldSessionPhase::restart_flight_setup:
    case FieldSessionPhase::flight_contact_pending:
    case FieldSessionPhase::flight_contact_result:
    case FieldSessionPhase::flight_contact_added_time:
    case FieldSessionPhase::sampled_score23_ball_advance_ready:
    case FieldSessionPhase::sampled_score23_ball_cell_callback:
    case FieldSessionPhase::sampled_score23_ball_arrival_callback:
    case FieldSessionPhase::sampled_score25_shot_target:
    case FieldSessionPhase::sampled_score25_shot_advance:
    case FieldSessionPhase::sampled_score25_shot_callback:
    case FieldSessionPhase::sampled_score25_shot_arrival:
    case FieldSessionPhase::player3_area_shot_target:
    case FieldSessionPhase::sampled_home_shot_handoff:
    case FieldSessionPhase::sampled_home_shot_target:
    case FieldSessionPhase::sampled_opponent_shot_handoff:
    case FieldSessionPhase::sampled_player19_return_shot_handoff:
    case FieldSessionPhase::sampled_score23_shot_handoff:
        return ClassicCt2SceneKind::ball_flight;

    // 2. Duel / action menu / defender confrontation
    case FieldSessionPhase::human_action_menu:
    case FieldSessionPhase::goal_area_action:
    case FieldSessionPhase::action_menu_pending:
    case FieldSessionPhase::field_contact_pending:
    case FieldSessionPhase::field_defense_menu:
    case FieldSessionPhase::field_contact_ready:
    case FieldSessionPhase::field_contact_prepared:
    case FieldSessionPhase::field_contact_compared:
    case FieldSessionPhase::field_contact_result:
    case FieldSessionPhase::keeper_area_defense_pending:
    case FieldSessionPhase::keeper_area_defense_initial:
    case FieldSessionPhase::keeper_area_defense_ready:
    case FieldSessionPhase::keeper_area_defense_poll:
    case FieldSessionPhase::keeper_area_defense_preparation:
    case FieldSessionPhase::keeper_area_defense_entry:
    case FieldSessionPhase::keeper_area_defenders_announced:
    case FieldSessionPhase::keeper_area_defender_compared:
    case FieldSessionPhase::keeper_area_contact_presented:
    case FieldSessionPhase::area_pass_defenders_pending:
    case FieldSessionPhase::area_pass_defender_announced:
    case FieldSessionPhase::area_pass_defender_prepared:
    case FieldSessionPhase::area_pass_defender_compared:
    case FieldSessionPhase::shot_pass_defenders_pending:
    case FieldSessionPhase::shot_pass_defender_announced:
    case FieldSessionPhase::shot_pass_defender_prepared:
    case FieldSessionPhase::shot_pass_defender_compared:
    case FieldSessionPhase::ordinary_pass_defense_selection:
    case FieldSessionPhase::ordinary_pass_defender_prepared:
    case FieldSessionPhase::ordinary_pass_defender_compared:
    case FieldSessionPhase::ordinary_pass_next_defender_prepared:
    case FieldSessionPhase::ordinary_pass_next_defender_compared:
    case FieldSessionPhase::ordinary_return_action_menu:
    case FieldSessionPhase::ordinary_return_contact_pending:
    case FieldSessionPhase::ordinary_return_shot_defense:
    case FieldSessionPhase::ordinary_return_shot_defender_prepared:
    case FieldSessionPhase::ordinary_return_shot_defender_compared:
    case FieldSessionPhase::ordinary_return_shot_defenders_pending:
    case FieldSessionPhase::ordinary_return_shot_flight_defender_prepared:
    case FieldSessionPhase::ordinary_return_shot_flight_defender_compared:
    case FieldSessionPhase::ordinary_return_goal_area_defenders:
    case FieldSessionPhase::ordinary_return_goal_area_menu:
    case FieldSessionPhase::route1_defender_presentation_pending:
    case FieldSessionPhase::route1_defender_wait_pending:
    case FieldSessionPhase::restart_contact_prepared:
    case FieldSessionPhase::restart_contact_result:
    case FieldSessionPhase::restart_contact_comparison_ready:
    case FieldSessionPhase::restart_contact_compared:
    case FieldSessionPhase::restart_wall_result_pending:
    case FieldSessionPhase::restart_wall_result_ready:
    case FieldSessionPhase::restart_goal_foul_choice:
    case FieldSessionPhase::restart_foul_style_poll:
    case FieldSessionPhase::keeper_event_contacts_ready:
    case FieldSessionPhase::keeper_event_contact_compared:
    case FieldSessionPhase::sampled_field_defense_prompt:
    case FieldSessionPhase::sampled_field_defense_poll:
    case FieldSessionPhase::sampled_field_contact_presentation:
    case FieldSessionPhase::sampled_mixed_defender_prepared:
    case FieldSessionPhase::sampled_mixed_defender_compared:
    case FieldSessionPhase::player3_area_contact_prepared:
    case FieldSessionPhase::player3_area_contact_compared:
    case FieldSessionPhase::player7_shot_defender_prepared:
    case FieldSessionPhase::player7_shot_defender_compared:
    case FieldSessionPhase::player2_opponent_pass_defender_pending:
    case FieldSessionPhase::player2_opponent_pass_defender_prepared:
    case FieldSessionPhase::player2_opponent_pass_defender_compared:
        return ClassicCt2SceneKind::duel;

    default:
        if (state.session.action &&
            (phase == FieldSessionPhase::special_callback ||
             phase == FieldSessionPhase::attack_choice_pending) &&
            (state.session.action->action == 6u || state.session.action->action == 3u)) {
            return ClassicCt2SceneKind::shot_charge;
        }
        return ClassicCt2SceneKind::dribble;
    }
}

struct ClassicLoadedGraphicsStatus {
    bool texture_pack_loaded{false};
    bool chr_rom_loaded{false};
    std::size_t ct2_catalog_entries{0u};
    std::string loaded_texture_pack_manifest{};
    std::string loaded_chr_rom_path{};
    ClassicContentSourceKind texture_pack_source{ClassicContentSourceKind::none};
    ClassicContentSourceKind chr_rom_source{ClassicContentSourceKind::none};
    std::string last_diagnostic{};
};

inline bool apply_local_classic_graphics_sources(
    const ClassicLocalGraphicsSources& sources,
    std::optional<ClassicSpritePackRenderer>& renderer_slot,
    std::optional<std::filesystem::path>& active_sprite_pack_path,
    std::uint8_t home_team_id,
    std::uint8_t away_team_id,
    ClassicLoadedGraphicsStatus* status_out = nullptr) noexcept {
    ClassicLoadedGraphicsStatus status{};
    bool loaded_any = false;
    ClassicSpritePackRenderer staged{};
    bool have_staged = false;

    if (sources.has_texture_pack() && !sources.texture_pack_manifest_path.empty()) {
        std::string err;
        if (staged.try_reload_manifest_file_atomic(sources.texture_pack_manifest_path, &err)) {
            have_staged = true;
            status.texture_pack_loaded = true;
            status.loaded_texture_pack_manifest = sources.texture_pack_manifest_path.u8string();
            status.texture_pack_source = sources.texture_pack_source;
            active_sprite_pack_path = sources.texture_pack_manifest_path;
            loaded_any = true;
        } else {
            status.last_diagnostic = err;
        }
    }

    if (sources.has_chr_rom()) {
        std::vector<std::uint8_t> raw;
#ifdef _WIN32
        std::FILE* fp = nullptr;
        if (::_wfopen_s(&fp, sources.chr_rom_path.c_str(), L"rb") != 0) fp = nullptr;
#else
        std::FILE* fp = std::fopen(sources.chr_rom_path.c_str(), "rb");
#endif
        if (fp) {
            if (std::fseek(fp, 0, SEEK_END) == 0) {
                const long sz = std::ftell(fp);
                if (sz > 0 && std::fseek(fp, 0, SEEK_SET) == 0) {
                    raw.resize(static_cast<std::size_t>(sz));
                    if (std::fread(raw.data(), 1u, raw.size(), fp) != raw.size()) raw.clear();
                }
            }
            std::fclose(fp);
        }
        if (!raw.empty()) {
            if (!have_staged) {
                staged = ClassicSpritePackRenderer{};
                have_staged = true;
            }
            if (raw.size() >= 16u && raw[0] == 'N' && raw[1] == 'E' && raw[2] == 'S' && raw[3] == 0x1au) {
                staged.load_ines_chr_rom(raw.data(), raw.size());
            } else {
                staged.load_chr_bytes(raw.data(), raw.size());
                if (staged.chr_tile_count() > 0u) {
                    (void)register_default_ct2_chr_catalog(staged, false);
                }
            }
            status.chr_rom_loaded = staged.chr_tile_count() > 0u;
            status.ct2_catalog_entries = staged.chr_tile_count() > 0u ? ct2_metasprite_count() : 0u;
            status.loaded_chr_rom_path = sources.chr_rom_path.u8string();
            status.chr_rom_source = sources.chr_rom_source;
            loaded_any = loaded_any || status.chr_rom_loaded;
        } else if (status.last_diagnostic.empty()) {
            status.last_diagnostic = "Failed loading CHR-ROM graphics source";
        }
    }

    if (have_staged) {
        staged.set_team_kits(
            static_cast<std::uint8_t>(home_team_id % classic_team_kit_count),
            static_cast<std::uint8_t>(away_team_id % classic_team_kit_count),
            home_team_id == away_team_id);
        renderer_slot = std::move(staged);
    }

    if (status_out) {
        *status_out = std::move(status);
    }
    return loaded_any;
}

namespace ct2_detail {

inline constexpr int kCt2CanvasW = 320;
inline constexpr int kCt2CanvasH = 144;

inline ClassicRgbaColor rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255u) noexcept {
    return ClassicRgbaColor{r, g, b, a};
}

inline void fill_grad_v(
    ClassicRgbaSurface& s, int x, int y, int w, int h, ClassicRgbaColor top, ClassicRgbaColor bot) {
    const int den = std::max(1, h - 1);
    for (int row = 0; row < h; ++row) {
        const int n = std::clamp(row, 0, den);
        s.fill_rect(x, y + row, w, 1, ClassicRgbaColor{
            static_cast<std::uint8_t>(top.r + (static_cast<int>(bot.r) - static_cast<int>(top.r)) * n / den),
            static_cast<std::uint8_t>(top.g + (static_cast<int>(bot.g) - static_cast<int>(top.g)) * n / den),
            static_cast<std::uint8_t>(top.b + (static_cast<int>(bot.b) - static_cast<int>(top.b)) * n / den),
            255u}, false);
    }
}

inline void fill_circle(ClassicRgbaSurface& s, int cx, int cy, int r, ClassicRgbaColor c, bool blend = false) {
    const int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= s.height) continue;
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                const int px = cx + dx;
                if (px >= 0 && px < s.width) {
                    if (blend) s.blend_pixel(px, py, c);
                    else s.set_pixel(px, py, c);
                }
            }
        }
    }
}

inline void fill_ellipse(ClassicRgbaSurface& s, int cx, int cy, int rx, int ry, ClassicRgbaColor c, bool blend = true) {
    if (rx <= 0 || ry <= 0) return;
    for (int dy = -ry; dy <= ry; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= s.height) continue;
        for (int dx = -rx; dx <= rx; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= s.width) continue;
            const double nx = static_cast<double>(dx) / static_cast<double>(rx);
            const double ny = static_cast<double>(dy) / static_cast<double>(ry);
            if (nx * nx + ny * ny <= 1.0) {
                if (blend) s.blend_pixel(px, py, c);
                else s.set_pixel(px, py, c);
            }
        }
    }
}

inline void draw_line(ClassicRgbaSurface& s, int x0, int y0, int x1, int y1, ClassicRgbaColor c, int thickness = 1, bool blend = false) {
    int dx = std::abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    const int r = std::max(0, thickness / 2);
    for (;;) {
        for (int oy = -r; oy <= r; ++oy) {
            for (int ox = -r; ox <= r; ++ox) {
                const int px = x0 + ox;
                const int py = y0 + oy;
                if (px >= 0 && px < s.width && py >= 0 && py < s.height) {
                    if (blend) s.blend_pixel(px, py, c);
                    else s.set_pixel(px, py, c);
                }
            }
        }
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

struct Ct2SpritePalette {
    ClassicRgbaColor outline{16u, 20u, 36u, 255u};
    ClassicRgbaColor skin{248u, 200u, 160u, 255u};
    ClassicRgbaColor skin_shade{214u, 144u, 108u, 255u};
    ClassicRgbaColor hair{28u, 34u, 58u, 255u};
    ClassicRgbaColor hair_hi{68u, 90u, 140u, 255u};
    ClassicRgbaColor eye_white{252u, 252u, 255u, 255u};
    ClassicRgbaColor eye_iris{26u, 62u, 152u, 255u};
    ClassicRgbaColor jersey{44u, 120u, 232u, 255u};
    ClassicRgbaColor jersey_shade{24u, 76u, 168u, 255u};
    ClassicRgbaColor trim{244u, 246u, 252u, 255u};
    ClassicRgbaColor shorts{244u, 246u, 252u, 255u};
    ClassicRgbaColor shorts_shade{190u, 202u, 224u, 255u};
    ClassicRgbaColor boot{26u, 30u, 42u, 255u};
    ClassicRgbaColor boot_hi{244u, 198u, 76u, 255u};
    ClassicRgbaColor glove{248u, 250u, 255u, 255u};
    ClassicRgbaColor aura{112u, 224u, 255u, 255u};
};

inline Ct2SpritePalette make_kit_sprite_palette(const ClassicTeamKit& kit, bool rival_hair = false) noexcept {
    Ct2SpritePalette p{};
    p.jersey = kit.jersey_primary;
    p.jersey_shade = ClassicRgbaColor{
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.jersey_primary.r) - 48)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.jersey_primary.g) - 48)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.jersey_primary.b) - 48)),
        kit.jersey_primary.a};
    p.trim = kit.jersey_secondary;
    p.shorts = kit.shorts;
    p.shorts_shade = ClassicRgbaColor{
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.shorts.r) - 42)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.shorts.g) - 42)),
        static_cast<std::uint8_t>(std::max(0, static_cast<int>(kit.shorts.b) - 42)),
        kit.shorts.a};
    if (rival_hair) {
        p.hair = rgba(52u, 32u, 24u);
        p.hair_hi = rgba(120u, 72u, 48u);
        p.eye_iris = rgba(168u, 42u, 46u);
        p.aura = rgba(255u, 118u, 96u);
    }
    return p;
}

inline void draw_ascii_matrix(
    ClassicRgbaSurface& dst,
    int dst_x,
    int dst_y,
    int scale,
    bool flip_x,
    const char* const* rows,
    std::size_t row_count,
    const Ct2SpritePalette& p) {
    const int s = std::max(1, scale);
    for (std::size_t ry = 0u; ry < row_count; ++ry) {
        const std::string_view line(rows[ry]);
        const int w = static_cast<int>(line.size());
        for (int rx = 0; rx < w; ++rx) {
            bool opaque = true;
            ClassicRgbaColor col{};
            switch (line[static_cast<std::size_t>(rx)]) {
            case '#': col = p.outline; break;
            case 'S': col = p.skin; break;
            case 's': col = p.skin_shade; break;
            case 'H': col = p.hair; break;
            case 'h': col = p.hair_hi; break;
            case 'E': col = p.eye_white; break;
            case 'e': col = p.eye_iris; break;
            case 'J': col = p.jersey; break;
            case 'j': col = p.jersey_shade; break;
            case 'T': col = p.trim; break;
            case 'W': col = p.shorts; break;
            case 'w': col = p.shorts_shade; break;
            case 'B': col = p.boot; break;
            case 'b': col = p.boot_hi; break;
            case 'G': col = p.glove; break;
            case 'A': col = p.aura; break;
            default: opaque = false; break;
            }
            if (!opaque) continue;
            const int px = flip_x ? (w - 1 - rx) : rx;
            dst.fill_rect(dst_x + px * s, dst_y + static_cast<int>(ry) * s, s, s, col, false);
        }
    }
}

inline void draw_soccer_ball(ClassicRgbaSurface& dst, int cx, int cy, int r, std::uint8_t spin_phase) {
    fill_circle(dst, cx, cy, r + 1, rgba(16u, 20u, 36u), false);
    fill_circle(dst, cx, cy, r, rgba(248u, 250u, 254u), false);
    for (int dy = 1; dy <= r; ++dy) {
        for (int dx = 0; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r * r && (dx + dy) > r) {
                dst.set_pixel(cx + dx, cy + dy, rgba(198u, 212u, 232u));
            }
        }
    }
    const int phase = static_cast<int>(spin_phase % 6u) - 3;
    const int pr = std::max(2, r / 3);
    fill_circle(dst, cx + phase / 2, cy - 1, pr, rgba(22u, 28u, 48u), false);
    if (r >= 6) {
        fill_circle(dst, cx - r / 2, cy + r / 3, std::max(1, pr - 1), rgba(22u, 28u, 48u), false);
        fill_circle(dst, cx + r / 2, cy + r / 4, std::max(1, pr - 1), rgba(22u, 28u, 48u), false);
        draw_line(dst, cx + phase / 2, cy - 1, cx - r / 2, cy + r / 3, rgba(46u, 56u, 88u), 1, false);
        draw_line(dst, cx + phase / 2, cy - 1, cx + r / 2, cy + r / 4, rgba(46u, 56u, 88u), 1, false);
        dst.set_pixel(cx - r / 3, cy - r / 2, rgba(255u, 255u, 255u));
    }
}

inline void draw_stadium_sky_and_crowd(ClassicRgbaSurface& s, int horizon_y, std::uint8_t tick, ClassicRgbaColor accent) {
    fill_grad_v(s, 0, 0, kCt2CanvasW, horizon_y, rgba(10u, 18u, 48u), rgba(28u, 52u, 108u));
    for (int fy = 0; fy < horizon_y; ++fy) {
        const int half_w = 10 + fy * 3 / 4;
        s.fill_rect(std::max(0, 46 - half_w), fy, std::min(kCt2CanvasW, half_w * 2), 1, rgba(176u, 212u, 255u, 24u), true);
        s.fill_rect(std::max(0, 274 - half_w), fy, std::min(kCt2CanvasW, half_w * 2), 1, rgba(176u, 212u, 255u, 24u), true);
    }
    for (int tx : {46, 274}) {
        s.fill_rect(tx - 10, 4, 20, 8, rgba(36u, 48u, 82u));
        s.stroke_rect(tx - 10, 4, 20, 8, rgba(140u, 176u, 224u), 1);
        for (int lx = -7; lx <= 7; lx += 5) {
            s.fill_rect(tx + lx, 6, 3, 4, rgba(252u, 248u, 212u));
        }
    }
    const int crowd_y = std::max(18, horizon_y - 24);
    s.fill_rect(0, crowd_y, kCt2CanvasW, horizon_y - crowd_y, rgba(18u, 26u, 54u));
    for (int row = 0; row < 4; ++row) {
        const int sy = crowd_y + 2 + row * 5;
        if (sy >= horizon_y - 6) break;
        s.fill_rect(0, sy + 3, kCt2CanvasW, 1, rgba(38u, 52u, 90u));
        for (int sx = 2 + (row & 1) * 3; sx < kCt2CanvasW - 3; sx += 5) {
            const std::uint32_t h = static_cast<std::uint32_t>(sx * 31 + row * 17 + (tick / 12u) * 7);
            const ClassicRgbaColor shirt = (h % 5u == 0u) ? rgba(242u, 198u, 72u)
                : ((h % 3u == 0u) ? accent : ((h & 1u) ? rgba(220u, 232u, 248u) : rgba(72u, 146u, 236u)));
            s.fill_rect(sx, sy, 3, 2, shirt);
            s.fill_rect(sx + 1, sy - 1, 1, 1, rgba(242u, 196u, 162u));
        }
    }
    const int ad_y = horizon_y - 6;
    s.fill_rect(0, ad_y, kCt2CanvasW, 5, rgba(16u, 30u, 64u));
    for (int ax = 0; ax < kCt2CanvasW; ax += 28) {
        const ClassicRgbaColor panel = ((ax / 28) & 1) ? rgba(22u, 88u, 174u) : rgba(168u, 42u, 52u);
        s.fill_rect(ax + 1, ad_y + 1, 25, 3, panel);
        s.fill_rect(ax + 4, ad_y + 2, 12, 1, rgba(248u, 248u, 255u));
    }
    s.fill_rect(0, horizon_y - 1, kCt2CanvasW, 1, rgba(244u, 248u, 255u));
}

inline void draw_perspective_turf(ClassicRgbaSurface& s, int horizon_y, std::uint8_t anim_tick, bool rtl) {
    static constexpr int kBandHeights[9]{4, 5, 6, 8, 10, 12, 14, 15, 16};
    int cur_y = horizon_y;
    const int scroll_x = static_cast<int>(anim_tick) * 4;
    for (std::size_t bi = 0u; bi < 9u && cur_y < kCt2CanvasH; ++bi) {
        const int bh = std::min(kBandHeights[bi], kCt2CanvasH - cur_y);
        const ClassicRgbaColor dark_g = rgba(22u, 98u, 52u);
        const ClassicRgbaColor light_g = rgba(34u, 134u, 70u);
        s.fill_rect(0, cur_y, kCt2CanvasW, bh, (bi & 1u) ? light_g : dark_g);
        const int tile_w = 24 + static_cast<int>(bi) * 8;
        const int offset = ((scroll_x * (2 + static_cast<int>(bi))) / 3) % (tile_w * 2);
        for (int tx = -tile_w * 2; tx < kCt2CanvasW + tile_w; tx += tile_w * 2) {
            const int sx = rtl ? (tx + offset) : (tx - offset);
            s.fill_rect(sx, cur_y, tile_w, bh, (bi & 1u) ? rgba(28u, 118u, 60u) : rgba(28u, 114u, 58u));
        }
        cur_y += bh;
    }
}

inline void draw_goalpost_and_net(ClassicRgbaSurface& s, int gx0, int gx1, int gy0, int goalline_y) {
    const int bx0 = gx0 + 20;
    const int bx1 = gx1 - 20;
    const int by0 = gy0 + 14;
    const int by1 = goalline_y - 6;
    s.fill_rect(bx0, by0, bx1 - bx0, by1 - by0, rgba(12u, 30u, 48u, 110u), true);
    for (int d = -120; d < 280; d += 14) {
        draw_line(s, std::clamp(bx0 + d, bx0, bx1), std::clamp(by0 - std::min(0, d), by0, by1),
                  std::clamp(bx0 + d + (by1 - by0), bx0, bx1), std::clamp(by0 + (bx1 - (bx0 + d)), by0, by1),
                  rgba(218u, 232u, 246u, 145u), 1, true);
        draw_line(s, std::clamp(bx0 + d, bx0, bx1), std::clamp(by1 + std::min(0, d), by0, by1),
                  std::clamp(bx0 + d + (by1 - by0), bx0, bx1), std::clamp(by1 - (bx1 - (bx0 + d)), by0, by1),
                  rgba(218u, 232u, 246u, 145u), 1, true);
    }
    draw_line(s, gx0, gy0, bx0, by0, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx1, gy0, bx1, by0, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx0, goalline_y, bx0, by1, rgba(212u, 224u, 240u), 2, false);
    draw_line(s, gx1, goalline_y, bx1, by1, rgba(212u, 224u, 240u), 2, false);
    s.fill_rect(gx0 - 3, gy0, 6, goalline_y - gy0 + 2, rgba(246u, 250u, 255u));
    s.fill_rect(gx0 + 1, gy0 + 3, 2, goalline_y - gy0 - 1, rgba(164u, 180u, 206u));
    s.fill_rect(gx1 - 3, gy0, 6, goalline_y - gy0 + 2, rgba(246u, 250u, 255u));
    s.fill_rect(gx1 - 3, gy0 + 3, 2, goalline_y - gy0 - 1, rgba(164u, 180u, 206u));
    s.fill_rect(gx0 - 3, gy0 - 3, gx1 - gx0 + 7, 6, rgba(246u, 250u, 255u));
    s.fill_rect(gx0, gy0 + 1, gx1 - gx0, 2, rgba(164u, 180u, 206u));
}

inline bool try_draw_pack_sprite(
    ClassicRgbaSurface& surf,
    const ClassicSpritePackRenderer* pack,
    std::string_view key,
    int ax,
    int ay,
    bool flip_x,
    int scale,
    std::uint8_t team_id,
    bool away_kit,
    bool is_keeper = false,
    int key_mode = 0,
    int clip_x0 = 0,
    int clip_y0 = 0,
    int clip_x1 = kCt2CanvasW,
    int clip_y1 = kCt2CanvasH) {
    if (!pack) {
        return false;
    }
    if (key_mode != 3 && !pack->has_external_sprite(key) && !pack->has_chr_sprite(key)) {
        return false;
    }
    const std::uint8_t safe_team = static_cast<std::uint8_t>(team_id % classic_team_kit_count);
    if (key_mode == 0 && clip_x0 <= 0 && clip_y0 <= 0 && clip_x1 >= kCt2CanvasW && clip_y1 >= kCt2CanvasH) {
        pack->draw_sprite(surf, key, ax, ay, flip_x, false, scale, safe_team, away_kit, is_keeper);
        return true;
    }
    ClassicRgbaSurface tmp = ClassicRgbaSurface::create(kCt2CanvasW, kCt2CanvasH * 2, surf.format);
    if (tmp.empty()) {
        return false;
    }
    if (key_mode == 3) {
        pack->draw_portrait(tmp, team_id, 0, 0, scale, away_kit ? safe_team : std::uint8_t{0u}, away_kit, flip_x);
    } else {
        pack->draw_sprite(tmp, key, ax, ay, flip_x, false, scale, safe_team, away_kit, is_keeper);
    }
    int min_x = kCt2CanvasW, min_y = kCt2CanvasH, max_x = -1, max_y = -1;
    for (int y = 0; y < kCt2CanvasH; ++y) {
        for (int x = 0; x < kCt2CanvasW; ++x) {
            if (tmp.get_pixel(x, y).a >= 24u) {
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (max_x < min_x || max_y < min_y) {
        return false;
    }
    if (key_mode == 3) {
        // Strip solid CT2 portrait sky backdrop via border flood-fill without touching interior jersey/hair blues.
        const ClassicRgbaColor tr = tmp.get_pixel(max_x, min_y);
        const ClassicRgbaColor tl = tmp.get_pixel(min_x, min_y);
        const bool is_ct2_sky_bg =
            std::abs(static_cast<int>(tr.r) - 100) <= 18 &&
            std::abs(static_cast<int>(tr.g) - 176) <= 18 &&
            std::abs(static_cast<int>(tr.b) - 255) <= 16;
        if (is_ct2_sky_bg) {
            constexpr std::size_t kQOff = static_cast<std::size_t>(kCt2CanvasW) * static_cast<std::size_t>(kCt2CanvasH) * 4u;
            std::uint8_t* const raw = tmp.data();
            std::uint8_t* const q = raw ? (raw + kQOff) : nullptr;
            std::size_t tail = 0u;
            if (q && std::abs(static_cast<int>(tl.r) - 250) <= 12 &&
                std::abs(static_cast<int>(tl.g) - 206) <= 12 &&
                std::abs(static_cast<int>(tl.b) - 95) <= 12) {
                tmp.set_pixel(min_x, min_y, ClassicRgbaColor{0u, 0u, 0u, 0u});
            }
            for (int x = min_x; q && x <= max_x; ++x) {
                const ClassicRgbaColor top_px = tmp.get_pixel(x, min_y);
                if (top_px.a >= 24u &&
                    std::abs(static_cast<int>(top_px.r) - 100) <= 18 &&
                    std::abs(static_cast<int>(top_px.g) - 176) <= 18 &&
                    std::abs(static_cast<int>(top_px.b) - 255) <= 16 &&
                    tail + 2u < kQOff) {
                    tmp.set_pixel(x, min_y, ClassicRgbaColor{0u, 0u, 0u, 0u});
                    q[tail++] = static_cast<std::uint8_t>(x & 0xFF);
                    q[tail++] = static_cast<std::uint8_t>((x >> 8) & 0xFF);
                    q[tail++] = static_cast<std::uint8_t>(min_y);
                }
            }
            for (int y = min_y; q && y <= max_y; ++y) {
                for (int side = 0; side < 2; ++side) {
                    const int ex = (side == 0) ? min_x : max_x;
                    const ClassicRgbaColor edge_px = tmp.get_pixel(ex, y);
                    if (edge_px.a >= 24u &&
                        std::abs(static_cast<int>(edge_px.r) - 100) <= 18 &&
                        std::abs(static_cast<int>(edge_px.g) - 176) <= 18 &&
                        std::abs(static_cast<int>(edge_px.b) - 255) <= 16 &&
                        tail + 2u < kQOff) {
                        tmp.set_pixel(ex, y, ClassicRgbaColor{0u, 0u, 0u, 0u});
                        q[tail++] = static_cast<std::uint8_t>(ex & 0xFF);
                        q[tail++] = static_cast<std::uint8_t>((ex >> 8) & 0xFF);
                        q[tail++] = static_cast<std::uint8_t>(y);
                    }
                }
            }
            std::size_t head = 0u;
            while (q && head + 2u < tail) {
                const int cx = static_cast<int>(q[head]) | (static_cast<int>(q[head + 1u]) << 8);
                const int cy = static_cast<int>(q[head + 2u]);
                head += 3u;
                for (int d = 0; d < 4; ++d) {
                    const int nx = cx + (d == 0 ? -1 : (d == 1 ? 1 : 0));
                    const int ny = cy + (d == 2 ? -1 : (d == 3 ? 1 : 0));
                    if (nx < min_x || nx > max_x || ny < min_y || ny > max_y) continue;
                    const ClassicRgbaColor np = tmp.get_pixel(nx, ny);
                    if (np.a >= 24u &&
                        std::abs(static_cast<int>(np.r) - 100) <= 18 &&
                        std::abs(static_cast<int>(np.g) - 176) <= 18 &&
                        std::abs(static_cast<int>(np.b) - 255) <= 16 &&
                        tail + 2u < kQOff) {
                        tmp.set_pixel(nx, ny, ClassicRgbaColor{0u, 0u, 0u, 0u});
                        q[tail++] = static_cast<std::uint8_t>(nx & 0xFF);
                        q[tail++] = static_cast<std::uint8_t>((nx >> 8) & 0xFF);
                        q[tail++] = static_cast<std::uint8_t>(ny);
                    }
                }
            }
        }
        const int pw = max_x - min_x + 1;
        const int ph = max_y - min_y + 1;
        const int box_w = std::max(1, clip_x1 - clip_x0);
        const int box_h = std::max(1, clip_y1 - clip_y0);
        const int dst_x0 = clip_x0 + (box_w - pw) / 2;
        const int dst_y0 = (ph <= box_h - 12) ? (clip_y1 - ph) : (clip_y0 + (box_h - ph) / 2);
        for (int sy = min_y; sy <= max_y; ++sy) {
            const int dy = dst_y0 + (sy - min_y);
            if (dy < clip_y0 || dy >= clip_y1 || dy < 0 || dy >= kCt2CanvasH) continue;
            for (int sx = min_x; sx <= max_x; ++sx) {
                const int dx = dst_x0 + (sx - min_x);
                if (dx < clip_x0 || dx >= clip_x1 || dx < 0 || dx >= kCt2CanvasW) continue;
                const ClassicRgbaColor px = tmp.get_pixel(sx, sy);
                if (px.a >= 24u) {
                    if (px.a == 255u) surf.set_pixel(dx, dy, px);
                    else surf.blend_pixel(dx, dy, px);
                }
            }
        }
        return true;
    }
    const int x0 = std::max(0, clip_x0);
    const int y0 = std::max(0, clip_y0);
    const int x1 = std::min(kCt2CanvasW, clip_x1);
    const int y1 = std::min(kCt2CanvasH, clip_y1);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const ClassicRgbaColor px = tmp.get_pixel(x, y);
            if (px.a < 24u) continue;
            if (key_mode == 1 &&
                std::abs(static_cast<int>(px.r) - 100) <= 18 &&
                std::abs(static_cast<int>(px.g) - 176) <= 18 &&
                std::abs(static_cast<int>(px.b) - 255) <= 16) {
                continue;
            }
            if (key_mode == 2 &&
                std::abs(static_cast<int>(px.r) - 12) <= 18 &&
                std::abs(static_cast<int>(px.g) - 147) <= 20 &&
                static_cast<int>(px.b) <= 20) {
                continue;
            }
            if (px.a == 255u) surf.set_pixel(x, y, px);
            else surf.blend_pixel(x, y, px);
        }
    }
    return true;
}

} // namespace ct2_detail

inline ClassicRgbaSurface render_classic_ct2_cinematic_stage(const ClassicCt2StageInput& in) {
    ClassicRgbaSurface s = ClassicRgbaSurface::create(
        ct2_detail::kCt2CanvasW, ct2_detail::kCt2CanvasH, ClassicPixelFormat::bgra8888);
    if (s.empty()) {
        return s;
    }
    using namespace ct2_detail;
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(std::min<std::uint8_t>(in.stage0, 33u)) + 3u) % classic_team_kit_count);
    const ClassicTeamKit home_k = in.sprite_pack ? in.sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    const ClassicTeamKit away_k = in.sprite_pack ? in.sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);
    const bool flip = in.right_to_left;
    static constexpr const char* kRunFrame0[28]{
        "......####..............", "....##HHHH##............", "..##HHhHHHHH##..........", ".#HHhHHhHHHHHH#.........",
        ".#HHHHHHhHHHHHH#........", "..##HHHSSSSSSSS#........", "....#HHSSSS##Ee#........", "....#H#SSSSS#Ee#........",
        ".....##SSSSSSSS#........", ".......#SSSSSS#.........", "......#TT####TT#........", ".....#JJJJTTJJJJ#.......",
        "....#JJJTTJJJjJJJ#......", "...#SS#JJJTJJjJ#SS#.....", "..#SS#.#JJTTTjJ#.#SS#...", "..###..#JJJJJjJ#..###...",
        ".......#WWWWWWW#........", "......#WWWWwWWWW#.......", ".....#WWWW#.#WWWW#......", "....#SSSS#...#SSSS#.....",
        "...#SSSS#.....#SSSS#....", "..#TTTT#.......#TTTT#...", "..#WWWW#........#WWWW#..", ".#BBBB#..........#BBBB#.",
        ".#BbBB##..........#BbBB#", "..######..........######", "........................", "........................",
    };
    static constexpr const char* kRunFrame1[28]{
        "......####..............", "....##HHHH##............", "..##HHhHHHHH##..........", ".#HHhHHhHHHHHH#.........",
        ".#HHHHHHhHHHHHH#........", "..##HHHSSSSSSSS#........", "....#HHSSSS##Ee#........", "....#H#SSSSS#Ee#........",
        ".....##SSSSSSSS#........", ".......#SSSSSS#.........", "......#TT####TT#........", ".....#JJJJTTJJJJ#.......",
        "....#JJJTTJJJjJJJ#......", "...#SS#JJJTJJjJ#SS#.....", "..#SS#.#JJTTTjJ#.#SS#...", "...##..#JJJJJjJ#..##....",
        ".......#WWWWWWW#........", "......#WWWWwWWWW#.......", ".......#WWW##WWW#.......", "......#SSSS##SSSS#......",
        ".....#SSSS#..#SSSS#.....", ".....#TTTT#...#TTTT#....", ".....#WWWW#...#WWWW#....", "....#BBBB#.....#BBBB#...",
        "....#BbBB##.....#BbBB#..", ".....######......######.", "........................", "........................",
    };
    static constexpr const char* kHeroPortrait[34]{
        "...........######...................", "........###HHHHHH###................",
        "......##HHhHHHHHHHHH##..............", ".....#HHhHHHHHHhHHHHHH##............",
        "....#HHHHhHHHHHHHHhHHHHH###.........", "...#HHHHHHhHHHHHH#hHHHHHHHH##.......",
        "..#HHHHHHHHHHHHHH##HHHHHHHHHH#......", ".#HHHHHHhHHHHHHH#SSSSSSSSHHHH#......",
        ".#HHHHH##SSSSSSS#SSSSSSSSS#HHH#.....", "..#HHHH#SSSSSSSSSSSSSSSSSS#HHH#.....",
        "...#HHH#SSSSSSSSSSS######S#HH#......", "....#HH#SSSSSSSSS##EEeeE#S#H#.......",
        "....#HH#SSSSSSSSS#EEee##SS#H#.......", ".....#H#SSSSSSSSSS####SSSSS#........",
        ".....#H#SSSSSSSSSSSSSSSSSSS#........", "......##SSSSSSSSSSSSSSSSSS#.........",
        ".......#SSSSSSSSSSSSSsSSS#..........", ".......#SSSSSSSSSS####SS#...........",
        "........#SSSSSSSSSSsSSS#............", "........#SSSSSSSSsSSSS#.............",
        ".........#SSSSSSSSSSS#..............", ".......##T##SSSSSSS##T##............",
        ".....##TTTTT#######TTTTT##..........", "....#JJJTTTTJJJJJJJTTTTJJJ#.........",
        "...#JJJJJTTJJJJJJJJJTTJJJJJ#........", "..#JJjJJJJJJJJJJJJJJJJJJjJJJ#.......",
        "..#JJjJJJJJJJTTTTTTTJJJJjJJJ#.......", ".#JJJjJJJJJJJTTTTTTTJJJJjJJJJ#......",
        ".#JJJjJJJJJJJJJJJJJJJJJJjJJJJ#......", ".#JJJjJJJJJTTJJJJJJJTTJJjJJJJ#......",
        ".#JJJjJJJJJTTJJJJJJJTTJJjJJJJ#......", ".#jjjjjjjjjjjjjjjjjjjjjjjjjjj#......",
        ".#############################......", "....................................",
    };
    static constexpr const char* kRivalPortrait[34]{
        "........####..######..####..........", "......##HHHH##HHHHHH##HHHH##........",
        "....##HHhHHHHhHHHHHHhHHHHHHH##......", "...#HHhHHHHHHHHHHHHHHHHHHHHHHH#.....",
        "..#HHHHHHhHHHHHHHHHhHHHHHHHHHH#.....", "..#HHHHHHHHHHHHHHHH##HHHHHHHHH#.....",
        ".#HHHHhHHHH#SSSSSSSS#HHHHhHHHH#.....", ".#HHHH#SSSS#SSSSSSSSSS#HHHHHHH#.....",
        ".#HHH#SSSSSSSSSSSS######SS#HH#......", "..#HH#SSSSSSSSSSS#EEeeEE#S#H#.......",
        "..#HH#SSSSSSSSSS#EEee##SSS#H#.......", "...#H#SSSSSSSSSSS#####SSSSS#........",
        "...#H#SSSSSSSSSSSSSSSSSSSSS#........", "....##SSSSSSSSSSSSSSSSSSSS#.........",
        ".....#SSSSSSSSSSSSSSsSSSS#..........", "......#SSSSSSSSSSS#####SS#..........",
        ".......#SSSSSSSSSSSSsSSS#...........", ".......#SSSSSSSSsSSSSSS#............",
        "........#SSSSSSSSSSSSS#.............", "......##TTT##SSSSSS##TTT##..........",
        "....##JJTTT##########TTTJJ##........", "...#JJJJTTTJJJJJJJJJJTTTJJJJ#.......",
        "..#JJJjJJJJJJJTTTTTJJJJJJjJJJ#......", ".#JJJJjJJJJJJJTTTTTJJJJJJjJJJJ#.....",
        ".#SS#JjJJJJJJJJJJJJJJJJJJjJ#SS#.....", ".#SS#JjJJJJJJJTTTTTJJJJJJjJ#SS#.....",
        ".#Ss#JjJJJJJJJJJJJJJJJJJJjJ#sS#.....", ".#Ss#jjjJJJJJJJJJJJJJJJJjjj#sS#.....",
        ".#ss#jjjjjjjjjjjjjjjjjjjjjj#ss#.....", ".#ss#jjjjjjjjjjjjjjjjjjjjjj#ss#.....",
        ".##############################.....", "....................................",
        "....................................", "....................................",
    };
    static constexpr const char* kGkDive[20]{
        "............................................", "..#####.....................................",
        ".#GGGGG#..........#####.....................", "#GGGGGGG#..#######HHHHH##...................",
        "#GGGTTTT###JJJJJ#HHhSSSSS#..................", ".###TTT#JJJJJJJJ#H#Ee#SSS#......######......",
        "..#GGGGG#JJJJjJJ###SSSSSS#...###WWWWWW##....", ".#GGGGGGG#JJjJJJJ##SSSSs#####WWWWWWwWWWW##..",
        ".#GGGTTTT#JJJjJJJJJ#SSSSJJJJJJWWWWwWWWWWWW#.", "..###TTTT#JJJJjJJJJJJJJJJJJJJJWWWWWWwWWW####",
        "......####JJJJJjJJJJJJTTTTJJJJWWWWW######BB#", "...........#####JJJJJJTTTTJJJJJ######..#BbB#",
        "................#########JJJJJ#........####.", ".........................######.............",
        "............................................", "............................................",
        "............................................", "............................................",
        "............................................", "............................................",
    };

    switch (in.scene) {
    case ClassicCt2SceneKind::duel: {
        const bool carrier_on_left = (in.home_possession != flip);
        const ClassicTeamKit left_kit = carrier_on_left ? (in.home_possession ? home_k : away_k) : (in.home_possession ? away_k : home_k);
        const ClassicTeamKit right_kit = carrier_on_left ? (in.home_possession ? away_k : home_k) : (in.home_possession ? home_k : away_k);
        const ClassicRgbaColor left_top = carrier_on_left ? rgba(12u, 36u, 108u) : rgba(96u, 18u, 32u);
        const ClassicRgbaColor left_bot = carrier_on_left ? rgba(24u, 82u, 194u) : rgba(176u, 36u, 52u);
        const ClassicRgbaColor right_top = carrier_on_left ? rgba(96u, 18u, 32u) : rgba(12u, 36u, 108u);
        const ClassicRgbaColor right_bot = carrier_on_left ? rgba(176u, 36u, 52u) : rgba(24u, 82u, 194u);
        for (int y = 0; y < kCt2CanvasH; ++y) {
            const int split_x = kCt2CanvasW / 2 + (y - kCt2CanvasH / 2) / 5;
            constexpr int den = kCt2CanvasH - 1;
            const int n = std::clamp(y, 0, den);
            const ClassicRgbaColor lc{
                static_cast<std::uint8_t>(left_top.r + (static_cast<int>(left_bot.r) - static_cast<int>(left_top.r)) * n / den),
                static_cast<std::uint8_t>(left_top.g + (static_cast<int>(left_bot.g) - static_cast<int>(left_top.g)) * n / den),
                static_cast<std::uint8_t>(left_top.b + (static_cast<int>(left_bot.b) - static_cast<int>(left_top.b)) * n / den),
                255u};
            const ClassicRgbaColor rc{
                static_cast<std::uint8_t>(right_top.r + (static_cast<int>(right_bot.r) - static_cast<int>(right_top.r)) * n / den),
                static_cast<std::uint8_t>(right_top.g + (static_cast<int>(right_bot.g) - static_cast<int>(right_top.g)) * n / den),
                static_cast<std::uint8_t>(right_top.b + (static_cast<int>(right_bot.b) - static_cast<int>(right_top.b)) * n / den),
                255u};
            s.fill_rect(0, y, split_x, 1, lc);
            s.fill_rect(split_x, y, kCt2CanvasW - split_x, 1, rc);
        }
        for (int i = 0; i < 12; ++i) {
            const int y_l = (i * 13 + static_cast<int>(in.anim_tick) * 2) % kCt2CanvasH;
            const int y_r = (i * 13 + 6 + static_cast<int>(in.anim_tick) * 2) % kCt2CanvasH;
            draw_line(s, 0, y_l, 146, kCt2CanvasH / 2 + (y_l - kCt2CanvasH / 2) / 3, rgba(164u, 224u, 255u, 75u), 1, true);
            draw_line(s, kCt2CanvasW - 1, y_r, 174, kCt2CanvasH / 2 + (y_r - kCt2CanvasH / 2) / 3, rgba(255u, 196u, 118u, 75u), 1, true);
        }
        fill_ellipse(s, 75, 82, 54, 50, carrier_on_left ? rgba(86u, 192u, 255u, 70u) : rgba(255u, 96u, 86u, 70u), true);
        fill_ellipse(s, 245, 82, 54, 50, carrier_on_left ? rgba(255u, 96u, 86u, 70u) : rgba(86u, 192u, 255u, 70u), true);
        const int car_cx = carrier_on_left ? 76 : 244;
        const int def_cx = carrier_on_left ? 244 : 76;
        const std::uint8_t car_team = in.home_possession ? std::uint8_t{0u} : away_id;
        const std::uint8_t def_team = in.home_possession ? away_id : std::uint8_t{0u};
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("hero_tackle_0")) {
            (void)try_draw_pack_sprite(
                s, in.sprite_pack, "backdrop_surrounded_defenders",
                carrier_on_left ? 132 : -68, 96, !carrier_on_left, 1, def_team, in.home_possession, false,
                2, carrier_on_left ? 168 : 0, 88, carrier_on_left ? kCt2CanvasW : 152, kCt2CanvasH);
            const std::string_view pkey = ((in.anim_tick / 6u) & 1u) ? "hero_tackle_1" : "hero_tackle_0";
            const std::string_view dkey = ((in.anim_tick / 6u) & 1u) ? "player_block_1" : "player_block_0";
            (void)try_draw_pack_sprite(s, in.sprite_pack, pkey, car_cx, 124, !carrier_on_left, 1, car_team, !in.home_possession);
            (void)try_draw_pack_sprite(s, in.sprite_pack, dkey, def_cx, 118, carrier_on_left, 3, def_team, in.home_possession);
        } else {
            draw_ascii_matrix(s, 14, 24, 3, false, carrier_on_left ? kHeroPortrait : kRivalPortrait, 34u, make_kit_sprite_palette(left_kit, !carrier_on_left));
            draw_ascii_matrix(s, 198, 24, 3, true, carrier_on_left ? kRivalPortrait : kHeroPortrait, 34u, make_kit_sprite_palette(right_kit, carrier_on_left));
        }
        static constexpr int kBoltX[9]{166, 152, 168, 150, 166, 148, 164, 152, 164};
        for (int i = 0; i + 1 < 9; ++i) {
            const int y0 = i * 18;
            const int y1 = std::min(kCt2CanvasH - 1, (i + 1) * 18);
            draw_line(s, kBoltX[i], y0, kBoltX[i + 1], y1, rgba(255u, 220u, 82u), 5, false);
            draw_line(s, kBoltX[i], y0, kBoltX[i + 1], y1, rgba(255u, 255u, 248u), 2, false);
        }
        const int cx = 160, cy = 72;
        for (int dy = -16; dy <= 16; ++dy) {
            const int hw = 16 - std::abs(dy);
            s.fill_rect(cx - hw, cy + dy, hw * 2 + 1, 1, rgba(20u, 24u, 52u));
            s.set_pixel(cx - hw, cy + dy, rgba(255u, 214u, 72u));
            s.set_pixel(cx + hw, cy + dy, rgba(255u, 214u, 72u));
        }
        draw_line(s, cx - 8, cy - 5, cx - 4, cy + 5, rgba(255u, 232u, 108u), 2, false);
        draw_line(s, cx - 4, cy + 5, cx, cy - 5, rgba(255u, 232u, 108u), 2, false);
        s.fill_rect(cx + 2, cy - 5, 6, 2, rgba(255u, 255u, 255u));
        s.fill_rect(cx + 2, cy - 1, 6, 2, rgba(255u, 255u, 255u));
        s.fill_rect(cx + 2, cy + 3, 6, 2, rgba(255u, 255u, 255u));
        s.fill_rect(cx + 2, cy - 4, 2, 4, rgba(255u, 255u, 255u));
        s.fill_rect(cx + 6, cy, 2, 4, rgba(255u, 255u, 255u));
        break;
    }
    case ClassicCt2SceneKind::shot_charge: {
        const ClassicTeamKit shooter_k = in.home_possession ? home_k : away_k;
        const std::uint8_t shoot_team = in.home_possession ? std::uint8_t{0u} : away_id;
        fill_grad_v(s, 0, 0, kCt2CanvasW, 88, rgba(16u, 18u, 64u), rgba(92u, 28u, 74u));
        const int focal_x = flip ? 204 : 116;
        const int focal_y = 74;
        for (int i = 0; i < 18; ++i) {
            const int shift = (static_cast<int>(in.anim_tick) * 5 + i * 19) % 320;
            const int edge_x = (i & 1) ? shift : (kCt2CanvasW - 1 - shift);
            const int edge_y = (i % 3 == 0) ? 0 : (i * 8 % 88);
            draw_line(s, focal_x, focal_y, edge_x, edge_y,
                      (i & 1) ? rgba(255u, 214u, 72u, 110u) : rgba(112u, 224u, 255u, 95u), 1, true);
        }
        if (!try_draw_pack_sprite(
                s, in.sprite_pack, "backdrop_surrounded_defenders", 32, 44, flip, 1,
                shoot_team, !in.home_possession, false, 2, 0, 44, kCt2CanvasW, 88)) {
            s.fill_rect(0, 74, kCt2CanvasW, 14, rgba(28u, 18u, 48u, 175u), true);
            for (int sx = 12; sx < kCt2CanvasW - 12; sx += 28) {
                s.fill_rect(sx, 78, 18, 6, rgba(54u, 32u, 74u));
            }
        }
        draw_perspective_turf(s, 88, in.anim_tick, flip);
        s.fill_rect(0, 88, kCt2CanvasW, 2, rgba(244u, 248u, 255u));
        const int hero_cx = flip ? 194 : 126;
        const bool want_strike = ((in.anim_tick / 6u) & 1u) != 0u &&
            in.sprite_pack && in.sprite_pack->has_external_sprite("hero_shot_1");
        const std::string_view skey = want_strike ? "hero_shot_1" : "hero_shot_0";
        const int pulse = static_cast<int>(in.anim_tick % 16u);
        const int bx = want_strike ? (hero_cx + (flip ? -40 : 40)) : (flip ? (hero_cx - 46) : (hero_cx + 46));
        const int by = want_strike ? 114 : 108;
        fill_circle(s, bx, by, 26 - pulse / 2, rgba(255u, 168u, 56u, 65u), true);
        fill_circle(s, bx, by, 18 + (pulse % 6), rgba(255u, 226u, 96u, 115u), true);
        fill_circle(s, bx, by, 12, rgba(255u, 252u, 210u, 165u), true);
        fill_ellipse(s, hero_cx, 124, 34, 7, rgba(8u, 24u, 14u, 185u), true);
        const bool drew_pack_shooter = try_draw_pack_sprite(
            s, in.sprite_pack, skey, hero_cx, 114, flip, 1, shoot_team, !in.home_possession);
        if (!drew_pack_shooter) {
            draw_ascii_matrix(s, hero_cx - 36, 34, 3, flip, kRunFrame1, 28u, make_kit_sprite_palette(shooter_k, !in.home_possession));
            if (in.sprite_pack && in.sprite_pack->has_chr_sprite("player_shot")) {
                in.sprite_pack->draw_sprite(s, "player_shot", hero_cx, 108, flip, false, 3, shoot_team, !in.home_possession);
            }
        }
        // hero_shot_1 already contains the soccer ball at the striker's foot; only draw 1 ball when absent.
        if (!drew_pack_shooter || !want_strike) {
            draw_soccer_ball(s, bx, by, 10, static_cast<std::uint8_t>(in.anim_tick));
        }
        break;
    }
    case ClassicCt2SceneKind::ball_flight: {
        const ClassicTeamKit carrier_k = in.home_possession ? home_k : away_k;
        const std::uint8_t run_team = in.home_possession ? std::uint8_t{0u} : away_id;
        fill_grad_v(s, 0, 0, kCt2CanvasW, 86, rgba(18u, 62u, 146u), rgba(102u, 178u, 240u));
        const int cloud_shift = static_cast<int>(in.anim_tick) * 2;
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("backdrop_sky_clouds")) {
            for (int ci = 0; ci < 3; ++ci) {
                const int cx = ((ci * 128 + (flip ? cloud_shift : -cloud_shift)) % (kCt2CanvasW + 96) + (kCt2CanvasW + 96)) % (kCt2CanvasW + 96) - 80;
                (void)try_draw_pack_sprite(
                    s, in.sprite_pack, "backdrop_sky_clouds", cx, 12 + (ci & 1) * 10, flip, 1,
                    run_team, !in.home_possession, false, 1, 0, 0, kCt2CanvasW, 70);
            }
        } else {
            for (int ci = 0; ci < 5; ++ci) {
                const int cx = ((ci * 82 + (flip ? cloud_shift : -cloud_shift)) % (kCt2CanvasW + 60) + (kCt2CanvasW + 60)) % (kCt2CanvasW + 60) - 30;
                const int cy = 18 + (ci % 3) * 14;
                fill_ellipse(s, cx, cy, 24, 7, rgba(236u, 246u, 255u, 185u), true);
                fill_ellipse(s, cx + 10, cy - 3, 16, 6, rgba(250u, 252u, 255u, 200u), true);
            }
        }
        s.fill_rect(0, 70, kCt2CanvasW, 10, rgba(18u, 28u, 58u));
        for (int sx = 2; sx < kCt2CanvasW - 3; sx += 5) {
            const std::uint32_t h = static_cast<std::uint32_t>(sx * 29 + (in.anim_tick / 12u) * 7);
            const ClassicRgbaColor shirt = (h % 5u == 0u) ? rgba(242u, 198u, 72u)
                : ((h & 1u) ? rgba(220u, 232u, 248u) : rgba(72u, 146u, 236u));
            s.fill_rect(sx, 73, 3, 2, shirt);
            s.fill_rect(sx + 1, 72, 1, 1, rgba(242u, 196u, 162u));
        }
        s.fill_rect(0, 80, kCt2CanvasW, 5, rgba(16u, 30u, 64u));
        for (int ax = 0; ax < kCt2CanvasW; ax += 28) {
            const ClassicRgbaColor panel = ((ax / 28) & 1) ? rgba(22u, 88u, 174u) : rgba(168u, 42u, 52u);
            s.fill_rect(ax + 1, 81, 25, 3, panel);
        }
        draw_perspective_turf(s, 86, in.anim_tick, flip);
        s.fill_rect(0, 86, kCt2CanvasW, 1, rgba(244u, 248u, 255u));
        draw_line(s, 160, 86, 160, kCt2CanvasH - 1, rgba(232u, 244u, 236u, 150u), 1, true);
        const int passer_cx = flip ? 260 : 60;
        const int recv_cx = flip ? 60 : 260;
        fill_ellipse(s, passer_cx, 114, 16, 4, rgba(8u, 32u, 18u, 150u), true);
        fill_ellipse(s, recv_cx, 116, 16, 4, rgba(8u, 32u, 18u, 150u), true);
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("player_pass_0")) {
            const std::string_view pk = ((in.anim_tick / 6u) & 1u) ? "player_pass_1" : "player_pass_0";
            const std::string_view rk = ((in.anim_tick / 5u) & 1u) ? "player_run_1" : "player_run_0";
            (void)try_draw_pack_sprite(s, in.sprite_pack, pk, passer_cx, 108, flip, 2, run_team, !in.home_possession);
            (void)try_draw_pack_sprite(s, in.sprite_pack, rk, recv_cx, 110, !flip, 2, run_team, !in.home_possession);
        } else {
            draw_ascii_matrix(s, passer_cx - 24, 56, 2, flip, kRunFrame0, 28u, make_kit_sprite_palette(carrier_k, !in.home_possession));
            draw_ascii_matrix(s, recv_cx - 24, 58, 2, !flip, kRunFrame1, 28u, make_kit_sprite_palette(carrier_k, !in.home_possession));
        }
        const double t = static_cast<double>((in.anim_tick % 32u)) / 31.0;
        const double x_norm = flip ? (1.0 - t) : t;
        const int bx = 64 + static_cast<int>(std::lround(x_norm * 192.0));
        const int by = 70 - static_cast<int>(std::lround(std::sin(t * 3.14159265) * 42.0));
        for (int k = 1; k <= 6; ++k) {
            const double pt = std::max(0.0, t - static_cast<double>(k) * 0.045);
            const double px_n = flip ? (1.0 - pt) : pt;
            const int tx = 64 + static_cast<int>(std::lround(px_n * 192.0));
            const int ty = 70 - static_cast<int>(std::lround(std::sin(pt * 3.14159265) * 42.0));
            fill_circle(s, tx, ty, std::max(2, 9 - k), rgba(255u, 240u, 156u, static_cast<std::uint8_t>(180 - k * 24)), true);
        }
        fill_ellipse(s, bx, 108, 12, 3, rgba(8u, 32u, 18u, 140u), true);
        static constexpr const char* kBallFlight[4]{"ball_flight_0", "ball_flight_1", "ball_flight_2", "ball_flight_3"};
        if (!try_draw_pack_sprite(s, in.sprite_pack, kBallFlight[(in.anim_tick / 3u) % 4u], bx, by, flip, 2, run_team, !in.home_possession)) {
            draw_soccer_ball(s, bx, by, 10, static_cast<std::uint8_t>(in.anim_tick / 2u));
        }
        break;
    }
    case ClassicCt2SceneKind::keeper_save: {
        const ClassicTeamKit keeper_k = in.home_possession ? away_k : home_k;
        const std::uint8_t gk_team = in.home_possession ? away_id : std::uint8_t{0u};
        constexpr int goalline_y = 110;
        draw_stadium_sky_and_crowd(s, 46, in.anim_tick, keeper_k.jersey_primary);
        s.fill_rect(0, 46, kCt2CanvasW, kCt2CanvasH - 46, rgba(22u, 102u, 54u));
        for (int y = 46; y < kCt2CanvasH; y += 10) {
            s.fill_rect(0, y, kCt2CanvasW, 5, rgba(30u, 126u, 66u));
        }
        s.fill_rect(0, goalline_y, kCt2CanvasW, 2, rgba(244u, 248u, 255u));
        draw_line(s, 28, goalline_y, 0, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_line(s, kCt2CanvasW - 29, goalline_y, kCt2CanvasW - 1, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_goalpost_and_net(s, 36, 284, 26, goalline_y);
        const int gk_cx = flip ? 124 : 196;
        const int gk_y = 56;
        fill_ellipse(s, gk_cx, 114, 44, 5, rgba(8u, 28u, 16u, 165u), true);
        for (int k = 0; k < 4; ++k) {
            const int sx = flip ? (gk_cx - 72 + k * 5) : (gk_cx + 42 + k * 6);
            s.fill_rect(sx, gk_y + 14 + k * 7, 28, 2, rgba(188u, 240u, 255u, 175u), true);
        }
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("keeper_catch_0")) {
            // Only use open-glove dive sprites (never keeper_catch_1..3 which already embed a ball).
            const std::string_view gk_key =
                (((in.anim_tick / 6u) & 1u) != 0u && in.sprite_pack->has_external_sprite("keeper_jump_high"))
                    ? "keeper_jump_high"
                    : "keeper_catch_0";
            (void)try_draw_pack_sprite(s, in.sprite_pack, gk_key, gk_cx, 102, flip, 1, gk_team, in.home_possession, true);
        } else {
            Ct2SpritePalette gk_pal = make_kit_sprite_palette(keeper_k, false);
            gk_pal.jersey = rgba(36u, 164u, 118u);
            gk_pal.jersey_shade = rgba(20u, 110u, 78u);
            gk_pal.trim = rgba(244u, 204u, 76u);
            gk_pal.shorts = rgba(24u, 32u, 48u);
            draw_ascii_matrix(s, gk_cx - 66, gk_y, 3, flip, kGkDive, 20u, gk_pal);
            if (in.sprite_pack && in.sprite_pack->has_chr_sprite("keeper_closeup_dive")) {
                in.sprite_pack->draw_sprite(s, "keeper_closeup_dive", gk_cx, 86, flip, false, 1, gk_team, in.home_possession, true);
            }
        }
        const int bx = flip ? 236 : 80;
        const int by = 64;
        const int tail_x = flip ? (bx - 70) : (bx - 64);
        const int tail_y = by + 44;
        draw_line(s, flip ? (bx + 62) : tail_x, tail_y, bx, by, rgba(255u, 142u, 38u, 140u), 16, true);
        draw_line(s, flip ? (bx + 54) : (tail_x + 8), tail_y - 5, bx, by, rgba(255u, 214u, 72u, 210u), 9, true);
        draw_line(s, flip ? (bx + 42) : (tail_x + 18), tail_y - 10, bx, by, rgba(255u, 252u, 224u, 230u), 4, true);
        fill_circle(s, bx, by, 18, rgba(255u, 198u, 64u, 85u), true);
        fill_circle(s, bx, by, 14, rgba(255u, 244u, 180u, 140u), true);
        draw_soccer_ball(s, bx, by, 11, static_cast<std::uint8_t>(in.anim_tick / 2u));
        for (int a = 0; a < 24; ++a) {
            const double ang = static_cast<double>(a) * 6.2831853 / 24.0;
            const int px = bx + static_cast<int>(std::lround(std::cos(ang) * 20.0));
            const int py = by + static_cast<int>(std::lround(std::sin(ang) * 20.0));
            if (px >= 0 && px < kCt2CanvasW && py >= 0 && py < kCt2CanvasH) {
                s.blend_pixel(px, py, rgba(255u, 236u, 138u, 220u));
            }
        }
        break;
    }
    case ClassicCt2SceneKind::goal_celebration: {
        const ClassicTeamKit scor_k = in.home_possession ? home_k : away_k;
        const std::uint8_t scor_team = in.home_possession ? std::uint8_t{0u} : away_id;
        draw_stadium_sky_and_crowd(s, 50, static_cast<std::uint8_t>(in.anim_tick * 2u), rgba(255u, 214u, 72u));
        s.fill_rect(0, 50, kCt2CanvasW, kCt2CanvasH - 50, rgba(24u, 108u, 58u));
        for (int y = 50; y < kCt2CanvasH; y += 10) {
            s.fill_rect(0, y, kCt2CanvasW, 5, rgba(34u, 134u, 70u));
        }
        s.fill_rect(0, 108, kCt2CanvasW, 2, rgba(244u, 248u, 255u));
        draw_line(s, 36, 108, 0, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_line(s, kCt2CanvasW - 37, 108, kCt2CanvasW - 1, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_goalpost_and_net(s, 44, 276, 30, 108);
        const int net_bx = flip ? 84 : 236;
        const int net_by = 84 + static_cast<int>(in.anim_tick % 4u);
        fill_circle(s, net_bx, net_by, 15, rgba(255u, 214u, 72u, 110u), true);
        draw_soccer_ball(s, net_bx, net_by, 10, static_cast<std::uint8_t>(in.anim_tick));
        const int hx = flip ? 204 : 116;
        const int jump = (in.anim_tick / 5u) & 1u ? -4 : 0;
        fill_ellipse(s, hx, 126, 26, 6, rgba(8u, 28u, 16u, 175u), true);
        const std::string_view ckey = ((in.anim_tick / 6u) & 1u) ? "hero_celebrate_1" : "hero_celebrate_0";
        if (!try_draw_pack_sprite(s, in.sprite_pack, ckey, hx, 118 + jump, flip, 1, scor_team, !in.home_possession)) {
            draw_ascii_matrix(s, hx - 36, 44 + jump, 3, flip, ((in.anim_tick / 5u) & 1u) ? kRunFrame1 : kRunFrame0, 28u, make_kit_sprite_palette(scor_k, !in.home_possession));
        }
        for (int ci = 0; ci < 28; ++ci) {
            const int px = (ci * 47 + static_cast<int>(in.anim_tick) * (2 + (ci % 3))) % kCt2CanvasW;
            const int py = (ci * 29 + static_cast<int>(in.anim_tick) * 2) % 124;
            const ClassicRgbaColor col = (ci % 3 == 0) ? rgba(255u, 224u, 82u)
                : ((ci % 3 == 1) ? rgba(96u, 214u, 255u) : rgba(255u, 124u, 138u));
            s.fill_rect(px, py, 3, 2, col, false);
        }
        s.fill_rect(108, 6, 104, 18, rgba(148u, 28u, 36u));
        s.stroke_rect(108, 6, 104, 18, rgba(255u, 218u, 86u), 1);
        // Pixel-art "GOAL!" banner glyph blocks (zero extra templates).
        const ClassicRgbaColor gcol = rgba(255u, 236u, 120u);
        s.fill_rect(133, 10, 8, 2, gcol); s.fill_rect(133, 12, 2, 6, gcol); s.fill_rect(133, 18, 8, 2, gcol); s.fill_rect(139, 15, 2, 3, gcol); s.fill_rect(137, 15, 4, 2, gcol);
        s.fill_rect(145, 10, 8, 2, gcol); s.fill_rect(145, 12, 2, 6, gcol); s.fill_rect(151, 12, 2, 6, gcol); s.fill_rect(145, 18, 8, 2, gcol);
        s.fill_rect(157, 10, 8, 2, gcol); s.fill_rect(157, 12, 2, 8, gcol); s.fill_rect(163, 12, 2, 8, gcol); s.fill_rect(157, 14, 8, 2, gcol);
        s.fill_rect(169, 10, 2, 10, gcol); s.fill_rect(169, 18, 8, 2, gcol);
        s.fill_rect(181, 10, 2, 6, gcol); s.fill_rect(181, 18, 2, 2, gcol);
        break;
    }
    case ClassicCt2SceneKind::penalty_kick: {
        const ClassicTeamKit keeper_k = in.home_possession ? away_k : home_k;
        const ClassicTeamKit taker_k = in.home_possession ? home_k : away_k;
        const std::uint8_t gk_team = in.home_possession ? away_id : std::uint8_t{0u};
        const std::uint8_t tk_team = in.home_possession ? std::uint8_t{0u} : away_id;
        draw_stadium_sky_and_crowd(s, 42, in.anim_tick, keeper_k.jersey_primary);
        s.fill_rect(0, 42, kCt2CanvasW, kCt2CanvasH - 42, rgba(20u, 92u, 50u));
        for (int y = 42; y < kCt2CanvasH; y += 12) {
            s.fill_rect(0, y, kCt2CanvasW, 6, rgba(28u, 116u, 62u));
        }
        s.fill_rect(0, 96, kCt2CanvasW, 2, rgba(244u, 248u, 255u));
        draw_line(s, 42, 96, 8, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_line(s, kCt2CanvasW - 43, 96, kCt2CanvasW - 9, kCt2CanvasH - 1, rgba(244u, 248u, 255u), 2, false);
        draw_goalpost_and_net(s, 52, 268, 24, 96);
        const int gk_sway = ((in.anim_tick / 10u) & 1u) ? 4 : -4;
        fill_ellipse(s, 160 + gk_sway, 98, 16, 4, rgba(8u, 28u, 16u, 155u), true);
        if (!try_draw_pack_sprite(s, in.sprite_pack, "keeper_idle_0", 160 + gk_sway, 92, false, 2, gk_team, in.home_possession, true)) {
            if (!try_draw_pack_sprite(s, in.sprite_pack, "keeper_closeup_stance", 160 + gk_sway, 76, false, 1, gk_team, in.home_possession, true)) {
                draw_ascii_matrix(s, 136 + gk_sway, 42, 2, false, kRunFrame0, 28u, make_kit_sprite_palette(keeper_k, false));
            }
        }
        const int aim_x = flip ? 84 : 236;
        const int aim_y = 48 + static_cast<int>((in.anim_tick / 8u) % 2u) * 8;
        s.stroke_rect(aim_x - 10, aim_y - 10, 20, 20, rgba(255u, 220u, 76u), 2);
        draw_line(s, aim_x - 14, aim_y, aim_x + 14, aim_y, rgba(255u, 220u, 76u), 1, false);
        draw_line(s, aim_x, aim_y - 14, aim_x, aim_y + 14, rgba(255u, 220u, 76u), 1, false);
        const int taker_cx = flip ? 204 : 116;
        fill_ellipse(s, taker_cx, 128, 18, 4, rgba(8u, 28u, 16u, 165u), true);
        if (!try_draw_pack_sprite(s, in.sprite_pack, "player_shot_0", taker_cx, 122, flip, 2, tk_team, !in.home_possession)) {
            draw_ascii_matrix(s, taker_cx - 24, 72, 2, flip, kRunFrame0, 28u, make_kit_sprite_palette(taker_k, !in.home_possession));
        }
        fill_ellipse(s, 160, 128, 13, 4, rgba(244u, 248u, 255u), false);
        if (!try_draw_pack_sprite(s, in.sprite_pack, "ball_penalty", 160, 118, false, 1, tk_team, !in.home_possession)) {
            draw_soccer_ball(s, 160, 118, 9, static_cast<std::uint8_t>(in.anim_tick / 4u));
        }
        break;
    }
    case ClassicCt2SceneKind::story_cutscene: {
        const ClassicTeamKit talk_k = in.home_possession ? home_k : away_k;
        fill_grad_v(s, 0, 0, kCt2CanvasW, kCt2CanvasH, rgba(8u, 14u, 42u), rgba(24u, 46u, 96u));
        for (int i = 0; i < 20; ++i) {
            const int sx = (i * 37 + 11) % kCt2CanvasW;
            const int sy = 16 + (i * 19) % 86;
            s.fill_rect(sx, sy, 2, 2, ((i + in.anim_tick / 12u) & 1u) ? rgba(255u, 244u, 180u) : rgba(164u, 212u, 255u));
        }
        const int px = flip ? 164 : 20;
        const int cx = flip ? 20 : 172;
        fill_ellipse(s, px + 68, 72, 62, 46, rgba(64u, 152u, 242u, 72u), true);
        s.fill_rect(px, 22, 136, 100, rgba(14u, 28u, 72u));
        s.stroke_rect(px, 22, 136, 100, rgba(250u, 206u, 95u), 2);
        if (!try_draw_pack_sprite(
                s, in.sprite_pack, "portrait_actor_0", 0, 0, flip, 1,
                in.actor_id, !in.home_possession, false, 3, px + 2, 24, px + 134, 120)) {
            draw_ascii_matrix(s, px + 14, 24, 3, flip, (!in.home_possession) ? kRivalPortrait : kHeroPortrait, 34u, make_kit_sprite_palette(talk_k, !in.home_possession));
        }
        s.fill_rect(cx, 22, 128, 100, rgba(12u, 22u, 54u));
        fill_grad_v(s, cx + 2, 24, 124, 48, rgba(14u, 36u, 88u), rgba(34u, 82u, 156u));
        fill_grad_v(s, cx + 2, 72, 124, 48, rgba(24u, 108u, 56u), rgba(16u, 74u, 40u));
        s.fill_rect(cx + 2, 72, 124, 1, rgba(244u, 248u, 255u));
        s.stroke_rect(cx, 22, 128, 100, rgba(120u, 176u, 232u), 1);
        if (!try_draw_pack_sprite(s, in.sprite_pack, "ball_penalty", cx + 64, 72, false, 1, 0u, false, false, 0, cx + 2, 24, cx + 126, 120)) {
            draw_soccer_ball(s, cx + 64, 72, 15, static_cast<std::uint8_t>(in.anim_tick / 6u));
        }
        s.fill_rect(0, 0, kCt2CanvasW, 10, rgba(8u, 10u, 20u));
        s.fill_rect(0, kCt2CanvasH - 10, kCt2CanvasW, 10, rgba(8u, 10u, 20u));
        break;
    }
    case ClassicCt2SceneKind::dribble:
    case ClassicCt2SceneKind::none:
    default: {
        const ClassicTeamKit runner_k = in.home_possession ? home_k : away_k;
        const ClassicTeamKit chaser_k = in.home_possession ? away_k : home_k;
        const std::uint8_t run_team = in.home_possession ? std::uint8_t{0u} : away_id;
        const std::uint8_t chase_team = in.home_possession ? away_id : std::uint8_t{0u};
        constexpr int horizon_y = 54;
        draw_stadium_sky_and_crowd(s, horizon_y, in.anim_tick, runner_k.jersey_primary);
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("backdrop_sky_clouds")) {
            const int cloud_shift = static_cast<int>(in.anim_tick) * 2;
            const int cx = ((120 + (flip ? cloud_shift : -cloud_shift)) % (kCt2CanvasW + 80) + (kCt2CanvasW + 80)) % (kCt2CanvasW + 80) - 60;
            (void)try_draw_pack_sprite(
                s, in.sprite_pack, "backdrop_sky_clouds", cx, 4, flip, 1,
                run_team, !in.home_possession, false, 1, 68, 2, 252, 28);
        }
        draw_perspective_turf(s, horizon_y, in.anim_tick, flip);
        const int scroll_x = static_cast<int>(in.anim_tick) * 4;
        const int pitch_shift = ((scroll_x * 2) % 160);
        const int line_top_x = flip ? (40 + pitch_shift) : (260 - pitch_shift);
        draw_line(s, line_top_x, horizon_y, line_top_x + (flip ? 40 : -40), kCt2CanvasH - 1, rgba(232u, 244u, 236u, 170u), 2, true);
        for (int sy = 64; sy < kCt2CanvasH - 8; sy += 13) {
            const int len = 26 + ((sy * 7) % 34);
            const int sx = ((sy * 53 + scroll_x * 3) % (kCt2CanvasW - 40));
            s.fill_rect(sx, sy, len, 1, rgba(235u, 250u, 240u, 105u), true);
        }
        const int chaser_x = flip ? 228 : 42;
        fill_ellipse(s, chaser_x + 22, 104, 16, 4, rgba(8u, 32u, 18u, 150u), true);
        if (in.sprite_pack && in.sprite_pack->has_external_sprite("hero_dribble_0")) {
            const std::string_view ckey = ((in.anim_tick / 5u) & 1u) ? "player_run_1" : "player_run_0";
            (void)try_draw_pack_sprite(s, in.sprite_pack, ckey, chaser_x + 24, 100, flip, 2, chase_team, in.home_possession);
        } else {
            draw_ascii_matrix(s, chaser_x, 52, 2, flip, (((in.anim_tick / 5u) + 1u) & 1u) ? kRunFrame1 : kRunFrame0, 28u, make_kit_sprite_palette(chaser_k, true));
        }
        const int hero_x = flip ? 124 : 114;
        const int hero_y = 50;
        fill_ellipse(s, hero_x + 36, hero_y + 82, 28, 6, rgba(8u, 30u, 16u, 175u), true);
        const std::string_view hkey = ((in.anim_tick / 6u) & 1u) ? "hero_dribble_1" : "hero_dribble_0";
        const bool drew_pack_dribble = try_draw_pack_sprite(
            s, in.sprite_pack, hkey, hero_x + 36, hero_y + 72, flip, 1, run_team, !in.home_possession);
        if (!drew_pack_dribble) {
            draw_ascii_matrix(s, hero_x, hero_y, 3, flip, ((in.anim_tick / 6u) & 1u) ? kRunFrame1 : kRunFrame0, 28u, make_kit_sprite_palette(runner_k, false));
            if (in.sprite_pack && in.sprite_pack->has_chr_sprite("player_run_0")) {
                static constexpr const char* kChrRun[4]{"player_run_0", "player_run_1", "player_run_2", "player_run_3"};
                in.sprite_pack->draw_sprite(s, kChrRun[(in.anim_tick / 5u) % 4u], flip ? 280 : 40, 96, flip, false, 2, chase_team, in.home_possession);
            }
            const int ball_cx = flip ? (hero_x - 18) : (hero_x + 86);
            const int ball_cy = hero_y + 72;
            fill_ellipse(s, ball_cx, ball_cy + 9, 10, 3, rgba(8u, 28u, 14u, 180u), true);
            for (int k = 0; k < 3; ++k) {
                const int tx = flip ? (ball_cx + 12 + k * 6) : (ball_cx - 28 + k * 4);
                s.fill_rect(tx, ball_cy - 3 + k * 3, 14, 2, rgba(255u, 255u, 240u, 170u), true);
            }
            static constexpr const char* kBallSpin[4]{"ball_spin_0", "ball_spin_1", "ball_spin_2", "ball_spin_3"};
            if (in.sprite_pack && in.sprite_pack->has_external_sprite("ball_spin_0")) {
                in.sprite_pack->draw_sprite(s, kBallSpin[(in.anim_tick / 3u) % 4u], ball_cx, ball_cy, flip, false, 2, run_team, false);
            } else {
                draw_soccer_ball(s, ball_cx, ball_cy, 9, static_cast<std::uint8_t>(in.anim_tick / 3u));
            }
        }
        break;
    }
    }
    if (in.chr_overlay_enabled && in.raw_chr_tiles && !in.raw_chr_tiles->empty()) {
        const ClassicRgbaColor jk = in.sprite_pack ? in.sprite_pack->team_kit(0u, false).jersey_primary : ClassicRgbaColor{44u, 120u, 232u, 255u};
        const ChrPalette pal{
            0x00000000u,
            0xFFF8F8FFu,
            (0xFFu << 24) | (static_cast<std::uint32_t>(jk.r) << 16) | (static_cast<std::uint32_t>(jk.g) << 8) | static_cast<std::uint32_t>(jk.b),
            0xFFF2C44Cu};
        const Argb32SurfaceView view = s.as_argb32_view();
        if (view.pixels) {
            const int crest_x = in.right_to_left ? 8 : (s.width - 24);
            blit_chr_tile_argb32(view, (*in.raw_chr_tiles)[0], pal, crest_x, 6, false, false, true, 2);
        }
    }
    return s;
}

inline ClassicCt2BottomPanelView build_classic_ct2_bottom_panel_view(
    const MatchRuntimeState& state,
    ClassicCt2SceneKind scene,
    ClassicLanguage lang,
    const ClassicSpritePackRenderer* sprite_pack = nullptr,
    const ClassicNameBankOverride* name_overrides = nullptr) {
    ClassicCt2BottomPanelView out{};
    if (scene == ClassicCt2SceneKind::none) {
        return out;
    }

    const bool rtl = is_classic_rtl(lang);

    out.active = true;
    out.right_to_left = rtl;
    out.scene = scene;

    const auto& field = state.session.current.field;
    const std::uint8_t stg0 = state.session.experience
        ? std::min<std::uint8_t>(state.session.experience->opponent_stage, 33u)
        : std::uint8_t{0u};
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    out.home_kit = sprite_pack ? sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    out.away_kit = sprite_pack ? sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);

    const std::uint8_t owner = field.ball_owner < 22u
        ? field.ball_owner
        : (field.side == 0u ? std::uint8_t{10u} : std::uint8_t{20u});
    const auto& carrier = field.roster[owner];
    const bool home_own = owner < 11u;
    out.actor_kit = home_own ? out.home_kit : out.away_kit;

    if (carrier.type > 0u) {
        out.actor_name = classic_player_type_name(carrier.type, lang, name_overrides);
    } else {
        out.actor_name.assign(classic_ct2_pick(
            lang, L"Tsubasa #10", L"\u0645\u0627\u062C\u062F", L"\u7FFC #10"));
    }
    const unsigned lv = carrier.level > 0u ? unsigned(carrier.level) : 5u;
    const unsigned guts = carrier.stamina > 0u ? unsigned(carrier.stamina) : 720u;
    out.guts_pct = static_cast<std::uint8_t>(std::clamp<unsigned>((guts * 100u) / 999u, 15u, 100u));

    out.lv_guts_badge.assign(classic_ct2_pick(lang, L"LV ", L"\u0645.", L"LV "));
    if (rtl) out.lv_guts_badge.push_back(L'\u202A');
    out.lv_guts_badge += std::to_wstring(lv);
    if (rtl) out.lv_guts_badge.push_back(L'\u202C');
    out.lv_guts_badge += classic_ct2_pick(lang, L" \u00B7 GUTS ", L" \u00B7 \u0637\u0627\u0642\u0629 ", L" \u00B7 \u30AC\u30C3\u30C4 ");
    if (rtl) out.lv_guts_badge.push_back(L'\u202A');
    out.lv_guts_badge += std::to_wstring(guts);
    if (rtl) out.lv_guts_badge.push_back(L'\u202C');

    out.mode_chip = classic_ct2_pick(
        lang, L"CT2 SPLIT \u00B7 F8", L"\u0645\u0634\u0647\u062F \u0645\u0627\u062C\u062F \u00B7 \u202AF8\u202C", L"CT2\u5206\u5272 \u00B7 F8");

    switch (scene) {
    case ClassicCt2SceneKind::duel:
        out.command_labels[0] = classic_ct2_pick(lang, L"DRIBBLE", L"\u0645\u0631\u0627\u0648\u063A\u0629", L"\u30C9\u30EA\u30D6\u30EB");
        out.command_labels[1] = classic_ct2_pick(lang, L"ONE-TWO", L"\u062B\u0646\u0627\u0626\u064A\u0629", L"\u30EF\u30F3\u30C4\u30FC");
        out.command_labels[2] = classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9");
        out.command_labels[3] = classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Rival defender closes the lane \u2014 clash imminent!",
            L"\u0627\u0644\u0645\u062F\u0627\u0641\u0639 \u064A\u063A\u0644\u0642 \u0627\u0644\u0637\u0631\u064A\u0642 \u2014 \u0645\u0648\u0627\u062C\u0647\u0629 \u0645\u0628\u0627\u0634\u0631\u0629!",
            L"\u30C7\u30A3\u30D5\u30A7\u30F3\u30C0\u30FC\u304C\u8FEB\u308B\uFF01\u4E00\u5BFE\u4E00\u306E\u653B\u9632\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Select technique to break past the block.",
            L"\u0627\u062E\u062A\u0631 \u0627\u0644\u0623\u0645\u0631 \u0644\u062A\u062C\u0627\u0648\u0632 \u0627\u0644\u0631\u0642\u0627\u0628\u0629.",
            L"\u30B3\u30DE\u30F3\u30C9\u3092\u9078\u3093\u3067\u7A81\u7834\u305B\u3088\uFF01");
        break;
    case ClassicCt2SceneKind::shot_charge:
        out.selected_cmd = 3u;
        out.command_labels[0] = classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9");
        out.command_labels[1] = classic_ct2_pick(lang, L"VOLLEY", L"\u0639\u0644\u0649 \u0627\u0644\u0637\u0627\u0626\u0631", L"\u30DC\u30EC\u30FC");
        out.command_labels[2] = classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8");
        out.command_labels[3] = classic_ct2_pick(lang, L"DRIVE SHOT", L"\u0627\u0644\u0631\u0645\u064A\u0629 \u0627\u0644\u0633\u0627\u062D\u0642\u0629", L"\u30C9\u30E9\u30A4\u30D6\u30B7\u30E5\u30FC\u30C8");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Charging full spirit \u2014 Drive Shot winds up!",
            L"\u0634\u062D\u0646 \u0627\u0644\u0639\u0632\u064A\u0645\u0629 \u2014 \u0627\u0633\u062A\u0639\u062F\u0627\u062F \u0644\u0644\u0631\u0645\u064A\u0629 \u0627\u0644\u0633\u0627\u062D\u0642\u0629!",
            L"\u95D8\u6C17\u3092\u8FBC\u3081\u3066\u5FC5\u6BBA\u30B7\u30E5\u30FC\u30C8\u69CB\u3048\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Press [Z/Enter] to skip beat or watch release.",
            L"\u0627\u0636\u063A\u0637 \u202A[Z/Enter]\u202C \u0644\u0644\u062A\u062E\u0637\u064A \u0623\u0648 \u062A\u0627\u0628\u0639 \u0627\u0644\u0625\u0637\u0644\u0627\u0642.",
            L"[Z/Enter]\u3067\u6F14\u51FA\u30B9\u30AD\u30C3\u30D7\u53EF\u80FD\u3002");
        break;
    case ClassicCt2SceneKind::ball_flight:
        out.selected_cmd = 1u;
        out.command_labels[0] = classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9");
        out.command_labels[1] = classic_ct2_pick(lang, L"FLIGHT", L"\u0637\u064A\u0631\u0627\u0646", L"\u30DC\u30FC\u30EB\u98DB\u884C");
        out.command_labels[2] = classic_ct2_pick(lang, L"VOLLEY", L"\u0639\u0644\u0649 \u0627\u0644\u0637\u0627\u0626\u0631", L"\u30DC\u30EC\u30FC");
        out.command_labels[3] = classic_ct2_pick(lang, L"HEADER", L"\u0631\u0623\u0633\u064A\u0629", L"\u30D8\u30C7\u30A3\u30F3\u30B0");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Ball rockets high across the stadium sky!",
            L"\u0627\u0644\u0643\u0631\u0629 \u062A\u062D\u0644\u0642 \u0639\u0627\u0644\u064A\u0627\u064B \u0641\u064A \u0633\u0645\u0627\u0621 \u0627\u0644\u0645\u0644\u0639\u0628!",
            L"\u30DC\u30FC\u30EB\u304C\u30B9\u30BF\u30B8\u30A2\u30E0\u306E\u7A7A\u3092\u5207\u308A\u88C2\u304F\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Tracking trajectory toward target zone.",
            L"\u0645\u062A\u0627\u0628\u0639\u0629 \u0645\u0633\u0627\u0631 \u0627\u0644\u0643\u0631\u0629 \u0646\u062D\u0648 \u0627\u0644\u0647\u062F\u0641.",
            L"\u30BF\u30FC\u30B2\u30C3\u30C8\u3078\u5411\u304B\u3046\u5F3E\u9053\u3092\u8FFD\u8DE1\u4E2D\u3002");
        break;
    case ClassicCt2SceneKind::keeper_save:
        out.selected_cmd = 3u;
        out.command_labels[0] = classic_ct2_pick(lang, L"CATCH", L"\u0627\u0644\u062A\u0642\u0627\u0637", L"\u30AD\u30E3\u30C3\u30C1");
        out.command_labels[1] = classic_ct2_pick(lang, L"PUNCH", L"\u0625\u0628\u0639\u0627\u062F", L"\u30D1\u30F3\u30C1\u30F3\u30B0");
        out.command_labels[2] = classic_ct2_pick(lang, L"SGGK", L"\u062A\u0635\u062F\u064A \u062E\u0627\u0635", L"SGGK");
        out.command_labels[3] = classic_ct2_pick(lang, L"SAVE!", L"\u0625\u0646\u0642\u0627\u0630!", L"\u30BB\u30FC\u30D6\uFF01");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Blazing Drive Shot rockets toward the top corner!",
            L"\u062A\u0633\u062F\u064A\u062F\u0629 \u0635\u0627\u0631\u0648\u062E\u064A\u0629 \u0646\u062D\u0648 \u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0627\u0644\u0639\u0644\u064A\u0627!",
            L"\u70C8\u706B\u306E\u30C9\u30E9\u30A4\u30D6\u30B7\u30E5\u30FC\u30C8\u304C\u30B4\u30FC\u30EB\u3078\u98DB\u3076\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Goalkeeper launches at full stretch across the net!",
            L"\u0627\u0644\u062D\u0627\u0631\u0633 \u064A\u0631\u062A\u0645\u064A \u0628\u0643\u0627\u0645\u0644 \u0642\u0648\u062A\u0647 \u0644\u0625\u0646\u0642\u0627\u0630 \u0627\u0644\u0645\u0631\u0645\u0649!",
            L"\u30AD\u30FC\u30D1\u30FC\u304C\u5168\u8EAB\u3092\u4F38\u3070\u3057\u3066\u98DB\u3073\u3064\u304F\uFF01");
        break;
    case ClassicCt2SceneKind::goal_celebration:
        out.selected_cmd = 0u;
        out.command_labels[0] = classic_ct2_pick(lang, L"GOAL!!", L"\u0647\u062F\u0641!!", L"\u30B4\u30FC\u30EB!!");
        out.command_labels[1] = classic_ct2_pick(lang, L"CHEER", L"\u0627\u062D\u062A\u0641\u0627\u0644", L"\u6B53\u58F0");
        out.command_labels[2] = classic_ct2_pick(lang, L"REPLAY", L"\u0625\u0639\u0627\u062F\u0629", L"\u30EA\u30D7\u30EC\u30A4");
        out.command_labels[3] = classic_ct2_pick(lang, L"KICKOFF", L"\u0627\u0633\u062A\u0626\u0646\u0627\u0641", L"\u30AD\u30C3\u30AF\u30AA\u30D5");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"GOOOAAAL!! The ball rips into the back of the net!",
            L"\u0647\u062F\u0641!! \u0627\u0644\u0643\u0631\u0629 \u062A\u0647\u0632 \u0627\u0644\u0634\u0628\u0627\u0643 \u0628\u0642\u0648\u0629!",
            L"\u30B4\u30FC\u30EB\uFF01\u30B7\u30E5\u30FC\u30C8\u304C\u30CD\u30C3\u30C8\u3092\u63FA\u3089\u3057\u305F\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Stadium erupts as teammates rush in celebration.",
            L"\u0627\u0644\u0645\u0644\u0639\u0628 \u064A\u0636\u062C \u0628\u0627\u0644\u0647\u062A\u0627\u0641 \u0648\u0627\u0644\u0627\u062D\u062A\u0641\u0627\u0644.",
            L"\u30B9\u30BF\u30B8\u30A2\u30E0\u304C\u5927\u6B53\u58F0\u306B\u5305\u307E\u308C\u308B\uFF01");
        break;
    case ClassicCt2SceneKind::penalty_kick:
        out.selected_cmd = 2u;
        out.command_labels[0] = classic_ct2_pick(lang, L"LEFT", L"\u064A\u0633\u0627\u0631", L"\u5DE6\u30B3\u30FC\u30B9");
        out.command_labels[1] = classic_ct2_pick(lang, L"CENTER", L"\u0648\u0633\u0637", L"\u4E2D\u592E");
        out.command_labels[2] = classic_ct2_pick(lang, L"RIGHT", L"\u064A\u0645\u064A\u0646", L"\u53F3\u30B3\u30FC\u30B9");
        out.command_labels[3] = classic_ct2_pick(lang, L"POWER", L"\u0642\u0648\u0629", L"\u30D1\u30EF\u30FC");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Penalty Kick showdown from twelve yards!",
            L"\u0645\u0648\u0627\u062C\u0647\u0629 \u0631\u0643\u0644\u0629 \u0627\u0644\u062C\u0632\u0627\u0621!",
            L"PK\u5BFE\u6C7A\uFF01\u30AD\u30C3\u30AB\u30FC\u3068\u30AD\u30FC\u30D1\u30FC\u306E\u4E00\u6483\u52DD\u8CA0\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Choose aim corner with D-Pad and confirm [Z/Enter].",
            L"\u062D\u062F\u062F \u0627\u0644\u0632\u0627\u0648\u064A\u0629 \u0648\u0627\u0636\u063A\u0637 \u202A[Z/Enter]\u202C.",
            L"\u30B3\u30FC\u30B9\u3092\u9078\u3093\u3067 [Z/Enter] \u3067\u6C7A\u5B9A\uFF01");
        break;
    case ClassicCt2SceneKind::story_cutscene:
        out.selected_cmd = 0u;
        out.command_labels[0] = classic_ct2_pick(lang, L"NEXT", L"\u0627\u0644\u062A\u0627\u0644\u064A", L"\u6B21\u3078");
        out.command_labels[1] = classic_ct2_pick(lang, L"AUTO", L"\u062A\u0644\u0642\u0627\u0626\u064A", L"\u30AA\u30FC\u30C8");
        out.command_labels[2] = classic_ct2_pick(lang, L"SKIP", L"\u062A\u062E\u0637\u064A", L"\u30B9\u30AD\u30C3\u30D7");
        out.command_labels[3] = classic_ct2_pick(lang, L"LOG", L"\u0627\u0644\u0642\u0635\u0629", L"\u5C65\u6B74");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Story Cutscene \u2014 dramatic rivalry beat!",
            L"\u0645\u0634\u0647\u062F \u0642\u0635\u0635\u064A \u2014 \u0644\u062D\u0638\u0629 \u062D\u0627\u0633\u0645\u0629!",
            L"\u30B9\u30C8\u30FC\u30EA\u30FC\u30C7\u30E2 \u2014 \u30E9\u30A4\u30D0\u30EB\u3068\u306E\u5BFE\u8A71\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"[Z/Enter] Advance · [X] Skip · [F7] Skip All",
            L"\u202A[Z/Enter]\u202C \u062A\u0642\u062F\u0645 \u00B7 \u202A[X]\u202C \u062A\u062E\u0637\u064A \u00B7 \u202A[F7]\u202C \u062A\u062C\u0627\u0648\u0632 \u0627\u0644\u0643\u0644",
            L"[Z/Enter] \u9032\u3080 · [X] \u30B9\u30AD\u30C3\u30D7 · [F7] \u5168\u30B9\u30AD\u30C3\u30D7");
        break;
    case ClassicCt2SceneKind::dribble:
    default:
        out.command_labels[0] = classic_ct2_pick(lang, L"DRIBBLE", L"\u0645\u0631\u0627\u0648\u063A\u0629", L"\u30C9\u30EA\u30D6\u30EB");
        out.command_labels[1] = classic_ct2_pick(lang, L"PASS", L"\u062A\u0645\u0631\u064A\u0631", L"\u30D1\u30B9");
        out.command_labels[2] = classic_ct2_pick(lang, L"SHOOT", L"\u062A\u0633\u062F\u064A\u062F", L"\u30B7\u30E5\u30FC\u30C8");
        out.command_labels[3] = classic_ct2_pick(lang, L"SPECIAL", L"\u0645\u0647\u0627\u0631\u0629", L"\u5FC5\u6BBA\u6280");
        out.commentary_line1 = classic_ct2_pick(
            lang,
            L"Majid bursts past midfield \u2014 defenders closing in!",
            L"\u0645\u0627\u062C\u062F \u064A\u0646\u0637\u0644\u0642 \u0628\u0627\u0644\u0643\u0631\u0629 \u0639\u0628\u0631 \u0648\u0633\u0637 \u0627\u0644\u0645\u0644\u0639\u0628!",
            L"\u7FFC\u304C\u4E2D\u76E4\u3092\u30C9\u30EA\u30D6\u30EB\u3067\u99C6\u3051\u4E0A\u304C\u308B\uFF01");
        out.commentary_line2 = classic_ct2_pick(
            lang,
            L"Press [Z/Enter] for tactical menu or keep driving forward.",
            L"\u0627\u0636\u063A\u0637 \u202A[Z/Enter]\u202C \u0644\u0641\u062A\u062D \u0627\u0644\u0623\u0648\u0627\u0645\u0631 \u0623\u0648 \u0648\u0627\u0635\u0644 \u0627\u0644\u062A\u0642\u062F\u0645.",
            L"[Z/Enter]\u3067\u30B3\u30DE\u30F3\u30C9\u3092\u958B\u304F\u304B\u3001\u305D\u306E\u307E\u307E\u7A81\u9032\u305B\u3088\uFF01");
        break;
    }

    out.radar_marker_count = 0u;
    out.radar_markers[out.radar_marker_count++] = ClassicCt2RadarMarker{
        static_cast<std::uint16_t>(std::clamp((50 - 48) * 1000 / 160, 20, 980)),
        static_cast<std::uint16_t>(std::clamp((static_cast<int>(state.home_keeper_y.value_or(128u)) - 80) * 1000 / 96, 40, 960)),
        true, true, owner == 0u};
    out.radar_markers[out.radar_marker_count++] = ClassicCt2RadarMarker{
        static_cast<std::uint16_t>(std::clamp((205 - 48) * 1000 / 160, 20, 980)),
        static_cast<std::uint16_t>(std::clamp((128 - 80) * 1000 / 96, 40, 960)),
        false, true, owner == 11u};
    for (std::uint8_t id = 1u; id <= 21u; ++id) {
        if (id == 11u || out.radar_marker_count >= 26u) continue;
        const auto& mp = field.motion[field_motion_index(id)];
        out.radar_markers[out.radar_marker_count++] = ClassicCt2RadarMarker{
            static_cast<std::uint16_t>(std::clamp(((mp.x >> 8) - 48) * 1000 / 160, 20, 980)),
            static_cast<std::uint16_t>(std::clamp(((mp.y >> 8) - 80) * 1000 / 96, 40, 960)),
            id < 11u, false, owner == id};
    }
    const auto ball = match_ball_view(state);
    if (ball.x >= 48 && ball.x <= 208 && ball.y >= 80 && ball.y <= 176) {
        out.has_ball = true;
        out.ball_x = static_cast<std::uint16_t>(std::clamp((int(ball.x) - 48) * 1000 / 160, 20, 980));
        out.ball_y = static_cast<std::uint16_t>(std::clamp((int(ball.y) - 80) * 1000 / 96, 40, 960));
    }

    return out;
}

struct ClassicLiveSceneSnapshotJsonOptions {
    ClassicCt2SceneKind scene{ClassicCt2SceneKind::dribble};
    std::uint8_t stage0{0u};
    bool ct2_split_view{true};
    bool story_active{false};
    std::uint8_t anim_tick{0u};
    ClassicCameraMode camera_mode{ClassicCameraMode::fit_pitch};
    std::uint16_t camera_focus_x_8_8{static_cast<std::uint16_t>(128u << 8u)};
    ClassicLanguage language{ClassicLanguage::english};
    std::string chr_rom_path{};
    std::string texture_pack_dir{};
};

inline void append_ct2_json_escaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (const unsigned char ch : s) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20u) {
                static constexpr char kHex[] = "0123456789abcdef";
                out += "\\u00";
                out.push_back(kHex[(ch >> 4u) & 0xFu]);
                out.push_back(kHex[ch & 0xFu]);
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
}

inline std::string compact_ct2_display_path(std::string_view p, std::size_t max_len = 28u) {
    if (p.size() <= max_len) return std::string(p);
    std::string out("...");
    out.append(p.substr(p.size() - (max_len - 3u)));
    return out;
}

inline void append_ct2_u64(std::string& out, std::uint64_t val) {
    char buf[32]{};
    std::size_t pos = 0u;
    if (val == 0u) {
        out.push_back('0');
        return;
    }
    while (val > 0u && pos < 32u) {
        buf[pos++] = static_cast<char>('0' + (val % 10u));
        val /= 10u;
    }
    while (pos > 0u) {
        --pos;
        out.push_back(buf[pos]);
    }
}

inline void append_ct2_kit_json(std::string& out, const ClassicTeamKit& kit) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    const struct { const char* key; ClassicRgbaColor c; } fields[6]{
        {",\"jersey_primary\":\"#", kit.jersey_primary},
        {",\"jersey_secondary\":\"#", kit.jersey_secondary},
        {",\"shorts\":\"#", kit.shorts},
        {",\"socks\":\"#", kit.socks},
        {",\"keeper_jersey\":\"#", kit.keeper_jersey},
        {",\"keeper_accent\":\"#", kit.keeper_accent},
    };
    out += "{\"team_id\":"; append_ct2_u64(out, kit.team_id);
    for (const auto& f : fields) {
        out += f.key;
        out.push_back(kHex[(f.c.r >> 4u) & 0xFu]); out.push_back(kHex[f.c.r & 0xFu]);
        out.push_back(kHex[(f.c.g >> 4u) & 0xFu]); out.push_back(kHex[f.c.g & 0xFu]);
        out.push_back(kHex[(f.c.b >> 4u) & 0xFu]); out.push_back(kHex[f.c.b & 0xFu]);
        out.push_back('"');
    }
    out.push_back('}');
}

inline std::string serialize_classic_live_scene_snapshot_json(
    const MatchRuntimeState& state,
    const ClassicLiveSceneSnapshotJsonOptions& opts,
    const ClassicSpritePackRenderer* sprite_pack = nullptr) {
    const std::uint8_t stg0 = opts.stage0 < 34u ? opts.stage0
        : (state.session.experience ? std::min<std::uint8_t>(state.session.experience->opponent_stage, 33u) : std::uint8_t{0u});
    const std::uint8_t stg1 = static_cast<std::uint8_t>(stg0 + 1u);
    const std::uint8_t away_id = static_cast<std::uint8_t>(
        (static_cast<unsigned>(stg0) + 3u) % classic_team_kit_count);
    const ClassicTeamKit home_kit = sprite_pack ? sprite_pack->team_kit(0u, false) : default_team_kit(0u, false);
    const ClassicTeamKit away_kit = sprite_pack ? sprite_pack->team_kit(away_id, away_id == 0u) : default_team_kit(away_id, away_id == 0u);
    const auto& field = state.session.current.field;
    const auto ball = match_ball_view(state);
    const std::uint16_t ball_x8 = static_cast<std::uint16_t>(ball.x) << 8u;
    const std::uint16_t ball_y8 = static_cast<std::uint16_t>(ball.y) << 8u;

    std::string out;
    out.reserve(4096u);
    out += "{\n  \"schema\": \"captain.classic.live_scene_snapshot.v1\",\n  \"scene\": ";
    append_ct2_json_escaped(out, to_string(opts.scene));
    out += ",\n  \"scene_id\": "; append_ct2_u64(out, static_cast<std::uint8_t>(opts.scene));
    out += ",\n  \"phase\": "; append_ct2_u64(out, static_cast<std::uint16_t>(state.session.phase));
    out += ",\n  \"sequence\": "; append_ct2_u64(out, state.last_sequence);
    out += ",\n  \"anim_tick\": "; append_ct2_u64(out, opts.anim_tick);
    out += ",\n  \"ct2_split_view\": "; out += (opts.ct2_split_view ? "true" : "false");
    out += ",\n  \"story_active\": "; out += (opts.story_active ? "true" : "false");
    out += ",\n  \"stage0\": "; append_ct2_u64(out, stg0);
    out += ",\n  \"stage1\": "; append_ct2_u64(out, stg1);
    out += ",\n\n  \"teams\": {\n    \"home_team_id\": 0,\n    \"away_team_id\": "; append_ct2_u64(out, away_id);
    out += ",\n    \"possession_side\": "; append_ct2_u64(out, field.side);
    out += ",\n    \"home_possession\": "; out += (field.side == 0u ? "true" : "false");
    out += ",\n    \"home_kit\": "; append_ct2_kit_json(out, home_kit);
    out += ",\n    \"away_kit\": "; append_ct2_kit_json(out, away_kit);
    out += "\n  },\n";

    const std::uint8_t left_goals = state.session.score ? state.session.score->left_goals : std::uint8_t{0u};
    const std::uint8_t right_goals = state.session.score ? state.session.score->right_goals : std::uint8_t{0u};
    const std::uint8_t kickoff_side = state.session.score ? state.session.score->kickoff : std::uint8_t{0u};
    out += "  \"score\": {\"left_goals\": "; append_ct2_u64(out, left_goals);
    out += ", \"right_goals\": "; append_ct2_u64(out, right_goals);
    out += ", \"kickoff_side\": "; append_ct2_u64(out, kickoff_side);
    out += "},\n";

    const std::uint8_t period = (state.session.lifecycle && state.session.lifecycle->period27)
        ? *state.session.lifecycle->period27 : std::uint8_t{0u};
    out += "  \"clock\": {\"remaining\": "; append_ct2_u64(out, state.session.current.clock.remaining);
    out += ", \"period\": "; append_ct2_u64(out, period);
    out += "},\n  \"actors\": [\n";

    for (std::uint8_t id = 0u; id < 22u; ++id) {
        const bool is_gk = (id == 0u || id == 11u);
        const bool is_home = (id < 11u);
        std::uint16_t x8 = 0u, y8 = 0u;
        if (id == 0u) {
            x8 = static_cast<std::uint16_t>(50u << 8u);
            y8 = static_cast<std::uint16_t>(static_cast<std::uint16_t>(state.home_keeper_y.value_or(128u)) << 8u);
        } else if (id == 11u) {
            x8 = static_cast<std::uint16_t>(205u << 8u);
            y8 = static_cast<std::uint16_t>(128u << 8u);
        } else {
            const auto& mp = field.motion[field_motion_index(id)];
            x8 = mp.x;
            y8 = mp.y;
        }
        const auto& slot = field.roster[id];
        out += "    {\"id\": "; append_ct2_u64(out, id);
        out += ", \"team_side\": "; out += (is_home ? '0' : '1');
        out += ", \"is_keeper\": "; out += (is_gk ? "true" : "false");
        out += ", \"is_carrier\": "; out += (field.ball_owner == id ? "true" : "false");
        out += ", \"type\": "; append_ct2_u64(out, slot.type);
        out += ", \"level\": "; append_ct2_u64(out, slot.level);
        out += ", \"stamina\": "; append_ct2_u64(out, slot.stamina);
        out += ", \"x_8_8\": "; append_ct2_u64(out, x8);
        out += ", \"y_8_8\": "; append_ct2_u64(out, y8);
        out += ", \"x\": "; append_ct2_u64(out, x8 >> 8u);
        out += ", \"y\": "; append_ct2_u64(out, y8 >> 8u);
        out.push_back('}');
        if (id + 1u < 22u) out.push_back(',');
        out.push_back('\n');
    }
    out += "  ],\n  \"ball\": {\"owner\": "; append_ct2_u64(out, field.ball_owner);
    out += ", \"x\": "; append_ct2_u64(out, ball.x);
    out += ", \"y\": "; append_ct2_u64(out, ball.y);
    out += ", \"x_8_8\": "; append_ct2_u64(out, ball_x8);
    out += ", \"y_8_8\": "; append_ct2_u64(out, ball_y8);
    out += "},\n";

    const char* cam_mode_str = (opts.camera_mode == ClassicCameraMode::follow_ball) ? "follow" : "fit";
    const std::string_view lang_str = (opts.language == ClassicLanguage::arabic) ? "ar"
        : ((opts.language == ClassicLanguage::japanese) ? "ja" : "en");
    out += "  \"camera\": {\"mode\": \""; out += cam_mode_str;
    out += "\", \"focus_x_8_8\": "; append_ct2_u64(out, opts.camera_focus_x_8_8);
    out += ", \"focus_x\": "; append_ct2_u64(out, opts.camera_focus_x_8_8 >> 8u);
    out += ", \"language\": \""; out += lang_str;
    out += "\", \"right_to_left\": "; out += (is_classic_rtl(opts.language) ? "true" : "false");
    out += "},\n";

    out += "  \"graphics_sources\": {\"chr_rom_path\": ";
    append_ct2_json_escaped(out, opts.chr_rom_path);
    out += ", \"texture_pack_dir\": ";
    append_ct2_json_escaped(out, opts.texture_pack_dir);
    out += ", \"chr_tiles_loaded\": "; append_ct2_u64(out, sprite_pack ? sprite_pack->chr_tile_count() : 0u);
    out += ", \"external_sprites_loaded\": "; append_ct2_u64(out, sprite_pack ? sprite_pack->external_sprite_count() : 0u);
    out += "}\n}\n";
    return out;
}

inline bool write_classic_live_scene_snapshot_json_atomic(
    const std::filesystem::path& path,
    const MatchRuntimeState& state,
    const ClassicLiveSceneSnapshotJsonOptions& opts,
    const ClassicSpritePackRenderer* sprite_pack = nullptr,
    std::string* error_out = nullptr) noexcept {
    if (path.empty() || path.filename().empty()) {
        if (error_out) *error_out = "Empty snapshot output path";
        return false;
    }
    std::error_code ec;
    const auto parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
    if (!std::filesystem::exists(parent, ec)) {
        if (!std::filesystem::create_directories(parent, ec) || ec) {
            if (error_out) *error_out = "Cannot create snapshot output directory";
            return false;
        }
    }
    const std::string payload = serialize_classic_live_scene_snapshot_json(state, opts, sprite_pack);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
#ifdef _WIN32
    std::FILE* fp = nullptr;
    if (::_wfopen_s(&fp, tmp.c_str(), L"wb") != 0) {
        fp = nullptr;
    }
#else
    std::FILE* fp = std::fopen(tmp.c_str(), "wb");
#endif
    if (!fp) {
        if (error_out) *error_out = "Cannot open temporary snapshot JSON file";
        return false;
    }
    const std::size_t written = std::fwrite(payload.data(), 1u, payload.size(), fp);
    const int close_rc = std::fclose(fp);
    if (written != payload.size() || close_rc != 0) {
        std::filesystem::remove(tmp, ec);
        if (error_out) *error_out = "Failed writing snapshot JSON file";
        return false;
    }
    std::filesystem::remove(path, ec);
    ec.clear();
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        if (error_out) *error_out = "Cannot rename temporary snapshot JSON file";
        return false;
    }
    if (error_out) error_out->clear();
    return true;
}

} // namespace captain
