#include "captain/classic_original_password.hpp"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace captain;
using Operation=ClassicOriginalPasswordKeyboardOperation;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run){bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}require(rejected,"Malformed original password input was accepted");}
ClassicOriginalPasswordContent fixture(){
    ClassicOriginalPasswordContent c{};for(unsigned i=0;i<64;++i){c.level_thresholds[i]=static_cast<std::uint16_t>(4*i);c.permutation[i]=static_cast<std::uint8_t>(i);}
    c.encoder_adjacent_cap_word=256;c.mode_threshold=200;c.restored_mode=17;c.confirmation_marker=201;
    for(unsigned i=0;i<18;++i){c.packed_offsets[i]=static_cast<std::uint8_t>(6*i/8);c.caret_positions[i]=static_cast<std::uint8_t>(11*i);c.output_positions[i]=static_cast<std::uint8_t>(200-3*i);}
    c.glyph_keys.fill(33);c.keyboard_positions.fill(112);c.cursor_styles.fill(7);return c;
}
ClassicOriginalPasswordEncodeInput zero(){ClassicOriginalPasswordEncodeInput input{};input.entropy_e1_e2=std::array<std::uint8_t,2>{0,0};return input;}
std::vector<std::uint8_t> vector(const ClassicOriginalPasswordSymbols& values){return {values.begin(),values.end()};}
std::string wire(const ClassicOriginalPasswordContent& c){
    std::string out="CMJPWD01";const auto byte=[&](std::uint8_t v){out.push_back(static_cast<char>(v));};
    const auto word=[&](std::uint16_t v){byte(static_cast<std::uint8_t>(v));byte(static_cast<std::uint8_t>(v>>8u));};
    for(const auto v:c.level_thresholds)word(v);word(c.encoder_adjacent_cap_word);
    for(const auto v:c.permutation)byte(v);for(const auto v:c.packed_offsets)byte(v);word(c.checksum_bias);
    byte(c.mode_threshold);byte(c.restored_mode);byte(c.confirmation_marker);
    for(const auto v:c.glyph_keys)byte(v);for(const auto v:c.keyboard_positions)byte(v);for(const auto v:c.cursor_styles)byte(v);
    for(const auto v:c.caret_positions)byte(v);for(const auto v:c.output_positions)byte(v);for(const auto v:c.movement_raw)byte(v);return out;
}
ClassicOriginalPasswordContent parse(const std::string& raw){std::istringstream input(raw,std::ios::binary);return read_classic_original_password_content(input);}
using Payload=std::array<std::uint8_t,14>;
void checksum(Payload& payload,const ClassicOriginalPasswordContent& c){
    unsigned total=c.checksum_bias;for(unsigned i=0;i<11;++i)total+=payload[i];total+=payload[11]&240u;total+=payload[13];total%=4096;
    payload[12]=static_cast<std::uint8_t>(total);payload[11]=static_cast<std::uint8_t>((payload[11]&240u)|(total/256));
}
// Independent bit-by-bit reference used only on explicitly built synthetic
// payloads. It neither calls the codec nor embeds any original table values.
ClassicOriginalPasswordSymbols symbols(const Payload& payload,const ClassicOriginalPasswordContent& c){
    ClassicOriginalPasswordSymbols result{};const unsigned key=(payload[11]&48u)|(payload[13]/16u);
    for(unsigned i=0;i<18;++i){
        unsigned value=0;for(unsigned bit=0;bit<6;++bit){const auto offset=6*i+bit;value=2*value+((payload[offset/8]>>(7-offset%8))&1u);}
        const auto found=std::find(c.permutation.begin(),c.permutation.end(),static_cast<std::uint8_t>(value));require(found!=c.permutation.end(),"Bad synthetic permutation");
        const auto inverse=static_cast<unsigned>(found-c.permutation.begin());result[i]=static_cast<std::uint8_t>((inverse+(i<15?key+i+1:0))%64);
    }
    return result;
}
void exact_provider_reader_keeps_opaque_nonliteral_data(){
    const auto c=fixture();const auto raw=wire(c);require(raw.size()==411,"Synthetic provider layout is not411 bytes");
    const auto parsed=parse(raw);require(wire(parsed)==raw,"Provider changed opaque glyph/layout/operand bytes");
    auto synthetic=c;synthetic.checksum_bias=65535;synthetic.mode_threshold=0;synthetic.restored_mode=255;synthetic.confirmation_marker=64;
    synthetic.movement_raw[1]=65;synthetic.movement_raw[2]=191;validate_classic_original_password_content(synthetic);
}
void malformed_provider_shapes_and_semantic_arrays_reject(){
    const auto c=fixture();validate_classic_original_password_content(c);const auto raw=wire(c);
    for(std::size_t length=0;length<raw.size();++length)rejects([&]{(void)parse(raw.substr(0,length));});
    rejects([&]{(void)parse(raw+"x");});auto wrong=raw;wrong[0]='X';rejects([&]{(void)parse(wrong);});
    auto bad=c;bad.level_thresholds[0]=1;rejects([&]{validate_classic_original_password_content(bad);});
    bad=c;bad.level_thresholds[2]=3;rejects([&]{validate_classic_original_password_content(bad);});
    bad=c;bad.permutation[0]=bad.permutation[1];rejects([&]{(void)parse(wire(bad));});
    bad=c;bad.permutation[0]=64;rejects([&]{validate_classic_original_password_content(bad);});
    bad=c;bad.packed_offsets[1]=1;rejects([&]{validate_classic_original_password_content(bad);});
    bad=c;bad.confirmation_marker=63;rejects([&]{validate_classic_original_password_content(bad);});
    for(const auto movement:{66,190}){bad=c;bad.movement_raw[1]=static_cast<std::uint8_t>(movement);rejects([&]{validate_classic_original_password_content(bad);});}
}
void nondecreasing_plateaus_choose_the_highest_tied_level(){
    // Source/control-flow domain case, not an additional original CPU row:
    // B032 scans down from63 and returns on equality as well as greater XP.
    auto c=fixture();c.level_thresholds[2]=c.level_thresholds[1];
    validate_classic_original_password_content(c);require(wire(parse(wire(c)))==wire(c),"Reader rejected or normalized a nondecreasing plateau");
    require(compress_classic_original_password_experience(4,c)==8,"Encoder chose the first tied threshold instead of the highest");
    require(expand_classic_original_password_experience(4,c)==3 && expand_classic_original_password_experience(7,c)==3,
        "Zero quarter interval was normalized instead of preserving wrapped endpoint arithmetic");
    require(expand_classic_original_password_experience(8,c)==5,"Plateau successor lost its upper-quarter endpoint");
    c.level_thresholds[1]=0;
    require(expand_classic_original_password_experience(0,c)==65535,"Zero-base zero-quarter endpoint did not wrap to65535");
    c.level_thresholds.fill(0);c.encoder_adjacent_cap_word=0;validate_classic_original_password_content(c);
    require(compress_classic_original_password_experience(0,c)==255 && expand_classic_original_password_experience(255,c)==0,
        "All-equal curve lost highest-level or defined zero-divisor/cap behavior");
    c=fixture();c.encoder_adjacent_cap_word=0;
    require(compress_classic_original_password_experience(16385,c)==252,"Separate cap subtraction did not wrap as an unsigned16-bit interval");
}
void quantization_keeps_spills_cap_read_and_zero_divisor(){
    auto c=fixture();require(compress_classic_original_password_experience(3,c)==3,"Quarter quantization changed a simple residual");
    c.level_thresholds[62]=1000;c.level_thresholds[63]=1019;c.encoder_adjacent_cap_word=1035;
    for(const auto xp:{1016,1017,1018})require(compress_classic_original_password_experience(static_cast<std::uint16_t>(xp),c)==static_cast<std::uint8_t>((62u<<2u)|4u),"Quotient4 was clamped or masked instead of spilling into level bits");
    require(compress_classic_original_password_experience(1027,c)==254,"Encoder did not consume its separate adjacent cap word");
    c.encoder_adjacent_cap_word=1019;require(compress_classic_original_password_experience(1027,c)==255,"Divisor0 did not preserve the owning65535 quotient behavior");
    for(unsigned i=0;i<64;++i)c.level_thresholds[i]=static_cast<std::uint16_t>(i);c.encoder_adjacent_cap_word=64;
    require(compress_classic_original_password_experience(0,c)==255,"Zero quarter interval caused a guessed residual or undefined division");
}
void expansion_uses_residual_upper_endpoint_and_caps_level63(){
    auto c=fixture();require(expand_classic_original_password_experience(7,c)==7,"Residual decode did not use upper-quarter endpoint minus1");
    c.level_thresholds[62]=1000;c.level_thresholds[63]=1019;c.encoder_adjacent_cap_word=0;
    require(expand_classic_original_password_experience(251,c)==1015,"Decode lost integer quarter truncation");
    for(const auto v:{252,253,254,255})require(expand_classic_original_password_experience(static_cast<std::uint8_t>(v),c)==1019,"Level63 decode read cap or applied residual");
}
void known_zero_entropy_has_a_fixed_independent_symbol_vector(){
    const auto c=fixture();const auto input=zero();ClassicOriginalPasswordSymbols expected{};
    for(unsigned i=0;i<15;++i)expected[i]=static_cast<std::uint8_t>(i+1);
    const auto encoded=encode_classic_original_password(input,c);require(encoded==expected,"Zero payload did not increment key BEFORE its first15 symbols");
    const auto decoded=decode_classic_original_password(vector(expected),c);
    require(decoded && decoded->experience==input.experience && decoded->stage26==0 && decoded->mode446==0 && decoded->flags448==0 && decoded->misugi44d==0,"Fixed zero vector failed independent decoding");
}
void additive_checksum_bias_has_explicit_unshifted_tail(){
    auto c=fixture();c.checksum_bias=0xabc;auto expected=ClassicOriginalPasswordSymbols{};
    for(unsigned i=0;i<15;++i)expected[i]=static_cast<std::uint8_t>(i+1);expected[15]=10;expected[16]=47;
    require(bool(decode_classic_original_password(vector(expected),c)),"Synthetic checksum carry/tail vector rejected");
    require(encode_classic_original_password(zero(),c)==expected,"Codec used CRC/XOR or shifted the three tail symbols");
}
void all64_entropy_keys_use_permutation_inverse_and_ignore_unused_bits(){
    auto c=fixture();for(unsigned i=0;i<64;++i)c.permutation[i]=static_cast<std::uint8_t>((17*i+5)%64);
    for(unsigned key=0;key<64;++key){
        auto input=zero();input.entropy_e1_e2=std::array<std::uint8_t,2>{static_cast<std::uint8_t>((key&48u)*2u),static_cast<std::uint8_t>((key&15u)*16u)};
        Payload payload{};payload[11]=static_cast<std::uint8_t>(key&48u);payload[13]=static_cast<std::uint8_t>((key&15u)*16u);checksum(payload,c);
        const auto expected=symbols(payload,c);require(encode_classic_original_password(input,c)==expected,"Entropy/permutation direction or increment order differs");
        const auto decoded=decode_classic_original_password(vector(expected),c);require(decoded && decoded->experience==input.experience,"Decoder did not recover key from the unshifted tail");
        input.entropy_e1_e2->at(0)^=159;input.entropy_e1_e2->at(1)^=15;
        require(encode_classic_original_password(input,c)==expected,"Unused entropy bits changed the password");
    }
}
void ten_slot_order_and_raw_metadata_are_independent_of_campaign_admission(){
    auto c=fixture();for(unsigned i=0;i<64;++i)c.permutation[i]=static_cast<std::uint8_t>((17*i+5)%64);c.checksum_bias=65535;
    auto input=zero();Payload payload{};for(unsigned i=0;i<10;++i){input.experience[i]=static_cast<std::uint16_t>(4*i+i%4);payload[i]=static_cast<std::uint8_t>(input.experience[i]);}
    input.stage26=255;input.mode446=200;input.flags448=167;input.misugi44d=167;input.entropy_e1_e2=std::array<std::uint8_t,2>{96,165};
    payload[10]=255;payload[11]=176;payload[13]=160;checksum(payload,c);const auto expected=symbols(payload,c);
    require(encode_classic_original_password(input,c)==expected,"XP slot order or raw metadata packing differs");
    const auto decoded=decode_classic_original_password(vector(expected),c);
    require(decoded && decoded->experience==input.experience && decoded->stage26==63 && decoded->mode446==17 && decoded->flags448==1 && decoded->misugi44d==1,"Decode fabricated campaign fields or preserved unencoded metadata bits");
    input.mode446=199;const auto below=decode_classic_original_password(vector(encode_classic_original_password(input,c)),c);require(below && below->mode446==0,"Mode comparison was equality or a hardcoded5");
    for(const auto stage:{33,34,63,64,255}){input.stage26=static_cast<std::uint8_t>(stage);const auto raw=decode_classic_original_password(vector(encode_classic_original_password(input,c)),c);require(raw && raw->stage26==(stage&63),"Mechanical six-bit stage was confused with live campaign admission");}
}
void missing_entropy_malformed_symbols_and_bad_checksum_are_atomic(){
    const auto c=fixture();auto input=zero();const auto encoded=encode_classic_original_password(input,c);const auto before=input.experience;
    input.entropy_e1_e2.reset();rejects([&]{(void)encode_classic_original_password(input,c);});require(input.experience==before,"Missing entropy mutated XP");
    const auto line=vector(encoded);for(unsigned length=0;length<18;++length)rejects([&]{(void)decode_classic_original_password(std::vector<std::uint8_t>(length,0),c);});
    rejects([&]{(void)decode_classic_original_password(std::vector<std::uint8_t>(19,0),c);});
    for(const auto value:{64,255}){auto bad=line;bad[3]=static_cast<std::uint8_t>(value);rejects([&]{(void)decode_classic_original_password(bad,c);});}
    auto damaged=line;damaged[0]=static_cast<std::uint8_t>((damaged[0]+1u)%64u);const auto copy=damaged;
    require(!decode_classic_original_password(damaged,c) && damaged==copy,"Known broken additive checksum was accepted or caller symbols changed");
}
ClassicOriginalPasswordKeyboard keyboard(){ClassicOriginalPasswordKeyboard state{};for(unsigned i=0;i<18;++i)state.symbols[i]=static_cast<std::uint8_t>((3*i)%64);return state;}
void keyboard_types_cursor_index_and_confirm_cell_without_glyph_guess(){
    const auto c=fixture();auto state=keyboard();state.character_cursor=7;state.caret=17;
    const auto out=poll_classic_original_password_keyboard(state,0,128,c);
    require(out.operation==Operation::type_symbol && out.state.symbols[17]==7 && out.state.caret==0 && out.state.character_cursor==7 && state.symbols[17]==51,"Keyboard typed a glyph/permutation value or failed caret wrap");
    state.character_cursor=64;const auto validate=poll_classic_original_password_keyboard(state,0,128,c);
    require(validate.operation==Operation::validate && validate.state.symbols==state.symbols && validate.state.caret==17,"Confirm cell inserted symbol64 or changed the line");
}
void keyboard_priority_and_caret_operations_preserve_symbols(){
    const auto c=fixture();auto state=keyboard();state.character_cursor=7;
    require(poll_classic_original_password_keyboard(state,8,255,c).operation==Operation::type_symbol,"A did not outrank B/Select/Start/movement");
    auto out=poll_classic_original_password_keyboard(state,8,112,c);require(out.operation==Operation::previous_slot && out.state.caret==17 && out.state.symbols==state.symbols,"B erased or lost priority over Select/Start");
    state.caret=17;out=poll_classic_original_password_keyboard(state,8,48,c);require(out.operation==Operation::next_slot && out.state.caret==0 && out.state.symbols==state.symbols,"Select did not outrank Start or preserve line");
    out=poll_classic_original_password_keyboard(state,8,16,c);require(out.operation==Operation::validate && out.state.character_cursor==7,"Start moved the character cursor instead of validating");
}
void keyboard_movement_bounds_and_state_domains_are_explicit(){
    auto c=fixture();const std::array<int,7> deltas{-65,-64,-1,0,1,64,65};c.movement_raw[0]=255;
    for(unsigned held=1;held<16;++held)c.movement_raw[held]=static_cast<std::uint8_t>(deltas[held%deltas.size()]);
    for(unsigned cursor=0;cursor<65;++cursor)for(unsigned held=0;held<16;++held){
        auto state=keyboard();state.character_cursor=static_cast<std::uint8_t>(cursor);
        const auto out=poll_classic_original_password_keyboard(state,static_cast<std::uint8_t>(held),0,c);
        const auto raw=c.movement_raw[held];const int delta=raw<128?int(raw):int(raw)-256;
        const auto expected=held?static_cast<unsigned>((int(cursor)+delta+130)%65):cursor;
        require(out.state.character_cursor==expected && out.state.caret==state.caret && out.state.symbols==state.symbols && out.operation==(held?Operation::move_character:Operation::idle),"Single-wrap movement or idle ignored its typed bounds");
    }
    require(poll_classic_original_password_keyboard(keyboard(),240,0,c).operation==Operation::idle,"Held nondirection bits triggered movement without a logical press");
    auto bad=keyboard();bad.character_cursor=65;rejects([&]{(void)poll_classic_original_password_keyboard(bad,0,0,c);});
    bad=keyboard();bad.caret=18;rejects([&]{(void)poll_classic_original_password_keyboard(bad,0,0,c);});
    bad=keyboard();bad.symbols[0]=64;rejects([&]{(void)poll_classic_original_password_keyboard(bad,0,0,c);});
}
void stage_flags_and_mode_threshold_boundary_round_trips(){
    auto c=fixture();c.restored_mode=5;
    for(unsigned stage=0;stage<34;++stage){
        for(const unsigned flags:{0u,1u,2u,3u,254u,255u}){
            for(const unsigned misugi:{0u,1u,2u,255u}){
                auto input=zero();input.stage26=static_cast<std::uint8_t>(stage);
                input.flags448=static_cast<std::uint8_t>(flags);input.misugi44d=static_cast<std::uint8_t>(misugi);
                input.mode446=(flags&1u)?c.mode_threshold:static_cast<std::uint8_t>(c.mode_threshold-1u);
                input.entropy_e1_e2=std::array<std::uint8_t,2>{static_cast<std::uint8_t>((stage*16u)&48u),static_cast<std::uint8_t>((flags*16u)&240u)};
                const auto decoded=decode_classic_original_password(vector(encode_classic_original_password(input,c)),c);
                require(decoded && decoded->stage26==stage && decoded->flags448==(flags&1u) && decoded->misugi44d==(misugi&1u) &&
                    decoded->mode446==((flags&1u)?c.restored_mode:0u),"Stage/flag/misugi/mode round-trip mismatch");
            }
        }
    }
    for(const auto bias:{0x0FFu,0x100u,0xFFFu}){
        c.checksum_bias=static_cast<std::uint16_t>(bias);
        const auto symbols=encode_classic_original_password(zero(),c);
        const auto decoded=decode_classic_original_password(vector(symbols),c);
        require(decoded && decoded->experience==zero().experience,"Checksum nibble carry failed round-trip");
    }
}
void ten_xp_slots_quantize_independently_to_same_level_bucket(){
    auto c=fixture();c.encoder_adjacent_cap_word=260;
    auto input=zero();
    for(unsigned i=0;i<10;++i){
        const unsigned level=(i*7u)%64u;
        input.experience[i]=static_cast<std::uint16_t>(c.level_thresholds[level]+(level<63?1u:0u));
    }
    const auto decoded=decode_classic_original_password(vector(encode_classic_original_password(input,c)),c);
    require(bool(decoded),"Ten-slot decode rejected");
    for(unsigned i=0;i<10;++i){
        const unsigned level=(i*7u)%64u;
        const std::uint16_t low=c.level_thresholds[level];
        if(level==63){
            require(decoded->experience[i]==low,"Level 63 did not expand to cap threshold");
        }else{
            const std::uint16_t high=static_cast<std::uint16_t>(c.level_thresholds[level+1]-1u);
            require(decoded->experience[i]>=low && decoded->experience[i]<=high,"XP slot quantization crossed level bucket");
        }
    }
}
void keyboard_caret_wrap_and_overwrite_semantics(){
    const auto c=fixture();auto state=keyboard();state.caret=0;
    const auto prev=poll_classic_original_password_keyboard(state,0,64,c);
    require(prev.operation==Operation::previous_slot && prev.state.caret==17 && prev.state.symbols==state.symbols,"Previous slot failed wrap from 0 to 17");
    const auto next=poll_classic_original_password_keyboard(prev.state,0,32,c);
    require(next.operation==Operation::next_slot && next.state.caret==0 && next.state.symbols==state.symbols,"Next slot failed wrap from 17 to 0");
    state.caret=5;state.character_cursor=63;
    const auto typed=poll_classic_original_password_keyboard(state,0,128,c);
    require(typed.operation==Operation::type_symbol && typed.state.symbols[5]==63 && typed.state.caret==6,"Typing failed to overwrite caret slot");
    for(unsigned i=0;i<18;++i)if(i!=5)require(typed.state.symbols[i]==state.symbols[i],"Typing disturbed adjacent symbol slots");
}
}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"provider",exact_provider_reader_keeps_opaque_nonliteral_data},{"provider_rejections",malformed_provider_shapes_and_semantic_arrays_reject},
        {"plateaus",nondecreasing_plateaus_choose_the_highest_tied_level},
        {"quantize",quantization_keeps_spills_cap_read_and_zero_divisor},{"expand",expansion_uses_residual_upper_endpoint_and_caps_level63},
        {"zero_entropy",known_zero_entropy_has_a_fixed_independent_symbol_vector},{"checksum",additive_checksum_bias_has_explicit_unshifted_tail},
        {"all_keys",all64_entropy_keys_use_permutation_inverse_and_ignore_unused_bits},{"metadata_order",ten_slot_order_and_raw_metadata_are_independent_of_campaign_admission},
        {"atomic",missing_entropy_malformed_symbols_and_bad_checksum_are_atomic},{"keyboard_type",keyboard_types_cursor_index_and_confirm_cell_without_glyph_guess},
        {"keyboard_priority",keyboard_priority_and_caret_operations_preserve_symbols},{"keyboard_bounds",keyboard_movement_bounds_and_state_domains_are_explicit},
        {"stage_flags_mode",stage_flags_and_mode_threshold_boundary_round_trips},{"ten_slot_buckets",ten_xp_slots_quantize_independently_to_same_level_bucket},
        {"keyboard_wrap",keyboard_caret_wrap_and_overwrite_semantics}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}catch(const std::exception& error){++failed;std::cerr<<"FAIL "<<test.first<<": "<<error.what()<<'\n';}
    return failed?1:0;
}
