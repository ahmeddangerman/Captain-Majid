#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

// Authoring/preview data only: no ROM loading, filesystem access, wall clock,
// renderer, audio device, or claim of original-game scene timing/parity.
using SceneTick = std::int32_t;
enum class SceneLayerKind { background, speed_lines, character_sprite, portrait, overlay_fx };
enum class SceneEasing { step, linear };

struct SceneText {
    std::string en;
    std::string ar; // Logical UTF-8 order. Render with RTL bidi/shaping; never reverse bytes.
    std::string ja;
};

struct SceneLayerKeyframe {
    SceneTick tick = 0;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t scale_bp = 10000;
    std::int32_t opacity_bp = 10000;
    bool flip_x = false;
    bool flip_y = false;
    std::int32_t frame_index = 0;
    SceneEasing easing = SceneEasing::step; // Outgoing segment; discrete fields always step.
};

struct SceneLayerTrack {
    std::string id;
    SceneLayerKind kind = SceneLayerKind::background;
    std::string asset_path;
    std::vector<SceneLayerKeyframe> keyframes;
};

struct SceneCameraKeyframe {
    SceneTick tick = 0;
    std::int32_t pan_x = 0;
    std::int32_t pan_y = 0;
    std::int32_t zoom_bp = 10000;
    std::int32_t shake_amplitude = 0;
    std::int32_t flash_alpha = 0; // Basis points, 0..10000.
    SceneEasing easing = SceneEasing::step;
};

struct SceneAudioCue {
    std::string id;
    SceneTick tick = 0;
    std::string bgm_cue; // Optional assets/... audio path; last cue at/before tick wins.
    std::string sfx_cue; // Optional assets/... audio path; fires only at its exact tick.
};

struct SceneChoice {
    std::string id;
    SceneText label;
    std::string target_id; // Named marker within this document; cycles are legal.
};

struct SceneDialogueCue {
    std::string id;
    SceneTick start_tick = 0;
    SceneTick end_tick = 1; // Half-open [start_tick, end_tick); overlapping cues are legal.
    SceneText speaker;
    SceneText text;
    std::vector<SceneChoice> choices;
};

struct SceneMarker {
    std::string id;
    SceneTick tick = 0;
};

struct SceneDocument {
    std::uint32_t format_version = 1;
    std::string id;
    SceneTick duration_ticks = 1; // Valid frame ticks: [0, duration_ticks).
    std::int32_t fps = 60; // Metadata only (1..240); the caller supplies discrete ticks.
    std::vector<SceneLayerTrack> layers; // Stable back-to-front painter order.
    std::vector<SceneCameraKeyframe> camera_track;
    std::vector<SceneAudioCue> audio_cues; // Nondecreasing ticks; ties retain document order.
    std::vector<SceneDialogueCue> dialogue_cues; // Nondecreasing start ticks.
    std::vector<SceneMarker> markers;
};

struct SceneResolvedLayer {
    std::string id;
    SceneLayerKind kind = SceneLayerKind::background;
    std::string asset_path;
    bool visible = false; // Hidden before the first keyframe (or with zero opacity).
    SceneLayerKeyframe value;
};

struct SceneResolvedCamera {
    SceneCameraKeyframe value;
    std::int32_t shake_x = 0;
    std::int32_t shake_y = 0;
    std::int32_t resolved_pan_x = 0;
    std::int32_t resolved_pan_y = 0;
};

struct SceneResolvedDialogue {
    SceneDialogueCue cue;
    bool en_rtl = false;
    bool ar_rtl = true;
    bool ja_rtl = false;
};

struct SceneSnapshot {
    std::string scene_id;
    SceneTick tick = 0;
    std::vector<SceneResolvedLayer> layers;
    SceneResolvedCamera camera;
    std::string active_bgm;
    std::vector<SceneAudioCue> audio_cues; // Events at tick, not a cumulative event history.
    std::vector<SceneResolvedDialogue> dialogue;
};

// Strict validation never sorts/repairs input. Keys are strictly increasing.
// Numeric bounds: duration <= 1e9, coordinates +/-1e6, scale/zoom 1..100000,
// opacity/flash 0..10000, shake 0..100000, frame_index 0..1e6.
// At most 10000 records total (tracks, keys, cues, choices, markers); IDs are
// nonblank UTF-8 without ASCII whitespace, <=128 bytes, unique per collection.
// Dialogue text and choice labels require nonblank EN/AR/JA; speakers are optional.
// Assets use normalized ASCII assets/... paths and image/audio extension allowlists.
// No file is opened; validation cannot attest to an asset's provenance/content.
bool validate_scene_document(const SceneDocument& document, std::string& error);

// Integer interpolation: a + (b-a)*(tick-a.tick)/(b.tick-a.tick), division
// truncates toward zero, int64 intermediates. Last keys hold to the end.
// Camera shake is a stateless four-tick pattern (+A,0),(0,-A),(-A,0),(0,+A),
// indexed by absolute scene tick; it never changes authored pan coordinates.
// Invalid documents throw invalid_argument; invalid ticks throw out_of_range.
SceneSnapshot evaluate_scene_at_tick(const SceneDocument& document, SceneTick tick);
SceneTick resolve_scene_choice(const SceneDocument& document, std::string_view dialogue_id,
                              std::string_view choice_id);

// Versioned, dependency-free JSON. All fields required, unknown/duplicate fields,
// fractional/exponent numbers, invalid UTF-8, and trailing input rejected.
// On failure output remains unchanged and error is populated; success clears error.
// Resource limits: 8 MiB JSON, depth 32, 200000 JSON nodes, 64 KiB per text string.
// Output/error must be distinct storage and error must not alias a document field.
bool serialize_scene_document_json(const SceneDocument& document, std::string& output,
                                   std::string& error);
bool parse_scene_document_json(std::string_view json, SceneDocument& output,
                               std::string& error);

class ScenePlaybackController {
public:
    explicit ScenePlaybackController(SceneDocument document);
    const SceneDocument& document() const noexcept { return document_; }
    SceneTick tick() const noexcept { return tick_; }
    bool is_playing() const noexcept { return playing_; }

    // Snapshot and scrubs are silent (but active_bgm is restored). play() emits
    // entry cues once on initial start or after a scrub; pause/resume is silent.
    SceneSnapshot snapshot() const;
    SceneSnapshot play();
    void pause() noexcept;
    SceneSnapshot advance(); // One tick while playing; endpoint pauses, no replayed events.
    SceneSnapshot seek(SceneTick tick); // Pauses; invalid tick leaves controller unchanged.
    SceneSnapshot step_forward(); // Pauses, honors loop, clamps without a loop.
    SceneSnapshot step_backward();

    // Half-open loop [begin,end). Setting a loop pauses and moves to begin if
    // outside it. Seeking outside an active loop rejects atomically.
    void loop_range(SceneTick begin, SceneTick end);
    void clear_loop() noexcept;
    std::optional<SceneTick> loop_begin() const noexcept;
    std::optional<SceneTick> loop_end() const noexcept;

    // Only choices in currently active dialogue may execute. A branch pauses,
    // seeks silently, and clears a loop that excludes its target. Invalid
    // IDs/inactive choices leave all state unchanged.
    SceneSnapshot choose(std::string_view dialogue_id, std::string_view choice_id);

private:
    SceneSnapshot frame(bool with_events) const;
    SceneTick next_tick(bool forward) const noexcept;
    SceneDocument document_;
    SceneTick tick_ = 0;
    bool playing_ = false;
    bool entry_pending_ = true;
    std::optional<SceneTick> loop_begin_;
    std::optional<SceneTick> loop_end_;
};

} // namespace captain::agy
