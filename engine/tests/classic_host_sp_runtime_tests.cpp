#include "classic_host_offline_extras.hpp"
#include "classic_host_duel_cutin.hpp"

#include "captain/classic_match_audio_director.hpp"
#include "captain/classic_pc_first_run_config.hpp"
#include "captain/classic_sprite_animation_timeline.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

int g_assertions = 0;
int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
    ++g_assertions;
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
    }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

struct ScopedTempDir {
    std::filesystem::path dir{};
    explicit ScopedTempDir(std::string_view tag) {
        std::error_code ec;
        const auto base = std::filesystem::temp_directory_path(ec);
        const auto stamp = std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count());
        dir = base / (std::string("captain_sp_rt_test_") + std::string(tag) + "_" + stamp);
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
    }
    ~ScopedTempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

std::string read_text_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void write_text_file(const std::filesystem::path& p, std::string_view text) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
}

std::int32_t max_abs_pcm(const std::int16_t* samples, std::size_t count) noexcept {
    std::int32_t peak = 0;
    for (std::size_t i = 0u; i < count; ++i) {
        const std::int32_t v = static_cast<std::int32_t>(samples[i]);
        const std::int32_t a = (v < 0) ? -v : v;
        if (a > peak) {
            peak = a;
        }
    }
    return peak;
}

std::unique_ptr<captain::MatchRuntimeState> make_base_match_state(
    std::uint8_t opponent_stage0,
    std::uint8_t period27,
    std::uint16_t clock_remaining) {
    auto st = std::make_unique<captain::MatchRuntimeState>();
    st->mode = captain::MatchTimingMode::provisional_demo;
    st->session.phase = captain::FieldSessionPhase::player_control;
    st->session.current.clock.remaining = clock_remaining;
    st->session.current.field.side = 0u;
    st->session.current.field.ball_owner = 10u;
    st->session.current.field.ball_x = 128u;
    st->session.current.field.ball_y = 96u;
    st->session.current.field.ball_cell = captain::field_cell_at(128u, 96u);
    for (std::size_t i = 0u; i < st->session.current.field.roster.size(); ++i) {
        auto& p = st->session.current.field.roster[i];
        p.type = static_cast<std::uint8_t>((i % 11u) + 1u);
        p.level = 10u;
        p.stamina = 400u;
    }
    st->session.experience.emplace();
    st->session.experience->opponent_stage = opponent_stage0;
    st->session.lifecycle.emplace();
    st->session.lifecycle->period27 = period27;
    st->session.score.emplace();
    st->session.score->left_goals = 0u;
    st->session.score->right_goals = 0u;
    return st;
}

void test_atomic_user_config_persistence_and_fallback() {
    using namespace captain;
    ScopedTempDir tmp("cfg");
    const std::filesystem::path unicode_sub =
        std::filesystem::path(u8"saves_\u062a\u062c\u0631\u0628\u0629_sp");
    const std::filesystem::path save_dir = tmp.dir / unicode_sub;
    const std::filesystem::path ws_root = tmp.dir;

    // 1. Missing config falls back cleanly to authentic Classic defaults.
    ClassicHostSpRuntime rt1;
    rt1.initialize(save_dir, ws_root, ClassicLanguage::english, agy::DifficultyProfileId::original);
    const auto st1 = rt1.status_snapshot();
    CHECK(st1.initialized);
    CHECK(st1.has_save_dir);
    CHECK(!st1.user_config_loaded_from_disk);
    CHECK(st1.user_config_used_fallback);
    CHECK(!st1.weather_physics_enabled);
    CHECK(st1.audio_master_gain_q12 == 3277u); // 80% of 4096

    const auto def_snap = rt1.user_config_snapshot();
    CHECK(def_snap.language == ClassicLanguage::english);
    CHECK(def_snap.window_scale == 3);
    CHECK(def_snap.aspect_mode == ClassicAspectMode::aspect_4_3);
    CHECK(def_snap.master_volume == 80u);
    CHECK(def_snap.sfx_volume == 85u);
    CHECK(!def_snap.muted);
    CHECK(!def_snap.weather_physics_opt_in);
    CHECK(!def_snap.first_run_completed);

    // 2. Atomic update & save persists classic_user_config.json with verified CRC32.
    ClassicSpUserConfigSnapshot next_cfg = def_snap;
    next_cfg.language = ClassicLanguage::arabic;
    next_cfg.fullscreen = true;
    next_cfg.window_scale = 4;
    next_cfg.aspect_mode = ClassicAspectMode::aspect_16_9;
    next_cfg.master_volume = 60u;
    next_cfg.bgm_volume = 55u;
    next_cfg.sfx_volume = 90u;
    next_cfg.muted = false;
    next_cfg.shader_preset = "ntsc_warm";
    next_cfg.weather_physics_opt_in = true;
    next_cfg.last_mod_pack = "asia-cup-story-pack";
    next_cfg.first_run_completed = true;
    CHECK(rt1.update_and_save_user_config(next_cfg));

    const std::filesystem::path cfg_file = save_dir / std::filesystem::path(kClassicUserConfigFilename);
    CHECK(std::filesystem::is_regular_file(cfg_file));
    const std::string valid_disk_json = read_text_file(cfg_file);
    CHECK(!valid_disk_json.empty());

    const auto saved_snap = rt1.user_config_snapshot();
    CHECK(saved_snap.loaded_from_disk);
    CHECK(!saved_snap.used_fallback_defaults);
    CHECK(saved_snap.verified_crc32 != 0u);
    CHECK(saved_snap.config_path == cfg_file);

    // 3. Invalid update is strictly atomic (in-memory & disk stay unchanged).
    ClassicSpUserConfigSnapshot bad_cfg = saved_snap;
    bad_cfg.window_scale = 99;
    bad_cfg.shader_preset = "../escape";
    CHECK(!rt1.update_and_save_user_config(bad_cfg));
    CHECK(rt1.user_config_snapshot().window_scale == 4);
    CHECK(rt1.user_config_snapshot().shader_preset == "ntsc_warm");
    CHECK(read_text_file(cfg_file) == valid_disk_json);

    // 4. Fresh runtime initializes from saved classic_user_config.json.
    ClassicHostSpRuntime rt2;
    rt2.initialize(save_dir, ws_root, ClassicLanguage::arabic, agy::DifficultyProfileId::hard);
    const auto loaded_snap = rt2.user_config_snapshot();
    CHECK(loaded_snap.loaded_from_disk);
    CHECK(!loaded_snap.used_fallback_defaults);
    CHECK(loaded_snap.language == ClassicLanguage::arabic);
    CHECK(loaded_snap.fullscreen);
    CHECK(loaded_snap.window_scale == 4);
    CHECK(loaded_snap.aspect_mode == ClassicAspectMode::aspect_16_9);
    CHECK(loaded_snap.master_volume == 60u);
    CHECK(loaded_snap.sfx_volume == 90u);
    CHECK(loaded_snap.shader_preset == "ntsc_warm");
    CHECK(loaded_snap.weather_physics_opt_in);
    CHECK(loaded_snap.first_run_completed);
    CHECK(loaded_snap.verified_crc32 == saved_snap.verified_crc32);
    CHECK(rt2.status_snapshot().audio_master_gain_q12 == 2458u); // 60% of 4096

    // 5. Runtime-to-config sync persists changes atomically.
    rt2.set_language(ClassicLanguage::japanese);
    rt2.set_audio_director_volumes(75u, 80u, 100u, true);
    CHECK(rt2.sync_runtime_to_user_config(true));
    ClassicHostSpRuntime rt3;
    rt3.initialize(save_dir, ws_root, ClassicLanguage::english, agy::DifficultyProfileId::original);
    CHECK(rt3.load_or_fallback_user_config());
    CHECK(rt3.user_config_snapshot().language == ClassicLanguage::japanese);
    CHECK(rt3.user_config_snapshot().master_volume == 75u);
    CHECK(rt3.user_config_snapshot().muted);
    CHECK(rt3.status_snapshot().audio_muted);

    // 6. Corrupt / truncated / CRC-mismatched JSON falls back cleanly.
    write_text_file(cfg_file, "{ \"format_version\": 1, \"language\": \"ar\" ");
    CHECK(!rt3.load_or_fallback_user_config());
    CHECK(!rt3.user_config_snapshot().loaded_from_disk);
    CHECK(rt3.user_config_snapshot().used_fallback_defaults);
    CHECK(rt3.user_config_snapshot().window_scale == 3);
    CHECK(!rt3.user_config_snapshot().weather_physics_opt_in);
    CHECK(!rt3.user_config_snapshot().muted);

    // Corrupt CRC32 checksum inside otherwise valid JSON.
    std::string tampered = valid_disk_json;
    const auto crc_pos = tampered.find("\"crc32\":\"");
    CHECK(crc_pos != std::string::npos);
    if (crc_pos != std::string::npos) {
        const std::size_t hex_idx = crc_pos + 9u;
        tampered[hex_idx] = (tampered[hex_idx] == '0') ? '1' : '0';
    }
    write_text_file(cfg_file, tampered);
    CHECK(!rt3.load_or_fallback_user_config());
    CHECK(!rt3.user_config_snapshot().loaded_from_disk);
    CHECK(rt3.user_config_snapshot().used_fallback_defaults);
    CHECK(rt3.status_snapshot().user_config_crc32 == 0u);
}

void test_audio_director_transitions_and_rain_ambience() {
    using namespace captain;
    ScopedTempDir tmp("audio");
    ClassicHostSpRuntime rt;
    rt.initialize(tmp.dir, tmp.dir, ClassicLanguage::english, agy::DifficultyProfileId::original);
    rt.set_audio_director_volumes(100u, 100u, 100u, false);
    rt.set_audio_director_headless_silent(false);

    // Stage index 0 (1-based stage 1): calm clear -> none.
    auto s_calm = make_base_match_state(0u, 0u, 180u);
    rt.on_match_started(*s_calm, ClassicLanguage::english);
    rt.sync_weather_cycle(*s_calm, ClassicLanguage::english, nullptr, false, true);
    CHECK(rt.status_snapshot().active_weather_cue == static_cast<std::uint8_t>(WeatherAmbientSfxCue::none));

    // Stage index 3 (1-based stage 4): gusty clear 1st half -> stadium_wind, then light_rain 2nd half.
    auto s0 = make_base_match_state(3u, 0u, 180u);
    rt.on_match_started(*s0, ClassicLanguage::english);
    rt.sync_weather_cycle(*s0, ClassicLanguage::english, nullptr, false, true);
    CHECK(rt.status_snapshot().active_weather_cue == static_cast<std::uint8_t>(WeatherAmbientSfxCue::stadium_wind));

    ClassicMatchStats stats0{};
    ClassicMatchStats stats1{};
    ClassicMatchFlowState flow0 = begin_classic_match_flow({});
    ClassicMatchFlowState flow1 = flow0;
    std::array<std::int16_t, 512> pcm{};

    // 1. Pass transition.
    auto s_pass = make_base_match_state(3u, 0u, 178u);
    s_pass->pass_stage = MatchPassStage::handoff;
    stats1 = record_classic_stat_event(stats0, {ClassicStatEventKind::pass_attempt, 0u, 10u, 1u, ClassicMatchPeriod::first_half, 178u});
    rt.step_audio_director(*s0, *s_pass, stats0, stats1, flow0, flow1, 16u);
    const auto after_pass = rt.status_snapshot();
    CHECK(after_pass.audio_events_routed >= 1u);
    CHECK(after_pass.audio_triggered_count >= 1u);
    CHECK(after_pass.active_sfx_slots >= 1u);
    rt.render_audio_director_mix(pcm.data(), pcm.size() / 2u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // 2. Shot transition.
    auto s_shot = make_base_match_state(3u, 0u, 176u);
    s_shot->session.shot_flight.emplace();
    auto stats2 = record_classic_stat_event(stats1, {ClassicStatEventKind::shot, 0u, 10u, 1u, ClassicMatchPeriod::first_half, 176u});
    rt.step_audio_director(*s_pass, *s_shot, stats1, stats2, flow0, flow1, 80u);
    CHECK(rt.status_snapshot().audio_events_routed > after_pass.audio_events_routed);
    const auto routed_after_shot = rt.status_snapshot().audio_events_routed;

    // 3. Goal transition (goal_roar + crowd_swell + ducking engaged).
    auto s_goal = make_base_match_state(3u, 0u, 175u);
    s_goal->session.phase = FieldSessionPhase::goal_celebration_pending;
    s_goal->session.score->left_goals = 1u;
    auto stats3 = record_classic_stat_event(stats2, {ClassicStatEventKind::goal, 0u, 10u, 1u, ClassicMatchPeriod::first_half, 175u});
    flow1 = record_classic_flow_goal(flow0, 0u);
    rt.step_audio_director(*s_shot, *s_goal, stats2, stats3, flow0, flow1, 80u);
    rt.render_audio_director_mix(pcm.data(), pcm.size() / 2u);
    const auto after_goal = rt.status_snapshot();
    CHECK(after_goal.audio_events_routed >= routed_after_shot + 2u);
    CHECK(after_goal.audio_bgm_duck_q12 < 4096u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // 4. Halftime transition.
    auto s_half = make_base_match_state(3u, 0u, 0u);
    s_half->session.phase = FieldSessionPhase::period_end;
    s_half->session.score->left_goals = 1u;
    auto flow_half = end_classic_flow_period(flow1);
    rt.step_audio_director(*s_goal, *s_half, stats3, stats3, flow1, flow_half, 100u);
    CHECK(rt.status_snapshot().audio_events_routed > after_goal.audio_events_routed);

    // 5. Rain transition in 2nd half (period27 = 1, clock = 0 -> progress 1.0 -> light_rain).
    auto s_rain = make_base_match_state(3u, 1u, 0u);
    s_rain->session.score->left_goals = 1u;
    rt.sync_weather_cycle(*s_rain, ClassicLanguage::english, nullptr, false, true);
    // Advance past any prior SFX durations so ambience channel alone proves audible rain PCM.
    for (int i = 0; i < 60; ++i) {
        rt.step_audio_director(*s_rain, *s_rain, stats3, stats3, flow_half, flow_half, 50u);
    }
    const auto after_rain = rt.status_snapshot();
    CHECK(after_rain.active_weather_cue == static_cast<std::uint8_t>(WeatherAmbientSfxCue::light_rain));
    CHECK(after_rain.active_ambience_channels >= 1u);
    rt.render_audio_director_mix(pcm.data(), pcm.size() / 2u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) > 0);

    // 6. Mute produces exact digital silence.
    rt.set_audio_director_volumes(100u, 100u, 100u, true);
    rt.render_audio_director_mix(pcm.data(), pcm.size() / 2u);
    CHECK(max_abs_pcm(pcm.data(), pcm.size()) == 0);
}

void test_deterministic_anim_timeline_and_duel_cutin() {
    using namespace captain;
    ScopedTempDir tmp("anim");
    ClassicHostSpRuntime rt_a;
    ClassicHostSpRuntime rt_b;
    rt_a.initialize(tmp.dir, tmp.dir, ClassicLanguage::english, agy::DifficultyProfileId::original);
    rt_b.initialize(tmp.dir, tmp.dir, ClassicLanguage::english, agy::DifficultyProfileId::original);

    const auto init_a = rt_a.sample_animation_timeline();
    const auto init_b = rt_b.sample_animation_timeline();
    CHECK(init_a.loaded);
    CHECK(init_a.active);
    CHECK(!init_a.timeline_mode);
    CHECK(init_a.primary.valid);
    CHECK(init_a.digest != 0u && init_a.digest == init_b.digest);

    // Step field stride animation deterministically.
    auto field_state = make_base_match_state(0u, 0u, 150u);
    for (int i = 0; i < 8; ++i) {
        rt_a.step_animation_timeline(field_state.get(), 1u);
        rt_b.step_animation_timeline(field_state.get(), 1u);
    }
    const auto stride_a = rt_a.sample_animation_timeline();
    const auto stride_b = rt_b.sample_animation_timeline();
    CHECK(!stride_a.timeline_mode);
    CHECK(stride_a.primary.frame_index == 1u);
    CHECK(stride_a.ball_spin_phase == 2u);
    CHECK(stride_a.digest == stride_b.digest);

    // Enter keeper duel cut-in phase -> split-screen duel timeline activates with beats & hitstop.
    auto duel_state = make_base_match_state(0u, 0u, 149u);
    duel_state->session.phase = FieldSessionPhase::keeper_presentation_pending;
    rt_a.step_animation_timeline(duel_state.get(), 1u);
    rt_b.step_animation_timeline(duel_state.get(), 1u);
    const auto duel_start_a = rt_a.sample_animation_timeline();
    const auto duel_start_b = rt_b.sample_animation_timeline();
    CHECK(duel_start_a.timeline_mode);
    CHECK(duel_start_a.lane_mode == static_cast<std::uint8_t>(ClassicCutInLaneMode::split_screen_duel));
    CHECK(duel_start_a.primary.valid && duel_start_a.secondary.valid);
    CHECK(duel_start_a.primary.flip_x != duel_start_a.secondary.flip_x);
    CHECK(duel_start_a.hitstop_active); // beat 0 triggers 2-tick hitstop
    CHECK(duel_start_a.shake_amplitude_q12 > 0);
    CHECK(duel_start_a.flash_alpha_q12 > 0);
    CHECK(duel_start_a.digest == duel_start_b.digest);

    // Advance across beat markers (charge_peak at tick 12, release_impact at tick 24).
    for (int i = 0; i < 28; ++i) {
        rt_a.step_animation_timeline(duel_state.get(), 1u);
        rt_b.step_animation_timeline(duel_state.get(), 1u);
    }
    const auto duel_mid_a = rt_a.sample_animation_timeline();
    const auto duel_mid_b = rt_b.sample_animation_timeline();
    CHECK(duel_mid_a.digest == duel_mid_b.digest);
    CHECK(duel_mid_a.beat_trigger_count >= 2u);
    CHECK(duel_mid_a.timeline_tick >= 20u);

    // Hitstop freezes timeline_tick deterministically until cleared.
    rt_a.trigger_animation_hitstop(3u);
    const auto frozen_before = rt_a.sample_animation_timeline();
    CHECK(frozen_before.hitstop_active);
    rt_a.step_animation_timeline(nullptr, 1u);
    const auto frozen_mid = rt_a.sample_animation_timeline();
    CHECK(frozen_mid.timeline_tick == frozen_before.timeline_tick);

    // Return to normal field play -> exits duel cut-in back to stride clip.
    rt_a.step_animation_timeline(field_state.get(), 1u);
    const auto resumed = rt_a.sample_animation_timeline();
    CHECK(!resumed.timeline_mode);
    CHECK(resumed.primary.valid);
}

void test_difficulty_original_invariance() {
    using namespace captain;
    ScopedTempDir tmp("orig");
    // Persist user config with weather_physics_opt_in=true to prove --difficulty original
    // keeps gameplay math and wet physics strictly unaffected.
    ClassicUserConfig cfg = make_default_classic_user_config();
    cfg.weather_physics_opt_in = true;
    cfg.language = ClassicLanguage::arabic;
    CHECK(save_classic_user_config_atomic(tmp.dir / kClassicUserConfigFilename, cfg) == ClassicUserConfigError::ok);

    ClassicHostSpRuntime rt;
    rt.initialize(tmp.dir, tmp.dir, ClassicLanguage::english, agy::DifficultyProfileId::original);
    rt.set_audio_director_headless_silent(true);

    auto content = std::make_unique<MatchContent>();
    content->data.emplace();
    content->data->world_step = WorldStepContent{};
    content->data->movement.emplace();
    content->data->movement->profiles.speeds.resize(16u);
    content->data->goalkeepers.skills.resize(4u);
    content->data->field_players.skills.resize(16u);
    for (auto& sk : content->data->field_players.skills) {
        sk.fill(20u);
    }
    content->data->action_menu.emplace();
    content->data->action_menu->directions[0][0] = 0u;

    auto init_state = make_base_match_state(0u, 0u, 200u);
    init_state->session.lifecycle.reset();
    init_state->session.phase = FieldSessionPhase::control_ready;
    init_state->session.action.emplace();
    init_state->session.recovery.emplace();
    init_state->session.control.emplace();
    init_state->session.scheduling.emplace();
    init_state->session.control->controlled_player = 10u;
    for (std::size_t i = 0u; i < init_state->session.current.field.roster.size(); ++i) {
        init_state->session.current.field.roster[i].type = 1u;
    }
    for (unsigned id = 1u; id <= 21u; ++id) {
        if (id == 11u) {
            continue;
        }
        auto& player = init_state->session.current.field.motion[field_motion_index(static_cast<std::uint8_t>(id))];
        player.x = static_cast<std::uint16_t>((id < 11u ? 52u : 200u) << 8u);
        player.y = static_cast<std::uint16_t>((id < 11u ? 84u : 160u) << 8u);
    }

    // Verify original_backed create_match accepts clean initial state (seed == 0, clock == 0).
    MatchConfig orig_mc{};
    orig_mc.initial = init_state->session;
    orig_mc.mode = MatchTimingMode::original_backed;
    orig_mc.seed = 0u;
    orig_mc.clock = 0u;
    auto orig_created = std::make_unique<MatchStepResult>(create_match(orig_mc, *content));
    CHECK(!orig_created->unsupported.has_value());

    // Step 12 live ticks in MatchRuntimeState and verify --difficulty original invariance.
    MatchConfig mc{};
    mc.initial = init_state->session;
    mc.seed = 0x12345678u;
    mc.clock = 0u;
    mc.mode = MatchTimingMode::provisional_demo;
    mc.ball_fraction = MatchBallFraction{5u, 9u};

    auto res_plain = std::make_unique<MatchStepResult>(create_match(mc, *content));
    auto res_observed = std::make_unique<MatchStepResult>(create_match(mc, *content));
    CHECK(!res_plain->unsupported.has_value());
    CHECK(!res_observed->unsupported.has_value());

    rt.on_match_started(res_observed->state, ClassicLanguage::english);
    const auto wr = rt.build_weather_report_view(ClassicLanguage::english);
    CHECK(!wr.wet_physics_active);

    ClassicMatchStats stats_prev{};
    ClassicMatchStats stats_next{};
    ClassicMatchFlowState flow_prev = begin_classic_match_flow({});
    ClassicMatchFlowState flow_next = flow_prev;
    ClassicBenchState bench{};

    for (std::uint64_t tick = 1u; tick <= 12u; ++tick) {
        const MatchInput in{MatchInputKind::tick, tick, 0u, 0u, MatchAction::none, std::nullopt};
        auto next_plain = std::make_unique<MatchStepResult>(step_match(res_plain->state, in, *content));
        auto next_obs = std::make_unique<MatchStepResult>(step_match(res_observed->state, in, *content));

        CHECK(next_plain->unsupported == next_obs->unsupported);
        CHECK(next_plain->state.last_sequence == next_obs->state.last_sequence);
        CHECK(next_plain->state.demo_rng == next_obs->state.demo_rng);
        CHECK(next_plain->state.random_index == next_obs->state.random_index);
        CHECK(next_plain->state.session.phase == next_obs->state.session.phase);
        CHECK(next_plain->state.session.current.clock.remaining ==
              next_obs->state.session.current.clock.remaining);
        CHECK(next_plain->state.session.current.field.ball_x ==
              next_obs->state.session.current.field.ball_x);
        CHECK(next_plain->state.session.current.field.ball_y ==
              next_obs->state.session.current.field.ball_y);
        CHECK(next_plain->state.session.current.field.ball_owner ==
              next_obs->state.session.current.field.ball_owner);
        CHECK(next_plain->state.session.current.field.side ==
              next_obs->state.session.current.field.side);
        for (std::size_t i = 0u; i < 22u; ++i) {
            CHECK(next_plain->state.session.current.field.roster[i].stamina ==
                  next_obs->state.session.current.field.roster[i].stamina);
        }

        observe_classic_match_stats_step(res_observed->state, next_obs->state, stats_next);
        sync_classic_match_flow(next_obs->state, flow_next);

        bool tut_step = false;
        bool achv_unlocked = false;
        rt.observe_live_tick(
            res_observed->state, next_obs->state,
            stats_prev, stats_next,
            flow_prev, flow_next,
            bench, bench,
            ClassicLanguage::english, static_cast<std::uint32_t>(tick),
            tut_step, achv_unlocked);
        rt.sync_weather_cycle(next_obs->state, ClassicLanguage::english, nullptr, false, true);
        rt.tick_toasts();

        stats_prev = stats_next;
        flow_prev = flow_next;
        *res_plain = std::move(*next_plain);
        *res_observed = std::move(*next_obs);
    }

    CHECK(rt.status_snapshot().anim_ticks_advanced == 12u);
    CHECK(rt.status_snapshot().audio_ticks_elapsed > 0u);
    CHECK(!rt.build_weather_report_view(ClassicLanguage::english).wet_physics_active);
}

void test_composite_self_check_contracts_preserved() {
    using namespace captain;
    auto st = make_base_match_state(0u, 0u, 180u);
    ClassicAudioMixer mixer;
    mixer.set_headless_silent(true);
    const ClassicStoryScript story = build_default_classic_story_script();
    const MatchContent empty_content{};
    const ClassicModPackSelfCheckManifestInfo minfo{};
    const std::string mod_json = build_classic_host_mod_pack_self_check_json(
        minfo, nullptr, mixer, *st,
        ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, false);

    const auto rep = build_classic_all_self_checks_report(
        nullptr, mixer, mod_json, story, empty_content, *st,
        ClassicViewportAspect::aspect_4_3, ClassicCameraMode::fit_pitch, false);
    CHECK(rep.all_checks_passed);
    CHECK(rep.first_run_ok);
    CHECK(rep.audio_director_ok);
    CHECK(rep.anim_timeline_ok);
    std::string verr;
    CHECK(validate_classic_all_self_checks_json(rep.json, verr));
    CHECK(verr.empty());
}

} // namespace

int main() {
    try {
        test_atomic_user_config_persistence_and_fallback();
        test_audio_director_transitions_and_rain_ambience();
        test_deterministic_anim_timeline_and_duel_cutin();
        test_difficulty_original_invariance();
        test_composite_self_check_contracts_preserved();
    } catch (const std::exception& ex) {
        std::cerr << "UNCAUGHT EXCEPTION: " << ex.what() << '\n';
        return 1;
    }

    std::cout << "classic_host_sp_runtime_tests: assertions=" << g_assertions
              << " failures=" << g_failures << '\n';
    return (g_failures == 0) ? 0 : 1;
}
