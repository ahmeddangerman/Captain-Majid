#include "captain/classic_sprite_animation_timeline.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <string_view>

namespace {
std::atomic<bool> g_track_allocs{false};
std::atomic<std::size_t> g_alloc_count{0u};
} // namespace

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new(std::size_t size) {
    if (g_track_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1u, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0u ? 1u : size);
    if (!ptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

#ifdef _MSC_VER
_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(size) _VCRT_ALLOCATOR
#endif
void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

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

bool is_single_line_json_obj(std::string_view s) noexcept {
    if (s.size() < 2u || s.front() != '{' || s.back() != '}') {
        return false;
    }
    for (char c : s) {
        if (c == '\n' || c == '\r') {
            return false;
        }
    }
    return true;
}

void test_json_roundtrip_and_strict_validation() {
    const auto pack = captain::build_minimal_synthetic_anim_timeline_pack();
    std::string err;
    CHECK(captain::validate_classic_anim_timeline_mod_pack(pack, &err));
    CHECK(err.empty());

    const std::string json = captain::serialize_classic_anim_timeline_mod_json(pack);
    CHECK(is_single_line_json_obj(json));

    captain::ClassicAnimTimelineModPack parsed{};
    CHECK(captain::parse_classic_anim_timeline_mod_json(json, parsed, &err));
    CHECK(err.empty());
    CHECK(parsed.pack_id == pack.pack_id);
    CHECK(parsed.sheets.size() == pack.sheets.size());
    CHECK(parsed.clips.size() == pack.clips.size());
    CHECK(parsed.timelines.size() == pack.timelines.size());
    CHECK(captain::serialize_classic_anim_timeline_mod_json(parsed) == json);

    // Atomic rollback checks on bad inputs.
    captain::ClassicAnimTimelineModPack sentinel = pack;
    const auto assert_rejected = [&](std::string_view bad_json) {
        std::string parse_err;
        const bool ok = captain::parse_classic_anim_timeline_mod_json(bad_json, sentinel, &parse_err);
        CHECK(!ok);
        CHECK(!parse_err.empty());
        CHECK(captain::serialize_classic_anim_timeline_mod_json(sentinel) == json);
    };

    // Out-of-bounds X + W > sheet_width
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64}],"
        "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":48,\"y\":0,\"w\":32,\"h\":16,"
        "\"duration_ticks\":4}]}]}");
    // Out-of-bounds Y + H > sheet_height
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64}],"
        "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,\"y\":50,\"w\":16,\"h\":16,"
        "\"duration_ticks\":4}]}]}");
    // Zero duration_ticks rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64}],"
        "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,\"y\":0,\"w\":16,\"h\":16,"
        "\"duration_ticks\":0}]}]}");
    // Unknown sheet_id rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64}],"
        "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"missing\",\"x\":0,\"y\":0,\"w\":16,\"h\":16,"
        "\"duration_ticks\":4}]}]}");
    // Duplicate JSON key rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"pack_id\":\"p2\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,"
        "\"sheet_height\":64}],\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,"
        "\"y\":0,\"w\":16,\"h\":16,\"duration_ticks\":4}]}]}");
    // Unknown field rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"extra\":1,\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,"
        "\"sheet_height\":64}],\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,"
        "\"y\":0,\"w\":16,\"h\":16,\"duration_ticks\":4}]}]}");
    // Trailing content rejected
    assert_rejected(json + " trailing");
    // Unsafe image path rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64,"
        "\"image_path\":\"../secret.png\"}],\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\","
        "\"x\":0,\"y\":0,\"w\":16,\"h\":16,\"duration_ticks\":4}]}]}");
    // Non-60 target_fps rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"target_fps\":30,\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,"
        "\"sheet_height\":64}],\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,"
        "\"y\":0,\"w\":16,\"h\":16,\"duration_ticks\":4}]}]}");
    // Beat marker trigger_tick >= total_duration_ticks rejected
    assert_rejected(
        "{\"pack_id\":\"p\",\"sheets\":[{\"sheet_id\":\"s\",\"sheet_width\":64,\"sheet_height\":64}],"
        "\"clips\":[{\"clip_id\":\"c\",\"frames\":[{\"sheet_id\":\"s\",\"x\":0,\"y\":0,\"w\":16,\"h\":16,"
        "\"duration_ticks\":4}]}],\"timelines\":[{\"timeline_id\":\"t\",\"lane_mode\":\"single\","
        "\"total_duration_ticks\":10,\"primary_clip_id\":\"c\",\"beat_markers\":[{\"kind\":\"duel_clash\","
        "\"trigger_tick\":10}]}]}");

    // Overflow-safe C++ validation check: x + w overflows int32 if added naively.
    captain::ClassicAnimTimelineModPack overflow_pack = pack;
    overflow_pack.clips[0].frames[0].x = std::numeric_limits<std::int32_t>::max() - 4;
    overflow_pack.clips[0].frames[0].w = 16;
    CHECK(!captain::validate_classic_anim_timeline_mod_pack(overflow_pack, &err));
}

void test_q12_interpolation_and_playback_modes() {
    CHECK(captain::classic_anim_lerp_q12(0, 4096, 0) == 0);
    CHECK(captain::classic_anim_lerp_q12(0, 4096, 2048) == 2048);
    CHECK(captain::classic_anim_lerp_q12(0, 4096, 4096) == 4096);
    CHECK(captain::classic_anim_lerp_q12(0, 4096, -500) == 0);
    CHECK(captain::classic_anim_lerp_q12(0, 4096, 9999) == 4096);
    CHECK(captain::classic_anim_lerp_q12(-8192, 8192, 1024) == -4096);
    CHECK(captain::classic_anim_lerp_q12(-10000000, 10000000, 2048) == 0);

    captain::ClassicAnimTimelineModPack pack = captain::build_minimal_synthetic_anim_timeline_pack();
    // Add a 'once' clip with step + linear frames.
    captain::ClassicAnimClipDef once_clip{};
    once_clip.clip_id = "once_clip";
    once_clip.playback_mode = captain::ClassicAnimPlaybackMode::once;
    once_clip.frames.push_back({"synthetic_sheet", 0, 32, 16, 16, 4u, 8, 16, 0, 0, 4096, 4096, 4096, false,
                                captain::ClassicAnimInterpMode::step});
    once_clip.frames.push_back({"synthetic_sheet", 16, 32, 16, 16, 4u, 8, 16, 4096, 0, 8192, 4096, 2048, true,
                                captain::ClassicAnimInterpMode::linear});
    once_clip.frames.push_back({"synthetic_sheet", 32, 32, 16, 16, 4u, 8, 16, 8192, 0, 4096, 4096, 0, false,
                                captain::ClassicAnimInterpMode::linear});
    pack.clips.push_back(once_clip);

    captain::ClassicSpriteAnimTimelinePlayer player;
    CHECK(player.load_mod_pack(pack));
    CHECK(player.play_clip("once_clip"));

    // Tick 2: inside frame 0 (step interpolation holds frame 0 values even at frame_progress_q12=2048).
    player.advance(2u);
    auto p = player.sample_pose();
    CHECK(p.primary.frame_index == 0u);
    CHECK(p.primary.frame_progress_q12 == 2048);
    CHECK(p.primary.offset_x_q12 == 0);
    CHECK(p.primary.scale_x_q12 == 4096);
    CHECK(!p.completed);

    // Tick 6: halfway through frame 1 (linear interpolation between frame 1 and frame 2, frame 1 has flip_x=true).
    player.advance(4u);
    p = player.sample_pose();
    CHECK(p.primary.frame_index == 1u);
    CHECK(p.primary.next_frame_index == 2u);
    CHECK(p.primary.frame_progress_q12 == 2048);
    CHECK(p.primary.offset_x_q12 == 6144);
    CHECK(p.primary.scale_x_q12 == 6144);
    CHECK(p.primary.opacity_q12 == 1024);
    CHECK(p.primary.flip_x);
    CHECK(p.primary.anchor_x == 8); // 16 - 8

    // Advance past end (huge delta for overflow safety).
    player.advance(0xFFFFFFFFu);
    p = player.sample_pose();
    CHECK(p.completed);
    CHECK(p.primary.frame_index == 2u);
    CHECK(p.primary.frame_progress_q12 == 4096);
    CHECK(p.primary.clip_progress_q12 == 4096);

    // Ping-pong 3-frame sequence check: frames 0 (4t), 1 (4t), 2 (4t) -> 0 -> 1 -> 2 -> 1 -> 0.
    CHECK(player.play_clip("synthetic_guard"));
    CHECK(player.sample_pose().primary.frame_index == 0u);
    player.advance(4u);
    CHECK(player.sample_pose().primary.frame_index == 1u);
    player.advance(4u);
    CHECK(player.sample_pose().primary.frame_index == 2u);
    player.advance(4u);
    CHECK(player.sample_pose().primary.frame_index == 1u);
    CHECK(player.sample_pose().primary.next_frame_index == 0u);
    player.advance(4u);
    CHECK(player.sample_pose().primary.frame_index == 0u);
}

void test_hitstop_flip_x_and_ball_spin() {
    captain::ClassicSpriteAnimTimelinePlayer player;
    CHECK(player.load_minimal_synthetic_pack());
    CHECK(player.play_clip("synthetic_stride"));

    player.advance(3u);
    const auto pre_hs = player.sample_pose();
    CHECK(pre_hs.primary.frame_index == 0u);
    CHECK(pre_hs.primary.frame_progress_q12 == 2048);
    CHECK(pre_hs.primary.offset_x_q12 == 2048);
    CHECK(pre_hs.ball_spin_phase == 0u);

    player.set_primary_facing_flip_x(true);
    player.trigger_hitstop(5u);
    player.advance(3u);
    const auto mid_hs = player.sample_pose();
    CHECK(mid_hs.hitstop_active);
    CHECK(mid_hs.hitstop_remaining_ticks == 2u);
    CHECK(mid_hs.primary.flip_x);
    CHECK(mid_hs.primary.offset_x_q12 == -2048);
    CHECK(mid_hs.primary.frame_index == pre_hs.primary.frame_index);
    CHECK(mid_hs.primary.frame_progress_q12 == pre_hs.primary.frame_progress_q12);
    CHECK(mid_hs.ball_spin_phase == 0u);

    // 2 remaining hitstop ticks + 5 active ticks -> total clip tick = 8, ball_spin_phase = 8/4 = 2.
    player.advance(7u);
    const auto post_hs = player.sample_pose();
    CHECK(!post_hs.hitstop_active);
    CHECK(post_hs.primary.frame_index == 1u);
    CHECK(post_hs.ball_spin_phase == 2u);

    // 2x ball spin speed check.
    player.reset_playback();
    CHECK(player.play_clip("synthetic_stride"));
    player.set_ball_spin_speed_q12(8192);
    player.advance(2u);
    CHECK(player.sample_pose().ball_spin_phase == 1u);
    player.advance(2u);
    CHECK(player.sample_pose().ball_spin_phase == 2u);
    player.advance(2u);
    CHECK(player.sample_pose().ball_spin_phase == 3u);
    player.advance(2u);
    CHECK(player.sample_pose().ball_spin_phase == 0u);
}

void test_cutin_timeline_step_invariance_and_beats() {
    captain::ClassicSpriteAnimTimelinePlayer p_step;
    captain::ClassicSpriteAnimTimelinePlayer p_bulk;
    CHECK(p_step.load_minimal_synthetic_pack());
    CHECK(p_bulk.load_minimal_synthetic_pack());
    CHECK(p_step.play_timeline("synthetic_duel_cutin"));
    CHECK(p_bulk.play_timeline("synthetic_duel_cutin"));

    // Tick 0 fires duel_clash with hitstop=2.
    const auto t0 = p_step.sample_pose();
    CHECK(t0.timeline_mode);
    CHECK(t0.lane_mode == captain::ClassicCutInLaneMode::split_screen_duel);
    CHECK(t0.active_beat == captain::ClassicCutInBeatMarkerKind::duel_clash);
    CHECK(t0.hitstop_active);
    CHECK(t0.hitstop_remaining_ticks == 2u);
    CHECK(t0.primary.valid && !t0.primary.flip_x);
    CHECK(t0.secondary.valid && t0.secondary.flip_x);

    // Verify step-by-step == bulk jump across hitstops and all 4 beat markers.
    std::uint8_t seen_beats = captain::classic_cutin_beat_bit(t0.active_beat);
    for (int i = 0; i < 60; ++i) {
        p_step.advance(1u);
        const auto s = p_step.sample_pose();
        seen_beats |= s.triggered_beat_mask;
    }
    p_bulk.advance(60u);
    const auto s_step_end = p_step.sample_pose();
    const auto s_bulk_end = p_bulk.sample_pose();
    CHECK(s_step_end.digest == s_bulk_end.digest);
    CHECK(s_step_end.completed);
    CHECK(s_step_end.beat_trigger_count == 4u);
    CHECK(s_step_end.active_beat == captain::ClassicCutInBeatMarkerKind::keeper_dive_stretch);

    const std::uint8_t all_four =
        captain::classic_cutin_beat_bit(captain::ClassicCutInBeatMarkerKind::duel_clash) |
        captain::classic_cutin_beat_bit(captain::ClassicCutInBeatMarkerKind::charge_peak) |
        captain::classic_cutin_beat_bit(captain::ClassicCutInBeatMarkerKind::release_impact) |
        captain::classic_cutin_beat_bit(captain::ClassicCutInBeatMarkerKind::keeper_dive_stretch);
    CHECK((seen_beats & all_four) == all_four);

    // Verify looping timeline with zero beats and huge UINT32_MAX advance does not hang or overflow.
    captain::ClassicAnimTimelineModPack loop_pack = captain::build_minimal_synthetic_anim_timeline_pack();
    captain::ClassicCutInTimelineDef loop_no_beats{};
    loop_no_beats.timeline_id = "loop_no_beats";
    loop_no_beats.lane_mode = captain::ClassicCutInLaneMode::single;
    loop_no_beats.total_duration_ticks = 12u;
    loop_no_beats.loop = true;
    loop_no_beats.primary_clip_id = "synthetic_stride";
    loop_pack.timelines.push_back(loop_no_beats);

    captain::ClassicCutInTimelineDef loop_with_beats = loop_pack.timelines[0];
    loop_with_beats.timeline_id = "loop_with_beats";
    loop_with_beats.loop = true;
    loop_pack.timelines.push_back(loop_with_beats);

    captain::ClassicSpriteAnimTimelinePlayer loop_p1;
    captain::ClassicSpriteAnimTimelinePlayer loop_p2;
    CHECK(loop_p1.load_mod_pack(loop_pack));
    CHECK(loop_p2.load_mod_pack(loop_pack));

    CHECK(loop_p1.play_timeline("loop_no_beats"));
    loop_p1.advance(0xFFFFFFFFu);
    CHECK(loop_p1.sample_pose().active);

    // Verify loop_with_beats step invariance over 150 ticks (multiple loops + hitstops).
    CHECK(loop_p1.play_timeline("loop_with_beats"));
    CHECK(loop_p2.play_timeline("loop_with_beats"));
    for (int i = 0; i < 150; ++i) {
        loop_p1.advance(1u);
    }
    loop_p2.advance(150u);
    CHECK(loop_p1.sample_pose().digest == loop_p2.sample_pose().digest);
    CHECK(loop_p1.sample_pose().beat_trigger_count == loop_p2.sample_pose().beat_trigger_count);

    // Huge advance on looping timeline with hitstop beats completes in O(1).
    loop_p2.advance(0xFFFFFFFFu);
    CHECK(loop_p2.sample_pose().active);
}

void test_zero_alloc_hot_loop() {
    captain::ClassicSpriteAnimTimelinePlayer player;
    CHECK(player.load_minimal_synthetic_pack());
    CHECK(player.play_clip("synthetic_stride"));

    g_alloc_count.store(0u, std::memory_order_relaxed);
    g_track_allocs.store(true, std::memory_order_release);

    std::uint64_t acc_digest = 0u;
    for (int i = 0; i < 1000; ++i) {
        if (i == 250) {
            player.trigger_hitstop(4u);
            player.set_primary_facing_flip_x(true);
            player.set_ball_spin_speed_q12(8192);
        }
        if (i == 500) {
            (void)player.play_timeline("synthetic_duel_cutin");
        }
        player.advance(1u);
        const auto pose = player.sample_pose();
        acc_digest ^= pose.digest;
    }

    g_track_allocs.store(false, std::memory_order_release);
    const std::size_t allocs = g_alloc_count.load(std::memory_order_acquire);
    CHECK(allocs == 0u);
    CHECK(acc_digest != 0u);
    std::cout << "[ZERO_ALLOC_PASS] allocs=" << allocs << " frames=1000 digest=0x"
              << std::hex << acc_digest << std::dec << '\n';
}

void test_self_check_json() {
    const std::string s1 = captain::run_classic_anim_timeline_self_check_json();
    const std::string s2 = captain::run_classic_anim_timeline_self_check_json();
    CHECK(is_single_line_json_obj(s1));
    CHECK(s1 == s2);
    CHECK(s1.find("\"all_checks_passed\":true") != std::string::npos);
    CHECK(s1.find("\"digest\":\"0x") != std::string::npos);
    std::cout << "[SELF_CHECK] " << s1 << '\n';
}

} // namespace

int main() {
    test_json_roundtrip_and_strict_validation();
    test_q12_interpolation_and_playback_modes();
    test_hitstop_flip_x_and_ball_spin();
    test_cutin_timeline_step_invariance_and_beats();
    test_zero_alloc_hot_loop();
    test_self_check_json();

    std::cout << "[TEST_SUMMARY] assertions=" << g_assertions
              << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
