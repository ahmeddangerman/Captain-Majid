#include "captain/classic_original_password.hpp"
#include <cstddef>
#include <stdexcept>

namespace captain {
namespace {
using Payload=std::array<std::uint8_t,14>;
constexpr std::array<std::uint8_t,8> magic{'C','M','J','P','W','D','0','1'};

std::uint8_t compress(std::uint16_t experience,const ClassicOriginalPasswordContent& content) {
    std::size_t level=63;
    while(level>0 && experience<content.level_thresholds[level])--level;
    if(level>=content.level_thresholds.size())level=content.level_thresholds.size()-1u;
    const auto base=content.level_thresholds[level];
    const auto next=level==63?content.encoder_adjacent_cap_word:content.level_thresholds[level+1];
    const auto interval=static_cast<std::uint16_t>(unsigned(next)-unsigned(base));
    const auto divisor=static_cast<std::uint16_t>(interval>>2u);
    const auto dividend=static_cast<std::uint16_t>(unsigned(experience)-unsigned(base));
    const auto quotient=divisor?static_cast<std::uint16_t>(dividend/divisor):std::uint16_t{65535};
    // The quotient is not clamped/masked to2 bits before the original OR.
    return static_cast<std::uint8_t>((static_cast<unsigned>(level)<<2u)|(quotient&255u));
}
std::uint16_t expand(std::uint8_t value,const ClassicOriginalPasswordContent& content) {
    const auto level=static_cast<std::size_t>(value>>2u);
    const auto base=content.level_thresholds[level];
    if(level==63)return base;
    const auto interval=static_cast<std::uint16_t>(unsigned(content.level_thresholds[level+1])-unsigned(base));
    const unsigned quarter=interval>>2u;
    // Quarter0/base0 deliberately wraps the upper endpoint to65535.
    return static_cast<std::uint16_t>(unsigned(base)+((value&3u)+1u)*quarter-1u);
}
std::uint16_t checksum(const Payload& payload,const ClassicOriginalPasswordContent& content) {
    unsigned sum=content.checksum_bias;
    for(std::size_t i=0;i<11;++i)sum+=payload[i];
    sum+=(payload[11]&240u)+payload[13];
    return static_cast<std::uint16_t>(sum&4095u);
}
std::uint8_t extract(const Payload& payload,std::size_t index,const ClassicOriginalPasswordContent& content) {
    const auto offset=static_cast<std::size_t>(content.packed_offsets[index]);
    const unsigned shift=10u-static_cast<unsigned>((6u*index)&7u);
    const unsigned window=(unsigned(payload[offset])<<8u)|payload[offset+1];
    return static_cast<std::uint8_t>((window>>shift)&63u);
}
void insert(Payload& payload,std::size_t index,std::uint8_t value,const ClassicOriginalPasswordContent& content) {
    const auto offset=static_cast<std::size_t>(content.packed_offsets[index]);
    const unsigned shift=10u-static_cast<unsigned>((6u*index)&7u);
    unsigned window=(unsigned(payload[offset])<<8u)|payload[offset+1];
    window=(window&~(63u<<shift))|(unsigned(value)<<shift);
    payload[offset]=static_cast<std::uint8_t>(window>>8u);
    payload[offset+1]=static_cast<std::uint8_t>(window);
}
}

void validate_classic_original_password_content(const ClassicOriginalPasswordContent& content) {
    if(content.level_thresholds[0]!=0)
        throw std::invalid_argument("Original password thresholds must start at zero");
    for(std::size_t i=1;i<content.level_thresholds.size();++i)
        if(content.level_thresholds[i]<content.level_thresholds[i-1])
            throw std::invalid_argument("Original password thresholds must not decrease");
    std::array<bool,64> seen{};
    for(const auto value:content.permutation) {
        if(value>=seen.size() || seen[value])
            throw std::invalid_argument("Original password permutation must be bijective");
        seen[value]=true;
    }
    for(std::size_t i=0;i<content.packed_offsets.size();++i)
        if(content.packed_offsets[i]!=(6u*i)/8u)
            throw std::invalid_argument("Original password offsets must pack contiguous six-bit symbols");
    if(content.confirmation_marker<64)
        throw std::invalid_argument("Original password confirmation marker overlaps its alphabet");
    for(const auto raw:content.movement_raw) {
        const int delta=raw<128?int(raw):int(raw)-256;
        if(delta<-65 || delta>65)
            throw std::invalid_argument("Original password movement exceeds its single-wrap domain");
    }
}
ClassicOriginalPasswordContent read_classic_original_password_content(std::istream& input) {
    std::array<std::uint8_t,411> wire{};
    try {
        input.read(reinterpret_cast<char*>(wire.data()),static_cast<std::streamsize>(wire.size()));
        if(input.gcount()!=static_cast<std::streamsize>(wire.size()) || input.bad() ||
            input.rdbuf()->sgetc()!=std::char_traits<char>::eof())
            throw std::invalid_argument("Expected exactly411 original password content bytes");
    } catch(const std::ios_base::failure&) {
        throw std::invalid_argument("Unable to read original password content");
    }
    for(std::size_t i=0;i<magic.size();++i)
        if(wire[i]!=magic[i])throw std::invalid_argument("Invalid original password content magic");
    std::size_t offset=magic.size();
    const auto byte=[&](){return wire[offset++];};
    const auto word=[&](){const auto low=byte();const auto high=byte();return static_cast<std::uint16_t>(unsigned(low)|(unsigned(high)<<8u));};
    const auto bytes=[&](auto& values){for(auto& value:values)value=byte();};
    ClassicOriginalPasswordContent content{};
    for(auto& threshold:content.level_thresholds)threshold=word();
    content.encoder_adjacent_cap_word=word();bytes(content.permutation);bytes(content.packed_offsets);
    content.checksum_bias=word();content.mode_threshold=byte();content.restored_mode=byte();content.confirmation_marker=byte();
    bytes(content.glyph_keys);bytes(content.keyboard_positions);bytes(content.cursor_styles);
    bytes(content.caret_positions);bytes(content.output_positions);bytes(content.movement_raw);
    validate_classic_original_password_content(content);return content;
}
std::uint8_t compress_classic_original_password_experience(std::uint16_t experience,const ClassicOriginalPasswordContent& content) {
    validate_classic_original_password_content(content);return compress(experience,content);
}
std::uint16_t expand_classic_original_password_experience(std::uint8_t value,const ClassicOriginalPasswordContent& content) {
    validate_classic_original_password_content(content);return expand(value,content);
}
ClassicOriginalPasswordSymbols encode_classic_original_password(
    const ClassicOriginalPasswordEncodeInput& input,const ClassicOriginalPasswordContent& content) {
    validate_classic_original_password_content(content);
    if(!input.entropy_e1_e2)throw std::invalid_argument("Original password encoding requires explicit E1/E2 entropy");
    const auto entropy=*input.entropy_e1_e2;
    Payload payload{};
    for(std::size_t i=0;i<input.experience.size();++i)payload[i]=compress(input.experience[i],content);
    payload[10]=static_cast<std::uint8_t>((unsigned(input.stage26)<<2u)|((input.flags448&1u)<<1u)|
        (input.mode446>=content.mode_threshold?1u:0u));
    payload[11]=static_cast<std::uint8_t>(((input.misugi44d&1u)<<7u)|((entropy[0]>>1u)&48u));
    payload[13]=static_cast<std::uint8_t>(entropy[1]&240u);
    const auto sum=checksum(payload,content);payload[12]=static_cast<std::uint8_t>(sum);
    payload[11]=static_cast<std::uint8_t>((payload[11]&240u)|(sum>>8u));
    std::array<std::uint8_t,64> inverse{};
    for(std::size_t i=0;i<content.permutation.size();++i)inverse[content.permutation[i]]=static_cast<std::uint8_t>(i);
    const unsigned key=((entropy[0]>>1u)&48u)|(entropy[1]>>4u);
    ClassicOriginalPasswordSymbols symbols{};
    for(std::size_t i=0;i<symbols.size();++i) {
        const unsigned shift=i<15?key+static_cast<unsigned>(i)+1u:0u;
        symbols[i]=static_cast<std::uint8_t>((inverse[extract(payload,i,content)]+shift)&63u);
    }
    return symbols;
}
std::optional<ClassicOriginalPasswordDecoded> decode_classic_original_password(
    const std::vector<std::uint8_t>& symbols,const ClassicOriginalPasswordContent& content) {
    validate_classic_original_password_content(content);
    if(symbols.size()!=18)throw std::invalid_argument("Original password needs exactly18 symbols");
    for(const auto symbol:symbols)if(symbol>=64)throw std::invalid_argument("Original password symbol exceeds its alphabet");
    const unsigned key=(content.permutation[symbols[15]]&48u)|(content.permutation[symbols[17]]&15u);
    Payload payload{};
    for(std::size_t i=0;i<symbols.size();++i) {
        const unsigned shift=i<15?key+static_cast<unsigned>(i)+1u:0u;
        const auto index=static_cast<std::size_t>((unsigned(symbols[i])+128u-shift)&63u);
        insert(payload,i,content.permutation[index],content);
    }
    const auto sum=checksum(payload,content);
    if(payload[12]!=static_cast<std::uint8_t>(sum) || (payload[11]&15u)!=(unsigned(sum)>>8u))return std::nullopt;
    ClassicOriginalPasswordDecoded result{};
    for(std::size_t i=0;i<result.experience.size();++i)result.experience[i]=expand(payload[i],content);
    result.stage26=static_cast<std::uint8_t>(payload[10]>>2u);
    result.mode446=(payload[10]&1u)?content.restored_mode:std::uint8_t{0};
    result.flags448=static_cast<std::uint8_t>((payload[10]>>1u)&1u);
    result.misugi44d=static_cast<std::uint8_t>((payload[11]>>7u)&1u);
    return result;
}
ClassicOriginalPasswordKeyboardResult poll_classic_original_password_keyboard(
    const ClassicOriginalPasswordKeyboard& input,std::uint8_t held,std::uint8_t pressed,const ClassicOriginalPasswordContent& content) {
    validate_classic_original_password_content(content);
    if(input.character_cursor>=65 || input.caret>=18)
        throw std::invalid_argument("Original password keyboard cursor or caret exceeds its domain");
    for(const auto symbol:input.symbols)if(symbol>=64)throw std::invalid_argument("Original password keyboard contains an invalid symbol");
    using Operation=ClassicOriginalPasswordKeyboardOperation;
    ClassicOriginalPasswordKeyboardResult result{input,Operation::idle};auto& state=result.state;
    if(pressed&128u) {
        if(state.character_cursor==64)result.operation=Operation::validate;
        else {
            state.symbols[state.caret]=state.character_cursor;
            state.caret=static_cast<std::uint8_t>((state.caret+1u)%18u);result.operation=Operation::type_symbol;
        }
    } else if(pressed&64u) {
        state.caret=state.caret?static_cast<std::uint8_t>(state.caret-1u):std::uint8_t{17};result.operation=Operation::previous_slot;
    } else if(pressed&32u) {
        state.caret=static_cast<std::uint8_t>((state.caret+1u)%18u);result.operation=Operation::next_slot;
    } else if(pressed&16u)result.operation=Operation::validate;
    else if(held&15u) {
        const auto raw=content.movement_raw[held&15u];const int delta=raw<128?int(raw):int(raw)-256;
        int cursor=int(state.character_cursor)+delta;
        if(cursor<0)cursor+=65;else if(cursor>=65)cursor-=65;
        state.character_cursor=static_cast<std::uint8_t>(cursor);result.operation=Operation::move_character;
    }
    return result;
}
}
