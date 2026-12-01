#include "captain/classic_agy_password.hpp"

#include <cassert>
#include <cctype>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

template <typename Fn>
void expect_invalid(Fn&& fn) {
    bool threw = false;
    try {
        fn();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void test_password_round_trip_and_formatting_tolerance() {
    captain::ClassicCampaignState state{};
    state.current_stage = 27u;
    state.completed = false;
    state.total_matches_played = 31u;
    state.retries = 3u;
    state.player_levels[1] = 44u;
    state.player_levels[10] = 39u;
    state.player_levels[32] = 41u;
    state.player_levels[33] = 38u;
    state.campaign_xp[0][0] = 640u;
    state.campaign_xp[1][2] = 1420u;
    state.campaign_xp[2][0] = 3890u;

    const std::string code = captain::encode_classic_continue_password(state);
    assert(!code.empty());

    // Exact round-trip.
    const auto exact = captain::decode_classic_continue_password(code);
    assert(exact.current_stage == 27u);
    assert(exact.total_matches_played == 31u);
    assert(exact.retries == 3u);
    assert(exact.player_levels == state.player_levels);
    assert(exact.campaign_xp == state.campaign_xp);

    // Lowercase, stripped hyphens, and Crockford O->0 / I,L->1 substitutions decode identically.
    std::string messy;
    for (char ch : code) {
        if (ch == '-') {
            messy.push_back(' ');
        } else if (ch == '0') {
            messy.push_back('o');
        } else if (ch == '1') {
            messy.push_back('l');
        } else {
            messy.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
    }
    const auto normalized = captain::decode_classic_continue_password(messy);
    assert(normalized.current_stage == 27u);
    assert(normalized.player_levels == state.player_levels);
    assert(normalized.campaign_xp == state.campaign_xp);

    // Single-character mutation is caught by CRC-16-CCITT!
    std::string corrupted = code;
    corrupted[0] = (corrupted[0] == 'A') ? 'B' : 'A';
    expect_invalid([&] { captain::decode_classic_continue_password(corrupted); });

    // Illegal punctuation or truncated string is rejected atomically.
    expect_invalid([&] { captain::decode_classic_continue_password(code.substr(0, code.size() - 2u)); });
    expect_invalid([&] { captain::decode_classic_continue_password(code + "$"); });
}

} // namespace

int main() {
    test_password_round_trip_and_formatting_tolerance();
    std::cout << "PASS classic_agy_password_tests\n";
    return 0;
}
