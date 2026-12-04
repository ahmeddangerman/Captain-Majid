#include "captain/classic_agy_save_slots.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace captain::agy {
namespace {
constexpr std::size_t kMaxBinaryBytes = 11 + kCampaignSaveSlotCount * (1 + 126 + kSaveSlotMaxLabelBytes) + 4;
constexpr std::string_view kMagic = "CMJSLOTS";

// Local UTF-8 and JSON primitives; no dependency on a running gameplay session.
bool valid_utf8(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto first = static_cast<unsigned char>(text[i++]);
    if (first < 0x80U) continue;
    unsigned remaining = 0;
    std::uint32_t cp = 0, minimum = 0;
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
void append_codepoint(std::string& out, std::uint32_t cp) {
  if (cp <= 0x7FU) out.push_back(static_cast<char>(cp));
  else if (cp <= 0x7FFU) {
    out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else if (cp <= 0xFFFFU) {
    out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  } else {
    out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
  }
}
void append_string(std::string& out, std::string_view text) {
  out.push_back('"');
  for (const char ch : text) {
    if (ch == '"' || ch == '\\') out.push_back('\\');
    out.push_back(ch); // Validated UTF-8 labels contain no ASCII control bytes.
  }
  out.push_back('"');
}
[[noreturn]] void malformed() { throw std::invalid_argument("Malformed campaign save"); }

class JsonReader {
 public:
  explicit JsonReader(std::string_view input) : input_(input) {}
  void whitespace() noexcept {
    while (pos_ < input_.size() && (input_[pos_] == ' ' || input_[pos_] == '\t' || input_[pos_] == '\r' || input_[pos_] == '\n')) ++pos_;
  }
  bool take(char ch) noexcept {
    whitespace();
    if (pos_ < input_.size() && input_[pos_] == ch) { ++pos_; return true; }
    return false;
  }
  void expect(char ch) { if (!take(ch)) malformed(); }
  bool literal(std::string_view word) noexcept {
    whitespace();
    if (input_.substr(pos_, word.size()) != word) return false;
    pos_ += word.size(); return true;
  }
  bool end() noexcept { whitespace(); return pos_ == input_.size(); }
  std::uint64_t number(std::uint64_t maximum = std::numeric_limits<std::uint64_t>::max()) {
    whitespace();
    const auto start = pos_;
    std::uint64_t value = 0;
    while (pos_ < input_.size() && input_[pos_] >= '0' && input_[pos_] <= '9') {
      const auto digit = static_cast<std::uint64_t>(input_[pos_++] - '0');
      if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10U) malformed();
      value = value * 10U + digit;
    }
    if (pos_ == start || (pos_ - start > 1 && input_[start] == '0') || value > maximum) malformed();
    return value;
  }
  bool boolean() {
    if (literal("true")) return true;
    if (literal("false")) return false;
    malformed();
  }
  std::string string() {
    expect('"'); std::string out;
    while (pos_ < input_.size()) {
      const auto ch = input_[pos_++];
      if (ch == '"') { if (!valid_utf8(out)) malformed(); return out; }
      if (static_cast<unsigned char>(ch) < 0x20U) malformed();
      if (ch != '\\') { out.push_back(ch); continue; }
      if (pos_ == input_.size()) malformed();
      switch (input_[pos_++]) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'u': {
          auto cp = hex4();
          if (cp >= 0xD800U && cp <= 0xDBFFU) {
            if (input_.substr(pos_, 2) != "\\u") malformed();
            pos_ += 2;
            const auto low = hex4();
            if (low < 0xDC00U || low > 0xDFFFU) malformed();
            cp = 0x10000U + ((cp - 0xD800U) << 10U) + low - 0xDC00U;
          } else if (cp >= 0xDC00U && cp <= 0xDFFFU) malformed();
          append_codepoint(out, cp); break;
        }
        default: malformed();
      }
    }
    malformed();
  }
  template<class F> void object(std::size_t field_count, F field) {
    expect('{'); std::set<std::string> seen;
    if (!take('}')) {
      do {
        const auto key = string();
        if (!seen.insert(key).second) malformed();
        expect(':'); field(key);
      } while (take(','));
      expect('}');
    }
    if (seen.size() != field_count) malformed();
  }
 private:
  std::uint32_t hex4() {
    if (input_.size() - pos_ < 4) malformed();
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
      const auto ch = input_[pos_++];
      unsigned digit = 0;
      if (ch >= '0' && ch <= '9') digit = static_cast<unsigned>(ch - '0');
      else if (ch >= 'a' && ch <= 'f') digit = static_cast<unsigned>(ch - 'a' + 10);
      else if (ch >= 'A' && ch <= 'F') digit = static_cast<unsigned>(ch - 'A' + 10);
      else malformed();
      value = (value << 4U) | digit;
    }
    return value;
  }
  std::string_view input_;
  std::size_t pos_ = 0;
};

template<class T, std::size_t N> void read_array(JsonReader& reader, std::array<T, N>& values) {
  reader.expect('[');
  for (std::size_t i = 0; i < N; ++i) {
    if (i != 0) reader.expect(',');
    values[i] = static_cast<T>(reader.number(std::numeric_limits<T>::max()));
  }
  reader.expect(']');
}
CampaignSaveRecord read_record(JsonReader& reader) {
  CampaignSaveRecord r;
  reader.object(5, [&](const std::string& key) {
    if (key == "label") r.label = reader.string();
    else if (key == "saved_timestamp_utc") r.saved_timestamp_utc = reader.number();
    else if (key == "difficulty") r.difficulty = static_cast<DifficultyProfileId>(reader.number(3));
    else if (key == "difficulty_fingerprint") r.difficulty_fingerprint = reader.number();
    else if (key == "campaign") {
      auto& c = r.campaign;
      reader.object(6, [&](const std::string& name) {
        if (name == "current_stage") c.current_stage = static_cast<std::uint8_t>(reader.number(33));
        else if (name == "completed") c.completed = reader.boolean();
        else if (name == "total_matches_played") c.total_matches_played = static_cast<std::uint16_t>(reader.number(65535));
        else if (name == "retries") c.retries = static_cast<std::uint16_t>(reader.number(65535));
        else if (name == "player_levels") read_array(reader, c.player_levels);
        else if (name == "campaign_xp") {
          reader.expect('[');
          for (std::size_t i = 0; i < c.campaign_xp.size(); ++i) {
            if (i != 0) reader.expect(',');
            read_array(reader, c.campaign_xp[i]);
          }
          reader.expect(']');
        } else malformed();
      });
    } else malformed();
  });
  return r;
}
template<class T, std::size_t N> void append_array(std::string& out, const std::array<T, N>& values) {
  out.push_back('[');
  for (std::size_t i = 0; i < N; ++i) { if (i != 0) out.push_back(','); out += std::to_string(values[i]); }
  out.push_back(']');
}
void append_uint(std::vector<std::uint8_t>& out, std::uint64_t value, unsigned bytes) {
  for (unsigned i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(value >> (8U * i)));
}
class BinaryReader {
 public:
  explicit BinaryReader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes), limit_(bytes.size() - 4) {}
  std::uint64_t number(unsigned count) {
    if (limit_ - pos_ < count) malformed();
    std::uint64_t value = 0;
    for (unsigned i = 0; i < count; ++i) value |= static_cast<std::uint64_t>(bytes_[pos_++]) << (8U * i);
    return value;
  }
  bool boolean() { const auto value = number(1); if (value > 1) malformed(); return value != 0; }
  std::string label() {
    const auto size = static_cast<std::size_t>(number(2));
    if (size > kSaveSlotMaxLabelBytes || limit_ - pos_ < size) malformed();
    std::string text(bytes_.begin() + pos_, bytes_.begin() + pos_ + size); pos_ += size; return text;
  }
  bool end() const noexcept { return pos_ == limit_; }
 private:
  const std::vector<std::uint8_t>& bytes_;
  std::size_t limit_;
  std::size_t pos_ = 11;
};
std::string_view difficulty_name(DifficultyProfileId difficulty, SaveSlotsLocale locale) noexcept {
  constexpr std::array<std::string_view, 4> en{"Original", "Story", "Hard", "Custom"};
  constexpr std::array<std::string_view, 4> ar{u8"الأصلي", u8"القصة", u8"صعب", u8"مخصص"};
  constexpr std::array<std::string_view, 4> ja{u8"オリジナル", u8"ストーリー", u8"ハード", u8"カスタム"};
  const auto index = static_cast<std::size_t>(difficulty);
  if (locale == SaveSlotsLocale::ar) return ar[index];
  if (locale == SaveSlotsLocale::ja) return ja[index];
  return en[index];
}
struct TemporarySave {
  std::filesystem::path directory, file;
  ~TemporarySave() {
    std::error_code ec;
    if (!file.empty()) std::filesystem::remove(file, ec);
    if (!directory.empty()) std::filesystem::remove(directory, ec);
  }
};
}  // namespace

bool CampaignSaveRecord::operator==(const CampaignSaveRecord& other) const noexcept {
  return campaign.current_stage == other.campaign.current_stage && campaign.completed == other.campaign.completed &&
      campaign.total_matches_played == other.campaign.total_matches_played && campaign.retries == other.campaign.retries &&
      campaign.player_levels == other.campaign.player_levels && campaign.campaign_xp == other.campaign.campaign_xp &&
      difficulty == other.difficulty && difficulty_fingerprint == other.difficulty_fingerprint &&
      saved_timestamp_utc == other.saved_timestamp_utc && label == other.label;
}
SaveSlotsError validate_campaign_save_record(const CampaignSaveRecord& record) noexcept {
  const auto& c = record.campaign;
  // Same bounds as validate_classic_campaign_state; saving never runs XP or match rules.
  if (c.current_stage > 33 || c.player_levels[0] != 0) return SaveSlotsError::invalid_campaign;
  for (const auto level : c.player_levels) if (level > 127) return SaveSlotsError::invalid_campaign;
  if (record.difficulty > DifficultyProfileId::custom) return SaveSlotsError::invalid_difficulty;
  if (record.label.size() > kSaveSlotMaxLabelBytes || !valid_utf8(record.label)) return SaveSlotsError::invalid_label;
  for (const auto ch : record.label) if (static_cast<unsigned char>(ch) < 0x20U || ch == '\x7f') return SaveSlotsError::invalid_label;
  return SaveSlotsError::ok;
}
std::uint32_t save_slots_crc32(const std::vector<std::uint8_t>& bytes) noexcept {
  std::uint32_t crc = 0xFFFFFFFFU;
  for (const auto byte : bytes) {
    crc ^= byte;
    for (unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1U) ^ ((crc & 1U) != 0 ? 0xEDB88320U : 0U);
  }
  return crc ^ 0xFFFFFFFFU;
}
const CampaignSaveRecord* CampaignSaveSlots::slot(std::size_t index) const noexcept {
  return index < slots_.size() && slots_[index] ? &*slots_[index] : nullptr;
}
std::size_t CampaignSaveSlots::occupied_count() const noexcept {
  return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(), [](const auto& value) { return value.has_value(); }));
}
SaveSlotsError CampaignSaveSlots::write_slot(std::size_t index, const CampaignSaveRecord& record) {
  if (index >= slots_.size()) return SaveSlotsError::slot_out_of_range;
  const auto error = validate_campaign_save_record(record);
  if (error != SaveSlotsError::ok) return error;
  CampaignSaveRecord copy = record;
  slots_[index] = std::move(copy); return SaveSlotsError::ok;
}
SaveSlotsError CampaignSaveSlots::read_slot(std::size_t index, CampaignSaveRecord& out,
                                           std::optional<std::uint64_t> expected_fingerprint) const {
  if (index >= slots_.size()) return SaveSlotsError::slot_out_of_range;
  const auto* record = slot(index);
  if (!record) return SaveSlotsError::slot_empty;
  if (expected_fingerprint && record->difficulty_fingerprint != *expected_fingerprint) return SaveSlotsError::fingerprint_mismatch;
  CampaignSaveRecord copy = *record; out = std::move(copy); return SaveSlotsError::ok;
}
SaveSlotsError CampaignSaveSlots::erase_slot(std::size_t index) noexcept {
  if (index >= slots_.size()) return SaveSlotsError::slot_out_of_range;
  if (!slots_[index]) return SaveSlotsError::slot_empty;
  slots_[index].reset(); return SaveSlotsError::ok;
}
SaveSlotsError CampaignSaveSlots::summarize_slot(std::size_t index, SaveSlotsLocale locale, SaveSlotSummary& out) const {
  if (index >= slots_.size()) return SaveSlotsError::slot_out_of_range;
  if (locale > SaveSlotsLocale::ja) return SaveSlotsError::invalid_locale;
  SaveSlotSummary summary;
  summary.is_rtl = locale == SaveSlotsLocale::ar;
  const auto* record = slot(index);
  summary.occupied = record != nullptr;
  if (!record) summary.text = locale == SaveSlotsLocale::ar ? u8"فارغ" : locale == SaveSlotsLocale::ja ? u8"空き" : "Empty";
  else {
    const auto stage = std::to_string(static_cast<unsigned>(record->campaign.current_stage) + 1U) + "/34";
    const auto slot_number = std::to_string(index + 1);
    if (locale == SaveSlotsLocale::ar)
      summary.text = u8"الخانة \u2066" + slot_number + u8"\u2069 | المرحلة \u2066" + stage + u8"\u2069";
    else if (locale == SaveSlotsLocale::ja) summary.text = u8"スロット " + slot_number + u8" | ステージ " + stage;
    else summary.text = "Slot " + slot_number + " | Stage " + stage;
    summary.text += " | "; summary.text += difficulty_name(record->difficulty, locale);
    if (record->campaign.completed) summary.text += locale == SaveSlotsLocale::ar ? u8" | مكتمل" : locale == SaveSlotsLocale::ja ? u8" | クリア" : " | Complete";
    if (!record->label.empty()) summary.text += u8" | \u2068" + record->label + u8"\u2069";
  }
  // Explicit paragraph direction with isolated numbers and user-provided labels.
  if (summary.is_rtl) summary.text = u8"\u2067" + summary.text + u8"\u2069";
  out = std::move(summary); return SaveSlotsError::ok;
}
std::vector<std::uint8_t> CampaignSaveSlots::serialize_binary() const {
  std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
  out.reserve(kMaxBinaryBytes); append_uint(out, 1, 2); append_uint(out, kCampaignSaveSlotCount, 1);
  for (const auto& value : slots_) {
    append_uint(out, value ? 1 : 0, 1);
    if (!value) continue;
    const auto& r = *value; const auto& c = r.campaign;
    append_uint(out, c.current_stage, 1); append_uint(out, c.completed ? 1 : 0, 1);
    append_uint(out, c.total_matches_played, 2); append_uint(out, c.retries, 2);
    for (const auto level : c.player_levels) append_uint(out, level, 1);
    for (const auto& act : c.campaign_xp) for (const auto xp : act) append_uint(out, xp, 2);
    append_uint(out, static_cast<std::uint8_t>(r.difficulty), 1);
    append_uint(out, r.difficulty_fingerprint, 8); append_uint(out, r.saved_timestamp_utc, 8);
    append_uint(out, r.label.size(), 2); out.insert(out.end(), r.label.begin(), r.label.end());
  }
  append_uint(out, save_slots_crc32(out), 4); return out;
}
SaveSlotsError CampaignSaveSlots::parse_binary(const std::vector<std::uint8_t>& bytes, CampaignSaveSlots& out) {
  if (bytes.size() < 23 || bytes.size() > kMaxBinaryBytes || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) return SaveSlotsError::invalid_binary;
  if (bytes[8] != 1 || bytes[9] != 0) return SaveSlotsError::unsupported_version;
  if (bytes[10] != kCampaignSaveSlotCount) return SaveSlotsError::invalid_binary;
  std::uint32_t stored_crc = 0;
  for (unsigned i = 0; i < 4; ++i) stored_crc |= static_cast<std::uint32_t>(bytes[bytes.size() - 4 + i]) << (8U * i);
  if (save_slots_crc32(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 4)) != stored_crc) return SaveSlotsError::checksum_mismatch;
  CampaignSaveSlots parsed;
  try {
    BinaryReader reader(bytes);
    for (std::size_t i = 0; i < kCampaignSaveSlotCount; ++i) {
      if (!reader.boolean()) continue;
      CampaignSaveRecord r; auto& c = r.campaign;
      c.current_stage = static_cast<std::uint8_t>(reader.number(1)); c.completed = reader.boolean();
      c.total_matches_played = static_cast<std::uint16_t>(reader.number(2)); c.retries = static_cast<std::uint16_t>(reader.number(2));
      for (auto& level : c.player_levels) level = static_cast<std::uint8_t>(reader.number(1));
      for (auto& act : c.campaign_xp) for (auto& xp : act) xp = static_cast<std::uint16_t>(reader.number(2));
      r.difficulty = static_cast<DifficultyProfileId>(reader.number(1));
      r.difficulty_fingerprint = reader.number(8); r.saved_timestamp_utc = reader.number(8); r.label = reader.label();
      const auto error = parsed.write_slot(i, r);
      if (error != SaveSlotsError::ok) return error;
    }
    if (!reader.end()) return SaveSlotsError::invalid_binary;
  } catch (const std::invalid_argument&) { return SaveSlotsError::invalid_binary; }
  out = std::move(parsed); return SaveSlotsError::ok;
}
std::string CampaignSaveSlots::serialize_json() const {
  std::string out = "{\"schema_version\":1,\"slots\":[";
  for (std::size_t i = 0; i < slots_.size(); ++i) {
    if (i != 0) out.push_back(',');
    if (!slots_[i]) { out += "null"; continue; }
    const auto& r = *slots_[i]; const auto& c = r.campaign;
    out += "{\"label\":"; append_string(out, r.label);
    out += ",\"saved_timestamp_utc\":" + std::to_string(r.saved_timestamp_utc);
    out += ",\"difficulty\":" + std::to_string(static_cast<std::uint8_t>(r.difficulty));
    out += ",\"difficulty_fingerprint\":" + std::to_string(r.difficulty_fingerprint);
    out += ",\"campaign\":{\"current_stage\":" + std::to_string(c.current_stage);
    out += ",\"completed\":"; out += c.completed ? "true" : "false";
    out += ",\"total_matches_played\":" + std::to_string(c.total_matches_played);
    out += ",\"retries\":" + std::to_string(c.retries);
    out += ",\"player_levels\":"; append_array(out, c.player_levels);
    out += ",\"campaign_xp\":[";
    for (std::size_t act = 0; act < c.campaign_xp.size(); ++act) { if (act != 0) out.push_back(','); append_array(out, c.campaign_xp[act]); }
    out += "]}}";
  }
  out += "]}"; return out;
}
SaveSlotsError CampaignSaveSlots::parse_json(std::string_view json, CampaignSaveSlots& out) {
  if (json.size() > 65536) return SaveSlotsError::invalid_json;
  CampaignSaveSlots parsed;
  try {
    JsonReader reader(json);
    reader.object(2, [&](const std::string& key) {
      if (key == "schema_version") { if (reader.number() != 1) malformed(); }
      else if (key == "slots") {
        reader.expect('[');
        for (std::size_t i = 0; i < kCampaignSaveSlotCount; ++i) {
          if (i != 0) reader.expect(',');
          if (!reader.literal("null")) {
            const auto r = read_record(reader);
            if (parsed.write_slot(i, r) != SaveSlotsError::ok) malformed();
          }
        }
        reader.expect(']');
      } else malformed();
    });
    if (!reader.end()) malformed();
  } catch (const std::invalid_argument&) { return SaveSlotsError::invalid_json; }
  out = std::move(parsed); return SaveSlotsError::ok;
}
SaveSlotsError CampaignSaveSlots::save_file(const std::filesystem::path& path) const {
  if (path.empty() || path.filename().empty()) return SaveSlotsError::io_error;
  try {
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec)) return SaveSlotsError::io_error;
    const auto parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
    if (!std::filesystem::is_directory(parent)) return SaveSlotsError::io_error;
    TemporarySave temp;
    static std::atomic<std::uint64_t> sequence{0};
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
      const auto name = ".cmjslots-tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(sequence.fetch_add(1));
      auto candidate = parent / name;
      if (std::filesystem::create_directory(candidate, ec)) { temp.directory = std::move(candidate); break; }
      if (ec) return SaveSlotsError::io_error;
    }
    if (temp.directory.empty()) return SaveSlotsError::io_error;
    temp.file = temp.directory / "slots.bin";
    const auto bytes = serialize_binary();
    {
      std::ofstream file(temp.file, std::ios::binary | std::ios::trunc);
      if (!file) return SaveSlotsError::io_error;
      file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
      file.flush(); file.close();
      if (!file) return SaveSlotsError::io_error;
    }
#ifdef _WIN32
    if (!MoveFileExW(temp.file.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return SaveSlotsError::io_error;
#else
    std::filesystem::rename(temp.file, path, ec);
    if (ec) return SaveSlotsError::io_error;
#endif
    return SaveSlotsError::ok;
  } catch (const std::filesystem::filesystem_error&) { return SaveSlotsError::io_error; }
    catch (const std::ios_base::failure&) { return SaveSlotsError::io_error; }
}
SaveSlotsError CampaignSaveSlots::load_file(const std::filesystem::path& path) {
  try {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return SaveSlotsError::io_error;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return SaveSlotsError::io_error;
    const auto size = file.tellg();
    if (size < 0 || size > static_cast<std::streamoff>(kMaxBinaryBytes)) return SaveSlotsError::invalid_binary;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size)); file.seekg(0);
    if (!bytes.empty()) file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) return SaveSlotsError::io_error;
    return parse_binary(bytes, *this);
  } catch (const std::filesystem::filesystem_error&) { return SaveSlotsError::io_error; }
    catch (const std::ios_base::failure&) { return SaveSlotsError::io_error; }
}
}  // namespace captain::agy
