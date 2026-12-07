#include "captain/classic_field_attack_choice.hpp"
#include "captain/defender_selection.hpp"
#include "captain/special_move_phase.hpp"
#include <stdexcept>

namespace captain {
namespace {
std::uint8_t candidate_type(const FieldPhaseState& f,const PlayerProfileMappings& profiles) {
    const auto raw=f.roster[f.ball_owner].type;if(raw)return raw;
    const auto slot=profiles.generic_slot_offsets[f.ball_owner-11u];
    if(slot>=profiles.team_types.size())throw std::invalid_argument("Missing generic field candidate team profile");
    return profiles.team_types[slot];
}
}
ClassicFieldAttackChoice choose_classic_field_attack(const PhaseSessionState& input,const ShotContent& content) {
    validate_phase_session(input);
    const auto& f=input.current.field;
    if(f.side!=11 || f.ball_owner<12 || f.ball_owner>21 || !input.action || !input.recovery ||
        !content.ai_field_choice || !content.ai_area_choice)
        throw std::invalid_argument("Field AI carrier requires original field candidate/recipient content");
    const auto& p=f.roster[f.ball_owner];
    const auto flags=static_cast<std::uint8_t>(p.stamina),alternate=static_cast<std::uint8_t>(p.stamina>>8);
    const auto choice=p.type?choose_ai_field_candidate(p.type,flags,alternate,f.ball_x,f.ball_y,f.random_first,*content.ai_field_choice):
        choose_generic_ai_field_candidate(f.ball_owner,flags,alternate,f.ball_x,f.ball_y,f.random_first,content.field_players,*content.ai_field_choice);
    std::array<std::array<std::uint8_t,2>,10> teammates{};
    for(unsigned id=12;id<=21;++id) {
        const auto& m=f.motion[field_motion_index(static_cast<std::uint8_t>(id))];
        teammates[id-12]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8)};
    }
    ClassicFieldAttackChoice out{};out.random_first=f.random_first;
    if(content.special_moves) {
        const auto first=[&](std::uint8_t action) {
            // Catalog predicates use the actual caller's route/history. Query
            // its unchanged valid snapshot, never a partially assembled result.
            const auto options=session_special_move_options(input,f.ball_owner,SpecialMoveNamespace::field_attack,action,content);
            return options.empty()?std::uint8_t{0}:options.front();
        };
        if(choice.candidate==0 || choice.candidate==1) {
            out.action=0;out.raw_subtype=input.recovery->ball_variant;
            if(choice.candidate==1 || (f.random_first&32u)) {
                const auto special=first(0);if(special)out.raw_subtype=special;
            }
        } else if(choice.candidate==3) {
            out.action=2;out.raw_subtype=first(2);
        } else if(choice.candidate==2) {
            auto type=candidate_type(f,content.field_players);if(flags&128u)type=alternate;
            const auto row=content.ai_field_choice->recipient_profile_rows[type];
            if(row>=content.ai_area_choice->recipient_rows.size())throw std::invalid_argument("Missing field AI recipient row");
            const auto target=choose_ai_area_recipient(content.ai_area_choice->recipient_rows[row][f.random_first&7u],
                f.ball_owner,f.ball_x,f.random_first,f.random_second,teammates);
            out.random_first=target.random_first;
            if(target.recipient) {
                if(!target.cell || *target.cell>=240)throw std::invalid_argument("Field AI recipient is outside the field");
                out.action=1;out.recipient=target.recipient;out.cell=target.cell;out.raw_subtype=first(1);
            } else out.action=2; //89B5 skips the dribble catalog on this return.
        } else if(choice.candidate==4) {
            out.action=3;out.raw_subtype=first(3);
            if(!out.raw_subtype) {
                const auto recipient=choose_ordinary_one_two_recipient(f.ball_owner,f.ball_x,f.ball_y,teammates);
                if(recipient) {
                    const auto& partner=f.motion[field_motion_index(*recipient)];
                    const auto cell=field_cell_at(static_cast<std::uint8_t>(partner.x>>8),static_cast<std::uint8_t>(partner.y>>8));
                    if(cell>=240)throw std::invalid_argument("Field one-two partner is outside the field");
                    out.recipient=recipient;out.cell=cell;
                } else {out.action=2;out.raw_subtype=first(2);}
            }
        } else if(choice.candidate==5 || choice.candidate==6) {
            out.action=0;out.raw_subtype=static_cast<std::uint8_t>(choice.candidate+7u);
        } else if(choice.candidate==7 || choice.candidate==8) {
            out.action=2;out.raw_subtype=0;out.story_candidate=choice.candidate;
        } else throw std::invalid_argument("Field AI story prelude requires its separate original continuation");
        return out;
    }
    if(choice.candidate==1) {
        if(!content.ai_keeper_choice || p.type>=content.ai_keeper_choice->special_options.size() ||
            content.ai_keeper_choice->special_options[p.type]!=std::array<std::uint8_t,2>{0,0})
            throw std::invalid_argument("Field shot special-option pointer is missing or nonempty");
        out.action=0;
    } else if(choice.candidate==3) {
        if(!content.ai_field_choice->empty_action2_options || p.type>=content.ai_field_choice->empty_action2_options->size() ||
            (*content.ai_field_choice->empty_action2_options)[p.type]!=1)
            throw std::invalid_argument("Field dribble special-option rules are missing or nonempty");
        out.action=2;
    } else if(choice.candidate==2) {
        const auto plan=p.type?plan_ai_field_pass_candidate(p.type,flags,alternate,f.ball_owner,f.ball_x,f.ball_y,f.random_first,f.random_second,
            teammates,*content.ai_field_choice,*content.ai_area_choice):
            plan_generic_ai_field_pass(f.ball_owner,flags,alternate,f.ball_x,f.ball_y,f.random_first,f.random_second,teammates,
                content.field_players,*content.ai_field_choice,*content.ai_area_choice);
        out.action=plan.action;out.raw_subtype=plan.subtype;out.random_first=plan.random_first;
        if(plan.recipient && plan.cell){out.recipient=plan.recipient;out.cell=plan.cell;}
    } else if(choice.candidate==4) {
        if(!content.field_encounter_one_two_options || p.type>=content.field_encounter_one_two_options->size() ||
            (*content.field_encounter_one_two_options)[p.type]!=1)
            throw std::invalid_argument("Field one-two special-option rules are missing or nonempty");
        const auto recipient=choose_ordinary_one_two_recipient(f.ball_owner,f.ball_x,f.ball_y,teammates);
        if(!recipient)throw std::invalid_argument("Field one-two has no eligible ordinary partner");
        const auto& partner=f.motion[field_motion_index(*recipient)];
        const auto cell=field_cell_at(static_cast<std::uint8_t>(partner.x>>8),static_cast<std::uint8_t>(partner.y>>8));
        if(cell>=240)throw std::invalid_argument("Field one-two partner is outside the field");
        out.action=3;out.recipient=recipient;out.cell=cell;
    } else throw std::invalid_argument("Unsupported original field AI carrier candidate");
    return out;
}
std::optional<std::uint8_t> apply_classic_field_ai_story_prelude(PhaseSessionState& s,std::optional<std::uint8_t> candidate) {
    if(!candidate)return std::nullopt;
    auto& f=s.current.field;
    if(*candidate==7) {
        if(s.scheduling && (s.scheduling->special_flags&128u))return std::nullopt;
        if(s.scheduling)s.scheduling->special_flags=128u;
        for(unsigned id=12;id<=21;++id)f.roster[id].stamina=static_cast<std::uint16_t>((200u<<8)|128u);
        s.current.clock.script_flags&=0xbfu;
        return std::uint8_t{21};
    }
    if(*candidate==8) {
        if(s.recovery && (s.recovery->special_owner_flags&128u))return std::nullopt;
        if(s.recovery)s.recovery->special_owner_flags=128u;
        // 28:$88A8 writes $03F1/$03F2, which is roster slot 20 (0x0300 + 12*20 + 1).
        f.roster[20].stamina=static_cast<std::uint16_t>((201u<<8)|128u);
        s.current.clock.script_flags&=0xbfu;
        return std::uint8_t{22};
    }
    return std::nullopt;
}
}
