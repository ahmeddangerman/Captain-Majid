#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <vector>

namespace captain {
// CMJPWD01 is a separate411-byte provider, not the enhanced PC password.
// Arrays contain supplied data only; glyph/layout bytes are opaque, not Unicode.
struct ClassicOriginalPasswordContent {
    std::array<std::uint16_t,64> level_thresholds{};
    std::uint16_t encoder_adjacent_cap_word=0;
    std::array<std::uint8_t,64> permutation{};
    std::array<std::uint8_t,18> packed_offsets{};
    std::uint16_t checksum_bias=0;
    std::uint8_t mode_threshold=0,restored_mode=0,confirmation_marker=0;
    std::array<std::uint8_t,65> glyph_keys{},keyboard_positions{};
    std::array<std::uint8_t,4> cursor_styles{};
    std::array<std::uint8_t,18> caret_positions{},output_positions{};
    std::array<std::uint8_t,16> movement_raw{};
};
// Threshold0 is zero and the64-word curve is nondecreasing. Duplicate
// thresholds are valid; the encoder selects the highest tied level.
void validate_classic_original_password_content(const ClassicOriginalPasswordContent&);
ClassicOriginalPasswordContent read_classic_original_password_content(std::istream&);

using ClassicOriginalPasswordSymbols=std::array<std::uint8_t,18>;
struct ClassicOriginalPasswordEncodeInput {
    std::array<std::uint16_t,10> experience{};
    std::uint8_t stage26=0,mode446=0,flags448=0,misugi44d=0;
    // Explicit original observations or declared native entropy. Missing is
    // distinct from the known pair0/0; the codec creates no random values.
    std::optional<std::array<std::uint8_t,2>> entropy_e1_e2{};
};
struct ClassicOriginalPasswordDecoded {
    std::array<std::uint16_t,10> experience{};
    std::uint8_t stage26=0,mode446=0,flags448=0,misugi44d=0;
};
// Quantization is intentionally lossy. The cap word is a distinct adjacent
// datum, not a65th monotonic threshold. Divisor0 follows9E0C's quotient65535.
std::uint8_t compress_classic_original_password_experience(std::uint16_t,const ClassicOriginalPasswordContent&);
std::uint16_t expand_classic_original_password_experience(std::uint8_t,const ClassicOriginalPasswordContent&);
ClassicOriginalPasswordSymbols encode_classic_original_password(
    const ClassicOriginalPasswordEncodeInput&,const ClassicOriginalPasswordContent&);
// Malformed shape/index/content throws; checksum mismatch returns absence.
// Stage0..63 is a mechanical codec value, not campaign/provider admission.
// There is no eleventh XP word, campaign, team, E4 or roster reconstruction.
std::optional<ClassicOriginalPasswordDecoded> decode_classic_original_password(
    const std::vector<std::uint8_t>&,const ClassicOriginalPasswordContent&);

struct ClassicOriginalPasswordKeyboard {
    ClassicOriginalPasswordSymbols symbols{};
    std::uint8_t character_cursor=0,caret=0;
};
enum class ClassicOriginalPasswordKeyboardOperation : std::uint8_t {
    idle,type_symbol,previous_slot,next_slot,move_character,validate
};
struct ClassicOriginalPasswordKeyboardResult {
    ClassicOriginalPasswordKeyboard state;
    ClassicOriginalPasswordKeyboardOperation operation=ClassicOriginalPasswordKeyboardOperation::idle;
};
// One supplied logical poll only. No repeat delay, controller/NMI producer,
// glyph rendering, display queue, decoder application or save mutation.
ClassicOriginalPasswordKeyboardResult poll_classic_original_password_keyboard(
    const ClassicOriginalPasswordKeyboard&,std::uint8_t held,std::uint8_t pressed,
    const ClassicOriginalPasswordContent&);
}
