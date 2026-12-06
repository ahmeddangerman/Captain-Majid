#include "captain/classic_away_area_menu_session.hpp"
#include "captain/classic_campaign_session.hpp"
#include "captain/defender_selection.hpp"
#include "captain/special_move_selection.hpp"
#include <stdexcept>

namespace captain {
namespace {
using Phase=FieldSessionPhase;
[[noreturn]] void invalid() {
    throw std::invalid_argument("Invalid saved away area menu owning state");
}
void aliases(const PhaseSessionState& s) {
    if(s.area_defense && s.human_defense_choices)for(unsigned n=0;n<4;++n)
        if(s.area_defense->actions[n]!=s.human_defense_choices->actions[n] ||
            s.area_defense->subtypes[n]!=s.human_defense_choices->subtypes[n])invalid();
}
void synchronize_choices(PhaseSessionState& s) {
    if(s.human_defense_choices)for(unsigned n=0;n<4;++n) {
        s.human_defense_choices->actions[n]=s.area_defense->actions[n];
        s.human_defense_choices->subtypes[n]=s.area_defense->subtypes[n];
    }
}
void retire_ui_strength(PhaseSessionState& s) {
    if(!s.special_move_context)return;
    auto& c=*s.special_move_context;c.prepared_strength32.reset();
    if(!has_special_move_context_data(c))s.special_move_context.reset();
}
std::uint8_t title(std::uint8_t id,std::uint8_t route,const AreaDefenseMenuContent& content) {
    return id==0?std::uint8_t{13}:content.titles[route];
}
std::uint8_t ordinary_icon(std::uint8_t id,std::uint8_t action,const AreaDefenseMenuContent& content) {
    if(action>6)invalid();
    if(id==0) {
        if(!content.home_keeper_icons)throw std::invalid_argument("Missing away area goalkeeper icons");
        return (*content.home_keeper_icons)[action];
    }
    if(!content.field_icons)throw std::invalid_argument("Missing away area field defensive icons");
    return (*content.field_icons)[action];
}
std::vector<std::uint8_t> catalog(const PhaseSessionState& s,const ShotContent& content) {
    const auto id=s.recovery->opposing_player;
    const auto action=s.area_defense->actions[s.action->cursor];
    // 8D58 dispatches keeper IDs before the field-action/aerial guards.
    // 8DA6 returns an empty scalar catalog for every keeper action except0.
    if(id==0 ? action!=0 : (action>=3 || (s.recovery->ball_variant && action!=2)))return {};
    if(!content.special_moves)throw std::invalid_argument("Missing typed away defensive catalog content");
    SpecialMoveSelectionInput q{};
    q.name_space=id==0?SpecialMoveNamespace::keeper:SpecialMoveNamespace::field_defense;
    q.action=action;q.raw_type=s.current.field.roster[id].type;q.ball_variant=s.recovery->ball_variant;
    q.mode446=s.recovery->game_mode;q.route621=s.action->menu_route;q.flags449=s.current.shared_recovery_flags;
    for(unsigned n=0;n<10;++n)q.home_types[n]=s.current.field.roster[n+1].type;
    const auto story=s.special_move_context?s.special_move_context->story_stage2b:std::optional<std::uint8_t>{};
    const auto flags=s.special_move_context?s.special_move_context->flags448:std::optional<std::uint8_t>{};
    q.story2b=story.value_or(0);q.flags448=flags.value_or(0);
    const auto selected=select_special_move_options(q,*content.special_moves);
    // An unknown predicate operand is harmless only when it cannot change the
    // catalog. These predicate tests are monotone in each retained byte.
    for(unsigned a=0;a<(story?1u:2u);++a)for(unsigned b=0;b<(flags?1u:2u);++b) {
        auto other=q;
        if(!story)other.story2b=a?std::uint8_t{255}:std::uint8_t{0};
        if(!flags)other.flags448=b?std::uint8_t{255}:std::uint8_t{0};
        if(select_special_move_options(other,*content.special_moves)!=selected)
            throw std::invalid_argument("Away defensive catalog consumes unknown story2B or flags448");
    }
    return selected;
}
}
bool is_saved_classic_away_area_menu(const PhaseSessionState& s) noexcept {
    if(!s.lifecycle || s.boundary_restart || !s.action || s.current.field.side!=11 ||
        (s.action->menu_route!=1 && s.action->menu_route!=2))return false;
    switch(s.phase) {
    case Phase::keeper_area_prepared:
    case Phase::keeper_area_choices_done:
    case Phase::keeper_area_defense_ready:
    case Phase::keeper_area_defense_poll:
    case Phase::keeper_area_defense_preparation:
    case Phase::keeper_area_defense_complete:return true;
    default:return false;
    }
}
void validate_saved_classic_away_area_menu(const PhaseSessionState& s) {
    if(!is_saved_classic_away_area_menu(s) || !s.recovery || !s.control || !s.scheduling || !s.experience ||
        !s.score || !s.keeper_area)invalid();
    validate_session_lifecycle(s);validate_session_campaign(s);validate_experience_state(*s.experience);
    const auto& f=s.current.field;const bool entry=s.phase==Phase::keeper_area_prepared;
    const bool empty=s.phase==Phase::keeper_area_choices_done;
    const bool route2=s.action->menu_route==2;
    if(f.ball_owner<12 || f.ball_owner>21 || !in_field_goal_area(f.ball_x,f.ball_y) ||
        (route2 ? f.ball_x<176 : f.ball_x>=80) ||
        f.ball_cell>=240 || f.selected_defenders>4 || s.recovery->opposing_player>21 ||
        s.recovery->ball_variant>2 || s.recovery->game_mode>5 || s.control->controlled_player>10 ||
        s.keeper_area->selection_counter!=255)invalid();
    for(const auto& team:f.teams)if(team.formation>=4 || team.defense_tactic>=3)invalid();
    std::array<bool,11> seen{};
    for(unsigned n=0;n<f.selected_defenders;++n) {
        const auto id=s.scheduling->selected_ids[n];
        if(id>10 || seen[id] || (id==0 && (route2 || entry || n!=0)))invalid();
        seen[id]=true;
    }
    aliases(s);
    // 043B/C/D/E,616/612 and the inactive601 tail retain their actual old
    // bytes here. They are not an AI choice or contact until their own writer.
    if(!entry && !empty) {
        if(!f.selected_defenders || !s.area_defense || s.action->cursor>f.selected_defenders ||
            s.current.clock.ball_mode || s.action->auxiliary || s.control->display_parameter ||
            (s.control->facing!=0 && s.control->facing!=64))invalid();
        for(unsigned n=0;n<f.selected_defenders;++n)
            if(s.area_defense->actions[n]!=255 && s.area_defense->actions[n]>6)invalid();
        if(s.phase==Phase::keeper_area_defense_ready && s.action->cursor)invalid();
        if(s.phase==Phase::keeper_area_defense_complete) {
            if(s.action->cursor!=f.selected_defenders)invalid();
            for(unsigned n=0;n<f.selected_defenders;++n)if(s.area_defense->actions[n]==255)invalid();
        }
        if(s.phase==Phase::keeper_area_defense_preparation) {
            const auto cursor=s.action->cursor;
            if(cursor>=f.selected_defenders || !(s.area_defense->pressed&128u) ||
                s.area_defense->actions[cursor]==255 ||
                s.keeper_menu_action!=std::optional<std::uint8_t>{s.area_defense->actions[cursor]} ||
                s.recovery->opposing_player!=s.scheduling->selected_ids[cursor])invalid();
        } else if(s.area_defense->pressed)invalid();
        if(s.special_move_context && s.special_move_context->prepared_strength32)invalid();
    } else if(empty && (f.selected_defenders || s.current.clock.ball_mode || s.action->auxiliary ||
        s.control->display_parameter || (s.control->facing!=0 && s.control->facing!=64)))invalid();
    if(s.pending || s.original_penalty || s.boundary_restart || s.shot_progress || s.shot_flight ||
        s.ball_trajectory || s.clearance_flight || s.clearance_race || s.restart_options ||
        s.sampled_field_pass || s.human_pass_cursor || s.human_pass_steps || s.ordinary_pass_candidates ||
        s.ordinary_pass_recipient || s.ordinary_pass_defenses || s.keeper_decision || s.area_contact ||
        s.area_ai_target || s.area_special_option || s.area_special_decision ||
        s.area_special_pressed || s.area_action4_restart || s.area_action4_restart_power ||
        s.area_action4_restart_pass_counter || s.area_pass_contact || s.kickoff_receiver)invalid();
    if(s.special_move_context) {
        const auto& c=*s.special_move_context;
        if(c.menu) {
            if(s.phase!=Phase::keeper_area_defense_preparation || !s.area_defense || !s.action ||
               s.action->cursor>=f.selected_defenders ||
               c.menu->actor_slot!=s.scheduling->selected_ids[s.action->cursor] ||
               c.menu->action!=s.area_defense->actions[s.action->cursor])invalid();
            validate_special_move_menu_state(*c.menu);
        } else if(!has_special_move_context_data(c))invalid();
    }
}
ActionMenuResult open_saved_classic_away_area_menu(const PhaseSessionState& input,
    const ShotContent& content,const ClassicAwayAreaMenuObservation& observation) {
    validate_saved_classic_away_area_menu(input);
    const auto& p=observation.presentation;const bool route2=input.action->menu_route==2;
    if(input.phase!=Phase::keeper_area_prepared || input.recovery->game_mode==4 ||
        (p.facing!=0 && p.facing!=64) || p.result_effect_random_first || p.effect_random_first ||
        (!route2 && !content.goal_area_keeper_cells))
        throw std::invalid_argument("Away area opening requires its actual supported presentation and keeper cells");
    const auto& before=input.current.field;const auto& keeper=before.keepers[0];
    DefenderSelectionInput scan{before.side,before.ball_x,before.ball_y,10,{}};
    for(unsigned i=0;i<before.motion.size();++i) {
        const auto& m=before.motion[i];
        scan.players[i]={static_cast<std::uint8_t>(m.x>>8),static_cast<std::uint8_t>(m.y>>8),m.status!=0};
    }
    const auto selected=select_field_defenders(scan);
    ActionMenuResult result{input};auto& s=result.state;auto& f=s.current.field;
    f.selected_defenders=static_cast<std::uint8_t>(selected.size());
    for(unsigned i=0;i<selected.size();++i)s.scheduling->selected_ids[i]=selected[i];
    const bool insert=!route2 && select_goal_area_keeper({before.side,before.ball_x,before.ball_y,
        before.random_first,f.selected_defenders,keeper.stun!=0},*content.goal_area_keeper_cells);
    if(insert) {
        for(unsigned n=f.selected_defenders;n>0;--n)s.scheduling->selected_ids[n]=s.scheduling->selected_ids[n-1];
        s.scheduling->selected_ids[0]=0;++f.selected_defenders;
    }
    result.presentation.push_back({ControlPresentationKind::script,static_cast<std::uint8_t>(route2?63:47)});
    if(keeper.stun)result.presentation.push_back({ControlPresentationKind::script,64});
    else if(keeper.penalty>=24 && !(f.selected_defenders && s.scheduling->selected_ids[0]==0))
        result.presentation.push_back({ControlPresentationKind::script,65});
    s.control->facing=p.facing;s.control->motion_requested=p.motion;
    // Script47/63's ED53 owns8E independently from observed0469.
    s.control->display_parameter=0;
    if(p.display_flags)s.experience->totals[10]=static_cast<std::uint16_t>(
        (s.experience->totals[10]&255u)|(unsigned(*p.display_flags)<<8));
    s.current.clock.ball_mode=0;s.action->auxiliary=0;
    if(!f.selected_defenders) {
        if(route2)result.presentation.push_back({ControlPresentationKind::clear_overlay,0});
        s.phase=Phase::keeper_area_choices_done;
        validate_saved_classic_away_area_menu(s);return result;
    }
    if(!content.area_defense_menu)throw std::invalid_argument("Missing nonempty away defensive menu content");
    std::optional<std::array<std::uint8_t,4>> raw;
    if(s.area_defense)raw=s.area_defense->subtypes;
    if(s.human_defense_choices) {
        std::array<std::uint8_t,4> known{};
        for(unsigned n=0;n<4;++n)known[n]=s.human_defense_choices->subtypes[n];
        if(raw && *raw!=known)invalid();
        raw=known;
    }
    if(observation.retained_subtypes606) {
        if(raw && *raw!=*observation.retained_subtypes606)
            throw std::invalid_argument("Observed606 bytes contradict their retained owner");
        raw=observation.retained_subtypes606;
    }
    auto blink=s.area_defense?std::optional<std::uint8_t>{s.area_defense->blink}:std::optional<std::uint8_t>{};
    if(observation.blink620) {
        if(blink && *blink!=*observation.blink620)
            throw std::invalid_argument("Observed620 contradicts its retained owner");
        blink=observation.blink620;
    }
    if(!raw || !blink)throw std::invalid_argument("Nonempty away menu requires retained606 and620 observations");
    KeeperAreaDefenseContext defense{};defense.subtypes=*raw;defense.blink=*blink;
    s.area_defense=defense;s.action->cursor=0;synchronize_choices(s);retire_ui_strength(s);
    const auto& menu=*content.area_defense_menu;
    result.presentation.push_back({ControlPresentationKind::clear_overlay,0});
    result.presentation.push_back({ControlPresentationKind::display,static_cast<std::uint8_t>(17u+f.selected_defenders)});
    for(std::uint8_t n=0;n<f.selected_defenders;++n)
        result.presentation.push_back({ControlPresentationKind::sprite,29,n});
    result.presentation.push_back({ControlPresentationKind::display,title(s.scheduling->selected_ids[0],s.action->menu_route,menu)});
    s.phase=Phase::keeper_area_defense_ready;
    validate_saved_classic_away_area_menu(s);return result;
}
ActionMenuResult poll_saved_classic_away_area_menu(const PhaseSessionState& input,
    std::uint8_t pressed,const ShotContent& content) {
    validate_saved_classic_away_area_menu(input);
    if((input.phase!=Phase::keeper_area_defense_ready && input.phase!=Phase::keeper_area_defense_poll) ||
        !content.area_defense_menu)throw std::invalid_argument("Away defensive input requires its ready/poll menu");
    const DefenseMenuPollState menu{input.action->cursor,input.action->flash_counter,*input.area_defense};
    const auto poll=poll_defense_menu(menu,input.current.field.selected_defenders,
        input.scheduling->selected_ids,false,pressed,*content.area_defense_menu,input.action->menu_route==1,
        input.human_defense_choices?std::optional<std::uint8_t>{input.human_defense_choices->actions[4]}:std::nullopt);
    ActionMenuResult result{input};auto& s=result.state;
    s.action->cursor=poll.state.cursor;s.action->flash_counter=poll.state.flash_counter;
    s.area_defense=poll.state.defense;result.presentation=poll.presentation;
    if(poll.scratch_write && poll.scratch_write->address==0x60fu && s.human_defense_choices) {
        s.human_defense_choices->actions[4]=poll.scratch_write->value;
        s.human_defense_choices->subtypes[4]=0;
    }
    synchronize_choices(s);
    if(poll.boundary==DefenseMenuBoundary::complete) {
        s.phase=Phase::keeper_area_defense_complete;result.confirmed=true;
    } else if(poll.boundary==DefenseMenuBoundary::choice_confirmed) {
        s.recovery->opposing_player=*poll.opposing_player;
        s.keeper_menu_action=s.area_defense->actions[s.action->cursor];
        s.phase=Phase::keeper_area_defense_preparation;result.confirmed=true;
    } else s.phase=Phase::keeper_area_defense_poll;
    validate_saved_classic_away_area_menu(s);return result;
}
ActionMenuResult register_saved_classic_away_area_choice(const PhaseSessionState& input,const ShotContent& content) {
    validate_saved_classic_away_area_menu(input);
    if(input.phase!=Phase::keeper_area_defense_preparation || !content.area_defense_menu)
        throw std::invalid_argument("Away defensive registration requires a confirmed preparation");
    if(!catalog(input,content).empty())
        throw std::invalid_argument("Nonempty away defensive catalog remains at its pending chooser boundary");
    ActionMenuResult result{input};auto& s=result.state;auto& menu=*s.action;auto& defense=*s.area_defense;
    const auto cursor=menu.cursor;const auto pressed=defense.pressed;const auto& c=*content.area_defense_menu;
    defense.subtypes[cursor]=0;
    result.presentation.push_back({ControlPresentationKind::sprite,
        ordinary_icon(s.scheduling->selected_ids[cursor],defense.actions[cursor],c),cursor});
    ++menu.cursor;defense.pressed=0;synchronize_choices(s);
    if(menu.cursor<s.current.field.selected_defenders || (pressed&64u)) {
        if(menu.cursor==s.current.field.selected_defenders)--menu.cursor;
        menu.flash_counter|=64u;defense.blink=0;
        result.presentation.push_back({ControlPresentationKind::display,title(s.scheduling->selected_ids[menu.cursor],menu.menu_route,c)});
    } else if(pressed&15u) {
        throw std::invalid_argument("Full defensive prefix direction scratch slots are not represented");
    }
    // Empty D424 registration bypasses43E/D746; the old aliases and stamina
    // are retained, even though the newly registered606 byte is ordinary0.
    s.phase=Phase::keeper_area_defense_poll;validate_saved_classic_away_area_menu(s);return result;
}
}
