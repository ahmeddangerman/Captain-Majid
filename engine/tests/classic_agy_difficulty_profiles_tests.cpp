#include "captain/classic_agy_difficulty_profiles.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

using namespace captain::agy;

namespace {
int checks = 0;
void check(bool value, const char* expression, int line) {
    ++checks;
    if (!value) {
        std::cerr << "difficulty line " << line << ": " << expression << '\n';
        std::exit(1);
    }
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

std::string replace_once(std::string value, std::string_view from, std::string_view to) {
    const auto pos = value.find(from);
    CHECK(pos != std::string::npos);
    value.replace(pos, from.size(), to);
    return value;
}

void test_profiles_and_curves() {
    const auto original = builtin_difficulty_profile(DifficultyProfileId::original);
    const auto story = builtin_difficulty_profile(DifficultyProfileId::story);
    const auto hard = builtin_difficulty_profile(DifficultyProfileId::hard);
    CHECK(is_rom_faithful_default(original));
    CHECK(has_rom_faithful_modifiers(DifficultyModifiers{}));
    CHECK(!is_rom_faithful_default(make_custom_difficulty_profile({})));
    for (const auto& p : {original, story, hard}) CHECK(validate_difficulty_profile(p) == DifficultyError::none);
    CHECK(apply_stamina_drain(100, original, true) == 100);
    CHECK(apply_stamina_drain(100, story, true) == 75);
    CHECK(apply_stamina_drain(100, hard, true) == 115);
    CHECK(apply_stamina_drain(100, hard, false) == 90);
    CHECK(apply_passive_regen(100, story, true) == 125);
    CHECK(apply_passive_regen(100, hard, false) == 110);
    CHECK(apply_gk_reaction(100, story) == 90);
    CHECK(apply_gk_reaction(100, hard) == 110);
    CHECK(apply_xp_gain(100, story) == 125);
    CHECK(apply_chance_bias_bps(5000, story.modifiers.ai_aggression_bias_bps) == 3500);
    CHECK(apply_chance_bias_bps(5000, hard.modifiers.ai_special_use_bias_bps) == 6000);
    CHECK(apply_halftime_recovery(30, 100, 20, original) == 50);
    CHECK(apply_halftime_recovery(30, 100, 20, story) == 60);
    CHECK(apply_halftime_recovery(30, 100, 20, hard) == 45);
    auto bad = original;
    bad.modifiers.xp_gain_scale_bps = 10001;
    CHECK(validate_difficulty_profile(bad) == DifficultyError::builtin_modifier_mismatch);
    bad.schema_version = 2;
    CHECK(validate_difficulty_profile(bad) == DifficultyError::unsupported_schema_version);
    CHECK(validate_difficulty_profile(builtin_difficulty_profile(static_cast<DifficultyProfileId>(255))) == DifficultyError::invalid_profile_id);
}

void test_integer_boundaries() {
    const auto max32 = (std::numeric_limits<std::uint32_t>::max)();
    for (const std::uint32_t value : {0u, 1u, 9999u, 65535u, max32}) CHECK(apply_scale_bps(value, 10000) == value);
    CHECK(apply_scale_bps(1, 4999) == 0);
    CHECK(apply_scale_bps(1, 5000) == 1);
    CHECK(apply_scale_bps(3, 5000) == 2);
    CHECK(apply_scale_bps(max32, 65535) == max32);
    CHECK(apply_scale_bps(max32, 0) == 0);
    CHECK(apply_chance_bias_bps(100, -5000) == 0);
    CHECK(apply_chance_bias_bps(9900, 5000) == 10000);
    CHECK(apply_chance_bias_bps(65535, -32768) == 10000);
    DifficultyModifiers raw{};
    raw.home_stamina_drain_bps = 0;
    raw.away_stamina_drain_bps = 65535;
    raw.home_passive_regen_bps = 65535;
    raw.away_passive_regen_bps = 0;
    raw.ai_aggression_bias_bps = -32768;
    raw.ai_special_use_bias_bps = 32767;
    raw.gk_reaction_modifier_bps = 32767;
    raw.xp_gain_scale_bps = 65535;
    raw.halftime_recovery_bonus_bps = -32768;
    CHECK(validate_difficulty_modifiers(raw) == DifficultyError::modifier_out_of_range);
    const auto p = make_custom_difficulty_profile(raw);
    CHECK(p.modifiers.home_stamina_drain_bps == 2500);
    CHECK(p.modifiers.away_stamina_drain_bps == 25000);
    CHECK(p.modifiers.home_passive_regen_bps == 30000);
    CHECK(p.modifiers.ai_aggression_bias_bps == -5000);
    CHECK(p.modifiers.ai_special_use_bias_bps == 5000);
    CHECK(p.modifiers.gk_reaction_modifier_bps == 5000);
    CHECK(p.modifiers.xp_gain_scale_bps == 30000);
    CHECK(p.modifiers.halftime_recovery_bonus_bps == -2500);
    CHECK(validate_difficulty_profile(p) == DifficultyError::none);
    CHECK(apply_stamina_drain(65535, p, false) == 65535);
    CHECK(apply_passive_regen(65535, p, true) == 65535);
    CHECK(apply_gk_reaction(65535, p) == 65535);
    CHECK(apply_xp_gain(max32, p) == max32);
    CHECK(apply_halftime_recovery(0, 100, 0, p) == 0);
    CHECK(apply_halftime_recovery(65535, 100, 65535, p) == 100);
    CHECK(apply_halftime_recovery(100, 0, 100, p) == 0);
    CHECK(apply_halftime_recovery(10, 3, 0, p) == 3);
}

void test_fingerprint_and_names() {
    const auto p = builtin_difficulty_profile(DifficultyProfileId::original);
    // Independently fixed FNV-1a vector for 21 canonical bytes, not struct memory.
    CHECK(compute_ruleset_fingerprint(p) == 0x44f8ad205e427361ULL);
    CHECK(compute_ruleset_fingerprint(builtin_difficulty_profile(DifficultyProfileId::story)) == 0x80b7cd64a308eed3ULL);
    CHECK(compute_ruleset_fingerprint(builtin_difficulty_profile(DifficultyProfileId::hard)) == 0xa7ad75f271523888ULL);
    CHECK(format_fingerprint_hex(0x0123456789abcdefULL) == "0123456789abcdef");
    CHECK(format_fingerprint_hex(0) == "0000000000000000");
    std::uint64_t value = 77;
    CHECK(parse_fingerprint_hex("0123456789ABCDEF", value));
    CHECK(value == 0x0123456789abcdefULL);
    for (const auto bad : {"", "123", "0123456789abcdeg", " 123456789abcdef", "0123456789abcdef0", "0x23456789abcdef"}) {
        value = 77;
        CHECK(!parse_fingerprint_hex(bad, value));
        CHECK(value == 77);
    }
    CHECK(profiles_agree_for_online(p, p));
    CHECK(!fingerprints_agree_for_online(0, 0));
    CHECK(!fingerprints_agree_for_online(1, 2));
    CHECK(fingerprints_agree_for_online(42, 42));
    auto changed = p;
    changed.id = DifficultyProfileId::custom;
    CHECK(!profiles_agree_for_online(p, changed));
    CHECK(compute_ruleset_fingerprint(p) != compute_ruleset_fingerprint(changed));
    using UnsignedMember = std::uint16_t DifficultyModifiers::*;
    for (const UnsignedMember member : {&DifficultyModifiers::home_stamina_drain_bps, &DifficultyModifiers::away_stamina_drain_bps,
         &DifficultyModifiers::home_passive_regen_bps, &DifficultyModifiers::away_passive_regen_bps, &DifficultyModifiers::xp_gain_scale_bps}) {
        auto other = changed;
        ++(other.modifiers.*member);
        CHECK(compute_ruleset_fingerprint(other) != compute_ruleset_fingerprint(changed));
        CHECK(!profiles_agree_for_online(other, changed));
    }
    using SignedMember = std::int16_t DifficultyModifiers::*;
    for (const SignedMember member : {&DifficultyModifiers::ai_aggression_bias_bps, &DifficultyModifiers::ai_special_use_bias_bps,
         &DifficultyModifiers::gk_reaction_modifier_bps, &DifficultyModifiers::halftime_recovery_bonus_bps}) {
        auto other = changed;
        --(other.modifiers.*member);
        CHECK(compute_ruleset_fingerprint(other) != compute_ruleset_fingerprint(changed));
    }
    const auto supported = changed;
    changed.schema_version = 2;
    CHECK(!profiles_agree_for_online(changed, changed));
    CHECK(compute_ruleset_fingerprint(changed) != compute_ruleset_fingerprint(supported));
    for (const auto id : {DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard, DifficultyProfileId::custom}) {
        auto parsed = DifficultyProfileId::custom;
        CHECK(parse_difficulty_profile_id(difficulty_profile_id_name(id), parsed));
        CHECK(parsed == id);
        for (const auto locale : {DifficultyLocale::en, DifficultyLocale::ar, DifficultyLocale::ja}) {
            const auto text = localized_profile_text(id, locale);
            CHECK(!text.name.empty() && !text.description.empty());
            CHECK(text.is_rtl == (locale == DifficultyLocale::ar));
        }
    }
    auto id = DifficultyProfileId::hard;
    CHECK(!parse_difficulty_profile_id("Original", id));
    CHECK(id == DifficultyProfileId::hard);
    for (unsigned n = 0; n <= 10; ++n) CHECK(!difficulty_error_name(static_cast<DifficultyError>(n)).empty());
    CHECK(localized_profile_text(DifficultyProfileId::story, DifficultyLocale::ar).name == u8"القصة");
    CHECK(localized_profile_text(static_cast<DifficultyProfileId>(255), DifficultyLocale::en).name.empty());
    CHECK(localized_profile_text(DifficultyProfileId::original, static_cast<DifficultyLocale>(255)).name == "Original");
    CHECK(difficulty_profile_id_name(static_cast<DifficultyProfileId>(255)).empty());
    CHECK(difficulty_error_name(static_cast<DifficultyError>(255)) == "unknown_error");
}

void test_every_modifier_boundary() {
    struct UnsignedCase { std::uint16_t DifficultyModifiers::* member; std::uint16_t min; std::uint16_t max; };
    const UnsignedCase unsigned_cases[] = {
        {&DifficultyModifiers::home_stamina_drain_bps, 2500, 25000},
        {&DifficultyModifiers::away_stamina_drain_bps, 2500, 25000},
        {&DifficultyModifiers::home_passive_regen_bps, 0, 30000},
        {&DifficultyModifiers::away_passive_regen_bps, 0, 30000},
        {&DifficultyModifiers::xp_gain_scale_bps, 2500, 30000}
    };
    for (const auto& c : unsigned_cases) {
        for (const auto value : {c.min, c.max}) {
            auto p = builtin_difficulty_profile(DifficultyProfileId::custom);
            p.modifiers.*c.member = value;
            CHECK(validate_difficulty_profile(p) == DifficultyError::none);
            DifficultyProfile loaded{};
            CHECK(deserialize_difficulty_profile_json(serialize_difficulty_profile_json(p), loaded).ok());
            CHECK(loaded == p);
            CHECK(deserialize_difficulty_profile_text(serialize_difficulty_profile_text(p), loaded).ok());
            CHECK(loaded == p);
        }
        auto raw = DifficultyModifiers{};
        raw.*c.member = static_cast<std::uint16_t>(c.max + 1u);
        CHECK(validate_difficulty_modifiers(raw) == DifficultyError::modifier_out_of_range);
        CHECK(clamp_difficulty_modifiers(raw).*c.member == c.max);
        if (c.min > 0) {
            raw.*c.member = static_cast<std::uint16_t>(c.min - 1u);
            CHECK(validate_difficulty_modifiers(raw) == DifficultyError::modifier_out_of_range);
            CHECK(clamp_difficulty_modifiers(raw).*c.member == c.min);
        }
    }
    struct SignedCase { std::int16_t DifficultyModifiers::* member; std::int16_t min; std::int16_t max; };
    const SignedCase signed_cases[] = {
        {&DifficultyModifiers::ai_aggression_bias_bps, -5000, 5000},
        {&DifficultyModifiers::ai_special_use_bias_bps, -5000, 5000},
        {&DifficultyModifiers::gk_reaction_modifier_bps, -5000, 5000},
        {&DifficultyModifiers::halftime_recovery_bonus_bps, -2500, 5000}
    };
    for (const auto& c : signed_cases) {
        for (const auto value : {c.min, c.max}) {
            auto p = builtin_difficulty_profile(DifficultyProfileId::custom);
            p.modifiers.*c.member = value;
            CHECK(validate_difficulty_profile(p) == DifficultyError::none);
            DifficultyProfile loaded{};
            CHECK(deserialize_difficulty_profile_json(serialize_difficulty_profile_json(p), loaded).ok());
            CHECK(loaded == p);
            CHECK(deserialize_difficulty_profile_text(serialize_difficulty_profile_text(p), loaded).ok());
            CHECK(loaded == p);
        }
        auto raw = DifficultyModifiers{};
        raw.*c.member = static_cast<std::int16_t>(c.min - 1);
        CHECK(validate_difficulty_modifiers(raw) == DifficultyError::modifier_out_of_range);
        CHECK(clamp_difficulty_modifiers(raw).*c.member == c.min);
        raw.*c.member = static_cast<std::int16_t>(c.max + 1);
        CHECK(validate_difficulty_modifiers(raw) == DifficultyError::modifier_out_of_range);
        CHECK(clamp_difficulty_modifiers(raw).*c.member == c.max);
    }
    const auto original = builtin_difficulty_profile(DifficultyProfileId::original);
    for (std::uint32_t value = 0; value <= 65535; ++value) {
        const auto base = static_cast<std::uint16_t>(value);
        CHECK(apply_stamina_drain(base, original, true) == base);
        CHECK(apply_stamina_drain(base, original, false) == base);
        CHECK(apply_passive_regen(base, original, true) == base);
        CHECK(apply_passive_regen(base, original, false) == base);
        CHECK(apply_gk_reaction(base, original) == base);
    }
}

void test_required_fields_and_truncation() {
    const auto source = builtin_difficulty_profile(DifficultyProfileId::story);
    const auto text = serialize_difficulty_profile_text(source);
    const auto json = serialize_difficulty_profile_json(source);
    auto out = builtin_difficulty_profile(DifficultyProfileId::hard);
    const auto before = out;
    for (std::size_t i = 0; i < json.size(); ++i) {
        CHECK(!deserialize_difficulty_profile_json(std::string_view(json).substr(0, i), out).ok());
        CHECK(out == before);
    }
    for (std::size_t start = 0; start < text.size();) {
        const auto end = text.find('\n', start);
        const auto line = text.substr(start, end - start + 1);
        const auto removed = text.substr(0, start) + text.substr(end + 1);
        CHECK(deserialize_difficulty_profile_text(removed, out).error == DifficultyError::missing_required_field);
        CHECK(out == before);
        CHECK(deserialize_difficulty_profile_text(text + line, out).error == DifficultyError::duplicate_field);
        CHECK(out == before);
        start = end + 1;
    }
    CHECK(deserialize_difficulty_profile_json(replace_once(json, "\"id\"", "\"\\u0069d\""), out).ok());
    CHECK(out == source);
    auto custom = make_custom_difficulty_profile({});
    custom.modifiers.halftime_recovery_bonus_bps = -1;
    CHECK(apply_halftime_recovery(1, 9999, 0, custom) == 1); // Signed division truncates toward zero.
    custom.modifiers.gk_reaction_modifier_bps = -32768;
    CHECK(apply_gk_reaction(100, custom) == 0); // Invalid negative scale still cannot wrap.
}

void test_codecs_and_atomic_errors() {
    for (const auto id : {DifficultyProfileId::original, DifficultyProfileId::story, DifficultyProfileId::hard, DifficultyProfileId::custom}) {
        const auto p = builtin_difficulty_profile(id);
        DifficultyProfile out{};
        const auto json = serialize_difficulty_profile_json(p);
        const auto text = serialize_difficulty_profile_text(p);
        CHECK(deserialize_difficulty_profile_json(json, out).ok());
        CHECK(out == p);
        CHECK(serialize_difficulty_profile_json(out) == json);
        CHECK(deserialize_difficulty_profile_text(text, out).ok());
        CHECK(out == p);
        CHECK(serialize_difficulty_profile_text(out) == text);
        CHECK(deserialize_difficulty_profile_text("# profile\r\n\r\n" + text, out).ok());
    }
    const auto p = builtin_difficulty_profile(DifficultyProfileId::original);
    const auto json = serialize_difficulty_profile_json(p);
    const auto text = serialize_difficulty_profile_text(p);
    auto out = builtin_difficulty_profile(DifficultyProfileId::hard);
    const auto before = out;
    const auto reject_json = [&](const std::string& input, DifficultyError error) {
        const auto result = deserialize_difficulty_profile_json(input, out);
        CHECK(result.error == error);
        CHECK(!result.message.empty());
        CHECK(out == before);
    };
    reject_json("", DifficultyError::malformed_syntax);
    reject_json("{}", DifficultyError::missing_required_field);
    reject_json(replace_once(json, "{", "{\"extra\":0,"), DifficultyError::unknown_field);
    reject_json(replace_once(json, "{", "{\"id\":\"original\","), DifficultyError::duplicate_field);
    reject_json(replace_once(json, "\"original\"", "0"), DifficultyError::invalid_field_type);
    reject_json(replace_once(json, "10000", "10000.0"), DifficultyError::invalid_field_type);
    reject_json(replace_once(json, "10000", "-1"), DifficultyError::modifier_out_of_range);
    reject_json(replace_once(json, "10000", "999999999999999999999"), DifficultyError::modifier_out_of_range);
    reject_json(replace_once(json, "10000", "10001"), DifficultyError::builtin_modifier_mismatch);
    reject_json(replace_once(json, "\"schema_version\":1", "\"schema_version\":2"), DifficultyError::unsupported_schema_version);
    reject_json(replace_once(json, "\"original\"", "\"bogus\""), DifficultyError::invalid_profile_id);
    reject_json(replace_once(json, format_fingerprint_hex(compute_ruleset_fingerprint(p)), "0000000000000000"), DifficultyError::fingerprint_mismatch);
    for (const auto suffix : {"x", ",", "{}"}) reject_json(json + suffix, DifficultyError::malformed_syntax);
    for (const auto bad : {"{,}", "{\"id\":\"original\",}", "{\"id\":\"\\q\"}", "{\"id\":\"\\uD800\"}"}) {
        CHECK(!deserialize_difficulty_profile_json(bad, out).ok());
        CHECK(out == before);
    }
    for (const auto& bad : {text + "id=original\n", text + "extra=1\n", replace_once(text, "10000", "+10000"),
                           replace_once(text, "10000", "010000"), std::string("id=custom\n"), std::string("broken")}) {
        CHECK(!deserialize_difficulty_profile_text(bad, out).ok());
        CHECK(out == before);
    }
    auto invalid = p;
    invalid.id = static_cast<DifficultyProfileId>(255);
    CHECK(serialize_difficulty_profile_json(invalid).empty());
    CHECK(serialize_difficulty_profile_text(invalid).empty());
}
} // namespace

int main() {
    test_profiles_and_curves();
    test_integer_boundaries();
    test_fingerprint_and_names();
    test_every_modifier_boundary();
    test_required_fields_and_truncation();
    test_codecs_and_atomic_errors();
    std::cout << "difficulty: " << checks << " checks passed\n";
}
