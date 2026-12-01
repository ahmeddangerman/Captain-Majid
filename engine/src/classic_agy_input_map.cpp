#include "captain/classic_agy_input_map.hpp"

#include <array>
#include <stdexcept>

namespace captain {
namespace {

constexpr std::array<ClassicPadButton, 8> kAllButtons{
    ClassicPadButton::a, ClassicPadButton::b, ClassicPadButton::select, ClassicPadButton::start,
    ClassicPadButton::up, ClassicPadButton::down, ClassicPadButton::left, ClassicPadButton::right};

} // namespace

std::uint8_t classic_pad_mask(ClassicPadButton button) {
    switch (button) {
    case ClassicPadButton::a: return 0x80u;
    case ClassicPadButton::b: return 0x40u;
    case ClassicPadButton::select: return 0x20u;
    case ClassicPadButton::start: return 0x10u;
    case ClassicPadButton::up: return 0x08u;
    case ClassicPadButton::down: return 0x04u;
    case ClassicPadButton::left: return 0x02u;
    case ClassicPadButton::right: return 0x01u;
    }
    throw std::invalid_argument("Unknown Classic pad button");
}

ClassicInputMap default_classic_keyboard_map() {
    ClassicInputMap map{};
    map.bindings = {
        {0x26u, ClassicPadButton::up},     // VK_UP
        {0x28u, ClassicPadButton::down},   // VK_DOWN
        {0x25u, ClassicPadButton::left},   // VK_LEFT
        {0x27u, ClassicPadButton::right},  // VK_RIGHT
        {0x58u, ClassicPadButton::a},      // 'X'
        {0x5Au, ClassicPadButton::b},      // 'Z'
        {0x0Du, ClassicPadButton::start},  // VK_RETURN
        {0xA1u, ClassicPadButton::select}, // VK_RSHIFT
    };
    return map;
}

void validate_classic_input_map(const ClassicInputMap& map) {
    std::uint8_t covered = 0u;
    for (std::size_t i = 0; i < map.bindings.size(); ++i) {
        covered = static_cast<std::uint8_t>(covered | classic_pad_mask(map.bindings[i].button));
        for (std::size_t j = i + 1u; j < map.bindings.size(); ++j) {
            if (map.bindings[i].physical_code == map.bindings[j].physical_code) {
                throw std::invalid_argument("Duplicate physical code in Classic input map");
            }
        }
    }
    if (covered != 0xFFu) {
        throw std::invalid_argument("Every Classic pad button needs at least one binding");
    }
}

ClassicInputMap rebind_classic_input(const ClassicInputMap& map, ClassicPadButton button, std::uint16_t physical_code) {
    validate_classic_input_map(map);
    (void)classic_pad_mask(button);
    ClassicInputMap next = map;
    std::vector<ClassicInputBinding> kept;
    kept.reserve(next.bindings.size() + 1u);
    for (const auto& binding : next.bindings) {
        if (binding.physical_code != physical_code) kept.push_back(binding);
    }
    kept.push_back({physical_code, button});
    next.bindings = std::move(kept);
    validate_classic_input_map(next);
    return next;
}

ClassicPadSample sample_classic_pad(
    const ClassicPadSampler& sampler,
    const ClassicInputMap& map,
    const std::vector<std::uint16_t>& physical_codes_down) {
    validate_classic_input_map(map);
    std::uint8_t held = 0u;
    for (const auto code : physical_codes_down) {
        for (const auto& binding : map.bindings) {
            if (binding.physical_code == code) {
                held = static_cast<std::uint8_t>(held | classic_pad_mask(binding.button));
            }
        }
    }
    if (map.neutralize_opposite_directions) {
        if ((held & 0x0Cu) == 0x0Cu) held = static_cast<std::uint8_t>(held & ~0x0Cu);
        if ((held & 0x03u) == 0x03u) held = static_cast<std::uint8_t>(held & ~0x03u);
    }
    ClassicPadSample out{};
    out.buttons.held = held;
    out.buttons.pressed = static_cast<std::uint8_t>(held & ~sampler.previous_held);
    out.sampler.previous_held = held;
    return out;
}

} // namespace captain
