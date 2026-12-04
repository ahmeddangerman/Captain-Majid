#pragma once

#include "captain/classic_agy_difficulty_profiles.hpp"
#include "captain/classic_agy_save_limits.hpp"
#include "captain/classic_campaign.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

inline constexpr std::size_t kSaveSlotMaxLabelBytes = 128;

struct CampaignSaveRecord {
  ClassicCampaignState campaign{};
  DifficultyProfileId difficulty = DifficultyProfileId::original;
  // Opaque identity supplied by the difficulty owner's compute_ruleset_fingerprint.
  // Stored losslessly; this module neither invents modifiers nor authenticates them.
  std::uint64_t difficulty_fingerprint = 0;
  std::uint64_t saved_timestamp_utc = 0;
  std::string label;

  bool operator==(const CampaignSaveRecord& other) const noexcept;
  bool operator!=(const CampaignSaveRecord& other) const noexcept { return !(*this == other); }
};

enum class SaveSlotsError : std::uint8_t {
  ok = 0,
  slot_out_of_range,
  slot_empty,
  invalid_campaign,
  invalid_difficulty,
  invalid_label,
  fingerprint_mismatch,
  invalid_binary,
  unsupported_version,
  checksum_mismatch,
  invalid_json,
  invalid_locale,
  io_error,
};

enum class SaveSlotsLocale : std::uint8_t { en = 0, ar = 1, ja = 2 };
struct SaveSlotSummary {
  // Logical-order UTF-8 with Unicode isolates; the host supplies a shaping and
  // bidi-capable renderer. Displayed slots/stages are one-based (storage is zero-based).
  std::string text;
  bool is_rtl = false;
  bool occupied = false;
};

[[nodiscard]] SaveSlotsError validate_campaign_save_record(const CampaignSaveRecord& record) noexcept;
// IEEE CRC-32/ISO-HDLC: reflected polynomial 0xEDB88320, init/xorout FFFFFFFF.
[[nodiscard]] std::uint32_t save_slots_crc32(const std::vector<std::uint8_t>& bytes) noexcept;

// Zero-based slot indices 0..7, campaign stages 0..33. Empty slots are nullopt.
// Every reported error preserves the store and any output argument unchanged.
class CampaignSaveSlots {
 public:
  [[nodiscard]] const CampaignSaveRecord* slot(std::size_t index) const noexcept;
  [[nodiscard]] std::size_t occupied_count() const noexcept;
  [[nodiscard]] SaveSlotsError write_slot(std::size_t index, const CampaignSaveRecord& record);
  [[nodiscard]] SaveSlotsError read_slot(std::size_t index, CampaignSaveRecord& out,
      std::optional<std::uint64_t> expected_fingerprint = std::nullopt) const;
  [[nodiscard]] SaveSlotsError erase_slot(std::size_t index) noexcept;
  [[nodiscard]] SaveSlotsError summarize_slot(std::size_t index, SaveSlotsLocale locale,
                                             SaveSlotSummary& out) const;

  // CMJSLOTS (8 bytes), LE u16 version=1, u8 count=8, then eight records:
  // u8 present; if present: u8 stage/completed, LE u16 matches/retries,
  // 35 u8 levels (index 0 unused), 3x11 LE u16 XP, u8 difficulty,
  // LE u64 fingerprint/timestamp, LE u16 UTF-8 label byte count + label.
  // Final LE u32 IEEE CRC-32 covers every preceding byte. No trailing data.
  [[nodiscard]] std::vector<std::uint8_t> serialize_binary() const;
  [[nodiscard]] static SaveSlotsError parse_binary(const std::vector<std::uint8_t>& bytes,
                                                   CampaignSaveSlots& out);
  // Strict versioned JSON with exactly eight null/record elements. Integers,
  // including uint64 fingerprints, are exact decimal tokens (no float conversion).
  [[nodiscard]] std::string serialize_json() const;
  [[nodiscard]] static SaveSlotsError parse_json(std::string_view json, CampaignSaveSlots& out);

  // Binary persistence through a unique sibling temporary file and atomic replace.
  // Parent must exist. I/O errors leave the prior destination/store unchanged.
  // No cross-process writer arbitration: the last successful replace wins.
  [[nodiscard]] SaveSlotsError save_file(const std::filesystem::path& path) const;
  [[nodiscard]] SaveSlotsError load_file(const std::filesystem::path& path);

 private:
  std::array<std::optional<CampaignSaveRecord>, kCampaignSaveSlotCount> slots_{};
};

}  // namespace captain::agy
