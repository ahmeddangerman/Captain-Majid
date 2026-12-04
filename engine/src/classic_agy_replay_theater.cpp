#include "captain/classic_agy_replay_theater.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace captain::agy {
namespace {

constexpr bool is_ascii_hex(char c) noexcept {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

constexpr bool is_json_whitespace(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool valid_utf8(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto first = static_cast<unsigned char>(text[i++]);
    if (first < 0x80U) continue;
    unsigned remaining = 0;
    std::uint32_t cp = 0;
    std::uint32_t minimum = 0;
    if (first >= 0xC2U && first <= 0xDFU) { remaining = 1; cp = first & 0x1FU; minimum = 0x80U; }
    else if (first >= 0xE0U && first <= 0xEFU) { remaining = 2; cp = first & 0x0FU; minimum = 0x800U; }
    else if (first >= 0xF0U && first <= 0xF4U) { remaining = 3; cp = first & 0x07U; minimum = 0x10000U; }
    else return false;
    if (text.size() - i < remaining) return false;
    while (remaining-- > 0) {
      const auto next = static_cast<unsigned char>(text[i++]);
      if ((next & 0xC0U) != 0x80U) return false;
      cp = (cp << 6U) | (next & 0x3FU);
    }
    if (cp < minimum || cp > 0x10FFFFU || (cp >= 0xD800U && cp <= 0xDFFFU)) return false;
  }
  return true;
}

constexpr std::uint8_t quarters_per_tick(ReplayPlaybackSpeed speed) noexcept {
  switch (speed) {
    case ReplayPlaybackSpeed::quarter_0_25x:
      return 1U;
    case ReplayPlaybackSpeed::half_0_5x:
      return 2U;
    case ReplayPlaybackSpeed::normal_1x:
      return 4U;
    case ReplayPlaybackSpeed::double_2x:
      return 8U;
    case ReplayPlaybackSpeed::quadruple_4x:
      return 16U;
  }
  return 4U;
}

std::string_view aspect_ratio_to_string(ReplayAspectRatio ratio) noexcept {
  switch (ratio) {
    case ReplayAspectRatio::ratio_4_3:
      return "4:3";
    case ReplayAspectRatio::ratio_16_9:
      return "16:9";
  }
  return "4:3";
}

bool parse_aspect_ratio(std::string_view text, ReplayAspectRatio& out) noexcept {
  if (text == "4:3") {
    out = ReplayAspectRatio::ratio_4_3;
    return true;
  }
  if (text == "16:9") {
    out = ReplayAspectRatio::ratio_16_9;
    return true;
  }
  return false;
}

std::string_view provenance_to_string(ReplayProvenance provenance) noexcept {
  switch (provenance) {
    case ReplayProvenance::original_backed:
      return "original_backed";
    case ReplayProvenance::provisional_demo:
      return "provisional_demo";
  }
  return "original_backed";
}

bool parse_provenance(std::string_view text, ReplayProvenance& out) noexcept {
  if (text == "original_backed") {
    out = ReplayProvenance::original_backed;
    return true;
  }
  if (text == "provisional_demo") {
    out = ReplayProvenance::provisional_demo;
    return true;
  }
  return false;
}

std::string_view bookmark_kind_to_string(ReplayBookmarkKind kind) noexcept {
  switch (kind) {
    case ReplayBookmarkKind::kickoff:
      return "kickoff";
    case ReplayBookmarkKind::goal:
      return "goal";
    case ReplayBookmarkKind::halftime:
      return "halftime";
    case ReplayBookmarkKind::special_shot:
      return "special_shot";
    case ReplayBookmarkKind::penalty:
      return "penalty";
    case ReplayBookmarkKind::full_time:
      return "full_time";
  }
  return "kickoff";
}

bool parse_bookmark_kind(std::string_view text, ReplayBookmarkKind& out) noexcept {
  if (text == "kickoff") {
    out = ReplayBookmarkKind::kickoff;
    return true;
  }
  if (text == "goal") {
    out = ReplayBookmarkKind::goal;
    return true;
  }
  if (text == "halftime") {
    out = ReplayBookmarkKind::halftime;
    return true;
  }
  if (text == "special_shot") {
    out = ReplayBookmarkKind::special_shot;
    return true;
  }
  if (text == "penalty") {
    out = ReplayBookmarkKind::penalty;
    return true;
  }
  if (text == "full_time") {
    out = ReplayBookmarkKind::full_time;
    return true;
  }
  return false;
}

void append_json_escaped_string(std::string& out, std::string_view text) {
  static constexpr char kHexDigits[] = "0123456789abcdef";
  out.push_back('"');
  for (char raw : text) {
    const auto byte = static_cast<unsigned char>(raw);
    switch (raw) {
      case '"':
        out.append("\\\"");
        break;
      case '\\':
        out.append("\\\\");
        break;
      case '\b':
        out.append("\\b");
        break;
      case '\f':
        out.append("\\f");
        break;
      case '\n':
        out.append("\\n");
        break;
      case '\r':
        out.append("\\r");
        break;
      case '\t':
        out.append("\\t");
        break;
      default:
        if (byte < 0x20U) {
          out.append("\\u00");
          out.push_back(kHexDigits[(byte >> 4U) & 0x0FU]);
          out.push_back(kHexDigits[byte & 0x0FU]);
        } else {
          out.push_back(raw);
        }
        break;
    }
  }
  out.push_back('"');
}

void append_utf8_codepoint(std::string& out, std::uint32_t cp) {
  if (cp <= 0x7FU) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FFU) {
    out.push_back(static_cast<char>(0xC0U | ((cp >> 6U) & 0x1FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp <= 0xFFFFU) {
    out.push_back(static_cast<char>(0xE0U | ((cp >> 12U) & 0x0FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp <= 0x10FFFFU) {
    out.push_back(static_cast<char>(0xF0U | ((cp >> 18U) & 0x07U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}

class StrictJsonParser {
 public:
  explicit StrictJsonParser(std::string_view input) noexcept : input_(input) {}

  void skip_ws() noexcept {
    while (pos_ < input_.size() && is_json_whitespace(input_[pos_])) {
      ++pos_;
    }
  }

  bool at_end() const noexcept { return pos_ >= input_.size(); }

  char peek() const noexcept { return pos_ < input_.size() ? input_[pos_] : '\0'; }

  bool consume(char expected) noexcept {
    skip_ws();
    if (pos_ < input_.size() && input_[pos_] == expected) {
      ++pos_;
      return true;
    }
    return false;
  }

  bool parse_string(std::string& out) {
    skip_ws();
    if (pos_ >= input_.size() || input_[pos_] != '"') {
      return false;
    }
    ++pos_;
    std::string result;
    while (pos_ < input_.size()) {
      const char ch = input_[pos_++];
      if (ch == '"') {
        out = std::move(result);
        return true;
      }
      if (static_cast<unsigned char>(ch) < 0x20U) {
        return false;
      }
      if (ch != '\\') {
        result.push_back(ch);
        continue;
      }
      if (pos_ >= input_.size()) {
        return false;
      }
      const char esc = input_[pos_++];
      switch (esc) {
        case '"':
          result.push_back('"');
          break;
        case '\\':
          result.push_back('\\');
          break;
        case '/':
          result.push_back('/');
          break;
        case 'b':
          result.push_back('\b');
          break;
        case 'f':
          result.push_back('\f');
          break;
        case 'n':
          result.push_back('\n');
          break;
        case 'r':
          result.push_back('\r');
          break;
        case 't':
          result.push_back('\t');
          break;
        case 'u': {
          std::uint32_t code_unit = 0;
          if (!parse_hex4(code_unit)) {
            return false;
          }
          if (code_unit >= 0xD800U && code_unit <= 0xDBFFU) {
            if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
              return false;
            }
            pos_ += 2;
            std::uint32_t low = 0;
            if (!parse_hex4(low) || low < 0xDC00U || low > 0xDFFFU) {
              return false;
            }
            const std::uint32_t cp =
                0x10000U + (((code_unit - 0xD800U) << 10U) | (low - 0xDC00U));
            append_utf8_codepoint(result, cp);
          } else if (code_unit >= 0xDC00U && code_unit <= 0xDFFFU) {
            return false;
          } else {
            append_utf8_codepoint(result, code_unit);
          }
          break;
        }
        default:
          return false;
      }
    }
    return false;
  }

  bool parse_uint64(std::uint64_t& out) noexcept {
    skip_ws();
    if (pos_ >= input_.size()) {
      return false;
    }
    const char first = input_[pos_];
    if (first < '0' || first > '9') {
      return false;
    }
    if (first == '0') {
      ++pos_;
      if (pos_ < input_.size() &&
          ((input_[pos_] >= '0' && input_[pos_] <= '9') || input_[pos_] == '.' ||
           input_[pos_] == 'e' || input_[pos_] == 'E')) {
        return false;
      }
      out = 0;
      return true;
    }
    std::uint64_t value = 0;
    while (pos_ < input_.size() && input_[pos_] >= '0' && input_[pos_] <= '9') {
      const auto digit = static_cast<std::uint64_t>(input_[pos_] - '0');
      if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10U) {
        return false;
      }
      value = value * 10U + digit;
      ++pos_;
    }
    if (pos_ < input_.size() &&
        (input_[pos_] == '.' || input_[pos_] == 'e' || input_[pos_] == 'E')) {
      return false;
    }
    out = value;
    return true;
  }

 private:
  bool parse_hex4(std::uint32_t& out) noexcept {
    if (pos_ + 4 > input_.size()) {
      return false;
    }
    std::uint32_t val = 0;
    for (std::size_t i = 0; i < 4; ++i) {
      const char c = input_[pos_++];
      std::uint32_t nibble = 0;
      if (c >= '0' && c <= '9') {
        nibble = static_cast<std::uint32_t>(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        nibble = static_cast<std::uint32_t>(c - 'a' + 10);
      } else if (c >= 'A' && c <= 'F') {
        nibble = static_cast<std::uint32_t>(c - 'A' + 10);
      } else {
        return false;
      }
      val = (val << 4U) | nibble;
    }
    out = val;
    return true;
  }

  std::string_view input_;
  std::size_t pos_ = 0;
};

bool compare_entries(const ReplayEntry& lhs,
                     const ReplayEntry& rhs,
                     ReplaySortField field,
                     ReplaySortDirection direction) noexcept {
  auto apply_direction = [direction](bool less, bool greater) noexcept {
    return direction == ReplaySortDirection::ascending ? less : greater;
  };

  switch (field) {
    case ReplaySortField::timestamp:
      if (lhs.recorded_timestamp_utc != rhs.recorded_timestamp_utc) {
        return apply_direction(lhs.recorded_timestamp_utc < rhs.recorded_timestamp_utc,
                               lhs.recorded_timestamp_utc > rhs.recorded_timestamp_utc);
      }
      break;
    case ReplaySortField::score: {
      const std::uint16_t lhs_total =
          static_cast<std::uint16_t>(lhs.home_score) + static_cast<std::uint16_t>(lhs.away_score);
      const std::uint16_t rhs_total =
          static_cast<std::uint16_t>(rhs.home_score) + static_cast<std::uint16_t>(rhs.away_score);
      if (lhs_total != rhs_total) {
        return apply_direction(lhs_total < rhs_total, lhs_total > rhs_total);
      }
      if (lhs.home_score != rhs.home_score) {
        return apply_direction(lhs.home_score < rhs.home_score, lhs.home_score > rhs.home_score);
      }
      if (lhs.away_score != rhs.away_score) {
        return apply_direction(lhs.away_score < rhs.away_score, lhs.away_score > rhs.away_score);
      }
      break;
    }
    case ReplaySortField::frame_count:
      if (lhs.total_input_frames != rhs.total_input_frames) {
        return apply_direction(lhs.total_input_frames < rhs.total_input_frames,
                               lhs.total_input_frames > rhs.total_input_frames);
      }
      break;
  }
  return lhs.recording_id < rhs.recording_id;
}

bool matches_filter(const ReplayEntry& entry, const ReplayFilter& criteria) noexcept {
  if (criteria.provenance.has_value() && entry.provenance != *criteria.provenance) {
    return false;
  }
  if (criteria.rules_revision.has_value() && entry.rules_revision != *criteria.rules_revision) {
    return false;
  }
  if (criteria.rules_revision_kind.has_value() &&
      entry.rules_revision.kind != *criteria.rules_revision_kind) {
    return false;
  }
  if (criteria.team_id.has_value() && entry.home_team_id != *criteria.team_id &&
      entry.away_team_id != *criteria.team_id) {
    return false;
  }
  if (criteria.only_requiring_older_notice.has_value() &&
      requires_older_recording_notice(entry) != *criteria.only_requiring_older_notice) {
    return false;
  }
  return true;
}

ReplayTheaterError parse_bookmark_object(StrictJsonParser& parser, ReplayBookmark& out) {
  if (!parser.consume('{')) {
    return ReplayTheaterError::invalid_json_syntax;
  }
  std::set<std::string> seen_keys;
  ReplayBookmark parsed{};
  bool has_frame_index = false;
  bool has_kind = false;
  bool has_label = false;

  parser.skip_ws();
  if (parser.peek() == '}') {
    return ReplayTheaterError::invalid_json_schema;
  }

  for (;;) {
    std::string key;
    if (!parser.parse_string(key)) {
      return ReplayTheaterError::invalid_json_syntax;
    }
    if (!seen_keys.insert(key).second) {
      return ReplayTheaterError::invalid_json_schema;
    }
    if (!parser.consume(':')) {
      return ReplayTheaterError::invalid_json_syntax;
    }

    if (key == "frame_index") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint32_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.frame_index = static_cast<std::uint32_t>(val);
      has_frame_index = true;
    } else if (key == "kind") {
      std::string kind_str;
      if (!parser.parse_string(kind_str)) {
        return ReplayTheaterError::invalid_json_value;
      }
      if (!parse_bookmark_kind(kind_str, parsed.kind)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_kind = true;
    } else if (key == "label") {
      if (!parser.parse_string(parsed.label)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_label = true;
    } else {
      return ReplayTheaterError::invalid_json_schema;
    }

    if (parser.consume(',')) {
      continue;
    }
    if (parser.consume('}')) {
      break;
    }
    return ReplayTheaterError::invalid_json_syntax;
  }

  if (!has_frame_index || !has_kind || !has_label) {
    return ReplayTheaterError::invalid_json_schema;
  }
  out = std::move(parsed);
  return ReplayTheaterError::ok;
}

ReplayTheaterError parse_entry_object(StrictJsonParser& parser, ReplayEntry& out) {
  if (!parser.consume('{')) {
    return ReplayTheaterError::invalid_json_syntax;
  }
  std::set<std::string> seen_keys;
  ReplayEntry parsed{};

  bool has_recording_id = false;
  bool has_title = false;
  bool has_timestamp = false;
  bool has_home_team = false;
  bool has_away_team = false;
  bool has_home_score = false;
  bool has_away_score = false;
  bool has_total_frames = false;
  bool has_aspect_ratio = false;
  bool has_rules_revision = false;
  bool has_provenance = false;
  bool has_sha256 = false;
  bool has_bookmarks = false;

  parser.skip_ws();
  if (parser.peek() == '}') {
    return ReplayTheaterError::invalid_json_schema;
  }

  for (;;) {
    std::string key;
    if (!parser.parse_string(key)) {
      return ReplayTheaterError::invalid_json_syntax;
    }
    if (!seen_keys.insert(key).second) {
      return ReplayTheaterError::invalid_json_schema;
    }
    if (!parser.consume(':')) {
      return ReplayTheaterError::invalid_json_syntax;
    }

    if (key == "recording_id") {
      if (!parser.parse_string(parsed.recording_id)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_recording_id = true;
    } else if (key == "title") {
      if (!parser.parse_string(parsed.title)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_title = true;
    } else if (key == "recorded_timestamp_utc") {
      if (!parser.parse_uint64(parsed.recorded_timestamp_utc)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_timestamp = true;
    } else if (key == "home_team_id") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint16_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.home_team_id = static_cast<std::uint16_t>(val);
      has_home_team = true;
    } else if (key == "away_team_id") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint16_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.away_team_id = static_cast<std::uint16_t>(val);
      has_away_team = true;
    } else if (key == "home_score") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint8_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.home_score = static_cast<std::uint8_t>(val);
      has_home_score = true;
    } else if (key == "away_score") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint8_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.away_score = static_cast<std::uint8_t>(val);
      has_away_score = true;
    } else if (key == "total_input_frames") {
      std::uint64_t val = 0;
      if (!parser.parse_uint64(val) || val > std::numeric_limits<std::uint32_t>::max()) {
        return ReplayTheaterError::invalid_json_value;
      }
      parsed.total_input_frames = static_cast<std::uint32_t>(val);
      has_total_frames = true;
    } else if (key == "aspect_ratio") {
      std::string ratio_str;
      if (!parser.parse_string(ratio_str) || !parse_aspect_ratio(ratio_str, parsed.aspect_ratio)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_aspect_ratio = true;
    } else if (key == "rules_revision") {
      parser.skip_ws();
      if (parser.peek() == '"') {
        std::string rev_str;
        if (!parser.parse_string(rev_str)) {
          return ReplayTheaterError::invalid_json_value;
        }
        if (rev_str == "unversioned_legacy") {
          parsed.rules_revision = ReplayRulesRevision::unversioned_legacy();
        } else if (rev_str == "revision_2_current") {
          parsed.rules_revision = ReplayRulesRevision::revision_2_current();
        } else {
          return ReplayTheaterError::invalid_json_value;
        }
      } else {
        std::uint64_t val = 0;
        if (!parser.parse_uint64(val) || val == 0 ||
            val > std::numeric_limits<std::uint32_t>::max()) {
          return ReplayTheaterError::invalid_json_value;
        }
        parsed.rules_revision =
            ReplayRulesRevision::explicit_revision(static_cast<std::uint32_t>(val));
      }
      has_rules_revision = true;
    } else if (key == "provenance") {
      std::string prov_str;
      if (!parser.parse_string(prov_str) || !parse_provenance(prov_str, parsed.provenance)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_provenance = true;
    } else if (key == "final_state_sha256") {
      if (!parser.parse_string(parsed.final_state_sha256)) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_sha256 = true;
    } else if (key == "bookmarks") {
      if (!parser.consume('[')) {
        return ReplayTheaterError::invalid_json_value;
      }
      parser.skip_ws();
      if (!parser.consume(']')) {
        for (;;) {
          ReplayBookmark bm{};
          const ReplayTheaterError bm_err = parse_bookmark_object(parser, bm);
          if (bm_err != ReplayTheaterError::ok) {
            return bm_err;
          }
          parsed.bookmarks.push_back(std::move(bm));
          if (parser.consume(',')) {
            continue;
          }
          if (parser.consume(']')) {
            break;
          }
          return ReplayTheaterError::invalid_json_syntax;
        }
      }
      has_bookmarks = true;
    } else {
      return ReplayTheaterError::invalid_json_schema;
    }

    if (parser.consume(',')) {
      continue;
    }
    if (parser.consume('}')) {
      break;
    }
    return ReplayTheaterError::invalid_json_syntax;
  }

  if (!has_recording_id || !has_title || !has_timestamp || !has_home_team || !has_away_team ||
      !has_home_score || !has_away_score || !has_total_frames || !has_aspect_ratio ||
      !has_rules_revision || !has_provenance || !has_sha256 || !has_bookmarks) {
    return ReplayTheaterError::invalid_json_schema;
  }

  const ReplayTheaterError validation_err = validate_replay_entry(parsed);
  if (validation_err != ReplayTheaterError::ok) {
    return validation_err;
  }
  out = std::move(parsed);
  return ReplayTheaterError::ok;
}

}  // namespace

bool is_valid_sha256_hex(std::string_view digest) noexcept {
  if (digest.size() != 64U) {
    return false;
  }
  for (char c : digest) {
    if (!is_ascii_hex(c)) {
      return false;
    }
  }
  return true;
}

ReplayTheaterError validate_replay_entry(const ReplayEntry& entry) noexcept {
  if (entry.recording_id.empty()) {
    return ReplayTheaterError::empty_recording_id;
  }
  if (entry.total_input_frames == 0U) {
    return ReplayTheaterError::invalid_total_frames;
  }
  if (!is_valid_sha256_hex(entry.final_state_sha256)) {
    return ReplayTheaterError::invalid_sha256_digest;
  }
  if (entry.aspect_ratio > ReplayAspectRatio::ratio_16_9 ||
      entry.provenance > ReplayProvenance::provisional_demo) {
    return ReplayTheaterError::invalid_enum_value;
  }
  if (!valid_utf8(entry.recording_id) || !valid_utf8(entry.title)) {
    return ReplayTheaterError::invalid_text_encoding;
  }
  if (entry.rules_revision.kind > ReplayRulesRevisionKind::explicit_revision) {
    return ReplayTheaterError::invalid_rules_revision;
  }
  if (entry.rules_revision.kind == ReplayRulesRevisionKind::explicit_revision) {
    if (entry.rules_revision.explicit_version == 0U) {
      return ReplayTheaterError::invalid_rules_revision;
    }
  } else {
    if (entry.rules_revision.explicit_version != 0U) {
      return ReplayTheaterError::invalid_rules_revision;
    }
  }
  for (const auto& bookmark : entry.bookmarks) {
    if (bookmark.kind > ReplayBookmarkKind::full_time) {
      return ReplayTheaterError::invalid_enum_value;
    }
    if (!valid_utf8(bookmark.label)) {
      return ReplayTheaterError::invalid_text_encoding;
    }
    if (bookmark.frame_index >= entry.total_input_frames) {
      return ReplayTheaterError::bookmark_out_of_range;
    }
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayLibrary::add_entry(const ReplayEntry& entry) {
  const ReplayTheaterError err = validate_replay_entry(entry);
  if (err != ReplayTheaterError::ok) {
    return err;
  }
  if (find_by_id(entry.recording_id) != nullptr) {
    return ReplayTheaterError::duplicate_recording_id;
  }
  entries_.push_back(entry);
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayLibrary::remove_entry(std::string_view recording_id) {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [recording_id](const ReplayEntry& entry) noexcept {
                                 return entry.recording_id == recording_id;
                               });
  if (it == entries_.end()) {
    return ReplayTheaterError::recording_not_found;
  }
  entries_.erase(it);
  return ReplayTheaterError::ok;
}

const ReplayEntry* ReplayLibrary::find_by_id(std::string_view recording_id) const noexcept {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [recording_id](const ReplayEntry& entry) noexcept {
                                 return entry.recording_id == recording_id;
                               });
  return it != entries_.end() ? &(*it) : nullptr;
}

void ReplayLibrary::sort_entries(ReplaySortField field, ReplaySortDirection direction) {
  std::stable_sort(entries_.begin(), entries_.end(),
                   [field, direction](const ReplayEntry& lhs, const ReplayEntry& rhs) noexcept {
                     return compare_entries(lhs, rhs, field, direction);
                   });
}

std::vector<ReplayEntry> ReplayLibrary::filter(const ReplayFilter& criteria) const {
  std::vector<ReplayEntry> result;
  for (const auto& entry : entries_) {
    if (matches_filter(entry, criteria)) {
      result.push_back(entry);
    }
  }
  return result;
}

std::vector<ReplayEntry> ReplayLibrary::query(const ReplayFilter& criteria,
                                              ReplaySortField sort_field,
                                              ReplaySortDirection direction) const {
  std::vector<ReplayEntry> result = filter(criteria);
  std::stable_sort(result.begin(), result.end(),
                   [sort_field, direction](const ReplayEntry& lhs, const ReplayEntry& rhs) noexcept {
                     return compare_entries(lhs, rhs, sort_field, direction);
                   });
  return result;
}

std::string ReplayLibrary::serialize_json() const {
  std::string out;
  out.reserve(64U + entries_.size() * 256U);
  out.append("{\"schema_version\":1,\"entries\":[");
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (i > 0U) {
      out.push_back(',');
    }
    const ReplayEntry& entry = entries_[i];
    out.append("{\"recording_id\":");
    append_json_escaped_string(out, entry.recording_id);
    out.append(",\"title\":");
    append_json_escaped_string(out, entry.title);
    out.append(",\"recorded_timestamp_utc\":");
    out.append(std::to_string(entry.recorded_timestamp_utc));
    out.append(",\"home_team_id\":");
    out.append(std::to_string(entry.home_team_id));
    out.append(",\"away_team_id\":");
    out.append(std::to_string(entry.away_team_id));
    out.append(",\"home_score\":");
    out.append(std::to_string(entry.home_score));
    out.append(",\"away_score\":");
    out.append(std::to_string(entry.away_score));
    out.append(",\"total_input_frames\":");
    out.append(std::to_string(entry.total_input_frames));
    out.append(",\"aspect_ratio\":");
    append_json_escaped_string(out, aspect_ratio_to_string(entry.aspect_ratio));
    out.append(",\"rules_revision\":");
    switch (entry.rules_revision.kind) {
      case ReplayRulesRevisionKind::unversioned_legacy:
        append_json_escaped_string(out, "unversioned_legacy");
        break;
      case ReplayRulesRevisionKind::revision_2_current:
        append_json_escaped_string(out, "revision_2_current");
        break;
      case ReplayRulesRevisionKind::explicit_revision:
        out.append(std::to_string(entry.rules_revision.explicit_version));
        break;
    }
    out.append(",\"provenance\":");
    append_json_escaped_string(out, provenance_to_string(entry.provenance));
    out.append(",\"final_state_sha256\":");
    append_json_escaped_string(out, entry.final_state_sha256);
    out.append(",\"bookmarks\":[");
    for (std::size_t b = 0; b < entry.bookmarks.size(); ++b) {
      if (b > 0U) {
        out.push_back(',');
      }
      const ReplayBookmark& bm = entry.bookmarks[b];
      out.append("{\"frame_index\":");
      out.append(std::to_string(bm.frame_index));
      out.append(",\"kind\":");
      append_json_escaped_string(out, bookmark_kind_to_string(bm.kind));
      out.append(",\"label\":");
      append_json_escaped_string(out, bm.label);
      out.push_back('}');
    }
    out.append("]}");
  }
  out.append("]}");
  return out;
}

ReplayTheaterError ReplayLibrary::parse_json(std::string_view json_text,
                                             ReplayLibrary& out_library) {
  StrictJsonParser parser(json_text);
  if (!parser.consume('{')) {
    return ReplayTheaterError::invalid_json_syntax;
  }

  std::set<std::string> seen_root_keys;
  bool has_schema_version = false;
  bool has_entries = false;
  ReplayLibrary parsed_library;

  parser.skip_ws();
  if (parser.peek() == '}') {
    return ReplayTheaterError::invalid_json_schema;
  }

  for (;;) {
    std::string key;
    if (!parser.parse_string(key)) {
      return ReplayTheaterError::invalid_json_syntax;
    }
    if (!seen_root_keys.insert(key).second) {
      return ReplayTheaterError::invalid_json_schema;
    }
    if (!parser.consume(':')) {
      return ReplayTheaterError::invalid_json_syntax;
    }

    if (key == "schema_version") {
      std::uint64_t version = 0;
      if (!parser.parse_uint64(version) || version != 1U) {
        return ReplayTheaterError::invalid_json_value;
      }
      has_schema_version = true;
    } else if (key == "entries") {
      if (!parser.consume('[')) {
        return ReplayTheaterError::invalid_json_value;
      }
      parser.skip_ws();
      if (!parser.consume(']')) {
        for (;;) {
          ReplayEntry entry{};
          const ReplayTheaterError entry_err = parse_entry_object(parser, entry);
          if (entry_err != ReplayTheaterError::ok) {
            return entry_err;
          }
          const ReplayTheaterError add_err = parsed_library.add_entry(entry);
          if (add_err != ReplayTheaterError::ok) {
            return add_err;
          }
          if (parser.consume(',')) {
            continue;
          }
          if (parser.consume(']')) {
            break;
          }
          return ReplayTheaterError::invalid_json_syntax;
        }
      }
      has_entries = true;
    } else {
      return ReplayTheaterError::invalid_json_schema;
    }

    if (parser.consume(',')) {
      continue;
    }
    if (parser.consume('}')) {
      break;
    }
    return ReplayTheaterError::invalid_json_syntax;
  }

  parser.skip_ws();
  if (!parser.at_end()) {
    return ReplayTheaterError::invalid_json_syntax;
  }
  if (!has_schema_version || !has_entries) {
    return ReplayTheaterError::invalid_json_schema;
  }

  out_library = std::move(parsed_library);
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::load(const ReplayEntry& entry) {
  const ReplayTheaterError err = validate_replay_entry(entry);
  if (err != ReplayTheaterError::ok) {
    return err;
  }

  std::vector<ReplayBookmark> bookmarks = entry.bookmarks;
  std::stable_sort(bookmarks.begin(), bookmarks.end(),
                   [](const ReplayBookmark& lhs, const ReplayBookmark& rhs) noexcept {
                     if (lhs.frame_index != rhs.frame_index) {
                       return lhs.frame_index < rhs.frame_index;
                     }
                     if (lhs.kind != rhs.kind) {
                       return static_cast<std::uint8_t>(lhs.kind) <
                              static_cast<std::uint8_t>(rhs.kind);
                     }
                     return lhs.label < rhs.label;
                   });

  loaded_entry_ = entry;
  sorted_bookmarks_ = std::move(bookmarks);
  current_frame_ = 0U;
  sub_frame_quarters_ = 0U;
  playing_ = false;
  speed_ = ReplayPlaybackSpeed::normal_1x;
  loop_range_ = ReplayLoopRange{0U, entry.total_input_frames - 1U, false};
  return ReplayTheaterError::ok;
}

void ReplayPlaybackController::unload() noexcept {
  loaded_entry_.reset();
  sorted_bookmarks_.clear();
  current_frame_ = 0U;
  sub_frame_quarters_ = 0U;
  playing_ = false;
  speed_ = ReplayPlaybackSpeed::normal_1x;
  loop_range_ = ReplayLoopRange{};
}

ReplayTheaterError ReplayPlaybackController::play() noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  playing_ = true;
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::advance_tick() noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  if (!playing_) {
    return ReplayTheaterError::ok;
  }

  const std::uint32_t total_quarters =
      static_cast<std::uint32_t>(sub_frame_quarters_) + quarters_per_tick(speed_);
  const std::uint32_t whole_frames = total_quarters / 4U;
  sub_frame_quarters_ = static_cast<std::uint8_t>(total_quarters % 4U);

  if (whole_frames == 0U) {
    return ReplayTheaterError::ok;
  }

  if (loop_range_.enabled) {
    const std::uint64_t span =
        static_cast<std::uint64_t>(loop_range_.end_frame - loop_range_.start_frame) + 1ULL;
    const std::uint64_t offset =
        (current_frame_ >= loop_range_.start_frame && current_frame_ <= loop_range_.end_frame)
            ? static_cast<std::uint64_t>(current_frame_ - loop_range_.start_frame)
            : 0ULL;
    const std::uint64_t wrapped = (offset + static_cast<std::uint64_t>(whole_frames)) % span;
    current_frame_ = loop_range_.start_frame + static_cast<std::uint32_t>(wrapped);
    return ReplayTheaterError::ok;
  }

  const std::uint32_t max_frame = last_frame();
  if (whole_frames >= max_frame - current_frame_) {
    current_frame_ = max_frame;
    sub_frame_quarters_ = 0U;
    playing_ = false;
  } else {
    current_frame_ += whole_frames;
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::step_forward(std::uint32_t frames) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  sub_frame_quarters_ = 0U;
  const std::uint32_t max_frame = active_max_frame();
  if (current_frame_ >= max_frame) {
    current_frame_ = max_frame;
  } else if (frames >= max_frame - current_frame_) {
    current_frame_ = max_frame;
  } else {
    current_frame_ += frames;
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::step_backward(std::uint32_t frames) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  sub_frame_quarters_ = 0U;
  const std::uint32_t min_frame = active_min_frame();
  if (current_frame_ <= min_frame) {
    current_frame_ = min_frame;
  } else if (frames >= current_frame_ - min_frame) {
    current_frame_ = min_frame;
  } else {
    current_frame_ -= frames;
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::seek_frame(std::uint32_t frame) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  sub_frame_quarters_ = 0U;
  const std::uint32_t min_frame = active_min_frame();
  const std::uint32_t max_frame = active_max_frame();
  if (frame < min_frame) {
    current_frame_ = min_frame;
  } else if (frame > max_frame) {
    current_frame_ = max_frame;
  } else {
    current_frame_ = frame;
  }
  return ReplayTheaterError::ok;
}

bool ReplayPlaybackController::seek_next_bookmark() noexcept {
  if (!loaded_entry_.has_value() || sorted_bookmarks_.empty()) {
    return false;
  }
  const std::uint32_t min_frame = active_min_frame();
  const std::uint32_t max_frame = active_max_frame();
  for (const auto& bm : sorted_bookmarks_) {
    if (bm.frame_index > current_frame_ && bm.frame_index >= min_frame &&
        bm.frame_index <= max_frame) {
      current_frame_ = bm.frame_index;
      sub_frame_quarters_ = 0U;
      return true;
    }
  }
  return false;
}

bool ReplayPlaybackController::seek_previous_bookmark() noexcept {
  if (!loaded_entry_.has_value() || sorted_bookmarks_.empty()) {
    return false;
  }
  const std::uint32_t min_frame = active_min_frame();
  const std::uint32_t max_frame = active_max_frame();
  for (auto it = sorted_bookmarks_.rbegin(); it != sorted_bookmarks_.rend(); ++it) {
    if (it->frame_index < current_frame_ && it->frame_index >= min_frame &&
        it->frame_index <= max_frame) {
      current_frame_ = it->frame_index;
      sub_frame_quarters_ = 0U;
      return true;
    }
  }
  return false;
}

ReplayTheaterError ReplayPlaybackController::set_loop_range(std::uint32_t start_frame,
                                                            std::uint32_t end_frame) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  if (start_frame > end_frame) {
    return ReplayTheaterError::invalid_loop_range;
  }
  const std::uint32_t max_frame = last_frame();
  const std::uint32_t clamped_start = std::min(start_frame, max_frame);
  const std::uint32_t clamped_end = std::min(end_frame, max_frame);
  loop_range_ = ReplayLoopRange{clamped_start, clamped_end, true};
  sub_frame_quarters_ = 0U;
  clamp_current_frame_to_active_bounds();
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::set_loop_a(std::uint32_t frame) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  const std::uint32_t clamped = std::min(frame, last_frame());
  loop_range_.start_frame = clamped;
  if (loop_range_.end_frame < clamped) {
    loop_range_.end_frame = clamped;
  }
  if (loop_range_.enabled) {
    sub_frame_quarters_ = 0U;
    clamp_current_frame_to_active_bounds();
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::set_loop_b(std::uint32_t frame) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  const std::uint32_t clamped = std::min(frame, last_frame());
  loop_range_.end_frame = clamped;
  if (loop_range_.start_frame > clamped) {
    loop_range_.start_frame = clamped;
  }
  if (loop_range_.enabled) {
    sub_frame_quarters_ = 0U;
    clamp_current_frame_to_active_bounds();
  }
  return ReplayTheaterError::ok;
}

ReplayTheaterError ReplayPlaybackController::set_loop_enabled(bool enabled) noexcept {
  if (!loaded_entry_.has_value()) {
    return ReplayTheaterError::no_replay_loaded;
  }
  loop_range_.enabled = enabled;
  if (enabled) {
    const std::uint32_t max_frame = last_frame();
    loop_range_.start_frame = std::min(loop_range_.start_frame, max_frame);
    loop_range_.end_frame = std::min(loop_range_.end_frame, max_frame);
    if (loop_range_.start_frame > loop_range_.end_frame) {
      loop_range_.start_frame = loop_range_.end_frame;
    }
    sub_frame_quarters_ = 0U;
    clamp_current_frame_to_active_bounds();
  }
  return ReplayTheaterError::ok;
}

void ReplayPlaybackController::clear_loop_range() noexcept {
  loop_range_.start_frame = 0U;
  loop_range_.end_frame = loaded_entry_.has_value() ? last_frame() : 0U;
  loop_range_.enabled = false;
}

std::uint32_t ReplayPlaybackController::active_min_frame() const noexcept {
  return loop_range_.enabled ? loop_range_.start_frame : 0U;
}

std::uint32_t ReplayPlaybackController::active_max_frame() const noexcept {
  return loop_range_.enabled ? loop_range_.end_frame : last_frame();
}

void ReplayPlaybackController::clamp_current_frame_to_active_bounds() noexcept {
  const std::uint32_t min_frame = active_min_frame();
  const std::uint32_t max_frame = active_max_frame();
  if (current_frame_ < min_frame) {
    current_frame_ = min_frame;
  } else if (current_frame_ > max_frame) {
    current_frame_ = max_frame;
  }
}

}  // namespace captain::agy
