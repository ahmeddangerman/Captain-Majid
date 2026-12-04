#include "captain/shot_content.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class F> void rejects(F function) {
    bool rejected = false;
    try { function(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Malformed field encounter content was accepted");
}
struct Pack {
    std::string bytes = "CMJSHOTl";
    void zeros(unsigned count) { bytes.append(count, '\0'); }
    void repeat(unsigned count, unsigned value) { bytes.append(count, static_cast<char>(value)); }
    void byte(unsigned value) { repeat(1, value); }
    void word(unsigned value) { byte(value & 255); byte(value >> 8); }
    void vector(unsigned count, unsigned value = 0) { word(count); repeat(count, value); }
    void comparison() { byte(17); zeros(6); }
    void field(unsigned moves = 0) {
        zeros(15);
        for (unsigned action = 0; action < 5; ++action) { byte(moves); zeros(4 * moves); }
        zeros(192);
    }
};
// Entirely constructed data. This exercises every old reader section without
// requiring a ROM, private pack or a copy of original table values.
std::string legacy_pack(unsigned moves = 0) {
    Pack p;
    p.zeros(32 + 35); p.vector(0); p.zeros(11); p.vector(1, 35);
    p.word(1); p.zeros(31); p.word(1); p.zeros(8);
    p.field(moves); p.field(moves); p.zeros(4);
    for (unsigned action = 0; action < 4; ++action) { p.byte(moves); p.zeros(4 * moves); }
    p.zeros(192);
    p.zeros(10); p.vector(256, 128); p.word(1); p.byte(17); p.byte(19); p.zeros(4);
    p.byte(17); p.zeros(1 + 4 + 8); // keeper and punch data
    p.zeros(14 + 36); // 2 approach
    p.zeros(2 + 2 + 4 + 8); // 3 flight
    p.zeros(128 + 8 + 105); p.word(0); p.word(1); p.zeros(4 + 15 + 4800); // 4 movement
    p.zeros(14 + 14 + 7); // 5 prelude
    p.zeros(3 + 70 + 48 + 68); // 6 XP
    p.zeros(512 + 512 + 192); // 7/8 movement
    p.zeros(24 + 10 + 6 + 6); // 9 attack menu
    p.zeros(3 + 12 + 7); // A/B defense menu
    p.word(1); p.byte(0); p.zeros(2 + 1 + 1); // C..F option/menu
    p.vector(1); p.zeros(32); p.word(1); p.zeros(48); // G AI
    p.vector(1); p.word(1); p.repeat(8, 60); // H recipient sentinel
    p.repeat(3, 1); p.byte(2); p.zeros(8); // I area action6
    p.zeros(7 + 5); for (unsigned i = 0; i < 10; ++i) { p.byte(17); p.byte(19); }
    p.zeros(4 + 7); // J/K comparisons and prefix time
    p.zeros(768); p.word(1); p.zeros(48); p.zeros(118); // L/M AI
    p.comparison(); p.zeros(1024); // N/O pass and race
    p.byte(3); p.zeros(663 + 132 + 236); // P keeper AI
    p.zeros(88); p.repeat(5, 1); // Q kickoff
    p.zeros(118 + 118 + 6); // R/S/T gates and keeper menu
    p.zeros(256); p.vector(117); p.word(1); p.zeros(48); // U defense AI
    p.word(118); p.zeros(118); p.comparison(); // V/W options/comparison
    p.word(118); p.zeros(118); p.comparison(); // X
    p.repeat(11, 1); p.zeros(3); p.comparison(); // Y/Z/a
    p.zeros(121); p.word(1); p.zeros(48); p.comparison(); // b/c
    p.comparison(); p.comparison(); // d
    for (unsigned row = 0; row < 8; ++row)
        for (unsigned id = 0; id < 22; ++id) p.byte(id == 0 || id == 11 ? 255 : 0);
    p.zeros(8 + 4 + 7); // e/f restart and keeper menu
    p.comparison(); // g
    p.repeat(2, 23); p.zeros(8);
    for (unsigned i = 0; i < 2; ++i) { p.byte(17); p.zeros(2); }
    p.zeros(4); // h direct keeper
    p.repeat(3, 1); p.byte(1); p.zeros(4); // i
    for (unsigned id = 0; id < 22; ++id) p.byte(id == 0 || id == 11 ? 255 : 0);
    p.zeros(1 + 9); // j/k/l
    return p.bytes;
}
captain::ShotContent load(const std::string& bytes) {
    std::istringstream source(bytes, std::ios::binary);
    return captain::load_shot_content(source);
}
std::string extension() {
    Pack p; p.bytes.clear();
    for (unsigned index = 0; index < 16; ++index) {
        p.byte(index % 4 == 3 ? 0 : 31 + index);
        p.byte(index % 4 == 3 ? 0 : 71 + index);
    }
    for (unsigned index = 0; index < 16; ++index) p.byte(index % 4 == 3 ? 0 : (index & 1 ? 127 : 128));
    for (unsigned defense = 0; defense < 3; ++defense) {
        p.byte(220 - defense); p.byte(120 - defense); p.byte(60 - defense); p.byte(0);
    }
    p.repeat(4, 9); p.repeat(4, 2); // synthetic scripts and empty-prefix elapsed
    p.repeat(118, 1); // independent positive empty one-two option facts
    return p.bytes;
}
void parser_extension() {
    const auto old = legacy_pack();
    const auto legacy = load(old);
    require(!legacy.field_encounter_comparison && !legacy.field_encounter_flow && !legacy.field_encounter_one_two_options,
            "Old pack fabricated field encounter content");
    auto next = old; next[7] = 'm'; next += extension();
    require(extension().size() == 186, "Unexpected constructed extension length");
    const auto parsed = load(next);
    require(parsed.field_encounter_comparison && parsed.field_encounter_flow, "New pack omitted field encounter content");
    require(parsed.field_encounter_one_two_options && (*parsed.field_encounter_one_two_options)[23] == 1,
            "One-two option facts were omitted or taken from pass options");
    require(parsed.field_encounter_flow->attack_scripts[3] == 9 && parsed.field_encounter_flow->empty_elapsed[0] == 2,
            "Flow content was not read after raw comparison data");
    require(parsed.field_encounter_comparison->variation[6] == std::array<std::uint8_t, 2>{37, 77} &&
            parsed.field_encounter_comparison->thresholds[2][2] == 58, "Raw content lost table or defense row identity");
    for (std::size_t count = 1; count <= 186; ++count) rejects([&] { load(next.substr(0, next.size() - count)); });
    rejects([&] { load(next + std::string(1, '\0')); });
    rejects([&] { auto bad = next; bad[7] = 'l'; load(bad); });
    rejects([&] { auto bad = old; bad[7] = 'm'; load(bad); });
    rejects([&] { auto bad = next; bad[old.size()] = 0; load(bad); });
    rejects([&] { auto bad = next; bad[old.size() + 6] = 1; load(bad); });
    rejects([&] { auto bad = next; bad[old.size() + 48 + 3] = 1; load(bad); });
    rejects([&] { auto bad = next; bad[old.size() + 48 + 1] = static_cast<char>(255); load(bad); });
    rejects([&] { auto bad = next; bad[old.size() + 68 + 23] = 2; load(bad); });
}
void parser_restart_extension() {
    auto previous = legacy_pack(); previous[7] = 'm'; previous += extension();
    require(!load(previous).boundary_restart, "Old pack fabricated restart selection content");
    Pack appended; appended.bytes.clear();
    for (unsigned id = 1; id <= 4; ++id) appended.byte(id);
    for (unsigned id = 1; id <= 10; ++id) appended.repeat(4, id);
    appended.byte(0x20); appended.byte(0); appended.byte(0); appended.repeat(4, 0x22);
    auto next = previous; next[7] = 'n'; next += appended.bytes;
    const auto parsed = load(next);
    require(parsed.boundary_restart && parsed.boundary_restart->throw_in_takers[3] == 4 &&
            parsed.boundary_restart->taker_navigation[9][3] == 10 &&
            parsed.boundary_restart->corner_team_flags == 0x20 &&
            parsed.boundary_restart->corner_action_choices[2] == 0x22,
            "Restart parser lost owning table identities or selected team metadata");
    for (unsigned missing = 1; missing <= appended.bytes.size(); ++missing)
        rejects([&] { load(next.substr(0, next.size() - missing)); });
    rejects([&] { load(next + std::string(1, '\0')); });
    for (const auto offset : {0u, 4u, 44u, 46u, 47u}) rejects([&] {
        auto bad = next;
        bad[previous.size() + offset] = static_cast<char>(offset == 44 ? 0x22 : offset == 46 ? 1 : offset == 47 ? 0x99 : 0);
        load(bad);
    });
}
std::string wall_pack(unsigned moves = 0) {
    auto previous = legacy_pack(moves); previous[7] = 'q'; previous += extension();
    Pack p; p.bytes.clear();
    for (unsigned id = 1; id <= 4; ++id) p.byte(id);
    for (unsigned id = 1; id <= 10; ++id) p.repeat(4, id);
    p.byte(0x20); p.zeros(2); p.repeat(4, 0x22); // n
    p.zeros(5); // o: present empty regions
    p.zeros(6); p.repeat(9, 1); p.zeros(12); p.repeat(3, 23); p.zeros(12);
    p.byte(13); p.byte(17); // p
    p.byte(19); p.byte(29); p.zeros(6); // q
    return previous + p.bytes;
}
std::string special_extension() {
    Pack p; p.bytes.clear();
    p.byte(7); p.byte(203); p.byte(16); p.byte(6); p.byte(41); p.byte(255);
    for (unsigned slot = 0; slot < 7; ++slot) p.byte(slot);
    p.byte(127); p.byte(0); p.byte(2); p.byte(0); p.repeat(118, 1);
    for (unsigned type = 0; type < 118; ++type) {
        p.byte(type == 5 ? 1 : type == 9 ? 2 : 0); p.byte(type == 9 ? 1 : 0);
        for (unsigned slot = 0; slot < 7; ++slot) {
            const bool present = type == 5 || (type == 9 && slot != 0);
            p.byte(present ? 1 : 0);
            if (present) { p.byte(1); p.byte(255); p.byte(0); p.byte(255); }
        }
    }
    return p.bytes;
}
void parser_special_extension() {
    const auto old = wall_pack(2);
    auto next = old; next[7] = 'r'; next += special_extension();
    // This first failed against Task008's reader: r was unsupported.
    const auto parsed=load(next);
    require(!load(old).special_moves && parsed.special_moves &&
            parsed.special_moves->types[5].slots[6][0].subtype==1 &&
            parsed.special_moves->types[9].keeper_subtype==1 &&
            parsed.special_moves->predicates.pair_home_type==203,
            "Special provider was fabricated, misbound or lost raw operands");
    for (std::size_t missing = 1; missing <= special_extension().size(); ++missing)
        rejects([&] { load(next.substr(0, next.size() - missing)); });
    rejects([&] { load(next + std::string(1, '\0')); });
    rejects([&] { auto bad = next; bad[7] = 'q'; load(bad); });
    rejects([&] { auto bad = old; bad[7] = 'r'; load(bad); });
    // Structurally valid rules must also bind to the owning action's move table.
    rejects([&] { auto bad = wall_pack(1); bad[7] = 'r'; load(bad + special_extension()); });
}
void parser_home_area_profile_extension() {
    auto previous=wall_pack(2);previous[7]='r';previous+=special_extension();
    require(!load(previous).home_area_defense_profile_rows,"R fabricated context2 profile rows");
    auto next=previous;next[7]='s';next.append(120,'\0');
    const auto parsed=load(next);
    require(parsed.home_area_defense_profile_rows && parsed.special_moves &&
        (*parsed.home_area_defense_profile_rows)[119]==0 && parsed.ai_pass_defense &&
        parsed.ai_pass_defense->profile_rows[0]==0,"S omitted its independent profile mapping or changed the old provider");
    for(unsigned missing=1;missing<=120;++missing)rejects([&]{load(next.substr(0,next.size()-missing));});
    for(const unsigned index:{0u,1u,33u,117u,119u})rejects([&]{auto bad=next;bad[previous.size()+index]=1;load(bad);});
    rejects([&]{load(next+std::string(1,'\0'));});
    rejects([&]{auto bad=next;bad[7]='r';load(bad);});
}
void parser_capture_clearance_extension() {
    auto previous=wall_pack(2);previous[7]='s';previous+=special_extension();previous.append(120,'\0');
    require(!load(previous).capture_clearance,"S fabricated capture-clearance content");
    auto next=previous;next[7]='t';
    for(unsigned row=0;row<8;++row){next.push_back(68);next.push_back(100);}next.push_back(9);
    const auto parsed=load(next);
    require(parsed.capture_clearance && parsed.capture_clearance->destinations[7]==std::array<std::uint8_t,2>{68,100} &&
        parsed.capture_clearance->distance_adjustment==9 && parsed.home_area_defense_profile_rows,
        "T omitted its actual clearance provider or replaced earlier sections");
    for(unsigned missing=1;missing<=17;++missing)rejects([&]{load(next.substr(0,next.size()-missing));});
    for(unsigned row=0;row<8;++row)for(unsigned coordinate=0;coordinate<2;++coordinate)
        rejects([&]{auto bad=next;bad[previous.size()+2*row+coordinate]=0;load(bad);});
    auto zero=next;zero.back()=0;
    require(load(zero).capture_clearance->distance_adjustment==0,"T changed the meaningful zero-byte contest counter");
    rejects([&]{load(next+std::string(1,'\0'));});
    rejects([&]{auto bad=next;bad[7]='s';load(bad);});
}
void raw_selection() {
    using namespace captain;
    FieldEncounterComparisonContent content{};
    for (unsigned i = 0; i < 16; ++i) {
        content.variation[i] = {static_cast<std::uint8_t>(31 + i), static_cast<std::uint8_t>(71 + i)};
        content.eligibility[i] = static_cast<std::uint8_t>(i & 1 ? 127 : 128);
    }
    for (unsigned d = 0; d < 3; ++d)
        content.thresholds[d] = {static_cast<std::uint8_t>(220 - d), 120, static_cast<std::uint8_t>(60 - d), 0};
    for (std::uint8_t a = 0; a < 4; ++a) for (std::uint8_t d = 0; d < 3; ++d) {
        const auto selected = select_field_encounter_comparison(a, d, content);
        const auto index = 4u * a + d;
        require(selected.table_index == index && selected.range == 31 + index && selected.offset == 71 + index &&
                selected.eligible == !(index & 1) && selected.thresholds == content.thresholds[d],
                "Ordinary field comparison used grouped or attack-specific thresholds");
    }
    DefenderContactInput input{256, 240, 100, 100, 1, 2, true, false, 0, 12, 128, {0, 0, 0, 0}};
    const auto linked = configure_field_encounter_comparison(input, 3, 2, 21, content);
    require(linked.range == 45 && linked.offset == 85 && linked.eligible && linked.defender_slot == 21 &&
            linked.thresholds == content.thresholds[2] && linked.incoming_power == 256 && linked.defender_power == 240 &&
            linked.weakened && linked.subtype == 128 && input.range == 1, "Raw comparison configuration mutated or lost inputs");
    for (const auto action : {4, 255}) rejects([&] { select_field_encounter_comparison(static_cast<std::uint8_t>(action), 0, content); });
    for (const auto defense : {3, 4, 5, 6, 255}) rejects([&] { select_field_encounter_comparison(0, static_cast<std::uint8_t>(defense), content); });
    for (const auto id : {0, 11, 22, 255}) rejects([&] { configure_field_encounter_comparison(input, 0, 0, static_cast<std::uint8_t>(id), content); });
    content.variation[0][0] = 0; rejects([&] { select_field_encounter_comparison(0, 0, content); });
    content.variation[0][0] = 1; content.thresholds[0][3] = 1; rejects([&] { select_field_encounter_comparison(0, 0, content); });
}
}
int main() try {
    parser_extension();
    parser_restart_extension();
    parser_special_extension();
    parser_home_area_profile_extension();
    parser_capture_clearance_extension();
    raw_selection();
    std::cout << "PASS field_encounter_content_tests\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
