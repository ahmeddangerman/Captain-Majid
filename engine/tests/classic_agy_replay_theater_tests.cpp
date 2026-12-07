#include "captain/classic_agy_replay_theater.hpp"
#include "captain/classic_choreo_host_bridge.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace captain::agy;
unsigned checks = 0;
unsigned groups = 0;
unsigned failures = 0;
void check(bool value, const char* expression, int line) {
  ++checks;
  if (!value) throw std::runtime_error(std::to_string(line) + ": " + expression);
}
#define CHECK(x) check((x), #x, __LINE__)
#define OK(x) CHECK((x) == ReplayTheaterError::ok)
template<class F> void run(const char* name, F test) {
  ++groups;
  try { test(); }
  catch (const std::exception& e) { ++failures; std::cerr << name << ": " << e.what() << '\n'; }
}
ReplayEntry entry(std::string id = "match") {
  ReplayEntry e;
  e.recording_id = std::move(id);
  e.title = u8"Majid مجيد 日本";
  e.total_input_frames = 100;
  e.final_state_sha256 = std::string(64, 'a');
  e.bookmarks = {{99, ReplayBookmarkKind::full_time, "end"},
                 {20, ReplayBookmarkKind::goal, "goal"},
                 {0, ReplayBookmarkKind::kickoff, "start"},
                 {20, ReplayBookmarkKind::halftime, "half"},
                 {40, ReplayBookmarkKind::special_shot, "shot"},
                 {80, ReplayBookmarkKind::penalty, "penalty"}};
  return e;
}
std::string replace(std::string text, const std::string& from, const std::string& to) {
  const auto pos = text.find(from);
  CHECK(pos != std::string::npos);
  text.replace(pos, from.size(), to);
  return text;
}
void validation() {
  auto e = entry();
  OK(validate_replay_entry(e));
  e.recording_id.clear(); CHECK(validate_replay_entry(e) == ReplayTheaterError::empty_recording_id);
  e = entry(); e.total_input_frames = 0; CHECK(validate_replay_entry(e) == ReplayTheaterError::invalid_total_frames);
  for (const std::string s : {std::string(), std::string(63, 'a'), std::string(65, 'a'), std::string(64, 'z')}) {
    CHECK(!is_valid_sha256_hex(s));
    e = entry(); e.final_state_sha256 = s;
    CHECK(validate_replay_entry(e) == ReplayTheaterError::invalid_sha256_digest);
  }
  CHECK(is_valid_sha256_hex(std::string(64, 'F')));
  e = entry(); e.bookmarks[0].frame_index = 100;
  CHECK(validate_replay_entry(e) == ReplayTheaterError::bookmark_out_of_range);
  e = entry(); e.rules_revision = ReplayRulesRevision::explicit_revision(0);
  CHECK(validate_replay_entry(e) == ReplayTheaterError::invalid_rules_revision);
  e.rules_revision = {ReplayRulesRevisionKind::revision_2_current, 8};
  CHECK(validate_replay_entry(e) == ReplayTheaterError::invalid_rules_revision);
}
void invalid_enums() {
  auto e = entry(); e.aspect_ratio = static_cast<ReplayAspectRatio>(255);
  CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
  e = entry(); e.provenance = static_cast<ReplayProvenance>(255);
  CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
  e = entry(); e.rules_revision.kind = static_cast<ReplayRulesRevisionKind>(255);
  CHECK(validate_replay_entry(e) == ReplayTheaterError::invalid_rules_revision);
  e = entry(); e.bookmarks[0].kind = static_cast<ReplayBookmarkKind>(255);
  CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
}
void invalid_utf8() {
  for (const std::string bad : {std::string("\xc0\xaf"), std::string("\xed\xa0\x80"),
                               std::string("\xf4\x90\x80\x80"), std::string("\x80"), std::string("\xe2\x82")}) {
    auto e = entry(); e.title = bad; CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
    e = entry(); e.recording_id = bad; CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
    e = entry(); e.bookmarks[0].label = bad; CHECK(validate_replay_entry(e) != ReplayTheaterError::ok);
  }
}
void library_errors() {
  ReplayLibrary lib;
  CHECK(lib.empty()); CHECK(lib.size() == 0); CHECK(lib.find_by_id("none") == nullptr);
  OK(lib.add_entry(entry()));
  const auto before = lib.serialize_json();
  CHECK(lib.add_entry(entry()) == ReplayTheaterError::duplicate_recording_id);
  CHECK(lib.remove_entry("missing") == ReplayTheaterError::recording_not_found);
  auto e = entry("bad"); e.total_input_frames = 0;
  CHECK(lib.add_entry(e) == ReplayTheaterError::invalid_total_frames);
  CHECK(lib.serialize_json() == before);
  CHECK(*lib.find_by_id("match") == entry());
  OK(lib.remove_entry("match")); CHECK(lib.empty());
  OK(lib.add_entry(entry())); lib.clear(); CHECK(lib.empty());
}
void sorting_and_filters() {
  ReplayLibrary lib;
  auto a = entry("a"); a.recorded_timestamp_utc = 10; a.home_score = 1; a.away_score = 2;
  a.home_team_id = 7; a.away_team_id = 9;
  auto b = entry("b"); b.recorded_timestamp_utc = 20; b.home_score = 2; b.away_score = 1;
  b.total_input_frames = 200; b.home_team_id = 9;
  b.provenance = ReplayProvenance::provisional_demo; b.rules_revision = ReplayRulesRevision::unversioned_legacy();
  auto c = entry("c"); c.recorded_timestamp_utc = 20; c.home_score = 255; c.away_score = 255;
  c.total_input_frames = 300; c.rules_revision = ReplayRulesRevision::explicit_revision(7);
  OK(lib.add_entry(c)); OK(lib.add_entry(b)); OK(lib.add_entry(a));
  const auto initial = lib.entries();
  for (auto field : {ReplaySortField::timestamp, ReplaySortField::score, ReplaySortField::frame_count}) {
    auto asc = lib.query({}, field, ReplaySortDirection::ascending);
    CHECK(asc[0].recording_id == "a"); CHECK(asc[1].recording_id == "b"); CHECK(asc[2].recording_id == "c");
    auto desc = lib.query({}, field);
    CHECK(desc[0].recording_id == (field == ReplaySortField::timestamp ? "b" : "c"));
    CHECK(desc[2].recording_id == "a"); CHECK(lib.entries() == initial);
  }
  ReplayFilter f; f.team_id = std::uint16_t{9}; CHECK(lib.filter(f).size() == 2);
  f.provenance = ReplayProvenance::provisional_demo; CHECK(lib.filter(f) == std::vector<ReplayEntry>{b});
  f.rules_revision_kind = ReplayRulesRevisionKind::unversioned_legacy; CHECK(lib.filter(f).size() == 1);
  f.rules_revision = ReplayRulesRevision::explicit_revision(7); CHECK(lib.filter(f).empty());
  f = {}; f.rules_revision = ReplayRulesRevision::explicit_revision(7); CHECK(lib.filter(f) == std::vector<ReplayEntry>{c});
  f = {}; f.only_requiring_older_notice = true; CHECK(lib.filter(f) == std::vector<ReplayEntry>{b});
  f.only_requiring_older_notice = false; CHECK(lib.filter(f).size() == 2);
  lib.sort_entries(ReplaySortField::score); CHECK(lib.entries()[0] == c); CHECK(lib.entries()[2] == a);
  // Equal primary keys always break ties by ID ascending, in either direction.
  ReplayLibrary ties;
  auto x = entry("z"); auto y = entry("a"); OK(ties.add_entry(x)); OK(ties.add_entry(y));
  for (auto field : {ReplaySortField::timestamp, ReplaySortField::score, ReplaySortField::frame_count}) {
    for (auto dir : {ReplaySortDirection::ascending, ReplaySortDirection::descending}) {
      CHECK(ties.query({}, field, dir).front().recording_id == "a");
    }
  }
}
void provenance_policy() {
  for (auto provenance : {ReplayProvenance::original_backed, ReplayProvenance::provisional_demo}) {
    for (auto revision : {ReplayRulesRevision::unversioned_legacy(), ReplayRulesRevision::revision_2_current(),
                          ReplayRulesRevision::explicit_revision(1), ReplayRulesRevision::explicit_revision(2),
                          ReplayRulesRevision::explicit_revision(99)}) {
      auto e = entry(); e.provenance = provenance; e.rules_revision = revision;
      const bool expected = provenance == ReplayProvenance::provisional_demo && revision.kind == ReplayRulesRevisionKind::unversioned_legacy;
      CHECK(requires_older_recording_notice(e) == expected);
      ReplayPlaybackController p; OK(p.load(e)); CHECK(p.requires_older_recording_notice() == expected);
      ReplayLibrary lib, decoded; OK(lib.add_entry(e)); OK(ReplayLibrary::parse_json(lib.serialize_json(), decoded));
      CHECK(requires_older_recording_notice(decoded.entries()[0]) == expected);
    }
  }
}
void unloaded() {
  ReplayPlaybackController p;
  CHECK(!p.has_loaded_replay()); CHECK(p.loaded_replay() == nullptr); CHECK(!p.requires_older_recording_notice());
  CHECK(p.total_frames() == 0); CHECK(p.current_frame() == 0); CHECK(p.last_frame() == 0);
  CHECK(p.play() == ReplayTheaterError::no_replay_loaded);
  CHECK(p.advance_tick() == ReplayTheaterError::no_replay_loaded);
  CHECK(p.step_forward() == ReplayTheaterError::no_replay_loaded);
  CHECK(p.step_backward() == ReplayTheaterError::no_replay_loaded);
  CHECK(p.seek_frame(20) == ReplayTheaterError::no_replay_loaded);
  CHECK(p.set_loop_range(0, 1) == ReplayTheaterError::no_replay_loaded);
  CHECK(p.set_loop_a(0) == ReplayTheaterError::no_replay_loaded);
  CHECK(p.set_loop_b(0) == ReplayTheaterError::no_replay_loaded);
  CHECK(p.set_loop_enabled(true) == ReplayTheaterError::no_replay_loaded);
  CHECK(!p.seek_next_bookmark()); CHECK(!p.seek_previous_bookmark()); p.pause(); p.clear_loop_range();
}
void load_atomicity() {
  ReplayPlaybackController p; auto e = entry(); OK(p.load(e));
  e.title = "changed"; CHECK(p.loaded_replay()->title != e.title);
  OK(p.set_loop_range(20, 80)); OK(p.seek_frame(40)); OK(p.play()); p.set_speed(ReplayPlaybackSpeed::quarter_0_25x);
  OK(p.advance_tick());
  e.total_input_frames = 0;
  CHECK(p.load(e) == ReplayTheaterError::invalid_total_frames);
  CHECK(*p.loaded_replay() == entry()); CHECK(p.current_frame() == 40); CHECK(p.is_playing());
  CHECK(p.loop_range() == (ReplayLoopRange{20, 80, true})); CHECK(p.speed() == ReplayPlaybackSpeed::quarter_0_25x);
  CHECK(p.set_loop_range(70, 30) == ReplayTheaterError::invalid_loop_range);
  CHECK(p.loop_range() == (ReplayLoopRange{20, 80, true}));
  for (int i = 0; i < 3; ++i) OK(p.advance_tick()); CHECK(p.current_frame() == 41);
  p.unload(); CHECK(!p.has_loaded_replay()); CHECK(p.sorted_bookmarks().empty()); CHECK(!p.is_playing());
  CHECK(p.loop_range() == ReplayLoopRange{}); CHECK(p.speed() == ReplayPlaybackSpeed::normal_1x);
}
void bookmarks() {
  ReplayPlaybackController p; OK(p.load(entry()));
  CHECK(p.sorted_bookmarks().size() == 6); CHECK(p.sorted_bookmarks()[1].kind == ReplayBookmarkKind::goal);
  CHECK(p.sorted_bookmarks()[2].kind == ReplayBookmarkKind::halftime);
  CHECK(!p.seek_previous_bookmark()); CHECK(p.seek_next_bookmark()); CHECK(p.current_frame() == 20);
  CHECK(p.seek_next_bookmark()); CHECK(p.current_frame() == 40);
  CHECK(p.seek_previous_bookmark()); CHECK(p.current_frame() == 20);
  OK(p.set_loop_range(21, 85)); CHECK(p.current_frame() == 21); CHECK(!p.seek_previous_bookmark());
  CHECK(p.seek_next_bookmark()); CHECK(p.current_frame() == 40);
  CHECK(p.seek_next_bookmark()); CHECK(p.current_frame() == 80); CHECK(!p.seek_next_bookmark()); CHECK(p.current_frame() == 80);
  auto e = entry(); e.bookmarks.clear(); OK(p.load(e)); CHECK(!p.seek_next_bookmark()); CHECK(!p.seek_previous_bookmark());
}
void speeds_and_bounds() {
  const std::vector<ReplayPlaybackSpeed> speeds{ReplayPlaybackSpeed::quarter_0_25x, ReplayPlaybackSpeed::half_0_5x,
      ReplayPlaybackSpeed::normal_1x, ReplayPlaybackSpeed::double_2x, ReplayPlaybackSpeed::quadruple_4x};
  const std::vector<std::uint32_t> expected{1, 2, 4, 8, 16};
  for (std::size_t i = 0; i < speeds.size(); ++i) {
    ReplayPlaybackController p; OK(p.load(entry())); p.set_speed(speeds[i]);
    OK(p.advance_tick()); CHECK(p.current_frame() == 0); OK(p.play());
    for (int t = 0; t < 4; ++t) OK(p.advance_tick()); CHECK(p.current_frame() == expected[i]);
    p.pause(); OK(p.advance_tick()); CHECK(p.current_frame() == expected[i]);
    OK(p.seek_frame(98)); OK(p.play());
    for (int t = 0; t < 4; ++t) OK(p.advance_tick()); CHECK(p.current_frame() == 99); CHECK(!p.is_playing());
    OK(p.step_backward(500)); CHECK(p.current_frame() == 0);
    OK(p.step_forward(std::numeric_limits<std::uint32_t>::max())); CHECK(p.current_frame() == 99);
  }
  ReplayPlaybackController p; auto e = entry(); e.total_input_frames = 1; e.bookmarks.clear(); OK(p.load(e));
  OK(p.play()); OK(p.advance_tick()); CHECK(p.current_frame() == 0); CHECK(!p.is_playing());
  e.total_input_frames = std::numeric_limits<std::uint32_t>::max(); OK(p.load(e));
  OK(p.seek_frame(std::numeric_limits<std::uint32_t>::max())); CHECK(p.current_frame() == e.total_input_frames - 1);
}
void loops() {
  ReplayPlaybackController p; OK(p.load(entry())); OK(p.set_loop_range(20, 22));
  CHECK(p.current_frame() == 20); OK(p.play()); OK(p.advance_tick()); CHECK(p.current_frame() == 21);
  OK(p.advance_tick()); CHECK(p.current_frame() == 22); OK(p.advance_tick()); CHECK(p.current_frame() == 20);
  p.set_speed(ReplayPlaybackSpeed::quadruple_4x); OK(p.advance_tick()); CHECK(p.current_frame() == 21);
  OK(p.seek_frame(0)); CHECK(p.current_frame() == 20); OK(p.step_forward(999)); CHECK(p.current_frame() == 22);
  OK(p.step_backward(999)); CHECK(p.current_frame() == 20);
  OK(p.set_loop_a(50)); CHECK(p.loop_range() == (ReplayLoopRange{50, 50, true})); CHECK(p.current_frame() == 50);
  OK(p.set_loop_b(40)); CHECK(p.loop_range() == (ReplayLoopRange{40, 40, true})); OK(p.advance_tick()); CHECK(p.current_frame() == 40);
  OK(p.set_loop_enabled(false)); OK(p.seek_frame(90)); CHECK(p.current_frame() == 90);
  OK(p.set_loop_enabled(true)); CHECK(p.current_frame() == 40);
  p.clear_loop_range(); CHECK(p.loop_range() == (ReplayLoopRange{0, 99, false}));
  OK(p.set_loop_range(1000, 2000)); CHECK(p.loop_range() == (ReplayLoopRange{99, 99, true}));
  OK(p.advance_tick()); CHECK(p.is_playing()); CHECK(p.current_frame() == 99);
}
void fractional_seek_and_large_loop() {
  ReplayPlaybackController p; OK(p.load(entry()));
  p.set_speed(ReplayPlaybackSpeed::quarter_0_25x); OK(p.play());
  OK(p.advance_tick()); CHECK(p.current_frame() == 0);
  CHECK(!p.seek_previous_bookmark());
  // A failed bookmark seek preserves the accumulated quarter-frame.
  for (int i = 0; i < 3; ++i) OK(p.advance_tick()); CHECK(p.current_frame() == 1);
  CHECK(p.seek_next_bookmark()); CHECK(p.current_frame() == 20);
  for (int i = 0; i < 3; ++i) OK(p.advance_tick()); CHECK(p.current_frame() == 20);
  OK(p.step_forward(0)); // Successful manual navigation clears fractional time.
  OK(p.advance_tick()); CHECK(p.current_frame() == 20);
  OK(p.set_loop_range(40, 40));
  for (int i = 0; i < 10; ++i) OK(p.advance_tick()); CHECK(p.current_frame() == 40); CHECK(p.is_playing());
  auto e = entry(); e.total_input_frames = std::numeric_limits<std::uint32_t>::max();
  OK(p.load(e)); const auto last = p.last_frame();
  OK(p.set_loop_a(last - 2)); CHECK(!p.loop_range().enabled); CHECK(p.current_frame() == 0);
  OK(p.set_loop_b(last)); OK(p.set_loop_enabled(true)); CHECK(p.current_frame() == last - 2);
  p.set_speed(ReplayPlaybackSpeed::quadruple_4x); OK(p.play()); OK(p.advance_tick()); CHECK(p.current_frame() == last - 1);
  OK(p.set_loop_range(0, last)); OK(p.seek_frame(last)); OK(p.advance_tick()); CHECK(p.current_frame() == 3);
  p.clear_loop_range(); OK(p.seek_frame(last - 2)); OK(p.advance_tick()); CHECK(p.current_frame() == last); CHECK(!p.is_playing());
}
void json_roundtrip() {
  ReplayLibrary lib, decoded; OK(ReplayLibrary::parse_json(lib.serialize_json(), decoded)); CHECK(decoded.empty());
  auto e = entry(); e.title += "\"\\\b\f\n\r\t"; e.title.push_back('\0'); e.title.push_back('\x01');
  e.recorded_timestamp_utc = std::numeric_limits<std::uint64_t>::max(); e.home_team_id = 65535;
  e.aspect_ratio = ReplayAspectRatio::ratio_16_9; OK(lib.add_entry(e));
  OK(ReplayLibrary::parse_json(" \t\r\n" + lib.serialize_json() + "\n", decoded)); CHECK(decoded.entries() == lib.entries());
  CHECK(decoded.serialize_json() == lib.serialize_json());
  auto json = replace(lib.serialize_json(), "Majid", "\\u004d\\u0061jid\\ud83d\\ude00\\/");
  OK(ReplayLibrary::parse_json(json, decoded)); CHECK(decoded.entries()[0].title.find(u8"Majid😀/") == 0);
}
void json_atomic_errors() {
  ReplayLibrary lib; OK(lib.add_entry(entry())); const auto before = lib.serialize_json();
  std::vector<std::string> bad{"", "[]", "{}", "null", before + "x", before.substr(0, before.size() - 1),
    "{\"schema_version\":1,\"entries\":[],}", "{\"schema_version\":1,\"schema_version\":1,\"entries\":[]}",
    replace(before, "\"schema_version\":1", "\"schema_version\":2"),
    replace(before, "\"title\":", "\"unknown\":"),
    replace(before, "\"title\":", "\"title\":\"x\",\"title\":"),
    replace(before, "\"total_input_frames\":100", "\"total_input_frames\":0"),
    replace(before, "\"total_input_frames\":100", "\"total_input_frames\":4294967296"),
    replace(before, "\"recorded_timestamp_utc\":0", "\"recorded_timestamp_utc\":18446744073709551616"),
    replace(before, "\"home_team_id\":0", "\"home_team_id\":65536"),
    replace(before, "\"home_score\":0", "\"home_score\":256"),
    replace(before, "\"aspect_ratio\":\"4:3\"", "\"aspect_ratio\":\"21:9\""),
    replace(before, "\"provenance\":\"original_backed\"", "\"provenance\":\"guessed\""),
    replace(before, "\"kind\":\"goal\"", "\"kind\":\"unknown\""),
    replace(before, "\"frame_index\":99", "\"frame_index\":100"),
    replace(before, "\"rules_revision\":\"revision_2_current\"", "\"rules_revision\":0")};
  for (const std::string number : {"-1", "01", "1.0", "1e2", "true", "null", "\"1\""})
    bad.push_back(replace(before, "\"home_score\":0", "\"home_score\":" + number));
  for (const std::string text : {"\\ud800", "\\udc00", "\\ud800\\u0041", "\\uZZZZ", "\\q", "\n", "\xc0\xaf"})
    bad.push_back(replace(before, "Majid", text));
  const auto start = before.find("[{"), end = before.rfind("]}");
  const auto object = before.substr(start + 1, end - start - 1);
  bad.push_back(before.substr(0, start + 1) + object + "," + object + "]}");
  for (const auto& text : bad) { CHECK(ReplayLibrary::parse_json(text, lib) != ReplayTheaterError::ok); CHECK(lib.serialize_json() == before); }
  for (std::size_t n = 0; n < before.size(); ++n) {
    CHECK(ReplayLibrary::parse_json(std::string_view(before).substr(0, n), lib) != ReplayTheaterError::ok);
    CHECK(lib.serialize_json() == before);
  }
}
void sprint15_wave_c_trilingual_titles_and_bookmark_labels() {
  ReplayEntry tr{};
  tr.recording_id = "final-ar-ja-en";
  tr.title = u8"Cup Final 3-2 \u0646\u0647\u0627\u0626\u064A \u0627\u0644\u0628\u0637\u0648\u0644\u0629 \u6C7A\u52DD\u6226";
  tr.total_input_frames = 240;
  tr.final_state_sha256 = std::string(64, 'c');
  tr.aspect_ratio = ReplayAspectRatio::ratio_16_9;
  tr.provenance = ReplayProvenance::original_backed;
  tr.bookmarks = {
      {0, ReplayBookmarkKind::kickoff, u8"Kickoff / \u0631\u0643\u0644\u0629 \u0627\u0644\u0628\u062F\u0627\u064A\u0629 / \u30AD\u30C3\u30AF\u30AA\u30D5"},
      {120, ReplayBookmarkKind::halftime, u8"Halftime / \u0627\u0633\u062A\u0631\u0627\u062D\u0629 / \u30CF\u30FC\u30D5\u30BF\u30A4\u30E0"},
      {239, ReplayBookmarkKind::full_time, u8"Fulltime / \u0646\u0647\u0627\u064A\u0629 \u0627\u0644\u0645\u0628\u0627\u0631\u0627\u0629 / \u8A66\u5408\u7D42\u4E86"},
  };
  OK(validate_replay_entry(tr));
  ReplayLibrary lib, parsed;
  OK(lib.add_entry(tr));
  OK(ReplayLibrary::parse_json(lib.serialize_json(), parsed));
  CHECK(parsed.entries() == lib.entries());

  ReplayPlaybackController ctrl;
  OK(ctrl.load(tr));
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 120);
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 239);
  CHECK(ctrl.seek_previous_bookmark());
  CHECK(ctrl.current_frame() == 120);
  OK(ctrl.set_loop_range(100, 140));
  ctrl.set_speed(ReplayPlaybackSpeed::double_2x);
  OK(ctrl.play());
  OK(ctrl.seek_frame(139));
  OK(ctrl.advance_tick());
  CHECK(ctrl.current_frame() == 100);
}

void sprint16_wave_a_goal_bookmarks_and_playback_rates() {
  ReplayEntry e;
  e.recording_id = "s16-goals";
  e.title = u8"Nankatsu vs Toho | نانكاتسو ضد توهو | 南葛対東邦";
  e.total_input_frames = 300;
  e.final_state_sha256 = std::string(64, 'c');
  e.bookmarks = {
      {0, ReplayBookmarkKind::kickoff, "Kickoff"},
      {45, ReplayBookmarkKind::goal, "Goal 1"},
      {120, ReplayBookmarkKind::halftime, "Halftime"},
      {210, ReplayBookmarkKind::goal, "Goal 2"},
      {299, ReplayBookmarkKind::full_time, "Full-Time"}};
  ReplayPlaybackController ctrl;
  OK(ctrl.load(e));
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 45);
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 120);
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 210);
  CHECK(ctrl.seek_previous_bookmark());
  CHECK(ctrl.current_frame() == 120);
  for (const auto spd : {ReplayPlaybackSpeed::half_0_5x, ReplayPlaybackSpeed::normal_1x,
                         ReplayPlaybackSpeed::double_2x, ReplayPlaybackSpeed::quadruple_4x}) {
    ctrl.set_speed(spd);
    CHECK(ctrl.speed() == spd);
  }
}

void choreo_bridge_replay_theater_seek_lockstep() {
  using namespace captain;
  ClassicChoreoHostBridge bridge;
  ClassicChoreoHostSnapshot snap{};
  snap.phase = FieldSessionPhase::goal_kickoff_pending;
  snap.is_ceremony_active = true;
  snap.ceremony = ClassicChoreoCeremonyKind::kickoff_whistle;
  snap.primary_actor_id = 10u;
  snap.secondary_actor_id = 1u;
  snap.primary_team_id = 0u;
  snap.secondary_team_id = 3u;
  snap.ball_x_px = 128.0f;
  snap.ball_y_px = 120.0f;
  CHECK(bridge.sync_snapshot(snap) == ClassicChoreoStatus::ok);

  std::array<std::uint64_t, 12> expected_digests{};
  for (std::uint32_t f = 0u; f < 12u; ++f) {
    if (f == 4u) {
      snap.phase = FieldSessionPhase::goal_celebration_pending;
      snap.is_ceremony_active = false;
      snap.is_goal_scored = true;
      snap.has_special_move = true;
      snap.shot_archetype = ClassicChoreoShotArchetype::drive;
      snap.keeper_reaction = ClassicChoreoKeeperReaction::blow_away_net;
      CHECK(bridge.sync_snapshot(snap) == ClassicChoreoStatus::ok);
    }
    expected_digests[f] = bridge.state_digest();
    if (f + 1u < 12u) {
      CHECK(bridge.step_frame(1u) == ClassicChoreoStatus::ok);
    }
  }

  ReplayEntry entry{};
  entry.recording_id = "choreo-seek-lockstep";
  entry.title = u8"Replay Choreo | إعادة | リプレイ";
  entry.total_input_frames = 12u;
  entry.final_state_sha256 = std::string(64u, 'd');
  entry.bookmarks = {{0u, ReplayBookmarkKind::kickoff, "Kickoff"},
                     {4u, ReplayBookmarkKind::goal, "Goal"}};
  ReplayPlaybackController ctrl;
  OK(ctrl.load(entry));
  CHECK(ctrl.seek_next_bookmark());
  CHECK(ctrl.current_frame() == 4u);
  CHECK(bridge.seek_replay_frame(ctrl.current_frame()) == ClassicChoreoStatus::ok);
  CHECK(bridge.state_digest() == expected_digests[4u]);

  OK(ctrl.seek_frame(2u));
  CHECK(bridge.seek_replay_frame(ctrl.current_frame()) == ClassicChoreoStatus::ok);
  CHECK(bridge.state_digest() == expected_digests[2u]);

  OK(ctrl.seek_frame(9u));
  CHECK(bridge.seek_replay_frame(ctrl.current_frame()) == ClassicChoreoStatus::ok);
  CHECK(bridge.state_digest() == expected_digests[9u]);
  CHECK(bridge.resolve_presentation().primary_clip_key() == "celebrate");
}
}  // namespace
int main() {
  run("validation", validation); run("invalid enums", invalid_enums); run("invalid UTF-8", invalid_utf8);
  run("library atomic errors", library_errors); run("filtering and sorting", sorting_and_filters);
  run("historical provenance", provenance_policy); run("unloaded controller", unloaded);
  run("load atomic errors", load_atomicity); run("bookmark seek", bookmarks);
  run("speeds and bounds", speeds_and_bounds); run("A/B loops", loops);
  run("fractional seeks and uint32 loop bounds", fractional_seek_and_large_loop);
  run("JSON roundtrip", json_roundtrip); run("JSON atomic errors", json_atomic_errors);
  run("Sprint 15 Wave C trilingual titles & bookmarks", sprint15_wave_c_trilingual_titles_and_bookmark_labels);
  run("Sprint 16 Wave A goal bookmarks & playback rates", sprint16_wave_a_goal_bookmarks_and_playback_rates);
  run("Choreo host bridge Replay Theater seek lockstep", choreo_bridge_replay_theater_seek_lockstep);
  std::cout << groups - failures << '/' << groups << " groups, " << checks << " checks, " << failures << " failures\n";
  return failures == 0 ? 0 : 1;
}
