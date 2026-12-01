#include "captain/classic_agy_password.hpp"

#include <array>
#include <cctype>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace captain {
namespace {

constexpr char kAlphabet[33] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

std::uint16_t crc16_ccitt(const std::vector<std::uint8_t>& data) noexcept {
    std::uint16_t crc = 0xFFFFu;
    for (const auto byte : data) {
        crc ^= static_cast<std::uint16_t>(unsigned(byte) << 8u);
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000u) != 0u) {
                crc = static_cast<std::uint16_t>((unsigned(crc) << 1u) ^ 0x1021u);
            } else {
                crc = static_cast<std::uint16_t>(unsigned(crc) << 1u);
            }
        }
    }
    return crc;
}

int decode_base32_char(char ch) noexcept {
    const unsigned char u = static_cast<unsigned char>(ch);
    const char upper = static_cast<char>(std::toupper(u));
    if (upper == 'O') return 0;
    if (upper == 'I' || upper == 'L') return 1;
    for (int i = 0; i < 32; ++i) {
        if (kAlphabet[i] == upper) return i;
    }
    return -1;
}

} // namespace

std::string encode_classic_continue_password(const ClassicCampaignState& state) {
    auto payload = serialize_classic_campaign(state);
    // Light deterministic XOR stream obfuscation so all-zero early states produce balanced glyphs,
    // followed by CRC-16-CCITT over the raw serialized bytes.
    const std::uint16_t crc = crc16_ccitt(payload);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] ^= static_cast<std::uint8_t>((0xA5u + i * 29u) & 0xFFu);
    }
    payload.push_back(static_cast<std::uint8_t>(crc & 0xFFu));
    payload.push_back(static_cast<std::uint8_t>((crc >> 8u) & 0xFFu));

    std::string raw_chars;
    raw_chars.reserve((payload.size() * 8u + 4u) / 5u);

    std::uint32_t bit_buffer = 0u;
    unsigned bit_count = 0u;
    for (const auto byte : payload) {
        bit_buffer = (bit_buffer << 8u) | byte;
        bit_count += 8u;
        while (bit_count >= 5u) {
            bit_count -= 5u;
            const unsigned index = (bit_buffer >> bit_count) & 31u;
            raw_chars.push_back(kAlphabet[index]);
        }
    }
    if (bit_count > 0u) {
        const unsigned index = (bit_buffer << (5u - bit_count)) & 31u;
        raw_chars.push_back(kAlphabet[index]);
    }

    std::string grouped;
    grouped.reserve(raw_chars.size() + raw_chars.size() / 5u);
    for (std::size_t i = 0; i < raw_chars.size(); ++i) {
        if (i > 0u && (i % 5u) == 0u) {
            grouped.push_back('-');
        }
        grouped.push_back(raw_chars[i]);
    }
    return grouped;
}

ClassicCampaignState decode_classic_continue_password(
    std::string_view password,
    std::uint8_t total_stages) {
    std::vector<int> quintets;
    quintets.reserve(password.size());
    for (const char ch : password) {
        if (ch == '-' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            continue;
        }
        const int val = decode_base32_char(ch);
        if (val < 0) {
            throw std::invalid_argument("Invalid character in Classic continue password");
        }
        quintets.push_back(val);
    }

    // 116 serialized bytes + 2 CRC bytes = 118 bytes = 944 bits -> ceil(944 / 5) = 189 quintets (945 bits, 1 pad bit).
    constexpr std::size_t kExpectedBytes = 118u;
    constexpr std::size_t kExpectedQuintets = (kExpectedBytes * 8u + 4u) / 5u;
    if (quintets.size() != kExpectedQuintets) {
        throw std::invalid_argument("Invalid Classic continue password length");
    }
    // Trailing pad bit (1 bit: 945 - 944 = 1) must be zero.
    if ((quintets.back() & 1) != 0) {
        throw std::invalid_argument("Nonzero padding bit in Classic continue password");
    }

    std::vector<std::uint8_t> decoded;
    decoded.reserve(kExpectedBytes);
    std::uint32_t bit_buffer = 0u;
    unsigned bit_count = 0u;
    for (const int q : quintets) {
        bit_buffer = (bit_buffer << 5u) | static_cast<std::uint32_t>(q);
        bit_count += 5u;
        while (bit_count >= 8u && decoded.size() < kExpectedBytes) {
            bit_count -= 8u;
            decoded.push_back(static_cast<std::uint8_t>((bit_buffer >> bit_count) & 0xFFu));
        }
    }

    const std::uint16_t expected_crc = static_cast<std::uint16_t>(
        unsigned(decoded[116]) | (unsigned(decoded[117]) << 8u));
    decoded.resize(116u);
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        decoded[i] ^= static_cast<std::uint8_t>((0xA5u + i * 29u) & 0xFFu);
    }
    if (crc16_ccitt(decoded) != expected_crc) {
        throw std::invalid_argument("Classic continue password checksum mismatch");
    }
    return deserialize_classic_campaign(decoded, total_stages);
}

} // namespace captain
