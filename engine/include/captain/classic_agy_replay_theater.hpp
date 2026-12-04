#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

enum class ReplayAspectRatio : std::uint8_t {
  ratio_4_3 = 0,
  ratio_16_9 = 1,
};

enum class ReplayProvenance : std::uint8_t {
  original_backed = 0,
  provisional_demo = 1,
};

enum class ReplayRulesRevisionKind : std::uint8_t {
  unversioned_legacy = 0,
  revision_2_current = 1,
  explicit_revision = 2,
};

struct ReplayRulesRevision {
  ReplayRulesRevisionKind kind = ReplayRulesRevisionKind::revision_2_current;
  std::uint32_t explicit_version = 0;

  static constexpr ReplayRulesRevision unversioned_legacy() noexcept {
    return ReplayRulesRevision{ReplayRulesRevisionKind::unversioned_legacy, 0};
  }

  static constexpr ReplayRulesRevision revision_2_current() noexcept {
    return ReplayRulesRevision{ReplayRulesRevisionKind::revision_2_current, 0};
  }

  static constexpr ReplayRulesRevision explicit_revision(std::uint32_t version) noexcept {
    return ReplayRulesRevision{ReplayRulesRevisionKind::explicit_revision, version};
  }

  constexpr std::uint32_t numeric_value() const noexcept {
    switch (kind) {
      case ReplayRulesRevisionKind::unversioned_legacy:
        return 0;
      case ReplayRulesRevisionKind::revision_2_current:
        return 2;
      case ReplayRulesRevisionKind::explicit_revision:
        return explicit_version;
    }
    return 0;
  }

  constexpr bool operator==(const ReplayRulesRevision& other) const noexcept {
    return kind == other.kind && explicit_version == other.explicit_version;
  }

  constexpr bool operator!=(const ReplayRulesRevision& other) const noexcept {
    return !(*this == other);
  }
};

enum class ReplayBookmarkKind : std::uint8_t {
  kickoff = 0,
  goal = 1,
  halftime = 2,
  special_shot = 3,
  penalty = 4,
  full_time = 5,
};

struct ReplayBookmark {
  std::uint32_t frame_index = 0;
  ReplayBookmarkKind kind = ReplayBookmarkKind::kickoff;
  std::string label;

  bool operator==(const ReplayBookmark& other) const noexcept {
    return frame_index == other.frame_index && kind == other.kind && label == other.label;
  }

  bool operator!=(const ReplayBookmark& other) const noexcept {
    return !(*this == other);
  }
};

struct ReplayEntry {
  std::string recording_id;
  std::string title;
  std::uint64_t recorded_timestamp_utc = 0;
  std::uint16_t home_team_id = 0;
  std::uint16_t away_team_id = 0;
  std::uint8_t home_score = 0;
  std::uint8_t away_score = 0;
  std::uint32_t total_input_frames = 0;
  ReplayAspectRatio aspect_ratio = ReplayAspectRatio::ratio_4_3;
  ReplayRulesRevision rules_revision = ReplayRulesRevision::revision_2_current();
  ReplayProvenance provenance = ReplayProvenance::original_backed;
  std::string final_state_sha256;
  std::vector<ReplayBookmark> bookmarks;

  bool operator==(const ReplayEntry& other) const noexcept {
    return recording_id == other.recording_id &&
           title == other.title &&
           recorded_timestamp_utc == other.recorded_timestamp_utc &&
           home_team_id == other.home_team_id &&
           away_team_id == other.away_team_id &&
           home_score == other.home_score &&
           away_score == other.away_score &&
           total_input_frames == other.total_input_frames &&
           aspect_ratio == other.aspect_ratio &&
           rules_revision == other.rules_revision &&
           provenance == other.provenance &&
           final_state_sha256 == other.final_state_sha256 &&
           bookmarks == other.bookmarks;
  }

  bool operator!=(const ReplayEntry& other) const noexcept {
    return !(*this == other);
  }
};

enum class ReplayTheaterError : std::uint8_t {
  ok = 0,
  empty_recording_id,
  duplicate_recording_id,
  recording_not_found,
  invalid_total_frames,
  invalid_sha256_digest,
  invalid_rules_revision,
  bookmark_out_of_range,
  invalid_loop_range,
  no_replay_loaded,
  invalid_json_syntax,
  invalid_json_schema,
  invalid_json_value,
  invalid_enum_value,
  invalid_text_encoding,
};

enum class ReplaySortField : std::uint8_t {
  timestamp = 0,
  score = 1,
  frame_count = 2,
};

enum class ReplaySortDirection : std::uint8_t {
  ascending = 0,
  descending = 1,
};

struct ReplayFilter {
  std::optional<ReplayProvenance> provenance;
  std::optional<ReplayRulesRevision> rules_revision;
  std::optional<ReplayRulesRevisionKind> rules_revision_kind;
  std::optional<std::uint16_t> team_id;
  std::optional<bool> only_requiring_older_notice;
};

enum class ReplayPlaybackSpeed : std::uint8_t {
  quarter_0_25x = 0,
  half_0_5x = 1,
  normal_1x = 2,
  double_2x = 3,
  quadruple_4x = 4,
};

struct ReplayLoopRange {
  std::uint32_t start_frame = 0;
  std::uint32_t end_frame = 0;
  bool enabled = false;

  constexpr bool operator==(const ReplayLoopRange& other) const noexcept {
    return start_frame == other.start_frame &&
           end_frame == other.end_frame &&
           enabled == other.enabled;
  }

  constexpr bool operator!=(const ReplayLoopRange& other) const noexcept {
    return !(*this == other);
  }
};

[[nodiscard]] bool is_valid_sha256_hex(std::string_view digest) noexcept;
[[nodiscard]] ReplayTheaterError validate_replay_entry(const ReplayEntry& entry) noexcept;

// Honest historical-compatibility policy:
// Returns true ONLY for unversioned_legacy + provisional_demo recordings.
// Never returns true for original_backed recordings or revision_2_current / explicit revisions.
// Metadata is caller supplied: this notice does not authenticate ROM provenance or
// imply that a historical recording runs under current gameplay rules.
[[nodiscard]] constexpr bool requires_older_recording_notice(const ReplayEntry& entry) noexcept {
  return entry.rules_revision.kind == ReplayRulesRevisionKind::unversioned_legacy &&
         entry.provenance == ReplayProvenance::provisional_demo;
}

class ReplayLibrary {
 public:
  [[nodiscard]] ReplayTheaterError add_entry(const ReplayEntry& entry);
  [[nodiscard]] ReplayTheaterError remove_entry(std::string_view recording_id);
  [[nodiscard]] const ReplayEntry* find_by_id(std::string_view recording_id) const noexcept;

  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
  [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }
  void clear() noexcept { entries_.clear(); }
  [[nodiscard]] const std::vector<ReplayEntry>& entries() const noexcept { return entries_; }

  void sort_entries(ReplaySortField field,
                    ReplaySortDirection direction = ReplaySortDirection::descending);

  [[nodiscard]] std::vector<ReplayEntry> filter(const ReplayFilter& criteria) const;

  [[nodiscard]] std::vector<ReplayEntry> query(
      const ReplayFilter& criteria,
      ReplaySortField sort_field = ReplaySortField::timestamp,
      ReplaySortDirection direction = ReplaySortDirection::descending) const;

  [[nodiscard]] std::string serialize_json() const;
  [[nodiscard]] static ReplayTheaterError parse_json(std::string_view json_text,
                                                     ReplayLibrary& out_library);

 private:
  std::vector<ReplayEntry> entries_;
};

// A metadata timeline controller. Seeking selects an input-frame index; restoring
// simulation snapshots and rendering/audio playback are the host's responsibility.
class ReplayPlaybackController {
 public:
  [[nodiscard]] ReplayTheaterError load(const ReplayEntry& entry);
  void unload() noexcept;

  [[nodiscard]] bool has_loaded_replay() const noexcept { return loaded_entry_.has_value(); }
  [[nodiscard]] const ReplayEntry* loaded_replay() const noexcept {
    return loaded_entry_.has_value() ? &(*loaded_entry_) : nullptr;
  }

  [[nodiscard]] ReplayTheaterError play() noexcept;
  void pause() noexcept { playing_ = false; }
  [[nodiscard]] bool is_playing() const noexcept { return playing_; }

  void set_speed(ReplayPlaybackSpeed speed) noexcept { speed_ = speed; }
  [[nodiscard]] ReplayPlaybackSpeed speed() const noexcept { return speed_; }

  [[nodiscard]] std::uint32_t current_frame() const noexcept { return current_frame_; }
  [[nodiscard]] std::uint32_t total_frames() const noexcept {
    return loaded_entry_.has_value() ? loaded_entry_->total_input_frames : 0;
  }
  [[nodiscard]] std::uint32_t last_frame() const noexcept {
    return (loaded_entry_.has_value() && loaded_entry_->total_input_frames > 0)
               ? (loaded_entry_->total_input_frames - 1U)
               : 0U;
  }

  [[nodiscard]] bool requires_older_recording_notice() const noexcept {
    return loaded_entry_.has_value() &&
           captain::agy::requires_older_recording_notice(*loaded_entry_);
  }

  [[nodiscard]] ReplayTheaterError advance_tick() noexcept;
  [[nodiscard]] ReplayTheaterError step_forward(std::uint32_t frames = 1U) noexcept;
  [[nodiscard]] ReplayTheaterError step_backward(std::uint32_t frames = 1U) noexcept;
  [[nodiscard]] ReplayTheaterError seek_frame(std::uint32_t frame) noexcept;

  [[nodiscard]] bool seek_next_bookmark() noexcept;
  [[nodiscard]] bool seek_previous_bookmark() noexcept;
  [[nodiscard]] const std::vector<ReplayBookmark>& sorted_bookmarks() const noexcept {
    return sorted_bookmarks_;
  }

  [[nodiscard]] const ReplayLoopRange& loop_range() const noexcept { return loop_range_; }
  [[nodiscard]] ReplayTheaterError set_loop_range(std::uint32_t start_frame,
                                                  std::uint32_t end_frame) noexcept;
  [[nodiscard]] ReplayTheaterError set_loop_a(std::uint32_t frame) noexcept;
  [[nodiscard]] ReplayTheaterError set_loop_b(std::uint32_t frame) noexcept;
  [[nodiscard]] ReplayTheaterError set_loop_enabled(bool enabled) noexcept;
  void clear_loop_range() noexcept;

 private:
  [[nodiscard]] std::uint32_t active_min_frame() const noexcept;
  [[nodiscard]] std::uint32_t active_max_frame() const noexcept;
  void clamp_current_frame_to_active_bounds() noexcept;

  std::optional<ReplayEntry> loaded_entry_;
  std::vector<ReplayBookmark> sorted_bookmarks_;
  std::uint32_t current_frame_ = 0;
  std::uint8_t sub_frame_quarters_ = 0;
  bool playing_ = false;
  ReplayPlaybackSpeed speed_ = ReplayPlaybackSpeed::normal_1x;
  ReplayLoopRange loop_range_{};
};

}  // namespace captain::agy
