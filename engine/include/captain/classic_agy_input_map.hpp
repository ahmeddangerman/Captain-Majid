#pragma once

#include "captain/control_tick.hpp"

#include <cstdint>
#include <vector>

namespace captain {

// Native controller/keyboard mapping onto the NES joypad byte consumed by the
// Classic engine (LogicalButtons held/pressed). Bit layout matches the NES
// controller shift order: A=0x80, B=0x40, Select=0x20, Start=0x10,
// Up=0x08, Down=0x04, Left=0x02, Right=0x01.
enum class ClassicPadButton : std::uint8_t { a, b, select, start, up, down, left, right };

std::uint8_t classic_pad_mask(ClassicPadButton button);

struct ClassicInputBinding {
    std::uint16_t physical_code = 0; // Host key / gamepad code supplied by the platform layer
    ClassicPadButton button = ClassicPadButton::a;
};

struct ClassicInputMap {
    std::vector<ClassicInputBinding> bindings{};
    // Off by default (faithful): the original hardware can report opposite directions together.
    // When enabled, simultaneous Up+Down or Left+Right resolve to neutral on that axis.
    bool neutralize_opposite_directions = false;
};

// Default keyboard layout using Win32 virtual-key codes:
// Arrows -> D-pad, Z -> B, X -> A, Enter -> Start, Right Shift -> Select.
ClassicInputMap default_classic_keyboard_map();

// Rejects duplicate physical codes and any pad button left without a binding.
void validate_classic_input_map(const ClassicInputMap& map);

// Binds physical_code to button, removing any previous use of that physical code.
// The result must still bind every pad button, otherwise the input map is unchanged and this throws.
ClassicInputMap rebind_classic_input(const ClassicInputMap& map, ClassicPadButton button, std::uint16_t physical_code);

struct ClassicPadSampler {
    std::uint8_t previous_held = 0;
};

struct ClassicPadSample {
    ClassicPadSampler sampler{};
    LogicalButtons buttons{};
};

// Converts the set of currently-down physical codes into held bits and newly-pressed edge bits
// (pressed = held & ~previous_held). Unknown physical codes are ignored.
ClassicPadSample sample_classic_pad(
    const ClassicPadSampler& sampler,
    const ClassicInputMap& map,
    const std::vector<std::uint16_t>& physical_codes_down);

} // namespace captain
