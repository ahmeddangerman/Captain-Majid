#include "captain/classic_agy_input_map.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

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

using captain::ClassicPadButton;

void test_masks_and_default_map() {
    assert(captain::classic_pad_mask(ClassicPadButton::a) == 0x80u);
    assert(captain::classic_pad_mask(ClassicPadButton::b) == 0x40u);
    assert(captain::classic_pad_mask(ClassicPadButton::select) == 0x20u);
    assert(captain::classic_pad_mask(ClassicPadButton::start) == 0x10u);
    assert(captain::classic_pad_mask(ClassicPadButton::up) == 0x08u);
    assert(captain::classic_pad_mask(ClassicPadButton::down) == 0x04u);
    assert(captain::classic_pad_mask(ClassicPadButton::left) == 0x02u);
    assert(captain::classic_pad_mask(ClassicPadButton::right) == 0x01u);

    const auto map = captain::default_classic_keyboard_map();
    captain::validate_classic_input_map(map);
    assert(!map.neutralize_opposite_directions);
}

void test_sampling_edges_and_opposites() {
    auto map = captain::default_classic_keyboard_map();
    captain::ClassicPadSampler sampler{};

    // Frame 1: Right + X (A) pressed -> held 0x81, pressed 0x81. Unknown code 0x41 ignored.
    auto s1 = captain::sample_classic_pad(sampler, map, {0x27u, 0x58u, 0x41u});
    assert(s1.buttons.held == 0x81u && s1.buttons.pressed == 0x81u);

    // Frame 2: still holding both -> held 0x81, no new edges.
    auto s2 = captain::sample_classic_pad(s1.sampler, map, {0x27u, 0x58u});
    assert(s2.buttons.held == 0x81u && s2.buttons.pressed == 0u);

    // Frame 3: release A, add Up -> held 0x09, pressed only Up (0x08).
    auto s3 = captain::sample_classic_pad(s2.sampler, map, {0x27u, 0x26u});
    assert(s3.buttons.held == 0x09u && s3.buttons.pressed == 0x08u);

    // Faithful default reports Up+Down together; neutral mode clears that axis only.
    auto both = captain::sample_classic_pad({}, map, {0x26u, 0x28u, 0x25u});
    assert(both.buttons.held == 0x0Eu);
    map.neutralize_opposite_directions = true;
    auto neutral = captain::sample_classic_pad({}, map, {0x26u, 0x28u, 0x25u});
    assert(neutral.buttons.held == 0x02u);
}

void test_rebinding_and_validation() {
    const auto map = captain::default_classic_keyboard_map();

    // Add a second A key (Space) -> both X and Space produce A.
    const auto extra = captain::rebind_classic_input(map, ClassicPadButton::a, 0x20u);
    assert(captain::sample_classic_pad({}, extra, {0x20u}).buttons.held == 0x80u);
    assert(captain::sample_classic_pad({}, extra, {0x58u}).buttons.held == 0x80u);

    // Moving Z (the only B key) onto A would leave B unbound -> rejected atomically.
    expect_invalid([&] { captain::rebind_classic_input(map, ClassicPadButton::a, 0x5Au); });

    // Duplicate physical code or missing button is invalid.
    auto dup = map;
    dup.bindings.push_back({0x26u, ClassicPadButton::start});
    expect_invalid([&] { captain::validate_classic_input_map(dup); });
    auto missing = map;
    missing.bindings.pop_back();
    expect_invalid([&] { captain::validate_classic_input_map(missing); });
}

} // namespace

int main() {
    test_masks_and_default_map();
    test_sampling_edges_and_opposites();
    test_rebinding_and_validation();
    std::cout << "PASS classic_agy_input_map_tests\n";
    return 0;
}
