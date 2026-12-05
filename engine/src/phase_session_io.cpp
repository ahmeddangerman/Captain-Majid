#include "captain/phase_session_io.hpp"
#include "captain/field_state_io.hpp"
#include <array>
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace captain {
namespace {
constexpr char magic[] = "CMJSESSION";
std::uint8_t byte(std::istream& input) {
    const auto value = input.get();
    if (value == std::char_traits<char>::eof()) throw std::invalid_argument("Truncated phase session");
    return static_cast<std::uint8_t>(value);
}
void byte(std::ostream& output, std::uint8_t value) { output.put(static_cast<char>(value)); }
std::uint16_t special_word(std::istream& input) {
    const auto low=byte(input);return static_cast<std::uint16_t>(unsigned(low)|(unsigned(byte(input))<<8u));
}
void special_word(std::ostream& output,std::uint16_t value) {
    byte(output,static_cast<std::uint8_t>(value));byte(output,static_cast<std::uint8_t>(value>>8u));
}
SpecialMoveSessionContext read_special_context(std::istream& input,bool retained_counter) {
    SpecialMoveSessionContext context{};const unsigned flags=retained_counter?special_word(input):byte(input);
    if(!flags || (retained_counter && (!(flags&256u) || (flags&~511u))))
        throw std::invalid_argument("Invalid special context presence flags");
    if(flags&1u)context.story_stage2b=byte(input);
    if(flags&2u)context.flags448=byte(input);
    if(flags&4u)context.cursor622=byte(input);
    if(flags&8u)context.defense_effect445=byte(input);
    if(flags&16u)context.move_cost43f=special_word(input);
    if(flags&32u)context.prepared_strength32=special_word(input);
    if(flags&128u)context.defense_subtype43e=byte(input);
    if(flags&64u) {
        SpecialMoveMenuState menu{};
        menu.actor_slot=byte(input);menu.name_space=static_cast<SpecialMoveNamespace>(byte(input));
        menu.action=byte(input);menu.stage=static_cast<SpecialMoveMenuStage>(byte(input));
        menu.chooser.cursor=byte(input);const auto count=byte(input);menu.chooser.special_options.reserve(count);
        for(unsigned i=0;i<count;++i)menu.chooser.special_options.push_back(byte(input));
        const auto present=byte(input);
        if(present&224u)throw std::invalid_argument("Invalid special menu presence flags");
        menu.uses_chooser=(present&16u)==0;
        if(present&1u)menu.chooser.result=byte(input);
        if(present&2u)menu.selected_raw_subtype=byte(input);
        if(present&4u) {
            SpecialMoveMenuInspection inspection{};inspection.raw_cost=special_word(input);
            inspection.effect=byte(input);inspection.flags=byte(input);const auto affordable=byte(input);
            if(affordable>1)throw std::invalid_argument("Invalid special menu affordability flag");
            inspection.affordable=affordable!=0;menu.inspection=inspection;
        }
        if(present&8u)menu.normalized_subtype=byte(input);
        validate_special_move_menu_state(menu);context.menu=std::move(menu);
    }
    if(flags&256u)context.retained_area_counter61a=byte(input);
    return context;
}
void write_special_context(std::ostream& output,const SpecialMoveSessionContext& context) {
    const unsigned flags=(context.story_stage2b?1u:0u)|(context.flags448?2u:0u)|(context.cursor622?4u:0u)|
        (context.defense_effect445?8u:0u)|(context.move_cost43f?16u:0u)|(context.prepared_strength32?32u:0u)|
        (context.menu?64u:0u)|(context.defense_subtype43e?128u:0u)|(context.retained_area_counter61a?256u:0u);
    if(context.retained_area_counter61a)special_word(output,static_cast<std::uint16_t>(flags));
    else byte(output,static_cast<std::uint8_t>(flags));
    if(context.story_stage2b)byte(output,*context.story_stage2b);
    if(context.flags448)byte(output,*context.flags448);
    if(context.cursor622)byte(output,*context.cursor622);
    if(context.defense_effect445)byte(output,*context.defense_effect445);
    if(context.move_cost43f)special_word(output,*context.move_cost43f);
    if(context.prepared_strength32)special_word(output,*context.prepared_strength32);
    if(context.defense_subtype43e)byte(output,*context.defense_subtype43e);
    if(context.menu) {
        const auto& menu=*context.menu;
        byte(output,menu.actor_slot);byte(output,static_cast<std::uint8_t>(menu.name_space));byte(output,menu.action);
        byte(output,static_cast<std::uint8_t>(menu.stage));byte(output,menu.chooser.cursor);
        byte(output,static_cast<std::uint8_t>(menu.chooser.special_options.size()));
        for(const auto subtype:menu.chooser.special_options)byte(output,subtype);
        const unsigned present=(menu.chooser.result?1u:0u)|(menu.selected_raw_subtype?2u:0u)|
            (menu.inspection?4u:0u)|(menu.normalized_subtype?8u:0u)|(menu.uses_chooser?0u:16u);
        byte(output,static_cast<std::uint8_t>(present));
        if(menu.chooser.result)byte(output,*menu.chooser.result);
        if(menu.selected_raw_subtype)byte(output,*menu.selected_raw_subtype);
        if(menu.inspection) {
            const auto& inspection=*menu.inspection;special_word(output,inspection.raw_cost);
            byte(output,inspection.effect);byte(output,inspection.flags);byte(output,inspection.affordable?1:0);
        }
        if(menu.normalized_subtype)byte(output,*menu.normalized_subtype);
    }
    if(context.retained_area_counter61a)byte(output,*context.retained_area_counter61a);
}
ClassicOriginalPenaltyContext read_penalty_context(std::istream& input) {
    ClassicOriginalPenaltyContext context{};
    const auto stage=byte(input),flags=byte(input);
    if(stage>static_cast<unsigned>(ClassicOriginalPenaltyStage::complete) || (flags&~15u))
        throw std::invalid_argument("Invalid original penalty stage or presence flags");
    context.stage=static_cast<ClassicOriginalPenaltyStage>(stage);
    context.order_known_mask=special_word(input);
    if(context.order_known_mask&~1023u)throw std::invalid_argument("Invalid original penalty order mask");
    for(auto& id:context.order431)id=byte(input);
    for(auto& goal:context.goals610)goal=byte(input);
    for(auto& goal:context.regulation_goals)goal=byte(input);
    if(flags&1u)context.count430=byte(input);
    if(flags&2u)context.cursor624=byte(input);
    if(flags&4u)context.first_side619=byte(input);
    if(flags&8u)context.retained_distance62b=byte(input);
    return context;
}
void write_penalty_context(std::ostream& output,const ClassicOriginalPenaltyContext& context) {
    byte(output,static_cast<std::uint8_t>(context.stage));
    byte(output,static_cast<std::uint8_t>((context.count430?1u:0u)|
        (context.cursor624?2u:0u)|(context.first_side619?4u:0u)|(context.retained_distance62b?8u:0u)));
    special_word(output,context.order_known_mask);
    for(const auto id:context.order431)byte(output,id);
    for(const auto goal:context.goals610)byte(output,goal);
    for(const auto goal:context.regulation_goals)byte(output,goal);
    if(context.count430)byte(output,*context.count430);
    if(context.cursor624)byte(output,*context.cursor624);
    if(context.first_side619)byte(output,*context.first_side619);
    if(context.retained_distance62b)byte(output,*context.retained_distance62b);
}
ClassicMatchLifecycleContext read_lifecycle_context(std::istream& input) {
    ClassicMatchLifecycleContext context{};const auto stage=byte(input),flags=byte(input);
    if(stage>static_cast<unsigned>(ClassicMatchLifecycleStage::ending) || !flags || (flags&~15u))
        throw std::invalid_argument("Invalid lifecycle stage or presence flags");
    context.stage=static_cast<ClassicMatchLifecycleStage>(stage);
    if(flags&1u)context.period27=byte(input);
    if(flags&2u)context.opening44f=byte(input);
    if(flags&4u)context.opponent2b=byte(input);
    if(flags&8u) {
        ClassicPeriodDispatchContext source{};source.finished_period27=byte(input);source.stage26=byte(input);
        source.opponent2b=byte(input);source.opening44f=byte(input);
        for(auto& goal:source.goals)goal=byte(input);context.dispatch=source;
    }
    return context;
}
void write_lifecycle_context(std::ostream& output,const ClassicMatchLifecycleContext& context) {
    byte(output,static_cast<std::uint8_t>(context.stage));
    byte(output,static_cast<std::uint8_t>((context.period27?1u:0u)|(context.opening44f?2u:0u)|
        (context.opponent2b?4u:0u)|(context.dispatch?8u:0u)));
    if(context.period27)byte(output,*context.period27);
    if(context.opening44f)byte(output,*context.opening44f);
    if(context.opponent2b)byte(output,*context.opponent2b);
    if(context.dispatch) {
        const auto& source=*context.dispatch;
        for(const auto value:{source.finished_period27,source.stage26,source.opponent2b,source.opening44f})byte(output,value);
        for(const auto goal:source.goals)byte(output,goal);
    }
}
ClassicCampaignSessionContext read_campaign_context(std::istream& input) {
    ClassicCampaignSessionContext context{};const auto flags=byte(input);
    if(!flags || (flags&~7u))throw std::invalid_argument("Invalid campaign context presence flags");
    if(flags&1u) {
        context.reserves=std::array<FieldPlayerState,10>{};
        for(auto& player:*context.reserves) {
            player.type=byte(input);player.stamina=special_word(input);player.level=byte(input);
        }
    }
    if(flags&2u)context.misugi44d=byte(input);
    if(flags&4u) {
        ClassicCompletedMatchRecord record{};const auto stage=byte(input);
        if(stage>static_cast<unsigned>(ClassicCompletedMatchStage::ending))
            throw std::invalid_argument("Invalid completed result stage");
        record.stage=static_cast<ClassicCompletedMatchStage>(stage);
        record.finished_stage26=byte(input);record.finished_period27=byte(input);
        const auto route=byte(input);
        if(route>static_cast<unsigned>(ClassicResultRoute::advance_after_draw))
            throw std::invalid_argument("Invalid completed result route");
        record.route=static_cast<ClassicResultRoute>(route);for(auto& goal:record.goals)goal=byte(input);
        const auto result_flags=byte(input);
        if(result_flags&~7u)throw std::invalid_argument("Invalid completed result presence flags");
        if(result_flags&1u) {
            ClassicOriginalPenaltySummary summary{};
            for(auto& goal:summary.regulation_goals)goal=byte(input);
            for(auto& goal:summary.goals610)goal=byte(input);
            summary.counter616=byte(input);summary.pair617=byte(input);summary.first_side619=byte(input);
            record.penalties=summary;
        }
        if(result_flags&2u)record.resumed_stage26=byte(input);
        if(result_flags&4u)record.awarded_base=special_word(input);
        const auto count=byte(input);
        if(count>21)throw std::invalid_argument("Too many completed level assignments");
        for(unsigned i=0;i<count;++i)record.changed_types.push_back(byte(input));
        context.last_result=std::move(record);
    }
    return context;
}
void write_campaign_context(std::ostream& output,const ClassicCampaignSessionContext& context) {
    byte(output,static_cast<std::uint8_t>((context.reserves?1u:0u)|(context.misugi44d?2u:0u)|(context.last_result?4u:0u)));
    if(context.reserves)for(const auto& player:*context.reserves) {
        byte(output,player.type);special_word(output,player.stamina);byte(output,player.level);
    }
    if(context.misugi44d)byte(output,*context.misugi44d);
    if(context.last_result) {
        const auto& record=*context.last_result;byte(output,static_cast<std::uint8_t>(record.stage));
        byte(output,record.finished_stage26);byte(output,record.finished_period27);byte(output,static_cast<std::uint8_t>(record.route));
        for(const auto goal:record.goals)byte(output,goal);
        byte(output,static_cast<std::uint8_t>((record.penalties?1u:0u)|(record.resumed_stage26?2u:0u)|(record.awarded_base?4u:0u)));
        if(record.penalties) {
            const auto& pk=*record.penalties;
            for(const auto goal:pk.regulation_goals)byte(output,goal);for(const auto goal:pk.goals610)byte(output,goal);
            byte(output,pk.counter616);byte(output,pk.pair617);byte(output,pk.first_side619);
        }
        if(record.resumed_stage26)byte(output,*record.resumed_stage26);
        if(record.awarded_base)special_word(output,*record.awarded_base);
        byte(output,static_cast<std::uint8_t>(record.changed_types.size()));for(const auto type:record.changed_types)byte(output,type);
    }
}
}

static PhaseSessionState load_phase_session_encoded(std::istream& input,bool deferred=false,bool envelope_choices=false,bool special_envelope=false,bool explicit_choices=false,bool penalty_envelope=false,const ClassicMatchLifecycleContext* lifecycle=nullptr,const ClassicCampaignSessionContext* campaign=nullptr,std::optional<std::uint8_t> physical_distance={},bool history_envelope=false) {
    for (std::size_t i = 0; i < sizeof(magic) - 1; ++i)
        if (byte(input) != static_cast<std::uint8_t>(magic[i]))
            throw std::invalid_argument("Unsupported phase session format/version");
    const auto version = byte(input);
    if(version==162) {
        // Current physical ball history is an outer owner. Its old-format
        // payload retains all existing lifecycle/campaign/history envelopes.
        if(deferred || envelope_choices || special_envelope || explicit_choices ||
           penalty_envelope || lifecycle || campaign || physical_distance || history_envelope)
            throw std::invalid_argument("Physical ball history must be the outermost session envelope");
        const auto distance=byte(input);
        std::uint32_t length=0;for(unsigned i=0;i<4;++i)length|=std::uint32_t(byte(input))<<(8u*i);
        if(!length || length>1024u*1024u)
            throw std::invalid_argument("Invalid physical ball-history payload length");
        std::string encoded(length,'\0');input.read(encoded.data(),static_cast<std::streamsize>(encoded.size()));
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))
            throw std::invalid_argument("Truncated physical ball-history payload");
        if(encoded.size()<=sizeof(magic)-1 ||
           encoded.compare(0,sizeof(magic)-1,magic)!=0 ||
           static_cast<std::uint8_t>(encoded[sizeof(magic)-1])==162)
            throw std::invalid_argument("Invalid or nested physical ball-history payload");
        // The outer physical owner must be available when the nested operation
        // is validated, including stages that have already consumed this byte.
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,false,false,false,false,nullptr,nullptr,distance);
        if(state.physical_ball_distance62b!=distance)
            throw std::invalid_argument("Physical ball history disagrees with its outer owner");
        if(input.peek()!=std::char_traits<char>::eof() || input.bad())
            throw std::invalid_argument("Trailing or unreadable physical ball-history data");
        validate_phase_session(state);return state;
    }
    if(version==160) {
        // Choice history is independent of a special-move or PK operation.
        // Its owning lifecycle prefix has already been decoded before here.
        if(!lifecycle || deferred || special_envelope || penalty_envelope || envelope_choices || explicit_choices || history_envelope)
            throw std::invalid_argument("Invalid or nested physical choice-history envelope");
        const auto history=byte(input);
        if(history<1 || history>3)throw std::invalid_argument("Invalid physical choice-history presence flag");
        std::uint32_t length=0;for(unsigned i=0;i<4;++i)length|=std::uint32_t(byte(input))<<(8u*i);
        if(!length || length>1024u*1024u)throw std::invalid_argument("Invalid physical choice-history length");
        std::string encoded(length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))
            throw std::invalid_argument("Truncated physical choice-history payload");
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,(history&1u)!=0,false,true,false,lifecycle,campaign,physical_distance,true);
        if(bool(state.human_defense_choices)!=bool(history&1u))
            throw std::invalid_argument("Physical choice-history payload disagrees with its owner");
        if(history&2u) {
            if(state.keeper_menu_action)
                throw std::invalid_argument("Physical keeper history has duplicate owners");
            state.keeper_menu_action=byte(input);
        } else if(state.special_move_context || state.original_penalty)
            throw std::invalid_argument("Physical defender history has an unrelated envelope owner");
        if(input.peek()!=std::char_traits<char>::eof() || input.bad())
            throw std::invalid_argument("Trailing or unreadable physical choice-history data");
        validate_phase_session(state);return state;
    }
    if(version==159) {
        if(campaign || lifecycle || deferred || special_envelope || penalty_envelope || envelope_choices || explicit_choices || history_envelope)
            throw std::invalid_argument("Nested campaign envelopes are not supported");
        const auto length=[&]() {
            std::uint32_t value=0;for(unsigned i=0;i<4;++i)value|=std::uint32_t(byte(input))<<(8u*i);return value;
        };
        const auto context_length=length();
        if(!context_length || context_length>4096)throw std::invalid_argument("Invalid campaign context length");
        std::string context_bytes(context_length,'\0');input.read(context_bytes.data(),context_bytes.size());
        if(input.gcount()!=static_cast<std::streamsize>(context_bytes.size()))throw std::invalid_argument("Truncated campaign context");
        std::istringstream context_input(context_bytes,std::ios::binary);const auto context=read_campaign_context(context_input);
        if(context_input.peek()!=std::char_traits<char>::eof() || context_input.bad())
            throw std::invalid_argument("Trailing or unreadable campaign context");
        const auto base_length=length();
        if(!base_length || base_length>1024u*1024u)throw std::invalid_argument("Invalid campaign base length");
        std::string encoded(base_length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))throw std::invalid_argument("Truncated campaign base");
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,false,false,false,false,nullptr,&context,physical_distance);
        if(input.peek()!=std::char_traits<char>::eof() || input.bad())throw std::invalid_argument("Trailing or unreadable campaign session");
        validate_phase_session(state);return state;
    }
    if(version==158) {
        if(lifecycle || deferred || special_envelope || penalty_envelope || history_envelope)
            throw std::invalid_argument("Nested lifecycle envelopes are not supported");
        const auto length=[&]() {
            std::uint32_t value=0;for(unsigned i=0;i<4;++i)value|=std::uint32_t(byte(input))<<(8u*i);return value;
        };
        const auto context_length=length();
        if(!context_length || context_length>4096)throw std::invalid_argument("Invalid lifecycle context length");
        std::string context_bytes(context_length,'\0');input.read(context_bytes.data(),context_bytes.size());
        if(input.gcount()!=static_cast<std::streamsize>(context_bytes.size()))throw std::invalid_argument("Truncated lifecycle context");
        std::istringstream context_input(context_bytes,std::ios::binary);const auto context=read_lifecycle_context(context_input);
        if(context_input.peek()!=std::char_traits<char>::eof() || context_input.bad())
            throw std::invalid_argument("Trailing or unreadable lifecycle context");
        const auto base_length=length();
        if(!base_length || base_length>1024u*1024u)throw std::invalid_argument("Invalid lifecycle base length");
        std::string encoded(base_length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))throw std::invalid_argument("Truncated lifecycle base");
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,false,false,false,false,&context,campaign,physical_distance);
        if(input.peek()!=std::char_traits<char>::eof() || input.bad())throw std::invalid_argument("Trailing or unreadable lifecycle session");
        validate_phase_session(state);return state;
    }
    if(version==157) {
        if(deferred || special_envelope || penalty_envelope || history_envelope)
            throw std::invalid_argument("Nested original penalty envelopes are not supported");
        const auto choices=byte(input);
        if(choices>1)throw std::invalid_argument("Invalid original penalty history presence flag");
        std::uint32_t length=0;for(unsigned i=0;i<4;++i)length|=std::uint32_t(byte(input))<<(8u*i);
        if(!length || length>1024u*1024u)throw std::invalid_argument("Invalid original penalty envelope length");
        std::string encoded(length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))
            throw std::invalid_argument("Truncated original penalty session envelope");
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,choices!=0,false,true,true,lifecycle,campaign,physical_distance);
        if(bool(state.human_defense_choices)!=(choices!=0))
            throw std::invalid_argument("Original penalty history disagrees with its payload");
        state.original_penalty=read_penalty_context(input);
        if(input.peek()!=std::char_traits<char>::eof())throw std::invalid_argument("Trailing original penalty session data");
        if(input.bad())throw std::invalid_argument("Unable to read original penalty session");
        validate_phase_session(state);return state;
    }
    if(version==155 || version==156 || version==161) {
        if(deferred || special_envelope)throw std::invalid_argument("Nested special session envelopes are not supported");
        const bool has_explicit_choices=version!=155;
        const auto choices=has_explicit_choices?byte(input):std::uint8_t{0};
        if(choices>1)throw std::invalid_argument("Invalid special envelope choice flag");
        std::uint32_t length=0;for(unsigned i=0;i<4;++i)length|=std::uint32_t(byte(input))<<(8u*i);
        if(!length || length>1024u*1024u)throw std::invalid_argument("Invalid special session envelope length");
        std::string encoded(length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))throw std::invalid_argument("Truncated special session envelope");
        std::istringstream base(encoded,std::ios::binary);
        auto state=load_phase_session_encoded(base,false,choices!=0,true,has_explicit_choices,penalty_envelope,lifecycle,campaign,physical_distance,history_envelope);
        if(has_explicit_choices && bool(state.human_defense_choices)!=(choices!=0))
            throw std::invalid_argument("Special envelope choices disagree with its payload");
        state.special_move_context=read_special_context(input,version==161);
        if(input.peek()!=std::char_traits<char>::eof())throw std::invalid_argument("Trailing special session data");
        if(input.bad())throw std::invalid_argument("Unable to read special session");
        if(!penalty_envelope && !history_envelope)validate_phase_session(state);return state;
    }
    if(version==152 || version==153 || version==154) {
        if(deferred)throw std::invalid_argument("Nested restart session envelopes are not supported");
        const auto choices=byte(input);if(choices>1)throw std::invalid_argument("Invalid restart envelope choice flag");
        std::uint32_t length=0;for(unsigned i=0;i<4;++i)length|=std::uint32_t(byte(input))<<(8u*i);
        if(!length || length>1024u*1024u)throw std::invalid_argument("Invalid restart envelope length");
        std::string encoded(length,'\0');input.read(encoded.data(),encoded.size());
        if(input.gcount()!=static_cast<std::streamsize>(encoded.size()))throw std::invalid_argument("Truncated restart envelope");
        std::istringstream base(encoded,std::ios::binary);auto state=load_phase_session_encoded(base,true,choices!=0,special_envelope,explicit_choices,penalty_envelope,lifecycle,campaign,physical_distance,history_envelope);
        if(bool(state.human_defense_choices)!=(choices!=0))throw std::invalid_argument("Restart envelope choices disagree with its payload");
        const auto caller=byte(input);unsigned flags=byte(input);
        if(version>=153)flags|=unsigned(byte(input))<<8u;
        if(caller>static_cast<unsigned>(BoundaryRestartCaller::scored_goal) ||
           (flags&~(version==154?1023u:version==153?511u:127u)) || ((flags&32u) && !(flags&8u)))
            throw std::invalid_argument("Invalid restart caller or physical-byte presence flags");
        if(version==154 && !(flags&512u))throw std::invalid_argument("Scored restart envelope requires its actual goal caller");
        BoundaryRestartContext context{};context.caller=static_cast<BoundaryRestartCaller>(caller);
        if(flags&1u)context.cursor624=byte(input);if(flags&2u)context.raw626=byte(input);if(flags&4u)context.depth627=byte(input);
        if(flags&8u) {context.target_candidates=BoundaryRestartTargetCandidates{};
            context.target_candidates->count=byte(input);for(auto& id:context.target_candidates->ids)id=byte(input);}
        if(flags&32u)context.target_candidates->known_mask=byte(input);
        if(flags&16u)context.recipient5fc=byte(input);
        if(flags&64u)context.saved_variant44e=byte(input);
        if(flags&128u)context.foul_formation=byte(input);
        if(flags&256u)context.retained_distance62b=byte(input);
        context.scored_goal=(flags&512u)!=0;
        state.boundary_restart=context;
        if(input.peek()!=std::char_traits<char>::eof())throw std::invalid_argument("Trailing restart session data");
        if(input.bad())throw std::invalid_argument("Unable to read restart session");
        if(!special_envelope && !penalty_envelope && !history_envelope)validate_phase_session(state);return state;
    }
    if ((version < '1' || version > '9') && (version < 'A' || version > 'Z') && (version<'a' || version>'z') && version!=128 && version!=129 && version!=130 && version!=131 && version!=132 && version!=133 && version!=134 && version!=135 && version!=136 && version!=137 && version!=138 && version!=139 && version!=140 && version!=141 && version!=142 && version!=143 && version!=144 && version!=145 && version!=146 && version!=147 && version!=148 && version!=149 && version!=150 && version!=151)
        throw std::invalid_argument("Unsupported phase session format/version");
    std::array<char, 239> field_bytes{};
    input.read(field_bytes.data(), field_bytes.size());
    if (input.gcount() != static_cast<std::streamsize>(field_bytes.size()))
        throw std::invalid_argument("Truncated phase session field section");
    std::istringstream field_input(std::string(field_bytes.data(), field_bytes.size()), std::ios::in | std::ios::binary);
    PhaseSessionState state{};
    state.physical_ball_distance62b=physical_distance;
    if(lifecycle)state.lifecycle=*lifecycle;
    if(campaign)state.campaign=*campaign;
    state.current.field = load_field_state(field_input);
    const auto low = byte(input);
    state.current.clock.remaining = static_cast<std::uint16_t>(unsigned(low) | (unsigned(byte(input)) << 8));
    state.current.clock.extra_time = byte(input); state.current.clock.flags = byte(input);
    state.current.clock.script_flags = byte(input); state.current.clock.ball_mode = byte(input);
    state.current.shared_recovery_flags = byte(input); state.current.shared_recovery_timer = byte(input);
    const auto phase_low=byte(input);
    const auto phase_high=version==143 || version==144 || version==145 || version==146 || version==147 || version==148 || version==149 || version==150 || version==151 ? byte(input) : 0;
    state.phase = static_cast<FieldSessionPhase>(unsigned(phase_low) | (unsigned(phase_high)<<8));
    if((version==143 || version==144 || version==145 || version==146 || version==147 || version==148 || version==149 || version==150 || version==151) && static_cast<unsigned>(state.phase)<256 &&
       !(version==145 && lifecycle && envelope_choices && (explicit_choices || deferred)))
        throw std::invalid_argument("Extended session version requires a two-byte phase");
    if((version==144)!=(state.phase==FieldSessionPhase::sampled_player14_pass_target || state.phase==FieldSessionPhase::direct_keeper_outlet_target || state.phase==FieldSessionPhase::direct_keeper_outlet_flight || state.phase==FieldSessionPhase::direct_keeper_outlet_received || state.phase==FieldSessionPhase::direct_keeper_outlet_control_entry))
        throw std::invalid_argument("Extended pass target requires session version144");
    // Restart envelopes validate the owning caller after reading their payload.
    // Its actual goal-foul keeper choice uses the existing byte layout at145.
    if((version==145)!=((static_cast<unsigned>(state.phase)>=269 && static_cast<unsigned>(state.phase)<=275) ||
       (static_cast<unsigned>(state.phase)>=296 && static_cast<unsigned>(state.phase)<=302)) && !((deferred || penalty_envelope || lifecycle) && version==145))
        throw std::invalid_argument("Extended goalkeeper choice requires session version145");
    if((version==146)!=((static_cast<unsigned>(state.phase)>=276 && static_cast<unsigned>(state.phase)<=284) ||
       (static_cast<unsigned>(state.phase)>=310 && static_cast<unsigned>(state.phase)<=325) || (state.phase==FieldSessionPhase::ordinary_human_pass_target && version!=148)))
        throw std::invalid_argument("Extended human pass cursor requires session version146");
    if((version==147)!=(static_cast<unsigned>(state.phase)==326))throw std::invalid_argument("Player7 target requires session version147");
    if(version==148 && state.phase!=FieldSessionPhase::ordinary_human_pass_target)
        throw std::invalid_argument("Ordinary pass candidates require the target phase");
    if((version==149)!=(state.phase==FieldSessionPhase::ordinary_human_pass_confirmed))
        throw std::invalid_argument("Confirmed ordinary pass requires session version149");
    if((version==150)!=((state.phase==FieldSessionPhase::pass_contact_added_time && version==150) || state.phase==FieldSessionPhase::ordinary_pass_defense_selection || state.phase==FieldSessionPhase::ordinary_pass_defenses_recorded || state.phase==FieldSessionPhase::ordinary_pass_prepared || state.phase==FieldSessionPhase::ordinary_pass_defender_prepared || state.phase==FieldSessionPhase::ordinary_pass_defender_compared || state.phase==FieldSessionPhase::ordinary_pass_first_contact_clock || state.phase==FieldSessionPhase::ordinary_pass_next_defender_prepared || state.phase==FieldSessionPhase::ordinary_pass_next_defender_compared || state.phase==FieldSessionPhase::ordinary_pass_next_contact_clock || state.phase==FieldSessionPhase::ordinary_pass_dispatch_clock || state.phase==FieldSessionPhase::ordinary_pass_field_moved))
        throw std::invalid_argument("Ordinary pass defense choices require session version150");
    if ((version==151)!=(state.phase==FieldSessionPhase::ordinary_pass_flight_target) &&
        !(lifecycle && state.phase==FieldSessionPhase::ordinary_pass_flight_target && (version==143 || version==145)))
        throw std::invalid_argument("Ordinary pass target requires version151");
    if(version<133 && (static_cast<unsigned>(state.phase)==188 || static_cast<unsigned>(state.phase)==189))throw std::invalid_argument("Prepared sampled loose defender requires session version67");
    if((version==139)!=(static_cast<unsigned>(state.phase)==220 || static_cast<unsigned>(state.phase)==221 || static_cast<unsigned>(state.phase)==222 || static_cast<unsigned>(state.phase)==223 || static_cast<unsigned>(state.phase)==224 || static_cast<unsigned>(state.phase)==225 || static_cast<unsigned>(state.phase)==226) && !(deferred && version==139) && !(lifecycle && version==139))
        throw std::invalid_argument("Keeper menu selection requires session version73");
    if((version==138)!=(static_cast<unsigned>(state.phase)==200))
        throw std::invalid_argument("Sampled field pass target requires session version72");
    if((version==140)!=(static_cast<unsigned>(state.phase)==229 || static_cast<unsigned>(state.phase)==235))throw std::invalid_argument("Mixed pass target requires session version74");
    if((version==141)!=((static_cast<unsigned>(state.phase)==111 || static_cast<unsigned>(state.phase)==112) || (static_cast<unsigned>(state.phase)>=244 && static_cast<unsigned>(state.phase)<=255)))throw std::invalid_argument("Human pass cursor requires session version75");
    if(version==142 && state.phase!=FieldSessionPhase::attack_choice_pending && state.phase!=FieldSessionPhase::attack_prepared &&
       state.phase!=FieldSessionPhase::field_contact_pending && state.phase!=FieldSessionPhase::goal_celebration_pending &&
       !(state.phase>=FieldSessionPhase::shot_approach_ready && state.phase<=FieldSessionPhase::keeper_decided) &&
       !(deferred && envelope_choices) && !special_envelope && !lifecycle)
        throw std::invalid_argument("Five human defender choices require their supported phases");
    if(version<137 && static_cast<unsigned>(state.phase)==186)
        throw std::invalid_argument("Prepared area restart pass requires session version71");
    if(version<136 && ((static_cast<unsigned>(state.phase)>=181 && static_cast<unsigned>(state.phase)<=186) || static_cast<unsigned>(state.phase)==192 || static_cast<unsigned>(state.phase)==193))
        throw std::invalid_argument("Prepared area restart power requires session version70");
    if(version<135 && ((static_cast<unsigned>(state.phase)>=179 && static_cast<unsigned>(state.phase)<=186) || static_cast<unsigned>(state.phase)==192 || static_cast<unsigned>(state.phase)==193))
        throw std::invalid_argument("Captured area restart choice requires session version69");
    if(version<134 && ((static_cast<unsigned>(state.phase)>=160 && static_cast<unsigned>(state.phase)<=187) || static_cast<unsigned>(state.phase)==190 || static_cast<unsigned>(state.phase)==191 || static_cast<unsigned>(state.phase)==192 || static_cast<unsigned>(state.phase)==193))
        throw std::invalid_argument("Area action4 field entry requires session version68");
    if(version<133 && (static_cast<unsigned>(state.phase)>=150 && static_cast<unsigned>(state.phase)<=159))
        throw std::invalid_argument("Shot pass defenders require session version67");
    if(version<131 && static_cast<unsigned>(state.phase)>95)
        throw std::invalid_argument("Area flight requires session version65");
    if(version<130 && (state.phase==FieldSessionPhase::keeper_interaction || state.phase==FieldSessionPhase::story_transition) && state.current.field.selected_defenders)
        throw std::invalid_argument("Selected recovery continuation requires session version64");
    if(version<130 && static_cast<unsigned>(state.phase)>92)
        throw std::invalid_argument("Final area result handoffs require session version64");
    if(version<129 && static_cast<unsigned>(state.phase)>89)
        throw std::invalid_argument("Area prefix clock requires session version63");
    if(version<128 && static_cast<unsigned>(state.phase)>85)
        throw std::invalid_argument("Area defender sequence requires session version62");
    if(version<'z' && static_cast<unsigned>(state.phase)>82)
        throw std::invalid_argument("Area contact clock requires session version61");
    if(version<'y' && static_cast<unsigned>(state.phase)>81)
        throw std::invalid_argument("Area contact requires session version60");
    if(version<'x' && static_cast<unsigned>(state.phase)>80)
        throw std::invalid_argument("Area defender announcements require session version59");
    if(version<'w' && static_cast<unsigned>(state.phase)>79)
        throw std::invalid_argument("Area defense entry requires session version58");
    if(version<'v' && static_cast<unsigned>(state.phase)>78)
        throw std::invalid_argument("Prepared area attack requires session version57");
    if(version<'u' && static_cast<unsigned>(state.phase)>77)
        throw std::invalid_argument("Area AI choice requires session version56");
    if(version<'t' && static_cast<unsigned>(state.phase)>76)
        throw std::invalid_argument("Special redraw requires session version55");
    if(version<'s' && static_cast<unsigned>(state.phase)>75)
        throw std::invalid_argument("Special inspection requires session version54");
    if(version<'r' && static_cast<unsigned>(state.phase)>73)
        throw std::invalid_argument("Special chooser polling requires session version53");
    if(version<'q' && static_cast<unsigned>(state.phase)>72)
        throw std::invalid_argument("Special chooser requires session version52");
    if(version<'p' && static_cast<unsigned>(state.phase)>71)
        throw std::invalid_argument("Completed defensive choices require session version51");
    if(version<'o' && static_cast<unsigned>(state.phase)>69)
        throw std::invalid_argument("Defensive polling requires session version50");
    if(version<'n' && static_cast<unsigned>(state.phase)>68)
        throw std::invalid_argument("Defensive prompt requires session version49");
    if(version<'m' && static_cast<unsigned>(state.phase)>66)
        throw std::invalid_argument("Area defense initialization requires session version48");
    if(version<'k' && static_cast<unsigned>(state.phase)>65)
        throw std::invalid_argument("Keeper-area defensive entry requires session version46");
    if(version<'j' && static_cast<unsigned>(state.phase)>64)
        throw std::invalid_argument("Keeper-area setup requires session version45");
    if (version < '8' && static_cast<unsigned>(state.phase) > 20)
        throw std::invalid_argument("New shot phase requires session version8");
    if (version < '9' && static_cast<unsigned>(state.phase) > 22)
        throw std::invalid_argument("Staged shot phase requires session version9");
    if (version < 'A' && static_cast<unsigned>(state.phase) > 27)
        throw std::invalid_argument("Selected handoff phase requires session version10");
    if (version < 'B' && static_cast<unsigned>(state.phase) > 30)
        throw std::invalid_argument("Selected recovery phase requires session version11");
    if (version < 'C' && static_cast<unsigned>(state.phase) > 32)
        throw std::invalid_argument("Clearance flight phase requires session version12");
    if (version < 'D' && static_cast<unsigned>(state.phase) > 33)
        throw std::invalid_argument("Clearance race phase requires session version13");
    if (version < 'E' && static_cast<unsigned>(state.phase) > 35)
        throw std::invalid_argument("Clearance handoff requires session version14");
    if (version < 'F' && static_cast<unsigned>(state.phase) > 37)
        throw std::invalid_argument("Selected restart route requires session version15");
    if (version < 'G' && static_cast<unsigned>(state.phase) > 39)
        throw std::invalid_argument("Restart options require session version16");
    if (version < 'H' && static_cast<unsigned>(state.phase) > 42)
        throw std::invalid_argument("Nonterminal dispatch requires session version17");
    if (version < 'I' && static_cast<unsigned>(state.phase) > 43)
        throw std::invalid_argument("Attack clock requires session version18");
    if (version < 'J' && static_cast<unsigned>(state.phase) > 45)
        throw std::invalid_argument("Shot flight setup requires session version19");
    if (version < 'K' && static_cast<unsigned>(state.phase) > 46)
        throw std::invalid_argument("Numeric ball flight requires session version20");
    if (version < 'U' && static_cast<unsigned>(state.phase) > 63)
        throw std::invalid_argument("Kickoff handoff requires session version30");
    if (version < 'T' && static_cast<unsigned>(state.phase) > 62)
        throw std::invalid_argument("Kickoff ball requires session version29");
    if (version < 'S' && static_cast<unsigned>(state.phase) > 61)
        throw std::invalid_argument("Kickoff receiver requires session version28");
    if (version < 'R' && static_cast<unsigned>(state.phase) > 60)
        throw std::invalid_argument("Kickoff formation requires session version27");
    if (version < 'Q' && static_cast<unsigned>(state.phase) > 59)
        throw std::invalid_argument("Post-goal kickoff requires session version26");
    if (version < 'P' && static_cast<unsigned>(state.phase) > 58)
        throw std::invalid_argument("Scored goal requires session version25");
    if (version < 'O' && static_cast<unsigned>(state.phase) > 56)
        throw std::invalid_argument("Keeper save handoff requires session version24");
    if (version < 'N' && static_cast<unsigned>(state.phase) > 55)
        throw std::invalid_argument("Keeper comparison requires session version23");
    if (version < 'M' && static_cast<unsigned>(state.phase) > 52)
        throw std::invalid_argument("Keeper entry requires session version22");
    if (version < 'L' && static_cast<unsigned>(state.phase) > 50)
        throw std::invalid_argument("Flight return requires session version21");
    const auto pending = byte(input);
    const PendingTerminalContact contact{byte(input), byte(input), byte(input), byte(input)};
    if (pending > 1) throw std::invalid_argument("Unsupported pending-contact flag");
    if (pending) state.pending = contact;
    else if (contact.result_code || contact.defender_id || contact.defense_action || contact.defense_subtype)
        throw std::invalid_argument("Nonzero unused pending-contact data");
    if (version >= '2') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported experience presence flag");
        ExperienceState experience{};
        experience.campaign = byte(input); experience.opponent_stage = byte(input);
        bool unused = experience.campaign || experience.opponent_stage;
        for (auto& total : experience.totals) {
            const auto lo = byte(input);
            total = static_cast<std::uint16_t>(unsigned(lo) | (unsigned(byte(input)) << 8));
            unused = unused || total != 0;
        }
        if (present) state.experience = experience;
        else if (unused) throw std::invalid_argument("Nonzero unused experience data");
    }
    if (version >= '3') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported recovery presence flag");
        const RecoveryContext recovery{byte(input), byte(input), byte(input), byte(input), byte(input), byte(input)};
        if (present) state.recovery = recovery;
        else if (recovery.opposing_player || recovery.attack_subtype || recovery.special_owner_flags ||
                 recovery.ball_variant || recovery.game_mode || recovery.x_jitter_control)
            throw std::invalid_argument("Nonzero unused recovery data");
    }
    if (version >= '4') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported control presence flag");
        ControlContext control{};
        control.decision_timer = byte(input); control.facing = byte(input);
        control.controlled_player = byte(input); control.last_carrier_cell = byte(input);
        const auto ctrl_low = byte(input);
        control.travel_accumulator = static_cast<std::uint16_t>(unsigned(ctrl_low) | (unsigned(byte(input)) << 8));
        control.display_parameter = byte(input);
        if (version >= '5') control.motion_requested = byte(input);
        if (present) state.control = control;
        else if (control.decision_timer || control.facing || control.controlled_player ||
                 control.last_carrier_cell || control.travel_accumulator || control.display_parameter || control.motion_requested)
            throw std::invalid_argument("Nonzero unused control data");
    }
    if (version >= '6') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported scheduling presence flag");
        SchedulingContext schedule{};
        schedule.field_cycle = byte(input); schedule.energy_cycle = byte(input); schedule.special_flags = byte(input);
        for (auto& id : schedule.selected_ids) id = byte(input);
        if (present) state.scheduling = schedule;
        else if (schedule.field_cycle || schedule.energy_cycle || schedule.special_flags ||
                 std::any_of(schedule.selected_ids.begin(), schedule.selected_ids.end(), [](auto id) { return id != 0; }))
            throw std::invalid_argument("Nonzero unused scheduling data");
    }
    if (version >= '7') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported action-context presence flag");
        ActionContext action{};
        action.action = byte(input); action.menu_route = byte(input); action.cursor = byte(input);
        action.flash_counter = byte(input); action.auxiliary = byte(input);
        action.move_effect = byte(input); action.move_flags = byte(input);
        const auto power_low = byte(input);
        action.power = static_cast<std::uint16_t>(unsigned(power_low) | (unsigned(byte(input)) << 8));
        if (present) state.action = action;
        else if (action.action || action.menu_route || action.cursor || action.flash_counter ||
                 action.auxiliary || action.move_effect || action.move_flags || action.power)
            throw std::invalid_argument("Nonzero unused action data");
    }
    if (version >= '9') {
        const auto present = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported shot progress presence flag");
        const ShotContactProgress progress{byte(input),byte(input),byte(input),byte(input),byte(input)};
        if (present) state.shot_progress = progress;
        else if (progress.cursor || progress.result_code || progress.defender_id ||
                 progress.defense_action || progress.defense_subtype)
            throw std::invalid_argument("Nonzero unused shot progress");
    }
    if (version >= 'C') {
        const auto present = byte(input), distance = byte(input);
        if (present > 1) throw std::invalid_argument("Unsupported clearance presence flag");
        if (present) state.clearance_flight = ClearanceFlightContext{distance};
        else if (distance) throw std::invalid_argument("Nonzero unused clearance context");
    }
    if (version >= 'D') {
        const auto present=byte(input);
        if(present>1) throw std::invalid_argument("Unsupported race presence flag");
        const ClearanceRaceContext race{byte(input),byte(input),byte(input)};
        if(present) state.clearance_race=race;
        else if(race.remaining || race.active_candidate || race.opposing_candidate)
            throw std::invalid_argument("Nonzero unused race context");
    }
    if (version >= 'G') {
        const auto present = byte(input), goal = byte(input), cursor = byte(input);
        if (present > 1 || goal > 1) throw std::invalid_argument("Invalid restart options flags");
        if (present) state.restart_options = RestartOptionsContext{goal != 0,cursor};
        else if (goal || cursor) throw std::invalid_argument("Nonzero unused restart options");
    }
    if (version >= 'J') {
        const auto present=byte(input), distance=byte(input), destination=byte(input), counter=byte(input), loose=byte(input);
        if(present>1 || loose>1) throw std::invalid_argument("Unsupported flight setup flags");
        if(present) state.shot_flight=ShotFlightContext{distance,destination,counter,loose!=0};
        else if(distance || destination || counter || loose) throw std::invalid_argument("Nonzero unused shot flight context");
    }
    if(version >= 'K') {
        const auto present=byte(input);if(present>1)throw std::invalid_argument("Invalid trajectory presence");
        std::array<std::uint16_t,4> words{};
        for(auto& word:words){const auto word_low=byte(input);word=static_cast<std::uint16_t>(word_low|(unsigned(byte(input))<<8));}
        const auto direction=byte(input),flags=byte(input);
        if(present)state.ball_trajectory=BallTrajectoryContext{words[0],words[1],words[2],words[3],direction,flags};
        else if(words[0] || words[1] || words[2] || words[3] || direction || flags)
            throw std::invalid_argument("Nonzero unused trajectory context");
    }
    if(version >= 'M') {
        const auto present=byte(input),cursor=byte(input),result=byte(input);
        if(present>1)throw std::invalid_argument("Invalid keeper decision presence");
        if(present)state.keeper_decision=KeeperDecisionContext{cursor,result};
        else if(cursor || result)throw std::invalid_argument("Nonzero unused keeper decision");
    }
    if(version >= 'N') {
        const auto action=byte(input),subtype=byte(input),effect=byte(input);
        if(state.keeper_decision) {
            state.keeper_decision->defense_action=action;state.keeper_decision->defense_subtype=subtype;
            state.keeper_decision->effect=effect;
        } else if(action || subtype || effect)throw std::invalid_argument("Nonzero unused keeper move");
    }
    if(version >= 'P') {
        const auto present=byte(input),left=byte(input),right=byte(input),kickoff=byte(input);
        if(present>1)throw std::invalid_argument("Invalid score presence");
        if(present)state.score=MatchScoreContext{left,right,kickoff};
        else if(left || right || kickoff)throw std::invalid_argument("Nonzero unused score context");
    }
    if(version >= 'R') {
        const auto present=byte(input),left=byte(input),right=byte(input);
        if(present>1)throw std::invalid_argument("Invalid kickoff formation presence");
        if(present)state.kickoff_formation=KickoffFormationContext{{left,right}};
        else if(left || right)throw std::invalid_argument("Nonzero unused kickoff formation");
    }
    if(version >= 'S') {
        const auto present=byte(input),receiver=byte(input);
        if(present>1)throw std::invalid_argument("Invalid kickoff receiver presence");
        if(present)state.kickoff_receiver=receiver;
        else if(receiver)throw std::invalid_argument("Nonzero unused kickoff receiver");
    }
    if(version >= 'j') {
        const auto present=byte(input),counter=byte(input);
        if(present>1)throw std::invalid_argument("Invalid keeper-area presence");
        if(present)state.keeper_area=KeeperAreaContext{counter};
        else if(counter)throw std::invalid_argument("Nonzero unused keeper-area counter");
    }
    if(version >= 'm') {
        const auto present=byte(input);if(present>1)throw std::invalid_argument("Invalid area-defense presence");
        KeeperAreaDefenseContext defense{};
        for(auto& action:defense.actions)action=byte(input);
        for(auto& subtype:defense.subtypes)subtype=byte(input);
        defense.blink=byte(input);
        if(present)state.area_defense=defense;
        else if(defense.blink || std::any_of(defense.actions.begin(),defense.actions.end(),[](auto v){return v!=0;}) ||
                std::any_of(defense.subtypes.begin(),defense.subtypes.end(),[](auto v){return v!=0;}))
            throw std::invalid_argument("Nonzero unused area-defense data");
    }
    if(version >= 'o') {
        const auto pressed=byte(input);
        if(state.area_defense)state.area_defense->pressed=pressed;
        else if(pressed)throw std::invalid_argument("Nonzero unused defensive pressed input");
    }
    if(version >= 'q') {
        const auto present=byte(input),option=byte(input);
        if(present>1 || (!present && option))throw std::invalid_argument("Invalid special-option context");
        if(present)state.area_special_option=option;
    }
    if(version >= 'r') {state.area_special_cursor=byte(input);state.area_special_pressed=byte(input);}
    if(version >= 's') {
        const auto present=byte(input),status=byte(input),subtype=byte(input),sd_low=byte(input),sd_high=byte(input),effect=byte(input);
        if(present>1 || (!present && (status || subtype || sd_low || sd_high || effect)))
            throw std::invalid_argument("Invalid special decision context");
        if(present)state.area_special_decision=PhaseSessionState::SpecialDecision{status,subtype,static_cast<std::uint16_t>(unsigned(sd_low)|(unsigned(sd_high)<<8)),effect};
    }
    if(version>='u') {
        const auto present=byte(input),recipient=byte(input),cell=byte(input);
        if(present>1 || (!present && (recipient || cell)))throw std::invalid_argument("Invalid area AI target");
        if(present)state.area_ai_target=PhaseSessionState::AreaAiTarget{recipient,cell};
    }
    if(version>='v') {
        const auto cost_low=byte(input),cost_high=byte(input);const auto cost=static_cast<std::uint16_t>(unsigned(cost_low)|(unsigned(cost_high)<<8));
        if(state.area_ai_target)state.area_ai_target->cost=cost;
        else if(cost)throw std::invalid_argument("Unused area attack cost");
    }
    if(version>='y') {
        const auto present=byte(input);AreaContactContext c;
        c.cursor=byte(input);c.defense_action=byte(input);c.defense_subtype=byte(input);c.effect=byte(input);
        const auto power_low=byte(input),power_high=byte(input),cost_low=byte(input),cost_high=byte(input);
        c.defender_power=static_cast<std::uint16_t>(unsigned(power_low)|(unsigned(power_high)<<8));
        c.cost=static_cast<std::uint16_t>(unsigned(cost_low)|(unsigned(cost_high)<<8));
        c.strength=byte(input);c.loss=byte(input);c.score=byte(input);c.result=byte(input);
        const auto weakened=byte(input);c.weakened=bool(weakened);
        if(present>1 || weakened>1 || (!present && (c.cursor || c.defense_action || c.defense_subtype || c.effect ||
           c.defender_power || c.cost || c.strength || c.loss || c.score || c.result || c.weakened)))
            throw std::invalid_argument("Invalid area contact encoding");
        if(present)state.area_contact=c;
    }
    if(version>=128)state.area_defender_cursor=byte(input);
    if(version>=130)state.area_sequence_result=byte(input);
    else if(state.phase==FieldSessionPhase::keeper_area_defenders_announced)
        state.area_sequence_result=0;
    else if((state.phase>=FieldSessionPhase::keeper_area_defender_compared &&
             state.phase<=FieldSessionPhase::keeper_area_contact_presented) ||
            state.phase==FieldSessionPhase::keeper_area_terminal_result) {
        if(!state.area_contact)throw std::invalid_argument("Legacy area result requires saved contact context");
        state.area_sequence_result=state.area_contact->result;
    }
    if(version>=132 && version!=138) {
        const auto saved=byte(input),pass_low=byte(input),pass_high=byte(input);
        if(version==132 || saved || (static_cast<unsigned>(state.phase)>=152 && static_cast<unsigned>(state.phase)<=156) || state.phase==FieldSessionPhase::shot_pass_added_time || state.phase==FieldSessionPhase::shot_pass_period_end)state.area_pass_contact=AreaPassContactContext{saved,static_cast<std::uint16_t>(unsigned(pass_low)|(unsigned(pass_high)<<8))};
        else if(pass_low || pass_high)throw std::invalid_argument("Invalid absent area pass context");
    }
    if(version>=133 && version!=138)state.saved_ball_flight_flag=byte(input);
    if(version>=135 && version!=138 && version!=139 && version!=140 && version!=141 && version!=142 && version!=143 && version!=144 && version!=145 && version!=146 && version!=147 && version!=148 && version!=149 && version!=150 && version!=151)state.area_action4_restart=AreaAction4RestartContext{byte(input),byte(input),byte(input)};
    if(version>=136 && version!=138 && version!=139 && version!=140 && version!=141 && version!=142 && version!=143 && version!=144 && version!=145 && version!=146 && version!=147 && version!=148 && version!=149 && version!=150 && version!=151) {
        const auto cost_low=byte(input),cost_high=byte(input),power_low=byte(input),power_high=byte(input);
        state.area_action4_restart_power=AreaAction4RestartPowerContext{static_cast<std::uint16_t>(unsigned(cost_low)|(unsigned(cost_high)<<8)),static_cast<std::uint16_t>(unsigned(power_low)|(unsigned(power_high)<<8))};
    }
    if(version>=137 && version!=138 && version!=139 && version!=140 && version!=141 && version!=142 && version!=143 && version!=144 && version!=145 && version!=146 && version!=147 && version!=148 && version!=149 && version!=150 && version!=151)state.area_action4_restart_pass_counter=byte(input);
    if(version==138 || version==140 || version==144 || version==147 || version==151 || (version==141 && state.phase==FieldSessionPhase::sampled_player3_empty_pass_destination))state.sampled_field_pass=SampledFieldPassContext{byte(input),byte(input),byte(input),byte(input)};
    if(version==139 || version==145)state.keeper_menu_action=byte(input);
    if(version==141 || version==146 || version==147 || version==148 || version==149 || version==150 || version==151) {state.human_pass_cursor=byte(input);state.human_pass_steps=byte(input);}
    if(version==148 || version==149 || version==150 || version==151) {
        const auto scanned = byte(input);
        if (scanned > 1) throw std::invalid_argument("Invalid ordinary pass candidate scan flag");
        OrdinaryPassCandidateContext context{};
        context.scanned = scanned != 0;
        context.candidates.count = byte(input);
        context.candidates.allied_count = byte(input);
        for (auto& id : context.candidates.ids) id = byte(input);
        state.ordinary_pass_candidates = context;
    }
    if(version==149 || version==150 || version==151) state.ordinary_pass_recipient = byte(input);
    if(version==150 || version==151) {
        OrdinaryPassDefenseContext defense{};
        defense.count = byte(input);
        for (auto& action : defense.actions) action = byte(input);
        for (auto& subtype : defense.subtypes) subtype = byte(input);
        state.ordinary_pass_defenses = defense;
    }
    if(version==142 || envelope_choices || (version==143 && !explicit_choices && is_field_encounter_session_phase(state.phase))) {
        HumanDefenseChoices choices{};
        for(auto& action:choices.actions)action=byte(input);
        for(auto& subtype:choices.subtypes)subtype=byte(input);
        state.human_defense_choices=choices;
    }
    if(version<'k' && state.phase==FieldSessionPhase::human_action_menu && state.keeper_area)
        throw std::invalid_argument("Keeper-area menu requires session version46");
    if(version<'l' && state.phase==FieldSessionPhase::attack_choice_pending && state.keeper_area)
        throw std::invalid_argument("Keeper-area confirmation requires session version47");
    if(version < 'V' && state.phase == FieldSessionPhase::control_ready && state.kickoff_formation)
        throw std::invalid_argument("Kickoff control setup requires session version31");
    if(version < 'W' && static_cast<unsigned>(state.phase)>=10 && static_cast<unsigned>(state.phase)<=12 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff control polling requires session version32");
    if(version < 'X' && (state.phase==FieldSessionPhase::field_round_pending || state.phase==FieldSessionPhase::field_contact_pending) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff field round requires session version33");
    if(version < 'Y' && state.phase==FieldSessionPhase::human_action_menu && state.kickoff_formation)
        throw std::invalid_argument("Kickoff action menu requires session version34");
    if(version < 'Z' && (state.phase==FieldSessionPhase::attack_choice_pending ||
       state.phase==FieldSessionPhase::attack_prepared) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff shot preparation requires session version35");
    const auto phase=static_cast<unsigned>(state.phase);
    if(version < 'a' && (phase==27 || phase==43 || phase==45 || phase==46) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff shot approach requires session version36");
    if(version < 'b' && phase>=47 && phase<=49 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff numeric flight requires session version37");
    if(version < 'c' && (phase==52 || phase==53) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff keeper entry requires session version38");
    if(version < 'd' && phase==56 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff keeper decision requires session version39");
    if(version < 'e' && phase==59 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff scored goal requires session version40");
    if(version < 'f' && phase==60 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff post-goal restart requires session version41");
    if(version < 'g' && (phase==2 || phase==57 || phase==58) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff keeper save requires session version42");
    if(version < 'h' && phase==6 && state.kickoff_formation)
        throw std::invalid_argument("Kickoff recovered owner requires session version43");
    if(version < 'i' && (phase==1 || phase==7) && state.kickoff_formation)
        throw std::invalid_argument("Kickoff recovery continuation requires session version44");
    if (input.peek() != std::char_traits<char>::eof())
        throw std::invalid_argument("Trailing phase session data");
    if (input.bad()) throw std::invalid_argument("Unable to read phase session");
    if(!deferred && !special_envelope && !penalty_envelope && !history_envelope)validate_phase_session(state);
    if(version<131 && state.phase==FieldSessionPhase::keeper_area_attack_continuation && state.area_defense)
        throw std::invalid_argument("Retained area choices require session version65");
    if(version<'t' && state.area_defense && std::any_of(state.area_defense->subtypes.begin(),state.area_defense->subtypes.end(),[](auto v){return v!=0;}))
        throw std::invalid_argument("Defensive subtype requires session version55");
    if(version<'p' && state.phase==FieldSessionPhase::keeper_area_defense_poll &&
       (!state.action || state.action->cursor==state.current.field.selected_defenders))
        throw std::invalid_argument("Full defensive poll requires session version51");
    return state;
}

static void write_phase_session_encoded(std::ostream& output, const PhaseSessionState& state) {
    output.write(magic, sizeof(magic) - 1);
    const bool extended=static_cast<unsigned>(state.phase)>=256 ||
        (state.lifecycle && state.human_defense_choices && state.keeper_menu_action);
    const bool action4_continuation=(static_cast<unsigned>(state.phase)>=160 && static_cast<unsigned>(state.phase)<=187) || static_cast<unsigned>(state.phase)==190 || static_cast<unsigned>(state.phase)==191 || static_cast<unsigned>(state.phase)==192 || static_cast<unsigned>(state.phase)==193;
    byte(output, extended ? (state.ordinary_pass_defenses ? (state.sampled_field_pass ? 151 : 150) : state.ordinary_pass_recipient ? 149 : state.ordinary_pass_candidates ? 148 : state.human_pass_cursor && state.sampled_field_pass ? 147 : state.human_pass_cursor ? 146 : state.keeper_menu_action ? 145 : state.sampled_field_pass ? 144 : 143) : state.boundary_restart && state.keeper_menu_action ? 139 : state.human_defense_choices ? 142 : state.human_pass_cursor ? 141 : state.keeper_menu_action ? 139 : (state.phase==FieldSessionPhase::sampled_mixed_result4_target || state.phase==FieldSessionPhase::sampled_player12_pass_target) ? 140 : state.sampled_field_pass ? 138 : state.area_action4_restart_pass_counter ? 137 : state.area_action4_restart_power ? 136 : state.area_action4_restart ? 135 : action4_continuation ? 134 : (state.saved_ball_flight_flag || state.phase==FieldSessionPhase::shot_pass_defenders_pending || state.phase==FieldSessionPhase::shot_pass_defender_announced || (state.phase==FieldSessionPhase::sampled_loose_shot_defender_prepared || state.phase==FieldSessionPhase::sampled_loose_shot_defender_compared)) ? 133 : state.area_pass_contact ? 132 : (static_cast<unsigned>(state.phase)>=96 || (state.phase==FieldSessionPhase::keeper_area_attack_continuation && state.area_defense)) ? 131 : 130);
    write_field_state(output, state.current.field);
    byte(output, static_cast<std::uint8_t>(state.current.clock.remaining));
    byte(output, static_cast<std::uint8_t>(state.current.clock.remaining >> 8));
    for (const auto value : {state.current.clock.extra_time, state.current.clock.flags,
         state.current.clock.script_flags, state.current.clock.ball_mode,
         state.current.shared_recovery_flags, state.current.shared_recovery_timer})
        byte(output, value);
    byte(output,static_cast<std::uint8_t>(state.phase));
    if(extended)byte(output,static_cast<std::uint8_t>(static_cast<unsigned>(state.phase)>>8));
    byte(output,static_cast<std::uint8_t>(state.pending ? 1 : 0));
    const auto contact = state.pending.value_or(PendingTerminalContact{0, 0, 0, 0});
    for (const auto value : {contact.result_code, contact.defender_id, contact.defense_action, contact.defense_subtype})
        byte(output, value);
    byte(output, state.experience ? 1 : 0);
    const auto experience = state.experience.value_or(ExperienceState{});
    byte(output, experience.campaign); byte(output, experience.opponent_stage);
    for (const auto total : experience.totals) {
        byte(output, static_cast<std::uint8_t>(total));
        byte(output, static_cast<std::uint8_t>(total >> 8));
    }
    byte(output, state.recovery ? 1 : 0);
    const auto recovery = state.recovery.value_or(RecoveryContext{});
    for (const auto value : {recovery.opposing_player, recovery.attack_subtype, recovery.special_owner_flags,
         recovery.ball_variant, recovery.game_mode, recovery.x_jitter_control}) byte(output, value);
    byte(output, state.control ? 1 : 0);
    const auto control = state.control.value_or(ControlContext{});
    for (const auto value : {control.decision_timer, control.facing, control.controlled_player,
         control.last_carrier_cell, static_cast<std::uint8_t>(control.travel_accumulator),
         static_cast<std::uint8_t>(control.travel_accumulator >> 8), control.display_parameter,
         control.motion_requested}) byte(output, value);
    byte(output, state.scheduling ? 1 : 0);
    const auto schedule = state.scheduling.value_or(SchedulingContext{});
    byte(output, schedule.field_cycle); byte(output, schedule.energy_cycle); byte(output, schedule.special_flags);
    for (const auto id : schedule.selected_ids) byte(output, id);
    byte(output, state.action ? 1 : 0);
    const auto action = state.action.value_or(ActionContext{});
    for (const auto value : {action.action, action.menu_route, action.cursor, action.flash_counter,
         action.auxiliary, action.move_effect, action.move_flags}) byte(output, value);
    byte(output, static_cast<std::uint8_t>(action.power));
    byte(output, static_cast<std::uint8_t>(action.power >> 8));
    byte(output, state.shot_progress ? 1 : 0);
    const auto progress = state.shot_progress.value_or(ShotContactProgress{});
    for (const auto value : {progress.cursor,progress.result_code,progress.defender_id,
                            progress.defense_action,progress.defense_subtype}) byte(output,value);
    byte(output,state.clearance_flight ? 1 : 0);
    byte(output,state.clearance_flight ? state.clearance_flight->distance_adjustment : 0);
    byte(output,state.clearance_race ? 1 : 0);
    const auto race=state.clearance_race.value_or(ClearanceRaceContext{});
    byte(output,race.remaining);byte(output,race.active_candidate);byte(output,race.opposing_candidate);
    byte(output,state.restart_options ? 1 : 0);
    byte(output,state.restart_options && state.restart_options->goal_area ? 1 : 0);
    byte(output,state.restart_options ? state.restart_options->cursor : 0);
    byte(output,state.shot_flight ? 1 : 0);
    byte(output,state.shot_flight ? state.shot_flight->distance : 0);
    byte(output,state.shot_flight ? state.shot_flight->destination : 0);
    byte(output,state.shot_flight ? state.shot_flight->counter : 0);
    byte(output,state.shot_flight && state.shot_flight->loose_ball ? 1 : 0);
    byte(output,state.ball_trajectory ? 1 : 0);
    const auto trajectory=state.ball_trajectory.value_or(BallTrajectoryContext{});
    for(auto word:{trajectory.x,trajectory.y,trajectory.vx,trajectory.vy}){byte(output,word&255);byte(output,word>>8);}
    byte(output,trajectory.direction);byte(output,trajectory.flags);
    byte(output,state.keeper_decision ? 1 : 0);
    byte(output,state.keeper_decision ? state.keeper_decision->cursor : 0);
    byte(output,state.keeper_decision ? state.keeper_decision->result_code : 0);
    byte(output,state.keeper_decision ? state.keeper_decision->defense_action : 0);
    byte(output,state.keeper_decision ? state.keeper_decision->defense_subtype : 0);
    byte(output,state.keeper_decision ? state.keeper_decision->effect : 0);
    byte(output,state.score ? 1 : 0);
    byte(output,state.score ? state.score->left_goals : 0);
    byte(output,state.score ? state.score->right_goals : 0);
    byte(output,state.score ? state.score->kickoff : 0);
    byte(output,state.kickoff_formation ? 1 : 0);
    byte(output,state.kickoff_formation ? state.kickoff_formation->keeper_y[0] : 0);
    byte(output,state.kickoff_formation ? state.kickoff_formation->keeper_y[1] : 0);
    byte(output,state.kickoff_receiver ? 1 : 0);
    byte(output,state.kickoff_receiver.value_or(0));
    byte(output,state.keeper_area ? 1 : 0);
    byte(output,state.keeper_area ? state.keeper_area->selection_counter : 0);
    byte(output,state.area_defense ? 1 : 0);
    for(unsigned i=0;i<4;++i)byte(output,state.area_defense ? state.area_defense->actions[i] : 0);
    for(unsigned i=0;i<4;++i)byte(output,state.area_defense ? state.area_defense->subtypes[i] : 0);
    byte(output,state.area_defense ? state.area_defense->blink : 0);
    byte(output,state.area_defense ? state.area_defense->pressed : 0);
    byte(output,state.area_special_option ? 1 : 0);
    byte(output,state.area_special_option.value_or(0));
    byte(output,state.area_special_cursor);byte(output,state.area_special_pressed);
    byte(output,state.area_special_decision ? 1 : 0);
    const auto decision=state.area_special_decision.value_or(PhaseSessionState::SpecialDecision{});
    byte(output,decision.status);byte(output,decision.subtype);byte(output,decision.cost&255);
    byte(output,decision.cost>>8);byte(output,decision.effect);
    byte(output,state.area_ai_target ? 1 : 0);
    byte(output,state.area_ai_target ? state.area_ai_target->recipient : 0);
    byte(output,state.area_ai_target ? state.area_ai_target->cell : 0);
    const unsigned area_cost=state.area_ai_target ? state.area_ai_target->cost : 0u;
    byte(output,static_cast<std::uint8_t>(area_cost&255u));byte(output,static_cast<std::uint8_t>(area_cost>>8));
    byte(output,state.area_contact ? 1 : 0);
    const auto area=state.area_contact.value_or(AreaContactContext{});
    for(const auto value:{area.cursor,area.defense_action,area.defense_subtype,area.effect,
        static_cast<std::uint8_t>(area.defender_power),static_cast<std::uint8_t>(area.defender_power>>8),
        static_cast<std::uint8_t>(area.cost),static_cast<std::uint8_t>(area.cost>>8),
        area.strength,area.loss,area.score,area.result,static_cast<std::uint8_t>(area.weakened)})byte(output,value);
    byte(output,state.area_defender_cursor);
    byte(output,state.area_sequence_result);
    const bool flight_flag_encoded=extended || state.saved_ball_flight_flag || state.human_defense_choices || state.human_pass_cursor || state.keeper_menu_action || action4_continuation ||
        state.phase==FieldSessionPhase::shot_pass_defenders_pending || state.phase==FieldSessionPhase::shot_pass_defender_announced ||
        state.phase==FieldSessionPhase::sampled_loose_shot_defender_prepared || state.phase==FieldSessionPhase::sampled_loose_shot_defender_compared;
    if(state.area_pass_contact) {
        byte(output,state.area_pass_contact->saved_ball_variant);
        byte(output,state.area_pass_contact->captured_cost&255);byte(output,state.area_pass_contact->captured_cost>>8);
    } else if(flight_flag_encoded) { byte(output,0);byte(output,0);byte(output,0); }
    if(flight_flag_encoded)byte(output,state.saved_ball_flight_flag);
    if(state.area_action4_restart) {byte(output,state.area_action4_restart->action);byte(output,state.area_action4_restart->subtype);byte(output,state.area_action4_restart->choice);}
    if(state.area_action4_restart_power) {byte(output,state.area_action4_restart_power->cost&255);byte(output,state.area_action4_restart_power->cost>>8);byte(output,state.area_action4_restart_power->power&255);byte(output,state.area_action4_restart_power->power>>8);}
    if(state.area_action4_restart_pass_counter)byte(output,*state.area_action4_restart_pass_counter);
    if(state.sampled_field_pass)for(const auto value:{state.sampled_field_pass->recipient,state.sampled_field_pass->destination,state.sampled_field_pass->counter,state.sampled_field_pass->distance})byte(output,value);
    if(state.keeper_menu_action)byte(output,*state.keeper_menu_action);
    if(state.human_pass_cursor) {byte(output,*state.human_pass_cursor);byte(output,state.human_pass_steps);}
    if(state.ordinary_pass_candidates) {
        const auto& context = *state.ordinary_pass_candidates;
        byte(output, context.scanned ? 1 : 0);
        byte(output, context.candidates.count);
        byte(output, context.candidates.allied_count);
        for (const auto id : context.candidates.ids) byte(output, id);
    }
    if(state.ordinary_pass_recipient) byte(output, *state.ordinary_pass_recipient);
    if(state.ordinary_pass_defenses) {
        const auto& defense = *state.ordinary_pass_defenses;
        byte(output, defense.count);
        for (const auto def_action : defense.actions) byte(output, def_action);
        for (const auto subtype : defense.subtypes) byte(output, subtype);
    }
    if(state.human_defense_choices) {
        for(auto choice_action:state.human_defense_choices->actions)byte(output,choice_action);
        for(auto subtype:state.human_defense_choices->subtypes)byte(output,subtype);
    }
    if (!output) throw std::invalid_argument("Unable to write phase session");
}
PhaseSessionState load_phase_session(std::istream& input) {return load_phase_session_encoded(input);}
static void write_phase_session_legacy(std::ostream& output,const PhaseSessionState& state) {
    if(!state.boundary_restart) {
        const bool bare_extended_choices=static_cast<unsigned>(state.phase)>=256 &&
            !is_field_encounter_session_phase(state.phase) &&
            !state.ordinary_pass_candidates && !state.ordinary_pass_recipient;
        if(state.lifecycle && state.human_defense_choices && (state.keeper_menu_action || bare_extended_choices) &&
            !state.special_move_context && !state.original_penalty) {
            //143 has no implicit HDC suffix outside the encounter phases.
            //Carry known raw history explicitly, including plain pass flight
            //without a special-move owner. Target layouts use the outer160.
            std::ostringstream base(std::ios::binary);write_phase_session_encoded(base,state);const auto encoded=base.str();
            if(encoded.empty() || encoded.size()>1024u*1024u)
                throw std::invalid_argument("Invalid physical choice-history envelope size");
            output.write(magic,sizeof(magic)-1);byte(output,160);byte(output,1);
            for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(encoded.size()>>(8u*i)));
            output.write(encoded.data(),encoded.size());
            if(!output)throw std::invalid_argument("Unable to write physical choice history");
        } else write_phase_session_encoded(output,state);
        return;
    }
    std::ostringstream base(std::ios::binary);write_phase_session_encoded(base,state);const auto encoded=base.str();
    if(encoded.empty() || encoded.size()>1024u*1024u)throw std::invalid_argument("Invalid restart envelope size");
    const auto& context=*state.boundary_restart;
    const bool extended=context.foul_formation.has_value() || context.retained_distance62b.has_value() || context.scored_goal;
    output.write(magic,sizeof(magic)-1);byte(output,static_cast<std::uint8_t>(context.scored_goal?154:extended?153:152));byte(output,state.human_defense_choices?1:0);
    for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(encoded.size()>>(8u*i)));
    output.write(encoded.data(),encoded.size());
    byte(output,static_cast<std::uint8_t>(context.caller));
    const unsigned flags=(context.cursor624?1u:0u)|(context.raw626?2u:0u)|(context.depth627?4u:0u)|
        (context.target_candidates?8:0)|(context.recipient5fc?16:0)|
        (context.target_candidates && context.target_candidates->known_mask!=15?32u:0u)|(context.saved_variant44e?64u:0u)|
        (context.foul_formation?128u:0u)|(context.retained_distance62b?256u:0u)|(context.scored_goal?512u:0u);
    byte(output,static_cast<std::uint8_t>(flags));
    if(extended)byte(output,static_cast<std::uint8_t>(flags>>8u));
    if(context.cursor624)byte(output,*context.cursor624);if(context.raw626)byte(output,*context.raw626);if(context.depth627)byte(output,*context.depth627);
    if(context.target_candidates){byte(output,context.target_candidates->count);for(auto id:context.target_candidates->ids)byte(output,id);}
    if(context.target_candidates && context.target_candidates->known_mask!=15)byte(output,context.target_candidates->known_mask);
    if(context.recipient5fc)byte(output,*context.recipient5fc);
    if(context.saved_variant44e)byte(output,*context.saved_variant44e);
    if(context.foul_formation)byte(output,*context.foul_formation);
    if(context.retained_distance62b)byte(output,*context.retained_distance62b);
    if(!output)throw std::invalid_argument("Unable to write restart session");
}

static void write_phase_session_special(std::ostream& output,const PhaseSessionState& state) {
    if(!state.special_move_context){write_phase_session_legacy(output,state);return;}
    std::ostringstream base(std::ios::binary);write_phase_session_legacy(base,state);const auto encoded=base.str();
    if(encoded.empty() || encoded.size()>1024u*1024u)throw std::invalid_argument("Invalid special session envelope size");
    const auto base_version=static_cast<std::uint8_t>(encoded[sizeof(magic)-1]);
    const bool implicit_choices=base_version==142 ||
        (base_version==143 && is_field_encounter_session_phase(state.phase)) ||
        (base_version>=152 && base_version<=154);
    const bool retained_counter=state.special_move_context->retained_area_counter61a.has_value();
    const bool explicit_choices=retained_counter || (state.human_defense_choices && !implicit_choices) ||
        (!state.human_defense_choices && base_version==143 && is_field_encounter_session_phase(state.phase));
    output.write(magic,sizeof(magic)-1);byte(output,retained_counter?161:explicit_choices?156:155);
    if(explicit_choices)byte(output,state.human_defense_choices?1:0);
    for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(encoded.size()>>(8u*i)));
    output.write(encoded.data(),encoded.size());write_special_context(output,*state.special_move_context);
    if(!output)throw std::invalid_argument("Unable to write special session");
}

static void write_phase_session_penalty(std::ostream& output,const PhaseSessionState& state) {
    if(!state.original_penalty) {write_phase_session_special(output,state);return;}
    std::ostringstream base(std::ios::binary);write_phase_session_special(base,state);const auto encoded=base.str();
    if(encoded.empty() || encoded.size()>1024u*1024u)throw std::invalid_argument("Invalid original penalty envelope size");
    output.write(magic,sizeof(magic)-1);byte(output,157);byte(output,state.human_defense_choices?1:0);
    for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(encoded.size()>>(8u*i)));
    output.write(encoded.data(),encoded.size());write_penalty_context(output,*state.original_penalty);
    if(!output)throw std::invalid_argument("Unable to write original penalty session");
}

static void write_phase_session_lifecycle(std::ostream& output,const PhaseSessionState& state) {
    validate_phase_session(state);
    if(!state.lifecycle){write_phase_session_penalty(output,state);return;}
    std::ostringstream context(std::ios::binary);write_lifecycle_context(context,*state.lifecycle);
    const auto context_bytes=context.str();
    std::ostringstream base(std::ios::binary);
    if((state.ordinary_pass_candidates || state.ordinary_pass_recipient) &&
       (state.keeper_menu_action || (state.human_defense_choices && !state.special_move_context))) {
        // The target layout already uses148/149 for cursor/candidates. Carry
        // independent043D history outside it instead of appending an unknown
        // byte to that legacy layout. Flags2/3 declare absent/present HDC;
        // flag1 also carries bare HDC when no keeper byte is known.
        auto target=state;target.keeper_menu_action.reset();
        std::ostringstream payload(std::ios::binary);write_phase_session_penalty(payload,target);
        const auto bytes=payload.str();
        if(bytes.empty() || bytes.size()>1024u*1024u)
            throw std::invalid_argument("Invalid physical target-history payload size");
        base.write(magic,sizeof(magic)-1);byte(base,160);
        byte(base,static_cast<std::uint8_t>((state.human_defense_choices?1u:0u)|(state.keeper_menu_action?2u:0u)));
        for(unsigned i=0;i<4;++i)byte(base,static_cast<std::uint8_t>(bytes.size()>>(8u*i)));
        base.write(bytes.data(),bytes.size());if(state.keeper_menu_action)byte(base,*state.keeper_menu_action);
    } else write_phase_session_penalty(base,state);
    const auto encoded=base.str();
    if(context_bytes.empty() || context_bytes.size()>4096 || encoded.empty() || encoded.size()>1024u*1024u)
        throw std::invalid_argument("Invalid lifecycle session envelope size");
    output.write(magic,sizeof(magic)-1);byte(output,158);
    const auto length=[&](std::size_t size) {for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(size>>(8u*i)));};
    length(context_bytes.size());output.write(context_bytes.data(),context_bytes.size());
    length(encoded.size());output.write(encoded.data(),encoded.size());
    if(!output)throw std::invalid_argument("Unable to write lifecycle session");
}

static void write_phase_session_campaign(std::ostream& output,const PhaseSessionState& state) {
    if(!state.campaign){write_phase_session_lifecycle(output,state);return;}
    std::ostringstream context(std::ios::binary);write_campaign_context(context,*state.campaign);const auto context_bytes=context.str();
    std::ostringstream base(std::ios::binary);write_phase_session_lifecycle(base,state);const auto encoded=base.str();
    if(context_bytes.empty() || context_bytes.size()>4096 || encoded.empty() || encoded.size()>1024u*1024u)
        throw std::invalid_argument("Invalid campaign session envelope size");
    output.write(magic,sizeof(magic)-1);byte(output,159);
    const auto length=[&](std::size_t size) {for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(size>>(8u*i)));};
    length(context_bytes.size());output.write(context_bytes.data(),context_bytes.size());
    length(encoded.size());output.write(encoded.data(),encoded.size());
    if(!output)throw std::invalid_argument("Unable to write campaign session");
}

void write_phase_session(std::ostream& output,const PhaseSessionState& state) {
    validate_phase_session(state);
    if(!state.physical_ball_distance62b){write_phase_session_campaign(output,state);return;}
    // Older encoders ignore this outer field. Keep the fact available to their
    // validators rather than manufacturing an invalid postcomparison view.
    std::ostringstream payload(std::ios::binary);write_phase_session_campaign(payload,state);
    const auto encoded=payload.str();
    if(encoded.empty() || encoded.size()>1024u*1024u)
        throw std::invalid_argument("Invalid physical ball-history payload size");
    output.write(magic,sizeof(magic)-1);byte(output,162);byte(output,*state.physical_ball_distance62b);
    for(unsigned i=0;i<4;++i)byte(output,static_cast<std::uint8_t>(encoded.size()>>(8u*i)));
    output.write(encoded.data(),static_cast<std::streamsize>(encoded.size()));
    if(!output)throw std::invalid_argument("Unable to write physical ball history");
}

}
