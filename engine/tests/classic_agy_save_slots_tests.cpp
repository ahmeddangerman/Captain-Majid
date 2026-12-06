#include "captain/classic_agy_save_slots.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {
using namespace captain::agy;
unsigned checks = 0, groups = 0, failures = 0;
void check(bool value, const char* expression, int line) {
  ++checks;
  if (!value) throw std::runtime_error(std::to_string(line) + ": " + expression);
}
#define CHECK(x) check((x), #x, __LINE__)
#define OK(x) CHECK((x) == SaveSlotsError::ok)
template<class F> void run(const char* name, F test) {
  ++groups;
  try { test(); }
  catch (const std::exception& e) { ++failures; std::cerr << name << ": " << e.what() << '\n'; }
}
CampaignSaveRecord record(std::uint8_t stage = 0) {
  CampaignSaveRecord r;
  r.campaign.current_stage = stage;
  r.campaign.completed = stage == 33;
  r.campaign.total_matches_played = 65535;
  r.campaign.retries = 321;
  for (std::size_t i = 1; i < r.campaign.player_levels.size(); ++i)
    r.campaign.player_levels[i] = static_cast<std::uint8_t>((i * 7) % 128);
  for (std::size_t act = 0; act < 3; ++act)
    for (std::size_t i = 0; i < 11; ++i)
      r.campaign.campaign_xp[act][i] = static_cast<std::uint16_t>(act * 20000 + i * 2000);
  r.campaign.campaign_xp[2][10] = 65535;
  r.difficulty = DifficultyProfileId::hard;
  r.difficulty_fingerprint = std::numeric_limits<std::uint64_t>::max();
  r.saved_timestamp_utc = 1234567890123456789ULL;
  r.label = u8"Majid مجيد 日本 😀 \"\\";
  return r;
}
std::string replace(std::string text, const std::string& from, const std::string& to) {
  const auto pos = text.find(from); CHECK(pos != std::string::npos);
  text.replace(pos, from.size(), to); return text;
}
void repair_crc(std::vector<std::uint8_t>& bytes) {
  CHECK(bytes.size() >= 4);
  bytes.resize(bytes.size() - 4);
  const auto crc = save_slots_crc32(bytes);
  for (unsigned shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(crc >> shift));
}
void slots_and_atomic_errors() {
  CampaignSaveSlots store;
  CHECK(store.occupied_count() == 0); CHECK(store.slot(0) == nullptr); CHECK(store.slot(8) == nullptr);
  CampaignSaveRecord out = record(9); const auto before_out = out;
  CHECK(store.read_slot(0, out) == SaveSlotsError::slot_empty); CHECK(out == before_out);
  CHECK(store.read_slot(8, out) == SaveSlotsError::slot_out_of_range); CHECK(out == before_out);
  CHECK(store.erase_slot(0) == SaveSlotsError::slot_empty);
  CHECK(store.erase_slot(8) == SaveSlotsError::slot_out_of_range);
  for (std::size_t i = 0; i < kCampaignSaveSlotCount; ++i) OK(store.write_slot(i, record(static_cast<std::uint8_t>(i))));
  CHECK(store.occupied_count() == 8); const auto before = store.serialize_binary();
  CHECK(store.write_slot(8, record()) == SaveSlotsError::slot_out_of_range);
  CHECK(store.write_slot(std::numeric_limits<std::size_t>::max(), record()) == SaveSlotsError::slot_out_of_range);
  auto bad = record(); bad.campaign.current_stage = 34;
  CHECK(store.write_slot(4, bad) == SaveSlotsError::invalid_campaign); CHECK(store.serialize_binary() == before);
  bad = record(); bad.difficulty = static_cast<DifficultyProfileId>(255);
  CHECK(store.write_slot(4, bad) == SaveSlotsError::invalid_difficulty); CHECK(store.serialize_binary() == before);
  bad = record(); bad.label.assign(kSaveSlotMaxLabelBytes + 1, 'x');
  CHECK(store.write_slot(4, bad) == SaveSlotsError::invalid_label); CHECK(store.serialize_binary() == before);
  CHECK(store.read_slot(4, out, std::uint64_t{0}) == SaveSlotsError::fingerprint_mismatch); CHECK(out == before_out);
  OK(store.read_slot(4, out, std::numeric_limits<std::uint64_t>::max())); CHECK(out == record(4));
  auto changed = record(33); OK(store.write_slot(7, changed)); changed.label = "external mutation";
  CHECK(store.slot(7)->label != changed.label);
  OK(store.write_slot(7, *store.slot(0))); CHECK(*store.slot(7) == *store.slot(0));
  OK(store.erase_slot(3)); CHECK(store.slot(3) == nullptr); CHECK(store.occupied_count() == 7);
}
void validation() {
  auto r = record(); OK(validate_campaign_save_record(r));
  r.campaign.current_stage = 34; CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_campaign);
  r = record(); r.campaign.player_levels[0] = 1; CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_campaign);
  for (std::size_t i = 1; i < 35; ++i) {
    r = record(); r.campaign.player_levels[i] = 128; CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_campaign);
  }
  r = record(); r.difficulty = static_cast<DifficultyProfileId>(255); CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_difficulty);
  for (auto id : {DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard, DifficultyProfileId::custom}) {
    r = record(); r.difficulty = id; r.difficulty_fingerprint = 0; OK(validate_campaign_save_record(r));
  }
  r = record(); r.label = std::string(kSaveSlotMaxLabelBytes, 'x'); OK(validate_campaign_save_record(r));
  r.label.push_back('x'); CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_label);
  for (const std::string bad : {std::string("\xc0\xaf"), std::string("\xed\xa0\x80"), std::string("\xf4\x90\x80\x80"),
                               std::string("\x80"), std::string("\xe2\x82"), std::string("\n"), std::string(1, '\0')}) {
    r = record(); r.label = bad; CHECK(validate_campaign_save_record(r) == SaveSlotsError::invalid_label);
  }
}
void crc_known_vectors() {
  CHECK(save_slots_crc32({}) == 0);
  const std::string known = "123456789";
  CHECK(save_slots_crc32(std::vector<std::uint8_t>(known.begin(), known.end())) == 0xCBF43926U);
  const std::string fox = "The quick brown fox jumps over the lazy dog";
  CHECK(save_slots_crc32(std::vector<std::uint8_t>(fox.begin(), fox.end())) == 0x414FA339U);
}
void binary_layout_and_roundtrips() {
  CampaignSaveSlots store, decoded;
  auto bytes = store.serialize_binary(); CHECK(bytes.size() == 23);
  CHECK(std::string(bytes.begin(), bytes.begin() + 8) == "CMJSLOTS"); CHECK(bytes[8] == 1); CHECK(bytes[9] == 0); CHECK(bytes[10] == 8);
  OK(CampaignSaveSlots::parse_binary(bytes, decoded)); CHECK(decoded.occupied_count() == 0);
  for (std::uint8_t stage = 0; stage < 34; ++stage) {
    auto r = record(stage); r.difficulty = static_cast<DifficultyProfileId>(stage % 4);
    OK(store.write_slot(stage % 8, r));
    OK(CampaignSaveSlots::parse_binary(store.serialize_binary(), decoded));
    CHECK(decoded.serialize_binary() == store.serialize_binary()); CHECK(*decoded.slot(stage % 8) == r);
    CampaignSaveSlots from_json; OK(CampaignSaveSlots::parse_json(decoded.serialize_json(), from_json));
    CHECK(from_json.serialize_binary() == store.serialize_binary());
  }
  CampaignSaveSlots one; auto r = record(33); r.label.clear(); OK(one.write_slot(0, r)); bytes = one.serialize_binary();
  CHECK(bytes[11] == 1); CHECK(bytes[12] == 33); CHECK(bytes[13] == 1);
  CHECK(bytes[14] == 255 && bytes[15] == 255); CHECK(bytes[16] == 65 && bytes[17] == 1);
  CHECK(bytes[18] == 0); CHECK(bytes[19] == 7); CHECK(bytes[119] == 2);
  for (std::size_t i = 120; i < 128; ++i) CHECK(bytes[i] == 255);
  CHECK(bytes[128] == 0x15 && bytes[129] == 0x81); CHECK(bytes[136] == 0 && bytes[137] == 0);
  std::vector<std::uint8_t> body(bytes.begin(), bytes.end() - 4);
  const auto crc = save_slots_crc32(body);
  for (unsigned i = 0; i < 4; ++i) CHECK(bytes[bytes.size() - 4 + i] == static_cast<std::uint8_t>(crc >> (8 * i)));
}
void binary_atomic_corruption() {
  CampaignSaveSlots source, out; OK(source.write_slot(0, record())); OK(out.write_slot(7, record(33)));
  const auto bytes = source.serialize_binary(), before = out.serialize_binary();
  for (std::size_t n = 0; n < bytes.size(); ++n) {
    CHECK(CampaignSaveSlots::parse_binary(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + n), out) != SaveSlotsError::ok);
    CHECK(out.serialize_binary() == before);
  }
  // Every single-bit corruption of header, content, label and checksum must reject.
  for (std::size_t i = 0; i < bytes.size(); ++i) for (unsigned bit = 0; bit < 8; ++bit) {
    auto bad = bytes; bad[i] ^= static_cast<std::uint8_t>(1U << bit);
    CHECK(CampaignSaveSlots::parse_binary(bad, out) != SaveSlotsError::ok); CHECK(out.serialize_binary() == before);
  }
  for (const auto offset : {std::size_t{8}, std::size_t{10}, std::size_t{11}, std::size_t{12}, std::size_t{13},
                            std::size_t{18}, std::size_t{19}, std::size_t{119}, std::size_t{136}, std::size_t{138}}) {
    auto bad = bytes; bad[offset] = 255; repair_crc(bad);
    CHECK(CampaignSaveSlots::parse_binary(bad, out) != SaveSlotsError::ok); CHECK(out.serialize_binary() == before);
  }
  auto bad = bytes; bad.insert(bad.end() - 4, 0); repair_crc(bad);
  CHECK(CampaignSaveSlots::parse_binary(bad, out) != SaveSlotsError::ok); CHECK(out.serialize_binary() == before);
  bad.assign(4097, 0); CHECK(CampaignSaveSlots::parse_binary(bad, out) != SaveSlotsError::ok); CHECK(out.serialize_binary() == before);
}
void occupancy_and_boundaries() {
  // Exercise every sparse/dense layout so null slots cannot shift a later record.
  for (unsigned mask = 0; mask < 256; ++mask) {
    CampaignSaveSlots store, binary, json;
    unsigned occupied = 0;
    for (std::size_t i = 0; i < 8; ++i) {
      if ((mask & (1U << i)) == 0) continue;
      ++occupied;
      auto r = record(static_cast<std::uint8_t>(i * 4));
      r.label.assign(kSaveSlotMaxLabelBytes, static_cast<char>('a' + i));
      r.campaign.player_levels.fill(i % 2 == 0 ? std::uint8_t{0} : std::uint8_t{127});
      r.campaign.player_levels[0] = 0;
      for (auto& act : r.campaign.campaign_xp) act.fill(i % 2 == 0 ? std::uint16_t{0} : std::uint16_t{65535});
      r.difficulty_fingerprint = 9007199254740993ULL + i;
      OK(store.write_slot(i, r));
    }
    CHECK(store.occupied_count() == occupied);
    OK(CampaignSaveSlots::parse_binary(store.serialize_binary(), binary));
    OK(CampaignSaveSlots::parse_json(store.serialize_json(), json));
    CHECK(binary.serialize_json() == store.serialize_json()); CHECK(json.serialize_binary() == store.serialize_binary());
    if (mask == 255) CHECK(store.serialize_binary().size() == 2055);
  }
}
void json_roundtrip() {
  CampaignSaveSlots store, decoded;
  OK(CampaignSaveSlots::parse_json(" {\"slots\":[null,null,null,null,null,null,null,null], \"schema_version\":1} ", decoded));
  CHECK(decoded.occupied_count() == 0);
  for (std::size_t i = 0; i < 8; ++i) OK(store.write_slot(i, record(static_cast<std::uint8_t>(i * 4))));
  OK(CampaignSaveSlots::parse_json("\t\n" + store.serialize_json() + "\r\n", decoded));
  CHECK(decoded.serialize_binary() == store.serialize_binary()); CHECK(decoded.serialize_json() == store.serialize_json());
  auto json = replace(store.serialize_json(), "Majid", "\\u004dajid\\ud83d\\ude00\\/");
  OK(CampaignSaveSlots::parse_json(json, decoded)); CHECK(decoded.slot(0)->label.find(u8"Majid😀/") == 0);
  auto r = record(); r.label.clear(); r.difficulty_fingerprint = 0; r.saved_timestamp_utc = std::numeric_limits<std::uint64_t>::max();
  OK(store.write_slot(0, r)); OK(CampaignSaveSlots::parse_json(store.serialize_json(), decoded)); CHECK(*decoded.slot(0) == r);
}
void json_atomic_errors() {
  CampaignSaveSlots store; OK(store.write_slot(0, record())); const auto before = store.serialize_json();
  std::vector<std::string> bad{"", "[]", "{}", before + "x", before.substr(0, before.size() - 1),
    "{\"schema_version\":1,\"slots\":[null]}", "{\"schema_version\":1,\"slots\":[null,null,null,null,null,null,null,null,null]}",
    replace(before, "\"schema_version\":1", "\"schema_version\":2"),
    replace(before, "\"schema_version\":1", "\"schema_version\":1,\"schema_version\":1"),
    replace(before, "\"label\":", "\"alien\":"),
    replace(before, "\"label\":", "\"label\":\"x\",\"label\":"),
    replace(before, "\"current_stage\":0", "\"current_stage\":34"),
    replace(before, "\"completed\":false", "\"completed\":2"),
    replace(before, "\"retries\":321", "\"retries\":65536"),
    replace(before, "\"player_levels\":[0,7", "\"player_levels\":[1,7"),
    replace(before, "\"player_levels\":[0,7", "\"player_levels\":[0,128"),
    replace(before, "\"campaign_xp\":[[0,2000", "\"campaign_xp\":[[0,65536"),
    replace(before, "\"player_levels\":[", "\"player_levels\":[0,"),
    replace(before, "\"campaign_xp\":[", "\"campaign_xp\":[[],"),
    replace(before, "\"difficulty\":2", "\"difficulty\":4"),
    replace(before, "\"difficulty_fingerprint\":18446744073709551615", "\"difficulty_fingerprint\":18446744073709551616")};
  for (const std::string number : {"-1", "01", "1.0", "1e2", "true", "null", "\"1\""})
    bad.push_back(replace(before, "\"retries\":321", "\"retries\":" + number));
  for (const std::string text : {"\\ud800", "\\udc00", "\\ud800\\u0041", "\\uZZZZ", "\\q", "\n", "\xc0\xaf", "\\u0000", "\\n"})
    bad.push_back(replace(before, "Majid", text));
  CampaignSaveSlots later;
  OK(later.write_slot(0, record())); OK(later.write_slot(7, record(33)));
  bad.push_back(replace(later.serialize_json(), "\"current_stage\":33", "\"current_stage\":34"));
  bad.push_back(replace(later.serialize_json(), "\"schema_version\":1,", ""));
  for (const auto& text : bad) { CHECK(CampaignSaveSlots::parse_json(text, store) != SaveSlotsError::ok); CHECK(store.serialize_json() == before); }
  CHECK(CampaignSaveSlots::parse_json(std::string(65537, ' '), store) == SaveSlotsError::invalid_json);
  CHECK(store.serialize_json() == before);
  for (std::size_t n = 0; n < before.size(); ++n) {
    CHECK(CampaignSaveSlots::parse_json(std::string_view(before).substr(0, n), store) != SaveSlotsError::ok); CHECK(store.serialize_json() == before);
  }
}
void summaries() {
  CampaignSaveSlots store; SaveSlotSummary s;
  for (auto locale : {SaveSlotsLocale::en, SaveSlotsLocale::ar, SaveSlotsLocale::ja}) {
    OK(store.summarize_slot(0, locale, s)); CHECK(!s.occupied); CHECK(!s.text.empty()); CHECK(s.is_rtl == (locale == SaveSlotsLocale::ar));
  }
  for (auto id : {DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard, DifficultyProfileId::custom}) {
    auto r = record(33); r.difficulty = id; OK(store.write_slot(7, r));
    for (auto locale : {SaveSlotsLocale::en, SaveSlotsLocale::ar, SaveSlotsLocale::ja}) {
      OK(store.summarize_slot(7, locale, s)); CHECK(s.occupied); CHECK(s.is_rtl == (locale == SaveSlotsLocale::ar));
      CHECK(s.text.find("34/34") != std::string::npos); CHECK(s.text.find(r.label) != std::string::npos);
      if (locale == SaveSlotsLocale::ar) { CHECK(s.text.find(u8"المرحلة") != std::string::npos); CHECK(s.text.find(u8"\u2067") == 0); }
      if (locale == SaveSlotsLocale::ja) CHECK(s.text.find(u8"ステージ") != std::string::npos);
      if (locale == SaveSlotsLocale::en) CHECK(s.text.find("Complete") != std::string::npos);
    }
  }
  const auto text = s.text; const bool rtl = s.is_rtl;
  CHECK(store.summarize_slot(8, SaveSlotsLocale::en, s) == SaveSlotsError::slot_out_of_range); CHECK(s.text == text && s.is_rtl == rtl);
  CHECK(store.summarize_slot(0, static_cast<SaveSlotsLocale>(255), s) == SaveSlotsError::invalid_locale); CHECK(s.text == text);
  OK(store.write_slot(0, record())); OK(store.summarize_slot(0, SaveSlotsLocale::en, s)); CHECK(s.text.find("1/34") != std::string::npos);
}
std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void persistence() {
  const auto cwd = std::filesystem::current_path();
  CHECK(cwd.filename() == "codex-scratch-task018-saves");
  const auto target = cwd / std::filesystem::u8path(u8"slot-مجيد-日本.cmjslots");
  CampaignSaveSlots store, loaded; OK(store.write_slot(7, record(33))); OK(store.save_file(target));
  CHECK(read_bytes(target) == store.serialize_binary()); OK(loaded.load_file(target)); CHECK(loaded.serialize_binary() == store.serialize_binary());
  OK(store.write_slot(0, record())); OK(store.save_file(target)); OK(loaded.load_file(target)); CHECK(loaded.occupied_count() == 2);
  const auto prior = read_bytes(target), before = loaded.serialize_binary();
  auto replacement = record(); replacement.label = "different replacement payload";
  OK(store.write_slot(0, replacement)); CHECK(store.serialize_binary() != prior);
#ifdef _WIN32
  // Deny delete/write sharing: fail during the final replace of a REAL prior save.
  // This exercises cleanup after writing the temporary file, beyond preflight errors.
  const HANDLE locked = CreateFileW(target.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(locked != INVALID_HANDLE_VALUE);
  const auto replacement_error = store.save_file(target);
  const bool unlocked = CloseHandle(locked) != 0;
  CHECK(unlocked); CHECK(replacement_error == SaveSlotsError::io_error);
  CHECK(read_bytes(target) == prior); CHECK(loaded.serialize_binary() == before);
#endif
  CHECK(store.save_file(cwd / "absent-parent-018" / "save.bin") == SaveSlotsError::io_error); CHECK(read_bytes(target) == prior);
  CHECK(store.save_file(cwd) == SaveSlotsError::io_error); CHECK(read_bytes(target) == prior);
  CHECK(store.save_file({}) == SaveSlotsError::io_error); CHECK(read_bytes(target) == prior);
  CHECK(loaded.load_file(cwd / "does-not-exist-018") == SaveSlotsError::io_error); CHECK(loaded.serialize_binary() == before);
  CHECK(loaded.load_file(cwd) == SaveSlotsError::io_error); CHECK(loaded.serialize_binary() == before);
  const auto corrupt = cwd / "corrupt-slots.bin";
  { std::ofstream file(corrupt, std::ios::binary); file << "CMJSLOTS corrupted"; }
  CHECK(loaded.load_file(corrupt) != SaveSlotsError::ok); CHECK(loaded.serialize_binary() == before);
  { std::ofstream file(corrupt, std::ios::binary); file << std::string(10000, 'x'); }
  CHECK(loaded.load_file(corrupt) != SaveSlotsError::ok); CHECK(loaded.serialize_binary() == before);
  OK(store.erase_slot(0)); OK(store.erase_slot(7)); OK(store.save_file(target)); OK(loaded.load_file(target)); CHECK(loaded.occupied_count() == 0);
  for (const auto& item : std::filesystem::directory_iterator(cwd)) CHECK(item.path().filename().u8string().find(".cmjslots-tmp-") == std::string::npos);
  CHECK(std::filesystem::remove(target)); CHECK(std::filesystem::remove(corrupt));
}
void sprint15_wave_c_all_slots_trilingual_and_roundtrip() {
  CampaignSaveSlots store, decoded;
  for (std::size_t idx = 0; idx < kCampaignSaveSlotCount; ++idx) {
    auto r = record(static_cast<std::uint8_t>((idx * 4u) % 34u));
    r.label = u8"Slot-" + std::to_string(idx + 1u) + u8" \u062E\u0627\u0646\u0629 \u30B9\u30ED\u30C3\u30C8";
    OK(store.write_slot(idx, r));
    for (auto locale : {SaveSlotsLocale::en, SaveSlotsLocale::ar, SaveSlotsLocale::ja}) {
      SaveSlotSummary s{};
      OK(store.summarize_slot(idx, locale, s));
      CHECK(s.occupied);
      CHECK(s.is_rtl == (locale == SaveSlotsLocale::ar));
      CHECK(s.text.find(r.label) != std::string::npos);
      if (locale == SaveSlotsLocale::ar) CHECK(s.text.find(u8"\u2067") == 0);
      if (locale == SaveSlotsLocale::ja) CHECK(s.text.find(u8"\u30B9\u30C6\u30FC\u30B8") != std::string::npos);
    }
  }
  OK(CampaignSaveSlots::parse_json(store.serialize_json(), decoded));
  CHECK(decoded.serialize_binary() == store.serialize_binary());
}
}  // namespace
int main() {
  run("slots and atomic errors", slots_and_atomic_errors); run("record validation", validation);
  run("IEEE CRC-32 known vectors", crc_known_vectors); run("binary layout and roundtrips", binary_layout_and_roundtrips);
  run("binary atomic corruption", binary_atomic_corruption); run("JSON roundtrips", json_roundtrip);
  run("all occupancy masks and maximum records", occupancy_and_boundaries);
  run("JSON atomic errors", json_atomic_errors); run("EN/AR-RTL/JA summaries", summaries); run("persistent files", persistence);
  run("Sprint 15 Wave C all-slots trilingual summaries & roundtrip", sprint15_wave_c_all_slots_trilingual_and_roundtrip);
  std::cout << groups - failures << '/' << groups << " groups, " << checks << " checks, " << failures << " failures\n";
  return failures == 0 ? 0 : 1;
}
