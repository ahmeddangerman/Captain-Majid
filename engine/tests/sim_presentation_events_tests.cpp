#include "captain/classic_host_foundation_runtime.hpp"
#include "captain/sim_presentation_events.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {

using namespace captain;

std::size_t g_checks = 0u;

void check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        throw std::runtime_error(msg);
    }
}

bool approx_eq(float a, float b, float eps = 0.01f) noexcept {
    return std::fabs(a - b) <= eps;
}

void test_all_seven_event_kinds_coords_velocity_and_immutability() {
    SimPresentationEventBus bus;
    auto prev = std::make_unique<MatchRuntimeState>();
    auto curr = std::make_unique<MatchRuntimeState>();
    MatchStepResult step{};

    // Initialize prev baseline at midfield (home #10).
    prev->last_sequence = 1u;
    prev->session.phase = FieldSessionPhase::field;
    prev->session.current.field.ball_owner = 10u;
    prev->session.current.field.ball_x = 128u;
    prev->session.current.field.ball_y = 120u;
    prev->session.score = MatchScoreContext{0u, 0u, 0u};

    check(bus.observe_step(*prev, step, true) == 0u, "baseline state step emits 0 transition events");

    // 1. ball_kick via pass trajectory launch (with signed 8.8 velocity).
    *curr = *prev;
    curr->last_sequence = 2u;
    curr->pass_stage = MatchPassStage::flight_ready;
    curr->pass_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(160u * 256u),
        static_cast<std::uint16_t>(90u * 256u),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(3u * 256)),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(-2 * 256)),
        0u,
        0u
    };
    const std::uint64_t seq_before = curr->last_sequence;
    const std::uint8_t bx_before = curr->session.current.field.ball_x;

    const std::size_t c1 = bus.observe_step(*curr, step, true);
    check(c1 == 1u, "pass flight_ready transition emits 1 ball_kick event");
    check(curr->last_sequence == seq_before && curr->session.current.field.ball_x == bx_before,
        "observe_step leaves MatchRuntimeState unmodified");
    const SimPresentationEvent& ev1 = bus.last_step_event_at(0u);
    check(ev1.kind == SimPresentationEventKind::ball_kick &&
          ev1.team_side == SimTeamSide::home &&
          ev1.actor_id == 10u &&
          ev1.step_sequence == 2u &&
          approx_eq(ev1.canvas_x, 160.0f) &&
          approx_eq(ev1.canvas_y, 90.0f) &&
          approx_eq(ev1.norm_x, 160.0f / 256.0f) &&
          approx_eq(ev1.norm_y, 90.0f / 240.0f) &&
          approx_eq(ev1.vel_x, 3.0f) &&
          approx_eq(ev1.vel_y, -2.0f),
        "ball_kick carries exact pitch/norm coords, signed velocity, actor, and team side");

    // 2. special_shot_launch.
    *curr = *prev;
    curr->last_sequence = 3u;
    curr->session.phase = FieldSessionPhase::shot_flight_pending;
    curr->session.current.field.ball_owner = 10u;
    curr->session.ball_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(200u * 256u),
        static_cast<std::uint16_t>(120u * 256u),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(6 * 256)),
        0u,
        0u,
        0u
    };
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(220u);
    curr->session.special_move_context = sm;
    const std::size_t c2 = bus.observe_step(*curr, step, true);
    check(c2 == 1u && bus.last_step_event_at(0u).kind == SimPresentationEventKind::special_shot_launch,
        "special move + shot_flight_pending emits special_shot_launch");

    // 3. keeper_save_or_deflect (away keeper #12 deflects).
    *curr = *prev;
    curr->last_sequence = 4u;
    curr->session.phase = FieldSessionPhase::keeper_punch_recovery;
    curr->session.current.field.ball_owner = 12u;
    curr->session.current.field.ball_x = 240u;
    curr->session.current.field.ball_y = 118u;
    const std::size_t c3 = bus.observe_step(*curr, step, true);
    check(c3 == 1u &&
          bus.last_step_event_at(0u).kind == SimPresentationEventKind::keeper_save_or_deflect &&
          bus.last_step_event_at(0u).team_side == SimTeamSide::away,
        "keeper punch/save transition emits keeper_save_or_deflect with away team_side");

    // 4. goal_scored (home score increases).
    *curr = *prev;
    curr->last_sequence = 5u;
    curr->session.phase = FieldSessionPhase::goal_celebration_pending;
    curr->session.score = MatchScoreContext{1u, 0u, 0u};
    curr->session.current.field.ball_x = 250u;
    curr->session.current.field.ball_y = 120u;
    const std::size_t c4 = bus.observe_step(*curr, step, true);
    check(c4 == 1u &&
          bus.last_step_event_at(0u).kind == SimPresentationEventKind::goal_scored &&
          bus.last_step_event_at(0u).team_side == SimTeamSide::home,
        "goal_celebration + score increment emits goal_scored for scoring side");

    // 5. tackle_duel_impact (pass intercepted outcome).
    *curr = *prev;
    curr->last_sequence = 6u;
    curr->session.score = MatchScoreContext{1u, 0u, 0u};
    curr->session.phase = FieldSessionPhase::field_contact_compared;
    MatchStepResult tackle_res{};
    tackle_res.pass_outcome = PassOutcome{PassOutcomeKind::intercepted, 14u, false};
    const std::size_t c5 = bus.observe_step(*curr, tackle_res, true);
    check(c5 == 1u &&
          bus.last_step_event_at(0u).kind == SimPresentationEventKind::tackle_duel_impact &&
          bus.last_step_event_at(0u).actor_id == 14u &&
          bus.last_step_event_at(0u).team_side == SimTeamSide::away,
        "tackle/intercept emits tackle_duel_impact with defender actor");

    // 6. halftime_or_fulltime_whistle.
    *curr = *prev;
    curr->last_sequence = 7u;
    curr->session.score = MatchScoreContext{1u, 0u, 0u};
    curr->session.phase = FieldSessionPhase::period_end;
    const std::size_t c6 = bus.observe_step(*curr, step, true);
    check(c6 == 1u &&
          bus.last_step_event_at(0u).kind == SimPresentationEventKind::halftime_or_fulltime_whistle,
        "period_end transition emits halftime_or_fulltime_whistle");

    // 7. pk_shot_launch.
    *curr = *prev;
    curr->last_sequence = 8u;
    curr->session.score = MatchScoreContext{1u, 0u, 0u};
    curr->session.phase = FieldSessionPhase::penalty_shootout_pending;
    ClassicOriginalPenaltyContext pk{};
    pk.stage = ClassicOriginalPenaltyStage::actions_selected;
    curr->session.original_penalty = pk;
    const std::size_t c7 = bus.observe_step(*curr, step, true);
    check(c7 == 1u &&
          bus.last_step_event_at(0u).kind == SimPresentationEventKind::pk_shot_launch,
        "penalty actions_selected transition emits pk_shot_launch");

    const SimPresentationEventSummary summary = bus.summary();
    check(summary.total_emitted == 7u && summary.recent_count == 7u,
        "summary records all 7 distinct events");
    for (std::size_t k = 0u; k < kSimEventKindCount; ++k) {
        check(summary.counts_by_kind[k] == 1u, "each of the 7 event kinds counted once");
    }
}

void test_original_mode_emits_zero_events_and_zero_ecs_mutations() {
    auto prev = std::make_unique<MatchRuntimeState>();
    auto curr = std::make_unique<MatchRuntimeState>();
    auto step = std::make_unique<MatchStepResult>();

    curr->last_sequence = 10u;
    curr->session.phase = FieldSessionPhase::goal_celebration_pending;
    curr->session.score = MatchScoreContext{1u, 0u, 0u};
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(300u);
    curr->session.special_move_context = sm;

    // 1. Direct bus check with allow_rebirth_fx == false -> 0 events.
    auto bus = std::make_unique<SimPresentationEventBus>();
    check(bus->observe_transition(*prev, *curr, *step, false) == 0u,
        "Classic Original locks SimPresentationEventBus to 0 emissions");
    check(bus->ring_count() == 0u && bus->summary().total_emitted == 0u,
        "Classic Original leaves event ring and summary untouched");

    // 2. Host runtime check in Original mode -> pixel-identical Software render-check & 0 FX.
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = true;
    cfg.canvas_width = 256;
    cfg.canvas_height = 240;
    check(rt->initialize(cfg), "Original host runtime initializes");
    rt->consume_match_step(*curr, *step, nullptr, true, 1.0f / 60.0f, true);
    check(rt->sim_event_bus().summary().total_emitted == 0u,
        "Original host runtime locks sim_event_bus to 0 even if allow_rebirth_fx arg is true");
    check(rt->ecs().particles().size() == 0u &&
          rt->ecs().shockwave_rings().size() == 0u &&
          rt->ecs().spot_lights().size() == 0u &&
          rt->ecs().point_lights().size() == 0u &&
          rt->ecs().active_camera_impulse().trauma == 0.0f,
        "Original host runtime guarantees 0 particles, 0 rings, 0 lights, 0 shake");

    ClassicRgbaSurface surf = ClassicRgbaSurface::create(256, 240, ClassicPixelFormat::rgba8888);
    surf.clear(ClassicRgbaColor{17u, 88u, 33u, 255u});
    const std::vector<std::uint8_t> before_bytes = surf.pixels;
    const ClassicPresentViewport vp = compute_present_viewport(256, 240, ClassicAspectMode::aspect_4_3);
    check(rt->render_fx_and_lighting(surf, vp, builtin_classic_shader_preset(ClassicShaderPresetId::crisp_pixel)),
        "Original mode render_fx_and_lighting succeeds");
    check(surf.pixels == before_bytes,
        "Original mode render check remains 100% pixel-identical after match step");
    rt->shutdown();
}

void test_rebirth_runtime_triggers_particles_rings_spotlights_and_shake() {
    auto rt = std::make_unique<ClassicHostFoundationRuntime>();
    ClassicFoundationHostConfig cfg;
    cfg.renderer_mode = ClassicFoundationRendererMode::sw;
    cfg.original_rules_locked = false;
    cfg.canvas_width = 256;
    cfg.canvas_height = 240;
    check(rt->initialize(cfg), "Rebirth host runtime initializes");

    auto state = std::make_unique<MatchRuntimeState>();
    state->last_sequence = 1u;
    state->session.phase = FieldSessionPhase::field;
    state->session.score = MatchScoreContext{0u, 0u, 0u};
    auto step = std::make_unique<MatchStepResult>();
    rt->consume_match_step(*state, *step, nullptr, true, 1.0f / 60.0f, false);

    // Special shot launch triggers particles, shockwave ring, directional spotlight, and camera shake!
    state->last_sequence = 2u;
    state->session.phase = FieldSessionPhase::shot_flight_pending;
    state->session.current.field.ball_owner = 10u;
    state->session.ball_trajectory = BallTrajectoryContext{
        static_cast<std::uint16_t>(180u * 256u),
        static_cast<std::uint16_t>(110u * 256u),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(5 * 256)),
        static_cast<std::uint16_t>(static_cast<std::int16_t>(-1 * 256)),
        0u,
        0u
    };
    SpecialMoveSessionContext sm{};
    sm.move_cost43f = static_cast<std::uint16_t>(240u);
    state->session.special_move_context = sm;

    rt->consume_match_step(*state, *step, nullptr, true, 1.0f / 60.0f, false);
    check(rt->sim_event_bus().summary().total_emitted >= 1u,
        "Rebirth runtime emits SimPresentationEvent");
    check(rt->ecs().particles().size() >= 28u &&
          rt->ecs().shockwave_rings().size() >= 1u &&
          rt->ecs().spot_lights().size() >= 1u &&
          rt->ecs().point_lights().size() >= 1u &&
          rt->ecs().active_camera_impulse().trauma >= 0.50f,
        "Rebirth runtime spawns particles, shockwave ring, spotlight, flash, and camera shake");

    const float initial_trauma = rt->ecs().active_camera_impulse().trauma;
    rt->ecs().step_presentation(0.20f);
    check(rt->ecs().active_camera_impulse().trauma < initial_trauma,
        "camera screen-shake trauma decays over subsequent presentation frames");
    rt->shutdown();
}

void test_match_replay_fx_recorder_ring_triggers_and_original_lock() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 10u;
    in.weather_kind_id = 4u; // stadium_snow
    in.boss_moment_triggered = true;
    in.boss_archetype_id = 4u;
    in.wind_x = -12.0f;
    in.camera_trauma = 0.65f;
    in.ball_x = 180.0f;
    in.ball_y = 92.0f;
    check(!rec->record_if_triggered(in, false) &&
          rec->keyframe_count() == 0u &&
          rec->total_recorded() == 0u,
        "Classic Original lock ensures MatchReplayFxRecorder records 0 keyframes");

    in.boss_moment_triggered = false;
    in.weather_kind_id = 0u;
    check(!rec->record_if_triggered(in, true) && rec->keyframe_count() == 0u,
        "Baseline quiet frame does not spuriously emit a keyframe");

    // Trigger 1: weather change
    in.step_sequence = 20u;
    in.weather_kind_id = 6u; // night_championship
    check(rec->record_if_triggered(in, true), "weather change triggers keyframe");

    // Quiet repeat on same weather -> skipped
    in.step_sequence = 21u;
    check(!rec->record_if_triggered(in, true), "unchanged state skips redundant keyframe");

    // Trigger 2: boss moment + custom GLSL reload + major sim event
    in.step_sequence = 30u;
    in.period_progress_pct = 45.5f;
    in.boss_moment_triggered = true;
    in.boss_archetype_id = 1u;
    in.custom_glsl_active = true;
    in.custom_glsl_revision = 1u;
    in.has_major_sim_event = true;
    check(rec->record_if_triggered(in, true), "combined triggers record single deterministic keyframe");

    // Push past 128 capacity to verify bounded ring wrap without heap allocs.
    for (std::uint64_t seq = 40u; seq < 190u; ++seq) {
        in.step_sequence = seq;
        in.boss_moment_triggered = true;
        in.boss_archetype_id = 2u;
        in.custom_glsl_revision = 1u;
        in.has_major_sim_event = false;
        check(rec->record_if_triggered(in, true), "loop boss trigger records cleanly");
    }
    check(rec->keyframe_count() == kReplayFxKeyframeCapacity &&
          rec->total_recorded() == 152u,
        "MatchReplayFxRecorder wraps cleanly at 128 keyframes");

    auto out = std::make_unique<std::array<ReplayFxKeyframe, kReplayFxKeyframeCapacity>>();
    const std::size_t copied = rec->copy_keyframes(out->data(), kReplayFxKeyframeCapacity);
    check(copied == kReplayFxKeyframeCapacity &&
          (*out)[0].step_sequence == 62u &&
          (*out)[kReplayFxKeyframeCapacity - 1u].step_sequence == 189u,
        "copy_keyframes returns oldest-to-newest bounded window");
}

void test_serialize_replay_fx_keyframes_json_determinism() {
    auto empty_rec = std::make_unique<MatchReplayFxRecorder>();
    check(serialize_replay_fx_keyframes_json(*empty_rec) ==
              "{\"schema_version\":1,\"keyframe_count\":0,\"keyframes\":[]}",
        "empty MatchReplayFxRecorder serializes deterministically");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 42u;
    in.period_progress_pct = 62.5f;
    in.weather_kind_id = 4u; // stadium_snow
    in.boss_moment_triggered = true;
    in.boss_archetype_id = 4u;
    in.custom_glsl_active = true;
    in.custom_glsl_revision = 1u;
    in.has_major_sim_event = true;
    in.wind_x = -8.5f;
    in.camera_trauma = 0.5f;
    in.ball_x = 190.0f;
    in.ball_y = 104.0f;
    check(rec->record_if_triggered(in, true), "records keyframe for deterministic JSON export");

    const std::string json_a = serialize_replay_fx_keyframes_json(*rec);
    const std::string json_b = serialize_replay_fx_keyframes_json(*rec);
    check(json_a == json_b, "serialize_replay_fx_keyframes_json output is 100% deterministic");

    const ClassicJsonParseResult parsed = parse_classic_json(json_a);
    const ClassicJsonValue* sv = parsed.ok ? parsed.root.find("schema_version") : nullptr;
    const ClassicJsonValue* kc = parsed.ok ? parsed.root.find("keyframe_count") : nullptr;
    const ClassicJsonValue* kfs = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok &&
          sv != nullptr && sv->is_integer && sv->int_value == 1 &&
          kc != nullptr && kc->is_integer && kc->int_value == 1 &&
          kfs != nullptr && kfs->type == ClassicJsonType::array && kfs->array_value.size() == 1u,
        "serialized replay FX JSON parses with schema_version=1 and keyframe_count=1");
    if (kfs == nullptr || kfs->array_value.empty()) {
        return;
    }
    const ClassicJsonValue& f0 = kfs->array_value[0];
    check(f0.find("sequence") != nullptr && f0.find("sequence")->int_value == 42 &&
          f0.find("weather") != nullptr && f0.find("weather")->string_value == "stadium_snow" &&
          f0.find("boss_archetype") != nullptr && f0.find("boss_archetype")->string_value == "stadium_snow" &&
          f0.find("custom_glsl_active") != nullptr && f0.find("custom_glsl_active")->bool_value &&
          f0.find("reasons") != nullptr && f0.find("reasons")->array_value.size() == 4u,
        "serialized replay FX keyframe contains sequence, weather, boss_archetype, custom_glsl_active, and reasons");

    ReplayFxObserveInputs in2 = in;
    in2.step_sequence = 55u;
    in2.weather_kind_id = 3u;
    in2.boss_archetype_id = 0u;
    ReplayFxObserveInputs in3 = in;
    in3.step_sequence = 80u;
    in3.weather_kind_id = 5u;
    check(rec->record_if_triggered(in2, true) && rec->record_if_triggered(in3, true),
        "records extra keyframes for filtered export check");

    std::size_t out_cnt = 0u;
    const std::string paged = serialize_replay_fx_keyframes_json_filtered(*rec, 42ull, 1u, &out_cnt);
    const ClassicJsonParseResult p_page = parse_classic_json(paged);
    const ClassicJsonValue* p_kfs = p_page.ok ? p_page.root.find("keyframes") : nullptr;
    check(out_cnt == 1u && p_page.ok &&
          p_page.root.find("keyframe_count") != nullptr &&
          p_page.root.find("keyframe_count")->int_value == 1 &&
          p_kfs != nullptr && p_kfs->array_value.size() == 1u &&
          p_kfs->array_value[0].find("sequence") != nullptr &&
          p_kfs->array_value[0].find("sequence")->int_value == 55,
        "serialize_replay_fx_keyframes_json_filtered pages strictly after since_sequence honoring limit=1");

    // Frame range [min_frame, max_frame] and reason kind filtering.
    std::size_t win_cnt = 0u;
    const std::string windowed = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, &win_cnt, 70ull, 80ull, kReplayFxReasonWeatherChange);
    const ClassicJsonParseResult p_win = parse_classic_json(windowed);
    const ClassicJsonValue* w_kfs = p_win.ok ? p_win.root.find("keyframes") : nullptr;
    check(win_cnt == 1u && p_win.ok &&
          w_kfs != nullptr && w_kfs->array_value.size() == 1u &&
          w_kfs->array_value[0].find("sequence") != nullptr &&
          w_kfs->array_value[0].find("sequence")->int_value == 80,
        "serialize_replay_fx_keyframes_json_filtered honors min_frame, max_frame, and kind reason bitmask");
}

void test_incremental_replay_fx_cursor_concatenation_and_range_parity() {
    auto rec = std::make_unique<MatchReplayFxRecorder>();
    struct KfSpec {
        std::uint64_t seq;
        std::uint8_t weather;
        bool boss;
        bool glsl_active;
        std::uint32_t glsl_rev;
        bool major;
    };
    const KfSpec specs[] = {
        {10u, 1u, false, false, 0u, false}, // weather_change
        {20u, 1u, true,  false, 0u, false}, // boss_moment
        {30u, 1u, false, true,  1u, false}, // custom_glsl_reload
        {40u, 1u, false, true,  1u, true},  // major_sim_event
        {50u, 2u, false, true,  1u, false}, // weather_change
        {60u, 2u, true,  true,  2u, true},  // boss_moment + custom_glsl_reload + major_sim_event
        {70u, 0u, false, false, 2u, false}, // weather_change + custom_glsl_reload
    };
    for (const KfSpec& sp : specs) {
        ReplayFxObserveInputs in{};
        in.step_sequence = sp.seq;
        in.weather_kind_id = sp.weather;
        in.boss_moment_triggered = sp.boss;
        in.boss_archetype_id = sp.boss ? 2u : kReplayFxBossArchetypeNone;
        in.custom_glsl_active = sp.glsl_active;
        in.custom_glsl_revision = sp.glsl_rev;
        in.has_major_sim_event = sp.major;
        check(rec->record_if_triggered(in, true), "recorded cursor parity keyframe");
    }

    auto collect_seqs = [&](std::optional<std::uint64_t> min_frame,
                            std::optional<std::uint64_t> max_frame,
                            std::optional<std::uint8_t> mask,
                            std::size_t page_limit) {
        std::vector<std::uint64_t> out;
        std::optional<std::uint64_t> cursor;
        for (int guard = 0; guard < 16; ++guard) {
            std::size_t cnt = 0u;
            const std::string page_json = serialize_replay_fx_keyframes_json_filtered(
                *rec, cursor, page_limit, &cnt, min_frame, max_frame, mask);
            const ClassicJsonParseResult p = parse_classic_json(page_json);
            const ClassicJsonValue* arr = p.ok ? p.root.find("keyframes") : nullptr;
            check(p.ok && arr != nullptr && arr->array_value.size() == cnt,
                "cursor page parses cleanly with matching count");
            if (arr == nullptr || cnt == 0u) {
                break;
            }
            for (const ClassicJsonValue& item : arr->array_value) {
                const ClassicJsonValue* sv = item.find("sequence");
                check(sv != nullptr && sv->is_integer, "page keyframe contains integer sequence");
                if (sv == nullptr) {
                    throw std::runtime_error("page keyframe missing sequence");
                }
                const std::uint64_t s = static_cast<std::uint64_t>(sv->int_value);
                out.push_back(s);
                cursor = s;
            }
            if (cnt < page_limit) {
                break;
            }
        }
        return out;
    };

    const std::vector<std::uint64_t> full_unfiltered =
        collect_seqs(std::nullopt, std::nullopt, std::nullopt, kReplayFxKeyframeCapacity);
    const std::vector<std::uint64_t> paged_limit2 =
        collect_seqs(std::nullopt, std::nullopt, std::nullopt, 2u);
    check(full_unfiltered == std::vector<std::uint64_t>({10u, 20u, 30u, 40u, 50u, 60u, 70u}) &&
          paged_limit2 == full_unfiltered,
        "cursor-paged limit=2 concatenation matches unfiltered stream losslessly");

    const std::vector<std::uint64_t> win_full =
        collect_seqs(20ull, 60ull, std::nullopt, kReplayFxKeyframeCapacity);
    const std::vector<std::uint64_t> win_paged =
        collect_seqs(20ull, 60ull, std::nullopt, 2u);
    check(win_full == std::vector<std::uint64_t>({20u, 30u, 40u, 50u, 60u}) &&
          win_paged == win_full,
        "window-constrained [20, 60] cursor pagination matches unfiltered window losslessly");

    const std::vector<std::uint64_t> boss_paged =
        collect_seqs(std::nullopt, std::nullopt, kReplayFxReasonBossMoment, 1u);
    const std::vector<std::uint64_t> glsl_paged =
        collect_seqs(std::nullopt, std::nullopt, kReplayFxReasonCustomGlslReload, 2u);
    check(boss_paged == std::vector<std::uint64_t>({20u, 60u}) &&
          glsl_paged == std::vector<std::uint64_t>({30u, 60u, 70u}),
        "kind-filtered cursor pagination isolates boss_moment and custom_glsl_reload losslessly");
}

void test_sprint16_wave_c_hd2d_replay_keyframes_and_lockout() {
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value,
        "ReplayFxKeyframe must remain trivially copyable POD");
    static_assert(sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe must stay <= 64 bytes");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 10u;
    in.hd2d_preset_id = 1u; // hd2d_diorama
    in.hd2d_preset_custom = false;
    in.hd2d_pitch_tilt_deg = 22.0f;
    in.hd2d_dof_strength = 0.45f;
    in.hd2d_ground_shadow_strength = 0.72f;

    // Classic Original (!allow_rebirth_fx) strictly bypasses HD-2D keyframe recording.
    check(!rec->record_if_triggered(in, false) && rec->keyframe_count() == 0u,
        "Sprint 16 C Classic Original strictly skips HD-2D replay keyframe recording");

    // Quiet classic_flat baseline produces zero keyframes.
    ReplayFxObserveInputs flat_in{};
    flat_in.step_sequence = 11u;
    check(!rec->record_if_triggered(flat_in, true) && rec->keyframe_count() == 0u,
        "Sprint 16 C quiet classic_flat baseline records 0 keyframes");

    // Transition to hd2d_diorama emits kReplayFxReasonHd2dCameraChange cleanly.
    in.step_sequence = 20u;
    check(rec->record_if_triggered(in, true) && rec->keyframe_count() == 1u,
        "Sprint 16 C HD-2D preset transition records keyframe");
    ReplayFxKeyframe kf1{};
    check(rec->copy_keyframes(&kf1, 1u) == 1u &&
          (kf1.reason_mask & kReplayFxReasonHd2dCameraChange) != 0u &&
          kf1.hd2d_preset_id == 1u &&
          !kf1.hd2d_preset_custom &&
          std::abs(kf1.hd2d_pitch_tilt_deg - 22.0f) < 0.001f &&
          std::abs(kf1.hd2d_dof_strength - 0.45f) < 0.001f &&
          std::abs(kf1.hd2d_ground_shadow_strength - 0.72f) < 0.001f,
        "Sprint 16 C ReplayFxKeyframe captures HD-2D preset, tilt, DoF, and shadow strength");

    // Unchanged HD-2D frame must not duplicate keyframe.
    in.step_sequence = 21u;
    check(!rec->record_if_triggered(in, true) && rec->keyframe_count() == 1u,
        "Sprint 16 C unchanged HD-2D state suppresses duplicate keyframe");

    // Custom HD-2D tilt/DoF/shadow tweak triggers another keyframe marked custom.
    in.step_sequence = 30u;
    in.hd2d_preset_custom = true;
    in.hd2d_pitch_tilt_deg = 26.5f;
    in.hd2d_dof_strength = 0.60f;
    in.hd2d_ground_shadow_strength = 0.88f;
    check(rec->record_if_triggered(in, true) && rec->keyframe_count() == 2u,
        "Sprint 16 C custom HD-2D camera tweak records second keyframe");

    std::size_t filtered_count = 0u;
    const std::string json = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, &filtered_count,
        std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
    const ClassicJsonParseResult parsed = parse_classic_json(json);
    const ClassicJsonValue* arr = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok && filtered_count == 2u && arr != nullptr && arr->array_value.size() == 2u &&
          arr->array_value[0].find("hd2d_camera_preset")->string_value == "hd2d_diorama" &&
          arr->array_value[1].find("hd2d_camera_preset")->string_value == "custom" &&
          std::abs(arr->array_value[1].find("hd2d_pitch_tilt_deg")->number_value - 26.5) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_dof_strength")->number_value - 0.60) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_ground_shadow_strength")->number_value - 0.88) < 0.01,
        "Sprint 16 C filtered replay JSON serializes HD-2D preset and custom telemetry accurately");
}

void test_sprint17_wave_c_rim_lookdev_replay_keyframes() {
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value && sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe must stay trivially copyable and <= 64B");
    static_assert(std::is_trivially_copyable<ReplayFxObserveInputs>::value && sizeof(ReplayFxObserveInputs) <= 64u,
        "ReplayFxObserveInputs must stay trivially copyable and <= 64B");
    static_assert(sizeof(MatchReplayFxRecorder) <= 8192u,
        "MatchReplayFxRecorder stack footprint must stay <= 8 KiB");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 5u;
    in.hd2d_shadow_softness_q10k = encode_replay_fx_q10k(0.65f, 0.0f, 1.0f);
    in.hd2d_ambient_contrast_q10k = encode_replay_fx_q10k(1.25f, 0.5f, 1.5f);
    in.sprite_rim_intensity_q10k = encode_replay_fx_q10k(0.75f, 0.0f, 1.0f);
    in.sprite_rim_thickness_q100 = encode_replay_fx_q100(2.5f, 0.5f, 4.0f);
    in.sprite_rim_angle_cdeg = encode_replay_fx_q100(135.0f, 0.0f, 360.0f) % 36000u;

    check(!rec->record_if_triggered(in, false) && rec->keyframe_count() == 0u,
        "Sprint 17 C Classic Original suppresses rim/lookdev keyframe recording");
    check(rec->record_if_triggered(in, true) && rec->keyframe_count() == 1u,
        "Sprint 17 C rim and look-dev activation emits ReplayFxKeyframe");

    ReplayFxKeyframe kf{};
    check(rec->copy_keyframes(&kf, 1u) == 1u &&
          (kf.reason_mask & kReplayFxReasonHd2dCameraChange) != 0u &&
          std::abs(kf.shadow_softness() - 0.65f) < 1e-3f &&
          std::abs(kf.ambient_contrast() - 1.25f) < 1e-3f &&
          std::abs(kf.sprite_rim_intensity() - 0.75f) < 1e-3f &&
          std::abs(kf.sprite_rim_thickness_px() - 2.5f) < 1e-2f &&
          std::abs(kf.sprite_rim_angle_deg() - 135.0f) < 1e-1f,
        "Sprint 17 C ReplayFxKeyframe retains quantized softness, contrast, and sprite rim metrics");

    in.step_sequence = 6u;
    check(!rec->record_if_triggered(in, true) && rec->keyframe_count() == 1u,
        "Sprint 17 C unchanged rim/lookdev state suppresses duplicate keyframes");

    in.step_sequence = 12u;
    in.sprite_rim_angle_cdeg = encode_replay_fx_q100(225.0f, 0.0f, 360.0f) % 36000u;
    check(rec->record_if_triggered(in, true) && rec->keyframe_count() == 2u,
        "Sprint 17 C rim angle morph delta triggers second keyframe");

    const std::string json = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, nullptr,
        std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
    const ClassicJsonParseResult parsed = parse_classic_json(json);
    const ClassicJsonValue* arr = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok && arr != nullptr && arr->array_value.size() == 2u &&
          std::abs(arr->array_value[1].find("hd2d_shadow_softness")->number_value - 0.65) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_ambient_contrast")->number_value - 1.25) < 0.01 &&
          std::abs(arr->array_value[1].find("sprite_rim_intensity")->number_value - 0.75) < 0.01 &&
          std::abs(arr->array_value[1].find("sprite_rim_thickness_px")->number_value - 2.5) < 0.05 &&
          std::abs(arr->array_value[1].find("sprite_rim_angle_deg")->number_value - 225.0) < 0.5,
        "Sprint 17 C filtered replay JSON serializes look-dev and rim fields cleanly");
}

void test_sprint18_wave_a_dof_bloom_replay_fx_keyframes() {
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value &&
                      sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe must stay trivially copyable and <= 64B");
    static_assert(std::is_trivially_copyable<ReplayFxObserveInputs>::value &&
                      sizeof(ReplayFxObserveInputs) <= 64u,
        "ReplayFxObserveInputs must stay trivially copyable and <= 64B");
    static_assert(sizeof(MatchReplayFxRecorder) <= 8192u,
        "MatchReplayFxRecorder stack footprint must stay <= 8 KiB");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 10u;
    RenderDofBloomSpec db{};
    db.focal_y = 0.25f;
    db.focal_band = 0.18f;
    db.bloom_threshold = 0.44f;
    db.bloom_knee = 0.36f;

    check(!rec->record_if_triggered(in, false, &db) && rec->keyframe_count() == 0u,
        "Sprint 18 A Classic Original suppresses dof_bloom keyframe recording");
    check(rec->record_if_triggered(in, true, &db) && rec->keyframe_count() == 1u,
        "Sprint 18 A active RenderDofBloomSpec emits ReplayFxKeyframe");

    ReplayFxKeyframe kf{};
    check(rec->copy_keyframes(&kf, 1u) == 1u &&
          (kf.reason_mask & kReplayFxReasonHd2dCameraChange) != 0u &&
          std::abs(kf.focal_y() - 0.25f) < 1e-3f &&
          std::abs(kf.focal_band() - 0.18f) < 1e-3f &&
          std::abs(kf.bloom_threshold() - 0.44f) < 1e-3f &&
          std::abs(kf.bloom_knee() - 0.36f) < 1e-3f,
        "Sprint 18 A ReplayFxKeyframe captures focal_y, focal_band, bloom_threshold, bloom_knee");

    in.step_sequence = 11u;
    check(!rec->record_if_triggered(in, true, &db) && rec->keyframe_count() == 1u,
        "Sprint 18 A unchanged dof_bloom suppresses duplicate keyframe");

    in.step_sequence = 15u;
    db.bloom_knee = 0.48f;
    check(rec->record_if_triggered(in, true, &db) && rec->keyframe_count() == 2u,
        "Sprint 18 A bloom_knee change emits second keyframe");

    const std::string json = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, nullptr,
        std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
    const ClassicJsonParseResult parsed = parse_classic_json(json);
    const ClassicJsonValue* arr = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok && arr != nullptr && arr->array_value.size() == 2u &&
          std::abs(arr->array_value[1].find("hd2d_focal_y")->number_value - 0.25) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_focal_band")->number_value - 0.18) < 0.01 &&
          std::abs(arr->array_value[1].find("bloom_threshold")->number_value - 0.44) < 0.01 &&
          std::abs(arr->array_value[1].find("bloom_knee")->number_value - 0.48) < 0.01,
        "Sprint 18 A filtered replay JSON serializes hd2d_focal_y, hd2d_focal_band, bloom_threshold, bloom_knee");
}

void test_sprint18_wave_b_color_grade_replay_fx_keyframes() {
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value &&
                      sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe must stay trivially copyable and <= 64B");
    static_assert(std::is_trivially_copyable<ReplayFxObserveInputs>::value &&
                      sizeof(ReplayFxObserveInputs) <= 64u,
        "ReplayFxObserveInputs must stay trivially copyable and <= 64B");
    static_assert(sizeof(MatchReplayFxRecorder) <= 8192u,
        "MatchReplayFxRecorder stack footprint must stay <= 8 KiB");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 20u;
    RenderColorGradeSpec cg{};
    cg.vignette_strength = 0.45f;
    cg.shadow_tint_r = 0.42f;
    cg.shadow_tint_g = 0.62f;
    cg.shadow_tint_b = 0.96f;
    cg.saturation = 1.38f;
    cg.contrast = 1.22f;

    check(!rec->record_if_triggered(in, false, nullptr, &cg) && rec->keyframe_count() == 0u,
        "Sprint 18 B Classic Original suppresses color_grade keyframe recording");
    check(rec->record_if_triggered(in, true, nullptr, &cg) && rec->keyframe_count() == 1u,
        "Sprint 18 B active RenderColorGradeSpec emits ReplayFxKeyframe");

    ReplayFxKeyframe kf{};
    check(rec->copy_keyframes(&kf, 1u) == 1u &&
          (kf.reason_mask & kReplayFxReasonHd2dCameraChange) != 0u &&
          std::abs(kf.vignette_strength() - 0.45f) < 1e-3f &&
          std::abs(kf.shadow_tint_r() - 0.42f) < 1e-3f &&
          std::abs(kf.shadow_tint_g() - 0.62f) < 1e-3f &&
          std::abs(kf.shadow_tint_b() - 0.96f) < 1e-3f &&
          std::abs(kf.saturation() - 1.38f) < 2e-3f &&
          std::abs(kf.contrast() - 1.22f) < 1e-3f,
        "Sprint 18 B ReplayFxKeyframe captures vignette_strength, shadow_tint_rgb, saturation, contrast");

    in.step_sequence = 21u;
    check(!rec->record_if_triggered(in, true, nullptr, &cg) && rec->keyframe_count() == 1u,
        "Sprint 18 B unchanged color_grade suppresses duplicate keyframe");

    in.step_sequence = 26u;
    cg.saturation = 0.65f;
    check(rec->record_if_triggered(in, true, nullptr, &cg) && rec->keyframe_count() == 2u,
        "Sprint 18 B saturation change emits second keyframe");

    const std::string json = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, nullptr,
        std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
    const ClassicJsonParseResult parsed = parse_classic_json(json);
    const ClassicJsonValue* arr = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok && arr != nullptr && arr->array_value.size() == 2u &&
          std::abs(arr->array_value[1].find("hd2d_vignette_strength")->number_value - 0.45) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_shadow_tint_r")->number_value - 0.42) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_shadow_tint_g")->number_value - 0.62) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_shadow_tint_b")->number_value - 0.96) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_color_saturation")->number_value - 0.65) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_color_contrast")->number_value - 1.22) < 0.01,
        "Sprint 18 B filtered replay JSON serializes hd2d_vignette_strength, shadow_tint_r/g/b, saturation, contrast");
}

void test_sprint18_wave_c_atmosphere_replay_fx_keyframes() {
    static_assert(std::is_trivially_copyable<ReplayFxKeyframe>::value &&
                      sizeof(ReplayFxKeyframe) <= 64u,
        "ReplayFxKeyframe must stay trivially copyable and <= 64B");
    static_assert(std::is_trivially_copyable<ReplayFxObserveInputs>::value &&
                      sizeof(ReplayFxObserveInputs) <= 64u,
        "ReplayFxObserveInputs must stay trivially copyable and <= 64B");
    static_assert(sizeof(MatchReplayFxRecorder) <= 8192u,
        "MatchReplayFxRecorder stack footprint must stay <= 8 KiB");

    auto rec = std::make_unique<MatchReplayFxRecorder>();
    ReplayFxObserveInputs in{};
    in.step_sequence = 30u;
    RenderAtmosphereSpec at{};
    at.sky_horizon_mix = 0.62f;
    at.sun_shaft_intensity = 0.74f;
    at.sun_azimuth_deg = 128.0f;
    at.weather_sheen = 0.56f;

    check(!rec->record_if_triggered(in, false, nullptr, nullptr, &at) && rec->keyframe_count() == 0u,
        "Sprint 18 C Classic Original suppresses atmosphere keyframe recording");
    check(rec->record_if_triggered(in, true, nullptr, nullptr, &at) && rec->keyframe_count() == 1u,
        "Sprint 18 C active RenderAtmosphereSpec emits ReplayFxKeyframe");

    ReplayFxKeyframe kf{};
    check(rec->copy_keyframes(&kf, 1u) == 1u &&
          (kf.reason_mask & kReplayFxReasonHd2dCameraChange) != 0u &&
          std::abs(kf.sky_horizon_mix() - 0.62f) < 1e-3f &&
          std::abs(kf.sun_shaft_intensity() - 0.74f) < 1e-3f &&
          std::abs(kf.sun_azimuth_deg() - 128.0f) < 0.1f &&
          std::abs(kf.weather_sheen() - 0.56f) < 1e-3f,
        "Sprint 18 C ReplayFxKeyframe captures sky_horizon_mix, sun_shaft_intensity, sun_azimuth_deg, weather_sheen");

    in.step_sequence = 31u;
    check(!rec->record_if_triggered(in, true, nullptr, nullptr, &at) && rec->keyframe_count() == 1u,
        "Sprint 18 C unchanged atmosphere suppresses duplicate keyframe");

    in.step_sequence = 36u;
    at.sun_azimuth_deg = 215.0f;
    check(rec->record_if_triggered(in, true, nullptr, nullptr, &at) && rec->keyframe_count() == 2u,
        "Sprint 18 C sun_azimuth_deg delta emits second keyframe");

    const std::string json = serialize_replay_fx_keyframes_json_filtered(
        *rec, std::nullopt, kReplayFxKeyframeCapacity, nullptr,
        std::nullopt, std::nullopt, kReplayFxReasonHd2dCameraChange);
    const ClassicJsonParseResult parsed = parse_classic_json(json);
    const ClassicJsonValue* arr = parsed.ok ? parsed.root.find("keyframes") : nullptr;
    check(parsed.ok && arr != nullptr && arr->array_value.size() == 2u &&
          std::abs(arr->array_value[1].find("hd2d_sky_horizon_mix")->number_value - 0.62) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_sun_shaft_intensity")->number_value - 0.74) < 0.01 &&
          std::abs(arr->array_value[1].find("hd2d_sun_azimuth_deg")->number_value - 215.0) < 0.5 &&
          std::abs(arr->array_value[1].find("hd2d_weather_sheen")->number_value - 0.56) < 0.01,
        "Sprint 18 C filtered replay JSON serializes hd2d_sky_horizon_mix, sun_shaft_intensity, sun_azimuth_deg, weather_sheen");
}

} // namespace

int main() {
    try {
        test_all_seven_event_kinds_coords_velocity_and_immutability();
        test_original_mode_emits_zero_events_and_zero_ecs_mutations();
        test_rebirth_runtime_triggers_particles_rings_spotlights_and_shake();
        test_match_replay_fx_recorder_ring_triggers_and_original_lock();
        test_serialize_replay_fx_keyframes_json_determinism();
        test_incremental_replay_fx_cursor_concatenation_and_range_parity();
        test_sprint16_wave_c_hd2d_replay_keyframes_and_lockout();
        test_sprint17_wave_c_rim_lookdev_replay_keyframes();
        test_sprint18_wave_a_dof_bloom_replay_fx_keyframes();
        test_sprint18_wave_b_color_grade_replay_fx_keyframes();
        test_sprint18_wave_c_atmosphere_replay_fx_keyframes();
        return g_checks > 0u ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
