#include "captain/classic_home_pass_target_session.hpp"
#include "captain/action_menu.hpp"
#include "captain/phase_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/match_save.hpp"
#include "captain/phase_session_io.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace captain;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F run){bool rejected=false;try{run();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Malformed home route1 pass target was accepted");}
PhaseSessionState fixture(bool confirmed=false){
    PhaseSessionState s{};s.phase=confirmed?FieldSessionPhase::ordinary_human_pass_confirmed:FieldSessionPhase::ordinary_human_pass_target;
    s.lifecycle=ClassicMatchLifecycleContext{};s.lifecycle->period27=std::uint8_t{0};s.lifecycle->opponent2b=std::uint8_t{4};
    s.action=ActionContext{1,1,0,42,17,153,7,96};s.recovery=RecoveryContext{12,0,77,2,0,221};
    s.control=ControlContext{9,64,3,88,123,7,0};s.scheduling=SchedulingContext{4,1,0,{11,12,13,88,99}};
    s.experience=ExperienceState{};s.experience->opponent_stage=1;s.experience->totals[10]=0x012b;
    s.score=MatchScoreContext{2,1,199};s.current.clock={123,2,128,0,129};
    auto& f=s.current.field;f.side=0;f.ball_owner=6;f.ball_x=196;f.ball_y=124;
    f.ball_cell=field_cell_at(f.ball_x,f.ball_y);f.selected_defenders=3;f.random_first=17;f.random_second=211;
    for(auto& p:f.roster)p={4,0,400};
    f.motion[field_motion_index(6)]={static_cast<std::uint16_t>((196u<<8u)|17u),static_cast<std::uint16_t>((124u<<8u)|211u),77,0};
    s.human_pass_cursor=f.ball_cell;s.human_pass_steps=0;s.ordinary_pass_candidates=OrdinaryPassCandidateContext{};
    if(confirmed)s.ordinary_pass_recipient=std::uint8_t{255};
    s.keeper_area=KeeperAreaContext{};s.keeper_menu_action=std::uint8_t{8};s.area_defender_cursor=255;s.area_sequence_result=197;
    s.human_defense_choices=HumanDefenseChoices{};s.human_defense_choices->actions={4,3,255,255,6};
    s.human_defense_choices->subtypes={1,2,3,4,154};
    s.special_move_context=SpecialMoveSessionContext{};auto& c=*s.special_move_context;
    c.story_stage2b=std::uint8_t{4};c.flags448=std::uint8_t{129};c.cursor622=std::uint8_t{255};
    c.defense_effect445=std::uint8_t{169};c.defense_subtype43e=std::uint8_t{129};
    c.move_cost43f=std::uint16_t{0xbeef};return s;
}
void classifier_is_only_the_new_owner(){
    auto s=fixture();require(is_saved_classic_home_pass_target(s),"Route1 target not recognized");
    s.phase=FieldSessionPhase::ordinary_human_pass_confirmed;require(is_saved_classic_home_pass_target(s),"Route1 confirmed not recognized");
    s.lifecycle.reset();require(!is_saved_classic_home_pass_target(s),"Legacy target acquired lifecycle validator");
    s=fixture();s.action->menu_route=2;require(is_saved_classic_home_pass_target(s),"Lifecycle route2 target not recognized");
    s.phase=FieldSessionPhase::ordinary_human_pass_confirmed;require(is_saved_classic_home_pass_target(s),"Lifecycle route2 confirmed not recognized");
    s.lifecycle.reset();require(!is_saved_classic_home_pass_target(s),"Legacy route2 acquired lifecycle validator");
    s=fixture();s.action->menu_route=0;require(!is_saved_classic_home_pass_target(s),"Field route0 acquired home area pass target validator");
    s=fixture();s.action->menu_route=3;require(!is_saved_classic_home_pass_target(s),"Route3 acquired home area pass target validator");
    s=fixture();s.action->action=0;require(!is_saved_classic_home_pass_target(s),"Shot acquired pass target owner");
    s=fixture();s.current.field.side=11;require(!is_saved_classic_home_pass_target(s),"Away action acquired home target owner");
    s=fixture();s.phase=FieldSessionPhase::ordinary_pass_defense_selection;
    require(!is_saved_classic_home_pass_target(s),"Later pass preparation acquired target validator");
}
void carrier_coordinates_and_clock_are_not_sample_whitelists(){
    for(const std::uint8_t owner:{std::uint8_t{1},std::uint8_t{6},std::uint8_t{10}})
        for(const std::uint8_t x:{std::uint8_t{52},std::uint8_t{127},std::uint8_t{196}}){
            auto s=fixture();auto& f=s.current.field;f.ball_owner=owner;f.ball_x=x;f.ball_y=132;
            f.ball_cell=field_cell_at(f.ball_x,f.ball_y);s.human_pass_cursor=f.ball_cell;s.current.clock.remaining=1;
            f.motion[field_motion_index(owner)]={static_cast<std::uint16_t>((unsigned(x)<<8u)|93u),
                static_cast<std::uint16_t>((132u<<8u)|17u),199,0};validate_saved_classic_home_pass_target(s);
        }
}
void selected_keeper_and_inactive_prefix_history_are_retained(){
    for(bool confirmed:{false,true}){auto s=fixture(confirmed);validate_saved_classic_home_pass_target(s);
        s.current.field.selected_defenders=5;s.scheduling->selected_ids={11,12,13,14,15};
        validate_saved_classic_home_pass_target(s);
        s.current.field.selected_defenders=0;s.scheduling->selected_ids={11,88,99,254,255};
        validate_saved_classic_home_pass_target(s);
        auto bad=fixture(confirmed);bad.scheduling->selected_ids={12,11,13,88,99};
        rejects([&]{validate_saved_classic_home_pass_target(bad);});
        bad=fixture(confirmed);bad.scheduling->selected_ids[1]=11;rejects([&]{validate_saved_classic_home_pass_target(bad);});
        auto r2=fixture(confirmed);r2.action->menu_route=2;r2.current.field.selected_defenders=2;
        r2.scheduling->selected_ids={12,13,88,99,100};validate_saved_classic_home_pass_target(r2);
        r2.scheduling->selected_ids[0]=11;rejects([&]{validate_saved_classic_home_pass_target(r2);});
    }
}
void scanned_candidate_states_follow_the_existing_selector(){
    auto s=fixture();validate_saved_classic_home_pass_target(s);
    s.ordinary_pass_candidates->scanned=true;validate_saved_classic_home_pass_target(s);
    s.ordinary_pass_candidates->candidates={{2,7,0,0},2,2};validate_saved_classic_home_pass_target(s);
    s.ordinary_pass_candidates->candidates={{12,14,20,0},3,0};validate_saved_classic_home_pass_target(s);
    for(unsigned which=0;which<6;++which){auto bad=s;
        if(which==0)bad.ordinary_pass_candidates->scanned=false;
        if(which==1)bad.ordinary_pass_candidates->candidates.count=5;
        if(which==2)bad.ordinary_pass_candidates->candidates.allied_count=2;
        if(which==3)bad.ordinary_pass_candidates->candidates.ids[1]=12;
        if(which==4)bad.ordinary_pass_candidates->candidates.ids[3]=21;
        if(which==5)bad.ordinary_pass_candidates->candidates.ids[0]=6;
        rejects([&]{validate_saved_classic_home_pass_target(bad);});
    }
}
void confirmed_recipient_is_one_of_the_current_allies_or_sentinel(){
    auto s=fixture(true);validate_saved_classic_home_pass_target(s);
    s.ordinary_pass_candidates->scanned=true;s.ordinary_pass_candidates->candidates={{2,7,0,0},2,2};
    s.ordinary_pass_recipient=std::uint8_t{7};validate_saved_classic_home_pass_target(s);
    for(const std::uint8_t id:{std::uint8_t{0},std::uint8_t{6},std::uint8_t{11},std::uint8_t{12},std::uint8_t{255}}){
        auto bad=s;bad.ordinary_pass_recipient=id;rejects([&]{validate_saved_classic_home_pass_target(bad);});}
    s.ordinary_pass_candidates->candidates={{12,14,0,0},2,0};s.ordinary_pass_recipient=std::uint8_t{255};
    validate_saved_classic_home_pass_target(s);
}
void inactive_physical_aliases_do_not_require_a_special_menu(){
    auto s=fixture();validate_saved_classic_home_pass_target(s);
    s.special_move_context.reset();validate_saved_classic_home_pass_target(s);
    s.human_defense_choices.reset();validate_saved_classic_home_pass_target(s);
    s.keeper_menu_action.reset();validate_saved_classic_home_pass_target(s);
    s.area_defender_cursor=6;s.area_sequence_result=255;validate_saved_classic_home_pass_target(s);
}
void malformed_target_tuple_and_owner_reject(){
    const auto s=fixture();validate_saved_classic_home_pass_target(s);
    for(unsigned which=0;which<10;++which){auto bad=s;
        if(which==0)bad.human_pass_cursor.reset();if(which==1)bad.human_pass_cursor=std::uint8_t{240};
        if(which==2)bad.human_pass_steps=1;if(which==3)bad.ordinary_pass_candidates.reset();
        if(which==4)bad.ordinary_pass_recipient=std::uint8_t{255};if(which==5)bad.current.clock.ball_mode=128;
        if(which==6)bad.current.field.ball_cell=17;if(which==7)bad.current.field.ball_owner=11;
        if(which==8)bad.current.field.motion[field_motion_index(6)].x=0;
        if(which==9)bad.keeper_area.reset();
        rejects([&]{validate_saved_classic_home_pass_target(bad);});
    }
    auto bad=fixture(true);bad.ordinary_pass_recipient.reset();rejects([&]{validate_saved_classic_home_pass_target(bad);});
}
void unrelated_active_operations_reject(){
    const auto s=fixture();validate_saved_classic_home_pass_target(s);
    for(unsigned which=0;which<5;++which){auto bad=s;
        if(which==0)bad.pending=PendingTerminalContact{2,12,0,0};if(which==1)bad.shot_flight.emplace();
        if(which==2)bad.ball_trajectory.emplace();if(which==3)bad.area_contact.emplace();
        if(which==4)bad.area_defense.emplace();rejects([&]{validate_saved_classic_home_pass_target(bad);});
    }
}
void both_codecs_preserve_the_target_owner_and_optional_history(){
    const auto identity=match_content_identity("synthetic-home-area-pass-target",{},{});
    for(bool confirmed:{false,true})for(bool special:{false,true})for(bool hdc:{false,true})for(bool keeper:{false,true}){
        auto s=fixture(confirmed);if(!special)s.special_move_context.reset();
        if(!hdc)s.human_defense_choices.reset();if(!keeper)s.keeper_menu_action.reset();
        validate_saved_classic_home_pass_target(s);
        std::ostringstream phase(std::ios::binary);write_phase_session(phase,s);
        std::istringstream phase_input(phase.str(),std::ios::binary);const auto decoded=load_phase_session(phase_input);
        std::ostringstream again(std::ios::binary);write_phase_session(again,decoded);
        require(again.str()==phase.str() && decoded.special_move_context.has_value()==special &&
            decoded.keeper_menu_action==s.keeper_menu_action && decoded.human_defense_choices.has_value()==hdc && decoded.keeper_area &&
            (!hdc || (decoded.human_defense_choices->actions==s.human_defense_choices->actions &&
                decoded.human_defense_choices->subtypes==s.human_defense_choices->subtypes)) &&
            decoded.scheduling->selected_ids==s.scheduling->selected_ids && decoded.area_defender_cursor==255 &&
            decoded.area_sequence_result==197,"Target session codec changed history or invented special context");
        MatchRuntimeState m{};m.session=decoded;m.retained_defense_action=s.keeper_menu_action;m.ball_fraction=MatchBallFraction{17,211};
        std::ostringstream saved(std::ios::binary);write_match_save(saved,m,identity);
        std::istringstream in(saved.str(),std::ios::binary);const auto restored=load_match_save(in,identity);
        std::ostringstream saved_again(std::ios::binary);write_match_save(saved_again,restored,identity);
        require(saved_again.str()==saved.str() && restored.retained_defense_action==s.keeper_menu_action && restored.ball_fraction &&
            restored.ball_fraction->x==17 && restored.ball_fraction->y==211,
            "Target match codec lost coherent043D or unchanged fractions");
    }
}

std::string phase_bytes(const PhaseSessionState& s){std::ostringstream out(std::ios::binary);write_phase_session(out,s);return out.str();}
void reject_phase_bytes(const std::string& raw){rejects([&]{std::istringstream in(raw,std::ios::binary);(void)load_phase_session(in);});}
unsigned wire_word(const std::string& raw,std::size_t at){
    require(at<=raw.size() && raw.size()-at>=4,"Missing test envelope length");unsigned word=0;
    for(unsigned n=0;n<4;++n)word|=unsigned(static_cast<unsigned char>(raw[at+n]))<<(8u*n);return word;
}
void wire_store(std::string& raw,std::size_t at,unsigned word){
    require(at<=raw.size() && raw.size()-at>=4,"Missing test length slot");
    for(unsigned n=0;n<4;++n)raw[at+n]=static_cast<char>(word>>(8u*n));
}
void history_envelope_flags_lengths_and_nesting_reject(){
    auto s=fixture();s.special_move_context.reset();const auto raw=phase_bytes(s);
    require(raw.size()>19 && static_cast<unsigned char>(raw[10])==158,"History test needs the lifecycle owner prefix");
    const auto context_length=wire_word(raw,11);require(context_length<=4096,"Invalid test context size");
    const auto length_at=std::size_t{15}+context_length;const auto history_at=length_at+4;
    const auto history_length=wire_word(raw,length_at);
    require(history_at<=raw.size() && history_length==raw.size()-history_at && history_length>=16 &&
        static_cast<unsigned char>(raw[history_at+10])==160,"Target history envelope is not independently represented");
    for(const unsigned flag:{0u,4u,255u,1u,2u}){
        auto bad=raw;bad[history_at+11]=static_cast<char>(flag);reject_phase_bytes(bad);
    }
    const auto payload_length=wire_word(raw,history_at+12);
    for(const unsigned length:{0u,payload_length-1u,payload_length+1u,0xffffffffu}){
        auto bad=raw;wire_store(bad,history_at+12,length);reject_phase_bytes(bad);
    }
    for(std::size_t length=0;length<raw.size();++length)reject_phase_bytes(raw.substr(0,length));
    reject_phase_bytes(raw+"x");const auto history=raw.substr(history_at);reject_phase_bytes(history);
    // Reframe the same complete160 as another160's payload. All outer
    // lengths are coherent; the rejection must concern duplicate ownership.
    std::string nested="CMJSESSION";nested.push_back(static_cast<char>(160));nested.push_back(3);
    nested.append(4,'\0');wire_store(nested,12,static_cast<unsigned>(history.size()));nested+=history;nested.push_back(8);
    auto bad=raw.substr(0,history_at);wire_store(bad,length_at,static_cast<unsigned>(nested.size()));bad+=nested;
    reject_phase_bytes(bad);
}
void route2_lifecycle_begin_poll_cancel_confirm_and_nonlifecycle_guards(){
    auto entry=std::make_unique<PhaseSessionState>(fixture());
    entry->phase=FieldSessionPhase::attack_choice_pending;
    entry->action->menu_route=2;entry->action->action=1;entry->action->move_flags=5;
    entry->recovery->attack_subtype=128;
    entry->current.field.ball_owner=4;entry->current.field.ball_x=68;entry->current.field.ball_y=116;
    entry->current.field.ball_cell=field_cell_at(68,116);entry->current.clock.remaining=87;
    entry->current.field.selected_defenders=2;entry->scheduling->selected_ids={12,13,88,99,100};
    entry->current.field.motion[field_motion_index(4)]={static_cast<std::uint16_t>((68u<<8u)|9u),
        static_cast<std::uint16_t>((116u<<8u)|13u),77,0};
    entry->current.field.motion[field_motion_index(6)]={static_cast<std::uint16_t>((120u<<8u)|0u),
        static_cast<std::uint16_t>((116u<<8u)|0u),77,0};
    entry->human_pass_cursor.reset();entry->ordinary_pass_candidates.reset();entry->ordinary_pass_recipient.reset();

    {
        auto missing_keeper=std::make_unique<PhaseSessionState>(*entry);missing_keeper->keeper_area.reset();
        rejects([&]{(void)begin_ordinary_human_pass_target(*missing_keeper);});
        auto legacy_general=std::make_unique<PhaseSessionState>(*entry);legacy_general->lifecycle.reset();
        rejects([&]{(void)begin_ordinary_human_pass_target(*legacy_general);});
    }

    auto target=std::make_unique<PhaseSessionState>(begin_ordinary_human_pass_target(*entry));entry.reset();
    require(target->phase==FieldSessionPhase::ordinary_human_pass_target &&
        is_saved_classic_home_pass_target(*target) &&
        target->action->menu_route==2 && !target->recovery->attack_subtype && !target->action->move_flags &&
        target->human_pass_cursor==field_cell_at(68,116) && target->current.clock.ball_mode==129 &&
        target->keeper_area && target->keeper_area->selection_counter==255,
        "General lifecycle route2 begin_ordinary_human_pass_target failed");

    {
        auto canceled=std::make_unique<PhaseSessionState>(cancel_ordinary_human_pass_target(*target));
        require(canceled->phase==FieldSessionPhase::human_action_menu && canceled->action->menu_route==2 &&
            canceled->keeper_area && !canceled->human_pass_cursor,
            "Route2 ordinary pass cancel failed to return cleanly to own-area human action menu");
    }

    auto moved=std::make_unique<decltype(poll_ordinary_human_pass_cursor(*target,1,1))>(
        poll_ordinary_human_pass_cursor(*target,1,1));
    require(moved->cursor_changed && moved->state.phase==FieldSessionPhase::ordinary_human_pass_target &&
        moved->state.action->menu_route==2,"Route2 ordinary pass cursor poll failed");
    auto confirmed=std::make_unique<PhaseSessionState>(confirm_ordinary_human_pass_target(moved->state));
    require(confirmed->phase==FieldSessionPhase::ordinary_human_pass_confirmed &&
        is_saved_classic_home_pass_target(*confirmed) && confirmed->ordinary_pass_recipient,
        "Route2 ordinary pass confirmation failed");

    const auto identity=match_content_identity("synthetic-home-route2-pass-target",{},{});
    auto m=std::make_unique<MatchRuntimeState>();
    auto restored=std::make_unique<MatchRuntimeState>();
    for(const auto* s:{target.get(),&moved->state,confirmed.get()}){
        validate_saved_classic_home_pass_target(*s);
        const auto wire=phase_bytes(*s);std::istringstream in(wire,std::ios::binary);
        require(phase_bytes(load_phase_session(in))==wire,"Route2 home pass target CMJSESSION roundtrip drifted");
        *m=MatchRuntimeState{};m->session=*s;m->retained_defense_action=s->keeper_menu_action;
        m->ball_fraction=MatchBallFraction{9,13};
        std::ostringstream out(std::ios::binary);write_match_save(out,*m,identity);
        std::istringstream match_in(out.str(),std::ios::binary);
        *restored=load_match_save(match_in,identity);
        std::ostringstream again(std::ios::binary);write_match_save(again,*restored,identity);
        require(again.str()==out.str() && restored->session.action->menu_route==2,
            "Route2 home pass target CMJMATCH roundtrip drifted");
    }
}

}
int main(){
    const std::pair<const char*,void(*)()> tests[]={
        {"classifier",classifier_is_only_the_new_owner},{"coordinates",carrier_coordinates_and_clock_are_not_sample_whitelists},
        {"prefix_history",selected_keeper_and_inactive_prefix_history_are_retained},{"candidates",scanned_candidate_states_follow_the_existing_selector},
        {"recipient",confirmed_recipient_is_one_of_the_current_allies_or_sentinel},{"aliases",inactive_physical_aliases_do_not_require_a_special_menu},
        {"target_atomic",malformed_target_tuple_and_owner_reject},{"active_owners",unrelated_active_operations_reject},
        {"codecs",both_codecs_preserve_the_target_owner_and_optional_history},
        {"history_envelope",history_envelope_flags_lengths_and_nesting_reject},
        {"route2_lifecycle_flow",route2_lifecycle_begin_poll_cancel_confirm_and_nonlifecycle_guards}};
    unsigned failed=0;for(const auto& test:tests)try{test.second();std::cout<<"PASS "<<test.first<<'\n';}
        catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<test.first<<": "<<e.what()<<'\n';}
    return failed?1:0;
}
